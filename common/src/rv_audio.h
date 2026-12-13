/* Revenant Risen: sound. Two-operator FM synthesis and noise on the
 * processor, after xglbench's cgsixdemo: sound effects, looping ambiences,
 * songs from music.txt and procedural music from ambient.txt.
 * GPL-3.0-or-later; see LICENSE.
 */
#ifndef RV_AUDIO_H
#define RV_AUDIO_H

#include "rv_base.h"

/* After the database is loaded. voices: how many FM voices may sound at
 * once (16 on the web, 8 on a SPARCstation); the faintest is taken when
 * more are wanted. */
void audio_init(int voices);

/* Fill frames of interleaved 16-bit stereo at rate Hz. Called by the
 * platform, from the same thread as the game. */
void audio_mix(short *out, int frames, int rate);

/* Levels 0..1. music_on false silences songs and ambient music. */
void audio_levels(float master, float sfx, float music, bool music_on);

/* Play a sound effect by its id in sfx.txt. vol 0..1, pan -1..1, pitch a
 * frequency multiplier. Returns a handle, or -1 if there is no such sound. */
int snd_play(const char *id, float vol = 1.0f, float pan = 0.0f, float pitch = 1.0f);

/* The interface's own small sounds (clicks, windows opening) go at their
 * own level, under the master, not the effects' level. */
void audio_ui_level(float ui);
int snd_play_ui(const char *id, float vol = 1.0f, float pitch = 1.0f);

/* Start a sound that holds until stopped (an sfx with loop: 1, or any sfx
 * held at its sustain). Returns a handle or -1. */
int snd_loop(const char *id, float vol = 1.0f, float pan = 0.0f);

void snd_set(int handle, float vol, float pan);   /* change a playing sound */
void snd_stop(int handle);                        /* release it */
bool snd_playing(int handle);
void snd_stop_all();

/* Music: a song id from music.txt or an ambient id from ambient.txt. It
 * fades over the one playing. NULL or "" fades to silence. */
void music_play(const char *id);
/* Choose a song or ambient whose `use` tags include tag; prefer_song picks
 * songs over ambient generators where both exist. Returns the id chosen. */
const char *music_for(const char *tag, u32 seed, bool prefer_song);
const char *music_current();

#endif
