// port_obd_transport_factory.cpp - returns the singleton transport for this
// build. The concrete state lives as file-static singletons inside the SPP/BLE
// port TUs, so the handle is opaque; we only need a stable non-null token for
// ELM327 builds (and null when no byte-stream transport is compiled, e.g. CAN).

#if defined(OBD_LINK_ELM327)

#include "hal_obd_transport.h"

namespace {
// Opaque token - the SPP/BLE ports ignore the pointer and use their own
// file-static singleton state. We just need a stable non-null address.
int g_transport_token;
}  // namespace

extern "C" hal_obd_transport_t *hal_obd_transport_default(void) {
    return reinterpret_cast<hal_obd_transport_t *>(&g_transport_token);
}

#endif  // OBD_LINK_ELM327
