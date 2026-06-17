// obd_service.cpp - supervisor task around the obd facade.
// Connects (with reconnect/backoff), dumps supported PIDs + DTCs on link-up,
// then polls a PID list and publishes a snapshot guarded by a mutex.

#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "obd.h"
#include "obd_config.h"
#include "obd_service.h"

namespace {
constexpr char TAG[] = "obd_svc";

// PIDs the demo polls each cycle. Extend freely - decoding is table-driven.
const uint8_t kPollList[] = {
    OBD_PID_ENGINE_RPM,
    OBD_PID_VEHICLE_SPEED,
    OBD_PID_COOLANT_TEMP,
    OBD_PID_ENGINE_LOAD,
    OBD_PID_THROTTLE_POS,
    OBD_PID_INTAKE_TEMP,
    OBD_PID_MAF_RATE,
    OBD_PID_FUEL_LEVEL,
};
constexpr size_t kPollCount = sizeof(kPollList) / sizeof(kPollList[0]);

obd_reading_t   g_readings[kPollCount];
SemaphoreHandle_t g_lock = nullptr;
volatile bool   g_connected = false;

int64_t now_ms() { return esp_timer_get_time() / 1000; }

void publish(size_t idx, float value, bool valid) {
    if (g_lock && xSemaphoreTake(g_lock, portMAX_DELAY) == pdTRUE) {
        g_readings[idx].value = value;
        g_readings[idx].valid = valid;
        if (valid) g_readings[idx].ts_ms = now_ms();
        xSemaphoreGive(g_lock);
    }
}

void dump_supported() {
    static const uint8_t bases[] = { OBD_PID_SUPPORTED_01_20,
                                     OBD_PID_SUPPORTED_21_40,
                                     OBD_PID_SUPPORTED_41_60 };
    for (uint8_t base : bases) {
        uint8_t bitmap[4];
        if (obd_read_supported(base, bitmap) == 1) {
            ESP_LOGI(TAG, "supported %02X-%02X: %02X%02X%02X%02X",
                     base + 1, base + 0x20, bitmap[0], bitmap[1], bitmap[2], bitmap[3]);
        }
    }
}

void dump_dtcs() {
    char codes[16][OBD_DTC_STR_LEN];
    int n = obd_read_dtcs(OBD_MODE_STORED_DTC, codes, 16);
    if (n <= 0) {
        ESP_LOGI(TAG, "stored DTCs: none");
        return;
    }
    for (int i = 0; i < n; ++i) ESP_LOGI(TAG, "stored DTC: %s", codes[i]);
}

void service_task(void *) {
    uint32_t backoff_ms = 1000;
    for (;;) {
        ESP_LOGI(TAG, "connecting via %s ...", obd_active_link_name());
        if (obd_begin() != HAL_OK) {
            ESP_LOGW(TAG, "connect failed; retry in %u ms", (unsigned)backoff_ms);
            vTaskDelay(pdMS_TO_TICKS(backoff_ms));
            if (backoff_ms < 16000) backoff_ms *= 2;
            continue;
        }
        backoff_ms = 1000;
        g_connected = true;
        ESP_LOGI(TAG, "connected");

        dump_supported();
        dump_dtcs();

        // Poll loop.
        while (obd_is_connected()) {
            for (size_t i = 0; i < kPollCount; ++i) {
                float v = 0.0f;
                int r = obd_read_pid(kPollList[i], &v);
                publish(i, v, r == 1);
                if (r == 1) {
                    const obd_pid_def_t *d = obd_pid_lookup(kPollList[i]);
                    ESP_LOGI(TAG, "%-16s = %8.2f %s",
                             d ? d->name : "pid", v, d ? d->unit : "");
                }
                vTaskDelay(pdMS_TO_TICKS(OBD_POLL_PERIOD_MS));
            }
        }

        ESP_LOGW(TAG, "link dropped; reconnecting");
        g_connected = false;
        obd_end();
    }
}

}  // namespace

extern "C" void obd_service_start(BaseType_t core_id, UBaseType_t priority) {
    if (g_lock == nullptr) g_lock = xSemaphoreCreateMutex();
    for (size_t i = 0; i < kPollCount; ++i) {
        g_readings[i].pid = kPollList[i];
        g_readings[i].valid = false;
        g_readings[i].ts_ms = 0;
    }
    xTaskCreatePinnedToCore(service_task, "obd_svc", 6144, nullptr, priority, nullptr, core_id);
}

extern "C" bool obd_service_is_connected(void) { return g_connected; }

extern "C" bool obd_service_get(uint8_t pid, obd_reading_t *out) {
    if (out == nullptr || g_lock == nullptr) return false;
    bool found = false;
    if (xSemaphoreTake(g_lock, portMAX_DELAY) == pdTRUE) {
        for (size_t i = 0; i < kPollCount; ++i) {
            if (g_readings[i].pid == pid) {
                *out = g_readings[i];
                found = g_readings[i].valid;
                break;
            }
        }
        xSemaphoreGive(g_lock);
    }
    return found;
}
