/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Players that see only what the screen shows, sailing whole voyages through the real menus. They find
 * broken ships and one-trick strategies, not fun. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "internal.h"

typedef enum { WALKER, RUNNER, TRAPPER, SNEAK, KINDS } Kind;       /* ignores them; runs for doors; also uses devices */
static const char *const NAME[KINDS] = { "walker", "runner", "trapper", "sneak" };
#define MV(d) ((Action){ A_MOVE, (uint8_t)(d), 0 })
#define NONE ((Action){ A_NONE, 0, 0 })

/* What it knows of the ship: all of it; what it has seen, and the arrow; only what it has seen. */
enum { EYES_ALL, EYES_ARROW, EYES_NONE };
static int s_eyes;
static int s_side = -1;     /* where the arrow points: a side of this room, or -1: it is in here, at */
static int s_ax, s_ay;
static Goal s_goal;
static int s_tx, s_ty;      /* the unopened door it is on its way to */

static bool s_slip;         /* this turn it does not notice the danger, as people do */

static bool hot(const Game *g, int x, int y)        /* about to be struck, scalded or shocked */
{
    if (s_slip) return false;
    if (game_hazard(g, x, y) == 2 || (g->tile[y][x] == T_PLATE && g->live[g->room])) return true;
    for (int i = 0; i < C_KINDS; i++) {
        const Creature *c = &g->c[i];
        if (!c->on || !c->wind || !game_visible(g, c)) continue;
        for (int k = 1; k <= c->wind; k++) if (c->x + DX[c->dir] * k == x && c->y + DY[c->dir] * k == y) return true;
    }
    return false;
}

static const Creature *foe(const Game *g, int x, int y)
{
    for (int i = 0; i < C_KINDS; i++) if (game_visible(g, &g->c[i]) && !game_disguised(&g->c[i]) && !g->c[i].stun && g->c[i].x == x && g->c[i].y == y) return &g->c[i];
    return NULL;
}

static bool open_to(const Game *g, int x, int y) { return step_cost(g, x, y, P_SHUT | P_LOCK) && !foe(g, x, y); }

static Action towards(const Game *g, int x, int y, int how)
{
    const uint16_t *d = path_to(g, x, y, how);
    int best = FAR, dir = -1;
    for (int k = 0; k < 4; k++) {
        int const nx = g->px + DX[k], ny = g->py + DY[k];
        if (nx == x && ny == y) { dir = k; break; }
        int const c = step_cost(g, nx, ny, how);
        if (c && !hot(g, nx, ny) && !foe(g, nx, ny) && (s_slip || game_hazard(g, nx, ny) < 1 || game_hazard(g, g->px, g->py)) && AT(d, nx, ny) != FAR && AT(d, nx, ny) + c < best) { best = AT(d, nx, ny) + c; dir = k; }
    }
    if (dir < 0) return NONE;
    int const t = g->tile[g->py + DY[dir]][g->px + DX[dir]];
    if (g->dir == dir && !walkable(t) && t != T_VOID && t != T_DOOR_SHUT && t != T_DOOR_BOLTED && t != T_BOX && t != T_BARREL) return (Action){ A_ACT, 0, 0 };
    return MV(dir);
}

/* The box that lies in line with the plate: get behind it and push. */
static Action push_box(const Game *g, int wx, int wy)
{
    for (int d = 0; d < 4; d++) {
        for (int k = 1; k < 8; k++) {
            int const x = wx + DX[d] * k, y = wy + DY[d] * k;
            if (x < 1 || y < 1 || x >= WORLD - 1 || y >= WORLD - 1) break;
            int const t = g->tile[y][x];
            if (t == T_BOX || t == T_BARREL) {
                int const bx = x + DX[d], by = y + DY[d];
                if (g->px == bx && g->py == by) return MV((d + 2) & 3);
                if (!walkable(g->tile[by][bx])) break;
                if (AT(path_to(g, bx, by, P_SHUT), g->px, g->py) == FAR) break;
                return towards(g, bx, by, P_SHUT);
            }
            if (t != T_FLOOR && t != T_PLATE) break;
        }
    }
    return NONE;
}

static Action weigh_down(const Game *g, int wx, int wy)
{
    Action const push = push_box(g, wx, wy);
    if (push.type) return push;
    for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++)                    /* or break in */
        if (g->tile[y][x] == T_DOOR_LOCKED) return towards(g, x, y, P_SHUT);
    return NONE;
}

/* A box here that would plug a hole and make the way much shorter. */
static Action bridge_gap(const Game *g, int gx, int gy)
{
    for (int y = room_y(g->room) + 1; y < room_y(g->room) + ROOM - 1; y++)
        for (int x = room_x(g->room) + 1; x < room_x(g->room) + ROOM - 1; x++) {
            if (g->tile[y][x] != T_BOX) continue;
            for (int d = 0, ex, ey; d < 4; d++) {
                int const bx = x - DX[d], by = y - DY[d];
                if (!push_end(g, x, y, d, &ex, &ey) || g->tile[ey][ex] != T_HOLE) continue;
                static Game filled;
                filled = *g;
                filled.tile[ey][ex] = T_FLOOR;
                filled.tile[y][x] = T_FLOOR;
                if (AT(path_to(&filled, gx, gy, P_SHUT | P_LOCK), g->px, g->py) + 5 >= AT(path_to(g, gx, gy, P_SHUT | P_LOCK), g->px, g->py)) continue;
                if (g->px == bx && g->py == by) return MV(d);
                if (walkable(g->tile[by][bx]) && AT(path_to(g, bx, by, P_SHUT), g->px, g->py) != FAR) return towards(g, bx, by, P_SHUT);
            }
        }
    return NONE;
}

/* The ship as remembered: everything never seen is void. Consoles are not read. */
static const Game *remembered(const Game *g)
{
    static Game m;
    m = *g;
    for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) {
        if (g->flag[y][x] & F_SEEN) continue;
        m.tile[y][x] = T_VOID;
        m.data[y][x] = m.fire[y][x] = m.steam[y][x] = 0;
    }
    return &m;
}

static int steps_to(const Game *m, int x, int y, int how) { return AT(path_to(m, x, y, how), m->px, m->py); }

static bool unopened(const Game *m, int x, int y)      /* a door with nothing known behind it */
{
    if (!is_door(m->tile[y][x]) || m->tile[y][x] == T_DOOR_SEALED) return false;
    for (int k = 0; k < 4; k++) {
        int const nx = x + DX[k], ny = y + DY[k];
        if (nx >= 0 && ny >= 0 && nx < WORLD && ny < WORLD && !(m->flag[ny][nx] & F_SEEN)) return true;
    }
    return false;
}

static bool nearest(const Game *m, int tile, int how, int *gx, int *gy)
{
    int best = FAR;
    for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) {
        if (m->tile[y][x] != tile) continue;
        int const d = steps_to(m, x, y, how);
        if (d < best) { best = d; *gx = x; *gy = y; }
    }
    return best != FAR;
}

/* game_goal() for somebody who has to find the way: what is in sight or remembered, else the arrow, else the
 * nearest door not tried yet. */
static Goal seek(const Game *m, int *gx, int *gy, int *side)
{
    int const how = P_SHUT | P_JAM | P_CAREFUL | (m->lock == L_CARD && m->keycard ? P_LOCK : 0);
    bool live = false;
    *side = -1;
    if (s_eyes == EYES_ARROW && !m->lamp_off && s_side >= 0 && door_of(m, m->room, s_side, gx, gy)) {
        *side = s_side;
        if (m->px == *gx && m->py == *gy) { *gx += DX[s_side]; *gy += DY[s_side]; }
        return m->part ? GOAL_EXIT : GOAL_PART;
    }
    if (s_eyes == EYES_ARROW && !m->lamp_off && s_side < 0 && in_room(m->room, s_ax, s_ay) && steps_to(m, s_ax, s_ay, how) != FAR) {
        *gx = s_ax; *gy = s_ay;
        return s_goal;
    }
    if (m->part) { if (nearest(m, T_AIRLOCK, how, gx, gy)) return GOAL_EXIT; }
    else {
        for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) live |= m->tile[y][x] == T_CABLE && m->data[y][x] == CABLE_STEADY;
        if (live && nearest(m, T_FUSE, how, gx, gy)) return GOAL_FUSE;
        if (nearest(m, T_PART, how, gx, gy)) return GOAL_PART;
        if (nearest(m, T_CARD, how, gx, gy)) return GOAL_CARD;
        if (nearest(m, T_BREAKER, how, gx, gy)) return GOAL_BREAKER;
        if (nearest(m, T_WEIGHT, how, gx, gy) && push_box(m, *gx, *gy).type) return GOAL_WEIGHT;
    }
    if (!(m->px == s_tx && m->py == s_ty) && unopened(m, s_tx, s_ty) && steps_to(m, s_tx, s_ty, how) != FAR) { *gx = s_tx; *gy = s_ty; return GOAL_CARD; }
    int best = FAR;
    for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) {
        if (!unopened(m, x, y)) continue;
        int const d = steps_to(m, x, y, how);
        if (d < best) { best = d; *gx = x; *gy = y; }
    }
    if (best != FAR) {
        s_tx = *gx; s_ty = *gy;
        if (m->px == *gx && m->py == *gy)               /* standing in it: through */
            for (int k = 0; k < 4; k++) if (!(m->flag[m->py + DY[k]][m->px + DX[k]] & F_SEEN)) { *gx += DX[k]; *gy += DY[k]; break; }
        return GOAL_CARD;
    }
    if (nearest(m, T_DOOR_LOCKED, P_SHUT | P_JAM, gx, gy)) return GOAL_CARD;        /* nothing left to look at: break in */
    *gx = m->px; *gy = m->py;
    return GOAL_CARD;
}

static int s_away;          /* turns to leave the doors just slammed alone */

static Action think(const Game *g, Kind kind)
{
    int const unlock = g->lock == L_CARD && g->keycard ? P_LOCK : 0;         /* they solve the lock, they don't break it */
    int gx, gy, side, open = P_SHUT | unlock;
    Goal const goal = s_eyes == EYES_ALL ? game_goal(g, &gx, &gy, &side) : seek(g, &gx, &gy, &side);
    if (game_hunted(g)) s_away = 10;
    else if (s_away) { s_away--; if (kind != WALKER && AT(path_to(g, gx, gy, unlock), g->px, g->py) != FAR) open = unlock; }
    const Creature *near = NULL;
    int dist = 99;
    for (int i = 0; i < C_KINDS; i++) {
        const Creature *c = &g->c[i];
        if (!game_visible(g, c) || c->state != S_HUNT) continue;
        int const s = abs(c->x - g->px) + abs(c->y - g->py);
        if (s < dist) { dist = s; near = c; }
    }
    if (g->hidden) return MV((g->dir + 2) & 3);
    if (hot(g, g->px, g->py)) {
        int best = -1, dir = -1;
        for (int k = 0; k < 4; k++) {
            int const x = g->px + DX[k], y = g->py + DY[k];
            if (!open_to(g, x, y) || hot(g, x, y)) continue;
            int s = 0;
            for (int e = 0; e < 4; e++) s += open_to(g, x + DX[e], y + DY[e]);
            if (s > best) { best = s; dir = k; }
        }
        if (dir >= 0) return MV(dir);
    }
    for (int i = 0; i < g->slots; i++) {
        if (g->pack[i] == IT_MEDKIT && g->hp < g->hp_max && dist > 3) return (Action){ A_USE, 0, (uint8_t)i };
        if (g->pack[i] == IT_AIR && g->air < 40) return (Action){ A_USE, 0, (uint8_t)i };
    }
    if (kind == TRAPPER) {
        /* Anything I face, or could face by turning, that would hit one of them and not me. */
        for (int k = 0; k < 4; k++) {
            static Game look_there;
            look_there = *g;
            look_there.dir = (uint8_t)k;
            uint8_t x[PREVIEW_MAX], y[PREVIEW_MAX];
            Act const act = game_act(&look_there);
            const Creature *c = foe(g, g->px + DX[k], g->py + DY[k]);
            bool hit = (act == ACT_SHUT || act == ACT_BATON) && c, me = false;
            int const n = act == ACT_VALVE || act == ACT_SWITCH_ON ? game_preview(&look_there, x, y) : 0;
            for (int i = 0; i < n; i++) { hit |= foe(g, x[i], y[i]) != NULL; me |= x[i] == g->px && y[i] == g->py; }
            if (hit && !me) return g->dir == k ? (Action){ A_ACT, 0, 0 } : MV(k);
        }
        for (int i = 0; near && dist >= 3 && i < g->slots; i++)     /* a mine between us */
            if (g->pack[i] == IT_MINE)
                for (int k = 0; k < 4; k++)
                    if (g->tile[g->py + DY[k]][g->px + DX[k]] == T_FLOOR && abs(near->x - g->px - DX[k]) + abs(near->y - g->py - DY[k]) < dist)
                        return (Action){ A_USE, (uint8_t)k, (uint8_t)i };
        for (int d = 0; near && g->rounds && d < 4; d++)            /* a shot, best of all at a barrel */
            for (int k = 1; k < 6; k++) {
                int const x = g->px + DX[d] * k, y = g->py + DY[d] * k;
                if (!in_room(g->room, x, y) || opaque(g->tile[y][x])) break;
                if (g->tile[y][x] == T_BARREL && k > 1 && abs(near->x - x) < 2 && abs(near->y - y) < 2) return (Action){ A_SHOOT, (uint8_t)d, 0 };
                if (foe(g, x, y) && k < 3 && g->hp == 1) return (Action){ A_SHOOT, (uint8_t)d, 0 };
            }
    }
    if (kind == TRAPPER && near && dist > 2) {              /* a barrel or switch close by: get ready there */
        for (int y = room_y(g->room) + 1; y < room_y(g->room) + ROOM - 1; y++)
            for (int x = room_x(g->room) + 1; x < room_x(g->room) + ROOM - 1; x++) {
                int const t = g->tile[y][x];
                if (!((t == T_VALVE && !(g->flag[y][x] & F_OPEN)) || (t == T_SWITCH && !g->data[y][x]))) continue;
                if (abs(x - g->px) + abs(y - g->py) > 1 && abs(x - g->px) + abs(y - g->py) < dist) return towards(g, x, y, P_SHUT);
            }
    }
    if (kind != WALKER && near) {                           /* the nearest door I reach first */
        if (is_door(g->tile[g->py][g->px]))
            for (int k = 0; k < 4; k++) if (!in_room(g->room, g->px + DX[k], g->py + DY[k])) return MV(k);
        int best = FAR, bx = 0, by = 0;
        for (int d = 0, x, y; d < 4; d++) {
            if (!door_of(g, g->room, d, &x, &y) || !step_cost(g, x, y, P_SHUT | unlock) || (x == g->px && y == g->py)) continue;
            const uint16_t *to = path_to(g, x, y, P_SHUT | unlock);
            int const mine = AT(to, g->px, g->py), its = AT(to, near->x, near->y);
            /* On is better than back: the door towards the goal counts as six steps nearer. */
            if (mine != FAR && mine < its && mine + (d == side ? 0 : 6) < best) { best = mine + (d == side ? 0 : 6); bx = x; by = y; }
        }
        if (best != FAR) { Action const a = towards(g, bx, by, P_SHUT | unlock); if (a.type) return a; }
    }
    int best = 9;
    if (g->air > 120) {                                     /* what shines and is not far out of the way */
        int sx = 0, sy = 0;
        const uint16_t *d = path_to(g, g->px, g->py, P_KNOWN);
        for (int y = room_y(g->room); y < room_y(g->room) + ROOM; y++)
            for (int x = room_x(g->room); x < room_x(g->room) + ROOM; x++) {
                int const t = g->tile[y][x];
                if (!(g->flag[y][x] & F_SEEN) || (t != T_SALVAGE && t != T_CRATE) || (g->flag[y][x] & F_OPEN)) continue;
                int m = FAR;
                if (t == T_SALVAGE) m = AT(d, x, y);
                else for (int k = 0; k < 4; k++) if (AT(d, x + DX[k], y + DY[k]) < m) m = AT(d, x + DX[k], y + DY[k]);
                if (m < best) { best = m; sx = x; sy = y; }
            }
        if (best < 9) { Action const a = towards(g, sx, sy, P_KNOWN); if (a.type) return a; }
    }
    Action const plug = bridge_gap(g, gx, gy);
    if (plug.type) return plug;
    if (goal == GOAL_WEIGHT) return weigh_down(g, gx, gy);
    if (!unlock && goal != GOAL_EXIT && AT(path_to(g, gx, gy, P_SHUT | P_JAM), g->px, g->py) == FAR)       /* no way left to its key: break in */
        for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) if (g->tile[y][x] == T_DOOR_LOCKED) { Action const b = towards(g, x, y, P_SHUT); if (b.type) return b; }
    Action a = towards(g, gx, gy, open);
    if (!a.type) a = towards(g, gx, gy, P_SHUT | unlock);
    if (!a.type) a = towards(g, gx, gy, P_SHUT | unlock | P_JAM);
    return a.type ? a : (Action){ A_WAIT, 0, 0 };            /* let the steam pass */
}

int main(int argc, char **argv)
{
    int const runs = argc > 1 ? atoi(argv[1]) : 100, only = argc > 2 ? atoi(argv[2]) : -1, risky = argc > 3 ? atoi(argv[3]) : 0,
        slips = argc > 4 ? atoi(argv[4]) : 20;          /* in a hundred turns */
    s_eyes = argc > 5 ? atoi(argv[5]) : EYES_ALL;
    static App a;
    for (int kind = 0; kind < KINDS; kind++) {
        if (only >= 0 && kind != only) continue;
        int tried[SHIPS] = { 0 }, won[SHIPS] = { 0 }, trap = 0, caught = 0, air = 0, stuck = 0, turns = 0, ships = 0, seen = 0, hits = 0,
            kills = 0, salvage = 0, left = 0, wins = 0, rooms = 0;
        uint32_t t = 1000, dice = 7;
        for (int s = 0; s < runs; s++) {
            Events ev = { 0 };
            app_init(&a);
            a.asked = 1;                                /* about the arrows */
            a.no_guide = s_eyes == EYES_NONE;
            app_press(&a, B_BLUE, t += 5000, (uint32_t)s * 7919U + 3U, &ev);
            int idle = 0;
            tried[0]++;
            while (a.screen != SCR_TITLE) {
                t += 1500;
                ev = (Events){ 0 };
                if (a.screen == SCR_PLAY) {
                    dice = dice * 1664525U + 1013904223U;
                    s_slip = (int)((dice >> 16) % 100) < slips;
                    /* the sneak: lamp off with something about, and otherwise a walker */
                    if (kind == SNEAK) {
                        uint8_t bars[4];
                        bool about = game_tracker(&a.g, bars) > 0;
                        for (int i = 0; i < C_KINDS; i++) about |= game_visible(&a.g, &a.g.c[i]);
                        if (about != a.g.lamp_off) game_lamp(&a.g);
                    }
                    if (s_eyes == EYES_ARROW) s_goal = game_goal(&a.g, &s_ax, &s_ay, &s_side);
                    Action act = think(s_eyes == EYES_ALL ? &a.g : remembered(&a.g), kind == SNEAK ? WALKER : (Kind)kind);
                    s_slip = false;
                    if (!act.type) act = (Action){ A_WAIT, 0, 0 };
                    if (idle > 6) act = dice >> 29 ? MV(dice >> 27 & 3) : (Action){ A_ACT, 0, 0 };
                    int const was = a.g.turn;
                    if (act.type == A_MOVE) app_press(&a, (Button)act.dir, t, 1, &ev);
                    else if (act.type == A_ACT && game_act(&a.g) != ACT_TERMINAL) app_press(&a, B_BLUE, t, 1, &ev);
                    else if (act.type != A_ACT) {
                        game_do(&a.g, act, &ev);
                        if (a.g.outcome != G_PLAY) { a.has_game = 0; a.screen = SCR_END; }     /* the app did not see this one */
                    }
                    if (a.screen == SCR_CONSOLE) app_press(&a, B_RED, t, 1, &ev);
                    idle = a.g.turn == was ? idle + 1 : 0;
                    for (int i = 0; i < ev.n; i++) {
                        seen += ev.e[i].type == EV_NOTICE;
                        hits += ev.e[i].type == EV_HIT;
                        kills += ev.e[i].type == EV_KILL;
                    }
                    if (idle > 80 || a.g.turn > 900) { stuck++; break; }
                } else if (a.screen == SCR_END) {
                    ships++;
                    turns += a.g.turn;
                    salvage += a.g.salvage;
                    for (int i = 0; i < ROOMS; i++) rooms += a.g.room_kind[i] && a.g.flag[room_y(i) + 1][room_x(i) + 1] & F_SEEN;
                    if (a.g.outcome == G_WON) { left += a.g.air; wins++; }
                    if (a.g.outcome == G_WON) won[a.v.ship]++;
                    else if (a.g.outcome == G_DEAD_AIR) air++;
                    else if (a.g.killer < C_KINDS) caught++;
                    else trap++;
                    if (a.has_game != 2) break;
                    app_press(&a, B_BLUE, t, 1, &ev);
                } else if (a.screen == SCR_SHOP) {
                    MenuLine m[MENU_MAX];
                    app_menu(&a, m);
                    a.cursor = m[3].on ? 3 : m[0].on ? 0 : m[1].on ? 1 : m[2].on ? 2 : 4;
                    app_press(&a, B_BLUE, t, 1, &ev);
                } else if (a.screen == SCR_ROUTE) {
                    a.cursor = (uint8_t)risky;
                    app_press(&a, B_BLUE, t, 1, &ev);
                    tried[a.v.ship]++;
                } else {
                    app_press(&a, B_RED, t, 1, &ev);
                }
            }
        }
        printf("%s %-8s ship won %%", (const char *[]){ "knows", "arrow", "blind" }[s_eyes], NAME[kind]);
        for (int i = 0; i < SHIPS; i++) printf(" %3d", tried[i] ? won[i] * 100 / tried[i] : 0);
        printf(" | home %2d%% | a ship: %3d turns, seen %.1f, hit %.1f, kills %.2f, salvage %d | ends: caught %d air %d trap %d stuck %d | rooms %.1f, air left %d\n",
               won[SHIPS - 1] * 100 / runs, turns / (ships ? ships : 1), (double)seen / ships, (double)hits / ships, (double)kills / ships,
               salvage / (ships ? ships : 1), caught, air, trap, stuck, (double)rooms / (ships ? ships : 1), left / (wins ? wins : 1));
    }
    return 0;
}
