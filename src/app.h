/* app.h - shared logic for CHUM CLI and GUI */
#ifndef APP_H
#define APP_H
#include "ry.h"

typedef struct {
    ry_ctx   ry;
    hid_info cfg;              /* the vendor config collection (MI_02, 0xFFFF/0x02) */
    int      have_device;
    uint8_t  base[RY_POS * 4]; /* base-layer matrix used to name positions */
    int      base_ok;
    char     backup_dir[512];
    int      auto_backup_done;
} app_t;

/* discovery */
int  app_list(app_t *a);                           /* prints every VID 3151 collection, sends nothing */
int  app_open(app_t *a, uint16_t pid_filter);      /* opens config collection + identifies */
void app_close(app_t *a);
int  app_info(app_t *a);                           /* read-only summary */

/* positions */
int  app_load_base(app_t *a);                      /* reads base matrix of current profile (fallback: model default) */
const char *app_pos_name(app_t *a, int pos, char *buf, size_t n);
int  app_parse_keys(app_t *a, const char *spec, int sel[RY_POS]); /* "all", "WASD", "A,S,D,F", "pos:12" */

/* magnetism */
int  app_show_mag(app_t *a, const char *keyspec);
int  app_set_travel(app_t *a, int op, double mm, const char *keyspec);  /* op = MAG_ACTUATION/RELEASE/DEADZONE/RT_PRESS/RT_REL */
int  app_set_rt(app_t *a, int on, double press_mm, double release_mm, const char *keyspec);
int  app_set_top_dz(app_t *a, double mm, const char *keyspec);

/* backup / restore */
int  app_backup(app_t *a, const char *path);
int  app_auto_backup(app_t *a);                    /* once per session, before first real write */
int  app_restore(app_t *a, const char *path, int all_son);

/* privacy */
int  app_privacy_listen(app_t *a, int seconds, int show);
int  app_before_write(app_t *a);
int  app_gate(app_t *a, int cap);                  /* 0 = blocked for this model (logs why) */                   /* auto-backup gate; 0 = abort */

#endif
