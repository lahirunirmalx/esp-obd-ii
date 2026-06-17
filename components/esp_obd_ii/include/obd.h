// obd.h - high-level OBD-II facade. This is the public API of the library.
//
// Backed by whichever link this build selected (ELM327 over BLE/SPP, or direct
// CAN). Callers use the same API regardless of source. Decoding is shared.

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hal_result.h"
#include "obd_dtc.h"
#include "obd_pids.h"

#ifdef __cplusplus
extern "C" {
#endif

// Connect the link and run its init (ELM327 AT handshake / TWAI start).
hal_result_t obd_begin(void);
bool         obd_is_connected(void);
void         obd_end(void);
const char  *obd_active_link_name(void);

// Read one Mode 01 PID and decode it. Returns 1 on success (value written),
// 0 if the ECU returned NO DATA / unknown PID, negative on link error.
int obd_read_pid(uint8_t pid, float *out_value);

// Read the 4-byte "supported PIDs" bitmap for a base group (0x00/0x20/0x40).
// Returns 1 on success (bitmap[4] written), 0 no-data, negative on error.
int obd_read_supported(uint8_t base_pid, uint8_t out_bitmap[4]);

// Read stored (Mode 03) or pending (Mode 07) DTCs. Returns count written
// (>=0), or negative on link error.
int obd_read_dtcs(uint8_t mode, char out[][OBD_DTC_STR_LEN], size_t max);

// Escape hatch: raw request. Writes the response payload to out.
// Returns 1 success, 0 no-data, negative on error.
int obd_query_raw(uint8_t mode, uint8_t pid, uint8_t *out, size_t cap,
                  size_t *out_len);

#ifdef __cplusplus
}
#endif
