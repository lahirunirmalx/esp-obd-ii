// elm327_parse.cpp - pure ELM327 response parsing. No ESP-IDF / HAL includes.

#include "elm327_parse.h"

#include <ctype.h>
#include <string.h>

namespace {

bool contains(const char *hay, const char *needle) {
    return strstr(hay, needle) != nullptr;
}

int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

}  // namespace

int elm327_has_prompt(const char *resp) {
    return (resp != nullptr && strchr(resp, '>') != nullptr) ? 1 : 0;
}

elm_resp_status_t elm327_parse(const char *resp, uint8_t *out, size_t cap,
                               size_t *out_len) {
    if (out_len) *out_len = 0;
    if (resp == nullptr || out == nullptr) return ELM_RESP_ERROR;

    // Uppercase copy for keyword matching (bounded).
    char up[256];
    size_t n = 0;
    for (; resp[n] != '\0' && n < sizeof(up) - 1; ++n) {
        up[n] = (char)toupper((unsigned char)resp[n]);
    }
    up[n] = '\0';

    if (contains(up, "NO DATA")) return ELM_RESP_NO_DATA;
    if (contains(up, "UNABLE TO CONNECT") || contains(up, "STOPPED") ||
        contains(up, "BUS") || contains(up, "ERROR") || contains(up, "?")) {
        return ELM_RESP_ERROR;
    }

    bool searching = contains(up, "SEARCHING");

    // Extract hex nibbles from the original response, skipping any line that
    // is purely status text. We collect 0-9 A-F a-f into a nibble stream.
    // (echo and headers are disabled by the init sequence, so what's left is
    //  the data line.)
    uint8_t nibbles[512];
    size_t nib_count = 0;

    // Walk line by line; ignore lines that contain "SEARCHING".
    const char *p = resp;
    while (*p != '\0' && nib_count < sizeof(nibbles)) {
        // find end of line
        const char *eol = p;
        while (*eol != '\0' && *eol != '\r' && *eol != '\n') ++eol;

        // does this line look like status text? (cheap check: any alpha that
        // is not a hex digit makes it non-data, e.g. SEARCHING)
        bool data_line = true;
        for (const char *q = p; q < eol; ++q) {
            if (isalpha((unsigned char)*q) && hex_val(*q) < 0) { data_line = false; break; }
        }
        if (data_line) {
            for (const char *q = p; q < eol && nib_count < sizeof(nibbles); ++q) {
                int v = hex_val(*q);
                if (v >= 0) nibbles[nib_count++] = (uint8_t)v;
            }
        }

        p = (*eol == '\0') ? eol : eol + 1;
    }

    size_t bytes = nib_count / 2;  // drop a trailing odd nibble if malformed
    if (bytes == 0) return searching ? ELM_RESP_SEARCHING : ELM_RESP_EMPTY;

    if (bytes > cap) bytes = cap;
    for (size_t i = 0; i < bytes; ++i) {
        out[i] = (uint8_t)((nibbles[2 * i] << 4) | nibbles[2 * i + 1]);
    }
    if (out_len) *out_len = bytes;
    return ELM_RESP_OK;
}
