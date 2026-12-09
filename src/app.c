/* app.c - shared CHUM logic: discovery, info, magnetism edits, backup/restore, privacy listener */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include "app.h"

#define L(...) ry_logf(&a->ry, __VA_ARGS__)

static int is_config_collection(const hid_info *h) {
    return h->vid == RY_VID && h->usage_page == 0xFFFF && h->usage == 0x02 && h->feat_len >= 65;
}

/* ------------------------------------------------------------------ discovery */
int app_list(app_t *a) {
    hid_info hi[64];
    int n = hid_enum(RY_VID, hi, 64);
    if (n == 0) { L("No HID collections with VID 3151 found. Is the keyboard plugged in with the USB cable?"); return 0; }
    L("HID collections for VID 3151 (nothing is sent to the device by this command):");
    for (int i = 0; i < n; i++) {
        char prod[128]; wcstombs(prod, hi[i].product, sizeof prod); prod[sizeof prod - 1] = 0;
        L("  PID %04X rev %04X  MI_%02d  page %04X usage %04X  in %3u out %3u feat %3u  %s%s",
          hi[i].pid, hi[i].rev, hi[i].iface, hi[i].usage_page, hi[i].usage,
          hi[i].in_len, hi[i].out_len, hi[i].feat_len, prod,
          is_config_collection(&hi[i]) ? "   <- config channel" :
          (hi[i].usage_page >= 0xFF00 && hi[i].in_len > 0) ? "   <- vendor input channel" : "");
    }
    return n;
}

int app_open(app_t *a, uint16_t pid_filter) {
    hid_info hi[64];
    int n = hid_enum(RY_VID, hi, 64), found = -1;
    for (int i = 0; i < n; i++)
        if (is_config_collection(&hi[i]) && (!pid_filter || hi[i].pid == pid_filter)) { found = i; break; }
    if (found < 0) {
        L("Config channel not found (VID 3151, usage page 0xFFFF, usage 0x02, 64-byte feature report).");
        L("Run 'chum-cli list' and send me the output if your keyboard is connected.");
        return 0;
    }
    a->cfg = hi[found];
    hid_dev *d = hid_open_path(a->cfg.path);
    if (!d) { L("Could not open the config channel: %s", hid_last_error()); return 0; }
    a->ry.dev = d;
    if (!ry_identify(&a->ry)) { hid_close(d); a->ry.dev = NULL; return 0; }
    a->have_device = 1;
    return 1;
}

void app_close(app_t *a) {
    if (a->ry.dev) hid_close(a->ry.dev);
    a->ry.dev = NULL; a->have_device = 0;
}

int app_info(app_t *a) {
    ry_ctx *c = &a->ry;
    L("Device      : VID 3151 PID %04X  (USB bcdDevice %04X)", a->cfg.pid, a->cfg.rev);
    L("Model ID    : %lu  -> %s%s", (unsigned long)c->dev_id, c->model->name,
      !c->model->known ? "  [not in catalogue - generic protocol]" :
      c->model->fam == 'Y' ? "  [YC500 chip - read-only]" :
      (c->model->flags & DBF_UNVERIFIED) ? "  [catalogued, unverified]" : "  [supported]");
    L("Firmware    : USB 0x%04X  RF 0x%04X", c->usb_ver, c->rf_ver);
    L("Feature list: %s", c->feature_list_ok ? "supported" : "not supported (legacy firmware)");
    L("Travel unit : 1 mm = %d units (%.3f mm resolution)", c->step, 1.0 / c->step);
    L("Top deadzone: %s", c->top_dz ? "supported" : "not supported");
    int p = ry_get_profile(c);            if (p >= 0) L("Profile     : %d", p + 1);
    int r = ry_get_report_rate(c);        if (r > 0)  L("Polling rate: %d Hz", r);
    int db = ry_get_debounce(c);          if (db >= 0) L("Debounce    : %d", db);
    uint8_t o[6];
    if (ry_get_kboption(c, o)) {
        const char *os = o[1] == 1 ? "macOS" : o[1] == 2 ? "iOS" : o[1] == 3 ? "Android" : "Windows";
        L("OS mode     : %s   Fn layer index %d   anti-mistouch %s   RT stability %d   WASD/arrows swap %s",
          os, o[2], o[3] ? "on" : "off", o[4] > 5 ? 0 : o[4] * 25, o[5] == 1 ? "on" : "off");
    }
    uint16_t s[4];
    if (ry_get_sleep(c, s)) L("Sleep (s)   : BT %u  2.4G %u  deep BT %u  deep 2.4G %u", s[0], s[1], s[2], s[3]);
    ry_led l;
    if (ry_get_led(c, &l))
        L("Lighting    : %s (mode %d)  brightness %d/4  speed %d/4  option %d  colour flag %d  RGB %02X%02X%02X",
          ry_light_name(l.mode), l.mode, l.bright, l.speed, l.option, l.colorflag, l.r, l.g, l.b);
    return 1;
}

/* ------------------------------------------------------------------ positions */
static int count_codes(const uint8_t *m) {
    int k = 0;
    for (int i = 0; i < RY_POS; i++) if (m[i * 4 + 2] || m[i * 4]) k++;
    return k;
}

int app_load_base(app_t *a) {
    if (a->base_ok) return 1;
    int prof = ry_get_profile(&a->ry);
    if (prof < 0 || prof >= RY_LAYERS) prof = 0;
    if (ry_get_keymatrix(&a->ry, prof, 0, a->base) && count_codes(a->base) >= 20) { a->base_ok = 1; return 1; }
    if (a->ry.model->default_matrix) {
        memcpy(a->base, a->ry.model->default_matrix, sizeof a->base);
        a->base_ok = 1;
        L("(using the built-in %s layout to name keys)", a->ry.model->name);
        return 1;
    }
    L("Could not read the key layout; use pos:N to select keys.");
    return 0;
}

const uint8_t *app_names_matrix(app_t *a) {
    if (a->ry.model && a->ry.model->default_matrix) return a->ry.model->default_matrix;
    return a->base_ok ? a->base : NULL;
}

const char *app_pos_name(app_t *a, int pos, char *buf, size_t n) {
    const uint8_t *names = app_names_matrix(a);
    if (!names) { snprintf(buf, n, "pos%d", pos); return buf; }
    const uint8_t *m = names + pos * 4;
    if (m[0] == 0 && m[1] == 0 && m[3] == 0 && m[2]) {
        const char *nm = hid_usage_name(m[2]);
        if (nm) { snprintf(buf, n, "%s", nm); return buf; }
        snprintf(buf, n, "0x%02X", m[2]); return buf;
    }
    if (m[0] == 10 && m[1] == 1) { snprintf(buf, n, "Fn"); return buf; }
    if (m[0] == 0 && m[1] == 0 && m[2] == 0 && m[3] == 0) { buf[0] = 0; return buf; }
    snprintf(buf, n, "pos%d", pos); return buf;
}

int app_parse_keys(app_t *a, const char *spec, int sel[RY_POS]) {
    memset(sel, 0, sizeof(int) * RY_POS);
    int count = 0;
    app_load_base(a);
    const uint8_t *names = app_names_matrix(a);
    if (!spec || !*spec || !strcmp(spec, "all")) {
        for (int i = 0; i < RY_POS; i++) {
            const uint8_t *m = names ? names + i * 4 : NULL;
            if (!m || m[0] || m[1] || m[2] || m[3]) { sel[i] = 1; count++; }
        }
        return count;
    }
    static char tmp[4096]; snprintf(tmp, sizeof tmp, "%s", spec);
    if (!strcmp(tmp, "WASD") || !strcmp(tmp, "wasd")) snprintf(tmp, sizeof tmp, "W,A,S,D");
    for (char *tok = strtok(tmp, ","); tok; tok = strtok(NULL, ",")) {
        while (*tok == ' ') tok++;
        if (!strncmp(tok, "pos:", 4)) {
            int p = atoi(tok + 4);
            if (p >= 0 && p < RY_POS) { if (!sel[p]) count++; sel[p] = 1; continue; }
            L("Bad position '%s'", tok); return -1;
        }
        int u = hid_usage_from_name(tok), hit = 0;
        if (u < 0 && strcmp(tok, "Fn") && strcmp(tok, "fn")) { L("Unknown key name '%s'", tok); return -1; }
        for (int i = 0; i < RY_POS && names; i++) {
            const uint8_t *m = names + i * 4;
            int isfn = m[0] == 10 && m[1] == 1;
            if ((u >= 0 && m[0] == 0 && m[1] == 0 && m[2] == u && m[3] == 0) || (u < 0 && isfn)) {
                if (!sel[i]) count++;
                sel[i] = 1; hit = 1;
            }
        }
        if (!hit) { L("Key '%s' is not on this keyboard.", tok); return -1; }
    }
    return count;
}


/* ------------------------------------------------------------------ keymap */
int app_keymap_layer(app_t *a) {
    int p = ry_get_profile(&a->ry);
    return (p < 0 || p >= RY_LAYERS) ? 0 : p;
}
int app_read_layer(app_t *a, uint8_t out[RY_POS * 4]) {
    if (ry_get_keymatrix(&a->ry, app_keymap_layer(a), 0, out)) return 1;
    L("Could not read the key matrix.");
    return 0;
}
int app_parse_target(app_t *a, const char *s, uint8_t cfg[4]) {
    memset(cfg, 0, 4);
    if (!s || !*s) { L("Empty target."); return 0; }
    if (!strcmp(s, "disable") || !strcmp(s, "none") || !strcmp(s, "off")) return 1;
    if (!strcmp(s, "Fn") || !strcmp(s, "fn")) { cfg[0] = 10; cfg[1] = 1; return 1; }
    char tmp[128]; snprintf(tmp, sizeof tmp, "%s", s);
    int key = 0;
    /* split on '+' but keep a bare "+" usable for KP+ style names */
    for (char *t = strtok(tmp, "+"); t; t = strtok(NULL, "+")) {
        while (*t == ' ') t++;
        int u = hid_usage_from_name(t);
        if (u < 0 || u > 0xFF) { L("Unknown key '%s'.", t); return 0; }
        if (u >= 0xE0 && u <= 0xE7) cfg[1] |= (uint8_t)(1 << (u - 0xE0));
        else { if (key) { L("Only one non-modifier key per combo."); return 0; } key = u; }
    }
    if (!key && cfg[1]) {               /* a modifier alone is sent as the key itself */
        for (int b = 0; b < 8; b++) if (cfg[1] == (1 << b)) { key = 0xE0 + b; cfg[1] = 0; }
    }
    cfg[2] = (uint8_t)key;
    return 1;
}
const char *app_action_name(const uint8_t m[4], char *buf, size_t n) {
    if (!m[0] && !m[1] && !m[2] && !m[3]) { snprintf(buf, n, "disabled"); return buf; }
    if (m[0] == 10 && m[1] == 1) { snprintf(buf, n, "Fn"); return buf; }
    if (m[0] == 0 && m[3] == 0) {
        size_t o = 0; buf[0] = 0;
        for (int b = 0; b < 8; b++) if (m[1] & (1 << b)) o += (size_t)snprintf(buf + o, o < n ? n - o : 0, "%s+", hid_usage_name(0xE0 + b));
        if (m[2]) {
            const char *nm = hid_usage_name(m[2]);
            if (nm) snprintf(buf + o, o < n ? n - o : 0, "%s", nm); else snprintf(buf + o, o < n ? n - o : 0, "0x%02X", m[2]);
        } else if (o && o <= n) buf[o - 1] = 0;
        return buf;
    }
    snprintf(buf, n, "[%02X %02X %02X %02X]", m[0], m[1], m[2], m[3]);
    return buf;
}
static int count_fn(const uint8_t *km) { int n = 0; for (int i = 0; i < RY_POS; i++) if (km[i * 4] == 10 && km[i * 4 + 1] == 1) n++; return n; }

/* write one slot and (for real writes) read the layer back to prove it landed */
static int put_key(app_t *a, int layer, int pos, const uint8_t cfg[4]) {
    if (!ry_set_key_simple(&a->ry, layer, 0, pos, cfg)) { L("Write failed at pos %d.", pos); return 0; }
    return 1;
}
static int verify_layer(app_t *a, int layer, const uint8_t *want, const int *poss, int n) {
    if (a->ry.dry_run) return 1;
    uint8_t now[RY_POS * 4];
    if (!ry_get_keymatrix(&a->ry, layer, 0, now)) { L("Could not read back to verify."); return 0; }
    for (int i = 0; i < n; i++)
        if (memcmp(now + poss[i] * 4, want + poss[i] * 4, 4)) { L("Verify FAILED at pos %d - the keyboard kept its old action.", poss[i]); return 0; }
    return 1;
}
int app_remap_layer(app_t *a, int layer, int pos, const uint8_t cfg[4], int force) {
    if (pos < 0 || pos >= RY_POS || layer < 0 || layer >= RY_LAYERS) return 0;
    if (!app_gate(a, CAP_KEYMAP)) return 0;
    uint8_t km[RY_POS * 4];
    if (!ry_get_keymatrix(&a->ry, layer, 0, km)) { L("Could not read the key matrix."); return 0; }
    uint8_t *slot = km + pos * 4;
    char from[48], to[48], nm[32];
    app_pos_name(a, pos, nm, sizeof nm); app_action_name(slot, from, sizeof from); app_action_name(cfg, to, sizeof to);
    if (!memcmp(slot, cfg, 4)) { L("%s already types %s on profile %d - nothing to do.", nm, to, layer + 1); return 1; }
    int is_fn = slot[0] == 10 && slot[1] == 1, to_fn = cfg[0] == 10 && cfg[1] == 1;
    if (is_fn && !to_fn && count_fn(km) <= 1 && !force) {
        L("Refusing: %s is the only Fn key - remapping it would lose the Fn layer (CLI: add --force; the window asks first).", nm);
        return 0;
    }
    if (!app_before_write(a)) return 0;
    memcpy(slot, cfg, 4);
    if (!put_key(a, layer, pos, cfg) || !verify_layer(a, layer, km, &pos, 1)) return 0;
    L("%s %s: %s -> %s  (profile %d)", a->ry.dry_run ? "[dry run] would remap" : "remapped", nm, from, to, layer + 1);
    a->base_ok = 0;
    return 1;
}
int app_remap(app_t *a, int pos, const uint8_t cfg[4], int force) { return app_remap_layer(a, app_keymap_layer(a), pos, cfg, force); }

/* ------------------------------------------------------------------ profiles */
void app_layer_info(app_t *a, const uint8_t km[RY_POS * 4], app_prof *o) {
    const uint8_t *def = a->ry.model ? a->ry.model->default_matrix : NULL;
    memset(o, 0, sizeof *o); o->ok = 1;
    for (int p = 0; p < RY_POS; p++) {
        const uint8_t *m = km + p * 4;
        if (def && !memcmp(m, def + p * 4, 4)) continue;
        if (def) o->remaps++;
        if (m[0] == 0 && m[3] == 0) {
            if (m[1] == 0 && m[2] == 0x87) o->abnt2++;                        /* Intl1: ABNT2 '/ ?' */
            else if (m[1] == 0x40 && m[2] == 0x14) o->abnt2++;                /* AltGr+Q: ABNT2 '/' */
            else if (m[1] == 0 && m[2] == 0x64 && def) o->abnt2++;            /* NonUSBackslash on an ANSI board */
            else if (m[1] == 0 && m[2] == 0x54 && def && def[p * 4 + 2] == 0x38) o->anyslash++;   /* numpad '/' on the slash key */
        }
    }
}
int app_profiles(app_t *a, app_prof out[RY_LAYERS], int print) {
    int act = app_keymap_layer(a);
    for (int l = 0; l < RY_LAYERS; l++) {
        uint8_t km[RY_POS * 4];
        memset(&out[l], 0, sizeof out[l]);
        if (!ry_get_keymatrix(&a->ry, l, 0, km)) continue;
        app_layer_info(a, km, &out[l]);
    }
    if (print) {
        int def = a->ry.model && a->ry.model->default_matrix;
        for (int l = 0; l < RY_LAYERS; l++) {
            char d[96] = "";
            if (!out[l].ok) snprintf(d, sizeof d, "(unreadable)");
            else if (def && !out[l].remaps) snprintf(d, sizeof d, "stock layout");
            else snprintf(d, sizeof d, def ? "%d remapped key(s)" : "custom", out[l].remaps);
            if (out[l].abnt2) snprintf(d + strlen(d), sizeof d - strlen(d), "  +ABNT2 keys (blank in US/ANSI Windows layouts)");
            else if (out[l].anyslash) snprintf(d + strlen(d), sizeof d - strlen(d), "  +any-layout '/'");
            L("  profile %d%s  %s", l + 1, l == act ? " (active)" : "         ", d);
        }
    }
    return act;
}
int app_set_profile(app_t *a, int p) {
    if (p < 0 || p >= RY_LAYERS) { L("Profile must be 1-4."); return 0; }
    if (!app_gate(a, CAP_OPTIONS)) return 0;
    if (!ry_set_profile(&a->ry, p)) { L("Profile switch failed."); return 0; }
    L("%s profile %d.", a->ry.dry_run ? "[dry run] would switch to" : "keyboard now on", p + 1);
    a->base_ok = 0;
    return 1;
}
int app_copy_profile(app_t *a, int from, int to) {
    if (from < 0 || to < 0 || from >= RY_LAYERS || to >= RY_LAYERS || from == to) { L("Pick two different profiles (1-4)."); return 0; }
    if (!app_gate(a, CAP_KEYMAP)) return 0;
    uint8_t km[RY_POS * 4], now[RY_POS * 4];
    if (!ry_get_keymatrix(&a->ry, from, 0, km)) { L("Could not read profile %d.", from + 1); return 0; }
    if (!app_before_write(a)) return 0;
    if (!ry_set_keymatrix(&a->ry, to, 0, km)) { L("Write failed on profile %d.", to + 1); return 0; }
    if (!a->ry.dry_run) {
        if (!ry_get_keymatrix(&a->ry, to, 0, now)) { L("Could not read back to verify."); return 0; }
        if (memcmp(now, km, sizeof km)) { L("Verify FAILED - profile %d did not take the copy.", to + 1); return 0; }
    }
    L("%s profile %d's key map onto profile %d.", a->ry.dry_run ? "[dry run] would copy" : "copied", from + 1, to + 1);
    a->base_ok = 0;
    return 1;
}
int app_abnt2_profile(app_t *a, int from, int to) {
    const uint8_t *names = app_names_matrix(a);
    int slash = -1;
    for (int p = 0; p < RY_POS && slash < 0; p++) if (names && names[p * 4] == 0 && names[p * 4 + 1] == 0 && names[p * 4 + 2] == 0x38) slash = p;
    if (slash < 0) { L("This board has no printed '/' key in its key map - use REMAP on the key you want instead."); return 0; }
    if (!app_copy_profile(a, from, to)) return 0;
    const uint8_t intl1[4] = { 0, 0, 0x87, 0 };
    if (!app_remap_layer(a, to, slash, intl1, 0)) return 0;
    L("profile %d = ABNT2: the printed '/' key sends Intl1 ('/ ?' with Windows on Portuguese (Brazil ABNT2)).", to + 1);
    L("profile %d is unchanged: use it with US / ANSI layouts, where Intl1 would type nothing.", from + 1);
    return 1;
}
int app_swap(app_t *a, int p1, int p2) {
    if (p1 < 0 || p2 < 0 || p1 >= RY_POS || p2 >= RY_POS || p1 == p2) { L("Pick two different keys to swap."); return 0; }
    if (!app_gate(a, CAP_KEYMAP)) return 0;
    int layer = app_keymap_layer(a);
    uint8_t km[RY_POS * 4], t[4];
    if (!app_read_layer(a, km)) return 0;
    char n1[32], n2[32], a1[48], a2[48];
    app_pos_name(a, p1, n1, sizeof n1); app_pos_name(a, p2, n2, sizeof n2);
    app_action_name(km + p1 * 4, a1, sizeof a1); app_action_name(km + p2 * 4, a2, sizeof a2);
    if (!memcmp(km + p1 * 4, km + p2 * 4, 4)) { L("%s and %s already do the same thing - nothing to swap.", n1, n2); return 1; }
    if (!app_before_write(a)) return 0;
    memcpy(t, km + p1 * 4, 4); memcpy(km + p1 * 4, km + p2 * 4, 4); memcpy(km + p2 * 4, t, 4);
    int poss[2] = { p1, p2 };
    if (!put_key(a, layer, p1, km + p1 * 4) || !put_key(a, layer, p2, km + p2 * 4) || !verify_layer(a, layer, km, poss, 2)) return 0;
    L("%s %s <-> %s: %s now types %s, %s now types %s  (profile %d)", a->ry.dry_run ? "[dry run] would swap" : "swapped",
      n1, n2, n1, a2, n2, a1, layer + 1);
    a->base_ok = 0;
    return 1;
}
int app_reset_keys(app_t *a, const int sel[RY_POS]) {
    const uint8_t *def = a->ry.model ? a->ry.model->default_matrix : NULL;
    if (!def) { L("No built-in default layout for this model - use restore from a backup instead."); return 0; }
    if (!app_gate(a, CAP_KEYMAP)) return 0;
    int layer = app_keymap_layer(a), poss[RY_POS], n = 0;
    uint8_t km[RY_POS * 4];
    if (!app_read_layer(a, km)) return 0;
    for (int p = 0; p < RY_POS; p++) if (sel[p] && memcmp(km + p * 4, def + p * 4, 4)) poss[n++] = p;
    if (!n) { L("Already at the default layout - nothing to reset."); return 1; }
    if (!app_before_write(a)) return 0;
    for (int i = 0; i < n; i++) {
        memcpy(km + poss[i] * 4, def + poss[i] * 4, 4);
        if (!put_key(a, layer, poss[i], def + poss[i] * 4)) return 0;
    }
    if (!verify_layer(a, layer, km, poss, n)) return 0;
    L("%s %d key(s) to the default layout (profile %d).", a->ry.dry_run ? "[dry run] would reset" : "reset", n, layer + 1);
    a->base_ok = 0;
    return n;
}
int app_list_remaps(app_t *a) {
    const uint8_t *def = a->ry.model ? a->ry.model->default_matrix : NULL;
    uint8_t km[RY_POS * 4];
    if (!app_read_layer(a, km)) return -1;
    if (!def) { L("No built-in default layout for this model, so remaps cannot be detected. Current layer:"); }
    int n = 0;
    for (int p = 0; p < RY_POS; p++) {
        char nm[32], cur[48], was[48];
        if (def) {
            if (!memcmp(km + p * 4, def + p * 4, 4)) continue;
            app_pos_name(a, p, nm, sizeof nm); app_action_name(km + p * 4, cur, sizeof cur); app_action_name(def + p * 4, was, sizeof was);
            L("  %-14s pos %3d  types %-16s (default %s)", nm, p, cur, was);
        } else {
            if (!km[p * 4] && !km[p * 4 + 1] && !km[p * 4 + 2] && !km[p * 4 + 3]) continue;
            app_action_name(km + p * 4, cur, sizeof cur); L("  pos %3d  types %s", p, cur);
        }
        n++;
    }
    if (def) L(n ? "%d key(s) remapped on profile %d." : "No remaps on profile %d - default layout.", n ? n : app_keymap_layer(a) + 1, app_keymap_layer(a) + 1);
    return n;
}

/* ------------------------------------------------------------------ backup gate */
int app_gate(app_t *a, int cap) {
    const char *why;
    if (ry_can(&a->ry, cap, &why)) return 1;
    L("Blocked: %s.", why);
    return 0;
}

int app_before_write(app_t *a) {
    if (a->ry.dry_run) return 1;
    if (a->auto_backup_done) return 1;
    return app_auto_backup(a);
}

/* ------------------------------------------------------------------ magnetism */
static const char *mode_name(uint8_t m) {
    switch (m & 0x7F) { case 0: return "normal"; case 2: return "DKS"; case 3: return "mod-tap";
        case 4: return "toggle-hold"; case 5: return "toggle"; case 7: return "snap-tap"; default: return "?"; }
}

int app_show_mag(app_t *a, const char *keyspec) {
    ry_mag m; int sel[RY_POS];
    if (app_parse_keys(a, keyspec, sel) < 0) return 0;
    if (!ry_read_mag(&a->ry, &m)) { L("Reading magnetic switch settings failed."); return 0; }
    ry_ctx *c = &a->ry; char nm[32];
    L("pos  key            mode         actuate  release  RT  RT-press RT-rel   bot-dz%s%s",
      m.have_top ? "  top-dz" : "", m.have_sw ? "  switch" : "");
    for (int i = 0; i < RY_POS; i++) {
        if (!sel[i]) continue;
        app_pos_name(a, i, nm, sizeof nm);
        char extra[96] = "";
        size_t o = 0;
        if (m.have_top) o += (size_t)snprintf(extra + o, sizeof extra - o, "  %5.2f", ry_units_to_mm(c, m.topdz[i]));
        if (m.have_sw) {
            const char *sn = ry_switch_name(m.sw[i]);
            if (sn) snprintf(extra + o, sizeof extra - o, "  %s", sn);
            else snprintf(extra + o, sizeof extra - o, "  #%d", m.sw[i]);
        }
        L("%3d  %-14s %-12s %6.3f   %6.3f  %-3s %6.3f   %6.3f   %6.3f%s",
          i, nm[0] ? nm : "-", mode_name(m.mode[i]),
          ry_units_to_mm(c, m.act[i]), ry_units_to_mm(c, m.rel[i]),
          (m.mode[i] & 0x80) ? "on" : "off",
          ry_units_to_mm(c, m.rtp[i]), ry_units_to_mm(c, m.rtr[i]), ry_units_to_mm(c, m.dz[i]), extra);
    }
    return 1;
}

static int check_range(app_t *a, const char *what, double v, double lo, double hi) {
    if (v < lo || v > hi) { L("%s %.3f mm is outside the safe range %.2f - %.2f mm.", what, v, lo, hi); return 0; }
    return 1;
}

int app_set_travel(app_t *a, int op, double mm, const char *keyspec) {
    const char *what = op == MAG_ACTUATION ? "Actuation" : op == MAG_RELEASE ? "Release" :
                       op == MAG_DEADZONE ? "Bottom dead zone" : op == MAG_RT_PRESS ? "RT press" : "RT release";
    double lo = 0.1, hi = 4.0;
    if (op == MAG_DEADZONE) { lo = 0.0; hi = 1.5; }
    if (op == MAG_RT_PRESS || op == MAG_RT_REL) { lo = 0.01; hi = 2.5; }
    if (!app_gate(a, CAP_MAG)) return 0;
    if (!check_range(a, what, mm, lo, hi)) return 0;
    int sel[RY_POS], n = app_parse_keys(a, keyspec, sel);
    if (n <= 0) return 0;
    int units = ry_mm_to_units(&a->ry, mm);
    if (units > 65535) { L("Value too large for this firmware."); return 0; }
    uint16_t v[RY_POS]; uint8_t raw[256];
    if (!ry_get_mag_op(&a->ry, op, 2, raw)) { L("Read-back of current values failed; nothing written."); return 0; }
    for (int i = 0; i < RY_POS; i++) v[i] = (uint16_t)(raw[2 * i] | (raw[2 * i + 1] << 8));
    for (int i = 0; i < RY_POS; i++) if (sel[i]) v[i] = (uint16_t)units;
    if (!app_before_write(a)) return 0;
    L("%s -> %.3f mm (%d units) on %d key(s)%s", what, mm, units, n, a->ry.dry_run ? " [dry-run]" : "");
    if (!ry_write_mag_u16(&a->ry, op, v)) return 0;
    if (!a->ry.dry_run) {
        uint8_t chk[256];
        if (ry_get_mag_op(&a->ry, op, 2, chk)) {
            int bad = 0;
            for (int i = 0; i < RY_POS; i++) if (sel[i] && (chk[2 * i] | (chk[2 * i + 1] << 8)) != units) bad++;
            L(bad ? "Verify: %d key(s) did not take the new value." : "Verify: OK", bad);
        }
    }
    return 1;
}

int app_set_rt(app_t *a, int on, double press_mm, double release_mm, const char *keyspec) {
    if (!app_gate(a, CAP_MAG)) return 0;
    int sel[RY_POS], n = app_parse_keys(a, keyspec, sel);
    if (n <= 0) return 0;
    if (on && press_mm > 0 && !check_range(a, "RT press", press_mm, 0.01, 2.5)) return 0;
    if (on && release_mm > 0 && !check_range(a, "RT release", release_mm, 0.01, 2.5)) return 0;
    uint8_t mode[128];
    if (!ry_get_mag_op(&a->ry, MAG_MODE, 1, mode)) { L("Read-back of key modes failed; nothing written."); return 0; }
    for (int i = 0; i < RY_POS; i++) if (sel[i]) mode[i] = on ? (uint8_t)(mode[i] | 0x80) : (uint8_t)(mode[i] & 0x7F);
    if (!app_before_write(a)) return 0;
    L("Rapid trigger %s on %d key(s)%s", on ? "ON" : "OFF", n, a->ry.dry_run ? " [dry-run]" : "");
    if (!ry_write_mag_u8(&a->ry, MAG_MODE, mode)) return 0;
    if (on && press_mm > 0 && !app_set_travel(a, MAG_RT_PRESS, press_mm, keyspec)) return 0;
    if (on && release_mm > 0 && !app_set_travel(a, MAG_RT_REL, release_mm, keyspec)) return 0;
    return 1;
}

int app_set_top_dz(app_t *a, double mm, const char *keyspec) {
    if (!app_gate(a, CAP_TOPDZ)) return 0;
    if (!check_range(a, "Top dead zone", mm, 0.0, 1.5)) return 0;
    int units = ry_mm_to_units(&a->ry, mm);
    if (units > 255) { L("Top dead zone is a single byte on this firmware; max %.2f mm.", 255.0 / a->ry.step); return 0; }
    int sel[RY_POS], n = app_parse_keys(a, keyspec, sel);
    if (n <= 0) return 0;
    uint8_t v[128];
    if (!ry_get_mag_op(&a->ry, MAG_TOP_DZ, 1, v)) return 0;
    for (int i = 0; i < RY_POS; i++) if (sel[i]) v[i] = (uint8_t)units;
    if (!app_before_write(a)) return 0;
    L("Top dead zone -> %.3f mm on %d key(s)%s", mm, n, a->ry.dry_run ? " [dry-run]" : "");
    return ry_write_mag_u8(&a->ry, MAG_TOP_DZ, v);
}

/* ------------------------------------------------------------------ backup */
static void put_hex(FILE *f, const char *key, const uint8_t *p, int n) {
    fprintf(f, "%s=", key);
    for (int i = 0; i < n; i++) fprintf(f, "%02X", p[i]);
    fputc('\n', f);
}

int app_backup(app_t *a, const char *path) {
    ry_ctx *c = &a->ry;
    FILE *f = fopen(path, "w");
    if (!f) { L("Cannot create %s", path); return 0; }
    int save_dry = c->dry_run; c->dry_run = 0;   /* backup only issues GETs */
    time_t t = time(NULL);
    fprintf(f, "CHUM-BACKUP 1\n# created %s", ctime(&t));
    fprintf(f, "# Only GET commands were used to make this file.\n");
    fprintf(f, "id=%lu\nusb=%u\nrf=%u\nstep=%d\npid=%04X\n", (unsigned long)c->dev_id, c->usb_ver, c->rf_ver, c->step, a->cfg.pid);
    uint8_t r[64], q[1];
    int ok = 1, prof = ry_get_profile(c);
    fprintf(f, "profile=%d\n", prof);
    q[0] = CMD_GET_REPORT;    if (ry_query(c, q, 1, r)) put_hex(f, "raw.report", r, 64); else ok = 0;
    q[0] = CMD_GET_DEBOUNCE;  if (ry_query(c, q, 1, r)) put_hex(f, "raw.debounce", r, 64); else ok = 0;
    q[0] = CMD_GET_KBOPTION;  if (ry_query(c, q, 1, r)) put_hex(f, "raw.kboption", r, 64); else ok = 0;
    q[0] = CMD_GET_SLEEPTIME; if (ry_query(c, q, 1, r)) put_hex(f, "raw.sleep", r, 64); else ok = 0;
    q[0] = CMD_GET_LEDPARAM;  if (ry_query(c, q, 1, r)) put_hex(f, "raw.led", r, 64); else ok = 0;
    q[0] = CMD_GET_AUTOOSEN;  if (ry_query(c, q, 1, r)) put_hex(f, "raw.autoos", r, 64);
    static const struct { int op, bpk; } OPS[] = { {7,1},{0,2},{1,2},{2,2},{3,2},{6,2},{5,1},{9,1},{4,2},{251,1},{252,1} };
    uint8_t buf[512];
    char key[32];
    for (size_t i = 0; i < sizeof OPS / sizeof OPS[0]; i++) {
        if (OPS[i].op == 251 && !c->top_dz) continue;
        if (ry_get_mag_op(c, OPS[i].op, OPS[i].bpk, buf)) {
            snprintf(key, sizeof key, "mag.%d", OPS[i].op);
            put_hex(f, key, buf, RY_POS * OPS[i].bpk);
        } else ok = 0;
    }
    for (int l = 0; l < RY_LAYERS; l++)
        for (int s = 0; s < 4; s++) {
            if (ry_get_keymatrix(c, l, s, buf)) { snprintf(key, sizeof key, "km.%d.%d", l, s); put_hex(f, key, buf, 512); }
            else ok = 0;
        }
    for (int sys = 0; sys < 2; sys++)
        for (int l = 0; l < RY_LAYERS; l++)
            if (ry_get_fnmatrix(c, sys, l, buf)) { snprintf(key, sizeof key, "fn.%d.%d", sys, l); put_hex(f, key, buf, 512); }
    fclose(f);
    c->dry_run = save_dry;
    L(ok ? "Backup written: %s" : "Backup written with some sections missing: %s", path);
    return ok;
}

int app_auto_backup(app_t *a) {
    char path[700];
    time_t t = time(NULL); struct tm *tm = localtime(&t);
    snprintf(path, sizeof path, "%s%schum-autobackup-%lu-%04d%02d%02d-%02d%02d%02d.txt",
             a->backup_dir, a->backup_dir[0] ? "\\" : "", (unsigned long)a->ry.dev_id,
             tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec);
    L("Saving an automatic backup before the first write...");
    if (!app_backup(a, path)) { L("Automatic backup failed - aborting the write (use --no-backup to override)."); return 0; }
    a->auto_backup_done = 1;
    return 1;
}

static int unhex(const char *s, uint8_t *out, int max) {
    int n = 0;
    while (s[0] && s[1] && isxdigit((unsigned char)s[0]) && isxdigit((unsigned char)s[1]) && n < max) {
        char b[3] = { s[0], s[1], 0 }; out[n++] = (uint8_t)strtol(b, NULL, 16); s += 2;
    }
    return n;
}

static int nonzero(const uint8_t *p, int n) { for (int i = 0; i < n; i++) if (p[i]) return 1; return 0; }

int app_restore(app_t *a, const char *path, int all_son) {
    ry_ctx *c = &a->ry;
    FILE *f = fopen(path, "r");
    if (!f) { L("Cannot open %s", path); return 0; }
    if (!app_gate(a, CAP_MAG)) { fclose(f); return 0; }
    char line[4096]; int hdr = 0, written = 0;
    unsigned long id = 0;
    static uint8_t buf[600];
    if (!app_before_write(a)) { fclose(f); return 0; }
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, "CHUM-BACKUP 1")) { hdr = 1; continue; }
        if (!hdr || line[0] == '#' || !line[0]) continue;
        char *eq = strchr(line, '='); if (!eq) continue;
        *eq = 0; const char *k = line, *v = eq + 1;
        if (!strcmp(k, "id")) {
            id = strtoul(v, NULL, 10);
            if (id != c->dev_id) { L("Backup is for model id %lu but this keyboard is %lu - refusing.", id, (unsigned long)c->dev_id); fclose(f); return 0; }
            continue;
        }
        int n = unhex(v, buf, sizeof buf);
        if (!strncmp(k, "mag.", 4)) {
            int op = atoi(k + 4), bpk = (op == 7 || op == 5 || op == 9 || op == 251 || op == 252) ? 1 : 2;
            if (op == 4 || op == 5 || op == 9) continue;             /* DKS / MT / snap: kept as data only */
            if (op == 251 && !ry_can(c, CAP_TOPDZ, NULL)) continue;
            if (n != RY_POS * bpk) continue;
            if ((op == 0 || op == 1) && !nonzero(buf, n)) { L("Skipping %s: all zero (bad read?)", k); continue; }
            if (ry_set_mag_op(c, op, bpk, buf, 1)) { written++; L("restored %s", k); }
        } else if (!strncmp(k, "km.", 3)) {
            int l = k[3] - '0', s = k[5] - '0';
            if (n != 512 || l < 0 || l >= RY_LAYERS || (!all_son && s != 0)) continue;
            if (count_codes(buf) < 20) { L("Skipping %s: looks empty (bad read?)", k); continue; }
            if (ry_set_keymatrix(c, l, s, buf)) { written++; L("restored %s", k); }
        } else if (!strcmp(k, "raw.led") && n == 64 && ry_can(c, CAP_LIGHT, NULL)) {
            ry_led l = { buf[1], 4 - buf[2], buf[3], buf[4] >> 4, buf[4] & 15, buf[5], buf[6], buf[7] };
            if (ry_set_led(c, &l)) { written++; L("restored lighting"); }
        } else if (!strcmp(k, "raw.report") && n == 64 && buf[2] < 7 && ry_can(c, CAP_RATE, NULL)) {
            static const int HZ[7] = { 8000, 4000, 2000, 1000, 500, 250, 125 };
            if (ry_set_report_rate(c, HZ[buf[2]])) { written++; L("restored polling rate"); }
        } else if (!strcmp(k, "raw.kboption") && n == 64) {
            if (ry_set_kboption(c, buf)) { written++; L("restored keyboard options"); }
        } else if (!strcmp(k, "raw.debounce") && n == 64) {
            if (ry_set_debounce(c, buf[1])) { written++; L("restored debounce"); }
        } else if (!strcmp(k, "raw.sleep") && n == 64) {
            uint16_t s[4]; for (int i = 0; i < 4; i++) s[i] = (uint16_t)(buf[8 + 2 * i] | (buf[9 + 2 * i] << 8));
            if (s[0] && ry_set_sleep(c, s)) { written++; L("restored sleep timers"); }
        }
    }
    fclose(f);
    if (!hdr) { L("Not a CHUM backup file."); return 0; }
    L("Restore finished: %d section(s) %s.", written, c->dry_run ? "would be written" : "written");
    return written > 0;
}

/* ------------------------------------------------------------------ privacy listener */
int app_privacy_listen(app_t *a, int seconds, int show) {
    hid_info hi[64];
    int n = hid_enum(RY_VID, hi, 64);
    struct { hid_dev *d; int idx; long reports; long bytes; int hist[256]; } ch[16];
    int nch = 0;
    for (int i = 0; i < n && nch < 16; i++) {
        if (hi[i].usage_page < 0xFF00 || hi[i].in_len == 0) continue;
        hid_dev *d = hid_open_path(hi[i].path);
        if (!d) { L("  MI_%02d page %04X usage %04X: cannot open (%s)", hi[i].iface, hi[i].usage_page, hi[i].usage, hid_last_error()); continue; }
        memset(&ch[nch], 0, sizeof ch[nch]);
        ch[nch].d = d; ch[nch].idx = i; nch++;
    }
    if (!nch) { L("No vendor input channels could be opened."); return 0; }
    L("Listening on %d vendor channel(s) for %d s. Type normally on the keyboard now.", nch, seconds);
    L("(Standard keyboard input on MI_00 is owned by Windows and is NOT read by this tool.)");
    uint32_t end = hid_ticks_ms() + (uint32_t)seconds * 1000u;
    int shown = 0;
    uint8_t rb[1024];
    while ((int32_t)(end - hid_ticks_ms()) > 0) {
        for (int k = 0; k < nch; k++) {
            int got = hid_read_timeout(ch[k].d, rb, sizeof rb, 15);
            if (got > 0) {
                ch[k].reports++; ch[k].bytes += got;
                ch[k].hist[got > 1 ? rb[1] : rb[0]]++;
                if (show && shown < 60) {
                    char h[200]; int m = got > 24 ? 24 : got; ry_hex(h, sizeof h, rb, m);
                    L("  MI_%02d len %d: %s%s", hi[ch[k].idx].iface, got, h, got > 24 ? "..." : ""); shown++;
                }
            }
        }
    }
    int any = 0;
    for (int k = 0; k < nch; k++) {
        const hid_info *h = &hi[ch[k].idx];
        L("  MI_%02d (page %04X usage %04X): %ld report(s), %ld bytes", h->iface, h->usage_page, h->usage, ch[k].reports, ch[k].bytes);
        if (ch[k].reports) {
            any = 1;
            int best = 0; for (int b = 1; b < 256; b++) if (ch[k].hist[b] > ch[k].hist[best]) best = b;
            L("      most common leading byte: 0x%02X (%d times)", best, ch[k].hist[best]);
        }
        hid_close(ch[k].d);
    }
    if (!any) L("Result: no vendor traffic while typing - the keyboard is not streaming key data on its side channels.");
    else {
        L("Result: the keyboard sent data on a vendor channel while you typed.");
        L("        Media keys and status notices are normal here; a steady stream that follows every keypress means");
        L("        the analog key-travel stream is on. Disable it with:  chum-cli privacy --stream-off --apply");
    }
    return 1;
}
