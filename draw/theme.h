/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Part of room.h: what makes each kind of room the place it is, so that its rule shows without words. Nothing here may
 * look like a mark of danger: no outlines on the deck, no red or amber there, and it is as dark as the room around it. */
#pragma once

static const uint16_t GAS[16] = { RGB(40, 40, 20), RGB(48, 48, 22), RGB(58, 56, 26), RGB(68, 66, 30), RGB(78, 76, 34), RGB(88, 86, 38), RGB(98, 96, 42), RGB(110, 106, 48),
    RGB(122, 118, 54), RGB(134, 128, 60), RGB(146, 140, 66), RGB(156, 150, 72), RGB(166, 160, 80), RGB(176, 170, 88), RGB(186, 180, 96), RGB(196, 190, 106) };

static int room_kind(const Game *g) { return g->room_kind[g->room]; }
static bool has_air(const Game *g) { return g->breach[g->room] != AIRLESS; }
static bool gassy(const Game *g) { return room_kind(g) == R_GALLEY && has_air(g) && !(g->burnt >> g->room & 1); }
static int light_at(int x, int y)               /* at a place in the room, in pixels */
{
    return x < 0 || y < 0 || x >= ROOM_PX || y >= ROOM_PX ? 0 : clampi(light_on(x / ART, y / ART), 0, 255);
}

/* Slow banks of something over the deck: they drift, and only light shows them well. */
static void banks(Pen *fb, const App *a, uint32_t now, int n, int size, int least, int most, const uint16_t *ramp)
{
    if (S.black) least = 0;                     /* only where light falls */
    for (int i = 0; i < n; i++) {
        uint32_t const h = hash((uint32_t)i, a->g.room * 31u + 9);
        int const go = a->calm ? 0 : (int)(now / (50 + (h & 31))), x = 40 + (int)((h >> 5 & 511) + (uint32_t)go) % (ROOM_PX - 80), y = 60 + (int)(h >> 15 & 1023) % (ROOM_PX - 130) + isin(go * 3 + (int)(h & 1023)) * 12 / 256;
        if (tile_at(&a->g, room_x(a->g.room) + x / ART, room_y(a->g.room) + y / ART) == T_HOLE || pool_at(&a->g, room_x(a->g.room) + (x + 22) / ART, room_y(a->g.room) + y / ART) == T_HOLE
            || pool_at(&a->g, room_x(a->g.room) + (x - 22) / ART, room_y(a->g.room) + y / ART) == T_HOLE || pool_at(&a->g, room_x(a->g.room) + x / ART, room_y(a->g.room) + (y + 20) / ART) == T_HOLE
            || pool_at(&a->g, room_x(a->g.room) + x / ART, room_y(a->g.room) + (y - 20) / ART) == T_HOLE) continue;        /* it would fall out there */
        int const edge = clampi((x < ROOM_PX / 2 ? x - 40 : ROOM_PX - 40 - x) * 6, 0, 256);         /* they come and go at the walls */
        effect(fb, (h & 1 ? FX_PUFF0_0 : FX_PUFF1_0) + 2 + (int)(h >> 27 & 1), S.ox + x, S.oy + y, size + (int)(h >> 20 & 127), (least + light_at(x, y) * (most - least) / 256) * edge / 256, (int)(h >> 1 & 3), ramp);
    }
}

/* On the walls and over the deck, below whoever is there. */
static void theme_below(Pen *fb, const App *a, uint32_t now)
{
    const Game *g = &a->g;
    int const left = g->breach[g->room];
    if (S.black && !known(g, 2, 0) && !known(g, 8, 0)) return;       /* you have never seen its walls */
    switch (room_kind(g)) {
    case R_BRIDGE:
        for (int w = 0; w < 2; w++) {           /* the two windows: stars, and cracks once they have been hit */
            int const x0 = S.ox + (w ? 247 : 46), y0 = S.oy + 17;
            Pen in = { fb->px, meet(fb->win, (Window){ x0, y0, x0 + 125, y0 + 19 }) };
            for (int i = 0; i < 20; i++) {
                uint32_t const h = hash((uint32_t)i + 50u * (uint32_t)w, 91);
                spot(&in, x0 + (int)((h & 1023) + (a->calm ? 0 : now / 700)) % 125, y0 + (int)(h >> 10) % 19, h >> 28 & 1 ? WHITE : RGB(150, 176, 230), 12 + (int)(h >> 24 & 15) + (a->calm ? 0 : (int)(hash(now / 240, h) & 3)));
            }
            if (!left) continue;
            int const grown = left == AIRLESS ? 4 : clampi(4 - left, 1, 3), cx = x0 + 40 + w * 40, cy = y0 + 9;
            if (left == AIRLESS) for (int k = 0; k < 9; k++) rect(&in, cx - 30 + k * 7, y0 + (k & 1 ? 0 : 16), 5, 3, RGB(120, 150, 170));      /* what is left of the glass */
            else for (int k = 0; k < 7; k++) {
                int x = cx, y = cy, turn = k * 146 + 40;
                for (int s = 0; s < grown * 2; s++) {
                    uint32_t const h = hash((uint32_t)(k * 8 + s), 17u + (uint32_t)w);
                    int const nx = x + icos(turn + (int)(h & 127) - 64) * 12 / 256, ny = y + isin(turn + (int)(h & 127) - 64) * 5 / 256;
                    streak(&in, x, y, nx, ny, RGB(210, 230, 244), 26 - s * 3, false);
                    x = nx; y = ny;
                }
            }
        }
        break;
    case R_MEDBAY:                              /* the lamps of the ceiling, as long as there is power */
        if (S.dying || lit_tile(g, 5, 5))
            for (int k = 0; k < 2; k++) {
                int const x = S.ox + (k ? 262 : 66), v = S.dying ? S.dim : 256;
                rect(fb, x, S.oy + 4, 90, 3, mix(0, RGB(236, 250, 246), v / 8));
                glow(fb, x + 45, S.oy + 8, 60, RGB(200, 240, 232), v / 3);
            }
        break;
    case R_ENGINE:                              /* two wheels on the pipes, turning */
        if (S.black) break;
        for (int k = 0; k < 2; k++) {
            int const cx = S.ox + (k ? 292 : 128), cy = S.oy + 28, turn = a->calm ? 0 : (int)(now / 2) * (k ? -1 : 1);
            disc(fb, cx, cy, 9, RGB(24, 14, 10)); ring(fb, cx, cy, 9, RGB(150, 92, 56), 26);
            for (int s = 0; s < 3; s++) { int const q = turn + s * 341; streak(fb, cx, cy, cx + icos(q) * 8 / 256, cy + isin(q) * 8 / 256, RGB(206, 134, 84), 24, true); }
        }
        break;
    case R_GALLEY:
        if (gassy(g)) {                         /* a burner left on, and what it does not burn */
            int const x = S.ox + 104, y = S.oy + 37;
            for (int k = -2; k <= 2; k++) {
                int const h = 4 + (a->calm ? 1 : (int)(hash(now / 70, (uint32_t)k + 5) & 3));
                streak(fb, x + k * 4, y, x + k * 4, y - h, RGB(80, 150, 255), 22, false);
            }
            glow(fb, x, y - 2, 18, RGB(70, 130, 255), 90);
            banks(fb, a, now, 6, 500, 44, 150, GAS);
        }
        break;
    case R_CRYO: if (has_air(g)) banks(fb, a, now, 6, 480, 30, 120, MIST); break;
    case R_CORE: {                              /* it breathes, and motes rise from it */
        int const cx = S.ox + ROOM_PX / 2, cy = S.oy + ROOM_PX / 2, beat = core_beat(a, now);
        glow(fb, cx, cy, 74, RGB(255, 50, 140), beat * 3 / 4);
        for (int i = 0; i < 14 && !a->calm; i++) {
            uint32_t const h = hash((uint32_t)i, 55);
            int const t = (int)((now + h % 2600) % 2600), q = (int)(h >> 12 & 1023);
            spot(fb, cx + icos(q) * (34 + (int)(h >> 22 & 15)) / 256, cy + isin(q) * 34 / 330 - t / 50, RGB(255, 130, 200), 18 - t * 18 / 2600);
        }
        break;
    }
    default: break;
    }
}

/* In the air, over everybody. */
static void theme_above(Pen *fb, const App *a, uint32_t now)
{
    const Game *g = &a->g;
    int const px = S.who[0].x - room_x(g->room) * ART, py = S.who[0].y - room_y(g->room) * ART;
    if (room_kind(g) == R_CARGO) {              /* nothing lies still: loose straps, and small things that float */
        for (int i = 0; i < 3; i++) {
            uint32_t const h = hash((uint32_t)i, g->room + 70u);
            int const x = S.ox + 60 + i * 130 + (int)(h & 31), y = S.oy + 60 + (int)(h >> 5) % 240, c = (S.black ? 0 : 10) + light_at(x - S.ox, y - S.oy) / 12;
            int ox = x, oy = y;
            for (int s = 1; s < 12; s++) {
                int const w = a->calm ? 0 : (int)(now / 9), nx = x + s * 3 + isin(w + s * 70 + i * 300) * s / 256, ny = y - s * 2 + icos(w * 3 / 4 + s * 90) * s / 256;
                streak(fb, ox, oy, nx, ny, RGB(170, 146, 92), c, true);
                ox = nx; oy = ny;
            }
        }
        for (int i = 0; i < 16; i++) {
            uint32_t const h = hash((uint32_t)i, g->room + 11u);
            int const go = a->calm ? 0 : (int)(now / (70 + (h & 63))), x = 44 + (int)((h >> 6 & 511) + (uint32_t)go) % (ROOM_PX - 90), y = 50 + (int)(h >> 15 & 511) % (ROOM_PX - 110) + isin(go * 5 + (int)(h & 1023)) * 7 / 256;
            int const l = (S.black ? 0 : 6) + light_at(x, y) / 10, z = 2 + (int)(h >> 30);
            uint16_t const c = h >> 28 & 1 ? RGB(150, 156, 150) : RGB(176, 140, 92);
            for (int v = 0; v < z; v++) for (int u = 0; u < z + 1; u++) spot(fb, S.ox + x + u, S.oy + y + v, c, l);
        }
    }
    int const wave = gas_wave(a, now);
    for (int q = 0; q < 22 && wave; q++) {      /* the gas goes up: one front of fire, out from the spark */
        int const x = S.gas_x + icos(q * 1024 / 22) * wave / 256, y = S.gas_y + isin(q * 1024 / 22) * wave / 256;
        if (x > 24 && y > 30 && x < ROOM_PX - 24 && y < ROOM_PX - 40) effect(fb, FX_FLAME0_0 + (q & 3) * 8 + (int)((now / 60 + (unsigned)q) & 7), S.ox + x, S.oy + y - 8, 330, 230, q & 1, FIRE);
    }
    if (room_kind(g) == R_CRYO && has_air(g) && !g->hidden && !a->calm && g->outcome == G_PLAY)
        puff(fb, S.ox + px + HALF + DX[g->dir & 3] * (12 + (int)(now % 2600) / 90), row_y(py) + 12 + DY[g->dir & 3] * 6 - (int)(now % 2600) / 120, hash(now / 2600, 3), (int)(now % 2600), 1100, 130, 150, MIST);      /* your breath */
}

/* The name of the room you step into, over its far wall for a second, unless something there needs the space. */
static void theme_name(Pen *fb, const App *a, uint32_t now)
{
    enum { SHOW = 1150 };
    const Game *g = &a->g;
    int const t = (int)since(now, S.name_ms);
    if (t >= SHOW || S.black || g->breach[g->room] || g->outcome != G_PLAY || a->screen != SCR_PLAY) return;
    for (int k = 0; k < C_KINDS; k++) if (g->c[k].on && game_visible(g, &g->c[k]) && (g->c[k].wind || g->c[k].state == S_HUNT)) return;
    const char *const s = room_name(room_kind(g));
    int const k = a->calm ? 32 : clampi(t < 140 ? t * 32 / 140 : (SHOW - t) * 32 / 260, 0, 32), x = MID - text_w(&font_head, s) / 2, 
        y = ROOM_TOP + (S.side == DIR_N || S.bars[DIR_N] || g->room_kind[g->room] == R_ENGINE ? 93 : 33);      /* below the signs in a door up there */
    for (int j = -2; j <= 2; j += 2) for (int i = -2; i <= 2; i += 2) if (i || j) text(fb, &font_head, x + i, y + j, s, 0);
    text(fb, &font_head, x, y, s, mix(0, WHITE, k));
}
