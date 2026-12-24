/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Part of draw.c: colours, sprites, light and lines on a 16-bit picture. Integer maths, no allocation. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "app.h"
#include "sprites.h"

#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define WHITE   RGB(240, 244, 236)
#define GREY    RGB(196, 212, 212)
#define DIM     RGB(104, 122, 132)
#define DIM_HI  RGB(144, 160, 168)
#define STEEL   RGB(44, 60, 70)
#define TEAL    RGB(88, 232, 210)
#define TEAL_LO RGB(64, 188, 170)
#define TEAL_D  RGB(18, 84, 80)
#define AMBER   RGB(255, 178, 56)
#define DANGER  RGB(255, 112, 96)       /* light enough to stand out from any floor */
#define DANGER_LO RGB(232, 76, 64)
#define BLUE    RGB(112, 180, 255)
#define STAR    RGB(255, 228, 72)

#define HALF (ART / 2)

/* Everything is drawn through a pen: the picture, and the window of it that may be written (x0, y0 inside, x1, y1
 * outside). So a shaking room or a tall sprite never leaves its place, and two cores can each draw their half. */
typedef struct { int x0, y0, x1, y1; } Window;
typedef struct { uint16_t *px; Window win; } Pen;
static Window meet(Window a, Window b)
{
    return (Window){ a.x0 > b.x0 ? a.x0 : b.x0, a.y0 > b.y0 ? a.y0 : b.y0, a.x1 < b.x1 ? a.x1 : b.x1, a.y1 < b.y1 ? a.y1 : b.y1 };
}

static void rect(Pen *fb, int x, int y, int w, int h, uint16_t c)
{
    if (x < fb->win.x0) { w += x - fb->win.x0; x = fb->win.x0; }
    if (y < fb->win.y0) { h += y - fb->win.y0; y = fb->win.y0; }
    if (x + w > fb->win.x1) w = fb->win.x1 - x;
    if (y + h > fb->win.y1) h = fb->win.y1 - y;
    for (int j = 0; j < h; j++) {
        uint16_t *p = fb->px + (y + j) * SCREEN_W + x;
        for (int i = 0; i < w; i++) p[i] = c;
    }
}

static void frame(Pen *fb, int x, int y, int w, int h, int t, uint16_t c)
{
    rect(fb, x, y, w, t, c);
    rect(fb, x, y + h - t, w, t, c);
    rect(fb, x, y, t, h, c);
    rect(fb, x + w - t, y, t, h, c);
}

static void disc(Pen *fb, int cx, int cy, int r, uint16_t c)
{
    for (int y = -r; y <= r; y++) {
        int x = r;
        while (x * x + y * y > r * r + r) x--;
        rect(fb, cx - x, cy + y, 2 * x + 1, 1, c);
    }
}

/* A mix of p and c; k 0..32 is how much of c. */
static uint16_t mix(uint16_t p, uint16_t c, int k)
{
    uint32_t const a = (p | (uint32_t)p << 16) & 0x07E0F81F, b = (c | (uint32_t)c << 16) & 0x07E0F81F;
    uint32_t const r = (a + (((b - a) * (uint32_t)k) >> 5)) & 0x07E0F81F;
    return (uint16_t)(r | r >> 16);
}

/* The baked shadow of a sprite: three strengths. */
static uint16_t shaded(uint16_t p, int k)
{
    int const half = (p >> 1) & 0x7BEF, quarter = (p >> 2) & 0x39E7;
    return (uint16_t)(k == 0 ? half + quarter : k == 1 ? half : quarter + ((p >> 3) & 0x18E3));
}

/* A sprite standing on the tile whose top left corner is x, y, in the colours of pal. */
static void sprite_as(Pen *fb, int id, int x, int y, const uint16_t *pal, int mirror)
{
    const Pic *s = &spr[id];
    const uint8_t *src = spr_data + s->off;
    int const w = s->w;
    x += mirror ? ART - s->x - w : s->x;
    y += s->y;
    int const i0 = x < fb->win.x0 ? fb->win.x0 - x : 0, i1 = x + w > fb->win.x1 ? fb->win.x1 - x : w;
    int const j0 = y < fb->win.y0 ? fb->win.y0 - y : 0, j1 = y + s->h > fb->win.y1 ? fb->win.y1 - y : s->h;
    for (int j = j0; j < j1; j++) {
        const uint8_t *q = src + j * w;
        uint16_t *p = fb->px + (y + j) * SCREEN_W + x;
        for (int i = i0; i < i1; i++) {
            uint8_t const v = q[mirror ? w - 1 - i : i];
            if (!v) continue;
            p[i] = v < SPR_SHADE ? pal[v] : shaded(p[i], v - SPR_SHADE);
        }
    }
}

static void icon(Pen *fb, int id, int x, int y) { sprite_as(fb, id, x, y, spr_palette, 0); }

/* The same shape in one colour, pushed 1 px every way: an outline to draw a sprite on. */
static void rim(Pen *fb, int id, int x, int y, uint16_t c, int mirror)
{
    const Pic *s = &spr[id];
    x += mirror ? ART - s->x - s->w : s->x;
    y += s->y;
    for (int j = 0; j < s->h; j++)
        for (int i = 0; i < s->w; i++) {
            uint8_t const v = spr_data[s->off + (uint32_t)(j * s->w + (mirror ? s->w - 1 - i : i))];
            if (!v || v >= SPR_SHADE) continue;
            for (int k = 0; k < 5; k++) {
                int const px = x + i + (k == 1) - (k == 2), py = y + j + (k == 3) - (k == 4);
                if (px >= fb->win.x0 && px < fb->win.x1 && py >= fb->win.y0 && py < fb->win.y1) fb->px[py * SCREEN_W + px] = c;
            }
        }
}

/* An effect round cx, cy: size 256 is as drawn, cover 256 all of it. The ramp runs from its darkest shade up. */
enum { FLIP_X = 1, FLIP_Y = 2, TURN = 4 };
static void effect(Pen *fb, int id, int cx, int cy, int size, int cover, int how, const uint16_t ramp[16])
{
    const Pic *s = &fx_pic[id];
    if (size < 16 || cover <= 0) return;
    int const sw = how & TURN ? s->h : s->w, sh = how & TURN ? s->w : s->h;
    int ox = how & TURN ? s->y : s->x, oy = how & TURN ? s->x : s->y;
    if (how & FLIP_X) ox = ART - ox - sw;
    if (how & FLIP_Y) oy = ART - oy - sh;
    int const w = sw * size >> 8, h = sh * size >> 8, step = 65536 / size;     /* source steps, 8 bits below the point */
    int const x = cx + ((ox - HALF) * size) / 256, y = cy + ((oy - HALF) * size) / 256;
    int const i0 = x < fb->win.x0 ? fb->win.x0 - x : 0, i1 = x + w > fb->win.x1 ? fb->win.x1 - x : w;
    int const j0 = y < fb->win.y0 ? fb->win.y0 - y : 0, j1 = y + h > fb->win.y1 ? fb->win.y1 - y : h;
    for (int j = j0; j < j1; j++) {
        int v = j * step >> 8;
        if (v >= sh) v = sh - 1;
        if (how & FLIP_Y) v = sh - 1 - v;
        uint16_t *p = fb->px + (y + j) * SCREEN_W + x;
        for (int i = i0; i < i1; i++) {
            int u = i * step >> 8;
            if (u >= sw) u = sw - 1;
            if (how & FLIP_X) u = sw - 1 - u;
            uint8_t const t = spr_data[s->off + (uint32_t)(how & TURN ? u * s->w + v : v * s->w + u)];
            if (t) p[i] = mix(p[i], ramp[t & 15], ((t >> 4) * cover * 17) >> 11);
        }
    }
}

static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

/* Light added round cx, cy: what is there gets brighter and takes the colour. k: strength, 256 is strong. */
static void glow(Pen *fb, int cx, int cy, int r, uint16_t colour, int k)
{
    if (r < 2 || k <= 0) return;
    int const x0 = cx - r < fb->win.x0 ? fb->win.x0 : cx - r, x1 = cx + r >= fb->win.x1 ? fb->win.x1 : cx + r + 1;
    int const y0 = cy - r < fb->win.y0 ? fb->win.y0 : cy - r, y1 = cy + r >= fb->win.y1 ? fb->win.y1 : cy + r + 1;
    int const inv = 65536 / (r * r + 1), cr = colour >> 11, cg = (colour >> 5) & 63, cb = colour & 31;
    for (int y = y0; y < y1; y++) {
        uint16_t *p = fb->px + y * SCREEN_W;
        int const dy2 = (y - cy) * (y - cy);
        for (int x = x0; x < x1; x++) {
            int f = 256 - (((x - cx) * (x - cx) + dy2) * inv >> 8);
            if (f <= 0) continue;
            f = (f * f >> 8) * k >> 8;
            int const b = bayer[y & 3][x & 3] * 32, c = p[x];
            int R = c >> 11, G = (c >> 5) & 63, B = c & 31;
            R += (R * f >> 9) + ((cr * f + b) >> 9);
            G += (G * f >> 9) + ((cg * f + b) >> 9);
            B += (B * f >> 9) + ((cb * f + b) >> 9);
            p[x] = (uint16_t)((R > 31 ? 31 : R) << 11 | (G > 63 ? 63 : G) << 5 | (B > 31 ? 31 : B));
        }
    }
}

static void spot(Pen *fb, int x, int y, uint16_t c, int k)
{
    if (x >= fb->win.x0 && x < fb->win.x1 && y >= fb->win.y0 && y < fb->win.y1) fb->px[y * SCREEN_W + x] = mix(fb->px[y * SCREEN_W + x], c, k);
}

/* A streak of light, thick or thin. */
static void streak(Pen *fb, int x0, int y0, int x1, int y1, uint16_t c, int k, bool thick)
{
    int const dx = x1 - x0, dy = y1 - y0, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, n = ax > ay ? ax : ay;
    for (int i = 0; i <= n; i++) {
        int const x = n ? x0 + dx * i / n : x0, y = n ? y0 + dy * i / n : y0;
        spot(fb, x, y, c, k);
        if (thick) { spot(fb, x + (ay > ax), y + (ax >= ay), c, k); spot(fb, x - (ay > ax), y - (ax >= ay), c, k); }
    }
}

/* Sine of a, 1024 to the turn, times 256: a parabola is near enough for sparks. */
static int isin(int a)
{
    int const h = a & 511, v = h * (512 - h) >> 8;
    return a & 512 ? -v : v;
}
static int icos(int a) { return isin(a + 256); }

static uint32_t hash(uint32_t a, uint32_t b)
{
    uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u) * 2246822519u;
    h ^= h >> 15; h *= 3266489917u;
    return h ^ h >> 13;
}

/* A ring lying on the deck. */
static void ring(Pen *fb, int cx, int cy, int r, uint16_t c, int k)
{
    int const n = r * 6 + 8;
    if (k <= 0) return;
    for (int i = 0; i < n; i++) {
        int const a = i * 1024 / n, x = cx + icos(a) * r / 256, y = cy + isin(a) * r * 3 / 1024;
        spot(fb, x, y, c, k);
        spot(fb, x, y + 1, c, k >> 1);
    }
}

/* Lightning from one point to the other. */
static void arc(Pen *fb, int x0, int y0, int x1, int y1, uint32_t seed)
{
    int px = x0, py = y0;
    for (int i = 1; i <= 6; i++) {
        uint32_t const h = hash(seed, (uint32_t)i);
        int const off = i < 6, x = x0 + (x1 - x0) * i / 6 + off * ((int)(h & 15) - 7), y = y0 + (y1 - y0) * i / 6 + off * ((int)(h >> 8 & 15) - 7);
        streak(fb, px, py, x, y, RGB(70, 150, 255), 22, true);
        streak(fb, px, py, x, y, RGB(230, 248, 255), 32, false);
        px = x; py = y;
    }
}

/* Shades for the effects, dark to light. */
static const uint16_t FIRE[16] = { RGB(18, 14, 18), RGB(34, 24, 26), RGB(58, 34, 32), RGB(92, 42, 32), RGB(136, 52, 28), RGB(180, 66, 24),
    RGB(216, 88, 24), RGB(240, 116, 28), RGB(255, 146, 38), RGB(255, 174, 54), RGB(255, 200, 80), RGB(255, 220, 112), RGB(255, 236, 150),
    RGB(255, 246, 190), RGB(255, 252, 222), RGB(255, 255, 244) };
static const uint16_t MIST[16] = { RGB(60, 74, 88), RGB(72, 86, 100), RGB(84, 100, 114), RGB(98, 114, 128), RGB(112, 128, 142), RGB(126, 142, 154),
    RGB(140, 156, 168), RGB(154, 170, 180), RGB(168, 182, 192), RGB(182, 196, 204), RGB(196, 208, 214), RGB(208, 220, 224), RGB(220, 230, 234),
    RGB(230, 238, 240), RGB(240, 246, 246), RGB(248, 252, 252) };
static const uint16_t SOOT[16] = { RGB(30, 28, 30), RGB(36, 34, 36), RGB(42, 40, 42), RGB(50, 46, 48), RGB(58, 54, 54), RGB(66, 62, 60), RGB(74, 70, 68),
    RGB(82, 78, 74), RGB(92, 86, 82), RGB(102, 96, 90), RGB(112, 104, 98), RGB(122, 114, 106), RGB(132, 124, 114), RGB(142, 134, 124), RGB(152, 144, 134),
    RGB(164, 156, 146) };
static const uint16_t CLAW[16] = { RGB(120, 10, 16), RGB(140, 14, 20), RGB(160, 20, 24), RGB(180, 28, 28), RGB(200, 38, 34), RGB(216, 52, 42),
    RGB(230, 70, 54), RGB(242, 92, 70), RGB(250, 116, 90), RGB(255, 142, 114), RGB(255, 168, 140), RGB(255, 192, 168), RGB(255, 214, 196),
    RGB(255, 230, 218), RGB(255, 244, 236), RGB(255, 252, 248) };
static const uint16_t BURNT[16] = { 0 };        /* on the deck: only dark */
