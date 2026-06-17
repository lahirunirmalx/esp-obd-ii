// isotp.cpp - pure ISO-TP receive reassembly. No ESP-IDF / HAL includes.

#include "isotp.h"

#include <string.h>

namespace {
constexpr uint8_t PCI_SF = 0x0;  // Single Frame
constexpr uint8_t PCI_FF = 0x1;  // First Frame
constexpr uint8_t PCI_CF = 0x2;  // Consecutive Frame
}  // namespace

void isotp_rx_reset(isotp_rx_t *rx) {
    if (rx == nullptr) return;
    memset(rx, 0, sizeof(*rx));
}

isotp_status_t isotp_rx_push(isotp_rx_t *rx, const uint8_t *data, uint8_t dlc) {
    if (rx == nullptr || data == nullptr || dlc == 0) return ISOTP_ERROR;

    uint8_t pci = (data[0] >> 4) & 0x0F;

    switch (pci) {
        case PCI_SF: {
            uint8_t n = data[0] & 0x0F;   // SF length is a nibble (0..7 valid)
            if (n == 0 || n > 7 || n + 1 > dlc) return ISOTP_ERROR;
            memcpy(rx->buf, &data[1], n);
            rx->len = n;
            rx->active = false;
            return ISOTP_DONE;
        }
        case PCI_FF: {
            if (dlc < 2) return ISOTP_ERROR;
            size_t total = ((size_t)(data[0] & 0x0F) << 8) | data[1];
            if (total < 8 || total > ISOTP_MAX_PAYLOAD) return ISOTP_ERROR;
            size_t first = (dlc >= 8) ? 6 : (size_t)(dlc - 2);
            memcpy(rx->buf, &data[2], first);
            rx->len = first;
            rx->expected = total;
            rx->next_seq = 1;
            rx->active = true;
            return ISOTP_NEED_FLOW_CONTROL;
        }
        case PCI_CF: {
            if (!rx->active) return ISOTP_ERROR;
            uint8_t seq = data[0] & 0x0F;
            if (seq != (rx->next_seq & 0x0F)) return ISOTP_ERROR;
            size_t avail = (size_t)(dlc - 1);
            size_t remaining = rx->expected - rx->len;
            size_t take = (avail < remaining) ? avail : remaining;
            if (rx->len + take > ISOTP_MAX_PAYLOAD) return ISOTP_ERROR;
            memcpy(&rx->buf[rx->len], &data[1], take);
            rx->len += take;
            rx->next_seq++;
            if (rx->len >= rx->expected) {
                rx->active = false;
                return ISOTP_DONE;
            }
            return ISOTP_IN_PROGRESS;
        }
        default:
            return ISOTP_ERROR;  // Flow Control or unknown - not expected on RX
    }
}

void isotp_make_flow_control(uint8_t out[8]) {
    memset(out, 0, 8);
    out[0] = 0x30;  // FC, FlowStatus=0 (Continue To Send)
    out[1] = 0x00;  // Block Size = 0 (send all)
    out[2] = 0x00;  // STmin = 0
}
