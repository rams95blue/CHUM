/* test.c - host-side tests of CHUM protocol logic against the simulated keyboard */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/app.h"
#include "../src/x98he_matrix.h"

extern int mock_bad_checksums, mock_sets, mock_gets, mock_device_id;
void mock_reset(void);
uint8_t mock_led(int i); uint8_t mock_mode(int pos); uint16_t mock_mag16(int op, int pos);
uint8_t mock_rate(void); uint8_t mock_stream(void); const uint8_t *mock_km(int l, int s);

static int fails = 0;
#define CHECK(c, msg) do { if (c) printf("  ok   %s\n", msg); else { printf("  FAIL %s\n", msg); fails++; } } while (0)
static int quiet = 1;
static void logq(void *ctx, const char *l) { (void)ctx; if (!quiet) puts(l); }

static int posof(app_t *a, const char *name) {
    int sel[RY_POS]; if (app_parse_keys(a, name, sel) != 1) return -1;
    for (int i = 0; i < RY_POS; i++) if (sel[i]) return i;
    return -1;
}

int main(void) {
    static app_t A; app_t *a = &A;
    mock_reset();
    memset(a, 0, sizeof *a);
    ry_init(&a->ry, NULL, logq, NULL);
    snprintf(a->backup_dir, sizeof a->backup_dir, "/tmp");

    puts("[encode]");
    uint8_t pkt[64]; uint8_t c1[1] = { 0x8F };
    ry_encode(pkt, c1, 1, 0);
    CHECK(pkt[7] == (uint8_t)(0xFF - 0x8F), "Bit7 checksum of 0x8F = 0x70");
    uint8_t c2[8] = { 7, 1, 2, 3, 0x48, 1, 2, 3 };
    ry_encode(pkt, c2, 8, 1);
    unsigned s = 0; for (int i = 0; i < 8; i++) s += c2[i];
    CHECK(pkt[8] == (uint8_t)(0xFF - (s & 0xFF)) && pkt[7] == 3, "Bit8 checksum leaves byte 7 intact");

    puts("[identify]");
    CHECK(app_open(a, 0), "open + identify");
    CHECK(a->ry.dev_id == 2964 && a->ry.model->id == 2964, "model id 2964 -> X98HE");
    CHECK(a->ry.step == 100, "precision 0.01 mm (step 100)");
    CHECK(a->ry.usb_ver == 0x0502, "usb version 0x0502");

    puts("[dry-run safety]");
    a->ry.dry_run = 1; int before = mock_sets;
    app_set_travel(a, MAG_ACTUATION, 1.2, "all");
    app_set_rt(a, 1, 0.15, 0.2, "WASD");
    ry_set_report_rate(&a->ry, 1000);
    CHECK(mock_sets == before, "dry-run sends zero SET packets");
    CHECK(mock_mag16(0, posof(a, "A")) == 200, "values unchanged after dry-run");
    a->ry.dry_run = 0;

    puts("[key names]");
    CHECK(posof(a, "Esc") == 0 && posof(a, "W") >= 0 && posof(a, "Space") >= 0, "Esc=pos0, W and Space found");
    int sel[RY_POS]; int n = app_parse_keys(a, "all", sel);
    CHECK(n > 95 && n < 110, "'all' selects the real keys only (~100)");
    CHECK(app_parse_keys(a, "NotAKey", sel) < 0, "unknown key rejected");

    puts("[actuation all 1.20 mm]");
    a->auto_backup_done = 1;
    CHECK(app_set_travel(a, MAG_ACTUATION, 1.2, "all"), "set actuation");
    CHECK(mock_mag16(0, posof(a, "A")) == 120 && mock_mag16(0, posof(a, "Space")) == 120, "A and Space = 120 units");
    CHECK(mock_mag16(0, 127) == 0, "empty matrix slot untouched");
    CHECK(mock_mag16(1, posof(a, "A")) == 280, "release untouched");

    puts("[range guard]");
    before = mock_sets;
    CHECK(!app_set_travel(a, MAG_ACTUATION, 9.0, "all"), "9.0 mm rejected");
    CHECK(!app_set_travel(a, MAG_RT_PRESS, 0.0, "all"), "0.0 mm RT rejected");
    CHECK(mock_sets == before, "nothing sent for rejected values");

    puts("[rapid trigger WASD]");
    CHECK(app_set_rt(a, 1, 0.15, 0.25, "WASD"), "rt on");
    int w = posof(a, "W"), q = posof(a, "Q");
    CHECK((mock_mode(w) & 0x80) && !(mock_mode(q) & 0x80), "RT bit on W only, not Q");
    CHECK(mock_mag16(2, w) == 15 && mock_mag16(3, w) == 25, "RT sensitivities 0.15 / 0.25");
    CHECK(mock_mag16(2, q) == 30, "Q sensitivity untouched");
    CHECK(app_set_rt(a, 0, 0, 0, "W"), "rt off W");
    CHECK(!(mock_mode(w) & 0x80) && (mock_mode(posof(a, "A")) & 0x80), "W off, A still on");

    puts("[lighting]");
    ry_led l; CHECK(ry_get_led(&a->ry, &l), "read led");
    l.mode = 1; l.bright = 4; l.speed = 2; l.r = 0xFF; l.g = 0xFF; l.b = 0xFF; l.colorflag = a->ry.model->normal_flag;
    CHECK(ry_set_led(&a->ry, &l), "set static white");
    CHECK(mock_led(1) == 1 && mock_led(2) == 2 && mock_led(3) == 4, "mode/speed(inverted)/bright bytes");
    CHECK(mock_led(4) == 8 && mock_led(5) == 0xFA && mock_led(7) == 0xFA, "X98HE custom-colour flag 8 + vendor white");
    l.bright = 7; CHECK(!ry_set_led(&a->ry, &l), "brightness 7 rejected");

    puts("[rate / stream]");
    CHECK(ry_set_report_rate(&a->ry, 1000) && mock_rate() == 3, "1000 Hz -> code 3");
    CHECK(!ry_set_report_rate(&a->ry, 333), "333 Hz rejected");
    CHECK(ry_get_report_rate(&a->ry) == 1000, "read back 1000");
    CHECK(ry_set_mag_stream(&a->ry, 0) && mock_stream() == 0, "stream off");

    puts("[backup / restore round trip]");
    CHECK(app_backup(a, "/tmp/chum-test-backup.txt"), "backup");
    app_set_travel(a, MAG_ACTUATION, 3.0, "all");
    ry_set_report_rate(&a->ry, 125);
    CHECK(mock_mag16(0, posof(a, "A")) == 300, "changed to 3.0");
    CHECK(app_restore(a, "/tmp/chum-test-backup.txt", 0), "restore");
    CHECK(mock_mag16(0, posof(a, "A")) == 120 && mock_rate() == 3, "actuation 1.2 and 1000 Hz restored");
    CHECK(mock_mode(posof(a, "A")) & 0x80, "RT mode restored");
    CHECK(!memcmp(mock_km(0, 0), a->base, 512), "key matrix intact");

    puts("[remap via simple key set]");
    uint8_t cfg[4] = { 0, 0x01, 0x06, 0 };
    int caps = posof(a, "CapsLock");
    CHECK(ry_set_key_simple(&a->ry, 0, 0, caps, cfg), "Caps -> LCtrl+C");
    CHECK(!memcmp(mock_km(0, 0) + caps * 4, cfg, 4), "matrix slot updated");

    puts("[keymap: names stay physical, swap, ABNT2, guard, reset]");
    a->auto_backup_done = 1;
    CHECK(posof(a, "CapsLock") == caps, "printed name still finds the remapped Caps key");
    { uint8_t t[4]; char b[48];
      CHECK(app_parse_target(a, "LCtrl+LShift+Esc", t) && t[1] == 0x03 && t[2] == 0x29, "combo target");
      CHECK(app_parse_target(a, "Intl1", t) && t[2] == 0x87 && app_parse_target(a, "ABNT2Slash", t) && t[2] == 0x87, "ABNT2 '/ ?' = Intl1 0x87");
      CHECK(app_parse_target(a, "Fn", t) && t[0] == 10 && t[1] == 1, "Fn target");
      CHECK(app_parse_target(a, "disable", t) && !t[0] && !t[1] && !t[2] && !t[3], "disable target");
      CHECK(!app_parse_target(a, "Bogus", t), "unknown target rejected");
      CHECK(!app_parse_target(a, "A+B", t), "two plain keys rejected");
      CHECK(!strcmp(app_action_name(cfg, b, sizeof b), "LCtrl+C"), "action name LCtrl+C");
      uint8_t ra[4] = { 0, 0x40, 0x14, 0 }; CHECK(!strcmp(app_action_name(ra, b, sizeof b), "RAlt+Q"), "action name RAlt+Q"); }
    int po = posof(a, "O"), pp = posof(a, "P"), sl = posof(a, "Slash");
    uint8_t o0[4], p0[4]; memcpy(o0, mock_km(0, 0) + po * 4, 4); memcpy(p0, mock_km(0, 0) + pp * 4, 4);
    a->ry.dry_run = 1; int before2 = mock_sets;
    CHECK(app_swap(a, po, pp) && mock_sets == before2 && !memcmp(mock_km(0, 0) + po * 4, o0, 4), "dry-run swap sends nothing");
    a->ry.dry_run = 0;
    CHECK(app_swap(a, po, pp), "swap O <-> P");
    CHECK(!memcmp(mock_km(0, 0) + po * 4, p0, 4) && !memcmp(mock_km(0, 0) + pp * 4, o0, 4), "O types P, P types O");
    CHECK(posof(a, "O") == po && posof(a, "P") == pp, "names still mean the printed keys after the swap");
    CHECK(app_swap(a, posof(a, "O"), posof(a, "P")) && !memcmp(mock_km(0, 0) + po * 4, o0, 4), "swap again = back to normal");
    CHECK(!app_swap(a, po, po), "swap with itself rejected");
    CHECK(app_swap(a, po, pp), "swap O <-> P (keep for reset test)");
    { uint8_t t[4]; app_parse_target(a, "Intl1", t);
      CHECK(app_remap(a, sl, t, 0) && mock_km(0, 0)[sl * 4 + 2] == 0x87, "ABNT2: printed '/' key sends Intl1"); }
    { int fnp = -1; for (int i = 0; i < RY_POS; i++) if (mock_km(0, 0)[i * 4] == 10 && mock_km(0, 0)[i * 4 + 1] == 1) fnp = i;
      uint8_t t[4] = { 0, 0, 0x04, 0 };
      CHECK(fnp >= 0 && !app_remap(a, fnp, t, 0), "remapping the only Fn key is refused");
      CHECK(mock_km(0, 0)[fnp * 4] == 10, "Fn untouched"); }
    CHECK(app_list_remaps(a) == 4, "remaps listed: Caps, O, P, Slash");
    { int sel[RY_POS]; app_parse_keys(a, "all", sel);
      CHECK(app_reset_keys(a, sel) == 4, "reset all -> 4 keys rewritten");
      CHECK(!memcmp(mock_km(0, 0), X98HE_MATRIX, 512), "layer equals the factory layout again");
      CHECK(app_list_remaps(a) == 0, "no remaps left"); }

    puts("[profiles]");
    {
        a->ry.dry_run = 0; ry_set_profile(&a->ry, 0); a->base_ok = 0;
        app_prof pr[RY_LAYERS];
        uint8_t z[4] = { 0, 0, 0x04, 0 }; app_remap_layer(a, 0, 9, z, 0);     /* profile 1 gets one remap so the copy is visible */
        CHECK(app_profiles(a, pr, 1) == 0 && pr[0].ok && pr[1].ok, "4 profiles scanned, profile 1 active");
        CHECK(app_abnt2_profile(a, 0, 2), "ABNT2 copy onto profile 3");
        app_profiles(a, pr, 1);
        CHECK(pr[2].abnt2 == 1 && pr[0].abnt2 == 0, "profile 3 has the Intl1 slash, profile 1 does not");
        CHECK(pr[2].remaps == pr[0].remaps + 1, "profile 3 = profile 1 + the slash fix");
        CHECK(app_keymap_layer(a) == 0, "active profile untouched by the copy");
        CHECK(app_set_profile(a, 2) && app_keymap_layer(a) == 2, "switch to profile 3");
        CHECK(!app_copy_profile(a, 1, 1), "copy onto itself refused");
        app_set_profile(a, 0);
        app_remap_layer(a, 0, 9, X98HE_MATRIX + 9 * 4, 0);
        CHECK(!memcmp(mock_km(0, 0), X98HE_MATRIX, 512), "profile 1 back to factory");
    }

    puts("[unknown model]");
    app_close(a); mock_device_id = 3999;
    memset(a, 0, sizeof *a); ry_init(&a->ry, NULL, logq, NULL);
    CHECK(app_open(a, 0) && !a->ry.model->known, "unknown id -> generic model");
    CHECK(a->ry.model->normal_flag == 7 && a->ry.model->dazzle_flag == 8, "generic colour flags (base class)");
    CHECK(app_load_base(a), "layout read from device matrix");

    puts("[long position list from the GUI]");
    { char spec[2048]; size_t o = 0; int cnt = 0;
      for (int p = 0; p < RY_POS; p++) { const uint8_t *m = a->base + p * 4; if (m[0] || m[1] || m[2] || m[3]) { o += (size_t)snprintf(spec + o, sizeof spec - o, "%spos:%d", o ? "," : "", p); cnt++; } }
      int sel2[RY_POS]; CHECK(app_parse_keys(a, spec, sel2) == cnt && cnt > 90, "~100 pos:N entries parsed"); }

    puts("[catalogue gating]");
    app_close(a); mock_device_id = 1466;   /* AttackShark K85, YC500 family */
    memset(a, 0, sizeof *a); ry_init(&a->ry, NULL, logq, NULL); a->auto_backup_done = 1;
    CHECK(app_open(a, 0) && a->ry.model->known && a->ry.model->fam == 'Y', "1466 -> YC500 family");
    before = mock_sets;
    CHECK(!app_set_travel(a, MAG_ACTUATION, 1.0, "all"), "YC500 magnetism write blocked");
    CHECK(mock_sets == before, "nothing sent to YC500 board");
    app_close(a); mock_device_id = 2642;   /* AGK75 U2, 16-bit top dead zone */
    memset(a, 0, sizeof *a); ry_init(&a->ry, NULL, logq, NULL); a->auto_backup_done = 1;
    CHECK(app_open(a, 0) && a->ry.model->fam == 'T', "2642 -> T family");
    CHECK(!ry_can(&a->ry, CAP_TOPDZ, NULL) && ry_can(&a->ry, CAP_MAG, NULL), "T: top dead zone blocked, magnetism allowed");
    app_close(a); mock_device_id = 2600;   /* MonsGeek FUN60 PRO: LED flags 7/8 */
    memset(a, 0, sizeof *a); ry_init(&a->ry, NULL, logq, NULL);
    CHECK(app_open(a, 0) && a->ry.model->normal_flag == 8 && a->ry.model->dazzle_flag == 7, "2600 LED flags 7/8");
    CHECK(ry_catalogue_count() == 526, "526 models in catalogue");

    printf("\nchecksum errors seen by keyboard: %d\n", mock_bad_checksums);
    if (mock_bad_checksums) fails++;
    printf("%s (%d failure(s)); %d SET / %d GET packets exchanged\n", fails ? "FAILED" : "ALL PASSED", fails, mock_sets, mock_gets);
    return fails != 0;
}
