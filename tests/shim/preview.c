/* preview.c - renders CHUM's real GUI painting code headless (software GDI shim) into PPM frames.
 * Build: see tests/shim/make_previews.sh.  Not part of the shipped program. */
#include "windows.h"
#include <stdio.h>
#include <stdlib.h>

int chum_music_start(void); void chum_music_stop(void);
#define WinMain gui_WinMain
#include "../../src/gui.c"

struct shim_wnd { int id, x, y, w, h, enabled, hidden; char cls[32]; LONG_PTR user; char *text; HWND parent; HDC surf; HBITMAP sb; };
static struct shim_wnd WN[160]; static int NW;
static HDC g_screen; static struct shim_wnd *g_mainw;
void shim_save_ppm(HDC d, const char *path);

static HWND mkw(LPCSTR cls, int x, int y, int w, int h, HWND parent, int id) {
    struct shim_wnd *s = &WN[NW++]; memset(s, 0, sizeof *s);
    snprintf(s->cls, sizeof s->cls, "%s", cls ? cls : ""); s->x = x; s->y = y; s->w = w; s->h = h; s->parent = parent; s->id = id;
    s->enabled = 1; s->text = calloc(1, 1); return s;
}
HWND CreateWindowA(LPCSTR c, LPCSTR t, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID l) {
    (void)t; (void)st; (void)i; (void)l; return mkw(c, x, y, w, h, p, (int)(intptr_t)m);
}
HWND CreateWindowExA(DWORD e, LPCSTR c, LPCSTR t, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID l) { (void)e; return CreateWindowA(c, t, st, x, y, w, h, p, m, i, l); }
HWND CreateWindowExW(DWORD e, LPCWSTR c, LPCWSTR t, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID l) { (void)e; (void)c; (void)t; (void)st; (void)i; (void)l; return mkw("W", x, y, w, h, p, (int)(intptr_t)m); }
LRESULT SendMessageA(HWND h, UINT m, WPARAM w, LPARAM l) {
    (void)w;
    if (h && m == EM_REPLACESEL && l) { const char *add = (const char *)l; size_t a = strlen(h->text), b = strlen(add); h->text = realloc(h->text, a + b + 1); memcpy(h->text + a, add, b + 1); }
    return 0;
}
LRESULT SendMessageW(HWND h, UINT m, WPARAM w, LPARAM l) { (void)h; (void)m; (void)w; (void)l; return 0; }
BOOL PostMessageA(HWND h, UINT m, WPARAM w, LPARAM l) { (void)h; (void)w; if (m == WM_APP_LOG) { append_log((char *)l); free((void *)l); } return 1; }
HWND GetDlgItem(HWND p, int id) { for (int i = 0; i < NW; i++) if (WN[i].parent == p && WN[i].id == id) return &WN[i]; return NULL; }
int GetDlgCtrlID(HWND h) { return h ? h->id : 0; }
BOOL EnableWindow(HWND h, BOOL on) { if (h) h->enabled = on; return 1; }
BOOL IsWindowEnabled(HWND h) { return h ? h->enabled : 0; }
LONG_PTR SetWindowLongPtrA(HWND h, int i, LONG_PTR v) { if (!h) return 0; if (i == GWLP_USERDATA) { LONG_PTR o = h->user; h->user = v; return o; } return 0; }
LONG_PTR GetWindowLongPtrA(HWND h, int i) { return h && i == GWLP_USERDATA ? h->user : 0; }
BOOL SetWindowTextA(HWND h, LPCSTR s) { if (h) { free(h->text); h->text = strdup(s); } return 1; }
int GetWindowTextA(HWND h, LPSTR b, int n) { snprintf(b, (size_t)n, "%s", h ? h->text : ""); return (int)strlen(b); }
int GetWindowTextLengthA(HWND h) { return h ? (int)strlen(h->text) : 0; }
BOOL InvalidateRect(HWND h, const RECT *r, BOOL e) { (void)h; (void)r; (void)e; return 1; }
BOOL RedrawWindow(HWND h, const RECT *r, void *g, UINT f) { (void)h; (void)r; (void)g; (void)f; return 1; }
HDC BeginPaint(HWND h, PAINTSTRUCT *ps) {
    h->surf = CreateCompatibleDC(NULL); h->sb = CreateCompatibleBitmap(NULL, h->w, h->h); SelectObject(h->surf, h->sb);
    ps->hdc = h->surf; ps->rcPaint.left = ps->rcPaint.top = 0; ps->rcPaint.right = h->w; ps->rcPaint.bottom = h->h; return h->surf;
}
BOOL EndPaint(HWND h, const PAINTSTRUCT *ps) {
    (void)ps; int ox = h == g_mainw ? 0 : h->x, oy = h == g_mainw ? 0 : h->y;
    BitBlt(g_screen, ox, oy, h->w, h->h, h->surf, 0, 0, SRCCOPY); DeleteObject(h->sb); DeleteDC(h->surf); return 1;
}
BOOL GetClientRect(HWND h, RECT *r) { r->left = r->top = 0; r->right = h->w; r->bottom = h->h; return 1; }
HWND GetParent(HWND h) { return h ? h->parent : NULL; }
BOOL SetPropA(HWND h, LPCSTR n, HANDLE v) { (void)h; (void)n; (void)v; return 1; }
HANDLE GetPropA(HWND h, LPCSTR n) { (void)h; (void)n; return NULL; }
LRESULT CallWindowProcA(WNDPROC p, HWND h, UINT m, WPARAM w, LPARAM l) { return p ? p(h, m, w, l) : 0; }
LRESULT DefWindowProcA(HWND h, UINT m, WPARAM w, LPARAM l) { (void)h; (void)m; (void)w; (void)l; return 0; }
LRESULT DefWindowProcW(HWND h, UINT m, WPARAM w, LPARAM l) { (void)h; (void)m; (void)w; (void)l; return 0; }
BOOL TrackMouseEvent(TRACKMOUSEEVENT *t) { (void)t; return 1; }
UINT_PTR SetTimer(HWND h, UINT_PTR i, UINT e, void *f) { (void)h; (void)e; (void)f; return i; }
BOOL KillTimer(HWND h, UINT_PTR i) { (void)h; (void)i; return 1; }
void PostQuitMessage(int c) { (void)c; }
BOOL DestroyWindow(HWND h) { (void)h; return 1; }
BOOL ShowWindow(HWND h, int s) { if (h) h->hidden = (s == SW_HIDE); return 1; }
BOOL UpdateWindow(HWND h) { (void)h; return 1; }
BOOL MoveWindow(HWND h, int x, int y, int w, int hh, BOOL r) { (void)h; (void)x; (void)y; (void)w; (void)hh; (void)r; return 1; }
int MessageBoxA(HWND h, LPCSTR t, LPCSTR c, UINT f) { (void)h; (void)t; (void)c; (void)f; return IDYES; }
BOOL ScreenToClient(HWND h, POINT *p) { (void)h; (void)p; return 1; }
BOOL GetMessageA(MSG *m, HWND h, UINT a, UINT b) { (void)m; (void)h; (void)a; (void)b; return 0; }
BOOL TranslateMessage(const MSG *m) { (void)m; return 1; }
LRESULT DispatchMessageA(const MSG *m) { (void)m; return 0; }
WORD RegisterClassA(const WNDCLASSA *c) { (void)c; return 1; }
WORD RegisterClassW(const WNDCLASSW *c) { (void)c; return 1; }
WORD RegisterClassExA(const WNDCLASSEXA *c) { (void)c; return 1; }
HCURSOR LoadCursor(HINSTANCE i, LPCSTR n) { (void)i; (void)n; return NULL; }
HICON LoadIconA(HINSTANCE i, LPCSTR n) { (void)i; (void)n; return NULL; }
int GetSystemMetrics(int i) { (void)i; return 32; }
BOOL SystemParametersInfoA(UINT a, UINT b, void *c, UINT d) { (void)a; (void)b; (void)c; (void)d; return 1; }
BOOL ChooseColorA(CHOOSECOLORA *c) { (void)c; return 0; }
BOOL GetOpenFileNameA(OPENFILENAMEA *o) { (void)o; return 0; }
BOOL GetSaveFileNameA(OPENFILENAMEA *o) { (void)o; return 0; }
BOOL PlaySoundA(LPCSTR s, HMODULE m, DWORD f) { (void)s; (void)m; (void)f; return 1; }
HANDLE CreateThread(void *a, size_t s, LPTHREAD_START_ROUTINE f, LPVOID p, DWORD fl, DWORD *id) { (void)a; (void)s; (void)f; (void)p; (void)fl; (void)id; return NULL; }
BOOL CloseHandle(HANDLE h) { (void)h; return 1; }
DWORD GetTickCount(void) { return 1234; }
DWORD GetModuleFileNameA(HMODULE m, LPSTR b, DWORD n) { (void)m; snprintf(b, n, "C:\\chum\\CHUM.exe"); return 1; }
BOOL CreateDirectoryA(LPCSTR p, void *s) { (void)p; (void)s; return 1; }
HMODULE LoadLibraryA(LPCSTR n) { (void)n; return NULL; }
void *GetProcAddress(HMODULE m, LPCSTR n) { (void)m; (void)n; return NULL; }
int chum_music_start(void) { return 0; }
void chum_music_stop(void) { }
HWND SetCapture(HWND h) { return h; }
BOOL ReleaseCapture(void) { return 1; }
HWND GetForegroundWindow(void) { return g_mainw; }
BOOL IsIconic(HWND h) { (void)h; return 0; }
HMENU CreatePopupMenu(void) { return NULL; }
BOOL PeekMessageA(MSG *m, HWND h, UINT a, UINT b, UINT f) { (void)m; (void)h; (void)a; (void)b; (void)f; return 0; }
static LONG g_fake_time = 1000;
LONG GetMessageTime(void) { return g_fake_time; }
BOOL GetKeyboardLayoutNameA(LPSTR b) { strcpy(b, "00010416"); return 1; }
BOOL AppendMenuA(HMENU m, UINT f, UINT_PTR id, LPCSTR s) { (void)m; (void)f; (void)id; (void)s; return 1; }
BOOL TrackPopupMenu(HMENU m, UINT f, int x, int y, int r, HWND h, const RECT *rc) { (void)m; (void)f; (void)x; (void)y; (void)r; (void)h; (void)rc; return 0; }
BOOL DestroyMenu(HMENU m) { (void)m; return 1; }
BOOL SetMenuInfo(HMENU m, const MENUINFO *i) { (void)m; (void)i; return 1; }
BOOL IsMenu(HMENU m) { return m == (HMENU)(uintptr_t)0xABC0; }
BOOL ClientToScreen(HWND h, POINT *p) { (void)h; (void)p; return 1; }
BOOL GetWindowRect(HWND h, RECT *r) { r->left = h->x; r->top = h->y; r->right = h->x + h->w; r->bottom = h->y + h->h; return 1; }
HWND SetFocus(HWND h) { return h; }
BOOL SetForegroundWindow(HWND h) { (void)h; return 1; }

/* ---- composite one frame of the whole window */
static void frame_out(const char *path) {
    PAINTSTRUCT ps;
    main_proc(g_mainw, WM_PAINT, 0, 0);
    for (int i = 0; i < NW; i++) {
        struct shim_wnd *c = &WN[i]; if (c->parent != g_mainw || c->hidden) continue;
        if (!strcmp(c->cls, "ChumMap")) map_proc(c, WM_PAINT, 0, 0);
        else if (!strcmp(c->cls, "ChumSeg")) seg_proc(c, WM_PAINT, 0, 0);
        else if (!strcmp(c->cls, "BUTTON")) {
            HDC dc = BeginPaint(c, &ps);
            DRAWITEMSTRUCT d; memset(&d, 0, sizeof d); d.CtlID = (UINT)c->id; d.hwndItem = c; d.hDC = dc;
            d.rcItem.right = c->w; d.rcItem.bottom = c->h; d.itemState = c->enabled ? 0 : ODS_DISABLED;
            draw_button(&d); EndPaint(c, &ps);
        } else if (!strcmp(c->cls, "EDIT")) {
            HDC dc = BeginPaint(c, &ps);
            HBRUSH br = (HBRUSH)main_proc(g_mainw, WM_CTLCOLOREDIT, (WPARAM)dc, (LPARAM)c);
            RECT r = { 0, 0, c->w, c->h }; FillRect(dc, &r, br);
            if (c == g_log) {      /* last three lines */
                SelectObject(dc, g_fontsm); const char *t = c->text, *ln[64]; int n = 0; ln[n++] = t;
                for (const char *q = t; *q && n < 64; q++) if (*q == '\n') ln[n++] = q + 1;
                for (int k = n > 3 ? n - 3 : 0, row = 0; k < n; k++, row++) {
                    const char *e = strchr(ln[k], '\r'); int len = e ? (int)(e - ln[k]) : (int)strlen(ln[k]);
                    TextOutA(dc, 2, 1 + row * 13, ln[k], len);
                }
            } else { SelectObject(dc, g_fontb); RECT tr = r; DrawTextA(dc, c->text, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
            EndPaint(c, &ps);
        }
    }
    shim_save_ppm(g_screen, path);
}
static void tick(int n) { static int16_t pcm[735 * 2]; for (int i = 0; i < n; i++) { chum_music_mix(pcm, 735); main_proc(g_mainw, WM_TIMER, TIMER_ANIM, 0); } }
static void push_state(int ok, uint32_t id, const char *model, const uint8_t *matrix) {
    dev_state *s = calloc(1, sizeof *s);
    s->ok = ok; s->id = id; s->usb = 0x0105; s->pid = 0x5029; s->step = 100; s->fam = 'R'; s->known = 1; s->rate = 8000;
    snprintf(s->model, sizeof s->model, "%s", model);
    if (matrix) { memcpy(s->base, matrix, sizeof s->base); s->base_ok = 1; }
    s->have_mag = ok;
    for (int p = 0; p < RY_POS; p++) { s->mag.act[p] = 120 + (p * 37) % 200; s->mag.rel[p] = 110; s->mag.rtp[p] = 15; s->mag.rtr[p] = 20; s->mag.mode[p] = (p % 9 == 0) ? 0x80 : 0; }
    main_proc(g_mainw, WM_APP_STATE, J_CONNECT, (LPARAM)s);
    main_proc(g_mainw, WM_APP_DONE, 0, 0);
}
static void strip(uint8_t *m, int lo, int hi) { for (int p = 0; p < RY_POS; p++) { int u = m[p * 4 + 2]; if (m[p * 4] == 0 && u >= lo && u <= hi) m[p * 4 + 2] = 0; } }


/* ---- repo art: clean, staged frames for the README (run: preview DIR art) */
static void art_state(int feeding_lmode) {
    dev_state *s = calloc(1, sizeof *s);
    s->ok = 1; s->id = 2964; s->usb = 0x0502; s->pid = 0x5029; s->step = 200; s->fam = 'R'; s->known = 1; s->rate = 8000;
    snprintf(s->model, sizeof s->model, "Attack Shark X98HE");
    memcpy(s->base, X98HE_MATRIX, sizeof s->base); s->base_ok = 1; s->have_mag = 1;
    for (int p = 0; p < RY_POS; p++) { s->mag.act[p] = 140; s->mag.rel[p] = 160; s->mag.rtp[p] = 100; s->mag.rtr[p] = 100; s->mag.mode[p] = 0x80; }
    s->prof_ok = 1; s->prof = 0;
    s->profs[0] = (app_prof){ 1, 0, 0, 0 }; s->profs[1] = (app_prof){ 1, 1, 1, 0 }; s->profs[2] = (app_prof){ 1, 0, 0, 0 }; s->profs[3] = (app_prof){ 1, 0, 0, 0 };
    main_proc(g_mainw, WM_APP_STATE, J_CONNECT, (LPARAM)s);
    main_proc(g_mainw, WM_APP_DONE, 0, 0);
    for (int i = 0; i < NLMODES; i++) if (!strcmp(ry_light_name(LMODES[i]), feeding_lmode ? "Ripple" : "Static")) g_lmodesel = i;
    g_rainbow = feeding_lmode; g_color = RGB(0xFF, 0xF7, 0x5E);
    SetWindowLongPtrA(GetDlgItem(g_main, ID_BRIGHT), GWLP_USERDATA, 0); SetWindowLongPtrA(GetDlgItem(g_main, ID_SPEED), GWLP_USERDATA, 0);
}
static void art_clean(void) { for (int i = 0; i < NOV; i++) g_ov[i].kind = 0; g_gl_left = 0; g_gl_next = 999; }
static int art(const char *out) {
    char p[512];
    srand(21);
    /* 1: offline */
    tick(90); art_clean();
    snprintf(p, sizeof p, "%s/1.ppm", out); frame_out(p);
    /* 2: link up - the bait just hit the water */
    append_log("23:24:04 Sleep (s)   : BT 120  2.4G 120  deep BT 1680  deep 2.4G 1680");
    append_log("23:24:04 Lighting    : Static (mode 1)  brightness 0/4  speed 0/4  option 0  colour flag 8  RGB FFF75E");
    append_log("23:24:04 link up. 526 boards in the catalogue. all reads done - nothing written.");
    art_state(0);
    g_finx = 300; g_findir = 1;
    tick(30); art_clean();
    snprintf(p, sizeof p, "%s/2.ppm", out); frame_out(p);
    tick(150); art_clean();
    snprintf(p, sizeof p, "%s/chum-preview.ppm", out); frame_out(p);
    /* 3: a write - the shark feeds: hunting under the keys, blood in the water */
    art_state(1);
    append_log("23:24:20 Saving an automatic backup before the first write...");
    g_busy = 1; g_feed = 2; enable_all(FALSE);
    srand(5);
    for (int i = 0; i < 40; i++) spawn_blood();
    tick(30);
    g_sh.st = SH_HUNT; g_sh.t = 0; g_sh.x = 560; g_sh.y = 300; g_sh.vx = -7.5f; g_sh.vy = 1.2f; g_sh.tgt = -1; g_sh.bites = 0;
    for (int i = 0; i < 9; i++) { tick(1); if (g_sh.st != SH_HUNT) g_sh.st = SH_HUNT; }
    g_sh.jaw = 0.9f; art_clean();
    snprintf(p, sizeof p, "%s/3.ppm", out); frame_out(p);
    return 0;
}

int main(int argc, char **argv) {
    const char *out = argc > 1 ? argv[1] : "build/prev";
    char p[512];
    srand(7);
    g_dpi = 96;
    g_font = mkfont(9, FW_NORMAL, "Consolas"); g_fontb = mkfont(9, FW_BOLD, "Consolas"); g_fontsm = mkfont(8, FW_NORMAL, "Consolas");
    g_fontscroll = mkfont(13, FW_BOLD, "Consolas"); g_fonttitle = mkfont(9, FW_BOLD, "Consolas");
    theme_compute(); fx_init();
    for (int l = 0; l < 3; l++) for (int i = 0; i < 60; i++) { g_star[l][i][0] = (float)(rand() % WIN_W); g_star[l][i][1] = (float)(rand() % (HDR_H - 4)); }
    load_resources();
    ry_init(&A.ry, NULL, gui_log, NULL);
    g_screen = CreateCompatibleDC(NULL); SelectObject(g_screen, CreateCompatibleBitmap(NULL, WIN_W, WIN_H));
    g_mainw = mkw("ChumMain", 0, 0, WIN_W, WIN_H, NULL, 0);
    main_proc(g_mainw, WM_CREATE, 0, 0);
    chum_music_render();
    g_music = 1; g_wav_ready = 1;
    if (argc > 2 && !strcmp(argv[2], "art")) return art(out);

    /* 1: offline, clean logo then a glitch burst */
    tick(40); g_gl_left = 0; g_gl_next = 999;
    snprintf(p, sizeof p, "%s_01_idle.ppm", out); frame_out(p);
    g_gl_left = 6; g_gl_pow = 1.0f; srand(3);
    snprintf(p, sizeof p, "%s_01b_glitch.ppm", out); frame_out(p);
    srand(11); g_gl_left = 8; g_gl_pow = 0.7f;
    snprintf(p, sizeof p, "%s_01c_glitch.ppm", out); frame_out(p);
    g_gl_left = 0; g_gl_next = 999;

    /* 2: link up on the X98HE: chum in the water */
    push_state(1, 2964, "Attack Shark X98HE", X98HE_MATRIX);
    tick(16); snprintf(p, sizeof p, "%s_02a_chum_drop.ppm", out); frame_out(p);
    for (int f = 0; f < 36; f++) { tick(3); g_gl_next = 999; snprintf(p, sizeof p, "%s_gif_%02d.ppm", out, f); frame_out(p); }
    tick(140); g_gl_next = 999; snprintf(p, sizeof p, "%s_02b_water.ppm", out); frame_out(p);

    /* 2c: action animations on the linked X98HE */
    ov_add(OV_SONAR, 170, 0, 0); tick(34); g_gl_left = 0; g_gl_next = 999;
    snprintf(p, sizeof p, "%s_08a_sonar.ppm", out); frame_out(p);
    ov_add(OV_SCAN, 14, 0, 0); tick(7); snprintf(p, sizeof p, "%s_08b_scan.ppm", out); frame_out(p);
    { int po = -1, pp = -1; for (int i = 0; i < 128; i++) { if (X98HE_MATRIX[i * 4 + 2] == 0x12) po = i; if (X98HE_MATRIX[i * 4 + 2] == 0x0B) pp = i; }
      ov_add(OV_SWAP, 24, po, pp); tick(10); snprintf(p, sizeof p, "%s_08c_swap.ppm", out); frame_out(p); }
    ov_add(OV_TRANSMIT, 18, 0, 0); tick(8); snprintf(p, sizeof p, "%s_08d_transmit.ppm", out); frame_out(p);
    tick(30); for (int i = 0; i < NOV; i++) g_ov[i].kind = 0;
    g_gl_left = 7; g_gl_pow = 1.0f; srand(5); snprintf(p, sizeof p, "%s_08e_logo_burst.ppm", out); frame_out(p);
    g_gl_left = 0; g_gl_next = 999;

    /* 3: writing - the shark is feeding */
    g_busy = 1; g_feed = 2; srand(11); tick(8); g_gl_left = 0; g_gl_next = 999;
    g_sh.st = SH_THRASH; g_sh.t = 0; g_finx = 420; tick(6); g_gl_left = 0; g_gl_next = 999;
    snprintf(p, sizeof p, "%s_03a_thrash.ppm", out); frame_out(p);
    g_sh.st = SH_HUNT; g_sh.t = 0; g_sh.x = 520; g_sh.y = 300; g_sh.vx = -7; g_sh.vy = 1.5f; g_sh.tgt = -1; g_sh.bites = 0;
    for (int i = 0; i < 26; i++) { tick(1); if (g_sh.st != SH_HUNT) { g_sh.st = SH_HUNT; g_sh.t = 0; } } g_gl_left = 0; g_gl_next = 999;
    fprintf(stderr, "shark st=%d x=%.0f y=%.0f vx=%.1f tw=%.2f\n", g_sh.st, g_sh.x, g_sh.y, g_sh.vx, g_tw);
    snprintf(p, sizeof p, "%s_03_blood.ppm", out); frame_out(p);
    for (int i = 0; i < NOV; i++) g_ov[i].kind = 0;
    g_sh.st = SH_HUNT; g_sh.x = 470; g_sh.y = 330; g_sh.vx = -6; g_sh.vy = 1.0f; g_sh.jaw = 0.8f;
    snprintf(p, sizeof p, "%s_03e_maphunt.ppm", out); frame_out(p);
    g_sh.st = SH_HUNT; g_sh.x = 300; g_sh.y = 90; g_sh.vx = 6; g_sh.vy = -0.5f; g_sh.jaw = 1; tick(1); g_gl_left = 0;
    snprintf(p, sizeof p, "%s_03c_header_hunt.ppm", out); frame_out(p);
    main_proc(g_mainw, WM_APP_DONE, 0, 0); g_feed = 0; tick(110);
    snprintf(p, sizeof p, "%s_03d_after.ppm", out); frame_out(p);
    tick(30); g_sh.st = SH_PATROL; g_finx = 240; g_findir = 1;

    /* 3b: remaps on the X98HE: O<->P swapped, ABNT2 '/' fix, Caps as LCtrl; swap mode armed on Q */
    { uint8_t m[512]; memcpy(m, X98HE_MATRIX, 512);
      int po = -1, pp = -1, ps = -1, pc = -1, pq = -1;
      for (int i = 0; i < 128; i++) { int u = m[i * 4 + 2]; if (m[i * 4]) continue;
          if (u == 0x12) po = i; if (u == 0x13) pp = i; if (u == 0x38) ps = i; if (u == 0x39) pc = i; if (u == 0x14) pq = i; }
      m[po * 4 + 2] = 0x13; m[pp * 4 + 2] = 0x12; m[ps * 4 + 2] = 0x87; m[pc * 4 + 2] = 0xE0;
      push_state(1, 2964, "Attack Shark X98HE", m);
      g_state.prof_ok = 1; g_state.prof = 0; g_follow = 1;
      g_state.profs[0] = (app_prof){ 1, 4, 1, 0 }; g_state.profs[1] = (app_prof){ 1, 0, 0, 0 };
      g_state.profs[2] = (app_prof){ 1, 2, 0, 0 }; g_state.profs[3] = (app_prof){ 1, 0, 0, 0 };
      set_mode(MODE_REMAP); g_swap_from = pq; g_anim = 1;
      for (int i = 0; i < key_count(); i++) *key_sel(i) = 0;
      tick(30); g_gl_left = 0; g_gl_next = 999;
      snprintf(p, sizeof p, "%s_03b_remaps.ppm", out); frame_out(p);
      set_mode(MODE_TUNE);
      /* key test: sweep a few keys, then hold the printed '/' key (now Intl1, typed '/' under ABNT2) */
      set_mode(MODE_TEST); g_kt_focus = 1;
      static const int SC[] = { 0x10, 0x11, 0x12, 0x13, 0x14, 0x1E, 0x1F, 0x20, 0x18, 0x19, 0x39, 0x2A, 0x02, 0x03 };
      for (unsigned i = 0; i < sizeof SC / sizeof SC[0]; i++) {
          g_fake_time += 120; map_proc(g_map, WM_KEYDOWN, 0, (LPARAM)SC[i] << 16);
          g_fake_time += 60; map_proc(g_map, WM_KEYUP, 0, ((LPARAM)SC[i] << 16) | (1L << 30) | (1L << 31));
      }
      /* chatter on W: released and pressed again 12 ms later */
      g_fake_time += 100; map_proc(g_map, WM_KEYDOWN, 0, (LPARAM)0x11 << 16); g_fake_time += 12; map_proc(g_map, WM_KEYUP, 0, (LPARAM)0x11 << 16);
      g_fake_time += 12; map_proc(g_map, WM_KEYDOWN, 0, (LPARAM)0x11 << 16); map_proc(g_map, WM_KEYUP, 0, (LPARAM)0x11 << 16);
      g_fake_time += 200; map_proc(g_map, WM_KEYDOWN, 0, (LPARAM)0x73 << 16); map_proc(g_map, WM_CHAR, '/', 0);
      tick(3); g_gl_left = 0; g_gl_next = 999;
      snprintf(p, sizeof p, "%s_03d_keytest.ppm", out); frame_out(p);
      printf("INFO: %s\n", g_info);
      set_mode(MODE_TUNE);
      /* the remap prompt */
      snprintf(g_ask_title, sizeof g_ask_title, "REMAP  Slash  (pos %d)  -  now types Intl1", ps); g_ask_err[0] = 0;
      HWND d = mkw("ChumAsk", 0, 0, 480, 176, NULL, 0);
      HWND e = mkw("EDIT", 16, 54, 448, 24, d, ID_ASK_EDIT); SetWindowTextA(e, "Intl1");
      HWND b1 = mkw("BUTTON", 254, 140, 100, 26, d, ID_ASK_OK), b2 = mkw("BUTTON", 364, 140, 100, 26, d, ID_ASK_CANCEL);
      HDC save = g_screen; g_screen = CreateCompatibleDC(NULL); SelectObject(g_screen, CreateCompatibleBitmap(NULL, 480, 176));
      struct shim_wnd *keep = g_mainw; g_mainw = d; PAINTSTRUCT ps_;
      ask_proc(d, WM_PAINT, 0, 0);
      { HDC dc = BeginPaint(e, &ps_); RECT r = { 0, 0, e->w, e->h }; FillRect(dc, &r, (HBRUSH)ask_proc(d, WM_CTLCOLOREDIT, (WPARAM)dc, 0));
        SelectObject(dc, g_fontb); TextOutA(dc, 4, 4, e->text, (int)strlen(e->text)); EndPaint(e, &ps_); }
      HWND bs[2] = { b1, b2 };
      for (int i = 0; i < 2; i++) { HDC dc = BeginPaint(bs[i], &ps_); DRAWITEMSTRUCT di; memset(&di, 0, sizeof di); di.CtlID = (UINT)bs[i]->id; di.hwndItem = bs[i]; di.hDC = dc; di.rcItem.right = bs[i]->w; di.rcItem.bottom = bs[i]->h; draw_button(&di); EndPaint(bs[i], &ps_); }
      snprintf(p, sizeof p, "%s_03c_prompt.ppm", out); shim_save_ppm(g_screen, p);
      g_screen = save; g_mainw = keep; }

    /* 4: other boards: art generated from the part number */
    uint8_t m75[512]; memcpy(m75, X98HE_MATRIX, 512); strip(m75, 0x53, 0x63);
    push_state(1, 2600, "MonsGeek M1 V5 HE (example)", m75);
    tick(30); g_gl_left = 0; g_gl_next = 999; snprintf(p, sizeof p, "%s_04_generic_2600.ppm", out); frame_out(p);
    uint8_t m60[512]; memcpy(m60, m75, 512); strip(m60, 0x3A, 0x52); strip(m60, 0x29, 0x29); strip(m60, 0x35, 0x35);
    for (int k = 0; k < 512; k += 4) if (m60[k + 2] == 0x35) m60[k + 2] = 0x29;
    { uint8_t *e = m60; for (int k = 0; k < 512; k += 4) if (e[k + 2] == 0x2A) break; }
    push_state(1, 1843, "60% board (example)", m60);
    tick(10); g_gl_left = 0; g_gl_next = 999; snprintf(p, sizeof p, "%s_05_generic_1843.ppm", out); frame_out(p);

    /* 5: cut the line - back to blue */
    { dev_state *s = calloc(1, sizeof *s); main_proc(g_mainw, WM_APP_STATE, J_DISCONNECT, (LPARAM)s); main_proc(g_mainw, WM_APP_DONE, 0, 0); }
    tick(160); g_gl_left = 0; g_gl_next = 999; snprintf(p, sizeof p, "%s_06_cut.ppm", out); frame_out(p);
    /* themed popups: message box, colour picker, a popup menu */
    {
        HDC save = g_screen; struct shim_wnd *keep = g_mainw; PAINTSTRUCT ps_;
        snprintf(g_msg_title, sizeof g_msg_title, "CONFIRM WRITE");
        snprintf(g_msg_text, sizeof g_msg_text, "Target: 4 key(s)\nActuation -> 1.20 mm\nRapid trigger ON (0.15 / 0.20 mm)\n\nThis WRITES to the keyboard. CHUM saves a full backup in its 'backups' folder before the first write.");
        snprintf(g_msg_yes, sizeof g_msg_yes, "WRITE IT"); snprintf(g_msg_no, sizeof g_msg_no, "CANCEL");
        HWND d = mkw("ChumMsg", 0, 0, 500, 216, NULL, 0);
        HWND by = mkw("BUTTON", 264, 176, 110, 26, d, ID_MSG_YES), bn = mkw("BUTTON", 382, 176, 110, 26, d, ID_MSG_NO);
        g_screen = CreateCompatibleDC(NULL); SelectObject(g_screen, CreateCompatibleBitmap(NULL, 500, 216)); g_mainw = d;
        msg_proc(d, WM_PAINT, 0, 0);
        HWND bs[2] = { by, bn };
        for (int i = 0; i < 2; i++) { HDC dc = BeginPaint(bs[i], &ps_); DRAWITEMSTRUCT di; memset(&di, 0, sizeof di); di.CtlID = (UINT)bs[i]->id; di.hwndItem = bs[i]; di.hDC = dc; di.rcItem.right = bs[i]->w; di.rcItem.bottom = bs[i]->h; draw_button(&di); EndPaint(bs[i], &ps_); }
        snprintf(p, sizeof p, "%s_07a_msgbox.ppm", out); shim_save_ppm(g_screen, p);
        /* the blank-key heads-up: three buttons */
        {
            static char txt[900];
            snprintf(txt, sizeof txt, "Slash will send Intl1. Only the Portuguese (Brazil ABNT2) layout gives that a character.\n\n"
                 "With Windows on US / English (ANSI), this key types NOTHING - it goes blank (the map shows its tag red and struck out). "
                 "ABNT2 also moves ';' ':' onto the key that ANSI uses for '/'.\n\n"
                 "To keep both layouts working, put this on its own profile: OWN PROFILE copies profile 1 to profile 2 (stock now) "
                 "with the fix, and profile 1 stays ANSI. Switch with P1-P4, or let CHUM follow the Windows layout.\n\n"
                 "Or use the any-layout '/' (numpad slash): '/' in every layout, no '?'.");
            snprintf(g_msg_title, sizeof g_msg_title, "HEADS-UP: BLANK IN US / ANSI LAYOUTS"); snprintf(g_msg_text, sizeof g_msg_text, "%s", txt);
            snprintf(g_msg_yes, sizeof g_msg_yes, "APPLY HERE"); snprintf(g_msg_alt, sizeof g_msg_alt, "OWN PROFILE"); snprintf(g_msg_no, sizeof g_msg_no, "CANCEL");
            RECT tr = { 0, 0, 524, 0 }; HDC sdc = CreateCompatibleDC(NULL); SelectObject(sdc, g_font); DrawTextA(sdc, txt, -1, &tr, DT_CALCRECT | DT_WORDBREAK);
            int hh = tr.bottom + 102;
            HWND d3 = mkw("ChumMsg", 0, 0, 560, hh, NULL, 0);
            HWND b3[3] = { mkw("BUTTON", 160, hh - 40, 124, 26, d3, ID_MSG_YES), mkw("BUTTON", 292, hh - 40, 124, 26, d3, ID_MSG_ALT), mkw("BUTTON", 418, hh - 40, 124, 26, d3, ID_MSG_NO) };
            g_screen = CreateCompatibleDC(NULL); SelectObject(g_screen, CreateCompatibleBitmap(NULL, 560, hh)); g_mainw = d3;
            msg_proc(d3, WM_PAINT, 0, 0);
            for (int i = 0; i < 3; i++) { HDC dc = BeginPaint(b3[i], &ps_); DRAWITEMSTRUCT di; memset(&di, 0, sizeof di); di.CtlID = (UINT)b3[i]->id; di.hwndItem = b3[i]; di.hDC = dc; di.rcItem.right = b3[i]->w; di.rcItem.bottom = b3[i]->h; draw_button(&di); EndPaint(b3[i], &ps_); }
            snprintf(p, sizeof p, "%s_07d_blank_warning.ppm", out); shim_save_ppm(g_screen, p);
        }
        /* colour picker */
        g_pick = RGB(46, 155, 255); g_pick_open = 1;
        HWND pk = mkw("ChumPick", 0, 0, 388, 256, NULL, 0);
        HWND pe = mkw("EDIT", 130, 182, 100, 24, pk, ID_ASK_EDIT); SetWindowTextA(pe, "#2E9BFF"); g_pick_edit = pe;
        HWND po = mkw("BUTTON", 166, 216, 98, 26, pk, ID_ASK_OK), pc = mkw("BUTTON", 272, 216, 98, 26, pk, ID_ASK_CANCEL);
        g_screen = CreateCompatibleDC(NULL); SelectObject(g_screen, CreateCompatibleBitmap(NULL, 388, 256)); g_mainw = pk;
        pick_proc(pk, WM_PAINT, 0, 0);
        { HDC dc = BeginPaint(pe, &ps_); RECT r = { 0, 0, pe->w, pe->h }; FillRect(dc, &r, (HBRUSH)pick_proc(pk, WM_CTLCOLOREDIT, (WPARAM)dc, 0)); SelectObject(dc, g_fontb); TextOutA(dc, 4, 4, pe->text, (int)strlen(pe->text)); EndPaint(pe, &ps_); }
        HWND pb[2] = { po, pc };
        for (int i = 0; i < 2; i++) { HDC dc = BeginPaint(pb[i], &ps_); DRAWITEMSTRUCT di; memset(&di, 0, sizeof di); di.CtlID = (UINT)pb[i]->id; di.hwndItem = pb[i]; di.hDC = dc; di.rcItem.right = pb[i]->w; di.rcItem.bottom = pb[i]->h; draw_button(&di); EndPaint(pb[i], &ps_); }
        snprintf(p, sizeof p, "%s_07b_colour.ppm", out); shim_save_ppm(g_screen, p);
        g_pick_open = 0;
        /* popup menu: owner-drawn items */
        g_screen = CreateCompatibleDC(NULL); SelectObject(g_screen, CreateCompatibleBitmap(NULL, 380, 300));
        g_mtn = 0; int y = 2;
        struct { const char *t; int flags; int id; } items[] = {
            { "O  (pos 18)  types O", MF_GRAYED, 0 }, { NULL, MF_SEPARATOR, 0 }, { "Remap to...", 0, KM_REMAP },
            { "Swap with...  (then click the other key)", 0, KM_SWAP }, { "Disable this key", 0, KM_DISABLE },
            { "ABNT2  (Windows layout: Portuguese - Brazil)", MF_POPUP, 0xABC0 }, { NULL, MF_SEPARATOR, 0 },
            { "Reset this key to default", MF_GRAYED, KM_RESET1 }, { "Reset ALL remapped keys (2)", 0, KM_RESETALL },
            { "List remaps in the terminal", 0, KM_LIST }, { "Undo last swap O <-> P", 0, KM_UNDO } };
        { RECT bg = { 0, 0, 380, 300 }; fill(g_screen, bg, C_PANEL); frame(g_screen, bg, C_BORDER); }
        for (unsigned i = 0; i < sizeof items / sizeof items[0]; i++) {
            DRAWITEMSTRUCT di; memset(&di, 0, sizeof di); di.CtlType = ODT_MENU; di.hDC = g_screen; di.itemID = (UINT)items[i].id;
            if (items[i].t) { snprintf(g_mtext[g_mtn], sizeof g_mtext[0], "%s", items[i].t); di.itemData = (uintptr_t)(++g_mtn); }
            di.itemState = (items[i].flags & MF_GRAYED) ? ODS_GRAYED : (i == 3 ? ODS_SELECTED : 0);
            int hgt = items[i].t ? 22 : 7;
            di.rcItem.left = 2; di.rcItem.right = 378; di.rcItem.top = y; di.rcItem.bottom = y + hgt; y += hgt;
            menu_draw(&di);
        }
        snprintf(p, sizeof p, "%s_07c_menu.ppm", out); shim_save_ppm(g_screen, p);
        g_screen = save; g_mainw = keep;
    }
    puts("frames written");
    return 0;
}
