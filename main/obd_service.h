// obd_service.h - FreeRTOS task that owns the OBD link, connects with backoff,
// polls a PID list, and keeps a thread-safe snapshot of the latest readings.

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t  pid;
    float    value;
    bool     valid;
    int64_t  ts_ms;     // last successful update (RTOS ms), 0 if never
} obd_reading_t;

// Spawn the service task pinned to the given core. Idempotent-safe to call once.
void obd_service_start(BaseType_t core_id, UBaseType_t priority);

// Copy the latest reading for a PID into *out. Returns true if a value exists.
bool obd_service_get(uint8_t pid, obd_reading_t *out);

// True once the link has connected and the init handshake completed.
bool obd_service_is_connected(void);

#ifdef __cplusplus
}
#endif
