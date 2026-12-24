/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Structure first: a ship as a graph of nested cycles, proved on the graph, then fitted to the 4 x 4 grid.
 * Nothing here touches a tile. */
#include <string.h>
#include "internal.h"

static int node(Graph *s, int has)
{
    s->has[s->n] = (uint8_t)has;
    return s->n++;
}

static void edge(Graph *s, int a, int b, int flags)
{
    s->edge[s->e++] = (CyEdge){ (uint8_t)a, (uint8_t)b, (uint16_t)flags };
}

/* Put a node in the middle of edge i: what bars the way stays on the first half. */
static int split(Graph *s, int i)
{
    int const m = node(s, 0), b = s->edge[i].b, f = s->edge[i].flags;
    int const keep = f & (CY_LONG | CY_ONEWAY);
    /* What bars the way to the core stays on the core's own door. */
    bool const at_core = s->has[b] & CH_CORE;
    s->edge[i].b = (uint8_t)m;
    s->edge[i].flags = (uint16_t)(at_core ? keep : f);
    edge(s, m, b, at_core ? f : keep);
    return m;
}

/* Grid squares alternate, so every loop must have an even number of rooms: split an edge in each odd one. */
static void even_out(Graph *s)
{
    for (int again = 1; again;) {
        uint8_t colour[CY_NODES] = { 1 };
        again = 0;
        for (int pass = 0; pass < CY_NODES; pass++)      /* a spanning tree, two-coloured */
            for (int i = 0; i < s->e; i++) {
                int const a = s->edge[i].a, b = s->edge[i].b;
                if (s->edge[i].flags & CY_SEEN) continue;
                if (colour[a] && !colour[b]) colour[b] = (uint8_t)(3 - colour[a]);
                if (colour[b] && !colour[a]) colour[a] = (uint8_t)(3 - colour[b]);
            }
        for (int i = 0; i < s->e && !again; i++)
            if (!(s->edge[i].flags & CY_SEEN) && colour[s->edge[i].a] == colour[s->edge[i].b] && s->n < CY_NODES && s->e < CY_EDGES) { split(s, i); again = 1; }
    }
}

static int degree(const Graph *s, int v)
{
    int n = 0;
    for (int i = 0; i < s->e; i++) n += (s->edge[i].a == v) + (s->edge[i].b == v);
    return n;
}

/* Room for one more way out of v: the grid gives four, the airlock keeps to two. */
static bool spare(const Graph *s, int v) { return !(s->has[v] & CH_CORE) && degree(s, v) < (s->has[v] & CH_START ? 2 : 4); }

static int between(const Graph *s, int a, int b)
{
    for (int i = 0; i < s->e; i++)
        if ((s->edge[i].a == a && s->edge[i].b == b) || (s->edge[i].a == b && s->edge[i].b == a)) return i;
    return -1;
}

/* A second cycle hung on the first, in one of three shapes: a way round one edge (two new rooms), a way round two
 * (one room), or a cycle of its own put into an edge (three). Edges from `from` on are tried first. */
static bool nest(Game *g, Graph *s, int pattern, int from, int room)
{
    static const uint16_t MARK[CN_KINDS] = { [CN_GUARD] = CY_DANGER, [CN_BRIDGE] = CY_ONCE, [CN_HIDDEN] = CY_HIDDEN,
                                             [CN_SHORTCUT] = CY_ONEWAY, [CN_DANGER] = CY_DANGER };
    for (int tries = 0; tries < 60; tries++) {
        int const shape = (int)rnd(g, 3), lo = from && tries < 20 && from < s->e ? from : 0;
        int const i = lo + (int)rnd(g, (uint32_t)(s->e - lo));
        CyEdge const was = s->edge[i];
        if (was.flags & (CY_CARD | CY_BREAKERS | CY_WEIGHT | CY_FUSED) || was.a >= s->n) continue;
        int const need = shape == 0 ? 2 : shape == 1 ? 1 : 3;
        if (need > room || s->n + need > CY_NODES || s->e + need + 1 > CY_EDGES) continue;
        int keep = was.flags & CY_LONG, out;
        if (shape == 2) {                               /* into the edge: a - in, two ways to out, out - b */
            int const in = node(s, 0), mid = node(s, 0);
            out = node(s, 0);
            s->edge[i] = (CyEdge){ was.a, (uint8_t)in, was.flags };
            edge(s, out, was.b, keep);
            bool const direct = rnd(g, 2);
            if (pattern == CN_SHORTCUT) edge(s, out, in, MARK[pattern]); else edge(s, in, out, MARK[pattern] | keep);
            edge(s, in, mid, keep);
            if (direct) { int const far = out; int const m2 = mid; edge(s, m2, far, keep); split(s, s->e - 1); }
            else edge(s, mid, out, keep);
        } else {
            int a = was.a, b = was.b;
            if (shape == 1) {                           /* two edges a - b - c: a way round both */
                int const j = (int)rnd(g, s->e);
                CyEdge const next = s->edge[j];
                if (j == i || next.flags & (CY_CARD | CY_BREAKERS | CY_WEIGHT | CY_FUSED | CY_SEEN)) continue;
                int const c = next.a == b ? next.b : next.b == b ? next.a : -1;
                if (c < 0 || c == a || s->has[c] & CH_CORE || s->has[b] & CH_CORE) continue;
                keep &= next.flags;
                b = c;
            }
            if (!spare(s, a) || !spare(s, b)) continue;
            int const m = node(s, 0);
            out = m;
            /* The marked way is the new one, so the old is always there. */
            if (pattern == CN_SHORTCUT) edge(s, m, a, CY_ONEWAY); else edge(s, a, m, MARK[pattern] | keep);
            if (shape == 1) edge(s, m, b, keep);
            else {
                int const m2 = node(s, 0);
                edge(s, m, m2, keep);
                edge(s, m2, b, keep);
            }
        }
        /* Its reward: what the outer cycle needs, if it lies on the long way; else something worth the detour. */
        int held = 0;
        if (keep && pattern != CN_HIDDEN && rnd(g, 2))
            for (int v = 0; v < s->n && !held; v++) {
                held = s->has[v] & (CH_CARD | CH_BREAKER0 | CH_BREAKER1 | CH_BOX);
                held &= -held;
                if (held) s->has[v] &= (uint8_t)~held;
            }
        s->has[out] |= (uint8_t)(held ? held : CH_VAULT);
        s->patterns |= (uint16_t)(1U << (CM_KINDS + pattern));
        s->nests++;
        return true;
    }
    return false;
}

/* How much there is to do beyond walking. */
static int deeds(const Graph *s)
{
    int n = !!(s->patterns & 1U << CM_FORESHADOW);
    for (int i = 0; i < s->e; i++) n += !!(s->edge[i].flags & (CY_DANGER | CY_ONCE | CY_FUSED | CY_HIDDEN));
    for (int v = 0; v < s->n; v++) n += !!(s->has[v] & CH_BOX);
    return n;
}

void cycle_build(Game *g, Graph *s, int wreck, int lock)
{
    static const uint8_t ROOMS_MIN[] = { 9, 11, 11, 12, 12 }, ROOMS_MAX[] = { 11, 14, 13, 14, 14 };
    int const w = wreck > 4 ? 4 : wreck;
    memset(s, 0, sizeof *s);

    int main_kind;
    if (lock == L_BREAKERS) main_kind = CM_TWO_KEYS;
    else {
        static const uint8_t PICK[] = { CM_LOCK_KEY, CM_DANGER, CM_FORESHADOW, CM_FUSE };
        main_kind = PICK[rnd(g, w ? 4 : 3)];            /* the fuse from the second wreck */
    }
    s->patterns |= (uint16_t)(1U << main_kind);

    int const want = ROOMS_MIN[w] + (int)rnd(g, (uint32_t)(ROOMS_MAX[w] - ROOMS_MIN[w] + 1));
    int const nests = w == 0 ? 0 : w == 1 ? 1 : w == 2 ? 1 + (int)rnd(g, 2) : 2;
    /* The arcs: a short one and a long one of the same parity, parting at the airlock or a room or two on. */
    int p = 0, a = 1, b = 3;
    int const spread = 1 + (int)rnd(g, 3);              /* rooms left for side ways */
    for (int tries = 0; tries < 30; tries++) {
        int const tp = rnd(g, 2) ? 1 + (int)rnd(g, 2) : 0, ta = 1 + (int)rnd(g, 3), tb = 3 + (int)rnd(g, 5);
        if ((ta + tb) & 1 || tp + ta + tb + 3 > want - nests - spread) continue;
        p = tp; a = ta; b = tb;
        break;
    }
    int const start = node(s, CH_START);
    int fork = start;
    for (int i = 0; i < p; i++) {
        int const v = node(s, 0);
        edge(s, fork, v, 0);
        fork = v;
    }
    int const meet = node(s, 0);
    uint8_t shortway[4], longway[8];
    int at = fork, first_short = s->e;
    for (int i = 0; i < a; i++) {
        int const v = node(s, 0);
        shortway[i] = (uint8_t)v;
        edge(s, at, v, 0);
        at = v;
    }
    edge(s, at, meet, 0);
    at = fork;
    for (int i = 0; i < b; i++) {
        int const v = node(s, 0);
        longway[i] = (uint8_t)v;
        edge(s, at, v, CY_LONG);
        at = v;
    }
    edge(s, at, meet, CY_LONG);

    /* The core door: where the arcs meet, or off the middle of the long one. */
    int const door = rnd(g, 3) ? meet : longway[1 + rnd(g, (uint32_t)(b - 1))];
    int const core = node(s, CH_CORE);
    int const barred = lock == L_CARD ? CY_CARD : lock == L_BREAKERS ? CY_BREAKERS : CY_WEIGHT;
    edge(s, door, core, barred | (main_kind == CM_FUSE ? CY_FUSED : 0));
    int const k = (int)rnd(g, (uint32_t)b);
    if (main_kind == CM_TWO_KEYS) {
        s->has[shortway[rnd(g, (uint32_t)a)]] |= CH_BREAKER0;
        s->has[longway[k]] |= CH_BREAKER1;
    } else {
        s->has[longway[k]] |= lock == L_CARD ? CH_CARD : CH_BOX;        /* a plate holds the door from any room */
    }
    if (main_kind == CM_DANGER) s->edge[first_short + (int)rnd(g, (uint32_t)a + 1)].flags |= CY_DANGER;
    if (main_kind == CM_FUSE) {                         /* two rooms or more from the door it feeds */
        int far[8], n = 0;
        for (int i = 0; i < b; i++) if (longway[i] != door && between(s, longway[i], door) < 0) far[n++] = longway[i];
        s->has[n ? far[rnd(g, (uint32_t)n)] : shortway[0]] |= CH_FUSE;
    }
    /* The way home opens when the power goes: to a room two from the door, so the loop it closes is even. */
    int home[CY_NODES], n = 0;
    for (int v = 0; v < s->n; v++) {
        if (v == start || v == door || v == core || between(s, v, door) >= 0 || !spare(s, v)) continue;
        for (int m = 0; m < s->n; m++)
            if (m != core && between(s, v, m) >= 0 && between(s, m, door) >= 0) { home[n++] = v; break; }
    }
    edge(s, core, n ? home[rnd(g, (uint32_t)n)] : shortway[0], CY_POWER);

    for (int i = 0; i < nests; i++) {
        int const from = w >= 3 && i && rnd(g, 2) ? s->e - 4 : 0;       /* the second inside the first */
        nest(g, s, w == 1 ? (rnd(g, 3) == 0 ? CN_GUARD : rnd(g, 2) ? CN_BRIDGE : CN_DANGER) : (int)rnd(g, CN_KINDS), from, ROOMS_MAX[w] - s->n);
    }
    even_out(s);
    /* There is always something to do, and from the second wreck on two things. */
    for (int tries = 0; deeds(s) < (w ? 2 : 1) && tries < 200; tries++) {
        int const i = (int)rnd(g, s->e);
        if (!(s->edge[i].flags & ~CY_LONG) && !(s->has[s->edge[i].b] & CH_CORE)) s->edge[i].flags |= CY_DANGER;
    }
    /* Plain rooms off the side, up to the size of this wreck. */
    for (int tries = 0; s->n < want && s->n < CY_NODES && s->e < CY_EDGES && tries < 60; tries++) {
        int const v = (int)rnd(g, s->n);
        if (!spare(s, v) || s->has[v] & CH_START) continue;
        int const leaf = node(s, CH_VAULT);
        edge(s, v, leaf, 0);
    }
}

/* ------------------------------------------------------------ the proof on the graph */

enum { MASK = 1 << 10, STATES = CY_NODES * MASK };       /* what you hold or have used up */
enum { M_CARD = 1, M_BRK0 = 2, M_BRK1 = 4, M_FUSE = 8, M_BOX = 16, M_CORE = 32, M_ONCE = 64 };

static int take(int has, int mask)
{
    return mask | (has & CH_CARD ? M_CARD : 0) | (has & CH_BREAKER0 ? M_BRK0 : 0) | (has & CH_BREAKER1 ? M_BRK1 : 0)
        | (has & CH_FUSE ? M_FUSE : 0) | (has & CH_BOX ? M_BOX : 0) | (has & CH_CORE ? M_CORE : 0);
}

/* The state after walking edge i from node v holding mask; -1 when it cannot be done. without: edge flags to ignore. */
static int walk(const Graph *s, int i, int v, int mask, int without)
{
    const CyEdge *e = &s->edge[i];
    int const f = e->flags, to = e->a == v ? e->b : e->b == v ? e->a : -1;
    if (to < 0 || f & (without | CY_SEEN) || (f & CY_ONEWAY && e->a != v)) return -1;
    if (!(mask & M_CORE)) {                              /* with the core the power is off and these stand open */
        if (f & CY_POWER) return -1;
        if (f & CY_CARD && !(mask & M_CARD)) return -1;
        if (f & CY_BREAKERS && (mask & (M_BRK0 | M_BRK1)) != (M_BRK0 | M_BRK1)) return -1;
        if (f & CY_WEIGHT && !(mask & M_BOX)) return -1;
    }
    if (f & CY_FUSED && !(mask & M_FUSE)) return -1;
    if (f & CY_ONCE) {
        int once = 0;
        for (int k = 0; k < i; k++) once += !!(s->edge[k].flags & CY_ONCE);
        if (once > 3 || mask & M_ONCE << once) return -1;
        mask |= M_ONCE << once;
    }
    return to * MASK + take(s->has[to], mask);
}

bool cycle_check(const Graph *s)
{
    static uint16_t queue[STATES];
    static uint8_t seen[STATES];                        /* 1 reachable, 2 can still get home with the core */
    int start = -1;
    for (int i = 0; i < s->n; i++) if (s->has[i] & CH_START) start = i;
    if (start < 0) return false;

    /* Without its long arc the job cannot be done: the answer is not on the short one. */
    for (int pass = 0; pass < 2; pass++) {
        int const without = pass ? 0 : CY_LONG;
        int n = 0;
        memset(seen, 0, sizeof seen);
        queue[n++] = (uint16_t)(start * MASK + take(s->has[start], 0));
        seen[queue[0]] = 1;
        for (int h = 0; h < n; h++)
            for (int i = 0; i < s->e; i++) {
                int const t = walk(s, i, queue[h] / MASK, queue[h] % MASK, without);
                if (t < 0 || seen[t]) continue;
                seen[t] = 1;
                queue[n++] = (uint16_t)t;
            }
        if (!pass) {
            for (int h = 0; h < n; h++) if (queue[h] % MASK & M_CORE) return false;
            continue;
        }
        for (bool again = true; again;) {
            again = false;
            for (int h = n - 1; h >= 0; h--) {
                int const q = queue[h];
                if (seen[q] == 2) continue;
                bool good = q / MASK == start && q % MASK & M_CORE;
                for (int i = 0; i < s->e && !good; i++) {
                    int const t = walk(s, i, q / MASK, q % MASK, 0);
                    good = t >= 0 && seen[t] == 2;
                }
                if (good) { seen[q] = 2; again = true; }
            }
        }
        for (int h = 0; h < n; h++) if (seen[queue[h]] != 2) return false;
    }
    return true;
}

/* ------------------------------------------------------------ onto the grid */

typedef struct {
    const Graph *s;
    uint8_t order[CY_NODES], cell[CY_NODES];
    uint16_t used, down, next[CY_NODES], beside[ROOMS];     /* nodes placed; each node's neighbours; each square's */
    int budget;
} Fit;

static int bits(unsigned m) { int n = 0; for (; m; m &= m - 1) n++; return n; }

static bool place(Game *g, Fit *f, int k)
{
    if (k == f->s->n) return true;
    int const v = f->order[k], start = (int)rnd(g, ROOMS);
    unsigned open = 0xFFFFU & ~f->used;                 /* squares beside every neighbour already down */
    for (unsigned m = f->next[v] & f->down, o = 0; m; m >>= 1, o++) if (m & 1) open &= f->beside[f->cell[o]];
    for (int c = 0; c < ROOMS; c++) {
        int const r = (start + c) % ROOMS;
        if (!(open >> r & 1)) continue;
        if (--f->budget < 0) return false;
        f->cell[v] = (uint8_t)r;
        f->used |= (uint16_t)(1U << r);
        f->down |= (uint16_t)(1U << v);
        bool room = true;                               /* and nobody is left short of squares for the rest */
        for (unsigned m = f->down, o = 0; m && room; m >>= 1, o++)
            if (m & 1) room = bits(f->next[o] & ~f->down) <= bits(f->beside[f->cell[o]] & ~f->used);
        if (room && place(g, f, k + 1)) return true;
        f->used &= (uint16_t)~(1U << r);
        f->down &= (uint16_t)~(1U << v);
    }
    return false;
}

bool cycle_fit(Game *g, const Graph *s, uint8_t cell[CY_NODES])
{
    Fit f = { .s = s, .budget = 2000 };
    int n = 1;
    uint16_t in = 1;
    memset(f.cell, NO_ROOM, sizeof f.cell);
    for (int r = 0; r < ROOMS; r++)
        for (int d = 0; d < 4; d++) if (neighbour(r, d) >= 0) f.beside[r] |= (uint16_t)(1U << neighbour(r, d));
    for (int i = 0; i < s->e; i++) {
        if (s->edge[i].flags & CY_SEEN) continue;
        f.next[s->edge[i].a] |= (uint16_t)(1U << s->edge[i].b);
        f.next[s->edge[i].b] |= (uint16_t)(1U << s->edge[i].a);
    }
    for (int h = 0; h < n; h++)                          /* breadth first, so each is tied down when its turn comes */
        for (int o = 0; o < s->n; o++)
            if (f.next[f.order[h]] >> o & 1 && !(in >> o & 1)) { in |= (uint16_t)(1U << o); f.order[n++] = (uint8_t)o; }
    if (n != s->n || !place(g, &f, 0)) return false;
    memcpy(cell, f.cell, sizeof f.cell);
    return true;
}
