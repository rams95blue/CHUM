/* cli.c - CHUM command line. Every command that changes the keyboard is a DRY RUN unless --apply is given. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"

#define VERSION "1.9.0"

static void out(void *ctx, const char *line) { (void)ctx; puts(line); fflush(stdout); }

static void usage(void) {
    puts(
"CHUM " VERSION " - offline magnetic-switch trainer for RY5088 keyboards (526 models: Attack Shark X98HE and co)\n"
"No network code, no installer, no autostart, no background process.\n"
"\n"
"Read-only:\n"
"  chum-cli list                         list the keyboard's USB HID channels (sends nothing)\n"
"  chum-cli info                         model id, firmware, polling, lighting, options\n"
"  chum-cli keys                         key positions of the current profile\n"
"  chum-cli remaps                       list keys that no longer type their printed legend\n"
"  chum-cli profiles                     what each of the 4 onboard profiles holds\n"
"  chum-cli mag [--keys SPEC]            magnetic switch settings per key\n"
"  chum-cli backup FILE                  save everything readable to a text file\n"
"  chum-cli privacy [--seconds N] [--show]   listen to the vendor channels while you type\n"
"\n"
"Changes (DRY RUN unless --apply; an automatic backup is written before the first real change):\n"
"  chum-cli actuation MM  [--keys SPEC]  actuation point, e.g. 1.2\n"
"  chum-cli release MM    [--keys SPEC]  release point\n"
"  chum-cli deadzone MM   [--keys SPEC]  bottom dead zone\n"
"  chum-cli topdz MM      [--keys SPEC]  top dead zone (if firmware supports it)\n"
"  chum-cli rt on|off [--press MM] [--release MM] [--keys SPEC]   rapid trigger\n"
"  chum-cli rate HZ                      8000 4000 2000 1000 500 250 125\n"
"  chum-cli debounce N\n"
"  chum-cli profile 1-4                  switch active onboard profile\n"
"  chum-cli copy-profile FROM TO         copy one profile's key map onto another\n"
"  chum-cli abnt2-profile TO [--from N]  copy the active (or N) profile to TO and make it the ABNT2 one:\n"
"                                        the printed '/' sends Intl1 there. Keep the other for US/ANSI.\n"
"  chum-cli light MODE [--bright 0-4] [--speed 0-4] [--color RRGGBB|rainbow] [--option N]\n"
"  chum-cli os win|mac                   Fn-row / modifier OS mode\n"
"  chum-cli wasd-swap on|off             swap WASD and arrow keys\n"
"\nKey remapping (active profile; KEY = the key as PRINTED, even if it was remapped before):\n"
"  chum-cli remap KEY TARGET [--force]   TARGET: key name, combo like LCtrl+C, 0x87, Fn or 'disable'\n"
"  chum-cli swap KEY1 KEY2               swap what two keys type, e.g.  swap O P\n"
"  chum-cli reset-keys SPEC              put keys back to the default layout (all = every key)\n"
"  chum-cli abnt2 [--altgr]              ANSI board + Windows 'Portuguese (Brazil ABNT2)': makes the\n"
"                                        printed '/' key type '/ ?' (sends Intl1 0x87; --altgr sends\n"
"                                        RAlt+Q instead, which always works but has no '?';\n"
"                                        --any sends the NUMPAD slash: '/' in EVERY Windows layout, no '?')\n"
"\n"
"  chum-cli restore FILE [--all-son]     write a backup back to the keyboard\n"
"  chum-cli privacy --stream-off         turn the analog key-travel stream off\n"
"  chum-cli factory-reset --confirm-reset\n"
"\n"
"Options: --apply  --verbose  --pid XXXX  --no-backup  --backup-dir DIR\n"
"Key SPEC: all (default) | WASD | comma list of names (W,A,S,D,Space,LShift) | pos:N\n"
"ABNT2 names: Intl1 (= ABNT2Slash, the '/ ?' key) and NonUSBackslash (= ABNT2Backslash, the '\\ |' key)\n"
"Light modes: Off Static Breath Neon Wave Ripple Raindrop Snake Reactive Converge SineWave Kaleidoscope\n"
"             LineWave Laser CircleWave Dazzle RainDown Meteor ReactiveOff Train Fireworks (or 0-25)\n");
}

static const char *opt(int argc, char **argv, const char *name) {
    for (int i = 1; i < argc - 1; i++) if (!strcmp(argv[i], name)) return argv[i + 1];
    return NULL;
}
static int flag(int argc, char **argv, const char *name) {
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], name)) return 1;
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2 || !strcmp(argv[1], "-h") || !strcmp(argv[1], "--help") || !strcmp(argv[1], "help")) { usage(); return 0; }
    static app_t A; app_t *a = &A;
    memset(a, 0, sizeof *a);
    ry_init(&a->ry, NULL, out, NULL);
    a->ry.verbose = flag(argc, argv, "--verbose");
    a->ry.dry_run = !flag(argc, argv, "--apply");
    if (flag(argc, argv, "--no-backup")) a->auto_backup_done = 1;
    const char *bd = opt(argc, argv, "--backup-dir");
    snprintf(a->backup_dir, sizeof a->backup_dir, "%s", bd ? bd : "");
    const char *pids = opt(argc, argv, "--pid");
    uint16_t pid = pids ? (uint16_t)strtoul(pids, NULL, 16) : 0;
    const char *cmd = argv[1];
    const char *keys = opt(argc, argv, "--keys");

    if (!strcmp(cmd, "list")) return app_list(a) ? 0 : 1;

    if (!app_open(a, pid)) return 2;
    int rc = 0;
    if (a->ry.dry_run && strcmp(cmd, "info") && strcmp(cmd, "keys") && strcmp(cmd, "mag") && strcmp(cmd, "backup") && strcmp(cmd, "remaps") && strcmp(cmd, "profiles") &&
        !(strcmp(cmd, "privacy") == 0 && !flag(argc, argv, "--stream-off")))
        puts("DRY RUN - nothing will be written. Add --apply to really change the keyboard.");
    if (!a->ry.model->known && !a->ry.dry_run && strcmp(cmd, "backup") && strcmp(cmd, "privacy")) {
        printf("Note: model id %lu is not in the built-in catalogue (%d models); generic RY5088 protocol will be used.\n",
               (unsigned long)a->ry.dev_id, ry_catalogue_count());
    }

    if (!strcmp(cmd, "info")) rc = !app_info(a);
    else if (!strcmp(cmd, "keys")) {
        if (!app_load_base(a)) rc = 1;
        else {
            uint8_t km[RY_POS * 4]; int live = app_read_layer(a, km);
            char nm[32], act[48], an[48];
            for (int i = 0; i < RY_POS; i++) {
                app_pos_name(a, i, nm, sizeof nm); if (!nm[0]) continue;
                app_action_name(km + i * 4, act, sizeof act);
                const uint8_t *nmx = app_names_matrix(a);
                if (live && nmx && memcmp(km + i * 4, nmx + i * 4, 4)) printf("pos %3d  %-14s -> types %s\n", i, nm, act);
                else printf("pos %3d  %s\n", i, nm);
                (void)an;
            }
        }
    }
    else if (!strcmp(cmd, "mag")) rc = !app_show_mag(a, keys);
    else if (!strcmp(cmd, "backup")) { if (argc < 3) { usage(); rc = 1; } else rc = !app_backup(a, argv[2]); }
    else if (!strcmp(cmd, "restore")) { if (argc < 3) { usage(); rc = 1; } else rc = !app_restore(a, argv[2], flag(argc, argv, "--all-son")); }
    else if (!strcmp(cmd, "actuation") || !strcmp(cmd, "release") || !strcmp(cmd, "deadzone")) {
        if (argc < 3) { usage(); rc = 1; }
        else {
            int op = !strcmp(cmd, "actuation") ? MAG_ACTUATION : !strcmp(cmd, "release") ? MAG_RELEASE : MAG_DEADZONE;
            rc = !app_set_travel(a, op, atof(argv[2]), keys);
        }
    }
    else if (!strcmp(cmd, "topdz")) { if (argc < 3) { usage(); rc = 1; } else rc = !app_set_top_dz(a, atof(argv[2]), keys); }
    else if (!strcmp(cmd, "rt")) {
        if (argc < 3) { usage(); rc = 1; }
        else {
            const char *p = opt(argc, argv, "--press"), *r = opt(argc, argv, "--release");
            rc = !app_set_rt(a, !strcmp(argv[2], "on"), p ? atof(p) : 0, r ? atof(r) : 0, keys);
        }
    }
    else if (!strcmp(cmd, "rate")) { if (argc < 3) rc = 1; else if (app_gate(a, CAP_RATE) && app_before_write(a)) rc = !ry_set_report_rate(&a->ry, atoi(argv[2])); else rc = 1; }
    else if (!strcmp(cmd, "debounce")) { if (argc < 3) rc = 1; else if (app_gate(a, CAP_OPTIONS) && app_before_write(a)) rc = !ry_set_debounce(&a->ry, atoi(argv[2])); else rc = 1; }
    else if (!strcmp(cmd, "profile")) {
        int p = argc >= 3 ? atoi(argv[2]) : 0;
        if (p < 1 || p > 4) { puts("Profile must be 1-4."); rc = 1; }
        else rc = app_before_write(a) ? !app_set_profile(a, p - 1) : 1;
    }
    else if (!strcmp(cmd, "profiles")) { app_prof pr[RY_LAYERS]; app_profiles(a, pr, 1); }
    else if (!strcmp(cmd, "copy-profile") || !strcmp(cmd, "abnt2-profile")) {
        int ab = !strcmp(cmd, "abnt2-profile");
        const char *fo = opt(argc, argv, "--from");
        int from = ab ? (fo ? atoi(fo) - 1 : app_keymap_layer(a)) : (argc >= 3 ? atoi(argv[2]) - 1 : -1);
        int to = argc >= (ab ? 3 : 4) ? atoi(argv[ab ? 2 : 3]) - 1 : -1;
        rc = ab ? !app_abnt2_profile(a, from, to) : !app_copy_profile(a, from, to);
        if (!rc && ab) printf("Switch with  chum-cli profile %d --apply  when Windows is on ABNT2, and back to %d for US.\n", to + 1, from + 1);
    }
    else if (!strcmp(cmd, "light")) {
        if (argc < 3) { usage(); rc = 1; }
        else {
            ry_led l;
            if (!app_gate(a, CAP_LIGHT) || !ry_get_led(&a->ry, &l)) { rc = 1; goto done; }
            int m = ry_light_from_name(argv[2]);
            if (m < 0 || m == 13 || m == 20 || m == 21 || m == 22 || m == 25) {
                puts("Unknown or unsupported mode here (music/screen/picture modes need the host software)."); rc = 1; goto done;
            }
            l.mode = m;
            const char *b = opt(argc, argv, "--bright"), *s = opt(argc, argv, "--speed"), *c = opt(argc, argv, "--color"), *o = opt(argc, argv, "--option");
            if (b) l.bright = atoi(b);
            if (s) l.speed = atoi(s);
            if (o) l.option = atoi(o);
            if (c) {
                if (!strcmp(c, "rainbow")) l.colorflag = a->ry.model->dazzle_flag;
                else {
                    unsigned v = (unsigned)strtoul(c[0] == '#' ? c + 1 : c, NULL, 16);
                    l.r = (uint8_t)(v >> 16); l.g = (uint8_t)(v >> 8); l.b = (uint8_t)v;
                    l.colorflag = a->ry.model->normal_flag;
                }
            }
            if (app_before_write(a)) {
                printf("Lighting -> %s, brightness %d, speed %d, %s\n", ry_light_name(l.mode), l.bright, l.speed,
                       l.colorflag == a->ry.model->dazzle_flag ? "rainbow" : "custom colour");
                rc = !ry_set_led(&a->ry, &l);
            } else rc = 1;
        }
    }
    else if (!strcmp(cmd, "os") || !strcmp(cmd, "wasd-swap")) {
        uint8_t o[6];
        if (argc < 3 || !app_gate(a, CAP_OPTIONS) || !ry_get_kboption(&a->ry, o)) { rc = 1; goto done; }
        if (!strcmp(cmd, "os")) o[1] = !strcmp(argv[2], "mac") ? 1 : 0;
        else o[5] = !strcmp(argv[2], "on") ? 1 : 0;
        if (o[4] > 5) o[4] = 0;
        rc = app_before_write(a) ? !ry_set_kboption(&a->ry, o) : 1;
    }
    else if (!strcmp(cmd, "remap") || !strcmp(cmd, "swap") || !strcmp(cmd, "abnt2")) {
        int want = !strcmp(cmd, "abnt2") ? 2 : 4;
        if (argc < want) { usage(); rc = 1; goto done; }
        if (!app_gate(a, CAP_KEYMAP)) { rc = 1; goto done; }
        int sel[RY_POS], pos[2], np = 0;
        const char *k1 = !strcmp(cmd, "abnt2") ? "Slash" : argv[2];
        for (int t = 0; t < (!strcmp(cmd, "swap") ? 2 : 1); t++) {
            int n = app_parse_keys(a, t ? argv[3] : k1, sel);
            if (n != 1) { printf("'%s' must name exactly one key.\n", t ? argv[3] : k1); rc = 1; goto done; }
            for (int i = 0; i < RY_POS; i++) if (sel[i]) pos[np++] = i;
        }
        if (!strcmp(cmd, "swap")) rc = !app_swap(a, pos[0], pos[1]);
        else {
            uint8_t cfg[4];
            const char *tgt = !strcmp(cmd, "abnt2") ? (flag(argc, argv, "--altgr") ? "RAlt+Q" : flag(argc, argv, "--any") ? "KP/" : "Intl1") : argv[3];
            if (!app_parse_target(a, tgt, cfg)) { rc = 1; goto done; }
            rc = !app_remap(a, pos[0], cfg, flag(argc, argv, "--force"));
            if (!rc && !strcmp(cmd, "abnt2") && !flag(argc, argv, "--any"))
                puts("Note: with ABNT2 the printed '/' key used to type ';' - after this, ';' and ':' need another key\n"
                     "      (e.g.  chum-cli remap ScrollLock Slash --apply  puts ';' on Scroll Lock).\n"
                     "      If the key goes dead, this firmware ignores Intl1: run  chum-cli abnt2 --altgr --apply");
        }
    }
    else if (!strcmp(cmd, "remaps")) rc = app_list_remaps(a) < 0;
    else if (!strcmp(cmd, "reset-keys")) {
        int sel[RY_POS];
        if (app_parse_keys(a, argc > 2 ? argv[2] : "all", sel) <= 0) { rc = 1; goto done; }
        rc = !app_reset_keys(a, sel);
    }
    else if (!strcmp(cmd, "privacy")) {
        if (flag(argc, argv, "--stream-off")) {
            if (app_gate(a, CAP_MAG) && app_before_write(a)) rc = !ry_set_mag_stream(&a->ry, 0); else rc = 1;
            if (!rc) puts(a->ry.dry_run ? "Would send: magnetism stream OFF" : "Magnetism stream OFF sent.");
        } else {
            const char *s = opt(argc, argv, "--seconds");
            app_close(a);   /* listener opens its own handles */
            rc = !app_privacy_listen(a, s ? atoi(s) : 15, flag(argc, argv, "--show"));
            return rc;
        }
    }
    else if (!strcmp(cmd, "factory-reset")) {
        if (!flag(argc, argv, "--confirm-reset")) { puts("Add --confirm-reset (and --apply) to really factory-reset."); rc = 1; }
        else if (app_gate(a, CAP_OPTIONS) && app_before_write(a)) rc = !ry_factory_reset(&a->ry); else rc = 1;
    }
    else { usage(); rc = 1; }

done:
    if (!a->ry.dry_run && a->ry.writes_done) printf("%d packet(s) written.\n", a->ry.writes_done);
    app_close(a);
    return rc;
}
