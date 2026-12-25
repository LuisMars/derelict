/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Screens and menus on top of the rules, the same on every platform. */
#pragma once
#include "game.h"

typedef enum { B_UP, B_RIGHT, B_DOWN, B_LEFT, B_BLUE, B_RED } Button;   /* the first four match Dir */

typedef enum { SCR_TITLE, SCR_DANGER, SCR_HELP, SCR_PLAY, SCR_PACK, SCR_AIM, SCR_MAP, SCR_CONFIRM, SCR_END,
               SCR_SETTINGS, SCR_CONSOLE, SCR_TARGET, SCR_SHOP, SCR_ROUTE } Screen;

#define FX_MAX 12
/* Tips: 32 things you meet, then the rule of each RoomKind, then the two that came later. */
enum { TIP_ROOM_RULE = 32, TIP_SHADE = 48, TIP_FUSE, TIP_LISTENER, TIP_MIMIC, TIPS, TIP_ROOMS = 3 };
#define END_SCENE_MS 1100       /* the death or escape is shown before its screen; presses wait */

/* The run of wrecks. */
#define SHIPS 5
typedef struct {
    uint32_t rng;
    uint8_t  ship;              /* 0..SHIPS-1, the one you are on or about to choose */
    uint8_t  hp, hp_max;
    uint16_t gear, salvage;
    uint8_t  offer[3];          /* Gear, or NO_GEAR once bought */
    struct { uint8_t kind, danger, lock, loot; } route[2];
} Voyage;
#define NO_GEAR 0xFF

typedef struct {
    Game     g;
    Voyage   v;
    uint8_t  target, order;     /* SCR_TARGET: the room picked, and A_LURE, A_BOLT or A_BREACH */
    uint8_t  screen, cursor;
    uint8_t  has_game;          /* 1: a run can go on in g; 2: it is between ships, at the shop */
    uint8_t  sound, vibrate, contrast;  /* settings; contrast: flat light, brighter interface */
    uint8_t  warned;            /* the last press was refused: the same one again goes through */
    uint8_t  told[TIPS];        /* for each tip, in how many rooms it was shown: after TIP_ROOMS you know it */
    uint64_t told_here[ROOMS];  /* on this ship: a bit for each tip shown in that room; not saved */
    uint64_t first_here[ROOMS]; /* and for each tip shown there for the first time ever: there it is up whenever it applies */
    uint8_t  tip;               /* msg is a tip, not news */
    uint8_t  tip_x, tip_y;      /* what it is about, to point at; 0: nothing in particular */
    uint8_t  no_guide;          /* setting: no arrows to the goal */
    uint8_t  asked, asking;     /* whether to keep the arrows: answered; 1 + the ship chosen, while SCR_CONFIRM asks it */
    uint8_t  aim_slot;          /* pack slot being thrown, or PACK for the gun */
    uint8_t  dirty;             /* the platform should save now: app_save(), then clear it */
    uint16_t wins, runs;
    const char *msg;            /* for the bottom band, or NULL; stays until the next press */
    uint32_t msg_ms, press_ms, ping_ms, danger_ms;
    uint8_t  flash;             /* EventType of the latest thing worth a screen effect */
    uint32_t flash_ms;

    /* For the picture only, never saved: what just happened and where everyone stood before it. */
    uint8_t  calm;              /* setting: less motion, no shake, no lunges */
    uint8_t  sense_off;         /* setting: leave the motion sensor alone */
    uint8_t  has_sense;         /* this device has one: app_sense() has been called */
    uint8_t  sweep;             /* 0 not turning; 1..3 how squarely you face the nearest moving creature */
    int32_t  tilt_x, tilt_y;    /* how you usually hold it, times 256 */
    int16_t  lean_x, lean_y;    /* how far it is from that now, 1/1000 g; 0 without a sensor or with it off */
    int32_t  yaw, yaw0;         /* now and when last still, tenths of a degree */
    uint32_t sweep_ms, knock_ms, sense_ms;
    uint8_t  fx_next;
    struct { Event e; uint8_t fromx, fromy; uint32_t ms; } fx[FX_MAX];
    struct { uint8_t px, py, room, cx[C_KINDS], cy[C_KINDS]; } was;
    uint8_t  go_out;            /* a door was tapped: go on through it, not only into it */
    uint8_t  going, go_x, go_y; /* walking to a tapped tile; go_use: it is a thing to face, not to stand on */
    uint8_t  go_use;
    uint32_t go_ms;
    uint32_t move_ms;           /* when the last turn was taken; 0: nothing to animate */
    uint32_t end_ms;            /* when the run ended: the last scene plays out first */
} App;

typedef struct { const char *text; uint8_t on; uint8_t icon; uint16_t price; } MenuLine;    /* on: can be chosen; icon: Item or 0 */
#define MENU_MAX 10

void app_init(App *a);
void app_press(App *a, Button b, uint32_t now_ms, uint32_t entropy, Events *ev);
/* A tap. line: what the renderer drew there (draw_hit): a menu line, a map room or a card, -1 for none, or one of these. */
enum { HIT_NONE = -1, HIT_ACTION = 100, HIT_STATUS, HIT_BACK };
void app_touch(App *a, int x, int y, int line, uint32_t now_ms, uint32_t entropy, Events *ev);
void app_hold(App *a, int x, int y, uint32_t now_ms);       /* a finger resting: names what is on that tile */
void app_tick(App *a, uint32_t now_ms, Events *ev);         /* tracker pings between turns; call every 20-50 ms */

/* Held direction keys may repeat only while this is true, so nobody runs into something new. */
bool app_repeat_ok(const App *a);

/* Devices with a motion sensor, about 20 times a second. Everything it does can be done without it. */
typedef struct {
    int16_t  tilt_x, tilt_y;    /* gravity along the screen's right and down, 1/1000 g */
    uint16_t shake;             /* the strongest jolt since the last call, 1/1000 g; 0 while the motor runs */
    int32_t  yaw;               /* turned to the right since the start, tenths of a degree */
} Sense;
void app_sense(App *a, const Sense *s, uint32_t now_ms, Events *ev);

/* For the renderer: SCR_TITLE, SCR_SETTINGS, SCR_DANGER, SCR_PACK, SCR_CONFIRM and SCR_END are lists. */
int  app_menu(const App *a, MenuLine out[MENU_MAX]);
const char *app_heading(const App *a);
const char *app_note(const App *a);                         /* what the highlighted line does, or NULL; for every list */
const char *app_act_text(const App *a);                     /* "SEARCH", "SHUT DOOR"... for SCR_PLAY */
const char *app_goal_text(const App *a);                    /* "Get the keycard"... */
int  app_price(int gear);
const char *app_end_text(const App *a);                     /* SCR_END: what happened and what would have helped */

/* The save file: settings, plus the run if there is one. */
#define APP_SAVE_MAX (SAVE_MAX + 64)
size_t app_save(const App *a, uint8_t *buf);
bool   app_load(App *a, const uint8_t *buf, size_t n);

/* Layout shared by the renderer and touch. */
#define SCREEN_W 410
#define SCREEN_H 502
#define TILE_PX  38
#define ROOM_PX  (ROOM * TILE_PX)       /* 418 */
#define ROOM_LEFT (-4)                  /* the outer walls run to the edge of the glass */
#define ROOM_TOP  34
