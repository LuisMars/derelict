/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Part of draw.c: the ship's own equipment, which every menu and band is made of. Dark brushed steel, recessed strips
 * with cut corners, a switch that lights amber when it is chosen, and the two round buttons of the Dot.
 * Amber: your goal and your choice. Teal: information. Red: danger. White: words. */
#pragma once
#include "pixels.h"

#define INK_DARK  RGB(3, 8, 10)
#define EDGE_LO   RGB(4, 9, 11)
#define EDGE_HI   RGB(58, 86, 92)
#define EDGE_MID  RGB(30, 50, 56)
#define STRIP     RGB(9, 20, 24)
#define PLATE     RGB(24, 42, 48)
#define GLOWING   RGB(74, 46, 12)               /* the ground of a lit switch */

static uint8_t glass[SCREEN_H];                 /* the first visible column of each row */

/* The brushed steel behind everything, two pixels a byte. */
static bool s_square;                           /* a screen without the Dot's round glass, see draw_corner() */

/* The same steel without its round frame: the middle of the picture, stretched. */
static void steel_square(Pen *fb)
{
    enum { L = 64, T = 64, W = SCREEN_W - 2 * L, H = SCREEN_H - 2 * T };
    for (int y = fb->win.y0; y < fb->win.y1; y++) {
        const uint8_t *q = ground_pixels + (T + y * H / SCREEN_H) * (SCREEN_W / 2);
        uint16_t *p = fb->px + y * SCREEN_W;
        for (int x = fb->win.x0; x < fb->win.x1; x++) { int const u = L + x * W / SCREEN_W; p[x] = ground_palette[q[u >> 1] >> (u & 1) * 4 & 15]; }
    }
}

static void steel(Pen *fb)
{
    if (s_square) { steel_square(fb); return; }
    for (int y = fb->win.y0; y < fb->win.y1; y++) {
        const uint8_t *q = ground_pixels + y * (SCREEN_W / 2) + fb->win.x0 / 2;
        uint16_t *p = fb->px + y * SCREEN_W;
        for (int x = fb->win.x0 & ~1; x < fb->win.x1; x += 2, q++) { p[x] = ground_palette[*q & 15]; p[x + 1] = ground_palette[*q >> 4]; }
    }
}

/* How far in the cut corners reach on row j of h. */
static int cut_in(int j, int h, int cut)
{
    int const k = j < h - 1 - j ? j : h - 1 - j;
    return k < cut ? cut - k : 0;
}

/* A shape with corners cut at 45 degrees: filled, and only its edge. */
static void cut_box(Pen *fb, int x, int y, int w, int h, int cut, uint16_t c)
{
    for (int j = 0; j < h; j++) { int const in = cut_in(j, h, cut); rect(fb, x + in, y + j, w - 2 * in, 1, c); }
}
static void cut_edge(Pen *fb, int x, int y, int w, int h, int cut, int t, uint16_t c)
{
    for (int j = 0; j < h; j++) {
        int const in = cut_in(j, h, cut), n = t + (in > 0);
        if (j < t || j >= h - t) rect(fb, x + in, y + j, w - 2 * in, 1, c);
        else { rect(fb, x + in, y + j, n, 1, c); rect(fb, x + w - in - n, y + j, n, 1, c); }
    }
}

/* The frame of a panel on a screen with straight corners, in place of the one that follows the Dot's glass: a plate with
 * its corners cut, a groove inside its edge, and a rivet in each corner. ticks: marks at the middle of each side. */
static void square_frame(Pen *fb, int x, int y, int w, int h, bool ticks)
{
    enum { CUT = 13 };
    for (int j = 0; j < h; j++) {               /* outside the cut corners the dark behind the plate */
        int const in = cut_in(j, h, CUT);
        rect(fb, x, y + j, in, 1, EDGE_LO); rect(fb, x + w - in, y + j, in, 1, EDGE_LO);
    }
    cut_edge(fb, x, y, w, h, CUT, 1, EDGE_MID);
    rect(fb, x + CUT, y, w - 2 * CUT, 1, EDGE_HI); rect(fb, x, y + CUT, 1, h - 2 * CUT, EDGE_HI);        /* light from the upper left */
    for (int k = 0; k < CUT; k++) rect(fb, x + CUT - k, y + k, 2, 1, EDGE_HI);
    cut_edge(fb, x + 3, y + 3, w - 6, h - 6, CUT - 1, 1, EDGE_LO);
    cut_edge(fb, x + 4, y + 4, w - 8, h - 8, CUT - 1, 1, STRIP);
    for (int k = 0; k < 4; k++) {
        int const rx = k & 1 ? x + w - 17 : x + 13, ry = k & 2 ? y + h - 17 : y + 13;
        rect(fb, rx, ry, 4, 4, EDGE_LO); rect(fb, rx, ry, 3, 3, EDGE_MID); rect(fb, rx, ry, 2, 1, EDGE_HI);
    }
    for (int k = -1; ticks && k < 2; k++) {
        int const at = k * 5;
        rect(fb, x + w / 2 + at, y + 1, 1, k ? 3 : 5, EDGE_MID); rect(fb, x + w / 2 + at, y + h - (k ? 4 : 6), 1, k ? 3 : 5, EDGE_MID);
        rect(fb, x + 1, y + h / 2 + at, k ? 3 : 5, 1, EDGE_MID); rect(fb, x + w - (k ? 4 : 6), y + h / 2 + at, k ? 3 : 5, 1, EDGE_MID);
    }
}

/* Let into the steel: dark, a shadow along its upper edge and light along the lower. */
static void recess(Pen *fb, int x, int y, int w, int h, uint16_t c)
{
    cut_box(fb, x, y, w, h, 6, EDGE_LO);
    cut_box(fb, x + 1, y + 2, w - 2, h - 2, 5, EDGE_MID);
    cut_box(fb, x + 1, y + 2, w - 2, h - 3, 5, c);
}

/* Standing out of it: light above, dark below. */
static void raised(Pen *fb, int x, int y, int w, int h, uint16_t c)
{
    cut_box(fb, x - 1, y - 1, w + 2, h + 3, 6, EDGE_LO);
    cut_box(fb, x, y, w, h, 5, EDGE_HI);
    cut_box(fb, x, y + 1, w, h - 1, 5, c);
}

/* A strip that is lit like a switch. */
static void lit_strip(Pen *fb, int x, int y, int w, int h, bool usable)
{
    uint16_t const edge = usable ? AMBER : DIM_HI, body = usable ? GLOWING : RGB(26, 34, 38);
    cut_box(fb, x, y, w, h, 6, 0);
    for (int j = 1; j < h - 1; j++) {           /* brighter towards the middle */
        int const in = cut_in(j - 1, h - 2, 5) + 1, k = j < h - j ? j : h - j;
        rect(fb, x + in, y + j, w - 2 * in, 1, mix(body, usable ? RGB(140, 88, 24) : RGB(44, 56, 62), k * 20 / h));
    }
    cut_edge(fb, x, y, w, h, 6, 2, edge);
    if (usable) rect(fb, x + 5, y + 8, 4, h - 16, edge);
}

/* Diagonal lines over what cannot be chosen: it reads without colour. */
static void hatched(Pen *fb, int x, int y, int w, int h, uint16_t c)
{
    for (int j = 2; j < h - 2; j++) {
        int const in = cut_in(j, h, 6) + 2, py = y + j;
        if (py < fb->win.y0 || py >= fb->win.y1) continue;
        for (int i = in + (7 - (in + j) % 7) % 7; i < w - in; i += 7) if (x + i >= fb->win.x0 && x + i < fb->win.x1) fb->px[py * SCREEN_W + x + i] = c;
    }
}

/* Black and amber stripes, worn. */
static void hazard(Pen *fb, int x, int y, int w, int h)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            if (y + j < fb->win.y0 || y + j >= fb->win.y1 || x + i < fb->win.x0 || x + i >= fb->win.x1) continue;
            bool const worn = (hash((uint32_t)((x + i) >> 1), (uint32_t)((y + j) >> 1)) & 15) == 0;
            fb->px[(y + j) * SCREEN_W + x + i] = (i + j) % 12 < 6 && !worn ? RGB(206, 142, 40) : RGB(20, 16, 10);
        }
}

/* The Dot's own buttons, as they are: round, with a shine. */
static void knob(Pen *fb, int cx, int cy, int r, bool blue)
{
    disc(fb, cx, cy + 1, r + 2, 0);
    disc(fb, cx, cy, r + 1, blue ? RGB(20, 44, 92) : RGB(92, 20, 18));
    disc(fb, cx, cy, r, blue ? RGB(64, 136, 236) : RGB(222, 66, 54));
    disc(fb, cx, cy + 1, r - 3, blue ? BLUE : RGB(244, 96, 78));
    rect(fb, cx - r / 2, cy - r + 2, r, 2, blue ? RGB(214, 234, 255) : RGB(255, 214, 200));
}

/* A small slot with a lamp behind it. */
static void slot(Pen *fb, int x, int y, int w, int h, bool lit)
{
    rect(fb, x, y, w, h, EDGE_LO);
    rect(fb, x + 1, y + 1, w - 2, h - 2, lit ? RGB(52, 60, 52) : RGB(10, 18, 21));
    rect(fb, x, y + h, w, 1, EDGE_MID);
}
