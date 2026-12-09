/* gui.c - CHUM GUI: keygen / cracktro style front end (pure Win32 + GDI, double-buffered).
 * Header: chrome logo over a parallax starfield and copper bars.  Body: glitched key map you can click,
 * NFO-style panels, INFO line that explains whatever is under the mouse, sine-wave greetz scroller.
 * All keyboard I/O runs on a worker thread. */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "app.h"
#include "kbart_map.h"
#include "help_text.h"
#include "music.h"
#include "x98he_matrix.h"


/* ------------------------------------------------------------------ palette */
/* three themes, cross-faded every frame:
 *   IDLE  - no link: blue terminal
 *   WATER - link up: "chum in the water", teal / aquamarine, underwater scene
 *   BLOOD - a write is in progress: the shark is feeding */
enum { P_VOID, P_PANEL, P_GRID, P_BORDER, P_BORDER2, P_ACCENT, P_CYAN, P_ICE, P_TEXT, P_DIM, P_DEEP, P_N };
static const COLORREF PAL[3][P_N] = {
    { RGB(0, 2, 8),  RGB(2, 7, 18),  RGB(7, 16, 34),  RGB(28, 64, 120),  RGB(12, 30, 62), RGB(46, 155, 255), RGB(64, 214, 255),
      RGB(205, 238, 255), RGB(150, 190, 230), RGB(64, 96, 140),  RGB(1, 6, 16) },
    { RGB(0, 22, 30), RGB(2, 32, 42), RGB(6, 46, 58), RGB(30, 140, 150), RGB(10, 66, 76), RGB(30, 210, 190), RGB(90, 250, 226),
      RGB(215, 255, 248), RGB(150, 222, 212), RGB(60, 140, 140), RGB(0, 14, 20) },
    { RGB(16, 0, 3), RGB(24, 3, 7),  RGB(40, 8, 14),  RGB(150, 26, 40),  RGB(70, 10, 18), RGB(225, 40, 52),  RGB(255, 92, 92),
      RGB(255, 222, 222), RGB(232, 160, 160), RGB(140, 60, 70),  RGB(12, 0, 2) },
};
static COLORREF g_pal[P_N];
static float g_tw = 0, g_tb = 0;          /* water / blood cross-fade 0..1 */
#define C_VOID    g_pal[P_VOID]
#define C_PANEL   g_pal[P_PANEL]
#define C_GRID    g_pal[P_GRID]
#define C_BORDER  g_pal[P_BORDER]
#define C_BORDER2 g_pal[P_BORDER2]
#define C_ACCENT  g_pal[P_ACCENT]
#define C_CYAN    g_pal[P_CYAN]
#define C_ICE     g_pal[P_ICE]
#define C_TEXT    g_pal[P_TEXT]
#define C_DIM     g_pal[P_DIM]
#define C_DEEP    g_pal[P_DEEP]
#define C_HOT     RGB(255, 255, 255)
#define SURF 24                           /* water surface line in the header (unscaled px) */

#define WIN_W 1000
#define WIN_H 806
#define HDR_H 128
#define MAP_X 60
#define MAP_Y 156

enum {
    ID_CONNECT = 100, ID_ACT, ID_REL, ID_RT, ID_RTP, ID_RTR, ID_RATE, ID_INJECT, ID_READ,
    ID_LMODE, ID_BRIGHT, ID_SPEED, ID_SPECTRUM, ID_COLOR, ID_TRANSMIT,
    ID_SNIFF, ID_KILL, ID_BACKUP, ID_RESTORE, ID_DRY, ID_LOG,
    ID_SEL_ALL, ID_SEL_WASD, ID_SEL_NONE, ID_SEL_INV, ID_MAP,
    ID_HELP, ID_MUSIC, ID_MIN, ID_CLOSE, ID_ASK_OK, ID_ASK_CANCEL, ID_ASK_EDIT, ID_KEYTEST,
    ID_MODE_TUNE, ID_MODE_REMAP, ID_RM_TO, ID_RM_DISABLE, ID_RM_RESET1, ID_RM_RESETALL, ID_RM_UNDO, ID_RM_LAYOUT, ID_KT_RESET,
    ID_MSG_YES, ID_MSG_NO, ID_POP_CLOSE, ID_PROF1, ID_PROF2, ID_PROF3, ID_PROF4, ID_MSG_ALT
};
#define TIMER_QUIT 7
#define WM_APP_MUSIC (WM_APP + 5)
#define WM_APP_LOG   (WM_APP + 1)
#define WM_APP_STATE (WM_APP + 2)
#define WM_APP_DONE  (WM_APP + 3)
#define WM_APP_HOVER (WM_APP + 4)
#define TIMER_ANIM   1

/* ------------------------------------------------------------------ state */
typedef struct {
    int ok; uint32_t id; char model[96]; char fam; int known; uint16_t usb, pid; int step, top_dz;
    ry_mag mag; int have_mag;
    uint8_t base[RY_POS * 4]; int base_ok;
    int rate; ry_led led; int have_led;
    int prof, prof_ok; app_prof profs[RY_LAYERS];           /* the 4 onboard key maps */
} dev_state;

static HINSTANCE g_inst;
static HWND g_main, g_log, g_map, g_edit[4];
static HFONT g_font, g_fontb, g_fontsm, g_fontscroll, g_fonttitle;
static int g_dpi = 96;
static app_t A;
static volatile LONG g_busy = 0;
static dev_state g_state;
static HWND g_hover = NULL;
static int g_anim = 0, g_dry = 0, g_rt = 0, g_rainbow = 1, g_music = 2;   /* 2 = music + sounds (default, 0.25 volume), 1 = sounds only, 0 = silent */
static void sfx(int s, int semis) { chum_music_sfx(s, semis); }
static char g_msg_yes[24], g_msg_no[24], g_msg_alt[24]; static int g_pick_open = 0;   /* themed popups */
static int g_follow = 0, g_follow_ansi = -1, g_follow_last = -1, g_follow_stable = 0;   /* profiles follow the Windows layout */
static HKL g_hkl;                                                     /* CHUM's own keyboard layout, for BLANK tags */
static volatile LONG g_wav_ready = 0;
static int g_feed = 0, g_feed_hold = 0; static float g_feed_lvl = 0; /* 2 = real write, 1 = dry-run write */
static int g_ratesel = 0, g_lmodesel = 4;
static COLORREF g_color = RGB(46, 155, 255);
static COLORREF g_custom[16];
static char g_status[64] = "OFFLINE", g_sniff[64] = "not run", g_info[300] = "";
static int g_hovkey = -1;                 /* art mode: hotspot index; grid mode: matrix position */
static int g_selhot[KBART_NHOT];           /* art mode selection */
static int g_selpos[RY_POS];              /* grid mode selection */
static int g_hotpos[KBART_NHOT];          /* hotspot -> matrix position (-1 unknown) */
static HBITMAP g_logo, g_logo_r, g_logo_c, g_grain[4]; static int g_logo_w, g_logo_h;
static float g_meters[8], g_mlevel, g_beatph, g_beat_flash; static int g_beat = -1, g_mg_cool = 0;   /* what the music is doing */
static HFONT g_fontcap, g_fontcap2;          /* keycap legends */
static int g_gen_ok = 0;
enum { MODE_TUNE, MODE_REMAP, MODE_TEST };
static int g_mode = MODE_TUNE;            /* what clicks on the key map do */
static int g_drag = 0, g_drag_x, g_drag_y, g_drag_moved = 0;   /* REMAP: dragging a picked key onto another */
static volatile LONG g_job_err = 0; static int g_last_kind = -1, g_last_kop = 0, g_last_dry = 0, g_last_p1 = -1, g_last_p2 = -1;  /* for the music cues */
typedef struct { short x, y, w, h; } krect;
static krect g_genr[RY_POS];          /* generated-art key rectangles, unscaled */
static float g_star[3][60][2];

static const int RATES[] = { 8000, 4000, 2000, 1000, 500, 250, 125 };
static const int LMODES[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 14, 15, 16, 17, 18, 19, 23, 24 };
#define NLMODES ((int)(sizeof LMODES / sizeof LMODES[0]))

static int S(int v) { return MulDiv(v, g_dpi, 96); }
static RECT R(int x, int y, int w, int h) { RECT r = { S(x), S(y), S(x + w), S(y + h) }; return r; }
static int art_mode(void) { return !g_state.ok || g_state.id == 2964; }
static int gen_mode(void) { return !art_mode() && g_gen_ok; }       /* other boards: art generated from the part number */

/* ------------------------------------------------------------------ help strings (INFO line) */
static const char *prof_help(int i) {
    static char b[320]; char what[120];
    if (!g_state.ok || !g_state.prof_ok) {
        snprintf(b, sizeof b, "PROFILE %d: the keyboard stores 4 separate key maps. Establish the link to see and switch them.", i + 1); return b; }
    const app_prof *p = &g_state.profs[i];
    if (!p->remaps && !p->abnt2) snprintf(what, sizeof what, "stock layout");
    else snprintf(what, sizeof what, "%d remapped key(s)%s", p->remaps,
                  p->abnt2 ? ", ABNT2 keys (they type nothing in US/ANSI layouts)" : p->anyslash ? ", any-layout '/'" : "");
    snprintf(b, sizeof b, "PROFILE %d%s: %s.  %s  Amber dot = ABNT2, cyan dot = remapped.%s", i + 1, i == g_state.prof ? " (active)" : "", what,
             i == g_state.prof ? "Remaps you make go here." : "Click to switch the keyboard to it.",
             g_follow ? "  AUTO: CHUM switches with the Windows layout." : "");
    return b;
}
static const char *help_for(int id) {
    if (id >= ID_PROF1 && id <= ID_PROF4) return prof_help(id - ID_PROF1);
    switch (id) {
    case ID_CONNECT:  return g_state.ok ? "CUT THE LINE: closes the USB channel to the keyboard and drops back to offline. Nothing is written."
                                    : "ESTABLISH LINK: finds the keyboard on USB and READS its settings. Nothing is written. Plug in by cable first.";
    case ID_ACT:      return "ACTUATION (mm): how deep a key travels before it registers. Lower = faster & twitchier, higher = fewer accidental presses.";
    case ID_REL:      return "RELEASE (mm): the depth at which the key counts as let go again (normal mode). Usually a bit above the actuation point.";
    case ID_RT:       return "RAPID TRIGGER: key resets the instant it starts rising and re-fires the instant it goes down again - no fixed points. Great for games.";
    case ID_RTP:      return "RT PRESS (mm): with rapid trigger on, how far the key must move DOWN to fire again. Smaller = more sensitive.";
    case ID_RTR:      return "RT RELEASE (mm): with rapid trigger on, how far the key must move UP to reset. Smaller = faster counter-strafing.";
    case ID_RATE:     return "POLL RATE: how often the keyboard reports to the PC. 8000 Hz = lowest latency; 1000 Hz is lighter on CPU / older games. Right-click = back.";
    case ID_INJECT:   return "INJECT: writes actuation / release / rapid trigger / poll rate to the SELECTED keys (none selected = all keys). Backup first, then verify.";
    case ID_READ:     return "READ BACK: re-reads everything from the keyboard and refreshes the panels and the key map. Read-only.";
    case ID_LMODE:    return "MODE: the lighting effect stored on the keyboard (Static, Breath, Wave, Ripple, Reactive...). Left-click next, right-click previous.";
    case ID_BRIGHT:   return "BRIGHTNESS: 5 steps. Click or drag on the bar. 0 = dimmest, not off - pick mode 'Off' to switch lighting off.";
    case ID_SPEED:    return "SPEED: animation speed of the lighting effect, 5 steps. Ignored by static modes.";
    case ID_SPECTRUM: return "SPECTRUM: RAINBOW lets the effect cycle colours; MONO uses the single colour from the swatch next to it.";
    case ID_COLOR:    return "COLOUR: pick the single colour used in MONO mode - a swatch grid, or type #RRGGBB.";
    case ID_TRANSMIT: return "TRANSMIT: writes the lighting mode, brightness, speed and colour to the keyboard.";
    case ID_SNIFF:    return "SNIFF 15s: listens to the keyboard's hidden vendor channels while you type, to see if it streams key data on the side. Read-only.";
    case ID_KILL:     return "KILL STREAM: tells the keyboard to stop its analog key-travel stream (command 0x1B 00), closing that side channel.";
    case ID_BACKUP:   return "DUMP BACKUP: saves every readable setting (keys, magnetic switches, lighting, options) to a plain text file. Read-only.";
    case ID_RESTORE:  return "RESTORE: writes a CHUM backup file back to the keyboard. Refuses backups made from a different model.";
    case ID_DRY:      return "DRY RUN: when ON, nothing is sent - CHUM prints the exact packets it WOULD write in the terminal. Safe for testing.";
    case ID_SEL_ALL:  return "ALL: select every key on the map. Changes from INJECT then apply to the whole keyboard.";
    case ID_SEL_WASD: return "WASD: select W, A, S, D - the usual keys to give rapid trigger in shooters.";
    case ID_SEL_NONE: return "NONE: clear the selection. With nothing selected, INJECT applies to all keys.";
    case ID_SEL_INV:  return "INVERT: flip the selection (selected keys become unselected and vice versa).";
    case ID_KEYTEST:  return "TEST mode: press keys and watch them light up: printed key -> code the keyboard sends -> what Windows typed. Read-only, sees keys only while CHUM has focus.";
    case ID_MODE_TUNE:  return "TUNE mode: click keys to choose which ones ACTUATION / RAPID TRIGGER apply to. Nothing selected = all keys.";
    case ID_MODE_REMAP: return "REMAP mode: click a key, then click another (or drag one onto another) to SWAP them. The buttons change the picked key.";
    case ID_RM_TO:      return "REMAP TO: type what the picked key should send (P, LCtrl+C, Esc, Intl1, Fn, disable ...).";
    case ID_RM_DISABLE: return "DISABLE: the picked key sends nothing.";
    case ID_RM_RESET1:  return "RESET KEY: the picked key goes back to its printed legend.";
    case ID_RM_RESETALL:return "RESET ALL: every remapped key on this profile goes back to the factory layout.";
    case ID_RM_UNDO:    return "UNDO: puts back the keys the last remap / swap / reset changed.";
    case ID_RM_LAYOUT:  return "LAYOUT: ABNT2 (Portuguese-Brazil) keys, a '/' for every layout, and PROFILES: keep ABNT2 on its own profile so US/ANSI keeps working.";
    case ID_KT_RESET:   return "CLEAR: forget which keys were seen, to start a new sweep.";
    case ID_MAP:      return "KEY MAP: click to select keys. RIGHT-CLICK a key: remap / swap / ABNT2 / reset / undo. Bars = actuation depth, RT = rapid trigger, amber tag = remapped, red struck tag = types nothing in your current Windows layout.";
    case ID_HELP:     return "README.NFO: full guide to every feature, plus what CHUM does and does not do.";
    case ID_MUSIC:    return "SOUND: music + interface sounds (default, 25% volume) -> sounds only -> silent. All synthesised in code, no files, no network.";
    case ID_MIN:      return "Minimise CHUM.";
    case ID_CLOSE:    return "Quit CHUM. Nothing keeps running in the background.";
    case ID_LOG:      return "TERMINAL: every action and every packet decision is logged here.";
    }
    return "hover anything to learn what it does.";
}

/* ------------------------------------------------------------------ logging (worker -> UI) */
static void gui_log(void *ctx, const char *line) {
    (void)ctx;
    if (strstr(line, "FAIL") || strstr(line, "failed") || strstr(line, "Refusing") || strstr(line, "Could not") || strstr(line, "not found"))
        InterlockedExchange(&g_job_err, 1);
    size_t n = strlen(line);
    char *p = (char *)malloc(n + 16);
    if (!p) return;
    time_t t = time(NULL); struct tm *tm = localtime(&t);
    snprintf(p, n + 16, "%02d:%02d:%02d %s", tm->tm_hour, tm->tm_min, tm->tm_sec, line);
    PostMessageA(g_main, WM_APP_LOG, 0, (LPARAM)p);
}
#define LOG(...) ry_logf(&A.ry, __VA_ARGS__)

static void append_log(const char *s) {
    int len = GetWindowTextLengthA(g_log);
    if (len > 120000) { SendMessageA(g_log, EM_SETSEL, 0, 40000); SendMessageA(g_log, EM_REPLACESEL, FALSE, (LPARAM)""); len = GetWindowTextLengthA(g_log); }
    SendMessageA(g_log, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageA(g_log, EM_REPLACESEL, FALSE, (LPARAM)(len ? "\r\n> " : "> "));
    SendMessageA(g_log, EM_REPLACESEL, FALSE, (LPARAM)s);
}

/* ------------------------------------------------------------------ jobs */
typedef enum { J_CONNECT, J_INJECT, J_READ, J_TRANSMIT, J_SNIFF, J_KILL, J_BACKUP, J_RESTORE, J_DISCONNECT, J_KEYMAP, J_PROFILE } jobkind;
enum { PR_SWITCH = 1, PR_COPY, PR_ABNT2 };
enum { KM_REMAP = 9001, KM_SWAP, KM_DISABLE, KM_RESET1, KM_RESETALL, KM_LIST, KM_UNDO,
       KM_ABNT_SLASH, KM_ABNT_ALTGR, KM_ABNT_BSL, KM_ABNT_SEMI, KM_QUICK_ABNT2, KM_ANY_SLASH, KM_QUICK_ANY,
       KM_FOLLOW, KM_PABNT0, KM_PABNT1, KM_PABNT2, KM_PABNT3, KM_PCOPY0, KM_PCOPY1, KM_PCOPY2, KM_PCOPY3 };
typedef struct { int pos; uint8_t cfg[4]; } kslot;
static int is_write_job(int k) { return k == J_INJECT || k == J_TRANSMIT || k == J_KILL || k == J_RESTORE || k == J_PROFILE; }
enum { D_ACT = 1, D_REL = 2, D_RT = 4, D_RTP = 8, D_RTR = 16, D_RATE = 32 };
typedef struct {
    jobkind k; int dry; int dirty;
    int kop, p1, p2, force; uint8_t cfg[4]; int nslot; kslot slot[RY_POS];   /* keymap jobs */
    double act, rel, rtp, rtr; int rt, rate; char keys[2048];
    ry_led led; char path[MAX_PATH];
} job;

static void read_state(dev_state *s, int scan) {
    memset(s, 0, sizeof *s);
    s->ok = A.have_device; if (!s->ok) return;
    s->id = A.ry.dev_id; s->usb = A.ry.usb_ver; s->pid = A.cfg.pid; s->step = A.ry.step; s->top_dz = A.ry.top_dz;
    s->fam = A.ry.model->fam; s->known = A.ry.model->known;
    snprintf(s->model, sizeof s->model, "%s", A.ry.model->name);
    A.base_ok = 0;
    if (app_load_base(&A)) { memcpy(s->base, A.base, sizeof s->base); s->base_ok = 1; }
    s->have_mag = ry_read_mag(&A.ry, &s->mag);
    s->rate = ry_get_report_rate(&A.ry);
    s->have_led = ry_get_led(&A.ry, &s->led);
    if (scan) { s->prof = app_profiles(&A, s->profs, 0); s->prof_ok = 1; }          /* reads all 4 key maps */
    else {
        memcpy(s->profs, g_state.profs, sizeof s->profs); s->prof_ok = g_state.prof_ok; s->prof = app_keymap_layer(&A);
        if (s->base_ok && s->prof_ok) app_layer_info(&A, s->base, &s->profs[s->prof]);
    }
}


static DWORD WINAPI worker(LPVOID p) {
    job *j = (job *)p;
    A.ry.dry_run = j->dry;
    int refresh = 1;
    switch (j->k) {
    case J_CONNECT:
        app_close(&A); A.base_ok = 0;
        LOG("scanning VID 3151 for the config channel ...");
        if (app_open(&A, 0)) { app_info(&A); LOG("link up. %d boards in the catalogue. all reads done - nothing written.", ry_catalogue_count()); }
        break;
    case J_READ: LOG("reading back ..."); break;
    case J_INJECT: {
        int n = 0, d = j->dirty;
        LOG("target keys: %s", j->keys[0] ? j->keys : "all");
        if ((d & D_ACT) && j->act > 0) n += app_set_travel(&A, MAG_ACTUATION, j->act, j->keys);
        if ((d & D_REL) && j->rel > 0) n += app_set_travel(&A, MAG_RELEASE, j->rel, j->keys);
        if (d & (D_RT | D_RTP | D_RTR))
            n += app_set_rt(&A, j->rt, (j->rt && (d & D_RTP)) ? j->rtp : 0, (j->rt && (d & D_RTR)) ? j->rtr : 0, j->keys);
        if ((d & D_RATE) && app_gate(&A, CAP_RATE) && app_before_write(&A)) n += ry_set_report_rate(&A.ry, j->rate);
        LOG(n ? "payload %s." : "nothing changed - no packets sent.", j->dry ? "SIMULATED (dry run)" : "delivered");
        break; }
    case J_TRANSMIT:
        if (app_gate(&A, CAP_LIGHT) && app_before_write(&A) && ry_set_led(&A.ry, &j->led))
            LOG("photons -> %s  bright %d  speed %d %s", ry_light_name(j->led.mode), j->led.bright, j->led.speed, j->dry ? "(dry run)" : "");
        break;
    case J_SNIFF: {
        int had = A.have_device;
        if (had) { hid_close(A.ry.dev); A.ry.dev = NULL; }
        app_privacy_listen(&A, 15, 1);
        if (had) { A.ry.dev = hid_open_path(A.cfg.path); if (!A.ry.dev) A.have_device = 0; }
        refresh = 0;
        break; }
    case J_KILL:
        if (app_gate(&A, CAP_MAG) && app_before_write(&A) && ry_set_mag_stream(&A.ry, 0)) LOG("analog key-travel stream: OFF %s", j->dry ? "(dry run)" : "");
        refresh = 0; break;
    case J_BACKUP: app_backup(&A, j->path); refresh = 0; break;
    case J_DISCONNECT:
        app_close(&A); A.base_ok = 0;
        LOG("line cut. USB channel closed - the keyboard keeps whatever it has stored.");
        refresh = 0; break;
    case J_RESTORE: app_restore(&A, j->path, 0); break;
    case J_KEYMAP: {
        int sel[RY_POS];
        switch (j->kop) {
        case KM_SWAP:     app_swap(&A, j->p1, j->p2); break;
        case KM_RESET1:   memset(sel, 0, sizeof sel); sel[j->p1] = 1; app_reset_keys(&A, sel); break;
        case KM_RESETALL: for (int i = 0; i < RY_POS; i++) sel[i] = 1; app_reset_keys(&A, sel); break;
        case KM_LIST:     LOG("remaps on the active profile:"); app_list_remaps(&A); refresh = 0; break;
        case KM_UNDO:
            LOG("undo: putting %d key(s) back ...", j->nslot);
            for (int i = 0; i < j->nslot; i++) app_remap(&A, j->slot[i].pos, j->slot[i].cfg, 1);
            break;
        default:          app_remap(&A, j->p1, j->cfg, j->force); break;
        }
        break; }
    case J_PROFILE:
        switch (j->kop) {
        case PR_SWITCH: if (app_before_write(&A)) app_set_profile(&A, j->p1); break;
        case PR_COPY:   app_copy_profile(&A, j->p1, j->p2); break;
        case PR_ABNT2:
            if (app_copy_profile(&A, j->p1, j->p2) && app_remap_layer(&A, j->p2, j->slot[0].pos, j->slot[0].cfg, 1)) {
                LOG("profile %d = ABNT2. profile %d is unchanged - keep it for US / ANSI, where the ABNT2 key types nothing.", j->p2 + 1, j->p1 + 1);
                LOG("switch with P1-P4 in the header, or LAYOUT > 'Follow the Windows layout' and CHUM switches while it is open.");
            }
            break;
        }
        refresh = 2; break;
    }
    dev_state *s = (dev_state *)calloc(1, sizeof *s);
    if (s) { if (A.have_device && refresh) read_state(s, refresh == 2 || j->k == J_CONNECT || j->k == J_RESTORE); else { *s = g_state; s->ok = A.have_device; } }
    PostMessageA(g_main, WM_APP_STATE, (WPARAM)j->k, (LPARAM)s);
    PostMessageA(g_main, WM_APP_DONE, 0, 0);
    free(j);
    return 0;
}

static void enable_all(BOOL on);
static int g_dirty = 0, g_suppress = 0;

static void start_job(job *j) {
    if (InterlockedCompareExchange(&g_busy, 1, 0)) { free(j); return; }
    j->dry = g_dry;
    g_last_kind = j->k; g_last_kop = j->kop; g_last_dry = j->dry; g_last_p1 = j->p1; g_last_p2 = j->p2; InterlockedExchange(&g_job_err, 0);
    enable_all(FALSE);
    snprintf(g_status, sizeof g_status, "WORKING");
    if (is_write_job(j->k) || (j->k == J_KEYMAP && j->kop != KM_LIST)) g_feed = j->dry ? 1 : 2;
    HANDLE h = CreateThread(NULL, 0, worker, j, 0, NULL);
    if (h) CloseHandle(h); else { InterlockedExchange(&g_busy, 0); enable_all(TRUE); free(j); }
}

/* ------------------------------------------------------------------ GDI helpers */
static void fill(HDC dc, RECT r, COLORREF c) { SetDCBrushColor(dc, c); FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH)); }
static void frame(HDC dc, RECT r, COLORREF c) {
    HPEN p = CreatePen(PS_SOLID, 1, c); HGDIOBJ op = SelectObject(dc, p); HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, r.left, r.top, r.right, r.bottom); SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(p);
}
static void hline(HDC dc, int x1, int x2, int y, COLORREF c) { RECT r = { x1, y, x2, y + 1 }; fill(dc, r, c); }
static void vline(HDC dc, int x, int y1, int y2, COLORREF c) { RECT r = { x, y1, x + 1, y2 }; fill(dc, r, c); }
static COLORREF mix(COLORREF a, COLORREF b, double t) {
    if (t < 0) { t = 0; } if (t > 1) { t = 1; }
    return RGB((int)(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t), (int)(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t),
               (int)(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t));
}
static void textA(HDC dc, int x, int y, const char *s, COLORREF c, HFONT f) {
    SelectObject(dc, f); SetTextColor(dc, c); SetBkMode(dc, TRANSPARENT); TextOutA(dc, S(x), S(y), s, (int)strlen(s));
}
static void textW(HDC dc, int px, int py, const wchar_t *s, COLORREF c, HFONT f) {
    SelectObject(dc, f); SetTextColor(dc, c); SetBkMode(dc, TRANSPARENT); TextOutW(dc, px, py, s, (int)wcslen(s));
}
static void vgrad(HDC dc, RECT r, COLORREF top, COLORREF bot) {
    int h = r.bottom - r.top; if (h <= 0) return;
    for (int y = 0; y < h; y++) hline(dc, r.left, r.right, r.top + y, mix(top, bot, (double)y / h));
}

/* ------------------------------------------------------------------ theme + effects */
static void theme_compute(void) {
    for (int i = 0; i < P_N; i++) g_pal[i] = mix(mix(PAL[0][i], PAL[1][i], g_tw), PAL[2][i], g_tb);
}
static float frand(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }

/* translucent rectangle: a 1x1 DIB stretched with a constant alpha */
static HDC g_pxdc; static uint32_t *g_pxbits;
static void afill(HDC dc, int x, int y, int w, int h, COLORREF c, int a) {
    if (a <= 0 || w <= 0 || h <= 0 || !g_pxdc) return;
    if (a > 255) a = 255;
    GdiFlush();
    *g_pxbits = (uint32_t)GetBValue(c) | ((uint32_t)GetGValue(c) << 8) | ((uint32_t)GetRValue(c) << 16) | 0xFF000000u;
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, (BYTE)a, 0 };
    AlphaBlend(dc, x, y, w, h, g_pxdc, 0, 0, 1, 1, bf);
}

/* soft round blobs (chum cloud / blood cloud), premultiplied 64x64 */
#define BLOB 64
static HDC g_blobdc[2]; static HBITMAP g_blob[2];
static HBITMAP make_dib(int w, int h, uint32_t **bits) {
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    void *b = NULL; HBITMAP bm = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &b, NULL, 0);
    *bits = (uint32_t *)b; return bm;
}
static void fx_init(void) {
    HBITMAP px = make_dib(1, 1, &g_pxbits);
    g_pxdc = CreateCompatibleDC(NULL); if (px) SelectObject(g_pxdc, px);
    static const int COL[2][3] = { { 150, 64, 34 }, { 200, 8, 16 } };
    for (int k = 0; k < 2; k++) {
        uint32_t *b; g_blob[k] = make_dib(BLOB, BLOB, &b);
        if (!g_blob[k]) continue;
        for (int y = 0; y < BLOB; y++) for (int x = 0; x < BLOB; x++) {
            double dx = (x - 31.5) / 31.5, dy = (y - 31.5) / 31.5, d = dx * dx + dy * dy;
            double a = d >= 1 ? 0 : (1 - d) * (1 - d);
            /* lumpy edge so the clouds do not look like perfect discs */
            a *= 0.75 + 0.25 * sin(atan2(dy, dx) * 5 + k * 2) * sqrt(d);
            if (a < 0) a = 0;
            int A_ = (int)(a * 255);
            b[y * BLOB + x] = (uint32_t)(COL[k][2] * A_ / 255) | ((uint32_t)(COL[k][1] * A_ / 255) << 8) |
                              ((uint32_t)(COL[k][0] * A_ / 255) << 16) | ((uint32_t)A_ << 24);
        }
        g_blobdc[k] = CreateCompatibleDC(NULL); SelectObject(g_blobdc[k], g_blob[k]);
    }
}
static void blob(HDC dc, int cx, int cy, int r, int k, int a) {
    if (a <= 0 || r <= 0 || !g_blobdc[k]) return;
    if (a > 255) a = 255;
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, (BYTE)a, AC_SRC_ALPHA };
    AlphaBlend(dc, cx - r, cy - r, 2 * r, 2 * r, g_blobdc[k], 0, 0, BLOB, BLOB, bf);
}

/* particles live in unscaled window coordinates so the main window and the key map share one underwater world */
enum { FX_BUBBLE = 1, FX_CHUNK, FX_CLOUD, FX_BLOOD, FX_DROP, FX_SPRAY };
typedef struct { float x, y, vx, vy, r, grow, ang, va; int life, max, kind; } fx_t;
#define NFX 320
static fx_t g_fx[NFX];
static int g_fx_alive = 0;
static float g_finx = -60, g_findir = 1;
/* the shark. PATROL: fin cruising the surface. THRASH: feeding at the surface, fast, spray everywhere.
 * HUNT: a silhouette under water, darting between chunks and biting. RISE: feeding is over, it swims back up
 * and becomes the fin again. LEAVE: the line was cut, it swims off. */
enum { SH_PATROL, SH_THRASH, SH_HUNT, SH_RISE, SH_LEAVE };
static struct { int st, t, bites, spook; float x, y, vx, vy, tail, jaw, tx, ty; int tgt; } g_sh = { SH_PATROL, 0, 0, 0, -60, 30, 1, 0, 0, 0, 0, 0, -1 };
static int g_was_feeding = 0;

static fx_t *fx_new(int kind, float x, float y, float vx, float vy, float r, int life) {
    for (int i = 0; i < NFX; i++) if (g_fx[i].life <= 0) {
        fx_t *f = &g_fx[i]; memset(f, 0, sizeof *f);
        f->kind = kind; f->x = x; f->y = y; f->vx = vx; f->vy = vy; f->r = r; f->life = f->max = life;
        f->ang = frand(0, 6.28f); f->va = frand(-0.08f, 0.08f);
        return f;
    }
    return NULL;
}
static int surf_y(int x);
static float frand(float a, float b);
static void sh_step(void);
/* the bait: a bucket of chum thrown in when the link comes up */
static void spawn_chum(void) {
    float cx = frand(440, 600);
    for (int i = 0; i < 48; i++) fx_new(FX_CHUNK, cx + frand(-150, 150), frand(SURF - 6, SURF + 30), frand(-1.4f, 1.4f), frand(0.2f, 2.6f), frand(2.2f, 6.0f), (int)frand(300, 560));
    for (int i = 0; i < 9; i++) { fx_t *f = fx_new(FX_CLOUD, cx + frand(-130, 130), frand(SURF + 10, 120), frand(-0.3f, 0.3f), frand(0.1f, 0.5f), 8, (int)frand(170, 260)); if (f) f->grow = frand(0.35f, 0.7f); }
    for (int i = 0; i < 26; i++) fx_new(FX_BUBBLE, cx + frand(-120, 120), frand(60, 150), frand(-0.3f, 0.3f), frand(-2.2f, -0.8f), frand(1.5f, 4.5f), 400);
}
static void spawn_blood(void) {
    fx_t *f = fx_new(FX_BLOOD, frand(70, 930), frand(150, 720), frand(-0.25f, 0.25f), frand(0.05f, 0.35f), 6, (int)frand(70, 120));
    if (f) f->grow = frand(0.6f, 1.4f);
    for (int i = 0; i < 3 && f; i++) fx_new(FX_DROP, f->x + frand(-10, 10), f->y + frand(-10, 10), frand(-0.6f, 0.6f), frand(0.3f, 1.4f), frand(1, 2.5f), (int)frand(60, 140));
}

/* ------------------------------------------------------------------ the shark */
static void sh_bite(float x, float y) {
    g_sh.jaw = 1.0f; g_sh.bites++;
    for (int i = 0; i < 10; i++) fx_new(FX_DROP, x + frand(-8, 8), y + frand(-6, 6), frand(-1.6f, 1.6f), frand(-0.8f, 1.2f), frand(1, 2.5f), (int)frand(50, 120));
    for (int i = 0; i < 3; i++) fx_new(FX_CHUNK, x + frand(-6, 6), y + frand(-4, 4), frand(-1.2f, 1.2f), frand(-0.5f, 0.8f), frand(1.4f, 2.6f), (int)frand(160, 300));
    fx_t *c = fx_new(FX_BLOOD, x, y, frand(-0.2f, 0.2f), frand(0, 0.2f), 5, (int)frand(70, 110)); if (c) c->grow = frand(0.5f, 0.9f);
}
static void sh_splash(float x, int n, float power) {
    for (int i = 0; i < n; i++) fx_new(FX_SPRAY, x + frand(-14, 14), (float)surf_y((int)x) - 1, frand(-2.4f, 2.4f) * power, frand(-5.0f, -1.6f) * power, 1, 60);
}
static int sh_pick_chunk(void) {               /* nearest chunk ahead-ish of the shark, below the surface */
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < NFX; i++) {
        fx_t *f = &g_fx[i]; if (f->life <= 30 || f->kind != FX_CHUNK || f->y < SURF + 16 || f->y > WIN_H - 70) continue;
        float dx = f->x - g_sh.x, dy = f->y - g_sh.y, d = dx * dx + dy * dy;
        if ((dx > 0) != (g_sh.vx > 0)) d *= 1.8f;          /* prefer what is in front */
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}
static void sh_steer(float tx, float ty, float speed, float turn) {
    float dx = tx - g_sh.x, dy = ty - g_sh.y, d = sqrtf(dx * dx + dy * dy) + 1e-3f;
    g_sh.vx += (dx / d * speed - g_sh.vx) * turn; g_sh.vy += (dy / d * speed - g_sh.vy) * turn;
    if (fabsf(g_sh.vx) < 0.6f) g_sh.vx = g_sh.vx < 0 ? -0.6f : 0.6f;          /* sharks keep moving forward */
    g_sh.x += g_sh.vx; g_sh.y += g_sh.vy;
}
static void sh_step(void) {
    int feeding = g_feed_lvl > 0.01f && g_state.ok, water = g_tw > 0.6f;
    g_sh.t++; g_sh.jaw *= 0.84f;
    float spd = sqrtf(g_sh.vx * g_sh.vx + g_sh.vy * g_sh.vy);
    g_sh.tail += 0.12f + spd * 0.06f;
    if (feeding && !g_was_feeding) {                     /* the write starts: the shark goes for it */
        if (g_sh.st == SH_PATROL) { g_sh.st = SH_THRASH; g_sh.t = 0; sh_splash(g_finx, 14, 1.0f); }
    }
    if (!feeding && g_was_feeding) {                     /* the write is done: it eats most of what is left */
        int kept = 0;
        for (int i = 0; i < NFX; i++) if (g_fx[i].life > 0 && g_fx[i].kind == FX_CHUNK) {
            if (rand() % 5 == 0 && kept < 14) { kept++; continue; }
            int l = 20 + rand() % 70; if (g_fx[i].life > l) g_fx[i].life = l;
        }
        if (g_sh.st == SH_HUNT) { g_sh.st = SH_RISE; g_sh.t = 0; }
        else if (g_sh.st == SH_THRASH) g_sh.st = SH_PATROL;
    }
    g_was_feeding = feeding;
    if (!water && (g_sh.st == SH_HUNT || g_sh.st == SH_RISE)) { g_sh.st = SH_LEAVE; g_sh.t = 0; }
    switch (g_sh.st) {
    case SH_PATROL: {
        float sp = 1.2f, tgt = 0;
        if (!water) sp = 4.0f;                                                /* line cut: it leaves */
        else if (g_sh.spook > 0) { g_sh.spook--; sp = 5.0f; }                /* a failed write: it bolts */
        else {                                                                /* curious: drifts toward the cursor in the water */
            POINT c; if (GetCursorPos(&c) && ScreenToClient(g_main, &c)) {
                float cx = c.x * 96.0f / g_dpi, cy = c.y * 96.0f / g_dpi;
                if (cy > SURF && cy < HDR_H + 20 && cx > 0 && cx < WIN_W) { tgt = cx; sp = 0.8f; if (fabsf(cx - g_finx) > 40) g_findir = cx > g_finx ? 1.0f : -1.0f; else sp = 0.25f; }
            }
        }
        (void)tgt;
        g_finx += g_findir * sp;
        if (g_finx > WIN_W + 50) g_findir = -1;
        if (g_finx < -50) g_findir = 1;
        g_sh.x = g_finx; g_sh.y = SURF + 14; g_sh.vx = g_findir * sp; g_sh.vy = 0;
        break; }
    case SH_THRASH:                                    /* at the surface: fast, zig-zag, spray */
        if (rand() % 14 == 0) g_findir = -g_findir;
        g_finx += g_findir * 6.2f;
        if (g_finx > WIN_W - 30) g_findir = -1;
        if (g_finx < 30) g_findir = 1;
        if (g_sh.t % 2 == 0) sh_splash(g_finx, 2, 0.8f);
        if (rand() % 9 == 0) sh_splash(g_finx, 7, 1.2f);
        for (int i = 0; i < NFX; i++) {                /* snaps up chunks right at the surface */
            fx_t *f = &g_fx[i]; if (f->life <= 0 || f->kind != FX_CHUNK) continue;
            if (fabsf(f->x - g_finx) < 18 && f->y < SURF + 26) { f->life = 0; if (rand() % 3 == 0) sh_bite(f->x, f->y); }
        }
        if (g_sh.t > 26 + rand() % 40 && rand() % 6 == 0) {          /* down it goes */
            g_sh.st = SH_HUNT; g_sh.t = 0; g_sh.bites = 0; g_sh.tgt = -1;
            g_sh.x = g_finx; g_sh.y = SURF + 12; g_sh.vx = g_findir * 5.0f; g_sh.vy = 4.0f;
            sh_splash(g_finx, 16, 1.3f);
        }
        break;
    case SH_HUNT: {                                    /* under water: dart between chunks, bite, go again */
        fx_t *f = g_sh.tgt >= 0 ? &g_fx[g_sh.tgt] : NULL;
        if (!f || f->life <= 0 || f->kind != FX_CHUNK) { g_sh.tgt = sh_pick_chunk(); f = g_sh.tgt >= 0 ? &g_fx[g_sh.tgt] : NULL;
            if (!f) { g_sh.tx = frand(80, WIN_W - 80); g_sh.ty = frand(SURF + 40, WIN_H - 90); } }
        float tx = f ? f->x : g_sh.tx, ty = f ? f->y : g_sh.ty;
        sh_steer(tx, ty, 8.0f, 0.16f);
        float nx = g_sh.x + (g_sh.vx > 0 ? 50 : -50);  /* the mouth */
        if (f && fabsf(f->x - nx) < 26 && fabsf(f->y - g_sh.y) < 20) { sh_bite(f->x, f->y); f->life = 0; g_sh.tgt = -1; }
        else if (!f && fabsf(tx - g_sh.x) < 30 && fabsf(ty - g_sh.y) < 30) g_sh.tx = frand(80, WIN_W - 80), g_sh.ty = frand(SURF + 40, WIN_H - 90);
        if (g_sh.t % 3 == 0) fx_new(FX_BUBBLE, g_sh.x - g_sh.vx * 6, g_sh.y + frand(-4, 4), frand(-0.3f, 0.3f), frand(-1.4f, -0.6f), frand(1, 2.5f), 220);
        if (g_sh.y < SURF + 8) g_sh.y = SURF + 8;
        if ((g_sh.bites >= 3 || g_sh.t > 110) && rand() % 8 == 0) { g_sh.st = SH_RISE; g_sh.t = 0; }   /* back up for air */
        break; }
    case SH_RISE:                                      /* swims up and becomes the fin again */
        sh_steer(g_sh.x + (g_sh.vx > 0 ? 120 : -120), SURF + 6, feeding ? 7.0f : 3.4f, 0.09f);
        if (g_sh.x < 40) g_sh.vx = fabsf(g_sh.vx);
        if (g_sh.x > WIN_W - 40) g_sh.vx = -fabsf(g_sh.vx);
        if (g_sh.y < SURF + 12) {
            g_finx = g_sh.x; g_findir = g_sh.vx > 0 ? 1.0f : -1.0f;
            sh_splash(g_finx, feeding ? 16 : 8, feeding ? 1.2f : 0.7f);
            g_sh.st = feeding ? SH_THRASH : SH_PATROL; g_sh.t = 0;
        }
        break;
    case SH_LEAVE:
        sh_steer(g_sh.vx > 0 ? WIN_W + 300 : -300, WIN_H + 200, 5.0f, 0.05f);
        if (g_sh.x < -200 || g_sh.x > WIN_W + 200 || g_sh.y > WIN_H + 100) { g_sh.st = SH_PATROL; g_finx = -60; g_findir = 1; }
        break;
    }
}
/* side-view silhouette, nose at +0.5, built per frame into an alpha sprite and shared by the window and the map */
static void sh_draw(HDC dc, int ox, int oy, int ca) {
    if (g_sh.st != SH_HUNT && g_sh.st != SH_RISE && g_sh.st != SH_LEAVE) return;
    static const float BODY[][2] = {
        { 0.50f, 0.00f }, { 0.44f, -0.055f }, { 0.30f, -0.10f }, { 0.12f, -0.125f }, { 0.06f, -0.13f }, { -0.04f, -0.34f }, { -0.09f, -0.31f },
        { -0.07f, -0.12f }, { -0.22f, -0.075f }, { -0.34f, -0.035f },
        { -0.48f, -0.25f }, { -0.42f, 0.00f }, { -0.46f, 0.15f },                    /* caudal fin: 10, 11, 12 */
        { -0.33f, 0.035f }, { -0.20f, 0.06f }, { -0.12f, 0.085f }, { -0.17f, 0.16f }, { -0.06f, 0.09f },
        { 0.10f, 0.10f }, { 0.13f, 0.10f }, { 0.01f, 0.27f }, { 0.22f, 0.11f }, { 0.34f, 0.08f },
        { 0.44f, 0.05f }, { 0.36f, 0.035f }, { 0.47f, 0.02f } };                     /* lower jaw tip: 23 */
    enum { NB = sizeof BODY / sizeof BODY[0] };
    float L = 120.0f, fx = g_sh.vx < 0 ? -1.0f : 1.0f;
    float th = fx * atan2f(g_sh.vy, fabsf(g_sh.vx)); th = th > 0.7f ? 0.7f : th < -0.7f ? -0.7f : th;
    float c = cosf(th), sn = sinf(th), beat = sinf(g_sh.tail), lob = 0.55f + 0.45f * fabsf(cosf(g_sh.tail));
    POINT pt[NB]; int x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
    for (int k = 0; k < NB; k++) {
        float px = BODY[k][0], py = BODY[k][1];
        if (k >= 10 && k <= 12) { py *= lob; px += 0.03f * beat; }
        if (k == 23) py += g_sh.jaw * 0.09f;
        py += (px < -0.1f ? (-0.1f - px) * 0.25f * beat : 0);                            /* the body sways toward the tail */
        px *= fx * L; py *= L;
        float rx = px * c - py * sn, ry = px * sn + py * c;
        pt[k].x = S((int)(g_sh.x + rx)); pt[k].y = S((int)(g_sh.y + ry));
        x0 = pt[k].x < x0 ? pt[k].x : x0; y0 = pt[k].y < y0 ? pt[k].y : y0; x1 = pt[k].x > x1 ? pt[k].x : x1; y1 = pt[k].y > y1 ? pt[k].y : y1;
    }
    int w = x1 - x0 + 3, h = y1 - y0 + 3;
    if (w <= 2 || h <= 2 || w > 2000 || h > 2000) return;
    for (int k = 0; k < NB; k++) { pt[k].x -= x0 - 1; pt[k].y -= y0 - 1; }
    uint32_t *bits; HBITMAP bm = make_dib(w, h, &bits); if (!bm) return;
    HDC m = CreateCompatibleDC(dc); HGDIOBJ o = SelectObject(m, bm);
    memset(bits, 0, (size_t)w * h * 4);
    SelectObject(m, GetStockObject(WHITE_BRUSH)); SelectObject(m, GetStockObject(WHITE_PEN));
    Polygon(m, pt, NB);
    GdiFlush();
    float depth = (g_sh.y - SURF) / 600.0f; if (depth < 0) depth = 0; if (depth > 1) depth = 1;
    int A_ = (int)(235 - 55 * depth);                                   /* deeper = fainter */
    COLORREF tint = mix(RGB(2, 8, 12), RGB(30, 2, 6), g_tb), rim = mix(RGB(150, 230, 255), RGB(255, 140, 140), g_tb);
    uint8_t *in = (uint8_t *)malloc((size_t)w * h); if (!in) { SelectObject(m, o); DeleteDC(m); DeleteObject(bm); return; }
    for (int i = 0; i < w * h; i++) in[i] = (bits[i] & 0xFF) > 127;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int i = y * w + x; if (!in[i]) { bits[i] = 0; continue; }
        /* light from the surface: a rim along the upper edges, fainter along the belly */
        int up = y < 2 || !in[i - w] || (y > 2 && !in[i - 2 * w]), dn = y >= h - 1 || !in[i + w], sd = x < 1 || x >= w - 1 || !in[i - 1] || !in[i + 1];
        COLORREF c = tint; uint32_t a = (uint32_t)A_;
        if (up) { c = rim; a = (uint32_t)A_; } else if (sd || dn) { c = mix(tint, rim, 0.45); }
        bits[i] = (a << 24) | ((GetRValue(c) * a / 255) << 16) | ((GetGValue(c) * a / 255) << 8) | (GetBValue(c) * a / 255);
    }
    free(in);
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, (BYTE)ca, AC_SRC_ALPHA };
    AlphaBlend(dc, x0 - 1 + ox, y0 - 1 + oy, w, h, m, 0, 0, w, h, bf);
    SelectObject(m, o); DeleteDC(m); DeleteObject(bm);
}
static void fx_step(void) {
    float tw = g_tw, tb = g_tb;
    if (tw > 0.05f && frand(0, 1) < 0.11f * tw) fx_new(FX_BUBBLE, frand(0, WIN_W), frand(720, WIN_H), frand(-0.2f, 0.2f), frand(-1.7f, -0.6f), frand(1.2f, 4.0f), 1100);
    if (tw > 0.6f && rand() % 120 == 0) fx_new(FX_CHUNK, frand(0, WIN_W), SURF, frand(-0.5f, 0.5f), frand(0.3f, 0.9f), frand(2, 4.5f), (int)frand(400, 700));
    if (tb > 0.15f && rand() % 100 < (int)(30 * tb)) spawn_blood();
    g_fx_alive = 0;
    for (int i = 0; i < NFX; i++) {
        fx_t *f = &g_fx[i]; if (f->life <= 0) continue;
        f->life--; g_fx_alive++;
        switch (f->kind) {
        case FX_BUBBLE:
            f->x += f->vx + sinf((float)(f->life + i * 13) * 0.09f) * 0.35f; f->y += f->vy; f->vy -= 0.004f;
            if (f->y < SURF + 2) f->life = 0;
            break;
        case FX_CHUNK: {
            float term = 0.55f + f->r * 0.12f;
            f->vy += (term - f->vy) * 0.03f; f->vx *= 0.985f;
            f->x += f->vx + sinf((float)(f->life + i * 7) * 0.05f) * 0.3f; f->y += f->vy; f->ang += f->va;
            if (f->y > WIN_H - 50) f->life = 0;
            break; }
        case FX_CLOUD: case FX_BLOOD:
            f->r += f->grow; f->grow *= 0.985f; f->x += f->vx; f->y += f->vy;
            break;
        case FX_DROP:
            f->vy += 0.01f; f->x += f->vx; f->y += f->vy; f->vx *= 0.98f;
            break;
        case FX_SPRAY:                       /* thrown up by the thrashing, falls back into the water */
            f->vy += 0.32f; f->x += f->vx; f->y += f->vy;
            if (f->vy > 0 && f->y > surf_y((int)f->x)) f->life = 0;
            break;
        }
    }
    sh_step();
    (void)tb;
}
static void fx_draw(HDC dc, int ox, int oy) {
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    for (int i = 0; i < NFX; i++) {
        fx_t *f = &g_fx[i]; if (f->life <= 0) continue;
        float fade = f->life < 40 ? f->life / 40.0f : 1.0f;
        if (f->max - f->life < 10) fade *= (f->max - f->life) / 10.0f;
        int x = S((int)f->x) + ox, y = S((int)f->y) + oy;
        switch (f->kind) {
        case FX_BUBBLE: {
            int r = S((int)(f->r + 0.5f)); if (r < 1) r = 1;
            HPEN pn = CreatePen(PS_SOLID, 1, mix(C_PANEL, C_ICE, 0.55 * fade * (g_tw > 0.2f ? 1 : g_tw * 5)));
            HGDIOBJ op = SelectObject(dc, pn);
            Ellipse(dc, x - r, y - r, x + r + 1, y + r + 1);
            SelectObject(dc, op); DeleteObject(pn);
            afill(dc, x - r / 2, y - r / 2, 1 + r / 3, 1 + r / 3, C_HOT, (int)(150 * fade));
            break; }
        case FX_CHUNK: {
            POINT pt[5];
            for (int k = 0; k < 5; k++) {
                float a = f->ang + k * 1.2566f, rr = f->r * (0.65f + 0.35f * (float)((i * 7 + k * 3) % 5) / 4.0f);
                pt[k].x = x + S((int)(cosf(a) * rr)); pt[k].y = y + S((int)(sinf(a) * rr * 0.8f));
            }
            COLORREF c = mix(C_PANEL, (i & 1) ? RGB(150, 46, 30) : RGB(185, 92, 52), fade);
            SetDCBrushColor(dc, c); SetDCPenColor(dc, mix(c, RGB(60, 10, 6), 0.5));
            HGDIOBJ pb = SelectObject(dc, GetStockObject(DC_BRUSH)), pp = SelectObject(dc, GetStockObject(DC_PEN));
            Polygon(dc, pt, 5);
            SelectObject(dc, pb); SelectObject(dc, pp);
            break; }
        case FX_CLOUD: blob(dc, x, y, S((int)f->r), 0, (int)(150 * fade * f->life / (float)f->max + 15 * fade)); break;
        case FX_BLOOD: blob(dc, x, y, S((int)f->r), 1, (int)(150 * fade * f->life / (float)f->max)); break;
        case FX_DROP:  afill(dc, x, y, S(2), S(2), RGB(210, 20, 30), (int)(220 * fade)); break;
        case FX_SPRAY: afill(dc, x, y, S(2), S(2), mix(C_ICE, RGB(230, 60, 70), g_tb), 230); break;
        }
    }
    SelectObject(dc, ob);
}

/* ------------------------------------------------------------------ action animations: each one mirrors its sound */
enum { OV_SONAR = 1, OV_SCAN, OV_CHARGE, OV_TRANSMIT, OV_KILL, OV_SAVE, OV_REWIND, OV_FAIL, OV_OK, OV_SWAP, OV_KEYPING, OV_BGPING };
typedef struct { int kind, t, dur, a, b; } ov_t;
#define NOV 24
static ov_t g_ov[NOV];
static uint8_t g_blip[128];                    /* sonar contacts per key position, fading */
static void ov_add(int kind, int dur, int a, int b) {
    for (int i = 0; i < NOV; i++) if (!g_ov[i].kind || (kind != OV_KEYPING && kind != OV_BGPING && g_ov[i].kind == kind)) {
        g_ov[i].kind = kind; g_ov[i].t = 0; g_ov[i].dur = dur; g_ov[i].a = a; g_ov[i].b = b; return;
    }
}
static int ov_any(void) { for (int i = 0; i < NOV; i++) if (g_ov[i].kind) return 1; return 0; }
static ov_t *ov_get(int kind) { for (int i = 0; i < NOV; i++) if (g_ov[i].kind == kind) return &g_ov[i]; return NULL; }
static void ov_step(void) {
    for (int i = 0; i < NOV; i++) if (g_ov[i].kind && ++g_ov[i].t >= g_ov[i].dur) g_ov[i].kind = 0;
    for (int p = 0; p < 128; p++) if (g_blip[p]) g_blip[p]--;
}
static void ring(HDC dc, int cx, int cy, int r, COLORREF c) {
    if (r <= 0) return;
    SetDCPenColor(dc, c);
    HGDIOBJ op = SelectObject(dc, GetStockObject(DC_PEN)), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(dc, op); SelectObject(dc, ob);
}
static void seg(HDC dc, int x0, int y0, int x1, int y1, COLORREF c) {
    SetDCPenColor(dc, c); HGDIOBJ op = SelectObject(dc, GetStockObject(DC_PEN));
    MoveToEx(dc, x0, y0, NULL); LineTo(dc, x1, y1); SelectObject(dc, op);
}
#define SONAR RGB(90, 255, 170)

/* god rays: swaying light shafts from the surface; y0..y1 in unscaled window units */
static void paint_rays(HDC dc, int ox, int oy, int y0, int y1, int skip0, int skip1, int amax) {
    if (g_tw < 0.02f) return;
    for (int i = 0; i < 5; i++) {
        double base = 60 + i * 210 + sin(g_anim * 0.011 + i * 1.7) * 55, w0 = 24 + (i % 3) * 16;
        for (int y = y0 < SURF ? SURF : y0, st; y < y1; y += st) {
            st = y < HDR_H ? 2 : 6;
            if (y >= skip0 && y < skip1) continue;
            double depth = (y - SURF) / 560.0; if (depth > 1) break;
            int a = (int)(amax * g_tw * (1 - depth) * (0.65 + 0.35 * sin(g_anim * 0.03 + i * 2 + y * 0.012)));
            double x = base + (y - SURF) * 0.30, w = w0 + (y - SURF) * 0.16;
            afill(dc, S((int)x) + ox, S(y) + oy, S((int)w), S(st), C_ICE, a);
        }
    }
}
static int surf_y(int x) { return SURF + (int)(sin(x * 0.031 + g_anim * 0.08) * 2.0 + sin(x * 0.073 - g_anim * 0.05) * 1.2); }
static void paint_fin(HDC dc) {
    if (g_tw < 0.25f) return;
    /* dorsal fin moving right: rounded leading edge, concave trailing edge */
    static const int FIN[][2] = { { 12, 0 }, { 8, -6 }, { 3, -12 }, { -3, -18 }, { -6, -18 }, { -7, -13 }, { -9, -7 }, { -13, 0 } };
    int thr = g_sh.st == SH_THRASH;
    int bob = (int)(sin(g_anim * (0.07 + g_tb * 0.2 + thr * 0.5)) * (1 + g_tb * 2 + thr * 2));
    POINT pt[8]; int fx = (int)g_finx, fy = surf_y(fx) + 1 + bob;
    for (int k = 0; k < 8; k++) { pt[k].x = S(fx + (int)(FIN[k][0] * 1.7f * g_findir)); pt[k].y = S(fy + (int)(FIN[k][1] * 1.7f)); }
    double vis = g_tw > 0.6f ? 1 : (g_tw - 0.25) / 0.35;
    COLORREF body = mix(C_VOID, mix(RGB(70, 92, 110), RGB(110, 40, 50), g_tb), vis);
    SetDCBrushColor(dc, body); SetDCPenColor(dc, mix(body, C_ICE, 0.45));
    HGDIOBJ pb = SelectObject(dc, GetStockObject(DC_BRUSH)), pp = SelectObject(dc, GetStockObject(DC_PEN));
    Polygon(dc, pt, 8);
    SelectObject(dc, pb); SelectObject(dc, pp);
    for (int k = 1; k <= 4; k++)       /* wake */
        afill(dc, S(fx - (int)(g_findir * (20 + k * 10))), S(surf_y(fx - (int)(g_findir * (20 + k * 10))) - 1), S(8 - k), S(1) + 1, C_HOT, (int)(170 * vis / k));
}

/* palette cycling colour used for hot borders and the scroller */
static COLORREF cycle(int phase) {
    double t = (sin((g_anim + phase) * 0.09) + 1) * 0.5;
    return t < 0.5 ? mix(C_ACCENT, C_CYAN, t * 2) : mix(C_CYAN, C_ICE, (t - 0.5) * 2);
}

/* NFO panel: double frame, faint grid, centred block-art title */
static void panel(HDC dc, int x, int y, int w, int h, const wchar_t *title) {
    RECT r = R(x, y, w, h);
    fill(dc, r, C_PANEL);
    COLORREF gl = mix(C_PANEL, C_BORDER, 0.07);
    for (int gy = r.top + S(6); gy < r.bottom; gy += S(6)) hline(dc, r.left + 2, r.right - 2, gy, gl);
    frame(dc, r, C_BORDER);
    RECT in = r; InflateRect(&in, -S(3), -S(3)); frame(dc, in, C_BORDER2);
    wchar_t t[96]; swprintf(t, 96, L"\x2593\x2592\x2591 %ls \x2591\x2592\x2593", title);
    SelectObject(dc, g_fonttitle); SIZE sz; GetTextExtentPoint32W(dc, t, (int)wcslen(t), &sz);
    int tx = r.left + (r.right - r.left - sz.cx) / 2;
    RECT tb = { tx - S(8), r.top - sz.cy / 2, tx + sz.cx + S(8), r.top + sz.cy / 2 + 1 };
    fill(dc, tb, C_VOID);
    textW(dc, tx, tb.top, t, C_CYAN, g_fonttitle);
}

/* sunken edit frame */
static void sunken(HDC dc, RECT r) {
    InflateRect(&r, S(2), S(2));
    fill(dc, r, C_DEEP);
    hline(dc, r.left, r.right, r.top, RGB(0, 0, 0)); vline(dc, r.left, r.top, r.bottom, RGB(0, 0, 0));
    hline(dc, r.left, r.right, r.bottom - 1, C_BORDER); vline(dc, r.right - 1, r.top, r.bottom, C_BORDER);
}

static void draw_alpha(HDC dc, HBITMAP bm, int sw, int sh, int dx, int dy, int dw, int dh, int sy, int shh, int ca) {
    HDC m = CreateCompatibleDC(dc); HGDIOBJ o = SelectObject(m, bm);
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, (BYTE)ca, AC_SRC_ALPHA };
    AlphaBlend(dc, dx, dy, dw, dh, m, 0, sy, sw, shh, bf);
    (void)sh;
    SelectObject(m, o); DeleteDC(m);
}

/* ------------------------------------------------------------------ header: copper bars / underwater, logo */
static int g_gl_left = 0, g_gl_next = 60; static float g_gl_pow = 0.5f;
static void glitch_tick(void) {
    if (g_gl_left > 0) { g_gl_left--; return; }
    if (--g_gl_next > 0) return;
    g_gl_left = 3 + rand() % 12;
    g_gl_pow = frand(0.3f, 1.0f) + g_tb * 0.3f;
    if (g_gl_pow > 0.9f && g_mg_cool <= 0 && rand() % 4 == 0) { chum_music_glitch(g_gl_left * 33, g_gl_pow); g_mg_cool = 30 * 60; }   /* rare: at most once a minute */
    g_gl_next = g_tb > 0.2f ? 12 + rand() % 50 : 40 + rand() % 140;
}
/* the CHUM wordmark: always a faint film grain; in a burst, analog trouble - heavier grain masked to the letters,
 * small tracking jitter, brightness flicker and a rolling dark band. Colour split only as a rare 1-px ghost. */
static void draw_logo(HDC dc, int lx, int ly, int lw, int lh) {
    int sw = g_logo_w, sh = g_logo_h;
    int burst = g_gl_left > 0;
    float p = g_gl_pow; if (p > 1.2f) p = 1.2f;
    if (!burst) {
        draw_alpha(dc, g_logo, sw, sh, lx, ly, lw, lh, 0, sh, 255);
    } else {
        int jy = rand() % 3 - 1;
        int fl = 175 + rand() % 81;                                       /* brightness flicker */
        if (rand() % 7 == 0 && g_logo_c) draw_alpha(dc, g_logo_c, sw, sh, lx + S(1), ly + jy, lw, lh, 0, sh, 50);
        for (int sy = 0; sy < sh; ) {
            int band = 3 + rand() % 10; if (sy + band > sh) band = sh - sy;
            int dx = rand() % 100 < 28 * p ? (int)((rand() % 9 - 4) * p) : 0;   /* tracking jitter, a few px */
            draw_alpha(dc, g_logo, sw, sh, lx + S(dx), ly + jy + MulDiv(sy, lh, sh), lw, MulDiv(band, lh, sh), sy, band, fl);
            sy += band;
        }
        /* rolling dark band + a thin bright line, travelling down through the burst */
        int span = lh + S(16), pos = (int)((float)(g_anim % 12) / 12.0f * span) - S(8);
        afill(dc, lx - S(4), ly + pos, lw + S(8), S(7), C_VOID, 80);
        afill(dc, lx - S(4), ly + pos + S(7), lw + S(8), 1, C_ICE, 70);
    }
    /* film grain, masked to the letters: subtle always, heavy in a burst */
    HBITMAP gr = g_grain[rand() & 3];
    if (gr) draw_alpha(dc, gr, sw, sh, lx + (rand() & 1), ly + (rand() & 1), lw, lh, 0, sh, burst ? (int)(80 + 60 * p) : 30);
}

static void paint_header(HDC dc, RECT cr) {
    RECT h = { 0, 0, cr.right, S(HDR_H) };
    double tw = g_tw, idle = 1 - tw;
    if (tw > 0.01) vgrad(dc, h, mix(C_VOID, C_CYAN, 0.13 * tw), C_VOID); else fill(dc, h, C_VOID);
    if (idle > 0.02) {
        /* copper bars */
        for (int k = 0; k < 3; k++) {
            int cy = S(62) + (int)(sin(g_anim * 0.045 + k * 2.1) * S(40));
            int bh = S(14);
            for (int i = -bh; i <= bh; i++) {
                double t = 1.0 - fabs((double)i) / bh;
                COLORREF c = mix(C_VOID, k == 1 ? RGB(30, 90, 200) : RGB(10, 50, 140), t * t * (0.55 + 0.3 * g_beat_flash) * idle);
                hline(dc, 0, cr.right, cy + i, c);
            }
        }
        /* parallax starfield */
        static const COLORREF SC[3] = { RGB(40, 70, 120), RGB(90, 150, 230), RGB(210, 235, 255) };
        for (int l = 0; l < 3; l++)
            for (int i = 0; i < 60; i++) {
                int x = (int)g_star[l][i][0], y = (int)g_star[l][i][1];
                RECT st = { S(x), S(y), S(x) + (l == 2 ? 2 : 1), S(y) + (l == 2 ? 2 : 1) };
                fill(dc, st, mix(C_VOID, SC[l], idle));
            }
    }
    if (tw > 0.02) {
        /* daylight above a wavy surface, light shafts below it */
        COLORREF air = mix(C_VOID, C_CYAN, 0.24 * tw), line = mix(C_VOID, C_ICE, 0.75 * tw);
        for (int x = 0; x < WIN_W; x += 4) {
            int y = surf_y(x);
            RECT a = { S(x), 0, S(x + 4), S(y) }; fill(dc, a, air);
            RECT l = { S(x), S(y), S(x + 4), S(y) + 1 }; fill(dc, l, line);
        }
        paint_rays(dc, 0, 0, SURF, HDR_H, 0, 0, (int)(38 + 26 * g_beat_flash));
        if (g_sh.st == SH_PATROL || g_sh.st == SH_THRASH) paint_fin(dc);
        if (g_sh.st == SH_THRASH)                  /* white water around the fin */
            for (int i = 0; i < 7; i++) { int fx2 = (int)g_finx + (rand() % 61) - 30; afill(dc, S(fx2), S(surf_y(fx2) - 2), S(3 + rand() % 6), S(2), mix(C_ICE, RGB(255, 120, 120), g_tb * 0.6), 120 + rand() % 100); }
    }
    /* wordmark: right side, under the window buttons */
    int lw = S(g_logo_w), lh = S(g_logo_h), lx = S(WIN_W - 18) - lw, ly = S(30);
    if (g_logo) draw_logo(dc, lx, ly, lw, lh);
    { RECT sub = { S(560), S(108), S(WIN_W - 18), S(124) }; SelectObject(dc, g_fontsm); SetTextColor(dc, C_DIM); SetBkMode(dc, TRANSPARENT);
      DrawTextA(dc, "magnetic switch trainer  ::  RY5088  ::  no telemetry, no installer", -1, &sub, DT_RIGHT | DT_TOP | DT_SINGLELINE); }
    /* left: link status + target */
    int pulse = (g_anim / 6) % 2;
    COLORREF lc = g_busy ? (pulse ? C_ICE : C_ACCENT) : g_state.ok ? (pulse ? C_CYAN : C_ACCENT) : C_DIM;
    const char *stt = g_feed == 2 ? "SHARK FEEDING" : g_feed == 1 ? "PHANTOM FEED (DRY)" : g_busy ? "WORKING" : g_state.ok ? "CHUM IN THE WATER" : "OFFLINE";
    char st[96]; snprintf(st, sizeof st, "LINK %s %s", g_busy ? "::" : (g_state.ok ? ">>" : "--"), stt);
    RECT dot = R(22, 32, 8, 8); fill(dc, dot, lc);
    textA(dc, 36, 27, st, lc, g_fontb);
    char b[160];
    if (g_state.ok) {
        snprintf(b, sizeof b, "TARGET  %.34s", g_state.model); textA(dc, 22, 48, b, C_ICE, g_font);
        snprintf(b, sizeof b, "ID %lu  FW %04X  %.3fmm/step  %s", (unsigned long)g_state.id, g_state.usb, g_state.step ? 1.0 / g_state.step : 0.0,
                 g_state.fam == 'Y' ? "READ-ONLY" : g_state.known ? "SUPPORTED" : "GENERIC");
        textA(dc, 22, 66, b, C_TEXT, g_fontsm);
    } else {
        snprintf(b, sizeof b, "TARGET  none  //  %d boards known", ry_catalogue_count()); textA(dc, 22, 48, b, C_DIM, g_font);
        textA(dc, 22, 66, "plug in by USB cable, then establish link", C_DIM, g_fontsm);
    }
    textA(dc, 198, 79, g_follow ? "PROFILES :: AUTO" : "PROFILES", g_follow ? C_CYAN : C_DIM, g_fontsm);
    /* middle: the music's layers, live - you can see the score change with what you do */
    {
        static const char *LBL[8] = { "BASS", "HATS", "DRUM", "CHRD", "PAD", "LEAD", "FEED", "SONR" };
        int x0 = 352, y0 = 26, colw = 30, gapx = 5, nseg = 12, segh = 5;
        for (int c = 0; c < 8; c++) {
            float v = g_meters[c]; if (v > 1) v = 1;
            int lit = (int)(v * nseg + 0.5f);
            for (int k = 0; k < nseg; k++) {
                RECT sr = R(x0 + c * (colw + gapx), y0 + (nseg - 1 - k) * (segh + 1), colw, segh);
                COLORREF on = k >= 10 ? RGB(255, 90, 90) : k >= 7 ? mix(C_CYAN, C_ICE, 0.6) : C_CYAN;
                if (c == 6) on = k >= 7 ? RGB(255, 70, 70) : RGB(220, 40, 52);
                if (c == 7) on = SONAR;
                fill(dc, sr, k < lit ? on : mix(C_VOID, C_BORDER2, 0.6));
            }
            RECT lr = R(x0 + c * (colw + gapx) - 4, y0 + nseg * (segh + 1) + 2, colw + 8, 12);
            SelectObject(dc, g_fontsm); SetTextColor(dc, lit ? C_TEXT : C_DIM); SetBkMode(dc, TRANSPARENT);
            DrawTextA(dc, LBL[c], -1, &lr, DT_CENTER | DT_TOP | DT_SINGLELINE);
        }
        /* beat lamp */
        RECT bl = R(x0 - 18, y0, 8, 8); fill(dc, bl, mix(C_DEEP, C_HOT, g_beat_flash));
    }
    hline(dc, 0, cr.right, h.bottom - 1, C_BORDER);
}

/* ------------------------------------------------------------------ INFO line + sine scroller */
static const char SCROLL[] =
    "      CHUM v1.9 ... the keyboard tuner that never phones home, mostly because it has nobody to call ... "
    "link up and the bait hits the water, write and the shark eats ... "
    "rapid trigger * actuation * dead zones * 8 kHz polling, because 1 kHz was clearly what was holding your aim back ... "
    "no telemetry, no installer, no updater, no autostart, no cloud account, no 'experience' ... "
    "every change is backed up first, so you can undo bad decisions faster than you made them ... "
    "swap O and P and watch everyone who borrows your keyboard question reality ... "
    "four profiles, because one keyboard layout per country was never going to be enough ... "
    "writes now come with a riff grouped in sevens, at no extra cost ... "
    "526 boards in the catalogue and not one of them asked you to log in ... the music is synthesised in code, no samples were harmed ... "
    "if a key chatters it is not haunted, raise the debounce ... the fin you see is decorative, probably ... stay hydrated, sharks ...      ";

static void paint_bottom(HDC dc, RECT cr) {
    RECT ib = { 0, S(758), cr.right, S(778) };
    fill(dc, ib, C_VOID);
    hline(dc, 0, cr.right, ib.top, C_BORDER2);
    textA(dc, 16, 761, "INFO\xBB", C_CYAN, g_fontb);
    textA(dc, 60, 761, g_info[0] ? g_info : help_for(0), C_ICE, g_fontsm);
    RECT sc = { 0, S(778), cr.right, cr.bottom };
    vgrad(dc, sc, mix(C_VOID, C_ACCENT, 0.03), mix(C_VOID, C_ACCENT, 0.13));
    SelectObject(dc, g_fontscroll); SetBkMode(dc, TRANSPARENT);
    SIZE cw; GetTextExtentPoint32A(dc, "W", 1, &cw);
    int len = (int)strlen(SCROLL), total = len * cw.cx;
    int off = (g_anim * S(3)) % total;
    for (int i = 0; i < len; i++) {
        int x = i * cw.cx - off;
        if (x < -cw.cx) x += total;
        if (x > cr.right) continue;
        int y = S(780) + (int)(sin(x * 0.02 + g_anim * 0.14) * S(4));
        SetTextColor(dc, cycle(x / 6));
        TextOutA(dc, x, y, &SCROLL[i], 1);
    }
}

/* ------------------------------------------------------------------ key map helpers */
static int pos_hid(const uint8_t *m) { /* returns HID usage, 0xF0 for Fn, 0 for empty/other */
    if (m[0] == 0 && m[1] == 0 && m[3] == 0) return m[2];
    if (m[0] == 10 && m[1] == 1) return 0xF0;
    return 0;
}
static const char *hid_label(int hid, char *buf, size_t n) {
    if (hid == 0xF0) { snprintf(buf, n, "Fn"); return buf; }
    const char *s = hid_usage_name(hid);
    if (s) snprintf(buf, n, "%s", s); else snprintf(buf, n, "0x%02X", hid);
    return buf;
}
/* the X98HE art is a drawing of PRINTED legends, so hotspots map through the factory layout, never through the live
 * one - after "swap O P" the drawn O must still be the physical O key. */
static void map_hotpos(void) {
    for (int i = 0; i < KBART_NHOT; i++) {
        g_hotpos[i] = -1;
        for (int p = 0; p < RY_POS; p++) if (pos_hid(X98HE_MATRIX + p * 4) == KBART_HOT[i].hid) { g_hotpos[i] = p; break; }
    }
}
/* ---- remap state */
static int g_swap_from = -1;                    /* matrix position waiting for its swap partner */
/* ---- key test: read-only, uses only the WM_KEYDOWN/WM_CHAR messages CHUM's own map receives while it has focus */
static int g_kt = 0, g_kt_focus = 0, g_kt_last = -1, g_kt_lasthid = 0, g_kt_lastsc = 0, g_kt_mods = 0;
static uint8_t g_kt_down[RY_POS], g_kt_seen[RY_POS]; static int g_kt_flash[RY_POS], g_kt_chat[RY_POS];
static DWORD g_kt_up[RY_POS]; static char g_kt_char[40];
static kslot g_undo[RY_POS]; static int g_nundo = 0; static char g_undo_what[96];
static const uint8_t *def_matrix(void) {
    if (!g_state.ok) return NULL;
    if (g_state.id == 2964) return X98HE_MATRIX;
    return A.ry.model ? A.ry.model->default_matrix : NULL;
}
static int is_remapped(int p) {
    const uint8_t *d = def_matrix();
    return d && p >= 0 && g_state.base_ok && memcmp(g_state.base + p * 4, d + p * 4, 4) != 0;
}
static int count_remaps(void) { int n = 0; for (int p = 0; p < RY_POS; p++) n += is_remapped(p); return n; }
static int count_fn_live(void) { int n = 0; for (int p = 0; p < RY_POS; p++) n += g_state.base[p * 4] == 10 && g_state.base[p * 4 + 1] == 1; return n; }
/* printed name of a matrix position: factory layout if known, else what it types now */
static const char *phys_name(int p, char *b, size_t n) {
    const uint8_t *d = def_matrix();
    char t[48];
    if (d) return hid_label(pos_hid(d + p * 4), b, n);
    app_action_name(g_state.base + p * 4, t, sizeof t); snprintf(b, n, "%s", t); return b;
}
static int find_phys(int hid) {     /* position whose printed legend is hid */
    const uint8_t *d = def_matrix();
    for (int p = 0; p < RY_POS; p++) if (pos_hid((d ? d : g_state.base) + p * 4) == hid) return p;
    return -1;
}
/* grid mode geometry: matrix is column-major, 6 rows per column */
static RECT grid_cell(int pos) {
    int col = pos / 6, row = pos % 6;
    int cw = 880 / 22, ch = 314 / 6;
    RECT r = { S(col * cw + 2), S(row * ch + 3), S(col * cw + cw - 2), S(row * ch + ch - 3) };
    return r;
}
static RECT hot_rect(int i) {
    RECT r = { S(KBART_HOT[i].x - 4), S(KBART_HOT[i].y - 2), S(KBART_HOT[i].x + KBART_HOT[i].w + 4), S(KBART_HOT[i].y + KBART_HOT[i].h + 2) };
    return r;
}
static RECT gen_rect(int pos) {
    krect k = g_genr[pos]; RECT r = { S(k.x), S(k.y), S(k.x + k.w), S(k.y + k.h) }; return r;
}
static int key_pos(int k) { return art_mode() ? g_hotpos[k] : k; }
static int key_count(void) { return art_mode() ? KBART_NHOT : RY_POS; }
static int key_exists(int k) { return art_mode() ? 1 : (g_state.base_ok && pos_hid(g_state.base + k * 4)); }
static int *key_sel(int k) { return art_mode() ? &g_selhot[k] : &g_selpos[k]; }
static int key_hid(int k) { return art_mode() ? KBART_HOT[k].hid : pos_hid(g_state.base + k * 4); }
static RECT key_rect(int k) { return art_mode() ? hot_rect(k) : gen_mode() ? gen_rect(k) : grid_cell(k); }

static int count_selected(void) { int n = 0; for (int k = 0; k < key_count(); k++) if (key_exists(k) && *key_sel(k)) n++; return n; }

static int action_blank(const uint8_t *m, HKL hkl);
static void describe_key(int k, char *out, size_t n) {
    char nm[24]; hid_label(key_hid(k), nm, sizeof nm);
    int p = key_pos(k);
    if (!g_state.ok || p < 0 || !g_state.have_mag) { snprintf(out, n, "KEY %s  -  link the keyboard to see its switch settings.", nm); return; }
    const ry_mag *m = &g_state.mag; double st = g_state.step ? g_state.step : 100;
    char rm[72] = "", an[48], pn[24];
    if (is_remapped(p)) { app_action_name(g_state.base + p * 4, an, sizeof an); snprintf(rm, sizeof rm, "  ->  TYPES %s", an); }
    if (action_blank(g_state.base + p * 4, g_hkl) && g_swap_from < 0) {
        app_action_name(g_state.base + p * 4, an, sizeof an);
        snprintf(out, n, "KEY %s sends %s: NOTHING in your current Windows layout (only ABNT2 has it). Put it on its own profile: REMAP > LAYOUT > PROFILES.", nm, an);
        return;
    }
    if (g_swap_from >= 0) {
        snprintf(out, n, "PICKED %s  ::  click (or drop on) %s to swap them  ::  click %s again to drop it, or use the buttons below",
                 phys_name(g_swap_from, pn, sizeof pn), nm, pn);
        return;
    }
    snprintf(out, n, "KEY %s%s  pos %d  ::  ACT %.2fmm  REL %.2fmm  ::  RT %s %.2f/%.2f  ::  DZ %.2f  ::  %s",
             nm, rm, p, m->act[p] / st, m->rel[p] / st, (m->mode[p] & 0x80) ? "ON" : "off", m->rtp[p] / st, m->rtr[p] / st, m->dz[p] / st,
             *key_sel(k) ? "SELECTED  ::  right-click = remap menu" : "click = select  ::  right-click = remap menu");
}

static void build_keyspec(char *out, size_t n) {
    out[0] = 0;
    if (!count_selected()) return;           /* empty = all keys */
    size_t o = 0;
    for (int k = 0; k < key_count(); k++) {
        if (!key_exists(k) || !*key_sel(k)) continue;
        int p = key_pos(k);
        char item[16];
        if (p >= 0) snprintf(item, sizeof item, "pos:%d", p);
        else if (key_hid(k) == 0xF0) snprintf(item, sizeof item, "Fn");
        else snprintf(item, sizeof item, "0x%02X", key_hid(k));
        o += (size_t)snprintf(out + o, n - o, "%s%s", o ? "," : "", item);
        if (o >= n - 16) break;
    }
}


/* ------------------------------------------------------------------ generated key art for every other board
 * Seeded by the part number (model ID): the marble pattern, hue and glitch bands are unique per model, the key
 * layout comes from the board's own key matrix (row = pos % 6, ordered by matrix column). */
static uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static float key_units(int hid) {
    switch (hid) {
    case 0x2C: return 6.25f;                         /* space */
    case 0xE1: case 0x28: return 2.25f;              /* left shift, enter */
    case 0x2A: case 0x62: return 2.0f;               /* backspace, keypad 0 */
    case 0x39: case 0xE5: return 1.75f;              /* caps, right shift */
    case 0x2B: case 0x31: return 1.5f;               /* tab, backslash */
    case 0xE0: case 0xE2: case 0xE3: case 0xE4: case 0xE6: case 0xE7: case 0xF0: case 0x65: return 1.25f;
    }
    return 1.0f;
}
static const char *cap_legend(int hid, char *b, size_t n) {
    static const struct { int h; const char *s; } SH[] = {
        { 0x2D, "-" }, { 0x2E, "=" }, { 0x2F, "[" }, { 0x30, "]" }, { 0x31, "\\" }, { 0x33, ";" }, { 0x34, "'" }, { 0x35, "`" },
        { 0x36, "," }, { 0x37, "." }, { 0x38, "/" }, { 0x2A, "Bksp" }, { 0x39, "Caps" }, { 0x2C, "" }, { 0x46, "PrtSc" },
        { 0x47, "ScrLk" }, { 0x4B, "PgUp" }, { 0x4E, "PgDn" }, { 0x49, "Ins" }, { 0x4C, "Del" }, { 0x4F, ">" }, { 0x50, "<" },
        { 0x51, "v" }, { 0x52, "^" }, { 0x53, "Num" }, { 0x58, "Ent" }, { 0xE3, "Win" }, { 0xE7, "Win" }, { 0x65, "Menu" } };
    for (size_t i = 0; i < sizeof SH / sizeof SH[0]; i++) if (SH[i].h == hid) { snprintf(b, n, "%s", SH[i].s); return b; }
    hid_label(hid, b, n);
    if (!strncmp(b, "KP", 2) && b[2]) memmove(b, b + 2, strlen(b + 2) + 1);
    return b;
}
static void gen_build(void) {
    static uint32_t last_sig;
    if (!g_state.ok || !g_state.base_ok || art_mode()) { g_gen_ok = 0; return; }
    uint32_t sig = hash32(g_state.id);
    for (int i = 0; i < RY_POS * 4; i++) sig = hash32(sig ^ g_state.base[i]);
    if (g_gen_ok && sig == last_sig) return;
    last_sig = sig; g_gen_ok = 0;
    const int W = KBART_W, H = KBART_H;
    int rows[6][RY_POS / 6 + 2], nr[6] = { 0 }, used = 0;
    for (int p = 0; p < RY_POS; p++) if (pos_hid(g_state.base + p * 4)) rows[p % 6][nr[p % 6]++] = p;
    float rowu[6] = { 0 }, maxu = 0;
    for (int r = 0; r < 6; r++) {
        for (int i = 0; i < nr[r]; i++) {
            rowu[r] += key_units(pos_hid(g_state.base + rows[r][i] * 4));
            if (i && rows[r][i] / 6 - rows[r][i - 1] / 6 > 1) rowu[r] += 0.35f;
        }
        if (nr[r]) used++;
        if (rowu[r] > maxu) maxu = rowu[r];
    }
    if (!used || maxu <= 0) return;
    float u = (W - 48) / maxu, uy = (H - 58) / (float)used;
    if (u > uy) u = uy;
    if (u > 52) u = 52;
    int top = (H - 26 - (int)(u * used)) / 2, left = (W - (int)(u * maxu)) / 2;
    memset(g_genr, 0, sizeof g_genr);
    int ry = top;
    for (int r = 0; r < 6; r++) {
        if (!nr[r]) continue;
        float x = (float)left;
        for (int i = 0; i < nr[r]; i++) {
            int pos = rows[r][i];
            if (i && pos / 6 - rows[r][i - 1] / 6 > 1) x += u * 0.35f;
            float w = u * key_units(pos_hid(g_state.base + pos * 4));
            krect k = { (short)(x + 2), (short)(ry + 2), (short)(w - 4), (short)(u - 4) };
            g_genr[pos] = k;
            x += w;
        }
        ry += (int)u;
    }
    g_gen_ok = 1;
}
static int map_kind(void) { return art_mode() ? 0 : gen_mode() ? 1 : 2; }

/* ------------------------------------------------------------------ key map control */
static int is_main_hid(int h) { return (h >= 0x04 && h <= 0x27) || (h >= 0x2D && h <= 0x38); }
/* one clean keycap; the legend is the PRINTED key (art) or what the key types (other boards) */
static void cap_draw(HDC dc, RECT kr, int hid, int sel, int hov, int picked) {
    COLORREF face = mix(C_PANEL, C_ACCENT, is_main_hid(hid) ? 0.15 : 0.07);
    if (sel) face = mix(C_PANEL, C_ACCENT, 0.42);
    if (picked) face = mix(C_PANEL, RGB(255, 186, 40), 0.30);
    COLORREF edge = picked ? RGB(255, 186, 40) : sel ? C_CYAN : hov ? C_ICE : mix(C_PANEL, C_ACCENT, 0.46);
    SetDCBrushColor(dc, face); SetDCPenColor(dc, edge);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op = SelectObject(dc, GetStockObject(DC_PEN));
    RoundRect(dc, kr.left, kr.top, kr.right, kr.bottom, S(8), S(8));
    if (sel || picked || hov) { RECT in = kr; InflateRect(&in, -1, -1); SetDCBrushColor(dc, face); RoundRect(dc, in.left, in.top, in.right, in.bottom, S(7), S(7)); }
    SelectObject(dc, ob); SelectObject(dc, op);
    hline(dc, kr.left + S(5), kr.right - S(5), kr.top + 2, mix(face, C_ICE, 0.22));       /* top sheen */
    char lg[16];
    if (hid == 0xF0) snprintf(lg, sizeof lg, "Fn"); else cap_legend(hid, lg, sizeof lg);
    int big = strlen(lg) <= 2;
    SelectObject(dc, big ? g_fontcap : g_fontcap2); SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, sel || picked ? C_HOT : big ? C_ICE : C_TEXT);
    RECT tr = { kr.left + S(6), kr.top + S(big ? 4 : 5), kr.right - S(4), kr.bottom - S(4) };
    DrawTextA(dc, lg, -1, &tr, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}
/* what to do right now, in words: the strip at the bottom of the key map */
static void mode_banner(char *b, size_t n) {
    char pn[24], an[48];
    if (g_mode == MODE_REMAP) {
        if (!g_state.ok) snprintf(b, n, "REMAP  ::  press ESTABLISH LINK first - remaps live inside the keyboard");
        else if (g_swap_from >= 0) {
            app_action_name(g_state.base + g_swap_from * 4, an, sizeof an);
            snprintf(b, n, "REMAP  ::  %s picked (types %s)  ->  click or drag onto another key to SWAP  ::  click it again to drop",
                     phys_name(g_swap_from, pn, sizeof pn), an);
        } else snprintf(b, n, "REMAP  ::  click a key to pick it, then click (or drag onto) another key to SWAP them");
    } else if (g_mode == MODE_TEST)
        snprintf(b, n, "TEST  ::  press keys  ::  green = seen, red CH = chatter  ::  the info line shows what Windows typed");
    else snprintf(b, n, "TUNE  ::  click keys to choose where ACTUATION / RT apply (none = all)  ::  right-click = remap menu");
}
static void paint_map(HDC dc, RECT r) {
    fill(dc, r, C_VOID);
    int ox = -S(MAP_X), oy = -S(MAP_Y);
    paint_rays(dc, ox, oy, MAP_Y, MAP_Y + KBART_H, 0, 0, 22);
    afill(dc, 0, 0, r.right, r.bottom, RGB(210, 0, 18), (int)(g_tb * (40 + 18 * sin(g_anim * 0.25))));
    /* plate behind the keys */
    RECT pl = { 1 << 20, 1 << 20, -(1 << 20), -(1 << 20) }; int any = 0;
    for (int k = 0; k < key_count(); k++) {
        if (!key_exists(k)) continue;
        RECT kr = key_rect(k); any = 1;
        if (kr.left < pl.left) pl.left = kr.left;
        if (kr.top < pl.top) pl.top = kr.top;
        if (kr.right > pl.right) pl.right = kr.right;
        if (kr.bottom > pl.bottom) pl.bottom = kr.bottom;
    }
    if (any) {
        InflateRect(&pl, S(10), S(9));
        SetDCBrushColor(dc, mix(C_VOID, C_PANEL, 0.75)); SetDCPenColor(dc, C_BORDER2);
        HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op = SelectObject(dc, GetStockObject(DC_PEN));
        RoundRect(dc, pl.left, pl.top, pl.right, pl.bottom, S(14), S(14));
        SelectObject(dc, ob); SelectObject(dc, op);
    }
    fx_draw(dc, ox, oy);
    double st = g_state.step ? g_state.step : 100;
    for (int k = 0; k < key_count(); k++) {
        if (!key_exists(k)) continue;
        RECT kr = key_rect(k);
        int p = key_pos(k), sel = *key_sel(k) && g_mode == MODE_TUNE, hov = k == g_hovkey;
        cap_draw(dc, kr, key_hid(k), sel, hov, p >= 0 && p == g_swap_from);
        if (g_state.ok && g_state.have_mag && p >= 0 && g_mode == MODE_TUNE) {
            /* actuation bar along the bottom of the key: longer = deeper */
            double act = g_state.mag.act[p] / st; if (act > 4) act = 4;
            int bw = (int)((kr.right - kr.left - S(12)) * act / 4.0);
            RECT bar = { kr.left + S(6), kr.bottom - S(6), kr.left + S(6) + bw, kr.bottom - S(4) };
            fill(dc, bar, mix(C_ICE, C_ACCENT, act / 4.0));
            if (g_state.mag.mode[p] & 0x80) {     /* rapid trigger tag */
                RECT tg = { kr.right - S(18), kr.top + S(3), kr.right - S(4), kr.top + S(12) };
                fill(dc, tg, C_CYAN);
                SelectObject(dc, g_fontsm); SetTextColor(dc, C_VOID); SetBkMode(dc, TRANSPARENT);
                DrawTextA(dc, "RT", -1, &tg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        }
        if (p >= 0 && is_remapped(p)) {          /* amber tag: what the key types now */
            char an[48]; wchar_t wt[56]; app_action_name(g_state.base + p * 4, an, sizeof an);
            if (!strcmp(an, "Intl1")) snprintf(an, sizeof an, "/?");
            else if (!strcmp(an, "NonUSBackslash")) snprintf(an, sizeof an, "\\|");
            else if (!strcmp(an, "KP/")) snprintf(an, sizeof an, "/");
            else if (!strcmp(an, "disabled")) snprintf(an, sizeof an, "OFF");
            wt[0] = 0x2192; { int q = 0; for (; an[q] && q < 54; q++) wt[q + 1] = (unsigned char)an[q]; wt[q + 1] = 0; }
            RECT tg = { kr.left + S(4), kr.bottom - S(16), kr.right - S(4), kr.bottom - S(5) };
            int blank = action_blank(g_state.base + p * 4, g_hkl);
            fill(dc, tg, blank ? RGB(255, 70, 70) : RGB(255, 186, 40));
            if (blank) { RECT st = { tg.left + S(3), (tg.top + tg.bottom) / 2, tg.right - S(3), (tg.top + tg.bottom) / 2 + 1 }; fill(dc, st, RGB(60, 0, 0)); }   /* struck out: types nothing here */
            SelectObject(dc, g_fontsm); SetTextColor(dc, RGB(20, 8, 0)); SetBkMode(dc, TRANSPARENT);
            DrawTextW(dc, wt, -1, &tg, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        if (g_kt && p >= 0) {                    /* key test: lit while held, fading flash, green tick once seen */
            if (g_kt_down[p] || g_kt_flash[p] > 0) {
                int a = g_kt_down[p] ? 150 : g_kt_flash[p] * 9;
                afill(dc, kr.left + 2, kr.top + 2, kr.right - kr.left - 4, kr.bottom - kr.top - 4, C_HOT, a);
            }
            if (g_kt_seen[p]) { RECT t = { kr.right - S(10), kr.bottom - S(10), kr.right - S(4), kr.bottom - S(4) }; fill(dc, t, RGB(80, 255, 140)); }
            if (g_kt_chat[p]) {
                RECT t = { kr.right - S(20), kr.top + S(3), kr.right - S(4), kr.top + S(13) }; fill(dc, t, RGB(255, 70, 70));
                SelectObject(dc, g_fontsm); SetTextColor(dc, C_HOT); SetBkMode(dc, TRANSPARENT);
                DrawTextA(dc, "CH", -1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        }
        if (p >= 0 && p == g_swap_from && (g_anim / 6) % 2) {    /* picked key pulses */
            RECT g = kr; InflateRect(&g, 2, 2);
            SetDCPenColor(dc, RGB(255, 186, 40)); HGDIOBJ op = SelectObject(dc, GetStockObject(DC_PEN)), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            RoundRect(dc, g.left, g.top, g.right, g.bottom, S(10), S(10)); SelectObject(dc, op); SelectObject(dc, ob);
        }
    }
    sh_draw(dc, ox, oy, 215);                   /* the shark passes over the board like a shadow */
    /* action animations */
    {
        int cx = r.right / 2, cy = (r.bottom - S(22)) / 2;
        ov_t *o;
        if ((o = ov_get(OV_SONAR))) {               /* SNIFF: a sonar scope over the keyboard */
            double ang = o->t * 0.11;
            for (int k = 1; k <= 4; k++) ring(dc, cx, cy, S(40 * k), mix(C_VOID, SONAR, 0.22));
            seg(dc, cx - S(170), cy, cx + S(170), cy, mix(C_VOID, SONAR, 0.18)); seg(dc, cx, cy - S(150), cx, cy + S(150), mix(C_VOID, SONAR, 0.18));
            for (int i = 0; i < 16; i++) {
                double a2 = ang - i * 0.04;
                seg(dc, cx, cy, cx + (int)(cos(a2) * S(175)), cy + (int)(sin(a2) * S(175)), mix(C_VOID, SONAR, 0.75 * (1.0 - i / 16.0)));
            }
            for (int k = 0; k < key_count(); k++) {          /* keys light up as contacts when the sweep passes */
                int p = key_pos(k); if (p < 0 || !key_exists(k)) continue;
                RECT kr = key_rect(k); int kx = (kr.left + kr.right) / 2, ky = (kr.top + kr.bottom) / 2;
                double ka = atan2(ky - cy, kx - cx), d = fmod(ang - ka + 6 * 6.283185, 6.283185);
                if (d < 0.12 && hypot(kx - cx, ky - cy) < S(175) && (p * 7 + o->t / 20) % 5 == 0) g_blip[p] = 40;
                if (g_blip[p]) { int rr = S(3) + (40 - g_blip[p]) / 6; afill(dc, kx - S(3), ky - S(3), S(6), S(6), SONAR, g_blip[p] * 6); ring(dc, kx, ky, rr, mix(C_VOID, SONAR, g_blip[p] / 40.0)); }
            }
            for (int e = 0; e < 3; e++) {                    /* the ping and its echoes, matching the sound */
                int te = o->t - e * 13; if (te < 0 || te > 40) continue;
                ring(dc, cx, cy, S(te * 9), mix(C_VOID, SONAR, (1.0 - te / 40.0) * (1.0 - e * 0.3)));
            }
            SelectObject(dc, g_fontsm); SetTextColor(dc, SONAR); SetBkMode(dc, TRANSPARENT);
            TextOutA(dc, S(14), S(10), "SONAR :: LISTENING", 18);
        }
        if ((o = ov_get(OV_SCAN))) {                /* READ BACK: a scan line sweeps down; keys flash as it passes */
            int y = (int)((r.bottom - S(22)) * (float)o->t / o->dur);
            for (int g = 1; g <= 6; g++) afill(dc, 0, y - S(4) * g, r.right, S(4), C_CYAN, 34 - g * 5);
            afill(dc, 0, y, r.right, S(2), C_ICE, 220);
            for (int k = 0; k < key_count(); k++) {
                if (!key_exists(k)) continue;
                RECT kr = key_rect(k);
                if (abs((kr.top + kr.bottom) / 2 - y) < S(14)) afill(dc, kr.left + 2, kr.top + 2, kr.right - kr.left - 4, kr.bottom - kr.top - 4, C_ICE, 90);
            }
        }
        if ((o = ov_get(OV_CHARGE))) {              /* INJECT: the frame charges up, then discharges into the keys */
            float f = (float)o->t / o->dur; int per = 2 * (r.right + r.bottom - S(22)), run = (int)(per * f), bh = r.bottom - S(22);
            int t1 = run < r.right ? run : r.right; afill(dc, 0, 0, t1, S(3), C_HOT, 230);
            if (run > r.right) { int t2 = run - r.right < bh ? run - r.right : bh; afill(dc, r.right - S(3), 0, S(3), t2, C_HOT, 230); }
            if (run > r.right + bh) { int t3 = run - r.right - bh < r.right ? run - r.right - bh : r.right; afill(dc, r.right - t3, bh - S(3), t3, S(3), C_HOT, 230); }
            if (run > 2 * r.right + bh) { int t4 = run - 2 * r.right - bh; afill(dc, 0, bh - t4, S(3), t4, C_HOT, 230); }
            if (o->t > o->dur - 4) afill(dc, 0, 0, r.right, bh, C_ICE, 30 * (o->dur - o->t));
        }
        if ((o = ov_get(OV_TRANSMIT))) {            /* TRANSMIT: a colour wave washes across the keys */
            float f = (float)o->t / o->dur * 1.4f - 0.2f;
            for (int k = 0; k < key_count(); k++) {
                if (!key_exists(k)) continue;
                RECT kr = key_rect(k);
                float ph = ((kr.left + kr.right) / 2.0f / r.right + (kr.top + kr.bottom) / 2.0f / r.bottom) * 0.5f;
                if (fabsf(ph - f) < 0.07f) afill(dc, kr.left + 2, kr.top + 2, kr.right - kr.left - 4, kr.bottom - kr.top - 4, cycle(k * 5 + o->t * 9), 150);
            }
        }
        if ((o = ov_get(OV_SAVE))) {                /* BACKUP: a square closes in on the board, "SAVED" */
            float f = (float)o->t / o->dur; int hw = (int)(r.right / 2 * (1.0f - f)) + S(40), hh2 = (int)((r.bottom - S(22)) / 2 * (1.0f - f)) + S(16);
            RECT q = { cx - hw, cy - hh2, cx + hw, cy + hh2 }; frame(dc, q, mix(C_VOID, C_ICE, 1.0 - f * 0.5));
            if (o->t > 8) { SelectObject(dc, g_fontb); SetTextColor(dc, mix(C_VOID, C_ICE, 1.0 - f * 0.6)); SetBkMode(dc, TRANSPARENT);
                RECT tr = { cx - S(60), cy - S(10), cx + S(60), cy + S(10) }; DrawTextA(dc, "BACKUP SAVED", -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
        }
        if ((o = ov_get(OV_REWIND))) {              /* RESTORE: VHS rewind streaks */
            srand((unsigned)o->t * 7919u);
            for (int i = 0; i < 9; i++) { int y = rand() % (r.bottom - S(22)), len = S(60) + rand() % S(200), x = r.right - ((o->t * S(70) + i * S(97)) % (r.right + len));
                afill(dc, x, y, len, S(2), C_ICE, 120); }
            srand((unsigned)GetTickCount());
            SelectObject(dc, g_fontb); SetTextColor(dc, C_ICE); SetBkMode(dc, TRANSPARENT); TextOutA(dc, S(14), S(10), "<< REWIND", 9);
        }
        if ((o = ov_get(OV_OK))) {                  /* success: a ripple from the middle */
            int rr = S(o->t * 14); ring(dc, cx, cy, rr, mix(C_VOID, RGB(80, 255, 140), 1.0 - (float)o->t / o->dur)); ring(dc, cx, cy, rr / 2, mix(C_VOID, RGB(80, 255, 140), 0.6 * (1.0 - (float)o->t / o->dur)));
        }
        if ((o = ov_get(OV_FAIL))) afill(dc, 0, 0, r.right, r.bottom, RGB(255, 30, 40), 12 * (o->dur - o->t));
        if ((o = ov_get(OV_SWAP))) {                /* swap: an arc between the two keys */
            RECT a1 = { 0 }, a2 = { 0 }; int f1 = 0, f2 = 0;
            for (int k = 0; k < key_count(); k++) { if (key_pos(k) == o->a) { a1 = key_rect(k); f1 = 1; } if (key_pos(k) == o->b) { a2 = key_rect(k); f2 = 1; } }
            if (f1 && f2) {
                int x1 = (a1.left + a1.right) / 2, y1 = (a1.top + a1.bottom) / 2, x2 = (a2.left + a2.right) / 2, y2 = (a2.top + a2.bottom) / 2;
                float fr = (float)o->t / o->dur; int steps = 24, lift = S(50) + abs(x2 - x1) / 4;
                for (int i = 0; i < steps; i++) {
                    float u0 = (float)i / steps, u1 = (float)(i + 1) / steps; if (u0 > fr * 1.6f) break;
                    int px0 = x1 + (int)((x2 - x1) * u0), py0 = y1 + (int)((y2 - y1) * u0) - (int)(lift * 4 * u0 * (1 - u0));
                    int px1 = x1 + (int)((x2 - x1) * u1), py1 = y1 + (int)((y2 - y1) * u1) - (int)(lift * 4 * u1 * (1 - u1));
                    seg(dc, px0, py0, px1, py1, mix(C_VOID, RGB(255, 186, 40), 1.0 - fr * 0.7));
                }
                afill(dc, a1.left + 2, a1.top + 2, a1.right - a1.left - 4, a1.bottom - a1.top - 4, RGB(255, 186, 40), (int)(120 * (1 - fr)));
                afill(dc, a2.left + 2, a2.top + 2, a2.right - a2.left - 4, a2.bottom - a2.top - 4, RGB(255, 186, 40), (int)(120 * (1 - fr)));
            }
        }
        for (int i = 0; i < NOV; i++) if (g_ov[i].kind == OV_KEYPING) {   /* key test: a ripple where you pressed */
            for (int k = 0; k < key_count(); k++) if (key_pos(k) == g_ov[i].a) {
                RECT kr = key_rect(k); ring(dc, (kr.left + kr.right) / 2, (kr.top + kr.bottom) / 2, S(6 + g_ov[i].t * 3), mix(C_VOID, C_HOT, 1.0 - (float)g_ov[i].t / g_ov[i].dur));
            }
        }
    }
    /* dragging a picked key: a ghost cap follows the cursor */
    if (g_drag && g_drag_moved && g_swap_from >= 0) {
        RECT gr = { g_drag_x - S(18), g_drag_y - S(14), g_drag_x + S(18), g_drag_y + S(14) };
        char pn[24]; phys_name(g_swap_from, pn, sizeof pn);
        afill(dc, gr.left, gr.top, gr.right - gr.left, gr.bottom - gr.top, RGB(255, 186, 40), 170);
        SelectObject(dc, g_fontcap2); SetTextColor(dc, RGB(20, 8, 0)); SetBkMode(dc, TRANSPARENT);
        DrawTextA(dc, pn, -1, &gr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    /* the strip: what clicking does right now + which board this is */
    {
        RECT bs = { 0, r.bottom - S(21), r.right, r.bottom };
        afill(dc, bs.left, bs.top, bs.right - bs.left, bs.bottom - bs.top, C_VOID, 200);
        hline(dc, 0, r.right, bs.top, g_mode == MODE_REMAP ? RGB(255, 186, 40) : g_mode == MODE_TEST ? RGB(80, 255, 140) : C_BORDER2);
        char b[256]; mode_banner(b, sizeof b);
        SelectObject(dc, g_fontsm); SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, g_mode == MODE_REMAP ? RGB(255, 200, 90) : g_mode == MODE_TEST ? RGB(120, 255, 170) : C_TEXT);
        RECT tr = { S(10), bs.top, r.right - S(170), bs.bottom }; DrawTextA(dc, b, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        char w[96]; int nr = count_remaps();
        if (!g_state.ok) snprintf(w, sizeof w, "X98HE  (offline)");
        else snprintf(w, sizeof w, "P/N %lu%s", (unsigned long)g_state.id, nr ? "" : "");
        if (g_state.ok && nr) { size_t l = strlen(w); snprintf(w + l, sizeof w - l, " :: %d remapped", nr); }
        SetTextColor(dc, C_DIM); RECT wr = { r.right - S(168), bs.top, r.right - S(8), bs.bottom };
        DrawTextA(dc, w, -1, &wr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    if (g_kt && !g_kt_focus) {
        afill(dc, 0, 0, r.right, r.bottom - S(22), C_VOID, 140);
        SelectObject(dc, g_fontb); SetTextColor(dc, C_ICE); SetBkMode(dc, TRANSPARENT);
        RECT rr = r; rr.bottom -= S(22);
        DrawTextA(dc, "KEY TEST PAUSED - click here, then press keys", -1, &rr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (map_kind() == 2 && !g_state.base_ok) {
        SelectObject(dc, g_font); SetTextColor(dc, C_DIM); SetBkMode(dc, TRANSPARENT);
        DrawTextA(dc, "key layout could not be read from this board", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static int map_hit(int x, int y) {
    for (int k = 0; k < key_count(); k++) {
        if (!key_exists(k)) continue;
        RECT kr = key_rect(k); POINT pt = { x, y };
        if (PtInRect(&kr, pt)) return k;
    }
    return -1;
}


/* ------------------------------------------------------------------ key test */
/* Windows scan code (set 1, as in WM_KEYDOWN lParam) -> USB HID usage */
static int scan_to_hid(int sc, int ext, int vk) {
    if (vk == VK_PAUSE) return 0x48;
    if (vk == VK_NUMLOCK) return 0x53;
    if (ext) switch (sc) {
        case 0x1C: return 0x58; case 0x1D: return 0xE4; case 0x35: return 0x54; case 0x37: return 0x46; case 0x38: return 0xE6;
        case 0x47: return 0x4A; case 0x48: return 0x52; case 0x49: return 0x4B; case 0x4B: return 0x50; case 0x4D: return 0x4F;
        case 0x4F: return 0x4D; case 0x50: return 0x51; case 0x51: return 0x4E; case 0x52: return 0x49; case 0x53: return 0x4C;
        case 0x5B: return 0xE3; case 0x5C: return 0xE7; case 0x5D: return 0x65; case 0x36: return 0xE5;
        default: return 0;
    }
    static const uint8_t T[0x80] = {
        /*00*/ 0, 0x29, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x2D, 0x2E, 0x2A, 0x2B,
        /*10*/ 0x14, 0x1A, 0x08, 0x15, 0x17, 0x1C, 0x18, 0x0C, 0x12, 0x13, 0x2F, 0x30, 0x28, 0xE0, 0x04, 0x16,
        /*20*/ 0x07, 0x09, 0x0A, 0x0B, 0x0D, 0x0E, 0x0F, 0x33, 0x34, 0x35, 0xE1, 0x31, 0x1D, 0x1B, 0x06, 0x19,
        /*30*/ 0x05, 0x11, 0x10, 0x36, 0x37, 0x38, 0xE5, 0x55, 0xE2, 0x2C, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E,
        /*40*/ 0x3F, 0x40, 0x41, 0x42, 0x43, 0x53, 0x47, 0x5F, 0x60, 0x61, 0x56, 0x5C, 0x5D, 0x5E, 0x57, 0x59,
        /*50*/ 0x5A, 0x5B, 0x62, 0x63, 0, 0, 0x64, 0x44, 0x45, 0x67, 0, 0, 0, 0, 0, 0,
        /*60*/ 0, 0, 0, 0, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F, 0x70, 0x71, 0x72, 0,
        /*70*/ 0x88, 0, 0, 0x87, 0, 0, 0x73, 0, 0, 0x8A, 0, 0x8B, 0, 0x89, 0x85, 0 };
    return sc < 0x80 ? T[sc] : 0;
}
static const uint8_t *kt_matrix(void) { return g_state.ok && g_state.base_ok ? g_state.base : X98HE_MATRIX; }
static const char *kt_phys(int p, char *b, size_t n) {
    if (g_state.ok) return phys_name(p, b, n);
    return hid_label(pos_hid(X98HE_MATRIX + p * 4), b, n);
}
/* physical key that sends this usage now: exact single key first, then a combo whose modifiers are held */
static int kt_find(int hid) {
    const uint8_t *m = kt_matrix();
    if (hid >= 0xE0 && hid <= 0xE7) {
        for (int p = 0; p < RY_POS; p++) if (pos_hid(m + p * 4) == hid) return p;
        return -1;
    }
    for (int p = 0; p < RY_POS; p++) { const uint8_t *k = m + p * 4; if (!k[0] && !k[3] && k[2] == hid && k[1] && k[1] == g_kt_mods) return p; }
    for (int p = 0; p < RY_POS; p++) if (pos_hid(m + p * 4) == hid) return p;
    if (hid == 0x31 || hid == 0x32) {           /* backslash and the ISO hash key share a scan code */
        int alt = hid == 0x31 ? 0x32 : 0x31;
        for (int p = 0; p < RY_POS; p++) if (pos_hid(m + p * 4) == alt) return p;
    }
    return -1;
}
/* does this Windows layout give the key a character? (Intl1 = ABNT2 '/ ?' is blank in US/ANSI) */
static int layout_types_sc(HKL hkl, UINT sc, int altgr) {
    UINT vk = MapVirtualKeyExW(sc, MAPVK_VSC_TO_VK, hkl);
    if (!vk) return 0;
    BYTE ks[256]; WCHAR b[8]; memset(ks, 0, sizeof ks);
    if (altgr) { ks[VK_CONTROL] = ks[VK_LCONTROL] = ks[VK_MENU] = ks[VK_RMENU] = 0x80; }
    int n = ToUnicodeEx(vk, sc, ks, b, 8, 4, hkl);                 /* flag 4: leave the keyboard state alone */
    if (n < 0) ToUnicodeEx(vk, sc, ks, b, 8, 4, hkl);               /* dead key: clear it again on older Windows */
    return n != 0;
}
static int action_blank(const uint8_t *m, HKL hkl) {                  /* 1 = this action types nothing in hkl */
    if (m[0] || m[3]) return 0;
    if (m[1] == 0 && m[2] == 0x87) return !layout_types_sc(hkl, 0x73, 0);      /* Intl1 */
    if (m[1] == 0x40 && m[2] == 0x14) return !layout_types_sc(hkl, 0x10, 1);   /* AltGr+Q */
    return 0;
}
static const char *kt_layout(char *b, size_t n) {
    char k[KL_NAMELENGTH] = "";
    GetKeyboardLayoutNameA(k);
    static const struct { const char *id, *name; } L_[] = {
        { "00000409", "US" }, { "00020409", "US-International" }, { "00000416", "Portuguese (Brazil ABNT)" },
        { "00010416", "Portuguese (Brazil ABNT2)" }, { "00000816", "Portuguese (Portugal)" }, { "00000809", "UK" },
        { "0000040A", "Spanish" }, { "0000080A", "Latin American" }, { "00000407", "German" }, { "0000040C", "French" } };
    for (size_t i = 0; i < sizeof L_ / sizeof L_[0]; i++) if (!strcmp(k, L_[i].id)) { snprintf(b, n, "%s", L_[i].name); return b; }
    snprintf(b, n, "layout %s", k[0] ? k : "?"); return b;
}
static int kt_tested(int *total) {
    const uint8_t *m = kt_matrix(); int n = 0, t = 0;
    for (int p = 0; p < RY_POS; p++) { int h = pos_hid(m + p * 4); if (!h || h == 0xF0) continue; t++; n += g_kt_seen[p]; }
    if (total) *total = t;
    return n;
}
static void kt_info(void) {
    char pn[24], hn[32], lay[48];
    const char *hname = hid_usage_name(g_kt_lasthid);
    if (hname) snprintf(hn, sizeof hn, "%s (0x%02X)", hname, g_kt_lasthid); else snprintf(hn, sizeof hn, "0x%02X", g_kt_lasthid);
    kt_layout(lay, sizeof lay);
    if (!g_kt_lasthid) snprintf(g_info, sizeof g_info, "KEY TEST :: scan %03X has no USB usage I know  [%s]", g_kt_lastsc, lay);
    else if (g_kt_last < 0)
        snprintf(g_info, sizeof g_info, "KEY TEST :: %s arrived, but no key on this board sends it (another keyboard?)  ->  %s  [%s]",
                 hn, g_kt_char[0] ? g_kt_char : "no character", lay);
    else
        snprintf(g_info, sizeof g_info, "KEY TEST :: printed %s  ->  sends %s  ->  Windows typed %s   [%s]",
                 kt_phys(g_kt_last, pn, sizeof pn), hn, g_kt_char[0] ? g_kt_char : "nothing (modifier / control key)", lay);
    PostMessageA(g_main, WM_APP_HOVER, 1, 0);
}
static void kt_key(int down, int vk, LPARAM lp) {
    int sc = (int)((lp >> 16) & 0xFF), ext = (int)((lp >> 24) & 1), rep_ = (int)((lp >> 30) & 1);
    /* AltGr layouts (ABNT2 included) inject a fake left Ctrl right before right Alt: skip it */
    if (vk == VK_CONTROL && !ext) {
        MSG nx;
        if (PeekMessageA(&nx, g_map, down ? WM_KEYDOWN : WM_KEYUP, down ? WM_SYSKEYDOWN : WM_SYSKEYUP, PM_NOREMOVE) &&
            nx.wParam == VK_MENU && ((nx.lParam >> 24) & 1) && nx.time == (DWORD)GetMessageTime()) return;
    }
    int hid = scan_to_hid(sc, ext, vk), p = kt_find(hid);
    if (hid >= 0xE0 && hid <= 0xE7) { if (down) g_kt_mods |= 1 << (hid - 0xE0); else g_kt_mods &= ~(1 << (hid - 0xE0)); }
    if (down) {
        if (rep_) return;
        DWORD now = (DWORD)GetMessageTime();
        if (p >= 0) {
            if (!g_kt_down[p] && g_kt_up[p] && now - g_kt_up[p] < 25) {
                char pn[24]; g_kt_chat[p]++;
                char msg[120]; snprintf(msg, sizeof msg, "key test: %s pressed again %lu ms after release - possible CHATTER (raise debounce?)",
                                        kt_phys(p, pn, sizeof pn), (unsigned long)(now - g_kt_up[p]));
                append_log(msg);
            }
            g_kt_down[p] = 1; g_kt_seen[p] = 1; g_kt_flash[p] = 14;
            chum_music_note(p / 6 + (5 - p % 6) * 2);                /* every key is a note */
            ov_add(OV_KEYPING, 10, p, 0);
            RECT kr = { 0 };
            for (int k = 0; k < key_count(); k++) if (key_pos(k) == p) { kr = key_rect(k); break; }
            float cx = MAP_X + MulDiv((kr.left + kr.right) / 2, 96, g_dpi), cy = MAP_Y + MulDiv((kr.top + kr.bottom) / 2, 96, g_dpi);
            for (int i = 0; i < 4; i++) fx_new(FX_BUBBLE, cx + frand(-8, 8), cy + frand(-4, 4), frand(-0.4f, 0.4f), frand(-2.0f, -0.8f), frand(1.5f, 3.5f), 120);
        }
        g_kt_last = p; g_kt_lasthid = hid; g_kt_lastsc = sc | (ext << 8); g_kt_char[0] = 0;
        kt_info();
    } else if (p >= 0) {
        g_kt_down[p] = 0; g_kt_up[p] = (DWORD)GetMessageTime();
        if (p == g_kt_last && (is_remapped(p) || (g_kt_char[0] && strstr(g_kt_char, "dead")))) {
            char pn[24], hn[32], msg[160]; const char *hname = hid_usage_name(g_kt_lasthid);
            snprintf(hn, sizeof hn, "%s", hname ? hname : "?");
            snprintf(msg, sizeof msg, "key test: printed %s -> sends %s -> typed %s", kt_phys(p, pn, sizeof pn), hn, g_kt_char[0] ? g_kt_char : "nothing");
            append_log(msg);
        }
    }
    InvalidateRect(g_map, NULL, FALSE);
}
static void kt_char(UINT m, WPARAM w) {
    unsigned char c = (unsigned char)w;
    int dead = m == WM_DEADCHAR || m == WM_SYSDEADCHAR;
    if (c == '\r') snprintf(g_kt_char, sizeof g_kt_char, "ENTER");
    else if (c == '\b') snprintf(g_kt_char, sizeof g_kt_char, "BACKSPACE");
    else if (c == '\t') snprintf(g_kt_char, sizeof g_kt_char, "TAB");
    else if (c == 27) snprintf(g_kt_char, sizeof g_kt_char, "ESC");
    else if (c == ' ') snprintf(g_kt_char, sizeof g_kt_char, "SPACE");
    else if (c < 32) snprintf(g_kt_char, sizeof g_kt_char, "Ctrl+%c", c + '@');
    else snprintf(g_kt_char, sizeof g_kt_char, dead ? "dead key '%c' (accent - waits for the next key)" : "'%c'", c);
    kt_info();
}
static void set_mode(int m);
static void kt_toggle(void) {
    g_kt = !g_kt;
    memset(g_kt_down, 0, sizeof g_kt_down); memset(g_kt_seen, 0, sizeof g_kt_seen); memset(g_kt_flash, 0, sizeof g_kt_flash);
    memset(g_kt_chat, 0, sizeof g_kt_chat); memset(g_kt_up, 0, sizeof g_kt_up); g_kt_last = -1; g_kt_mods = 0;
    if (g_kt) {
        char lay[48];
        SetFocus(g_map);
        append_log("KEY TEST on: press any key. Nothing is written to the keyboard; CHUM only sees keys while its window has focus.");
        snprintf(g_info, sizeof g_info, "KEY TEST :: press a key  [Windows layout: %s]  ::  Fn and media keys stay inside the keyboard and never reach Windows", kt_layout(lay, sizeof lay));
    } else {
        int t; int n = kt_tested(&t); char msg[96];
        snprintf(msg, sizeof msg, "KEY TEST off: %d of %d keys reached Windows.", n, t); append_log(msg);
        SetFocus(g_main); snprintf(g_info, sizeof g_info, "%s", help_for(ID_KEYTEST));
    }
    chum_music_state(g_kt ? MS_TEST : MS_OFFLINE);
    PostMessageA(g_main, WM_APP_HOVER, 1, 0);
    InvalidateRect(g_map, NULL, FALSE); InvalidateRect(GetDlgItem(g_main, ID_KEYTEST), NULL, FALSE);
}


static const int GRP_TUNE[] = { ID_SEL_ALL, ID_SEL_WASD, ID_SEL_NONE, ID_SEL_INV };
static const int GRP_REMAP[] = { ID_RM_TO, ID_RM_DISABLE, ID_RM_RESET1, ID_RM_RESETALL, ID_RM_UNDO, ID_RM_LAYOUT };
static const int GRP_TEST[] = { ID_KT_RESET };
static void show_group(const int *ids, size_t n, int on) { for (size_t i = 0; i < n; i++) ShowWindow(GetDlgItem(g_main, ids[i]), on ? SW_SHOW : SW_HIDE); }
static void set_mode(int m) {
    if (m == g_mode && m != MODE_TEST) return;
    if (g_mode == MODE_TEST && m != MODE_TEST && g_kt) kt_toggle();
    if (m != MODE_REMAP) { g_swap_from = -1; g_drag = 0; }
    g_mode = m;
    if (m == MODE_TEST && !g_kt) kt_toggle();
    show_group(GRP_TUNE, 4, m == MODE_TUNE); show_group(GRP_REMAP, 6, m == MODE_REMAP); show_group(GRP_TEST, 1, m == MODE_TEST);
    if (m == MODE_REMAP) {
        snprintf(g_info, sizeof g_info, "%s", g_state.ok ? "REMAP: click a key to pick it, then click another key (or drag onto it) to swap them. Buttons act on the picked key."
                                                         : "REMAP: press ESTABLISH LINK first - remaps are written into the keyboard itself.");
        PostMessageA(g_main, WM_APP_HOVER, 1, 0);
    }
    RECT row = { 0, S(470), S(WIN_W), S(504) }; InvalidateRect(g_main, &row, FALSE);
    InvalidateRect(g_map, NULL, FALSE);
    InvalidateRect(GetDlgItem(g_main, ID_MODE_TUNE), NULL, FALSE); InvalidateRect(GetDlgItem(g_main, ID_MODE_REMAP), NULL, FALSE);
    InvalidateRect(GetDlgItem(g_main, ID_KEYTEST), NULL, FALSE);
}

static void key_menu(int k, POINT spt);
static void start_keymap(int kop, int p1, int p2, const uint8_t *cfg, int force);
static LRESULT CALLBACK map_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (!g_kt) break;
        if (m == WM_SYSKEYDOWN && w == VK_F4) { PostMessageA(g_main, WM_CLOSE, 0, 0); return 0; }
        kt_key(1, (int)w, l); return 0;
    case WM_KEYUP: case WM_SYSKEYUP: if (!g_kt) break; kt_key(0, (int)w, l); return 0;
    case WM_CHAR: case WM_SYSCHAR: case WM_DEADCHAR: case WM_SYSDEADCHAR: if (!g_kt) break; kt_char(m, w); return 0;
    case WM_SETFOCUS: g_kt_focus = 1; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_KILLFOCUS:
        g_kt_focus = 0; memset(g_kt_down, 0, sizeof g_kt_down); g_kt_mods = 0;
        if (g_kt) { snprintf(g_info, sizeof g_info, "KEY TEST paused - CHUM lost focus. Click the key map to resume."); PostMessageA(g_main, WM_APP_HOVER, 1, 0); }
        InvalidateRect(h, NULL, FALSE); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HDC mem = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc, r.right, r.bottom); HGDIOBJ ob = SelectObject(mem, bm);
        paint_map(mem, r);
        { ov_t *f = ov_get(OV_FAIL); int sx = f ? (int)(sin(f->t * 2.6) * S(5) * (1.0 - (float)f->t / f->dur)) : 0;
          if (sx) { RECT bg = r; fill(dc, bg, C_VOID); }
          BitBlt(dc, sx, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY); }
        SelectObject(mem, ob); DeleteObject(bm); DeleteDC(mem); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        int k = map_hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        if (g_drag) {
            int dx = GET_X_LPARAM(l) - g_drag_x, dy = GET_Y_LPARAM(l) - g_drag_y;
            if (dx * dx + dy * dy > S(6) * S(6)) g_drag_moved = 1;
            if (g_drag_moved) { g_drag_x = GET_X_LPARAM(l); g_drag_y = GET_Y_LPARAM(l); InvalidateRect(h, NULL, FALSE); }
        }
        if (k != g_hovkey) {
            g_hovkey = k; InvalidateRect(h, NULL, FALSE);
            if (!g_kt) {
                if (k >= 0) describe_key(k, g_info, sizeof g_info); else snprintf(g_info, sizeof g_info, "%s", help_for(ID_MAP));
                PostMessageA(g_main, WM_APP_HOVER, 0, 0);
            }
            TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; TrackMouseEvent(&t);
        }
        return 0; }
    case WM_MOUSELEAVE: g_hovkey = -1; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: {
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l), k = map_hit(x, y);
        if (g_kt) SetFocus(h);
        if (m == WM_RBUTTONDOWN) {               /* right-click: the full menu in any mode */
            if (k < 0) { if (g_swap_from >= 0) { g_swap_from = -1; InvalidateRect(h, NULL, FALSE); } return 0; }
            if (g_mode == MODE_TUNE) { for (int i = 0; i < key_count(); i++) *key_sel(i) = 0; *key_sel(k) = 1; }
            describe_key(k, g_info, sizeof g_info);
            InvalidateRect(h, NULL, FALSE); PostMessageA(g_main, WM_APP_HOVER, 1, 0);
            POINT pt = { x, y }; ClientToScreen(h, &pt);
            key_menu(k, pt);
            return 0;
        }
        if (k < 0) return 0;
        if (g_mode == MODE_TEST) return 0;
        if (g_mode == MODE_REMAP) {
            int p = key_pos(k);
            if (!g_state.ok || !g_state.base_ok || p < 0) {
                snprintf(g_info, sizeof g_info, "REMAP: press ESTABLISH LINK first - remaps are written into the keyboard itself.");
                PostMessageA(g_main, WM_APP_HOVER, 1, 0); return 0;
            }
            if (g_swap_from < 0) { g_swap_from = p; g_drag = 1; g_drag_moved = 0; g_drag_x = x; g_drag_y = y; SetCapture(h); sfx(SND_PICK, 0); }
            else if (p == g_swap_from) { g_swap_from = -1; sfx(SND_DROP, 0); }   /* click it again: drop */
            else { int from = g_swap_from; g_swap_from = -1; start_keymap(KM_SWAP, from, p, NULL, 0); }
            describe_key(k, g_info, sizeof g_info); PostMessageA(g_main, WM_APP_HOVER, 1, 0);
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        *key_sel(k) = !*key_sel(k);
        sfx(SND_SELECT, *key_sel(k) ? 5 : -5);
        describe_key(k, g_info, sizeof g_info);
        InvalidateRect(h, NULL, FALSE); PostMessageA(g_main, WM_APP_HOVER, 1, 0);
        return 0; }
    case WM_LBUTTONUP:
        if (g_drag) {
            g_drag = 0; ReleaseCapture();
            if (g_drag_moved && g_swap_from >= 0) {      /* dropped onto another key: swap */
                int k = map_hit(GET_X_LPARAM(l), GET_Y_LPARAM(l)), p = k >= 0 ? key_pos(k) : -1;
                if (p >= 0 && p != g_swap_from) { int from = g_swap_from; g_swap_from = -1; start_keymap(KM_SWAP, from, p, NULL, 0); }
            }
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

/* ------------------------------------------------------------------ buttons (owner-drawn, keygen bevel) */
static int is_cycler(int id) { return id == ID_RATE || id == ID_LMODE; }

static void button_text(int id, char *b, size_t n) {
    switch (id) {
    case ID_CONNECT:  snprintf(b, n, g_state.ok ? "CUT THE LINE" : "ESTABLISH LINK"); break;
    case ID_INJECT:   snprintf(b, n, "INJECT"); break;
    case ID_READ:     snprintf(b, n, "READ BACK"); break;
    case ID_TRANSMIT: snprintf(b, n, "TRANSMIT"); break;
    case ID_SNIFF:    snprintf(b, n, "SNIFF 15s"); break;
    case ID_KILL:     snprintf(b, n, "KILL STREAM"); break;
    case ID_BACKUP:   snprintf(b, n, "BACKUP"); break;
    case ID_RESTORE:  snprintf(b, n, "RESTORE"); break;
    case ID_SEL_ALL:  snprintf(b, n, "ALL"); break;
    case ID_SEL_WASD: snprintf(b, n, "WASD"); break;
    case ID_SEL_NONE: snprintf(b, n, "NONE"); break;
    case ID_SEL_INV:  snprintf(b, n, "INVERT"); break;
    case ID_KEYTEST:    snprintf(b, n, "TEST"); break;
    case ID_MODE_TUNE:  snprintf(b, n, "TUNE"); break;
    case ID_MODE_REMAP: snprintf(b, n, "REMAP"); break;
    case ID_RM_TO:      snprintf(b, n, "REMAP TO..."); break;
    case ID_RM_DISABLE: snprintf(b, n, "DISABLE"); break;
    case ID_RM_RESET1:  snprintf(b, n, "RESET KEY"); break;
    case ID_RM_RESETALL:snprintf(b, n, "RESET ALL"); break;
    case ID_RM_UNDO:    snprintf(b, n, "UNDO"); break;
    case ID_RM_LAYOUT:  snprintf(b, n, "LAYOUT  >"); break;
    case ID_KT_RESET:   snprintf(b, n, "CLEAR"); break;
    case ID_RT:       snprintf(b, n, g_rt ? "[#] ARMED" : "[ ] OFF"); break;
    case ID_SPECTRUM: snprintf(b, n, g_rainbow ? "[#] RAINBOW" : "[ ] MONO"); break;
    case ID_DRY:      snprintf(b, n, g_dry ? "[#] DRY RUN" : "[ ] DRY RUN"); break;
    case ID_RATE:     snprintf(b, n, "< %d HZ >", RATES[g_ratesel]); break;
    case ID_LMODE:    snprintf(b, n, "< %s >", ry_light_name(LMODES[g_lmodesel])); break;
    case ID_COLOR:    snprintf(b, n, "#%02X%02X%02X", GetRValue(g_color), GetGValue(g_color), GetBValue(g_color)); break;
    case ID_HELP:     snprintf(b, n, "?"); break;
    case ID_MUSIC:    b[0] = 0; break;   /* drawn as a wide glyph below */
    case ID_MIN:      snprintf(b, n, "_"); break;
    case ID_CLOSE:    snprintf(b, n, "X"); break;
    case ID_ASK_OK:   snprintf(b, n, g_pick_open ? "USE IT" : g_dry ? "SIMULATE" : "WRITE"); break;
    case ID_MSG_YES:  snprintf(b, n, "%s", g_msg_yes); break;
    case ID_MSG_NO:   snprintf(b, n, "%s", g_msg_no); break;
    case ID_MSG_ALT:  snprintf(b, n, "%s", g_msg_alt); break;
    case ID_PROF1: case ID_PROF2: case ID_PROF3: case ID_PROF4: snprintf(b, n, "P%d", id - ID_PROF1 + 1); break;
    case ID_POP_CLOSE: snprintf(b, n, "CLOSE"); break;
    case ID_ASK_CANCEL: snprintf(b, n, "CANCEL"); break;
    default: b[0] = 0;
    }
}

static void draw_button(DRAWITEMSTRUCT *d) {
    HDC dc = d->hDC; RECT r = d->rcItem; int id = (int)d->CtlID;
    int dis = (d->itemState & ODS_DISABLED) != 0, down = (d->itemState & ODS_SELECTED) != 0, hot = d->hwndItem == g_hover && !dis;
    int on = (id == ID_RT && g_rt) || (id == ID_SPECTRUM && g_rainbow) || (id == ID_DRY && g_dry) || (id == ID_MUSIC && g_music) || (id == ID_KEYTEST && g_mode == MODE_TEST)
             || (id == ID_MODE_TUNE && g_mode == MODE_TUNE) || (id == ID_MODE_REMAP && g_mode == MODE_REMAP)
             || (id >= ID_PROF1 && id <= ID_PROF4 && g_state.ok && g_state.prof_ok && g_state.prof == id - ID_PROF1);
    if (id == ID_COLOR) {
        fill(dc, r, C_DEEP);
        RECT sw = r; sw.right = sw.left + (r.bottom - r.top); InflateRect(&sw, -S(3), -S(3));
        fill(dc, sw, g_rainbow ? C_DIM : g_color);
        frame(dc, r, hot ? cycle(0) : C_BORDER);
        char b[16]; button_text(id, b, sizeof b);
        RECT tr = r; tr.left = sw.right + S(6);
        SelectObject(dc, g_font); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, g_rainbow || dis ? C_DIM : C_TEXT);
        DrawTextA(dc, b, -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
        return;
    }
    COLORREF t1 = mix(C_VOID, C_ACCENT, 0.24), t2 = mix(C_VOID, C_ACCENT, 0.07);
    if (on) { t1 = mix(C_VOID, C_ACCENT, 0.52); t2 = mix(C_VOID, C_ACCENT, 0.18); }
    if (hot) { t1 = mix(C_VOID, C_ACCENT, 0.74); t2 = mix(C_VOID, C_ACCENT, 0.24); }
    if (down) { COLORREF x = t1; t1 = t2; t2 = x; }
    if (dis) { t1 = mix(C_VOID, C_ACCENT, 0.08); t2 = mix(C_VOID, C_ACCENT, 0.02); }
    if (id == ID_CLOSE && hot) { t1 = RGB(120, 30, 70); t2 = RGB(40, 8, 24); }
    vgrad(dc, r, t1, t2);
    COLORREF bev = mix(C_ACCENT, C_HOT, 0.45);
    COLORREF hi = dis ? C_GRID : down ? RGB(0, 0, 0) : bev, lo = down ? bev : RGB(0, 0, 0);
    hline(dc, r.left, r.right, r.top, hi); vline(dc, r.left, r.top, r.bottom, hi);
    hline(dc, r.left, r.right, r.bottom - 1, lo); vline(dc, r.right - 1, r.top, r.bottom, lo);
    if (hot || on) { RECT g = r; InflateRect(&g, -2, -2); frame(dc, g, hot ? cycle(id * 5) : C_BORDER); }
    char b[64]; button_text(id, b, sizeof b);
    SelectObject(dc, g_fontb); SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, dis ? C_DIM : (hot || on) ? C_HOT : C_ICE);
    RECT tr = r; if (down) OffsetRect(&tr, 1, 1);
    if (id == ID_MUSIC) DrawTextW(dc, g_music == 2 ? L"\x266B ON" : g_music == 1 ? L"FX" : L"OFF", -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
    else DrawTextA(dc, b, -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
    if (id >= ID_PROF1 && id <= ID_PROF4 && g_state.ok && g_state.prof_ok && !dis) {    /* amber = ABNT2 profile, cyan = remapped */
        const app_prof *pf = &g_state.profs[id - ID_PROF1];
        RECT t = { r.right - S(8), r.top + S(3), r.right - S(3), r.top + S(8) };
        if (pf->abnt2) fill(dc, t, RGB(255, 186, 40)); else if (pf->remaps) fill(dc, t, C_CYAN);
    }
}

/* hover tracking for every child control -> INFO line */
static LRESULT CALLBACK hover_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    WNDPROC old = (WNDPROC)GetPropA(h, "chum_old");
    if (m == WM_MOUSEMOVE && g_hover != h) {
        HWND prev = g_hover; g_hover = h;
        if (prev) InvalidateRect(prev, NULL, FALSE);
        InvalidateRect(h, NULL, FALSE);
        snprintf(g_info, sizeof g_info, "%s", help_for(GetDlgCtrlID(h)));
        PostMessageA(g_main, WM_APP_HOVER, 0, 0);
        TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; TrackMouseEvent(&t);
    } else if (m == WM_MOUSELEAVE && g_hover == h) { g_hover = NULL; InvalidateRect(h, NULL, FALSE); }
    else if (m == WM_RBUTTONUP && is_cycler(GetDlgCtrlID(h))) {
        SendMessageA(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), 0xBACC), (LPARAM)h); return 0;
    } else if (m == WM_LBUTTONDBLCLK && GetDlgCtrlID(h) != ID_LOG) m = WM_LBUTTONDOWN;
    return CallWindowProcA(old, h, m, w, l);
}
static void hook(HWND c) { SetPropA(c, "chum_old", (HANDLE)SetWindowLongPtrA(c, GWLP_WNDPROC, (LONG_PTR)hover_proc)); }

/* ------------------------------------------------------------------ segment bar (0-4) */
static LRESULT CALLBACK seg_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        int v = (int)GetWindowLongPtrA(h, GWLP_USERDATA), en = IsWindowEnabled(h);
        fill(dc, r, C_PANEL);
        int gap = S(3), segw = (r.right - gap * 4) / 5;
        for (int i = 0; i < 5; i++) {
            RECT s = { i * (segw + gap), 0, i * (segw + gap) + segw, r.bottom };
            if (!en) fill(dc, s, C_GRID);
            else if (i <= v) vgrad(dc, s, i == v ? C_ICE : C_CYAN, C_ACCENT);
            else fill(dc, s, C_DEEP);
            frame(dc, s, en ? C_BORDER : C_GRID);
        }
        EndPaint(h, &ps); return 0; }
    case WM_LBUTTONDOWN: case WM_MOUSEMOVE:
        if (m == WM_MOUSEMOVE) {
            snprintf(g_info, sizeof g_info, "%s", help_for(GetDlgCtrlID(h))); PostMessageA(g_main, WM_APP_HOVER, 0, 0);
            if (!(w & MK_LBUTTON)) break;
        }
        { RECT r; GetClientRect(h, &r); int v = GET_X_LPARAM(l) * 5 / (r.right ? r.right : 1);
          if (v < 0) { v = 0; } if (v > 4) { v = 4; }
          if (v != (int)GetWindowLongPtrA(h, GWLP_USERDATA)) sfx(SND_STEP, v * 2 + (GetDlgCtrlID(h) == ID_SPEED ? 5 : 0));
          SetWindowLongPtrA(h, GWLP_USERDATA, v); InvalidateRect(h, NULL, FALSE); }
        return 0;
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcA(h, m, w, l);
}

/* ------------------------------------------------------------------ control creation / state */
static HWND mkbtn(HWND p, int id, int x, int y, int w, int h) {
    HWND b = CreateWindowA("BUTTON", "", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, S(x), S(y), S(w), S(h), p, (HMENU)(INT_PTR)id, g_inst, NULL);
    hook(b); return b;
}
static RECT g_editr[4];
static HWND mkedit(HWND p, int id, int idx, int x, int y, int w, int h) {
    g_editr[idx] = R(x, y, w, h);
    HWND e = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_CENTER,
                           S(x), S(y) + S(3), S(w), S(h) - S(5), p, (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageA(e, WM_SETFONT, (WPARAM)g_fontb, TRUE);
    hook(e); return e;
}
static HWND mkseg(HWND p, int id, int x, int y, int w, int h, int v) {
    HWND s = CreateWindowA("ChumSeg", "", WS_CHILD | WS_VISIBLE, S(x), S(y), S(w), S(h), p, (HMENU)(INT_PTR)id, g_inst, NULL);
    SetWindowLongPtrA(s, GWLP_USERDATA, v); return s;
}

static const int ALL_IDS[] = { ID_CONNECT, ID_ACT, ID_REL, ID_RT, ID_RTP, ID_RTR, ID_RATE, ID_INJECT, ID_READ,
    ID_LMODE, ID_BRIGHT, ID_SPEED, ID_SPECTRUM, ID_COLOR, ID_TRANSMIT, ID_SNIFF, ID_KILL, ID_BACKUP, ID_RESTORE, ID_DRY,
    ID_SEL_ALL, ID_SEL_WASD, ID_SEL_NONE, ID_SEL_INV, ID_KEYTEST, ID_MODE_TUNE, ID_MODE_REMAP,
    ID_RM_TO, ID_RM_DISABLE, ID_RM_RESET1, ID_RM_RESETALL, ID_RM_UNDO, ID_RM_LAYOUT, ID_KT_RESET, ID_PROF1, ID_PROF2, ID_PROF3, ID_PROF4 };
static const int NEED_DEV[] = { ID_PROF1, ID_PROF2, ID_PROF3, ID_PROF4, ID_ACT, ID_REL, ID_RT, ID_RTP, ID_RTR, ID_RATE, ID_INJECT, ID_READ,
    ID_LMODE, ID_BRIGHT, ID_SPEED, ID_SPECTRUM, ID_COLOR, ID_TRANSMIT, ID_KILL, ID_BACKUP, ID_RESTORE,
    ID_RM_TO, ID_RM_DISABLE, ID_RM_RESET1, ID_RM_RESETALL, ID_RM_UNDO, ID_RM_LAYOUT };

static void enable_all(BOOL on) {
    for (size_t i = 0; i < sizeof ALL_IDS / sizeof ALL_IDS[0]; i++) EnableWindow(GetDlgItem(g_main, ALL_IDS[i]), on);
    if (on && !g_state.ok) for (size_t i = 0; i < sizeof NEED_DEV / sizeof NEED_DEV[0]; i++) EnableWindow(GetDlgItem(g_main, NEED_DEV[i]), FALSE);
    if (on && g_state.ok && g_state.fam == 'Y') {     /* read-only family */
        static const int W[] = { ID_ACT, ID_REL, ID_RT, ID_RTP, ID_RTR, ID_RATE, ID_INJECT, ID_LMODE, ID_BRIGHT, ID_SPEED, ID_SPECTRUM, ID_COLOR, ID_TRANSMIT, ID_KILL, ID_RESTORE };
        for (size_t i = 0; i < sizeof W / sizeof W[0]; i++) EnableWindow(GetDlgItem(g_main, W[i]), FALSE);
    }
    InvalidateRect(g_main, NULL, FALSE);
}

static void set_edit_mm(HWND e, double v) { char b[32]; snprintf(b, sizeof b, g_state.step > 100 ? "%.3f" : "%.2f", v); SetWindowTextA(e, b); }

/* fill the panels from the keyboard's current values (reference key: first selected, else 'A') */
static void apply_state_to_ui(void) {
    map_hotpos();
    gen_build();
    if (!g_state.ok) return;
    g_suppress = 1;
    if (g_state.have_mag) {
        int ref = -1;
        for (int k = 0; k < key_count() && ref < 0; k++) if (key_exists(k) && *key_sel(k) && key_pos(k) >= 0) ref = key_pos(k);
        for (int p = 0; p < RY_POS && ref < 0; p++) if (g_state.base_ok && pos_hid(g_state.base + p * 4) == 0x04) ref = p;
        if (ref < 0) ref = 9;
        double st = g_state.step ? g_state.step : 100;
        set_edit_mm(g_edit[0], g_state.mag.act[ref] / st); set_edit_mm(g_edit[1], g_state.mag.rel[ref] / st);
        set_edit_mm(g_edit[2], g_state.mag.rtp[ref] / st); set_edit_mm(g_edit[3], g_state.mag.rtr[ref] / st);
        g_rt = (g_state.mag.mode[ref] & 0x80) != 0;
    }
    for (int i = 0; i < 7; i++) if (RATES[i] == g_state.rate) g_ratesel = i;
    if (g_state.have_led) {
        for (int i = 0; i < NLMODES; i++) if (LMODES[i] == g_state.led.mode) g_lmodesel = i;
        SetWindowLongPtrA(GetDlgItem(g_main, ID_BRIGHT), GWLP_USERDATA, g_state.led.bright);
        SetWindowLongPtrA(GetDlgItem(g_main, ID_SPEED), GWLP_USERDATA, g_state.led.speed);
        g_rainbow = g_state.led.colorflag == A.ry.model->dazzle_flag;
        g_color = RGB(g_state.led.r, g_state.led.g, g_state.led.b);
    }
    g_suppress = 0; g_dirty = 0;
    InvalidateRect(g_map, NULL, FALSE);
}

static double edit_val(HWND e) { char b[32]; GetWindowTextA(e, b, sizeof b); for (char *p = b; *p; p++) if (*p == ',') *p = '.'; return atof(b); }

static int chum_msgbox(const char *title, const char *text, const char *yes, const char *no);
static int confirm(const char *what) {
    if (g_dry) return 1;
    char m[700];
    snprintf(m, sizeof m, "%s\n\nThis WRITES to the keyboard. CHUM saves a full backup in its 'backups' folder before the first write.", what);
    return chum_msgbox("CONFIRM WRITE", m, "WRITE IT", "CANCEL");
}

static void toggle_music(void) { g_music = (g_music + 2) % 3; chum_music_enable(g_music == 2, g_music >= 1); if (g_music) sfx(g_music == 2 ? SND_ON : SND_OFF, 0); }
/* the score is synthesised once on a background thread at startup (~0.6 s), then mixed live */
static DWORD WINAPI music_thread(LPVOID p) {
    (void)p;
    chum_music_enable(g_music == 2, g_music >= 1);
    if (chum_music_start()) InterlockedExchange(&g_wav_ready, 1);
    PostMessageA(g_main, WM_APP_MUSIC, 0, 0);
    return 0;
}

static void show_nfo(void);
/* ------------------------------------------------------------------ themed popups: shared frame */
static void popup_frame(HDC dc, RECT r, const char *title) {
    fill(dc, r, C_PANEL); frame(dc, r, C_ACCENT); RECT i = r; InflateRect(&i, -S(3), -S(3)); frame(dc, i, C_BORDER2);
    RECT tb = { 0, 0, r.right, S(26) }; vgrad(dc, tb, mix(C_VOID, C_ACCENT, 0.35), C_PANEL);
    textA(dc, 14, 6, title, C_ICE, g_fontb);
}
static int modal_loop(HWND d, volatile int *done) {
    EnableWindow(g_main, FALSE);
    MSG msg; int quit = 0;
    while (!*done) {
        int r = GetMessageA(&msg, NULL, 0, 0);
        if (r <= 0) { quit = 1; break; }
        TranslateMessage(&msg); DispatchMessageA(&msg);
    }
    EnableWindow(g_main, TRUE); SetForegroundWindow(g_main);
    DestroyWindow(d);
    if (quit) PostQuitMessage(0);
    return !quit;
}
/* message box */
static char g_msg_title[96], g_msg_text[900];
static volatile int g_msg_done, g_msg_ok;
static LRESULT CALLBACK msg_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        popup_frame(dc, r, g_msg_title);
        RECT tr = { S(18), S(38), r.right - S(18), r.bottom - S(48) };
        SelectObject(dc, g_font); SetTextColor(dc, C_TEXT); SetBkMode(dc, TRANSPARENT);
        DrawTextA(dc, g_msg_text, -1, &tr, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
        EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: { LRESULT r = DefWindowProcA(h, m, w, l); return r == HTCLIENT ? HTCAPTION : r; }
    case WM_DRAWITEM: draw_button((DRAWITEMSTRUCT *)l); return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == ID_MSG_YES) { g_msg_ok = 1; g_msg_done = 1; }
        else if (LOWORD(w) == ID_MSG_ALT) { g_msg_ok = 2; g_msg_done = 1; }
        else if (LOWORD(w) == ID_MSG_NO) g_msg_done = 1;
        return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) g_msg_done = 1; else if (w == VK_RETURN) { g_msg_ok = 1; g_msg_done = 1; } return 0;
    case WM_CLOSE: g_msg_done = 1; return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
/* returns 1 for yes, 2 for alt (middle button), 0 for no / Esc. no = NULL shows a single OK button. */
static int msgbox_n(const char *title, const char *text, const char *yes, const char *alt, const char *no) {
    snprintf(g_msg_title, sizeof g_msg_title, "%s", title); snprintf(g_msg_text, sizeof g_msg_text, "%s", text);
    snprintf(g_msg_yes, sizeof g_msg_yes, "%s", yes); snprintf(g_msg_no, sizeof g_msg_no, "%s", no ? no : ""); snprintf(g_msg_alt, sizeof g_msg_alt, "%s", alt ? alt : "");
    RECT mr; GetWindowRect(g_main, &mr);
    int w = S(alt ? 560 : 500);
    RECT tr = { 0, 0, w - S(36), 0 };
    HDC sdc = GetDC(g_main); HGDIOBJ of = SelectObject(sdc, g_font);
    DrawTextA(sdc, text, -1, &tr, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_LEFT);
    SelectObject(sdc, of); ReleaseDC(g_main, sdc);
    int hh = tr.bottom + S(38 + 64), x = (mr.left + mr.right - w) / 2, y = mr.top + S(170);
    HWND d = CreateWindowExA(0, "ChumMsg", title, WS_POPUP | WS_VISIBLE, x, y, w, hh, g_main, NULL, g_inst, NULL);
    if (!d) return 0;
    int bw = S(alt ? 124 : 110), by = hh - S(40), bx = w - S(18) - bw;
    if (no) { CreateWindowA("BUTTON", "", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, bx, by, bw, S(26), d, (HMENU)(INT_PTR)ID_MSG_NO, g_inst, NULL); bx -= bw + S(8); }
    if (alt) { CreateWindowA("BUTTON", "", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, bx, by, bw, S(26), d, (HMENU)(INT_PTR)ID_MSG_ALT, g_inst, NULL); bx -= bw + S(8); }
    CreateWindowA("BUTTON", "", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, bx, by, bw, S(26), d, (HMENU)(INT_PTR)ID_MSG_YES, g_inst, NULL);
    sfx(SND_ALERT, 0);
    SetFocus(d);
    g_msg_done = 0; g_msg_ok = 0;
    modal_loop(d, &g_msg_done);
    sfx(g_msg_ok ? SND_ON : SND_OFF, 0);
    return g_msg_ok;
}
static int chum_msgbox(const char *title, const char *text, const char *yes, const char *no) { return msgbox_n(title, text, yes, NULL, no) == 1; }
/* colour picker */
static COLORREF g_pick; static volatile int g_pick_done, g_pick_ok; static HWND g_pick_edit;
static COLORREF swatch(int i) {          /* 4 rows x 8: three brightness rows of hues + a grey ramp */
    if (i >= 24) { int v = (i - 24) * 255 / 7; return RGB(v, v, v); }
    static const int HUE[8][3] = { {255,40,40},{255,150,20},{255,230,40},{60,230,80},{30,230,220},{46,155,255},{120,70,255},{240,60,200} };
    const int *c = HUE[i % 8]; double k = i < 8 ? 1.0 : i < 16 ? 0.62 : 0.32;
    if (i >= 8 && i < 16) return RGB((int)(c[0] * k), (int)(c[1] * k), (int)(c[2] * k));
    if (i < 8) return RGB(c[0], c[1], c[2]);
    return RGB((int)(c[0] + (255 - c[0]) * 0.55), (int)(c[1] + (255 - c[1]) * 0.55), (int)(c[2] + (255 - c[2]) * 0.55));
}
static RECT swatch_rect(int i) { RECT r = { S(18 + (i % 8) * 44), S(40 + (i / 8) * 34), S(18 + (i % 8) * 44 + 38), S(40 + (i / 8) * 34 + 28) }; return r; }
static void pick_sync_edit(void) { char b[16]; snprintf(b, sizeof b, "#%02X%02X%02X", GetRValue(g_pick), GetGValue(g_pick), GetBValue(g_pick)); SetWindowTextA(g_pick_edit, b); }
static LRESULT CALLBACK pick_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        popup_frame(dc, r, "COLOUR  ::  pick one, or type #RRGGBB");
        for (int i = 0; i < 32; i++) {
            RECT sr = swatch_rect(i); fill(dc, sr, swatch(i));
            frame(dc, sr, swatch(i) == g_pick ? C_HOT : C_BORDER2);
            if (swatch(i) == g_pick) { RECT g = sr; InflateRect(&g, 2, 2); frame(dc, g, C_CYAN); }
        }
        RECT pv = { S(18), S(180), S(120), S(208) }; fill(dc, pv, g_pick); frame(dc, pv, C_ICE);
        EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: { LRESULT r = DefWindowProcA(h, m, w, l); if (r != HTCLIENT) return r;
        POINT pt = { GET_X_LPARAM(l), GET_Y_LPARAM(l) }; ScreenToClient(h, &pt); return pt.y < S(26) ? HTCAPTION : HTCLIENT; }
    case WM_LBUTTONDOWN: {
        POINT pt = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        for (int i = 0; i < 32; i++) { RECT sr = swatch_rect(i); if (PtInRect(&sr, pt)) { g_pick = swatch(i); pick_sync_edit(); sfx(SND_STEP, (i % 8) * 2 - (i / 8) * 3); InvalidateRect(h, NULL, FALSE); } }
        return 0; }
    case WM_CTLCOLOREDIT: { HDC dc = (HDC)w; SetTextColor(dc, C_CYAN); SetBkColor(dc, C_DEEP); SetDCBrushColor(dc, C_DEEP); return (LRESULT)GetStockObject(DC_BRUSH); }
    case WM_DRAWITEM: draw_button((DRAWITEMSTRUCT *)l); return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == ID_ASK_EDIT && HIWORD(w) == EN_CHANGE) {
            char b[16]; GetWindowTextA(g_pick_edit, b, sizeof b); const char *q = b[0] == '#' ? b + 1 : b;
            if (strlen(q) == 6) { unsigned v = (unsigned)strtoul(q, NULL, 16); g_pick = RGB((v >> 16) & 255, (v >> 8) & 255, v & 255); InvalidateRect(h, NULL, FALSE); }
        } else if (LOWORD(w) == ID_ASK_OK) { g_pick_ok = 1; g_pick_done = 1; }
        else if (LOWORD(w) == ID_ASK_CANCEL) g_pick_done = 1;
        return 0;
    case WM_CLOSE: g_pick_done = 1; return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
static int chum_pick_colour(COLORREF *c) {
    g_pick = *c;
    RECT mr; GetWindowRect(g_main, &mr);
    int w = S(388), hh = S(256), x = (mr.left + mr.right - w) / 2, y = mr.top + S(220);
    HWND d = CreateWindowExA(0, "ChumPick", "CHUM colour", WS_POPUP | WS_VISIBLE, x, y, w, hh, g_main, NULL, g_inst, NULL);
    if (!d) return 0;
    g_pick_edit = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, S(130), S(182), S(100), S(24), d, (HMENU)(INT_PTR)ID_ASK_EDIT, g_inst, NULL);
    SendMessageA(g_pick_edit, WM_SETFONT, (WPARAM)g_fontb, TRUE); pick_sync_edit();
    CreateWindowA("BUTTON", "", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, w - S(18) - S(196) - S(8), hh - S(40), S(98), S(26), d, (HMENU)(INT_PTR)ID_ASK_OK, g_inst, NULL);
    CreateWindowA("BUTTON", "", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, w - S(18) - S(98), hh - S(40), S(98), S(26), d, (HMENU)(INT_PTR)ID_ASK_CANCEL, g_inst, NULL);
    sfx(SND_MENU, 0);
    g_pick_done = 0; g_pick_ok = 0; g_pick_open = 1;
    modal_loop(d, &g_pick_done);
    g_pick_open = 0;
    sfx(g_pick_ok ? SND_ON : SND_OFF, 0);
    if (g_pick_ok) *c = g_pick;
    return g_pick_ok;
}
/* popup menus drawn in the theme (owner-draw items) */
static char g_mtext[96][100]; static int g_mtn = 0; static HBRUSH g_brMenu;
static void madd(HMENU m, UINT flags, UINT_PTR id, const char *text) {
    if (flags & MF_SEPARATOR) { AppendMenuA(m, MF_OWNERDRAW | MF_DISABLED, 0, (LPCSTR)(uintptr_t)0); return; }
    if (g_mtn >= 96) g_mtn = 0;
    snprintf(g_mtext[g_mtn], sizeof g_mtext[0], "%s", text ? text : "");
    AppendMenuA(m, (flags & (MF_GRAYED | MF_POPUP)) | MF_OWNERDRAW, id, (LPCSTR)(uintptr_t)(g_mtn + 1));
    g_mtn++;
}
static HMENU mnew(void) {
    HMENU m = CreatePopupMenu();
    if (g_brMenu) DeleteObject(g_brMenu);
    g_brMenu = CreateSolidBrush(C_PANEL);
    MENUINFO mi; memset(&mi, 0, sizeof mi); mi.cbSize = sizeof mi; mi.fMask = MIM_BACKGROUND | MIM_APPLYTOSUBMENUS; mi.hbrBack = g_brMenu;
    SetMenuInfo(m, &mi);
    return m;
}
static void menu_measure(MEASUREITEMSTRUCT *mi) {
    int idx = (int)mi->itemData;
    if (!idx) { mi->itemWidth = S(10); mi->itemHeight = S(7); return; }
    HDC dc = GetDC(g_main); HGDIOBJ o = SelectObject(dc, g_font); SIZE z;
    GetTextExtentPoint32A(dc, g_mtext[idx - 1], (int)strlen(g_mtext[idx - 1]), &z);
    SelectObject(dc, o); ReleaseDC(g_main, dc);
    mi->itemWidth = (UINT)(z.cx + S(36)); mi->itemHeight = (UINT)S(22);
}
static void menu_draw(DRAWITEMSTRUCT *d) {
    int idx = (int)d->itemData; RECT r = d->rcItem; HDC dc = d->hDC;
    if (!idx) { fill(dc, r, C_PANEL); hline(dc, r.left + S(8), r.right - S(8), (r.top + r.bottom) / 2, C_BORDER2); return; }
    int sel = (d->itemState & ODS_SELECTED) && !(d->itemState & ODS_GRAYED), gray = d->itemState & ODS_GRAYED;
    fill(dc, r, sel ? mix(C_PANEL, C_ACCENT, 0.35) : C_PANEL);
    if (sel) { RECT bar = { r.left, r.top + S(3), r.left + S(3), r.bottom - S(3) }; fill(dc, bar, C_CYAN); }
    RECT tr = { r.left + S(14), r.top, r.right - S(20), r.bottom };
    SelectObject(dc, g_font); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, gray ? C_DIM : sel ? C_HOT : C_TEXT);
    DrawTextA(dc, g_mtext[idx - 1], -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (d->itemID > 0 && IsMenu((HMENU)(uintptr_t)d->itemID)) {          /* a submenu: draw our own arrow */
        RECT ar = { r.right - S(18), r.top, r.right - S(4), r.bottom }; DrawTextA(dc, ">", -1, &ar, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom);      /* keep Windows from painting its own arrow on top */
}



/* ------------------------------------------------------------------ remap: target prompt (small modal window) */
static char g_ask_title[96], g_ask_err[96], g_ask_buf[64];
static volatile int g_ask_done, g_ask_ok;
static HWND g_ask_edit; static WNDPROC g_ask_editproc;
static LRESULT CALLBACK ask_edit_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_KEYDOWN && (w == VK_RETURN || w == VK_ESCAPE)) {
        if (w == VK_RETURN) { GetWindowTextA(h, g_ask_buf, sizeof g_ask_buf); g_ask_ok = 1; }
        g_ask_done = 1; return 0;
    }
    if (m == WM_CHAR && (w == '\r' || w == 27)) return 0;   /* no beep */
    return CallWindowProcA(g_ask_editproc, h, m, w, l);
}
static LRESULT CALLBACK ask_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        fill(dc, r, C_PANEL); frame(dc, r, C_ACCENT); RECT i = r; InflateRect(&i, -S(3), -S(3)); frame(dc, i, C_BORDER2);
        RECT tb = { 0, 0, r.right, S(26) }; vgrad(dc, tb, mix(C_VOID, C_ACCENT, 0.35), C_PANEL);
        textA(dc, 14, 6, g_ask_title, C_ICE, g_fontb);
        textA(dc, 16, 34, "type what this key should send, then ENTER:", C_TEXT, g_font);
        textA(dc, 16, 88, "P   LCtrl+C   Esc   Intl1 (ABNT2 / ?)   NonUSBackslash (ABNT2 \\ |)", C_DIM, g_fontsm);
        textA(dc, 16, 102, "Fn   disable   0x87 (raw HID usage)   RAlt+Q (AltGr+Q)", C_DIM, g_fontsm);
        if (g_ask_err[0]) textA(dc, 16, 122, g_ask_err, RGB(255, 96, 96), g_fontsm);
        else if (g_dry) textA(dc, 16, 122, "DRY RUN is on - this will only be simulated", C_CYAN, g_fontsm);
        EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: { LRESULT r = DefWindowProcA(h, m, w, l); return r == HTCLIENT ? HTCAPTION : r; }
    case WM_CTLCOLOREDIT: { HDC dc = (HDC)w; SetTextColor(dc, C_CYAN); SetBkColor(dc, C_DEEP); SetDCBrushColor(dc, C_DEEP); return (LRESULT)GetStockObject(DC_BRUSH); }
    case WM_DRAWITEM: draw_button((DRAWITEMSTRUCT *)l); return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == ID_ASK_OK) { GetWindowTextA(g_ask_edit, g_ask_buf, sizeof g_ask_buf); g_ask_ok = 1; g_ask_done = 1; }
        else if (LOWORD(w) == ID_ASK_CANCEL) g_ask_done = 1;
        return 0;
    case WM_CLOSE: g_ask_done = 1; return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
/* returns 1 with the text in buf (pre-filled with buf's current contents) */
static int ask_target(char *buf, size_t n) {
    RECT mr; GetWindowRect(g_main, &mr);
    int w = S(480), hh = S(176), x = (mr.left + mr.right - w) / 2, y = mr.top + S(170);
    HWND d = CreateWindowExA(0, "ChumAsk", "CHUM remap", WS_POPUP | WS_VISIBLE, x, y, w, hh, g_main, NULL, g_inst, NULL);
    if (!d) return 0;
    g_ask_edit = CreateWindowExA(0, "EDIT", buf, WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, S(16), S(54), S(448), S(24), d, (HMENU)(INT_PTR)ID_ASK_EDIT, g_inst, NULL);
    SendMessageA(g_ask_edit, WM_SETFONT, (WPARAM)g_fontb, TRUE);
    SendMessageA(g_ask_edit, EM_SETSEL, 0, -1);
    g_ask_editproc = (WNDPROC)SetWindowLongPtrA(g_ask_edit, GWLP_WNDPROC, (LONG_PTR)ask_edit_proc);
    CreateWindowA("BUTTON", "", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, S(254), S(140), S(100), S(26), d, (HMENU)(INT_PTR)ID_ASK_OK, g_inst, NULL);
    CreateWindowA("BUTTON", "", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, S(364), S(140), S(100), S(26), d, (HMENU)(INT_PTR)ID_ASK_CANCEL, g_inst, NULL);
    EnableWindow(g_main, FALSE);
    SetFocus(g_ask_edit);
    sfx(SND_MENU, 0);
    g_ask_done = 0; g_ask_ok = 0;
    MSG msg; int quit = 0;
    while (!g_ask_done) {
        int r = GetMessageA(&msg, NULL, 0, 0);
        if (r <= 0) { quit = 1; break; }
        TranslateMessage(&msg); DispatchMessageA(&msg);
    }
    EnableWindow(g_main, TRUE); SetForegroundWindow(g_main);
    DestroyWindow(d);
    if (quit) { PostQuitMessage(0); return 0; }
    sfx(g_ask_ok ? SND_ON : SND_OFF, 0);
    if (g_ask_ok) snprintf(buf, n, "%s", g_ask_buf);
    return g_ask_ok;
}

/* ------------------------------------------------------------------ remap: jobs, undo, right-click menu */
static void start_keymap(int kop, int p1, int p2, const uint8_t *cfg, int force) {
    if (g_busy || !g_state.ok) return;
    job *j = (job *)calloc(1, sizeof *j); if (!j) return;
    j->k = J_KEYMAP; j->kop = kop; j->p1 = p1; j->p2 = p2; j->force = force;
    if (cfg) memcpy(j->cfg, cfg, 4);
    if (kop == KM_UNDO) {
        memcpy(j->slot, g_undo, sizeof(kslot) * (size_t)g_nundo); j->nslot = g_nundo; g_nundo = 0;
    } else if (kop != KM_LIST && !g_dry && g_state.base_ok) {
        /* remember the slots we are about to overwrite: one level of undo */
        int n = 0; char a[24], b[24];
        if (kop == KM_RESETALL) { for (int p = 0; p < RY_POS; p++) if (is_remapped(p)) { g_undo[n].pos = p; memcpy(g_undo[n].cfg, g_state.base + p * 4, 4); n++; } }
        else {
            g_undo[n].pos = p1; memcpy(g_undo[n].cfg, g_state.base + p1 * 4, 4); n++;
            if (kop == KM_SWAP) { g_undo[n].pos = p2; memcpy(g_undo[n].cfg, g_state.base + p2 * 4, 4); n++; }
        }
        g_nundo = n;
        if (kop == KM_SWAP) snprintf(g_undo_what, sizeof g_undo_what, "swap %s <-> %s", phys_name(p1, a, sizeof a), phys_name(p2, b, sizeof b));
        else if (kop == KM_RESETALL) snprintf(g_undo_what, sizeof g_undo_what, "reset of %d keys", n);
        else snprintf(g_undo_what, sizeof g_undo_what, "change to %s", phys_name(p1, a, sizeof a));
    }
    start_job(j);
}
static void do_remap(int p, const uint8_t cfg[4]) {
    const uint8_t *cur = g_state.base + p * 4;
    int force = 0;
    if (cur[0] == 10 && cur[1] == 1 && !(cfg[0] == 10 && cfg[1] == 1) && count_fn_live() <= 1) {
        if (!chum_msgbox("LAST Fn KEY", "This is the only Fn key on this profile.\n\nRemapping it removes every Fn shortcut (media keys, profile and "
                         "lighting combos) until you undo it, reset it, or restore a backup.", "REMAP ANYWAY", "KEEP Fn")) return;
        force = 1;
    }
    start_keymap(KM_REMAP, p, 0, cfg, force);
}
static void start_profile(int kop, int p1, int p2, int pos, const uint8_t *cfg) {
    if (g_busy || !g_state.ok) return;
    job *j = (job *)calloc(1, sizeof *j); if (!j) return;
    j->k = J_PROFILE; j->kop = kop; j->p1 = p1; j->p2 = p2;
    if (cfg) { j->slot[0].pos = pos; memcpy(j->slot[0].cfg, cfg, 4); j->nslot = 1; }
    start_job(j);
}
static int prof_free(void) {               /* best target for a copy: a stock profile, else none */
    for (int i = 0; i < RY_LAYERS; i++) if (i != g_state.prof && !g_state.profs[i].remaps && !g_state.profs[i].abnt2) return i;
    return -1;
}
static int prof_first(int abnt) {
    for (int i = 0; i < RY_LAYERS; i++) if ((g_state.profs[i].abnt2 > 0) == abnt) return i;
    return -1;
}
static const char *prof_desc(int i, char *b, size_t n) {
    const app_prof *p = &g_state.profs[i];
    if (!p->remaps && !p->abnt2) snprintf(b, n, "stock");
    else snprintf(b, n, "%d remap%s%s - replaced", p->remaps, p->remaps == 1 ? "" : "s", p->abnt2 ? " +ABNT2" : "");
    return b;
}
static HMENU prof_menu(int base) {
    HMENU m = mnew(); char t[96], d[48];
    for (int i = 0; i < RY_LAYERS; i++) if (i != g_state.prof) {
        snprintf(t, sizeof t, "onto P%d   ::  %s", i + 1, prof_desc(i, d, sizeof d));
        madd(m, MF_STRING, base + i, t);
    }
    return m;
}
static void abnt2_profile(int to, int pos, const uint8_t cfg[4]) {
    char t[900], nm[24], d[48]; int from = g_state.prof;
    snprintf(t, sizeof t, "Profile %d gets a copy of profile %d's keys, plus the ABNT2 fix: %s sends %s (the '/ ?' key of Portuguese (Brazil ABNT2)).\n\n"
             "Profile %d stays as it is - keep it for US / ANSI Windows layouts, where that key would type nothing.\n\n"
             "Profile %d now: %s.\n\nSwitch with P1-P4 in the header, or tick LAYOUT > 'Follow the Windows layout' and CHUM switches profiles for you while it is open.",
             to + 1, from + 1, phys_name(pos, nm, sizeof nm), cfg[1] == 0x40 ? "AltGr+Q" : "Intl1", from + 1, to + 1, prof_desc(to, d, sizeof d));
    if (!chum_msgbox("ABNT2 ON ITS OWN PROFILE", t, "MAKE IT", "CANCEL")) return;
    start_profile(PR_ABNT2, from, to, pos, cfg);
}
/* the ABNT2 keys type nothing in US/ANSI layouts: say so before writing, and offer a profile of its own */
static int blank_warning(int pos, const uint8_t cfg[4]) {
    if (pos < 0 || !g_state.prof_ok || g_state.profs[g_state.prof].abnt2) return 1;     /* already an ABNT2 profile: no nagging */
    char t[900], nm[24]; int to = prof_free();
    const char *what = cfg[1] == 0x40 ? "AltGr+Q" : "Intl1";
    int n = snprintf(t, sizeof t, "%s will send %s. Only the Portuguese (Brazil ABNT2) layout gives that a character.\n\n"
             "With Windows on US / English (ANSI), this key types NOTHING - it goes blank (the map shows its tag red and struck out). "
             "ABNT2 also moves ';' ':' onto the key that ANSI uses for '/'.\n\n", phys_name(pos, nm, sizeof nm), what);
    if (to >= 0) snprintf(t + n, sizeof t - n, "To keep both layouts working, put this on its own profile: OWN PROFILE copies profile %d to profile %d (stock now) "
                          "with the fix, and profile %d stays ANSI. Switch with P1-P4, or let CHUM follow the Windows layout.\n\n"
                          "Or use the any-layout '/' (numpad slash): '/' in every layout, no '?'.", g_state.prof + 1, to + 1, g_state.prof + 1);
    else snprintf(t + n, sizeof t - n, "Every other profile is in use. LAYOUT > 'ABNT2 on its own profile' can still copy onto one of them.\n\n"
                  "Or use the any-layout '/' (numpad slash): '/' in every layout, no '?'.");
    int r = msgbox_n("HEADS-UP: BLANK IN US / ANSI LAYOUTS", t, "APPLY HERE", to >= 0 ? "OWN PROFILE" : NULL, "CANCEL");
    if (r == 2) { start_profile(PR_ABNT2, g_state.prof, to, pos, cfg); return 0; }
    return r == 1;
}
static void prof_cmd(int cmd) {
    if (!g_state.ok || !g_state.prof_ok || g_busy) return;
    if (cmd == KM_FOLLOW) {
        g_follow = !g_follow; sfx(g_follow ? SND_ON : SND_OFF, 0);
        if (g_follow) {
            g_follow_ansi = g_state.profs[g_state.prof].abnt2 ? prof_first(0) : g_state.prof; g_follow_last = -1; g_follow_stable = 0;
            int ab = prof_first(1); char b[200];
            if (ab < 0) append_log("AUTO: no profile has ABNT2 keys yet - make one with LAYOUT > 'ABNT2 on its own profile'. Until then nothing switches.");
            else { snprintf(b, sizeof b, "AUTO on: Portuguese (Brazil) layout -> profile %d, any other layout -> profile %d. Only while CHUM is open; nothing is installed.", ab + 1, g_follow_ansi + 1); append_log(b); }
        } else append_log("AUTO off: profiles stay where they are.");
        RECT hr = { 0, 0, S(WIN_W), S(HDR_H) }; InvalidateRect(g_main, &hr, FALSE);
        return;
    }
    if (cmd >= KM_PABNT0 && cmd <= KM_PABNT3) {
        int slash = find_phys(0x38); uint8_t c[4] = { 0, 0, 0x87, 0 };
        if (slash < 0) return;
        abnt2_profile(cmd - KM_PABNT0, slash, c);
    } else if (cmd >= KM_PCOPY0 && cmd <= KM_PCOPY3) {
        int to = cmd - KM_PCOPY0; char t[300], d[48];
        snprintf(t, sizeof t, "Copy profile %d's key map onto profile %d?\n\nProfile %d now: %s.", g_state.prof + 1, to + 1, to + 1, prof_desc(to, d, sizeof d));
        if (chum_msgbox("COPY PROFILE", t, "COPY", "CANCEL")) start_profile(PR_COPY, g_state.prof, to, -1, NULL);
    }
}
static void do_key_cmd(int cmd, int p);
static void key_menu(int k, POINT spt) {
    int p = key_pos(k);
    if (!g_state.ok || !g_state.base_ok || p < 0) {
        snprintf(g_info, sizeof g_info, "REMAP: establish the link first - remapping reads and writes the keyboard's own key matrix.");
        PostMessageA(g_main, WM_APP_HOVER, 1, 0); return;
    }
    if (g_busy) return;
    char nm[24], cur[48], head[128], undo[128];
    phys_name(p, nm, sizeof nm); app_action_name(g_state.base + p * 4, cur, sizeof cur);
    snprintf(head, sizeof head, "%s  (pos %d)  types %s%s", nm, p, cur, g_dry ? "   [DRY RUN]" : "");
    const uint8_t *def = def_matrix();
    int rem = is_remapped(p), nrem = count_remaps(), slash = find_phys(0x38);
    HMENU mn = mnew(), ab = mnew();
    madd(mn, MF_STRING | MF_GRAYED, 0, head);
    madd(mn, MF_SEPARATOR, 0, NULL);
    madd(mn, MF_STRING, KM_REMAP, "Remap to...");
    madd(mn, MF_STRING, KM_SWAP, "Swap with...  (then click the other key)");
    madd(mn, MF_STRING, KM_DISABLE, "Disable this key");
    madd(ab, MF_STRING, KM_ABNT_SLASH, "This key types  / ?    (Intl1, 0x87)");
    madd(ab, MF_STRING, KM_ABNT_ALTGR, "This key types  /      (AltGr+Q, always works)");
    madd(ab, MF_STRING, KM_ABNT_BSL, "This key types  \\ |    (NonUSBackslash, 0x64)");
    madd(ab, MF_STRING, KM_ABNT_SEMI, "This key types  ; :    (the ANSI slash code)");
    madd(ab, MF_STRING, KM_ANY_SLASH, "This key types  /  in ANY layout (numpad slash, no ?)");
    madd(ab, MF_SEPARATOR, 0, NULL);
    madd(ab, MF_STRING | (slash < 0 ? MF_GRAYED : 0), KM_QUICK_ABNT2, "Quick fix: printed '/' key types  / ?  (ABNT2)");
    madd(ab, MF_STRING | (slash < 0 ? MF_GRAYED : 0), KM_QUICK_ANY, "Quick fix: printed '/' key types  /  in every layout");
    if (g_state.prof_ok) { madd(ab, MF_SEPARATOR, 0, NULL); madd(ab, MF_POPUP | (slash < 0 ? MF_GRAYED : 0), (UINT_PTR)prof_menu(KM_PABNT0), "ABNT2 on its own PROFILE (this one stays ANSI)"); }
    madd(mn, MF_POPUP, (UINT_PTR)ab, "ABNT2  (Windows layout: Portuguese - Brazil)");
    madd(mn, MF_SEPARATOR, 0, NULL);
    madd(mn, MF_STRING | (rem ? 0 : MF_GRAYED), KM_RESET1, "Reset this key to default");
    char ra[64]; snprintf(ra, sizeof ra, "Reset ALL remapped keys (%d)", nrem);
    madd(mn, MF_STRING | (def && nrem ? 0 : MF_GRAYED), KM_RESETALL, ra);
    madd(mn, MF_STRING, KM_LIST, "List remaps in the terminal");
    if (g_nundo) snprintf(undo, sizeof undo, "Undo last %s", g_undo_what); else snprintf(undo, sizeof undo, "Undo  (nothing to undo)");
    madd(mn, MF_STRING | (g_nundo ? 0 : MF_GRAYED), KM_UNDO, undo);
    SetForegroundWindow(g_main); sfx(SND_MENU, 0);
    int cmd = (int)TrackPopupMenu(mn, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, spt.x, spt.y, 0, g_main, NULL);
    DestroyMenu(mn);
    do_key_cmd(cmd, p);
}
static void do_key_cmd(int cmd, int p) {
    if (!cmd) return;
    if (cmd >= KM_FOLLOW && cmd <= KM_PCOPY3) { prof_cmd(cmd); return; }
    if (p < 0 && cmd != KM_RESETALL && cmd != KM_LIST && cmd != KM_UNDO && cmd != KM_QUICK_ABNT2 && cmd != KM_QUICK_ANY) {
        snprintf(g_info, sizeof g_info, "Pick a key first: click it on the map (REMAP mode), then press the button.");
        PostMessageA(g_main, WM_APP_HOVER, 1, 0); return;
    }
    char nm[24] = "", cur[48] = "";
    if (p >= 0) { phys_name(p, nm, sizeof nm); app_action_name(g_state.base + p * 4, cur, sizeof cur); }
    int slash = find_phys(0x38);
    uint8_t cfg[4] = { 0 };
    switch (cmd) {
    case KM_REMAP: {
        char buf[64]; snprintf(buf, sizeof buf, "%s", cur);
        snprintf(g_ask_title, sizeof g_ask_title, "REMAP  %s  (pos %d)  -  now types %s", nm, p, cur); g_ask_err[0] = 0;
        for (;;) {
            if (!ask_target(buf, sizeof buf)) return;
            if (app_parse_target(&A, buf, cfg)) break;
            snprintf(g_ask_err, sizeof g_ask_err, "'%.40s' is not a key name I know - try again", buf);
        }
        do_remap(p, cfg); break; }
    case KM_SWAP:
        set_mode(MODE_REMAP); g_swap_from = p;
        snprintf(g_info, sizeof g_info, "PICKED %s  ::  now click the key it should trade places with (click %s again to drop it)", nm, nm);
        PostMessageA(g_main, WM_APP_HOVER, 1, 0); InvalidateRect(g_map, NULL, FALSE); break;
    case KM_DISABLE:     do_remap(p, cfg); break;
    case KM_ABNT_SLASH:  cfg[2] = 0x87; if (blank_warning(p, cfg)) do_remap(p, cfg); break;
    case KM_ABNT_ALTGR:  cfg[1] = 0x40; cfg[2] = 0x14; if (blank_warning(p, cfg)) do_remap(p, cfg); break;
    case KM_ABNT_BSL:    cfg[2] = 0x64; do_remap(p, cfg); break;
    case KM_ABNT_SEMI:   cfg[2] = 0x38; do_remap(p, cfg); break;
    case KM_QUICK_ABNT2:
        cfg[2] = 0x87; if (!blank_warning(slash, cfg)) break;
        append_log("ABNT2 quick fix: the printed '/' key will send Intl1 (ABNT2 '/ ?'). ';' and ':' then need another key -");
        append_log("  right-click a spare key > ABNT2 > 'types ; :'. If '/' goes dead, use 'AltGr+Q' from the same menu.");
        cfg[2] = 0x87; do_remap(slash, cfg); break;
    case KM_ANY_SLASH:   cfg[2] = 0x54; do_remap(p, cfg); break;
    case KM_QUICK_ANY:
        append_log("any-layout fix: the printed '/' key will send the NUMPAD slash, which types '/' in every Windows layout (no '?' on it).");
        if (slash >= 0) { cfg[2] = 0x54; do_remap(slash, cfg); } break;
    case KM_RESET1: case KM_RESETALL: case KM_LIST: case KM_UNDO: start_keymap(cmd, p, 0, NULL, 0); break;
    }
}


static void layout_menu(void) {
    int p = g_swap_from, slash = find_phys(0x38);
    HMENU mn = mnew(); char t[96];
    if (p >= 0) { char nm[24]; phys_name(p, nm, sizeof nm); snprintf(t, sizeof t, "picked key: %s", nm); }
    else snprintf(t, sizeof t, "no key picked - the first five need one");
    madd(mn, MF_STRING | MF_GRAYED, 0, t);
    madd(mn, MF_SEPARATOR, 0, NULL);
    UINT g = p >= 0 ? 0 : MF_GRAYED;
    madd(mn, MF_STRING | g, KM_ABNT_SLASH, "ABNT2: picked key types  / ?    (Intl1)");
    madd(mn, MF_STRING | g, KM_ABNT_ALTGR, "ABNT2: picked key types  /      (AltGr+Q)");
    madd(mn, MF_STRING | g, KM_ABNT_BSL, "ABNT2: picked key types  \\ |    (NonUSBackslash)");
    madd(mn, MF_STRING | g, KM_ABNT_SEMI, "ABNT2: picked key types  ; :    (ANSI slash code)");
    madd(mn, MF_STRING | g, KM_ANY_SLASH, "ANY layout: picked key types  /  (numpad slash)");
    madd(mn, MF_SEPARATOR, 0, NULL);
    madd(mn, MF_STRING | (slash < 0 ? MF_GRAYED : 0), KM_QUICK_ABNT2, "Quick fix for ABNT2: printed '/' types  / ?");
    madd(mn, MF_STRING | (slash < 0 ? MF_GRAYED : 0), KM_QUICK_ANY, "Quick fix for ANY layout: printed '/' types  /");
    madd(mn, MF_SEPARATOR, 0, NULL);
    { char t[96]; snprintf(t, sizeof t, "PROFILES  ::  editing P%d  (keyboard keeps 4)", g_state.prof_ok ? g_state.prof + 1 : 1); madd(mn, MF_STRING | MF_GRAYED, 0, t); }
    UINT pg = g_state.prof_ok ? 0 : MF_GRAYED;
    madd(mn, MF_POPUP | pg | (slash < 0 ? MF_GRAYED : 0), (UINT_PTR)prof_menu(KM_PABNT0), "ABNT2 on its own profile  (this one stays ANSI)  >");
    madd(mn, MF_POPUP | pg, (UINT_PTR)prof_menu(KM_PCOPY0), "Copy this profile  >");
    madd(mn, MF_STRING | pg, KM_FOLLOW, g_follow ? "[#] Follow the Windows layout (switch profiles while CHUM is open)" : "[ ] Follow the Windows layout (switch profiles while CHUM is open)");
    RECT br; GetWindowRect(GetDlgItem(g_main, ID_RM_LAYOUT), &br);
    SetForegroundWindow(g_main); sfx(SND_MENU, 0);
    int cmd = (int)TrackPopupMenu(mn, TPM_RETURNCMD | TPM_NONOTIFY, br.left, br.bottom, 0, g_main, NULL);
    DestroyMenu(mn);
    do_key_cmd(cmd, p);
}

static void on_command(int id, int code) {
    int back = code == 0xBACC;
    job *j;
    switch (id) {
    case ID_ACT: case ID_REL: case ID_RTP: case ID_RTR:
        if (code == EN_CHANGE && !g_suppress) g_dirty |= id == ID_ACT ? D_ACT : id == ID_REL ? D_REL : id == ID_RTP ? D_RTP : D_RTR;
        return;
    case ID_RT: g_rt = !g_rt; g_dirty |= D_RT; sfx(g_rt ? SND_ON : SND_OFF, 0); break;
    case ID_SPECTRUM: g_rainbow = !g_rainbow; sfx(g_rainbow ? SND_ON : SND_OFF, 3); InvalidateRect(GetDlgItem(g_main, ID_COLOR), NULL, FALSE); break;
    case ID_DRY: g_dry = !g_dry; sfx(g_dry ? SND_ON : SND_OFF, -3); append_log(g_dry ? "dry run ON: writes are simulated and printed here." : "dry run OFF: writes go to the keyboard."); break;
    case ID_RATE: g_ratesel = (g_ratesel + (back ? 6 : 1)) % 7; g_dirty |= D_RATE; sfx(SND_STEP, 12 - g_ratesel * 2); break;
    case ID_LMODE: g_lmodesel = (g_lmodesel + (back ? NLMODES - 1 : 1)) % NLMODES; sfx(SND_STEP, g_lmodesel % 12); break;
    case ID_HELP: sfx(SND_PAGE, 0); show_nfo(); return;
    case ID_MUSIC: toggle_music(); break;
    case ID_MIN: sfx(SND_WHOOSH, 0); ShowWindow(g_main, SW_MINIMIZE); return;
    case ID_CLOSE: PostMessageA(g_main, WM_CLOSE, 0, 0); return;
    case ID_KEYTEST:     sfx(SND_TAB, 7); set_mode(MODE_TEST); return;
    case ID_MODE_TUNE:   sfx(SND_TAB, 0); set_mode(MODE_TUNE); return;
    case ID_MODE_REMAP:  sfx(SND_TAB, 4); set_mode(MODE_REMAP); return;
    case ID_RM_TO:       sfx(SND_CLICK, 0); do_key_cmd(KM_REMAP, g_swap_from); return;
    case ID_RM_DISABLE:  sfx(SND_OFF, -5); do_key_cmd(KM_DISABLE, g_swap_from); return;
    case ID_RM_RESET1:   sfx(SND_RESTORE, 0); do_key_cmd(KM_RESET1, g_swap_from); return;
    case ID_RM_RESETALL: sfx(SND_RESTORE, -5); do_key_cmd(KM_RESETALL, g_swap_from); return;
    case ID_RM_UNDO:     sfx(SND_RESTORE, 5); if (g_nundo) do_key_cmd(KM_UNDO, g_swap_from); else { snprintf(g_info, sizeof g_info, "UNDO: nothing to undo yet."); PostMessageA(g_main, WM_APP_HOVER, 1, 0); } return;
    case ID_RM_LAYOUT:   layout_menu(); return;
    case ID_PROF1: case ID_PROF2: case ID_PROF3: case ID_PROF4: {
        int i = id - ID_PROF1;
        if (!g_state.ok || !g_state.prof_ok) return;
        if (i == g_state.prof) { sfx(SND_STEP, 0); snprintf(g_info, sizeof g_info, "PROFILE %d is already the active one.", i + 1); PostMessageA(g_main, WM_APP_HOVER, 1, 0); return; }
        sfx(SND_TAB, i * 2);
        if (g_follow) { g_follow = 0; append_log("AUTO off - you picked a profile by hand."); }
        start_profile(PR_SWITCH, i, 0, -1, NULL); return; }
    case ID_KT_RESET:    sfx(SND_WHOOSH, 5); memset(g_kt_seen, 0, sizeof g_kt_seen); memset(g_kt_chat, 0, sizeof g_kt_chat); InvalidateRect(g_map, NULL, FALSE);
                         { RECT row = { 0, S(470), S(WIN_W), S(504) }; InvalidateRect(g_main, &row, FALSE); } SetFocus(g_map); return;
    case ID_SEL_ALL: case ID_SEL_NONE: case ID_SEL_INV: case ID_SEL_WASD:
        for (int k = 0; k < key_count(); k++) {
            if (!key_exists(k)) continue;
            int *s = key_sel(k), hid = key_hid(k);
            if (id == ID_SEL_ALL) *s = 1; else if (id == ID_SEL_NONE) *s = 0; else if (id == ID_SEL_INV) *s = !*s;
            else *s = hid == 0x1A || hid == 0x04 || hid == 0x16 || hid == 0x07;
        }
        sfx(SND_SELECT, id == ID_SEL_ALL ? 7 : id == ID_SEL_WASD ? 4 : id == ID_SEL_NONE ? -5 : 0);
        { char b[64]; snprintf(b, sizeof b, "selection: %d key(s)%s", count_selected(), count_selected() ? "" : " (= all keys)"); append_log(b); }
        if (!g_dirty) apply_state_to_ui();      /* show the selection's current values, unless you typed new ones */
        { RECT sr = R(320, 476, 660, 24); InvalidateRect(g_main, &sr, FALSE); }
        InvalidateRect(g_map, NULL, FALSE); return;
    case ID_COLOR: {
        sfx(SND_CLICK, 0);
        COLORREF c = g_color;
        if (chum_pick_colour(&c)) { g_color = c; g_rainbow = 0; InvalidateRect(GetDlgItem(g_main, ID_SPECTRUM), NULL, FALSE); }
        break; }
    case ID_CONNECT: sfx(g_state.ok ? SND_CLICK : SND_CONNECT, 0); j = (job *)calloc(1, sizeof *j); j->k = g_state.ok ? J_DISCONNECT : J_CONNECT; start_job(j); return;
    case ID_READ: sfx(SND_READ, 0); ov_add(OV_SCAN, 14, 0, 0); j = (job *)calloc(1, sizeof *j); j->k = J_READ; start_job(j); return;
    case ID_INJECT: {
        if (!g_dirty) { sfx(SND_OFF, -7); append_log("nothing changed in the MAGNETIC panel - edit a value first."); return; }
        sfx(SND_INJECT, 0); ov_add(OV_CHARGE, 16, 0, 0);
        j = (job *)calloc(1, sizeof *j); j->k = J_INJECT; j->dirty = g_dirty;
        build_keyspec(j->keys, sizeof j->keys);
        j->act = edit_val(g_edit[0]); j->rel = edit_val(g_edit[1]); j->rtp = edit_val(g_edit[2]); j->rtr = edit_val(g_edit[3]);
        j->rt = g_rt; j->rate = RATES[g_ratesel];
        char m[400], *o = m; size_t left = sizeof m; int w;
        w = snprintf(o, left, "Target: %d key(s)%s\n", count_selected() ? count_selected() : 0, count_selected() ? "" : " -> ALL keys"); o += w; left -= (size_t)w;
        if (j->dirty & D_ACT) { w = snprintf(o, left, "Actuation -> %.2f mm\n", j->act); o += w; left -= (size_t)w; }
        if (j->dirty & D_REL) { w = snprintf(o, left, "Release -> %.2f mm\n", j->rel); o += w; left -= (size_t)w; }
        if (j->dirty & (D_RT | D_RTP | D_RTR)) { w = snprintf(o, left, "Rapid trigger %s (%.2f / %.2f mm)\n", j->rt ? "ON" : "OFF", j->rtp, j->rtr); o += w; left -= (size_t)w; }
        if (j->dirty & D_RATE) { snprintf(o, left, "Polling -> %d Hz\n", j->rate); }
        if (!confirm(m)) { free(j); return; }
        start_job(j); return; }
    case ID_TRANSMIT: {
        sfx(SND_TRANSMIT, 0); ov_add(OV_TRANSMIT, 18, 0, 0);
        j = (job *)calloc(1, sizeof *j); j->k = J_TRANSMIT;
        j->led = g_state.led;
        j->led.mode = LMODES[g_lmodesel];
        j->led.bright = (int)GetWindowLongPtrA(GetDlgItem(g_main, ID_BRIGHT), GWLP_USERDATA);
        j->led.speed = (int)GetWindowLongPtrA(GetDlgItem(g_main, ID_SPEED), GWLP_USERDATA);
        j->led.colorflag = g_rainbow ? A.ry.model->dazzle_flag : A.ry.model->normal_flag;
        j->led.r = GetRValue(g_color); j->led.g = GetGValue(g_color); j->led.b = GetBValue(g_color);
        if (!confirm("Change the lighting.")) { free(j); return; }
        start_job(j); return; }
    case ID_SNIFF: sfx(SND_SNIFF, 0); ov_add(OV_SONAR, 170, 0, 0); memset(g_blip, 0, sizeof g_blip); j = (job *)calloc(1, sizeof *j); j->k = J_SNIFF; snprintf(g_sniff, sizeof g_sniff, "listening - type now"); start_job(j); return;
    case ID_KILL:
        sfx(SND_KILL, 0); ov_add(OV_KILL, 9, 0, 0);
        if (!confirm("Turn the analog key-travel stream OFF (command 0x1B 00).")) return;
        j = (job *)calloc(1, sizeof *j); j->k = J_KILL; start_job(j); return;
    case ID_BACKUP: case ID_RESTORE: {
        sfx(id == ID_BACKUP ? SND_BACKUP : SND_RESTORE, 0);
        if (id == ID_RESTORE) ov_add(OV_REWIND, 18, 0, 0);
        char path[MAX_PATH] = "";
        if (id == ID_BACKUP) { time_t t = time(NULL); struct tm *tm = localtime(&t);
            snprintf(path, sizeof path, "chum-backup-%lu-%04d%02d%02d-%02d%02d.txt", (unsigned long)g_state.id, tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min); }
        OPENFILENAMEA o; memset(&o, 0, sizeof o); o.lStructSize = sizeof o; o.hwndOwner = g_main;
        o.lpstrFilter = "CHUM backup (*.txt)\0*.txt\0All files\0*.*\0"; o.lpstrFile = path; o.nMaxFile = MAX_PATH; o.lpstrDefExt = "txt";
        o.Flags = OFN_NOCHANGEDIR | (id == ID_BACKUP ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        if (!(id == ID_BACKUP ? GetSaveFileNameA(&o) : GetOpenFileNameA(&o))) return;
        if (id == ID_RESTORE && !confirm("Restore magnetic settings, key matrix, lighting and options from this backup.")) return;
        j = (job *)calloc(1, sizeof *j); j->k = id == ID_BACKUP ? J_BACKUP : J_RESTORE; snprintf(j->path, sizeof j->path, "%s", path);
        start_job(j); return; }
    default: return;
    }
    InvalidateRect(GetDlgItem(g_main, id), NULL, FALSE);
}

/* ------------------------------------------------------------------ README.NFO window */
static LRESULT CALLBACK nfo_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        popup_frame(dc, r, "README.NFO  ::  CHUM");
        EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: { LRESULT r = DefWindowProcW(h, m, w, l); if (r != HTCLIENT) return r;
        POINT pt = { GET_X_LPARAM(l), GET_Y_LPARAM(l) }; ScreenToClient(h, &pt); return pt.y < S(26) ? HTCAPTION : HTCLIENT; }
    case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)w; SetTextColor(dc, C_TEXT); SetBkColor(dc, C_VOID); SetDCBrushColor(dc, C_VOID); return (LRESULT)GetStockObject(DC_BRUSH); }
    case WM_DRAWITEM: draw_button((DRAWITEMSTRUCT *)l); return TRUE;
    case WM_COMMAND: if (LOWORD(w) == ID_POP_CLOSE) { sfx(SND_PAGE, -5); DestroyWindow(h); } return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void show_nfo(void) {
    RECT mr; GetWindowRect(g_main, &mr);
    int w = S(760), hh = S(640);
    HWND h = CreateWindowExW(0, L"ChumNfo", L"README.NFO :: CHUM", WS_POPUP | WS_VISIBLE, mr.left + S(120), mr.top + S(60), w, hh, g_main, NULL, g_inst, NULL);
    HWND e = CreateWindowExW(0, L"EDIT", HELP_NFO, WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                             S(10), S(32), w - S(20), hh - S(80), h, (HMENU)1, g_inst, NULL);
    SendMessageW(e, WM_SETFONT, (WPARAM)g_font, TRUE);
    HMODULE ux = LoadLibraryA("uxtheme.dll");             /* dark scrollbar where Windows offers one */
    if (ux) { typedef HRESULT (WINAPI *SWT)(HWND, LPCWSTR, LPCWSTR); SWT f = (SWT)(void *)GetProcAddress(ux, "SetWindowTheme"); if (f) f(e, L"DarkMode_Explorer", NULL); }
    CreateWindowA("BUTTON", "", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, w - S(10) - S(100), hh - S(40), S(100), S(26), h, (HMENU)(INT_PTR)ID_POP_CLOSE, g_inst, NULL);
}

/* ------------------------------------------------------------------ main window */
static void paint_all(HDC dc, RECT cr) {
    fill(dc, cr, C_VOID);
    paint_header(dc, cr);
    panel(dc, 16, 140, 968, 368, L"KEY MAP");
    char b[160];
    /* a short divider between the mode tabs and the mode's own buttons */
    { RECT dv = { S(286), S(478), S(287), S(498) }; fill(dc, dv, C_BORDER); }
    if (g_mode == MODE_TEST) { int t, n = kt_tested(&t); snprintf(b, sizeof b, "%d of %d keys seen", n, t); textA(dc, 380, 481, b, RGB(80, 255, 140), g_font); }
    else if (g_mode == MODE_TUNE) { snprintf(b, sizeof b, "selected: %d %s", count_selected(), count_selected() ? "key(s)" : "(none = all keys)"); textA(dc, 580, 481, b, C_TEXT, g_font); }
    else { int nr = count_remaps(); snprintf(b, sizeof b, nr ? "%d remapped" : "stock", nr); textA(dc, 886, 481, b, RGB(255, 200, 90), g_font); }
    panel(dc, 16, 524, 400, 158, L"MAGNETIC");
    textA(dc, 28, 545, "ACTUATION", C_TEXT, g_font);  textA(dc, 222, 545, "RELEASE", C_TEXT, g_font);
    textA(dc, 28, 573, "RAPID TRIG", C_TEXT, g_font); textA(dc, 254, 573, "POLL", C_TEXT, g_font);
    textA(dc, 28, 601, "RT PRESS", C_TEXT, g_font);   textA(dc, 222, 601, "RT REL", C_TEXT, g_font);
    for (int i = 0; i < 4; i++) sunken(dc, g_editr[i]);
    panel(dc, 428, 524, 268, 158, L"PHOTONS");
    textA(dc, 440, 573, "BRIGHT", C_TEXT, g_font); textA(dc, 440, 597, "SPEED", C_TEXT, g_font);
    panel(dc, 708, 524, 276, 158, L"COUNTER-INTEL");
    snprintf(b, sizeof b, "side-channel: %s", g_sniff); textA(dc, 720, 634, b, C_TEXT, g_fontsm);
    textA(dc, 720, 652, "net: none  autostart: none  fw-flash: none", C_DIM, g_fontsm);
    panel(dc, 16, 694, 968, 60, L"TERMINAL");
    /* underwater layer over the panels (behind the controls): faint light shafts, bubbles, chum, blood */
    paint_rays(dc, 0, 0, HDR_H, 470, MAP_Y, MAP_Y + KBART_H, 16);
    fx_draw(dc, 0, 0);
    sh_draw(dc, 0, 0, 255);
    for (int i = 0; i < NOV; i++) if (g_ov[i].kind == OV_BGPING) {     /* the score's sonar ping rings out from the fin */
        float f = (float)g_ov[i].t / g_ov[i].dur;
        ring(dc, S(g_ov[i].a), S(SURF + 4), S((int)(f * 520)), mix(C_PANEL, SONAR, 0.30 * (1 - f)));
        ring(dc, S(g_ov[i].a), S(SURF + 4), S((int)(f * 360)), mix(C_PANEL, SONAR, 0.18 * (1 - f)));
    }
    { ov_t *o = ov_get(OV_KILL);
      if (o) {                                      /* KILL STREAM: a bolt across the window, a white flash */
          afill(dc, 0, 0, cr.right, cr.bottom, C_HOT, 22 * (o->dur - o->t));
          srand(4242u + (unsigned)o->t / 2); int x = 0, y = S(20 + rand() % 60);
          while (x < cr.right) { int nx = x + S(20 + rand() % 40), ny = y + S(rand() % 41 - 20); if (ny < S(4)) ny = S(4); if (ny > S(HDR_H - 4)) ny = S(HDR_H - 4);
              seg(dc, x, y, nx, ny, C_HOT); seg(dc, x, y + 1, nx, ny + 1, C_CYAN); x = nx; y = ny; }
          srand((unsigned)GetTickCount());
      } }
    paint_bottom(dc, cr);
    frame(dc, cr, C_BORDER);
}

static LRESULT CALLBACK main_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_main = h;
        mkbtn(h, ID_HELP, 862, 6, 28, 20); mkbtn(h, ID_MUSIC, 894, 6, 40, 20); mkbtn(h, ID_MIN, 938, 6, 24, 20); mkbtn(h, ID_CLOSE, 966, 6, 24, 20);
        mkbtn(h, ID_CONNECT, 22, 90, 168, 28);
        for (int i = 0; i < 4; i++) mkbtn(h, ID_PROF1 + i, 198 + i * 33, 92, 30, 26);
        g_map = CreateWindowA("ChumMap", "", WS_CHILD | WS_VISIBLE, S(MAP_X), S(MAP_Y), S(KBART_W), S(KBART_H), h, (HMENU)ID_MAP, g_inst, NULL);
        /* mode tabs, then the buttons for the current mode */
        mkbtn(h, ID_MODE_TUNE, 28, 476, 80, 24); mkbtn(h, ID_MODE_REMAP, 112, 476, 80, 24); mkbtn(h, ID_KEYTEST, 196, 476, 80, 24);
        mkbtn(h, ID_SEL_ALL, 296, 476, 62, 24); mkbtn(h, ID_SEL_WASD, 362, 476, 62, 24); mkbtn(h, ID_SEL_NONE, 428, 476, 62, 24); mkbtn(h, ID_SEL_INV, 494, 476, 72, 24);
        mkbtn(h, ID_RM_TO, 296, 476, 112, 24); mkbtn(h, ID_RM_DISABLE, 412, 476, 84, 24); mkbtn(h, ID_RM_RESET1, 500, 476, 96, 24);
        mkbtn(h, ID_RM_RESETALL, 600, 476, 96, 24); mkbtn(h, ID_RM_UNDO, 700, 476, 68, 24); mkbtn(h, ID_RM_LAYOUT, 772, 476, 104, 24);
        mkbtn(h, ID_KT_RESET, 296, 476, 72, 24);
        show_group(GRP_REMAP, 6, 0); show_group(GRP_TEST, 1, 0);
        g_edit[0] = mkedit(h, ID_ACT, 0, 130, 540, 72, 24); g_edit[1] = mkedit(h, ID_REL, 1, 316, 540, 72, 24);
        mkbtn(h, ID_RT, 130, 568, 108, 24); mkbtn(h, ID_RATE, 290, 568, 114, 24);
        g_edit[2] = mkedit(h, ID_RTP, 2, 130, 596, 72, 24); g_edit[3] = mkedit(h, ID_RTR, 3, 316, 596, 72, 24);
        mkbtn(h, ID_INJECT, 28, 634, 182, 34); mkbtn(h, ID_READ, 222, 634, 182, 34);
        mkbtn(h, ID_LMODE, 440, 540, 244, 24);
        mkseg(h, ID_BRIGHT, 506, 571, 178, 16, 4); mkseg(h, ID_SPEED, 506, 595, 178, 16, 2);
        mkbtn(h, ID_SPECTRUM, 440, 616, 118, 24); mkbtn(h, ID_COLOR, 566, 616, 118, 24);
        mkbtn(h, ID_TRANSMIT, 440, 646, 244, 28);
        mkbtn(h, ID_SNIFF, 720, 540, 126, 26); mkbtn(h, ID_KILL, 852, 540, 120, 26);
        mkbtn(h, ID_BACKUP, 720, 572, 126, 26); mkbtn(h, ID_RESTORE, 852, 572, 120, 26);
        mkbtn(h, ID_DRY, 720, 604, 126, 22);
        g_log = CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                              S(26), S(706), S(948), S(42), h, (HMENU)ID_LOG, g_inst, NULL);
        SendMessageA(g_log, WM_SETFONT, (WPARAM)g_fontsm, TRUE);
        SendMessageA(g_log, EM_SETLIMITTEXT, 0, 0);
        hook(g_log);
        append_log("CHUM // offline magnetic-switch trainer. no network code, nothing runs in the background.");
        append_log("hover anything: the INFO line explains it.  [?] opens README.NFO.  ESTABLISH LINK only reads.");
        enable_all(TRUE);
        SetTimer(h, TIMER_ANIM, 33, NULL);
        { HANDLE t = CreateThread(NULL, 0, music_thread, NULL, 0, NULL); if (t) CloseHandle(t); }
        return 0; }
    case WM_NCHITTEST: {
        LRESULT r = DefWindowProcA(h, m, w, l);
        if (r == HTCLIENT) { POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) }; ScreenToClient(h, &p); if (p.y < S(HDR_H)) return HTCAPTION; }
        return r; }
    case WM_TIMER: {
        if (w == TIMER_QUIT) { KillTimer(h, TIMER_QUIT); DestroyWindow(h); return 0; }
        g_anim++;
        static const float SPD[3] = { 0.4f, 1.0f, 2.2f };
        for (int L_ = 0; L_ < 3; L_++) for (int i = 0; i < 60; i++) { g_star[L_][i][0] -= SPD[L_]; if (g_star[L_][i][0] < 0) { g_star[L_][i][0] += WIN_W; g_star[L_][i][1] = (float)(rand() % (HDR_H - 4)); } }
        /* theme targets: link up = water; a write in flight (and ~1.5 s after) = blood */
        if (g_feed) { g_feed_lvl = g_feed == 2 ? 1.0f : 0.45f; g_feed_hold = 75; }           /* ~2.5 s: long enough to hear the riff and see the hunt */
        else if (g_feed_hold > 0 && --g_feed_hold == 0) g_feed_lvl = 0;
        float tw0 = g_tw, tb0 = g_tb, tw_t = g_state.ok ? 1.0f : 0.0f, tb_t = g_state.ok ? g_feed_lvl : 0.0f;
        g_tw += (tw_t - g_tw) * 0.05f; if (fabsf(tw_t - g_tw) < 0.003f) g_tw = tw_t;
        g_tb += (tb_t - g_tb) * 0.10f; if (fabsf(tb_t - g_tb) < 0.003f) g_tb = tb_t;
        theme_compute();
        fx_step(); glitch_tick();
        chum_music_state(g_feed || g_feed_hold > 0 ? MS_FEEDING : g_mode == MODE_TEST ? MS_TEST : g_mode == MODE_REMAP ? MS_SNEAK : g_state.ok ? MS_LINKED : MS_OFFLINE);
        chum_music_muffle(GetForegroundWindow() != h || IsIconic(h));
        chum_music_water(g_tw); chum_music_blood(g_tb);
        { int bt; chum_music_meters(g_meters, &g_mlevel, &g_beatph, &bt);
          g_beat_flash *= 0.82f;
          if (bt != g_beat) {
              if (g_beat >= 0 && g_meters[2] + g_meters[6] > 0.08f) g_beat_flash = 1.0f;
              if (bt % 8 == 0 && g_meters[7] > 0.06f && g_tw > 0.5f) ov_add(OV_BGPING, 45, (int)g_finx, 0);   /* the music's sonar ping, seen */
              g_beat = bt;
          } }
        if (g_mg_cool > 0) g_mg_cool--;
        if (g_anim % 10 == 0) {
            HKL own = GetKeyboardLayout(0);
            if (own != g_hkl) { g_hkl = own; InvalidateRect(g_map, NULL, FALSE); }
            if (g_follow && g_state.ok && g_state.prof_ok && !g_busy) {      /* profiles follow the layout of whatever window has focus */
                HWND fg = GetForegroundWindow(); DWORD tid = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
                int ab = layout_types_sc(GetKeyboardLayout(tid), 0x73, 0);
                if (ab != g_follow_last) { g_follow_last = ab; g_follow_stable = 0; } else if (g_follow_stable < 99) g_follow_stable++;
                if (g_follow_stable == 2) {
                    int want = ab ? prof_first(1) : g_follow_ansi;
                    if (want >= 0 && want != g_state.prof) {
                        char b[160]; snprintf(b, sizeof b, "AUTO: Windows layout is now %s -> keyboard profile %d.", ab ? "ABNT2-style (Intl1 types '/ ?')" : "one without the ABNT2 key", want + 1);
                        append_log(b); start_profile(PR_SWITCH, want, 0, -1, NULL);
                    }
                }
            }
        }
        ov_step();
        if (ov_any()) InvalidateRect(g_map, NULL, FALSE);
        if (g_kt) { int any = 0; for (int p = 0; p < RY_POS; p++) if (g_kt_flash[p] > 0) { g_kt_flash[p]--; any = 1; } if (any) InvalidateRect(g_map, NULL, FALSE); }
        int themed = g_tw > 0 || g_tb > 0 || g_fx_alive;
        if (themed) { InvalidateRect(h, NULL, FALSE); InvalidateRect(g_map, NULL, FALSE); }
        else {
            RECT hr = { 0, 0, S(WIN_W), S(HDR_H) }; InvalidateRect(h, &hr, FALSE);
            RECT br = { 0, S(758), S(WIN_W), S(WIN_H) }; InvalidateRect(h, &br, FALSE);
            if (g_anim % 3 == 0) { for (int k = 0; k < key_count(); k++) if (key_exists(k) && *key_sel(k)) { InvalidateRect(g_map, NULL, FALSE); break; } }
        }
        /* while the palette is fading, repaint the child controls (buttons, edits, terminal) every few frames */
        if ((g_tw != tw0 || g_tb != tb0) && g_anim % 3 == 0) RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
        else if (g_hover) InvalidateRect(g_hover, NULL, FALSE);
        return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT cr; GetClientRect(h, &cr);
        HDC mem = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc, cr.right, cr.bottom); HGDIOBJ ob = SelectObject(mem, bm);
        paint_all(mem, cr);
        BitBlt(dc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top, mem, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
        SelectObject(mem, ob); DeleteObject(bm); DeleteDC(mem);
        EndPaint(h, &ps); return 0; }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)w; HWND c = (HWND)l;
        if (c == g_log) { SetTextColor(dc, C_TEXT); SetBkColor(dc, C_PANEL); SetDCBrushColor(dc, C_PANEL); return (LRESULT)GetStockObject(DC_BRUSH); }
        SetTextColor(dc, IsWindowEnabled(c) ? C_CYAN : C_DIM); SetBkColor(dc, C_DEEP); SetDCBrushColor(dc, C_DEEP); return (LRESULT)GetStockObject(DC_BRUSH); }
    case WM_MEASUREITEM: if (((MEASUREITEMSTRUCT *)l)->CtlType == ODT_MENU) { menu_measure((MEASUREITEMSTRUCT *)l); return TRUE; } break;
    case WM_DRAWITEM:
        if (((DRAWITEMSTRUCT *)l)->CtlType == ODT_MENU) { menu_draw((DRAWITEMSTRUCT *)l); return TRUE; }
        draw_button((DRAWITEMSTRUCT *)l); return TRUE;
    case WM_COMMAND:
        on_command(LOWORD(w), HIWORD(w));
        return 0;
    case WM_APP_HOVER: { RECT ir = { 0, S(758), S(WIN_W), S(778) }; InvalidateRect(h, &ir, FALSE);
        if (w) { RECT sr = R(320, 476, 660, 24); InvalidateRect(h, &sr, FALSE); } return 0; }
    case WM_APP_LOG: { char *s = (char *)l; append_log(s); free(s); return 0; }
    case WM_APP_MUSIC: InvalidateRect(GetDlgItem(h, ID_MUSIC), NULL, FALSE); return 0;
    case WM_APP_STATE: {
        dev_state *s = (dev_state *)l;
        if (s) { int kind = (int)w, was = g_state.ok; g_state = *s; free(s);
            if (!was && g_state.ok) { spawn_chum(); chum_music_sting(ST_LINK); }    /* bait in the water */
            if (was && !g_state.ok) { append_log("offline. the water clears."); chum_music_sting(ST_CUT); }
            if (kind != J_SNIFF && kind != J_BACKUP && kind != J_KILL) apply_state_to_ui();
            if (kind == J_SNIFF) snprintf(g_sniff, sizeof g_sniff, "see terminal report");
            if (kind == J_PROFILE) { g_nundo = 0; g_swap_from = -1; for (int i = 0; i < 4; i++) InvalidateRect(GetDlgItem(h, ID_PROF1 + i), NULL, FALSE); }
        }
        snprintf(g_status, sizeof g_status, "%s", g_state.ok ? "ONLINE" : "OFFLINE");
        InvalidateRect(g_map, NULL, FALSE);
        return 0; }
    case WM_APP_DONE:
        InterlockedExchange(&g_busy, 0);
        if (g_last_kind == J_KEYMAP || is_write_job(g_last_kind) || g_last_kind == J_BACKUP) {
            int listing = g_last_kind == J_KEYMAP && g_last_kop == KM_LIST, swap = g_last_kind == J_KEYMAP && g_last_kop == KM_SWAP;
            if (g_job_err) { chum_music_sting(ST_FAIL); ov_add(OV_FAIL, 12, 0, 0); g_sh.spook = 40; g_findir = -g_findir; }
            else if (g_last_kind == J_BACKUP) ov_add(OV_SAVE, 26, 0, 0);                 /* its chime already played */
            else if (g_last_dry || listing) { }
            else if (swap) { chum_music_sting(ST_SWAP); ov_add(OV_SWAP, 24, g_last_p1, g_last_p2); }
            else { chum_music_sting(ST_OK); ov_add(OV_OK, 22, 0, 0); }
        } else if (g_last_kind == J_CONNECT && g_job_err && !g_state.ok) chum_music_sting(ST_FAIL);
        g_feed = 0;                                                   /* blood lingers for g_feed_hold frames */
        InvalidateRect(GetDlgItem(h, ID_CONNECT), NULL, FALSE);
        enable_all(TRUE);
        for (size_t i = 0; i < sizeof ALL_IDS / sizeof ALL_IDS[0]; i++) InvalidateRect(GetDlgItem(h, ALL_IDS[i]), NULL, FALSE);
        return 0;
    case WM_CLOSE:
        if (g_busy && !chum_msgbox("STILL WORKING", "An operation is still running on the keyboard.\nQuitting now may leave it half-written.", "QUIT ANYWAY", "WAIT")) return 0;
        { static int closing = 0; if (closing) return 0; closing = 1; }
        sfx(SND_CUT, 0); ShowWindow(h, SW_HIDE); SetTimer(h, TIMER_QUIT, 650, NULL);   /* let the power-down play */
        return 0;
    case WM_DESTROY: KillTimer(h, TIMER_ANIM); chum_music_stop(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static HFONT mkfont(int pt, int weight, const char *face) {
    return CreateFontA(-MulDiv(pt, g_dpi, 72), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, face);
}

static void load_resources(void) {
    HRSRC rs = FindResourceA(g_inst, MAKEINTRESOURCEA(11), MAKEINTRESOURCEA(10) /* RT_RCDATA */);
    if (rs) {
        const uint8_t *p = (const uint8_t *)LockResource(LoadResource(g_inst, rs));
        uint32_t w = *(const uint32_t *)p, hh = *(const uint32_t *)(p + 4);
        BITMAPINFO bi; memset(&bi, 0, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = (LONG)w; bi.bmiHeader.biHeight = -(LONG)hh;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        void *bits; g_logo = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
        if (g_logo) { memcpy(bits, p + 8, (size_t)w * hh * 4); g_logo_w = (int)w; g_logo_h = (int)hh; }
        /* four film-grain frames masked to the letters (premultiplied white specks) */
        for (int gi = 0; gi < 4 && g_logo; gi++) {
            uint32_t *gb; g_grain[gi] = make_dib((int)w, (int)hh, &gb);
            if (!g_grain[gi]) continue;
            const uint8_t *src = p + 8; uint32_t seed = 0x9E3779B9u * (uint32_t)(gi + 1);
            for (size_t i = 0; i < (size_t)w * hh; i++) {
                seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
                uint32_t A_ = src[i * 4 + 3], r = seed & 255, ga = (r > 150 ? (r - 150) * 255 / 105 : 0) * A_ / 255;
                uint32_t dark = (seed >> 9) & 1;            /* half the specks dark, half bright */
                uint32_t v = dark ? 0 : ga;
                gb[i] = v | (v << 8) | (v << 16) | (ga << 24);
            }
        }
        /* red and cyan ghosts for the RGB-split glitch (premultiplied: luminance <= alpha) */
        uint32_t *rb, *cb; g_logo_r = make_dib((int)w, (int)hh, &rb); g_logo_c = make_dib((int)w, (int)hh, &cb);
        if (g_logo && g_logo_r && g_logo_c) {
            const uint8_t *src = p + 8;
            for (size_t i = 0; i < (size_t)w * hh; i++) {
                uint32_t B = src[i * 4], G = src[i * 4 + 1], R_ = src[i * 4 + 2], A_ = src[i * 4 + 3];
                uint32_t l = R_ > G ? R_ : G; if (B > l) l = B;
                rb[i] = (l * 20 / 100) | ((l * 12 / 100) << 8) | (l << 16) | (A_ << 24);
                cb[i] = l | (l << 8) | ((l * 10 / 100) << 16) | (A_ << 24);
            }
        }
    }
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
    (void)prev; (void)cmd;
    g_inst = inst;
    HDC sdc = GetDC(NULL); g_dpi = GetDeviceCaps(sdc, LOGPIXELSX); ReleaseDC(NULL, sdc);
    g_font = mkfont(9, FW_NORMAL, "Consolas"); g_fontb = mkfont(9, FW_BOLD, "Consolas"); g_fontsm = mkfont(8, FW_NORMAL, "Consolas");
    g_fontscroll = mkfont(13, FW_BOLD, "Consolas"); g_fonttitle = mkfont(9, FW_BOLD, "Consolas");
    g_fontcap = mkfont(10, FW_SEMIBOLD, "Segoe UI"); g_fontcap2 = mkfont(7, FW_SEMIBOLD, "Segoe UI");
    theme_compute(); fx_init();
    static const COLORREF pal[16] = { RGB(46,155,255), RGB(64,214,255), RGB(0,90,255), RGB(120,170,255), RGB(0,255,230), RGB(160,120,255),
        RGB(255,255,255), RGB(20,40,120), RGB(0,180,255), RGB(90,0,255), RGB(0,255,140), RGB(255,84,120), RGB(255,200,0), RGB(0,60,140), RGB(140,220,255), RGB(30,30,60) };
    memcpy(g_custom, pal, sizeof pal);
    srand((unsigned)GetTickCount());
    for (int l = 0; l < 3; l++) for (int i = 0; i < 60; i++) { g_star[l][i][0] = (float)(rand() % WIN_W); g_star[l][i][1] = (float)(rand() % (HDR_H - 4)); }
    load_resources();

    ry_init(&A.ry, NULL, gui_log, NULL);
    { char exe[MAX_PATH]; GetModuleFileNameA(NULL, exe, MAX_PATH); char *s = strrchr(exe, '\\'); if (s) *s = 0;
      snprintf(A.backup_dir, sizeof A.backup_dir, "%s\\backups", exe); CreateDirectoryA(A.backup_dir, NULL); }

    WNDCLASSA c1; memset(&c1, 0, sizeof c1); c1.lpfnWndProc = seg_proc; c1.hInstance = inst; c1.lpszClassName = "ChumSeg"; c1.hCursor = LoadCursor(NULL, IDC_HAND); RegisterClassA(&c1);
    WNDCLASSA c5; memset(&c5, 0, sizeof c5); c5.lpfnWndProc = msg_proc; c5.hInstance = inst; c5.lpszClassName = "ChumMsg"; c5.hCursor = LoadCursor(NULL, IDC_ARROW); RegisterClassA(&c5);
    WNDCLASSA c6; memset(&c6, 0, sizeof c6); c6.lpfnWndProc = pick_proc; c6.hInstance = inst; c6.lpszClassName = "ChumPick"; c6.hCursor = LoadCursor(NULL, IDC_ARROW); RegisterClassA(&c6);
    WNDCLASSA c4; memset(&c4, 0, sizeof c4); c4.lpfnWndProc = ask_proc; c4.hInstance = inst; c4.lpszClassName = "ChumAsk"; c4.hCursor = LoadCursor(NULL, IDC_ARROW); RegisterClassA(&c4);
    WNDCLASSA c2; memset(&c2, 0, sizeof c2); c2.lpfnWndProc = map_proc; c2.hInstance = inst; c2.lpszClassName = "ChumMap"; c2.hCursor = LoadCursor(NULL, IDC_HAND); RegisterClassA(&c2);
    WNDCLASSW c3; memset(&c3, 0, sizeof c3); c3.lpfnWndProc = nfo_proc; c3.hInstance = inst; c3.lpszClassName = L"ChumNfo"; c3.hCursor = LoadCursor(NULL, IDC_ARROW);
    c3.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); c3.hIcon = LoadIconA(inst, MAKEINTRESOURCEA(1)); RegisterClassW(&c3);
    WNDCLASSEXA wc; memset(&wc, 0, sizeof wc); wc.cbSize = sizeof wc;
    wc.lpfnWndProc = main_proc; wc.hInstance = inst; wc.lpszClassName = "ChumMain"; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = (HICON)LoadImageA(inst, MAKEINTRESOURCEA(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = (HICON)LoadImageA(inst, MAKEINTRESOURCEA(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExA(&wc);

    int W = S(WIN_W), H = S(WIN_H);
    RECT wa; SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
    HWND h = CreateWindowExA(WS_EX_APPWINDOW, "ChumMain", "CHUM", WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN,
                             wa.left + (wa.right - wa.left - W) / 2, wa.top + (wa.bottom - wa.top - H) / 2, W, H, NULL, NULL, inst, NULL);
    ShowWindow(h, show); UpdateWindow(h);
    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    app_close(&A);
    return 0;
}
