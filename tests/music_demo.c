/* Renders a scripted "session" through the real adaptive mixer to a WAV, to hear the behaviour on Linux. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/music.h"
#define SR 22050
static FILE *f; static long frames = 0; static float water = 0, blood = 0, tw = 0, tb = 0;
static void run(double secs) {
    int16_t buf[512 * 2]; long n = (long)(secs * SR);
    while (n > 0) {
        int k = n > 512 ? 512 : (int)n;
        water += (tw - water) * 0.05f; blood += (tb - blood) * 0.10f;      /* the GUI's theme cross-fade, per ~23 ms */
        chum_music_water(water); chum_music_blood(blood);
        chum_music_mix(buf, k); fwrite(buf, 4, (size_t)k, f); frames += k; n -= k;
    }
}
static void put32(long v) { unsigned char b[4] = { (unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24) }; fwrite(b, 1, 4, f); }
int main(int argc, char **argv) {
    clock_t c0 = clock();
    if (!chum_music_render()) return 1;
    printf("render: %.0f ms\n", (clock() - c0) * 1000.0 / CLOCKS_PER_SEC);
    f = fopen(argc > 1 ? argv[1] : "demo.wav", "wb");
    fwrite("RIFF\0\0\0\0WAVEfmt ", 1, 16, f); put32(16); fwrite("\1\0\2\0", 1, 4, f); put32(SR); put32(SR * 4); fwrite("\4\0\20\0data", 1, 8, f); put32(0);
    chum_music_state(MS_OFFLINE); run(7);                                                   /* offline intro */
    chum_music_glitch(260, 1.0f); run(3);                                                   /* a logo glitch */
    chum_music_sfx(SND_CONNECT, 0); run(0.5);                                               /* ESTABLISH LINK: the throw */
    chum_music_sting(ST_LINK); chum_music_state(MS_LINKED); tw = 1; run(13);                /* splash, underwater */
    chum_music_sfx(SND_SNIFF, 0); run(2.5);                                                  /* SNIFF: sonar ping */
    chum_music_sfx(SND_INJECT, 0); run(0.5);
    chum_music_state(MS_FEEDING); tb = 1; run(9);                                           /* write: the shark feeds */
    tb = 0; chum_music_sting(ST_OK); chum_music_state(MS_LINKED); run(4);
    chum_music_sfx(SND_TAB, 0); chum_music_state(MS_SNEAK); run(2);                          /* REMAP tab */
    chum_music_sfx(SND_PICK, 0); run(1.2); chum_music_sting(ST_SWAP); run(2.5);             /* pick, swap */
    chum_music_sfx(SND_TAB, 2); chum_music_state(MS_TEST); run(1);                          /* TEST tab: typing plays */
    int keys[] = { 0, 2, 4, 5, 7, 9, 7, 5, 4, 2, 4, 7, 10, 12, 9 };
    for (int i = 0; i < 15; i++) { chum_music_note(keys[i]); run(0.2); }
    chum_music_sfx(SND_TAB, -2); chum_music_state(MS_LINKED); run(1.5);
    chum_music_sting(ST_FAIL); run(3);                                                      /* a failed write */
    chum_music_muffle(1); run(3.5); chum_music_muffle(0); run(2);                           /* focus lost and back */
    chum_music_sting(ST_CUT); chum_music_state(MS_OFFLINE); tw = 0; run(6);                 /* cut the line */
    long data = frames * 4; fseek(f, 4, SEEK_SET); put32(36 + data); fseek(f, 40, SEEK_SET); put32(data); fclose(f);
    printf("wrote %.1f s\n", (double)frames / SR);
    return 0;
}
