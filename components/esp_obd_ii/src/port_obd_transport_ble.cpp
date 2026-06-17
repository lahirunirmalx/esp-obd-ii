// port_obd_transport_ble.cpp - hal_obd_transport over BLE GATT (NimBLE).
// Built for ELM327/BLE envs (all variants). ONLY TU that includes NimBLE
// headers. Scans for the adapter by name, discovers the configured service +
// notify/write characteristics, subscribes, and presents notifications as a
// byte stream.

#if defined(OBD_LINK_ELM327) && defined(OBD_TPT_BLE)

#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/stream_buffer.h"

#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

#include "hal_obd_transport.h"
#include "obd_config.h"

namespace {
constexpr char TAG[] = "port_ble";

constexpr EventBits_t BIT_READY  = BIT0;   // subscribed and usable
constexpr EventBits_t BIT_FAILED = BIT1;

const ble_uuid16_t kSvcUuid    = BLE_UUID16_INIT(OBD_BLE_SERVICE_UUID);
const ble_uuid16_t kNotifyUuid = BLE_UUID16_INIT(OBD_BLE_NOTIFY_UUID);
const ble_uuid16_t kWriteUuid  = BLE_UUID16_INIT(OBD_BLE_WRITE_UUID);
const ble_uuid16_t kCccdUuid   = BLE_UUID16_INIT(0x2902);

struct BleState {
    StreamBufferHandle_t rx = nullptr;
    EventGroupHandle_t   ev = nullptr;
    uint16_t conn_handle  = BLE_HS_CONN_HANDLE_NONE;
    uint16_t svc_start    = 0;
    uint16_t svc_end      = 0;
    uint16_t notify_def   = 0;   // notify characteristic definition handle
    uint16_t notify_val   = 0;   // notify characteristic value handle
    uint16_t write_val    = 0;   // write characteristic value handle
    uint16_t cccd_handle  = 0;
    bool     connected    = false;
};
BleState g;
uint8_t g_own_addr_type = 0;

int gap_event(struct ble_gap_event *event, void *arg);

void scan_start() {
    struct ble_gap_disc_params dp = {};
    dp.filter_duplicates = 1;
    dp.passive = 0;
    ble_hs_id_infer_auto(0, &g_own_addr_type);
    int rc = ble_gap_disc(g_own_addr_type, BLE_HS_FOREVER, &dp, gap_event, nullptr);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_disc rc=%d", rc);
        xEventGroupSetBits(g.ev, BIT_FAILED);
    }
}

bool adv_name_matches(const struct ble_gap_disc_desc *disc) {
    struct ble_hs_adv_fields f;
    if (ble_hs_adv_parse_fields(&f, disc->data, disc->length_data) != 0) return false;
    if (f.name == nullptr || f.name_len == 0) return false;
    char buf[64];
    uint8_t len = f.name_len < sizeof(buf) - 1 ? f.name_len : sizeof(buf) - 1;
    memcpy(buf, f.name, len);
    buf[len] = '\0';
    return strstr(buf, OBD_ELM_DEVICE_NAME) != nullptr;
}

// --- CCCD subscribe ---------------------------------------------------------
int on_subscribe(uint16_t, const struct ble_gatt_error *error,
                 struct ble_gatt_attr *, void *) {
    if (error->status == 0) {
        g.connected = true;
        xEventGroupSetBits(g.ev, BIT_READY);
        ESP_LOGI(TAG, "subscribed; link ready");
    } else {
        ESP_LOGE(TAG, "subscribe failed status=%d", error->status);
        xEventGroupSetBits(g.ev, BIT_FAILED);
    }
    return 0;
}

void subscribe_notifications() {
    uint8_t value[2] = { 0x01, 0x00 };  // enable notifications
    int rc = ble_gattc_write_flat(g.conn_handle, g.cccd_handle, value, sizeof(value),
                                  on_subscribe, nullptr);
    if (rc != 0) xEventGroupSetBits(g.ev, BIT_FAILED);
}

// --- Descriptor discovery (find the CCCD of the notify char) ----------------
int on_disc_dsc(uint16_t, const struct ble_gatt_error *error, uint16_t,
                const struct ble_gatt_dsc *dsc, void *) {
    if (error->status == 0 && dsc &&
        ble_uuid_cmp(&dsc->uuid.u, &kCccdUuid.u) == 0) {
        g.cccd_handle = dsc->handle;
    } else if (error->status == BLE_HS_EDONE) {
        if (g.cccd_handle != 0) {
            subscribe_notifications();
        } else {
            ESP_LOGE(TAG, "no CCCD found on notify char");
            xEventGroupSetBits(g.ev, BIT_FAILED);
        }
    }
    return 0;
}

// --- Characteristic discovery ----------------------------------------------
int on_disc_chr(uint16_t conn, const struct ble_gatt_error *error,
                const struct ble_gatt_chr *chr, void *) {
    if (error->status == 0 && chr) {
        if (ble_uuid_cmp(&chr->uuid.u, &kNotifyUuid.u) == 0) {
            g.notify_def = chr->def_handle;
            g.notify_val = chr->val_handle;
        } else if (ble_uuid_cmp(&chr->uuid.u, &kWriteUuid.u) == 0) {
            g.write_val = chr->val_handle;
        }
    } else if (error->status == BLE_HS_EDONE) {
        if (g.notify_val == 0 || g.write_val == 0) {
            ESP_LOGE(TAG, "missing notify/write char (n=%u w=%u)", g.notify_val, g.write_val);
            xEventGroupSetBits(g.ev, BIT_FAILED);
            return 0;
        }
        // Discover descriptors of the notify char to locate its CCCD.
        ble_gattc_disc_all_dscs(conn, g.notify_def, g.svc_end, on_disc_dsc, nullptr);
    }
    return 0;
}

// --- Service discovery ------------------------------------------------------
int on_disc_svc(uint16_t conn, const struct ble_gatt_error *error,
                const struct ble_gatt_svc *svc, void *) {
    if (error->status == 0 && svc) {
        g.svc_start = svc->start_handle;
        g.svc_end   = svc->end_handle;
    } else if (error->status == BLE_HS_EDONE) {
        if (g.svc_start == 0) {
            ESP_LOGE(TAG, "OBD service %04X not found", OBD_BLE_SERVICE_UUID);
            xEventGroupSetBits(g.ev, BIT_FAILED);
            return 0;
        }
        ble_gattc_disc_all_chrs(conn, g.svc_start, g.svc_end, on_disc_chr, nullptr);
    }
    return 0;
}

int gap_event(struct ble_gap_event *event, void *) {
    switch (event->type) {
        case BLE_GAP_EVENT_DISC:
            if (adv_name_matches(&event->disc)) {
                ble_gap_disc_cancel();
                ESP_LOGI(TAG, "found '%s', connecting", OBD_ELM_DEVICE_NAME);
                ble_gap_connect(g_own_addr_type, &event->disc.addr, 30000, nullptr,
                                gap_event, nullptr);
            }
            break;
        case BLE_GAP_EVENT_CONNECT:
            if (event->connect.status == 0) {
                g.conn_handle = event->connect.conn_handle;
                ble_gattc_disc_svc_by_uuid(g.conn_handle, &kSvcUuid.u, on_disc_svc, nullptr);
            } else {
                xEventGroupSetBits(g.ev, BIT_FAILED);
            }
            break;
        case BLE_GAP_EVENT_DISCONNECT:
            g.connected = false;
            g.conn_handle = BLE_HS_CONN_HANDLE_NONE;
            ESP_LOGW(TAG, "disconnected reason=%d", event->disconnect.reason);
            break;
        case BLE_GAP_EVENT_NOTIFY_RX:
            if (g.rx && event->notify_rx.om) {
                uint16_t len = OS_MBUF_PKTLEN(event->notify_rx.om);
                uint8_t tmp[256];
                if (len > sizeof(tmp)) len = sizeof(tmp);
                if (ble_hs_mbuf_to_flat(event->notify_rx.om, tmp, len, &len) == 0) {
                    xStreamBufferSend(g.rx, tmp, len, 0);
                }
            }
            break;
        default:
            break;
    }
    return 0;
}

void on_sync() { scan_start(); }
void host_task(void *) { nimble_port_run(); nimble_port_freertos_deinit(); }

}  // namespace

extern "C" hal_result_t hal_obd_transport_open(hal_obd_transport_t *, uint32_t timeout_ms) {
    if (g.rx == nullptr) g.rx = xStreamBufferCreate(1024, 1);
    if (g.ev == nullptr) g.ev = xEventGroupCreate();
    if (g.rx == nullptr || g.ev == nullptr) return HAL_ERR_NO_MEM;
    xEventGroupClearBits(g.ev, BIT_READY | BIT_FAILED);

    if (nimble_port_init() != ESP_OK) return HAL_ERR_HW_FAULT;
    ble_hs_cfg.sync_cb = on_sync;
    // Central-only client: we scan/connect, never advertise, so the GAP GATT
    // service (ble_svc_gap_*) is intentionally not initialized - it is compiled
    // out when the peripheral role is disabled.
    nimble_port_freertos_init(host_task);

    EventBits_t bits = xEventGroupWaitBits(g.ev, BIT_READY | BIT_FAILED,
                                           pdFALSE, pdFALSE, pdMS_TO_TICKS(timeout_ms));
    if (bits & BIT_READY) return HAL_OK;
    ESP_LOGE(TAG, "BLE connect/subscribe timed out / failed");
    return HAL_ERR_TIMEOUT;
}

extern "C" bool hal_obd_transport_is_connected(const hal_obd_transport_t *) {
    return g.connected;
}

extern "C" void hal_obd_transport_close(hal_obd_transport_t *) {
    if (g.conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(g.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    }
    g.connected = false;
}

extern "C" hal_result_t hal_obd_transport_write(hal_obd_transport_t *,
                                                const uint8_t *buf, size_t len) {
    if (!g.connected) return HAL_ERR_BUSY;
    int rc;
#if OBD_BLE_WRITE_NO_RSP
    rc = ble_gattc_write_no_rsp_flat(g.conn_handle, g.write_val, buf, (uint16_t)len);
#else
    rc = ble_gattc_write_flat(g.conn_handle, g.write_val, buf, (uint16_t)len, nullptr, nullptr);
#endif
    return (rc == 0) ? HAL_OK : HAL_ERR_HW_FAULT;
}

extern "C" int hal_obd_transport_read(hal_obd_transport_t *, uint8_t *buf, size_t cap,
                                      uint32_t timeout_ms) {
    if (g.rx == nullptr) return 0;
    return (int)xStreamBufferReceive(g.rx, buf, cap, pdMS_TO_TICKS(timeout_ms));
}

#endif  // OBD_LINK_ELM327 && OBD_TPT_BLE
