// app_main.cpp - demo entry point. Boots NVS, then starts the OBD service task.
//
// The active link (ELM327 over BLE/SPP, or direct CAN) is fixed at build time
// by the PlatformIO env. On a single-core C3 everything pins to core 0; on the
// dual-core ESP32 the OBD work runs on PRO_CPU (core 0), leaving APP_CPU free.

#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "soc/soc_caps.h"

#include "obd_service.h"

namespace {
constexpr char TAG[] = "app";

#if SOC_CPU_CORES_NUM >= 2
constexpr BaseType_t kCoreObd = 0;   // PRO_CPU: BT/CAN stack + polling
#else
constexpr BaseType_t kCoreObd = 0;   // single-core variant
#endif
constexpr UBaseType_t kPrioObd = tskIDLE_PRIORITY + 4;
}  // namespace

static void init_nvs() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "boot: cores=%d idf=%s", SOC_CPU_CORES_NUM, esp_get_idf_version());
    init_nvs();
    obd_service_start(kCoreObd, kPrioObd);
    ESP_LOGI(TAG, "OBD service started on core %d", kCoreObd);
}
