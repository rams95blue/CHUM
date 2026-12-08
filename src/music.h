/* music.h - CHUM's adaptive score (see music.c) */
#ifndef CHUM_MUSIC_H
#define CHUM_MUSIC_H
#include <stdint.h>
enum { MS_OFFLINE, MS_LINKED, MS_FEEDING, MS_SNEAK, MS_TEST, MS_COUNT };          /* what the program is doing */
enum { ST_LINK, ST_CUT, ST_OK, ST_SWAP, ST_FAIL, ST_FEED, ST_COUNT };            /* one-shot cues */
int  chum_music_render(void);                 /* synthesise layers + cues (~0.5 s); safe to call once */
void chum_music_mix(int16_t *out, int frames);/* 22050 Hz stereo s16 */
void chum_music_state(int st);                /* layers follow on the next beat */
void chum_music_enable(int on);
void chum_music_muffle(int on);               /* window inactive / prompt open */
void chum_music_sting(int s);
void chum_music_note(int idx);                /* key-test: play one glockenspiel note (index into a pentatonic) */
#ifdef _WIN32
int  chum_music_start(void);                  /* render + open waveOut + mixer thread */
void chum_music_stop(void);
#endif
#endif
