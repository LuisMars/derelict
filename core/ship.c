/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Ship structure: bands that split a room, and the proof that no ship strands you. */
#include <string.h>
#include "internal.h"

/* ------------------------------------------------------------ bands */

static bool door_near(const Game *g, int x, int y)
{
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) if (is_door(g->tile[y + dy][x + dx])) return true;
    return false;
}

/* The tile just inside the door on side d; false when there is none. */
static bool step_in(const Game *g, int r, int d, int *x, int *y)
{
    if (!door_of(g, r, d, x, y)) return false;
    *x -= DX[d];
    *y -= DY[d];
    return true;
}

/* Floor you can walk to from x,y without leaving the room's inside or crossing a band. seen is 9 x 9. */
static void side_of(const Game *g, int r, int x, int y, bool seen[81])
{
    int q[81], n = 0;
    int const ox = room_x(r) + 1, oy = room_y(r) + 1;
    memset(seen, 0, 81 * sizeof *seen);
    seen[(y - oy) * 9 + x - ox] = true;
    q[n++] = (y - oy) * 9 + x - ox;
    for (int h = 0; h < n; h++) {
        for (int k = 0; k < 4; k++) {
            int const cx = q[h] % 9 + DX[k], cy = q[h] / 9 + DY[k];
            if (cx < 0 || cy < 0 || cx > 8 || cy > 8 || seen[cy * 9 + cx]) continue;
            int const t = g->tile[oy + cy][ox + cx];
            if (!walkable(t) || t == T_WATER || t == T_CRACK || (g->flag[oy + cy][ox + cx] & F_BAND)) continue;
            seen[cy * 9 + cx] = true;
            q[n++] = cy * 9 + cx;
        }
    }
}

/* The room's tile at `a` across and `b` along a band that runs up and down (vert) or left and right. */
static void place(int r, bool vert, int a, int b, int *x, int *y)
{
    *x = room_x(r) + (vert ? a : b);
    *y = room_y(r) + (vert ? b : a);
}

static void clear(Game *g, int r, int x, int y)
{
    if (g->vent_x[r] == x && g->vent_y[r] == y) g->vent_x[r] = g->vent_y[r] = 0;
    g->tile[y][x] = T_FLOOR;
    g->data[y][x] = 0;
    g->flag[y][x] |= F_KEEP;
}

static bool try_band(Game *g, int r, unsigned a_doors, unsigned b_doors, int kind, bool vert, int k, bool flip)
{
    int const w = kind == B_GAP || kind == B_STEAM ? 1 : 2;
    int x, y;
    for (int d = 0; d < 4; d++) {               /* the doors on their sides of the line; flip: side a is the high one */
        if (!((a_doors | b_doors) >> d & 1)) continue;
        if (!step_in(g, r, d, &x, &y)) return false;
        int const at = vert ? x - room_x(r) : y - room_y(r);
        bool const low = (a_doors >> d & 1) != (unsigned)flip;
        if (low ? at >= k : at < k + w) return false;
    }
    for (int i = 0; i < w; i++)
        for (int j = 1; j <= 9; j++) {
            place(r, vert, k + i, j, &x, &y);
            if (door_near(g, x, y)) return false;
        }
    int const lane = flip ? k + w : k - 1, far = flip ? k - 1 : k + w, into = flip ? -1 : 1;
    /* A gap needs its box: two pushes back from the hole if there is room, else one, and a step to push from. */
    int box = 0, row = 0;
    if (kind == B_GAP) {
        int const start = (int)rnd(g, 9);
        for (int back = 2; back >= 1 && !row; back--) {
            int const at = k - into * back, me = at - into;
            if (me < 1 || me > 9) continue;
            for (int i = 0; i < 9 && !row; i++) {
                int const j = 1 + (start + i) % 9;
                place(r, vert, at, j, &x, &y);
                if (door_near(g, x, y)) continue;
                box = at;
                row = j;
            }
        }
        if (!row) return false;
    }
    static Game was;
    was = *g;
    for (int j = 1; j <= 9; j++) {
        place(r, vert, lane, j, &x, &y); clear(g, r, x, y);
        place(r, vert, far, j, &x, &y);  clear(g, r, x, y);
        for (int i = 0; i < w; i++) {
            place(r, vert, k + i, j, &x, &y);
            clear(g, r, x, y);
            g->flag[y][x] |= F_BAND;
            if (kind == B_GAP || kind == B_BRIDGE) g->tile[y][x] = T_HOLE;
            else if (kind != B_STEAM) g->tile[y][x] = T_WATER;
        }
    }
    if (kind == B_BRIDGE) {                             /* one way over, two boards long */
        int const j = 3 + (int)rnd(g, 5);
        for (int i = 0; i < w; i++) { place(r, vert, k + i, j, &x, &y); g->tile[y][x] = T_CRACK; }
    } else if (kind == B_WATER || kind == B_DEAD) {     /* the cable hangs at one end, against the wall */
        place(r, vert, k, 1, &x, &y);
        g->tile[y][x] = T_CABLE;
        g->data[y][x] = (uint8_t)(kind == B_DEAD ? CABLE_STEADY : rnd(g, RHYTHM));
    } else if (kind == B_STEAM) {                       /* a pipe at each end, and something between their reaches */
        int const phase = (int)rnd(g, RHYTHM);
        place(r, vert, k, 1, &x, &y);
        g->tile[y][x] = T_LEAK;
        g->data[y][x] = (uint8_t)((vert ? DIR_S : DIR_E) + 4 * phase);
        place(r, vert, k, 9, &x, &y);
        g->tile[y][x] = T_LEAK;
        g->data[y][x] = (uint8_t)((vert ? DIR_N : DIR_W) + 4 * phase);
        place(r, vert, k, 5, &x, &y);
        g->tile[y][x] = T_MACHINE;
    } else {                                            /* the box, its lane and the step behind it */
        for (int at = box - into; at != k; at += into) { place(r, vert, at, row, &x, &y); clear(g, r, x, y); }
        place(r, vert, box, row, &x, &y);
        g->tile[y][x] = T_BOX;
        g->data[y][x] = T_FLOOR;
    }
    /* Each side holds together, and the two do not meet. */
    bool seen[2][81];
    for (int s = 0; s < 2; s++) {
        unsigned const doors = s ? b_doors : a_doors;
        int first = -1;
        for (int d = 0; d < 4; d++) {
            if (!(doors >> d & 1) || !step_in(g, r, d, &x, &y)) continue;
            if (first < 0) { first = d; side_of(g, r, x, y, seen[s]); }
            else if (!seen[s][(y - room_y(r) - 1) * 9 + x - room_x(r) - 1]) goto undo;
        }
        if (first < 0) goto undo;
    }
    for (int i = 0; i < 81; i++) {
        if (seen[0][i] && seen[1][i]) goto undo;
        if (seen[1][i]) g->flag[room_y(r) + 1 + i / 9][room_x(r) + 1 + i % 9] |= F_FAR;
    }
    return true;
undo:
    *g = was;
    return false;
}

bool lay_band(Game *g, int r, unsigned a_doors, unsigned b_doors, int kind)
{
    int const start = (int)rnd(g, 28);
    for (int i = 0; i < 28; i++) {
        int const c = (start + i) % 28, k = 2 + c / 4;
        if (k + (kind == B_GAP || kind == B_STEAM ? 0 : 1) > 8) continue;
        if (try_band(g, r, a_doors, b_doors, kind, c & 1, k, c >> 1 & 1)) return true;
    }
    return false;
}

/* ------------------------------------------------------------ proof */

enum { C_PLUG = 0, C_USED = 4, C_FUSE = 1 << 8, C_CARD = 1 << 9, C_BREAK = 1 << 10, C_WEIGHT = 1 << 12, C_PART = 1 << 13 };
enum { STATES = 512 };

typedef struct {
    int gaps, bridges;
    int box[4], hole[4];            /* tile indices: the box of each gap, the hole it plugged */
    int bridge[4];                  /* the room */
    int breaker[2], breakers, card, fuse, part, weight, air;
} Facts;

static uint8_t s_seen[WORLD * WORLD];
#define IX(x, y) ((y) * WORLD + (x))

static bool pass(const Game *g, const Facts *f, unsigned cfg, int x, int y)
{
    int const t = g->tile[y][x], i = IX(x, y);
    for (int k = 0; k < f->gaps; k++) {
        if (i == f->box[k]) return cfg >> (C_PLUG + k) & 1;
        if (i == f->hole[k] && cfg >> (C_PLUG + k) & 1) return true;
    }
    if (t == T_CRACK) return false;                 /* a bridge is crossed as one move; the rest is not counted on */
    if (t == T_WATER) {
        if (cfg & C_FUSE) return true;
        int const r = room_of(x, y);
        for (int cy = room_y(r); cy < room_y(r) + ROOM; cy++)
            for (int cx = room_x(r); cx < room_x(r) + ROOM; cx++)
                if (g->tile[cy][cx] == T_CABLE && g->data[cy][cx] == CABLE_STEADY) return false;
        return true;
    }
    if ((cfg & C_PART) && x == g->jam_x && y == g->jam_y && t != T_DOOR_BROKEN) return false;
    if (walkable(t) || t == T_DOOR_SHUT || t == T_DOOR_BOLTED) return true;
    if (t == T_DOOR_SEALED) return cfg & C_PART;
    if (t == T_DOOR_LOCKED)
        return (cfg & C_PART) || (g->lock == L_CARD && (cfg & C_CARD)) || (cfg & C_WEIGHT)
            || (g->lock == L_BREAKERS && (cfg & C_BREAK) && (cfg & C_BREAK << 1));
    return false;
}

/* Where you can walk from tile `from`; returns the lowest tile reached, which names the region. */
static int flood(const Game *g, const Facts *f, unsigned cfg, int from)
{
    static uint16_t q[WORLD * WORLD];
    int n = 0, low = from;
    memset(s_seen, 0, sizeof s_seen);
    s_seen[from] = 1;
    q[n++] = (uint16_t)from;
    for (int h = 0; h < n; h++) {
        int const x = q[h] % WORLD, y = q[h] / WORLD;
        for (int k = 0; k < 4; k++) {
            int const nx = x + DX[k], ny = y + DY[k], i = IX(nx, ny);
            if (nx < 0 || ny < 0 || nx >= WORLD || ny >= WORLD || s_seen[i] || !pass(g, f, cfg, nx, ny)) continue;
            s_seen[i] = 1;
            q[n++] = (uint16_t)i;
            if (i < low) low = i;
        }
    }
    return low;
}

static bool touched(int i)
{
    int const x = i % WORLD, y = i / WORLD;
    return (x + 1 < WORLD && s_seen[IX(x + 1, y)]) || (x > 0 && s_seen[IX(x - 1, y)])
        || (y + 1 < WORLD && s_seen[IX(x, y + 1)]) || (y > 0 && s_seen[IX(x, y - 1)]);
}

/* ---- One box in one room, pushed for real. */
typedef struct {
    Game g;                             /* a copy with the box lifted off, you in its room and nobody else */
    int r, outside[4], n_out;           /* tile indices just inside the doors you can come in by */
    uint8_t in[WORLD * WORLD];
} Room;
static Room s_room;

/* Inside the room from `from` (or from every door when -1), the box at `box` being solid. */
static void room_flood(const Facts *f, unsigned cfg, int box, int from)
{
    Room *m = &s_room;
    int q[ROOM * ROOM], n = 0;
    for (int y = room_y(m->r); y < room_y(m->r) + ROOM; y++) memset(&m->in[IX(room_x(m->r), y)], 0, ROOM);
#define SEED(I) do { if ((I) != box && !m->in[I]) { m->in[I] = 1; q[n++] = (I); } } while (0)
    if (from >= 0) SEED(from);
    else for (int i = 0; i < m->n_out; i++) SEED(m->outside[i]);
    bool left = from < 0;
    for (int h = 0; h < n; h++) {
        for (int k = 0; k < 4; k++) {
            int const x = q[h] % WORLD + DX[k], y = q[h] / WORLD + DY[k];
            if (!in_room(m->r, x, y) || is_door(m->g.tile[y][x]) || !pass(&m->g, f, cfg, x, y)) continue;
            SEED(IX(x, y));
        }
        for (int i = 0; i < m->n_out && !left; i++)      /* out by one door, in by any other */
            if (q[h] == m->outside[i]) { left = true; for (int j = 0; j < m->n_out; j++) SEED(m->outside[j]); }
    }
#undef SEED
}

/* Push the box at b0 from every position it can reach. target: -1 any hole, else that tile.
 * Returns the tile it ends on when the target is met, -1 otherwise. strand: set when some position
 * would cut a door of this side off. s_seen holds the region you start from. */
static int box_search(const Game *g, const Facts *f, unsigned cfg, int b0, int target, bool *strand)
{
    Room *m = &s_room;
    static uint16_t q[ROOM * ROOM * 5];
    static uint8_t done[WORLD * WORLD];             /* bits: the way the last push went */
    int const bx = b0 % WORLD, by = b0 / WORLD;
    int found = -1;

    m->g = *g;
    for (int i = 0; i < C_KINDS; i++) m->g.c[i].on = 0;
    m->r = room_of(bx, by);
    m->g.room = (uint8_t)m->r;
    int const box_tile = g->tile[by][bx];
    m->g.tile[by][bx] = T_FLOOR;
    m->n_out = 0;
    for (int d = 0, x, y; d < 4; d++)
        if (step_in(g, m->r, d, &x, &y) && s_seen[IX(x, y)]) m->outside[m->n_out++] = IX(x, y);
    if (!m->n_out) return -1;
    memset(done, 0, sizeof done);
    int n = 0;
    q[n++] = (uint16_t)(b0 << 3 | 4);               /* 4: not pushed yet */
    for (int h = 0; h < n; h++) {
        int const b = q[h] >> 3, last = q[h] & 7, x = b % WORLD, y = b / WORLD;
        int const me = last == 4 ? -1 : IX(x - DX[last], y - DY[last]);
        if (strand && last != 4) {                  /* every door of this side still reaches the others */
            room_flood(f, cfg, b, m->outside[0] == b ? m->outside[m->n_out - 1] : m->outside[0]);
            for (int i = 0; i < m->n_out; i++) if (!m->in[m->outside[i]] && m->outside[i] != b) *strand = true;
        }
        for (int k = 0; k < 4; k++) {
            int const sx = x - DX[k], sy = y - DY[k];
            if (!in_room(m->r, sx, sy)) continue;
            room_flood(f, cfg, b, me);
            if (!m->in[IX(sx, sy)]) continue;
            int ex, ey;
            m->g.tile[y][x] = (uint8_t)box_tile;
            bool const moved = push_end(&m->g, x, y, k, &ex, &ey);
            m->g.tile[y][x] = T_FLOOR;
            if (!moved || !in_room(m->r, ex, ey)) continue;
            int const e = IX(ex, ey);
            if (target < 0 ? m->g.tile[ey][ex] == T_HOLE : e == target) { found = e; if (!strand) return found; continue; }
            if (m->g.tile[ey][ex] == T_HOLE || done[e] >> k & 1) continue;
            done[e] |= (uint8_t)(1 << k);
            q[n++] = (uint16_t)(e << 3 | k);
        }
    }
    return found;
}

static void facts(const Game *g, Facts *f)
{
    memset(f, 0, sizeof *f);
    f->card = f->fuse = f->part = f->weight = f->air = -1;
    for (int y = 0; y < WORLD; y++) {
        for (int x = 0; x < WORLD; x++) {
            int const t = g->tile[y][x], i = IX(x, y);
            if (t == T_CARD) f->card = i;
            else if (t == T_FUSE) f->fuse = i;
            else if (t == T_PART || t == T_STAND) f->part = i;
            else if (t == T_WEIGHT) f->weight = i;
            else if (t == T_AIRLOCK) f->air = i;
            else if (t == T_BREAKER && f->breakers < 2) f->breaker[f->breakers++] = i;
        }
    }
    for (int r = 0; r < ROOMS; r++) {
        if (!g->room_kind[r]) continue;
        int hole = 0, crack = 0, box = -1;
        for (int y = room_y(r) + 1; y < room_y(r) + ROOM - 1; y++) {
            for (int x = room_x(r) + 1; x < room_x(r) + ROOM - 1; x++) {
                int const t = g->tile[y][x];
                if (t == T_HOLE) hole++;
                if (t == T_CRACK)
                    for (int k = 0; k < 4; k++) crack += g->tile[y + DY[k]][x + DX[k]] == T_HOLE;
                if (t == T_BOX && box < 0) box = IX(x, y);
            }
        }
        if (crack && f->bridges < 4) f->bridge[f->bridges++] = r;
        else if (hole && box >= 0 && f->gaps < 4) { f->box[f->gaps] = box; f->hole[f->gaps++] = -1; }
    }
}

bool ship_proof(const Game *g)
{
    static uint32_t state[STATES];          /* cfg << 16 | region */
    static uint16_t from[STATES * 8], to[STATES * 8];
    static bool good[STATES];
    static Facts f;
    int ns = 0, ne = 0;

    facts(g, &f);
    if (f.air < 0 || f.part < 0) return false;
    /* A wasted box cuts nothing off, wherever it ends up. */
    unsigned const all = C_PART | C_CARD | C_FUSE | C_BREAK | C_BREAK << 1;
    for (int k = 0; k < f.gaps; k++) {
        flood(g, &f, all, IX(g->px, g->py));
        bool strand = false;
        box_search(g, &f, all, f.box[k], -1, &strand);
        if (strand) return false;
    }
    int const start = flood(g, &f, 0, IX(g->px, g->py));
    state[ns++] = (uint32_t)start;
    for (int s = 0; s < ns; s++) {
        unsigned const cfg = state[s] >> 16;
        int const at = (int)(state[s] & 0xFFFF);
        unsigned next_cfg[16];
        int next_at[16], nn = 0;
#define GO(C, A) do { if (nn < 16) { next_cfg[nn] = (C); next_at[nn++] = (A); } } while (0)
        flood(g, &f, cfg, at);
        good[s] = (cfg & C_PART) && touched(f.air);
        if (f.card >= 0 && !(cfg & C_CARD) && touched(f.card)) GO(cfg | C_CARD, at);
        if (f.fuse >= 0 && !(cfg & C_FUSE) && touched(f.fuse)) GO(cfg | C_FUSE, at);
        for (int k = 0; k < f.breakers; k++)
            if (!(cfg & C_BREAK << k) && touched(f.breaker[k])) GO(cfg | (unsigned)C_BREAK << k, at);
        if (!(cfg & C_PART) && touched(f.part)) {        /* you stand beside it: the jam may cut the rest off */
            int by = 0;
            for (int d = 0; d < 4; d++) {
                int const i = IX(f.part % WORLD + DX[d], f.part / WORLD + DY[d]);
                if (s_seen[i]) by = i;
            }
            GO(cfg | C_PART, by);
        }
        for (int k = 0; k < f.bridges; k++) {
            if (cfg >> (C_USED + k) & 1) continue;
            int const r = f.bridge[k];
            int here = -1, there = -1;
            for (int y = room_y(r) + 1; y < room_y(r) + ROOM - 1; y++)
                for (int x = room_x(r) + 1; x < room_x(r) + ROOM - 1; x++) {
                    if (g->tile[y][x] != T_CRACK) continue;
                    for (int d = 0; d < 4; d++) {
                        int const nx = x + DX[d], ny = y + DY[d];
                        if (!pass(g, &f, cfg, nx, ny)) continue;
                        if (s_seen[IX(nx, ny)]) here = IX(nx, ny);
                        else there = IX(nx, ny);
                    }
                }
            if (here >= 0 && there >= 0) GO(cfg | 1U << (C_USED + k), there);
        }
        for (int k = 0; k < f.gaps; k++) {
            if (cfg >> (C_PLUG + k) & 1) continue;
            flood(g, &f, cfg, at);
            int const e = box_search(g, &f, cfg, f.box[k], -1, NULL);
            if (e < 0) continue;
            f.hole[k] = e;
            GO(cfg | 1U << (C_PLUG + k), at);
        }
        if (g->lock == L_WEIGHT && !(cfg & (C_WEIGHT | C_PART)) && f.weight >= 0) {
            int const r = room_of(f.weight % WORLD, f.weight / WORLD);
            bool down = false;
            for (int y = room_y(r) + 1; y < room_y(r) + ROOM - 1 && !down; y++)
                for (int x = room_x(r) + 1; x < room_x(r) + ROOM - 1 && !down; x++) {
                    if (g->tile[y][x] != T_BOX && g->tile[y][x] != T_BARREL) continue;
                    flood(g, &f, cfg, at);
                    down = box_search(g, &f, cfg, IX(x, y), f.weight, NULL) >= 0;
                }
            if (down) GO(cfg | C_WEIGHT, at);
        }
        for (int i = 0; i < nn; i++) {
            uint32_t const v = (uint32_t)next_cfg[i] << 16 | (uint32_t)flood(g, &f, next_cfg[i], next_at[i]);
            int j = 0;
            while (j < ns && state[j] != v) j++;
            if (j == ns) { if (ns == STATES) return false; state[ns++] = v; }
            if (ne == STATES * 8) return false;
            from[ne] = (uint16_t)s;
            to[ne++] = (uint16_t)j;
        }
#undef GO
    }
    for (bool again = true; again;) {       /* who can still get home with it */
        again = false;
        for (int e = ne - 1; e >= 0; e--)
            if (!good[from[e]] && good[to[e]]) good[from[e]] = again = true;
    }
    for (int s = 0; s < ns; s++) if (!good[s]) return false;
    return true;
}
