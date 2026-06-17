// obd_pids.cpp - pure Mode 01 decoders + supported-PID bitmap walker.
// No ESP-IDF / HAL includes: compiled for both target and host tests.

#include "obd_pids.h"

namespace {

// Standard SAE J1979 formulas. data[0]=A, data[1]=B, ...
float dec_load(const uint8_t *d, size_t)        { return d[0] * 100.0f / 255.0f; }   // %
float dec_coolant(const uint8_t *d, size_t)      { return (float)d[0] - 40.0f; }       // degC
float dec_fuel_press(const uint8_t *d, size_t)   { return d[0] * 3.0f; }               // kPa
float dec_map(const uint8_t *d, size_t)          { return (float)d[0]; }               // kPa
float dec_rpm(const uint8_t *d, size_t)          { return ((d[0] * 256.0f) + d[1]) / 4.0f; }  // rpm
float dec_speed(const uint8_t *d, size_t)        { return (float)d[0]; }               // km/h
float dec_timing(const uint8_t *d, size_t)       { return (d[0] / 2.0f) - 64.0f; }     // deg BTDC
float dec_intake_temp(const uint8_t *d, size_t)  { return (float)d[0] - 40.0f; }       // degC
float dec_maf(const uint8_t *d, size_t)          { return ((d[0] * 256.0f) + d[1]) / 100.0f; } // g/s
float dec_throttle(const uint8_t *d, size_t)     { return d[0] * 100.0f / 255.0f; }    // %
float dec_runtime(const uint8_t *d, size_t)      { return (d[0] * 256.0f) + d[1]; }    // s
float dec_fuel_level(const uint8_t *d, size_t)   { return d[0] * 100.0f / 255.0f; }    // %
float dec_ctrl_v(const uint8_t *d, size_t)       { return ((d[0] * 256.0f) + d[1]) / 1000.0f; } // V
float dec_ambient(const uint8_t *d, size_t)      { return (float)d[0] - 40.0f; }       // degC
float dec_oil_temp(const uint8_t *d, size_t)     { return (float)d[0] - 40.0f; }       // degC

const obd_pid_def_t kTable[] = {
    { OBD_PID_ENGINE_LOAD,    1, dec_load,        "engine_load",     "%"    },
    { OBD_PID_COOLANT_TEMP,   1, dec_coolant,     "coolant_temp",    "degC" },
    { OBD_PID_FUEL_PRESSURE,  1, dec_fuel_press,  "fuel_pressure",   "kPa"  },
    { OBD_PID_INTAKE_MAP,     1, dec_map,         "intake_map",      "kPa"  },
    { OBD_PID_ENGINE_RPM,     2, dec_rpm,         "rpm",             "rpm"  },
    { OBD_PID_VEHICLE_SPEED,  1, dec_speed,       "speed",           "km/h" },
    { OBD_PID_TIMING_ADVANCE, 1, dec_timing,      "timing_advance",  "deg"  },
    { OBD_PID_INTAKE_TEMP,    1, dec_intake_temp, "intake_temp",     "degC" },
    { OBD_PID_MAF_RATE,       2, dec_maf,         "maf",             "g/s"  },
    { OBD_PID_THROTTLE_POS,   1, dec_throttle,    "throttle",        "%"    },
    { OBD_PID_RUN_TIME,       2, dec_runtime,     "run_time",        "s"    },
    { OBD_PID_FUEL_LEVEL,     1, dec_fuel_level,  "fuel_level",      "%"    },
    { OBD_PID_CTRL_MODULE_V,  2, dec_ctrl_v,      "module_voltage",  "V"    },
    { OBD_PID_AMBIENT_TEMP,   1, dec_ambient,     "ambient_temp",    "degC" },
    { OBD_PID_OIL_TEMP,       1, dec_oil_temp,    "oil_temp",        "degC" },
};
constexpr size_t kTableLen = sizeof(kTable) / sizeof(kTable[0]);

}  // namespace

const obd_pid_def_t *obd_pid_lookup(uint8_t pid) {
    for (size_t i = 0; i < kTableLen; ++i) {
        if (kTable[i].pid == pid) return &kTable[i];
    }
    return nullptr;
}

int obd_pid_decode(uint8_t pid, const uint8_t *data, size_t len, float *out) {
    const obd_pid_def_t *def = obd_pid_lookup(pid);
    if (def == nullptr || out == nullptr) return 0;
    if (data == nullptr || len < def->n_bytes) return 0;
    *out = def->decode(data, len);
    return 1;
}

void obd_supported_foreach(uint8_t base, const uint8_t *bitmap4,
                           void (*cb)(uint8_t, void *), void *user) {
    if (bitmap4 == nullptr || cb == nullptr) return;
    // bit 31 (MSB of byte0) corresponds to `base`; bit 0 of byte3 to base+31.
    for (int i = 0; i < 32; ++i) {
        int byte = i / 8;
        int bit  = 7 - (i % 8);
        if (bitmap4[byte] & (1u << bit)) {
            cb((uint8_t)(base + i), user);
        }
    }
}
