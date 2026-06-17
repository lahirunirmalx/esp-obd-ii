// obd_dtc.h - Diagnostic Trouble Code decoding (Mode 03/07) - pure logic.

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// A decoded DTC string is always 5 chars + NUL, e.g. "P0301".
#define OBD_DTC_STR_LEN 6

// Decode one raw 2-byte DTC (big-endian) into its textual form.
void obd_dtc_decode_one(uint8_t b0, uint8_t b1, char out[OBD_DTC_STR_LEN]);

// Decode a Mode 03/07 payload (a sequence of 2-byte DTCs, possibly padded
// with 0x0000) into an array of strings. payload points at the bytes AFTER
// the response mode byte. Returns the number of non-zero DTCs written
// (capped at max).
int obd_dtc_decode_list(const uint8_t *payload, size_t len,
                        char out[][OBD_DTC_STR_LEN], size_t max);

#ifdef __cplusplus
}
#endif
