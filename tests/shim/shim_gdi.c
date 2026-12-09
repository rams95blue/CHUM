/* shim_gdi.c - software GDI for headless previews (32-bit BGRA surfaces, clipped, no regions) */
#include "windows.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "atlas.h"

enum { O_BMP = 1, O_PEN, O_BRUSH, O_FONT };
struct shim_obj { int type; int w, h; uint32_t *px; COLORREF c; int null_, dcb, dcp; const shim_font_atlas *fa; int stock; };
struct shim_dc { struct shim_obj *bmp, *pen, *brush, *font; COLORREF dcbrush, dcpen, text; int bkmode, cx, cy; };

static struct shim_obj S_NULLBR = { O_BRUSH, 0, 0, 0, 0, 1, 0, 0, 0, 1 }, S_BLACKBR = { O_BRUSH, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    S_DCBR = { O_BRUSH, 0, 0, 0, 0, 0, 1, 0, 0, 1 }, S_DCPEN = { O_PEN, 0, 0, 0, 0, 0, 0, 1, 0, 1 }, S_BLACKPEN = { O_PEN, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
static struct shim_obj S_ONEPX;

HDC CreateCompatibleDC(HDC r) {
    (void)r; struct shim_dc *d = calloc(1, sizeof *d);
    S_ONEPX.type = O_BMP; S_ONEPX.w = S_ONEPX.h = 1; static uint32_t one; S_ONEPX.px = &one;
    d->bmp = &S_ONEPX; d->pen = &S_BLACKPEN; d->brush = &S_BLACKBR; d->text = 0;
    return d;
}
BOOL DeleteDC(HDC d) { free(d); return 1; }
static struct shim_obj *mkbmp(int w, int h) {
    struct shim_obj *o = calloc(1, sizeof *o); o->type = O_BMP; o->w = w > 0 ? w : 1; o->h = h > 0 ? h : 1;
    o->px = calloc((size_t)o->w * o->h, 4); return o;
}
HBITMAP CreateCompatibleBitmap(HDC d, int w, int h) { (void)d; return mkbmp(w, h); }
HBITMAP CreateDIBSection(HDC d, const BITMAPINFO *bi, UINT u, void **bits, HANDLE s, DWORD off) {
    (void)d; (void)u; (void)s; (void)off;
    struct shim_obj *o = mkbmp(bi->bmiHeader.biWidth, abs(bi->bmiHeader.biHeight)); *bits = o->px; return o;
}
HGDIOBJ SelectObject(HDC d, HGDIOBJ g) {
    struct shim_obj *o = g, *old = NULL; if (!o || !d) return NULL;
    switch (o->type) { case O_BMP: old = d->bmp; d->bmp = o; break; case O_PEN: old = d->pen; d->pen = o; break;
                       case O_BRUSH: old = d->brush; d->brush = o; break; case O_FONT: old = d->font; d->font = o; break; }
    return old;
}
BOOL DeleteObject(HGDIOBJ g) { struct shim_obj *o = g; if (o && !o->stock) { if (o->type == O_BMP) free(o->px); free(o); } return 1; }
static struct shim_obj *S_WHITEBR, *S_WHITEPEN;
HGDIOBJ GetStockObject(int i) {
    if (i == WHITE_BRUSH) { if (!S_WHITEBR) { S_WHITEBR = calloc(1, sizeof *S_WHITEBR); S_WHITEBR->type = O_BRUSH; S_WHITEBR->c = 0xFFFFFF; } return S_WHITEBR; }
    if (i == WHITE_PEN) { if (!S_WHITEPEN) { S_WHITEPEN = calloc(1, sizeof *S_WHITEPEN); S_WHITEPEN->type = O_PEN; S_WHITEPEN->c = 0xFFFFFF; } return S_WHITEPEN; }
    return i == NULL_BRUSH ? &S_NULLBR : i == DC_BRUSH ? &S_DCBR : i == DC_PEN ? &S_DCPEN : &S_BLACKBR; }
HBRUSH CreateSolidBrush(COLORREF c) { struct shim_obj *o = calloc(1, sizeof *o); o->type = O_BRUSH; o->c = c; return o; }
int ExcludeClipRect(HDC d, int a, int b, int c, int e) { (void)d; (void)a; (void)b; (void)c; (void)e; return 1; }
HPEN CreatePen(int s, int w, COLORREF c) { (void)s; (void)w; struct shim_obj *o = calloc(1, sizeof *o); o->type = O_PEN; o->c = c; return o; }
HFONT CreateFontA(int h, int w, int e, int o_, int weight, DWORD i, DWORD u, DWORD so, DWORD cs, DWORD op, DWORD cp, DWORD q, DWORD pf, LPCSTR face) {
    (void)w; (void)e; (void)o_; (void)i; (void)u; (void)so; (void)cs; (void)op; (void)cp; (void)q; (void)pf; (void)face;
    int px = abs(h), bold = weight >= 700, best = 0, bd = 1 << 30;
    for (int k = 0; k < SHIM_NATLAS; k++) { int dd = abs(SHIM_ATLAS[k].h - px) * 4 + (SHIM_ATLAS[k].bold != bold); if (dd < bd) { bd = dd; best = k; } }
    struct shim_obj *o = calloc(1, sizeof *o); o->type = O_FONT; o->fa = &SHIM_ATLAS[best]; return o;
}
COLORREF SetDCBrushColor(HDC d, COLORREF c) { COLORREF o = d->dcbrush; d->dcbrush = c; return o; }
COLORREF SetDCPenColor(HDC d, COLORREF c) { COLORREF o = d->dcpen; d->dcpen = c; return o; }
COLORREF SetTextColor(HDC d, COLORREF c) { COLORREF o = d->text; d->text = c; return o; }
COLORREF SetBkColor(HDC d, COLORREF c) { (void)d; return c; }
int SetBkMode(HDC d, int m) { int o = d->bkmode; d->bkmode = m; return o; }
int SetStretchBltMode(HDC d, int m) { (void)d; return m; }
BOOL SetBrushOrgEx(HDC d, int x, int y, POINT *p) { (void)d; (void)x; (void)y; (void)p; return 1; }

static uint32_t bgr(COLORREF c) { return (uint32_t)GetBValue(c) | ((uint32_t)GetGValue(c) << 8) | ((uint32_t)GetRValue(c) << 16) | 0xFF000000u; }
static void put(HDC d, int x, int y, uint32_t c) { struct shim_obj *b = d->bmp; if (x >= 0 && y >= 0 && x < b->w && y < b->h) b->px[y * b->w + x] = c; }
static void blendpx(HDC d, int x, int y, COLORREF c, int a) {
    struct shim_obj *b = d->bmp; if (x < 0 || y < 0 || x >= b->w || y >= b->h || a <= 0) return;
    uint32_t *p = &b->px[y * b->w + x], o = *p;
    int r = ((o >> 16) & 255) + (GetRValue(c) - (int)((o >> 16) & 255)) * a / 255, g = ((o >> 8) & 255) + (GetGValue(c) - (int)((o >> 8) & 255)) * a / 255,
        bb = (o & 255) + (GetBValue(c) - (int)(o & 255)) * a / 255;
    *p = (uint32_t)bb | ((uint32_t)g << 8) | ((uint32_t)r << 16) | 0xFF000000u;
}
static void rectfill(HDC d, int l, int t, int r, int b, uint32_t c) {
    struct shim_obj *m = d->bmp;
    if (l < 0) l = 0; if (t < 0) t = 0; if (r > m->w) r = m->w; if (b > m->h) b = m->h;
    for (int y = t; y < b; y++) for (int x = l; x < r; x++) m->px[y * m->w + x] = c;
}
static int brush_color(HDC d, uint32_t *c) {
    if (!d->brush || d->brush->null_) return 0;
    *c = d->brush->dcb ? bgr(d->dcbrush) : d->brush == &S_BLACKBR ? 0xFF000000u : bgr(d->brush->c); return 1;
}
static uint32_t pen_color(HDC d) { return d->pen->dcp ? bgr(d->dcpen) : bgr(d->pen->c); }
int FillRect(HDC d, const RECT *r, HBRUSH br) {
    uint32_t c = br->dcb ? bgr(d->dcbrush) : br->null_ ? 0 : br == &S_BLACKBR ? 0xFF000000u : bgr(br->c);
    if (!br->null_) rectfill(d, r->left, r->top, r->right, r->bottom, c); return 1;
}
BOOL Rectangle(HDC d, int l, int t, int r, int b) {
    uint32_t c; if (brush_color(d, &c)) rectfill(d, l + 1, t + 1, r - 1, b - 1, c);
    uint32_t p = pen_color(d);
    rectfill(d, l, t, r, t + 1, p); rectfill(d, l, b - 1, r, b, p); rectfill(d, l, t, l + 1, b, p); rectfill(d, r - 1, t, r, b, p);
    return 1;
}
BOOL Ellipse(HDC d, int l, int t, int r, int b) {
    double cx = (l + r - 1) / 2.0, cy = (t + b - 1) / 2.0, rx = (r - l) / 2.0, ry = (b - t) / 2.0;
    if (rx <= 0 || ry <= 0) return 1;
    uint32_t c, p = pen_color(d); int fillit = brush_color(d, &c);
    for (int y = t; y < b; y++) for (int x = l; x < r; x++) {
        double dx = (x - cx) / rx, dy = (y - cy) / ry, e = dx * dx + dy * dy;
        double edge = 1.0 - 1.6 / (rx < ry ? rx : ry);
        if (e <= 1.0) { if (e >= edge) put(d, x, y, p); else if (fillit) put(d, x, y, c); }
    }
    return 1;
}
BOOL RoundRect(HDC d, int l, int t, int r, int b, int ew, int eh) {
    double rx = ew / 2.0, ry = eh / 2.0; uint32_t c, p = pen_color(d); int fillit = brush_color(d, &c);
    for (int y = t; y < b; y++) for (int x = l; x < r; x++) {
        double cx = x < l + rx ? l + rx : x > r - 1 - rx ? r - 1 - rx : x, cy = y < t + ry ? t + ry : y > b - 1 - ry ? b - 1 - ry : y;
        double dx = (x - cx) / rx, dy = (y - cy) / ry, e = dx * dx + dy * dy;
        if (e > 1.0) continue;
        int edge = x == l || x == r - 1 || y == t || y == b - 1 || e > 1.0 - 2.2 / (rx < ry ? rx : ry);
        if (edge) put(d, x, y, p); else if (fillit) put(d, x, y, c);
    }
    return 1;
}
BOOL MoveToEx(HDC d, int x, int y, POINT *o) { (void)o; d->cx = x; d->cy = y; return 1; }
BOOL LineTo(HDC d, int x, int y) {
    uint32_t p = pen_color(d); int x0 = d->cx, y0 = d->cy, dx = abs(x - x0), dy = -abs(y - y0), sx = x0 < x ? 1 : -1, sy = y0 < y ? 1 : -1, e = dx + dy;
    for (;;) { put(d, x0, y0, p); if (x0 == x && y0 == y) break; int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } }
    d->cx = x; d->cy = y; return 1;
}
BOOL Polygon(HDC d, const POINT *pt, int n) {
    int miny = pt[0].y, maxy = pt[0].y;
    for (int i = 1; i < n; i++) { if (pt[i].y < miny) miny = pt[i].y; if (pt[i].y > maxy) maxy = pt[i].y; }
    uint32_t c; int fillit = brush_color(d, &c);
    for (int y = miny; y <= maxy && fillit; y++) {
        double xs[64]; int k = 0;
        for (int i = 0; i < n; i++) {
            POINT a = pt[i], b = pt[(i + 1) % n];
            if ((a.y <= y && b.y > y) || (b.y <= y && a.y > y)) xs[k++] = a.x + (double)(y - a.y) * (b.x - a.x) / (b.y - a.y);
        }
        for (int i = 0; i < k; i++) for (int j = i + 1; j < k; j++) if (xs[j] < xs[i]) { double t = xs[i]; xs[i] = xs[j]; xs[j] = t; }
        for (int i = 0; i + 1 < k; i += 2) rectfill(d, (int)ceil(xs[i]), y, (int)ceil(xs[i + 1]), y + 1, c);
    }
    uint32_t p = pen_color(d);
    for (int i = 0; i < n; i++) {
        POINT a = pt[i], b = pt[(i + 1) % n]; int steps = abs(b.x - a.x) > abs(b.y - a.y) ? abs(b.x - a.x) : abs(b.y - a.y);
        for (int s = 0; s <= steps; s++) put(d, a.x + (steps ? (b.x - a.x) * s / steps : 0), a.y + (steps ? (b.y - a.y) * s / steps : 0), p);
    }
    return 1;
}
BOOL BitBlt(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy, DWORD rop) {
    (void)rop; struct shim_obj *db = d->bmp, *sb = s->bmp;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        int X = x + i, Y = y + j, SX = sx + i, SY = sy + j;
        if (X < 0 || Y < 0 || X >= db->w || Y >= db->h || SX < 0 || SY < 0 || SX >= sb->w || SY >= sb->h) continue;
        db->px[Y * db->w + X] = sb->px[SY * sb->w + SX] | 0xFF000000u;
    }
    return 1;
}
BOOL StretchBlt(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy, int sw, int sh, DWORD rop) {
    (void)rop; struct shim_obj *db = d->bmp, *sb = s->bmp;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        int X = x + i, Y = y + j, SX = sx + i * sw / w, SY = sy + j * sh / h;
        if (X < 0 || Y < 0 || X >= db->w || Y >= db->h || SX < 0 || SY < 0 || SX >= sb->w || SY >= sb->h) continue;
        db->px[Y * db->w + X] = sb->px[SY * sb->w + SX] | 0xFF000000u;
    }
    return 1;
}
BOOL AlphaBlend(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy, int sw, int sh, BLENDFUNCTION bf) {
    struct shim_obj *db = d->bmp, *sb = s->bmp; if (w <= 0 || h <= 0 || sw <= 0 || sh <= 0) return 0;
    int ca = bf.SourceConstantAlpha;
    for (int j = 0; j < h; j++) {
        int Y = y + j; if (Y < 0 || Y >= db->h) continue;
        int SY = sy + j * sh / h; if (SY < 0 || SY >= sb->h) continue;
        for (int i = 0; i < w; i++) {
            int X = x + i; if (X < 0 || X >= db->w) continue;
            int SX = sx + i * sw / w; if (SX < 0 || SX >= sb->w) continue;
            uint32_t sp = sb->px[SY * sb->w + SX], *dp = &db->px[Y * db->w + X], o = *dp;
            int sr = (sp >> 16) & 255, sg = (sp >> 8) & 255, sbb = sp & 255, sa = bf.AlphaFormat ? (int)(sp >> 24) : 255;
            if (!bf.AlphaFormat) { sr = sr * ca / 255; sg = sg * ca / 255; sbb = sbb * ca / 255; sa = ca; }
            else { sr = sr * ca / 255; sg = sg * ca / 255; sbb = sbb * ca / 255; sa = sa * ca / 255; }
            int r = sr + ((int)((o >> 16) & 255) * (255 - sa)) / 255, g = sg + ((int)((o >> 8) & 255) * (255 - sa)) / 255,
                b = sbb + ((int)(o & 255) * (255 - sa)) / 255;
            if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
            *dp = (uint32_t)b | ((uint32_t)g << 8) | ((uint32_t)r << 16) | 0xFF000000u;
        }
    }
    return 1;
}

/* text */
static const shim_font_atlas *fa(HDC d) { return d->font ? d->font->fa : &SHIM_ATLAS[2]; }
static void glyph(HDC d, int x, int y, unsigned ch) {
    const shim_font_atlas *f = fa(d);
    if (ch >= 0x2591 && ch <= 0x2593) { int a = ch == 0x2591 ? 70 : ch == 0x2592 ? 130 : 200;
        for (int j = 0; j < f->h; j++) for (int i = 0; i < f->w; i++) blendpx(d, x + i, y + j, d->text, a); return; }
    if (ch == 0x2588) { for (int j = 0; j < f->h; j++) for (int i = 0; i < f->w; i++) put(d, x + i, y + j, bgr(d->text)); return; }
    if (ch == 0x266B) ch = 'J';
    if (ch < 32 || ch > 126) ch = '?';
    const unsigned char *a = f->a + (size_t)(ch - 32) * f->w * f->h;
    for (int j = 0; j < f->h; j++) for (int i = 0; i < f->w; i++) if (a[j * f->w + i]) blendpx(d, x + i, y + j, d->text, a[j * f->w + i]);
}
static void textw(HDC d, int x, int y, const unsigned *s, int n) { for (int i = 0; i < n; i++) glyph(d, x + i * fa(d)->w, y, s[i]); }
BOOL TextOutA(HDC d, int x, int y, LPCSTR s, int n) { unsigned b[512]; if (n > 512) n = 512; for (int i = 0; i < n; i++) b[i] = (unsigned char)s[i]; textw(d, x, y, b, n); return 1; }
BOOL TextOutW(HDC d, int x, int y, LPCWSTR s, int n) { unsigned b[512]; if (n > 512) n = 512; for (int i = 0; i < n; i++) b[i] = (unsigned)s[i]; textw(d, x, y, b, n); return 1; }
static int drawt(HDC d, unsigned *b, int n, RECT *r, UINT fl) {
    const shim_font_atlas *f = fa(d); int maxc = (r->right - r->left) / f->w;
    if (fl & 0x10) {                    /* DT_WORDBREAK: newlines + wrap at word boundaries */
        int y = r->top, i = 0;
        while (i < n) {
            int e = i, lastsp = -1;
            while (e < n && b[e] != '\n' && e - i < maxc) { if (b[e] == ' ') lastsp = e; e++; }
            if (e < n && b[e] != '\n' && lastsp > i) e = lastsp;
            if (!(fl & 0x400)) textw(d, r->left, y, b + i, e - i); y += f->h + 2;
            i = e; if (i < n && (b[i] == '\n' || b[i] == ' ')) i++;
        }
        if (fl & 0x400) r->bottom = y;
        return y - r->top;
    }
    if ((fl & DT_END_ELLIPSIS) && n > maxc && maxc > 3) { n = maxc; b[n - 1] = b[n - 2] = b[n - 3] = '.'; }
    int w = n * f->w, x = r->left, y = r->top;
    if (fl & DT_CENTER) x = r->left + (r->right - r->left - w) / 2; else if (fl & DT_RIGHT) x = r->right - w;
    if (fl & DT_VCENTER) y = r->top + (r->bottom - r->top - f->h) / 2;
    textw(d, x, y, b, n); return f->h;
}
int DrawTextA(HDC d, LPCSTR s, int n, RECT *r, UINT fl) { unsigned b[1200]; if (n < 0) n = (int)strlen(s); if (n > 1200) n = 1200; for (int i = 0; i < n; i++) b[i] = (unsigned char)s[i]; return drawt(d, b, n, r, fl); }
int DrawTextW(HDC d, LPCWSTR s, int n, RECT *r, UINT fl) { unsigned b[512]; if (n < 0) n = (int)wcslen(s); if (n > 512) n = 512; for (int i = 0; i < n; i++) b[i] = (unsigned)s[i]; return drawt(d, b, n, r, fl); }
BOOL GetTextExtentPoint32A(HDC d, LPCSTR s, int n, SIZE *z) { (void)s; z->cx = n * fa(d)->w; z->cy = fa(d)->h; return 1; }
BOOL GetTextExtentPoint32W(HDC d, LPCWSTR s, int n, SIZE *z) { (void)s; z->cx = n * fa(d)->w; z->cy = fa(d)->h; return 1; }
BOOL GdiFlush(void) { return 1; }
static struct shim_dc SCREEN;
HDC GetDC(HWND h) { (void)h; return &SCREEN; }
int ReleaseDC(HWND h, HDC d) { (void)h; (void)d; return 1; }
int GetDeviceCaps(HDC d, int i) { (void)d; (void)i; return 96; }

/* resources: 10 = key art (raw BGRA from tests/shim/kbart.raw), 11 = logo.raw */
static void *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) { fprintf(stderr, "missing %s\n", p); return NULL; }
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET); void *b = malloc((size_t)l); if (fread(b, 1, (size_t)l, f) != (size_t)l) {} fclose(f);
    if (n) *n = (size_t)l; return b;
}
HANDLE LoadImageA(HINSTANCE i, LPCSTR n, UINT t, int w, int h, UINT f) {
    (void)i; (void)w; (void)h; (void)f;
    if (t != IMAGE_BITMAP || (uintptr_t)n != 10) return NULL;
    uint32_t *raw = slurp("build/kbart.raw", NULL); if (!raw) return NULL;
    struct shim_obj *o = mkbmp((int)raw[0], (int)raw[1]); memcpy(o->px, raw + 2, (size_t)o->w * o->h * 4); free(raw); return o;
}
HRSRC FindResourceA(HMODULE m, LPCSTR n, LPCSTR t) { (void)m; (void)t; return (uintptr_t)n == 11 ? (HRSRC)1 : NULL; }
HGLOBAL LoadResource(HMODULE m, HRSRC r) { (void)m; (void)r; return slurp("res/logo.raw", NULL); }
void *LockResource(HGLOBAL g) { return g; }

/* screenshot */
void shim_save_ppm(HDC d, const char *path) {
    struct shim_obj *b = d->bmp; FILE *f = fopen(path, "wb"); fprintf(f, "P6\n%d %d\n255\n", b->w, b->h);
    for (int i = 0; i < b->w * b->h; i++) { uint32_t c = b->px[i]; unsigned char p[3] = { (unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c }; fwrite(p, 1, 3, f); }
    fclose(f);
}

HKL GetKeyboardLayout(DWORD t) { (void)t; return (HKL)(uintptr_t)0x04090409; }        /* preview: US */
DWORD GetWindowThreadProcessId(HWND h, DWORD *p) { (void)h; if (p) *p = 1; return 1; }
UINT MapVirtualKeyExW(UINT sc, UINT t, HKL k) { (void)t; (void)k; return sc == 0x73 ? 0xC1 : sc == 0x10 ? 'Q' : 0; }
int ToUnicodeEx(UINT vk, UINT sc, const BYTE *ks, WCHAR *b, int n, UINT f, HKL k) { (void)sc; (void)f; (void)k; (void)n;
    if (vk == 0xC1) return 0; if (vk == 'Q') { if (ks[VK_MENU]) return 0; b[0] = 'q'; return 1; } return 0; }
BOOL GetCursorPos(POINT *p) { p->x = -100; p->y = -100; return 1; }
