// obd_pids.h - Mode 01 PID catalogue + pure decoders (shared by ELM327 + CAN).
//
// The data-byte formulas are identical regardless of how the bytes arrived,
// so this layer sits above the link. No ESP-IDF / HAL dependency - host-testable.

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// OBD-II service / mode numbers used by this library.
enum {
    OBD_MODE_CURRENT_DATA   = 0x01,
    OBD_MODE_FREEZE_FRAME   = 0x02,
    OBD_MODE_STORED_DTC     = 0x03,
    OBD_MODE_CLEAR_DTC      = 0x04,
    OBD_MODE_PENDING_DTC    = 0x07,
    OBD_MODE_VEHICLE_INFO   = 0x09,
};

// A handful of named Mode 01 PIDs (the rest are reachable via raw query).
enum {
    OBD_PID_SUPPORTED_01_20 = 0x00,
    OBD_PID_ENGINE_LOAD     = 0x04,
    OBD_PID_COOLANT_TEMP    = 0x05,
    OBD_PID_FUEL_PRESSURE   = 0x0A,
    OBD_PID_INTAKE_MAP      = 0x0B,
    OBD_PID_ENGINE_RPM      = 0x0C,
    OBD_PID_VEHICLE_SPEED   = 0x0D,
    OBD_PID_TIMING_ADVANCE  = 0x0E,
    OBD_PID_INTAKE_TEMP     = 0x0F,
    OBD_PID_MAF_RATE        = 0x10,
    OBD_PID_THROTTLE_POS    = 0x11,
    OBD_PID_SUPPORTED_21_40 = 0x20,
    OBD_PID_RUN_TIME        = 0x1F,
    OBD_PID_FUEL_LEVEL      = 0x2F,
    OBD_PID_SUPPORTED_41_60 = 0x40,
    OBD_PID_CTRL_MODULE_V   = 0x42,
    OBD_PID_AMBIENT_TEMP    = 0x46,
    OBD_PID_OIL_TEMP        = 0x5C,
};

// decode(data, len) -> engineering value. data points at the PID payload
// (i.e. the bytes after mode+pid). Returns NaN-free physical units.
typedef float (*obd_decode_fn)(const uint8_t *data, size_t len);

typedef struct {
    uint8_t        pid;
    uint8_t        n_bytes;   // expected payload length
    obd_decode_fn  decode;
    const char    *name;
    const char    *unit;
} obd_pid_def_t;

// Look up a PID definition, or NULL if not in the table.
const obd_pid_def_t *obd_pid_lookup(uint8_t pid);

// Convenience: decode a PID payload into *out. Returns 1 on success
// (known PID and len >= n_bytes), 0 otherwise.
int obd_pid_decode(uint8_t pid, const uint8_t *data, size_t len, float *out);

// Decode a 4-byte "supported PIDs" bitmap (PID 0x00/0x20/0x40 response).
// base is the PID that maps to bit 31 of byte0 (e.g. 0x01 for the 0x00 query).
// Calls cb(pid, user) for each supported PID bit set.
void obd_supported_foreach(uint8_t base, const uint8_t *bitmap4,
                           void (*cb)(uint8_t pid, void *user), void *user);

#ifdef __cplusplus
}
#endif
