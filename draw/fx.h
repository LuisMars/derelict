/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Sound and vibration for each event, and the ship's own noises, shared by every platform. */
#pragma once
#include "app.h"
#define FX_RATE 48000
#define VOICES  10              /* the first two are the loops */
typedef struct {
    uint8_t  on, clip, loop;
    uint8_t  step;              /* ADPCM: index of the step size */
    int16_t  y[4];              /* decoded samples: we are between the middle two */
    uint32_t pos, frac, rate;   /* next sample to decode; 16.16 between the two; clip samples to one output sample */
    int32_t  gain, want, low;   /* 0..4096, slides to want; the muffling filter's memory */
    int32_t  open;              /* 0..256: how much treble gets through */
} Voice;
typedef struct {
    uint32_t rng;
    Voice    v[VOICES];
    uint8_t  small;             /* a small speaker: no bass, louder */
    uint8_t  aboard, dread, alarm, menu;        /* menu: the title and the pages behind it */
    uint32_t beat, creak, siren;/* output samples until the next one */
    int32_t  hp, hp2;           /* the bass filter's memory */
    int32_t  mix[64], hold[64]; /* the limiter looks this far ahead */
    int32_t  duck, slope, need; /* its gain (1 << 20 is full), change a sample, and what the samples in mix can bear */
    uint32_t at;
} Synth;
void synth_init(Synth *s, bool small_speaker);
void synth_play(Synth *s, Event e);
void synth_mood(Synth *s, const App *a);                /* hum, dread, heartbeat, alarm: call it every tick */
/* The same in two halves, where the game and the sound live on different threads. */
typedef struct { uint8_t aboard, dread, alarm; uint8_t off; /* not aboard: 1 the title and its pages, 2 between ships, 0 silence */ } Mood;
Mood synth_read_mood(const App *a);                     /* reads the game: from its thread */
void synth_set_mood(Synth *s, Mood m);
void synth_stop(Synth *s);
bool synth_silent(const Synth *s);                      /* nothing sounds, and nothing is about to */
void synth_render(Synth *s, int16_t *out, int frames);  /* mono */
/* Vibration: up to 4 pulses. Returns how many; ms_on 0 ends it. gain 0..100 */
typedef struct { uint8_t ms_on, ms_off, gain; } Pulse;
int  fx_pulses(Event e, Pulse out[4]);
