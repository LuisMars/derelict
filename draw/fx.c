/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The mixer: recorded clips from sounds.c (tools/render_sfx.py), a little different every time, muffled by
 * distance, over the noises of the ship itself. Integer maths only. */
#include "fx.h"
#include "sounds.h"
#include <string.h>

static const int16_t STEP[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552,
    1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487,
    12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
static const int8_t MOVE[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

/* What each event plays. vary: how far the pitch may wander, in 1/1024. */
typedef struct { uint8_t clip, count; uint8_t vary; } Cue;      /* count: this many clips in a row to pick from */
static const Cue CUES[EV_COUNT] = {
    [EV_STEP] = { SND_STEP0, 4, 70 }, [EV_BUMP] = { SND_BUMP, 1, 60 }, [EV_DOOR] = { SND_DOOR_OPEN, 1, 30 },
    [EV_SEARCH] = { SND_SEARCH, 1, 60 }, [EV_PICKUP] = { SND_PICKUP, 1, 10 }, [EV_HIDE] = { SND_HIDE, 1, 30 }, [EV_USE] = { SND_USE, 1, 30 }, [EV_LAMP] = { SND_SWITCH, 1, 20 },
    [EV_TERMINAL] = { SND_TERMINAL, 1, 0 }, [EV_PING] = { SND_PING1, 1, 0 }, [EV_FORCE] = { SND_FORCE, 1, 90 }, [EV_BREAK] = { SND_BREAK, 1, 90 },
    [EV_NOTICE] = { SND_NOTICE, 1, 90 }, [EV_WINDUP] = { SND_WINDUP, 1, 70 }, [EV_MISS] = { SND_MISS, 1, 90 }, [EV_HIT] = { SND_HIT, 1, 50 },
    [EV_SHOT] = { SND_SHOT, 1, 30 }, [EV_STUN] = { SND_STUN, 1, 70 }, [EV_NOISEMAKER] = { SND_NOISEMAKER, 1, 20 }, [EV_VENT] = { SND_VENT, 1, 90 },
    [EV_WAKE] = { SND_WAKE, 1, 60 }, [EV_POWER_CUT] = { SND_POWER_CUT, 1, 0 }, [EV_AIR_LOW] = { SND_AIR_LOW, 1, 0 }, [EV_DEATH] = { SND_DEATH, 1, 0 },
    [EV_WIN] = { SND_WIN, 1, 0 }, [EV_MENU] = { SND_MENU, 1, 30 }, [EV_STEAM] = { SND_STEAM, 1, 40 }, [EV_SWITCH] = { SND_SWITCH, 1, 20 },
    [EV_SHOCK] = { SND_SHOCK, 1, 90 }, [EV_PUSH] = { SND_PUSH, 1, 80 }, [EV_BLAST] = { SND_BLAST, 1, 60 }, [EV_LEVER] = { SND_LEVER, 1, 0 },
    [EV_BREACH] = { SND_BREACH, 1, 0 }, [EV_CRUSH] = { SND_CRUSH, 1, 50 }, [EV_KILL] = { SND_KILL, 1, 60 }, [EV_HURT] = { SND_HURT, 1, 90 },
    [EV_MINE] = { SND_MINE, 1, 40 }, [EV_LURE] = { SND_LURE, 1, 0 }, [EV_BOLT] = { SND_BOLT, 1, 20 }, [EV_BREAKER] = { SND_BREAKER, 1, 20 },
    [EV_FIRE] = { SND_FIRE, 1, 70 }, [EV_CRACK] = { SND_CRACK, 1, 90 }, [EV_FALL] = { SND_FALL, 1, 40 },
    [EV_WEIGHT] = { SND_WEIGHT, 1, 10 }, [EV_SALVAGE] = { SND_SALVAGE, 1, 50 }, [EV_BATON] = { SND_BATON, 1, 50 },
    [EV_STILT] = { SND_STILT0, 2, 60 }, [EV_CLICK] = { SND_LID_CLICK, 1, 90 },
};

static uint32_t dice(Synth *s) { return s->rng = s->rng * 1664525u + 1013904223u; }

static void decode(Voice *v)
{
    const Clip *c = &sound_clip[v->clip];
    if (v->pos >= c->len) {
        if (!v->loop) { v->on = 0; return; }
        v->pos = 0;             /* the loops are encoded to go on from their own end */
    }
    int16_t from = v->y[3];
    if (!v->pos) { from = c->pred; v->step = c->step; }
    uint8_t const b = sound_data[c->at + (v->pos >> 1)], n = v->pos & 1 ? b >> 4 : b & 15;
    int const st = STEP[v->step];
    int const q = (st >> 3) + (n & 4 ? st : 0) + (n & 2 ? st >> 1 : 0) + (n & 1 ? st >> 2 : 0);
    int const p = from + (n & 8 ? -q : q), k = v->step + MOVE[n & 7];
    v->y[0] = v->y[1];
    v->y[1] = v->y[2];
    v->y[2] = v->y[3];
    v->y[3] = (int16_t)(p < -32768 ? -32768 : p > 32767 ? 32767 : p);
    v->step = (uint8_t)(k < 0 ? 0 : k > 88 ? 88 : k);
    v->pos++;
}

/* away: rooms between it and you, or a mood sound's own distance. */
static void start(Synth *s, int clip, int gain, int away, int vary)
{
    Voice *v = &s->v[2];
    for (int i = 2; i < VOICES; i++) {
        if (!s->v[i].on) { v = &s->v[i]; break; }
        if (s->v[i].pos > v->pos) v = &s->v[i];
    }
    static const uint8_t OPEN[5] = { 255, 110, 60, 38, 26 };
    away = away < 0 ? 0 : away > 4 ? 4 : away;
    *v = (Voice){ .on = 1, .clip = (uint8_t)clip, .gain = gain * (6 - away) / 6, .open = OPEN[away] };
    v->want = v->gain;
    int const bend = vary ? (int)((dice(s) >> 12) % (uint32_t)(2 * vary + 1)) - vary : 0;
    v->rate = (uint32_t)((65536 / (FX_RATE / SOUND_RATE)) * (1024 + bend) / 1024);
}

void synth_init(Synth *s, bool small_speaker)
{
    memset(s, 0, sizeof *s);
    s->rng = 1;
    s->small = small_speaker;
    s->duck = s->need = 1 << 20;
}

void synth_stop(Synth *s) { for (int i = 0; i < VOICES; i++) s->v[i].on = 0; s->aboard = s->dread = s->alarm = s->menu = 0; }

void synth_play(Synth *s, Event e)
{
    if (e.type >= EV_COUNT || e.type == EV_NONE || e.type == EV_WAIT || e.type == EV_EMPTY) return;
    const Cue *c = &CUES[e.type];
    int clip = c->clip + (c->count > 1 ? (int)((dice(s) >> 16) % c->count) : 0), gain = 4096, away = 0;
    if (e.type == EV_PING) { clip = SND_PING1 + (e.a >= 3 ? 2 : e.a >= 2 ? 1 : 0); gain = 1500 + 700 * e.a; }
    if (e.type == EV_WAKE && e.dir == C_MIMIC) clip = SND_LID;
    if (e.type == EV_DOOR && !e.a) clip = SND_DOOR_SHUT;
    if (e.type == EV_BREAK || e.type == EV_VENT || e.type == EV_MISS || e.type == EV_NOTICE || e.type == EV_WAKE || e.type == EV_STILT) away = e.a;
    if (e.type == EV_LURE || (e.type == EV_LEVER && e.a)) away = 2;
    start(s, clip, gain, away, c->vary);
}

Mood synth_read_mood(const App *a)
{
    bool const aboard = a->screen == SCR_PLAY || a->screen == SCR_AIM || a->screen == SCR_PACK || a->screen == SCR_MAP
        || a->screen == SCR_CONSOLE || a->screen == SCR_TARGET;
    uint8_t bars[4];
    int dread = 0;
    if (aboard) {
        int const near = game_tracker(&a->g, bars);
        dread = game_hunted(&a->g) ? 3 : near == 3 || a->g.air <= 30 ? 2 : near == 2 ? 1 : 0;
    }
    int const off = a->screen == SCR_TITLE || a->screen == SCR_SETTINGS || a->screen == SCR_HELP ? 1 : a->screen == SCR_SHOP || a->screen == SCR_ROUTE ? 2 : 0;
    return (Mood){ .aboard = aboard, .dread = (uint8_t)dread, .alarm = aboard && a->g.power_cut, .off = (uint8_t)off };
}

void synth_set_mood(Synth *s, Mood m)
{
    bool const aboard = m.aboard;
    int const dread = m.dread;
    /* Off the ship: the wreck ahead, heard from your own airlock. Between ships only its hum. */
    bool const title = m.off == 1, between = m.off == 2;
    if (title && !s->menu) s->creak = FX_RATE * 4;
    s->menu = title;
    if (aboard && !s->aboard) { s->creak = FX_RATE * 5; s->beat = s->siren = 0; }
    s->aboard = m.aboard;
    s->dread = m.dread;
    s->alarm = m.alarm;
    static const uint8_t LOOP[2] = { SND_LOOP_SHIP, SND_LOOP_DREAD };
    static const int16_t DREAD[4] = { 0, 700, 1900, 3800 };
    for (int i = 0; i < 2; i++) {
        Voice *v = &s->v[i];
        v->want = aboard ? i ? DREAD[dread] : 3200 : title ? i ? 1300 : 1900 : between && !i ? 1500 : 0;
        if (v->want && !v->on) {
            *v = (Voice){ .on = 1, .clip = LOOP[i], .loop = 1, .open = 255, .want = v->want, .rate = 65536 / (FX_RATE / SOUND_RATE) };
        }
    }
}

void synth_mood(Synth *s, const App *a) { synth_set_mood(s, synth_read_mood(a)); }

bool synth_silent(const Synth *s)
{
    if (s->aboard || s->menu) return false;
    for (int i = 0; i < VOICES; i++) if (s->v[i].on) return false;
    return true;
}

static void ship_noises(Synth *s, uint32_t frames)
{
    if (!s->aboard && !s->menu) return;
#define DUE(T) ((T) <= frames ? ((T) = 0, true) : ((T) -= frames, false))
    if (s->dread >= 2 && DUE(s->beat)) {
        start(s, SND_HEART, s->dread == 3 ? 4096 : 2600, 0, 0);
        s->beat = s->dread == 3 ? FX_RATE * 6 / 10 : FX_RATE * 11 / 10;
    }
    if (DUE(s->creak)) {
        uint32_t const r = dice(s) >> 16;
        start(s, r % 4 == 3 ? SND_DRIP : SND_CREAK0 + (int)(r % 4), s->menu ? 1700 : 2600, s->menu ? 2 : 0, 120);
        s->creak = FX_RATE * (7 + r % 13);
    }
    if (s->alarm && DUE(s->siren)) { start(s, SND_ALARM, 2600, 1, 0); s->siren = FX_RATE * 5; }
#undef DUE
}

/* All voices added up, before the limiter. */
static int32_t mix(Synth *s)
{
    int32_t sum = 0;
    for (int i = 0; i < VOICES; i++) {
        Voice *v = &s->v[i];
        if (!v->on) continue;
        if (v->gain != v->want) v->gain += v->gain < v->want ? 1 : -1;      /* full scale in 85 ms */
        else if (v->loop && !v->want) { v->on = 0; continue; }
        if (!v->pos) { decode(v); decode(v); decode(v); }
        int32_t const f = (int32_t)(v->frac >> 4), b = v->y[1], c = v->y[2];          /* 0..4095 of the way from b to c */
        int32_t x;
        if (s->small) x = b + ((c - b) * f >> 12);
        else {                          /* a curve through four samples: a straight line adds a fizz of false treble */
            int32_t const a = v->y[0], d = v->y[3];
            int32_t const c1 = (c - a) / 2, c2 = a - (5 * b) / 2 + 2 * c - d / 2, c3 = (d - a) / 2 + (3 * (b - c)) / 2;
            x = (int32_t)((((((int64_t)c3 * f >> 12) + c2) * f >> 12) + c1) * f >> 12) + b;
        }
        v->low += (int32_t)(((int64_t)(x * 16 - v->low) * v->open) >> 8);
        sum += (int32_t)(((int64_t)v->low * v->gain) >> 12);
        v->frac += v->rate;
        while (v->frac >= 65536 && v->on) { v->frac -= 65536; decode(v); }
    }
    if (s->small) {                     /* bass would only eat the little loudness there is */
        s->hp += (sum - s->hp) >> 4;                            /* about 480 Hz */
        sum -= s->hp;
        s->hp2 += (sum - s->hp2) >> 4;
        sum = (sum - s->hp2) * 3;
    }
    return (sum >> 4) * 4 / 3;
}

/* A limiter that sees peaks coming: 64 samples are always waiting in s->mix, so the volume has gone down smoothly by
 * the time a peak is heard, and nothing is ever bent. */
void synth_render(Synth *s, int16_t *out, int frames)
{
    enum { AHEAD = 64, FULL = 1 << 20, RECOVER = FULL / 190,      /* back to full in 250 ms */
           VOLUME = 81 };                                                       /* of everything, in a hundred */
    int32_t const ceiling = s->small ? 20000 : 29000;           /* a tiny speaker rattles long before the numbers run out */
    ship_noises(s, (uint32_t)frames);
    for (int n = 0; n < frames; n++) {
        uint32_t const k = s->at % AHEAD;
        if (!k) {                       /* what waits is heard next, and the block after it is made meanwhile */
            int32_t peak = 1, coming[AHEAD];
            for (int i = 0; i < AHEAD; i++) {
                coming[i] = mix(s);
                int32_t const m = coming[i] < 0 ? -coming[i] : coming[i];
                if (m > peak) peak = m;
            }
            int32_t const next = peak > ceiling ? (int32_t)((int64_t)ceiling * FULL / peak) : FULL;
            int32_t goal = s->duck + RECOVER;
            if (goal > s->need) goal = s->need;
            if (goal > next) goal = next;
            s->slope = (goal - s->duck) / AHEAD;
            s->need = next;
            for (int i = 0; i < AHEAD; i++) { s->hold[i] = s->mix[i]; s->mix[i] = coming[i]; }
        }
        s->duck += s->slope;
        int32_t const y = (int32_t)(((int64_t)s->hold[k] * s->duck) >> 20) * VOLUME / 100;
        out[n] = (int16_t)(y < -32767 ? -32767 : y > 32767 ? 32767 : y);
        s->at++;
    }
}

/* Vibration, only for what threatens you or shakes the ship: a motor that always runs says nothing. */
typedef struct { uint8_t n; Pulse p[4]; } Buzz;
static const Buzz BUZZES[EV_COUNT] = {
    [EV_NOTICE]     = {2, {{20, 60, 55}, {40, 0, 60}}},
    [EV_WINDUP]     = {1, {{30, 0, 60}}},
    [EV_HIT]        = {2, {{70, 40, 80}, {50, 0, 70}}},
    [EV_SHOT]       = {1, {{40, 0, 60}}},
    [EV_BREAK]      = {1, {{50, 0, 60}}},
    [EV_WAKE]       = {1, {{50, 0, 50}}},
    [EV_POWER_CUT]  = {2, {{70, 60, 60}, {40, 0, 40}}},
    [EV_AIR_LOW]    = {2, {{50, 140, 45}, {50, 0, 45}}},
    [EV_DEATH]      = {3, {{80, 40, 80}, {80, 60, 60}, {80, 0, 30}}},
    [EV_WIN]        = {2, {{20, 80, 40}, {60, 0, 60}}},
    [EV_BLAST]      = {2, {{80, 25, 80}, {60, 0, 40}}},
    [EV_BREACH]     = {2, {{80, 10, 80}, {80, 0, 45}}},
    [EV_CRACK]      = {1, {{25, 0, 50}}},
    [EV_FALL]       = {1, {{60, 0, 65}}},
    [EV_KILL]       = {1, {{60, 0, 60}}},
    [EV_BATON]      = {1, {{40, 0, 60}}},
};

int fx_pulses(Event e, Pulse out[4])
{
    if (e.type >= EV_COUNT) return 0;
    const Buzz *b = &BUZZES[e.type];
    for (int i = 0; i < b->n; i++) out[i] = b->p[i];
    return b->n;
}
