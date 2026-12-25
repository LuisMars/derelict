/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A ship: a loop of rooms, side rooms, a locked room that gains a second way out when the power goes. */
#include <string.h>
#include "internal.h"

/* Room interiors. . floor  M machine  t table  c crate  L locker  T terminal  V vent spot  * lit floor */
static const struct { uint8_t kind; const char *map; } ROOMS_MADE[] = {
    { R_CORRIDOR, ".........""..M...M..""....*....""..M...M..""V........""..M...M..""....*....""..M...M..""c.......L" },
    { R_CORRIDOR, "L...M...c""....M....""....M....""...***...""...*V*...""...***...""....M....""....M....""c...M...." },
    { R_MEDBAY,   "c.t...t.c""..t...t..""..t...t..""...***...""...***..V""...***...""..t...t..""..t...t..""L.t...t.." },
    { R_MEDBAY,   "L..M..c..""...M.....""...M..tt.""*........""**....V..""*........""...M..tt.""...M.....""c..M....L" },
    { R_QUARTERS, "tt..L..tt"".........""...MMM...""c..M*M..c""....*....""c..M*M..c""...MMM...""....V....""tt..L..tt" },
    { R_QUARTERS, "ttM...Mtt""..M...M..""....*....""c.......c""MM..V..MM""L.......L""....*....""..M...M..""ttM...Mtt" },
    { R_CARGO,    "c.......c"".Mc...cM."".MM...MM.""....*....""V........""....*...."".MM...MM."".Mc...cM.""L.......c" },
    { R_CARGO,    "...cM....""...MM...c"".......M.""MM..*..M.""cM.....Mc"".M..*..MM"".M.......""c...MM..V""....Mc..L" },
    { R_ENGINE,   "L.......c""..MM.MM..""..M***M..""....*....""V..*.*..."".........""..M***M..""..MM.MM..""c.......c" },
    { R_ENGINE,   "c..M.M..c"".........""M.MM.MM.M"".........""L...V...*"".........""M.MM.MM.M"".........""c..M.M..." },
    { R_LAB,      "T..t.t..c""...t.t...""...t.t...""*.......*""...M.M...""*.......*""...t.t...""V..t.t...""L..t.t..c" },
    { R_LAB,      "c.ttt.c.L"".........""M.ttt.M.M""....*....""V...*...T""....*....""M.ttt.M.M"".........""c.ttt...L" },
    { R_BRIDGE,   "...tTt...""..t...t.."".........""c.*****.c""....V....""..M...M..""..M...M.."".........""L...c...L" },
    { R_GALLEY,   "c.MMMM..L"".........""..tt.tt..""..tt.tt..""*...V...*""..tt.tt..""..tt.tt.."".........""L.MMM...c" },
    { R_CRYO,     "tt.tt.tt.""....*....""tt.tt.tt."".........""L...V...c"".........""tt.tt.tt.""....*....""tt.tt.tt." },
    { R_CRYO,     "t.t...t.t""t.t...t.t""....*....""t.t...t.t""c...V...L""t.t...t.t""....*....""t.t...t.t""t.t...t.t" },
    { R_CORE,     "M..M.M..M"".........""..M...M..""M..***..M""...***...""M..***..M""..M...M.."".........""c..M.M..c" },
    { R_AIRLOCK,  "L.......c"".........""..M...M..""...***...""...***...""...***...""..M...M.."".........""c...T...t" },
};
#define MADE ((int)(sizeof ROOMS_MADE / sizeof ROOMS_MADE[0]))

typedef struct { uint8_t link[ROOMS][4]; } Links;     /* 0 none, else the door's Tile */

static void join(Links *l, int a, int d, int tile)
{
    l->link[a][d] = (uint8_t)tile;
    l->link[neighbour(a, d)][(d + 2) & 3] = (uint8_t)tile;
}

static int near_rooms(const Game *g, int r)
{
    int n = 0;
    for (int d = 0; d < 4; d++) {
        int const o = neighbour(r, d);
        n += o >= 0 && g->room_kind[o];
    }
    return n;
}

/* The perimeter of a w x h block, in walking order. */
static int make_ring(Game *g, uint8_t ring[12])
{
    static const uint8_t SIZE[][2] = { { 3, 3 }, { 3, 3 }, { 3, 2 }, { 2, 3 }, { 4, 2 }, { 2, 4 } };
    int const s = (int)rnd(g, 6), w = SIZE[s][0], h = SIZE[s][1];
    int const ox = (int)rnd(g, (uint32_t)(GRID - w + 1)), oy = (int)rnd(g, (uint32_t)(GRID - h + 1));
    int n = 0;

    for (int x = 0; x < w; x++)          ring[n++] = (uint8_t)(oy * GRID + ox + x);
    for (int y = 1; y < h; y++)          ring[n++] = (uint8_t)((oy + y) * GRID + ox + w - 1);
    for (int x = w - 2; x >= 0; x--)     ring[n++] = (uint8_t)((oy + h - 1) * GRID + ox + x);
    for (int y = h - 2; y >= 1; y--)     ring[n++] = (uint8_t)((oy + y) * GRID + ox);
    return n;
}

static int dir_to(int a, int b)
{
    for (int d = 0; d < 4; d++) if (neighbour(a, d) == b) return d;
    return -1;
}

static bool furnish(Game *g, int r)
{
    int picks[MADE], n = 0;
    for (int i = 0; i < MADE; i++)
        if (ROOMS_MADE[i].kind == g->room_kind[r] && strlen(ROOMS_MADE[i].map) == 81) picks[n++] = i;
    const char *map = ROOMS_MADE[picks[rnd(g, (uint32_t)n)]].map;
    int const flip = (int)rnd(g, 8), rx = room_x(r), ry = room_y(r);

    for (int y = 0; y < 9; y++) {
        for (int x = 0; x < 9; x++) {
            int sx = flip & 1 ? 8 - x : x, sy = flip & 2 ? 8 - y : y;
            if (flip & 4) { int const t = sx; sx = sy; sy = t; }
            char const c = map[sy * 9 + sx];
            int const wx = rx + 1 + x, wy = ry + 1 + y;
            g->tile[wy][wx] = c == 'M' ? T_MACHINE : c == 't' ? T_TABLE : c == 'c' ? T_CRATE : c == 'L' ? T_LOCKER
                            : c == 'T' ? T_TERMINAL : T_FLOOR;
            if (c == '*') g->flag[wy][wx] |= F_LIT;
            if (c == 'V') { g->vent_x[r] = (uint8_t)wx; g->vent_y[r] = (uint8_t)wy; }
        }
    }
    for (int d = 0; d < 4; d++) {       /* room to enter, and to step sideways */
        int x, y;
        if (!door_of(g, r, d, &x, &y)) continue;
        int const ix = x - DX[d], iy = y - DY[d], s = (d + 1) & 3;
        g->tile[iy][ix] = T_FLOOR;
        for (int k = -1; k <= 1; k += 2) {
            int const tx = ix + k * DX[s], ty = iy + k * DY[s];
            if (g->tile[ty][tx] != T_WALL) g->tile[ty][tx] = T_FLOOR;
        }
        if (g->tile[iy - DY[d]][ix - DX[d]] != T_WALL) g->tile[iy - DY[d]][ix - DX[d]] = T_FLOOR;
    }
    if (g->vent_x[r] && g->tile[g->vent_y[r]][g->vent_x[r]] != T_FLOOR) g->vent_x[r] = g->vent_y[r] = 0;
    return true;
}

/* A tile beside x,y from which it can be used, by the last path_to(). */
static int reach(const uint16_t *d, int x, int y)
{
    int best = FAR;
    for (int k = 0; k < 4; k++) {
        int const nx = x + DX[k], ny = y + DY[k];
        if (nx < 0 || ny < 0 || nx >= WORLD || ny >= WORLD) continue;
        if (AT(d, nx, ny) < best) best = AT(d, nx, ny);
    }
    return best;
}

static bool find(const Game *g, int tile, int item, int *fx, int *fy)
{
    for (int y = 0; y < WORLD; y++)
        for (int x = 0; x < WORLD; x++)
            if (g->tile[y][x] == tile && (item < 0 || g->data[y][x] == item)) { *fx = x; *fy = y; return true; }
    return false;
}

static void power_doors(Game *g)
{
    for (int y = 0; y < WORLD; y++)
        for (int x = 0; x < WORLD; x++)
            if (g->tile[y][x] == T_DOOR_SEALED) g->tile[y][x] = T_DOOR_OPEN;
    if (g->jam_x && g->tile[g->jam_y][g->jam_x] != T_DOOR_BROKEN) g->tile[g->jam_y][g->jam_x] = T_DOOR_JAMMED;
}

void power_cut(Game *g);
void power_cut(Game *g)
{
    g->power_cut = 1;
    power_doors(g);
    for (int y = 0; y < WORLD; y++)
        for (int x = 0; x < WORLD; x++) g->flag[y][x] &= (uint8_t)~F_LIT;
}

int route_cost(const Game *g)
{
    int kx, ky, px, py, ax, ay, leg, total = 0;
    if (!find(g, T_PART, -1, &px, &py) || !find(g, T_AIRLOCK, -1, &ax, &ay)) return -1;
    int fx = g->px, fy = g->py;
    int const want = g->lock == L_CARD ? T_CARD : g->lock == L_BREAKERS ? T_BREAKER : T_WEIGHT;
    int found = 0;
    if (find(g, T_FUSE, -1, &kx, &ky)) {                /* first the current, then the lock */
        leg = reach(path_to(g, kx, ky, P_SHUT | P_LOCK), fx, fy);
        if (leg == FAR) return -1;
        total += leg;
        fx = kx;
        fy = ky;
    }
    for (int y = 0; y < WORLD; y++) {                   /* breakers in map order: a little long, never short */
        for (int x = 0; x < WORLD; x++) {
            if (g->tile[y][x] != want) continue;
            leg = reach(path_to(g, x, y, P_SHUT), fx, fy);
            if (AT(path_to(g, x, y, P_SHUT), fx, fy) != FAR) leg = AT(path_to(g, x, y, P_SHUT), fx, fy);
            if (leg == FAR) return -1;
            total += leg + (g->lock == L_WEIGHT ? 6 : 0);
            fx = x;
            fy = y;
            found++;
        }
    }
    if (found != (g->lock == L_BREAKERS ? 2 : 1)) return -1;
    leg = reach(path_to(g, px, py, P_SHUT | P_LOCK), fx, fy);
    if (leg == FAR) return -1;
    total += leg;
    /* The way home, with the doors as the power cut leaves them. */
    static Game after;                                  /* 9 kB: not for a small stack */
    after = *g;
    if (find(g, T_DOOR_LOCKED, -1, &kx, &ky)) after.tile[ky][kx] = T_DOOR_OPEN;
    power_doors(&after);
    leg = reach(path_to(&after, ax, ay, P_SHUT), px, py);   /* without forcing anything */
    return leg == FAR ? -1 : total + leg;
}

/* ---- Devices: what each kind of ship is full of, as chances in a hundred for each room. */
enum { D_VALVE, D_PLATES, D_BARREL, D_BOX, D_LEVER, D_COUNT };
static const uint8_t RIG[K_COUNT][D_COUNT] = {
    [K_FREIGHTER] = { 20, 20, 35, 80, 25 }, [K_TANKER] = { 70, 15, 75, 20, 20 }, [K_LINER] = { 35, 30, 25, 35, 30 },
    [K_WARSHIP] = { 25, 70, 40, 25, 25 },   [K_HULK] = { 35, 35, 35, 40, 35 },
};

enum { GRAPH_GEN = 1 };        /* 0: the old ring of rooms */

static bool near_door(const Game *g, int x, int y)      /* doorways and the step before them stay clear */
{
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) if (is_door(g->tile[y + dy][x + dx]) || g->tile[y + dy][x + dx] == T_AIRLOCK) return true;
    return false;
}

/* A free floor tile in room r. wall: 1 against a wall, whose inward direction goes to *d; 0 away from them. */
static bool spot(Game *g, int r, int wall, int *x, int *y, int *d)
{
    for (int tries = 0; tries < 80; tries++) {
        *x = room_x(r) + 1 + (int)rnd(g, 9);
        *y = room_y(r) + 1 + (int)rnd(g, 9);
        if (g->tile[*y][*x] != T_FLOOR || g->flag[*y][*x] & F_KEEP || near_door(g, *x, *y) || (g->px == *x && g->py == *y)) continue;
        if (g->vent_x[r] == *x && g->vent_y[r] == *y) continue;
        int side = -1, open = 0;
        for (int k = 0; k < 4; k++) {
            int const t = g->tile[*y + DY[k]][*x + DX[k]];
            if (t == T_WALL) side = k;
            open += t == T_FLOOR;
        }
        if (wall ? side < 0 || open < 2 : side >= 0 || open < 3) continue;
        *d = (side + 2) & 3;
        return true;
    }
    return false;
}

static void set(Game *g, int x, int y, int tile, int data) { g->tile[y][x] = (uint8_t)tile; g->data[y][x] = (uint8_t)data; }

static void rig(Game *g, int r)
{
    int x, y, d;
    int const k0 = g->room_kind[r];
    bool const calm = k0 == R_GALLEY || k0 == R_QUARTERS || k0 == R_BRIDGE;     /* nothing loud in here */
    uint8_t chance[D_COUNT];
    memcpy(chance, RIG[g->ship_kind], sizeof chance);
    chance[D_PLATES] = k0 == R_LAB ? (uint8_t)(40 + chance[D_PLATES]) : 0;
    if (calm || k0 == R_MEDBAY || k0 == R_CRYO) chance[D_VALVE] = chance[D_BARREL] = chance[D_LEVER] = 0;
    if (calm) chance[D_BOX] = 0;
    if (rnd(g, 100) < chance[D_PLATES]) {               /* in front of a door, the switch across the room */
        int side = (int)rnd(g, 4), dx, dy;
        for (int k = 0; k < 4; k++, side = (side + 1) & 3) {
            if (!door_of(g, r, side, &dx, &dy)) continue;
            if (!spot(g, r, 1, &x, &y, &d) || (x - dx) * (x - dx) + (y - dy) * (y - dy) < 16) break;
            set(g, x, y, T_SWITCH, 0);
            int const s = (side + 1) & 3;
            for (int in = 1; in <= 2; in++)
                for (int w = -1; w <= 1; w++) {
                    int const tx = dx - DX[side] * in + DX[s] * w, ty = dy - DY[side] * in + DY[s] * w;
                    if (g->tile[ty][tx] == T_FLOOR) g->tile[ty][tx] = T_PLATE;
                }
            break;
        }
    }
    for (int n = rnd(g, 3) == 0 ? 2 : 1; n > 0; n--) {
        if (rnd(g, 100) >= chance[D_VALVE] || !spot(g, r, 1, &x, &y, &d)) continue;
        int run = 0;
        for (int k = 1; k <= 4 && walkable(g->tile[y + DY[d] * k][x + DX[d] * k]); k++) run++;
        if (run >= 3) set(g, x, y, T_VALVE, d);
    }
    if (rnd(g, 100) < chance[D_LEVER] && game_can_breach(g, r)) {
        for (int tries = 0; tries < 12; tries++) {      /* close enough to a door to get out in time */
            if (!spot(g, r, 1, &x, &y, &d)) break;
            int best = 99, dx, dy;
            for (int k = 0; k < 4; k++)
                if (door_of(g, r, k, &dx, &dy)) { int const m = (x > dx ? x - dx : dx - x) + (y > dy ? y - dy : dy - y); if (m < best) best = m; }
            if (best > 4) continue;
            set(g, x, y, T_LEVER, 0);
            break;
        }
    }
    for (int k = D_BARREL; k <= D_BOX; k++)
        for (int n = 0; n < 2; n++)
            if (rnd(g, 100) < chance[k] && spot(g, r, 0, &x, &y, &d)) set(g, x, y, k == D_BARREL ? T_BARREL : T_BOX, T_FLOOR);
}

/* What is wrong with each kind of ship, in a hundred for each room: leak, cable and water, oil, cracks, no air. */
static const uint8_t WRECK[K_COUNT][5] = {
    [K_FREIGHTER] = { 25, 10, 20, 45, 10 }, [K_TANKER] = { 50, 10, 65, 10, 5 }, [K_LINER] = { 25, 50, 10, 25, 10 },
    [K_WARSHIP] = { 25, 45, 30, 20, 15 },   [K_HULK] = { 30, 30, 20, 40, 40 },
};

/* A patch of n tiles growing from x,y over plain floor. */
static void spill(Game *g, int r, int x, int y, int n, int tile)
{
    for (int tries = 0; n > 0 && tries < 90; tries++) {
        if (g->tile[y][x] == T_FLOOR && !(g->flag[y][x] & F_KEEP) && !near_door(g, x, y) && !(g->flag[y][x] & F_LIT)) { g->tile[y][x] = (uint8_t)tile; n--; }
        int const d = (int)rnd(g, 4), nx = x + DX[d], ny = y + DY[d];
        if (nx > room_x(r) && ny > room_y(r) && nx < room_x(r) + ROOM - 1 && ny < room_y(r) + ROOM - 1
            && (g->tile[ny][nx] == T_FLOOR || g->tile[ny][nx] == tile)) { x = nx; y = ny; }
    }
}

static void wreck(Game *g, int r, bool side_room)
{
    const uint8_t *odds = WRECK[g->ship_kind];
    int x, y, d, const_harder = g->danger > 1 ? 0 : -10;                /* the first ship is the soundest */
    if ((int)rnd(g, 100) < odds[0] + const_harder && spot(g, r, 1, &x, &y, &d)
        && walkable(g->tile[y + DY[d]][x + DX[d]]) && walkable(g->tile[y + 2 * DY[d]][x + 2 * DX[d]]))
        set(g, x, y, T_LEAK, d + 4 * (int)rnd(g, RHYTHM));
    if ((int)rnd(g, 100) < odds[1] + const_harder && g->room_kind[r] != R_GALLEY && spot(g, r, 1, &x, &y, &d)) {
        set(g, x, y, T_CABLE, (int)rnd(g, RHYTHM));
        spill(g, r, x + DX[d], y + DY[d], 5 + (int)rnd(g, 5), T_WATER);
    } else if (g->room_kind[r] != R_GALLEY && g->room_kind[r] != R_CRYO && rnd(g, 100) < odds[2] && spot(g, r, 0, &x, &y, &d)) {
        spill(g, r, x, y, 7 + (int)rnd(g, 8), T_OIL);
    }
    if (rnd(g, 100) < odds[3] && spot(g, r, 0, &x, &y, &d)) spill(g, r, x, y, 4 + (int)rnd(g, 6), T_CRACK);
    if (side_room && rnd(g, 100) < odds[4]) {           /* bare of air from the start, and worth it */
        g->breach[r] = AIRLESS;
        for (int i = 0; i < 2; i++) if (spot(g, r, (int)rnd(g, 2), &x, &y, &d)) set(g, x, y, T_SALVAGE, 5 + (int)rnd(g, 4));
    }
}

/* The core door's plate, with a box two pushes away in line. */
static bool place_weight(Game *g, int r)
{
    for (int tries = 0; tries < 200; tries++) {
        int const x = room_x(r) + 1 + (int)rnd(g, 9), y = room_y(r) + 1 + (int)rnd(g, 9), d = (int)rnd(g, 4);
        bool ok = !near_door(g, x, y);
        for (int k = 0; k < 4 && ok; k++) {
            int const tx = x + DX[d] * k, ty = y + DY[d] * k;
            ok = in_room(r, tx, ty) && g->tile[ty][tx] == T_FLOOR && !(g->flag[ty][tx] & F_KEEP) && !(k == 2 && near_door(g, tx, ty));
        }
        if (!ok) continue;
        set(g, x, y, T_WEIGHT, 0);
        set(g, x + DX[d] * 2, y + DY[d] * 2, T_BOX, T_FLOOR);
        g->flag[y][x] |= F_LIT;
        return true;
    }
    return false;
}

/* Something to take, lit, in the middle of a room or as near as there is floor. */
static bool show(Game *g, int room, int tile)
{
    int bx = 0, by = 0, bd = 999;
    bool behind = false;
    for (int y = room_y(room); y < room_y(room) + ROOM; y++)
        for (int x = room_x(room); x < room_x(room) + ROOM; x++) behind |= (g->flag[y][x] & F_FAR) != 0;
    for (int y = 2; y < ROOM - 2; y++) {
        for (int x = 2; x < ROOM - 2; x++) {
            int const wx = room_x(room) + x, wy = room_y(room) + y, m = (x - 5) * (x - 5) + (y - 5) * (y - 5);
            if (g->tile[wy][wx] == T_FLOOR && !(g->flag[wy][wx] & F_KEEP) && (!behind || g->flag[wy][wx] & F_FAR) && m < bd && !(g->vent_x[room] == wx && g->vent_y[room] == wy)) {
                bd = m; bx = wx; by = wy;
            }
        }
    }
    if (bd == 999) return false;
    g->tile[by][bx] = (uint8_t)tile;
    g->flag[by][bx] |= F_LIT;
    for (int d = 0; d < 4; d++) g->flag[by + DY[d]][bx + DX[d]] |= F_LIT;
    return true;
}

static bool put_creature(Game *g, int kind, int room)
{
    for (int tries = 0; tries < 60; tries++) {
        int const x = room_x(room) + 1 + (int)rnd(g, 9), y = room_y(room) + 1 + (int)rnd(g, 9);
        if (g->tile[y][x] != T_FLOOR) continue;
        bool door = false;
        for (int d = 0; d < 4; d++) door |= is_door(g->tile[y + DY[d]][x + DX[d]]);
        if (door) continue;
        if (kind == C_MIMIC) {                  /* where a crate would stand: at a wall, with nothing but floor beside it */
            int wall = 0, other = 0;
            for (int d = 0; d < 4; d++) { int const t = g->tile[y + DY[d]][x + DX[d]]; wall += t == T_WALL; other += t != T_WALL && t != T_FLOOR; }
            if (!wall || other) continue;
        }
        Creature *c = &g->c[kind];
        c->on = 1;
        c->kind = (uint8_t)kind;
        c->hp = kind == C_STALKER || kind == C_MIMIC ? 3 : kind == C_LISTENER ? 2 : kind == C_CRAWLER || kind == C_SHADE ? 2 : 4;
        c->state = kind == C_SLEEPER || kind == C_MIMIC ? S_ASLEEP : S_PATROL;
        c->x = c->tx = (uint8_t)x;
        c->y = c->ty = (uint8_t)y;
        c->dir = (uint8_t)rnd(g, 4);
        return true;
    }
    return false;
}

typedef struct { uint8_t ring[CY_NODES], from_air[ROOMS]; int n, air, part, key; uint16_t longway; } Layout;   /* ring: the round walked */

static void walls(Game *g, const Links *l, const uint8_t (*want)[2])
{
    for (int r = 0; r < ROOMS; r++) {
        if (!g->room_kind[r]) continue;
        for (int i = 0; i < ROOM; i++) {
            g->tile[room_y(r)][room_x(r) + i] = g->tile[room_y(r) + ROOM - 1][room_x(r) + i] = T_WALL;
            g->tile[room_y(r) + i][room_x(r)] = g->tile[room_y(r) + i][room_x(r) + ROOM - 1] = T_WALL;
        }
    }
    for (int r = 0; r < ROOMS; r++) {
        for (int d = DIR_E; d <= DIR_S; d++) {          /* each once */
            if (!l->link[r][d]) continue;
            int at = 3 + (int)rnd(g, 5);
            if (want && want[r][d == DIR_S]) at = want[r][d == DIR_S];
            g->tile[room_y(r) + (d == DIR_S ? ROOM - 1 : at)][room_x(r) + (d == DIR_E ? ROOM - 1 : at)] = l->link[r][d];
        }
    }
}

/* The airlock hatch in an outside wall, and you before it. */
static bool hatch(Game *g, int air)
{
    for (int k = 0, d = (int)rnd(g, 4); k < 4; k++, d = (d + 1) & 3) {
        int const o = neighbour(air, d);
        if (o >= 0 && g->room_kind[o]) continue;
        int const at = ROOM / 2, x = room_x(air) + (d == DIR_E ? ROOM - 1 : d == DIR_W ? 0 : at);
        int const y = room_y(air) + (d == DIR_S ? ROOM - 1 : d == DIR_N ? 0 : at);
        g->tile[y][x] = T_AIRLOCK;
        g->px = (uint8_t)(x - DX[d]);
        g->py = (uint8_t)(y - DY[d]);
        g->tile[g->py][g->px] = T_FLOOR;
        g->dir = (uint8_t)((d + 2) & 3);
        g->room = (uint8_t)air;
        return true;
    }
    return false;
}

static bool layout_ring(Game *g, Layout *t)
{
    uint8_t *ring = t->ring, away[ROOMS], first[ROOMS];
    Links l;
    int const n = make_ring(g, ring), want = n + 1 + (int)rnd(g, 3);
    int rooms = n, part = -1;

    memset(&l, 0, sizeof l);
    for (int i = 0; i < n; i++) g->room_kind[ring[i]] = R_CORRIDOR;

    /* The locked room touches the loop in two places: the locked door and, later, the way out. */
    int cand[ROOMS], cn = 0;
    for (int r = 0; r < ROOMS; r++) if (!g->room_kind[r] && near_rooms(g, r) >= 2) cand[cn++] = r;
    if (!cn) {      /* the thin loops: beside a corner there is only one, so take a second side room along */
        for (int r = 0; r < ROOMS; r++) if (!g->room_kind[r] && near_rooms(g, r) == 1) cand[cn++] = r;
        if (!cn) return false;
    }
    part = cand[rnd(g, (uint32_t)cn)];
    g->room_kind[part] = R_ENGINE;
    rooms++;
    if (near_rooms(g, part) < 2) {
        int with = -1;                                  /* a new side room beside both the loop and the locked room */
        for (int d = 0; d < 4; d++) {
            int const o = neighbour(part, d);
            if (o < 0 || g->room_kind[o]) continue;
            g->room_kind[part] = R_NONE;
            if (near_rooms(g, o)) with = o;
            g->room_kind[part] = R_ENGINE;
        }
        if (with < 0) return false;
        g->room_kind[with] = R_CORRIDOR;
        rooms++;
    }
    for (int tries = 0; rooms < want && tries < 40; tries++) {
        int const r = (int)rnd(g, ROOMS);
        if (g->room_kind[r] || !near_rooms(g, r)) continue;
        bool ok = false;                                /* next to something other than the locked room */
        for (int d = 0; d < 4; d++) {
            int const o = neighbour(r, d);
            ok |= o >= 0 && o != part && g->room_kind[o];
        }
        if (!ok) continue;
        g->room_kind[r] = R_CORRIDOR;
        rooms++;
    }
    if (rooms < 7) return false;

    for (int i = 0; i < n; i++) {
        int const d = dir_to(ring[i], ring[(i + 1) % n]);
        join(&l, ring[i], d, rnd(g, 100) < 80 ? T_DOOR_OPEN : T_DOOR_SHUT);
    }
    /* Side rooms: one door, or two when they can. */
    for (int pass = 0; pass < 2; pass++) {
        for (int r = 0; r < ROOMS; r++) {
            bool on_ring = false;
            for (int i = 0; i < n; i++) on_ring |= ring[i] == r;
            if (!g->room_kind[r] || on_ring || r == part) continue;
            for (int k = 0, d = (int)rnd(g, 4); k < 4; k++, d = (d + 1) & 3) {
                int const o = neighbour(r, d);
                if (o < 0 || !g->room_kind[o] || o == part || l.link[r][d]) continue;
                if (pass == 1 && rnd(g, 100) < 35) continue;
                join(&l, r, d, rnd(g, 100) < 40 ? T_DOOR_OPEN : T_DOOR_SHUT);
                break;
            }
        }
    }
    int sides[4], sn = 0;
    for (int d = 0; d < 4; d++) {
        int const o = neighbour(part, d);
        if (o >= 0 && g->room_kind[o]) sides[sn++] = d;
    }
    if (sn < 2) return false;
    int const a = (int)rnd(g, (uint32_t)sn), b = (a + 1 + (int)rnd(g, (uint32_t)sn - 1)) % sn;
    join(&l, part, sides[a], T_DOOR_LOCKED);
    join(&l, part, sides[b], T_DOOR_SEALED);

    walls(g, &l, NULL);

    /* Airlock: on the loop, far from the locked room. Keycard: on the loop, far from both. */
    room_dist(g, part, 0, away, first);
    int air = -1, best = -1;
    for (int i = 0; i < n; i++) {
        int const score = away[ring[i]] * 4 + (int)rnd(g, 4);
        bool outer = false;                             /* it needs an outside wall */
        for (int d = 0; d < 4; d++) {
            int const o = neighbour(ring[i], d);
            outer |= o < 0 || !g->room_kind[o];
        }
        if (outer && away[ring[i]] != 0xFF && score > best) { best = score; air = ring[i]; }
    }
    if (air < 0) return false;
    uint8_t *from_air = t->from_air;
    room_dist(g, air, 0, from_air, first);
    int key = -1;
    best = -1;
    for (int i = 0; i < n; i++) {
        int const r = ring[i], m = from_air[r] < away[r] ? from_air[r] : away[r], score = m * 4 + (int)rnd(g, 7);
        if (r != air && from_air[r] >= 2 && score > best) { best = score; key = r; }
    }
    if (key < 0) return false;

    static const uint8_t KINDS[] = { R_CORRIDOR, R_MEDBAY, R_QUARTERS, R_CARGO, R_ENGINE, R_LAB, R_BRIDGE, R_GALLEY, R_CRYO };
    int const off = (int)rnd(g, 9);
    for (int r = 0, k = 0; r < ROOMS; r++)
        if (g->room_kind[r]) g->room_kind[r] = KINDS[(off + 4 * k++) % 9];
    g->room_kind[air] = R_AIRLOCK;
    g->room_kind[part] = R_CORE;
    g->key_room = (uint8_t)key;
    g->part_room = (uint8_t)part;
    for (int r = 0; r < ROOMS; r++) if (g->room_kind[r]) furnish(g, r);

    if (!hatch(g, air)) return false;

    if (!show(g, part, T_PART)) return false;
    if (g->lock == L_CARD) {
        if (!show(g, key, T_CARD)) return false;
    } else if (g->lock == L_BREAKERS) {
        int other = -1;                                 /* the second one, in the loop room furthest from the first */
        uint8_t from_key[ROOMS];
        room_dist(g, key, 0, from_key, first);
        for (int i = 0; i < n; i++)
            if (ring[i] != key && ring[i] != air && (other < 0 || from_key[ring[i]] > from_key[other])) other = ring[i];
        for (int i = 0; i < 2; i++) {
            int x, y, d;
            if (other < 0 || !spot(g, i ? other : key, 1, &x, &y, &d)) return false;
            set(g, x, y, T_BREAKER, 0);
            g->flag[y][x] |= F_LIT;
        }
        g->breakers = 2;
    } else {
        int next = -1, dx, dy;                          /* the room outside the locked door */
        for (int d = 0; d < 4; d++) if (door_of(g, part, d, &dx, &dy) && g->tile[dy][dx] == T_DOOR_LOCKED) next = neighbour(part, d);
        if (next < 0 || !place_weight(g, next)) return false;
    }
    t->n = n;
    t->air = air;
    t->part = part;
    t->key = key;
    return true;
}

/* The ship from its graph: a room a node, a door only where there is an edge, and each edge's demand built. */
static Graph s_graph;                   /* the last ship's, for whoever wants to print it */
static uint8_t s_cell[CY_NODES];

const Graph *gen_graph(uint8_t cell[CY_NODES])
{
    memcpy(cell, s_cell, sizeof s_cell);
    return &s_graph;
}

static unsigned doors_of(const Game *g, int r)
{
    unsigned m = 0;
    for (int d = 0, x, y; d < 4; d++) if (door_of(g, r, d, &x, &y)) m |= 1U << d;
    return m;
}

/* The shortest way from node a to node b by plain doors, not through `not`; its nodes after a, or -1. */
static int way(const Graph *s, int a, int b, unsigned not, uint8_t *out)
{
    int from[CY_NODES], q[CY_NODES], n = 0;
    memset(from, 0xFF, sizeof from);
    from[a] = a;
    q[n++] = a;
    for (int h = 0; h < n; h++)
        for (int i = 0; i < s->e; i++) {
            const CyEdge *e = &s->edge[i];
            if (e->flags & (CY_ONCE | CY_SEEN | CY_HIDDEN | CY_POWER | CY_FUSED | CY_ONEWAY)) continue;
            int const o = e->a == q[h] ? e->b : e->b == q[h] ? e->a : -1;
            if (o < 0 || from[o] >= 0 || not >> o & 1) continue;
            from[o] = q[h];
            q[n++] = o;
        }
    if (from[b] < 0) return -1;
    int len = 0;
    for (int v = b; v != a; v = from[v]) len++;
    for (int v = b, i = len; v != a; v = from[v]) out[--i] = (uint8_t)v;
    return len;
}

/* A band to be laid: in room r, cutting off the door on side d (the gap: the other doors). */
typedef struct { uint8_t r, d, band; } Plan;
static int s_wanted[PAT_N], s_made[PAT_N];
void gen_counts(int wanted[PAT_N], int built[PAT_N])
{
    memcpy(wanted, s_wanted, sizeof s_wanted);
    memcpy(built, s_made, sizeof s_made);
}

static bool layout_graph(Game *g, Layout *t)
{
    Graph *s = &s_graph;
    uint8_t *cell = s_cell, first[ROOMS];
    Links l;

    cycle_build(g, s, g->wreck, g->lock);
    /* A side way can turn out to be a way past the lock, or the only way back: such a graph is not used.
     * Asked after the fit, which is the cheaper of the two. */
    if (!cycle_fit(g, s, cell) || !cycle_check(s)) return false;
    memset(s_wanted, 0, sizeof s_wanted);
    memset(s_made, 0, sizeof s_made);
    memset(&l, 0, sizeof l);
    int start = 0, core = -1, door = -1;
    for (int v = 0; v < s->n; v++) if (s->has[v] & CH_CORE) core = v;
    if (core < 0) return false;

    static const uint8_t KINDS[] = { R_CORRIDOR, R_MEDBAY, R_QUARTERS, R_CARGO, R_ENGINE, R_LAB, R_BRIDGE, R_GALLEY, R_CRYO };
    int const off = (int)rnd(g, 9);
    for (int v = 0; v < s->n; v++) g->room_kind[cell[v]] = KINDS[(off + 4 * v) % 9];
    g->room_kind[cell[start]] = R_AIRLOCK;
    g->room_kind[cell[core]] = R_CORE;
    t->air = cell[start];
    t->part = cell[core];

    uint8_t doors[ROOMS] = { 0 };                       /* sides with a door */
    for (int i = 0; i < s->e; i++) {
        const CyEdge *e = &s->edge[i];
        if (e->flags & (CY_SEEN | CY_HIDDEN)) continue;
        int const barred = e->flags & (CY_CARD | CY_BREAKERS | CY_WEIGHT), d = dir_to(cell[e->a], cell[e->b]);
        if (barred) door = e->a == core ? e->b : e->a;
        doors[cell[e->a]] |= (uint8_t)(1U << d);
        doors[cell[e->b]] |= (uint8_t)(1U << ((d + 2) & 3));
        join(&l, cell[e->a], d, barred ? T_DOOR_LOCKED : e->flags & CY_POWER ? T_DOOR_SEALED
             : e->flags & CY_ONEWAY ? T_DOOR_JAMMED : rnd(g, 100) < 80 ? T_DOOR_OPEN : T_DOOR_SHUT);
    }
    if (door < 0) return false;

    /* Every band the graph asks for gets its room first, so the doors can be set to leave it space. */
    Plan plan[CY_EDGES];
    int np = 0;
    uint16_t taken = (uint16_t)(1U << t->air | 1U << t->part);
    for (int i = 0; i < s->e; i++) {
        const CyEdge *e = &s->edge[i];
        static const struct { uint16_t flag; uint8_t band, pat; } MAKE[] = {
            { CY_FUSED, B_DEAD, PAT_FUSE }, { CY_ONCE, B_BRIDGE, PAT_BRIDGE }, { CY_DANGER, B_STEAM, PAT_TIMED } };
        for (int k = 0; k < 3; k++) {
            if (!(e->flags & MAKE[k].flag)) continue;
            s_wanted[MAKE[k].pat]++;
            int const flip = (int)rnd(g, 2);
            int end = 0;
            for (; end < 2; end++) {
                int const v = (end ^ flip) ? e->a : e->b, o = v == e->a ? e->b : e->a, r = cell[v];
                if (taken >> r & 1 || !(doors[r] & (doors[r] - 1)) || s->has[v] & CH_BOX) continue;
                plan[np++] = (Plan){ (uint8_t)r, (uint8_t)dir_to(r, cell[o]), MAKE[k].band };
                taken |= (uint16_t)(1U << r);
                break;
            }
            if (end == 2) return false;
        }
    }
    if (s->patterns & 1U << CM_FORESHADOW) {            /* seen across: a gap before a prize, the box on the near side */
        s_wanted[PAT_SEEN]++;
        int const at = (int)rnd(g, s->n);
        int found = -1;
        for (int pass = 0; pass < 2 && found < 0; pass++)
            for (int k = 0; k < s->n && found < 0; k++) {
                int const v = (at + k) % s->n, r = cell[v];
                if (taken >> r & 1 || !(doors[r] & (doors[r] - 1)) || s->has[v] & CH_BOX) continue;
                if (pass || s->has[v] & (CH_CARD | CH_VAULT)) found = v;
            }
        if (found < 0) return false;
        int const r = cell[found];
        /* the near door: the one a walk from the airlock comes in by */
        int dist[CY_NODES], q[CY_NODES], n = 1;
        memset(dist, 0xFF, sizeof dist);
        dist[start] = 0;
        q[0] = start;
        for (int h = 0; h < n; h++)
            for (int i = 0; i < s->e; i++) {
                const CyEdge *e = &s->edge[i];
                int const o = e->a == q[h] ? e->b : e->b == q[h] ? e->a : -1;
                if (o < 0 || dist[o] >= 0 || e->flags & (CY_POWER | CY_HIDDEN)) continue;
                dist[o] = dist[q[h]] + 1;
                q[n++] = o;
            }
        int near = -1, best = 99;
        for (int v = 0; v < s->n; v++)
            for (int d = 0; d < 4; d++)
                if (doors[r] >> d & 1 && neighbour(r, d) == cell[v] && dist[v] >= 0 && dist[v] < best) { best = dist[v]; near = d; }
        if (near < 0) return false;
        plan[np++] = (Plan){ (uint8_t)r, (uint8_t)near, B_GAP };
        taken |= (uint16_t)(1U << r);
        if (!(s->has[found] & CH_CARD)) s->has[found] |= CH_VAULT;
    }
    /* A door on a side wall of a banded room keeps to the end away from the door the band is about. */
    static uint8_t want[ROOMS][2];                      /* [room][0: its east door, 1: its south door] */
    memset(want, 0, sizeof want);
    for (int i = 0; i < np; i++) {
        int const r = plan[i].r, d = plan[i].d;
        /* the gap keeps its one door on the near side, the others keep it on the far side */
        bool const high = d == DIR_E || d == DIR_S;
        int const at = high ? 3 : 7;
        if (d == DIR_E || d == DIR_W) {                 /* band up and down: north and south doors along x */
            if (doors[r] & 1U << DIR_S) want[r][1] = (uint8_t)at;
            if (doors[r] & 1U << DIR_N) want[neighbour(r, DIR_N)][1] = (uint8_t)at;
        } else {
            if (doors[r] & 1U << DIR_E) want[r][0] = (uint8_t)at;
            if (doors[r] & 1U << DIR_W) want[neighbour(r, DIR_W)][0] = (uint8_t)at;
        }
    }
    walls(g, &l, want);
    for (int i = 0; i < np; i++) {                      /* the room of a band is one its rule suits */
        int const r = plan[i].r;
        g->room_kind[r] = plan[i].band == B_DEAD ? R_MEDBAY : plan[i].band == B_BRIDGE ? (rnd(g, 2) ? R_CARGO : R_CRYO)
            : plan[i].band == B_GAP ? (rnd(g, 2) ? R_CARGO : R_CORRIDOR) : rnd(g, 3) == 0 ? R_MEDBAY : rnd(g, 2) ? R_ENGINE : R_CORRIDOR;
        if (plan[i].band == B_STEAM && g->room_kind[r] == R_MEDBAY) plan[i].band = B_WATER;
    }
    for (int i = 0; i < s->e; i++) {                    /* and a barrel must be allowed by a cracked wall */
        const CyEdge *e = &s->edge[i];
        if (!(e->flags & CY_HIDDEN)) continue;
        int const r = cell[e->a], k = g->room_kind[r];
        if (!(taken >> r & 1) && (k == R_GALLEY || k == R_BRIDGE || k == R_QUARTERS)) g->room_kind[r] = R_CORRIDOR;
    }
    for (int r = 0; r < ROOMS; r++) if (g->room_kind[r]) furnish(g, r);
    if (!hatch(g, t->air)) return false;

    for (int i = 0; i < np; i++) {
        int const r = plan[i].r;
        unsigned const rest = doors_of(g, r) & ~(1U << plan[i].d), one = 1U << plan[i].d;
        bool const gap = plan[i].band == B_GAP;
        if (!lay_band(g, r, gap ? one : rest, gap ? rest : one, plan[i].band)) return false;
        if (!gap) for (int y = room_y(r); y < room_y(r) + ROOM; y++)
            for (int x = room_x(r); x < room_x(r) + ROOM; x++) g->flag[y][x] &= (uint8_t)~F_FAR;
        int const pat = gap ? PAT_SEEN : plan[i].band == B_DEAD ? PAT_FUSE : plan[i].band == B_BRIDGE ? PAT_BRIDGE : PAT_TIMED;
        static const uint16_t BIT[PAT_N] = { [PAT_TIMED] = ST_TIMED, [PAT_BRIDGE] = ST_BRIDGE, [PAT_FUSE] = ST_FUSE, [PAT_SEEN] = ST_SEEN };
        s_made[pat]++;
        g->built |= BIT[pat];
    }

    if (!show(g, t->part, T_PART)) return false;
    t->key = cell[door];
    int plates = 0;
    for (int v = 0; v < s->n; v++) {
        int const r = cell[v], has = s->has[v];
        int x, y, d;
        if (has & CH_CARD) { if (!show(g, r, T_CARD)) return false; t->key = r; }
        if (has & (CH_BREAKER0 | CH_BREAKER1)) {
            for (int k = !!(has & CH_BREAKER0) + !!(has & CH_BREAKER1); k > 0; k--) {
                if (!spot(g, r, 1, &x, &y, &d)) return false;
                set(g, x, y, T_BREAKER, 0);
                g->flag[y][x] |= F_LIT;
                g->breakers++;
            }
            t->key = r;
        }
        if (has & CH_FUSE && g->built & ST_FUSE) {
            if (!spot(g, r, 1, &x, &y, &d)) return false;
            set(g, x, y, T_FUSE, 0);
            g->flag[y][x] |= F_LIT;
        }
        if (has & CH_BOX) { s_wanted[PAT_WEIGHT]++; if (!place_weight(g, r)) return false; s_made[PAT_WEIGHT]++; plates++; t->key = r; }
        if (has & CH_VAULT) {
            int piles = 0;
            for (int k = 3; k > 0; k--)
                if (spot(g, r, (int)rnd(g, 2), &x, &y, &d)) { set(g, x, y, T_SALVAGE, 4 + (int)rnd(g, 4) + g->danger); piles++; }
            if (!piles) return false;
            g->built |= ST_VAULT;
        }
    }
    if ((g->lock == L_BREAKERS && g->breakers != 2) || (g->lock == L_WEIGHT && plates != 1)) return false;

    /* Hidden ways: a cracked wall that a blast opens, and a barrel beside it to do it with. */
    for (int i = 0; i < s->e; i++) {
        const CyEdge *e = &s->edge[i];
        if (e->flags & CY_ONEWAY) { g->built |= ST_SHORTCUT; s_wanted[PAT_SHORTCUT]++; s_made[PAT_SHORTCUT]++; }
        if (!(e->flags & CY_HIDDEN)) continue;
        s_wanted[PAT_HIDDEN]++;
        bool done = false;
        int const from = (int)rnd(g, 20);
        for (int k = 0; k < 20 && !done; k++) {
            int const c = (from + k) % 20, at = 3 + c % 5, flip = c / 5 & 1, turn = c / 10;
            int const r = cell[flip ? e->b : e->a], d = dir_to(r, cell[flip ? e->a : e->b]);
            int const x = room_x(r) + (d == DIR_E ? ROOM - 1 : d == DIR_W ? 0 : at);
            int const y = room_y(r) + (d == DIR_S ? ROOM - 1 : d == DIR_N ? 0 : at);
            int const side = (d + (turn ? 3 : 1)) & 3, bx = x - DX[d] + DX[side], by = y - DY[d] + DY[side];
            bool fine = !is_door(g->tile[y][x]) && g->tile[y][x] != T_AIRLOCK && g->tile[by][bx] != T_AIRLOCK
                && !(g->flag[by][bx] & (F_KEEP | F_BAND)) && g->tile[by][bx] != T_BOX;
            for (int j = 1; j <= 2; j++)
                fine = fine && !(g->flag[y - j * DY[d]][x - j * DX[d]] & F_BAND) && !(g->flag[y + j * DY[d]][x + j * DX[d]] & F_BAND);
            if (!fine) continue;
            for (int j = 1; j <= 2; j++) {                      /* floor on both sides of the crack */
                g->tile[y - j * DY[d]][x - j * DX[d]] = T_FLOOR;
                g->tile[y + j * DY[d]][x + j * DX[d]] = T_FLOOR;
                g->flag[y - j * DY[d]][x - j * DX[d]] |= F_KEEP;
                g->flag[y + j * DY[d]][x + j * DX[d]] |= F_KEEP;
            }
            g->tile[y][x] = T_WEAK_WALL;
            set(g, bx, by, T_BARREL, T_FLOOR);
            g->flag[by][bx] |= F_KEEP;
            done = true;
        }
        if (!done) return false;
        s_made[PAT_HIDDEN]++;
        g->built |= ST_HIDDEN;
    }

    /* The round: out by one way, back by another, never over a bridge. */
    uint8_t out[CY_NODES], home[CY_NODES];
    int const a = way(s, start, door, 0, out);
    if (a < 0) return false;
    unsigned used = 0;
    for (int i = 0; i + 1 < a; i++) used |= 1U << out[i];
    int const b = way(s, door, start, used, home);
    t->n = 0;
    for (int i = 0; i < a && t->n < 12; i++) t->ring[t->n++] = cell[out[i]];
    for (int i = 0; i < b && t->n < 12; i++) t->ring[t->n++] = cell[home[i]];
    for (int i = 0; i < s->e; i++)                              /* the rooms of the long arc */
        if (s->edge[i].flags & CY_LONG) t->longway |= (uint16_t)(1U << cell[s->edge[i].a] | 1U << cell[s->edge[i].b]);
    t->longway &= (uint16_t)~(1U << t->air | 1U << t->part);
    room_dist(g, t->air, 0, t->from_air, first);
    g->built |= (uint16_t)(s->nests > 1 ? ST_NESTED : 0);
    return true;
}

/* Who is aboard, a bit for each kind: any of them on any wreck, as many as the danger, all equally likely. Drawn from the
 * ship's seed and not from its dice, so a ship built anew because one didn't fit keeps the ones that are hard to place. */
int creatures_of(uint32_t seed, int danger)
{
    uint32_t h = seed * 0x9E3779B9U ^ 0x5BD1E995U;
    int crew = 0;
    for (int n = danger; n > 0; ) {
        h ^= h >> 15; h *= 0x2C1B3C6DU; h ^= h >> 13;
        int const kind = (int)((h >> 8) % C_KINDS);
        if (crew >> kind & 1) { h += 0x6D2B79F5U; continue; }
        crew |= 1 << kind;
        if (danger > 1 || (kind != C_SLEEPER && kind != C_MIMIC)) n--;      /* one that only waits for you brings company */
        else if (crew & (1 << C_SLEEPER | 1 << C_MIMIC) & ~(1 << kind)) crew &= ~(1 << kind);       /* but not another such */
    }
    return crew;
}

bool generate(Game *g)
{
    Layout t = { 0 };
    if (!(GRAPH_GEN ? layout_graph(g, &t) : layout_ring(g, &t))) return false;
    const uint8_t *ring = t.ring, *from_air = t.from_air;
    int const n = t.n, air = t.air, part = t.part, key = t.key;

    /* A crate is a choice, not a chore: few, never empty, one to a room before any gets a second. */
    static const uint8_t LOOT[K_COUNT][8] = {
        [K_FREIGHTER] = { IT_NOISE, IT_AIR, IT_MEDKIT, IT_MINE, IT_NOISE, IT_ROUND, IT_AIR, IT_MINE },
        [K_TANKER]    = { IT_NOISE, IT_AIR, IT_ROUND, IT_MEDKIT, IT_ROUND, IT_NOISE, IT_AIR, IT_MINE },
        [K_LINER]     = { IT_NOISE, IT_MEDKIT, IT_AIR, IT_MEDKIT, IT_NOISE, IT_MINE, IT_AIR, IT_ROUND },
        [K_WARSHIP]   = { IT_MINE, IT_ROUND, IT_MEDKIT, IT_MINE, IT_AIR, IT_ROUND, IT_NOISE, IT_MINE },
        [K_HULK]      = { IT_NOISE, IT_AIR, IT_MEDKIT, IT_MINE, IT_AIR, IT_NOISE, IT_ROUND, IT_MEDKIT },
    };
    int const loot = 5 + g->danger;
    uint8_t has[ROOMS] = { 0 };
    for (int i = 0; i < loot; i++) {
        bool put = false;
        for (int tries = 0; tries < 600 && !put; tries++) {
            int const r = i == 0 ? air : (int)rnd(g, ROOMS);        /* the first thing you find is a noisemaker */
            int const x = room_x(r) + 1 + (int)rnd(g, 9), y = room_y(r) + 1 + (int)rnd(g, 9);
            if (g->tile[y][x] != T_CRATE || g->data[y][x] || has[r] > (tries > 400)) continue;
            g->data[y][x] = LOOT[g->ship_kind][i];
            has[r]++;
            put = true;
        }
        if (!put) return false;
    }
    for (int y = 0; y < WORLD; y++)
        for (int x = 0; x < WORLD; x++)
            if (g->tile[y][x] == T_CRATE && !g->data[y][x]) g->tile[y][x] = T_FLOOR;
    bool band[ROOMS] = { false };
    for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) if (g->flag[y][x] & F_BAND) band[room_of(x, y)] = true;
    for (int r = 0; r < ROOMS; r++) if (g->room_kind[r] && r != air && r != part && !band[r]) rig(g, r);
    for (int i = 0, n2 = (g->ship_kind == K_HULK ? 8 : g->ship_kind == K_FREIGHTER ? 6 : 5); i < n2; i++) {
        int const r = (int)rnd(g, ROOMS);
        int x, y, d;
        if (!g->room_kind[r] || r == air || !spot(g, r, (int)rnd(g, 2), &x, &y, &d)) { i -= rnd(g, 20) != 0; continue; }
        set(g, x, y, T_SALVAGE, 4 + (int)rnd(g, 4) + g->danger);
    }
    if (g->ship_kind == K_HULK)
        for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) g->flag[y][x] &= (uint8_t)~F_LIT;
    for (int r = 0; r < ROOMS; r++) {
        bool on_ring = false;
        for (int i = 0; i < n; i++) on_ring |= ring[i] == r;
        if (g->room_kind[r] && r != air && r != part && !band[r]) wreck(g, r, !on_ring);
    }
    int tx, ty;
    if (!find(g, T_TERMINAL, -1, &tx, &ty)) return false;

    for (int y = room_y(air); y < room_y(air) + ROOM; y++)          /* the first thing to go to glows */
        for (int x = room_x(air); x < room_x(air) + ROOM; x++)
            if (g->tile[y][x] == T_TERMINAL) g->flag[y][x] |= F_LIT | F_SEEN;

    /* Vents: a crawler's network needs neighbours. Drop the lonely ones. */
    for (int r = 0; r < ROOMS; r++) {
        if (r == air) g->vent_x[r] = g->vent_y[r] = 0;
    }
    for (int r = 0; r < ROOMS; r++) {
        if (!g->vent_x[r]) continue;
        int linked = 0;
        for (int d = 0; d < 4; d++) { int const o = neighbour(r, d); linked += o >= 0 && g->vent_x[o]; }
        if (linked) g->tile[g->vent_y[r]][g->vent_x[r]] = T_VENT;
        else g->vent_x[r] = g->vent_y[r] = 0;
    }

    /* Even with every cracked floor gone, everything must be reachable. What is walled in gets filled in;
     * only what the run needs is worth a new ship. */
    static Game worn;
    for (int pass = 0; ; pass++) {
        worn = *g;
        for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) if (worn.tile[y][x] == T_CRACK) worn.tile[y][x] = T_HOLE;
        const uint16_t *d = path_to(&worn, g->px, g->py, P_SHUT | P_JAM | P_LOCK);
        int fixed = 0;
        for (int y = 0; y < WORLD; y++) {
            for (int x = 0; x < WORLD; x++) {
                int const t = worn.tile[y][x];
                bool const lost = walkable(t) ? AT(d, x, y) == FAR
                    : (t == T_CRATE || t == T_LOCKER || t == T_TERMINAL || t == T_PART || t == T_CARD || t == T_VALVE || t == T_SWITCH
                       || t == T_LEVER || t == T_BREAKER || t == T_FUSE) && reach(d, x, y) == FAR;
                if (!lost) continue;
                if (pass > 2 || is_door(t) || t == T_PART || t == T_CARD || t == T_BREAKER || t == T_FUSE || t == T_WEIGHT || t == T_TERMINAL) return false;
                fixed++;
                if (pass == 0) {                        /* first try: the floor of that room holds after all */
                    int const r = room_of(x, y);
                    for (int cy = room_y(r) + 1; cy < room_y(r) + ROOM - 1; cy++)
                        for (int cx = room_x(r) + 1; cx < room_x(r) + ROOM - 1; cx++)
                            if (g->tile[cy][cx] == T_CRACK && !(g->flag[cy][cx] & F_BAND)) g->tile[cy][cx] = T_FLOOR;
                } else {
                    if (t == T_VENT) { int const r = room_of(x, y); g->vent_x[r] = g->vent_y[r] = 0; }
                    set(g, x, y, T_MACHINE, 0);
                }
            }
        }
        if (!fixed) break;
    }
    if (route_cost(&worn) < 0) return false;

    /* The door that jams: on the loop, and never the only way home. */
    for (int tries = 0; tries < 12 && !g->jam_x; tries++) {
        int const i = (int)rnd(g, (uint32_t)n);
        int x, y;
        int const to = dir_to(ring[i], ring[(i + 1) % n]);
        if (to < 0 || !door_of(g, ring[i], to, &x, &y) || g->tile[y][x] == T_DOOR_LOCKED) continue;
        g->jam_x = (uint8_t)x;
        g->jam_y = (uint8_t)y;
        worn.jam_x = g->jam_x;
        worn.jam_y = g->jam_y;
        if (route_cost(&worn) < 0) g->jam_x = g->jam_y = 0;
    }
    worn.jam_x = g->jam_x;
    worn.jam_y = g->jam_y;
    int const route = route_cost(GRAPH_GEN ? &worn : g);     /* a bridge is not counted on */
    if (route < 0) return false;
    int air_now = route * 100 / ROUTE_PCT;
    air_now = air_now < AIR_MIN ? AIR_MIN : air_now > AIR_MAX ? AIR_MAX : air_now;
    if (route * 100 > air_now * ROUTE_PCT_MAX || route * 100 < air_now * ROUTE_PCT_MIN) return false;
    g->air = (int16_t)air_now;

    /* Creatures. */
    int far4 = -1, most = 0;
    for (int r = 0; r < ROOMS; r++) {                           /* on the long way round */
        if (GRAPH_GEN && !(t.longway >> r & 1)) continue;
        if (g->room_kind[r] && r != part && from_air[r] != 0xFF && from_air[r] > most) { most = from_air[r]; far4 = r; }
    }
    int const crew = creatures_of(g->seed, g->danger);
    if (crew >> C_STALKER & 1) {
        if (most < (GRAPH_GEN ? 2 : 3) || !put_creature(g, C_STALKER, far4)) return false;
        Creature *s = &g->c[C_STALKER];
        int const turn = (int)rnd(g, 2);
        for (int i = 0; i < n; i++) s->loop[i] = ring[turn ? n - 1 - i : i];
        s->loop_n = (uint8_t)n;
        for (int i = 0; i < n; i++) if (s->loop[i] == far4) s->loop_i = (uint8_t)i;
    }
    if (crew >> C_LISTENER & 1) {
        int i = -1;
        for (int tries = 0; tries < 40 && i < 0; tries++) {
            int const at = (int)rnd(g, (uint32_t)n);
            if (ring[at] != part && from_air[ring[at]] >= 2 && from_air[ring[at]] != 0xFF && !(crew >> C_STALKER & 1 && ring[at] == far4)) i = at;
        }
        if (i < 0 || !put_creature(g, C_LISTENER, ring[i])) return false;
        Creature *c = &g->c[C_LISTENER];
        for (int k = 0; k < n; k++) c->loop[k] = ring[k];
        c->loop_n = (uint8_t)n;
        c->loop_i = (uint8_t)i;
    }
    if (crew >> C_MIMIC & 1) {
        bool put = false;
        for (int tries = 0; tries < 40 && !put; tries++) {
            int const r = (int)rnd(g, ROOMS);
            put = g->room_kind[r] && r != part && from_air[r] >= 1 && from_air[r] != 0xFF && put_creature(g, C_MIMIC, r);
        }
        if (!put) return false;
    }
    if (crew >> C_CRAWLER & 1) {
        Creature *c = &g->c[C_CRAWLER];
        for (int r = 0; r < ROOMS; r++)
            if (g->vent_x[r] && c->loop_n < 12) c->loop[c->loop_n++] = (uint8_t)r;
        int const i = c->loop_n ? (int)rnd(g, c->loop_n) : 0;
        if (c->loop_n < 3 || from_air[c->loop[i]] < 2 || c->loop[i] == part || !put_creature(g, C_CRAWLER, c->loop[i]))
            return false;
        c->loop_i = (uint8_t)i;
    }
    if (crew >> C_SHADE & 1) {
        int r = -1;
        for (int tries = 0; tries < 40 && r < 0; tries++) {
            int const at = (int)rnd(g, ROOMS);
            if (g->room_kind[at] && at != part && g->room_kind[at] != R_MEDBAY && from_air[at] >= 2 && from_air[at] != 0xFF) r = at;
        }
        if (r < 0 || !put_creature(g, C_SHADE, r)) return false;
    }
    if (crew >> C_SLEEPER & 1) {
        int r = rnd(g, 2) ? key : (int)rnd(g, ROOMS);
        int cx, cy;
        bool const wakes = g->wreck >= 2 && find(g, T_CARD, -1, &cx, &cy);
        if (wakes) r = ring[n - 1 - (int)rnd(g, (uint32_t)(n / 2 + 1))];       /* on the way back */
        if (!g->room_kind[r] || r == part || from_air[r] < (wakes ? 1 : 2) || from_air[r] == 0xFF || !put_creature(g, C_SLEEPER, r))
            return false;
        if (wakes) {
            g->data[cy][cx] = 1;
            g->built |= ST_AWAKE;
        }
    }
    for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) g->flag[y][x] &= (uint8_t)~(F_KEEP | F_BAND | F_FAR);
    return ship_proof(g);       /* boxes pushed for real: nothing is left to hope */
}
