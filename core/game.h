/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The rules. No screen, clock, files or global state: one input in, new state and events out. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The ship is a 4 x 4 grid of 11 x 11 rooms that share their walls, so a doorway tile is in both. */
#define ROOM    11
#define GRID    4
#define ROOMS   (GRID * GRID)
#define WORLD   (GRID * (ROOM - 1) + 1)     /* 41 */
#define PACK    6                           /* the most; g->slots is what you have */
#define VIEW_R  4                           /* the torch */
#define NO_ROOM 0xFF

typedef enum { DIR_N, DIR_E, DIR_S, DIR_W } Dir;
extern const int8_t DX[4], DY[4];

typedef enum {
    T_VOID,             /* outside the ship */
    T_FLOOR, T_WALL,
    T_DOOR_OPEN, T_DOOR_SHUT, T_DOOR_BROKEN,
    T_DOOR_LOCKED,      /* needs the keycard */
    T_DOOR_JAMMED,      /* can be forced: slow and loud */
    T_DOOR_SEALED,      /* no use until the power cut opens it */
    T_CRATE, T_CRATE_EMPTY,
    T_LOCKER,           /* hide in it */
    T_TERMINAL,         /* marks the keycard and the part on the map */
    T_VENT,             /* the crawler's way through */
    T_MACHINE,          /* blocks steps and sight */
    T_TABLE,            /* blocks steps only */
    T_AIRLOCK,          /* start and exit */
    T_PART,             /* the thing you came for, on its stand */
    T_STAND,            /* the stand once it is taken */
    T_CARD,             /* the keycard, in plain view */
    T_VALVE,            /* steam: data = the Dir it blows, F_OPEN once burst */
    T_SWITCH,           /* turns this room's plates on and off */
    T_PLATE,            /* floor that can be live: walkable */
    T_BARREL, T_BOX,    /* pushed by walking into them */
    T_LEVER,            /* opens this room to space, three turns later */
    T_BREAKER, T_BREAKER_ON,
    T_WEIGHT,           /* the pressure plate for the core door: walkable */
    T_WEIGHT_BOX, T_WEIGHT_BARREL,      /* the same with something on it */
    T_SALVAGE,          /* walk over it: walkable */
    T_MINE,             /* armed: walkable, and you know to step round it */
    T_DOOR_BOLTED,      /* by the console: you can open it, they need twice as long */
    /* what the wreck does by itself: see game_hazard() */
    T_LEAK,             /* a cracked pipe, blowing in a rhythm: data = Dir + 4 * phase */
    T_CABLE,            /* a loose cable, sparking in a rhythm: data = phase; all water it touches is live with it */
    T_WATER, T_OIL,     /* walkable; oil burns */
    T_CRACK,            /* walkable once: data 1 = giving way at the end of the next turn */
    T_HOLE,             /* open to the stars: blocks steps, not sight */
    T_FUSE,             /* pull it and the steady cables go dead */
    T_WEAK_WALL,        /* cracked: a blast or a mine opens it into a broken door */
    T_COUNT
} Tile;

enum { F_LIT = 1, F_SEEN = 2, F_VIS = 4, F_OPEN = 8 };  /* tile flags: emergency light, ever seen, in view now,
                                                           a crate left open with its item (data) still inside */

typedef enum { IT_NONE, IT_AIR, IT_MEDKIT, IT_NOISE, IT_ROUND, IT_KEYCARD, IT_PART, IT_MINE, IT_SALVAGE, IT_COUNT } Item;

typedef enum { C_STALKER, C_CRAWLER, C_SLEEPER, C_SHADE, C_LISTENER, C_MIMIC, C_KINDS } CreatureKind;
typedef enum { S_PATROL, S_INVESTIGATE, S_HUNT, S_ASLEEP } CreatureState;

typedef struct {
    uint8_t on, kind, state, hp;
    uint8_t x, y, dir;
    uint8_t wind;               /* winding up: strikes this many tiles ahead (dir) next action: 1, 2, or 3 for a lunge */
    uint8_t stun;               /* turns left */
    uint8_t moved;              /* moved this turn: the tracker sees it */
    uint8_t know;               /* turns it still knows where you are */
    uint8_t tx, ty;             /* where it is going */
    uint8_t search;             /* turns of searching left */
    uint8_t level;              /* of the noise it follows */
    uint8_t beat;               /* counts to the hunter's extra action */
    uint8_t checked;            /* has opened a locker this search */
    uint8_t vent;               /* turns left inside the vents: out of sight, still heading for x,y */
    uint8_t loop[12], loop_n, loop_i;    /* the patrol, as rooms */
} Creature;

typedef enum { G_PLAY, G_WON, G_DEAD_HIT, G_DEAD_AIR } Outcome;

typedef struct {
    uint32_t rng, seed;
    uint8_t  danger;                    /* 1..3 creatures */
    uint8_t  outcome;
    uint8_t  killer;                    /* CreatureKind, when G_DEAD_HIT */
    uint16_t turn;
    int16_t  air;                       /* below zero: the last ten turns */
    uint8_t  px, py, dir, room;         /* the player; room = the one on screen */
    uint8_t  hidden;                    /* in the locker at px,py */
    uint8_t  hp, hp_max, rounds, keycard, part, power_cut;
    uint8_t  slots, power;              /* pack slots; console power left */
    uint8_t  ship_kind, lock;           /* ShipKind, Lock */
    uint8_t  breakers;                  /* still to throw */
    uint8_t  baton;                     /* turns until it is charged */
    uint16_t gear;                      /* 1 << Gear */
    uint16_t salvage;                   /* found on this ship */
    uint8_t  breach[ROOMS];             /* 0 fine, 1..3 turns to go, AIRLESS afterwards */
    uint8_t  live[ROOMS];               /* plates on */
    uint8_t  lean;                      /* 1 + the Dir you lean your torch, 0 for none */
    uint16_t burnt;                     /* a bit for each galley whose gas has gone up */
    uint8_t  wreck;                     /* which of the voyage this is: 0 the first */
    uint16_t built;                     /* ST_*: what the ship was built with */
    uint8_t  lamp_off;                  /* the suit is dark: they only notice you from two tiles off, but you see no further,
                                         * have no tracker and no arrow, and the shade comes */
    uint8_t  pack[PACK];                /* Item, IT_NONE when free */
    uint8_t  key_room, part_room, lock_room_known;
    int16_t  tension;
    Creature c[C_KINDS];
    uint8_t  jam_x, jam_y;              /* the door the power cut jams; 0 when none */
    uint8_t  vent_x[ROOMS], vent_y[ROOMS];  /* 0: no vent */
    uint8_t  room_kind[ROOMS];          /* 0: no room here; else RoomKind */
    uint8_t  tile[WORLD][WORLD];
    uint8_t  flag[WORLD][WORLD];
    uint8_t  data[WORLD][WORLD];        /* crate: the Item in it; door: damage 0..2 */
    uint8_t  blood[WORLD][WORLD];       /* turns left */
    uint8_t  steam[WORLD][WORLD];       /* turns left */
    uint8_t  fire[WORLD][WORLD];        /* turns left */
} Game;

#define AIRLESS 0xFF
typedef enum { K_FREIGHTER, K_TANKER, K_LINER, K_WARSHIP, K_HULK, K_COUNT } ShipKind;
typedef enum { L_CARD, L_BREAKERS, L_WEIGHT, L_COUNT } Lock;
typedef enum { U_REMOTE, U_GLOVES, U_TORCH, U_AIR, U_BATON, U_HEART, U_CROWBAR, U_CELL, U_PACK, U_BLAST, U_SUIT, U_PLATING,
               U_COUNT } Gear;
static inline bool has_gear(const Game *g, int u) { return g->gear >> u & 1; }

typedef enum { R_NONE, R_AIRLOCK, R_CORRIDOR, R_MEDBAY, R_QUARTERS, R_CARGO, R_ENGINE, R_LAB, R_BRIDGE,
               R_GALLEY, R_CRYO, R_CORE, R_KINDS } RoomKind;

/* Things the platform may play. a: see each. */
typedef enum {
    EV_NONE,
    EV_STEP, EV_BUMP, EV_WAIT, EV_DOOR, EV_SEARCH, EV_PICKUP, EV_EMPTY, EV_HIDE, EV_USE, EV_TERMINAL,
    EV_PING,            /* a: tracker bars 1..3, 3 is closest */
    EV_FORCE, EV_BREAK, /* you force, it breaks: a door */
    EV_NOTICE,          /* something hunts you */
    EV_WINDUP, EV_MISS, EV_HIT, EV_SHOT, EV_STUN, EV_NOISEMAKER,
    EV_STEAM, EV_SWITCH, EV_SHOCK, EV_PUSH, EV_BLAST, EV_LEVER, EV_BREACH, EV_CRUSH, EV_KILL, EV_HURT, EV_MINE,
    EV_FIRE, EV_CRACK, EV_FALL, EV_LAMP,
    EV_LURE, EV_BOLT, EV_BREAKER, EV_WEIGHT, EV_SALVAGE, EV_BATON,
    EV_VENT, EV_WAKE, EV_POWER_CUT, EV_AIR_LOW, EV_DEATH, EV_WIN, EV_MENU,
    EV_STILT, EV_CLICK, /* only heard, so without a place. The listener walks, a: rooms away; a mimic near you shifts */
    EV_COUNT
} EventType;
typedef struct { uint8_t type, a, x, y, dir; } Event;                  /* x, y: the tile it happens on, 0 for none */
#define EVENTS_MAX 24
typedef struct { Event e[EVENTS_MAX]; uint8_t n; const char *msg; } Events;   /* msg: static text or NULL */

typedef enum {
    A_NONE,
    A_MOVE,             /* dir */
    A_ACT,              /* the blue button */
    A_USE,              /* slot; dir for a thrown noisemaker */
    A_SHOOT,            /* dir */
    A_DROP,             /* slot */
    A_LURE, A_BOLT, A_BREACH,       /* the console: slot = the room */
    A_WAIT              /* stay put, also inside a locker */
} ActionType;
typedef struct { uint8_t type, dir, slot; } Action;

/* What the blue button would do now. */
typedef enum { ACT_WAIT, ACT_SEARCH, ACT_TAKE, ACT_OPEN, ACT_SHUT, ACT_SHUT_BEHIND, ACT_UNLOCK, ACT_LOCKED, ACT_FORCE,
               ACT_SEALED, ACT_HIDE, ACT_HOLD, ACT_TERMINAL, ACT_TAKE_CARD, ACT_TAKE_PART, ACT_VALVE, ACT_SWITCH_ON, ACT_SWITCH_OFF,
               ACT_LEVER, ACT_BREAKER, ACT_BATON, ACT_REMOTE, ACT_PULL, ACT_EXIT, ACT_NO_EXIT, ACT_FUSE, ACT_COUNT } Act;

typedef struct { uint32_t seed; uint8_t kind, danger, lock, hp, hp_max; uint16_t gear; uint8_t wreck, no_guide; } ShipPlan;
void  game_new(Game *g, const ShipPlan *p);             /* always gives a winnable ship */
void  game_guided(Game *g);                             /* the arrows are switched on: the extra air for playing without goes */
/* The tiles blue would hit now, for the picture. Returns how many. */
#define PREVIEW_MAX 121
int   game_preview(const Game *g, uint8_t x[PREVIEW_MAX], uint8_t y[PREVIEW_MAX]);
/* What the ship itself will do to whoever ends a turn on this tile: 0 nothing, 1 within two turns, 2 now. */
int   game_hazard(const Game *g, int x, int y);
bool  game_can_breach(const Game *g, int room);         /* on the hull, and not done yet */
bool  game_in_beam(const Game *g, int x, int y);         /* your lamp shines on this tile: a shade there can't move */
bool  game_dark(const Game *g);                         /* no light from your lamp: off, or too near the core */
const char *game_room_rule(int kind);                   /* what is special in such a room, or NULL */
void  game_lamp(Game *g);                               /* switch it; takes no time */
void  game_lean(Game *g, int lean);                     /* see two tiles further that way; takes no time */
void  game_knock(Game *g, Events *ev);                  /* you moved while hiding: whatever is near hears it */
bool  game_do(Game *g, Action a, Events *ev);           /* true when a turn passed */
Act   game_act(const Game *g);

/* What to do next, and the side of this room to leave by; -1 when it is in this room. */
typedef enum { GOAL_CARD, GOAL_BREAKER, GOAL_WEIGHT, GOAL_PART, GOAL_EXIT, GOAL_FUSE } Goal;
Goal  game_goal(const Game *g, int *x, int *y, int *side);
bool  game_hunted(const Game *g);

/* Tracker: bars[d] is 0..3 for the doorway side d of the room on screen; returns the nearest contact's bars. */
int   game_tracker(const Game *g, uint8_t bars[4]);
/* A moving creature in this room outside your light: shown as a blip. */
bool  game_blip(const Game *g, const Creature *c);
bool  game_visible(const Game *g, const Creature *c);
/* A mimic that still passes for a crate. Nothing on screen may treat it as a creature. */
bool game_disguised(const Creature *c);
const Creature *game_mimic_at(const Game *g, int x, int y);     /* the disguised one there, or NULL */

static inline int  room_x(int r) { return (r % GRID) * (ROOM - 1); }    /* its top left tile */
static inline int  room_y(int r) { return (r / GRID) * (ROOM - 1); }
const char *room_name(int kind);
const char *item_name(int item);
const char *tile_name(int tile);
const char *gear_name(int u);
const char *gear_text(int u);           /* one short line: what it does */
const char *ship_name(int kind);

/* Saves: explicit bytes, a version and a checksum. */
#define SAVE_MAX 12288
size_t game_save(const Game *g, uint8_t *buf);
bool   game_load(Game *g, const uint8_t *buf, size_t n);    /* false, and g untouched, when damaged */
