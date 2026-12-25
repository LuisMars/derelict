/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "internal.h"

/* 0 quiet, 1 about to, 2 blowing: at the end of the turn now being played. */
static int beat(const Game *g, int phase, int lasts)
{
    int const k = (g->turn + phase) % RHYTHM;
    return k < lasts ? 2 : k >= RHYTHM - WARN ? 1 : 0;
}

/* A cable: in its rhythm, live all the time until the fuse is pulled, or dead. */
static int spark_beat(const Game *g, int data)
{
    return data & CABLE_DEAD ? 0 : data & CABLE_STEADY ? 2 : beat(g, data, SPARK);
}

int game_hazard(const Game *g, int x, int y)
{
    int worst = g->fire[y][x] || g->steam[y][x] ? 2 : 0;
    int const t = g->tile[y][x];
    if (!walkable(t)) return 0;
    if (t == T_CRACK && g->data[y][x]) return 2;
    for (int d = 0; d < 4; d++) {               /* a leak up to three tiles off, blowing this way */
        for (int k = 1; k <= 3; k++) {
            int const lx = x - DX[d] * k, ly = y - DY[d] * k;
            if (lx < 0 || ly < 0 || lx >= WORLD || ly >= WORLD) break;
            int const l = g->tile[ly][lx];
            if (l == T_LEAK) {
                if ((g->data[ly][lx] & 3) == d) { int const b = beat(g, g->data[ly][lx] >> 2, BURST); if (b > worst) worst = b; }
                break;
            }
            if (!walkable(l)) break;
        }
    }
    if (t == T_WATER) {
        int const r = room_of(x, y);
        for (int cy = room_y(r); cy < room_y(r) + ROOM; cy++)
            for (int cx = room_x(r); cx < room_x(r) + ROOM; cx++)
                if (g->tile[cy][cx] == T_CABLE) { int const b = spark_beat(g, g->data[cy][cx]); if (b > worst) worst = b; }
    }
    return worst;
}

const int8_t DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };

bool walkable(int t) { return t == T_FLOOR || t == T_DOOR_OPEN || t == T_DOOR_BROKEN || t == T_VENT
                                    || t == T_PLATE || t == T_WEIGHT || t == T_SALVAGE || t == T_MINE || t == T_WATER || t == T_OIL || t == T_CRACK; }
bool is_door(int t)  { return (t >= T_DOOR_OPEN && t <= T_DOOR_SEALED) || t == T_DOOR_BOLTED; }
bool opaque(int t)
{
    return t == T_VOID || t == T_WALL || t == T_LOCKER || t == T_MACHINE || t == T_AIRLOCK || t == T_TERMINAL
        || t == T_DOOR_SHUT || t == T_DOOR_LOCKED || t == T_DOOR_JAMMED || t == T_DOOR_SEALED || t == T_DOOR_BOLTED || t == T_BOX || t == T_WEIGHT_BOX;
}
bool dark(const Game *g, int x, int y) { return opaque(g->tile[y][x]) || g->steam[y][x]; }

int neighbour(int r, int d)
{
    int const x = r % GRID + DX[d], y = r / GRID + DY[d];
    return x < 0 || y < 0 || x >= GRID || y >= GRID ? -1 : y * GRID + x;
}

bool in_room(int r, int x, int y)
{
    int const dx = x - room_x(r), dy = y - room_y(r);
    return dx >= 0 && dy >= 0 && dx < ROOM && dy < ROOM;
}

int room_of(int x, int y)
{
    int gx = x / (ROOM - 1), gy = y / (ROOM - 1);
    if (x % (ROOM - 1) == 0 && gx > 0) gx--;
    if (y % (ROOM - 1) == 0 && gy > 0) gy--;
    return gy * GRID + gx;
}

bool door_of(const Game *g, int r, int d, int *x, int *y)
{
    if (neighbour(r, d) < 0) return false;
    for (int i = 1; i < ROOM - 1; i++) {
        int const tx = room_x(r) + (d == DIR_E ? ROOM - 1 : d == DIR_W ? 0 : i);
        int const ty = room_y(r) + (d == DIR_S ? ROOM - 1 : d == DIR_N ? 0 : i);
        if (is_door(g->tile[ty][tx])) { *x = tx; *y = ty; return true; }
    }
    return false;
}

void room_dist(const Game *g, int from, int shut, uint8_t dist[ROOMS], uint8_t first[ROOMS])
{
    bool changed = true;

    memset(dist, 0xFF, ROOMS);
    memset(first, 0xFF, ROOMS);
    dist[from] = 0;
    while (changed) {               /* 16 rooms: relaxing until nothing moves is plenty */
        changed = false;
        for (int r = 0; r < ROOMS; r++) {
            if (dist[r] == 0xFF) continue;
            for (int d = 0; d < 4; d++) {
                int x, y;
                if (!door_of(g, r, d, &x, &y)) continue;
                int const t = g->tile[y][x], n = neighbour(r, d);
                if (t == T_DOOR_SEALED) continue;
                int const c = dist[r] + 1 + (shut && t != T_DOOR_OPEN && t != T_DOOR_BROKEN);
                if (c < dist[n]) {
                    dist[n] = (uint8_t)c;
                    first[n] = r == from ? (uint8_t)d : first[r];
                    changed = true;
                }
            }
        }
    }
}

static uint8_t s_risky[WORLD][WORLD];       /* filled by path_to() for P_CAREFUL: game_hazard() for the whole ship at once */

/* ever: also what is quiet now but strikes in its time, and rooms without air, so that a way doesn't change with every beat. */
static void find_risks(const Game *g, bool ever)
{
    for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) s_risky[y][x] = g->fire[y][x] || g->steam[y][x] || (ever && g->breach[room_of(x, y)] && !is_door(g->tile[y][x]));
    for (int y = 0; y < WORLD; y++) {
        for (int x = 0; x < WORLD; x++) {
            int const t = g->tile[y][x];
            if (t == T_LEAK && (ever || beat(g, g->data[y][x] >> 2, BURST))) {
                int const d = g->data[y][x] & 3;
                for (int k = 1; k <= 3; k++) {
                    int const nx = x + DX[d] * k, ny = y + DY[d] * k;
                    if (nx < 0 || ny < 0 || nx >= WORLD || ny >= WORLD || !walkable(g->tile[ny][nx])) break;
                    s_risky[ny][nx] = 1;
                }
            } else if (t == T_CABLE && ((ever && g->data[y][x] != CABLE_DEAD) || spark_beat(g, g->data[y][x]))) {
                int const r = room_of(x, y);
                for (int cy = room_y(r); cy < room_y(r) + ROOM; cy++)
                    for (int cx = room_x(r); cx < room_x(r) + ROOM; cx++) if (g->tile[cy][cx] == T_WATER) s_risky[cy][cx] = 1;
            }
        }
    }
}

int step_cost(const Game *g, int x, int y, int how)
{
    if (x < 0 || y < 0 || x >= WORLD || y >= WORLD) return 0;
    if ((how & P_KNOWN) && !(g->flag[y][x] & F_SEEN)) return 0;
    int const t = g->tile[y][x];
    if (walkable(t)) return (how & P_CAREFUL) && (t == T_CRACK || s_risky[y][x]) ? 9 : 1;
    if (t == T_DOOR_SHUT) return how & P_BREAK ? 1 + DOOR_HITS - g->data[y][x] : how & P_SHUT ? 1 : 0;
    if (t == T_DOOR_BOLTED) return how & P_BREAK ? 1 + 2 * DOOR_HITS - g->data[y][x] : how & P_SHUT ? 1 : 0;
    if (t == T_DOOR_JAMMED) return how & (P_BREAK | P_JAM) ? 1 + DOOR_HITS - g->data[y][x] : 0;
    if (t == T_DOOR_LOCKED) return how & P_LOCK ? 2 : 0;
    if (t == T_DOOR_SEALED) return how & P_SEAL ? 1 : 0;
    return 0;
}

static uint16_t s_dist[WORLD * WORLD];
static uint16_t s_queue[WORLD * WORLD];
static uint8_t  s_in[WORLD * WORLD];
static unsigned s_head, s_tail, s_count;

static void relax(int i, unsigned d)
{
    if (d >= s_dist[i]) return;
    s_dist[i] = (uint16_t)d;
    if (s_in[i]) return;
    s_in[i] = 1;
    s_queue[s_tail] = (uint16_t)i;
    s_tail = (s_tail + 1) % (WORLD * WORLD);
    s_count++;
}

const uint16_t *path_to(const Game *g, int x, int y, int how)
{
    memset(s_dist, 0xFF, sizeof s_dist);
    memset(s_in, 0, sizeof s_in);
    s_head = s_tail = s_count = 0;
    if (how & P_CAREFUL) find_risks(g, (how & P_WARY) == P_WARY);
    relax(y * WORLD + x, 0);
    while (s_count) {
        int const i = s_queue[s_head], cx = i % WORLD, cy = i / WORLD;
        s_head = (s_head + 1) % (WORLD * WORLD);
        s_count--;
        s_in[i] = 0;
        int enter = step_cost(g, cx, cy, how);
        if (!enter) enter = 1;                              /* only the target itself can be solid */
        for (int d = 0; d < 4; d++) {
            int const nx = cx + DX[d], ny = cy + DY[d];
            if (step_cost(g, nx, ny, how)) relax(ny * WORLD + nx, s_dist[i] + (unsigned)enter);
        }
        if ((how & P_VENTS) && g->tile[cy][cx] == T_VENT) {
            int const r = room_of(cx, cy);
            for (int d = 0; d < 4; d++) {
                int const n = neighbour(r, d);
                if (n >= 0 && g->vent_x[n]) relax(g->vent_y[n] * WORLD + g->vent_x[n], s_dist[i] + 1U + VENT_TURNS);
            }
        }
    }
    return s_dist;
}

/* Bresenham one way: every tile strictly between must be see-through. */
static bool ray(const Game *g, int x0, int y0, int x1, int y1)
{
    int const dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int const sx = x1 > x0 ? 1 : -1, sy = y1 > y0 ? 1 : -1;
    int err = dx - dy;

    for (;;) {
        int const e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
        if (x0 == x1 && y0 == y1) return true;
        if (dark(g, x0, y0)) return false;
    }
}

/* Either way round counts, so if you can see it, it can see you. */
bool line_clear(const Game *g, int x0, int y0, int x1, int y1)
{
    return (x0 == x1 && y0 == y1) || ray(g, x0, y0, x1, y1) || ray(g, x1, y1, x0, y0);
}

void look(Game *g)
{
    int const rx = room_x(g->room), ry = room_y(g->room);

    for (int y = 0; y < WORLD; y++)
        for (int x = 0; x < WORLD; x++) g->flag[y][x] &= (uint8_t)~F_VIS;
    for (int y = ry; y < ry + ROOM; y++) {
        for (int x = rx; x < rx + ROOM; x++) {
            int const dx = x - g->px, dy = y - g->py;
            if (g->tile[y][x] == T_VOID) continue;
            /* With your lamp on you make out the whole room, so there is something to plan with; what moves in it only
             * the beam shows. Without it you know what is beside you, and what you remember. The core lights itself. */
            if (!g->lamp_off || g->room_kind[g->room] == R_CORE) g->flag[y][x] |= F_SEEN;
            int ex = dx, ey = dy;                       /* leaning brings that side two tiles nearer */
            if (g->lean && !game_dark(g)) {
                int const l = g->lean - 1, along = dx * DX[l] + dy * DY[l];
                if (along > 0) { int const cut = along < 2 ? along : 2; ex -= DX[l] * cut; ey -= DY[l] * cut; }
            }
            if (ex * ex + ey * ey > (game_dark(g) ? 5 : has_gear(g, U_TORCH) ? 40 : VIEW_R * VIEW_R + 2) && !(g->flag[y][x] & F_LIT) && !g->fire[y][x]) continue;
            if (line_clear(g, g->px, g->py, x, y)) g->flag[y][x] |= F_VIS | F_SEEN;
        }
    }
}
