/* music.c - CHUM's adaptive score and interface sounds (v1.8, written from scratch).
 *
 * "Depth Charge": an original D-major keygen tune at 136 BPM. SID-style resonant filtered bass with accents and
 * slides, tracker 0xy chord arpeggios, a PWM lead with vibrato and tracker echo, a slow PWM string pad, FM bells,
 * a sonar ping that answers itself, and chip drums. Rendered once at startup into LAYERS, mixed live.
 *
 * The mix mirrors the screen:
 *   OFFLINE (blue, starfield)    dry intro: bass, chords, hats, lead
 *   LINKED  (teal, underwater)   full band + strings + sonar; the whole mix goes underwater
 *                                (sweeping low-pass, chorus wobble, bubbles)
 *   FEEDING (red, blood)         the chip band drops out for a djent / math-rock riff: drop-D palm-muted
 *                                chugs grouped in 7s against 4/4 with the kick locked to every chug, half-time
 *                                snare, china, a tapped arpeggio in 5s on top, and a stop-start break every
 *                                4 bars; saturation + a throb locked to the red pulse
 *   SNEAK   (REMAP tab)          bass, bells and sonar only - tiptoe
 *   TEST    (TEST tab)           a quiet bed; key presses play notes
 *   muffle                       window inactive or a prompt open
 * A rare stutter follows the logo's biggest glitch bursts. The GUI reads beat + per-layer meters
 * (chum_music_meters) to drive the backdrop. Everything is synthesised in code: no samples, no files.
 */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "music.h"

#define SR     22050
#define BPM    136
#define BARS   16
#define STEP   (SR * 60 / BPM / 4)          /* one tracker row = a 16th note */
#define BAR    (STEP * 16)
#define NS     (BAR * BARS)
#define TICK   (SR / 50)                    /* 50 Hz tracker tick */
#define PI2    6.283185307179586
#define MUSIC_VOLUME 0.25f
#define LATENCY 2048
#define FEED_PEAK 0.80f                     /* the djent layer's own peak, tuned against the rest of the score */                        /* frames queued in waveOut: meters/beat are reported this far back */

enum { L_BASS, L_HATS, L_DRUMS, L_CHORDS, L_PAD, L_LEAD, L_FEED, L_SONAR, NL };
static const float PAN[NL] = { 0.0f, 0.25f, 0.0f, -0.28f, 0.18f, -0.08f, 0.0f, 0.38f };
static const float MIXTAB[MS_COUNT][NL] = {
    /*            bass   hats   drums  chords pad    lead   feed   sonar */
    /* OFFLINE */ { 1.00f, 0.75f, 0.45f, 0.80f, 0.00f, 0.80f, 0.00f, 0.00f },
    /* LINKED  */ { 1.00f, 0.45f, 1.00f, 0.60f, 0.65f, 1.00f, 0.00f, 0.55f },
    /* FEEDING */ { 0.00f, 0.00f, 0.00f, 0.00f, 0.30f, 0.35f, 1.00f, 0.00f },
    /* SNEAK   */ { 0.65f, 0.40f, 0.00f, 0.00f, 0.40f, 0.00f, 0.00f, 1.00f },
    /* TEST    */ { 0.50f, 0.35f, 0.00f, 0.25f, 0.40f, 0.00f, 0.00f, 0.35f },
};

static int16_t *LAY[NL];
static float *SND[SND_COUNT]; static int SNDN[SND_COUNT];
static float *BLOOP; static int BLOOPN;
#define NOTE_MIDI 81                         /* key-test pluck rendered at A5 */
static volatile int g_ready = 0;

/* ------------------------------------------------------------------ helpers */
static double hz(double m) { return 440.0 * pow(2.0, (m - 69.0) / 12.0); }
static uint32_t g_rng = 0x2545F491u;
static float nz(void) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return (float)((g_rng >> 8) & 0xFFFF) / 32768.0f - 1.0f; }
static float rnd01(void) { return 0.5f + 0.5f * nz(); }
static void addw(float *b, long i, float v) { b[((i % NS) + NS) % NS] += v; }
static double pulse(double ph, double duty) { return fmod(ph, 1.0) < duty ? 1.0 : -1.0; }
static double saw(double ph) { return 2.0 * fmod(ph, 1.0) - 1.0; }

/* Chamberlin state-variable filter, low-pass out, stable below ~SR/6 */
typedef struct { double low, band; } svf;
static double svf_lp(svf *s, double x, double fc, double q) {
    if (fc > 3200) fc = 3200;
    double f = 2.0 * sin(3.14159265 * fc / SR);
    s->low += f * s->band; double high = x - s->low - q * s->band; s->band += f * high;
    return s->low;
}

/* ------------------------------------------------------------------ instruments */
/* SID-style bass: saw+pulse through a resonant low-pass with an accent envelope; slide = glide from previous note */
static void sid_bass(float *b, long t0, int len, double m, double from, float g, double accent, double res, svf *f) {
    int n = len + SR / 60; double ph = 0;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR, mm = from > 0 && tt < 0.035 ? from + (m - from) * tt / 0.035 : m;
        double env = (tt < 0.003 ? tt / 0.003 : 1.0) * (i > len ? exp(-(i - len) / (SR * 0.008)) : 1.0);
        ph += hz(mm) / SR;
        double x = 0.6 * saw(ph) + 0.4 * pulse(ph, 0.3);
        double fc = 180 + (500 + 2200 * accent) * exp(-tt * (9 - 4 * accent));
        addw(b, t0 + i, (float)(svf_lp(f, x, fc, res) * env * g));
    }
}
static void pulse_note(float *b, long t0, int len, double m, float g, double duty, double dec, double sus, double vib, double slide_from, double pwm) {
    int n = len + SR / 30; double ph = 0;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR;
        double env = (tt < 0.004 ? tt / 0.004 : sus + (1 - sus) * exp(-tt * dec));
        if (i > len) env *= exp(-(i - len) / (SR * 0.014));
        double mm = m + (vib > 0 && tt > 0.16 ? vib * sin(PI2 * 5.6 * tt) * fmin(1.0, (tt - 0.16) / 0.2) : 0);
        if (slide_from > 0 && tt < 0.05) mm = slide_from + (m - slide_from) * tt / 0.05;
        ph += hz(mm) / SR;
        addw(b, t0 + i, (float)(pulse(ph, duty + pwm * sin(PI2 * 1.3 * tt)) * env * g));
    }
}
static void fm_bell(float *b, long t0, double m, float g, double secs) {
    double f = hz(m); int n = (int)(SR * secs);
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR, idx = 2.2 * exp(-tt * 6);
        addw(b, t0 + i, (float)(sin(PI2 * f * tt + idx * sin(PI2 * f * 3.5 * tt)) * exp(-tt * 3.2) * g));
    }
}
static void ping(float *b, long t0, double m, float g) {           /* sonar: pure tone, long tail, two echoes */
    double f = hz(m); int n = SR * 2;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR, e = (tt < 0.004 ? tt / 0.004 : 1.0) * exp(-tt * 2.6);
        float v = (float)(sin(PI2 * f * tt) * e * g);
        addw(b, t0 + i, v); addw(b, t0 + i + STEP * 3, v * 0.35f); addw(b, t0 + i + STEP * 6, v * 0.14f);
    }
}
static void kick(float *b, long t0, float g) {
    int n = SR / 5; double ph = 0;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; ph += (44 + 150 * exp(-tt * 32)) / SR;
        addw(b, t0 + i, (float)((sin(PI2 * ph) * exp(-tt * 10) + (i < 60 ? 0.5 * nz() : 0)) * g)); }
}
static void snare(float *b, long t0, float g) {
    int n = SR / 6; double ph = 0;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; ph += (260 - 90 * tt) / SR;
        addw(b, t0 + i, (float)((nz() * exp(-tt * 16) * 0.85 + 0.45 * pulse(ph, 0.5) * exp(-tt * 45)) * g)); }
}
static void hat(float *b, long t0, float g, int open) {          /* metallic: six detuned squares, high-passed */
    static const double FR[6] = { 2050, 3150, 4310, 5170, 6430, 7210 };
    int n = open ? SR / 4 : SR / 30; double prev = 0;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR, v = 0;
        for (int k = 0; k < 6; k++) v += pulse(FR[k] * tt, 0.5);
        double hp = v - prev; prev = v;
        addw(b, t0 + i, (float)(hp * 0.08 * exp(-tt * (open ? 9 : 75)) * g));
    }
}

/* ------------------------------------------------------------------ "Depth Charge" (original) */
typedef struct { int root; int t[3]; } chord;
static const chord D_ = { 38, {62,66,69} }, A_ = { 33, {61,64,69} }, Bm = { 35, {62,66,71} }, G_ = { 31, {62,67,71} }, Em = { 40, {64,67,71} };
static const chord *PROG[BARS] = { &D_, &A_, &Bm, &G_, &D_, &A_, &G_, &A_,   &Bm, &G_, &D_, &A_, &Bm, &G_, &Em, &A_ };
typedef struct { int bar, st, len, n; } note;
static const note MEL[] = {
    {0,0,4,81},{0,4,2,78},{0,6,2,81},{0,8,4,86},{0,12,4,85},
    {1,0,6,83},{1,6,2,81},{1,8,4,76},{1,12,4,78},
    {2,0,3,78},{2,3,3,81},{2,6,2,83},{2,8,6,86},{2,14,2,88},
    {3,0,4,86},{3,4,4,83},{3,8,8,79},
    {4,0,2,74},{4,2,2,78},{4,4,2,81},{4,6,2,86},{4,8,4,90},{4,12,4,88},
    {5,0,4,85},{5,4,4,81},{5,8,4,88},{5,12,4,85},
    {6,0,6,83},{6,6,2,86},{6,8,4,91},{6,12,4,90},
    {7,0,8,88},{7,8,8,85},
    {8,0,4,86},{8,4,2,85},{8,6,2,83},{8,8,8,78},
    {9,0,4,83},{9,4,2,81},{9,6,2,79},{9,8,8,74},
    {10,0,2,78},{10,2,2,81},{10,4,4,86},{10,8,2,85},{10,10,2,86},{10,12,4,90},
    {11,0,6,88},{11,6,2,85},{11,8,8,81},
    {12,0,3,83},{12,3,3,86},{12,6,2,90},{12,8,4,93},{12,12,4,90},
    {13,0,4,91},{13,4,4,86},{13,8,4,83},{13,12,4,79},
    {14,0,4,79},{14,4,4,83},{14,8,4,88},{14,12,4,91},
    {15,0,8,90},{15,8,4,88},{15,12,4,85},
};

/* ------------------------------------------------------------------ feeding: djent / math rock */
/* Karplus-Strong string: a noise burst in a delay line that averages itself; damp < 1 = palm mute */
static void ks_note(float *b, long t0, int len, double m, float g, double damp, float bright) {
    double f = hz(m); int N = (int)(SR / f + 0.5); if (N < 2) N = 2;
    float *d = (float *)calloc((size_t)N, sizeof(float)); if (!d) return;
    float lp = 0; for (int i = 0; i < N; i++) { lp += (nz() - lp) * bright; d[i] = lp; }
    int idx = 0, n = len + SR / 60;
    for (int i = 0; i < n; i++) {
        int nx = idx + 1 == N ? 0 : idx + 1;
        float y = d[idx];
        d[idx] = (float)(0.5 * (d[idx] + d[nx]) * damp);
        double env = i < len ? 1.0 : exp(-(i - len) / (SR * 0.004));     /* tight gate: djent stops dead */
        addw(b, t0 + i, (float)(y * env * g));
        idx = nx;
    }
    free(d);
}
static void power_chord(float *b, long t0, int len, double root, float g, int mute) {
    double damp = mute ? 0.955 : 0.9965;
    float br = mute ? 0.45f : 0.8f;
    ks_note(b, t0, len, root, g, damp, br);
    ks_note(b, t0 + SR / 400, len, root + 7, g * 0.8f, damp, br);
    if (!mute) ks_note(b, t0 + SR / 200, len, root + 12, g * 0.6f, damp, br);
}
static void kick_djent(float *b, long t0, float g) {        /* tight, clicky: the beater is the point */
    int n = SR / 7; double ph = 0;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; ph += (52 + 140 * exp(-tt * 45)) / SR;
        double click = i < SR / 600 ? nz() * 0.9 + sin(PI2 * 3200 * tt) * 0.6 : 0;
        addw(b, t0 + i, (float)((sin(PI2 * ph) * exp(-tt * 16) + click) * g)); }
}
static void china(float *b, long t0, float g) {
    int n = SR / 2; double prev = 0;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR, v = nz() * (1.0 + 0.6 * pulse(tt * 437.0, 0.5) * pulse(tt * 1210.0, 0.5));
        double hp = v - prev; prev = v;
        addw(b, t0 + i, (float)(hp * exp(-tt * 7.5) * g)); }
}
static void tap(float *b, long t0, int len, double m, float g) {   /* tapped note: bright pluck, a touch of chorus */
    ks_note(b, t0, len, m, g, 0.9985, 0.95f);
    ks_note(b, t0 + 37, len, m + 0.08, g * 0.5f, 0.9985, 0.95f);
}
/* the riff. A 4-bar phrase is 64 sixteenths: eight groups of 7 (chord - . chug chug . chug .) against the 4/4
 * snare, then an 8-step stop-start break where only the tapping, kick and snare hit together. */
static void render_feed(float *out) {
    float *gtr = (float *)calloc((size_t)NS, sizeof(float)), *dr = (float *)calloc((size_t)NS, sizeof(float)), *tp = (float *)calloc((size_t)NS, sizeof(float));
    if (!gtr || !dr || !tp) { free(gtr); free(dr); free(tp); return; }
    static const int GRP[7] = { 2, 0, 1, 1, 0, 1, 0 };        /* 2 = open power chord, 1 = palm-muted chug */
    for (int step = 0; step < BARS * 16; step++) {
        int bar = step / 16, ph = step % 64, s = step % 16;
        long t = (long)step * STEP;
        const chord *c = PROG[bar];
        int root = c->root; while (root < 38) root += 12; while (root > 49) root -= 12;   /* drop-D guitar range */
        if (ph < 56) {
            int g7 = ph % 7, kind = GRP[g7];
            if (kind) {
                int len = kind == 2 ? STEP * 2 - 120 : STEP * 7 / 10;
                double note = kind == 2 ? root : 38;               /* chords on the progression, chugs on open low D */
                if (kind == 1 && (ph / 7) % 4 == 3 && g7 == 5) note = 39;  /* a chromatic grind every 4th group */
                power_chord(gtr, t, len, note, kind == 2 ? 0.26f : 0.34f, kind == 1);
                kick_djent(dr, t, kind == 2 ? 0.9f : 0.7f);
            }
            if (s == 8) snare(dr, t, 0.75f);                       /* half-time backbeat */
            if (s % 8 == 0) china(dr, t, s == 0 ? 0.16f : 0.1f);
            else if (s % 4 == 0) hat(dr, t, 0.9f, 0);
        } else {
            int k = ph - 56;                                       /* the break: 8 sixteenths */
            if (k == 0 || k == 3 || k == 6) { kick_djent(dr, t, 1.0f); snare(dr, t, 0.6f); china(dr, t, 0.12f); power_chord(gtr, t, STEP - 200, root, 0.3f, 0); }
        }
        /* tapping in groups of 5 over the chord tones; louder and falling in the break */
        static const int PAT[5] = { 0, 1, 2, 3, 1 };
        int tones[4] = { c->t[0] + 12, c->t[1] + 12, c->t[2] + 12, c->t[0] + 24 };
        int nidx = ph < 56 ? PAT[step % 5] : 3 - (ph - 56) % 4;
        tap(tp, t, STEP - 60, tones[nidx], ph < 56 ? 0.10f : 0.17f);
    }
    /* amp: tighten the lows, drive hard, cabinet roll-off. Two passes so the loop seam has warm filter state. */
    float hp1 = 0, hx = 0, lp1 = 0, lp2 = 0, hp2 = 0, hx2 = 0;
    const float aHP = 1.0f - expf(-(float)PI2 * 140.0f / SR), aLP = 1.0f - expf(-(float)PI2 * 3600.0f / SR), aHP2 = 1.0f - expf(-(float)PI2 * 60.0f / SR);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < NS; i++) {
            float x = gtr[i];
            hp1 += (x - hp1) * aHP; float tight = x - hp1;               /* pre-drive high-pass: no flub */
            float y = tanhf(tight * 22.0f);
            lp1 += (y - lp1) * aLP; lp2 += (lp1 - lp2) * aLP;
            hp2 += (lp2 - hp2) * aHP2; float o = lp2 - hp2;
            (void)hx; (void)hx2;
            if (pass) gtr[i] = o;
        }
    /* bass guitar under the chugs: the same notes an octave down, clean-ish */
    svf bf = { 0, 0 };
    for (int step = 0; step < BARS * 16; step++) {
        int ph = step % 64; if (ph >= 56 && (ph - 56) % 3) continue;
        int g7 = ph % 7; if (ph < 56 && !GRP[g7]) continue;
        const chord *c = PROG[step / 16]; int root = c->root; while (root < 26) root += 12; while (root > 37) root -= 12;
        sid_bass(gtr, (long)step * STEP, STEP * 7 / 10, ph < 56 && GRP[g7] == 1 ? 26 : root, 0, 0.16f, 0.2, 0.1, &bf);
    }
    for (int i = 0; i < NS; i++) out[i] += gtr[i] * 0.55f + dr[i] * 0.55f + tp[i];
    free(gtr); free(dr); free(tp);
}

static void render_layers(float **F) {
    /* bass rows: octave offset, accent (0..1), slide-from-previous */
    static const struct { int o; float acc; int slide; } BR[16] = {
        {0,1,0},{12,0,0},{0,.4f,0},{0,0,1},{12,.8f,0},{0,0,0},{7,.5f,1},{0,0,0},
        {0,1,0},{12,0,0},{0,.4f,0},{12,.3f,1},{0,.8f,0},{7,0,0},{12,.6f,1},{10,.2f,1} };
    svf bf = { 0, 0 };
    for (int bar = 0; bar < BARS; bar++) {
        const chord *c = PROG[bar];
        long b0 = (long)bar * BAR;
        double prev = 0;
        for (int s = 0; s < 16; s++) {
            long t = b0 + (long)s * STEP;
            double m = c->root + 12 + BR[s].o;
            sid_bass(F[L_BASS], t, STEP * 8 / 10, m, BR[s].slide ? prev : 0, 0.22f, BR[s].acc, 0.55, &bf);
            prev = m;
            hat(F[L_HATS], t, (s & 1) ? 0.35f : ((s & 2) ? 0.9f : 0.55f), 0);
        }
        /* tracker 0xy chord arpeggio: two stabs per bar, held, cycling every tick */
        for (int half = 0; half < 2; half++) {
            long t = b0 + (long)half * STEP * 8 + (half ? 0 : 0);
            int len = STEP * 6;
            for (int k = 0; k * TICK < len; k++) {
                int l = TICK; if (k * TICK + l > len) l = len - k * TICK;
                float g = 0.075f * (float)exp(-(double)k * TICK / (SR * 0.55));
                pulse_note(F[L_CHORDS], t + k * TICK, l, c->t[k % 3] + 12, g, 0.25, 0, 1, 0, 0, 0);
            }
            /* offbeat echo stab */
            for (int k = 0; k * TICK < STEP * 2; k++) pulse_note(F[L_CHORDS], t + STEP * 6 + k * TICK, TICK, c->t[k % 3] + 24, 0.03f, 0.125, 0, 1, 0, 0, 0);
        }
        kick(F[L_DRUMS], b0, 0.85f); kick(F[L_DRUMS], b0 + STEP * 6, 0.4f); kick(F[L_DRUMS], b0 + STEP * 8, 0.8f); kick(F[L_DRUMS], b0 + STEP * 11, 0.45f);
        snare(F[L_DRUMS], b0 + STEP * 4, 0.42f); snare(F[L_DRUMS], b0 + STEP * 12, 0.42f);
        hat(F[L_DRUMS], b0 + STEP * 14, 0.7f, 1);
        if (bar == 7 || bar == 15) for (int s = 12; s < 16; s++) snare(F[L_DRUMS], b0 + STEP * s, 0.15f + 0.06f * (s - 12));
        /* strings: slow PWM pad */
        for (int k = 0; k < 3; k++) pulse_note(F[L_PAD], b0 + k * 53, BAR - 300, c->t[k], 0.04f, 0.3, 0.8, 0.85, 0.06, 0, 0.18);
        /* sonar + bells */
        if (!(bar & 1)) ping(F[L_SONAR], b0, 88, 0.22f);
        fm_bell(F[L_SONAR], b0 + STEP * 6, c->t[2] + 24, 0.08f, 0.9);
        fm_bell(F[L_SONAR], b0 + STEP * 14, c->t[1] + 24, 0.06f, 0.9);
    }
    render_feed(F[L_FEED]);
    /* lead: 25% pulse with PWM, vibrato, slides; tracker echo at 3/16 */
    float *lead = (float *)calloc((size_t)NS, sizeof(float));
    if (lead) {
        int prev = 0;
        for (size_t i = 0; i < sizeof MEL / sizeof MEL[0]; i++) {
            int slide = prev && abs(MEL[i].n - prev) <= 3 ? prev : 0;
            pulse_note(lead, (long)MEL[i].bar * BAR + (long)MEL[i].st * STEP, MEL[i].len * STEP - 70, MEL[i].n, 0.15f, 0.22, 2.6, 0.6, 0.2, slide, 0.08);
            prev = MEL[i].n;
        }
        for (int i = 0; i < NS; i++) {
            float v = lead[i];
            F[L_LEAD][i] += v; addw(F[L_LEAD], i + 3 * STEP, v * 0.34f); addw(F[L_LEAD], i + 6 * STEP, v * 0.13f);
        }
        free(lead);
    }
}

/* ------------------------------------------------------------------ cues + interface sounds */
static float *g_sb; static int g_sbn;
static void sbuf(int id, double secs) { SNDN[id] = (int)(SR * secs); SND[id] = (float *)calloc((size_t)SNDN[id], sizeof(float)); g_sb = SND[id]; g_sbn = SNDN[id]; }
static void sput(long i, float v) { if (i >= 0 && i < g_sbn) g_sb[i] += v; }
/* wave: 0 sine, 1 square, 2 25% pulse, 3 triangle, 4 saw */
static double wav(int w, double ph) { double x = fmod(ph, 1.0); return w == 0 ? sin(PI2 * x) : w == 1 ? (x < 0.5 ? 1 : -1) : w == 2 ? (x < 0.25 ? 1 : -1) : w == 3 ? (x < 0.5 ? 4 * x - 1 : 3 - 4 * x) : 2 * x - 1; }
static void tn(double t0s, double secs, double m, double m2, float g, int w, double dec) {
    long t0 = (long)(t0s * SR); int n = (int)(SR * secs); double ph = 0;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR, mm = m + (m2 - m) * (double)i / n;
        double env = (tt < 0.002 ? tt / 0.002 : exp(-tt * dec)) * (i > n - 120 ? (n - i) / 120.0 : 1.0);
        ph += hz(mm) / SR; sput(t0 + i, (float)(wav(w, ph) * env * g));
    }
}
static void nse(double t0s, double secs, float g, double dec, double c0, double c1) {
    long t0 = (long)(t0s * SR); int n = (int)(SR * secs); float lp = 0;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR, a = c0 + (c1 - c0) * (double)i / n; lp += (nz() - lp) * (float)a;
        sput(t0 + i, (float)(lp * exp(-tt * dec) * g * (i > n - 120 ? (n - i) / 120.0 : 1.0)));
    }
}
static void blp(double t0s, double m, float g) { tn(t0s, 0.06, m, m + 16, g, 0, 34); }
static void render_sounds(void) {
    /* cues */
    sbuf(SND_LINK, 1.7);                    /* splash, bubbles, a descending sonar sweep, then the hook: D-F#-A-D */
    nse(0, 0.5, 0.9f, 6, 0.85, 0.04);
    for (int i = 0; i < 10; i++) blp(0.06 + i * 0.04 + 0.02 * rnd01(), 58 + rnd01() * 20, 0.33f);
    tn(0.25, 0.5, 100, 86, 0.22f, 0, 4);
    tn(0.55, 0.12, 74, 74, 0.3f, 2, 8); tn(0.67, 0.12, 78, 78, 0.3f, 2, 8); tn(0.79, 0.12, 81, 81, 0.3f, 2, 8); tn(0.91, 0.6, 86, 86, 0.32f, 2, 3);
    sbuf(SND_CUT, 1.2);                     /* the line snaps: a twang, a dive, the water drains */
    tn(0, 0.25, 86, 74, 0.35f, 4, 9); tn(0.1, 0.9, 74, 26, 0.32f, 1, 2.4);
    for (int i = 0; i < 7; i++) blp(0.25 + i * 0.08, 72 - i * 4, 0.22f);
    nse(0.2, 0.8, 0.28f, 2.5, 0.02, 0.25);
    sbuf(SND_OK, 0.55);  tn(0, 0.08, 86, 86, 0.32f, 2, 12); tn(0.09, 0.08, 90, 90, 0.32f, 2, 12); tn(0.18, 0.32, 93, 93, 0.34f, 2, 7);
    sbuf(SND_SWAP, 0.5); tn(0, 0.12, 74, 86, 0.3f, 3, 8); tn(0.12, 0.12, 86, 74, 0.3f, 3, 8); tn(0.26, 0.12, 81, 81, 0.25f, 2, 14);
    sbuf(SND_FAIL, 1.0); tn(0, 0.14, 50, 50, 0.4f, 1, 3); tn(0.16, 0.14, 49, 49, 0.4f, 1, 3); tn(0.32, 0.55, 48, 40, 0.42f, 4, 2.5);
    nse(0.32, 0.25, 0.25f, 10, 0.5, 0.1);
    sbuf(SND_FEED, 0.8);                    /* the bite: jaws snap, thud, crunch */
    nse(0, 0.04, 1.0f, 80, 0.95, 0.95); tn(0.005, 0.4, 43, 28, 0.55f, 0, 7); nse(0.05, 0.3, 0.55f, 12, 0.6, 0.15);
    nse(0.12, 0.04, 0.6f, 80, 0.9, 0.9);
    sbuf(SND_NOTE, 0.5); tn(0, 0.5, NOTE_MIDI, NOTE_MIDI, 0.45f, 2, 6); tn(0, 0.5, NOTE_MIDI + 12, NOTE_MIDI + 12, 0.12f, 0, 9);
    /* interface - every button */
    sbuf(SND_CLICK, 0.05);  tn(0, 0.045, 86, 80, 0.3f, 1, 70);
    sbuf(SND_TAB, 0.14);    tn(0, 0.04, 81, 81, 0.28f, 2, 30); tn(0.045, 0.09, 88, 88, 0.28f, 2, 25);
    sbuf(SND_ON, 0.15);     tn(0, 0.05, 74, 74, 0.3f, 1, 30); tn(0.05, 0.09, 86, 86, 0.3f, 1, 22);
    sbuf(SND_OFF, 0.15);    tn(0, 0.05, 86, 86, 0.28f, 1, 30); tn(0.05, 0.09, 74, 74, 0.28f, 1, 22);
    sbuf(SND_STEP, 0.06);   tn(0, 0.05, 81, 81, 0.26f, 2, 45);
    sbuf(SND_SELECT, 0.05); tn(0, 0.04, 93, 93, 0.2f, 3, 80);
    sbuf(SND_PICK, 0.18);   tn(0, 0.15, 74, 86, 0.3f, 3, 14);
    sbuf(SND_DROP, 0.18);   tn(0, 0.15, 86, 74, 0.28f, 3, 14);
    sbuf(SND_INJECT, 0.55); tn(0, 0.5, 45, 93, 0.28f, 2, 1.2); nse(0, 0.5, 0.14f, 1.5, 0.03, 0.7); tn(0.48, 0.07, 98, 98, 0.25f, 1, 30);
    sbuf(SND_READ, 0.5);    for (int i = 0; i < 8; i++) tn(i * 0.05, 0.045, 86 - (i % 2) * 12 + i, 86 - (i % 2) * 12 + i, 0.2f, 1, 35);
    sbuf(SND_TRANSMIT, 0.6); for (int i = 0; i < 18; i++) { double m = 74 + (int)(rnd01() * 26); tn(i * 0.028, 0.025, m, m, 0.18f, 1, 8); }
    sbuf(SND_SNIFF, 1.8);   tn(0, 1.6, 93, 92.7, 0.5f, 0, 2.4); tn(0.42, 1.2, 93, 92.7, 0.18f, 0, 3.2); tn(0.84, 0.9, 93, 92.7, 0.07f, 0, 4);
    sbuf(SND_KILL, 0.4);    nse(0, 0.1, 0.9f, 28, 0.95, 0.95); tn(0, 0.32, 96, 40, 0.3f, 4, 8);
    sbuf(SND_BACKUP, 0.5);  tn(0, 0.07, 81, 81, 0.28f, 2, 20); tn(0.07, 0.07, 86, 86, 0.28f, 2, 20); tn(0.14, 0.3, 93, 93, 0.3f, 2, 8); tn(0.14, 0.3, 81, 81, 0.12f, 0, 6);
    sbuf(SND_RESTORE, 0.45); for (int i = 0; i < 7; i++) tn(i * 0.045, 0.045, 93 - i * 3, 90 - i * 3, 0.22f, 2, 25);
    sbuf(SND_CONNECT, 0.5); nse(0, 0.45, 0.5f, 4, 0.02, 0.85); tn(0, 0.45, 60, 84, 0.08f, 0, 3);
    sbuf(SND_PAGE, 0.16);   nse(0, 0.07, 0.35f, 45, 0.75, 0.75); tn(0.04, 0.09, 88, 88, 0.18f, 3, 30);
    sbuf(SND_WHOOSH, 0.35); nse(0, 0.33, 0.45f, 6, 0.75, 0.02);
    sbuf(SND_ALERT, 0.32);  tn(0, 0.09, 83, 83, 0.28f, 2, 14); tn(0.11, 0.16, 79, 79, 0.28f, 2, 12);
    sbuf(SND_MENU, 0.07);   tn(0, 0.06, 76, 88, 0.2f, 2, 40);
    BLOOPN = (int)(SR * 0.08); BLOOP = (float *)calloc((size_t)BLOOPN, sizeof(float)); g_sb = BLOOP; g_sbn = BLOOPN; blp(0, 64, 0.5f);
    for (int s = 0; s < SND_COUNT; s++) {
        float pk = 1e-6f; for (int i = 0; i < SNDN[s]; i++) if (fabsf(SND[s][i]) > pk) pk = fabsf(SND[s][i]);
        float target = s <= SND_FEED ? 0.55f : s == SND_NOTE ? 0.42f : s == SND_SNIFF ? 0.4f : 0.27f;
        for (int i = 0; i < SNDN[s]; i++) SND[s][i] *= target / pk;
    }
}

int chum_music_render(void) {
    if (g_ready) return 1;
    float *F[NL];
    for (int l = 0; l < NL; l++) { F[l] = (float *)calloc((size_t)NS, sizeof(float)); if (!F[l]) return 0; }
    render_layers(F);
    float peak = 1e-6f, fpk = 1e-6f;
    for (int i = 0; i < NS; i++) { float s = 0; for (int l = 0; l < NL; l++) if (l != L_FEED) s += fabsf(F[l][i]); if (s > peak) peak = s;
                                   if (fabsf(F[L_FEED][i]) > fpk) fpk = fabsf(F[L_FEED][i]); }
    float sc = 0.95f * 32767.0f / peak;
    for (int l = 0; l < NL; l++) {
        LAY[l] = (int16_t *)malloc((size_t)NS * sizeof(int16_t));
        if (!LAY[l]) return 0;
        float k = l == L_FEED ? FEED_PEAK * 32767.0f / fpk : sc;          /* the riff is normalised on its own */
        for (int i = 0; i < NS; i++) LAY[l][i] = (int16_t)lrintf(F[l][i] * k);
        free(F[l]);
    }
    render_sounds();
    g_ready = 1;
    return 1;
}

/* ------------------------------------------------------------------ real-time mixer */
typedef struct { const float *buf; int len; double ph, rate; float g, pl, pr; int on, dry; } voice;
#define NV 20
static voice g_v[NV];
static volatile int g_state = MS_OFFLINE, g_music_on = 1, g_sfx_on = 1, g_muffle = 0;
static volatile float g_water = 0, g_blood = 0;
static volatile int g_glitch_req = 0;
static int g_applied = MS_OFFLINE;
static float g_gain[NL] = { 1.0f, 0.75f, 0.45f, 0.8f, 0.0f, 0.8f, 0.0f, 0.0f };
static float g_master = 0, g_duck = 1, g_cut = 1, g_lpl = 0, g_lpr = 0;
static float g_w1l = 0, g_w1r = 0, g_w2l = 0, g_w2r = 0;
#define CHB 1024
static float g_chl[CHB], g_chr[CHB]; static int g_chp = 0;
#define RING 8192
static float g_rl[RING], g_rr[RING]; static int g_rp = 0;
static int g_gl_left = 0, g_gl_len = 1, g_gl_ofs = 0;
static long g_pos = 0, g_clock = 0;
static volatile float g_meter[NL], g_level = 0;                    /* for the GUI */
static volatile long g_vlock = 0;
static void vlock(void) { while (__sync_lock_test_and_set(&g_vlock, 1)) { } }
static void vunlock(void) { __sync_lock_release(&g_vlock); }

static void start_voice(const float *buf, int len, double rate, float g, float pan, int dry) {
    if (!g_ready || !buf) return;
    vlock();
    int slot = 0; double best = -1;
    for (int i = 0; i < NV; i++) { if (!g_v[i].on) { slot = i; best = -2; break; } if (g_v[i].ph > best) { best = g_v[i].ph; slot = i; } }
    voice *v = &g_v[slot];
    v->buf = buf; v->len = len; v->ph = 0; v->rate = rate; v->g = g; v->dry = dry;
    v->pl = pan <= 0 ? 1.0f : 1.0f - pan; v->pr = pan >= 0 ? 1.0f : 1.0f + pan; v->on = 1;
    vunlock();
}
void chum_music_state(int st) { if (st >= 0 && st < MS_COUNT) g_state = st; }
void chum_music_enable(int music, int sfx) { g_music_on = music; g_sfx_on = sfx; }
void chum_music_muffle(int on) { g_muffle = on; }
void chum_music_water(float w) { g_water = w < 0 ? 0 : w > 1 ? 1 : w; }
void chum_music_blood(float b) { g_blood = b < 0 ? 0 : b > 1 ? 1 : b; }
void chum_music_glitch(int ms, float power) { (void)power; if (g_music_on && !g_muffle) g_glitch_req = (ms > 160 ? 160 : ms) * SR / 1000; }
void chum_music_sfx(int s, int semis) {
    if (s < 0 || s >= SND_COUNT) return;
    int cue = s <= SND_FEED;
    if (cue ? !(g_music_on || g_sfx_on) : !g_sfx_on) return;
    start_voice(SND[s], SNDN[s], pow(2.0, semis / 12.0), 1.0f, 0.0f, 1);
    if (cue && g_music_on) g_duck = 0.55f;
}
void chum_music_sting(int s) { chum_music_sfx(s, 0); }
void chum_music_note(int idx) {
    if (!g_sfx_on && !g_music_on) return;
    static const int PENT[5] = { 0, 2, 4, 7, 9 };                     /* D major pentatonic: fits every chord here */
    if (idx < 0) idx = -idx;
    idx %= 15;
    int midi = 74 + 12 * (idx / 5) + PENT[idx % 5] - 12;
    start_voice(SND[SND_NOTE], SNDN[SND_NOTE], pow(2.0, (midi - NOTE_MIDI) / 12.0), 1.0f, ((idx % 5) - 2) * 0.15f, 1);
}
void chum_music_meters(float meters[8], float *level, float *beat_phase, int *beat) {
    long p = g_pos - LATENCY; if (p < 0) p += NS;
    long bt = p / (STEP * 4);
    if (meters) for (int l = 0; l < NL && l < 8; l++) meters[l] = g_meter[l];
    if (level) *level = g_level;
    if (beat_phase) *beat_phase = (float)(p % (STEP * 4)) / (STEP * 4);
    if (beat) *beat = (int)bt;
}

void chum_music_mix(int16_t *out, int frames) {
    if (!g_ready) { memset(out, 0, (size_t)frames * 4); return; }
    if (g_state != g_applied) {          /* layer changes land on the next beat */
        long beat = STEP * 4, into = g_pos % beat;
        if (into < frames || beat - into <= frames) {
            if (g_state == MS_FEEDING && g_applied != MS_FEEDING) chum_music_sfx(SND_FEED, 0);
            g_applied = g_state;
        }
    }
    if (g_glitch_req) { g_gl_left = g_glitch_req; g_glitch_req = 0; g_gl_len = STEP / 4; g_gl_ofs = 0; }
    const float *tg = MIXTAB[g_applied];
    float k = 1.0f - expf(-(float)frames / (0.45f * SR));
    float mt = g_music_on ? MUSIC_VOLUME * (g_muffle ? 0.55f : 1.0f) : 0.0f;
    float ct = g_muffle ? 0.10f : 1.0f;
    float w = g_water * (1.0f - g_blood * 0.6f), bl = g_blood;
    if (w > 0.05f && g_music_on && rnd01() < 1.2f * w * frames / SR) start_voice(BLOOP, BLOOPN, 0.7 + 0.9 * rnd01(), 0.32f * w, nz() * 0.8f, 0);
    float macc[NL] = { 0 }, lacc = 0;
    for (int i = 0; i < frames; i++) {
        if ((i & 63) == 0) {
            for (int l = 0; l < NL; l++) g_gain[l] += (tg[l] - g_gain[l]) * k * (64.0f / frames);
            g_master += (mt - g_master) * 0.02f; g_cut += (ct - g_cut) * 0.02f; g_duck += (1.0f - g_duck) * 0.006f;
        }
        g_clock++;
        float L = 0, R = 0;
        for (int l = 0; l < NL; l++) {
            float s = LAY[l][g_pos] * (1.0f / 32768.0f) * g_gain[l];
            if (l == L_FEED) s *= 1.0f - 0.15f * bl * (0.5f + 0.5f * sinf((float)(PI2 * 1.19 * g_clock / SR)));
            macc[l] += s * s;
            L += s * (PAN[l] <= 0 ? 1.0f : 1.0f - PAN[l]); R += s * (PAN[l] >= 0 ? 1.0f : 1.0f + PAN[l]);
        }
        if (bl > 0.01f) {
            float drive = 1.0f + 1.5f * bl;
            L = tanhf(L * drive) / drive * (1.0f + bl); R = tanhf(R * drive) / drive * (1.0f + bl);
            float q = 256.0f * (1.0f - 0.5f * bl) + 48.0f; L = roundf(L * q) / q; R = roundf(R * q) / q;
        }
        if (w > 0.01f) {
            float fc = 9000.0f + (900.0f + 1600.0f * (0.5f + 0.5f * sinf((float)(PI2 * 0.11 * g_clock / SR))) - 9000.0f) * w;
            float a = 1.0f - expf(-(float)PI2 * fc / SR);
            g_w1l += (L - g_w1l) * a; g_w2l += (g_w1l - g_w2l) * a; g_w1r += (R - g_w1r) * a; g_w2r += (g_w1r - g_w2r) * a;
            float dl = 90.0f + 45.0f * sinf((float)(PI2 * 0.45 * g_clock / SR)), dr = 90.0f + 45.0f * sinf((float)(PI2 * 0.45 * g_clock / SR + 1.6));
            g_chl[g_chp] = g_w2l; g_chr[g_chp] = g_w2r;
            float cl = g_chl[(g_chp - (int)dl + CHB) % CHB], cr = g_chr[(g_chp - (int)dr + CHB) % CHB];
            g_chp = (g_chp + 1) % CHB;
            L = L + (g_w2l * 0.85f + cl * 0.35f - L) * w; R = R + (g_w2r * 0.85f + cr * 0.35f - R) * w;
        }
        if (g_gl_left > 0) {                 /* rare stutter: a 64th-note slice, repeated, with a short fade */
            int idx = (g_rp - g_gl_len + (g_gl_ofs % g_gl_len) + RING) % RING;
            float f = g_gl_left < 200 ? g_gl_left / 200.0f : 1.0f;
            L = g_rl[idx] * f + L * (1 - f); R = g_rr[idx] * f + R * (1 - f); g_gl_ofs++; g_gl_left--;
        } else { g_rl[g_rp] = L; g_rr[g_rp] = R; g_rp = (g_rp + 1) % RING; }
        L *= g_duck * g_master * 1.04f; R *= g_duck * g_master * 1.04f;      /* this score sits lower than 1.7: lift it back to ~0.25 */
        lacc += L * L + R * R;
        vlock();
        for (int v = 0; v < NV; v++) {
            voice *vo = &g_v[v]; if (!vo->on) continue;
            int i0 = (int)vo->ph; if (i0 + 1 >= vo->len) { vo->on = 0; continue; }
            float fr = (float)(vo->ph - i0), s = (vo->buf[i0] * (1 - fr) + vo->buf[i0 + 1] * fr) * vo->g;
            float vg = vo->dry ? MUSIC_VOLUME : g_master;
            L += s * vo->pl * vg; R += s * vo->pr * vg; vo->ph += vo->rate;
        }
        vunlock();
        g_lpl += (L - g_lpl) * g_cut; g_lpr += (R - g_lpr) * g_cut;
        float ol = g_lpl * 1.45f, orr = g_lpr * 1.45f;
        ol = ol / (1.0f + fabsf(ol) * 0.25f); orr = orr / (1.0f + fabsf(orr) * 0.25f);
        int a_ = (int)lrintf(ol * 32767.0f), b_ = (int)lrintf(orr * 32767.0f);
        out[i * 2] = (int16_t)(a_ > 32767 ? 32767 : a_ < -32768 ? -32768 : a_);
        out[i * 2 + 1] = (int16_t)(b_ > 32767 ? 32767 : b_ < -32768 ? -32768 : b_);
        if (++g_pos >= NS) g_pos = 0;
    }
    /* meters: per-layer RMS (with the music level applied), smoothed for the GUI */
    float on = g_music_on ? 1.0f : 0.0f;
    for (int l = 0; l < NL; l++) { float r = sqrtf(macc[l] / frames) * 9.0f * on; g_meter[l] = r > g_meter[l] ? r : g_meter[l] * 0.82f + r * 0.18f; }
    g_level = g_level * 0.7f + sqrtf(lacc / (2 * frames)) * 0.3f;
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
