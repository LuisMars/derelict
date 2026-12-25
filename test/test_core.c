/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "internal.h"

#undef NDEBUG
static Events ev;
static Action mv(int d) { return (Action){ A_MOVE, (uint8_t)d, 0 }; }
static const Action ACT = { A_ACT, 0, 0 };

/* An empty lit room to stage things in. */
static void stage(Game *g)
{
    memset(g, 0, sizeof *g);
    g->rng = 7; g->danger = 1; g->air = 200; g->rounds = 1; g->hp = g->hp_max = 3; g->slots = 4;
    g->part_room = 5;
    for (int r = 0; r < 2; r++) {
        g->room_kind[r] = R_LAB;
        for (int y = 0; y < ROOM; y++)
            for (int x = 0; x < ROOM; x++)
                g->tile[y][room_x(r) + x] = x == 0 || y == 0 || x == ROOM - 1 || y == ROOM - 1 ? T_WALL : T_FLOOR;
    }
    g->tile[5][10] = T_DOOR_OPEN;
    g->px = 5; g->py = 5; g->dir = DIR_E;
    look(g);
}
static Creature *put(Game *g, int k, int x, int y, int state)
{
    Creature *c = &g->c[k];
    c->on = 1; c->kind = (uint8_t)k; c->x = c->tx = (uint8_t)x; c->y = c->ty = (uint8_t)y; c->state = (uint8_t)state;
    c->loop[0] = 0; c->loop[1] = 1; c->loop_n = 2;
    c->hp = k == C_STALKER ? 3 : k == C_CRAWLER ? 2 : 4;
    return c;
}
static void doit(Game *g, Action a) { memset(&ev, 0, sizeof ev); game_do(g, a, &ev); }
static bool had(int type) { for (int i = 0; i < ev.n; i++) if (ev.e[i].type == type) return true; return false; }

static void at_end(const char *what) { printf("  %s\n", what); }

static void rules(void)
{
    static Game g;
    /* Turning against something solid is free. */
    stage(&g); g.px = 1; g.py = 1;
    doit(&g, mv(DIR_N)); assert(g.turn == 0 && g.dir == DIR_N && g.air == 200);

    /* A wind-up, then both marked tiles: straight back is hit, sideways is not. */
    for (int side = 0; side < 2; side++) {
        stage(&g); put(&g, C_STALKER, 4, 5, S_HUNT);
        doit(&g, ACT); assert(had(EV_WINDUP) && !had(EV_HIT) && g.c[0].wind == 2 && g.c[0].dir == DIR_E);
        doit(&g, mv(side ? DIR_S : DIR_E));
        assert(had(side ? EV_MISS : EV_HIT) && g.hp == (side ? 3 : 2));
        if (!side) assert(g.c[0].stun);                 /* it stops: you can get away */
    }
    /* In a dead end it can only be taken once: then you slip past and out. */
    stage(&g); g.px = 1; g.py = 1; g.tile[1][2] = T_WALL; put(&g, C_STALKER, 1, 2, S_HUNT);
    while (g.hp == 3) doit(&g, (Action){ A_WAIT, 0, 0 });
    doit(&g, mv(DIR_S)); assert(g.py == 2 && g.c[0].y == 1);
    for (int i = 0; i < 6; i++) doit(&g, mv(DIR_S));
    assert(g.hp == 2 && g.py == 8 && abs(g.c[0].y - g.py) + abs(g.c[0].x - g.px) >= 3);
    at_end("strikes");

    /* Escape: a hunter behind you, any door ahead. Walking through shuts it, and the hunter loses you. */
    for (int start = 0; start < 2; start++) {
        stage(&g); g.tile[5][10] = start ? T_DOOR_SHUT : T_DOOR_OPEN; g.px = 7; put(&g, C_STALKER, 4, 5, S_HUNT);
        for (int i = 0; i < 4; i++) doit(&g, mv(DIR_E));
        assert(g.px == 11 && g.room == 1 && g.tile[5][10] == T_DOOR_SHUT && g.hp == 3);
        int hits = had(EV_BREAK), turns = 0;
        while (g.tile[5][10] == T_DOOR_SHUT && turns < 12) { doit(&g, mv(DIR_E)); hits += had(EV_BREAK); turns++; }
        assert(hits == 3 && g.tile[5][10] == T_DOOR_BROKEN && g.c[0].state == S_INVESTIGATE && g.c[0].stun);
    }
    /* In the open you pull away. */
    stage(&g); g.px = 3; g.py = 1; put(&g, C_STALKER, 1, 1, S_HUNT);
    for (int i = 0; i < 6; i++) doit(&g, mv(DIR_E));
    for (int i = 0; i < 7; i++) doit(&g, mv(DIR_S));
    assert(g.hp == 3 && abs(g.c[0].x - g.px) + abs(g.c[0].y - g.py) >= 3);
    at_end("escape");

    /* Patrols do not open doors, a shot reaches through them, and stuns. */
    stage(&g); g.tile[5][10] = T_DOOR_SHUT; g.px = 15; g.py = 5; g.room = 1; put(&g, C_STALKER, 5, 5, S_PATROL); look(&g);
    for (int i = 0; i < 40; i++) doit(&g, ACT);
    assert(g.tile[5][10] == T_DOOR_SHUT && !g.data[5][10] && g.c[0].state == S_PATROL);
    doit(&g, (Action){ A_SHOOT, DIR_S, 0 }); assert(g.c[0].state == S_INVESTIGATE);
    stage(&g); put(&g, C_STALKER, 7, 5, S_HUNT);
    doit(&g, (Action){ A_SHOOT, DIR_E, 0 }); assert(had(EV_STUN) && g.c[0].on && g.c[0].hp == 3 && g.c[0].stun && !g.rounds);

    /* A sleeper sleeps until noise or a neighbour. */
    stage(&g); put(&g, C_SLEEPER, 8, 5, S_ASLEEP);
    for (int i = 0; i < 5; i++) doit(&g, ACT);
    assert(g.c[2].state == S_ASLEEP);
    g.tile[5][4] = T_CRATE; g.data[5][4] = IT_AIR; g.dir = DIR_W; doit(&g, ACT);
    assert(g.c[2].state != S_ASLEEP && g.pack[0] == IT_AIR);
    at_end("noise");

    /* Hidden and unseen: safe. Seen going in: dragged out, after a warning. */
    for (int seen = 0; seen < 2; seen++) {
        stage(&g); g.tile[2][5] = T_LOCKER; g.px = 5; g.py = 3; g.dir = DIR_N;
        put(&g, C_STALKER, 5, seen ? 6 : 9, seen ? S_HUNT : S_PATROL);
        if (!seen) { g.c[0].x = 15; g.tile[5][10] = T_DOOR_SHUT; }
        look(&g);
        doit(&g, ACT); assert(g.hidden);
        if (!seen) g.tile[5][10] = T_DOOR_OPEN;
        int warned = 0;
        for (int i = 0; i < 12 && g.hidden; i++) { doit(&g, (Action){ A_WAIT, 0, 0 }); warned |= had(EV_WINDUP); }
        assert(g.hp == (seen ? 2 : 3) && (!seen || warned));
    }
    at_end("lockers");

    /* Steam: along its line, one a turn, and it loses sight of you. */
    stage(&g); g.tile[1][8] = T_VALVE; g.data[1][8] = DIR_S; g.px = 7; g.py = 1; g.dir = DIR_E; put(&g, C_STALKER, 8, 4, S_PATROL);
    g.c[0].stun = 9;
    uint8_t vx[PREVIEW_MAX], vy[PREVIEW_MAX];
    assert(game_act(&g) == ACT_VALVE && game_preview(&g, vx, vy) == 4 && vx[3] == 8 && vy[3] == 5);
    doit(&g, ACT); assert(had(EV_STEAM) && had(EV_HURT) && g.c[0].hp == 2 && g.hp == 3);
    doit(&g, (Action){ A_WAIT, 0, 0 }); doit(&g, (Action){ A_WAIT, 0, 0 });
    assert(had(EV_KILL) && !g.c[0].on && g.tile[4][8] == T_SALVAGE);
    for (int i = 0; i < 4; i++) doit(&g, (Action){ A_WAIT, 0, 0 });
    assert(!g.steam[4][8] && game_act(&g) == ACT_WAIT);                     /* once only */
    g.px = 8; g.py = 3; g.room = 0; doit(&g, mv(DIR_S)); assert(g.salvage == 8 && g.tile[4][8] == T_FLOOR);

    /* Plates: everything on them, you too. */
    for (int me = 0; me < 2; me++) {
        stage(&g); g.tile[1][5] = T_SWITCH; g.tile[7][7] = g.tile[2][5] = T_PLATE; g.px = 5; g.py = 2; g.dir = DIR_N;
        if (!me) { g.tile[2][5] = T_FLOOR; put(&g, C_STALKER, 7, 7, S_PATROL)->stun = 9; }
        doit(&g, ACT); assert(me ? g.hp == 2 : (had(EV_SHOCK) && g.c[0].hp == 2 && g.hp == 3));
        assert(game_act(&g) == ACT_SWITCH_OFF);
    }
    /* A barrel: pushed, then shot. It sets off its neighbour and hurts what is near, not you. */
    stage(&g); g.tile[5][6] = T_BARREL; g.data[5][6] = T_FLOOR; g.tile[4][9] = T_BARREL; put(&g, C_CRAWLER, 9, 6, S_PATROL)->stun = 9;
    g.c[1].loop_n = 0; g.tile[5][10] = T_WALL;
    doit(&g, mv(DIR_E)); assert(g.px == 6 && g.tile[5][7] == T_BARREL && g.tile[5][6] == T_FLOOR && had(EV_PUSH));
    doit(&g, mv(DIR_E)); doit(&g, mv(DIR_W)); doit(&g, mv(DIR_W));
    doit(&g, (Action){ A_SHOOT, DIR_E, 0 });
    assert(had(EV_BLAST) && had(EV_KILL) && !g.c[1].on && g.hp == 3 && g.tile[4][9] == T_FLOOR);
    /* A box on the plate opens the core door; off it, it shuts. */
    stage(&g); g.lock = L_WEIGHT; g.part_room = 1; g.tile[5][10] = T_DOOR_LOCKED; g.tile[5][7] = T_WEIGHT; g.tile[5][6] = T_BOX; g.data[5][6] = T_FLOOR;
    g.tile[3][14] = T_PART;
    int gx, gy, side; assert(game_goal(&g, &gx, &gy, &side) == GOAL_WEIGHT && gx == 7 && side == -1);
    doit(&g, mv(DIR_E)); assert(g.tile[5][7] == T_WEIGHT_BOX && g.tile[5][10] == T_DOOR_OPEN && had(EV_WEIGHT));
    assert(game_goal(&g, &gx, &gy, &side) == GOAL_PART && side == DIR_E);
    doit(&g, mv(DIR_E)); assert(g.tile[5][7] == T_WEIGHT && g.tile[5][8] == T_BOX && g.tile[5][10] == T_DOOR_OPEN);    /* you stand on it */
    doit(&g, mv(DIR_S)); assert(g.tile[5][10] == T_DOOR_LOCKED);
    /* Any core door can be forced: slow and loud. */
    g.px = 9; g.py = 5; g.dir = DIR_E; assert(game_act(&g) == ACT_FORCE);
    for (int i = 0; i < 6; i++) doit(&g, ACT);
    assert(g.tile[5][10] == T_DOOR_BROKEN);
    /* A mine, and a door shut on something. */
    stage(&g); g.pack[0] = IT_MINE; g.slots = 4; put(&g, C_STALKER, 9, 5, S_HUNT);
    doit(&g, (Action){ A_USE, DIR_E, 0 }); assert(g.tile[5][6] == T_MINE);
    for (int i = 0; i < 5 && !had(EV_MINE); i++) doit(&g, mv(DIR_W));
    assert(had(EV_MINE) && g.c[0].hp == 1);
    stage(&g); g.px = 9; put(&g, C_STALKER, 10, 5, S_PATROL)->stun = 5;
    assert(game_act(&g) == ACT_SHUT); doit(&g, ACT); assert(had(EV_CRUSH) && g.c[0].hp == 1 && g.tile[5][10] == T_DOOR_BROKEN);
    /* A breach: three turns, then everything inside dies. */
    for (int stay = 0; stay < 2; stay++) {
        stage(&g); g.tile[1][8] = T_LEVER; g.px = 8; g.py = 2; g.dir = DIR_N; put(&g, C_SLEEPER, 2, 8, S_ASLEEP)->hp = 4;
        doit(&g, ACT); assert(had(EV_LEVER) && g.breach[0]);
        g.px = 9; g.py = 5; g.c[2].stun = 9;
        for (int i = 0; i < 3; i++) doit(&g, stay ? (Action){ A_WAIT, 0, 0 } : i < 2 ? mv(DIR_E) : mv(DIR_E));
        assert(had(EV_BREACH) && g.breach[0] == AIRLESS && !g.c[2].on && (g.outcome == G_DEAD_HIT) == stay);
    }
    /* A cracked wall gives to a blast; the fuse kills the steady current, and the goal asks for it first. */
    stage(&g); g.tile[5][10] = T_WEAK_WALL; g.tile[5][8] = T_BARREL; g.data[5][8] = T_FLOOR; g.tile[5][9] = T_FLOOR;
    g.tile[4][9] = T_BARREL; g.data[4][9] = T_FLOOR;
    doit(&g, (Action){ A_SHOOT, DIR_E, 0 }); assert(had(EV_BLAST) && g.tile[5][10] == T_DOOR_BROKEN);
    stage(&g); g.tile[1][8] = T_CABLE; g.data[1][8] = CABLE_STEADY; g.tile[2][8] = T_WATER; g.tile[5][6] = T_FUSE; g.tile[3][14] = T_PART;
    { int fx, fy, fs; assert(game_goal(&g, &fx, &fy, &fs) == GOAL_FUSE && fx == 6); }
    for (int i = 0; i < RHYTHM; i++) { assert(game_hazard(&g, 8, 2) == 2); doit(&g, (Action){ A_WAIT, 0, 0 }); }
    assert(game_act(&g) == ACT_FUSE); doit(&g, ACT); assert(!game_hazard(&g, 8, 2) && g.data[1][8] == CABLE_DEAD);
    at_end("traps");

    /* The wreck itself. A leak: quiet, a warning, then two turns of steam, for creatures too. */
    stage(&g); g.tile[3][1] = T_LEAK; g.data[3][1] = DIR_E; g.px = 5; g.py = 8;
    int seen_warn = 0, seen_blow = 0;
    for (int i = 0; i < 12; i++) {
        int const h = game_hazard(&g, 3, 3), far = game_hazard(&g, 5, 3);
        seen_warn += h == 1; seen_blow += h == 2; assert(!far);
        doit(&g, (Action){ A_WAIT, 0, 0 });
    }
    assert(seen_warn >= 2 && seen_blow >= 2 && seen_warn + seen_blow <= 8);
    while (game_hazard(&g, 3, 3) != 2) doit(&g, (Action){ A_WAIT, 0, 0 });
    put(&g, C_STALKER, 3, 3, S_PATROL)->stun = 4; g.px = 2; g.py = 3;
    doit(&g, (Action){ A_WAIT, 0, 0 }); assert(g.c[0].hp == 2 && g.hp == 2);
    /* A cable: every tile of the puddle at once. */
    stage(&g); g.tile[1][5] = T_CABLE; for (int x = 2; x < 9; x++) g.tile[2][x] = T_WATER; g.px = 5; g.py = 8;
    int cable_warn = 0;
    while (game_hazard(&g, 8, 2)) doit(&g, (Action){ A_WAIT, 0, 0 });
    while (game_hazard(&g, 8, 2) != 2) { cable_warn += game_hazard(&g, 8, 2) == 1; doit(&g, (Action){ A_WAIT, 0, 0 }); }
    assert(cable_warn == WARN); put(&g, C_CRAWLER, 8, 2, S_PATROL)->stun = 5;
    doit(&g, (Action){ A_WAIT, 0, 0 }); assert(g.c[1].hp == 1 && had(EV_SHOCK) && g.hp == 3);
    /* Oil: a blast lights it, it spreads, sets off the next barrel, burns out and costs air. */
    stage(&g); g.px = 1; g.py = 9; for (int x = 2; x < 8; x++) g.tile[3][x] = T_OIL; g.tile[3][8] = T_BARREL; g.tile[1][2] = T_BARREL;
    g.steam[1][2] = 1; int air = g.air; doit(&g, (Action){ A_WAIT, 0, 0 }); assert(had(EV_BLAST) && g.fire[3][3]);
    int blasts = 0; for (int i = 0; i < 9; i++) { doit(&g, (Action){ A_WAIT, 0, 0 }); blasts += had(EV_BLAST); }
    assert(blasts == 1 && g.tile[3][8] == T_FLOOR && air - g.air > 13);
    for (int i = 0; i < 12; i++) doit(&g, (Action){ A_WAIT, 0, 0 });
    for (int x = 2; x < 8; x++) assert(!g.fire[3][x] && g.tile[3][x] == T_FLOOR);
    /* A cracked floor carries you once, and drops what follows. */
    stage(&g); g.px = 3; for (int x = 4; x < 8; x++) g.tile[5][x] = T_CRACK; put(&g, C_STALKER, 1, 5, S_HUNT);
    for (int i = 0; i < 5; i++) doit(&g, mv(DIR_E));
    for (int i = 0; i < 4 && g.c[0].on; i++) doit(&g, mv(i & 1 ? DIR_W : DIR_E));
    printf("  crack: hp %d, stalker on %d at %d,%d, tiles %d %d %d %d\n", g.hp, g.c[0].on, g.c[0].x, g.c[0].y, g.tile[5][4], g.tile[5][5], g.tile[5][6], g.tile[5][7]);
    assert(g.hp == 3 && g.px >= 7 && g.tile[5][4] == T_HOLE && g.tile[5][5] == T_HOLE);
    stage(&g); g.tile[5][6] = T_CRACK; doit(&g, mv(DIR_E)); doit(&g, (Action){ A_WAIT, 0, 0 });
    assert(g.hp == 2 && g.tile[5][6] == T_HOLE && g.tile[g.py][g.px] == T_FLOOR);
    /* The shade: still in your light, even in mid blow; out of it, it comes; without the lamp it comes from afar. */
    stage(&g); g.dir = DIR_E; look(&g); put(&g, C_SHADE, 9, 5, S_HUNT); assert(game_in_beam(&g, 9, 5) && !game_in_beam(&g, 5, 9));
    for (int i = 0; i < 4; i++) doit(&g, (Action){ A_WAIT, 0, 0 });
    assert(g.c[C_SHADE].x == 9 && g.hp == 3);
    g.dir = DIR_W; look(&g);
    for (int i = 0; i < 3; i++) doit(&g, (Action){ A_WAIT, 0, 0 });
    assert(g.c[C_SHADE].x == 6 && !g.c[C_SHADE].wind);
    doit(&g, (Action){ A_WAIT, 0, 0 }); assert(g.c[C_SHADE].wind);              /* right behind you, about to strike */
    g.dir = DIR_E; look(&g); doit(&g, (Action){ A_WAIT, 0, 0 }); assert(!g.c[C_SHADE].wind && g.hp == 3);
    stage(&g); g.dir = DIR_E; g.lamp_off = 1; look(&g); put(&g, C_SHADE, 9, 5, S_PATROL); doit(&g, (Action){ A_WAIT, 0, 0 });
    assert(g.c[C_SHADE].state == S_HUNT && g.c[C_SHADE].x < 9);                 /* the dark is where it lives */
    { uint8_t bars[4]; put(&g, C_STALKER, 9, 9, S_PATROL)->moved = 1; assert(!game_tracker(&g, bars)); game_lamp(&g); assert(game_tracker(&g, bars)); }
    stage(&g); for (int y = 0; y < 11; y++) for (int x = 0; x < 11; x++) g.flag[y][x] &= (uint8_t)~F_SEEN;
    g.lamp_off = 1; look(&g); assert((g.flag[5][6] & F_SEEN) && !(g.flag[5][9] & F_SEEN)); game_lamp(&g); assert(g.flag[5][9] & F_SEEN);
    stage(&g); g.dir = DIR_W; look(&g);
    for (int y = 1; y < 10; y++) g.flag[y][7] |= F_LIT;
    put(&g, C_SHADE, 9, 5, S_HUNT);
    for (int i = 0; i < 6; i++) doit(&g, (Action){ A_WAIT, 0, 0 });
    assert(g.c[C_SHADE].x > 7 && g.hp == 3);     /* a line of light holds it off */
    /* Every room has its rule. */
#define KIND(K) (g.room_kind[g.room] = (K))
    stage(&g); KIND(R_CARGO); g.tile[5][6] = T_BOX; g.data[5][6] = T_FLOOR; doit(&g, mv(DIR_E));        /* no gravity: it flies on */
    int bx = 0; for (int x = 1; x < 10; x++) if (g.tile[5][x] == T_BOX) bx = x; assert(bx == 9 && g.px == 6);
    stage(&g); KIND(R_CARGO); g.tile[5][6] = T_BOX; g.data[5][6] = T_FLOOR; put(&g, C_STALKER, 9, 5, S_PATROL)->stun = 3;
    doit(&g, mv(DIR_E)); assert(g.tile[5][8] == T_BOX && g.c[0].hp == 2);
    stage(&g); KIND(R_CRYO); { int const was = g.air; for (int i = 0; i < 4; i++) doit(&g, (Action){ A_WAIT, 0, 0 }); assert(was - g.air == 8); }
    stage(&g); KIND(R_ENGINE); put(&g, C_SLEEPER, 8, 8, S_ASLEEP); g.rounds = 1; doit(&g, (Action){ A_SHOOT, DIR_W, 0 }); assert(g.c[2].state == S_ASLEEP);
    stage(&g); KIND(R_GALLEY); g.rounds = 1; put(&g, C_CRAWLER, 8, 8, S_PATROL)->stun = 4; doit(&g, (Action){ A_SHOOT, DIR_W, 0 });
    assert(g.burnt && g.fire[8][8] && !g.fire[g.py][g.px] && !g.fire[g.py][g.px + 1] && g.hp == 3);
    for (int i = 0; i < 8; i++) doit(&g, (Action){ A_WAIT, 0, 0 });
    assert(g.hp == 3 && !g.fire[8][8] && g.c[1].hp < 2);                       /* you are safe if you stand still */
    stage(&g); KIND(R_BRIDGE); g.rounds = 1; doit(&g, (Action){ A_SHOOT, DIR_W, 0 }); assert(g.breach[g.room]);
    stage(&g); KIND(R_CORE); assert(game_dark(&g)); KIND(R_CORRIDOR); assert(!game_dark(&g));
    /* A box plugs a hole. */
    stage(&g); g.tile[5][6] = T_BOX; g.data[5][6] = T_FLOOR; g.tile[5][7] = T_HOLE; doit(&g, mv(DIR_E)); assert(g.tile[5][7] == T_FLOOR && g.data[5][7] == 1 && g.px == 6);
    /* A box pushed over the plug leaves it there. */
    g.tile[5][6] = T_BOX; g.data[5][6] = T_FLOOR; g.px = 5; doit(&g, mv(DIR_E)); doit(&g, mv(DIR_E));
    assert(g.tile[5][8] == T_BOX && g.tile[5][7] == T_FLOOR && g.data[5][7] == 1);
    at_end("the wreck");

    /* The console: costs power, works only at the terminal. */
    stage(&g); g.power = 2; g.tile[5][6] = T_TERMINAL; put(&g, C_STALKER, 1, 1, S_PATROL)->stun = 1;
    doit(&g, (Action){ A_LURE, 0, 1 }); assert(had(EV_LURE) && g.power == 1 && g.c[0].state == S_INVESTIGATE && g.c[0].tx > 10);
    doit(&g, (Action){ A_BOLT, 0, 1 }); assert(g.tile[5][10] == T_DOOR_BOLTED && !g.power);
    doit(&g, (Action){ A_BOLT, 0, 1 }); assert(!had(EV_BOLT));
    g.dir = DIR_N; g.power = 1; doit(&g, (Action){ A_LURE, 0, 1 }); assert(g.power == 1);
    /* Air runs out ten turns after zero. */
    stage(&g); g.air = 1;
    int n = 0; while (g.outcome == G_PLAY) { doit(&g, ACT); n++; } assert(n == 11 && g.outcome == G_DEAD_AIR);
    puts("rules ok");
}

/* A ring room with doors west and east, a band between them: you on the west. */
static bool banded(Game *g, int kind, uint32_t seed)
{
    stage(g); g->rng = seed; g->tile[5][20] = T_DOOR_OPEN; g->px = 11; g->room = 1; g->py = 5; g->dir = DIR_E;
    return lay_band(g, 1, 1U << DIR_W, 1U << DIR_E, kind);
}
/* The first tile of a kind in room 0. */
static bool in_band(const Game *g, int tile, int *fx, int *fy)
{
    for (int y = 1; y < 10; y++) for (int x = 11; x < 20; x++) if (g->tile[y][x] == tile) { *fx = x; *fy = y; return true; }
    return false;
}
/* Walk to a tile as far as floor goes. */
static void walk_to(Game *g, int x, int y)
{
    for (int i = 0; i < 40 && (g->px != x || g->py != y); i++) {
        const uint16_t *d = path_to(g, x, y, P_SHUT);
        for (int k = 0; k < 4; k++)
            if (AT(d, g->px + DX[k], g->py + DY[k]) < AT(d, g->px, g->py)) { doit(g, mv(k)); break; }
    }
    assert(g->px == x && g->py == y);
}
static bool crossable(const Game *g) { return AT(path_to(g, 19, 5, P_SHUT), g->px, g->py) != FAR; }

static void bands(void)
{
    static Game g;
    static const int KINDS[] = { B_GAP, B_BRIDGE, B_WATER, B_STEAM, B_DEAD };
    for (int k = 0; k < 5; k++) for (uint32_t seed = 1; seed < 40; seed++) {
        int const kind = KINDS[k];
        int x, y;
        assert(banded(&g, kind, seed * 977));
        assert(g.tile[5][11] == T_FLOOR && g.tile[5][19] == T_FLOOR);
        if (kind == B_GAP) {
            int bx, by;
            assert(!crossable(&g) && in_band(&g, T_BOX, &bx, &by));
            int d = -1;
            for (int e = 0; e < 4 && d < 0; e++)
                for (int n = 1; n < 3; n++) if (g.tile[by + DY[e] * n][bx + DX[e] * n] == T_HOLE) { d = e; break; }
            assert(d >= 0);
            walk_to(&g, bx - DX[d], by - DY[d]);
            for (int i = 0; i < 2 && !crossable(&g); i++) doit(&g, mv(d));
            assert(crossable(&g));
        } else if (kind == B_BRIDGE) {
            assert(in_band(&g, T_CRACK, &x, &y));
            walk_to(&g, 19, 5);
            int holes = 0;
            for (int j = 1; j < 10; j++) for (int i = 11; i < 20; i++) holes += g.tile[j][i] == T_HOLE;
            assert(holes == 18 && g.hp == 3 && AT(path_to(&g, 11, 5, P_SHUT), g.px, g.py) == FAR);
            /* What follows you falls, or stays behind. */
            assert(banded(&g, kind, seed * 977));
            walk_to(&g, 19, 5);
            put(&g, C_STALKER, 11, 1, S_HUNT);
            for (int i = 0; i < 6; i++) doit(&g, (Action){ A_WAIT, 0, 0 });
            assert(!g.c[0].on || AT(path_to(&g, g.px, g.py, P_SHUT), g.c[0].x, g.c[0].y) == FAR);
        } else {
            assert(in_band(&g, kind == B_STEAM ? T_LEAK : T_CABLE, &x, &y));
            /* How hot the way straight across is, turn by turn. */
            int hot = 0, cold = 0;
            for (int t = 0; t < RHYTHM; t++) {
                int h = 0;
                for (int i = 11; i < 20; i++) { int const v = game_hazard(&g, i, 3); if (v > h) h = v; }
                if (h == 2) hot++; else cold++;
                g.turn++;
            }
            assert(kind == B_DEAD ? !cold : hot > 0 && cold >= 4);
            /* A creature standing in it is hurt in its turn. */
            int cx = 0;
            for (int i = 11; i < 20; i++) if (game_hazard(&g, i, 3) || g.tile[3][i] == T_WATER) cx = i;
            if (kind == B_STEAM) for (int i = 11; i < 20; i++) { int const l = g.tile[1][i] == T_LEAK; if (l) cx = i; }
            int const cy = 3;
            while (game_hazard(&g, cx, cy) != 2) g.turn++;
            put(&g, C_CRAWLER, cx, cy, S_PATROL)->stun = 4;
            doit(&g, (Action){ A_WAIT, 0, 0 });
            assert(g.c[1].hp == 1);
        }
    }
    puts("bands ok");
}

static void print_graph(const Graph *s)
{
    static const char *const E[] = { "card", "breakers", "weight", "fused", "oneway", "danger", "once", "seen", "hidden", "power", "long" };
    static const char *const H[] = { "start", "core", "card", "brk1", "brk2", "fuse", "box", "vault" };
    for (int v = 0; v < s->n; v++) {
        printf("    %2d", v);
        for (int i = 0; i < 8; i++) if (s->has[v] >> i & 1) printf(" %s", H[i]);
        printf(" ->");
        for (int i = 0; i < s->e; i++) {
            if (s->edge[i].a != v) continue;
            printf(" %d", s->edge[i].b);
            for (int k = 0; k < 11; k++) if (s->edge[i].flags >> k & 1) printf("[%s]", E[k]);
        }
        printf("\n");
    }
}

static void graphs(int count)
{
    static const char *const P[] = { "lock+key", "two keys", "danger", "foreshadow", "fuse", "guarded", "bridge", "hidden", "shortcut", "danger2" };
    static Game g;
    static Graph s;
    uint8_t cell[CY_NODES];
    g.rng = 99;
    for (int w = 0; w < 5; w++) {
        int cycles = 0, rooms = 0, fitted = 0, bad = 0, seen[10] = { 0 };
        for (int i = 0; i < count; i++) {
            do { cycle_build(&g, &s, w, i % L_COUNT); bad += !cycle_check(&s); } while (!cycle_check(&s));
            if (i == 0 && (w == 0 || w == 3)) { printf("  wreck %d:\n", w + 1); print_graph(&s); }
            cycles += s.e - s.n + 1;
            rooms += s.n;
            for (int p = 0; p < 10; p++) seen[p] += s.patterns >> p & 1;
            if (!cycle_fit(&g, &s, cell)) continue;
            fitted++;
            for (int e = 0; e < s.e; e++) {
                int beside = 0;
                for (int d = 0; d < 4; d++) beside |= neighbour(cell[s.edge[e].a], d) == cell[s.edge[e].b];
                assert(beside || s.edge[e].flags & CY_SEEN);
            }
        }
        printf("wreck %d: %.1f cycles, %.1f rooms, %d%% fit, %d drawn again;", w + 1, (double)cycles / count,
               (double)rooms / count, fitted * 100 / count, bad);
        for (int p = 0; p < 10; p++) if (seen[p]) printf(" %s %d", P[p], seen[p]);
        printf("\n");
        assert(bad * 10 < count && fitted * 10 > count);      /* a graph that does not fit is drawn again */
    }
    /* The check does catch a ship that strands you: a bridge as the only way back. */
    memset(&s, 0, sizeof s);
    s.n = 3; s.has[0] = CH_START; s.has[2] = CH_CORE; s.e = 2;
    s.edge[0] = (CyEdge){ 0, 1, CY_LONG | CY_ONCE }; s.edge[1] = (CyEdge){ 1, 2, CY_LONG };
    assert(!cycle_check(&s));
    puts("graphs ok");
}

static void ships(int count)
{
    static Game g;
    static uint8_t buf[SAVE_MAX];
    static Game back;
    int lo = 999, hi = 0, rooms = 0, total = 0, kinds[C_KINDS] = { 0 }, locks[L_COUNT] = { 0 };
    for (int s = 0; s < count; s++) {
        int const danger = 1 + s % 3;
        ShipPlan const p = { .seed = (uint32_t)s * 7919U + 1U, .kind = (uint8_t)(s % K_COUNT), .danger = (uint8_t)danger, .lock = (uint8_t)(s / 2 % L_COUNT) };
        game_new(&g, &p);
        locks[g.lock]++;
        static Game worn;                                   /* the air is measured without the bridges */
        worn = g;
        for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) if (worn.tile[y][x] == T_CRACK) worn.tile[y][x] = T_HOLE;
        int on = 0, cost = route_cost(&worn);
        for (int i = 0; i < C_KINDS; i++) on += g.c[i].on;
        assert(on == danger + (danger == 1 && (g.c[C_SLEEPER].on || g.c[C_MIMIC].on)) && ship_proof(&g));
        for (int i = 0; i < C_KINDS; i++) kinds[i] += g.c[i].on;
        assert(cost > 0 && cost * 100 <= g.air * ROUTE_PCT_MAX && cost * 100 >= g.air * ROUTE_PCT_MIN);
        for (int r = 0; r < ROOMS; r++) rooms += g.room_kind[r] != 0;
        if (g.air < lo) lo = g.air;
        if (g.air > hi) hi = g.air;
        total += g.air;
        size_t const n = game_save(&g, buf);
        assert(n <= SAVE_MAX && game_load(&back, buf, n) && !memcmp(&g, &back, sizeof g));
        buf[(unsigned)s * 31U % n] ^= 0x10;
        assert(!game_load(&back, buf, n));
    }
    printf("%d ships ok: air %d..%d (mean %d), %.1f rooms, stalkers %d, crawlers %d, sleepers %d, shades %d, listeners %d, mimics %d, locks %d %d %d\n", count, lo, hi, total / count,
           (double)rooms / count, kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5], locks[0], locks[1], locks[2]);
}

/* No arrow means: it is in this room, and you can get to it without leaving. From every tile you could stand on. */
static void arrow_leads_round(int count)
{
    enum { HOW = P_SHUT | P_JAM | P_LOCK };
    static Game g, only;
    int round = 0;
    for (int s = 0; s < count; s++) {
        game_new(&g, &(ShipPlan){ .seed = (uint32_t)s * 7919U + 3U, .danger = 1, .lock = (uint8_t)(s % L_COUNT), .wreck = (uint8_t)(s % 5) });
        int x, y, side;
        game_goal(&g, &x, &y, &side);
        int const r = room_of(x, y);
        only = g;                                       /* the ship with nothing but that room */
        for (int j = 0; j < WORLD; j++) for (int i = 0; i < WORLD; i++) if (!in_room(r, i, j)) only.tile[j][i] = T_VOID;
        g.room = (uint8_t)r;
        for (int j = room_y(r) + 1; j < room_y(r) + ROOM - 1; j++)
            for (int i = room_x(r) + 1; i < room_x(r) + ROOM - 1; i++) {
                if (!walkable(g.tile[j][i])) continue;
                g.px = (uint8_t)i; g.py = (uint8_t)j;
                int gx, gy;
                game_goal(&g, &gx, &gy, &side);
                if (gx != x || gy != y) continue;       /* from here something else comes first */
                bool const here = AT(path_to(&only, x, y, HOW), i, j) != FAR, at_all = AT(path_to(&g, x, y, HOW), i, j) != FAR;
                if (here || !at_all) continue;
                round++;
                assert(side >= 0);
            }
    }
    printf("the arrow leads round a gap from %d tiles on %d ships\n", round, count);
    assert(round > 0);
}

/* Somebody who only follows the arrow, on first wrecks: it must never lead to a door that has to be broken, and lead home in time. */
static void follow_the_arrow(int count)
{
    static Game g;
    int home = 0;
    enum { HOW = P_SHUT | P_LOCK | P_JAM | P_WARY };
    for (int s = 0; s < count; s++) {
        game_new(&g, &(ShipPlan){ .seed = (uint32_t)s * 7919U + 3U, .danger = 1, .lock = L_CARD });
        for (int i = 0; i < C_KINDS; i++) g.c[i].on = 0;
        for (int t = 0; t < 900 && g.outcome == G_PLAY; t++) {
            int x, y, side, d = -1, best = FAR;
            Goal const goal = game_goal(&g, &x, &y, &side);
            assert(g.part ? goal == GOAL_EXIT : true);
            if (side >= 0) {
                assert(door_of(&g, g.room, side, &x, &y));
                int const door = g.tile[y][x];
                assert(door != T_DOOR_JAMMED && door != T_DOOR_SEALED && (door != T_DOOR_LOCKED || g.keycard));
            }
            const uint16_t *m = path_to(&g, x, y, HOW);
            if (g.px == x && g.py == y) d = side;
            else for (int k = 0; k < 4; k++) {
                int const nx = g.px + DX[k], ny = g.py + DY[k], c = step_cost(&g, nx, ny, HOW);
                if (nx == x && ny == y) { d = k; break; }
                if (c && AT(m, nx, ny) != FAR && AT(m, nx, ny) + c < best) { best = AT(m, nx, ny) + c; d = k; }
            }
            assert(d >= 0);
            int const nx = g.px + DX[d], ny = g.py + DY[d], q = g.tile[ny][nx];
            bool const step = walkable(q) || q == T_DOOR_SHUT || q == T_DOOR_BOLTED || q == T_DOOR_LOCKED;
            Events ev = { 0 };
            if (game_hazard(&g, nx, ny) == 2) { game_do(&g, (Action){ A_WAIT, 0, 0 }, &ev); continue; }
            if (step || g.dir != d) game_do(&g, (Action){ A_MOVE, (uint8_t)d, 0 }, &ev);
            if (!step) game_do(&g, (Action){ A_ACT, 0, 0 }, &ev);
        }
        home += g.outcome == G_WON;
    }
    printf("following the arrow: home from %d of %d first wrecks\n", home, count);
    assert(home * 100 >= count * 97);
}

/* Ships of every wreck of a voyage: both proofs, and what they were built with. */
static void wrecks(int count)
{
    static const char *const N[] = { "timed", "bridge", "fuse", "seen", "vault", "hidden", "shortcut", "nested2", "awake" };
    static Game g;
    uint8_t cell[CY_NODES];
    for (int w = 0; w < 5; w++) {
        int built[9] = { 0 }, rooms = 0, route = 0, wanted[PAT_N] = { 0 }, made[PAT_N] = { 0 }, deeds[8] = { 0 }, piles = 0;
        for (int s = 0; s < count; s++) {
            ShipPlan const p = { .seed = (uint32_t)s * 7919U + 3U + (uint32_t)w, .kind = (uint8_t)(s % K_COUNT), .lock = (uint8_t)(s % L_COUNT),
                                 .danger = (uint8_t)(w == 0 ? 1 : w == 1 ? 1 + s % 2 : w < 4 ? 2 : 2 + s % 2), .wreck = (uint8_t)w };
            game_new(&g, &p);
            assert(ship_proof(&g) && cycle_check(gen_graph(cell)));
            int const cost = route_cost(&g);
            assert(cost > 0);
            route += cost;
            int want[PAT_N], got[PAT_N], n = 0;
            gen_counts(want, got);
            for (int i = 0; i < PAT_N; i++) {
                assert(want[i] == got[i]);                  /* no idea of the graph is left off the tiles */
                wanted[i] += want[i];
                made[i] += got[i];
                if (i != PAT_SHORTCUT) n += got[i];
            }
            assert(!(gen_graph(cell)->patterns & 1U << CM_DANGER) || got[PAT_TIMED]);
            assert(n >= (w ? 2 : 1));
            deeds[n > 7 ? 7 : n]++;
            for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) if (g.tile[y][x] == T_SALVAGE) piles += g.data[y][x];
            for (int i = 0; i < 9; i++) built[i] += g.built >> i & 1;
            for (int r = 0; r < ROOMS; r++) rooms += g.room_kind[r] != 0;
        }
        printf("  wreck %d ships: %.1f rooms, route %d;", w + 1, (double)rooms / count, route / count);
        for (int i = 0; i < 9; i++) printf(" %s %d%%", N[i], built[i] * 100 / count);
        printf("\n    wanted/built:");
        static const char *const P[PAT_N] = { "timed", "bridge", "fuse", "seen", "hidden", "shortcut", "weight" };
        for (int i = 0; i < PAT_N; i++) printf(" %s %d/%d", P[i], wanted[i], made[i]);
        printf(" | things to do 0..7:");
        for (int i = 0; i < 8; i++) printf(" %d", deeds[i]);
        printf(" | salvage lying %d a ship\n", piles / count);
    }
}

/* A layout: which rooms there are and which walls have doors; turned and mirrored ones count as one. */
static uint64_t layout_key(const Game *g)
{
    uint64_t best = ~0ULL;
    for (int s = 0; s < 8; s++) {
        uint8_t occ[ROOMS] = { 0 }, door[ROOMS][ROOMS] = { { 0 } };
        int turned[ROOMS];
        for (int r = 0; r < ROOMS; r++) {
            int x = r % GRID, y = r / GRID;
            if (s & 4) { int const t = x; x = y; y = t; }
            turned[r] = (s & 2 ? GRID - 1 - y : y) * GRID + (s & 1 ? GRID - 1 - x : x);
            if (g->room_kind[r]) occ[turned[r]] = (uint8_t)(1 + (r == g->part_room) + 2 * (g->room_kind[r] == R_AIRLOCK));
        }
        for (int y = 0; y < WORLD; y++)
            for (int x = 0; x < WORLD; x++) {
                if (!is_door(g->tile[y][x])) continue;
                int a = -1, b = -1;
                for (int r = 0; r < ROOMS; r++) if (in_room(r, x, y)) { if (a < 0) a = turned[r]; else b = turned[r]; }
                if (b >= 0) door[a < b ? a : b][a < b ? b : a] = 1;
            }
        uint64_t k = 1469598103934665603ULL;
        for (int i = 0; i < ROOMS; i++) k = (k ^ occ[i]) * 1099511628211ULL;
        for (int i = 0; i < ROOMS; i++)
            for (int j = 0; j < ROOMS; j++) if (door[i][j]) k = (k ^ (unsigned)(i * ROOMS + j + 1)) * 1099511628211ULL;
        if (k < best) best = k;
    }
    return best;
}
static int by_key(const void *a, const void *b)
{
    uint64_t const x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

static void variety(void)
{
    static Game g;
    static uint64_t k[400];
    for (int w = 0; w < 5; w++) {
        int air[ROOMS] = { 0 }, different = 0, most = 0, run = 0, cells = 0, top = 0;
        for (int s = 0; s < 400; s++) {
            ShipPlan const p = { .seed = (uint32_t)s * 7919U + 3U, .kind = (uint8_t)(s % K_COUNT), .lock = (uint8_t)(s % L_COUNT),
                                 .danger = (uint8_t)(w < 2 ? 1 : w < 4 ? 2 : 3), .wreck = (uint8_t)w };
            game_new(&g, &p);
            k[s] = layout_key(&g);
            for (int r = 0; r < ROOMS; r++) air[r] += g.room_kind[r] == R_AIRLOCK;
        }
        qsort(k, 400, sizeof *k, by_key);
        for (int i = 0; i < 400; i++) {
            run = i && k[i] == k[i - 1] ? run + 1 : 1;
            different += run == 1;
            if (run > most) most = run;
        }
        for (int r = 0; r < ROOMS; r++) { cells += air[r] > 0; if (air[r] > top) top = air[r]; }
        printf("  wreck %d: %d layouts in 400 ships, the commonest %d times; airlock in %d cells, %d%% at most\n",
               w + 1, different, most, cells, top / 4);
        assert(different >= (w ? 250 : 150) && most <= 12 && cells >= 8 && top <= 100);
    }
}

/* Random play: never a crash, a blow without a warning, or a jump. Same inputs, same run, also across a save. */
static void chaos(int count)
{
    static Game g, h;
    static uint8_t buf[SAVE_MAX];
    int hits = 0, winds = 0, cornered = 0;
    for (int s = 0; s < count; s++) {
        uint32_t r = (uint32_t)s * 2654435761U + 1U;
        ShipPlan const p = { .seed = (uint32_t)s + 500U, .kind = (uint8_t)(s % K_COUNT), .danger = 3, .lock = (uint8_t)(s % L_COUNT), .gear = (uint16_t)(s * 37) };
        game_new(&g, &p);
        h = g;
        while (g.outcome == G_PLAY) {
            Game const was = g;
            r ^= r << 13; r ^= r >> 17; r ^= r << 5;
            Action a = { (uint8_t)((r >> 3) % 10 < 6 ? A_MOVE : 1 + (r >> 5) % (A_WAIT)), (uint8_t)((r >> 9) % 4), (uint8_t)((r >> 13) % 16) };
            doit(&g, a);
            if (!had(EV_BLAST) && !had(EV_FALL) && !had(EV_BREACH) && !g.fire[g.py][g.px])
                for (int i = 0; i < ev.n; i++)          /* leaks and cables: never without the mark having been there */
                    if (ev.e[i].type == EV_HIT && ev.e[i].x == g.px && ev.e[i].y == g.py && !was.steam[g.py][g.px] && g.tile[g.py][g.px] != T_PLATE
                        && !g.steam[g.py][g.px]) {
                        if (game_hazard(&was, g.px, g.py) != 2) printf("unannounced: tile %d hazard %d\n", g.tile[g.py][g.px], game_hazard(&was, g.px, g.py));
                        assert(game_hazard(&was, g.px, g.py) == 2);
                    }
            if (had(EV_HIT)) { hits++; bool warned = false; for (int i = 0; i < C_KINDS; i++) warned |= was.c[i].on && was.c[i].wind; warned |= had(EV_BLAST) || was.steam[g.py][g.px] || g.steam[g.py][g.px] || g.tile[g.py][g.px] == T_PLATE || had(EV_BREACH) || had(EV_FALL) || game_hazard(&was, g.px, g.py) || was.fire[g.py][g.px] || g.fire[g.py][g.px] || game_hazard(&was, was.px, was.py) || was.tile[was.py][was.px] == T_CRACK; assert(warned); }
            for (int i = 0; i < C_KINDS; i++) {
                int const jump = abs(g.c[i].x - was.c[i].x) + abs(g.c[i].y - was.c[i].y);
                assert(jump <= 3 || (g.c[i].kind == C_CRAWLER && g.c[i].vent));
                if (g.c[i].on && !g.c[i].vent) assert(walkable(g.tile[g.c[i].y][g.c[i].x]));
            }
            /* Whoever is about to be struck can get off the red tiles, unless every side is blocked. */
            for (int i = 0; i < C_KINDS && !g.hidden; i++) {
                const Creature *c = &g.c[i];
                if (!c->on || !c->wind || c->x + DX[c->dir] != g.px || c->y + DY[c->dir] != g.py) continue;
                winds++;
                bool open = false, safe = false;
                for (int k = 0; k < 4; k++) {
                    int const x = g.px + DX[k], y = g.py + DY[k];
                    bool taken = false;
                    for (int j = 0; j < C_KINDS; j++) taken |= g.c[j].on && !g.c[j].vent && g.c[j].x == x && g.c[j].y == y;
                    if (!walkable(g.tile[y][x]) || taken) continue;
                    open = true;
                    safe |= k != c->dir || c->wind == 1;
                }
                assert(safe == open);
                cornered += !open;
            }
            assert(in_room(g.room, g.px, g.py) && (walkable(g.tile[g.py][g.px]) || g.tile[g.py][g.px] == T_LOCKER));
            if (g.turn % 16 == 5) { size_t n = game_save(&h, buf); assert(game_load(&h, buf, n)); }
            game_do(&h, a, &ev);
            assert(!memcmp(&g, &h, sizeof g));
        }
    }
    printf("%d random runs ok, %d hits, all warned; %d wind-ups, %d in a dead end\n", count, hits, winds, cornered);
}

static void app(void)
{
    static App a, b;
    static uint8_t buf[APP_SAVE_MAX];
    app_init(&a);
    uint32_t t = 1000;
    memset(&ev, 0, sizeof ev);
    app_press(&a, B_BLUE, t, 42, &ev);
    assert(a.screen == SCR_PLAY && a.v.ship == 0 && a.g.danger == 1 && a.has_game == 1);
    size_t n = app_save(&a, buf); assert(app_load(&b, buf, n) && b.has_game == 1 && !memcmp(&a.v, &b.v, sizeof a.v) && b.screen == SCR_TITLE && b.cursor == 0);
    /* Win a ship: refit, buy, choose, and the next one starts with what you bought. */
    a.g.part = 1; a.g.salvage = 60; a.g.hp = 2;
    for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) if (a.g.tile[y][x] == T_AIRLOCK)
        for (int d = 0; d < 4; d++) if (a.g.px + DX[d] == x && a.g.py + DY[d] == y) a.g.dir = (uint8_t)d;
    app_press(&a, B_BLUE, t += 300, 1, &ev); assert(a.g.outcome == G_WON && a.screen == SCR_END && a.has_game == 2);
    app_press(&a, B_BLUE, t + 100, 1, &ev); assert(a.screen == SCR_END);        /* the last scene plays first */
    app_press(&a, B_BLUE, t += 2000, 1, &ev); assert(a.screen == SCR_SHOP && a.v.salvage == 60 && a.cursor == 4);
    n = app_save(&a, buf); assert(app_load(&b, buf, n) && b.has_game == 2);
    buf[20] ^= 1; assert(!app_load(&b, buf, n));
    app_press(&a, B_DOWN, t, 1, &ev); assert(a.cursor == 0);
    int const u = a.v.offer[0];
    app_press(&a, B_BLUE, t, 1, &ev); assert(a.v.gear >> u & 1 && a.v.salvage == 60 - app_price(u) && a.v.offer[0] == NO_GEAR);
    a.cursor = 4; app_press(&a, B_BLUE, t, 1, &ev); assert(a.screen == SCR_ROUTE);
    app_press(&a, B_RIGHT, t, 1, &ev); assert(a.cursor == 1);
    app_press(&a, B_BLUE, t, 1, &ev); assert(a.screen == SCR_CONFIRM && a.asking == 2);
    app_press(&a, B_BLUE, t, 1, &ev); assert(!a.no_guide && a.screen == SCR_PLAY && a.v.ship == 1 && has_gear(&a.g, u) && a.g.hp >= 2);
    for (uint32_t r = 9, i = 0; i < 200000; i++) {      /* press anything: no crash, always a sane screen */
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        ev.n = 0; ev.msg = NULL; t += r % 700;
        if (i % 9000 == 0 && a.screen == SCR_PLAY) a.g.part = 1, a.g.outcome = G_PLAY;
        app_press(&a, (Button)(r % 6), t, r, &ev); app_tick(&a, t, &ev);
        MenuLine m[MENU_MAX]; assert(a.screen <= SCR_ROUTE && app_menu(&a, m) <= MENU_MAX && *app_heading(&a));
        if (a.screen == SCR_PLAY) assert(*app_act_text(&a) && *app_goal_text(&a));
        if (i % 500 == 0) { n = app_save(&a, buf); assert(n <= APP_SAVE_MAX && app_load(&b, buf, n)); }
    }
    /* The motion sensor: leaning, knocking the locker, sweeping. Off means off. */
    app_init(&a); t = 1000; ev = (Events){ 0 };
    app_press(&a, B_BLUE, t, 42, &ev);
    Sense level = { .tilt_x = 0, .tilt_y = 600 }, right = { .tilt_x = 400, .tilt_y = 600 };
    for (int i = 0; i < 40; i++) app_sense(&a, &level, t += 50, &ev);
    assert(a.has_sense && !a.g.lean);
    app_sense(&a, &right, t += 50, &ev); assert(a.g.lean == 1 + DIR_E);
    for (int i = 0; i < 400; i++) app_sense(&a, &right, t += 50, &ev);
    assert(!a.g.lean);                                          /* held like that for good: the new level */
    stage(&a.g); a.g.hidden = 1; a.g.tile[5][5] = T_LOCKER; put(&a.g, C_STALKER, 9, 9, S_PATROL);
    right.shake = 900; ev = (Events){ 0 }; app_sense(&a, &right, t += 50, &ev);
    assert(had(EV_BUMP) && a.g.c[0].state == S_INVESTIGATE);
    stage(&a.g); put(&a.g, C_STALKER, 9, 5, S_PATROL)->moved = 1; right.shake = 0;
    int const want[4] = { 2, 3, 2, 1 };                         /* it is to the right */
    for (int q = 0; q < 4; q++) { right.yaw = q * 900; a.yaw0 = right.yaw - 300; app_sense(&a, &right, t += 50, &ev); if (q % 2) assert(a.sweep == want[q]); else assert(a.sweep < 3); }
    a.sense_off = 1; app_sense(&a, &right, t += 50, &ev); assert(!a.sweep && !a.g.lean);
    /* Touch: walk to a tile, face a device, use it with a second tap, stop when hunted. */
    app_init(&a); ev = (Events){ 0 };
    app_touch(&a, 200, 300, 1, t += 500, 42, &ev); assert(a.screen == SCR_PLAY);
    stage(&a.g); a.g.tile[8][8] = T_VALVE; a.g.data[8][8] = DIR_W; a.g.flag[8][8] |= F_SEEN;
#define TAP(X, Y) do { ev = (Events){ 0 }; app_touch(&a, ROOM_LEFT + (X) * TILE_PX + 9, ROOM_TOP + (Y) * TILE_PX + 9, -1, t += 500, 1, &ev); } while (0)
#define PASS(N) for (int i = 0; i < (N); i++) { ev = (Events){ 0 }; app_tick(&a, t += 50, &ev); }
    TAP(2, 5); PASS(20); assert(a.g.px == 2 && a.g.py == 5 && !a.going);
    TAP(8, 8); PASS(60); assert(abs(a.g.px - 8) + abs(a.g.py - 8) == 1 && game_act(&a.g) == ACT_VALVE && !a.going);
    TAP(8, 8); assert(a.g.flag[8][8] & F_OPEN);
    PASS(5); a.g.steam[8][7] = 0; TAP(2, 2); PASS(4); assert(a.going); put(&a.g, C_STALKER, 9, 1, S_HUNT); PASS(8); assert(!a.going);
    {   /* A tapped door is walked through: from afar, from beside it, and hunted with one more tap in the doorway. */
        static App keep; int far_ = 0, near_ = 0, chased = 0;
        for (int s = 0; s < 40; s++) {
            app_init(&a); ev = (Events){ 0 }; app_touch(&a, 200, 300, 1, t += 500, 1000U + (uint32_t)s * 77U, &ev);
            for (int i = 0; i < C_KINDS; i++) a.g.c[i].on = 0;
            keep = a;
            int const r = a.g.room;
            for (int d = 0; d < 4; d++) {
                int const dx = d == DIR_W ? 0 : d == DIR_E ? ROOM - 1 : -1, dy = d == DIR_N ? 0 : d == DIR_S ? ROOM - 1 : -1;
                for (int k = 1; k < ROOM - 1; k++) {
                    int const x = dx < 0 ? k : dx, y = dy < 0 ? k : dy, wx = room_x(r) + x, wy = room_y(r) + y, bx = wx + DX[d], by = wy + DY[d];
                    a = keep;
                    int const door = a.g.tile[wy][wx];
                    if ((door != T_DOOR_SHUT && door != T_DOOR_OPEN) || a.g.tile[by][bx] != T_FLOOR || a.g.tile[wy - DY[d]][wx - DX[d]] != T_FLOOR) continue;
                    a.g.flag[wy][wx] |= F_SEEN;
                    if (abs(a.g.px - wx) + abs(a.g.py - wy) > 1) {
                        TAP(x, y); PASS(150);
                        if (a.g.px == bx && a.g.py == by) { assert(a.g.room != r && !a.going); far_++; }
                        else assert(ev.msg || a.msg);                                   /* it stopped, and says why */
                    }
                    a = keep; a.g.px = (uint8_t)(wx - DX[d]); a.g.py = (uint8_t)(wy - DY[d]); look(&a.g);
                    TAP(x, y); PASS(12); assert(a.g.px == bx && a.g.py == by && a.g.room != r && !a.going); near_++;
                    a = keep; a.g.px = (uint8_t)(wx - DX[d]); a.g.py = (uint8_t)(wy - DY[d]);
                    put(&a.g, C_STALKER, room_x(r) + 5, room_y(r) + 5, S_HUNT)->stun = 9; look(&a.g);
                    TAP(x, y); PASS(12); assert(a.g.px == wx && a.g.py == wy && !a.going);          /* no walking blind when hunted */
                    TAP(x, y); assert(a.g.px == bx && a.g.py == by && a.g.room != r); chased++;
                }
            }
        }
        printf("doors tapped: %d from afar, %d from beside, %d hunted\n", far_, near_, chased);
        assert(far_ > 20 && near_ > 40);
        app_init(&a); ev = (Events){ 0 }; app_touch(&a, 200, 300, 1, t += 500, 42, &ev); stage(&a.g);
    }
    a.g.c[0].on = 0; app_touch(&a, 0, 0, HIT_STATUS, t += 500, 1, &ev); assert(a.screen == SCR_PACK);
    app_touch(&a, 0, 0, a.g.slots + 2, t += 500, 1, &ev); assert(a.screen == SCR_MAP);
    app_touch(&a, 0, 0, HIT_NONE, t += 500, 1, &ev); assert(a.screen == SCR_PLAY);
    /* The arrows: asked about once, when you board the second wreck, and kept in the save. */
    app_init(&a); ev = (Events){ 0 }; a.v.ship = 0; a.v.hp = a.v.hp_max = 3; a.v.rng = 7; a.has_game = 2; a.screen = SCR_ROUTE; a.cursor = 1;
    a.v.route[0].danger = a.v.route[1].danger = 1; a.v.route[1].kind = K_TANKER;
    app_press(&a, B_BLUE, t += 500, 1, &ev); assert(a.screen == SCR_CONFIRM && a.asking && a.v.ship == 0);
    app_press(&a, B_RED, t += 500, 1, &ev); assert(!a.asking && !a.asked);              /* backing out answers nothing */
    a.screen = SCR_ROUTE; a.cursor = 1; app_press(&a, B_BLUE, t += 500, 1, &ev);
    app_press(&a, B_DOWN, t += 500, 1, &ev); app_press(&a, B_BLUE, t += 500, 1, &ev);
    assert(a.no_guide && a.asked && a.v.ship == 1 && a.g.ship_kind == K_TANKER && a.g.outcome == G_PLAY);
    {
        static uint8_t file[APP_SAVE_MAX];
        static App b;
        a.told[0] = 1; a.told[30] = 3; a.told[TIP_FUSE] = 2;
        size_t const len = app_save(&a, file);
        app_init(&b); assert(app_load(&b, file, len) && b.no_guide && b.asked && !memcmp(b.told, a.told, sizeof a.told));
    }
    /* The lamp: red, blue. No turn passes; from three tiles off it no longer sees you, nor you it. */
    app_init(&a); a.cursor = 1; ev = (Events){ 0 }; app_press(&a, B_BLUE, t += 500, 42, &ev); assert(a.screen == SCR_PLAY);
    stage(&a.g); put(&a.g, C_STALKER, 8, 5, S_PATROL); int const turn0 = a.g.turn;
    app_press(&a, B_RED, t += 500, 1, &ev); app_press(&a, B_BLUE, t += 500, 1, &ev);
    assert(a.g.lamp_off && a.g.turn == turn0 && a.screen == SCR_PLAY && !game_visible(&a.g, &a.g.c[0]));
    game_do(&a.g, (Action){ A_WAIT, 0, 0 }, &ev); assert(a.g.c[0].state != S_HUNT);
    game_lamp(&a.g); a.g.c[0].x = 8; a.g.c[0].y = 5; game_do(&a.g, (Action){ A_WAIT, 0, 0 }, &ev); assert(a.g.c[0].state == S_HUNT);
    /* Tips: what is new first, the most urgent before the rest, and pointing at it. */
    app_init(&a); ev = (Events){ 0 }; app_press(&a, B_DOWN, t += 500, 1, &ev);
    a.screen = SCR_TITLE; a.cursor = 1; app_press(&a, B_BLUE, t += 500, 42, &ev); assert(a.screen == SCR_PLAY);
    stage(&a.g); memset(a.told, 0, sizeof a.told); memset(a.told_here, 0, sizeof a.told_here); memset(a.told + TIP_ROOM_RULE, TIP_ROOMS, 16); a.msg = NULL; a.tip = 0; a.g.tile[5][7] = T_OIL; a.g.tile[3][5] = T_CRACK; a.g.flag[5][7] |= F_SEEN; a.g.flag[3][5] |= F_SEEN;
    ev = (Events){ 0 }; app_press(&a, B_RIGHT, t += 500, 1, &ev);
    assert(a.msg && strstr(a.msg, "Weak floor") && a.tip_x == 5 && a.tip_y == 3);
    ev = (Events){ 0 }; app_press(&a, B_LEFT, t += 2000, 1, &ev); if (!a.msg) { ev = (Events){ 0 }; app_press(&a, B_LEFT, t += 2000, 1, &ev); }
    assert(a.msg && strstr(a.msg, "Oil") && a.tip_x == 7);
    ev = (Events){ 0 }; app_press(&a, B_RIGHT, t += 2000, 1, &ev); assert(a.msg && (strstr(a.msg, "Oil") || strstr(a.msg, "Weak")));       /* the first room: always up */
    /* The listener: steps bring it, standing still does not, and it strikes only at a sound. */
    {
        static Game l; Events e;
        game_new(&l, &(ShipPlan){ .seed = 5, .danger = 1 }); stage(&l); l.px = 2; l.py = 5; put(&l, C_LISTENER, 9, 5, S_PATROL); look(&l);
#define DO(...) (e = (Events){ 0 }, game_do(&l, (Action){ __VA_ARGS__ }, &e))
        for (int k = 0; k < 3; k++) { DO(A_WAIT, 0, 0); assert(l.c[C_LISTENER].state != S_HUNT); }                    /* in plain sight, and it doesn't know */
        put(&l, C_LISTENER, 6, 5, S_PATROL); DO(A_MOVE, DIR_E, 0); assert(l.c[C_LISTENER].state == S_HUNT);
        for (int k = 0; k < 4; k++) { DO(A_WAIT, 0, 0); assert(!l.c[C_LISTENER].wind); }
        assert(l.c[C_LISTENER].x == 4 && l.hp == l.hp_max);                                                          /* beside you, listening */
        for (int k = 0; k < 12; k++) { DO(A_WAIT, 0, 0); assert(!l.c[C_LISTENER].wind); }
        assert(l.c[C_LISTENER].state == S_PATROL || l.c[C_LISTENER].state == S_ASLEEP);                              /* it gives up */
        put(&l, C_LISTENER, 5, 5, S_PATROL); l.px = 3; l.py = 4; l.room_kind[l.room] = R_CORRIDOR; DO(A_MOVE, DIR_S, 0); DO(A_MOVE, DIR_N, 0); DO(A_MOVE, DIR_S, 0);
        assert(l.c[C_LISTENER].wind || l.c[C_LISTENER].state == S_HUNT);
        put(&l, C_LISTENER, 6, 5, S_PATROL); l.room_kind[l.room] = R_ENGINE; DO(A_MOVE, DIR_N, 0); assert(l.c[C_LISTENER].state != S_HUNT); /* drowned by the engines */
        /* The mimic: a crate in every way until you stand beside it, deaf to noise, and a crate again once it lost you. */
        l.c[C_LISTENER].on = 0; stage(&l); l.px = 2; l.py = 5; l.dir = DIR_E; put(&l, C_MIMIC, 5, 5, S_ASLEEP); look(&l);
        assert(game_disguised(&l.c[C_MIMIC]) && game_mimic_at(&l, 5, 5) && !game_hunted(&l));
        DO(A_WAIT, 0, 0); assert(game_disguised(&l.c[C_MIMIC]));
        DO(A_MOVE, DIR_E, 0); assert(game_disguised(&l.c[C_MIMIC]));
        DO(A_MOVE, DIR_E, 0); assert(!game_disguised(&l.c[C_MIMIC]) && !l.c[C_MIMIC].wind && l.hp == l.hp_max);      /* this turn it only unfolds */
        DO(A_MOVE, DIR_W, 0); assert(l.hp == l.hp_max);                                                              /* time to get away */
        /* Heard before they are seen: the stilts at every step, never when it stands; the lid now and then, only near you. */
        {
            Game h = l;
            int creaks = 0, clicks = 0, moved = 0;
            for (int i = 0; i < C_KINDS; i++) h.c[i].on = 0;
            h.room_kind[h.room] = R_CORRIDOR; h.px = 2; h.py = 5;
            Creature *c = put(&h, C_LISTENER, 8, 5, S_PATROL);
            for (int k = 0; k < 12; k++) {
                int const x = c->x, y = c->y;
                Events q = { 0 };
                h.air = 99;
                game_do(&h, (Action){ A_WAIT, 0, 0 }, &q);
                bool const went = c->x != x || c->y != y;
                int now = 0;
                for (int i = 0; i < q.n; i++) now += q.e[i].type == EV_STILT;
                assert(now <= 1 && (!now || went));
                moved += went; creaks += now;
            }
            assert(moved && creaks);
            c->on = 0;
            for (int far_ = 0; far_ < 2; far_++) {
                h.px = 2; put(&h, C_MIMIC, far_ ? 8 : 5, 5, S_ASLEEP);
                clicks = 0;
                for (int k = 0; k < 12; k++) {
                    Events q = { 0 };
                    h.air = 99;
                    game_do(&h, (Action){ A_WAIT, 0, 0 }, &q);
                    for (int i = 0; i < q.n; i++) clicks += q.e[i].type == EV_CLICK;
                }
                assert(clicks == (far_ ? 0 : 4));
            }
        }
        l.c[C_MIMIC].state = S_ASLEEP; l.px = (uint8_t)(l.c[C_MIMIC].x - 1); l.py = l.c[C_MIMIC].y; l.dir = DIR_E; look(&l); assert(game_act(&l) == ACT_SEARCH);
        DO(A_ACT, 0, 0); assert(!game_disguised(&l.c[C_MIMIC]) && l.hp == l.hp_max);
#undef DO
        /* A run saved by the version before, with four creatures, goes on. */
        static uint8_t now[SAVE_MAX], then[SAVE_MAX]; static Game back2;
        game_new(&l, &(ShipPlan){ .seed = 77, .danger = 2 }); l.c[C_LISTENER].on = l.c[C_MIMIC].on = 0; memset(&l.c[C_LISTENER], 0, 2 * sizeof(Creature)); l.killer = C_KINDS + 1;
        size_t const full = game_save(&l, now), head = 8 + 43 + PACK + 4 * sizeof(Creature), less = 2 * sizeof(Creature);
        memcpy(then, now, head); memcpy(then + head, now + head + less, full - head - less); then[0] = 7; then[18] = 5;
        uint32_t h = 2166136261U; for (size_t k = 8; k < full - less; k++) h = (h ^ then[k]) * 16777619U;
        for (int k = 0; k < 4; k++) then[4 + k] = (uint8_t)(h >> 8 * k);
        assert(game_load(&back2, then, full - less) && !memcmp(&back2, &l, sizeof l));
        then[200] ^= 1; assert(!game_load(&back2, then, full - less));
    }
    /* A tip outlives a hasty step, comes once in each room, and stops after TIP_ROOMS rooms. */
    for (int k = 0; k < TIP_ROOMS + 1; k++) {
        a.g.room_kind[a.g.room] = R_CORRIDOR; stage(&a.g); memset(a.told + TIP_ROOM_RULE, TIP_ROOMS, 16); memset(a.told_here, 0, sizeof a.told_here); memset(a.first_here, 0, sizeof a.first_here);
        if (!k) memset(a.told, 0, 32);
        a.msg = NULL; a.tip = 0; a.g.tile[3][5] = T_CRACK; a.g.flag[3][5] |= F_SEEN;
        ev = (Events){ 0 }; app_press(&a, B_RIGHT, t += 2000, 1, &ev); assert(!!a.msg == (k < TIP_ROOMS));
        if (!a.msg) break;
        ev = (Events){ 0 }; app_press(&a, B_LEFT, t += 200, 1, &ev); assert(a.msg && a.tip && strstr(a.msg, "Weak floor"));
        for (int i = 0; i < 4; i++) {           /* in the very first room it stays while you are near, later it goes */
            ev = (Events){ 0 }; app_press(&a, i & 1 ? B_LEFT : B_RIGHT, t += 1600, 1, &ev);
            assert(k ? !a.msg || !strstr(a.msg, "Weak floor") : a.msg && strstr(a.msg, "Weak floor") && a.tip_x == 5);
        }
        if (k) continue;
        app_press(&a, B_RED, t += 500, 1, &ev); assert(a.screen == SCR_PACK && !a.msg);
        app_press(&a, B_RED, t += 500, 1, &ev);
        a.g.px = 9; a.g.py = 9; ev = (Events){ 0 }; app_press(&a, B_LEFT, t += 2000, 1, &ev); assert(!a.msg || !strstr(a.msg, "Weak floor"));
    }
    puts("menus, voyage, sensors and touch ok");
}

int main(void)
{
    rules();
    bands();
    graphs(450);
    ships(450);
    /* Solving a lock opens the way to the core, wherever its door is, on every kind of ship. */
    for (int s = 0; s < 180; s++) {
        static Game l; Events e = { 0 };
        game_new(&l, &(ShipPlan){ .seed = (uint32_t)s * 7919U + 11U, .kind = (uint8_t)(s % K_COUNT), .danger = 1, .lock = (uint8_t)(s % L_COUNT), .wreck = (uint8_t)(s / 3 % 5) });
        for (int i = 0; i < C_KINDS; i++) l.c[i].on = 0;
        int cx = 0, cy = 0, sx = l.px, sy = l.py;
        for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) if (l.tile[y][x] == T_PART) { cx = x; cy = y; }
#define WAY(HOW) (AT(path_to(&l, cx, cy, HOW), sx, sy) != FAR)
        assert(!WAY(P_SHUT | P_JAM));
        for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) {
            int const q = l.tile[y][x];
            if (q == T_WEIGHT) l.tile[y][x] = T_WEIGHT_BOX;
            if (q == T_CARD) l.keycard = 1;
            for (int k = 0; q == T_BREAKER && k < 4; k++) {
                int const nx = x - DX[k], ny = y - DY[k];
                if (nx < 0 || ny < 0 || nx >= WORLD || ny >= WORLD || !walkable(l.tile[ny][nx])) continue;
                l.px = (uint8_t)nx; l.py = (uint8_t)ny; l.dir = (uint8_t)k; l.room = (uint8_t)room_of(nx, ny); game_do(&l, (Action){ A_ACT, 0, 0 }, &e); break;
            }
        }
        l.outcome = G_PLAY; game_do(&l, (Action){ A_WAIT, 0, 0 }, &e);
        assert(WAY(P_SHUT | P_JAM | (l.keycard ? P_LOCK : 0)));
#undef WAY
    }
    arrow_leads_round(200);
    for (uint32_t seed = 1; seed < 60; seed++) {        /* no arrows: the same ship with more air, until they are switched on */
        static Game with, without;
        ShipPlan p = { .seed = seed, .danger = 1, .gear = seed & 1 ? 1U << U_AIR : 0 };
        game_new(&with, &p);
        p.no_guide = 1;
        game_new(&without, &p);
        assert(without.air > with.air + 80 && !memcmp(with.tile, without.tile, sizeof with.tile));
        int const more = without.air;
        game_guided(&without);
        int const less = without.air;
        assert(less < more && less >= with.air - 80 && less <= with.air + 1);
        game_guided(&without);                          /* only once */
        assert(without.air == less);
        game_guided(&with);
        assert(with.air < more);
    }
    follow_the_arrow(150);
    wrecks(450);
    variety();
    chaos(120);
    app();
    return 0;
}
