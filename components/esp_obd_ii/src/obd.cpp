// obd.cpp - high-level facade. Selects the build's link, drives the
// request/poll cycle to completion, and decodes via the shared layer.
// Target build only (uses FreeRTOS delays); host tests target the pure units.

#if !defined(OBD_HOST_TEST)

#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "obd.h"
#include "obd_config.h"
#include "obd_link.h"

extern "C" obd_link_t *elm327_link_get(void);
extern "C" obd_link_t *can_link_get(void);

namespace {
constexpr char TAG[] = "obd";
constexpr uint32_t kRunTimeoutMs = 3000;

obd_link_t *g_link = nullptr;

obd_link_t *resolve_link() {
#if defined(OBD_LINK_ELM327)
    return elm327_link_get();
#elif defined(OBD_LINK_CAN)
    return can_link_get();
#else
    return nullptr;
#endif
}

// Run one request to completion. Returns the terminal link state and fills
// out/out_len on success.
obd_link_state_t run(uint8_t mode, uint8_t pid, uint8_t *out, size_t cap, size_t *out_len) {
    if (g_link == nullptr) return OBD_LINK_ERROR;
    if (g_link->request(g_link, mode, pid) != HAL_OK) return OBD_LINK_ERROR;

    int64_t ticks = 0;
    const int64_t max_ticks = kRunTimeoutMs / 5;
    for (;;) {
        obd_link_state_t s = g_link->poll(g_link, out, cap, out_len);
        if (s != OBD_LINK_BUSY) return s;
        if (++ticks > max_ticks) return OBD_LINK_TIMEOUT;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

}  // namespace

extern "C" hal_result_t obd_begin(void) {
    g_link = resolve_link();
    if (g_link == nullptr) {
        ESP_LOGE(TAG, "no link compiled into this build");
        return HAL_ERR_UNSUPPORTED;
    }
    ESP_LOGI(TAG, "link = %s", g_link->name);
    return g_link->connect(g_link);
}

extern "C" bool obd_is_connected(void) {
    return g_link != nullptr && g_link->is_ready(g_link);
}

extern "C" void obd_end(void) {
    if (g_link) g_link->disconnect(g_link);
}

extern "C" const char *obd_active_link_name(void) {
    return g_link ? g_link->name : "none";
}

extern "C" int obd_read_pid(uint8_t pid, float *out_value) {
    uint8_t payload[16];
    size_t len = 0;
    obd_link_state_t s = run(OBD_MODE_CURRENT_DATA, pid, payload, sizeof(payload), &len);
    if (s == OBD_LINK_NO_DATA) return 0;
    if (s != OBD_LINK_SUCCESS) return -1;
    // payload = [0x41, pid, A, B, ...]
    if (len < 2 || payload[0] != 0x41 || payload[1] != pid) return 0;
    return obd_pid_decode(pid, &payload[2], len - 2, out_value) ? 1 : 0;
}

extern "C" int obd_read_supported(uint8_t base_pid, uint8_t out_bitmap[4]) {
    uint8_t payload[16];
    size_t len = 0;
    obd_link_state_t s = run(OBD_MODE_CURRENT_DATA, base_pid, payload, sizeof(payload), &len);
    if (s == OBD_LINK_NO_DATA) return 0;
    if (s != OBD_LINK_SUCCESS) return -1;
    if (len < 6 || payload[0] != 0x41 || payload[1] != base_pid) return 0;
    memcpy(out_bitmap, &payload[2], 4);
    return 1;
}

extern "C" int obd_read_dtcs(uint8_t mode, char out[][OBD_DTC_STR_LEN], size_t max) {
    uint8_t payload[64];
    size_t len = 0;
    obd_link_state_t s = run(mode, 0x00, payload, sizeof(payload), &len);
    if (s == OBD_LINK_NO_DATA) return 0;
    if (s != OBD_LINK_SUCCESS) return -1;
    uint8_t expect = (uint8_t)(mode | 0x40);   // 0x43 for mode 03, 0x47 for 07
    if (len < 1 || payload[0] != expect) return 0;
    return obd_dtc_decode_list(&payload[1], len - 1, out, max);
}

extern "C" int obd_query_raw(uint8_t mode, uint8_t pid, uint8_t *out, size_t cap,
                             size_t *out_len) {
    obd_link_state_t s = run(mode, pid, out, cap, out_len);
    if (s == OBD_LINK_NO_DATA) return 0;
    return (s == OBD_LINK_SUCCESS) ? 1 : -1;
}

#endif  // !OBD_HOST_TEST
