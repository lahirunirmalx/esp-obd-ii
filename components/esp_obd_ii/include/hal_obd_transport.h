// hal_obd_transport.h - vendor-neutral byte-stream transport for ELM327 links.
//
// The ELM327 protocol is line-oriented ASCII over a stream. This interface
// hides whether that stream rides Bluetooth Classic SPP or BLE GATT - both
// concrete ports (components/port_esp_idf/port_obd_transport_*.cpp) present
// the same byte stream via an internal FreeRTOS stream buffer.
//
// Application / link code includes this header only; it never includes
// esp_spp_api.h / NimBLE headers.

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hal_result.h"

#ifdef __cplusplus
extern "C" {
#endif

// Opaque handle - the concrete type lives in the port translation unit.
typedef struct hal_obd_transport hal_obd_transport_t;

// Scan for and connect to the configured adapter. Blocks up to timeout_ms.
hal_result_t hal_obd_transport_open(hal_obd_transport_t *t, uint32_t timeout_ms);

bool hal_obd_transport_is_connected(const hal_obd_transport_t *t);

void hal_obd_transport_close(hal_obd_transport_t *t);

// Write raw bytes (an ELM327 command line, e.g. "010C\r"). All-or-nothing.
hal_result_t hal_obd_transport_write(hal_obd_transport_t *t,
                                     const uint8_t *buf, size_t len);

// Read up to cap bytes, waiting at most timeout_ms for the first byte.
// Returns number of bytes read (>=0), or a negative hal_result_t on error.
int hal_obd_transport_read(hal_obd_transport_t *t,
                           uint8_t *buf, size_t cap, uint32_t timeout_ms);

// Returns the singleton transport selected at build time (SPP or BLE).
// Null if this build has no ELM327 transport compiled in.
hal_obd_transport_t *hal_obd_transport_default(void);

#ifdef __cplusplus
}
#endif
