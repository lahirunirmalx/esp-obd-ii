// elm327_link.cpp - ELM327 link: AT init + non-blocking query state machine
// over the byte-stream transport (SPP or BLE). Target build only.

#if defined(OBD_LINK_ELM327) && !defined(OBD_HOST_TEST)

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "elm327_parse.h"
#include "hal_obd_transport.h"
#include "obd_config.h"
#include "obd_link.h"

namespace {
constexpr char TAG[] = "elm327";

struct ElmCtx {
    hal_obd_transport_t *tpt = nullptr;
    obd_link_state_t state   = OBD_LINK_IDLE;
    char     acc[512];
    size_t   acc_len   = 0;
    int64_t  deadline  = 0;
};
ElmCtx g_ctx;

int64_t now_ms() { return esp_timer_get_time() / 1000; }

bool mode_has_pid(uint8_t mode) {
    return mode == 0x01 || mode == 0x02 || mode == 0x09;
}

// Drain whatever bytes are waiting into acc (non-blocking, 0 ms wait).
void pump_rx(ElmCtx *c) {
    uint8_t tmp[128];
    int n = hal_obd_transport_read(c->tpt, tmp, sizeof(tmp), 0);
    for (int i = 0; i < n && c->acc_len < sizeof(c->acc) - 1; ++i) {
        c->acc[c->acc_len++] = (char)tmp[i];
    }
    c->acc[c->acc_len] = '\0';
}

// Blocking command used during init: write "cmd\r", wait for prompt or timeout.
hal_result_t cmd_blocking(ElmCtx *c, const char *cmd, uint32_t timeout_ms) {
    char line[32];
    int len = snprintf(line, sizeof(line), "%s\r", cmd);
    if (len <= 0) return HAL_ERR_INVALID_ARG;

    c->acc_len = 0;
    c->acc[0] = '\0';
    hal_result_t r = hal_obd_transport_write(c->tpt, (const uint8_t *)line, (size_t)len);
    if (r != HAL_OK) return r;

    int64_t deadline = now_ms() + timeout_ms;
    while (now_ms() < deadline) {
        pump_rx(c);
        if (elm327_has_prompt(c->acc)) return HAL_OK;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return HAL_ERR_TIMEOUT;
}

hal_result_t elm_connect(obd_link_t *self) {
    auto *c = static_cast<ElmCtx *>(self->ctx);
    c->tpt = hal_obd_transport_default();
    if (c->tpt == nullptr) return HAL_ERR_UNSUPPORTED;

    hal_result_t r = hal_obd_transport_open(c->tpt, OBD_ELM_CONNECT_TIMEOUT_MS);
    if (r != HAL_OK) {
        ESP_LOGE(TAG, "transport open failed: %s", hal_result_name(r));
        return r;
    }

    // Init handshake. Each waits for the '>' prompt. Order matters.
    struct { const char *cmd; uint32_t to; } init[] = {
        { "ATZ",   2000 },   // reset
        { "ATE0",  1000 },   // echo off
        { "ATL0",  1000 },   // linefeeds off
        { "ATS0",  1000 },   // spaces off
        { "ATH0",  1000 },   // headers off
        { "ATSP0", 1000 },   // auto protocol
    };
    for (auto &step : init) {
        r = cmd_blocking(c, step.cmd, step.to);
        if (r != HAL_OK) {
            ESP_LOGW(TAG, "init '%s' -> %s", step.cmd, hal_result_name(r));
            // ATZ may not echo a clean prompt on every clone; keep going.
        }
    }
    ESP_LOGI(TAG, "ELM327 init complete");
    c->state = OBD_LINK_IDLE;
    return HAL_OK;
}

bool elm_is_ready(obd_link_t *self) {
    auto *c = static_cast<ElmCtx *>(self->ctx);
    return c->tpt != nullptr && hal_obd_transport_is_connected(c->tpt);
}

void elm_disconnect(obd_link_t *self) {
    auto *c = static_cast<ElmCtx *>(self->ctx);
    if (c->tpt) hal_obd_transport_close(c->tpt);
    c->state = OBD_LINK_IDLE;
}

hal_result_t elm_request(obd_link_t *self, uint8_t mode, uint8_t pid) {
    auto *c = static_cast<ElmCtx *>(self->ctx);
    if (c->tpt == nullptr) return HAL_ERR_UNSUPPORTED;

    char line[16];
    int len = mode_has_pid(mode)
                  ? snprintf(line, sizeof(line), "%02X%02X\r", mode, pid)
                  : snprintf(line, sizeof(line), "%02X\r", mode);
    if (len <= 0) return HAL_ERR_INVALID_ARG;

    c->acc_len = 0;
    c->acc[0] = '\0';
    hal_result_t r = hal_obd_transport_write(c->tpt, (const uint8_t *)line, (size_t)len);
    if (r != HAL_OK) { c->state = OBD_LINK_ERROR; return r; }

    c->state = OBD_LINK_BUSY;
    c->deadline = now_ms() + OBD_ELM_CMD_TIMEOUT_MS;
    return HAL_OK;
}

obd_link_state_t elm_poll(obd_link_t *self, uint8_t *out, size_t cap, size_t *out_len) {
    auto *c = static_cast<ElmCtx *>(self->ctx);
    if (c->state != OBD_LINK_BUSY) return c->state;

    pump_rx(c);
    if (elm327_has_prompt(c->acc)) {
        size_t n = 0;
        elm_resp_status_t s = elm327_parse(c->acc, out, cap, &n);
        switch (s) {
            case ELM_RESP_OK:
                if (out_len) *out_len = n;
                c->state = OBD_LINK_SUCCESS;
                break;
            case ELM_RESP_NO_DATA:
                c->state = OBD_LINK_NO_DATA;
                break;
            case ELM_RESP_SEARCHING:
                // protocol still negotiating - keep waiting within deadline
                c->acc_len = 0; c->acc[0] = '\0';
                if (now_ms() > c->deadline) c->state = OBD_LINK_TIMEOUT;
                return c->state;
            case ELM_RESP_EMPTY:
            case ELM_RESP_ERROR:
            default:
                c->state = OBD_LINK_ERROR;
                break;
        }
        return c->state;
    }

    if (now_ms() > c->deadline) c->state = OBD_LINK_TIMEOUT;
    return c->state;
}

obd_link_t g_link = {
    elm_connect, elm_is_ready, elm_disconnect, elm_request, elm_poll,
    "elm327", &g_ctx,
};

}  // namespace

extern "C" obd_link_t *elm327_link_get(void) { return &g_link; }

#endif  // OBD_LINK_ELM327 && !OBD_HOST_TEST
