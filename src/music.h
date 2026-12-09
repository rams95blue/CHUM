/* music.h - CHUM's adaptive score and interface sounds (see music.c) */
/* layer meter order: bass, hats, drums, chords, pad, lead, feed, sonar */
#ifndef CHUM_MUSIC_H
#define CHUM_MUSIC_H
#include <stdint.h>
enum { MS_OFFLINE, MS_LINKED, MS_FEEDING, MS_SNEAK, MS_TEST, MS_COUNT };           /* what the program is doing */
/* sounds: the first six are cues (they duck the music), the rest are interface sounds */
enum { SND_LINK, SND_CUT, SND_OK, SND_SWAP, SND_FAIL, SND_FEED,
       SND_NOTE, SND_CLICK, SND_TAB, SND_ON, SND_OFF, SND_STEP, SND_SELECT, SND_PICK, SND_DROP, SND_INJECT, SND_READ,
       SND_TRANSMIT, SND_SNIFF, SND_KILL, SND_BACKUP, SND_RESTORE, SND_CONNECT, SND_PAGE, SND_WHOOSH, SND_ALERT, SND_MENU,
       SND_COUNT };
#define ST_LINK SND_LINK
#define ST_CUT  SND_CUT
#define ST_OK   SND_OK
#define ST_SWAP SND_SWAP
#define ST_FAIL SND_FAIL
#define ST_FEED SND_FEED
int  chum_music_render(void);                  /* synthesise layers + sounds (~0.5 s); safe to call once */
void chum_music_mix(int16_t *out, int frames); /* 22050 Hz stereo s16 */
void chum_music_state(int st);                 /* layers follow on the next beat */
void chum_music_enable(int music, int sfx);
void chum_music_muffle(int on);                /* window inactive / prompt open */
void chum_music_water(float w);                /* 0..1: how underwater the screen is (teal theme) */
void chum_music_blood(float b);                /* 0..1: how red the screen is (a write in flight) */
void chum_music_glitch(int ms, float power);   /* the logo just glitched: stutter the music too */
void chum_music_sting(int s);
void chum_music_sfx(int s, int semis);         /* interface sound, optionally transposed */
void chum_music_note(int idx);                 /* key-test: one bleep (index into a pentatonic) */
void chum_music_meters(float meters[8], float *level, float *beat_phase, int *beat);   /* what is playing right now */
#ifdef _WIN32
int  chum_music_start(void);                   /* render + open waveOut + mixer thread */
void chum_music_stop(void);
#endif
#endif
