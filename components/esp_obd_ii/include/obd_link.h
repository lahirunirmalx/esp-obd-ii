// obd_link.h - abstract OBD "link": turns a (mode,pid) request into response
// bytes. Two implementations share this vtable - elm327_link (ASCII over a
// byte-stream transport) and can_link (ISO-TP over TWAI). The decode layer
// (obd_pids / obd_dtc) sits above the link and is link-agnostic.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "hal_result.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    OBD_LINK_IDLE,     // no request outstanding
    OBD_LINK_BUSY,     // request in flight, keep polling
    OBD_LINK_SUCCESS,  // response bytes available in the poll out buffer
    OBD_LINK_NO_DATA,  // ECU has no data for this PID
    OBD_LINK_TIMEOUT,  // no (complete) response within the window
    OBD_LINK_ERROR,    // protocol / transport error
} obd_link_state_t;

typedef struct obd_link obd_link_t;

struct obd_link {
    // Bring the link up: ELM327 -> connect transport + AT init; CAN -> twai start.
    hal_result_t (*connect)(obd_link_t *self);
    bool         (*is_ready)(obd_link_t *self);
    void         (*disconnect)(obd_link_t *self);

    // Start a request. Mode is an OBD service (0x01, 0x03, 0x09, ...); pid is
    // ignored for modes that take none (e.g. 0x03). Only one in flight.
    hal_result_t (*request)(obd_link_t *self, uint8_t mode, uint8_t pid);

    // Non-blocking. On OBD_LINK_SUCCESS, *out_len bytes are written to out -
    // the positive-response payload starting at [mode|0x40, pid, data...].
    obd_link_state_t (*poll)(obd_link_t *self, uint8_t *out, size_t cap,
                             size_t *out_len);

    const char *name;
    void *ctx;
};

// Returns the link compiled into this build (selected by OBD_LINK_* macros),
// or NULL if none. Defined in obd.cpp.
obd_link_t *obd_link_active(void);

#ifdef __cplusplus
}
#endif
