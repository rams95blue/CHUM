/* music.c - CHUM's adaptive score.
 *
 * An original piece (G minor, 116 BPM, 16-bar loop) in a mischievous school-band style: tuba, marimba,
 * glockenspiel, clavinet, pizzicato and a funky kit. It is rendered once at startup into separate LAYERS
 * that a small real-time mixer fades in and out (on the beat) according to what the program is doing,
 * plus one-shot STINGERS and playable key-test notes. Everything is synthesised in code: no samples, no files.
 *
 *   OFFLINE  tuba + light kit + clav          (sneaking around)
 *   LINKED   + full kit, marimba, glock theme  (chum in the water)
 *   FEEDING  + timpani, brass stabs, shaker    (a write is going to the keyboard)
 *   SNEAK    tiptoe: pizz + woodblock + tuba   (remap mode, picking keys)
 *   TEST     bed only - your key presses play the glockenspiel
 *   muffle   low-pass + quieter when CHUM is not the active window or a prompt is open
 */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "music.h"

#define SR     22050
#define BPM    116
#define BARS   16
#define STEP   (SR * 60 / BPM / 4)          /* samples per 16th note */
#define BAR    (STEP * 16)
#define NS     (BAR * BARS)
#define PI2    6.283185307179586
#define MUSIC_VOLUME 0.25f                   /* default playback level */

enum { L_TUBA, L_KIT_LIGHT, L_KIT_FULL, L_CLAV, L_MARIMBA, L_GLOCK, L_TENSION, L_SNEAK, NL };
static const float PAN[NL] = { 0.0f, 0.18f, 0.0f, -0.35f, 0.32f, -0.22f, 0.0f, 0.25f };
/* layer levels per state; columns follow the enum above */
static const float MIXTAB[MS_COUNT][NL] = {
    /* OFFLINE */ { 0.85f, 0.75f, 0.00f, 0.65f, 0.30f, 0.00f, 0.00f, 0.00f },
    /* LINKED  */ { 1.00f, 0.45f, 1.00f, 0.70f, 0.90f, 1.00f, 0.00f, 0.00f },
    /* FEEDING */ { 1.00f, 0.40f, 1.00f, 0.55f, 0.70f, 0.55f, 1.00f, 0.00f },
    /* SNEAK   */ { 0.75f, 0.55f, 0.00f, 0.25f, 0.15f, 0.00f, 0.00f, 1.00f },
    /* TEST    */ { 0.60f, 0.45f, 0.00f, 0.20f, 0.00f, 0.00f, 0.00f, 0.35f },
};

static int16_t *LAY[NL];
static float *STG[ST_COUNT]; static int STGN[ST_COUNT];
static float *NOTE; static int NOTEN;          /* one glockenspiel note at G5, repitched for key-test */
static volatile int g_ready = 0;

/* ------------------------------------------------------------------ helpers */
static double hz(double midi) { return 440.0 * pow(2.0, (midi - 69.0) / 12.0); }
static uint32_t g_rng = 0x9E3779B9u;
static float nz(void) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return (float)((g_rng >> 8) & 0xFFFF) / 32768.0f - 1.0f; }
/* loop buffers wrap, so tails ring into the next pass seamlessly */
static void addw(float *b, long i, float v) { b[((i % NS) + NS) % NS] += v; }
static int swing(int step) { return step * STEP + ((step & 1) ? STEP * 8 / 100 : 0); }   /* light 16th swing */

/* ------------------------------------------------------------------ instruments (mono, into a float buffer) */
static void tuba(float *b, long t0, int len, double m, float g) {
    double f = hz(m), ph = 0; int n = len + SR / 12;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR, env = tt < 0.012 ? tt / 0.012 : 1.0;
        if (i > len) env *= exp(-(i - len) / (SR * 0.05));
        env *= 0.82 + 0.18 * exp(-tt * 6);
        double br = 0.25 + 0.45 * env, v = 0;
        for (int k = 1; k <= 6; k++) v += sin(k * ph) * (k == 1 ? 1.0 : pow(br, k - 1) / k);
        ph += PI2 * f * (1.0 - 0.025 * exp(-tt * 45)) / SR;
        addw(b, t0 + i, (float)(v * env * g));
    }
}
static void mallet(float *b, long t0, double m, float g, double ratio, double d1, double d2, double part, double secs) {
    double f = hz(m); int n = (int)(SR * secs);
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR;
        double v = sin(PI2 * f * tt) * exp(-tt * d1) + part * sin(PI2 * f * ratio * tt) * exp(-tt * d2);
        if (i < SR / 400) v += 0.25 * nz() * (1.0 - i / (SR / 400.0));
        addw(b, t0 + i, (float)(v * g));
    }
}
static void marimba(float *b, long t0, double m, float g) { mallet(b, t0, m, g, 3.93, 6.5, 26, 0.32, 0.7); }
static void xylo(float *b, long t0, double m, float g) { mallet(b, t0, m, g, 3.0, 10, 34, 0.45, 0.45); }
static void glock(float *b, long t0, double m, float g) {
    double f = hz(m); int n = SR * 3 / 2;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR;
        double v = sin(PI2 * f * tt) * exp(-tt * 2.4) + 0.42 * sin(PI2 * f * 2.76 * tt) * exp(-tt * 7) + 0.18 * sin(PI2 * f * 5.4 * tt) * exp(-tt * 14);
        if (i < SR / 500) v += 0.3 * nz();
        addw(b, t0 + i, (float)(v * g));
    }
}
static void clav(float *b, long t0, double m, float g) {
    double f = hz(m), ph = 0, lp = 0; int n = SR / 6;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR, v = (fmod(ph, 1.0) < 0.22 ? 1.0 : -0.28) * exp(-tt * 16);
        lp += (v - lp) * 0.35; ph += f / SR;
        addw(b, t0 + i, (float)(lp * g));
    }
}
static void pizz(float *b, long t0, double m, float g) {
    double f = hz(m); int n = SR / 3;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; addw(b, t0 + i, (float)((sin(PI2 * f * tt) + 0.3 * sin(PI2 * 2 * f * tt)) * exp(-tt * 13) * g)); }
}
static void wblock(float *b, long t0, double f, float g) {
    int n = SR / 12;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; addw(b, t0 + i, (float)((sin(PI2 * f * tt) * exp(-tt * 70) + 0.2 * nz() * exp(-tt * 400)) * g)); }
}
static void kick(float *b, long t0, float g) {
    int n = SR / 4; double ph = 0;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; ph += PI2 * (45 + 85 * exp(-tt * 30)) / SR; addw(b, t0 + i, (float)(sin(ph) * exp(-tt * 9) * g)); }
}
static void snare(float *b, long t0, float g) {
    int n = SR / 5; float lp = 0;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR; float w = nz(); lp += (w - lp) * 0.25f;
        addw(b, t0 + i, (float)(((w - lp) * exp(-tt * 15) + 0.5 * sin(PI2 * 190 * tt) * exp(-tt * 28)) * g));
    }
}
static void hat(float *b, long t0, float g, int open) {
    int n = open ? SR / 4 : SR / 18; float prev = 0;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; float w = nz(); addw(b, t0 + i, (float)((w - prev) * 0.5 * exp(-tt * (open ? 9 : 48)) * g)); prev = w; }
}
static void timpani(float *b, long t0, double m, float g) {
    double f = hz(m), ph = 0; int n = SR * 3 / 2;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR; ph += PI2 * f * (1.0 + 0.04 * exp(-tt * 12)) / SR;
        addw(b, t0 + i, (float)((sin(ph) + 0.35 * sin(1.5 * ph)) * exp(-tt * 2.6) * g + 0.25 * nz() * exp(-tt * 60) * g));
    }
}
static void brass(float *b, long t0, const int *tones, int nt, double secs, float g) {
    int n = (int)(SR * (secs + 0.15));
    for (int k = 0; k < nt; k++) {
        double f = hz(tones[k]) * (1.0 + 0.002 * (k - 1)), ph = 0;
        for (int i = 0; i < n; i++) {
            double tt = (double)i / SR, env = tt < 0.01 ? tt / 0.01 : (tt < secs ? 0.75 + 0.25 * exp(-tt * 18) : 0.75 * exp(-(tt - secs) * 22));
            double v = 0; for (int h = 1; h <= 9; h++) v += sin(h * ph) / h * (h > 4 ? env : 1.0);
            ph += PI2 * f / SR;
            addw(b, t0 + i, (float)(v * env * g / nt));
        }
    }
}

/* ------------------------------------------------------------------ the tune (original) */
typedef struct { int root, n; int t[4]; } chord;
static const chord Gm = { 43, 3, { 55, 58, 62 } }, Eb = { 39, 3, { 55, 58, 63 } }, D7 = { 38, 4, { 54, 57, 60, 62 } },
                   Cm = { 36, 3, { 55, 60, 63 } }, Fm = { 41, 3, { 53, 57, 60 } }, Dm = { 38, 3, { 53, 57, 62 } };
static const chord *PROG[BARS] = { &Gm, &Gm, &Eb, &D7, &Gm, &Gm, &Cm, &D7,  &Eb, &Fm, &Dm, &Gm, &Cm, &D7, &Gm, &D7 };
typedef struct { int bar, step, len, m; } nt;
static const nt MEL[] = {
    {0,0,2,79},{0,2,2,82},{0,4,2,86},{0,8,3,85},{0,11,1,86},{0,12,4,82},
    {1,2,2,79},{1,4,2,81},{1,6,2,82},{1,8,4,79},{1,14,2,78},
    {2,0,3,79},{2,4,2,82},{2,6,2,87},{2,8,4,86},{2,12,2,84},{2,14,2,82},
    {3,0,4,81},{3,4,2,78},{3,6,2,81},{3,8,6,84},{3,14,2,86},
    {4,0,2,91},{4,2,2,89},{4,4,2,86},{4,6,2,82},{4,8,4,84},{4,12,4,82},
    {5,0,2,79},{5,4,2,79},{5,6,2,82},{5,8,2,86},{5,10,2,91},{5,12,4,90},
    {6,0,4,91},{6,4,2,87},{6,6,2,84},{6,8,4,87},{6,12,4,86},
    {7,0,2,84},{7,2,2,81},{7,4,2,78},{7,6,2,81},{7,8,6,74},
    {8,0,6,87},{8,6,2,86},{8,8,8,82},
    {9,0,6,84},{9,6,2,81},{9,8,8,77},
    {10,0,4,81},{10,4,4,84},{10,8,4,86},{10,12,4,89},
    {11,0,8,86},{11,8,2,82},{11,10,2,84},{11,12,4,86},
    {12,0,2,87},{12,2,2,86},{12,4,2,84},{12,6,2,82},{12,8,4,84},{12,12,4,79},
    {13,0,2,78},{13,2,2,81},{13,4,2,84},{13,6,2,86},{13,8,4,90},{13,12,4,86},
    {14,0,4,91},{14,4,4,86},{14,8,4,82},{14,12,4,79},
    {15,0,2,78},{15,4,2,81},{15,8,2,84},{15,12,4,86},
};

static void render_layers(float **F) {
    for (int bar = 0; bar < BARS; bar++) {
        const chord *c = PROG[bar], *nx = PROG[(bar + 1) % BARS];
        long b0 = (long)bar * BAR;
        /* tuba: oom-pah with a chromatic walk into the next bar */
        tuba(F[L_TUBA], b0 + swing(0), STEP * 3, c->root, 0.55f);
        tuba(F[L_TUBA], b0 + swing(6), STEP, c->root + 12, 0.32f);
        tuba(F[L_TUBA], b0 + swing(8), STEP * 3, c->root + 7, 0.48f);
        tuba(F[L_TUBA], b0 + swing(14), STEP * 2, nx->root - 1 + ((bar & 1) ? 0 : 2), 0.40f);
        /* light kit: hats on 8ths + rim on 4, woodblock pickup every 2nd bar */
        for (int s = 0; s < 16; s += 2) hat(F[L_KIT_LIGHT], b0 + swing(s), (s % 4) ? 0.20f : 0.12f, 0);
        wblock(F[L_KIT_LIGHT], b0 + swing(12), 1500, 0.22f);
        if (bar & 1) wblock(F[L_KIT_LIGHT], b0 + swing(15), 1100, 0.15f);
        /* full kit: funky kick, backbeat, ghosts, open hat, fills at the phrase ends */
        kick(F[L_KIT_FULL], b0 + swing(0), 0.75f); kick(F[L_KIT_FULL], b0 + swing(7), 0.45f); kick(F[L_KIT_FULL], b0 + swing(10), 0.6f);
        snare(F[L_KIT_FULL], b0 + swing(4), 0.5f); snare(F[L_KIT_FULL], b0 + swing(12), 0.5f);
        snare(F[L_KIT_FULL], b0 + swing(9), 0.12f);
        hat(F[L_KIT_FULL], b0 + swing(14), 0.16f, 1);
        if (bar == 7 || bar == 15) for (int s = 8; s < 16; s++) snare(F[L_KIT_FULL], b0 + swing(s), 0.12f + 0.04f * (s - 8));
        /* clav: offbeat chord stabs */
        for (int s = 2; s < 16; s += 4) for (int k = 0; k < c->n; k++) clav(F[L_CLAV], b0 + swing(s), c->t[k] + 12, 0.11f);
        /* marimba: broken-chord 8ths */
        static const int PAT[8][2] = { {0,0},{2,0},{1,12},{2,0},{0,12},{2,0},{1,12},{2,12} };
        for (int e = 0; e < 8; e++) { int k = PAT[e][0] % c->n; marimba(F[L_MARIMBA], b0 + swing(e * 2), c->t[k] + 12 + PAT[e][1] - (c->t[k] + 12 + PAT[e][1] > 84 ? 12 : 0), (e & 1) ? 0.22f : 0.3f); }
        /* tension: timpani roll into each bar, brass stabs, shaker */
        timpani(F[L_TENSION], b0, c->root + 12, 0.5f);
        for (int s = 10; s < 16; s++) timpani(F[L_TENSION], b0 + swing(s), nx->root + 12, 0.08f + 0.03f * (s - 10));
        { int up[4]; for (int k = 0; k < c->n; k++) up[k] = c->t[k] + 12; brass(F[L_TENSION], b0 + swing(0), up, c->n, 0.16, 0.35f);
          brass(F[L_TENSION], b0 + swing(3), up, c->n, 0.08, 0.22f); }
        for (int s = 0; s < 16; s++) hat(F[L_TENSION], b0 + swing(s), (s & 1) ? 0.07f : 0.11f, 0);
        /* sneak: tiptoe pizz + tick-tock */
        pizz(F[L_SNEAK], b0 + swing(0), c->root + 12, 0.45f); pizz(F[L_SNEAK], b0 + swing(8), c->root + 19, 0.35f);
        pizz(F[L_SNEAK], b0 + swing(6), c->t[1], 0.22f);
        for (int s = 0; s < 16; s += 4) wblock(F[L_SNEAK], b0 + swing(s), (s & 4) ? 900 : 1250, 0.25f);
    }
    for (size_t i = 0; i < sizeof MEL / sizeof MEL[0]; i++)
        glock(F[L_GLOCK], (long)MEL[i].bar * BAR + swing(MEL[i].step), MEL[i].m, 0.30f);
}

/* stingers: rendered once into short mono buffers */
static float *sbuf(int st, double secs) { STGN[st] = (int)(SR * secs); STG[st] = (float *)calloc((size_t)STGN[st], sizeof(float)); return STG[st]; }
/* the stinger buffers are short and do not loop: write with bounds */
static float *g_sb; static int g_sbn;
static void sb_note(void (*fn)(float *, long, double, float), long t0, double m, float g) {
    /* render into a scratch loop-sized buffer would be wasteful; use a tiny local wrap-free path */
    float *tmp = (float *)calloc((size_t)NS, sizeof(float)); if (!tmp) return;
    fn(tmp, 0, m, g);
    for (int i = 0; i < g_sbn - t0 && i < NS; i++) g_sb[t0 + i] += tmp[i];
    free(tmp);
}
static void render_stingers(void) {
    /* LINK: rising glock arpeggio + tuba "bwomp" + cymbal swell */
    g_sb = sbuf(ST_LINK, 1.9); g_sbn = STGN[ST_LINK];
    static const int UP[] = { 67, 70, 74, 79, 82, 86, 91 };
    for (int i = 0; i < 7; i++) sb_note(glock, (long)i * SR / 16, UP[i], 0.32f);
    { float *t = (float *)calloc((size_t)NS, sizeof(float)); if (t) { tuba(t, 0, SR / 3, 43, 0.6f); for (int i = 0; i < g_sbn; i++) g_sb[i] += t[i]; free(t); } }
    { float prev = 0; for (int i = 0; i < g_sbn; i++) { double tt = (double)i / SR; float w = nz(); double env = tt < 0.45 ? tt / 0.45 : exp(-(tt - 0.45) * 4); g_sb[i] += (w - prev) * 0.18f * (float)env; prev = w; } }
    /* CUT: descending xylophone + slide whistle down */
    g_sb = sbuf(ST_CUT, 1.4); g_sbn = STGN[ST_CUT];
    static const int DN[] = { 91, 86, 82, 79, 74, 70, 67 };
    for (int i = 0; i < 7; i++) sb_note(xylo, (long)i * SR / 18, DN[i], 0.3f);
    { double ph = 0; for (int i = SR / 3; i < g_sbn; i++) { double tt = (double)(i - SR / 3) / SR; ph += PI2 * (1400 * exp(-tt * 2.2) + 300) / SR; g_sb[i] += (float)(sin(ph) * 0.18 * exp(-tt * 1.5) * (tt < 0.02 ? tt / 0.02 : 1)); } }
    /* OK: two bells */
    g_sb = sbuf(ST_OK, 1.3); g_sbn = STGN[ST_OK];
    sb_note(glock, 0, 86, 0.35f); sb_note(glock, SR / 8, 91, 0.4f);
    /* SWAP: xylophone up-down, the two keys trading places */
    g_sb = sbuf(ST_SWAP, 0.9); g_sbn = STGN[ST_SWAP];
    sb_note(xylo, 0, 79, 0.35f); sb_note(xylo, SR / 12, 86, 0.35f); sb_note(xylo, SR / 6, 86, 0.3f); sb_note(xylo, SR / 4, 79, 0.3f);
    /* FAIL: sad trombone */
    g_sb = sbuf(ST_FAIL, 2.2); g_sbn = STGN[ST_FAIL];
    { static const double TR[4] = { 57, 56, 55, 54 }; static const double LEN[4] = { 0.34, 0.34, 0.34, 1.1 };
      double ph = 0; long t = 0;
      for (int k = 0; k < 4; k++) {
          int n = (int)(SR * LEN[k]);
          for (int i = 0; i < n && t + i < g_sbn; i++) {
              double tt = (double)i / SR, vib = k == 3 ? 0.012 * sin(PI2 * 5.5 * tt) * (tt > 0.15 ? 1 : 0) : 0;
              double env = (tt < 0.03 ? tt / 0.03 : 1.0) * (k == 3 ? exp(-tt * 1.6) : (tt > LEN[k] - 0.05 ? (LEN[k] - tt) / 0.05 : 1.0));
              double wah = 0.3 + 0.6 * (k == 3 ? 0.5 + 0.5 * sin(PI2 * 2.2 * tt) : (tt < 0.12 ? tt / 0.12 : 1.0)), v = 0;
              for (int h = 1; h <= 7; h++) v += sin(h * ph) * pow(wah, h - 1) / h;
              ph += PI2 * hz(TR[k] * (1.0 + vib)) / SR;
              g_sb[t + i] += (float)(v * env * 0.33);
          }
          t += n;
      } }
    /* FEED: a "dun!" when a write starts - timpani + brass hit */
    g_sb = sbuf(ST_FEED, 1.2); g_sbn = STGN[ST_FEED];
    sb_note(timpani, 0, 43, 0.6f);
    { float *t = (float *)calloc((size_t)NS, sizeof(float)); static const int HIT[3] = { 67, 70, 74 };
      if (t) { brass(t, 0, HIT, 3, 0.25, 0.5f); for (int i = 0; i < g_sbn; i++) g_sb[i] += t[i]; free(t); } }
    /* key-test note: one glockenspiel note at G5, repitched by the mixer */
    NOTEN = SR * 3 / 2; NOTE = (float *)calloc((size_t)NOTEN, sizeof(float));
    g_sb = NOTE; g_sbn = NOTEN; sb_note(glock, 0, 79, 0.5f);
    /* cues sit just under a full band hit; key notes a bit lower */
    for (int s = 0; s < ST_COUNT; s++) { float pk = 1e-6f; for (int i = 0; i < STGN[s]; i++) if (fabsf(STG[s][i]) > pk) pk = fabsf(STG[s][i]);
        for (int i = 0; i < STGN[s]; i++) STG[s][i] *= 0.62f / pk; }
    { float pk = 1e-6f; for (int i = 0; i < NOTEN; i++) if (fabsf(NOTE[i]) > pk) pk = fabsf(NOTE[i]); for (int i = 0; i < NOTEN; i++) NOTE[i] *= 0.5f / pk; }
}

int chum_music_render(void) {
    if (g_ready) return 1;
    float *F[NL];
    for (int l = 0; l < NL; l++) { F[l] = (float *)calloc((size_t)NS, sizeof(float)); if (!F[l]) return 0; }
    render_layers(F);
    /* one shared scale so that every layer at gain 1.0 together cannot clip */
    float peak = 1e-6f;
    for (int i = 0; i < NS; i++) { float s = 0; for (int l = 0; l < NL; l++) s += fabsf(F[l][i]); if (s > peak) peak = s; }
    float sc = 0.95f * 32767.0f / peak;
    for (int l = 0; l < NL; l++) {
        LAY[l] = (int16_t *)malloc((size_t)NS * sizeof(int16_t));
        if (!LAY[l]) return 0;
        for (int i = 0; i < NS; i++) LAY[l][i] = (int16_t)lrintf(F[l][i] * sc);
        free(F[l]);
    }
    render_stingers();
    g_ready = 1;
    return 1;
}

/* ------------------------------------------------------------------ real-time mixer */
typedef struct { const float *buf; int len; double ph, rate; float g, pl, pr; int on; } voice;
#define NV 16
static voice g_v[NV];
static volatile int g_state = MS_OFFLINE, g_on = 1, g_muffle = 0;
static int g_applied = MS_OFFLINE;
static float g_gain[NL] = { 0.85f, 0.75f, 0.0f, 0.65f, 0.30f, 0.0f, 0.0f, 0.0f };
static float g_master = 0, g_duck = 1, g_cut = 1, g_lpl = 0, g_lpr = 0;
static long g_pos = 0;
static volatile long g_vlock = 0;
static void vlock(void) { while (__sync_lock_test_and_set(&g_vlock, 1)) { } }
static void vunlock(void) { __sync_lock_release(&g_vlock); }

static void start_voice(const float *buf, int len, double rate, float g, float pan) {
    if (!g_ready || !buf) return;
    vlock();
    int slot = 0; double best = -1;
    for (int i = 0; i < NV; i++) { if (!g_v[i].on) { slot = i; best = -2; break; } if (g_v[i].ph > best) { best = g_v[i].ph; slot = i; } }
    voice *v = &g_v[slot];
    v->buf = buf; v->len = len; v->ph = 0; v->rate = rate; v->g = g;
    v->pl = pan <= 0 ? 1.0f : 1.0f - pan; v->pr = pan >= 0 ? 1.0f : 1.0f + pan; v->on = 1;
    vunlock();
}
void chum_music_state(int st) { if (st >= 0 && st < MS_COUNT) g_state = st; }
void chum_music_enable(int on) { g_on = on; }
void chum_music_muffle(int on) { g_muffle = on; }
void chum_music_sting(int s) {
    if (!g_on || s < 0 || s >= ST_COUNT) return;
    start_voice(STG[s], STGN[s], 1.0, 1.0f, 0.0f);
    g_duck = 0.55f;
}
void chum_music_note(int idx) {
    if (!g_on) return;
    /* G minor pentatonic over 3 octaves from G4: every key is a note that fits the tune */
    static const int PENT[5] = { 0, 3, 5, 7, 10 };
    if (idx < 0) idx = -idx;
    idx %= 15;
    int midi = 67 + 12 * (idx / 5) + PENT[idx % 5];
    start_voice(NOTE, NOTEN, pow(2.0, (midi - 79) / 12.0), 1.0f, ((idx % 5) - 2) * 0.15f);
}

void chum_music_mix(int16_t *out, int frames) {
    if (!g_ready) { memset(out, 0, (size_t)frames * 4); return; }
    /* layer changes land on the next beat, like an adaptive game score */
    if (g_state != g_applied) {
        long beat = STEP * 4, into = g_pos % beat;
        if (into < frames || beat - into <= frames) {
            if (g_state == MS_FEEDING && g_applied != MS_FEEDING && g_on) chum_music_sting(ST_FEED);
            g_applied = g_state;
        }
    }
    const float *tg = MIXTAB[g_applied];
    float k = 1.0f - expf(-(float)frames / (0.45f * SR));
    float mt = g_on ? MUSIC_VOLUME * (g_muffle ? 0.55f : 1.0f) : 0.0f;
    float ct = g_muffle ? 0.10f : 1.0f;                       /* one-pole low-pass coefficient target */
    for (int i = 0; i < frames; i++) {
        if ((i & 63) == 0) {
            for (int l = 0; l < NL; l++) g_gain[l] += (tg[l] - g_gain[l]) * k * (64.0f / frames);
            g_master += (mt - g_master) * 0.02f;
            g_cut += (ct - g_cut) * 0.02f;
            g_duck += (1.0f - g_duck) * 0.006f;
        }
        float L = 0, R = 0;
        for (int l = 0; l < NL; l++) {
            float s = LAY[l][g_pos] * (1.0f / 32768.0f) * g_gain[l];
            L += s * (PAN[l] <= 0 ? 1.0f : 1.0f - PAN[l]); R += s * (PAN[l] >= 0 ? 1.0f : 1.0f + PAN[l]);
        }
        L *= g_duck; R *= g_duck;
        vlock();
        for (int v = 0; v < NV; v++) {
            voice *vo = &g_v[v]; if (!vo->on) continue;
            int i0 = (int)vo->ph; if (i0 + 1 >= vo->len) { vo->on = 0; continue; }
            float fr = (float)(vo->ph - i0), s = (vo->buf[i0] * (1 - fr) + vo->buf[i0 + 1] * fr) * vo->g;
            L += s * vo->pl; R += s * vo->pr; vo->ph += vo->rate;
        }
        vunlock();
        g_lpl += (L - g_lpl) * g_cut; g_lpr += (R - g_lpr) * g_cut;
        float ol = g_lpl * g_master * 1.45f, orr = g_lpr * g_master * 1.45f;
        ol = ol / (1.0f + fabsf(ol) * 0.25f); orr = orr / (1.0f + fabsf(orr) * 0.25f);   /* soft clip */
        int a = (int)lrintf(ol * 32767.0f), b = (int)lrintf(orr * 32767.0f);
        out[i * 2] = (int16_t)(a > 32767 ? 32767 : a < -32768 ? -32768 : a);
        out[i * 2 + 1] = (int16_t)(b > 32767 ? 32767 : b < -32768 ? -32768 : b);
        if (++g_pos >= NS) g_pos = 0;
    }
}

/* ------------------------------------------------------------------ Windows output (waveOut, event-driven) */
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#define NBUF 4
#define BUFN 512
static HWAVEOUT g_wo; static HANDLE g_ev, g_thr; static volatile LONG g_run;
static WAVEHDR g_hdr[NBUF]; static int16_t g_pcm[NBUF][BUFN * 2];
static DWORD WINAPI audio_thread(LPVOID p) {
    (void)p;
    while (g_run) {
        WaitForSingleObject(g_ev, 200);
        for (int i = 0; i < NBUF; i++) if (g_hdr[i].dwFlags & WHDR_DONE) {
            chum_music_mix(g_pcm[i], BUFN);
            g_hdr[i].dwFlags &= ~WHDR_DONE;
            waveOutWrite(g_wo, &g_hdr[i], sizeof(WAVEHDR));
        }
    }
    return 0;
}
int chum_music_start(void) {
    if (!chum_music_render()) return 0;
    WAVEFORMATEX wf; memset(&wf, 0, sizeof wf);
    wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 2; wf.nSamplesPerSec = SR; wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4; wf.nAvgBytesPerSec = SR * 4;
    g_ev = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (!g_ev || waveOutOpen(&g_wo, WAVE_MAPPER, &wf, (DWORD_PTR)g_ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) return 0;
    for (int i = 0; i < NBUF; i++) {
        memset(&g_hdr[i], 0, sizeof g_hdr[i]);
        g_hdr[i].lpData = (LPSTR)g_pcm[i]; g_hdr[i].dwBufferLength = BUFN * 4;
        waveOutPrepareHeader(g_wo, &g_hdr[i], sizeof(WAVEHDR));
        chum_music_mix(g_pcm[i], BUFN);
        waveOutWrite(g_wo, &g_hdr[i], sizeof(WAVEHDR));
    }
    g_run = 1;
    g_thr = CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
    if (g_thr) SetThreadPriority(g_thr, THREAD_PRIORITY_ABOVE_NORMAL);
    return g_thr != NULL;
}
void chum_music_stop(void) {
    if (!g_wo) return;
    g_run = 0; if (g_ev) SetEvent(g_ev);
    if (g_thr) { WaitForSingleObject(g_thr, 500); CloseHandle(g_thr); g_thr = NULL; }
    waveOutReset(g_wo);
    for (int i = 0; i < NBUF; i++) waveOutUnprepareHeader(g_wo, &g_hdr[i], sizeof(WAVEHDR));
    waveOutClose(g_wo); g_wo = NULL;
}
#endif
