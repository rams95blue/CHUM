/* ry.h - RY5088 ("Rongyuan") magnetic-keyboard protocol, reverse engineered from the
 * GearHub/qmk.top web driver (v4 bundle, class C in chunk 280dfce7.js + X98HE subclass).
 *
 * Transport: HID feature report, report-id 0, 64 bytes, on the vendor collection
 *            UsagePage 0xFFFF / Usage 0x02 (USB interface MI_02).
 * Framing:   byte[0] = command. Packet padded to >= 9 bytes.
 *            "Bit7" checksum: byte[7] = 0xFF - (sum(byte[0..6]) & 0xFF)
 *            "Bit8" checksum: byte[8] = 0xFF - (sum(byte[0..7]) & 0xFF)   (lighting only)
 *            GET commands: send feature, wait ~10 ms, read feature (64 bytes).
 */
#ifndef RY_H
#define RY_H
#include <stdint.h>
#include <stdio.h>
#include "hidio.h"

#define RY_VID          0x3151
#define RY_POS          128          /* matrix positions (X98HE = 128; read/write arrays are 128 wide) */
#define RY_LAYERS       4

/* --- command bytes (names as in the vendor source) --- */
enum {
    CMD_SET_RESET            = 0x01,
    CMD_SET_REPORT           = 0x03,
    CMD_SET_PROFILE          = 0x04,
    CMD_SET_DEBOUNCE         = 0x06,
    CMD_SET_LEDPARAM         = 0x07,
    CMD_SET_SLEDPARAM        = 0x08,
    CMD_SET_KBOPTION         = 0x09,
    CMD_SET_KEYMATRIX        = 0x0A,
    CMD_SET_MACRO            = 0x0B,
    CMD_SET_USERPIC          = 0x0C,
    CMD_SET_FN               = 0x10,
    CMD_SET_SLEEPTIME        = 0x11,
    CMD_SET_AUTOOSEN         = 0x17,
    CMD_SET_MAGNETISM_REPORT = 0x1B,   /* live analog key-travel stream on/off */
    CMD_SET_MAGNETISM_CAL    = 0x1C,
    CMD_SET_MAGNETISM_MAXCAL = 0x1E,
    CMD_SET_MULTI_MAGNETISM  = 0x65,
    CMD_GET_RF_VERSION       = 0x80,
    CMD_GET_REPORT           = 0x83,
    CMD_GET_PROFILE          = 0x84,
    CMD_GET_LEDONOFF         = 0x85,
    CMD_GET_DEBOUNCE         = 0x86,
    CMD_GET_LEDPARAM         = 0x87,
    CMD_GET_SLEDPARAM        = 0x88,
    CMD_GET_KBOPTION         = 0x89,
    CMD_GET_KEYMATRIX        = 0x8A,
    CMD_GET_MACRO            = 0x8B,
    CMD_GET_USERPIC          = 0x8C,
    CMD_GET_USB_VERSION      = 0x8F,   /* also returns device id (u32 @1) */
    CMD_GET_FN               = 0x90,
    CMD_GET_SLEEPTIME        = 0x91,
    CMD_GET_AUTOOSEN         = 0x97,
    CMD_GET_MULTI_MAGNETISM  = 0xE5,
    CMD_GET_FEATURE_LIST     = 0xE6
};

/* sub-ops of SET/GET_MULTI_MAGNETISM */
enum {
    MAG_ACTUATION = 0,   /* u16/key  trigger travel            */
    MAG_RELEASE   = 1,   /* u16/key  release travel            */
    MAG_RT_PRESS  = 2,   /* u16/key  rapid-trigger press sens.  */
    MAG_RT_REL    = 3,   /* u16/key  rapid-trigger release sens.*/
    MAG_DKS_START = 4,   /* u16/key  DKS start travel          */
    MAG_MT_TIME   = 5,   /* u8/key   mod-tap hold time /10 ms  */
    MAG_DEADZONE  = 6,   /* u16/key  bottom dead zone          */
    MAG_MODE      = 7,   /* u8/key   bit7 = RT on, low7 = 0 normal,2 dks,3 mt,4 tgl_hold,5 tgl_dots,7 snap */
    MAG_DKS_MODES = 8,
    MAG_SNAP_BIND = 9,   /* u8/key   bound position for snap-tap */
    MAG_DKS_TABLE = 10,
    MAG_TOP_DZ    = 251, /* u8/key   top dead zone */
    MAG_SWITCH    = 252, /* u8/key   switch type id */
    MAG_LIVE      = 254  /* u16/key  live travel (calibration screen) */
};

struct ry_ctx_s;
typedef struct ry_model {
    uint32_t    id;
    char        name[96];      /* "X98HE (AttackShark)" */
    char        fam;           /* 'S' standard, 'T' 16-bit top dead zone, 'Y' YC500 (other protocol), 0 unknown */
    int         known;         /* id found in the built-in catalogue */
    int         flags;         /* DBF_* from models_db.h */
    int         dazzle_flag;   /* low nibble for "rainbow" in LED option byte */
    int         normal_flag;   /* low nibble for "single custom colour"       */
    int         has_switch_type;
    const uint8_t *default_matrix; /* 128*4 or NULL */
} ry_model;

/* capability checks (write side) */
enum { CAP_MAG = 1, CAP_LIGHT = 2, CAP_RATE = 4, CAP_TOPDZ = 8, CAP_KEYMAP = 16, CAP_OPTIONS = 32 };
int  ry_can(const struct ry_ctx_s *c, int cap, const char **why);
int  ry_catalogue_count(void);
#ifndef DBF_NOLIGHT
#define DBF_NOLIGHT 1
#define DBF_NORATE 2
#define DBF_UNVERIFIED 4
#endif

typedef void (*ry_logfn)(void *ctx, const char *line);

typedef struct ry_ctx_s {
    hid_dev  *dev;
    ry_logfn  log;
    void     *logctx;
    int       dry_run;        /* 1 = SET packets are printed, never sent */
    int       verbose;        /* print every packet */
    int       send_delay_ms;  /* default 10 */
    int       read_delay_ms;  /* default 10 */
    int       writes_done;    /* number of SET packets actually sent this session */
    /* identity */
    uint32_t  dev_id;
    uint16_t  usb_ver;
    int       light_sync;
    int       feature_list_ok;
    uint8_t   feature_list[64];
    int       step;           /* firmware units per millimetre (100 / 200 / 1000 / legacy 10) */
    uint16_t  rf_ver;
    int       top_dz;         /* firmware supports per-key top dead zone */
    const struct ry_model *model;
    struct ry_model model_buf;
} ry_ctx;



typedef struct {
    uint8_t  mode[RY_POS];
    uint16_t act[RY_POS], rel[RY_POS], rtp[RY_POS], rtr[RY_POS], dz[RY_POS];
    uint8_t  topdz[RY_POS], sw[RY_POS];
    int      have_top, have_sw;
} ry_mag;

typedef struct {
    int mode, speed, bright, option, colorflag;
    uint8_t r, g, b;
} ry_led;

/* core */
void ry_init(ry_ctx *c, hid_dev *d, ry_logfn log, void *logctx);
void ry_logf(ry_ctx *c, const char *fmt, ...);
int  ry_encode(uint8_t out[64], const uint8_t *cmd, int n, int bit8);
int  ry_send(ry_ctx *c, const uint8_t *cmd, int n, int bit8, int is_write);
int  ry_query(ry_ctx *c, const uint8_t *cmd, int n, uint8_t resp[64]);
void ry_settle(ry_ctx *c, int ms);

/* identity / settings */
int  ry_identify(ry_ctx *c);                 /* 0x8F + 0xE6 ; fills id/version/step */
int  ry_find_model(uint32_t id, ry_model *out);   /* fills out; returns 1 if in catalogue */
int  ry_get_report_rate(ry_ctx *c);          /* Hz or -1 */
int  ry_set_report_rate(ry_ctx *c, int hz);
int  ry_get_profile(ry_ctx *c);
int  ry_set_profile(ry_ctx *c, int p);
int  ry_get_debounce(ry_ctx *c);
int  ry_set_debounce(ry_ctx *c, int v);
int  ry_get_kboption(ry_ctx *c, uint8_t out[6]);  /* [os, fnIndex, antiMistouch, RTStab/25, WASDswap] at 1..5 */
int  ry_set_kboption(ry_ctx *c, const uint8_t in[6]);
int  ry_get_sleep(ry_ctx *c, uint16_t t[4]);      /* bt, 2.4g, deep bt, deep 2.4g (seconds) */
int  ry_set_sleep(ry_ctx *c, const uint16_t t[4]);
int  ry_get_led(ry_ctx *c, ry_led *l);
int  ry_set_led(ry_ctx *c, const ry_led *l);
int  ry_set_mag_stream(ry_ctx *c, int on);
int  ry_factory_reset(ry_ctx *c);

/* key matrix (4 bytes per position) */
int  ry_get_keymatrix(ry_ctx *c, int layer, int son, uint8_t out[RY_POS * 4]);
int  ry_set_keymatrix(ry_ctx *c, int layer, int son, const uint8_t in[RY_POS * 4]);
int  ry_set_key_simple(ry_ctx *c, int layer, int son, int pos, const uint8_t cfg[4]);
int  ry_get_fnmatrix(ry_ctx *c, int fnsys, int layer, uint8_t out[RY_POS * 4]);

/* magnetic switches */
int  ry_get_mag_op(ry_ctx *c, int op, int bytes_per_key, uint8_t *out /* RY_POS*bpk */);
int  ry_set_mag_op(ry_ctx *c, int op, int bytes_per_key, const uint8_t *in, int last);
int  ry_read_mag(ry_ctx *c, ry_mag *m);
int  ry_write_mag_u16(ry_ctx *c, int op, const uint16_t v[RY_POS]);
int  ry_write_mag_u8(ry_ctx *c, int op, const uint8_t v[RY_POS]);

/* helpers */
const char *hid_usage_name(int usage);
int         hid_usage_from_name(const char *name);
const char *ry_light_name(int mode);
int         ry_light_from_name(const char *name);
const char *ry_switch_name(int id);
int         ry_mm_to_units(ry_ctx *c, double mm);
double      ry_units_to_mm(ry_ctx *c, int units);
void        ry_hex(char *dst, size_t dstsz, const uint8_t *p, int n);

#endif
