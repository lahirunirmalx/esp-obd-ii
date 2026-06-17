// port_can_twai.cpp - hal_can.h backed by the ESP32 TWAI controller.
// ONLY TU that includes driver/twai.h. Needs an external CAN transceiver
// (e.g. SN65HVD230) on OBD_CAN_TX_GPIO / OBD_CAN_RX_GPIO.

#if defined(OBD_LINK_CAN)

#include "driver/twai.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

#include "hal_can.h"
#include "obd_config.h"

namespace {
constexpr char TAG[] = "port_twai";

hal_result_t map_err(esp_err_t e) {
    switch (e) {
        case ESP_OK:                return HAL_OK;
        case ESP_ERR_INVALID_ARG:   return HAL_ERR_INVALID_ARG;
        case ESP_ERR_NO_MEM:        return HAL_ERR_NO_MEM;
        case ESP_ERR_TIMEOUT:       return HAL_ERR_TIMEOUT;
        case ESP_ERR_INVALID_STATE: return HAL_ERR_BUSY;
        case ESP_ERR_NOT_SUPPORTED: return HAL_ERR_UNSUPPORTED;
        default:                    return HAL_ERR_INTERNAL;
    }
}

twai_timing_config_t timing_for(uint32_t bps) {
    switch (bps) {
        case 1000000: { twai_timing_config_t t = TWAI_TIMING_CONFIG_1MBITS();   return t; }
        case 500000:  { twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS(); return t; }
        case 250000:  { twai_timing_config_t t = TWAI_TIMING_CONFIG_250KBITS(); return t; }
        case 125000:  { twai_timing_config_t t = TWAI_TIMING_CONFIG_125KBITS(); return t; }
        default:      { twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS(); return t; }
    }
}

bool g_running = false;
}  // namespace

extern "C" hal_result_t hal_can_start(uint32_t bitrate_bps) {
    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(
        (gpio_num_t)OBD_CAN_TX_GPIO, (gpio_num_t)OBD_CAN_RX_GPIO, TWAI_MODE_NORMAL);
    g.rx_queue_len = 16;
    g.tx_queue_len = 8;
    twai_timing_config_t t = timing_for(bitrate_bps);
    twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    esp_err_t e = twai_driver_install(&g, &t, &f);
    if (e != ESP_OK) { ESP_LOGE(TAG, "install: %s", esp_err_to_name(e)); return map_err(e); }
    e = twai_start();
    if (e != ESP_OK) { ESP_LOGE(TAG, "start: %s", esp_err_to_name(e)); twai_driver_uninstall(); return map_err(e); }
    g_running = true;
    return HAL_OK;
}

extern "C" void hal_can_stop(void) {
    if (!g_running) return;
    twai_stop();
    twai_driver_uninstall();
    g_running = false;
}

extern "C" hal_result_t hal_can_transmit(const hal_can_frame_t *frame, uint32_t timeout_ms) {
    if (frame == nullptr) return HAL_ERR_INVALID_ARG;
    twai_message_t msg = {};
    msg.identifier = frame->id;
    msg.extd = frame->extended ? 1 : 0;
    msg.data_length_code = frame->dlc;
    for (int i = 0; i < frame->dlc && i < 8; ++i) msg.data[i] = frame->data[i];
    return map_err(twai_transmit(&msg, pdMS_TO_TICKS(timeout_ms)));
}

extern "C" int hal_can_receive(hal_can_frame_t *frame, uint32_t timeout_ms) {
    if (frame == nullptr) return -(int)HAL_ERR_INVALID_ARG;
    twai_message_t msg = {};
    esp_err_t e = twai_receive(&msg, pdMS_TO_TICKS(timeout_ms));
    if (e == ESP_ERR_TIMEOUT) return 0;
    if (e != ESP_OK) return -(int)map_err(e);
    frame->id = msg.identifier;
    frame->extended = msg.extd != 0;
    frame->dlc = msg.data_length_code;
    for (int i = 0; i < msg.data_length_code && i < 8; ++i) frame->data[i] = msg.data[i];
    return 1;
}

#endif  // OBD_LINK_CAN
