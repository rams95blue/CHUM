/* mock_kb.c - simulated RY5088 keyboard implementing hidio.h, for host-side tests.
 * Rejects packets with a bad checksum, emulates GET/SET semantics as seen in the vendor driver. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "../src/hidio.h"
#include "../src/ry.h"
#include "../src/x98he_matrix.h"

struct hid_dev { int dummy; };
static struct hid_dev DEV;
static uint8_t last_cmd[64];
static uint8_t mag8[256][128];
static uint16_t mag16[256][128];
static uint8_t km[4][4][512];
static uint8_t led[8] = { 0x07, 4, 1, 3, 0x07, 255, 0, 0 };
static uint8_t rate = 0, profile = 0, debounce = 5, kbopt[6] = { 0x09, 0, 0, 0, 0, 0 };
static uint8_t stream = 0;
int mock_bad_checksums = 0, mock_sets = 0, mock_gets = 0, mock_device_id = 2964;
static uint8_t pending_mag_buf[256][512];

static int cs_ok(const uint8_t *p, int bit8) {
    unsigned s = 0;
    if (bit8) { for (int i = 0; i < 8; i++) s += p[i]; return p[8] == (uint8_t)(0xFF - (s & 0xFF)); }
    for (int i = 0; i < 7; i++) s += p[i];
    return p[7] == (uint8_t)(0xFF - (s & 0xFF));
}

void mock_reset(void) {
    for (int l = 0; l < 4; l++) for (int s = 0; s < 4; s++) memcpy(km[l][s], X98HE_MATRIX, 512);
    for (int i = 0; i < 128; i++) {
        int real = X98HE_MATRIX[i * 4 + 2] || X98HE_MATRIX[i * 4];
        mag16[0][i] = real ? 200 : 0; mag16[1][i] = real ? 280 : 0;
        mag16[2][i] = real ? 30 : 0;  mag16[3][i] = real ? 30 : 0; mag16[6][i] = real ? 30 : 0;
        mag8[7][i] = 0; mag8[252][i] = real ? 1 : 0; mag8[251][i] = real ? 30 : 0;
    }
}

int hid_enum(uint16_t vid, hid_info *out, int max) {
    if (max < 2) return 0;
    memset(out, 0, sizeof(hid_info) * 2);
    wcscpy(out[0].path, L"mock#mi_02"); out[0].vid = 0x3151; out[0].pid = 0x5029; out[0].iface = 2;
    out[0].usage_page = 0xFFFF; out[0].usage = 2; out[0].feat_len = 65; out[0].in_len = 0;
    wcscpy(out[1].path, L"mock#mi_01"); out[1].vid = 0x3151; out[1].pid = 0x5029; out[1].iface = 1;
    out[1].usage_page = 0xFFFF; out[1].usage = 1; out[1].in_len = 64;
    return 2;
}
hid_dev *hid_open_path(const wchar_t *p) { (void)p; return &DEV; }
void hid_close(hid_dev *d) { (void)d; }
void hid_sleep_ms(int ms) { (void)ms; }
static uint32_t T = 0;
uint32_t hid_ticks_ms(void) { return T += 50; }
const char *hid_last_error(void) { return "mock"; }
int hid_read_timeout(hid_dev *d, uint8_t *b, int n, int t) { (void)d; (void)b; (void)n; (void)t; return 0; }

int hid_set_feature(hid_dev *d, uint8_t rid, const uint8_t *p, int len) {
    (void)d;
    if (rid != 0 || len != 64) { printf("MOCK: bad report id/len %d/%d\n", rid, len); return 0; }
    int bit8 = p[0] == CMD_SET_LEDPARAM;
    if (!cs_ok(p, bit8)) { mock_bad_checksums++; printf("MOCK: BAD CHECKSUM cmd %02X\n", p[0]); return 0; }
    memcpy(last_cmd, p, 64);
    switch (p[0]) {
    case CMD_SET_REPORT: rate = p[2]; mock_sets++; break;
    case CMD_SET_PROFILE: profile = p[1]; mock_sets++; break;
    case CMD_SET_DEBOUNCE: debounce = p[1]; mock_sets++; break;
    case CMD_SET_KBOPTION: memcpy(kbopt, p, 6); mock_sets++; break;
    case CMD_SET_LEDPARAM: memcpy(led, p, 8); mock_sets++; break;
    case CMD_SET_MAGNETISM_REPORT: stream = p[1]; mock_sets++; break;
    case CMD_SET_KEYMATRIX:
        mock_sets++;
        if (p[2] == 0xFF) { int ch = p[3], ln = p[4]; memcpy(km[p[1]][p[6]] + ch * 56, p + 8, (size_t)ln); }
        else memcpy(km[p[1]][p[6]] + p[2] * 4, p + 8, 4);
        break;
    case CMD_SET_MULTI_MAGNETISM: {
        mock_sets++;
        int op = p[1];
        if (p[2] == 1) {
            int bpk = (op == 7 || op == 5 || op == 9 || op == 251 || op == 252) ? 1 : 2;
            memcpy(pending_mag_buf[op] + p[3] * 56, p + 8, 56);
            int nch = (128 * bpk + 55) / 56;
            if (p[3] == nch - 1) {
                for (int i = 0; i < 128; i++) {
                    if (bpk == 1) mag8[op][i] = pending_mag_buf[op][i];
                    else mag16[op][i] = (uint16_t)(pending_mag_buf[op][2 * i] | (pending_mag_buf[op][2 * i + 1] << 8));
                }
            }
        } else {
            int pos = p[3];
            if (op == 7 || op == 252 || op == 251 || op == 5) mag8[op][pos] = p[8];
            else mag16[op][pos] = (uint16_t)(p[8] | (p[9] << 8));
        }
        break; }
    default: break;
    }
    return 1;
}

int hid_get_feature(hid_dev *d, uint8_t rid, uint8_t *r, int len) {
    (void)d; (void)rid;
    mock_gets++;
    memset(r, 0, (size_t)len);
    const uint8_t *q = last_cmd;
    switch (q[0]) {
    case CMD_GET_USB_VERSION: r[0] = 0x8F; r[1] = (uint8_t)mock_device_id; r[2] = (uint8_t)(mock_device_id >> 8); r[7] = 0x02; r[8] = 0x05; break;
    case CMD_GET_RF_VERSION: r[0] = 0x80; break;
    case CMD_GET_FEATURE_LIST: r[0] = 0xE6; r[1] = 0xAA; r[2] = 0; break;
    case CMD_GET_REPORT: r[0] = 0x83; r[2] = rate; break;
    case CMD_GET_PROFILE: r[0] = 0x84; r[1] = profile; break;
    case CMD_GET_DEBOUNCE: r[0] = 0x86; r[1] = debounce; break;
    case CMD_GET_KBOPTION: memcpy(r, kbopt, 6); r[0] = 0x89; break;
    case CMD_GET_SLEEPTIME: r[0] = 0x91; r[8] = 120; r[10] = 120; break;
    case CMD_GET_LEDPARAM: memcpy(r, led, 8); r[0] = 0x87; break;
    case CMD_GET_KEYMATRIX: memcpy(r, km[q[1]][q[4]] + q[3] * 64, 64); break;
    case CMD_GET_FN: break;
    case CMD_GET_MULTI_MAGNETISM: {
        int op = q[1], ch = q[3];
        int bpk = (op == 7 || op == 5 || op == 9 || op == 251 || op == 252) ? 1 : 2;
        for (int i = 0; i < 64; i++) {
            int byte = ch * 64 + i;
            if (bpk == 1) { if (byte < 128) r[i] = mag8[op][byte]; }
            else { int k = byte / 2; if (k < 128) r[i] = (byte & 1) ? (uint8_t)(mag16[op][k] >> 8) : (uint8_t)mag16[op][k]; }
        }
        break; }
    default: break;
    }
    return 1;
}

uint8_t mock_led(int i) { return led[i]; }
uint8_t mock_mode(int pos) { return mag8[7][pos]; }
uint16_t mock_mag16(int op, int pos) { return mag16[op][pos]; }
uint8_t mock_rate(void) { return rate; }
uint8_t mock_stream(void) { return stream; }
const uint8_t *mock_km(int l, int s) { return km[l][s]; }
