/* ry.c - RY5088 magnetic keyboard protocol implementation (see ry.h for framing notes). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "ry.h"
#include "x98he_matrix.h"

/* ------------------------------------------------------------------ models */
#include "models_db.h"

int ry_catalogue_count(void) { return (int)(sizeof RY_DB / sizeof RY_DB[0]); }

int ry_find_model(uint32_t id, ry_model *m) {
    memset(m, 0, sizeof *m);
    m->id = id; m->dazzle_flag = 8; m->normal_flag = 7; m->has_switch_type = 1;
    snprintf(m->name, sizeof m->name, "Unknown RY5088 board (id %lu)", (unsigned long)id);
    int lo = 0, hi = ry_catalogue_count() - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (RY_DB[mid].id == id) {
            const ry_dbent *e = &RY_DB[mid];
            m->known = 1; m->fam = e->fam; m->flags = e->flags;
            if (e->led_b) { m->dazzle_flag = 7; m->normal_flag = 8; }
            snprintf(m->name, sizeof m->name, "%s (%s)", e->model, e->company[0] ? e->company : "?");
            if (id == 2964) m->default_matrix = X98HE_MATRIX;
            return 1;
        }
        if (RY_DB[mid].id < id) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}

int ry_can(const struct ry_ctx_s *c, int cap, const char **why) {
    static const char *w;
    const ry_model *m = c->model;
    w = NULL;
    if (m->fam == 'Y') w = "this board uses the YC500 chip protocol - CHUM can read it but will not write to it";
    else if (cap == CAP_LIGHT && (m->flags & DBF_NOLIGHT)) w = "the vendor uses custom lighting code for this model";
    else if (cap == CAP_RATE && (m->flags & DBF_NORATE)) w = "the vendor uses a custom polling-rate command for this model";
    else if (cap == CAP_TOPDZ && m->fam == 'T') w = "this model stores the top dead zone in a different format";
    else if (cap == CAP_TOPDZ && !c->top_dz) w = "this firmware does not report top dead-zone support";
    if (why) *why = w;
    return w == NULL;
}

/* ------------------------------------------------------------------ core */
void ry_init(ry_ctx *c, hid_dev *d, ry_logfn log, void *logctx) {
    memset(c, 0, sizeof *c);
    c->dev = d; c->log = log; c->logctx = logctx;
    c->send_delay_ms = 10; c->read_delay_ms = 10;
    c->step = 100;
    ry_find_model(0, &c->model_buf); c->model = &c->model_buf;
}

void ry_logf(ry_ctx *c, const char *fmt, ...) {
    char buf[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    if (c && c->log) c->log(c->logctx, buf); else { fputs(buf, stdout); fputc('\n', stdout); }
}

void ry_hex(char *dst, size_t dstsz, const uint8_t *p, int n) {
    size_t o = 0;
    for (int i = 0; i < n && o + 3 < dstsz; i++) o += (size_t)snprintf(dst + o, dstsz - o, "%02X", p[i]);
    if (o < dstsz) dst[o] = 0;
}

static void ry_hexdump(ry_ctx *c, const char *tag, const uint8_t *p, int n) {
    char h[64 * 3 + 8]; size_t o = 0;
    while (n > 1 && p[n - 1] == 0) n--;  /* trim trailing zeros for readability */
    for (int i = 0; i < n && o + 4 < sizeof h; i++) o += (size_t)snprintf(h + o, sizeof h - o, "%02X ", p[i]);
    h[o] = 0;
    ry_logf(c, "%s %s", tag, h);
}

int ry_encode(uint8_t out[64], const uint8_t *cmd, int n, int bit8) {
    if (n > 64) return 0;
    memset(out, 0, 64);
    memcpy(out, cmd, (size_t)n);
    unsigned s = 0;
    if (bit8) { for (int i = 0; i < 8; i++) s += out[i]; out[8] = (uint8_t)(0xFF - (s & 0xFF)); }
    else      { for (int i = 0; i < 7; i++) s += out[i]; out[7] = (uint8_t)(0xFF - (s & 0xFF)); }
    return 1;
}

void ry_settle(ry_ctx *c, int ms) { if (!c->dry_run) hid_sleep_ms(ms); }

/* is_write: 1 for SET commands (subject to dry-run), 0 for the request half of a GET */
int ry_send(ry_ctx *c, const uint8_t *cmd, int n, int bit8, int is_write) {
    uint8_t pkt[64];
    if (!ry_encode(pkt, cmd, n, bit8)) return 0;
    if (is_write && c->dry_run) { ry_hexdump(c, "  [dry-run] would send:", pkt, 64); return 1; }
    if (c->verbose) ry_hexdump(c, is_write ? "  SET >" : "  GET >", pkt, 64);
    if (!c->dev) { ry_logf(c, "  no device open"); return 0; }
    hid_sleep_ms(c->send_delay_ms);
    if (!hid_set_feature(c->dev, 0, pkt, 64)) { ry_logf(c, "  send failed: %s", hid_last_error()); return 0; }
    if (is_write) c->writes_done++;
    return 1;
}

int ry_query(ry_ctx *c, const uint8_t *cmd, int n, uint8_t resp[64]) {
    memset(resp, 0, 64);
    if (!ry_send(c, cmd, n, 0, 0)) return 0;
    hid_sleep_ms(c->read_delay_ms);
    if (!hid_get_feature(c->dev, 0, resp, 64)) { ry_logf(c, "  read failed: %s", hid_last_error()); return 0; }
    if (c->verbose) ry_hexdump(c, "  GET <", resp, 64);
    return 1;
}

static int set_and_settle(ry_ctx *c, const uint8_t *cmd, int n, int bit8, int settle) {
    if (!ry_send(c, cmd, n, bit8, 1)) return 0;
    ry_settle(c, settle);
    return 1;
}

/* ------------------------------------------------------------------ identity */
int ry_identify(ry_ctx *c) {
    uint8_t r[64], q[1] = { CMD_GET_USB_VERSION };
    int ok = 0;
    for (int tries = 0; tries < 3 && !ok; tries++) {
        if (ry_query(c, q, 1, r) && r[0] == CMD_GET_USB_VERSION) ok = 1;
        else hid_sleep_ms(300);
    }
    if (!ok) { ry_logf(c, "Device did not answer the identify command (0x8F)."); return 0; }
    c->dev_id = (uint32_t)r[1] | ((uint32_t)r[2] << 8) | ((uint32_t)r[3] << 16) | ((uint32_t)r[4] << 24);
    c->usb_ver = (uint16_t)(r[7] | (r[8] << 8));
    c->light_sync = r[11] == 1;
    ry_find_model(c->dev_id, &c->model_buf);
    c->model = &c->model_buf;

    uint16_t rf = 0; uint8_t q2[1] = { CMD_GET_RF_VERSION };
    if (ry_query(c, q2, 1, r) && r[0] == CMD_GET_RF_VERSION) rf = (uint16_t)(r[1] | (r[2] << 8));

    uint8_t q3[1] = { CMD_GET_FEATURE_LIST };
    c->feature_list_ok = 0;
    if (ry_query(c, q3, 1, r) && r[1] == 0xAA) { c->feature_list_ok = 1; memcpy(c->feature_list, r, 64); }

    if (c->feature_list_ok) {
        switch (c->feature_list[2]) { case 1: c->step = 200; break; case 2: c->step = 1000; break; default: c->step = 100; }
    } else {
        int v = rf ? rf : c->usb_ver;
        if (v == 0) c->step = 10;
        else if (v >= 768 && v < 1280) c->step = 100;
        else if (v >= 1280) c->step = 200;
        else c->step = 10;
    }
    /* top dead zone supported when rf>=0x400 or usb>=0x400 (vendor logic) */
    c->rf_ver = rf;
    c->top_dz = (rf >= 1024 || c->usb_ver >= 1024);
    return 1;
}

int ry_mm_to_units(ry_ctx *c, double mm) { return (int)lround(mm * c->step); }
double ry_units_to_mm(ry_ctx *c, int u) { return (double)u / (double)c->step; }

/* ------------------------------------------------------------------ simple settings */
static const int RATE_HZ[7] = { 8000, 4000, 2000, 1000, 500, 250, 125 };

int ry_get_report_rate(ry_ctx *c) {
    uint8_t r[64], q[1] = { CMD_GET_REPORT };
    if (!ry_query(c, q, 1, r)) return -1;
    return r[2] < 7 ? RATE_HZ[r[2]] : -1;
}
int ry_set_report_rate(ry_ctx *c, int hz) {
    int code = -1;
    for (int i = 0; i < 7; i++) if (RATE_HZ[i] == hz) code = i;
    if (code < 0) { ry_logf(c, "Unsupported rate %d (use 8000/4000/2000/1000/500/250/125).", hz); return 0; }
    uint8_t p[3] = { CMD_SET_REPORT, 0, (uint8_t)code };
    return set_and_settle(c, p, 3, 0, 100);
}
int ry_get_profile(ry_ctx *c) {
    uint8_t r[64], q[1] = { CMD_GET_PROFILE };
    return ry_query(c, q, 1, r) ? r[1] : -1;
}
int ry_set_profile(ry_ctx *c, int p) {
    if (p < 0 || p >= RY_LAYERS) return 0;
    uint8_t q[2] = { CMD_SET_PROFILE, (uint8_t)p };
    return set_and_settle(c, q, 2, 0, 200);
}
int ry_get_debounce(ry_ctx *c) {
    uint8_t r[64], q[1] = { CMD_GET_DEBOUNCE };
    return ry_query(c, q, 1, r) ? r[1] : -1;
}
int ry_set_debounce(ry_ctx *c, int v) {
    if (v < 0 || v > 50) return 0;
    uint8_t q[2] = { CMD_SET_DEBOUNCE, (uint8_t)v };
    return set_and_settle(c, q, 2, 0, 100);
}
int ry_get_kboption(ry_ctx *c, uint8_t out[6]) {
    uint8_t r[64], q[1] = { CMD_GET_KBOPTION };
    if (!ry_query(c, q, 1, r)) return 0;
    memcpy(out, r, 6);
    return 1;
}
int ry_set_kboption(ry_ctx *c, const uint8_t in[6]) {
    uint8_t q[6]; memcpy(q, in, 6); q[0] = CMD_SET_KBOPTION;
    return set_and_settle(c, q, 6, 0, 100);
}
int ry_get_sleep(ry_ctx *c, uint16_t t[4]) {
    uint8_t r[64], q[1] = { CMD_GET_SLEEPTIME };
    if (!ry_query(c, q, 1, r)) return 0;
    for (int i = 0; i < 4; i++) t[i] = (uint16_t)(r[8 + 2 * i] | (r[9 + 2 * i] << 8));
    return 1;
}
int ry_set_sleep(ry_ctx *c, const uint16_t t[4]) {
    uint8_t q[16] = { CMD_SET_SLEEPTIME };
    for (int i = 0; i < 4; i++) { q[8 + 2 * i] = (uint8_t)(t[i] & 0xFF); q[9 + 2 * i] = (uint8_t)(t[i] >> 8); }
    return set_and_settle(c, q, 16, 0, 100);
}
int ry_get_led(ry_ctx *c, ry_led *l) {
    uint8_t r[64], q[1] = { CMD_GET_LEDPARAM };
    if (!ry_query(c, q, 1, r)) return 0;
    l->mode = r[1]; l->speed = 4 - r[2]; l->bright = r[3];
    l->option = r[4] >> 4; l->colorflag = r[4] & 0x0F;
    l->r = r[5]; l->g = r[6]; l->b = r[7];
    if (l->r == 0xFA && l->g == 0xFF && l->b == 0xFA) { l->r = l->g = l->b = 0xFF; }
    return 1;
}
int ry_set_led(ry_ctx *c, const ry_led *l) {
    if (l->mode < 0 || l->mode > 25 || l->speed < 0 || l->speed > 4 || l->bright < 0 || l->bright > 4) {
        ry_logf(c, "LED values out of range (mode 0-25, speed 0-4, brightness 0-4)."); return 0;
    }
    uint8_t q[8];
    q[0] = CMD_SET_LEDPARAM; q[1] = (uint8_t)l->mode; q[2] = (uint8_t)(4 - l->speed); q[3] = (uint8_t)l->bright;
    q[4] = (uint8_t)(((l->option & 0x0F) << 4) | (l->colorflag & 0x0F));
    q[5] = l->r; q[6] = l->g; q[7] = l->b;
    if (q[5] == 0xFF && q[6] == 0xFF && q[7] == 0xFF) { q[5] = 0xFA; q[7] = 0xFA; } /* vendor white */
    return set_and_settle(c, q, 8, 1, 100);   /* lighting uses the Bit8 checksum */
}
int ry_set_mag_stream(ry_ctx *c, int on) {
    uint8_t q[2] = { CMD_SET_MAGNETISM_REPORT, (uint8_t)(on ? 1 : 0) };
    return set_and_settle(c, q, 2, 0, 100);
}
int ry_factory_reset(ry_ctx *c) {
    uint8_t q[1] = { CMD_SET_RESET };
    return set_and_settle(c, q, 1, 0, 2000);
}

/* ------------------------------------------------------------------ key matrix */
int ry_get_keymatrix(ry_ctx *c, int layer, int son, uint8_t out[RY_POS * 4]) {
    uint8_t r[64];
    for (int ch = 0; ch < 8; ch++) {
        uint8_t q[5] = { CMD_GET_KEYMATRIX, (uint8_t)layer, 0xFF, (uint8_t)ch, (uint8_t)son };
        if (!ry_query(c, q, 5, r)) return 0;
        memcpy(out + ch * 64, r, 64);
    }
    return 1;
}
int ry_set_keymatrix(ry_ctx *c, int layer, int son, const uint8_t in[RY_POS * 4]) {
    const int total = RY_POS * 4, nch = (total + 55) / 56;
    for (int ch = 0; ch < nch; ch++) {
        uint8_t q[64] = { 0 };
        int len = total - ch * 56; if (len > 56) len = 56;
        q[0] = CMD_SET_KEYMATRIX; q[1] = (uint8_t)layer; q[2] = 0xFF; q[3] = (uint8_t)ch;
        q[4] = (uint8_t)len; q[5] = (uint8_t)(ch == nch - 1); q[6] = (uint8_t)son;
        memcpy(q + 8, in + ch * 56, (size_t)len);
        if (!ry_send(c, q, 64, 0, 1)) return 0;
    }
    ry_settle(c, 100);
    return 1;
}
int ry_set_key_simple(ry_ctx *c, int layer, int son, int pos, const uint8_t cfg[4]) {
    if (pos < 0 || pos >= RY_POS) return 0;
    uint8_t q[12] = { CMD_SET_KEYMATRIX, (uint8_t)layer, (uint8_t)pos, 0, 0, 1, (uint8_t)son, 0, cfg[0], cfg[1], cfg[2], cfg[3] };
    return set_and_settle(c, q, 12, 0, 100);
}
int ry_get_fnmatrix(ry_ctx *c, int fnsys, int layer, uint8_t out[RY_POS * 4]) {
    uint8_t r[64];
    for (int ch = 0; ch < 8; ch++) {
        uint8_t q[5] = { CMD_GET_FN, (uint8_t)fnsys, (uint8_t)layer, 0xFF, (uint8_t)ch };
        if (!ry_query(c, q, 5, r)) return 0;
        memcpy(out + ch * 64, r, 64);
    }
    return 1;
}

/* ------------------------------------------------------------------ magnetism */
int ry_get_mag_op(ry_ctx *c, int op, int bpk, uint8_t *out) {
    int chunks = bpk == 2 ? 4 : 2;   /* 256 or 128 bytes */
    uint8_t r[64];
    for (int ch = 0; ch < chunks; ch++) {
        uint8_t q[4] = { CMD_GET_MULTI_MAGNETISM, (uint8_t)op, 1, (uint8_t)ch };
        if (!ry_query(c, q, 4, r)) return 0;
        memcpy(out + ch * 64, r, 64);
    }
    return 1;
}
int ry_set_mag_op(ry_ctx *c, int op, int bpk, const uint8_t *in, int last) {
    const int total = RY_POS * bpk, nch = (total + 55) / 56;
    for (int ch = 0; ch < nch; ch++) {
        uint8_t q[64] = { 0 };
        int len = total - ch * 56; if (len > 56) len = 56;
        q[0] = CMD_SET_MULTI_MAGNETISM; q[1] = (uint8_t)op; q[2] = 1; q[3] = (uint8_t)ch;
        q[4] = (uint8_t)(last && ch == nch - 1);
        memcpy(q + 8, in + ch * 56, (size_t)len);
        if (!ry_send(c, q, 64, 0, 1)) return 0;
    }
    ry_settle(c, 100);
    return 1;
}
int ry_write_mag_u16(ry_ctx *c, int op, const uint16_t v[RY_POS]) {
    uint8_t b[RY_POS * 2];
    for (int i = 0; i < RY_POS; i++) { b[2 * i] = (uint8_t)(v[i] & 0xFF); b[2 * i + 1] = (uint8_t)(v[i] >> 8); }
    return ry_set_mag_op(c, op, 2, b, 1);
}
int ry_write_mag_u8(ry_ctx *c, int op, const uint8_t v[RY_POS]) {
    return ry_set_mag_op(c, op, 1, v, 1);
}
static int get_u16(ry_ctx *c, int op, uint16_t *dst) {
    uint8_t b[256];
    if (!ry_get_mag_op(c, op, 2, b)) return 0;
    for (int i = 0; i < RY_POS; i++) dst[i] = (uint16_t)(b[2 * i] | (b[2 * i + 1] << 8));
    return 1;
}
int ry_read_mag(ry_ctx *c, ry_mag *m) {
    memset(m, 0, sizeof *m);
    uint8_t b[128];
    if (!ry_get_mag_op(c, MAG_MODE, 1, b)) return 0;
    memcpy(m->mode, b, RY_POS);
    if (!get_u16(c, MAG_ACTUATION, m->act) || !get_u16(c, MAG_RELEASE, m->rel) ||
        !get_u16(c, MAG_RT_PRESS, m->rtp) || !get_u16(c, MAG_RT_REL, m->rtr) || !get_u16(c, MAG_DEADZONE, m->dz))
        return 0;
    if (c->top_dz) { if (ry_get_mag_op(c, MAG_TOP_DZ, 1, b)) { memcpy(m->topdz, b, RY_POS); m->have_top = 1; } }
    if (c->model->has_switch_type) { if (ry_get_mag_op(c, MAG_SWITCH, 1, b)) { memcpy(m->sw, b, RY_POS); m->have_sw = 1; } }
    return 1;
}

/* ------------------------------------------------------------------ names */
typedef struct { int u; const char *n; const char *alt; } uname;
static const uname USAGES[] = {
    {0x04,"A",0},{0x05,"B",0},{0x06,"C",0},{0x07,"D",0},{0x08,"E",0},{0x09,"F",0},{0x0A,"G",0},{0x0B,"H",0},
    {0x0C,"I",0},{0x0D,"J",0},{0x0E,"K",0},{0x0F,"L",0},{0x10,"M",0},{0x11,"N",0},{0x12,"O",0},{0x13,"P",0},
    {0x14,"Q",0},{0x15,"R",0},{0x16,"S",0},{0x17,"T",0},{0x18,"U",0},{0x19,"V",0},{0x1A,"W",0},{0x1B,"X",0},
    {0x1C,"Y",0},{0x1D,"Z",0},{0x1E,"1",0},{0x1F,"2",0},{0x20,"3",0},{0x21,"4",0},{0x22,"5",0},{0x23,"6",0},
    {0x24,"7",0},{0x25,"8",0},{0x26,"9",0},{0x27,"0",0},{0x28,"Enter","Return"},{0x29,"Esc","Escape"},
    {0x2A,"Backspace","Bksp"},{0x2B,"Tab",0},{0x2C,"Space",0},{0x2D,"Minus","-"},{0x2E,"Equal","="},
    {0x2F,"LBracket","["},{0x30,"RBracket","]"},{0x31,"Backslash","\\"},{0x32,"NonUSHash",0},{0x33,"Semicolon",";"},
    {0x34,"Quote","'"},{0x35,"Grave","`"},{0x36,"Comma",","},{0x37,"Period","."},{0x38,"Slash","/"},
    {0x39,"CapsLock","Caps"},{0x3A,"F1",0},{0x3B,"F2",0},{0x3C,"F3",0},{0x3D,"F4",0},{0x3E,"F5",0},{0x3F,"F6",0},
    {0x40,"F7",0},{0x41,"F8",0},{0x42,"F9",0},{0x43,"F10",0},{0x44,"F11",0},{0x45,"F12",0},{0x46,"PrintScreen","PrtSc"},
    {0x47,"ScrollLock",0},{0x48,"Pause",0},{0x49,"Insert","Ins"},{0x4A,"Home",0},{0x4B,"PageUp","PgUp"},
    {0x4C,"Delete","Del"},{0x4D,"End",0},{0x4E,"PageDown","PgDn"},{0x4F,"Right",0},{0x50,"Left",0},{0x51,"Down",0},
    {0x52,"Up",0},{0x53,"NumLock",0},{0x54,"KP/",0},{0x55,"KP*",0},{0x56,"KP-",0},{0x57,"KP+",0},{0x58,"KPEnter",0},
    {0x59,"KP1",0},{0x5A,"KP2",0},{0x5B,"KP3",0},{0x5C,"KP4",0},{0x5D,"KP5",0},{0x5E,"KP6",0},{0x5F,"KP7",0},
    {0x60,"KP8",0},{0x61,"KP9",0},{0x62,"KP0",0},{0x63,"KP.",0},{0x64,"NonUSBackslash","ABNT2Backslash"},{0x65,"Menu","App"},
    {0x68,"F13",0},{0x69,"F14",0},{0x6A,"F15",0},{0x6B,"F16",0},{0x6C,"F17",0},{0x6D,"F18",0},{0x6E,"F19",0},
    {0x6F,"F20",0},{0x70,"F21",0},{0x71,"F22",0},{0x72,"F23",0},{0x73,"F24",0},
    {0x87,"Intl1","ABNT2Slash"},{0x88,"Intl2","Kana"},{0x89,"Intl3","Yen"},{0x8A,"Intl4","Henkan"},{0x8B,"Intl5","Muhenkan"},
    {0xE0,"LCtrl",0},{0xE1,"LShift",0},{0xE2,"LAlt",0},{0xE3,"LWin","LGui"},{0xE4,"RCtrl",0},{0xE5,"RShift",0},
    {0xE6,"RAlt",0},{0xE7,"RWin","RGui"},
};

const char *hid_usage_name(int u) {
    for (size_t i = 0; i < sizeof USAGES / sizeof USAGES[0]; i++) if (USAGES[i].u == u) return USAGES[i].n;
    return NULL;
}
static int ieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++) if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return *a == *b;
}
int hid_usage_from_name(const char *s) {
    for (size_t i = 0; i < sizeof USAGES / sizeof USAGES[0]; i++)
        if (ieq(s, USAGES[i].n) || (USAGES[i].alt && ieq(s, USAGES[i].alt))) return USAGES[i].u;
    if ((s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))) return (int)strtol(s, NULL, 16);
    return -1;
}

static const char *LIGHTS[26] = {
    "Off","Static","Breath","Neon","Wave","Ripple","Raindrop","Snake","Reactive","Converge","SineWave",
    "Kaleidoscope","LineWave","UserPicture","Laser","CircleWave","Dazzle","RainDown","Meteor","ReactiveOff",
    "Music3","ScreenColor","Music2","Train","Fireworks","UserColor"
};
const char *ry_light_name(int m) { return (m >= 0 && m < 26) ? LIGHTS[m] : "?"; }
int ry_light_from_name(const char *s) {
    for (int i = 0; i < 26; i++) if (ieq(s, LIGHTS[i])) return i;
    char *e; long v = strtol(s, &e, 10);
    return (*e == 0 && v >= 0 && v < 26) ? (int)v : -1;
}

const char *ry_switch_name(int id) {
    static const char *N[] = {
        "Gateron (generic)", "Gateron Magnetic Jade", "Gateron Jade Pro", "Gateron Jade Gaming", "TTC King",
        "TTC Wan Ci Wang (KOM)", "Ketai", "Mechanical", "Magnetic White", "Jade Custom", "KOM Pro", "TTC King SE",
        "KOM RGB", "KOM POM"
    };
    if (id >= 0 && id < (int)(sizeof N / sizeof N[0])) return N[id];
    return NULL;
}
