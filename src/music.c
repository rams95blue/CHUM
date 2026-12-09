/* music.c - CHUM's adaptive score.
 *
 * An original old-school cracktro / keygen tune (A minor, 128 BPM, 16-bar loop) in tracker style: pulse-wave
 * lead with vibrato and echo, fast tracker arpeggios, pumping octave bass, PWM pad and noise drums. It is
 * rendered once at startup into separate LAYERS that a small real-time mixer fades in and out (on the beat)
 * according to what the program is doing, plus one-shot chip STINGERS and playable key-test bleeps.
 * Everything is synthesised in code: no samples, no files.
 *
 *   OFFLINE  bass, arps, light drums, the lead   (the intro screen)
 *   LINKED   + full drums, PWM pad, lead up front (chum in the water)
 *   FEEDING  + four-on-the-floor, riser, 32nd arps (a write is going to the keyboard)
 *   SNEAK    blips and ticks over the bass       (remap mode, picking keys)
 *   TEST     bass + arps only - your key presses play bleeps
 *   muffle   low-pass + quieter when CHUM is not the active window or a prompt is open
 */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "music.h"

#define SR     22050
#define BPM    128
#define BARS   16
#define STEP   (SR * 60 / BPM / 4)          /* samples per 16th note (one tracker row) */
#define BAR    (STEP * 16)
#define NS     (BAR * BARS)
#define TICK   (SR / 50)                    /* 50 Hz tracker tick: arpeggio speed */
#define PI2    6.283185307179586
#define MUSIC_VOLUME 0.25f                   /* default playback level */

enum { L_TUBA, L_KIT_LIGHT, L_KIT_FULL, L_CLAV, L_MARIMBA, L_GLOCK, L_TENSION, L_SNEAK, NL };
/* L_TUBA = bass, L_CLAV = arpeggios, L_MARIMBA = PWM pad, L_GLOCK = lead (names kept from the v1.5 engine) */
static const float PAN[NL] = { 0.0f, 0.20f, 0.0f, -0.30f, 0.25f, -0.12f, 0.0f, 0.30f };
static const float MIXTAB[MS_COUNT][NL] = {
    /*           bass   hats   drums  arps   pad    lead   tension sneak */
    /* OFFLINE */ { 1.00f, 0.80f, 0.45f, 0.85f, 0.00f, 0.70f, 0.00f, 0.00f },
    /* LINKED  */ { 1.00f, 0.40f, 1.00f, 0.65f, 0.60f, 1.00f, 0.00f, 0.00f },
    /* FEEDING */ { 1.00f, 0.35f, 1.00f, 0.55f, 0.45f, 0.60f, 1.00f, 0.00f },
    /* SNEAK   */ { 0.60f, 0.55f, 0.00f, 0.25f, 0.00f, 0.00f, 0.00f, 1.00f },
    /* TEST    */ { 0.55f, 0.45f, 0.00f, 0.30f, 0.00f, 0.00f, 0.00f, 0.25f },
};

static int16_t *LAY[NL];
static float *STG[ST_COUNT]; static int STGN[ST_COUNT];
static float *NOTE; static int NOTEN;          /* one chip bleep at A5, repitched for key-test */
#define NOTE_MIDI 81
static volatile int g_ready = 0;

/* ------------------------------------------------------------------ helpers */
static double hz(double midi) { return 440.0 * pow(2.0, (midi - 69.0) / 12.0); }
static uint32_t g_rng = 0x9E3779B9u;
static float nz(void) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return (float)((g_rng >> 8) & 0xFFFF) / 32768.0f - 1.0f; }
/* loop buffers wrap, so tails (echo, releases) ring into the next pass seamlessly */
static void addw(float *b, long i, float v) { b[((i % NS) + NS) % NS] += v; }
static double pulse(double ph, double duty) { return fmod(ph, 1.0) < duty ? 1.0 : -1.0; }

/* ------------------------------------------------------------------ chip instruments */
/* pulse note: duty, attack/decay/sustain-ish envelope, optional vibrato (delayed) and slide-in */
static void chip(float *b, long t0, int len, double m, float g, double duty, double dec, double sus, double vib, double slide_from) {
    int n = len + SR / 30; double ph = 0;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR;
        double env = (tt < 0.004 ? tt / 0.004 : sus + (1 - sus) * exp(-tt * dec));
        if (i > len) env *= exp(-(i - len) / (SR * 0.012));
        double mm = m + (vib > 0 && tt > 0.12 ? vib * sin(PI2 * 6.0 * tt) * fmin(1.0, (tt - 0.12) / 0.15) : 0);
        if (slide_from > 0 && tt < 0.05) mm = slide_from + (m - slide_from) * tt / 0.05;
        double d = duty + (duty < 0.5 ? 0.12 * sin(PI2 * 0.7 * tt) : 0);       /* PWM wobble */
        ph += hz(mm) / SR;
        addw(b, t0 + i, (float)(pulse(ph, d) * env * g));
    }
}
static void tri(float *b, long t0, int len, double m, float g) {           /* NES-ish triangle */
    double ph = 0, f = hz(m); int n = len + SR / 60;
    for (int i = 0; i < n; i++) {
        double env = i > len ? exp(-(i - len) / (SR * 0.01)) : 1.0, x = fmod(ph, 1.0);
        double v = floor((x < 0.5 ? 4 * x - 1 : 3 - 4 * x) * 8) / 8;           /* 4-bit stepped */
        ph += f / SR; addw(b, t0 + i, (float)(v * env * g));
    }
}
static void kick(float *b, long t0, float g) {
    double ph = 0; int n = SR / 6;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; ph += (50 + 190 * exp(-tt * 38)) / SR; addw(b, t0 + i, (float)(pulse(ph, 0.5) * exp(-tt * 14) * g * 0.8)); }
}
static void snare(float *b, long t0, float g) {
    double ph = 0; int n = SR / 7;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; ph += (220 - 60 * tt) / SR;
        addw(b, t0 + i, (float)((nz() * 0.9 * exp(-tt * 18) + 0.4 * pulse(ph, 0.5) * exp(-tt * 40)) * g)); }
}
static uint32_t g_lfsr = 1;          /* periodic "metallic" noise for hats, like a chip noise channel */
static float lfsr(void) { uint32_t bit = ((g_lfsr >> 0) ^ (g_lfsr >> 6)) & 1; g_lfsr = (g_lfsr >> 1) | (bit << 14); return (g_lfsr & 1) ? 1.0f : -1.0f; }
static void hat(float *b, long t0, float g, int open) {
    int n = open ? SR / 5 : SR / 28;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; float w = (i & 1) ? lfsr() : nz(); addw(b, t0 + i, (float)(w * exp(-tt * (open ? 11 : 70)) * g)); }
}
static void riser(float *b, long t0, int len, float g) {                   /* noise sweep up into the next bar */
    float lp = 0;
    for (int i = 0; i < len; i++) { double x = (double)i / len; float w = nz(); lp += (w - lp) * (float)(0.05 + 0.9 * x);
        addw(b, t0 + i, (float)((w - lp) * x * x * g)); }
}

/* ------------------------------------------------------------------ the tune (original) */
typedef struct { int root, third; } chord;                  /* root in bass octave; third = 3 (minor) or 4 (major) */
static const chord Am = { 45, 3 }, Fj = { 41, 4 }, Cj = { 48, 4 }, Gj = { 43, 4 }, Ej = { 40, 4 }, Dm = { 38, 3 }, Em = { 40, 3 };
static const chord *PROG[BARS] = { &Am, &Fj, &Cj, &Gj, &Am, &Fj, &Gj, &Ej,  &Dm, &Em, &Fj, &Gj, &Am, &Fj, &Ej, &Ej };
typedef struct { int bar, step, len, m; } nt;
static const nt MEL[] = {
    {0,0,3,88},{0,3,3,86},{0,6,2,84},{0,8,4,81},{0,12,2,84},{0,14,2,86},
    {1,0,6,84},{1,6,2,81},{1,8,6,77},{1,14,2,79},
    {2,0,3,79},{2,3,3,84},{2,6,2,88},{2,8,4,91},{2,12,4,88},
    {3,0,6,86},{3,6,2,83},{3,8,8,79},
    {4,0,2,81},{4,2,2,84},{4,4,2,88},{4,6,2,93},{4,8,4,91},{4,12,2,88},{4,14,2,86},
    {5,0,4,89},{5,4,4,88},{5,8,4,84},{5,12,4,81},
    {6,0,3,83},{6,3,3,86},{6,6,2,91},{6,8,6,89},{6,14,2,88},
    {7,0,8,88},{7,8,4,83},{7,12,4,80},
    {8,0,4,86},{8,4,2,89},{8,6,2,93},{8,8,8,91},
    {9,0,4,88},{9,4,2,91},{9,6,2,95},{9,8,8,93},
    {10,0,2,89},{10,2,2,91},{10,4,2,93},{10,6,2,96},{10,8,4,93},{10,12,4,89},
    {11,0,6,91},{11,6,2,89},{11,8,4,86},{11,12,4,83},
    {12,0,3,88},{12,3,3,86},{12,6,2,84},{12,8,4,81},{12,12,4,84},
    {13,0,4,89},{13,4,4,88},{13,8,4,84},{13,12,2,86},{13,14,2,88},
    {14,0,4,88},{14,4,4,92},{14,8,8,95},
    {15,0,2,93},{15,2,2,92},{15,4,2,88},{15,6,2,83},{15,8,8,76},
};

static void render_layers(float **F) {
    static const int BASS[16] = { 0, 12, 0, 0, 12, 0, 7, 0, 0, 12, 0, 0, 12, 0, 7, 12 };
    for (int bar = 0; bar < BARS; bar++) {
        const chord *c = PROG[bar];
        long b0 = (long)bar * BAR;
        int tones[3] = { c->root + 24, c->root + 24 + c->third, c->root + 31 };   /* arp voicing, octave 4 */
        for (int s = 0; s < 16; s++) {
            long t = b0 + (long)s * STEP;
            /* bass: pumping octave 16ths, 12.5% pulse into a 4-bit triangle for weight */
            chip(F[L_TUBA], t, STEP * 7 / 10, c->root + BASS[s], (s % 4) ? 0.17f : 0.24f, 0.125, 9, 0.35, 0, 0);
            if ((s & 3) == 0) tri(F[L_TUBA], t, STEP * 3, c->root - 12 + 12, 0.25f);
            /* tracker arpeggio: root-third-fifth cycling every 50 Hz tick, gated per row */
            for (int k = 0; k < STEP / TICK + 1; k++) {
                int len = TICK; if (k * TICK + len > STEP * 9 / 10) len = STEP * 9 / 10 - k * TICK;
                if (len <= 0) break;
                chip(F[L_CLAV], t + k * TICK, len, tones[(s * 2 + k) % 3] + ((s & 8) ? 12 : 0), (s & 1) ? 0.06f : 0.09f, 0.5, 4, 0.8, 0, 0);
            }
            /* hats: chip noise on 8ths, quiet ticks between */
            hat(F[L_KIT_LIGHT], t, (s & 1) ? 0.05f : ((s & 2) ? 0.16f : 0.10f), 0);
            /* tension: 32nd-note arp an octave up + four-on-the-floor */
            for (int h = 0; h < 2; h++) chip(F[L_TENSION], t + h * STEP / 2, STEP / 2 - 40, tones[(s * 2 + h) % 3] + 24, 0.06f, 0.25, 12, 0.3, 0, 0);
            if ((s & 3) == 0) kick(F[L_TENSION], t, 0.55f);
        }
        /* drums: kick / snare backbeat, open hat, fill at phrase ends */
        kick(F[L_KIT_FULL], b0, 0.85f); kick(F[L_KIT_FULL], b0 + STEP * 8, 0.8f); kick(F[L_KIT_FULL], b0 + STEP * 10, 0.5f);
        snare(F[L_KIT_FULL], b0 + STEP * 4, 0.45f); snare(F[L_KIT_FULL], b0 + STEP * 12, 0.45f);
        hat(F[L_KIT_FULL], b0 + STEP * 14, 0.10f, 1);
        if (bar == 7 || bar == 15) for (int s = 12; s < 16; s++) snare(F[L_KIT_FULL], b0 + STEP * s, 0.2f + 0.07f * (s - 12));
        /* PWM pad: the chord held under the bar */
        for (int k = 0; k < 3; k++) chip(F[L_MARIMBA], b0 + k * 37, BAR - 400, tones[k] + 12, 0.045f, 0.18 + 0.1 * k, 1.5, 0.75, 0.08, 0);
        /* tension riser into every second bar */
        if (bar & 1) riser(F[L_TENSION], b0 + STEP * 8, STEP * 8, 0.35f);
        /* sneak: bleeps and tick-tock over the bass */
        chip(F[L_SNEAK], b0, STEP, c->root + 36, 0.12f, 0.25, 22, 0.0, 0, 0);
        chip(F[L_SNEAK], b0 + STEP * 6, STEP, c->root + 36 + c->third, 0.09f, 0.25, 22, 0.0, 0, 0);
        chip(F[L_SNEAK], b0 + STEP * 10, STEP, c->root + 43, 0.10f, 0.25, 22, 0.0, 0, 0);
        for (int s = 0; s < 16; s += 4) hat(F[L_SNEAK], b0 + STEP * s, (s & 4) ? 0.12f : 0.18f, 0);
    }
    /* lead: 25% pulse, vibrato, slides between close notes */
    float *lead = (float *)calloc((size_t)NS, sizeof(float));
    if (lead) {
        int prev = 0;
        for (size_t i = 0; i < sizeof MEL / sizeof MEL[0]; i++) {
            int slide = prev && abs(MEL[i].m - prev) <= 4 ? prev : 0;
            chip(lead, (long)MEL[i].bar * BAR + (long)MEL[i].step * STEP, MEL[i].len * STEP - 60, MEL[i].m, 0.16f, 0.25, 3, 0.55, 0.22, slide);
            prev = MEL[i].m;
        }
        /* tracker echo: 3/16 delay, two repeats */
        for (int i = 0; i < NS; i++) {
            float v = lead[i];
            F[L_GLOCK][i] += v;
            addw(F[L_GLOCK], i + 3 * STEP, v * 0.38f);
            addw(F[L_GLOCK], i + 6 * STEP, v * 0.16f);
        }
        free(lead);
    }
}

/* stingers: short chip cues rendered once into mono buffers */
static float *g_sb; static int g_sbn;
static float *sbuf(int st, double secs) { STGN[st] = (int)(SR * secs); STG[st] = (float *)calloc((size_t)STGN[st], sizeof(float)); g_sb = STG[st]; g_sbn = STGN[st]; return g_sb; }
static void sput(int i, float v) { if (i >= 0 && i < g_sbn) g_sb[i] += v; }
/* pulse note straight into the stinger buffer */
static void snote(long t0, double secs, double m, double m_end, float g, double duty, double dec) {
    int n = (int)(SR * secs); double ph = 0;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR, mm = m + (m_end - m) * (double)i / n;
        double env = (tt < 0.003 ? tt / 0.003 : exp(-tt * dec)) * (i > n - 200 ? (n - i) / 200.0 : 1.0);
        ph += hz(mm) / SR; sput((int)(t0 + i), (float)(pulse(ph, duty) * env * g));
    }
}
static void snoise(long t0, double secs, float g, double dec) {
    int n = (int)(SR * secs);
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; sput((int)(t0 + i), (float)(nz() * exp(-tt * dec) * g)); }
}
static void render_stingers(void) {
    /* LINK: a fast upward arp sweep + sparkle, the classic "cracked!" moment */
    sbuf(ST_LINK, 1.4);
    static const int UP[] = { 69, 72, 76, 81, 84, 88, 93, 96 };
    for (int i = 0; i < 8; i++) snote((long)i * SR / 22, 0.22, UP[i], UP[i], 0.32f, 0.25, 9);
    snote(SR * 8 / 22, 0.7, 93, 93, 0.25f, 0.125, 4);
    snoise(0, 0.25, 0.18f, 18);
    /* CUT: power-down dive */
    sbuf(ST_CUT, 1.0);
    snote(0, 0.75, 84, 36, 0.35f, 0.5, 2.5);
    snote(SR / 20, 0.6, 79, 31, 0.18f, 0.25, 3);
    /* OK: two bleeps an octave apart */
    sbuf(ST_OK, 0.5);
    snote(0, 0.09, 88, 88, 0.35f, 0.25, 10); snote(SR / 10, 0.28, 100, 100, 0.35f, 0.25, 9);
    /* SWAP: blip-blop, two notes trading places */
    sbuf(ST_SWAP, 0.5);
    snote(0, 0.07, 81, 81, 0.3f, 0.5, 12); snote(SR / 14, 0.07, 88, 88, 0.3f, 0.5, 12);
    snote(SR / 7, 0.07, 88, 88, 0.28f, 0.25, 12); snote(SR * 3 / 14, 0.12, 81, 81, 0.28f, 0.25, 10);
    /* FAIL: buzzy "access denied" drop */
    sbuf(ST_FAIL, 1.1);
    snote(0, 0.18, 57, 56, 0.4f, 0.125, 2); snote(SR / 5, 0.18, 55, 54, 0.4f, 0.125, 2); snote(SR * 2 / 5, 0.6, 52, 45, 0.42f, 0.125, 2.5);
    snoise(SR * 2 / 5, 0.3, 0.12f, 9);
    /* FEED: a low hit + noise when a write starts */
    sbuf(ST_FEED, 0.8);
    snote(0, 0.5, 45, 33, 0.45f, 0.5, 5); snoise(0, 0.35, 0.2f, 12);
    snote(SR / 40, 0.3, 81, 81, 0.15f, 0.25, 12);
    /* key-test bleep: one 25% pulse note at A5, repitched by the mixer */
    NOTEN = SR / 2; NOTE = (float *)calloc((size_t)NOTEN, sizeof(float));
    g_sb = NOTE; g_sbn = NOTEN; snote(0, 0.45, NOTE_MIDI, NOTE_MIDI, 0.5f, 0.25, 7);
    /* cues sit just under a full band hit; key notes a bit lower */
    for (int s = 0; s < ST_COUNT; s++) { float pk = 1e-6f; for (int i = 0; i < STGN[s]; i++) if (fabsf(STG[s][i]) > pk) pk = fabsf(STG[s][i]);
        for (int i = 0; i < STGN[s]; i++) STG[s][i] *= 0.55f / pk; }
    { float pk = 1e-6f; for (int i = 0; i < NOTEN; i++) if (fabsf(NOTE[i]) > pk) pk = fabsf(NOTE[i]); for (int i = 0; i < NOTEN; i++) NOTE[i] *= 0.42f / pk; }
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
    static const int PENT[5] = { 0, 3, 5, 7, 10 };
    if (idx < 0) idx = -idx;
    idx %= 15;
    int midi = 69 + 12 * (idx / 5) + PENT[idx % 5];          /* A minor pentatonic: always fits the tune */
    start_voice(NOTE, NOTEN, pow(2.0, (midi - NOTE_MIDI) / 12.0), 1.0f, ((idx % 5) - 2) * 0.15f);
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
