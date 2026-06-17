// isotp.h - minimal ISO 15765-2 (ISO-TP) receive-side reassembler - pure logic.
//
// Client-side only: we send a single request frame, then reassemble the ECU's
// reply which may be a Single Frame (<=7 bytes) or a First Frame + Consecutive
// Frames. After a First Frame the caller must send a Flow Control frame; this
// module signals that via ISOTP_NEED_FLOW_CONTROL.

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ISOTP_MAX_PAYLOAD 256

typedef enum {
    ISOTP_IN_PROGRESS,        // frame consumed, waiting for more
    ISOTP_NEED_FLOW_CONTROL,  // First Frame seen - caller must send FC, then continue
    ISOTP_DONE,               // full message reassembled (see buf/len)
    ISOTP_ERROR,              // protocol error / overflow / bad sequence
} isotp_status_t;

typedef struct {
    uint8_t  buf[ISOTP_MAX_PAYLOAD];
    size_t   len;             // bytes valid in buf (the reassembled message)
    size_t   expected;        // total expected length (from First Frame)
    uint8_t  next_seq;        // expected next consecutive-frame sequence number
    bool     active;          // mid multi-frame reassembly
} isotp_rx_t;

void isotp_rx_reset(isotp_rx_t *rx);

// Feed one received CAN data field (the up-to-8 payload bytes, length `dlc`).
// Updates *rx and returns the current status.
isotp_status_t isotp_rx_push(isotp_rx_t *rx, const uint8_t *data, uint8_t dlc);

// Build the 8-byte Flow Control "Clear To Send" frame (FS=0, BS=0, STmin=0).
// out must hold 8 bytes; the frame is zero-padded.
void isotp_make_flow_control(uint8_t out[8]);

#ifdef __cplusplus
}
#endif
