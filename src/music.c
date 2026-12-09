/* music.c - CHUM's adaptive score and interface sounds.
 *
 * The original CHUM melody (F major), arranged as an old-school tracker / keygen tune at 132 BPM: 25% pulse lead
 * with vibrato, slides and tracker echo; 50 Hz arpeggios; 12.5% pulse octave bass; PWM pad; chip bells; LFSR noise
 * drums. Rendered once at startup into LAYERS, mixed live. The mix mirrors what is on screen:
 *
 *   OFFLINE (blue, starfield)    dry, bright cracktro: bass, arps, light drums, lead
 *   LINKED  (teal, underwater)   full band, and the whole mix goes underwater: a slow sweeping low-pass, a
 *                                wobbling chorus, and bubbles that bloop up through it
 *   FEEDING (red, blood)         four-on-the-floor, riser, 32nd arps; the mix saturates and crushes and throbs
 *                                at the same rate the red tint pulses
 *   SNEAK   (REMAP tab)          bells and bass, tiptoeing
 *   TEST    (TEST tab)           a quiet bed; every key you press plays a bleep in key
 *   logo glitch bursts           the music stutters and bit-crushes for the length of the burst
 *   unfocused / prompt open      muffled and quieter
 *
 * Every button has a sound (chum_music_sfx). Everything is synthesised in code: no samples, no files.
 */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "music.h"

#define SR     22050
#define BPM    132
#define BARS   16
#define STEP   (SR * 60 / BPM / 4)          /* samples per 16th note (one tracker row) */
#define BAR    (STEP * 16)
#define NS     (BAR * BARS)
#define TICK   (SR / 50)                    /* 50 Hz tracker tick */
#define PI2    6.283185307179586
#define MUSIC_VOLUME 0.25f                   /* default playback level */

enum { L_BASS, L_HATS, L_DRUMS, L_ARPS, L_PAD, L_LEAD, L_FEED, L_BELLS, NL };
static const float PAN[NL] = { 0.0f, 0.22f, 0.0f, -0.30f, 0.20f, -0.10f, 0.0f, 0.35f };
static const float MIXTAB[MS_COUNT][NL] = {
    /*            bass   hats   drums  arps   pad    lead   feed   bells */
    /* OFFLINE */ { 1.00f, 0.80f, 0.50f, 0.85f, 0.00f, 0.80f, 0.00f, 0.00f },
    /* LINKED  */ { 1.00f, 0.45f, 1.00f, 0.65f, 0.60f, 1.00f, 0.00f, 0.40f },
    /* FEEDING */ { 1.00f, 0.35f, 1.00f, 0.50f, 0.40f, 0.55f, 1.00f, 0.00f },
    /* SNEAK   */ { 0.60f, 0.50f, 0.00f, 0.30f, 0.30f, 0.00f, 0.00f, 0.90f },
    /* TEST    */ { 0.50f, 0.40f, 0.00f, 0.25f, 0.35f, 0.00f, 0.00f, 0.30f },
};

static int16_t *LAY[NL];
static float *SND[SND_COUNT]; static int SNDN[SND_COUNT];
static float *BLOOP; static int BLOOPN;
#define NOTE_MIDI 77                         /* the key-test bleep is rendered at F5 */
static volatile int g_ready = 0;

/* ------------------------------------------------------------------ helpers */
static double hz(double midi) { return 440.0 * pow(2.0, (midi - 69.0) / 12.0); }
static uint32_t g_rng = 0x9E3779B9u;
static float nz(void) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return (float)((g_rng >> 8) & 0xFFFF) / 32768.0f - 1.0f; }
static float rnd01(void) { return 0.5f + 0.5f * nz(); }
static void addw(float *b, long i, float v) { b[((i % NS) + NS) % NS] += v; }      /* loop buffers wrap */
static double pulse(double ph, double duty) { return fmod(ph, 1.0) < duty ? 1.0 : -1.0; }

/* ------------------------------------------------------------------ chip instruments (into a looping layer) */
static void chip(float *b, long t0, int len, double m, float g, double duty, double dec, double sus, double vib, double slide_from) {
    int n = len + SR / 30; double ph = 0;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR;
        double env = (tt < 0.004 ? tt / 0.004 : sus + (1 - sus) * exp(-tt * dec));
        if (i > len) env *= exp(-(i - len) / (SR * 0.012));
        double mm = m + (vib > 0 && tt > 0.14 ? vib * sin(PI2 * 6.0 * tt) * fmin(1.0, (tt - 0.14) / 0.15) : 0);
        if (slide_from > 0 && tt < 0.045) mm = slide_from + (m - slide_from) * tt / 0.045;
        double d = duty + (duty < 0.5 ? 0.10 * sin(PI2 * 0.7 * tt) : 0);
        ph += hz(mm) / SR;
        addw(b, t0 + i, (float)(pulse(ph, d) * env * g));
    }
}
static void tri(float *b, long t0, int len, double m, float g) {
    double ph = 0, f = hz(m); int n = len + SR / 60;
    for (int i = 0; i < n; i++) {
        double env = i > len ? exp(-(i - len) / (SR * 0.01)) : 1.0, x = fmod(ph, 1.0);
        double v = floor((x < 0.5 ? 4 * x - 1 : 3 - 4 * x) * 8) / 8;
        ph += f / SR; addw(b, t0 + i, (float)(v * env * g));
    }
}
static void kick(float *b, long t0, float g) {
    double ph = 0; int n = SR / 6;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; ph += (48 + 200 * exp(-tt * 38)) / SR; addw(b, t0 + i, (float)(pulse(ph, 0.5) * exp(-tt * 14) * g * 0.8)); }
}
static void snare(float *b, long t0, float g) {
    double ph = 0; int n = SR / 7;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; ph += (230 - 60 * tt) / SR;
        addw(b, t0 + i, (float)((nz() * 0.9 * exp(-tt * 18) + 0.4 * pulse(ph, 0.5) * exp(-tt * 40)) * g)); }
}
static uint32_t g_lfsr = 1;
static float lfsr(void) { uint32_t bit = (g_lfsr ^ (g_lfsr >> 6)) & 1; g_lfsr = (g_lfsr >> 1) | (bit << 14); return (g_lfsr & 1) ? 1.0f : -1.0f; }
static void hat(float *b, long t0, float g, int open) {
    int n = open ? SR / 5 : SR / 28;
    for (int i = 0; i < n; i++) { double tt = (double)i / SR; float w = (i & 1) ? lfsr() : nz(); addw(b, t0 + i, (float)(w * exp(-tt * (open ? 11 : 70)) * g)); }
}
static void riser(float *b, long t0, int len, float g) {
    float lp = 0;
    for (int i = 0; i < len; i++) { double x = (double)i / len; float w = nz(); lp += (w - lp) * (float)(0.05 + 0.9 * x);
        addw(b, t0 + i, (float)((w - lp) * x * x * g)); }
}

/* ------------------------------------------------------------------ the tune: CHUM's original melody */
typedef struct { int t[3]; int root; } chord;
static const chord BB = { {58,62,65}, 46 }, CC = { {60,64,67}, 48 }, AM = { {57,60,64}, 45 }, DM = { {57,62,65}, 50 },
                   GM = { {55,58,62}, 43 }, FF = { {57,60,65}, 41 };
/* A = Bb C Am Dm | Gm C F F ; B = Bb C Am Dm | Gm C Dm Dm */
static const chord *PROG[BARS] = { &BB, &CC, &AM, &DM, &GM, &CC, &FF, &FF,  &BB, &CC, &AM, &DM, &GM, &CC, &DM, &DM };
typedef struct { int bar, st, len, n; } note;
static const note MEL_A[] = {
    {0,0,3,74},{0,3,1,72},{0,4,2,70},{0,6,2,72},{0,8,4,74},{0,12,4,77},
    {1,0,3,76},{1,3,1,74},{1,4,4,72},{1,8,2,67},{1,10,2,69},{1,12,4,72},
    {2,0,2,72},{2,2,2,76},{2,4,6,81},{2,10,2,79},{2,12,4,76},
    {3,0,3,77},{3,3,1,76},{3,4,4,74},{3,8,4,69},{3,12,4,74},
    {4,0,2,70},{4,2,2,74},{4,4,4,79},{4,8,2,77},{4,10,2,74},{4,12,4,70},
    {5,0,2,72},{5,2,2,76},{5,4,4,79},{5,8,2,81},{5,10,2,79},{5,12,4,76},
    {6,0,6,77},{6,6,2,76},{6,8,2,77},{6,10,2,79},{6,12,4,81},
    {7,0,12,77},
};
static const note MEL_B_TAIL[] = {   /* bars 4..7 of the second half */
    {4,0,2,74},{4,2,2,77},{4,4,4,82},{4,8,4,81},{4,12,4,79},
    {5,0,4,76},{5,4,4,79},{5,8,4,84},{5,12,4,82},
    {6,0,8,81},{6,8,4,77},{6,12,4,74},
    {7,0,12,74},
};

static void lead_line(float *lead, int bar0, const note *mel, int n, int from_bar, int to_bar, int *prev) {
    for (int i = 0; i < n; i++) {
        if (mel[i].bar < from_bar || mel[i].bar >= to_bar) continue;
        int m = mel[i].n + 12;                                              /* chip lead an octave up */
        int slide = *prev && abs(m - *prev) <= 3 ? *prev : 0;
        chip(lead, (long)(bar0 + mel[i].bar) * BAR + (long)mel[i].st * STEP, mel[i].len * STEP - 70, m, 0.16f, 0.25, 3, 0.55, 0.22, slide);
        *prev = m;
    }
}
static void render_layers(float **F) {
    static const int BASS[8] = { 0, 12, 0, 7, 0, 12, 7, 12 };
    for (int bar = 0; bar < BARS; bar++) {
        const chord *c = PROG[bar];
        long b0 = (long)bar * BAR;
        for (int s = 0; s < 16; s++) {
            long t = b0 + (long)s * STEP;
            /* bass: the original 8th-note octave bounce, as a 12.5% pulse with 16th ghosts, over a 4-bit triangle */
            if (!(s & 1)) chip(F[L_BASS], t, STEP * 15 / 10, c->root + BASS[s / 2], 0.24f, 0.125, 8, 0.4, 0, 0);
            else chip(F[L_BASS], t, STEP / 2, c->root + 12, 0.08f, 0.125, 25, 0.0, 0, 0);
            if ((s & 3) == 0) tri(F[L_BASS], t, STEP * 3, c->root, 0.22f);
            /* tracker arpeggio: chord tones cycling every 50 Hz tick, gated per row */
            for (int k = 0; k < STEP / TICK + 1; k++) {
                int len = TICK; if (k * TICK + len > STEP * 9 / 10) len = STEP * 9 / 10 - k * TICK;
                if (len <= 0) break;
                chip(F[L_ARPS], t + k * TICK, len, c->t[(s * 2 + k) % 3] + ((s & 8) ? 12 : 0), (s & 1) ? 0.06f : 0.085f, 0.5, 4, 0.8, 0, 0);
            }
            hat(F[L_HATS], t, (s & 1) ? 0.045f : ((s & 2) ? 0.15f : 0.09f), 0);
            /* feeding: 32nd arps an octave up + four-on-the-floor */
            for (int h = 0; h < 2; h++) chip(F[L_FEED], t + h * STEP / 2, STEP / 2 - 40, c->t[(s * 2 + h) % 3] + 24, 0.055f, 0.25, 12, 0.3, 0, 0);
            if ((s & 3) == 0) kick(F[L_FEED], t, 0.55f);
        }
        kick(F[L_DRUMS], b0, 0.85f); kick(F[L_DRUMS], b0 + STEP * 8, 0.8f); kick(F[L_DRUMS], b0 + STEP * 10, 0.45f);
        snare(F[L_DRUMS], b0 + STEP * 4, 0.42f); snare(F[L_DRUMS], b0 + STEP * 12, 0.42f);
        hat(F[L_DRUMS], b0 + STEP * 14, 0.10f, 1);
        if (bar == 7 || bar == 15) for (int s = 12; s < 16; s++) snare(F[L_DRUMS], b0 + STEP * s, 0.18f + 0.07f * (s - 12));
        for (int k = 0; k < 3; k++) chip(F[L_PAD], b0 + k * 37, BAR - 400, c->t[k], 0.045f, 0.18 + 0.1 * k, 1.5, 0.75, 0.08, 0);
        if (bar & 1) riser(F[L_FEED], b0 + STEP * 8, STEP * 8, 0.32f);
        /* bells: the original section-B offbeat bells, as bright chip plinks */
        for (int s = 2; s < 16; s += 4) chip(F[L_BELLS], b0 + (long)s * STEP, STEP * 2, c->t[(s / 4) % 3] + 24, 0.10f, 0.125, 9, 0.0, 0, 0);
    }
    float *lead = (float *)calloc((size_t)NS, sizeof(float));
    if (lead) {
        int prev = 0;
        lead_line(lead, 0, MEL_A, (int)(sizeof MEL_A / sizeof MEL_A[0]), 0, 8, &prev);
        lead_line(lead, 8, MEL_A, (int)(sizeof MEL_A / sizeof MEL_A[0]), 0, 4, &prev);
        lead_line(lead, 8, MEL_B_TAIL, (int)(sizeof MEL_B_TAIL / sizeof MEL_B_TAIL[0]), 4, 8, &prev);
        for (int i = 0; i < NS; i++) {                                     /* tracker echo: 3/16, two repeats */
            float v = lead[i];
            F[L_LEAD][i] += v;
            addw(F[L_LEAD], i + 3 * STEP, v * 0.36f);
            addw(F[L_LEAD], i + 6 * STEP, v * 0.15f);
        }
        free(lead);
    }
}

/* ------------------------------------------------------------------ cues and interface sounds (short buffers) */
static float *g_sb; static int g_sbn;
static void sbuf(int id, double secs) { SNDN[id] = (int)(SR * secs); SND[id] = (float *)calloc((size_t)SNDN[id], sizeof(float)); g_sb = SND[id]; g_sbn = SNDN[id]; }
static void sput(long i, float v) { if (i >= 0 && i < g_sbn) g_sb[i] += v; }
static void tone(double t0s, double secs, double m, double m_end, float g, double duty, double dec) {    /* duty 0 = sine */
    long t0 = (long)(t0s * SR); int n = (int)(SR * secs); double ph = 0;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR, mm = m + (m_end - m) * (double)i / n;
        double env = (tt < 0.003 ? tt / 0.003 : exp(-tt * dec)) * (i > n - 150 ? (n - i) / 150.0 : 1.0);
        ph += hz(mm) / SR;
        sput(t0 + i, (float)((duty > 0 ? pulse(ph, duty) : sin(PI2 * ph)) * env * g));
    }
}
static void noise(double t0s, double secs, float g, double dec, double lp_from, double lp_to) {   /* filtered noise sweep */
    long t0 = (long)(t0s * SR); int n = (int)(SR * secs); float lp = 0;
    for (int i = 0; i < n; i++) {
        double tt = (double)i / SR, a = lp_from + (lp_to - lp_from) * (double)i / n;
        lp += (nz() - lp) * (float)a;
        sput(t0 + i, (float)(lp * exp(-tt * dec) * g * (i > n - 150 ? (n - i) / 150.0 : 1.0)));
    }
}
static void bloop(double t0s, double m, float g) { tone(t0s, 0.07, m, m + 14, g, 0, 30); }          /* a bubble */
static void render_sounds(void) {
    /* LINK: the bait hits the water - splash, a burst of bubbles, then the upward "cracked!" arp */
    sbuf(SND_LINK, 1.6);
    noise(0, 0.45, 0.9f, 7, 0.9, 0.05);
    for (int i = 0; i < 9; i++) bloop(0.08 + i * 0.045 + 0.02 * rnd01(), 60 + rnd01() * 18, 0.35f);
    static const int UP[] = { 65, 69, 72, 77, 81, 84, 89 };
    for (int i = 0; i < 7; i++) tone(0.30 + i * 0.045, 0.2, UP[i], UP[i], 0.3f, 0.25, 9);
    tone(0.30 + 7 * 0.045, 0.6, 89, 89, 0.22f, 0.125, 4);
    /* CUT: power-down dive while the water drains */
    sbuf(SND_CUT, 1.1);
    tone(0, 0.8, 84, 36, 0.35f, 0.5, 2.5);
    for (int i = 0; i < 6; i++) bloop(0.15 + i * 0.09, 74 - i * 4, 0.25f);
    noise(0.1, 0.7, 0.3f, 3, 0.02, 0.3);
    /* OK: two bleeps an octave apart */
    sbuf(SND_OK, 0.5); tone(0, 0.09, 84, 84, 0.35f, 0.25, 10); tone(0.10, 0.28, 96, 96, 0.35f, 0.25, 9);
    /* SWAP: two notes trading places */
    sbuf(SND_SWAP, 0.5); tone(0, 0.07, 77, 77, 0.3f, 0.5, 12); tone(0.07, 0.07, 84, 84, 0.3f, 0.5, 12);
    tone(0.14, 0.07, 84, 84, 0.28f, 0.25, 12); tone(0.21, 0.14, 77, 77, 0.28f, 0.25, 10);
    /* FAIL: buzzy access-denied drop */
    sbuf(SND_FAIL, 1.1); tone(0, 0.18, 57, 56, 0.4f, 0.125, 2); tone(0.2, 0.18, 55, 54, 0.4f, 0.125, 2);
    tone(0.4, 0.6, 52, 45, 0.42f, 0.125, 2.5); noise(0.4, 0.3, 0.25f, 9, 0.6, 0.1);
    /* FEED: the bite - a snap, a low thud, a crunch */
    sbuf(SND_FEED, 0.8); noise(0, 0.05, 0.9f, 60, 0.95, 0.95); tone(0.01, 0.45, 45, 30, 0.5f, 0.5, 6);
    noise(0.06, 0.25, 0.5f, 14, 0.5, 0.2); tone(0.02, 0.25, 81, 81, 0.12f, 0.25, 12);
    /* key-test bleep at F5, repitched */
    sbuf(SND_NOTE, 0.45); tone(0, 0.45, NOTE_MIDI, NOTE_MIDI, 0.5f, 0.25, 7);
    /* ---- interface: every button speaks */
    sbuf(SND_CLICK, 0.06);   tone(0, 0.05, 84, 80, 0.3f, 0.5, 60);                                    /* generic button */
    sbuf(SND_TAB, 0.14);     tone(0, 0.05, 79, 79, 0.3f, 0.25, 30); tone(0.05, 0.08, 86, 86, 0.3f, 0.25, 25);
    sbuf(SND_ON, 0.16);      tone(0, 0.06, 72, 72, 0.32f, 0.5, 25); tone(0.06, 0.09, 84, 84, 0.32f, 0.5, 20);
    sbuf(SND_OFF, 0.16);     tone(0, 0.06, 84, 84, 0.3f, 0.5, 25); tone(0.06, 0.09, 72, 72, 0.3f, 0.5, 20);
    sbuf(SND_STEP, 0.07);    tone(0, 0.06, 79, 79, 0.28f, 0.125, 40);                                 /* cyclers, sliders */
    sbuf(SND_SELECT, 0.06);  tone(0, 0.05, 88, 88, 0.22f, 0.25, 70);                                  /* key (un)select */
    sbuf(SND_PICK, 0.2);     tone(0, 0.16, 69, 81, 0.3f, 0.25, 14);                                   /* REMAP: pick up */
    sbuf(SND_DROP, 0.2);     tone(0, 0.16, 81, 69, 0.28f, 0.25, 14);                                  /* REMAP: put down */
    sbuf(SND_INJECT, 0.5);   tone(0, 0.45, 48, 84, 0.3f, 0.25, 1.5); noise(0, 0.45, 0.12f, 2, 0.05, 0.6);  /* charge up */
    sbuf(SND_READ, 0.6);     for (int i = 0; i < 6; i++) tone(i * 0.07, 0.06, 72 + i * 3, 72 + i * 3, 0.22f, 0.5, 30);   /* scan */
    sbuf(SND_TRANSMIT, 0.6); for (int i = 0; i < 14; i++) { double m = 70 + (int)(rnd01() * 24); tone(i * 0.035, 0.03, m, m, 0.2f, 0.5, 10); } /* modem */
    sbuf(SND_SNIFF, 1.4);    tone(0, 1.3, 90, 89.5, 0.45f, 0, 3.2); tone(0.35, 0.9, 90, 89.5, 0.16f, 0, 4.5);   /* sonar ping + echo */
    sbuf(SND_KILL, 0.4);     noise(0, 0.12, 0.8f, 25, 0.9, 0.9); tone(0, 0.3, 84, 48, 0.3f, 0.5, 9);    /* zap */
    sbuf(SND_BACKUP, 0.45);  tone(0, 0.08, 77, 77, 0.3f, 0.25, 20); tone(0.08, 0.08, 81, 81, 0.3f, 0.25, 20); tone(0.16, 0.25, 84, 84, 0.32f, 0.25, 9);
    sbuf(SND_RESTORE, 0.45); for (int i = 0; i < 6; i++) tone(i * 0.05, 0.05, 89 - i * 4, 89 - i * 4, 0.24f, 0.25, 25);   /* rewind */
    sbuf(SND_CONNECT, 0.45); noise(0, 0.4, 0.5f, 5, 0.02, 0.8);                                         /* the throw: whoosh */
    sbuf(SND_PAGE, 0.18);    noise(0, 0.08, 0.35f, 40, 0.7, 0.7); tone(0.05, 0.1, 86, 86, 0.2f, 0.25, 30);
    sbuf(SND_WHOOSH, 0.35);  noise(0, 0.32, 0.45f, 6, 0.7, 0.02);
    sbuf(SND_ALERT, 0.35);   tone(0, 0.1, 81, 81, 0.3f, 0.125, 12); tone(0.12, 0.18, 81, 81, 0.3f, 0.125, 10);
    sbuf(SND_MENU, 0.08);    tone(0, 0.06, 74, 86, 0.22f, 0.25, 40);
    /* bubble bloop for the underwater mix */
    BLOOPN = (int)(SR * 0.09); BLOOP = (float *)calloc((size_t)BLOOPN, sizeof(float));
    g_sb = BLOOP; g_sbn = BLOOPN; bloop(0, 66, 0.5f);
    /* levels: cues just under a full band hit, interface sounds well below the music */
    for (int s = 0; s < SND_COUNT; s++) {
        float pk = 1e-6f; for (int i = 0; i < SNDN[s]; i++) if (fabsf(SND[s][i]) > pk) pk = fabsf(SND[s][i]);
        float target = s <= SND_FEED ? 0.55f : s == SND_NOTE ? 0.42f : s == SND_SNIFF ? 0.38f : 0.28f;
        for (int i = 0; i < SNDN[s]; i++) SND[s][i] *= target / pk;
    }
}

int chum_music_render(void) {
    if (g_ready) return 1;
    float *F[NL];
    for (int l = 0; l < NL; l++) { F[l] = (float *)calloc((size_t)NS, sizeof(float)); if (!F[l]) return 0; }
    render_layers(F);
    float peak = 1e-6f;
    for (int i = 0; i < NS; i++) { float s = 0; for (int l = 0; l < NL; l++) s += fabsf(F[l][i]); if (s > peak) peak = s; }
    float sc = 0.95f * 32767.0f / peak;
    for (int l = 0; l < NL; l++) {
        LAY[l] = (int16_t *)malloc((size_t)NS * sizeof(int16_t));
        if (!LAY[l]) return 0;
        for (int i = 0; i < NS; i++) LAY[l][i] = (int16_t)lrintf(F[l][i] * sc);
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
static volatile int g_glitch_req = 0; static volatile float g_glitch_pow = 0;
static int g_applied = MS_OFFLINE;
static float g_gain[NL] = { 1.0f, 0.8f, 0.5f, 0.85f, 0.0f, 0.8f, 0.0f, 0.0f };
static float g_master = 0, g_duck = 1, g_cut = 1, g_lpl = 0, g_lpr = 0;
static float g_w1l = 0, g_w1r = 0, g_w2l = 0, g_w2r = 0;             /* underwater 2-pole low-pass */
#define CHB 1024
static float g_chl[CHB], g_chr[CHB]; static int g_chp = 0;          /* chorus delay line */
#define RING 8192
static float g_rl[RING], g_rr[RING]; static int g_rp = 0;           /* glitch: recent music for the stutter */
static int g_gl_left = 0, g_gl_len = 1, g_gl_ofs = 0, g_gl_hold = 1; static float g_gl_hl = 0, g_gl_hr = 0;
static long g_pos = 0, g_clock = 0;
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
void chum_music_glitch(int ms, float power) { if (g_music_on && !g_muffle) { g_glitch_pow = power; g_glitch_req = ms * SR / 1000; } }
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
    static const int PENT[5] = { 0, 2, 4, 7, 9 };                     /* F major pentatonic: always fits the tune */
    if (idx < 0) idx = -idx;
    idx %= 15;
    int midi = 65 + 12 * (idx / 5) + PENT[idx % 5];
    start_voice(SND[SND_NOTE], SNDN[SND_NOTE], pow(2.0, (midi - NOTE_MIDI) / 12.0), 1.0f, ((idx % 5) - 2) * 0.15f, 1);
}

void chum_music_mix(int16_t *out, int frames) {
    if (!g_ready) { memset(out, 0, (size_t)frames * 4); return; }
    /* layer changes land on the next beat, like an adaptive game score */
    if (g_state != g_applied) {
        long beat = STEP * 4, into = g_pos % beat;
        if (into < frames || beat - into <= frames) {
            if (g_state == MS_FEEDING && g_applied != MS_FEEDING) chum_music_sfx(SND_FEED, 0);
            g_applied = g_state;
        }
    }
    if (g_glitch_req) {          /* stutter: loop a short slice of what was just played */
        g_gl_left = g_glitch_req; g_glitch_req = 0;
        static const int SLICE[4] = { STEP / 2, STEP / 4, STEP / 8, STEP / 3 };
        g_gl_len = SLICE[(int)(rnd01() * 3.99f)]; g_gl_ofs = 0;
        g_gl_hold = 1 + (int)(g_glitch_pow * 4);
    }
    const float *tg = MIXTAB[g_applied];
    float k = 1.0f - expf(-(float)frames / (0.45f * SR));
    float mt = g_music_on ? MUSIC_VOLUME * (g_muffle ? 0.55f : 1.0f) : 0.0f;
    float ct = g_muffle ? 0.10f : 1.0f;
    float w = g_water * (1.0f - g_blood * 0.6f), bl = g_blood;
    /* bubbles rise through the underwater mix */
    if (w > 0.05f && g_music_on && rnd01() < 1.3f * w * frames / SR) start_voice(BLOOP, BLOOPN, 0.7 + 0.9 * rnd01(), 0.35f * w, nz() * 0.8f, 0);
    for (int i = 0; i < frames; i++) {
        if ((i & 63) == 0) {
            for (int l = 0; l < NL; l++) g_gain[l] += (tg[l] - g_gain[l]) * k * (64.0f / frames);
            g_master += (mt - g_master) * 0.02f;
            g_cut += (ct - g_cut) * 0.02f;
            g_duck += (1.0f - g_duck) * 0.006f;
        }
        g_clock++;
        float L = 0, R = 0;
        for (int l = 0; l < NL; l++) {
            float s = LAY[l][g_pos] * (1.0f / 32768.0f) * g_gain[l];
            if (l == L_FEED) s *= 1.0f - 0.35f * bl * (0.5f + 0.5f * sinf((float)(PI2 * 1.19 * g_clock / SR)));  /* throbs with the red pulse */
            L += s * (PAN[l] <= 0 ? 1.0f : 1.0f - PAN[l]); R += s * (PAN[l] >= 0 ? 1.0f : 1.0f + PAN[l]);
        }
        /* blood: saturate and crush */
        if (bl > 0.01f) {
            float drive = 1.0f + 3.5f * bl;
            L = tanhf(L * drive) / drive * (1.0f + bl); R = tanhf(R * drive) / drive * (1.0f + bl);
            float q = 256.0f * (1.0f - 0.85f * bl) + 16.0f;
            L = roundf(L * q) / q; R = roundf(R * q) / q;
        }
        /* underwater: slow sweeping 2-pole low-pass + wobbling chorus */
        if (w > 0.01f) {
            float fc = 9000.0f + (900.0f + 1600.0f * (0.5f + 0.5f * sinf((float)(PI2 * 0.11 * g_clock / SR))) - 9000.0f) * w;
            float a = 1.0f - expf(-(float)PI2 * fc / SR);
            g_w1l += (L - g_w1l) * a; g_w2l += (g_w1l - g_w2l) * a; g_w1r += (R - g_w1r) * a; g_w2r += (g_w1r - g_w2r) * a;
            float dl = 90.0f + 45.0f * sinf((float)(PI2 * 0.45 * g_clock / SR)), dr = 90.0f + 45.0f * sinf((float)(PI2 * 0.45 * g_clock / SR + 1.6));
            g_chl[g_chp] = g_w2l; g_chr[g_chp] = g_w2r;
            int il = (g_chp - (int)dl + CHB) % CHB, ir = (g_chp - (int)dr + CHB) % CHB;
            float cl = g_chl[il], cr = g_chr[ir];
            g_chp = (g_chp + 1) % CHB;
            L = L + (g_w2l * 0.85f + cl * 0.35f - L) * w; R = R + (g_w2r * 0.85f + cr * 0.35f - R) * w;
        }
        /* logo glitch: stutter + sample-and-hold crush */
        if (g_gl_left > 0) {
            int idx = (g_rp - g_gl_len + (g_gl_ofs % g_gl_len) + RING) % RING;
            if ((g_gl_ofs % g_gl_hold) == 0) { g_gl_hl = g_rl[idx]; g_gl_hr = g_rr[idx]; }
            L = g_gl_hl; R = g_gl_hr; g_gl_ofs++; g_gl_left--;
        } else { g_rl[g_rp] = L; g_rr[g_rp] = R; g_rp = (g_rp + 1) % RING; }
        L *= g_duck * g_master; R *= g_duck * g_master;
        /* cues and interface sounds: on top, dry */
        vlock();
        for (int v = 0; v < NV; v++) {
            voice *vo = &g_v[v]; if (!vo->on) continue;
            int i0 = (int)vo->ph; if (i0 + 1 >= vo->len) { vo->on = 0; continue; }
            float fr = (float)(vo->ph - i0), s = (vo->buf[i0] * (1 - fr) + vo->buf[i0 + 1] * fr) * vo->g;
            float vg = vo->dry ? MUSIC_VOLUME : g_master;          /* bubbles follow the music level */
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
