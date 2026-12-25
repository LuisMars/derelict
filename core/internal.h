/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "game.h"

/* ---- Every number worth tuning ---- */
enum {
    AIR_LAST = 10,          /* turns you live at zero */
    AIR_CAN = 40,
    AIR_MIN = 190, AIR_MAX = 400,
    ROUTE_PCT = 60,         /* shortest full route as a share of the starting air */
    ROUTE_PCT_MIN = 46, ROUTE_PCT_MAX = 88,
    ROUTE_PCT_FREE = 35,    /* the same for those who play without the arrows: they have to look for the way */
    SEE_DARK2 = 26,         /* creatures see this far squared in the dark: about five tiles */
    HEAR2 = 25,             /* a step carries this far to the listener, squared */
    WAKE2 = 13,             /* searching wakes a sleeper only this near, squared */
    KNOW = 4,               /* turns a hunter knows where you are after losing sight */
    SEARCH = 6,
    RHYTHM = 8,             /* turns from one burst of a leak or cable to the next */
    BURST = 2, SPARK = 1,   /* of them a leak and a cable last */
    WARN = 2,               /* turns of warning before */
    FIRE_OIL = 7, FIRE_FLOOR = 3,
    LUNGE_FROM = 2,         /* danger level from which hunters leap from two tiles away */
    REST = 4,               /* a hunter loses every so many turns: you are a little faster; one more from the third wreck */
    DOOR_HITS = 3,
    LISTEN = 2,             /* turns it stops for after breaking through */
    STUN = 5,
    VENT_TURNS = 4,
    BLOOD = 60,
    THROW = 5,
    ROUNDS_MAX = 3,
    CORE_HITS = 6,          /* turns to force the core door without solving its lock */
    STEAM = 3,              /* turns a burst pipe blows */
    LIVE = 2,               /* turns the plates stay on */
    SWITCH_REST = 8,        /* then the switch recharges */
    BREACH_IN = 3,
    BATON = 15,
    MERCY = 3,              /* turns a creature stops for after it has hurt you */
    POWER = 3,
    REACH = 5,              /* of the remote key */
    TRACK_ROOMS = 3
};

uint32_t rnd(Game *g, uint32_t n);      /* 0..n-1 */

/* ship.c. While a ship is built, tile flags also say where nothing may be put (F_KEEP), where a band lies
 * and which floor is behind it; generate() clears them. */
enum { F_KEEP = 16, F_BAND = 32, F_FAR = 64 };
enum { B_GAP, B_BRIDGE, B_WATER, B_STEAM, B_DEAD };
enum { CABLE_STEADY = 0x80, CABLE_DEAD = 0x40 };      /* cable data: else the phase */
/* A line across room r with the doors on the sides in a_doors before it and those in b_doors behind. */
bool lay_band(Game *g, int r, unsigned a_doors, unsigned b_doors, int kind);

/* cycle.c: a ship as a graph of nested cycles, before any tile exists. */
enum { CY_NODES = 16, CY_EDGES = 24 };
enum { CY_CARD = 1, CY_BREAKERS = 2, CY_WEIGHT = 4, CY_FUSED = 8, CY_ONEWAY = 16 /* a to b */, CY_DANGER = 32 /* a timed band */,
       CY_ONCE = 64, CY_SEEN = 128 /* a view, no way through */, CY_HIDDEN = 256, CY_POWER = 512 /* sealed until the core is out */,
       CY_LONG = 1024 /* on the long arc */, CY_SLOT = 2048 /* an insertion point */ };
enum { CH_START = 1, CH_CORE = 2, CH_CARD = 4, CH_BREAKER0 = 8, CH_BREAKER1 = 16, CH_FUSE = 32, CH_BOX = 64, CH_VAULT = 128 };
enum { CM_LOCK_KEY, CM_TWO_KEYS, CM_DANGER, CM_FORESHADOW, CM_FUSE, CM_KINDS };     /* the main cycle */
enum { CN_GUARD, CN_BRIDGE, CN_HIDDEN, CN_SHORTCUT, CN_DANGER, CN_KINDS };          /* nested ones */
typedef struct { uint8_t a, b; uint16_t flags; } CyEdge;
typedef struct {
    uint8_t n, e, nests;
    uint16_t patterns;                  /* bit CM_*, and bit CM_KINDS + CN_* */
    uint8_t has[CY_NODES];
    CyEdge edge[CY_EDGES];
} Graph;
void cycle_build(Game *g, Graph *s, int wreck, int lock);      /* draws from g->rng; ask cycle_check too */
bool cycle_check(const Graph *s);       /* never stranded, and the short arc alone does not finish */
bool cycle_fit(Game *g, const Graph *s, uint8_t cell[CY_NODES]);   /* a grid room for each node, neighbours beside */

/* What a ship was built with: bits of g->built. */
enum { ST_TIMED = 1, ST_BRIDGE = 2, ST_FUSE = 4, ST_SEEN = 8, ST_VAULT = 16, ST_HIDDEN = 32, ST_SHORTCUT = 64, ST_NESTED = 128, ST_AWAKE = 256, ST_FREE = 512 /* with the air for no arrows */ };
enum { PAT_TIMED, PAT_BRIDGE, PAT_FUSE, PAT_SEEN, PAT_HIDDEN, PAT_SHORTCUT, PAT_WEIGHT, PAT_N };
void gen_counts(int wanted[PAT_N], int built[PAT_N]);   /* of the ship last built: asked for by its graph, and on its tiles */
const Graph *gen_graph(uint8_t cell[CY_NODES]);     /* the graph of the ship last built, and the room of each node */


/* From every state you can get into, can the core still be brought home without forcing a door? */
bool ship_proof(const Game *g);

/* path.c: cost to walk from every tile to a target. One shared table: valid until the next call.
 * ponytail: static scratch, so one game at a time per thread; pass a buffer in if that ever changes. */
enum { P_SHUT = 1, P_JAM = 2, P_LOCK = 4, P_BREAK = 8, P_VENTS = 16, P_KNOWN = 32, P_SEAL = 64, P_CAREFUL = 128, P_WARY = 384 };      /* careful: keeps off hazards */
#define FAR 0xFFFF
#define AT(d, x, y) ((d)[(y) * WORLD + (x)])
const uint16_t *path_to(const Game *g, int x, int y, int how);
int  step_cost(const Game *g, int x, int y, int how);   /* 0: cannot enter */

bool walkable(int tile);
bool opaque(int tile);
bool push_end(const Game *g, int x, int y, int d, int *ex, int *ey);    /* where a push of the thing at x,y ends; false: it can't move */
bool dark(const Game *g, int x, int y);                 /* blocks sight: the tile, or steam in it */
bool is_door(int tile);
bool line_clear(const Game *g, int x0, int y0, int x1, int y1);
bool in_room(int r, int x, int y);                      /* walls and doorways included */
int  room_of(int x, int y);                             /* for a doorway: the room to its north or west */
int  neighbour(int r, int dir);                         /* -1 off the grid */
bool door_of(const Game *g, int r, int dir, int *x, int *y);
/* Rooms away by doors, shut ones counting one more when `shut` is set. first[r]: side to leave by. */
void room_dist(const Game *g, int from, int shut, uint8_t dist[ROOMS], uint8_t first[ROOMS]);
void look(Game *g);                                     /* refresh F_VIS and F_SEEN */
bool generate(Game *g);                                 /* one try, from g->rng */
int creatures_of(uint32_t seed, int danger);
int  route_cost(const Game *g);                         /* the shortest full run in turns; -1 if impossible */
