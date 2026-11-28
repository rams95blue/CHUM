/* music.c - CHUM's built-in tracker-style chiptune, synthesised at runtime (no samples, no files, no network).
 * Original composition in the spirit of melodic 2000s keygen/launcher music: bright F major, 116 BPM,
 * 3-note tracker arpeggios, vibrato square lead with ping-pong echo, FM bells, soft pad, bouncy bass, light drums.
 * 32-bar loop: intro (A) -> theme (A) -> bells (B) -> breakdown (A). Rendered once to a stereo WAV in memory. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define SR     22050
#define BPM    116
#define BARS   32
#define PI2    6.283185307179586

static uint8_t *g_wav;
static size_t   g_len;
static float   *L, *Rc;          /* stereo mix */
static int      NS, STEP;        /* total samples, samples per 16th */

static double hz(double midi) { return 440.0 * pow(2.0, (midi - 69.0) / 12.0); }
static void add(int i, float l, float r) { if (i >= 0 && i < NS) { L[i] += l; Rc[i] += r; } }

/* ---- song data ---------------------------------------------------------------------------- */
/* chords per bar: root midi + chord tones (triads) ; A = Bb C Am Dm | Gm C F F ; B = Bb C Am Dm | Gm C Dm Dm */
typedef struct { int t[3]; int root; } chord;
static const chord BB = { {58,62,65}, 46 }, CC = { {60,64,67}, 48 }, AM = { {57,60,64}, 45 }, DM = { {57,62,65}, 50 },
                   GM = { {55,58,62}, 43 }, FF = { {57,60,65}, 41 };
static const chord *SONG_A[8] = { &BB, &CC, &AM, &DM, &GM, &CC, &FF, &FF };
static const chord *SONG_B[8] = { &BB, &CC, &AM, &DM, &GM, &CC, &DM, &DM };

/* melody: {bar, step16, len16, midi}  (original phrase) */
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
static const note MEL_B_TAIL[] = {   /* bars 4..7 of phrase B */
    {4,0,2,74},{4,2,2,77},{4,4,4,82},{4,8,4,81},{4,12,4,79},
    {5,0,4,76},{5,4,4,79},{5,8,4,84},{5,12,4,82},
    {6,0,8,81},{6,8,4,77},{6,12,4,74},
    {7,0,12,74},
};

/* ---- instruments -------------------------------------------------------------------------- */
static float noise_f(void) { static uint32_t s = 0x9E3779B9u; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)((s >> 8) & 0xFFFF) / 32768.0f - 1.0f; }

static void kick(int t0, float g) {
    for (int i = 0; i < SR / 7; i++) { double t = (double)i / SR, f = 45 + 90 * exp(-t * 35);
        float v = (float)(sin(PI2 * f * t) * exp(-t * 16) * g); add(t0 + i, v, v); }
}
static void snare(int t0, float g) {
    double lp = 0;
    for (int i = 0; i < SR / 6; i++) { double t = (double)i / SR; lp += (noise_f() - lp) * 0.55;
        float v = (float)((lp * 0.8 + sin(PI2 * 190 * t) * 0.35) * exp(-t * 22) * g); add(t0 + i, v * 0.9f, v); }
}
static void hat(int t0, float g, int open) {
    double prev = 0, dec = open ? 18 : 70;
    for (int i = 0; i < SR / (open ? 6 : 25); i++) { double n = noise_f(), hp = n - prev; prev = n;
        float v = (float)(hp * exp(-(double)i / SR * dec) * g); add(t0 + i, v * 0.7f, v * 1.0f); }
}
/* bass: rounded square (triangle-ish) */
static void bass(int t0, int len, double midi, float g) {
    double f = hz(midi), ph = 0, lp = 0;
    for (int i = 0; i < len; i++) { ph += f / SR; double sq = fmod(ph, 1.0) < 0.5 ? 1 : -1; lp += (sq - lp) * 0.18;
        double env = (i < 60 ? i / 60.0 : 1.0) * (1.0 - 0.6 * (double)i / len);
        float v = (float)(lp * env * g); add(t0 + i, v, v); }
}
/* tracker 3-note arpeggio (one chord tone per tick), pulse 50%, short envelope, panned */
static void arp(int t0, int len, const int *tones, int octave_up, float g, float pan) {
    const int tick = SR / 48;
    double ph = 0;
    for (int i = 0; i < len; i++) { int k = (i / tick) % 3; double f = hz(tones[k] + 12 * octave_up);
        ph += f / SR; double sq = fmod(ph, 1.0) < 0.5 ? 1 : -1;
        double env = exp(-(double)i / SR * 7.0);
        float v = (float)(sq * env * g); add(t0 + i, v * (1 - pan), v * (1 + pan)); }
}
/* pad: detuned pulse pair, slow attack, heavy low-pass */
static void pad(int t0, int len, const int *tones, float g) {
    for (int k = 0; k < 3; k++) {
        double f = hz(tones[k]), pa = 0, pb = 0, lpa = 0, lpb = 0;
        for (int i = 0; i < len; i++) {
            pa += f * 1.004 / SR; pb += f * 0.996 / SR;
            double a = fmod(pa, 1.0) < 0.5 ? 1 : -1, b = fmod(pb, 1.0) < 0.5 ? 1 : -1;
            lpa += (a - lpa) * 0.03; lpb += (b - lpb) * 0.03;
            double env = fmin(1.0, (double)i / (SR * 0.35)) * fmin(1.0, (double)(len - i) / (SR * 0.2));
            add(t0 + i, (float)(lpa * env * g), (float)(lpb * env * g));
        }
    }
}
/* FM bell sparkle */
static void bell(int t0, double midi, float g, float pan) {
    double f = hz(midi);
    for (int i = 0; i < SR * 3 / 4; i++) { double t = (double)i / SR, env = exp(-t * 6);
        double v = sin(PI2 * f * t + 1.8 * env * sin(PI2 * f * 3.5 * t)) * env * g;
        add(t0 + i, (float)(v * (1 - pan)), (float)(v * (1 + pan))); }
}

/* lead bus (rendered separately so it can get its own ping-pong echo) */
static float *LEAD;
static void lead_note(int t0, int len, double midi, double prev_midi, float g) {
    double ph = 0;
    for (int i = 0; i < len && t0 + i < NS; i++) {
        double t = (double)i / SR;
        double m = midi;
        if (prev_midi > 0 && t < 0.03) m = prev_midi + (midi - prev_midi) * (t / 0.03);   /* portamento */
        if (t > 0.15) m += 0.22 * sin(PI2 * 5.6 * (t - 0.15)) * fmin(1.0, (t - 0.15) / 0.2); /* delayed vibrato */
        ph += hz(m) / SR;
        double sq = fmod(ph, 1.0) < 0.25 ? 1 : -1;
        double env = (i < 80 ? i / 80.0 : 1.0) * (0.75 + 0.25 * exp(-t * 4)) * fmin(1.0, (double)(len - i) / 300.0);
        LEAD[t0 + i] += (float)(sq * env * g);
    }
}

static void render_bar(int bar, const chord *c, int section) {
    int t0 = bar * 16 * STEP;
    int intro = section == 0, bells = section == 2, breakdown = section == 3;
    int drums = !(intro && (bar % 8) < 4) && !(breakdown && (bar % 8) < 4);
    /* pad */
    pad(t0, 16 * STEP, c->t, breakdown ? 0.06f : 0.045f);
    /* arps: 16ths, alternating pan */
    for (int s = 0; s < 16; s++) arp(t0 + s * STEP, STEP, c->t, 1, (s % 4 == 0 ? 0.075f : 0.055f), (s & 1) ? 0.45f : -0.45f);
    /* bass: root / octave bounce on 8ths */
    if (!(intro && (bar % 8) < 4))
        for (int s = 0; s < 16; s += 2) {
            static const int PAT[8] = { 0, 12, 0, 7, 0, 12, 7, 12 };
            bass(t0 + s * STEP, STEP * 2 - 40, c->root + PAT[s / 2], 0.16f);
        }
    /* drums */
    if (drums) {
        for (int s = 0; s < 16; s += 4) kick(t0 + s * STEP, breakdown ? 0.0f : 0.55f);
        snare(t0 + 4 * STEP, 0.22f); snare(t0 + 12 * STEP, 0.22f);
        for (int s = 2; s < 16; s += 4) hat(t0 + s * STEP, 0.10f, s == 14);
        for (int s = 0; s < 16; s += 2) if (s % 4 != 2) hat(t0 + s * STEP, 0.04f, 0);
    }
    /* bells in section B (and the last half of the breakdown) */
    if (bells || (breakdown && (bar % 8) >= 4))
        for (int s = 2; s < 16; s += 4) bell(t0 + s * STEP, c->t[(s / 4) % 3] + 24, 0.06f, (s & 4) ? 0.5f : -0.5f);
}

static void render_melody(int bar0, const note *mel, int n, int oct, float g, int from_bar) {
    double prev = 0;
    for (int i = 0; i < n; i++) {
        if (mel[i].bar < from_bar) continue;
        int t0 = (bar0 + mel[i].bar) * 16 * STEP + mel[i].st * STEP;
        lead_note(t0, mel[i].len * STEP - 120, mel[i].n + 12 * oct, prev, g);
        prev = mel[i].n + 12 * oct;
    }
}

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

#define MUSIC_VOLUME 0.25f   /* default playback level requested: 0.25 */

const void *chum_music_wav(size_t *len) {
    if (g_wav) { *len = g_len; return g_wav; }
    STEP = (int)(SR * 60.0 / BPM / 4.0);
    NS = STEP * 16 * BARS;
    L = (float *)calloc((size_t)NS, sizeof(float)); Rc = (float *)calloc((size_t)NS, sizeof(float));
    LEAD = (float *)calloc((size_t)NS, sizeof(float));
    if (!L || !Rc || !LEAD) { free(L); free(Rc); free(LEAD); return NULL; }

    for (int bar = 0; bar < BARS; bar++) {
        int section = bar / 8, k = bar % 8;
        const chord *c = (section == 2) ? SONG_B[k] : SONG_A[k];
        render_bar(bar, c, section);
    }
    /* lead: theme (bars 8-15), phrase B (16-23), breakdown an octave up, softer (24-31) */
    render_melody(8, MEL_A, (int)(sizeof MEL_A / sizeof MEL_A[0]), 0, 0.12f, 0);
    render_melody(16, MEL_A, 22, 0, 0.12f, 0);                                  /* bars 0-3 of the A phrase */
    render_melody(16, MEL_B_TAIL, (int)(sizeof MEL_B_TAIL / sizeof MEL_B_TAIL[0]), 0, 0.12f, 0);
    render_melody(24, MEL_A, (int)(sizeof MEL_A / sizeof MEL_A[0]), 1, 0.07f, 0);

    /* lead bus -> mix with ping-pong echo (dotted 8th): 1st repeat left, 2nd right, ... */
    int d = STEP * 3;
    float *eL = (float *)calloc((size_t)NS, sizeof(float)), *eR = (float *)calloc((size_t)NS, sizeof(float));
    if (eL && eR) {
        for (int i = 0; i < NS; i++) {
            int j = (i - d + NS) % NS;                     /* wrap so the loop point echoes seamlessly */
            eL[i] = LEAD[j] * 0.40f + eR[j] * 0.45f;
            eR[i] = eL[j] * 0.45f;
            L[i] += LEAD[i] + eL[i]; Rc[i] += LEAD[i] + eR[i];
        }
    }
    free(eL); free(eR);

    float peak = 0.0001f;
    for (int i = 0; i < NS; i++) { if (fabsf(L[i]) > peak) peak = fabsf(L[i]); if (fabsf(Rc[i]) > peak) peak = fabsf(Rc[i]); }
    g_len = 44 + (size_t)NS * 4;
    g_wav = (uint8_t *)malloc(g_len);
    if (g_wav) {
        memcpy(g_wav, "RIFF", 4); put32(g_wav + 4, (uint32_t)(g_len - 8)); memcpy(g_wav + 8, "WAVEfmt ", 8);
        put32(g_wav + 16, 16); put16(g_wav + 20, 1); put16(g_wav + 22, 2); put32(g_wav + 24, SR);
        put32(g_wav + 28, SR * 4); put16(g_wav + 32, 4); put16(g_wav + 34, 16);
        memcpy(g_wav + 36, "data", 4); put32(g_wav + 40, (uint32_t)(NS * 4));
        for (int i = 0; i < NS; i++) {
            put16(g_wav + 44 + i * 4, (uint16_t)(int16_t)(L[i] / peak * 0.88f * MUSIC_VOLUME * 32767.0f));
            put16(g_wav + 46 + i * 4, (uint16_t)(int16_t)(Rc[i] / peak * 0.88f * MUSIC_VOLUME * 32767.0f));
        }
    }
    free(L); free(Rc); free(LEAD); L = Rc = LEAD = NULL;
    *len = g_len;
    return g_wav;
}
