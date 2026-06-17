// obd_demo - minimal esp_obd_ii usage: connect the configured link and log a
// few live PIDs. Pick the link/transport in `idf.py menuconfig` -> ESP OBD-II.

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "obd.h"

static const char *TAG = "obd_demo";

static void demo_task(void *arg)
{
    (void)arg;
    while (obd_begin() != HAL_OK) {
        ESP_LOGW(TAG, "connect failed (link=%s); retry in 2s", obd_active_link_name());
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
    ESP_LOGI(TAG, "connected via %s", obd_active_link_name());

    uint8_t bitmap[4];
    if (obd_read_supported(0x00, bitmap) == 1) {
        ESP_LOGI(TAG, "supported 01-20: %02X%02X%02X%02X",
                 bitmap[0], bitmap[1], bitmap[2], bitmap[3]);
    }

    char dtcs[16][OBD_DTC_STR_LEN];
    int n = obd_read_dtcs(OBD_MODE_STORED_DTC, dtcs, 16);
    ESP_LOGI(TAG, "stored DTCs: %d", n > 0 ? n : 0);
    for (int i = 0; i < n; ++i) ESP_LOGI(TAG, "  %s", dtcs[i]);

    const uint8_t pids[] = { OBD_PID_ENGINE_RPM, OBD_PID_VEHICLE_SPEED,
                             OBD_PID_COOLANT_TEMP, OBD_PID_THROTTLE_POS };
    while (obd_is_connected()) {
        for (size_t i = 0; i < sizeof(pids) / sizeof(pids[0]); ++i) {
            float v = 0.0f;
            if (obd_read_pid(pids[i], &v) == 1) {
                const obd_pid_def_t *d = obd_pid_lookup(pids[i]);
                ESP_LOGI(TAG, "%-14s = %8.2f %s", d ? d->name : "pid", v, d ? d->unit : "");
            }
            vTaskDelay(pdMS_TO_TICKS(250));
        }
    }
    ESP_LOGW(TAG, "link dropped");
    obd_end();
    vTaskDelete(NULL);
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    xTaskCreatePinnedToCore(demo_task, "obd_demo", 6144, NULL, 5, NULL, 0);
}
