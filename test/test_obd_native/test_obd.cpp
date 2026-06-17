// Host unit tests for the pure OBD logic: PID decode, DTC decode, ISO-TP
// reassembly, and ELM327 response parsing. Run with: pio test -e native

#include <math.h>
#include <string.h>

#include <unity.h>

#include "elm327_parse.h"
#include "isotp.h"
#include "obd_dtc.h"
#include "obd_pids.h"

void setUp(void) {}
void tearDown(void) {}

// ---- PID decoders ----------------------------------------------------------

static void test_pid_rpm(void) {
    // 41 0C 1A F8 -> ((0x1A*256)+0xF8)/4 = 1726 rpm
    uint8_t data[] = { 0x1A, 0xF8 };
    float v = 0;
    TEST_ASSERT_EQUAL_INT(1, obd_pid_decode(OBD_PID_ENGINE_RPM, data, 2, &v));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1726.0f, v);
}

static void test_pid_speed_and_coolant(void) {
    uint8_t speed[] = { 0x40 };           // 64 km/h
    uint8_t cool[]  = { 0x5A };           // 0x5A-40 = 50 degC
    float v = 0;
    TEST_ASSERT_EQUAL_INT(1, obd_pid_decode(OBD_PID_VEHICLE_SPEED, speed, 1, &v));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 64.0f, v);
    TEST_ASSERT_EQUAL_INT(1, obd_pid_decode(OBD_PID_COOLANT_TEMP, cool, 1, &v));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, v);
}

static void test_pid_short_buffer_rejected(void) {
    uint8_t data[] = { 0x1A };            // RPM needs 2 bytes
    float v = 0;
    TEST_ASSERT_EQUAL_INT(0, obd_pid_decode(OBD_PID_ENGINE_RPM, data, 1, &v));
}

static int g_supported_count;
static void count_cb(uint8_t, void *) { g_supported_count++; }

static void test_supported_bitmap(void) {
    // bytes 0xBE 0x1F 0xA8 0x13: count the set bits = supported PID count
    uint8_t bm[] = { 0xBE, 0x1F, 0xA8, 0x13 };
    g_supported_count = 0;
    obd_supported_foreach(0x01, bm, count_cb, nullptr);
    int expect = 0;
    for (int i = 0; i < 4; ++i) for (int b = 0; b < 8; ++b) if (bm[i] & (1 << b)) expect++;
    TEST_ASSERT_EQUAL_INT(expect, g_supported_count);
}

// ---- DTC decode ------------------------------------------------------------

static void test_dtc_decode_one(void) {
    char s[OBD_DTC_STR_LEN];
    obd_dtc_decode_one(0x01, 0x33, s);    // P0133
    TEST_ASSERT_EQUAL_STRING("P0133", s);
    obd_dtc_decode_one(0xD1, 0x23, s);    // U1123 (top bits 0b11 = U, next 0b01 = 1)
    TEST_ASSERT_EQUAL_STRING("U1123", s);
}

static void test_dtc_list_skips_padding(void) {
    // [P0301][C0000-pad][U0420]
    uint8_t payload[] = { 0x03, 0x01, 0x00, 0x00, 0xC4, 0x20 };
    char codes[8][OBD_DTC_STR_LEN];
    int n = obd_dtc_decode_list(payload, sizeof(payload), codes, 8);
    TEST_ASSERT_EQUAL_INT(2, n);
    TEST_ASSERT_EQUAL_STRING("P0301", codes[0]);
    TEST_ASSERT_EQUAL_STRING("U0420", codes[1]);
}

// ---- ISO-TP ----------------------------------------------------------------

static void test_isotp_single_frame(void) {
    isotp_rx_t rx; isotp_rx_reset(&rx);
    // SF, len 4: 41 0C 1A F8
    uint8_t f[] = { 0x04, 0x41, 0x0C, 0x1A, 0xF8 };
    TEST_ASSERT_EQUAL_INT(ISOTP_DONE, isotp_rx_push(&rx, f, 5));
    TEST_ASSERT_EQUAL_INT(4, (int)rx.len);
    TEST_ASSERT_EQUAL_HEX8(0x41, rx.buf[0]);
    TEST_ASSERT_EQUAL_HEX8(0xF8, rx.buf[3]);
}

static void test_isotp_multi_frame(void) {
    isotp_rx_t rx; isotp_rx_reset(&rx);
    // FF: total length 10, first 6 data bytes
    uint8_t ff[] = { 0x10, 0x0A, 0x49, 0x02, 0x01, 0x31, 0x32, 0x33 };
    TEST_ASSERT_EQUAL_INT(ISOTP_NEED_FLOW_CONTROL, isotp_rx_push(&rx, ff, 8));
    // CF seq 1: remaining 4 bytes
    uint8_t cf[] = { 0x21, 0x34, 0x35, 0x36, 0x37, 0x00, 0x00, 0x00 };
    TEST_ASSERT_EQUAL_INT(ISOTP_DONE, isotp_rx_push(&rx, cf, 8));
    TEST_ASSERT_EQUAL_INT(10, (int)rx.len);
    TEST_ASSERT_EQUAL_HEX8(0x49, rx.buf[0]);
    TEST_ASSERT_EQUAL_HEX8(0x37, rx.buf[9]);
}

static void test_isotp_bad_sequence(void) {
    isotp_rx_t rx; isotp_rx_reset(&rx);
    uint8_t ff[] = { 0x10, 0x0A, 0x49, 0x02, 0x01, 0x31, 0x32, 0x33 };
    isotp_rx_push(&rx, ff, 8);
    uint8_t cf_bad[] = { 0x22, 0x34, 0x35, 0x36, 0x37, 0x00, 0x00, 0x00 };  // wrong seq
    TEST_ASSERT_EQUAL_INT(ISOTP_ERROR, isotp_rx_push(&rx, cf_bad, 8));
}

static void test_isotp_flow_control_frame(void) {
    uint8_t fc[8];
    isotp_make_flow_control(fc);
    TEST_ASSERT_EQUAL_HEX8(0x30, fc[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, fc[1]);
}

// ---- ELM327 parsing --------------------------------------------------------

static void test_elm_parse_with_spaces(void) {
    uint8_t out[8]; size_t n = 0;
    elm_resp_status_t s = elm327_parse("41 0C 1A F8\r\r>", out, sizeof(out), &n);
    TEST_ASSERT_EQUAL_INT(ELM_RESP_OK, s);
    TEST_ASSERT_EQUAL_INT(4, (int)n);
    TEST_ASSERT_EQUAL_HEX8(0x41, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0xF8, out[3]);
}

static void test_elm_parse_no_spaces(void) {
    uint8_t out[8]; size_t n = 0;
    elm_resp_status_t s = elm327_parse("410C1AF8\r>", out, sizeof(out), &n);
    TEST_ASSERT_EQUAL_INT(ELM_RESP_OK, s);
    TEST_ASSERT_EQUAL_INT(4, (int)n);
    TEST_ASSERT_EQUAL_HEX8(0x1A, out[2]);
}

static void test_elm_parse_no_data(void) {
    uint8_t out[8]; size_t n = 0;
    TEST_ASSERT_EQUAL_INT(ELM_RESP_NO_DATA, elm327_parse("NO DATA\r>", out, sizeof(out), &n));
}

static void test_elm_parse_searching_then_data(void) {
    uint8_t out[8]; size_t n = 0;
    // SEARCHING line must be ignored; data line parsed.
    elm_resp_status_t s = elm327_parse("SEARCHING...\r41 0D 28\r>", out, sizeof(out), &n);
    TEST_ASSERT_EQUAL_INT(ELM_RESP_OK, s);
    TEST_ASSERT_EQUAL_INT(3, (int)n);
    TEST_ASSERT_EQUAL_HEX8(0x28, out[2]);
}

static void test_elm_parse_error(void) {
    uint8_t out[8]; size_t n = 0;
    TEST_ASSERT_EQUAL_INT(ELM_RESP_ERROR, elm327_parse("UNABLE TO CONNECT\r>", out, sizeof(out), &n));
}

static void test_elm_has_prompt(void) {
    TEST_ASSERT_EQUAL_INT(1, elm327_has_prompt("41 0C 1A F8\r>"));
    TEST_ASSERT_EQUAL_INT(0, elm327_has_prompt("41 0C 1A"));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_pid_rpm);
    RUN_TEST(test_pid_speed_and_coolant);
    RUN_TEST(test_pid_short_buffer_rejected);
    RUN_TEST(test_supported_bitmap);
    RUN_TEST(test_dtc_decode_one);
    RUN_TEST(test_dtc_list_skips_padding);
    RUN_TEST(test_isotp_single_frame);
    RUN_TEST(test_isotp_multi_frame);
    RUN_TEST(test_isotp_bad_sequence);
    RUN_TEST(test_isotp_flow_control_frame);
    RUN_TEST(test_elm_parse_with_spaces);
    RUN_TEST(test_elm_parse_no_spaces);
    RUN_TEST(test_elm_parse_no_data);
    RUN_TEST(test_elm_parse_searching_then_data);
    RUN_TEST(test_elm_parse_error);
    RUN_TEST(test_elm_has_prompt);
    return UNITY_END();
}
