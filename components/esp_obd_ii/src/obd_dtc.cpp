// obd_dtc.cpp - pure DTC decoding. No ESP-IDF / HAL includes.

#include "obd_dtc.h"

#include <stdio.h>

void obd_dtc_decode_one(uint8_t b0, uint8_t b1, char out[OBD_DTC_STR_LEN]) {
    static const char kFamily[4] = { 'P', 'C', 'B', 'U' };
    char family = kFamily[(b0 >> 6) & 0x03];
    unsigned d1 = (b0 >> 4) & 0x03;   // first digit 0..3
    unsigned d2 = b0 & 0x0F;          // hex
    unsigned d3 = (b1 >> 4) & 0x0F;   // hex
    unsigned d4 = b1 & 0x0F;          // hex
    snprintf(out, OBD_DTC_STR_LEN, "%c%01X%01X%01X%01X", family, d1, d2, d3, d4);
}

int obd_dtc_decode_list(const uint8_t *payload, size_t len,
                        char out[][OBD_DTC_STR_LEN], size_t max) {
    if (payload == nullptr || out == nullptr) return 0;
    int count = 0;
    for (size_t i = 0; i + 1 < len && (size_t)count < max; i += 2) {
        uint8_t b0 = payload[i];
        uint8_t b1 = payload[i + 1];
        if (b0 == 0 && b1 == 0) continue;   // padding / empty slot
        obd_dtc_decode_one(b0, b1, out[count]);
        ++count;
    }
    return count;
}
