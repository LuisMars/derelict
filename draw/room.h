/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Part of draw.c: the room, who is in it and what is happening there. Everything that moves is worked out
 * from the time and the app's list of events. The little that is remembered here (who was drawn where, how lit
 * each tile was) only smooths things: with a new game or a jump in time it starts again. */
#pragma once
#include <math.h>
#include "pixels.h"

static bool doorlike(int t) { return (t >= T_DOOR_OPEN && t <= T_DOOR_SEALED) || t == T_DOOR_BOLTED; }
static int tile_at(const Game *g, int x, int y)
{
    return x < 0 || y < 0 || x >= WORLD || y >= WORLD ? T_VOID : g->tile[y][x];
}
static bool solid(int t) { return t == T_WALL || t == T_WEAK_WALL || t == T_VOID || doorlike(t) || t == T_AIRLOCK; }
enum { STEADY = 0x80, DEAD = 0x40, PLUG = 1, ON_PLUG = T_COUNT };        /* marks in Game.data: cables, floor over a gap, a box on that floor. As in core */
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ------------------------------------------------------------ what is remembered between frames */

typedef struct { int x, y, fx, fy; } Mover;                         /* now, and where this step began; world pixels */
static struct {
    const App *a;
    uint32_t seed, now, move_ms, room_ms, name_ms;
    uint8_t  room;
    uint8_t  seen[C_KINDS];                                         /* how clearly each creature shows */
    uint8_t  wind[C_KINDS]; bool leapt[C_KINDS];                    /* it was crouching for a leap when this turn began */
    uint32_t gas_ms; int gas_x, gas_y; uint16_t burnt_gas;          /* when a galley went up, and from where */
    uint32_t caught;                                                /* when your light last stopped the shade in mid blow */
    Mover    who[1 + C_KINDS];                                      /* the player, then the creatures */
    int      lx, ly, beam;                                          /* the torch: where, and which way, 65536 to the turn */
    struct { uint8_t room, x, y; uint32_t ms; } burnt[6];           /* where something went off */
    uint8_t  burnt_next, scorched[ROOM][ROOM];                      /* and where the deck has been on fire */
    uint32_t goal_key; uint8_t goal, gx, gy, act, bars[4]; int8_t side;
    const char *goal_text, *act_text;
    uint8_t  px[PREVIEW_MAX], py[PREVIEW_MAX]; uint8_t preview;
    /* worked out each frame */
    int      ox, oy;                                                /* where the room's corner is, shake included */
    int      dim, alarm;                                            /* stutter 0..256; red light 0..255 */
    bool     cold, bright, dying, black;                                   /* no air; the setting for a room you can see all of; the lights of the medbay are going out;
                                                                     * the suit is dark: only what has light of its own shows */
    int      lamp; bool lamp_off; uint32_t lamp_ms;                 /* your lamp 0..256, and when it was last switched */
} S;

enum { STEP_MS = 150, FADE_MS = 130 };

static uint32_t since(uint32_t now, uint32_t ms) { return (int32_t)(now - ms) < 0 ? 0 : now - ms; }

/* The latest event of this kind, on this tile if x is given, not older than len; else NULL. */
static const Event *recent(const App *a, uint32_t now, int type, int x, int y, uint32_t len, uint32_t *age)
{
    const Event *best = NULL;
    *age = len;
    for (int i = 0; i < FX_MAX; i++) {
        const Event *e = &a->fx[i].e;
        if (e->type != type || (x >= 0 && (e->x != x || e->y != y)) || (int32_t)(now - a->fx[i].ms) < 0 || now - a->fx[i].ms >= len) continue;
        if (now - a->fx[i].ms < *age) { best = e; *age = now - a->fx[i].ms; }
    }
    return best;
}

/* The way to the goal, what blue would hit and what the tracker hears take a search: once a turn will do. */
static bool in_this_room(const Game *g, const Event *e);
/* How far the fire in a galley full of gas has run, in pixels; 0 when it is over. */
static int gas_wave(const App *a, uint32_t now)
{
    int const t = (int)since(now, S.gas_ms);
    return a->calm || t >= 460 || a->g.room_kind[a->g.room] != R_GALLEY ? 0 : 12 + t * 9 / 10;
}

static void find_ways(const App *a)
{
    const Game *g = &a->g;
    Act const act = game_act(g);
    uint32_t key = 2166136261u;
    const uint8_t what[] = { g->px, g->py, g->dir, g->room, g->keycard, g->part, g->breakers, g->hidden, (uint8_t)g->turn, (uint8_t)(g->turn >> 8),
                             (uint8_t)act, g->live[g->room], g->power, (uint8_t)(a->move_ms), (uint8_t)(a->move_ms >> 8), (uint8_t)g->c[0].x, g->c[0].y, g->c[1].x, g->c[1].y, g->c[2].x, g->c[2].y, (uint8_t)(a->no_guide | g->lamp_off << 1), 1 };
    for (size_t i = 0; i < sizeof what; i++) key = (key ^ what[i]) * 16777619u;
    if (key != S.goal_key) {
        int x = 0, y = 0, side = -1;
        S.goal = (uint8_t)game_goal(g, &x, &y, &side);
        if (a->no_guide || g->lamp_off) { S.goal = 0; side = -1; }
        S.gx = (uint8_t)x; S.gy = (uint8_t)y; S.side = (int8_t)side;
        S.preview = (uint8_t)game_preview(g, S.px, S.py);
        S.act = (uint8_t)act;
        S.goal_text = app_goal_text(a);
        S.act_text = app_act_text(a);
        game_tracker(g, S.bars);
        S.goal_key = key;
    }
}

static void remember(const App *a, uint32_t now)
{
    const Game *g = &a->g;
    bool const fresh = S.a != a || S.seed != g->seed || (int32_t)(now - S.now) < 0 || now - S.now > 1000;
    bool const moved_room = !fresh && S.room != g->room;
    int const dt = fresh ? 1000 : (int)(now - S.now);
    int const rx = room_x(g->room), ry = room_y(g->room);

    if (fresh) { S.caught = now - 5000; memset(S.burnt, 0, sizeof S.burnt); S.goal_key = 0; S.room_ms = now - 1000; }
    if (moved_room) S.room_ms = now;
    if (moved_room || (fresh && S.a == a && S.seed != g->seed)) S.name_ms = now; else if (fresh) S.name_ms = now - 5000;
    if (moved_room || fresh) memset(S.scorched, 0, sizeof S.scorched);
    for (int j = 1; j < ROOM - 1; j++) for (int i = 1; i < ROOM - 1; i++) if (g->fire[ry + j][rx + i]) S.scorched[j][i] = 1;

    /* Each turn starts a walk from where everyone was drawn, or from where the rules had them. */
    bool const start = fresh || S.move_ms != a->move_ms;
    uint32_t const age = a->move_ms ? since(now, a->move_ms) : STEP_MS;
    int const t = age >= STEP_MS ? 256 : (int)age * 256 / STEP_MS, e = (3 * t - (t * t >> 8)) / 2;
    for (int k = 0; k <= C_KINDS; k++) {
        Mover *m = &S.who[k];
        int const tx = (k ? g->c[k - 1].x : g->px) * ART, ty = (k ? g->c[k - 1].y : g->py) * ART;
        if (start) {
            int const wx = (k ? a->was.cx[k - 1] : a->was.px) * ART, wy = (k ? a->was.cy[k - 1] : a->was.py) * ART;
            bool const near = !fresh && abs(m->x - wx) + abs(m->y - wy) <= 40;
            m->fx = near ? m->x : wx;
            m->fy = near ? m->y : wy;
        }
        if (!a->move_ms || abs(m->fx - tx) + abs(m->fy - ty) > 3 * ART) { m->fx = tx; m->fy = ty; }
        m->x = m->fx + (tx - m->fx) * e / 256;
        m->y = m->fy + (ty - m->fy) * e / 256;
    }
    for (int k = 0; k < C_KINDS; k++) {
        if (start && !fresh && k == C_SHADE && S.wind[k] && !g->c[k].wind && g->c[k].on && !g->c[k].stun && game_in_beam(g, g->c[k].x, g->c[k].y)) S.caught = now;
        if (start) S.leapt[k] = !fresh && S.wind[k] == 3 && !g->c[k].wind;
        S.wind[k] = g->c[k].wind;
        int const want = g->c[k].on && game_visible(g, &g->c[k]) ? 255 : 0, step = dt * 255 / FADE_MS, v = S.seen[k];
        S.seen[k] = (uint8_t)(fresh ? want : v < want ? (v + step > want ? want : v + step) : (v - step < want ? want : v - step));
    }

    /* the torch points where you look, or where it is leant, and swings there in about 120 ms */
    static const uint8_t quarter[4] = { 192, 0, 64, 128 };
    int const want = quarter[(g->lean ? g->lean - 1 : g->dir) & 3] << 8, turn = (int16_t)(want - S.beam), most = a->calm || fresh ? 65536 : dt * 140;
    S.beam = (S.beam + clampi(turn, -most, most)) & 0xFFFF;
    S.lx = (S.who[0].x - rx * ART + HALF) & ~1;
    S.ly = (S.who[0].y - ry * ART + HALF + 4) & ~1;

    for (int i = 0; i < FX_MAX; i++) {          /* scorch marks stay for as long as we remember them */
        const Event *b = &a->fx[i].e;
        if ((b->type != EV_BLAST && b->type != EV_MINE) || now - a->fx[i].ms > 3000) continue;
        bool known = false;
        for (int n = 0; n < 6; n++) known |= S.burnt[n].x == b->x && S.burnt[n].y == b->y;
        if (known) continue;
        S.burnt[S.burnt_next].x = b->x; S.burnt[S.burnt_next].y = b->y; S.burnt[S.burnt_next].ms = a->fx[i].ms;
        S.burnt_next = (uint8_t)((S.burnt_next + 1) % 6);
    }

    if (S.a != a || S.seed != g->seed) { S.lamp_ms = now - 1000; S.lamp_off = game_dark(g); }
    if (S.a != a || S.seed != g->seed) { S.gas_ms = now - 5000; S.burnt_gas = g->burnt; }
    if (S.burnt_gas != g->burnt) {
        uint32_t age;
        const Event *e = recent(a, now, EV_FIRE, -1, 0, 600, &age);
        S.gas_ms = now; S.burnt_gas = g->burnt;
        S.gas_x = e && in_this_room(g, e) ? (e->x - rx) * ART + HALF : ROOM_PX / 2;
        S.gas_y = e && in_this_room(g, e) ? (e->y - ry) * ART + HALF : ROOM_PX / 2;
    }
    if (S.lamp_off != game_dark(g)) { S.lamp_ms = now; S.lamp_off = game_dark(g); }
    find_ways(a);
    S.a = a; S.seed = g->seed; S.now = now; S.room = g->room; S.move_ms = a->move_ms;
}

/* Where a height in the room, in pixels from its top, is on screen: the near doorway is drawn a little higher. */
static int row_y(int y) { int const over = y - (ROOM - 2) * ART; return S.oy + y - (over > 0 ? over * 16 / ART : 0); }

/* Screen position of a world tile, false when it is not in the room shown. */
static bool on_screen(const Game *g, int wx, int wy, int *sx, int *sy)
{
    int i = wx - room_x(g->room), j = wy - room_y(g->room);
    if (i < 0 || j < 0 || i >= ROOM || j >= ROOM) return false;
    *sx = S.ox + i * TILE_PX;
    *sy = row_y(j * TILE_PX);
    return true;
}

/* ------------------------------------------------------------ the light of the whole room */

/* How hard each event shakes the room, in pixels, and for how long. */
static int shake_of(int type)
{
    switch (type) {
    case EV_BLAST: case EV_BREACH: return 7;
    case EV_HIT: case EV_MINE: return 5;
    case EV_CRUSH: return 4;
    case EV_KILL: return 3;
    case EV_FORCE: case EV_BREAK: case EV_LEVER: case EV_SHOT: return 2;
    default: return 0;
    }
}

/* How long a pushed box is on its way over n tiles. */
static int slide_ms(int n) { return n > 1 ? 90 * n + 60 : STEP_MS; }

static bool in_this_room(const Game *g, const Event *e)
{
    int const i = e->x - room_x(g->room), j = e->y - room_y(g->room);
    return i >= 0 && j >= 0 && i < ROOM && j < ROOM;
}

static void set_mood(const App *a, uint32_t now)
{
    const Game *g = &a->g;
    int shake = 0;
    uint32_t age;
    S.dim = 256; S.alarm = 0;
    S.cold = g->breach[g->room] == AIRLESS;
    S.black = g->lamp_off && g->room_kind[g->room] != R_CORE;       /* the core lights its own room */
    S.bright = a->contrast && !S.black;
    int const since_lamp = a->calm ? 9999 : (int)since(now, S.lamp_ms);               /* it catches at the second try, and dies away */
    S.dying = false;
    if (game_dark(g) && !g->lamp_off && since_lamp < 420) S.lamp = since_lamp < 70 ? 256 : since_lamp < 140 ? 90 : since_lamp < 230 ? 220 : since_lamp < 330 ? 40 : 140;       /* the core puts it out */
    else S.lamp = game_dark(g) ? clampi(256 - since_lamp * 256 / 180, 0, 256) & ~15 : since_lamp < 60 ? 190 : since_lamp < 150 ? 30 : since_lamp < 200 ? 150 : 256;
    for (int i = 0; i < FX_MAX; i++) {
        const Event *e = &a->fx[i].e;
        if (!e->type || (int32_t)(now - a->fx[i].ms) < 0) continue;
        int const old = (int)(now - a->fx[i].ms);
        if (old > 1200) continue;
        bool const here = in_this_room(g, e);
        int const s = here ? shake_of(e->type) : e->type == EV_BLAST ? 2 : 0, len = e->type == EV_BREACH ? 900 : 320;
        if (old < len) { int const k = s * (len - old) / len; if (k > shake) shake = k; }
    }
    uint32_t const h = hash(now / 33, 7);
    if (a->calm || !shake) shake = 0;
    S.ox = ROOM_LEFT + (shake ? (int)(h % (unsigned)(2 * shake + 1)) - shake : 0);
    S.oy = ROOM_TOP + (shake ? (int)(h / 64 % (unsigned)(2 * shake + 1)) - shake : 0);

    if (g->power_cut) {
        /* The lamps stutter twice, go out, and then the alarm breathes for the rest of the ship. */
        static const uint16_t stutter[9] = { 256, 90, 90, 230, 230, 60, 60, 120, 200 };
        int breath = isin((int)(now * 1024 / 2600)) + 256;                    /* 0..512 */
        S.alarm = a->calm ? 120 : 60 + breath * 150 / 512;
        if (recent(a, now, EV_POWER_CUT, -1, 0, 1080, &age)) {
            if (!a->calm) S.dim = stutter[age / 120 % 9];
            S.dying = age < 760 && !a->calm && g->room_kind[g->room] == R_MEDBAY;
            S.alarm = age < 760 ? 0 : 60 + (S.alarm - 60) * ((int)age - 760) / 320;
        }
    }
    for (int i = 0; i < FX_MAX && !a->calm; i++) {                  /* a box that slid into something */
        const Event *e = &a->fx[i].e;
        int const old = (int)(now - a->fx[i].ms) - slide_ms(e->a);
        if (e->type == EV_PUSH && e->a > 1 && old >= 0 && old < 160 && in_this_room(g, e)) S.oy += old < 60 ? 2 : old < 110 ? -1 : 1;
    }
    int const left = g->breach[g->room];
    if (left && left != AIRLESS) {              /* it opens in 1..3 turns: a warning light, faster at the end */
        int const beat = isin((int)(now * 1024 / (left == 1 ? 700u : left == 2 ? 1000u : 1400u))) + 256;
        S.alarm = a->calm ? 160 : 60 + beat * 170 / 512;
    }
}

/* ------------------------------------------------------------ light */

/* Coarse and cheap: the light is worked out for one point every 4 or 5 pixels (LS of them to a tile). Each lamp sends 256
 * rays through the tiles into a table of how far it sees that way, which gives shadows; five neighbouring rays make their
 * edges soft. A pixel is then one lookup: the level between the points, an ordered dither, and a step up or down for the
 * way it faces, against the colour. Blocks whose light did not change stay as they are in `back`. */
#define ROOM_END 424                            /* the near wall goes on behind the bottom band */
#define NEAR 16                                 /* so the doorway in it is drawn this much higher */
enum { LS = 9, POINTS = ROOM * LS + 1, LEVELS_ = 32, PAD = 20 };        /* PAD: room below and above for the way a pixel faces */
static const uint8_t STEP_AT[LS + 1] = { 0, 4, 8, 12, 16, 20, 24, 28, 33, 38 };
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define ROOMY EXT_RAM_BSS_ATTR                  /* the Dot's fast RAM is too small for a picture */
#else
#define ROOMY
#endif
ROOMY static uint16_t back[SCREEN_W * SCREEN_H];      /* the lit room and the bands, finished */
static struct {
    int16_t  map[POINTS][POINTS];               /* light, 0..255 and more */
    uint8_t  hue[POINTS][POINTS];               /* how much of it is fire */
    uint32_t was[ROOM * LS][ROOM * LS];         /* the light each block was last drawn with */
    int16_t  what[ROOM][ROOM];                  /* the door or deck each tile was last drawn with */
    uint8_t  far[ROOM_PX / 4 + 2][ROOM_PX / 4 + 2], angle[ROOM_PX / 4 + 2][ROOM_PX / 4 + 2];    /* of an offset of 4 px steps */
    uint8_t  ready;                             /* rows of the two tables above that are made */
    uint8_t  stale[ROOM][ROOM], wave;           /* tiles still to be done in new colours, and how far from you that has come */
    bool     burns;                             /* the table for fire is made */
    uint32_t room_key, map_key;
    int16_t  at[POINTS];                        /* where each point is, in pixels from the corner of the room */
    uint32_t mood_key;
    uint16_t deck[3][LEVELS_ + 2 * PAD][32];    /* under the torch, by fire, under an emergency lamp: light, colour */
    uint16_t leaf[LEVELS_ + 1][256];            /* doors keep the colours of things */
    uint16_t pale[256], eyes[256], frost[256];
    uint32_t bands[2];                          /* what the bands in back show */
} L;

/* What seems to stand there: a mimic is a crate to the light too. */
static int seems(const Game *g, int x, int y) { return game_mimic_at(g, x, y) ? T_CRATE : g->tile[y][x]; }

static bool blocks_light(int t)
{
    return solid(t) ? t != T_DOOR_OPEN && t != T_DOOR_BROKEN : t == T_MACHINE || t == T_LOCKER || t == T_TERMINAL || t == T_BOX || t == T_WEIGHT_BOX || t == T_CRATE
        || t == T_BARREL || t == T_WEIGHT_BARREL;
}

static int root(int v)                          /* the whole part of a square root */
{
    int r = 0;
    for (int b = 1 << 10; b; b >>= 1) if ((r + b) * (r + b) <= v) r += b;
    return r;
}

/* A colour under the light t, 0..1. No light at all leaves a cold hint of large shapes, or with bright set a room that is
 * dim, cool and a little grey; full light is bright and warm.
 * how: 0 the torch, 1 fire, 2 the torch where there is no air, 3 the core, 4 the medbay's own lamps. red: how far the alarm is up, 0..1. */
static uint16_t under(const uint8_t rgb[4], float t, int how, float red, bool bright)
{
    if (S.black) red = 0;                       /* not even the alarm shows you the room */
    float const base = S.black ? 0.24f * (t < 0.10f ? t * 10 : 1) : 0.22f + 0.40f * red;        /* black, but for where some light falls */
    float const w = t * t * (3 - 2 * t), k = bright ? 0.62f + 2.5f * t * sqrtf(t) : base + (2.95f - 0.40f * red) * t * t, dim = bright ? 1 : S.black ? 0 : 0.3f, keep = 0.62f + 0.38f * w;
    static const float full[5][3] = { { 1.20f, 1.00f, 0.74f }, { 1.38f, 0.74f, 0.34f }, { 0.86f, 1.00f, 1.14f }, { 1.40f, 0.52f, 1.02f }, { 1.02f, 1.08f, 1.05f } };
    float dark[3] = { 0.66f, 0.80f, 1.06f };
    if (red > 0) { dark[0] = 0.66f + 1.5f * red; dark[1] = 0.80f - 0.42f * red; dark[2] = 1.06f - 0.66f * red; }
    float const c[3] = { rgb[0] / 255.0f, rgb[1] / 255.0f, rgb[2] / 255.0f }, grey = c[0] * 0.3f + c[1] * 0.6f + c[2] * 0.1f;
    static const float lift[3] = { 0.014f, 0.022f, 0.034f };
    float o[3];
    for (int i = 0; i < 3; i++) {
        float v = (grey + (c[i] - grey) * keep) * k * (dark[i] + (full[how][i] - dark[i]) * w) + lift[i] * dim * (1 - w);
        if (rgb[3] && v < c[i] * 0.8f) v = c[i] * 0.8f;             /* it glows by itself */
        v = v / (1 + 0.22f * v) * 1.10f;                            /* the brightest bend over instead of burning out */
        o[i] = v < 0 ? 0 : v > 1 ? 1 : v;
    }
    return (uint16_t)((int)(o[0] * 31 + 0.5f) << 11 | (int)(o[1] * 63 + 0.5f) << 5 | (int)(o[2] * 31 + 0.5f));
}
static uint16_t darker(uint16_t c, int k) { return mix(0, c, k); }

/* Distances and angles for the lamps: a few rows with every frame of a menu, so that the first room does not wait. */
static void make_tables(int rows)
{
    enum { N = ROOM_PX / 4 + 2 };
    if (!L.ready) for (int n = 0; n < POINTS; n++) L.at[n] = (int16_t)(n / LS * ART + STEP_AT[n % LS]);
    for (; L.ready < N && rows > 0; L.ready++, rows--) {
        int const y = L.ready;
        for (int x = 0; x < N; x++) {
            L.far[y][x] = (uint8_t)clampi(root((x * x + y * y) * 4), 0, 255);
            int lo = 0, hi = 65;                                    /* a quarter turn is 64 */
            while (hi - lo > 1) { int const m = (lo + hi) / 2; if (isin(m * 4) * x <= icos(m * 4) * y) lo = m; else hi = m; }
            L.angle[y][x] = (uint8_t)lo;
        }
    }
}

/* One table of colours: how as in under(). */
static void colour_table(const App *a, int which, int how)
{
    const Game *g = &a->g;
    int const kind = g->room_kind[g->room] % R_KINDS, red = (int)(L.mood_key >> 2 & 15);
    for (int l = 0; l < LEVELS_ + 2 * PAD; l++) {
        if (l && l < PAD) continue;             /* below the dimmest light only shade is left: made from that row */
        float t = (float)(l - PAD) / (LEVELS_ - 1);
        if (S.bright && t < 0.35f) t = 0.35f;
        t = t < 0 ? 0 : t > 1.15f ? 1.15f : t;
        for (int c = 0; c < 32; c++) L.deck[which][l][c] = l > PAD && t >= 1.15f && l > PAD + 36 ? L.deck[which][l - 1][c] : under(room_rgb[kind ? kind - 1 : 0][c], t, how, (float)red / 8, S.bright);
    }
    for (int l = PAD - 1; l >= 0; l--) for (int c = 0; c < 32; c++) L.deck[which][l][c] = darker(L.deck[which][PAD][c], 32 - (PAD - l) * 9 / 8);
}

/* The colours of the room, made anew when its mood changes. The tiles then follow in a wave from where you stand, some
 * with each frame, and the next change waits for the end of it. A new room starts black and comes up the same way. */
static void set_colours(const App *a)
{
    const Game *g = &a->g;
    make_tables(999);
    int const kind = g->room_kind[g->room] % R_KINDS, red = S.alarm ? 3 + 2 * clampi((S.alarm - 60) / 50, 0, 2) : 0;     /* the alarm breathes in steps */
    uint32_t const key = 1u + (uint32_t)S.bright * 2u + (uint32_t)S.black * 0x100000u + (uint32_t)red * 4 + (uint32_t)S.cold * 64u + (uint32_t)kind * 256u, room = 1u + g->room + g->seed * 16u;
    bool const other = room != L.room_key;
    if (L.wave < 20) L.wave++;
    if (!other && (key == L.mood_key || L.wave < 17)) return;
    L.mood_key = key; L.room_key = room; L.burns = false;
    memset(L.stale, 1, sizeof L.stale);
    L.wave = 2;
    if (other) for (int y = ROOM_TOP; y < ROOM_END; y++) memset(back + y * SCREEN_W, 0, SCREEN_W * sizeof *back);
    colour_table(a, 0, S.cold ? 2 : 0);
    colour_table(a, 2, kind == R_CORE ? 3 : kind == R_MEDBAY ? 4 : 2);
    for (int l = 0; l <= LEVELS_; l++) {
        int const u = clampi(l * 256 / (LEVELS_ - 1), S.bright ? 90 : 0, 256);
        const uint16_t *const own = spr_light[!S.bright ? LV_OWN + clampi(u / 30, 0, 7) : u < 50 ? LV_DIM : LV_OWN + clampi(4 + (u - 50) / 24, 4, 7)];
        for (int c = 0; c < 256; c++) {
            if (S.black && l < 2) { L.leaf[l][c] = 0; continue; }
            if (!spr_scenery[c]) { L.leaf[l][c] = own[c]; continue; }
            uint16_t const p = spr_palette[c];
            uint8_t const rgb[4] = { (uint8_t)((p >> 11) * 255 / 31), (uint8_t)((p >> 5 & 63) * 255 / 63), (uint8_t)((p & 31) * 255 / 31), 0 };
            L.leaf[l][c] = under(rgb, (float)u / 256, S.cold ? 2 : 0, (float)red / 8, S.bright);
        }
    }
    for (int c = 0; c < 256; c++) {             /* a creature in the dark: pale, but what is red in it glows */
        uint16_t const p = spr_palette[c];
        int const R = p >> 11, G = p >> 6 & 31, B = p & 31;
        L.frost[c] = mix(spr_light[LV_OWN + 6][c], RGB(190, 226, 240), 10);
        L.eyes[c] = R == 27 && G == 28 && B == 26 ? p : R > 19 && B > 26 && G > 22 ? spr_light[LV_OWN + 1][c] : 0;        /* the shade: a hole with two eyes */
        L.pale[c] = R > 17 && R > 2 * G && R > 2 * B ? p : spr_light[LV_OWN + 3][c];
    }
}

/* One lamp at x, y of the room. power 255 is full; reach in pixels; dir 0..255 clockwise from east for a beam, -1 for all round. */
static void lamp(const App *a, int lx, int ly, int power, int reach, int dir, bool fire)
{
    const Game *g = &a->g;
    static int16_t sees[256], least[256], most[256];                /* how far each ray goes, in 2 px; and the rays beside it */
    static uint8_t cone[256], fall[256];
    int const rx = room_x(g->room), ry = room_y(g->room), spill = S.bright ? 30 : 8;
    for (int q = 0; q < 256; q++) {
        int const vx = icos(q * 4), vy = isin(q * 4);               /* 256 long */
        /* from tile to tile: the next side of the tile this ray meets, across and down */
        int i = clampi(lx / ART, 0, ROOM - 1), j = clampi(ly / ART, 0, ROOM - 1), at = 0, d = 999;
        int const ax = abs(vx) + 1, ay = abs(vy) + 1, dx = ART * 256 / ax, dy = ART * 256 / ay;
        int nx = (vx > 0 ? (i + 1) * ART - lx : lx - i * ART) * 256 / ax, ny = (vy > 0 ? (j + 1) * ART - ly : ly - j * ART) * 256 / ay;
        for (int n = 0; n < 24 && at < reach; n++) {
            if (nx < ny) { at = nx; nx += dx; i += vx > 0 ? 1 : -1; } else { at = ny; ny += dy; j += vy > 0 ? 1 : -1; }
            if (i < 0 || j < 0 || i >= ROOM || j >= ROOM) { d = at / 2; break; }
            int const t = seems(g, rx + i, ry + j);
            if (!blocks_light(t)) continue;
            if (solid(t)) { d = at / 2 + 14; break; }               /* it lights the wall itself */
            int const ox = i * ART + HALF - lx, oy = j * ART + HALF - ly, along = (ox * vx + oy * vy) >> 8, beside = abs(ox * vy - oy * vx) >> 8;
            if (beside < 15 && along > 8) { d = along / 2 + 3; break; }
        }
        sees[q] = (int16_t)d;
        int const off = dir < 0 ? 0 : abs((int8_t)(q - dir));
        cone[q] = (uint8_t)(off < 20 ? 255 : off > 54 ? spill : spill + (54 - off) * (54 - off) * (255 - spill) / 1156);
    }
    for (int k = 0; k < C_KINDS; k++) {         /* creatures stand in the light */
        if (S.seen[k] < 128 || game_disguised(&g->c[k])) continue;
        int const ox = S.who[k + 1].x - rx * ART + HALF - lx, oy = S.who[k + 1].y - ry * ART + HALF + 6 - ly, d = root(clampi(ox * ox + oy * oy, 0, 1 << 20));
        if (d < 14 || d >= reach) continue;
        for (int q = 0; q < 256; q++) {
            int const vx = icos(q * 4), vy = isin(q * 4);
            if (ox * vx + oy * vy > 0 && abs(ox * vy - oy * vx) >> 8 < 9 && d / 2 + 3 < sees[q]) sees[q] = (int16_t)(d / 2 + 3);
        }
    }
    for (int q = 0; q < 256; q++) {
        least[q] = most[q] = sees[q];
        for (int k = -4; k <= 4; k += 2) { int const s = sees[(uint8_t)(q + k)]; if (s < least[q]) least[q] = (int16_t)s; if (s > most[q]) most[q] = (int16_t)s; }
    }
    int const R = clampi(reach / 2, 1, 255);
    for (int d = 0; d < 256; d++) { int const q = d >= R ? 0 : 256 - d * 256 / R; fall[d] = (uint8_t)clampi(q * (320 - q / 4) / 256, 0, 255); }

    for (int n = 0; n < POINTS; n++) {
        int const y = L.at[n] - ly, ay = abs(y) >> 2;
        if (abs(y) >= reach) continue;
        const uint8_t *const far = L.far[ay], *const angle = L.angle[ay];
        int16_t *const map = L.map[n];
        int m0 = 0, m1 = POINTS;
        while (m0 < POINTS && lx - L.at[m0] >= reach) m0++;
        while (m1 > m0 && L.at[m1 - 1] - lx >= reach) m1--;
        for (int m = m0; m < m1; m++) {
            int const x = L.at[m] - lx, ax = abs(x) >> 2, d = far[ax];
            if (d >= R) continue;
            uint8_t const turn = angle[ax], q = (uint8_t)(x >= 0 ? (y >= 0 ? turn : -turn) : (y >= 0 ? 128 - turn : 128 + turn));
            int v = (power * fall[d] >> 8) * cone[q] >> 8;
            if (dir >= 0 && d < 36) { int const pool = power * (36 - d) * (36 - d) / (S.bright ? 1700 : 4600); if (pool > v) v = pool; }        /* and a soft pool at the feet */
            if (v < 6 || d >= most[q]) continue;
            if (d > least[q] - 5) {             /* the edge of a shadow */
                int see = 0;
                for (int k = -4; k <= 4; k += 2) see += clampi((sees[(uint8_t)(q + k)] - d) * 12, 0, 51);
                v = v * see >> 8;
            }
            map[m] = (int16_t)(map[m] + v);
            if (fire) L.hue[n][m] = (uint8_t)clampi(L.hue[n][m] + v * 2, 0, 239);
        }
    }
}

static int core_beat(const App *a, uint32_t now) { return a->calm ? 150 : (96 + (isin((int)(now * 1024 / 3400 & 1023)) + 256) * 120 / 512) & ~7; }       /* its slow pulse */
static int lit_tile(const Game *g, int i, int j)
{
    if (g->room_kind[g->room] == R_MEDBAY) return S.dying || (g->flag[room_y(g->room) + ROOM / 2][room_x(g->room) + ROOM / 2] & F_LIT);       /* walls and all */
    return i >= 0 && j >= 0 && i < ROOM && j < ROOM && (g->flag[room_y(g->room) + j][room_x(g->room) + i] & F_LIT) ? 1 : 0;
}

/* All the lamps there are now. */
static void light_map(const App *a, uint32_t now)
{
    const Game *g = &a->g;
    int const rx = room_x(g->room), ry = room_y(g->room);
    uint32_t key = 2166136261u;
    int const flick = a->calm ? 0 : (int)(hash(now / 260, 3) & 7) - 4;
#define STIR(V) (key = (key ^ (uint32_t)(V)) * 16777619u)
    STIR(S.lx); STIR(S.ly); STIR(S.beam >> 8); STIR(flick); STIR(S.dim); STIR(S.cold); STIR(g->room); STIR(g->gear); STIR(g->seed); STIR(S.bright); STIR(g->hidden); STIR(S.lamp); STIR(S.dying);
    int const core = g->room_kind[g->room] == R_CORE ? core_beat(a, now) : 0;
    STIR(core);
    for (int j = 0; j < ROOM; j++) for (int i = 0; i < ROOM; i++) STIR(blocks_light(seems(g, rx + i, ry + j)) | (g->flag[ry + j][rx + i] & F_LIT) << 1 | (S.black && g->flag[ry + j][rx + i] & (F_SEEN | F_VIS) ? 8 : 0));
    for (int k = 0; k < C_KINDS; k++) if (S.seen[k] >= 128 && !game_disguised(&g->c[k])) { STIR(S.who[k + 1].x); STIR(S.who[k + 1].y); }
    struct { int x, y, power, reach; } flare[3];
    int n = 0;
    for (int i = 0; i < FX_MAX && n < 3 && !a->calm; i++) {         /* short lights throw shadows too */
        const Event *e = &a->fx[i].e;
        int const age = (int)(now - a->fx[i].ms);
        int const len = e->type == EV_BLAST ? 520 : e->type == EV_MINE ? 380 : e->type == EV_SHOT ? 170 : e->type == EV_CRUSH || e->type == EV_FORCE ? 200 : 0;
        if (!len || age < 0 || age >= len || !in_this_room(g, e)) continue;
        bool const shot = e->type == EV_SHOT, big = e->type == EV_BLAST;
        flare[n].x = ((shot ? a->fx[i].fromx : e->x) - rx) * ART + HALF; flare[n].y = ((shot ? a->fx[i].fromy : e->y) - ry) * ART + HALF;
        flare[n].power = ((big ? 330 : 230) * (len - age) / len) & ~7; flare[n].reach = big ? 330 : shot ? 230 : 150;
        STIR(flare[n].x); STIR(flare[n].y); STIR(flare[n].power); n++;
    }
    /* what burns: one lamp for the fire nearest to you and one for the part of it furthest from that */
    int fx[2] = { 0, 0 }, fy[2] = { 0, 0 }, far[2] = { 9999, 0 }, burning = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int j = 1; j < ROOM - 1; j++)
            for (int i = 1; i < ROOM - 1; i++) {
                if (!g->fire[ry + j][rx + i]) continue;
                burning += !pass;
                int const x = i * ART + HALF, y = j * ART + HALF, dx = x - (pass ? fx[0] : S.lx), dy = y - (pass ? fy[0] : S.ly), d = (dx * dx + dy * dy) >> 4;
                if (pass ? d > far[1] : d < far[0]) { far[pass] = d; fx[pass] = x; fy[pass] = y; }
            }
    int const fires = !burning ? 0 : far[1] > 100 * 100 >> 4 ? 2 : 1, dance = a->calm ? 0 : (int)(hash(now / 120, 11) & 3) * 8;
    STIR(fires); STIR(burning); STIR(fires ? dance : 0);
    if (key == L.map_key) return;               /* nothing moved: the map is still right */
    L.map_key = key;
    memset(L.map, 0, sizeof L.map);
    memset(L.hue, 0, sizeof L.hue);
    if (!g->hidden && S.lamp) lamp(a, S.lx, S.ly, (((250 + flick) * S.dim >> 8) * (S.cold ? 220 : 256) >> 8) * S.lamp >> 8, has_gear(g, U_TORCH) ? 470 : 370, S.beam >> 8, false);
    if (S.lamp < 256 || g->hidden) {            /* without the lamp: what is right beside you, cold and dim */
        for (int y = 0; y < POINTS; y++) for (int x = 0; x < POINTS; x++) L.hue[y][x] = L.map[y][x] < 40 ? 255 : 0;
        lamp(a, S.lx, S.ly, 150, 106, -1, false);          /* two tiles, as far as you see and are seen */
        for (int y = 0; y < POINTS; y++) for (int x = 0; x < POINTS; x++) if (!L.map[y][x]) L.hue[y][x] = 0;
    }
    if (core) {                                 /* the core lights its own room */
        for (int y = 0; y < POINTS; y++) for (int x = 0; x < POINTS; x++) if (L.map[y][x] < 40) L.hue[y][x] = 255;
        lamp(a, ROOM_PX / 2, ROOM_PX / 2, core, 290, -1, false);
        for (int y = 0; y < POINTS; y++) for (int x = 0; x < POINTS; x++) if (!L.map[y][x]) L.hue[y][x] = 0;
    }
    for (int i = 0; i < n; i++) lamp(a, flare[i].x, flare[i].y, flare[i].power, flare[i].reach, -1, true);
    for (int i = 0; i < fires; i++) lamp(a, fx[i], fy[i], clampi(130 + burning * 14, 0, 220) - dance, 150 + clampi(burning * 12, 0, 90), -1, true);
    if (n || fires) if (!L.burns) { colour_table(a, 1, 1); L.burns = true; }
    /* Emergency lamps: the rules say which tiles they reach, where anything can see you. A cold pool with a soft edge. */
    for (int y = 1; y < POINTS - 1; y++)
        for (int x = 1; x < POINTS - 1; x++) {
            int const u = L.at[x] - HALF, v = L.at[y] - HALF, i = (u + ART) / ART - 1, j = (v + ART) / ART - 1, fu = u - i * ART, fv = v - j * ART;
            int const p = lit_tile(g, i, j), q = lit_tile(g, i + 1, j), r = lit_tile(g, i, j + 1), s = lit_tile(g, i + 1, j + 1);
            if (!(p | q | r | s)) continue;
            int const part = ((p * (ART - fu) + q * fu) * (ART - fv) + (r * (ART - fu) + s * fu) * fv) * 256 / (ART * ART);
            int const pool = part * part / 256 * (g->room_kind[g->room] == R_MEDBAY ? 176 * (S.dying ? S.dim : 256) / 256 : 118) / 256;
            if (g->room_kind[g->room] == R_MEDBAY) { L.map[y][x] = (int16_t)(pool + L.map[y][x] / 5); if (L.hue[y][x] < 60) L.hue[y][x] = 255; }     /* your own lamp hardly shows there */
            else if (pool > L.map[y][x]) { L.map[y][x] = (int16_t)pool; L.hue[y][x] = 255; }
        }
    if (S.black)                                /* towards what you do not know the light runs out softly, not along the edge of a tile */
        for (int y = 0; y < POINTS; y++)
            for (int x = 0; x < POINTS; x++) {
                if (!L.map[y][x]) continue;
                int keep = 4;
                for (int k = 0; k < 4 && keep == 4; k++)
                    for (int d = 0; d < 4; d++) {
                        int const u = x + DX[d] * k, v = y + DY[d] * k, ti = u / LS, tj = v / LS;
                        if (u < 0 || v < 0 || ti >= ROOM || tj >= ROOM) continue;
                        if (!(g->flag[ry + tj][rx + ti] & (F_SEEN | F_VIS))) { keep = k; break; }
                    }
                L.map[y][x] = (int16_t)(L.map[y][x] * keep / 4);
            }
}

/* The torch on the eight ways a surface can face, as steps up or down. */
static void facing(int dx, int dy, bool mirror, int8_t out[8])
{
    int const ax = abs(dx), ay = abs(dy), n = (ax > ay ? ax + ay * 3 / 8 : ay + ax * 3 / 8) + 26;
    int const e = -dx * 100 / n / 12 * 12, north = dy * 100 / n / 12 * 12;        /* towards the light, in whole steps: the key of a block tells all of it */
    static const uint8_t swap[8] = { 0, 3, 2, 1, 4, 6, 5, 7 };
    int const f[8] = { 0, e, north, -e, -north, (e + north) * 5 / 7, (north - e) * 5 / 7, 12 - north / 2 };
    for (int k = 0; k < 8; k++) out[mirror ? swap[k] : k] = (int8_t)(f[k] < 0 ? f[k] * 5 / 8 : f[k]);
}

static int door_picture(const App *a, uint32_t now, int wx, int wy, int j, int t);

/* Brings the tile rows j0..j1-1 of back up to date. */
static void shade(const App *a, uint32_t now, int j0, int j1)
{
    static const uint8_t bay[4][4] = { { 0, 4, 1, 5 }, { 6, 2, 7, 3 }, { 1, 5, 0, 4 }, { 7, 3, 6, 2 } };
    const Game *g = &a->g;
    int const rx = room_x(g->room), ry = room_y(g->room), kind = g->room_kind[g->room] % R_KINDS;
    bool const flip = g->room & 1;              /* the same rooms, but not the same way round */
    const RoomTile *const tiles = room_tiles[kind ? kind - 1 : 0];
    for (int j = j0; j < j1; j++)
        for (int i = 0; i < ROOM; i++) {
            int const t = g->tile[ry + j][rx + i], flags = g->flag[ry + j][rx + i];
            bool const doorway = doorlike(t) || t == T_WEAK_WALL;
            int const door = doorway ? door_picture(a, now, rx + i, ry + j, j, t) : t == T_AIRLOCK ? SPR_AIRLOCK_0 + (g->part && (a->calm || now % 900 < 600)) : -1;
            int const what = t == T_VOID || !(flags & (F_SEEN | F_VIS)) ? -2 : door;
            if (L.stale[j][i]) {                /* new colours have not come this far yet */
                int const dx = i * ART + HALF - S.lx, dy = j * ART + HALF - S.ly, far = L.wave * (ART + 6);
                if (L.wave < 17 && dx * dx + dy * dy > far * far) continue;
            }
            bool const anew = L.what[j][i] != what || L.stale[j][i], up = doorway && j == ROOM - 1;
            L.stale[j][i] = 0;
            L.what[j][i] = (int16_t)what;
            int const sx = ROOM_LEFT + i * ART, sy = ROOM_TOP + j * ART - (up ? NEAR : 0);
            int const end = j == ROOM - 2 && (doorlike(g->tile[ry + j + 1][rx + i]) || g->tile[ry + j + 1][rx + i] == T_WEAK_WALL) ? ROOM_END - 10 - NEAR : ROOM_END;     /* the near doorway stands over the last of the deck */
            const uint8_t *const leaf = door >= 0 ? spr_data + spr[door].off : NULL;
            bool const turned = doorway && i == ROOM - 1 && j > 0 && j < ROOM - 1;
            const RoomTile *const deck = &tiles[j * ROOM + (flip ? ROOM - 1 - i : i)];
            const uint8_t *const data = room_data + deck->off;
            int8_t face[8];
            facing(i * ART + HALF - S.lx, j * ART + HALF - S.ly, flip, face);
            uint32_t const turn = ((uint32_t)face[1] & 255) << 8 | ((uint32_t)face[2] & 255);
            for (int by = 0; by < LS; by++) {
                int const y0 = STEP_AT[by], h = STEP_AT[by + 1] - y0, top = sy + y0;
                if (top >= end) break;
                for (int bx = 0; bx < LS; bx++) {
                    int const n = j * LS + by, m = i * LS + bx;
                    /* whole steps of light, so that a block left alone is just what it would be if drawn again */
                    int const p = L.map[n][m] & ~7, q = L.map[n][m + 1] & ~7, r = L.map[n + 1][m] & ~7, s = L.map[n + 1][m + 1] & ~7, sum = p + q + r + s;
                    int const hue = L.hue[n][m] & ~15;
                    uint32_t const key = sum == 0 ? 0 : ((uint32_t)(p >> 3) << 26) ^ ((uint32_t)(q >> 3) << 20) ^ ((uint32_t)(r >> 3) << 14) ^ ((uint32_t)(s >> 3) << 8) ^ turn * 2654435u ^ ((uint32_t)(hue >> 4) << 2) ^ 1u;
                    if (L.was[n][m] == key && !anew) continue;
                    L.was[n][m] = key;
                    int const x0 = STEP_AT[bx], w = STEP_AT[bx + 1] - x0;
                    int const c0 = sx + x0 < 0 ? -(sx + x0) : 0, c1 = sx + x0 + w > SCREEN_W ? SCREEN_W - sx - x0 : w, rows = top + h > end ? end - top : h;
                    int const amb = sum >> 2, div = w == 4 ? 64 : 51, dih = h == 4 ? 64 : 51;
                    for (int y = 0; y < rows; y++) {
                        uint16_t *const o = back + (top + y) * SCREEN_W + sx + x0;
                        if (what == -2) { for (int x = c0; x < c1; x++) o[x] = 0; continue; }
                        int const left = p + (r - p) * y * dih / 256, st = (q + (s - q) * y * dih / 256 - left) * div;
                        int v = left * 256 + st * c0;
                        if (leaf) {
                            const uint8_t *const c = leaf + (y0 + y) * ART;
                            for (int x = c0; x < c1; x++, v += st) o[x] = L.leaf[v >> 11 > LEVELS_ ? LEVELS_ : v >> 11][c[turned ? ART - 1 - x0 - x : x0 + x]];
                            continue;
                        }
                        uint8_t cell[8];                        /* the deck here, unpacked */
                        const uint8_t *c = cell + c0;
                        for (int x = c0; x < c1; x++) {
                            int const at = (y0 + y) * ART + (flip ? ART - 1 - x0 - x : x0 + x);
                            cell[x] = deck->few ? deck->key[data[at >> 1] >> (at & 1) * 4 & 15] : data[at];
                        }
                        if (!key) { for (int x = c0; x < c1; x++, c++) o[x] = L.deck[0][PAD][*c >> 3]; continue; }
                        for (int x = c0; x < c1; x++, c++, v += st) {
                            int const b = bay[y & 3][x & 3], f = face[*c & 7];
                            int l = ((v >> 8) + b + (amb >= 64 ? f : f * amb / 64)) >> 3;
                            if (l > LEVELS_ + PAD - 1) l = LEVELS_ + PAD - 1;
                            o[x] = L.deck[hue == 240 ? 2 : hue > b * 28 + 20][l + PAD][*c >> 3];
                        }
                    }
                }
            }
        }
}

/* Which picture a door has, and whether it is on the far, near or a side wall. slide: 0 shut .. 6 open. */
static int door_picture(const App *a, uint32_t now, int wx, int wy, int j, int t)
{
    static const int16_t art[3][6] = {      /* sliding, broken, locked, jammed, sealed, bolted */
        { SPR_DOOR_SLIDE_0, SPR_DOOR_BROKEN, SPR_DOOR_LOCKED, SPR_DOOR_JAMMED, SPR_DOOR_SEALED, SPR_DOOR_BOLTED },
        { SPR_DOOR_NEAR_SLIDE_0, SPR_DOOR_NEAR_BROKEN, SPR_DOOR_NEAR_LOCKED, SPR_DOOR_NEAR_JAMMED, SPR_DOOR_NEAR_SEALED, SPR_DOOR_NEAR_BOLTED },
        { SPR_DOOR_SIDE_SLIDE_0, SPR_DOOR_SIDE_BROKEN, SPR_DOOR_SIDE_LOCKED, SPR_DOOR_SIDE_JAMMED, SPR_DOOR_SIDE_SEALED, SPR_DOOR_SIDE_BOLTED },
    };
    const int16_t *const way = art[j == 0 ? 0 : j == ROOM - 1 ? 1 : 2];
    uint32_t age;
    if (t == T_WEAK_WALL) return j == 0 ? SPR_DOOR_WEAK : j == ROOM - 1 ? SPR_DOOR_NEAR_WEAK : SPR_DOOR_SIDE_WEAK;
    if (t == T_DOOR_OPEN || t == T_DOOR_SHUT) {
        int const goal = t == T_DOOR_OPEN ? 6 : 0;
        const Event *e = recent(a, now, EV_DOOR, wx, wy, 210, &age);
        if (!e) return way[0] + goal;
        int const k = (int)age * 7 / 210;
        return way[0] + (goal ? k : 6 - k);
    }
    if (t == T_DOOR_BROKEN && recent(a, now, EV_CRUSH, wx, wy, 120, &age)) return way[0] + 5 - (int)age * 5 / 120;
    return way[t == T_DOOR_BROKEN ? 1 : t == T_DOOR_LOCKED ? 2 : t == T_DOOR_JAMMED ? 3 : t == T_DOOR_SEALED ? 4 : 5];
}

/* ------------------------------------------------------------ things and creatures */

/* The light on a tile as a whole: a shadow on the deck never cuts through what stands there. */
static int light_on(int i, int j) { return L.map[j * LS + 4][i * LS + 4]; }

/* The colours a thing has there: its own under the light, dim beyond it. most: less for scenery, which is never as
 * bright as what you can use. NULL when nobody has been there, or when no light falls there and the suit is dark. */
static bool unlit(int i, int j) { return S.black && light_on(i, j) < 12; }          /* nothing shows there but what shines by itself */
static bool known(const Game *g, int i, int j) { return g->flag[room_y(g->room) + j][room_x(g->room) + i] & (F_SEEN | F_VIS); }
static const uint16_t *colours(const Game *g, int i, int j, int most)
{
    if (unlit(i, j)) return NULL;
    if (!(g->flag[room_y(g->room) + j][room_x(g->room) + i] & (F_SEEN | F_VIS))) return NULL;
    int const v = light_on(i, j), level = S.bright ? 4 + (v - 40) / 20 : (v + 8) / 22;
    if (S.bright && v < 40) return spr_light[most < 6 ? LV_MEM : LV_DIM];
    return spr_light[LV_OWN + (level < most ? level : most)];
}
static int scenery(int i, int j) { return light_on(i, j) > 130 ? 5 : 4; }

/* A small lamp on a device. Out of the light it is all you see of it. */
static void status(Pen *fb, int x, int y, uint16_t c, int light)
{
    if (S.bright) return;
    int const k = clampi(200 - light, 0, 150);
    rect(fb, x - 1, y - 1, 3, 3, mix(0, c, 20));
    rect(fb, x, y - 1, 1, 3, c); rect(fb, x - 1, y, 3, 1, c);
    glow(fb, x, y, S.black ? 9 : 15, c, k);
}
/* A line of light round the way through each door, in the colour of its state. */
static void door_rims(Pen *fb, const Game *g)
{
    static const uint16_t FREE = RGB(120, 196, 220), STUCK = RGB(240, 130, 50);
    if (S.bright) return;
    for (int d = 0; d < 4; d++)
        for (int n = 1; n < ROOM - 1; n++) {
            int const i = d == DIR_E ? ROOM - 1 : d == DIR_W ? 0 : n, j = d == DIR_S ? ROOM - 1 : d == DIR_N ? 0 : n;
            int const wx = room_x(g->room) + i, wy = room_y(g->room) + j, t = g->tile[wy][wx];
            if (t == T_WEAK_WALL && g->flag[wy][wx] & (F_SEEN | F_VIS)) {                    /* what shines through the crack shines in the dark too */
                const uint8_t *q = spr_data + spr[j == 0 ? SPR_DOOR_WEAK : j == ROOM - 1 ? SPR_DOOR_NEAR_WEAK : SPR_DOOR_SIDE_WEAK].off;
                int const x = S.ox + i * ART, y = S.oy + j * ART - (d == DIR_S ? NEAR : 0);
                for (int v = 0; v < ART; v++)
                    for (int u = 0; u < ART; u++, q++) {
                        uint16_t const p = spr_palette[*q];
                        int const px = x + (i == ROOM - 1 ? ART - 1 - u : u);
                        if (!spr_scenery[*q] && (p & 31) > 15 && (p & 31) > (p >> 11) + 1 && px >= fb->win.x0 && px < fb->win.x1 && y + v >= fb->win.y0 && y + v < fb->win.y1) fb->px[(y + v) * SCREEN_W + px] = (p >> 11) > 18 ? RGB(236, 240, 232) : RGB(136, 150, 152);        /* pale as day: blue would be current */
                    }
                glow(fb, x + HALF, y + (d == DIR_N ? 26 : d == DIR_S ? 10 : HALF), S.black ? 14 : 30, RGB(206, 216, 210), 84);
            }
            if (!doorlike(t) || t == T_DOOR_BROKEN || !(g->flag[wy][wx] & (F_SEEN | F_VIS))) continue;
            uint16_t const c = t == T_DOOR_OPEN || t == T_DOOR_SHUT ? FREE : t == T_DOOR_LOCKED ? AMBER : t == T_DOOR_JAMMED ? STUCK : DANGER;
            int const x = S.ox + i * ART, y = S.oy + j * ART - (d == DIR_S ? NEAR : 0);
            if (d == DIR_N || d == DIR_S) {
                int const at = d == DIR_N ? y + ART - 2 : y;
                rect(fb, x + 5, at, ART - 10, 2, c);
                glow(fb, x + HALF, at, S.black ? 12 : 26, c, 90);
            } else {
                int const at = d == DIR_W ? x + ART - 2 : x;
                rect(fb, at, y + 5, 2, ART - 10, c);
                glow(fb, at, y + HALF, S.black ? 12 : 26, c, 90);
            }
        }
}

/* What lies on the deck of a tile: a vent, plates, the pressure plate; -1 for nothing. */
static int flat_picture(const App *a, uint32_t now, int i, int j)
{
    const Game *g = &a->g;
    int const wx = room_x(g->room) + i, wy = room_y(g->room) + j, t = g->tile[wy][wx];
    int const under = t == T_BOX || t == T_BARREL ? g->data[wy][wx] : t;        /* what a box stands on */
    if (under == T_VENT) return SPR_VENT;
    if (under == T_PLATE) return g->live[g->room] ? SPR_PLATE_LIVE_0 + (int)((now / (a->calm ? 700 : 170) + hash((uint32_t)wx, (uint32_t)wy)) & 3) : SPR_PLATE_OFF;
    if (t == T_WEIGHT_BOX || t == T_WEIGHT_BARREL) return SPR_WEIGHT_1;
    if (t != T_WEIGHT) return -1;
    for (int k = 0; k <= C_KINDS; k++)                              /* a creature or you hold it down too */
        if (k ? g->c[k - 1].on && g->c[k - 1].x == wx && g->c[k - 1].y == wy : g->px == wx && g->py == wy) return SPR_WEIGHT_1;
    return SPR_WEIGHT_0;
}

static void hull_hole(const Game *g, int *x, int *y);
static int hull_side(const Game *g);

/* Water, oil or a hole, whatever stands on it. */
/* Weak deck between two gaps, or a gap and a wall, is all that is left of the way across: 1 it runs from far to near, 2 from side to side. */
static int gangway(const Game *g, int x, int y)
{
    int const t = tile_at(g, x, y);
    if (t != T_CRACK && !((t == T_BOX || t == T_BARREL) && g->data[y][x] == T_CRACK)) return 0;
    int const w = tile_at(g, x - 1, y), e = tile_at(g, x + 1, y), n = tile_at(g, x, y - 1), s = tile_at(g, x, y + 1);
    if ((w == T_HOLE || e == T_HOLE) && (w == T_HOLE || solid(w)) && (e == T_HOLE || solid(e))) return 1;
    return (n == T_HOLE || s == T_HOLE) && (n == T_HOLE || solid(n)) && (s == T_HOLE || solid(s)) ? 2 : 0;
}
static bool plugged(const Game *g, int x, int y)
{
    int const t = tile_at(g, x, y);
    return (t == T_FLOOR && g->data[y][x] == PLUG) || ((t == T_BOX || t == T_BARREL) && g->data[y][x] == ON_PLUG);
}
static int pool_at(const Game *g, int x, int y)
{
    if (gangway(g, x, y) || plugged(g, x, y)) return T_HOLE;        /* the gap goes on below it */
    int const t = tile_at(g, x, y), u = t == T_BOX || t == T_BARREL ? g->data[y][x] : t;
    return u == T_WATER || u == T_OIL || u == T_HOLE ? u : 0;
}

/* The current in this room never pauses, until its fuse is pulled. */
static bool steady_room(const Game *g)
{
    for (int y = room_y(g->room) + 1; y < room_y(g->room) + ROOM - 1; y++)
        for (int x = room_x(g->room) + 1; x < room_x(g->room) + ROOM - 1; x++) if (g->tile[y][x] == T_CABLE && g->data[y][x] & STEADY) return true;
    return false;
}

/* One tile of a puddle, a slick or a hole. Its outline follows its neighbours of the same kind, a little unevenly.
 * Water is dark and carries the light in moving streaks; oil is black with a film of colours; through a hole are stars. */
static uint8_t round_in[2][14][14];             /* how far inside a round corner of 7 or 13 pixels, plus one; 0 is outside. Made by draw_prepare */
static void set_corners(void)
{
    if (round_in[0][6][6]) return;
    for (int k = 0; k < 2; k++) {
        int const r = k ? 13 : 7;
        for (int v = 0; v < r; v++) for (int u = 0; u < r; u++) round_in[k][v][u] = (uint8_t)clampi(r - root((r - u) * (r - u) + (r - v) * (r - v)) + 1, 0, 99);
    }
}
static void pool(Pen *fb, const App *a, uint32_t now, int i, int j, int kind)
{
    static const uint16_t SHEEN[4] = { RGB(130, 70, 150), RGB(60, 110, 160), RGB(70, 150, 120), RGB(170, 140, 60) };
    const Game *g = &a->g;
    int const wx = room_x(g->room) + i, wy = room_y(g->room) + j, sx = S.ox + i * ART, sy = S.oy + j * ART;
    if (sy >= fb->win.y1 || sy + ART <= fb->win.y0) return;
    if (unlit(i, j)) {                          /* of a gap only its stars */
        for (int k = 0; k < 6 && kind == T_HOLE; k++) { uint32_t const h = hash((uint32_t)(wx * 8 + k), (uint32_t)wy); spot(fb, sx + 5 + (int)(h % 28), sy + 5 + (int)(h >> 8) % 28, RGB(150, 170, 200), 10 + (int)(h >> 28)); }
        return;
    }
    bool const n = pool_at(g, wx, wy - 1) == kind, s = pool_at(g, wx, wy + 1) == kind, w = pool_at(g, wx - 1, wy) == kind, e = pool_at(g, wx + 1, wy) == kind;
    int const charge = kind == T_WATER ? game_hazard(g, wx, wy) : 0;                  /* the whole puddle shimmers before it strikes */
    int const drift = a->calm ? 0 : (int)(now / 46), hum = charge ? 6 + (a->calm ? 4 : (isin((int)(now & 511) * 2 + wx * 90 + wy * 60) + 256) * 9 / 512) : 0;
    int const light = clampi(light_on(i, j), 0, 255), r = kind == T_HOLE ? 7 : 13;
    const uint8_t (*const corner)[14] = round_in[kind != T_HOLE];
    uint16_t top[ART];                          /* what the streaks or the film add, and how much: they change slowly, so for 2 x 2 pixels at a time */
    uint8_t much[ART];
    int8_t rough[ART];
    for (int x = 0; x < ART; x++) rough[x] = (int8_t)(kind == T_HOLE ? (int)(hash((uint32_t)(wx * ART + x) / 4, 3) & 3) - 2 : isin((wx * ART + x) * 27) * 2 / 256);         /* torn, or only uneven */
    uint16_t const deep = kind != T_WATER ? RGB(6, 5, 8) : light > 60 || S.bright ? RGB(10, 30, 52) : RGB(4, 12, 22);
    bool const steady = kind == T_WATER && steady_room(g);
    uint16_t const live = steady ? RGB(130, 110, 255) : charge == 2 ? RGB(70, 160, 255) : RGB(40, 120, 255);
    for (int y = sy < fb->win.y0 ? (fb->win.y0 - sy) & ~1 : 0; y < ART && sy + y < fb->win.y1; y++) {
        int const ay = wy * ART + y, wave = kind == T_HOLE ? (int)(hash((uint32_t)ay / 4, 5) & 3) - 2 : isin(ay * 23) * 2 / 256;
        if (!(y & 1))
            for (int x = 0; x < ART && kind != T_HOLE; x += 2) {
                int const ax = wx * ART + x, flow = isin(ax * 9 + ay * 31 + drift * 11) + isin(ay * 47 - ax * 6 - drift * 7);        /* -512..512 */
                if (kind == T_WATER) {
                    top[x] = flow > 330 ? RGB(170, 214, 236) : RGB(90, 140, 176);
                    much[x] = (uint8_t)(flow > 330 ? 4 + light * 20 / 256 : flow > 230 ? 4 + light * 10 / 256 : 0);
                    if (charge && !much[x]) { top[x] = live; much[x] = (uint8_t)((flow > 60 ? hum + 6 : hum) * (charge + 1) / 3); }
                } else {
                    int const film = (isin(ax * 7 + ay * 4) * 2 + isin(ay * 9 - ax * 3) * 2 + drift * 2 + 4096) & 1023, band = film & 255, soft = band < 128 ? band : 255 - band;
                    top[x] = flow > 420 ? RGB(200, 200, 210) : SHEEN[film >> 8];
                    much[x] = (uint8_t)(flow > 420 ? 6 + light * 14 / 256 : soft > 40 && !g->fire[wy][wx] ? (soft - 40) * (4 + light * 8 / 256) / 88 : 0);
                }
                top[x + 1] = top[x]; much[x + 1] = much[x];
            }
        if (sy + y < fb->win.y0) continue;
        uint16_t *const p = fb->px + (sy + y) * SCREEN_W + sx;
        if (n && s && w && e && kind != T_HOLE) {                   /* in the middle there is no outline */
            int const k = kind == T_WATER ? 20 : 28;
            for (int x = sx < fb->win.x0 ? fb->win.x0 - sx : 0; x < ART && sx + x < fb->win.x1; x++) { uint16_t const c = mix(p[x], deep, k); p[x] = much[x] ? mix(c, top[x], much[x]) : c; }
            continue;
        }
        for (int x = sx < fb->win.x0 ? fb->win.x0 - sx : 0; x < ART && sx + x < fb->win.x1; x++) {
            /* how far inside the outline: the nearest open side, and round the open corners */
            int const l = w ? 99 : x - 3 - wave, q = e ? 99 : ART - 4 - x + wave, t = n ? 99 : y - 3 - rough[x], b = s ? 99 : ART - 4 - y + rough[x];
            int const h = l < q ? l : q, v = t < b ? t : b;
            int in = h < v ? h : v;
            if (in < 0) continue;
            if (h < r && v < r) { int const d = corner[v][h] - 1; if (d < 0) continue; if (d < in) in = d; }
            if (kind == T_HOLE) {
                int const lip = v == t && !n ? t : 99;              /* the far edge shows how thick the deck is */
                uint32_t const star = hash((uint32_t)(wx * ART + x), (uint32_t)ay);
                p[x] = in < 2 ? (light > 60 || S.bright ? RGB(120, 136, 146) : RGB(52, 64, 76)) : lip < 7 ? RGB(22, 28, 34) : star % 97 == 0 ? (star & 512 ? WHITE : RGB(120, 140, 180)) : RGB(2, 3, 9);
                continue;
            }
            uint16_t const c = mix(p[x], deep, kind == T_WATER ? 20 : 28);
            p[x] = in < 1 ? mix(c, kind == T_WATER ? RGB(110, 160, 190) : RGB(90, 84, 100), light > 60 || S.bright ? 12 : 5) : much[x] ? mix(c, top[x], much[x]) : c;
        }
    }
    if (kind != T_HOLE) return;                 /* plates bent down into the gap along its open edges */
    uint16_t const steel_ = light > 60 || S.bright ? RGB(132, 148, 158) : RGB(56, 68, 80);
    for (int d = 0; d < 4; d++) {
        if (d == DIR_N ? n : d == DIR_S ? s : d == DIR_W ? w : e) continue;
        for (int k = 0; k < 3; k++) {
            uint32_t const h = hash((uint32_t)(wx * 4 + d), (uint32_t)(wy * 4 + k));
            int const at = 7 + k * 10 + (int)(h & 3), deep = 4 + (int)(h >> 3 & 7), side = (int)(h >> 7 & 7) - 3;
            int const x0 = d == DIR_W ? 3 : d == DIR_E ? ART - 4 : at, y0 = d == DIR_N ? 3 : d == DIR_S ? ART - 4 : at;
            streak(fb, sx + x0, sy + y0, sx + x0 - DX[d] * deep + (DX[d] ? 0 : side), sy + y0 - DY[d] * deep + (DX[d] ? side : 0), steel_, 26, (h >> 11 & 1) != 0);
        }
    }
}

static void puff(Pen *fb, int x, int y, uint32_t seed, int age, int len, int size, int cover, const uint16_t *ramp)
{
    if (age < 0 || age >= len) return;
    effect(fb, (seed & 1 ? FX_PUFF0_0 : FX_PUFF1_0) + age * 6 / len, x, y, size, cover, (int)(seed >> 1 & 3), ramp);
}

/* Weak deck: a piece of one web of cracks that runs on over all the tiles it covers. When a tile gives way its gaps open,
 * its plates tilt and it shakes. */
static bool weak(const Game *g, int x, int y)
{
    int const t = tile_at(g, x, y);
    return (t == T_CRACK || ((t == T_BOX || t == T_BARREL) && g->data[y][x] == T_CRACK)) && !gangway(g, x, y);
}
static void cracks(Pen *fb, const App *a, uint32_t now, int i, int j)
{
    const Game *g = &a->g;
    int const wx = room_x(g->room) + i, wy = room_y(g->room) + j;
    bool const going = g->tile[wy][wx] == T_CRACK && g->data[wy][wx];
    const Pic *s = &spr[going ? SPR_WEB_1 : SPR_WEB_0];
    const uint16_t *pal = colours(g, i, j, 7);
    if (!pal || s->w != 3 * ART || s->h != 3 * ART) return;
    bool const n = weak(g, wx, wy - 1), w = weak(g, wx - 1, wy), e = weak(g, wx + 1, wy), b = weak(g, wx, wy + 1);
    int const shake = going && !a->calm ? (int)(now / 55 & 1) : 0, tilt = going ? 2 : 0;
    int const sx = S.ox + i * ART, sy = S.oy + j * ART;
    for (int y = sy < fb->win.y0 ? fb->win.y0 - sy : 0; y < ART && sy + y < fb->win.y1; y++) {
        const uint8_t *q = spr_data + s->off + (uint32_t)((((wy % 3) * ART + y + tilt * (y < HALF)) % (3 * ART)) * 3 * ART);
        uint16_t *const p = fb->px + (sy + y) * SCREEN_W + sx;
        for (int x = sx < fb->win.x0 ? fb->win.x0 - sx : 0; x < ART && sx + x < fb->win.x1; x++) {
            /* it ends raggedly where the deck is sound */
            int const rag = (int)(hash((uint32_t)(wx * ART + x) >> 2, (uint32_t)(wy * ART + y) >> 2) & 7);
            if ((!n && y < rag) || (!b && y >= ART - rag) || (!w && x < rag) || (!e && x >= ART - rag)) continue;
            uint8_t const v = q[((wx % 3) * ART + x + shake) % (3 * ART)];
            if (v) p[x] = v < SPR_SHADE ? pal[v] : shaded(p[x], v - SPR_SHADE);
        }
    }
}

/* What the ship is about to do on a tile, 1, and what it does now, 2: the cable's water, and the leak's three tiles. */
static void hazard_marks(Pen *fb, const App *a, uint32_t now)
{
    const Game *g = &a->g;
    bool const steady = steady_room(g);
    int const rx = room_x(g->room), ry = room_y(g->room);
    for (int j = 1; j < ROOM - 1; j++)
        for (int i = 1; i < ROOM - 1; i++) {
            int const wx = rx + i, wy = ry + j, t = g->tile[wy][wx], sx = S.ox + i * ART, sy = S.oy + j * ART, cx = sx + HALF, cy = sy + HALF;
            uint32_t const seed = hash((uint32_t)wx, (uint32_t)wy);
            if (!known(g, i, j) || (t == T_LEAK && unlit(i, j) && !g->steam[wy][wx])) continue;
            if (t == T_WATER) {
                int const h = game_hazard(g, wx, wy);
                uint32_t const f = now / (a->calm ? 400 : 80);
                if (h == 1 && (f + seed) % 5 < 2)                   /* it flickers over the water, here and there */
                    arc(fb, sx + 6, cy + (int)(seed & 7), sx + 32, cy - (int)(seed >> 4 & 7), hash(seed, f));
                if (h == 2 && steady) {         /* long arcs that run through all of it, one after another, without a pause */
                    int const run = a->calm ? 0 : (int)(now / 45 + (unsigned)(i * 3 + j * 5)) % 7;
                    arc(fb, sx - 4, cy + isin(run * 146 + i * 200) * 12 / 256, sx + ART + 4, cy + isin(run * 146 + (i + 1) * 200) * 12 / 256, hash(seed, f));
                    if ((run + i) % 3 == 0) arc(fb, cx, sy, cx + 6, sy + ART, hash(seed + 9, f));
                } else if (h == 2) {
                    for (int k = 0; k < 2; k++) { uint32_t const q = hash(seed + (uint32_t)k, f); arc(fb, sx + (int)(q & 15), sy + 4 + (int)(q >> 5 & 31), sx + 22 + (int)(q >> 10 & 15), sy + 4 + (int)(q >> 15 & 31), q); }
                }
            }
            if (t == T_LEAK) {
                int const d = g->data[wy][wx] & 3, h = game_hazard(g, wx + DX[d], wy + DY[d]);
                int const mx = cx + DX[d] * 8, my = cy - 9 + DY[d] * 6;
                int const drip = (int)((now + seed % 900) % 900);   /* it always drips */
                if (drip < 420) rect(fb, mx, my + 8 + drip * drip / 9000, 2, 3, RGB(170, 210, 235));
                if (!h) continue;
                for (int k = 0; k < (h == 2 ? 16 : 6); k++) {       /* 1: thin wisps over the tiles it will reach; 2: the jet */
                    uint32_t const q = hash(seed, (uint32_t)k), len = h == 2 ? 520 : 1500;
                    int const at = a->calm ? (int)(q % len) : (int)((now + (uint32_t)k * len / (h == 2 ? 16 : 6)) % len);
                    int const go = 6 + (3 * ART + 6) * at / (int)len, side = ((int)(q & 15) - 8) * go / (h == 2 ? 110 : 70);
                    if (unlit(clampi(i + DX[d] * (1 + go / ART), 0, ROOM - 1), clampi(j + DY[d] * (1 + go / ART), 0, ROOM - 1))) continue;
                    puff(fb, mx + DX[d] * go + DY[d] * side, my + 8 + DY[d] * go + DX[d] * side - (h == 1 ? at / 160 : 0), q, at, (int)len, h == 2 ? 90 + go * 2 : 150, h == 2 ? 230 : 74, MIST);
                }
            }
        }
}

/* Fire on a tile: two or three of four different flames, each with its own place, size and time, spilling over the edges
 * so that burning neighbours make one blaze. */
static void flames(Pen *fb, const App *a, uint32_t now, int i, int j)
{
    const Game *g = &a->g;
    int const wx = room_x(g->room) + i, wy = room_y(g->room) + j, left = g->fire[wy][wx];
    if (!left) return;
    int const wave = gas_wave(a, now), gx = i * ART + HALF - S.gas_x, gy = j * ART + HALF - S.gas_y;
    if (wave && gx * gx + gy * gy > wave * wave) return;            /* it has not come this far */
    uint32_t const seed = hash((uint32_t)wx, (uint32_t)wy);
    int const cx = S.ox + i * ART + HALF, cy = S.oy + j * ART + HALF, around = (g->fire[wy][wx - 1] != 0) + (g->fire[wy][wx + 1] != 0) + (g->fire[wy - 1][wx] != 0) + (g->fire[wy + 1][wx] != 0);
    int const n = left == 1 ? 1 : around > 2 ? 1 + (int)(seed >> 9 & 1) : 2 + (int)(seed >> 9 & 1);      /* a wide blaze needs fewer each */
    for (int k = 0; k < n; k++) {               /* from the back of the tile to the front */
        uint32_t const h = hash(seed, (uint32_t)k + 40);
        int const f = a->calm ? (int)(h & 7) : (int)((now / (70 + (h >> 24 & 31)) + h) & 7), size = left == 1 ? 150 : 190 + (int)(h >> 4 & 127);
        effect(fb, FX_FLAME0_0 + (int)(h >> 14 & 3) * 8 + f, cx + (int)(h >> 16 & 31) - 16, cy - 10 + k * 22 / n + (int)(h >> 21 & 3) - (size - 256) * 14 / 256, size, 236, (int)(h >> 3 & 1), FIRE);
    }
    if (a->calm) return;
    for (int k = 0; k < 3; k++) {               /* embers */
        uint32_t const h = hash(seed, (uint32_t)k + 7);
        int const t = (int)((now + h % 1300) % 1300);
        if (t < 900) spot(fb, cx + (int)(h >> 11 & 31) - 16 + isin(t + (int)(h & 1023)) * 5 / 256, cy + 8 - t / 18, t < 400 ? RGB(255, 220, 120) : RGB(255, 130, 50), 32 - t / 40);
    }
    if (!(seed >> 7 & 1)) { int const t = (int)((now + seed % 1500) % 1500); puff(fb, cx + isin(t / 2) * 6 / 256, cy - 26 - t / 30, seed, t, 1500, 230, 110, SOOT); }
}

/* The deck of a tile and what lies on it, drawn over back: marks, vents, plates. */
static void draw_floor(Pen *fb, const App *a, uint32_t now)
{
    const Game *g = &a->g;
    int const rx = room_x(g->room), ry = room_y(g->room);
    int sx, sy;
    for (int n = 0; n < 6; n++)
        if (S.burnt[n].x && since(now, S.burnt[n].ms) > 160 && on_screen(g, S.burnt[n].x, S.burnt[n].y, &sx, &sy) && colours(g, S.burnt[n].x - rx, S.burnt[n].y - ry, 7)) effect(fb, FX_BLAST_4, sx + HALF, sy + HALF, 170, 190, n & 3, BURNT);
    if (S.cold) {
        uint32_t age = 1200;
        recent(a, now, EV_BREACH, -1, 0, 1200, &age);
        int hx, hy, d = hull_side(g), cover = clampi(((int)age - 700) * 130 / 500, 0, 130);
        hull_hole(g, &hx, &hy);
        for (int i = 0; i < 6 && !S.black; i++) {   /* frost creeps in from the hull */
            uint32_t const h = hash((uint32_t)i + g->room * 16u, 5);
            int const along = 48 + (int)(h % 320), in = 36 + (int)(h >> 9 & 63);
            int const x = d == DIR_E ? ROOM_PX - in : d == DIR_W ? in : along, y = d == DIR_S ? ROOM_PX - 40 - in : d == DIR_N ? in : along;
            effect(fb, FX_FROST_0 + (i & 1), S.ox + x, S.oy + y, 256, cover, (int)(h >> 16 & 7), MIST);
        }
        if (colours(g, clampi((hx - S.ox) / ART, 0, ROOM - 1), clampi((hy - S.oy) / ART, 0, ROOM - 1), 7)) sprite_as(fb, SPR_TEAR_0 + (g->room & 1), hx - HALF, hy - HALF, spr_light[LV_OWN + 6], 0);
    }
    for (int j = 1; j < ROOM - 1; j++)
        for (int i = 1; i < ROOM - 1; i++) {
            if (!known(g, i, j)) continue;
            int const wet = pool_at(g, rx + i, ry + j);
            if (S.scorched[j][i] && !g->fire[ry + j][rx + i] && !unlit(i, j)) effect(fb, FX_PUFF0_4, S.ox + i * ART + HALF, S.oy + j * ART + HALF, 330, 230, (i + j) & 3, BURNT);
            if (wet) pool(fb, a, now, i, j, wet);
            if (weak(g, rx + i, ry + j)) cracks(fb, a, now, i, j);
            if (plugged(g, rx + i, ry + j) && colours(g, i, j, 7)) sprite_as(fb, SPR_PLUG, S.ox + i * ART, S.oy + j * ART, !S.bright && light_on(i, j) < 70 ? spr_light[LV_OWN + 3] : colours(g, i, j, 6), 0);
            int const way = gangway(g, rx + i, ry + j);
            if (way && colours(g, i, j, 7)) {   /* it sags, and when it goes it shakes and drops */
                bool const going = g->tile[ry + j][rx + i] == T_CRACK && g->data[ry + j][rx + i];
                sprite_as(fb, way == 1 ? SPR_GANGWAY_0 : SPR_GANGWAY_1, S.ox + i * ART + (going && !a->calm ? (int)(now / 55 & 1) : 0), S.oy + j * ART + going * 3, !S.bright && light_on(i, j) < 60 ? spr_light[LV_OWN + 2] : colours(g, i, j, 7), 0);
            }
            int const flat = flat_picture(a, now, i, j), blood = g->blood[ry + j][rx + i];
            if (flat < 0 && !blood) continue;
            const uint16_t *pal = colours(g, i, j, flat >= SPR_PLATE_LIVE_0 && flat < SPR_PLATE_LIVE_0 + 4 ? 5 : 7);        /* what stands on a live plate must show */
            if (!pal) continue;
            sx = S.ox + i * ART; sy = S.oy + j * ART;
            if (blood) sprite_as(fb, SPR_BLOOD_0 + ((rx + i + ry + j) & 1), sx, sy, pal, i & 1);
            if (flat >= 0) sprite_as(fb, flat, sx, sy, pal, 0);
        }
}

static void sparkle(Pen *fb, int x, int y, int k)              /* k 0..256 */
{
    int const n = k * 5 >> 8;
    for (int i = -n; i <= n; i++) { spot(fb, x + i, y, WHITE, 32 - abs(i) * 5); spot(fb, x, y + i, WHITE, 32 - abs(i) * 5); }
}

static int item_sprite(int it)
{
    static const int16_t id[IT_COUNT] = { -1, SPR_IC_AIR, SPR_IC_MEDKIT, SPR_IC_NOISE, SPR_IC_ROUND, SPR_IC_KEYCARD, SPR_IC_PART,
                                          SPR_IC_MINE, SPR_IC_SALVAGE };
    return it > IT_NONE && it < IT_COUNT ? id[it] : -1;
}

/* The sparse frames of slow things. */
static int slow(const App *a, uint32_t now, unsigned ms, uint32_t salt) { return a->calm ? 0 : (int)((now / ms + salt) & 3); }

static bool lies_flat(int t) { return t == T_SALVAGE || t == T_MINE; }
/* What you came for has a light of its own: it shows across a gap, far out of the beam. */
static bool shines(const Game *g, int x, int y)
{
    int const t = tile_at(g, x, y);
    if (t == T_CARD || t == T_PART) return true;
    if (t != T_SALVAGE) return false;
    for (int d = 0; d < 4; d++) if (tile_at(g, x + DX[d], y + DY[d]) == T_SALVAGE) return true;
    int holes = 0;                              /* or all by itself, but beyond a gap */
    for (int j = 1; j < ROOM - 1; j++) for (int i = 1; i < ROOM - 1; i++) holes += g->tile[room_y(g->room) + j][room_x(g->room) + i] == T_HOLE;
    return holes >= 5;
}
static void draw_thing(Pen *fb, const App *a, uint32_t now, int i, int j)
{
    const Game *g = &a->g;
    if (!known(g, i, j)) return;
    bool const hid = unlit(i, j);               /* then only its small lamp shows */
    int const wx = room_x(g->room) + i, wy = room_y(g->room) + j, flags = g->flag[wy][wx];
    bool const mimic = game_mimic_at(g, wx, wy);                /* drawn as the crate it plays, lamp, shadow and all */
    int const t = seems(g, wx, wy);
    int sx = S.ox + i * ART, sy = S.oy + j * ART, id = -1, most = 7;
    int const kind = g->room_kind[g->room];
    uint32_t const h = hash((uint32_t)wx, (uint32_t)wy);
    uint32_t age;
    switch (t) {
    case T_CRATE:
        id = flags & F_OPEN ? SPR_CRATE_1 : SPR_CRATE_0;
        if (mimic && game_in_beam(g, wx, wy)) {                 /* only your lamp shows it: every few seconds something looks out */
            uint32_t const at = (now + h % 4000) % 4000;
            id = SPR_MIMIC_SHUT_0 + (at < 160 ? 1 : at < 900 ? 2 : at < 1080 ? 3 : 0);
        }
        break;
    case T_CRATE_EMPTY: id = SPR_CRATE_1; most = 4; break;
    case T_LOCKER:      id = SPR_LOCKER_0 + (recent(a, now, EV_HIT, -1, 0, 500, &age) && g->px == wx && g->py == wy); break;
    case T_TERMINAL:    id = SPR_TERMINAL_0 + slow(a, now, 450, h); break;
    case T_MACHINE:     id = SPR_MACHINE0_0 + (int)(h >> 3 & 3) * 4 + slow(a, now, 260, h); most = scenery(i, j); break;
    case T_TABLE:                               /* what stands about here depends on the room */
        most = scenery(i, j);
        if (kind == R_CRYO) { int const n = h % 6 == 0 ? 2 : (int)(h >> 4 & 1); id = SPR_POD_0 + n; if (n < 2 && !S.bright) glow(fb, sx + HALF, sy + 6, hid ? 9 : 24, RGB(60, 150, 255), hid ? 80 : 46); }
        else id = kind == R_QUARTERS ? SPR_BUNK_0 + (tile_at(g, wx - 1, wy) == T_TABLE) : SPR_TABLE;
        break;
    case T_PART:        id = SPR_CORE_0 + slow(a, now, 240, 0); break;
    case T_STAND:       id = SPR_STAND; most = 4; break;
    case T_CARD:        id = SPR_CARD_0 + slow(a, now, 260, 0); break;
    case T_VALVE: {
        static const int16_t at[4] = { SPR_VALVE_N_0, SPR_VALVE_E_0, SPR_VALVE_S_0, SPR_VALVE_W_0 };
        id = at[g->data[wy][wx] & 3] + ((flags & F_OPEN) != 0);
        if (flags & F_OPEN) most = 5;
        break;
    }
    case T_SWITCH:      id = SPR_SWITCH_0 + (g->live[g->room] != 0); if (g->data[wy][wx]) most = 5; break;
    case T_BOX: case T_WEIGHT_BOX:          id = SPR_BOX; break;
    case T_BARREL: case T_WEIGHT_BARREL:    id = SPR_BARREL; break;
    case T_LEVER:       id = SPR_LEVER_0 + (g->breach[g->room] != 0); break;
    case T_BREAKER:     id = SPR_BREAKER_0; break;
    case T_FUSE:        id = flags & F_OPEN ? SPR_FUSE_1 : SPR_FUSE_0; if (flags & F_OPEN) most = 5; break;
    case T_BREAKER_ON:  id = SPR_BREAKER_1; most = 5; break;
    case T_LEAK: {
        static const int16_t at[4] = { SPR_LEAK_N, SPR_LEAK_E, SPR_LEAK_S, SPR_LEAK_W };
        id = at[g->data[wy][wx] & 3];
        break;
    }
    case T_CABLE:       id = g->data[wy][wx] & DEAD ? SPR_CABLE_2 : g->data[wy][wx] & STEADY ? SPR_CABLE_3 : SPR_CABLE_0 + ((now / 90 + h) % 11 < 2 || (game_hazard(g, wx, wy) == 2 && !a->calm && now / 70 % 2)); break;
    case T_SALVAGE:     if (recent(a, now, EV_KILL, wx, wy, 760, &age)) return;       /* the dying first */
                        id = SPR_SALVAGE_0 + (int)(h % 3); break;
    case T_MINE:        id = SPR_MINE_0 + (a->calm ? 1 : now % 900 < 180); break;
    default: return;
    }
    const uint16_t *pal = colours(g, i, j, most);
    if (!pal && !hid) return;
    if (hid) pal = spr_light[LV_OWN];
    if ((id == SPR_POD_0 || id == SPR_POD_1) && !S.bright && light_on(i, j) < 90) pal = spr_light[LV_OWN + 3];
    if ((t == T_PART || t == T_CARD || (t == T_FUSE && !(flags & F_OPEN)) || (t == T_SALVAGE && shines(g, wx, wy))) && !S.bright && light_on(i, j) < 130) pal = spr_light[LV_OWN + 5];      /* what you came for shines by itself */
    if ((id == SPR_BOX || id == SPR_BARREL) && !hid) {              /* pushed: it slides, one tile with you or far without weight */
        bool found = false;
        for (int k = 0; k < 4 && !found; k++)
            for (int n = 1; n < ROOM - 1 && !found; n++) {
                int const len = slide_ms(n);
                if (n > 1 && kind != R_CARGO) break;
                const Event *e = recent(a, now, EV_PUSH, wx - DX[k] * n, wy - DY[k] * n, (uint32_t)len, &age);
                if (!e || e->a != n || !((e->dir & 3) == k || (n == 1 && (e->dir ^ 2) == k))) continue;
                int const left = ART * n * (len - (int)age) / len;
                found = true;
                sx -= DX[k] * left; sy -= DY[k] * left;
                if (n > 1 && !a->calm) for (int q = -1; q < 2; q++) {               /* the air it leaves */
                    int const x = sx + HALF + (DY[k] ? q * 11 : 0) - DX[k] * 16, y = sy + HALF + (DX[k] ? q * 9 : 0) - DY[k] * 16;
                    streak(fb, x, y, x - DX[k] * (18 + q * 5), y - DY[k] * (18 + q * 5), RGB(150, 160, 160), 12, false);
                }
            }
        if (kind == R_CARGO && t != T_WEIGHT_BOX && t != T_WEIGHT_BARREL) {         /* nothing holds it down: it hovers over its shadow */
            for (int v = -5; v <= 5; v++) { int const w = root(25 - v * v) * 3; for (int u = -w; u <= w; u++) spot(fb, sx + HALF + u, sy + 32 + v, 0, 9); }
            sy -= 5 + (a->calm ? 0 : isin((int)((now / 3 + h) & 1023)) * 5 / 512);
        }
    }
    if (kind == R_ENGINE && t == T_MACHINE && !a->calm) sx += hash(now / 55, h) % 4 == 0;           /* they run */
    if (!a->calm && (recent(a, now, EV_SEARCH, wx, wy, 220, &age) || recent(a, now, EV_LEVER, wx, wy, 220, &age)))
        { sx += (age / 40 & 1) ? 2 : -2; sy -= age < 110 ? 2 : 0; }
    if (!hid) sprite_as(fb, id, sx, sy, pal, 0);
    {
        int const light = light_on(i, j);
        bool const blink = a->calm || (now + h % 2000) % 2000 < 1700;
        switch (t) {
        case T_CRATE:       if (!(flags & F_OPEN)) status(fb, sx + 19, sy + 22, RGB(196, 150, 84), light); break;
        case T_LOCKER:      status(fb, sx + 25, sy + 12, TEAL, light); break;
        case T_VALVE:       if (!(flags & F_OPEN)) status(fb, sx + 19, sy + 14, RGB(255, 96, 56), light); break;
        case T_SWITCH:      status(fb, sx + 19, sy + 10, g->live[g->room] ? RGB(120, 200, 255) : RGB(80, 140, 255), light); break;
        case T_LEVER:       if (blink) status(fb, sx + 19, sy + 30, DANGER, light); break;
        case T_BREAKER:     if (blink) status(fb, sx + 19, sy + 9, AMBER, light); break;
        case T_BREAKER_ON:  status(fb, sx + 19, sy + 9, RGB(110, 240, 130), light); break;
        case T_BARREL: case T_WEIGHT_BARREL: status(fb, sx + 19, sy + 11, RGB(255, 140, 50), light); break;
        case T_MINE:        if (now % 900 < 180 || a->calm) status(fb, sx + 19, sy + 18, DANGER, light); break;
        case T_AIRLOCK:     break;
        case T_MACHINE:     if (blink && h % 3) status(fb, sx + 9 + (int)(h >> 4 & 15), sy + 12, h & 64 ? RGB(80, 190, 110) : RGB(190, 130, 60), light + 90); break;
        default: break;
        }
    }
    if (hid) return;
    if (t == T_CRATE && (flags & F_OPEN) && item_sprite(g->data[wy][wx]) >= 0)      /* left open: what is in it shows */
        sprite_as(fb, item_sprite(g->data[wy][wx]), sx, sy - 5, pal, 0);
    if (t == T_SALVAGE && !a->calm) {
        int const p = (int)((now + h % 1700) % 1700);
        if (p < 360) sparkle(fb, sx + 11 + (int)(h >> 5 & 15), sy + 16 + (int)(h >> 9 & 7), p < 180 ? p * 256 / 180 : (360 - p) * 256 / 180);
    }
}

/* A blow lands on every tile it reaches; the first is next to its owner. */
static void hatch(Pen *fb, int x, int y)
{
    for (int j = 0; j < TILE_PX; j++)
        for (int i = 0; i < TILE_PX; i++) {
            int const k = (i + j) & 15, px = x + i, py = y + j;
            if (px < fb->win.x0 || px >= fb->win.x1 || py < fb->win.y0 || py >= fb->win.y1) continue;
            if (k < 6) fb->px[py * SCREEN_W + px] = DANGER;
            else if (k < 8) fb->px[py * SCREEN_W + px] = 0;
        }
    frame(fb, x, y, TILE_PX, TILE_PX, 2, DANGER);
}

/* What blue would hit: amber dots and an edge round the whole of it, unlike the stripes of a blow. */
static void draw_preview(Pen *fb, const Game *g)
{
    bool in[ROOM + 2][ROOM + 2];
    if (!S.preview) return;
    memset(in, 0, sizeof in);
    for (int n = 0; n < S.preview; n++) {
        int const i = S.px[n] - room_x(g->room), j = S.py[n] - room_y(g->room);
        if (i >= 0 && j >= 0 && i < ROOM && j < ROOM) in[j + 1][i + 1] = true;
    }
    for (int j = 0; j < ROOM; j++)
        for (int i = 0; i < ROOM; i++) {
            if (!in[j + 1][i + 1] || unlit(i, j)) continue;
            int const x = S.ox + i * ART, y = row_y(j * ART);
            for (int b = 5, line = 0; b < ART; b += 7, line ^= 1)
                for (int q = 5 + line * 5; q < ART; q += 9) { rect(fb, x + q - 2, y + b - 2, 4, 4, 0); rect(fb, x + q - 1, y + b - 1, 3, 3, AMBER); }
            if (!in[j][i + 1]) rect(fb, x, y, ART, 2, AMBER);
            if (!in[j + 2][i + 1]) rect(fb, x, y + ART - 2, ART, 2, AMBER);
            if (!in[j + 1][i]) rect(fb, x, y, 2, ART, AMBER);
            if (!in[j + 1][i + 2]) rect(fb, x + ART - 2, y, 2, ART, AMBER);
        }
}

/* Four thick corners round a tile, on a black edge. */
static void brackets(Pen *fb, int x, int y, uint16_t c)
{
    for (int k = 0; k < 4; k++) {
        int cx = x + (k & 1 ? TILE_PX - 10 : 0), cy = y + (k & 2 ? TILE_PX - 10 : 0);
        int hy = cy + (k & 2 ? 7 : 0), vx = cx + (k & 1 ? 7 : 0);
        rect(fb, cx - 1, hy - 1, 12, 5, 0);
        rect(fb, vx - 1, cy - 1, 5, 12, 0);
        rect(fb, cx, hy, 10, 3, c);
        rect(fb, vx, cy, 3, 10, c);
    }
}

/* 6 x 7 marks, one bit a pixel: what a creature is up to. */
enum { M_ASLEEP, M_LOOKING, M_HUNTING, M_STUNNED };
static const uint8_t mark_bits[4][7] = {
    { 0x3F, 0x02, 0x04, 0x08, 0x10, 0x3F, 0x00 },       /* z */
    { 0x1E, 0x33, 0x03, 0x06, 0x0C, 0x00, 0x0C },       /* ? */
    { 0x0C, 0x0C, 0x0C, 0x0C, 0x00, 0x0C, 0x0C },       /* ! */
    { 0x0C, 0x0C, 0x3F, 0x1E, 0x1E, 0x33, 0x00 },       /* a star */
};

enum { MARK_W = 18, MARK_H = 21 };
static void mark(Pen *fb, int m, int x, int y)
{
    static const uint16_t ink[4] = { WHITE, AMBER, DANGER, STAR };
    for (int pass = 0; pass < 2; pass++)
        for (int j = 0; j < 7; j++)
            for (int i = 0; i < 6; i++)
                if (mark_bits[m][j] & (0x20 >> i)) {
                    if (pass) rect(fb, x + i * 3, y + j * 3, 3, 3, ink[m]);
                    else rect(fb, x + i * 3 - 2, y + j * 3 - 2, 7, 7, 0);
                }
}

/* Beside its head, or wherever else it covers nobody. */
static void mark_place(const App *a, int k, int x, int y, int *mx, int *my)
{
    static const int8_t at[6][2] = { { 28, -14 }, { -9, -14 }, { 31, 10 }, { -13, 10 }, { 10, -29 }, { 10, 37 } };
    for (int n = 0; n < 6; n++) {
        int const px = x + at[n][0], py = y + at[n][1];
        bool ok = px >= 2 && py >= ROOM_TOP + 2 && px + MARK_W <= SCREEN_W - 2 && py + MARK_H <= ROOM_END - 2;
        for (int o = 0; o <= C_KINDS && ok; o++) {
            if (o == k + 1 || (o && S.seen[o - 1] < 32)) continue;
            int const ox = S.ox + S.who[o].x - room_x(a->g.room) * ART, oy = row_y(S.who[o].y - room_y(a->g.room) * ART);
            ok = px + MARK_W < ox + 1 || px > ox + 37 || py + MARK_H < oy - 9 || py > oy + 36;
        }
        if (ok || n == 5) { *mx = clampi(px, 2, SCREEN_W - MARK_W - 2); *my = clampi(py, ROOM_TOP + 2, ROOM_END - MARK_H - 2); if (ok) return; }
    }
    *mx = clampi(x + 28, 2, SCREEN_W - MARK_W - 2);
    *my = clampi(y - 13, ROOM_TOP + 2, ROOM_END - MARK_H - 2);
}

/* The blow that lands or misses now: whose, and how far into it. */
static const Event *blow(const App *a, uint32_t now, const Creature *c, uint32_t *age)
{
    const Event *e = recent(a, now, EV_HIT, c->x, c->y, 300, age);
    if (e && !(e->x == a->g.px && e->y == a->g.py) && e->dir == c->dir) return e;
    return recent(a, now, EV_MISS, c->x, c->y, 300, age);
}

static const int CREATURE_HP[C_KINDS] = { 3, 2, 4, 2, 2, 3 };

static void draw_creature(Pen *fb, const App *a, uint32_t now, int k)
{
    static const struct { int16_t walk[3], idle[3], wind[3], slash[3], crouch[3], stun; } art[C_KINDS] = {
#define SET(N) { { SPR_##N##_N_0, SPR_##N##_E_0, SPR_##N##_S_0 }, { SPR_##N##_IDLE_N_0, SPR_##N##_IDLE_E_0, SPR_##N##_IDLE_S_0 }, \
                 { SPR_##N##_WIND_N_0, SPR_##N##_WIND_E_0, SPR_##N##_WIND_S_0 }, { SPR_##N##_SLASH_N_0, SPR_##N##_SLASH_E_0, SPR_##N##_SLASH_S_0 }, \
                 { SPR_##N##_CROUCH_N, SPR_##N##_CROUCH_E, SPR_##N##_CROUCH_S }, SPR_##N##_STUN_0 }
        SET(STALKER), SET(CRAWLER), SET(SLEEPER),
        { { SPR_SHADE_N_0, SPR_SHADE_E_0, SPR_SHADE_S_0 }, { SPR_SHADE_STILL_N_0, SPR_SHADE_STILL_E_0, SPR_SHADE_STILL_S_0 }, { SPR_SHADE_WIND_N_0, SPR_SHADE_WIND_E_0, SPR_SHADE_WIND_S_0 },
          { SPR_SHADE_SLASH_N_0, SPR_SHADE_SLASH_E_0, SPR_SHADE_SLASH_S_0 }, { SPR_SHADE_WIND_N_1, SPR_SHADE_WIND_E_1, SPR_SHADE_WIND_S_1 }, SPR_SHADE_STUN_0 },
        SET(LISTENER), SET(MIMIC),
#undef SET
    };
    const Creature *c = &a->g.c[k];
    const Mover *m = &S.who[k + 1];
    int const kind = c->kind % C_KINDS, face = c->dir == DIR_N ? 0 : c->dir == DIR_S ? 2 : 1;
    int x = S.ox + m->x - room_x(a->g.room) * ART, y = row_y(m->y - room_y(a->g.room) * ART), mirror = c->dir == DIR_W, id;
    uint32_t age = 0, since_turn = a->move_ms ? since(now, a->move_ms) : 9999;
    const Event *hit = blow(a, now, c, &age);
    bool const walking = since_turn < STEP_MS && (m->fx != c->x * ART || m->fy != c->y * ART);
    if (hit) {
        id = art[kind].slash[face] + (int)(age < 60 ? 0 : age < 120 ? 1 : age < 190 ? 2 : 3);
        if (!a->calm) {                         /* a lunge; from a crouch it is a leap of two tiles and back */
            int const arc_ = isin((int)age * 512 / 300), push = arc_ * (S.leapt[k] ? 70 : 13) / 256;
            x += DX[c->dir & 3] * push; y += DY[c->dir & 3] * push - (S.leapt[k] ? arc_ * 14 / 256 : 0);
        }
    } else if (kind == C_MIMIC && recent(a, now, EV_WAKE, c->x, c->y, 450, &age)) { id = SPR_MIMIC_OPEN_0 + clampi((int)age / 90, 0, 4); mirror = 0; }
    else if (c->state == S_ASLEEP) { id = SPR_SLEEP_0 + slow(a, now, 620, 0); mirror = 0; }
    else if (c->wind) {
        id = c->wind == 3 ? art[kind].crouch[face] : art[kind].wind[face] + (since_turn > 110);
        if (!a->calm) x += (int)(now / 70 & 1);                     /* it trembles before it strikes */
    } else if (walking) {
        int const far = (abs(c->x * ART - m->fx) + abs(c->y * ART - m->fy) + 16) / ART, first = ((m->fx + m->fy) / ART & 1) * 4;
        id = art[kind].walk[face] + ((first + (int)since_turn * 4 * (far ? far : 1) / STEP_MS) & 7);
    } else if (c->stun) { id = art[kind].stun + slow(a, now, 150, 0); mirror = 0; }
    else if (kind == C_SHADE) {                 /* it never moves while you look */
        uint32_t const h = hash(c->x * 7u, c->y * 13u + a->g.seed);
        int const snap = (int)since(now, S.caught);
        if (!game_in_beam(&a->g, c->x, c->y)) id = art[kind].walk[face] + (int)(h & 7);         /* low, and ready */
        else if (snap < 90 && !a->calm) id = art[kind].wind[face];                              /* stopped in mid blow: it snaps back */
        else {
            id = art[kind].idle[face] + (int)(h % 3);
            if (!a->calm) x += snap < 420 ? (int)(now / 45 & 1) * 2 - 1 : (hash(now / 70, h) & 3) == 0;     /* and trembles */
        }
    } else id = art[kind].idle[face] + slow(a, now, a->g.room_kind[a->g.room] == R_CRYO ? 1100 : 380, (uint32_t)k);        /* stiff with cold */

    int const lit = S.bright || c->wind || hit ? 7 : clampi((light_on(clampi((m->x - room_x(a->g.room) * ART + HALF) / ART, 0, ROOM - 1), clampi((m->y - room_y(a->g.room) * ART + HALF) / ART, 0, ROOM - 1)) + 40) / 24, 0, 7), show = S.seen[k] >> 5;
    const uint16_t *pal = kind == C_SHADE && lit < 4 ? (show > 3 ? L.eyes : NULL) : lit < 4 && show > 3 ? L.pale : a->g.room_kind[a->g.room] == R_CRYO && show > 6 ? L.frost : spr_light[LV_OWN + (lit < show ? lit : show)];
    if (!pal) return;                           /* it goes out like a lamp */
    if (recent(a, now, EV_HURT, c->x, c->y, 240, &age)) {
        if (!a->calm) x += (age / 40 & 1) ? 3 : -3;
        if (age < 100 && !a->calm) pal = spr_light[LV_STRUCK];
    }
    if (S.bright) rim(fb, id, x, y, WHITE, mirror);
    sprite_as(fb, id, x, y, pal, mirror);
}

/* Over everything, so that no sprite covers it. */
static void creature_marks(Pen *fb, const App *a, uint32_t now, int k)
{
    const Creature *c = &a->g.c[k];
    if (S.seen[k] < 128 || a->g.outcome != G_PLAY || game_disguised(c)) return;
    int const x = S.ox + S.who[k + 1].x - room_x(a->g.room) * ART, y = row_y(S.who[k + 1].y - room_y(a->g.room) * ART);
    int const m = c->stun ? M_STUNNED : c->state == S_ASLEEP ? M_ASLEEP : c->state == S_HUNT ? M_HUNTING : c->state == S_INVESTIGATE ? M_LOOKING : -1;
    int mx, my;
    uint32_t age;
    mark_place(a, k, x, y, &mx, &my);
    if (!a->calm) {
        if (m == M_ASLEEP) my -= (int)(now / 200 % 6);
        if (m == M_HUNTING && recent(a, now, EV_NOTICE, c->x, c->y, 320, &age)) my -= isin((int)age * 512 / 320) * 9 / 256;
        if (m == M_STUNNED) mx += isin((int)(now & 1023)) * 3 / 256;
    }
    if (my < ROOM_TOP + 2) my = ROOM_TOP + 2;
    if (m >= 0) mark(fb, m, mx, my);
    int const most = CREATURE_HP[c->kind % C_KINDS];
    if (c->hp && c->hp < most) {                                    /* one block for each point */
        int const w = most * 8 + 1, bx = x + HALF - w / 2, by = y + 37 > ROOM_END - 7 ? y - 14 : y + 33;
        rect(fb, bx - 1, by - 1, w + 2, 7, 0);
        for (int i = 0; i < most; i++) rect(fb, bx + 1 + i * 8, by + 1, 6, 3, i < c->hp ? DANGER : STEEL);
    }
}

static void draw_player(Pen *fb, const App *a, uint32_t now)
{
    static const int16_t walk[4] = { SPR_DIVER_N_0, SPR_DIVER_E_0, SPR_DIVER_S_0, SPR_DIVER_E_0 };
    static const int16_t idle[4] = { SPR_DIVER_IDLE_N_0, SPR_DIVER_IDLE_E_0, SPR_DIVER_IDLE_S_0, SPR_DIVER_IDLE_E_0 };
    static const int16_t push[4] = { SPR_DIVER_PUSH_N, SPR_DIVER_PUSH_E, SPR_DIVER_PUSH_S, SPR_DIVER_PUSH_E };
    static const int16_t hurt[4] = { SPR_DIVER_HIT_N, SPR_DIVER_HIT_E, SPR_DIVER_HIT_S, SPR_DIVER_HIT_E };
    static const int16_t aim[4] = { SPR_DIVER_AIM_N, SPR_DIVER_AIM_E, SPR_DIVER_AIM_S, SPR_DIVER_AIM_E };
    const Game *g = &a->g;
    const Mover *m = &S.who[0];
    int const d = g->dir & 3, fx = g->px + DX[d], fy = g->py + DY[d];
    int x = S.ox + m->x - room_x(g->room) * ART, y = row_y(m->y - room_y(g->room) * ART), mirror = d == DIR_W, id;
    uint32_t age = 0, since_turn = a->move_ms ? since(now, a->move_ms) : 9999;
    bool const walking = since_turn < STEP_MS && (m->fx != g->px * ART || m->fy != g->py * ART);
    int const lit = clampi(light_on(clampi((m->x - room_x(g->room) * ART + HALF) / ART, 0, ROOM - 1), clampi((m->y - room_y(g->room) * ART + HALF) / ART, 0, ROOM - 1)) / 36, 1, 7), own = S.lamp * 7 / 256;
    const uint16_t *pal = S.bright ? spr_palette : spr_light[LV_OWN + (lit > own ? lit : own)];

    if (g->hidden) {                            /* only the visor shows, through the locker's slits */
        rect(fb, x + 10, y + 6, 19, 9, 0);
        rect(fb, x + 12, y + 8, 15, 5, now % 2000 < 1500 ? TEAL : TEAL_LO);
        rect(fb, x + 13, y + 8, 5, 2, WHITE);
        brackets(fb, x, y, WHITE);
        return;
    }
    if (g->outcome == G_DEAD_HIT || g->outcome == G_DEAD_AIR) {
        int const t = (int)since(now, a->end_ms);
        if (t < 170 && g->outcome == G_DEAD_HIT) { id = hurt[d]; if (t < 90 && !a->calm) pal = spr_light[LV_STRUCK]; }
        else { id = SPR_DIVER_DEAD_0 + clampi((t - 170) / 110, 0, 3); mirror = 0; }
        if (tile_at(g, g->px, g->py) == T_HOLE) {                   /* down among the stars */
            Pen in = { fb->px, meet(fb->win, (Window){ x - 8, y - 24, x + ART + 8, y + ART - 4 }) };
            if (t < 700) sprite_as(&in, hurt[d], x, y + t * t / 12000, spr_light[LV_OWN + clampi(7 - t / 90, 0, 7)], d == DIR_W);
            return;
        }
        sprite_as(fb, id, x, y, pal, mirror);
        return;
    }
    if (g->outcome == G_WON) pal = spr_light[LV_OWN + clampi(7 - ((int)since(now, a->end_ms) - 250) / 80, 0, 7)];
    const Event *hit = recent(a, now, EV_HIT, -1, 0, 280, &age);
    if (hit) {
        id = hurt[d];
        if (!a->calm) {
            int const back = age < 280 ? (280 - (int)age) * 7 / 280 : 0;
            if (hit->x != g->px || hit->y != g->py) { x += DX[hit->dir & 3] * back; y += DY[hit->dir & 3] * back; }
            if (age < 100) pal = spr_light[LV_STRUCK];
        }
    } else if (recent(a, now, EV_SHOT, -1, 0, 260, &age)) {
        id = aim[d];
        if (!a->calm && age < 120) { x -= DX[d] * 3; y -= DY[d] * 3; }
    } else if (walking) {
        id = recent(a, now, EV_PUSH, -1, 0, STEP_MS + 20, &age) ? push[d] : walk[d] + (((((m->fx + m->fy) / ART) & 1) * 4 + (int)since_turn * 4 / STEP_MS) & 7);
    } else if (recent(a, now, EV_DOOR, fx, fy, 200, &age) || recent(a, now, EV_FORCE, fx, fy, 260, &age) || recent(a, now, EV_SEARCH, fx, fy, 260, &age)
               || recent(a, now, EV_LEVER, fx, fy, 260, &age) || recent(a, now, EV_SWITCH, fx, fy, 260, &age) || recent(a, now, EV_STEAM, fx, fy, 260, &age)
               || recent(a, now, EV_BREAKER, fx, fy, 260, &age) || recent(a, now, EV_BATON, fx, fy, 260, &age) || recent(a, now, EV_USE, fx, fy, 260, &age)) {
        id = push[d];
        if (!a->calm) { int const k = isin((int)age * 2) * 4 / 256; x += DX[d] * clampi(k, 0, 4); y += DY[d] * clampi(k, 0, 4); }
    } else if (a->screen == SCR_AIM && a->aim_slot == PACK) id = aim[d];
    else id = idle[d] + slow(a, now, 480, 0);
    if (S.bright) rim(fb, id, x, y, WHITE, mirror);
    sprite_as(fb, id, x, y, pal, mirror);
    if (S.lamp < 128 && d != DIR_N && !hit) { glow(fb, x + HALF + DX[d] * 6, y + 9, 13, TEAL, 150); rect(fb, x + HALF - 2 + DX[d] * 6, y + 8, 5, 2, TEAL_LO); }
}

/* ------------------------------------------------------------ effects */

/* Hot specks thrown from x, y that fall and die. */
static void sparks(Pen *fb, int x, int y, uint32_t seed, int age, int len, int n, int speed)
{
    if (age < 0 || age >= len) return;
    for (int i = 0; i < n; i++) {
        uint32_t const h = hash(seed, (uint32_t)i);
        int const life = len * (int)(40 + h % 60) / 100, ang = (int)(h >> 7 & 1023), v = speed * (int)(40 + (h >> 17) % 60) / 100;
        if (age >= life) continue;
        int p[4];
        for (int k = 0; k < 2; k++) {
            int const t = age - k * 34 < 0 ? 0 : age - k * 34;
            p[k * 2] = x + icos(ang) * v / 256 * t / 1000;
            p[k * 2 + 1] = y + isin(ang) * v / 340 * t / 1000 - t * 26 / 1000 + (t * t / 1000) * 90 / 1000;
        }
        streak(fb, p[2], p[3], p[0], p[1], age * 3 < life ? RGB(255, 246, 200) : age * 3 < life * 2 ? RGB(255, 196, 70) : RGB(232, 110, 34), 32, false);
    }
}

static void dust(Pen *fb, int x, int y, int age, int len, int cover)
{
    if (age >= 0 && age < len) effect(fb, FX_DUST_0 + age * 4 / len, x, y, 256, cover, 0, SOOT);
}

/* Steam that hangs over a tile while it blows. */
static void steam_over(Pen *fb, const App *a, uint32_t now, int x, int y, uint32_t seed, int turns)
{
    for (int i = 0; i < 4; i++) {
        uint32_t const h = hash(seed, (uint32_t)i), len = 1100;
        int const t = a->calm ? 400 : (int)((now + (uint32_t)i * len / 4 + h % 150) % len);
        puff(fb, x + (int)(h >> 4 & 15) - 8, y + 6 - t / 60 + (int)(h >> 9 & 7), h, t, (int)len, 300, turns > 1 ? 170 : 100, MIST);
    }
}

/* The side of the room that faces space. */
static int hull_side(const Game *g)
{
    int const col = g->room % GRID, row = g->room / GRID;
    if (row == 0 || !g->room_kind[g->room - GRID]) return DIR_N;
    if (col == GRID - 1 || !g->room_kind[g->room + 1]) return DIR_E;
    if (col == 0 || !g->room_kind[g->room - 1]) return DIR_W;
    return DIR_S;
}
static void hull_hole(const Game *g, int *x, int *y)                /* where it tears, away from the door in the middle */
{
    int const d = hull_side(g);
    *x = S.ox + (d == DIR_E ? 10 * ART + 16 : d == DIR_W ? 20 : 2 * ART + 26);
    *y = S.oy + (d == DIR_S ? 10 * ART - 6 : d == DIR_N ? 22 : 2 * ART + 26);
}

static void lift(Pen *fb, int id, int x, int y, int age, int len)      /* found: it rises, and fades at the end */
{
    int const t = age * 256 / len, up = 30 * (512 * t - t * t) / 65536;
    if (age < len) sprite_as(fb, id, x, y - 6 - up, spr_light[LV_OWN + (t < 180 ? 7 : clampi(7 - (t - 180) / 10, 0, 7))], 0);
}

static uint32_t fx_len(int type)                                    /* how long each event is on screen */
{
    switch (type) {
    case EV_BLAST: return 700;
    case EV_BREACH: return 1200;
    case EV_KILL: return 1500;
    case EV_PICKUP: case EV_SALVAGE: case EV_LURE: case EV_BOLT: case EV_WEIGHT: return 900;
    case EV_NOISEMAKER: return 1250;
    case EV_STEAM: case EV_SHOCK: case EV_MINE: case EV_USE: case EV_BREAKER: case EV_SWITCH: case EV_SHOT: case EV_BATON: return 560;
    case EV_FIRE: case EV_CRACK: return 420;
    case EV_FALL: return 700;
    case EV_POWER_CUT: return 1100;
    case EV_HIT: case EV_MISS: case EV_HURT: case EV_FORCE: case EV_BREAK: case EV_CRUSH: case EV_LEVER: case EV_VENT: case EV_NOTICE: return 420;
    case EV_DOOR: case EV_SEARCH: case EV_PUSH: case EV_STUN: case EV_STEP: return 260;
    default: return 0;
    }
}

static uint32_t event_ms(const Event *e) { return e->type == EV_PUSH && e->a > 1 ? (uint32_t)slide_ms(e->a) + 260 : fx_len(e->type); }

static void draw_event(Pen *fb, const App *a, uint32_t now, int n)
{
    static const uint8_t turned[4] = { FLIP_Y, TURN, 0, TURN | FLIP_X };        /* made to face south */
    static const uint8_t pointed[4] = { TURN | FLIP_Y, 0, TURN, FLIP_X };       /* made to face east */
    const Game *g = &a->g;
    const Event *e = &a->fx[n].e;
    int const t = (int)(now - a->fx[n].ms), d = e->dir & 3;
    int sx, sy, fx, fy;
    if (!e->type || t < 0 || t >= (int)event_ms(e) || !on_screen(g, e->x, e->y, &sx, &sy)) return;
    if (S.black && e->type != EV_BLAST && e->type != EV_FIRE && e->type != EV_MINE && e->type != EV_SHOT && e->type != EV_SHOCK && e->type != EV_BATON && e->type != EV_NOISEMAKER && e->type != EV_BREACH
        && (!known(g, e->x - room_x(g->room), e->y - room_y(g->room)) || unlit(e->x - room_x(g->room), e->y - room_y(g->room)))) return;         /* you hear it */
    uint32_t const seed = hash(a->fx[n].ms, (uint32_t)n);
    int const cx = sx + HALF, cy = sy + HALF;
    bool const calm = a->calm;
    if (!on_screen(g, a->fx[n].fromx, a->fx[n].fromy, &fx, &fy)) { fx = sx; fy = sy; }

    switch (e->type) {
    case EV_DOOR:
        dust(fb, cx - 11, cy + 13, t - 90, 170, 150); dust(fb, cx + 11, cy + 13, t - 90, 170, 150);
        break;
    case EV_SEARCH:
        dust(fb, cx, cy + 12, t, 260, 200);
        break;
    case EV_PUSH:
        if (e->a > 1) {                         /* where it stops, it hits */
            int const x = cx + DX[d] * (e->a * ART + 15), y = cy + DY[d] * (e->a * ART + 13), u = t - slide_ms(e->a);
            sparks(fb, x, y, seed, u, 240, 9, 100); dust(fb, x, y + 8, u, 260, 220);
            break;
        }
        dust(fb, sx + HALF - DX[d] * 14, sy + 31 - DY[d] * 8, t, 260, 200);
        break;
    case EV_PICKUP:
        if (item_sprite(e->a) >= 0) lift(fb, item_sprite(e->a), sx, sy, t, 900);
        if (!calm && t < 500) glow(fb, cx, cy - t / 20, 40, AMBER, 150 - t * 150 / 500);
        break;
    case EV_SALVAGE: {
        char s[8] = "+";
        int v = e->a, k = 1;
        if (v >= 100) s[k++] = (char)('0' + v / 100 % 10);
        if (v >= 10) s[k++] = (char)('0' + v / 10 % 10);
        s[k++] = (char)('0' + v % 10);
        int const up = 30 * t / 900, y = sy < ROOM_TOP + 40 ? sy + 40 : sy - up;
        lift(fb, SPR_MINI_SALVAGE, clampi(sx - 14, 0, 999), sy + 4, t, 900);
        if (t < 800) for (int p = 0; p < 2; p++) text(fb, &font_small, clampi(sx + 16, 0, SCREEN_W - 50) + (p ? 0 : 2), y + (p ? 0 : 2), s, p ? AMBER : 0);
        break;
    }
    case EV_USE:
        for (int i = 0; i < 7; i++) {
            uint32_t const h = hash(seed, (uint32_t)i);
            int const at = t - (int)(h % 200), px = cx + (int)(h >> 8 & 31) - 16, py = cy + 10 - at / 14;
            uint16_t const c = e->a == IT_MEDKIT ? RGB(150, 255, 170) : RGB(150, 210, 255);
            if (at < 0 || at > 340 || e->a == IT_MINE) continue;
            rect(fb, px - 2, py, 5, 1, c); rect(fb, px, py - 2, 1, 5, c);
        }
        break;
    case EV_FORCE: case EV_BREAK:
        sparks(fb, cx, cy + 4, seed, t, 420, 14, 150);
        dust(fb, cx - 8, cy + 12, t, 300, 220); dust(fb, cx + 9, cy + 8, t - 60, 300, 220);
        if (!calm) glow(fb, cx, cy, 46, AMBER, 200 - t * 200 / 420);
        break;
    case EV_CRUSH:
        sparks(fb, cx, cy, seed, t - 60, 360, 22, 210);
        if (!calm && t > 60) glow(fb, cx, cy, 60, AMBER, 260 - t * 260 / 420);
        break;
    case EV_STEP: break;
    case EV_HIT: case EV_MISS:
        if (e->x == g->px && e->y == g->py && e->type == EV_HIT) break;         /* a trap, not a claw */
        if (t >= 60 && t < 360) {
            int leap = 0;
            for (int k2 = 0; k2 < C_KINDS; k2++) leap |= S.leapt[k2] && g->c[k2].x == e->x && g->c[k2].y == e->y;
            int const far = leap ? 2 : e->type == EV_HIT && (abs(g->px - e->x) + abs(g->py - e->y)) > 1 ? 2 : 1, k = (t - 60) / 60;
            effect(fb, FX_SLASH_0 + k, cx + DX[d] * ART * far, cy + DY[d] * ART * far, 270, 256, turned[d], CLAW);
        }
        if (e->type == EV_MISS) dust(fb, cx + DX[d] * ART, cy + 10 + DY[d] * ART, t - 160, 260, 200);
        break;
    case EV_SHOT: {
        int const mx = fx + HALF + DX[d] * 24, my = fy + 14 + DY[d] * 24;
        int ex = cx, ey = cy - 4;
        if (abs(ex - mx) + abs(ey - my) < 8) { ex = mx + DX[d] * 24; ey = my + DY[d] * 24; }
        if (t < 90) streak(fb, mx, my, ex, ey, RGB(255, 236, 160), 30 - t / 4, true);
        else if (t < 200) streak(fb, mx, my, ex, ey, RGB(200, 180, 140), 16 - t / 14, false);
        if (t < 90) effect(fb, FX_MUZZLE_0 + (t > 45), fx + HALF + DX[d] * 17, fy + 14 + DY[d] * 17, 230, 256, pointed[d], FIRE);
        if (!calm && t < 160) glow(fb, mx, my, 84, RGB(255, 210, 130), 260 - t * 260 / 160);
        sparks(fb, ex, ey, seed, t - 30, 330, 14, 170);
        puff(fb, mx, my - t / 40, seed, t - 60, 460, 150, 130, MIST);
        break;
    }
    case EV_STUN:
        for (int i = 0; i < 5; i++) { int const q = i * 205 + t; sparkle(fb, cx + icos(q) * (8 + t / 14) / 256, sy + 4 + isin(q) * (6 + t / 24) / 256, 256 - t); }
        break;
    case EV_NOISEMAKER: {
        if (t < 340) {
            int const px = fx + (sx - fx) * t / 340, py = fy + (sy - fy) * t / 340 - isin(t * 512 / 340) * 30 / 256;
            rect(fb, px + 12, fy + (sy - fy) * t / 340 + 24, 9, 3, 0);
            sprite_as(fb, SPR_MINI_ROUND + 0, px, py, spr_palette, 0);
            break;
        }
        sprite_as(fb, SPR_IC_NOISE, sx, sy + 2 - ((t / 60) & 1), spr_light[LV_OWN + clampi(7 - (t - 1000) / 30, 0, 7)], 0);
        for (int i = 0; i < 3; i++) { int const q = t - 340 - i * 170; if (q > 0 && q < 600) ring(fb, cx, cy, 12 + q * 190 / 600, AMBER, 26 - q * 26 / 600); }
        break;
    }
    case EV_LURE:
        for (int i = 0; i < 3; i++) { int const q = t - i * 200; if (q > 0 && q < 500) ring(fb, cx, cy, 10 + q * 170 / 500, AMBER, 28 - q * 28 / 500); }
        break;
    case EV_STEAM: {
        static const uint8_t reach = 4 * ART + 8;
        for (int i = 0; i < 14; i++) {
            int const at = t - i * 34, go = at * 420 / 1000;
            if (at < 0 || go > reach) continue;
            uint32_t const h = hash(seed, (uint32_t)i);
            int const side = ((int)(h & 15) - 8) * go / reach;
            puff(fb, cx + DX[d] * (14 + go) + DY[d] * side, cy + DY[d] * (14 + go) + DX[d] * side, h, at, 420, 120 + go * 2, 210, MIST);
        }
        if (!calm && t < 240) glow(fb, cx + DX[d] * 26, cy + DY[d] * 26, 50, WHITE, 180 - t * 180 / 240);
        break;
    }
    case EV_SWITCH:
        if (!calm) glow(fb, cx, cy - 8, 50, RGB(80, 160, 255), 220 - t * 220 / 560);
        sparks(fb, cx, cy - 8, seed, t, 300, 8, 110);
        break;
    case EV_BREAKER:
        sparks(fb, cx, cy - 4, seed, t, 460, 16, 150);
        if (!calm) glow(fb, cx, cy - 4, 60, RGB(110, 255, 150), 240 - t * 240 / 560);
        break;
    case EV_SHOCK: case EV_BATON: {
        uint32_t const f = seed + (uint32_t)(t / (calm ? 280 : 60));
        if (t < 420)
            for (int i = 0; i < 3; i++) {
                uint32_t const h = hash(f, (uint32_t)i);
                if (e->type == EV_BATON) arc(fb, cx - DX[d] * 22, cy - DY[d] * 22 - 2, cx + (int)(h & 15) - 8, cy + (int)(h >> 5 & 15) - 14, h);
                else arc(fb, sx + 2 + (int)(h & 27), sy + 30, sx + 4 + (int)(h >> 6 & 23), sy - 8 + (int)(h >> 12 & 15), h);
            }
        glow(fb, cx, cy, 58, RGB(60, 140, 255), 240 - t * 240 / 560);
        sparks(fb, cx, cy, seed, t, 420, 10, 140);
        break;
    }
    case EV_MINE: case EV_BLAST: {
        bool const big = e->type == EV_BLAST;
        int const len = big ? 700 : 520, f = t * 8 / len;
        if (f < 8) effect(fb, FX_BLAST_0 + f, cx, cy - 4 - t / 50, big ? 300 : 170, 256, (int)(seed & 3), FIRE);
        glow(fb, cx, cy, big ? 130 : 70, RGB(255, 140, 50), calm ? 90 - t * 90 / len : 300 - t * 300 / len);
        if (t < 260) ring(fb, cx, cy, 14 + t * (big ? 96 : 50) / 260, RGB(255, 230, 180), 26 - t * 26 / 260);
        sparks(fb, cx, cy, seed, t, len, big ? 34 : 16, big ? 330 : 200);
        for (int i = 0; i < (big ? 9 : 4); i++) {   /* bits of the barrel */
            uint32_t const h = hash(seed + 5, (uint32_t)i);
            int const v = 60 + (int)(h % 90), q = (int)(h >> 8 & 1023), px = cx + icos(q) * v / 256 * t / 620, py = cy + isin(q) * v / 340 * t / 620 - isin(clampi(t * 512 / 620, 0, 511)) * 22 / 256;
            if (t < 620) { rect(fb, px - 1, py - 1, 5, 4, 0); rect(fb, px, py, 3, 2, i & 1 ? RGB(204, 58, 42) : RGB(92, 96, 104)); }
        }
        break;
    }
    case EV_LEVER:
        if (!calm) glow(fb, cx, cy - 6, 70, RGB(255, 60, 40), 220 - t * 220 / 420);
        break;
    case EV_BREACH: {                           /* all the air in the room leaves at once, and takes what is loose */
        int hx, hy;
        hull_hole(g, &hx, &hy);
        if (calm) break;
        for (int i = 0; i < 64; i++) {
            uint32_t const h = hash(seed, (uint32_t)i);
            int const px = S.ox + 38 + (int)(h % 342), py = S.oy + 40 + (int)(h >> 9 & 1023) * 330 / 1024, late = (int)(h >> 20 & 511), q = t - late;
            if (q < 0 || q > 420) continue;
            int const k = q * q / 690, k0 = clampi(q - 60, 0, 420) * clampi(q - 60, 0, 420) / 690;         /* 0..256, faster and faster */
            streak(fb, px + (hx - px) * k0 / 256, py + (hy - py) * k0 / 256, px + (hx - px) * k / 256, py + (hy - py) * k / 256, i % 3 ? RGB(190, 214, 236) : WHITE, 24, i % 5 == 0);
        }
        for (int i = 0; i < 7; i++) {
            uint32_t const h = hash(seed + 9, (uint32_t)i);
            int const px = S.ox + 56 + (int)(h % 306), py = S.oy + 56 + (int)(h >> 9 & 255), q = clampi(t - i * 90, 0, 520), k = q * q / 1056;
            if (q > 0 && q < 520) puff(fb, px + (hx - px) * k / 256, py + (hy - py) * k / 256, h, q, 520, 200, 200, MIST);
        }
        glow(fb, hx, hy, 90, RGB(150, 200, 255), 260 - clampi(t, 0, 1000) * 260 / 1000);
        break;
    }
    case EV_KILL: {
        static const int16_t die[C_KINDS] = { SPR_STALKER_DIE_0, SPR_CRAWLER_DIE_0, SPR_SLEEPER_DIE_0, SPR_SHADE_DIE_0, SPR_LISTENER_DIE_0, SPR_MIMIC_DIE_0 };
        int x = sx, y = sy;
        uint32_t age;
        if (recent(a, now, EV_BREACH, -1, 0, 1500, &age)) {
            int hx, hy;
            hull_hole(g, &hx, &hy);
            int const k = clampi(t * t / 1400, 0, 256);
            x += (hx - HALF - sx) * k / 256; y += (hy - HALF - sy) * k / 256;
            if (k > 250) break;
        }
        if (tile_at(g, e->x, e->y) == T_HOLE) {                     /* gone through the deck: smaller, darker, away */
            Pen in = { fb->px, meet(fb->win, (Window){ sx - 8, sy - 20, sx + ART + 8, sy + ART - 4 }) };
            if (t < 520) sprite_as(&in, die[e->a % C_KINDS] + 1, x, y + t * t / 9000, spr_light[LV_OWN + clampi(7 - t / 70, 0, 7)], 0);
            break;
        }
        const uint16_t *pal = t < 100 && !calm ? spr_light[LV_STRUCK] : spr_light[LV_OWN + (t < 950 ? 7 : clampi(7 - (t - 950) / 70, 0, 7))];
        sprite_as(fb, die[e->a % C_KINDS] + clampi(t / (e->a == C_SHADE ? 140 : 95), 0, 4), x, y, pal, 0);
        dust(fb, cx - 12, cy + 12, t - 300, 340, 220); dust(fb, cx + 12, cy + 12, t - 340, 340, 220);
        break;
    }
    case EV_WEIGHT:
        dust(fb, cx - 12, cy + 12, t, 260, 200); dust(fb, cx + 12, cy + 12, t, 260, 200);
        if (!calm) glow(fb, cx, cy, 60, e->a ? RGB(110, 255, 150) : AMBER, 220 - clampi(t, 0, 600) * 220 / 600);
        break;
    case EV_BOLT:
        for (int side = 0; side < 4; side++) {
            int const x = S.ox + (side == DIR_E ? ROOM_PX - HALF : side == DIR_W ? HALF : ROOM_PX / 2), y = S.oy + (side == DIR_S ? ROOM_PX - 40 : side == DIR_N ? HALF : ROOM_PX / 2);
            if (!calm) glow(fb, x, y, 50, BLUE, 220 - clampi(t, 0, 700) * 220 / 700);
        }
        break;
    case EV_VENT:
        for (int i = 0; i < 3; i++) puff(fb, cx + i * 7 - 7, cy - t / 30, seed + (uint32_t)i, t - i * 50, 380, 200, 180, SOOT);
        break;
    case EV_FIRE:
        glow(fb, cx, cy, 44, RGB(255, 150, 50), 200 - t * 200 / 420);
        sparks(fb, cx, cy, seed, t, 420, 8, 110);
        break;
    case EV_CRACK:
        for (int k = 0; k < 4; k++) dust(fb, cx - 14 + k * 9, cy + (k & 1) * 10 - 4, t - k * 40, 280, 230);
        break;
    case EV_FALL:                               /* pieces of the deck go first */
        for (int i = 0; i < 9; i++) {
            uint32_t const h = hash(seed, (uint32_t)i);
            int const q = (int)(h & 1023), out = 15 * (700 - t) / 700, w = 5 * (700 - t) / 700 + 1;
            rect(fb, cx + icos(q) * out / 256 - w / 2, cy + isin(q) * out / 256 - w / 2, w, w, i & 1 ? RGB(74, 86, 96) : RGB(40, 48, 56));
        }
        break;
    case EV_POWER_CUT:
        sparks(fb, cx, cy - 6, seed, t, 700, 18, 160);
        break;
    default: break;
    }
}

/* ------------------------------------------------------------ the room, from the deck up */

/* A point of the doorway on side d, on screen: u along the wall from its middle, v into the room. */
static void at_door(const Game *g, int d, int u, int v, int *x, int *y)
{
    int at = ROOM / 2;
    for (int i = 1; i < ROOM - 1; i++) {
        int const x_ = d == DIR_E ? ROOM - 1 : d == DIR_W ? 0 : i, y_ = d == DIR_S ? ROOM - 1 : d == DIR_N ? 0 : i;
        if (doorlike(tile_at(g, room_x(g->room) + x_, room_y(g->room) + y_))) { at = i; break; }
    }
    *x = S.ox + (d == DIR_E ? ROOM - 1 : d == DIR_W ? 0 : at) * ART + HALF + (DX[d] ? 0 : u) - DX[d] * v;
    *y = (d == DIR_S ? ROOM_END - 20 : S.oy + (d == DIR_N ? 0 : at) * ART + HALF) + (DX[d] ? u : 0) - DY[d] * v;
}

/* The way on: two amber chevrons in the doorway itself, walking out of the room. */
static void goal_arrow(Pen *fb, const App *a, uint32_t now)
{
    int const d = S.side;
    int cx, cy;
    if (d < 0 || a->g.outcome != G_PLAY) return;
    at_door(&a->g, d, 0, 0, &cx, &cy);
    glow(fb, cx, cy, 34, AMBER, 80);
    int const go = a->calm ? 4 : (int)(now % 900) * 12 / 900;
    for (int pass = 0; pass < 2; pass++)                            /* a black edge, then the chevron */
        for (int k = 0; k < 2; k++)
            for (int u = pass ? -12 : -14; u <= (pass ? 12 : 14); u++)
                for (int q = pass ? 0 : -2; q < (pass ? 6 : 8); q++) {
                    int const v = 6 - k * 13 - go + abs(u) + q;
                    spot(fb, cx + (DX[d] ? 0 : u) - DX[d] * v, cy + (DX[d] ? u : 0) - DY[d] * v, pass ? AMBER : 0, 32);
                }
}

/* The goal is in this room: an amber pointer bobs over it, and its light breathes. */
static void goal_mark(Pen *fb, const App *a, uint32_t now)
{
    int sx, sy;
    if (S.side >= 0 || a->g.outcome != G_PLAY || !S.gx || !on_screen(&a->g, S.gx, S.gy, &sx, &sy)) return;
    int const beat = a->calm ? 128 : isin((int)(now * 1024 / 1300 & 511)), y = clampi(sy - 24 - beat * 6 / 256, ROOM_TOP + 2, 999);
    glow(fb, sx + HALF, sy + 14, 40, AMBER, 60 + beat * 110 / 256);
    for (int k = 0; k < 18; k++) rect(fb, sx + HALF - (17 - k), y + k, 2 * (17 - k) + 1, 1, 0);
    for (int k = 0; k < 13; k++) rect(fb, sx + HALF - (13 - k), y + 2 + k, 2 * (13 - k) + 1, 1, AMBER);
}

/* What moves behind a door is heard through it: teal rings come out of the doorway, 1 to 3 of them, faster when it is
 * closer. */
static void tracker_rings(Pen *fb, const App *a, uint32_t now)
{
    if (a->g.lamp_off) return;                  /* no power */
    if (a->g.room_kind[a->g.room] == R_ENGINE)  /* it hears nothing here: snow in every doorway */
        for (int d = 0; d < 4; d++) {
            bool door = false;
            for (int i = 1; i < ROOM - 1; i++) door |= doorlike(tile_at(&a->g, room_x(a->g.room) + (d == DIR_E ? ROOM - 1 : d == DIR_W ? 0 : i), room_y(a->g.room) + (d == DIR_S ? ROOM - 1 : d == DIR_N ? 0 : i)));
            if (!door || d == S.side) continue;
            int cx, cy;
            at_door(&a->g, d, 0, 0, &cx, &cy);
            uint32_t const tick = a->calm ? 1 : now / 110;
            for (int v = -4; v < 4; v++) for (int u = -5; u < 5; u++) {
                uint32_t const q = hash((uint32_t)(v * 16 + u + 99 + d * 500), tick);
                if (q & 1) rect(fb, cx + u * 2, cy + v * 2, 2, 2, q & 2 ? TEAL_LO : RGB(16, 52, 54));
            }
        }
    for (int d = 0; d < 4; d++) {
        int const n = S.bars[d] > 3 ? 3 : S.bars[d];
        if (!n) continue;
        int cx, cy;
        at_door(&a->g, d, 0, 0, &cx, &cy);
        unsigned const period = n == 3 ? 400 : n == 2 ? 800 : 1400;
        int const go = a->calm ? 5 : (int)(now % period * 11 / period);
        for (int k = 0; k < n; k++) {
            int const r = (S.side == d ? 24 : 15) + k * 11 + go, fade = k == n - 1 && !a->calm ? 30 - go * 2 : 30;       /* the last one dies away */
            for (int pass = 0; pass < 2; pass++)
                for (int q = -210; q <= 210; q += 2) {
                    int const u = isin(q & 1023), v = icos(q & 1023);
                    for (int e = pass ? -1 : -3; e <= (pass ? 1 : 3); e++) {
                        if (!pass && abs(e) < 2) continue;
                        int const pu = u * (r + e) / 256, pv = v * (r + e) / 256;
                        spot(fb, cx + (DX[d] ? 0 : pu) - DX[d] * pv, cy + (DX[d] ? pu : 0) - DY[d] * pv, pass ? TEAL : 0, pass ? fade : fade / 2);
                    }
                }
        }
    }
}

/* Where a tap sends you: a quiet ring on the deck. */
static void going_mark(Pen *fb, const App *a, uint32_t now)
{
    int sx, sy;
    if (!a->going || !on_screen(&a->g, a->go_x, a->go_y, &sx, &sy)) return;
    int const r = 11 + (a->calm ? 0 : isin((int)(now & 1023) / 2) * 2 / 256);
    ring(fb, sx + HALF, sy + HALF + 3, r, WHITE, 20);
    ring(fb, sx + HALF, sy + HALF + 3, r - 1, WHITE, 12);
}

/* Dust hangs in the light, vents breathe, broken doors spit, lamps glow. */
static void ambient(Pen *fb, const App *a, uint32_t now)
{
    const Game *g = &a->g;
    int const rx = room_x(g->room), ry = room_y(g->room);
    for (int j = 0; j < ROOM; j++)
        for (int i = 0; i < ROOM; i++) {
            if (!(g->flag[ry + j][rx + i] & (F_SEEN | F_VIS))) continue;
            int const t = g->tile[ry + j][rx + i], cx = S.ox + i * ART + HALF, cy = S.oy + j * ART + HALF;
            uint32_t const h = hash((uint32_t)(rx + i), (uint32_t)(ry + j));
            bool const hid = unlit(i, j);
            if (hid && (t == T_VENT || t == T_CRACK || t == T_HOLE || (t == T_FUSE && g->flag[ry + j][rx + i] & F_OPEN))) continue;
            if (g->steam[ry + j][rx + i] && !hid) steam_over(fb, a, now, cx, cy, h, g->steam[ry + j][rx + i]);
            int const beat = a->calm ? 0 : isin((int)(now * 1024 / 2200 & 1023));
            switch (t) {
            case T_FUSE:                        /* in place it hums with light; pulled, its cabinet smokes */
                if (!(g->flag[ry + j][rx + i] & F_OPEN)) glow(fb, cx, cy + 4, hid ? 16 : 34, RGB(120, 200, 255), 110 + beat * 20 / 256);
                else if (!a->calm) for (int k = 0; k < 2; k++) { int const p = (int)((now + h % 1900 + (uint32_t)k * 950) % 1900); puff(fb, cx + isin(p) * 4 / 256, cy - 4 - p / 50, h + (uint32_t)k, p, 1900, 150, 130, SOOT); }
                break;
            case T_PART:     glow(fb, cx, cy - 4, hid ? 26 : 62, RGB(60, 220, 230), 130 + beat * 40 / 256); break;
            case T_TERMINAL: glow(fb, cx, cy + 4, hid ? 16 : 40, RGB(60, 232, 156), (hid ? 130 : 70) + beat * 14 / 256); break;
            case T_SALVAGE: {                   /* a hoard shines, so that you see it from the far side */
                if (!shines(g, rx + i, ry + j)) break;
                glow(fb, cx, cy + 4, hid ? 12 : 34, RGB(255, 208, 104), 104 + beat * 30 / 256);
                int const p = a->calm ? 999 : (int)((now + h % 1300) % 1300);
                if (p < 420) sparkle(fb, cx - 9 + (int)(h >> 6 & 15), cy - 2 + (int)(h >> 11 & 7), p < 210 ? p * 256 / 210 : (420 - p) * 256 / 210);
                break;
            }
            case T_CARD:     glow(fb, cx, cy - 2, hid ? 14 : 40, AMBER, (hid ? 120 : 80) + beat * 24 / 256); break;
            case T_AIRLOCK:  if (g->part) glow(fb, cx, cy, 56, RGB(90, 255, 140), 120 + beat * 50 / 256); break;
            case T_PLATE:    if (g->live[g->room]) glow(fb, cx, cy, 28, RGB(60, 140, 255), 44); break;
            case T_VENT:
                if (!a->calm) {
                    int const p = (int)((now + h % 4000) % 4000);
                    puff(fb, cx, cy - p / 60, h, p, 1400, 190, 60, SOOT);
                }
                break;
            case T_CABLE:
                if (g->data[ry + j][rx + i] & DEAD) break;
                if (g->data[ry + j][rx + i] & STEADY) {             /* this one never pauses */
                    glow(fb, cx + 2, cy, 40, RGB(150, 130, 255), 130 + (a->calm ? 0 : (int)(hash(now / 60, h) & 31)));
                    arc(fb, cx + 9, cy + 7, cx + 2, cy + 18, hash(h, now / (a->calm ? 400 : 60)));
                    break;
                }
                if (!a->calm) { int const p = (int)((now + h % 1300) % 1300); sparks(fb, cx + 9, cy + 6, h ^ now / 1300, p, 420, 9, 120); }
                glow(fb, cx + 6, cy + 8, 22, RGB(90, 170, 255), a->calm ? 60 : (int)(hash(now / 90, h) & 127));
                break;
            case T_CRACK:
                if (g->data[ry + j][rx + i] && !a->calm) for (int k = 0; k < 2; k++) dust(fb, cx - 10 + k * 20, cy + 4, (int)((now + h + (uint32_t)k * 200) % 420), 420, 220);
                break;
            case T_HOLE:                        /* the draught: what is loose streams in */
                if (!a->calm) for (int k = 0; k < 3; k++) {
                    uint32_t const q = hash(h, (uint32_t)k);
                    int const p = (int)((now + q % 1000) % 1000), left = 26 * (1000 - p) / 1000 + 6, w = (int)(q >> 10 & 1023);
                    streak(fb, cx + icos(w) * left / 256, cy + isin(w) * left / 300, cx + icos(w) * (left + 5) / 256, cy + isin(w) * (left + 5) / 300, RGB(170, 200, 230), p * 14 / 1000, false);
                }
                break;
            case T_DOOR_BROKEN:
                if (!a->calm) { int const p = (int)((now + h % 2600) % 2600); sparks(fb, cx, cy - 4, h ^ now / 2600, p, 380, 7, 110); }
                break;
            default: break;
            }
        }
    if (S.cold || a->calm || S.lamp < 128 || g->hidden) return;
    for (int i = 0; i < 26; i++) {
        uint32_t const h = hash((uint32_t)i, 77), slow_x = 34 + (h & 31), slow_y = 40 + (h >> 5 & 31);
        int const x = (int)((h >> 10 & 255) + now / slow_x) % 240 - 120, y = (int)((h >> 18 & 255) + now / slow_y) % 200 - 100;
        int const d2 = x * x + y * y, k = (S.bright ? 15 : 19) - d2 / 900 + (int)(hash((uint32_t)i, now / 400) & 1);
        int const px = S.ox + S.lx + x, py = S.oy + S.ly + y, ti = (S.lx + x) / ART, tj = (S.ly + y) / ART;
        if (k <= 2 || S.lx + x < 0 || S.ly + y < 0 || ti >= ROOM || tj >= ROOM || light_on(ti, tj) < (S.bright ? 110 : 90) || py >= ROOM_END) continue;
        spot(fb, px, py, RGB(255, 226, 170), k);
        if (i & 1) spot(fb, px + 1, py, RGB(255, 226, 170), k / 2);
    }
}

/* In a doorway the frame stands before whoever goes through: the lintel of the far wall, the near post of a side wall. */
static void frame_over(Pen *fb, const Game *g, int k)
{
    int const x = S.who[k].x - room_x(g->room) * ART, y = S.who[k].y - room_y(g->room) * ART, i = (x + HALF) / ART;
    bool const top = y < ART * 5 / 8, side = x < HALF || x >= (ROOM - 1) * ART - HALF;
    if ((!top && !side) || x < -ART || y < 0 || i < 0 || i >= ROOM) return;
    int const j = top ? 0 : (y + HALF) / ART, from = top ? 0 : ART - 6, to = top ? 17 : ART;
    if (j >= ROOM - 1 || !doorlike(g->tile[room_y(g->room) + j][room_x(g->room) + i])) return;
    int const sx = S.ox + i * ART, sy = S.oy + j * ART;
    for (int v = sy + from < fb->win.y0 ? fb->win.y0 : sy + from; v < sy + to && v < fb->win.y1; v++)
        for (int u = sx < fb->win.x0 ? fb->win.x0 : sx; u < sx + ART && u < fb->win.x1; u++) {
            int const bx = u - S.ox + ROOM_LEFT, by = v - S.oy + ROOM_TOP;
            if (bx >= 0 && bx < SCREEN_W) fb->px[v * SCREEN_W + u] = back[by * SCREEN_W + bx];
        }
}

#include "theme.h"

/* The tab on the panel that tells a tip from news: an i. */
static void tip_tab(Pen *fb, int tx)
{
    int const ty = ROOM_END - 20;
    rect(fb, tx - 14, ty - 2, 28, 22, 0);
    rect(fb, tx - 12, ty, 24, 20, TEAL);
    rect(fb, tx - 2, ty + 3, 4, 3, 0); rect(fb, tx - 2, ty + 8, 4, 9, 0);
}
/* What it is about: a ring that breathes, and a line to it from the tab. */
static void tip(Pen *fb, const App *a, uint32_t now, int x, int y)
{
    int const r = 23 + (a->calm ? 0 : isin((int)(now * 1024 / 1200 & 1023)) * 3 / 256), tx = x < 205 ? 288 : 122, ty = ROOM_END - 20;
    int const dx = tx - x, dy = ty - y, d = root(clampi(dx * dx + dy * dy, 1, 1 << 20)), x0 = x + dx * r / (d + 1), y0 = y + dy * r / (d + 1);
    if (d > r + 8) {
        for (int k = -1; k < 2; k++) { streak(fb, x0 + k, y0, tx + k, ty, 0, 24, false); streak(fb, x0, y0 + k, tx, ty + k, 0, 24, false); }
        streak(fb, x0, y0, tx, ty, TEAL, 30, true);
    }
    for (int k = -1; k < 4; k++) ring(fb, x, y, r + k, k < 0 || k > 2 ? 0 : TEAL, k < 0 || k > 2 ? 24 : 32);
    tip_tab(fb, tx);
}

/* The moving part of the room, over a copy of what is lit already. */
static void draw_room(const App *a, uint32_t now, Pen *whole)
{
    const Game *g = &a->g;
    int const rx = room_x(g->room), ry = room_y(g->room), dx = S.ox - ROOM_LEFT, dy = S.oy - ROOM_TOP;
    int sx, sy;
    Pen pen = { whole->px, meet(whole->win, (Window){ 0, ROOM_TOP, SCREEN_W, ROOM_END }) }, *const fb = &pen;
    if (pen.win.y0 >= pen.win.y1) return;

    for (int y = pen.win.y0; y < pen.win.y1; y++) {
        uint16_t *const p = fb->px + y * SCREEN_W;
        int const from = y - dy;
        if (from < ROOM_TOP || from >= ROOM_END) { memset(p, 0, SCREEN_W * sizeof *p); continue; }
        if (!dx) { memcpy(p, back + from * SCREEN_W, SCREEN_W * sizeof *p); continue; }
        for (int x = 0; x < SCREEN_W; x++) p[x] = x - dx < 0 || x - dx >= SCREEN_W ? 0 : back[from * SCREEN_W + x - dx];
    }
    /* the floor, and what is marked on it */
    draw_floor(fb, a, now);
    door_rims(fb, g);
    theme_below(fb, a, now);
    for (int j = 1; j < ROOM - 1; j++) for (int i = 1; i < ROOM - 1; i++) if (lies_flat(g->tile[ry + j][rx + i])) draw_thing(fb, a, now, i, j);
    draw_preview(fb, g);
    going_mark(fb, a, now);
    for (int k = 0; k < C_KINDS; k++) {
        const Creature *c = &g->c[k];
        if (!c->on || !c->wind || !game_visible(g, c)) continue;
        for (int n = 1; n <= c->wind; n++) {
            int x = c->x + DX[c->dir] * n, y = c->y + DY[c->dir] * n;
            if (!solid(tile_at(g, x, y)) && on_screen(g, x, y, &sx, &sy) && !unlit(x - rx, y - ry)) hatch(fb, sx, sy);
        }
    }

    /* from the far wall to the near one: the things of a row, then whoever has their feet in it */
    int order[1 + C_KINDS], next = 0;
    for (int i = 0; i <= C_KINDS; i++) order[i] = i;
    for (int i = 1; i <= C_KINDS; i++)
        for (int k = i; k > 0 && S.who[order[k]].y < S.who[order[k - 1]].y; k--) { int const o = order[k]; order[k] = order[k - 1]; order[k - 1] = o; }
    for (int j = 0; j < ROOM; j++) {
        for (int i = 0; i < ROOM; i++) if (!lies_flat(g->tile[ry + j][rx + i])) draw_thing(fb, a, now, i, j);
        for (int i = 0; i < ROOM; i++) flames(fb, a, now, i, j);
        for (; next <= C_KINDS; next++) {
            int const k = order[next], y = S.who[k].y - ry * ART;
            if ((y + HALF) / ART > j && j < ROOM - 1) break;
            if (!k) {
                if (on_screen(g, g->px, g->py, &sx, &sy)) draw_player(fb, a, now);
            } else {
                const Creature *c = &g->c[k - 1];
                if (!c->on || !on_screen(g, c->x, c->y, &sx, &sy)) continue;
                if (game_disguised(c)) continue;
                if (S.seen[k - 1] >= 32) draw_creature(fb, a, now, k - 1);
                else if (game_blip(g, c)) {
                    if (a->contrast) rim(fb, SPR_IC_BLIP, sx, sy, WHITE, 0);
                    icon(fb, SPR_IC_BLIP, sx, sy);
                    if (!a->calm) ring(fb, sx + HALF, sy + HALF, 12 + (int)(now / 40 % 12), TEAL, 26 - (int)(now / 40 % 12) * 2);
                }
            }
            frame_over(fb, g, k);
        }
    }
    hazard_marks(fb, a, now);
    ambient(fb, a, now);
    theme_above(fb, a, now);
    for (int i = 0; i < FX_MAX; i++) draw_event(fb, a, now, i);

    int const left = g->breach[g->room];
    if (left && left != AIRLESS)                /* turns left before the room opens: that many lamps burn */
        for (int i = 0; i < 3; i++) {
            int const x = S.ox + 76 + i * 22, y = S.oy + 8;
            for (int m = 0; m < 2; m++) {
                int const px = m ? 2 * S.ox + ROOM_PX - 1 - x : x;
                disc(fb, px, y, 7, 0); disc(fb, px, y, 5, i < left ? DANGER : STEEL);
                if (i < left && !a->calm) glow(fb, px, y, 22, RGB(255, 60, 40), S.alarm);
            }
        }
    if (a->sweep && !g->hidden) {               /* turning on the spot to listen */
        int const cx = S.ox + S.who[0].x - rx * ART + HALF, cy = row_y(S.who[0].y - ry * ART) + HALF, k = a->sweep > 3 ? 3 : a->sweep;
        int const mid = g->dir == DIR_E ? 0 : g->dir == DIR_S ? 256 : g->dir == DIR_W ? 512 : 768;
        for (int q = -150; q <= 150; q += 2)
            for (int r = 0; r < 3 + k; r++) spot(fb, cx + icos(mid + q) * (32 + r) / 256, cy + isin(mid + q) * (30 + r) / 256, TEAL, (150 - abs(q)) * (6 + 8 * k) / 150);
    }
    Act const act = (Act)S.act;                 /* blue corners on what the blue button would act on */
    int const step = act == ACT_SHUT_BEHIND ? -1 : 1;
    if (act != ACT_WAIT && g->outcome == G_PLAY && !g->hidden && on_screen(g, g->px + DX[g->dir & 3] * step, g->py + DY[g->dir & 3] * step, &sx, &sy))
        brackets(fb, sx, sy, BLUE);
    theme_name(fb, a, now);
    goal_arrow(fb, a, now);
    if (g->outcome == G_PLAY) tracker_rings(fb, a, now);
    goal_mark(fb, a, now);
    for (int k = 0; k < C_KINDS; k++) if (g->c[k].on && on_screen(g, g->c[k].x, g->c[k].y, &sx, &sy)) creature_marks(fb, a, now, k);
    int const up = a->calm ? 999 : (int)since(now, S.room_ms);
    if (up < FADE_MS)                           /* a new room comes up out of the dark */
        for (int i = pen.win.y0 * SCREEN_W; i < pen.win.y1 * SCREEN_W; i++) fb->px[i] = mix(0, fb->px[i], 4 + up * 28 / FADE_MS);
    for (int y = pen.win.y0 > ROOM_END - 12 ? pen.win.y0 : ROOM_END - 12; y < pen.win.y1; y++)      /* a soft edge to the bottom band */
        for (int x = 0; x < SCREEN_W; x++) fb->px[y * SCREEN_W + x] = mix(0, fb->px[y * SCREEN_W + x], (ROOM_END - y) * 32 / 13);
    if (a->msg && a->tip) {
        if (a->tip_x && on_screen(g, a->tip_x, a->tip_y, &sx, &sy)) tip(fb, a, now, sx + HALF, sy + HALF);
        else tip_tab(fb, 122);
    }
}
