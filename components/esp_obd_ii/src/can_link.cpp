// can_link.cpp - direct OBD-II-over-CAN link (ISO 15765-4). Builds 0x7DF
// requests, reassembles 0x7E8-0x7EF responses via ISO-TP. Target build only.

#if defined(OBD_LINK_CAN) && !defined(OBD_HOST_TEST)

#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "hal_can.h"
#include "isotp.h"
#include "obd_config.h"
#include "obd_link.h"

namespace {
constexpr char TAG[] = "can_link";

// ISO 15765-4 11-bit addressing.
constexpr uint32_t OBD_REQ_FUNCTIONAL = 0x7DF;        // broadcast request
constexpr uint32_t OBD_RESP_BASE      = 0x7E8;        // ECU responses 0x7E8..0x7EF
constexpr uint32_t OBD_RESP_LAST      = 0x7EF;

struct CanCtx {
    obd_link_state_t state = OBD_LINK_IDLE;
    isotp_rx_t       rx{};
    int64_t          deadline = 0;
    uint32_t         responder = 0;   // ID of the ECU that answered (for FC)
    bool             started = false;
};
CanCtx g_ctx;

int64_t now_ms() { return esp_timer_get_time() / 1000; }

bool mode_has_pid(uint8_t mode) {
    return mode == 0x01 || mode == 0x02 || mode == 0x09;
}

hal_result_t can_connect(obd_link_t *self) {
    auto *c = static_cast<CanCtx *>(self->ctx);
    hal_result_t r = hal_can_start(OBD_CAN_BITRATE_BPS);
    if (r != HAL_OK) {
        ESP_LOGE(TAG, "twai start failed: %s", hal_result_name(r));
        return r;
    }
    c->started = true;
    c->state = OBD_LINK_IDLE;
    ESP_LOGI(TAG, "CAN up @ %d bps (TX=%d RX=%d)",
             (int)OBD_CAN_BITRATE_BPS, OBD_CAN_TX_GPIO, OBD_CAN_RX_GPIO);
    return HAL_OK;
}

bool can_is_ready(obd_link_t *self) {
    return static_cast<CanCtx *>(self->ctx)->started;
}

void can_disconnect(obd_link_t *self) {
    auto *c = static_cast<CanCtx *>(self->ctx);
    if (c->started) { hal_can_stop(); c->started = false; }
    c->state = OBD_LINK_IDLE;
}

hal_result_t can_request(obd_link_t *self, uint8_t mode, uint8_t pid) {
    auto *c = static_cast<CanCtx *>(self->ctx);
    isotp_rx_reset(&c->rx);

    hal_can_frame_t f{};
    f.id = OBD_REQ_FUNCTIONAL;
    f.extended = (OBD_CAN_USE_EXTENDED_ID != 0);
    f.dlc = 8;
    memset(f.data, 0x00, sizeof(f.data));  // pad (0x00 or 0xAA both common)
    if (mode_has_pid(mode)) {
        f.data[0] = 0x02; f.data[1] = mode; f.data[2] = pid;
    } else {
        f.data[0] = 0x01; f.data[1] = mode;
    }

    hal_result_t r = hal_can_transmit(&f, 100);
    if (r != HAL_OK) { c->state = OBD_LINK_ERROR; return r; }
    c->state = OBD_LINK_BUSY;
    c->deadline = now_ms() + 1000;
    return HAL_OK;
}

// Send the ISO-TP Flow Control frame back to the responder's physical request
// ID (response 0x7E8 -> request 0x7E0).
void send_flow_control(uint32_t responder) {
    hal_can_frame_t fc{};
    fc.id = responder - 8;
    fc.extended = (OBD_CAN_USE_EXTENDED_ID != 0);
    fc.dlc = 8;
    isotp_make_flow_control(fc.data);
    hal_can_transmit(&fc, 100);
}

obd_link_state_t can_poll(obd_link_t *self, uint8_t *out, size_t cap, size_t *out_len) {
    auto *c = static_cast<CanCtx *>(self->ctx);
    if (c->state != OBD_LINK_BUSY) return c->state;

    hal_can_frame_t f{};
    int got = hal_can_receive(&f, 0);
    while (got == 1) {
        if (f.id >= OBD_RESP_BASE && f.id <= OBD_RESP_LAST) {
            c->responder = f.id;
            isotp_status_t s = isotp_rx_push(&c->rx, f.data, f.dlc);
            if (s == ISOTP_NEED_FLOW_CONTROL) {
                send_flow_control(c->responder);
            } else if (s == ISOTP_DONE) {
                size_t n = c->rx.len;
                if (n > cap) n = cap;
                memcpy(out, c->rx.buf, n);
                if (out_len) *out_len = n;
                c->state = OBD_LINK_SUCCESS;
                return c->state;
            } else if (s == ISOTP_ERROR) {
                c->state = OBD_LINK_ERROR;
                return c->state;
            }
        }
        got = hal_can_receive(&f, 0);
    }
    if (got < 0) { c->state = OBD_LINK_ERROR; return c->state; }

    if (now_ms() > c->deadline) c->state = OBD_LINK_TIMEOUT;
    return c->state;
}

obd_link_t g_link = {
    can_connect, can_is_ready, can_disconnect, can_request, can_poll,
    "can", &g_ctx,
};

}  // namespace

extern "C" obd_link_t *can_link_get(void) { return &g_link; }

#endif  // OBD_LINK_CAN && !OBD_HOST_TEST
