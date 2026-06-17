// hal_can.h - vendor-neutral CAN 2.0 frame interface for the direct-CAN link.
//
// Backed by the ESP32 TWAI controller in components/port_esp_idf/port_can_twai.cpp
// (the only TU that includes driver/twai.h). The physical layer needs an
// external transceiver (e.g. SN65HVD230) - the controller alone is logic-level.

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hal_result.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t id;          // 11-bit (standard) or 29-bit (extended) identifier
    bool     extended;    // true => 29-bit ID
    uint8_t  dlc;         // data length, 0..8
    uint8_t  data[8];
} hal_can_frame_t;

// Bring the controller up at the given bitrate (e.g. 500000 for OBD-II).
hal_result_t hal_can_start(uint32_t bitrate_bps);

void hal_can_stop(void);

// Queue a frame for transmission. Blocks up to timeout_ms for a TX slot.
hal_result_t hal_can_transmit(const hal_can_frame_t *frame, uint32_t timeout_ms);

// Receive one frame. Returns 1 if a frame was read, 0 on timeout,
// or a negative hal_result_t on error.
int hal_can_receive(hal_can_frame_t *frame, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif
