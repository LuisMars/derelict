/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdlib.h>
#include <string.h>
#include "internal.h"

enum { PLUGGED = T_COUNT };     /* data of a box or barrel: it stands on floor with a plug in it */

void power_cut(Game *g);

uint32_t rnd(Game *g, uint32_t n)       /* xorshift32; the slight bias does not matter here */
{
    g->rng ^= g->rng << 13;
    g->rng ^= g->rng >> 17;
    g->rng ^= g->rng << 5;
    return n ? (g->rng >> 4) % n : 0;
}

static void emit_at(Events *ev, int type, int a, int x, int y, int dir)
{
    if (ev->n < EVENTS_MAX) ev->e[ev->n++] = (Event){ (uint8_t)type, (uint8_t)a, (uint8_t)x, (uint8_t)y, (uint8_t)dir };
}
static void emit(Events *ev, int type, int a) { emit_at(ev, type, a, 0, 0, 0); }
static void say(Events *ev, const char *s) { ev->msg = s; }

/* ------------------------------------------------------------ names */

#define NAME(N, i, n) ((i) >= 0 && (i) < (n) && (N)[i] ? (N)[i] : "")
const char *room_name(int k)
{
    static const char *const N[R_KINDS] = { "", "AIRLOCK", "CORRIDOR", "MEDBAY", "QUARTERS", "CARGO", "ENGINE", "LAB",
                                            "BRIDGE", "GALLEY", "CRYO", "CORE" };
    return NAME(N, k, R_KINDS);
}
const char *item_name(int i)
{
    static const char *const N[IT_COUNT] = { "Empty", "Air canister", "Medkit", "Noisemaker", "Round", "Keycard",
                                             "Drive core", "Mine", "Salvage" };
    return NAME(N, i, IT_COUNT);
}
const char *tile_name(int t)
{
    static const char *const N[T_COUNT] = {
        "", "Floor", "Wall", "Open door", "Shut door", "Broken door", "The core door: locked",
        "Jammed door: can be forced", "Sealed door: no power", "Crate: loot, but noisy", "Empty crate",
        "Locker: a place to hide", "Terminal: runs the ship", "Vent: crawlers use it", "Machine", "Table",
        "Airlock: the way out", "The drive core", "Empty stand", "The keycard", "Steam valve: scalds a line",
        "Switch: powers the plates", "Floor plate: shocks when on", "Barrel: push it, blow it up", "Box: push it",
        "Breach lever: opens the room to space", "Breaker: throw it", "Breaker: thrown",
        "Pressure plate: needs a weight", "Pressure plate: held down", "Pressure plate: held down", "Salvage",
        "Your mine", "Bolted door", "Leaking pipe: blows in a rhythm", "Loose cable: water carries it", "Water: carries current",
        "Oil: burns", "Cracked floor: holds once", "A hole: open to the stars", "Fuse: kills the live cables",
        "Cracked wall: a blast would open it" };
    return NAME(N, t, T_COUNT);
}
const char *gear_name(int u)
{
    static const char *const N[U_COUNT] = { "Remote key", "Mag gloves", "Bright torch", "Rebreather", "Shock baton",
        "Still heart", "Crowbar", "Power cell", "Big pack", "Blast noise", "Pressure suit", "Plating" };
    return NAME(N, u, U_COUNT);
}
const char *gear_text(int u)
{
    static const char *const N[U_COUNT] = { "Work doors from five tiles away.", "Pull boxes and barrels.",
        "See further in the dark.", "80 more air on every ship.", "Stun what you face. Recharges.",
        "Lockers are never searched.", "Force doors at once, quietly.", "Two more console power.",
        "Two more pack slots.", "Noisemakers explode.", "Airless rooms cost no extra.", "One more heart." };
    return NAME(N, u, U_COUNT);
}
const char *ship_name(int k)
{
    static const char *const N[K_COUNT] = { "Freighter", "Tanker", "Liner", "Warship", "Dark hulk" };
    return NAME(N, k, K_COUNT);
}

/* ------------------------------------------------------------ who is where */

static int dist2(int x0, int y0, int x1, int y1) { return (x0 - x1) * (x0 - x1) + (y0 - y1) * (y0 - y1); }
static int steps(int x0, int y0, int x1, int y1)
{
    return (x0 > x1 ? x0 - x1 : x1 - x0) + (y0 > y1 ? y0 - y1 : y1 - y0);
}
static bool inside(int x, int y) { return x >= 0 && y >= 0 && x < WORLD && y < WORLD; }

static Creature *at(const Game *g, int x, int y)
{
    for (int i = 0; i < C_KINDS; i++) {
        const Creature *c = &g->c[i];
        if (c->on && !c->vent && c->x == x && c->y == y) return (Creature *)c;
    }
    return NULL;
}

static bool share_room(int x0, int y0, int x1, int y1)
{
    for (int r = 0; r < ROOMS; r++) if (in_room(r, x0, y0) && in_room(r, x1, y1)) return true;
    return false;
}

bool game_dark(const Game *g) { return g->lamp_off || g->room_kind[g->room] == R_CORE; }

bool game_in_beam(const Game *g, int x, int y)
{
    int const dx = x - g->px, dy = y - g->py, along = dx * DX[g->dir] + dy * DY[g->dir], across = dx * DY[g->dir] + dy * DX[g->dir];
    return !game_dark(g) && !g->hidden && in_room(g->room, x, y) && along > 0 && across <= along && -across <= along && (g->flag[y][x] & F_VIS);
}

const char *game_room_rule(int kind)
{
    switch (kind) {
        case R_MEDBAY:   return "Medbay. Lights on: no dark to hide in.";
        case R_QUARTERS: return "Quarters. Hide here even if seen.";
        case R_CARGO:    return "Cargo. No gravity: what you push slides.";
        case R_ENGINE:   return "Engine room. Too loud to hear a thing.";
        case R_LAB:      return "Lab. The floor can be made live.";
        case R_BRIDGE:   return "Bridge. Shots break the windows.";
        case R_GALLEY:   return "Galley. Gas! One spark burns it all.";
        case R_CRYO:     return "Cryo. They slow down. Air goes faster.";
        case R_CORE:     return "The core. Your lamp fails here.";
        default:         return NULL;
    }
}

static bool room_burns(const Game *g, int r);
static bool sees(const Game *g, const Creature *c)
{
    if (g->hidden || c->vent || c->stun || c->state == S_ASLEEP || c->kind == C_LISTENER) return false;
    if (g->steam[c->y][c->x] || g->steam[g->py][g->px]) return false;
    if (dist2(c->x, c->y, g->px, g->py) > (game_dark(g) && !room_burns(g, g->room) ? 5 : SEE_DARK2) && !(g->flag[g->py][g->px] & F_LIT)) return false;
    return share_room(c->x, c->y, g->px, g->py) && line_clear(g, c->x, c->y, g->px, g->py);
}

bool game_visible(const Game *g, const Creature *c)
{
    return c->on && !c->vent && in_room(g->room, c->x, c->y) && (g->flag[c->y][c->x] & F_VIS);
}
bool game_disguised(const Creature *c) { return c->on && c->kind == C_MIMIC && c->state == S_ASLEEP; }
const Creature *game_mimic_at(const Game *g, int x, int y)
{
    const Creature *c = &g->c[C_MIMIC];
    return game_disguised(c) && c->x == x && c->y == y ? c : NULL;
}
bool game_blip(const Game *g, const Creature *c)
{
    return c->on && !c->vent && c->moved && in_room(g->room, c->x, c->y) && !(g->flag[c->y][c->x] & F_VIS);
}
bool game_hunted(const Game *g)
{
    for (int i = 0; i < C_KINDS; i++) if (g->c[i].on && g->c[i].state == S_HUNT) return true;
    return false;
}

static int creature_room(const Creature *c) { return room_of(c->x, c->y); }

int game_tracker(const Game *g, uint8_t bars[4])
{
    uint8_t dist[ROOMS], first[ROOMS];
    int most = 0;

    memset(bars, 0, 4);
    if (g->lamp_off || g->room_kind[g->room] == R_ENGINE) return 0;     /* no power, or nothing to hear over the engines */
    room_dist(g, g->room, 0, dist, first);
    for (int i = 0; i < C_KINDS; i++) {
        const Creature *c = &g->c[i];
        if (!c->on || !c->moved) continue;
        if (in_room(g->room, c->x, c->y) && !c->vent) { most = 3; continue; }
        int const r = creature_room(c), n = dist[r];
        if (n < 1 || n > TRACK_ROOMS) continue;
        int const b = TRACK_ROOMS + 1 - n;
        if (b > bars[first[r]]) bars[first[r]] = (uint8_t)b;
        if (b > most) most = b;
    }
    return most;
}

/* Rooms between a creature and the player, for what is heard. */
static int hear_dist(const Game *g, const Creature *c)
{
    uint8_t dist[ROOMS], first[ROOMS];
    if (in_room(g->room, c->x, c->y)) return 0;
    room_dist(g, g->room, 0, dist, first);
    return dist[creature_room(c)];
}

static bool find_near(const Game *g, int tile, int *fx, int *fy)
{
    int best = 9999;
    for (int y = 0; y < WORLD; y++)
        for (int x = 0; x < WORLD; x++)
            if (g->tile[y][x] == tile && steps(x, y, g->px, g->py) < best) { best = steps(x, y, g->px, g->py); *fx = x; *fy = y; }
    return best != 9999;
}

/* ------------------------------------------------------------ noise */

static void investigate(Creature *c, int x, int y, int level)
{
    c->state = S_INVESTIGATE;
    c->tx = (uint8_t)x;
    c->ty = (uint8_t)y;
    c->level = (uint8_t)level;
    c->search = SEARCH;
    c->checked = 0;
}

/* level 1: this room. 2: two rooms, shut doors counting double. 3: the ship. */
static void noise(Game *g, int x, int y, int level, bool lure, const Creature *from, Events *ev)
{
    uint8_t dist[ROOMS], first[ROOMS];
    int const here = in_room(g->room, x, y) ? g->room : room_of(x, y);

    if (g->room_kind[here] == R_ENGINE && !lure) return;        /* drowned by the engines; the speakers are not */
    room_dist(g, here, 1, dist, first);
    for (int i = 0; i < C_KINDS; i++) {
        Creature *c = &g->c[i];
        if (!c->on || c == from || game_disguised(c)) continue;         /* a crate doesn't start */
        int const n = in_room(here, c->x, c->y) ? 0 : dist[creature_room(c)];
        if (level < 3 && n > (level == 2 ? 2 : 0)) continue;
        if (c->state == S_ASLEEP) {
            if (level == 1 && dist2(c->x, c->y, x, y) > WAKE2) continue;
            emit_at(ev, EV_WAKE, n, c->x, c->y, 0);
            if (n == 0) say(ev, "Something wakes up.");
        } else if (c->state == S_INVESTIGATE && level < c->level) {
            continue;
        } else if (c->state == S_HUNT && (!lure || sees(g, c))) {
            continue;
        }
        investigate(c, x, y, level);
    }
}

/* ------------------------------------------------------------ harm */

static void hurt(Game *g, int killer, int x, int y, int dir, Events *ev)
{
    if (g->outcome != G_PLAY) return;
    emit_at(ev, EV_HIT, 0, x, y, dir);
    if (g->hidden) {                        /* dragged out, back to where you came from */
        int const ox = g->px - DX[g->dir], oy = g->py - DY[g->dir];
        for (int k = 0; k < 5; k++) {
            int const nx = k == 0 ? ox : g->px + DX[k - 1], ny = k == 0 ? oy : g->py + DY[k - 1];
            if (walkable(g->tile[ny][nx]) && !at(g, nx, ny)) { g->px = (uint8_t)nx; g->py = (uint8_t)ny; g->hidden = 0; break; }
        }
    }
    g->blood[g->py][g->px] = BLOOD;
    if (g->hp > 1) {
        g->hp--;
        say(ev, killer < C_KINDS ? "You are hit! Slip past it. Run!" : killer == C_KINDS + 2 ? "The ship itself is killing you." : "You are caught in it!");
        return;
    }
    g->hp = 0;
    g->outcome = G_DEAD_HIT;
    g->killer = (uint8_t)killer;
    emit_at(ev, EV_DEATH, 0, g->px, g->py, 0);
}

static void ignite(Game *g, int x, int y, Events *ev);
static void spark(Game *g, int r, bool hard, Events *ev);
static void wound(Game *g, Creature *c, int harm, int stun, Events *ev)
{
    if (!c->on || c->vent) return;
    if (c->hp > harm) {
        c->hp = (uint8_t)(c->hp - harm);
        c->wind = 0;
        if (c->stun < stun) c->stun = (uint8_t)stun;
        emit_at(ev, EV_HURT, harm, c->x, c->y, 0);
        investigate(c, c->x, c->y, 1);      /* dazed: it has lost you */
        return;
    }
    c->hp = 0;
    c->on = 0;
    emit_at(ev, EV_KILL, c->kind, c->x, c->y, c->dir);
    say(ev, c->kind == C_STALKER ? "The stalker is dead!" : c->kind == C_CRAWLER ? "The crawler is dead!" : c->kind == C_SHADE ? "The shade is ash!" : c->kind == C_LISTENER ? "The listener is dead!" : c->kind == C_MIMIC ? "The mimic is dead!" : "The sleeper is dead!");
    if (g->tile[c->y][c->x] == T_FLOOR) {
        g->tile[c->y][c->x] = T_SALVAGE;
        g->data[c->y][c->x] = 8;
    } else {
        g->salvage = (uint16_t)(g->salvage + 8);
    }
}

/* A blast in the tiles round x,y. Barrels in it go off as well. */
static void blast(Game *g, int x, int y, int harm, Events *ev)
{
    int const t = g->tile[y][x];
    if (t == T_BARREL) { g->tile[y][x] = T_FLOOR; g->data[y][x] = g->data[y][x] == PLUGGED; }
    if (t == T_WEIGHT_BARREL) g->tile[y][x] = T_WEIGHT;
    emit_at(ev, EV_BLAST, harm, x, y, 0);
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++)
            if (inside(x + dx, y + dy) && g->tile[y + dy][x + dx] == T_OIL && share_room(x, y, x + dx, y + dy)) ignite(g, x + dx, y + dy, ev);
    noise(g, x, y, 3, false, NULL, ev);
    spark(g, room_of(x, y), true, ev);
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            int const nx = x + dx, ny = y + dy;
            if (!inside(nx, ny) || !share_room(x, y, nx, ny)) continue;
            Creature *c = at(g, nx, ny);
            if (c) wound(g, c, harm, 2, ev);
            if (g->px == nx && g->py == ny && !g->hidden) hurt(g, C_KINDS, x, y, 0, ev);
            switch (g->tile[ny][nx]) {
                case T_BARREL: case T_WEIGHT_BARREL: blast(g, nx, ny, 3, ev); break;
                case T_BOX: g->tile[ny][nx] = T_FLOOR; g->data[ny][nx] = g->data[ny][nx] == PLUGGED; break;
                case T_WEIGHT_BOX: g->tile[ny][nx] = T_WEIGHT; break;
                case T_MINE: g->tile[ny][nx] = T_FLOOR; break;
                case T_WEAK_WALL: g->tile[ny][nx] = T_DOOR_BROKEN; break;
                case T_DOOR_OPEN: case T_DOOR_SHUT: case T_DOOR_BOLTED: case T_DOOR_JAMMED: g->tile[ny][nx] = T_DOOR_BROKEN; break;
                default: break;
            }
        }
    }
}

/* A spark in a room: the galley's gas goes up once, all but the tiles beside you; the bridge's windows give way. */
static void spark(Game *g, int r, bool hard, Events *ev)
{
    if (g->room_kind[r] == R_BRIDGE && hard && !g->breach[r]) {
        g->breach[r] = BREACH_IN + 1;
        emit_at(ev, EV_LEVER, 0, room_x(r) + ROOM / 2, room_y(r), 0);
        say(ev, "The windows crack! Get out!");
    }
    if (g->room_kind[r] != R_GALLEY || g->burnt >> r & 1 || g->breach[r] == AIRLESS) return;
    g->burnt |= (uint16_t)(1U << r);
    say(ev, "The gas goes up!");
    for (int y = room_y(r) + 1; y < room_y(r) + ROOM - 1; y++)
        for (int x = room_x(r) + 1; x < room_x(r) + ROOM - 1; x++)
            if (dist2(x, y, g->px, g->py) > 2) ignite(g, x, y, ev);
}

static void ignite(Game *g, int x, int y, Events *ev)
{
    spark(g, room_of(x, y), false, ev);
    if (g->breach[room_of(x, y)] == AIRLESS || g->fire[y][x]) return;       /* nothing burns without air */
    int const t = g->tile[y][x];
    if (t != T_OIL && t != T_FLOOR && t != T_PLATE) return;
    g->fire[y][x] = t == T_OIL ? FIRE_OIL : FIRE_FLOOR;
    emit_at(ev, EV_FIRE, t == T_OIL, x, y, 0);
}

/* The wreck falling apart: leaks, cables, fire and floors that give way. */
static void decay(Game *g, Events *ev)
{
    static uint8_t burnt[WORLD][WORLD];         /* ponytail: static scratch, like path.c */
    for (int y = 0; y < WORLD; y++) {
        for (int x = 0; x < WORLD; x++) {
            burnt[y][x] = g->fire[y][x];
            int const t = g->tile[y][x];
            if (!walkable(t)) continue;
            Creature *c = at(g, x, y);
            bool const me = g->px == x && g->py == y && !g->hidden;
            if (t == T_CRACK) {
                if (g->data[y][x]) {
                    g->tile[y][x] = T_HOLE;
                    g->data[y][x] = 0;
                    emit_at(ev, EV_FALL, c != NULL, x, y, 0);
                    if (c) { wound(g, c, 99, 0, ev); say(ev, "It falls into the dark!"); }
                    if (me) {
                        for (int k = 0; k < 4; k++) {
                            int const nx = x + DX[k], ny = y + DY[k];
                            if (!walkable(g->tile[ny][nx]) || at(g, nx, ny)) continue;
                            g->px = (uint8_t)nx;
                            g->py = (uint8_t)ny;
                            break;
                        }
                        if (g->px == x && g->py == y) g->tile[y][x] = T_FLOOR;      /* nowhere to scramble to: it holds */
                        hurt(g, C_KINDS + 2, x, y, 0, ev);
                    }
                } else if (c || me) {
                    g->data[y][x] = 1;
                    emit_at(ev, EV_CRACK, 0, x, y, 0);
                    if (me && !ev->msg) say(ev, "The floor cracks. Keep moving!");
                }
                continue;
            }
            if (!c && !me && !burnt[y][x]) continue;
            if (game_hazard(g, x, y) < 2 || g->steam[y][x]) continue;       /* steam has had its say already */
            if (t == T_WATER) emit_at(ev, EV_SHOCK, 0, x, y, 0);
            if (c) wound(g, c, 1, t == T_WATER ? 2 : 1, ev);
            if (me) hurt(g, C_KINDS + 2, x, y, 0, ev);
        }
    }
    for (int y = 1; y < WORLD - 1; y++) {
        for (int x = 1; x < WORLD - 1; x++) {
            if (g->tile[y][x] == T_CABLE && !(g->data[y][x] & CABLE_DEAD) && (g->turn + g->data[y][x]) % RHYTHM == 0)
                for (int k = 0; k < 4; k++) if (g->tile[y + DY[k]][x + DX[k]] == T_OIL) ignite(g, x + DX[k], y + DY[k], ev);
            if (!burnt[y][x]) continue;
            for (int k = 0; k < 4; k++) {
                int const nx = x + DX[k], ny = y + DY[k];
                if (g->tile[ny][nx] == T_BARREL || g->tile[ny][nx] == T_WEIGHT_BARREL) blast(g, nx, ny, 3, ev);
                else if (g->tile[ny][nx] == T_OIL && !burnt[ny][nx]) ignite(g, nx, ny, ev);
            }
            if (g->fire[y][x] && !--g->fire[y][x] && g->tile[y][x] == T_OIL) g->tile[y][x] = T_FLOOR;
        }
    }
}

/* What the ship does by itself, after everyone has moved. */
static void hazards(Game *g, Events *ev)
{
    decay(g, ev);
    if (g->outcome != G_PLAY) return;
    for (int i = 0; i < C_KINDS; i++) {
        Creature *c = &g->c[i];
        if (!c->on || c->vent) continue;
        int const r = creature_room(c);
        if (g->tile[c->y][c->x] == T_MINE) {
            g->tile[c->y][c->x] = T_FLOOR;
            emit_at(ev, EV_MINE, 0, c->x, c->y, 0);
            for (int k = 0; k < 4; k++) if (g->tile[c->y + DY[k]][c->x + DX[k]] == T_WEAK_WALL) g->tile[c->y + DY[k]][c->x + DX[k]] = T_DOOR_BROKEN;
            noise(g, c->x, c->y, 2, false, c, ev);
            wound(g, c, 2, 2, ev);
        } else if (g->steam[c->y][c->x]) {
            wound(g, c, 1, 1, ev);
        } else if (g->tile[c->y][c->x] == T_PLATE && g->live[r]) {
            emit_at(ev, EV_SHOCK, 0, c->x, c->y, 0);
            wound(g, c, 1, 2, ev);
        }
    }
    if (g->steam[g->py][g->px] && !g->hidden) hurt(g, C_KINDS, g->px, g->py, 0, ev);
    if (g->tile[g->py][g->px] == T_PLATE && g->live[room_of(g->px, g->py)]) hurt(g, C_KINDS, g->px, g->py, 0, ev);

    for (int y = 0; y < WORLD; y++) {
        for (int x = 0; x < WORLD; x++) {
            int const t = g->tile[y][x];
            if ((t == T_BARREL || t == T_WEIGHT_BARREL)
                && (g->steam[y][x] || (t == T_BARREL && g->data[y][x] == T_PLATE && g->live[room_of(x, y)]))) blast(g, x, y, 3, ev);
            if (t == T_SWITCH && g->data[y][x]) g->data[y][x]--;
            if (g->steam[y][x]) g->steam[y][x]--;
            if (g->blood[y][x]) g->blood[y][x]--;
        }
    }
    for (int r = 0; r < ROOMS; r++) {
        if (g->live[r]) g->live[r]--;
        if (!g->breach[r] || g->breach[r] == AIRLESS || --g->breach[r]) continue;
        g->breach[r] = AIRLESS;
        emit_at(ev, EV_BREACH, r, room_x(r) + 5, room_y(r) + 5, 0);
        say(ev, "The room opens to space.");
        for (int i = 0; i < C_KINDS; i++) {
            Creature *c = &g->c[i];
            if (c->on && !c->vent && in_room(r, c->x, c->y) && !is_door(g->tile[c->y][c->x])) wound(g, c, 99, 0, ev);
        }
        if (in_room(r, g->px, g->py) && !is_door(g->tile[g->py][g->px])) { g->hp = 1; g->hidden = 0; hurt(g, C_KINDS + 1, g->px, g->py, 0, ev); }
        for (int y = room_y(r); y < room_y(r) + ROOM; y++) {
            for (int x = room_x(r); x < room_x(r) + ROOM; x++) {
                int const t = g->tile[y][x];
                if (t == T_BOX || t == T_BARREL) {
                    g->tile[y][x] = g->data[y][x] == T_PLATE ? T_PLATE : T_FLOOR;
                    g->data[y][x] = g->data[y][x] == PLUGGED;
                }
                if (t == T_SALVAGE || t == T_MINE) g->tile[y][x] = T_FLOOR;
                g->fire[y][x] = 0;
                if (t == T_DOOR_OPEN && !at(g, x, y) && !(g->px == x && g->py == y)) g->tile[y][x] = T_DOOR_SHUT;
            }
        }
    }
}

/* The core door, while its lock is a pressure plate. */
/* The door the ship's lock holds: there is one, on the core room or some rooms before it. One the weight holds open counts. */
static bool barred_door(const Game *g, int *dx, int *dy)
{
    for (int y = 0; y < WORLD; y++)
        for (int x = 0; x < WORLD; x++)
            if (g->tile[y][x] == T_DOOR_LOCKED || (g->tile[y][x] == T_DOOR_OPEN && g->data[y][x] == 0x80)) { *dx = x; *dy = y; return true; }
    return false;
}

static void weigh(Game *g, Events *ev)
{
    if (g->lock != L_WEIGHT || g->part) return;             /* with the core in hand it stays as it is */
    bool down = false;
    int wx = 0, wy = 0, x, y;
    for (int ty = 0; ty < WORLD; ty++)
        for (int tx = 0; tx < WORLD; tx++) {
            int const t = g->tile[ty][tx];
            if (t != T_WEIGHT && t != T_WEIGHT_BOX && t != T_WEIGHT_BARREL) continue;
            wx = tx;
            wy = ty;
            down |= t != T_WEIGHT || at(g, tx, ty) || (g->px == tx && g->py == ty);
        }
    if (!barred_door(g, &x, &y)) return;
    if (down && g->tile[y][x] == T_DOOR_LOCKED) {
        g->tile[y][x] = T_DOOR_OPEN;
        g->data[y][x] = 0x80;                               /* held, not unlocked */
        emit_at(ev, EV_WEIGHT, 1, x, y, 0);
        say(ev, "The core door is held open.");
    } else if (!down && g->tile[y][x] == T_DOOR_OPEN && !at(g, x, y) && !(g->px == x && g->py == y)) {
        g->tile[y][x] = T_DOOR_LOCKED;
        if (AT(path_to(g, wx, wy, P_SHUT | P_JAM), g->px, g->py) == FAR) { g->tile[y][x] = T_DOOR_OPEN; return; }     /* never locks you in */
        g->data[y][x] = 0;
        emit_at(ev, EV_WEIGHT, 0, x, y, 0);
    }
}

/* ------------------------------------------------------------ creatures */

static void strike(Game *g, Creature *c, Events *ev)
{
    int const reach = c->wind;
    c->wind = 0;
    for (int k = 1; k <= reach; k++) {
        int const x = c->x + DX[c->dir] * k, y = c->y + DY[c->dir] * k;
        if (!inside(x, y)) break;
        if (g->px == x && g->py == y) {
            hurt(g, c->kind, c->x, c->y, c->dir, ev);
            c->stun = MERCY;
            return;
        }
        if (!walkable(g->tile[y][x]) && g->tile[y][x] != T_TABLE) break;
    }
    c->stun = 1;                            /* off balance for its next action: what a dodge buys you */
    emit_at(ev, EV_MISS, hear_dist(g, c), c->x, c->y, c->dir);
    if (game_visible(g, c)) say(ev, "It misses.");
}

/* Two tiles where you can sidestep. In a doorway or a gap it has no room to swing: one, so step back. */
static void set_reach(Game *g, Creature *c)
{
    c->wind = 1;
    for (int k = 1; k <= 3 && !g->hidden; k += 2) {
        int const x = g->px + DX[(c->dir + k) & 3], y = g->py + DY[(c->dir + k) & 3];
        if (inside(x, y) && walkable(g->tile[y][x]) && !at(g, x, y)) c->wind = 2;
    }
}

static void windup(Game *g, Creature *c, int dir, Events *ev)
{
    c->dir = (uint8_t)dir;
    set_reach(g, c);
    emit_at(ev, EV_WINDUP, 0, c->x, c->y, dir);
    say(ev, g->hidden && g->px == c->x + DX[dir] && g->py == c->y + DY[dir] ? "It is at the locker!" : "It rears back. Get off red!");
}

/* One action towards x,y. False when there is no way. */
static bool walk(Game *g, Creature *c, int x, int y, bool force, Events *ev)
{
    /* A creature minds its step, except when it is after you: then it runs into anything. */
    int const how = (force ? P_BREAK : 0) | (c->kind == C_CRAWLER ? P_VENTS : 0) | (c->state == S_HUNT ? 0 : P_CAREFUL);
    const uint16_t *d = path_to(g, x, y, how);
    int best = FAR, bx = 0, by = 0, bd = -1;

    for (int k = 0; k < 4; k++) {
        int const nx = c->x + DX[k], ny = c->y + DY[k], cost = step_cost(g, nx, ny, how);
        if (!cost || AT(d, nx, ny) == FAR || at(g, nx, ny) || (nx == g->px && ny == g->py)) continue;
        if (c->kind == C_SHADE && g->flag[ny][nx] & F_LIT) continue;
        int const total = AT(d, nx, ny) + cost;
        if (total < best || (total == best && rnd(g, 2))) { best = total; bx = nx; by = ny; bd = k; }
    }
    if (c->kind == C_CRAWLER && g->tile[c->y][c->x] == T_VENT) {
        int const r = room_of(c->x, c->y);
        for (int k = 0; k < 4; k++) {
            int const n = neighbour(r, k);
            if (n < 0 || !g->vent_x[n] || at(g, g->vent_x[n], g->vent_y[n])) continue;
            if (g->vent_x[n] == g->px && g->vent_y[n] == g->py) continue;
            int const there = AT(d, g->vent_x[n], g->vent_y[n]);
            if (there != FAR && there + 1 + VENT_TURNS < best) {
                best = there + 1 + VENT_TURNS; bx = g->vent_x[n]; by = g->vent_y[n]; bd = 4;
            }
        }
    }
    if (bd < 0) return false;
    if (bd == 4) {
        emit_at(ev, EV_VENT, hear_dist(g, c), c->x, c->y, 0);
        if (game_visible(g, c)) say(ev, "It slips into the vent.");
        c->x = (uint8_t)bx;
        c->y = (uint8_t)by;
        c->vent = VENT_TURNS;
        c->moved = 1;
        return true;
    }
    c->dir = (uint8_t)bd;
    if (!walkable(g->tile[by][bx])) {       /* a door in the way */
        int const n = hear_dist(g, c), hits = g->tile[by][bx] == T_DOOR_BOLTED ? 2 * DOOR_HITS : DOOR_HITS;
        /* A shut door is what loses a hunter: it breaks through, then has to look from there. */
        if (c->state == S_HUNT) investigate(c, bx + DX[bd], by + DY[bd], 1);
        emit_at(ev, EV_BREAK, n, bx, by, bd);
        if (++g->data[by][bx] >= hits) {
            g->tile[by][bx] = T_DOOR_BROKEN;
            g->data[by][bx] = 0;
            c->stun = LISTEN;
            if (n <= 1) say(ev, "The door gives way!");
        } else if (n <= 1) {
            say(ev, "Something hits the door.");
        }
        noise(g, bx, by, 2, false, c, ev);
        return true;
    }
    c->x = (uint8_t)bx;
    c->y = (uint8_t)by;
    c->moved = 1;
    return true;
}

/* A tile to stand on near the middle of a room. */
static void middle(const Game *g, int r, uint8_t *x, uint8_t *y)
{
    int best = 999;
    for (int ty = room_y(r) + 1; ty < room_y(r) + ROOM - 1; ty++) {
        for (int tx = room_x(r) + 1; tx < room_x(r) + ROOM - 1; tx++) {
            int const m = dist2(tx, ty, room_x(r) + 5, room_y(r) + 5);
            if (walkable(g->tile[ty][tx]) && m < best) { best = m; *x = (uint8_t)tx; *y = (uint8_t)ty; }
        }
    }
}

static void wander(Game *g, Creature *c)
{
    for (int k = 0, d = (int)rnd(g, 4); k < 4; k++, d = (d + 1) & 3) {
        int const x = c->x + DX[d], y = c->y + DY[d];
        if (!walkable(g->tile[y][x]) || is_door(g->tile[y][x]) || at(g, x, y) || (x == g->px && y == g->py)) continue;
        c->x = (uint8_t)x;
        c->y = (uint8_t)y;
        c->dir = (uint8_t)d;
        c->moved = 1;
        return;
    }
}

/* A mimic that lost you turns into a crate again, once you are not looking and where a crate may stand. */
static void settle(Game *g, Creature *c)
{
    bool fits = g->tile[c->y][c->x] == T_FLOOR && !game_visible(g, c);
    for (int d = 0; d < 4; d++) fits &= !is_door(g->tile[c->y + DY[d]][c->x + DX[d]]);
    if (fits) c->state = S_ASLEEP;
    else wander(g, c);
}

static void patrol(Game *g, Creature *c, Events *ev)
{
    int const lead = g->c[C_STALKER].on ? C_STALKER : g->c[C_LISTENER].on ? C_LISTENER : C_CRAWLER;        /* the one the pacing steers */
    if (c->kind == C_MIMIC) { settle(g, c); return; }
    if (c->kind == C_SLEEPER || !c->loop_n) { c->state = S_ASLEEP; return; }
    for (int tries = 0; tries < c->loop_n; tries++) {
        uint8_t x = c->x, y = c->y;
        int const r = c->loop[c->loop_i];
        middle(g, r, &x, &y);
        if (steps(c->x, c->y, x, y) > 1 && walk(g, c, x, y, false, ev)) return;
        /* There, or no way without breaking a door: the next room of the round. The pacing only
         * ever picks which room that is. */
        c->loop_i = (uint8_t)((c->loop_i + 1) % c->loop_n);
        if (c->kind != lead || (g->tension > 5 && g->tension < 60)) continue;
        uint8_t dist[ROOMS], first[ROOMS];
        room_dist(g, g->room, 0, dist, first);
        int pick = c->loop_i;
        for (int i = 0; i < c->loop_n; i++) {
            int const a = dist[c->loop[i]], b = dist[c->loop[pick]];
            if (g->tension <= 5 ? a < b && rnd(g, 3) : a != 0xFF && a > b) pick = i;
        }
        c->loop_i = (uint8_t)pick;
    }
    wander(g, c);
}

/* The locker a searcher opens: the nearest to what drew it, in that room. */
static bool pick_locker(const Game *g, const Creature *c, int *lx, int *ly)
{
    if (has_gear(g, U_HEART)) return false;
    int const r = in_room(room_of(c->x, c->y), c->tx, c->ty) ? room_of(c->x, c->y) : room_of(c->tx, c->ty);
    int best = 999;
    for (int y = room_y(r) + 1; y < room_y(r) + ROOM - 1; y++) {
        for (int x = room_x(r) + 1; x < room_x(r) + ROOM - 1; x++) {
            int const m = dist2(x, y, c->tx, c->ty);
            if (g->tile[y][x] == T_LOCKER && m < best) { best = m; *lx = x; *ly = y; }
        }
    }
    return best != 999;
}

static int beside(int x0, int y0, int x1, int y1)       /* direction to an adjacent tile, or -1 */
{
    for (int d = 0; d < 4; d++) if (x0 + DX[d] == x1 && y0 + DY[d] == y1) return d;
    return -1;
}

/* Two tiles off in a straight clear line: near enough to leap. Walking away in line is not enough then. */
static int lunge_dir(const Game *g, const Creature *c)
{
    for (int d = 0; d < 4; d++) {
        int const x = c->x + DX[d], y = c->y + DY[d];
        if (x + DX[d] == g->px && y + DY[d] == g->py && walkable(g->tile[y][x]) && !is_door(g->tile[y][x]) && !at(g, x, y)) return d;
    }
    return -1;
}

/* The shade owns the dark: without your lamp it knows where you are from a room away. It never tires, and never steps
 * into light. */
static void shade_action(Game *g, Creature *c, Events *ev)
{
    int const far2 = dist2(c->x, c->y, g->px, g->py), rooms = hear_dist(g, c);
    bool const knows = !g->hidden && (far2 <= 5 || rooms <= (game_dark(g) ? 1 : 0));
    if (knows) {
        if (c->state != S_HUNT) emit_at(ev, EV_NOTICE, rooms, c->x, c->y, 0);
        c->state = S_HUNT;
        c->tx = g->px;
        c->ty = g->py;
        int const d = beside(c->x, c->y, g->px, g->py);
        if (d >= 0) { windup(g, c, d, ev); return; }
        walk(g, c, c->tx, c->ty, false, ev);
        return;
    }
    c->state = S_PATROL;
    wander(g, c);
}

/* Steps carry five tiles. The listener knows no more of you than that: stand still and it comes to where it last heard
 * you, listens beside you, and goes. It strikes only at a sound. */
static void footsteps(Game *g, Events *ev)
{
    Creature *c = &g->c[C_LISTENER];
    if (!c->on || c->stun || g->room_kind[g->room] == R_ENGINE || !in_room(g->room, c->x, c->y) || dist2(c->x, c->y, g->px, g->py) > HEAR2) return;
    if (c->state != S_HUNT) {
        emit_at(ev, EV_NOTICE, 0, c->x, c->y, 0);
        say(ev, "It heard your steps. Stand still!");
        c->beat = 0;
    }
    c->state = S_HUNT;
    c->know = 1;                            /* heard this very turn */
    c->tx = g->px;
    c->ty = g->py;
}

static void listener_action(Game *g, Creature *c, Events *ev)
{
    int const d = beside(c->x, c->y, g->px, g->py);
    bool const heard = c->know;
    c->know = 0;
    if (c->state == S_HUNT) {
        if (heard && d >= 0) { windup(g, c, d, ev); return; }
        if (steps(c->x, c->y, c->tx, c->ty) > 1 && walk(g, c, c->tx, c->ty, true, ev)) return;
        investigate(c, c->tx, c->ty, 1);
        c->search = SEARCH - 1;             /* there: it only listens now */
        if (game_visible(g, c)) say(ev, "It listens. Don't move!");
        return;
    }
    if (c->state == S_INVESTIGATE) {
        if (c->search == SEARCH && steps(c->x, c->y, c->tx, c->ty) > 1 && walk(g, c, c->tx, c->ty, true, ev)) return;
        if (c->search) c->search--;
        if (!c->search) c->state = S_PATROL;
        return;
    }
    patrol(g, c, ev);
}

static void creature_action(Game *g, Creature *c, Events *ev)
{
    if (c->wind) { strike(g, c, ev); return; }
    if (c->kind == C_LISTENER) { listener_action(g, c, ev); return; }
    if (c->kind == C_SHADE) { shade_action(g, c, ev); return; }

    bool const seen = sees(g, c);
    if (seen) {
        if (c->state != S_HUNT) {
            emit_at(ev, EV_NOTICE, hear_dist(g, c), c->x, c->y, 0);
            say(ev, game_visible(g, c) ? "It has seen you! Run!" : "Something has seen you! Run!");
            c->beat = 0;
        }
        c->state = S_HUNT;
        c->know = KNOW;
        c->level = 0;
        c->tx = g->px;
        c->ty = g->py;
    }
    if (c->state == S_HUNT) {
        int const d = beside(c->x, c->y, g->px, g->py);
        if (!seen) {
            if (!c->know) { investigate(c, c->tx, c->ty, 1); goto search; }
            c->tx = g->px;
            c->ty = g->py;
        }
        if (d >= 0 && (seen || g->hidden)) { windup(g, c, d, ev); return; }
        int const far = seen && g->danger >= LUNGE_FROM ? lunge_dir(g, c) : -1;
        if (far >= 0) {
            c->dir = (uint8_t)far;
            c->wind = 3;
            emit_at(ev, EV_WINDUP, 1, c->x, c->y, far);
            say(ev, "It crouches to leap. Get off red!");
            return;
        }
        walk(g, c, c->tx, c->ty, true, ev);
        if (!seen && c->know) c->know--;
        return;
    }
search:
    if (c->state == S_INVESTIGATE) {
        int const near = steps(c->x, c->y, c->tx, c->ty);
        if (c->search == SEARCH && near > 1) {
            if (walk(g, c, c->tx, c->ty, true, ev)) return;
        }
        int lx, ly;
        if (!c->checked && pick_locker(g, c, &lx, &ly)) {
            int const d = beside(c->x, c->y, lx, ly);
            if (d >= 0) {
                c->checked = 1;
                if (hear_dist(g, c) == 0) {
                    windup(g, c, d, ev);
                    if (!g->hidden) say(ev, "It tears at a locker.");
                } else {
                    c->wind = 1;
                    c->dir = (uint8_t)d;
                }
                c->search = SEARCH - 1;
                return;
            }
            if (c->search > 1) {
                if (c->search == SEARCH) c->search = SEARCH - 1;
                if (walk(g, c, lx, ly, false, ev)) return;
            }
            c->checked = 1;
        }
        if (c->search) c->search--;
        if (!c->search) c->state = c->kind == C_SLEEPER ? S_ASLEEP : S_PATROL;
        else wander(g, c);
        return;
    }
    patrol(g, c, ev);
}

static void unmask(Game *g, Creature *c, Events *ev)      /* this turn it only unfolds */
{
    emit_at(ev, EV_WAKE, 0, c->x, c->y, C_MIMIC);
    say(ev, "That crate has legs!");
    investigate(c, g->px, g->py, 1);
}

static void creature_turn(Game *g, Creature *c, Events *ev)
{
    c->moved = 0;
    if (c->stun) { c->stun--; return; }
    if (c->kind == C_SHADE && game_in_beam(g, c->x, c->y)) {
        if (c->wind) say(ev, "Your light stops it!");
        c->wind = 0;
        return;
    }
    if (c->vent) {
        c->moved = 1;
        if (!--c->vent) {
            if ((c->x == g->px && c->y == g->py) || !walkable(g->tile[c->y][c->x])) { c->vent = 1; return; }    /* covered */
            for (int i = 0; i < C_KINDS; i++)
                if (&g->c[i] != c && g->c[i].on && !g->c[i].vent && g->c[i].x == c->x && g->c[i].y == c->y) { c->vent = 1; return; }
            emit_at(ev, EV_VENT, hear_dist(g, c), c->x, c->y, 0);
            if (hear_dist(g, c) == 0) say(ev, "Something drops from the vent.");
        }
        return;
    }
    if (game_disguised(c)) {
        int const d = dist2(c->x, c->y, g->px, g->py);
        if (!g->hidden && d <= 1) unmask(g, c, ev);
        else if (d <= 13 && in_room(g->room, c->x, c->y) && (g->turn + g->seed) % 3 == 0) emit(ev, EV_CLICK, 0);     /* the one thing that gives it away */
        return;
    }
    if (c->state == S_ASLEEP) {
        if (!g->hidden && dist2(c->x, c->y, g->px, g->py) <= 2) {
            emit_at(ev, EV_WAKE, 0, c->x, c->y, 0);
            say(ev, "It was only sleeping!");
            investigate(c, g->px, g->py, 1);        /* this turn it only stirs */
        }
        return;
    }
    if (g->room_kind[creature_room(c)] == R_CRYO && !c->vent && g->turn & 1) return;        /* stiff with cold, in mid blow too */
    /* You are a little faster: every few turns a hunter that is not on you loses one. */
    if (c->kind != C_SHADE && c->state == S_HUNT && !c->wind && beside(c->x, c->y, g->px, g->py) < 0 && ++c->beat >= REST + (g->wreck > 1)) {
        c->beat = 0;
        return;
    }
    creature_action(g, c, ev);
}

static bool room_burns(const Game *g, int r)
{
    for (int y = room_y(r); y < room_y(r) + ROOM; y++) for (int x = room_x(r); x < room_x(r) + ROOM; x++) if (g->fire[y][x]) return true;
    return false;
}

static void end_turn(Game *g, Events *ev)
{
    uint8_t bars[4];
    int const here = room_of(g->px, g->py);

    if (g->baton) g->baton--;
    look(g);
    weigh(g, ev);
    for (int i = 0; i < C_KINDS && g->outcome == G_PLAY; i++) if (g->c[i].on) {
        Creature *c = &g->c[i];
        int const x = c->x, y = c->y;
        creature_turn(g, c, ev);
        if (i == C_LISTENER && (c->x != x || c->y != y) && g->room_kind[g->room] != R_ENGINE && hear_dist(g, c) <= 2) emit(ev, EV_STILT, hear_dist(g, c));
    }
    if (g->outcome == G_PLAY) hazards(g, ev);
    g->turn++;                              /* only now: what game_hazard() announced has just happened */
    weigh(g, ev);
    /* Another creature may have stepped into your way out since. */
    for (int i = 0; i < C_KINDS; i++) if (g->c[i].on && g->c[i].wind && g->c[i].wind < 3) set_reach(g, &g->c[i]);
    look(g);                                /* a broken door opens the view */
    if (g->outcome != G_PLAY) return;

    int const cost = g->breach[here] == AIRLESS && in_room(here, g->px, g->py) && !is_door(g->tile[g->py][g->px])
        && !has_gear(g, U_SUIT) ? 3 : room_burns(g, here) || g->room_kind[here] == R_CRYO ? 2 : 1;
    int const was = g->air;
    g->air = (int16_t)(g->air - cost);
    if ((was > 60 && g->air <= 60) || (was > 30 && g->air <= 30)) {
        emit(ev, EV_AIR_LOW, 0);
        if (!ev->msg) say(ev, "Air is running low.");
    }
    if (was > 0 && g->air <= 0) { emit(ev, EV_AIR_LOW, 1); say(ev, "No air! Ten breaths left."); }
    if (g->air <= -AIR_LAST) {
        g->outcome = G_DEAD_AIR;
        emit_at(ev, EV_DEATH, 1, g->px, g->py, 0);
        return;
    }
    int const near = game_tracker(g, bars);
    int const t = g->tension + (near == 3 ? 3 : near == 2 ? 1 : 0) + (game_hunted(g) ? 5 : 0) + (g->air < 40 ? 1 : 0) - 1;
    g->tension = (int16_t)(t < 0 ? 0 : t > 100 ? 100 : t);
}

/* ------------------------------------------------------------ what you can do */

Goal game_goal(const Game *g, int *gx, int *gy, int *side)
{
    /* The lock need not be on the core room's own door: it is wherever there is no way on without opening it. */
    int cx, cy;
    bool const locked = !g->part && find_near(g, T_PART, &cx, &cy) && AT(path_to(g, cx, cy, P_SHUT | P_JAM), g->px, g->py) == FAR;
    Goal goal = g->part ? GOAL_EXIT : !locked || (g->lock == L_CARD && g->keycard) ? GOAL_PART
        : g->lock == L_CARD ? GOAL_CARD : g->lock == L_BREAKERS ? GOAL_BREAKER : GOAL_WEIGHT;
    int fx, fy;
    bool live = false;                          /* the current before the core door: off with it first */
    if (goal == GOAL_PART || goal == GOAL_WEIGHT)
        for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) live |= g->tile[y][x] == T_CABLE && g->data[y][x] == CABLE_STEADY;
    if (live && find_near(g, T_FUSE, &fx, &fy)) goal = GOAL_FUSE;
    static const uint8_t WANT[] = { T_CARD, T_BREAKER, T_WEIGHT, T_PART, T_AIRLOCK, T_FUSE };
    /* The way a careful newcomer would go: round what scalds and shocks, and never through a door that has to be broken
     * while there is another. */
    int how = P_SHUT | P_WARY | (g->lock == L_CARD && g->keycard ? P_LOCK : 0);
    *side = -1;
    *gx = *gy = 0;
    if (!find_near(g, WANT[goal], gx, gy)) return goal;
    /* Follow the way there until it leaves this room; it may, even to something in this room, across a gap. */
    const uint16_t *d = path_to(g, *gx, *gy, how);
    if (AT(d, g->px, g->py) == FAR) d = path_to(g, *gx, *gy, how |= P_JAM);
    if (AT(d, g->px, g->py) == FAR) d = path_to(g, *gx, *gy, how |= P_LOCK);
    int x = g->px, y = g->py;
    for (int n = 0; n < 200; n++) {
        if (abs(x - *gx) + abs(y - *gy) <= 1) return goal;
        int next = FAR, k = -1;
        for (int i = 0; i < 4; i++) {
            int const c = step_cost(g, x + DX[i], y + DY[i], how);
            if (c && AT(d, x + DX[i], y + DY[i]) != FAR && AT(d, x + DX[i], y + DY[i]) + c < next) {
                next = AT(d, x + DX[i], y + DY[i]) + c;
                k = i;
            }
        }
        if (k < 0) return goal;
        x += DX[k];
        y += DY[k];
        if (!in_room(g->room, x, y)) { *side = k; return goal; }
    }
    return goal;
}

static bool on_hull(const Game *g, int r)
{
    for (int d = 0; d < 4; d++) { int const n = neighbour(r, d); if (n < 0 || !g->room_kind[n]) return true; }
    return false;
}
bool game_can_breach(const Game *g, int r)
{
    return r >= 0 && r < ROOMS && g->room_kind[r] && g->room_kind[r] != R_AIRLOCK && r != g->part_room && !g->breach[r]
        && on_hull(g, r);
}

static bool behind_shuts(const Game *g)
{
    int const x = g->px - DX[g->dir], y = g->py - DY[g->dir];
    return inside(x, y) && g->tile[y][x] == T_DOOR_OPEN && !at(g, x, y);
}

/* The first door in the way you face that the remote key reaches. */
static bool remote_door(const Game *g, int *x, int *y)
{
    if (!has_gear(g, U_REMOTE)) return false;
    for (int k = 2; k <= REACH; k++) {
        *x = g->px + DX[g->dir] * k;
        *y = g->py + DY[g->dir] * k;
        if (!inside(*x, *y) || !in_room(g->room, *x, *y)) return false;
        int const t = g->tile[*y][*x];
        if (t == T_DOOR_OPEN || t == T_DOOR_SHUT) return true;
        if (dark(g, *x, *y)) return false;
    }
    return false;
}

static bool can_push(const Game *g, int x, int y)       /* may a box go here? */
{
    if (!inside(x, y) || at(g, x, y)) return false;
    int const t = g->tile[y][x];
    return t == T_FLOOR || t == T_PLATE || t == T_WEIGHT || t == T_VENT || t == T_WATER || t == T_OIL || t == T_HOLE;
}

Act game_act(const Game *g)
{
    if (g->hidden) return ACT_HOLD;
    int const x = g->px + DX[g->dir], y = g->py + DY[g->dir];
    int rx, ry;
    if (!inside(x, y)) return ACT_WAIT;
    if (game_mimic_at(g, x, y)) return ACT_SEARCH;
    if (has_gear(g, U_BATON) && !g->baton && at(g, x, y)) return ACT_BATON;
    switch (g->tile[y][x]) {
        case T_CRATE:       return g->flag[y][x] & F_OPEN ? ACT_TAKE : ACT_SEARCH;
        case T_DOOR_OPEN:   return ACT_SHUT;
        case T_DOOR_BOLTED:
        case T_DOOR_SHUT:   return ACT_OPEN;
        case T_DOOR_LOCKED: return g->lock == L_CARD && g->keycard ? ACT_UNLOCK : ACT_FORCE;
        case T_DOOR_JAMMED: return ACT_FORCE;
        case T_DOOR_SEALED: return ACT_SEALED;
        case T_LOCKER:      return ACT_HIDE;
        case T_TERMINAL:    return ACT_TERMINAL;
        case T_PART:        return ACT_TAKE_PART;
        case T_CARD:        return ACT_TAKE_CARD;
        case T_AIRLOCK:     return g->part ? ACT_EXIT : ACT_NO_EXIT;
        case T_VALVE:       return g->flag[y][x] & F_OPEN ? ACT_WAIT : ACT_VALVE;
        case T_SWITCH:      return g->data[y][x] ? ACT_SWITCH_OFF : ACT_SWITCH_ON;
        case T_LEVER:       return g->breach[g->room] ? ACT_WAIT : ACT_LEVER;
        case T_BREAKER:     return ACT_BREAKER;
        case T_FUSE:        return g->flag[y][x] & F_OPEN ? ACT_WAIT : ACT_FUSE;
        case T_BOX: case T_BARREL: case T_WEIGHT_BOX: case T_WEIGHT_BARREL: {
            int const bx = g->px - DX[g->dir], by = g->py - DY[g->dir];
            return has_gear(g, U_GLOVES) && walkable(g->tile[by][bx]) && !at(g, bx, by) && can_push(g, bx, by) ? ACT_PULL : ACT_WAIT;
        }
        default:            return behind_shuts(g) ? ACT_SHUT_BEHIND : remote_door(g, &rx, &ry) ? ACT_REMOTE : ACT_WAIT;
    }
}

int game_preview(const Game *g, uint8_t px[PREVIEW_MAX], uint8_t py[PREVIEW_MAX])
{
    int const x = g->px + DX[g->dir], y = g->py + DY[g->dir];
    int n = 0;
#define ADD(X, Y) do { if (n < PREVIEW_MAX) { px[n] = (uint8_t)(X); py[n] = (uint8_t)(Y); n++; } } while (0)
    if (g->hidden || !inside(x, y)) return 0;
    Act const act = game_act(g);
    if (act == ACT_VALVE) {
        int const d = g->data[y][x] & 3;
        for (int k = 1; k <= 4; k++) {
            int const nx = x + DX[d] * k, ny = y + DY[d] * k;
            if (!inside(nx, ny) || opaque(g->tile[ny][nx])) break;
            ADD(nx, ny);
        }
    } else if (act == ACT_SWITCH_ON || act == ACT_LEVER) {
        for (int ty = room_y(g->room) + 1; ty < room_y(g->room) + ROOM - 1; ty++)
            for (int tx = room_x(g->room) + 1; tx < room_x(g->room) + ROOM - 1; tx++)
                if (act == ACT_LEVER ? walkable(g->tile[ty][tx]) : g->tile[ty][tx] == T_PLATE) ADD(tx, ty);
    } else if (g->tile[y][x] == T_BARREL || g->tile[y][x] == T_WEIGHT_BARREL) {
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
                if (inside(x + dx, y + dy) && !opaque(g->tile[y + dy][x + dx])) ADD(x + dx, y + dy);
    }
#undef ADD
    return n;
}

static void enter(Game *g, int x, int y, Events *ev)
{
    g->px = (uint8_t)x;
    g->py = (uint8_t)y;
    if (!in_room(g->room, x, y)) g->room = (uint8_t)room_of(x, y);
    if (g->tile[y][x] == T_SALVAGE) {
        g->salvage = (uint16_t)(g->salvage + g->data[y][x]);
        g->tile[y][x] = T_FLOOR;
        emit_at(ev, EV_SALVAGE, g->data[y][x], x, y, 0);
        g->data[y][x] = 0;
    }
}

/* A box or barrel from x,y to nx,ny. What lay under it is kept in data. */
static void shift(Game *g, int x, int y, int nx, int ny)
{
    int const t = g->tile[y][x];
    bool const barrel = t == T_BARREL || t == T_WEIGHT_BARREL;
    int const under = g->tile[ny][nx];
    /* A plug stays where it is under whatever is pushed over it: data 1 on floor, PLUGGED under a box. */
    int const left = g->data[y][x] == PLUGGED;
    g->tile[y][x] = t == T_WEIGHT_BOX || t == T_WEIGHT_BARREL ? T_WEIGHT : g->data[y][x] == T_PLATE ? T_PLATE
        : g->data[y][x] == T_VENT || g->data[y][x] == T_WATER || g->data[y][x] == T_OIL ? g->data[y][x] : T_FLOOR;
    g->data[y][x] = (uint8_t)left;
    if (under == T_HOLE) {                  /* it plugs the hole */
        g->tile[ny][nx] = T_FLOOR;
        g->data[ny][nx] = 1;
        return;
    }
    g->tile[ny][nx] = under == T_WEIGHT ? (barrel ? T_WEIGHT_BARREL : T_WEIGHT_BOX) : barrel ? T_BARREL : T_BOX;
    g->data[ny][nx] = (uint8_t)(under == T_FLOOR && g->data[ny][nx] ? PLUGGED : under);
}

static bool can_push(const Game *g, int x, int y);

bool push_end(const Game *g, int x, int y, int d, int *ex, int *ey)
{
    int nx = x + DX[d], ny = y + DY[d];
    if (!can_push(g, nx, ny)) return false;
    /* Without gravity it goes on until something holds it. Doorways are thresholds: it stops before them. */
    while (g->room_kind[g->room] == R_CARGO && g->tile[ny][nx] != T_HOLE && g->tile[ny][nx] != T_WEIGHT && can_push(g, nx + DX[d], ny + DY[d])) {
        nx += DX[d];
        ny += DY[d];
    }
    *ex = nx;
    *ey = ny;
    return true;
}

/* Push it there, and into whatever stops it. */
static void push(Game *g, int x, int y, int d, int nx, int ny, Events *ev)
{
    int const far = (nx - x) * DX[d] + (ny - y) * DY[d];
    shift(g, x, y, nx, ny);
    emit_at(ev, EV_PUSH, far, x, y, d);
    Creature *c = far > 1 ? at(g, nx + DX[d], ny + DY[d]) : NULL;
    if (!c) return;
    say(ev, "It slams into it!");
    wound(g, c, 1, 2, ev);
}

static void crush(Game *g, int x, int y, Events *ev)
{
    Creature *c = at(g, x, y);
    g->tile[y][x] = T_DOOR_BROKEN;
    emit_at(ev, EV_CRUSH, 0, x, y, 0);
    say(ev, "The door crushes it!");
    wound(g, c, 2, 2, ev);
}

/* Stepping off a doorway into the far room changes the screen with the first tile that is only there. */
static bool move(Game *g, int d, Events *ev)
{
    if (g->hidden) {                        /* any direction gets out, back the way you came if need be */
        static const uint8_t TURN[4] = { 0, 2, 1, 3 };
        int const back = (g->dir + 2) & 3, want = d;
        for (int k = 0; k < 5; k++) {
            int const e = k == 0 ? want : (back + TURN[k - 1]) & 3, nx = g->px + DX[e], ny = g->py + DY[e];
            d = e;
            if (walkable(g->tile[ny][nx]) && !at(g, nx, ny)) break;
            if (k == 4) { say(ev, "Something blocks the door."); return false; }
        }
    }
    int const x = g->px + DX[d], y = g->py + DY[d];
    g->dir = (uint8_t)d;
    Creature *in_way = inside(x, y) ? at(g, x, y) : NULL;
    if (!inside(x, y) || (in_way && !in_way->stun)) { look(g); return false; }
    if (in_way) {                           /* reeling: you slip past, so a corner is never the end */
        in_way->x = g->px;
        in_way->y = g->py;
        if (in_way->stun < 2) in_way->stun = 2;
        g->hidden = 0;
        enter(g, x, y, ev);
        emit(ev, EV_STEP, 1);
        say(ev, "You slip past it. Run!");
        return true;
    }
    int const t = g->tile[y][x];
    if (t == T_MINE) {                      /* your own: you pick it up again */
        for (int s = 0; s < g->slots; s++) {
            if (g->pack[s]) continue;
            g->pack[s] = IT_MINE;
            g->tile[y][x] = T_FLOOR;
            emit_at(ev, EV_PICKUP, IT_MINE, x, y, 0);
            say(ev, "You take the mine back.");
            return true;
        }
        say(ev, "Your mine. Step round it.");
        return false;
    }
    if (t == T_BOX || t == T_BARREL || t == T_WEIGHT_BOX || t == T_WEIGHT_BARREL) {
        int nx, ny;
        if (!push_end(g, x, y, d, &nx, &ny)) { look(g); return false; }
        push(g, x, y, d, nx, ny, ev);
    } else if (t == T_DOOR_SHUT || t == T_DOOR_BOLTED || (t == T_DOOR_LOCKED && g->lock == L_CARD && g->keycard)) {
        g->tile[y][x] = T_DOOR_OPEN;
        g->data[y][x] = 0;
        emit_at(ev, EV_DOOR, 1, x, y, 0);
    } else if (!walkable(t)) {
        look(g);
        return false;
    }
    int const ox = g->px, oy = g->py;
    g->hidden = 0;
    enter(g, x, y, ev);
    emit(ev, EV_STEP, 0);
    if (g->tile[oy][ox] == T_DOOR_OPEN && !at(g, ox, oy) && game_hunted(g)) {
        g->tile[oy][ox] = T_DOOR_SHUT;
        g->data[oy][ox] = 0;
        emit_at(ev, EV_DOOR, 0, ox, oy, 0);
        say(ev, "You slam the door!");
    }
    return true;
}

static bool stow(Game *g, int it)
{
    for (int s = 0; s < g->slots; s++) if (!g->pack[s]) { g->pack[s] = (uint8_t)it; return true; }
    return false;
}

static bool search_crate(Game *g, int x, int y, Events *ev)
{
    static const char *const LEFT[IT_COUNT] = { [IT_AIR] = "Pack full. Air stays here.", [IT_MEDKIT] = "Pack full. Medkit stays here.",
        [IT_NOISE] = "Pack full. Noisemaker stays.", [IT_ROUND] = "Gun full. The round stays.", [IT_MINE] = "Pack full. Mine stays here." };
    static const char *const GOT[IT_COUNT] = { [IT_AIR] = "An air canister.", [IT_MEDKIT] = "A medkit.",
        [IT_NOISE] = "A noisemaker.", [IT_ROUND] = "A round for the gun.", [IT_MINE] = "A mine. Set it in its path." };
    int const it = g->data[y][x];
    bool const again = g->flag[y][x] & F_OPEN;      /* looking again is quiet, and free when nothing fits */
    if (!again) {
        noise(g, g->px, g->py, 1, false, NULL, ev);
        emit_at(ev, EV_SEARCH, 0, x, y, g->dir);
    }
    g->flag[y][x] |= F_OPEN;
    if (it == IT_ROUND ? g->rounds >= ROUNDS_MAX : !stow(g, it)) { say(ev, LEFT[it]); return !again; }
    if (it == IT_ROUND) g->rounds++;
    say(ev, GOT[it]);
    emit_at(ev, EV_PICKUP, it, x, y, 0);
    g->data[y][x] = IT_NONE;
    g->tile[y][x] = T_CRATE_EMPTY;
    return true;
}

static bool act(Game *g, Events *ev)
{
    int const x = g->px + DX[g->dir], y = g->py + DY[g->dir];
    int const bx = g->px - DX[g->dir], by = g->py - DY[g->dir];
    int rx, ry;

    switch (game_act(g)) {
        case ACT_SEARCH:
            if (game_mimic_at(g, x, y)) return true;            /* beside it as you are, it opens by itself */
            /* fall through */
        case ACT_TAKE:   return search_crate(g, x, y, ev);
        case ACT_OPEN:   g->tile[y][x] = T_DOOR_OPEN; g->data[y][x] = 0; emit_at(ev, EV_DOOR, 1, x, y, 0); return true;
        case ACT_SHUT:
            if (at(g, x, y)) { crush(g, x, y, ev); return true; }
            g->tile[y][x] = T_DOOR_SHUT; g->data[y][x] = 0; emit_at(ev, EV_DOOR, 0, x, y, 0); return true;
        case ACT_SHUT_BEHIND: g->tile[by][bx] = T_DOOR_SHUT; g->data[by][bx] = 0; emit_at(ev, EV_DOOR, 0, bx, by, 0); return true;
        case ACT_REMOTE:
            if (!remote_door(g, &rx, &ry)) return false;
            if (at(g, rx, ry)) { crush(g, rx, ry, ev); return true; }
            g->tile[ry][rx] = g->tile[ry][rx] == T_DOOR_OPEN ? T_DOOR_SHUT : T_DOOR_OPEN;
            g->data[ry][rx] = 0;
            emit_at(ev, EV_DOOR, g->tile[ry][rx] == T_DOOR_OPEN, rx, ry, 0);
            return true;
        case ACT_FUSE:
            g->flag[y][x] |= F_OPEN;
            for (int ty = 0; ty < WORLD; ty++)
                for (int tx = 0; tx < WORLD; tx++)
                    if (g->tile[ty][tx] == T_CABLE && g->data[ty][tx] & CABLE_STEADY) g->data[ty][tx] = CABLE_DEAD;
            emit_at(ev, EV_BREAKER, 0, x, y, 0);
            say(ev, "The current dies.");
            return true;
        case ACT_UNLOCK: g->tile[y][x] = T_DOOR_OPEN; emit_at(ev, EV_DOOR, 1, x, y, 0); say(ev, "Unlocked."); return true;
        case ACT_LOCKED: emit(ev, EV_BUMP, 0); say(ev, "Locked."); return false;
        case ACT_SEALED: emit(ev, EV_BUMP, 0); say(ev, "Sealed. No power to it."); return false;
        case ACT_FORCE: {
            bool const core = g->tile[y][x] == T_DOOR_LOCKED, bar = has_gear(g, U_CROWBAR);
            emit_at(ev, EV_FORCE, 0, x, y, g->dir);
            if (!bar) noise(g, g->px, g->py, 2, false, NULL, ev);
            g->data[y][x] = (uint8_t)(g->data[y][x] + (bar ? core ? 3 : DOOR_HITS : 1));
            if (g->data[y][x] >= (core ? CORE_HITS : DOOR_HITS)) {
                g->tile[y][x] = T_DOOR_BROKEN;
                g->data[y][x] = 0;
                say(ev, "The door breaks open.");
            } else {
                say(ev, core ? "Forcing it: slow and loud." : "It moves a little. Loud.");
            }
            return true;
        }
        case ACT_HIDE:
            enter(g, x, y, ev);
            emit(ev, EV_HIDE, 0);
            say(ev, "Hidden. Move to get out.");
            for (int i = 0; i < C_KINDS; i++) {     /* seen going in: it remembers long enough to come */
                Creature *c = &g->c[i];
                if (c->on && c->state == S_HUNT && sees(g, c) && g->room_kind[g->room] != R_QUARTERS) { c->know = 12; say(ev, "It saw you go in!"); }
            }
            g->hidden = 1;
            return true;
        case ACT_TERMINAL: emit_at(ev, EV_TERMINAL, 0, x, y, 0); return false;      /* the app opens the console */
        case ACT_TAKE_CARD:
            g->keycard = 1;
            if (g->data[y][x])                  /* something was waiting for this */
                for (int i = 0; i < C_KINDS; i++) {
                    Creature *c = &g->c[i];
                    if (!c->on || c->state != S_ASLEEP) continue;
                    investigate(c, x, y, 3);
                    emit_at(ev, EV_WAKE, 0, c->x, c->y, 0);
                }
            g->data[y][x] = 0;
            g->tile[y][x] = T_STAND;
            emit_at(ev, EV_PICKUP, IT_KEYCARD, x, y, 0);
            say(ev, "The keycard! Now the core.");
            return true;
        case ACT_TAKE_PART:
            g->part = 1;
            g->tile[y][x] = T_STAND;
            power_cut(g);
            emit_at(ev, EV_PICKUP, IT_PART, x, y, 0);
            emit_at(ev, EV_POWER_CUT, 0, x, y, 0);
            say(ev, "Power fails. An alarm. Get out!");
            noise(g, g->px, g->py, 3, false, NULL, ev);
            return true;
        case ACT_VALVE: {
            int const d = g->data[y][x] & 3;
            g->flag[y][x] |= F_OPEN;
            for (int k = 1; k <= 4; k++) {
                int const nx = x + DX[d] * k, ny = y + DY[d] * k;
                if (!inside(nx, ny) || opaque(g->tile[ny][nx])) break;
                g->steam[ny][nx] = STEAM;
            }
            emit_at(ev, EV_STEAM, 0, x, y, d);
            say(ev, "The pipe bursts!");
            noise(g, x, y, 2, false, NULL, ev);
            return true;
        }
        case ACT_SWITCH_ON:
            g->live[g->room] = LIVE;
            g->data[y][x] = SWITCH_REST;
            emit_at(ev, EV_SWITCH, 1, x, y, 0);
            say(ev, "The plates are live!");
            return true;
        case ACT_SWITCH_OFF: emit(ev, EV_BUMP, 0); say(ev, "Recharging."); return false;
        case ACT_LEVER:
            g->breach[g->room] = BREACH_IN + 1;
            emit_at(ev, EV_LEVER, 0, x, y, 0);
            say(ev, "Breach in three turns. Get out!");
            noise(g, x, y, 2, false, NULL, ev);
            return true;
        case ACT_BREAKER:
            g->tile[y][x] = T_BREAKER_ON;
            if (g->breakers) g->breakers--;
            emit_at(ev, EV_BREAKER, 0, x, y, 0);
            noise(g, x, y, 1, false, NULL, ev);
            say(ev, g->breakers ? "One breaker to go." : "The core door unlocks!");
            {
                int dx, dy;
                if (!g->breakers && barred_door(g, &dx, &dy)) g->tile[dy][dx] = T_DOOR_SHUT;
            }
            return true;
        case ACT_BATON: {
            Creature *c = at(g, x, y);
            g->baton = BATON;
            c->stun = 3;
            c->wind = 0;
            emit_at(ev, EV_BATON, 0, x, y, g->dir);
            say(ev, "Stunned! Use it or run.");
            return true;
        }
        case ACT_PULL:
            shift(g, x, y, g->px, g->py);
            enter(g, bx, by, ev);
            emit_at(ev, EV_PUSH, 1, x, y, g->dir);
            return true;
        case ACT_EXIT:
            g->outcome = G_WON;
            emit_at(ev, EV_WIN, 0, x, y, 0);
            return true;
        case ACT_NO_EXIT: emit(ev, EV_BUMP, 0); say(ev, "Not without the drive core."); return false;
        default: emit(ev, EV_WAIT, 0); return true;
    }
}

static bool shoot(Game *g, int d, Events *ev)
{
    if (!g->rounds || g->hidden) { say(ev, g->hidden ? "Not from in here." : "No rounds."); return false; }
    g->rounds--;
    g->dir = (uint8_t)d;
    unsigned const shot = ev->n;
    emit_at(ev, EV_SHOT, 0, g->px, g->py, d);
    say(ev, "The shot rings through the ship.");
    spark(g, g->room, true, ev);
    Creature *hit = NULL;
    for (int x = g->px + DX[d], y = g->py + DY[d]; inside(x, y) && !opaque(g->tile[y][x]); x += DX[d], y += DY[d]) {
        if (shot < EVENTS_MAX) { ev->e[shot].x = (uint8_t)x; ev->e[shot].y = (uint8_t)y; }
        if (g->tile[y][x] == T_BARREL || g->tile[y][x] == T_WEIGHT_BARREL) { blast(g, x, y, 3, ev); break; }
        if (g->tile[y][x] == T_OIL) ignite(g, x, y, ev);
        hit = at(g, x, y);
        if (hit) break;
    }
    noise(g, g->px, g->py, 3, false, hit, ev);
    if (hit) {
        hit->wind = 0;
        investigate(hit, g->px, g->py, 3);
        hit->stun = STUN;
        emit_at(ev, EV_STUN, 0, hit->x, hit->y, 0);
        say(ev, "Hit! It staggers.");
    }
    return true;
}

static bool use(Game *g, int slot, int d, Events *ev)
{
    if (slot < 0 || slot >= g->slots) return false;
    int const it = g->pack[slot];
    if ((it == IT_NOISE || it == IT_MINE) && g->hidden) { say(ev, "Not from in here."); return false; }
    switch (it) {
        case IT_AIR:
            g->air = (int16_t)((g->air < 0 ? 0 : g->air) + AIR_CAN);
            say(ev, "You breathe easier.");
            break;
        case IT_MEDKIT:
            if (g->hp >= g->hp_max) { say(ev, "You are not hurt."); return false; }
            g->hp++;
            say(ev, "One heart back.");
            break;
        case IT_MINE: {
            int const x = g->px + DX[d], y = g->py + DY[d];
            if (g->tile[y][x] != T_FLOOR || at(g, x, y)) { say(ev, "It needs clear floor."); return false; }
            g->dir = (uint8_t)d;
            g->tile[y][x] = T_MINE;
            g->pack[slot] = IT_NONE;
            emit_at(ev, EV_USE, IT_MINE, x, y, d);
            say(ev, "Armed.");
            return true;
        }
        case IT_NOISE: {
            int x = g->px, y = g->py;
            for (int k = 0; k < THROW; k++) {
                int const nx = x + DX[d], ny = y + DY[d];
                if (!inside(nx, ny) || (!walkable(g->tile[ny][nx]) && g->tile[ny][nx] != T_TABLE)) break;
                x = nx;
                y = ny;
            }
            g->dir = (uint8_t)d;
            g->pack[slot] = IT_NONE;
            emit_at(ev, EV_NOISEMAKER, 0, x, y, d);
            say(ev, "It clatters away from you.");
            if (has_gear(g, U_BLAST) && steps(x, y, g->px, g->py) > 1) blast(g, x, y, 2, ev);
            else noise(g, x, y, 2, true, NULL, ev);
            return true;
        }
        default: return false;
    }
    emit_at(ev, EV_USE, it, g->px, g->py, 0);
    g->pack[slot] = IT_NONE;
    return true;
}

/* The console: only at a terminal, one power each. */
static bool order(Game *g, int what, int r, Events *ev)
{
    if (game_act(g) != ACT_TERMINAL || r < 0 || r >= ROOMS || !g->room_kind[r]) return false;
    if (!g->power) { say(ev, "No power left."); return false; }
    uint8_t mx = 0, my = 0;
    middle(g, r, &mx, &my);
    if (what == A_BREACH) {
        if (!game_can_breach(g, r)) { say(ev, "Not that room."); return false; }
        g->breach[r] = BREACH_IN + 1;
        emit_at(ev, EV_LEVER, 1, mx, my, 0);
        say(ev, r == g->room ? "This room! Get out!" : "Breach in three turns.");
    } else if (what == A_BOLT) {
        for (int d = 0, x, y; d < 4; d++) {
            if (!door_of(g, r, d, &x, &y) || at(g, x, y)) continue;
            if (g->tile[y][x] == T_DOOR_OPEN || g->tile[y][x] == T_DOOR_SHUT) { g->tile[y][x] = T_DOOR_BOLTED; g->data[y][x] = 0; }
        }
        emit_at(ev, EV_BOLT, 0, mx, my, 0);
        say(ev, "Its doors are bolted.");
    } else {
        for (int i = 0; i < C_KINDS; i++) {
            Creature *c = &g->c[i];
            if (!c->on || (c->state == S_HUNT && sees(g, c))) continue;
            investigate(c, mx, my, 3);
        }
        emit_at(ev, EV_LURE, 0, mx, my, 0);
        say(ev, "The speakers call them there.");
    }
    g->power--;
    return true;
}

void game_lamp(Game *g)
{
    g->lamp_off = !g->lamp_off;
    look(g);
}

void game_lean(Game *g, int lean)
{
    if (g->outcome != G_PLAY || g->hidden) lean = 0;
    if (g->lean == lean) return;
    g->lean = (uint8_t)lean;
    look(g);
}

void game_knock(Game *g, Events *ev)
{
    if (g->outcome != G_PLAY || !g->hidden) return;
    emit_at(ev, EV_BUMP, 0, g->px, g->py, 0);
    say(ev, "You knocked the locker!");
    noise(g, g->px, g->py, 2, false, NULL, ev);
}

bool game_do(Game *g, Action a, Events *ev)
{
    bool turn = false;
    int const ox = g->px, oy = g->py;

    if (g->outcome != G_PLAY) return false;
    switch (a.type) {
        case A_MOVE:  turn = move(g, a.dir & 3, ev); break;
        case A_ACT:   turn = act(g, ev); break;
        case A_USE:   turn = use(g, a.slot, a.dir & 3, ev); break;
        case A_SHOOT: turn = shoot(g, a.dir & 3, ev); break;
        case A_LURE: case A_BOLT: case A_BREACH: turn = order(g, a.type, a.slot, ev); break;
        case A_WAIT:  emit(ev, EV_WAIT, 0); turn = true; break;
        case A_DROP:  if (a.slot < PACK) g->pack[a.slot] = IT_NONE; break;
        default: break;
    }
    if (turn && g->outcome == G_PLAY && (g->px != ox || g->py != oy)) footsteps(g, ev);
    if (turn && g->outcome == G_PLAY) end_turn(g, ev);
    return turn;
}

void game_new(Game *g, const ShipPlan *p)
{
    int const danger = p->danger < 1 ? 1 : p->danger > 3 ? 3 : p->danger;
    for (int tries = 0; ; tries++) {
        /* ponytail: the design allows 100 tries; more cost a few ms and keep ships varied. */
        uint32_t const s = p->seed + (uint32_t)tries * 0x9E3779B9U;
        memset(g, 0, sizeof *g);
        g->seed = p->seed;
        g->danger = (uint8_t)danger;
        g->rng = s ^ (s >> 15) ^ 0x6D2B79F5U;
        g->rng *= 0x2C1B3C6DU;
        if (!g->rng) g->rng = 1;
        g->ship_kind = p->kind % K_COUNT;
        g->lock = p->lock % L_COUNT;
        g->gear = p->gear;
        g->wreck = p->wreck;
        g->hp_max = p->hp_max ? p->hp_max : 3;
        g->hp = p->hp ? p->hp : g->hp_max;
        g->slots = has_gear(g, U_PACK) ? 6 : 4;
        g->power = has_gear(g, U_CELL) ? POWER + 2 : POWER;
        g->rounds = 1;
        g->lock_room_known = 1;
        if (generate(g)) break;
    }
    for (int r = 0; r < ROOMS; r++)                     /* the medbays have their own lights, as long as there is power */
        if (g->room_kind[r] == R_MEDBAY)
            for (int y = room_y(r) + 1; y < room_y(r) + ROOM - 1; y++) for (int x = room_x(r) + 1; x < room_x(r) + ROOM - 1; x++) g->flag[y][x] |= F_LIT;
    if (p->no_guide) { g->air = (int16_t)(g->air * ROUTE_PCT / ROUTE_PCT_FREE); g->built |= ST_FREE; }
    if (has_gear(g, U_AIR)) g->air = (int16_t)(g->air + 80);
    look(g);
}

void game_guided(Game *g)
{
    if (!(g->built & ST_FREE)) return;
    g->built &= (uint16_t)~ST_FREE;
    if (g->air > 0) g->air = (int16_t)((g->air * ROUTE_PCT_FREE + ROUTE_PCT - 1) / ROUTE_PCT);
}
