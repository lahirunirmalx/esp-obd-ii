// elm327_parse.h - pure parsing of ELM327 ASCII responses. No HAL/IDF deps.

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ELM_RESP_OK,         // hex bytes extracted into out/out_len
    ELM_RESP_NO_DATA,    // ECU replied "NO DATA"
    ELM_RESP_SEARCHING,  // still "SEARCHING..." - retry/wait
    ELM_RESP_ERROR,      // "?", "UNABLE TO CONNECT", "STOPPED", "BUS ERROR", etc.
    ELM_RESP_EMPTY,      // no hex content found (e.g. bare prompt)
} elm_resp_status_t;

// Parse a full ELM327 response chunk (may contain echo, CR/LF, spaces, the
// '>' prompt, and status words). Extracts the hex data bytes into out.
// Returns the classification; *out_len holds the byte count when ELM_RESP_OK.
elm_resp_status_t elm327_parse(const char *resp, uint8_t *out, size_t cap,
                               size_t *out_len);

// Returns nonzero once a response chunk contains the ELM327 ready prompt '>',
// i.e. the command has fully completed. Used by the link to know when to parse.
int elm327_has_prompt(const char *resp);

#ifdef __cplusplus
}
#endif
