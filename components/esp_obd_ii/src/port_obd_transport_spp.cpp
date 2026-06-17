// port_obd_transport_spp.cpp - hal_obd_transport over Bluetooth Classic SPP
// (Bluedroid). ONLY built for ELM327/SPP envs, and only on chips with a
// Classic BT radio (the original ESP32). ONLY TU that includes esp_spp_api.h.

#if defined(OBD_LINK_ELM327) && defined(OBD_TPT_SPP)

#include "soc/soc_caps.h"

#if !defined(SOC_BT_CLASSIC_SUPPORTED) || !SOC_BT_CLASSIC_SUPPORTED
#  error "OBD_TPT_SPP requires Bluetooth Classic - use the original ESP32, not C3/S3."
#endif

#include <string.h>

#include "esp_bt.h"
#include "esp_bt_device.h"
#include "esp_bt_main.h"
#include "esp_gap_bt_api.h"
#include "esp_log.h"
#include "esp_spp_api.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/stream_buffer.h"

#include "hal_obd_transport.h"
#include "obd_config.h"

namespace {
constexpr char TAG[] = "port_spp";

constexpr EventBits_t BIT_CONNECTED = BIT0;
constexpr EventBits_t BIT_FAILED    = BIT1;

struct SppState {
    StreamBufferHandle_t rx = nullptr;
    EventGroupHandle_t   ev = nullptr;
    uint32_t             handle = 0;
    bool                 connected = false;
    bool                 found = false;
    esp_bd_addr_t        peer = {};
};
SppState g;

// Pull the (shortened) device name out of an EIR blob.
bool eir_name_matches(uint8_t *eir, const char *want) {
    if (eir == nullptr) return false;
    uint8_t len = 0;
    uint8_t *name = esp_bt_gap_resolve_eir_data(eir, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &len);
    if (name == nullptr) {
        name = esp_bt_gap_resolve_eir_data(eir, ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME, &len);
    }
    if (name == nullptr || len == 0) return false;
    char buf[64];
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    memcpy(buf, name, len);
    buf[len] = '\0';
    return strstr(buf, want) != nullptr;
}

void gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param) {
    if (event != ESP_BT_GAP_DISC_RES_EVT || g.found) return;
    for (int i = 0; i < param->disc_res.num_prop; ++i) {
        auto &p = param->disc_res.prop[i];
        if (p.type == ESP_BT_GAP_DEV_PROP_EIR &&
            eir_name_matches((uint8_t *)p.val, OBD_ELM_DEVICE_NAME)) {
            memcpy(g.peer, param->disc_res.bda, sizeof(esp_bd_addr_t));
            g.found = true;
            esp_bt_gap_cancel_discovery();
            ESP_LOGI(TAG, "found '%s', starting SPP discovery", OBD_ELM_DEVICE_NAME);
            esp_spp_start_discovery(g.peer);
            break;
        }
    }
}

void spp_cb(esp_spp_cb_event_t event, esp_spp_cb_param_t *param) {
    switch (event) {
        case ESP_SPP_INIT_EVT:
            esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);
            esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 10, 0);
            break;
        case ESP_SPP_DISCOVERY_COMP_EVT:
            if (param->disc_comp.status == ESP_SPP_SUCCESS && param->disc_comp.scn_num > 0) {
                esp_spp_connect(ESP_SPP_SEC_NONE, ESP_SPP_ROLE_MASTER,
                                param->disc_comp.scn[0], g.peer);
            } else {
                xEventGroupSetBits(g.ev, BIT_FAILED);
            }
            break;
        case ESP_SPP_OPEN_EVT:
            g.handle = param->open.handle;
            g.connected = true;
            xEventGroupSetBits(g.ev, BIT_CONNECTED);
            ESP_LOGI(TAG, "SPP open, handle=%u", (unsigned)g.handle);
            break;
        case ESP_SPP_CLOSE_EVT:
            g.connected = false;
            g.handle = 0;
            break;
        case ESP_SPP_DATA_IND_EVT:
            if (g.rx) {
                xStreamBufferSend(g.rx, param->data_ind.data, param->data_ind.len, 0);
            }
            break;
        default:
            break;
    }
}

hal_result_t bring_up_stack() {
    esp_bt_controller_config_t cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    if (esp_bt_controller_init(&cfg) != ESP_OK) return HAL_ERR_HW_FAULT;
    if (esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT) != ESP_OK) return HAL_ERR_HW_FAULT;
    if (esp_bluedroid_init() != ESP_OK) return HAL_ERR_HW_FAULT;
    if (esp_bluedroid_enable() != ESP_OK) return HAL_ERR_HW_FAULT;
    if (esp_bt_gap_register_callback(gap_cb) != ESP_OK) return HAL_ERR_INTERNAL;
    if (esp_spp_register_callback(spp_cb) != ESP_OK) return HAL_ERR_INTERNAL;
    esp_spp_cfg_t spp_cfg = { ESP_SPP_MODE_CB, false, 0 };
    if (esp_spp_enhanced_init(&spp_cfg) != ESP_OK) return HAL_ERR_INTERNAL;
    return HAL_OK;
}

}  // namespace

extern "C" hal_result_t hal_obd_transport_open(hal_obd_transport_t *, uint32_t timeout_ms) {
    if (g.rx == nullptr) g.rx = xStreamBufferCreate(1024, 1);
    if (g.ev == nullptr) g.ev = xEventGroupCreate();
    if (g.rx == nullptr || g.ev == nullptr) return HAL_ERR_NO_MEM;
    xEventGroupClearBits(g.ev, BIT_CONNECTED | BIT_FAILED);
    g.found = false;

    hal_result_t r = bring_up_stack();
    if (r != HAL_OK) return r;

    EventBits_t bits = xEventGroupWaitBits(g.ev, BIT_CONNECTED | BIT_FAILED,
                                           pdFALSE, pdFALSE, pdMS_TO_TICKS(timeout_ms));
    if (bits & BIT_CONNECTED) return HAL_OK;
    ESP_LOGE(TAG, "SPP connect timed out / failed");
    return HAL_ERR_TIMEOUT;
}

extern "C" bool hal_obd_transport_is_connected(const hal_obd_transport_t *) {
    return g.connected;
}

extern "C" void hal_obd_transport_close(hal_obd_transport_t *) {
    if (g.handle) esp_spp_disconnect(g.handle);
    g.connected = false;
}

extern "C" hal_result_t hal_obd_transport_write(hal_obd_transport_t *,
                                                const uint8_t *buf, size_t len) {
    if (!g.connected || g.handle == 0) return HAL_ERR_BUSY;
    return (esp_spp_write(g.handle, (int)len, (uint8_t *)buf) == ESP_OK)
               ? HAL_OK : HAL_ERR_HW_FAULT;
}

extern "C" int hal_obd_transport_read(hal_obd_transport_t *, uint8_t *buf, size_t cap,
                                      uint32_t timeout_ms) {
    if (g.rx == nullptr) return 0;
    return (int)xStreamBufferReceive(g.rx, buf, cap, pdMS_TO_TICKS(timeout_ms));
}

#endif  // OBD_LINK_ELM327 && OBD_TPT_SPP
