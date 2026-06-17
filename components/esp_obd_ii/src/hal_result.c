#include "hal_result.h"

const char *hal_result_name(hal_result_t r) {
    switch (r) {
        case HAL_OK:              return "OK";
        case HAL_ERR_INVALID_ARG: return "INVALID_ARG";
        case HAL_ERR_NO_MEM:      return "NO_MEM";
        case HAL_ERR_TIMEOUT:     return "TIMEOUT";
        case HAL_ERR_NOT_FOUND:   return "NOT_FOUND";
        case HAL_ERR_BUSY:        return "BUSY";
        case HAL_ERR_HW_FAULT:    return "HW_FAULT";
        case HAL_ERR_UNSUPPORTED: return "UNSUPPORTED";
        case HAL_ERR_INTERNAL:    return "INTERNAL";
        default:                  return "UNKNOWN";
    }
}
