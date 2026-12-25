/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Software renderer: integer maths, no allocation. pixels.h draws, room.h is the ship, this file is the
 * text, the bands and the other screens.
 *
 * A frame has two steps. draw_prepare works out what changed and brings a finished picture of the lit room and the
 * bands up to date. draw_frame_part then copies that and draws what moves, for the upper or the lower half: it writes
 * nothing but its half of the picture, so two cores can each do one. */
#include <stdlib.h>
#include <string.h>
#include "draw.h"
#include "font.h"
#include "pixels.h"
#include "panel.h"

static int glass_r = 114;                       /* how round the corners of the screen are: the Dot's glass */
#define MID     (SCREEN_W / 2)

/* The first visible column of row y behind the rounded glass. */
static int glass_left(int y)
{
    int dy = y < glass_r ? glass_r - y : y >= SCREEN_H - glass_r ? y - (SCREEN_H - glass_r) + 1 : 0;
    int x = 0;
    while (x < glass_r && (glass_r - x) * (glass_r - x) + dy * dy > glass_r * glass_r) x++;
    return x;
}

/* ------------------------------------------------------------ text */

static const Glyph *glyph(const Font *f, char c)
{
    return &f->g[(c < 32 || c > 126 ? '?' : c) - 32];
}

static int text_w(const Font *f, const char *s)
{
    int w = 0;
    for (; *s; s++) w += glyph(f, *s)->adv;
    return w;
}
static void text(Pen *fb, const Font *f, int x, int base, const char *s, uint16_t c)
{
    int fr = c >> 11, fg = (c >> 5) & 63, fl = c & 31;
    for (; *s; s++) {
        const Glyph *g = glyph(f, *s);
        const uint8_t *a = f->bits + g->off;
        for (int j = 0; j < g->h; j++) {
            int py = base + g->y + j;
            for (int i = 0; i < g->w; i++, a++) {
                int px = x + g->x + i;
                if (!*a || px < fb->win.x0 || py < fb->win.y0 || px >= fb->win.x1 || py >= fb->win.y1) continue;
                uint16_t *p = fb->px + py * SCREEN_W + px;
                int k = *a + (*a >> 3), n = 16 - k, b = *p;
                *p = (uint16_t)((((fr * k + (b >> 11) * n) >> 4) << 11)
                              | (((fg * k + ((b >> 5) & 63) * n) >> 4) << 5)
                              |  ((fl * k + (b & 31) * n) >> 4));
            }
        }
        x += g->adv;
    }
}

#define LINE 64

/* What a line with its baseline at `base` may measure without the glass cutting it. */
static int width_at(int base)
{
    int top = base - 22, bottom = base + 2;
    int a = glass_left(top), b = glass_left(bottom > SCREEN_H - 1 ? SCREEN_H - 1 : bottom);
    int const w = SCREEN_W - 2 * (a > b ? a : b) - 8;
    int const most = base > 472 ? 374 : 344;            /* what the panels hold when no glass narrows them: the bottom one more */
    return s_square && w > most ? most : w;
}

/* Breaks s into one or two lines. Returns how many, or 0 when it cannot be done. */
static int split(const Font *f, const char *s, int w1, int w2, char one[LINE], char two[LINE])
{
    size_t n = strlen(s);
    if (n >= LINE) return 0;
    two[0] = 0;
    memcpy(one, s, n + 1);
    if (text_w(f, one) <= w1) return 1;
    size_t cut = 0;
    int best = 0;
    for (size_t i = 1; i < n; i++) {            /* the most even break that fits, so no word is left alone */
        if (s[i] != ' ') continue;
        memcpy(one, s, i);
        one[i] = 0;
        int a = text_w(f, one), b = text_w(f, s + i + 1), most = a > b ? a : b;
        if (a <= w1 && b <= w2 && (!cut || most < best)) { cut = i; best = most; }
    }
    if (!cut) return 0;
    memcpy(one, s, cut);
    one[cut] = 0;
    memcpy(two, s + cut + 1, n - cut);
    return 2;
}

/* Shortens s with ".." until it is at most max pixels wide. Only a last resort: the tests forbid it. */
static const char *fit(const Font *f, const char *s, int max, char out[LINE])
{
    size_t n = strlen(s);
    if (n < LINE && text_w(f, s) <= max) return s;
    if (n > LINE - 3) n = LINE - 3;
    for (;; n--) {
        memcpy(out, s, n);
        memcpy(out + n, "..", 3);
        if (!n || text_w(f, out) <= max) return out;
    }
}

static void centred(Pen *fb, const Font *f, int base, const char *s, int max, uint16_t c)
{
    char buf[LINE];
    s = fit(f, s, max, buf);
    text(fb, f, MID - text_w(f, s) / 2, base, s, c);
}

/* Up to two centred lines, at base1 and base2; a single line sits at `alone`. */
static int message(Pen *fb, const char *s, int alone, int base1, int base2, uint16_t c)
{
    char one[LINE], two[LINE];
    int w = width_at(alone);
    if (text_w(&font_small, s) <= w) { centred(fb, &font_small, alone, s, w, c); return 1; }
    int n = split(&font_small, s, width_at(base1), width_at(base2), one, two);
    if (n == 2) {
        centred(fb, &font_small, base1, one, width_at(base1), c);
        centred(fb, &font_small, base2, two, width_at(base2), c);
    } else {
        centred(fb, &font_small, base1, s, width_at(base1), c);
    }
    return n;
}

/* Text anywhere above the bottom band: as many lines as it needs. Returns the next baseline. */
static int paragraph(Pen *fb, const Font *f, int base, int step, const char *s, uint16_t c)
{
    char buf[LINE];
    while (*s) {
        int max = width_at(base);
        if (max > 340) max = 340;
        size_t n = strlen(s), cut = n;
        if (n >= LINE) n = cut = LINE - 1;
        for (;;) {
            memcpy(buf, s, cut);
            buf[cut] = 0;
            if (text_w(f, buf) <= max) break;
            size_t k = cut;
            while (k && s[--k] != ' ') {}
            if (!k) break;
            cut = k;
        }
        centred(fb, f, base, buf, max, c);
        base += step;
        if (!s[cut]) break;
        s += cut + 1;
    }
    return base;
}


#include "room.h"

/* ------------------------------------------------------------ light round the edge */

static void edge(Pen *fb, int t, uint16_t c)
{
    for (int y = 0; y < SCREEN_H; y++) {
        int l = glass_left(y), w = SCREEN_W - 2 * l;
        if (y < t || y >= SCREEN_H - t) rect(fb, l, y, w, 1, c);
        else {
            /* wider where the curve is flat, so the ring keeps its thickness */
            int in = y < glass_r ? glass_left(y - t) - l : y >= SCREEN_H - glass_r ? glass_left(y + t) - l : 0;
            in = t + (in > 0 ? in : 0);
            rect(fb, l, y, in, 1, c);
            rect(fb, SCREEN_W - l - in, y, in, 1, c);
        }
    }
}


static uint32_t flash_len(int e)
{
    return e == EV_HIT || e == EV_DEATH ? 420 : e == EV_POWER_CUT ? 380 : e == EV_SHOT ? 220 : 0;
}

/* Never more than three a second: one that comes too soon after another is not shown. */
static uint32_t flash_left(const App *a, uint32_t now)
{
    static uint32_t shown;                      /* only draw_prepare calls this */
    uint32_t const len = flash_len(a->flash), age = now - a->flash_ms;
    if (a->calm || age >= len) return 0;
    if (a->flash_ms != shown) {
        if ((int32_t)(a->flash_ms - shown) > 0 && a->flash_ms - shown < 340) return 0;
        shown = a->flash_ms;
    }
    return len - age;
}

/* One ring round the edge that thins and darkens away. The middle of the screen is never touched. */
static struct { int t; uint16_t c; } flash;
static void set_flash(const App *a, uint32_t now)
{
    uint32_t const left = flash_left(a, now);
    flash.t = 0;
    if (!left) return;
    int const k = (int)(left * 256 / flash_len(a->flash));          /* 256 down to 0 */
    int r = 255, g = 64, b = 48;
    flash.t = 3 + (k * 7 >> 8);
    if (a->flash == EV_SHOT) { r = 200; g = 208; b = 190; flash.t = 2 + (k * 3 >> 8); }
    else if (a->flash == EV_POWER_CUT) { r = 255; g = 170; b = 40; }
    int const f = 96 + (k * 160 >> 8);
    flash.c = RGB(r * f >> 8, g * f >> 8, b * f >> 8);
}

/* ------------------------------------------------------------ the bands */

static char *number(char *p, int v)
{
    char d[8];
    int n = 0;
    if (v < 0) v = 0;
    do { d[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 8);
    while (n) *p++ = d[--n];
    *p = 0;
    return p;
}

/* A heart of 15 x 13, or twice that; an empty one is only its outline. */
static void heart(Pen *fb, int x, int y, int z, bool full)
{
    static const uint16_t shape[13] = { 0x1C1C, 0x3E3E, 0x7F7F, 0x7FFF, 0x7FFF, 0x7FFF, 0x3FFE, 0x1FFC, 0x0FF8, 0x07F0, 0x03E0, 0x01C0, 0x0080 };
    for (int j = 0; j < 13; j++)
        for (int i = 0; i < 15; i++) {
            if (!(shape[j] >> (14 - i) & 1)) continue;
            bool edge = !j || j == 12 || !i || i == 14 || !(shape[j] >> (15 - i) & 1) || !(shape[j] >> (13 - i) & 1) || !(shape[j - 1] >> (14 - i) & 1) || !(shape[j + 1] >> (14 - i) & 1);
            if (full) rect(fb, x + i * z, y + j * z, z, z, i >= 3 && i <= 5 && j >= 2 && j <= 4 && i + j <= 8 ? RGB(255, 220, 210) : j > 8 ? RGB(214, 50, 56) : RGB(255, 78, 78));
            else if (edge) rect(fb, x + i * z, y + j * z, z, z, GREY);
        }
}

/* The heart beats faster the fewer are left: on the beat, or not. */
static int pulse(const App *a, uint32_t now)
{
    uint32_t const period = a->g.hp <= 1 ? 460 : a->g.hp == 2 ? 800 : 1200, t = now % period;
    return !a->calm && (t < 90 || (t > 170 && t < 250));
}

/* The top band: air in a glass, hearts in their cells, the rounds in the clip, and slots for what you carry out. */
static void draw_status(const App *a, uint32_t now, Pen *fb)
{
    const Game *g = &a->g;
    char s[16];
    int const air = g->air, low = air <= 60;
    bool const beat = a->calm || now % 800 < 400;
    uint16_t const c = air > 150 ? RGB(124, 212, 236) : !low ? AMBER : beat ? DANGER : DANGER_LO;
    uint32_t age;

    /* the glass: 300 fills it; the ticks stay readable through the air */
    rect(fb, 75, 8, 13, 24, EDGE_HI); rect(fb, 74, 10, 15, 20, EDGE_HI); rect(fb, 79, 6, 5, 2, EDGE_HI); rect(fb, 80, 4, 6, 2, RGB(220, 70, 54));       /* a bottle with its tap */
    rect(fb, 75, 9, 13, 21, RGB(6, 14, 17));
    int const fill = air <= 0 ? 0 : air >= 300 ? 21 : 1 + air * 20 / 300;
    rect(fb, 75, 30 - fill, 13, fill, c);
    rect(fb, 76, 30 - fill, 2, fill, mix(c, WHITE, 16));
    for (int k = 1; k < 5; k++) rect(fb, 82, 9 + k * 4, 6, 1, INK_DARK);

    number(s, air < 0 ? 10 + air : air);        /* at zero it counts your last breaths */
    text(fb, &font_big, 94, 29, s, air > 60 ? WHITE : c);

    bool const hurt = recent(a, now, EV_HIT, -1, 0, 600, &age) != NULL;
    int const up = pulse(a, now);
    for (int i = 0; i < g->hp_max && i < 4; i++) {
        bool const lost = hurt && i == g->hp && !a->calm, full = i < g->hp || (lost && age < 300);  /* the one you just lost shakes and goes */
        int const x = 164 + i * 20;
        slot(fb, x, 7, 19, 21, full);
        if (full) rect(fb, x + 1, 8, 17, 19, up ? RGB(96, 22, 26) : RGB(46, 14, 18));
        heart(fb, x + 2 + (lost ? (int)(age / 40 & 1) * 3 - 1 : 0), 11 - (up && full), 1, full);
    }
    for (int i = 0; i < 3; i++) {               /* the clip takes three */
        int const x = 250 + i * 8;
        rect(fb, x, 8, 8, 20, EDGE_LO);
        if (i >= g->rounds) { rect(fb, x + 1, 9, 6, 18, RGB(14, 24, 28)); continue; }
        rect(fb, x + 2, 8, 4, 3, RGB(232, 150, 90));
        rect(fb, x + 1, 11, 6, 14, AMBER);
        rect(fb, x + 2, 12, 1, 12, RGB(255, 232, 150));
        rect(fb, x + 1, 25, 6, 3, RGB(170, 100, 44));
    }
    bool const power = !g->lamp_off;
    slot(fb, 280, 6, 24, 23, g->keycard && power);
    sprite_as(fb, SPR_MINI_KEYCARD, 279, 4, !power ? spr_light[LV_OWN + g->keycard] : g->keycard ? spr_palette : spr_light[LV_OWN], 0);
    slot(fb, 310, 6, 23, 23, g->part && power);
    sprite_as(fb, SPR_MINI_PART, 309, 4, !power ? spr_light[LV_OWN + g->part] : g->part ? spr_palette : spr_light[LV_OWN], 0);
    rect(fb, 0, ROOM_TOP - 2, SCREEN_W, 1, EDGE_MID);
    rect(fb, 0, ROOM_TOP - 1, SCREEN_W, 1, 0);
}

/* The bottom band: the edge of a panel. What blue does on a lit plate, the message or the goal under it. */
#define ACT_BASE  452
#define MSG_BASE1 474
#define MSG_BASE2 497
#define GOAL_BASE 482
#define PLATE_Y   427
#define PLATE_H   32
/* A lamp, crossed out. */
static void lamp_sign(Pen *fb, int x, int y, uint16_t c)
{
    static const uint16_t bits[11] = { 0x001, 0x009, 0x072, 0x7F4, 0x7F0, 0x7F7, 0x7F0, 0x7F4, 0x072, 0x009, 0x001 };
    for (int j = 0; j < 11; j++) for (int i = 0; i < 11; i++) if (bits[j] >> (10 - i) & 1) rect(fb, x + i * 2, y + j * 2, 2, 2, c);
    for (int k = 0; k < 24; k++) { rect(fb, x - 1 + k, y - 2 + k, 5, 1, INK_DARK); rect(fb, x + k, y - 2 + k, 3, 1, DANGER_LO); }
}
static void draw_goal(int base, Pen *fb)        /* an amber pointer and what to do next; without power there is none */
{
    if (S.a && S.a->g.lamp_off) {
        int const w = text_w(&font_small, "Suit dark"), at = MID - (w + 32) / 2;
        lamp_sign(fb, at, base - 21, DIM_HI);
        text(fb, &font_small, at + 32, base, "Suit dark", DIM_HI);
        return;
    }
    const char *s = S.goal_text ? S.goal_text : "";
    int const x = MID - (text_w(&font_small, s) + 20) / 2;
    for (int k = 0; k < 11; k++) rect(fb, x + k, base - 20 + k, 1, 2 * (10 - k) + 1, AMBER);
    text(fb, &font_small, x + 20, base, s, AMBER);
}
static void action(Pen *fb, bool blue, const char *s, bool low)       /* low: it makes room for two lines below */
{
    int const y = low ? PLATE_Y - 1 : PLATE_Y, h = low ? PLATE_H - 6 : PLATE_H;
    char buf[LINE];
    raised(fb, 66, y, 312, h, blue ? RGB(20, 44, 70) : RGB(70, 26, 22));
    rect(fb, 74, y + 2, 296, 2, blue ? RGB(44, 84, 124) : RGB(120, 50, 40));
    knob(fb, 42, y + h / 2, low ? 11 : 13, blue);
    s = fit(&font_big, s, 296, buf);
    text(fb, &font_big, 222 - text_w(&font_big, s) / 2, low ? ACT_BASE - 4 : ACT_BASE, s, WHITE);
}
static void draw_bottom(const App *a, Pen *fb)
{
    rect(fb, 0, ROOM_END, SCREEN_W, 1, EDGE_HI);
    rect(fb, 0, ROOM_END + 1, SCREEN_W, 1, EDGE_LO);
    if (a->screen == SCR_AIM) {
        action(fb, false, "Back", false);
        centred(fb, &font_small, GOAL_BASE, app_heading(a), width_at(GOAL_BASE), AMBER);
        return;
    }
    bool const waiting = S.act == ACT_WAIT;
    if (a->msg && waiting) { message(fb, a->msg, 468, 456, 486, WHITE); return; }
    if (a->g.outcome != G_PLAY) return;
    if (waiting) { draw_goal(464, fb); return; }
    action(fb, true, S.act_text, a->msg && text_w(&font_small, a->msg) > width_at(GOAL_BASE));
    if (a->msg) message(fb, a->msg, GOAL_BASE, MSG_BASE1, MSG_BASE2, GREY);
    else draw_goal(GOAL_BASE, fb);
}

/* Both bands into back, each only when something in it changed. */
static uint32_t stir(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static void ready_bands(const App *a, uint32_t now)
{
    const Game *g = &a->g;
    uint32_t age, h = stir(stir(2166136261u, (uint32_t)flash.t), flash.c);
    uint32_t top = stir(stir(stir(h, (uint32_t)g->air), g->hp | g->hp_max << 8 | g->rounds << 16 | (uint32_t)g->keycard << 24 | (uint32_t)g->part << 25 | (uint32_t)a->calm << 26), 1);
    top = stir(top, (uint32_t)pulse(a, now) + 2 + g->lamp_off * 8u);
    if (g->air <= 60) top = stir(top, now / 400 % 2 + 5);
    if (recent(a, now, EV_HIT, -1, 0, 600, &age)) top = stir(top, age / 40 + 99);
    uint32_t bottom = stir(stir(stir(h, a->screen | (uint32_t)S.act << 8 | (uint32_t)g->outcome << 16), (uint32_t)(uintptr_t)a->msg), (uint32_t)(uintptr_t)S.goal_text);
    bottom = stir(stir(stir(bottom, g->lamp_off), (uint32_t)(uintptr_t)S.act_text), a->aim_slot);
    Window const at[2] = { { 0, 0, SCREEN_W, ROOM_TOP }, { 0, ROOM_END, SCREEN_W, SCREEN_H } };
    uint32_t const key[2] = { top, bottom };
    for (int b = 0; b < 2; b++) {
        if (L.bands[b] == key[b]) continue;
        L.bands[b] = key[b];
        Pen pen = { back, at[b] };
        steel(&pen);
        if (s_square && b) square_frame(&pen, 2, ROOM_END + 3, SCREEN_W - 4, SCREEN_H - ROOM_END - 5, false);
        if (g->lamp_off) for (int y = at[b].y0; y < at[b].y1; y++) for (int x = 0; x < SCREEN_W; x++) back[y * SCREEN_W + x] = mix(0, back[y * SCREEN_W + x], 12);        /* the suit has no power */
        if (flash.t) edge(&pen, flash.t, flash.c);
        if (b) draw_bottom(a, &pen); else draw_status(a, now, &pen);
        for (int y = at[b].y0; y < at[b].y1; y++) { rect(&pen, 0, y, glass[y], 1, 0); rect(&pen, SCREEN_W - glass[y], y, glass[y], 1, 0); }
    }
}

static void draw_aim(const App *a, uint32_t now, Pen *fb)           /* four triangles round you, tips outwards */
{
    const Game *g = &a->g;
    int sx, sy;
    int const push = a->calm ? 0 : isin((int)(now * 1024 / 900 & 511)) * 5 / 256;
    if (!on_screen(g, g->px, g->py, &sx, &sy)) return;
    for (int d = 0; d < 4; d++)
        for (int pass = 0; pass < 2; pass++)
            for (int k = -2 + 2 * pass; k < 19 - 2 * pass; k++) {
                int const half = (pass ? 16 : 18) - k, cx = sx + HALF + DX[d] * (26 + push + k), cy = sy + HALF + DY[d] * (26 + push + k);
                if (half < 0) continue;
                if (DX[d]) rect(fb, cx, cy - half, 1, 2 * half + 1, pass ? AMBER : 0);
                else       rect(fb, cx - half, cy, 2 * half + 1, 1, pass ? AMBER : 0);
            }
}

/* The game itself: the lit room and the bands come from back. */
static void draw_play(const App *a, uint32_t now, Pen *fb)
{
    for (int y = fb->win.y0; y < fb->win.y1; y++)
        if (y < ROOM_TOP || y >= ROOM_END) memcpy(fb->px + y * SCREEN_W, back + y * SCREEN_W, SCREEN_W * 2);
    draw_room(a, now, fb);
    if (a->screen == SCR_AIM) draw_aim(a, now, fb);
    Pen pen = { fb->px, meet(fb->win, (Window){ 0, ROOM_TOP, SCREEN_W, ROOM_END }) };
    if (flash.t && pen.win.y0 < pen.win.y1) edge(&pen, flash.t, flash.c);
    for (int y = pen.win.y0; y < pen.win.y1; y++) {                 /* the corners behind the glass */
        int const n = glass[y];
        if (n) { memset(fb->px + y * SCREEN_W, 0, (size_t)n * 2); memset(fb->px + (y + 1) * SCREEN_W - n, 0, (size_t)n * 2); }
    }
}

/* ------------------------------------------------------------ lists */

static int gear_sprite(int u)
{
    static const int16_t id[U_COUNT] = { SPR_IC_REMOTE, SPR_IC_GLOVES, SPR_IC_TORCH, SPR_IC_REBREATHER, SPR_IC_BATON, SPR_IC_STILL,
                                         SPR_IC_CROWBAR, SPR_IC_CELL, SPR_IC_PACK, SPR_IC_BLAST, SPR_IC_SUIT, SPR_IC_PLATING };
    return u >= 0 && u < U_COUNT ? id[u] : -1;
}

#define ROW 46
/* The room left for a menu line's text: alone, with an icon before it, and with a price after it too. */
#define TEXT_X       98
#define PRICE_X      364
#define MENU_W       316
#define MENU_W_ICON  276
#define MENU_W_PRICE (PRICE_X - 40 - 12 - TEXT_X)

/* Where the list of this screen is. The drawing and the touch both ask here. */
typedef struct { int top, n, show, first; } ListBox;
static ListBox list_box(const App *a, MenuLine m[MENU_MAX])
{
    ListBox b = { .n = app_menu(a, m) };
    int bottom = 416;
    if (b.n > MENU_MAX) b.n = MENU_MAX;
    switch (a->screen) {
    case SCR_TITLE:   b.top = 316; bottom = b.top + 4 * ROW; break;
    case SCR_CONSOLE: b.top = 126; break;
    case SCR_END:     b.top = b.n == 1 ? 336 : 312; bottom = 460; break;
    default:
        b.top = 62;
        if (b.n * ROW < bottom - b.top) b.top += (bottom - b.top - b.n * ROW) / 2;      /* short lists sit in the middle */
        break;
    }
    b.show = clampi((bottom - b.top) / ROW, 1, b.n ? b.n : 1);
    b.first = clampi(a->cursor - b.show / 2, 0, b.n > b.show ? b.n - b.show : 0);
    return b;
}

/* What moves in the menus: the lit switch slides from row to row, and a new screen slides in. */
enum { SLIDE_MS = 90, OPEN_MS = 120 };
static struct { const App *a; int screen, cursor, y, from; uint32_t ms, open; } U;
static void set_menu(const App *a, uint32_t now)
{
    MenuLine m[MENU_MAX];
    ListBox const b = list_box(a, m);
    int const y = b.top + (a->cursor - b.first) * ROW;
    if (U.a != a || U.screen != a->screen) {
        U.open = U.a == a ? now : now - 1000;   /* the first screen of all is simply there */
        U.from = U.y = y; U.ms = now - 1000;
        U.a = a; U.screen = a->screen; U.cursor = a->cursor;
    } else if (U.cursor != a->cursor) {
        U.from = U.y; U.ms = now; U.cursor = a->cursor;
    }
    int const t = a->calm ? SLIDE_MS : clampi((int)since(now, U.ms), 0, SLIDE_MS);
    U.y = U.from + (y - U.from) * t / SLIDE_MS;
}

/* How far a row keeps from the side: more where the glass curves in. */
static int row_in(int y)
{
    int const p = glass[clampi(y + 3, 0, SCREEN_H - 1)], q = glass[clampi(y + ROW - 5, 0, SCREEN_H - 1)];
    return clampi((p > q ? p : q) + 8, 18, 100);
}

/* The rows of a control panel, every line the same size. A list longer than its place shows the part round the cursor,
 * with arrows for the rest. */
static void list(const App *a, uint32_t now, Pen *fb)
{
    MenuLine m[MENU_MAX];
    ListBox const b = list_box(a, m);
    int icons = a->screen == SCR_SHOP, prices = 0;
    for (int i = 0; i < b.n; i++) { icons |= m[i].icon; prices |= m[i].price; }
    int const late = a->calm ? 0 : clampi(OPEN_MS - (int)since(now, U.open), 0, OPEN_MS) / 5;       /* the words slide in from the side */
    for (int r = 0; r < b.show && r < b.n; r++) {
        int const y = b.top + r * ROW, in = row_in(y);
        recess(fb, in, y + 2, SCREEN_W - 2 * in, ROW - 5, STRIP);
        if (!m[b.first + r].on) hatched(fb, in, y + 2, SCREEN_W - 2 * in, ROW - 5, RGB(20, 34, 39));
    }
    if (b.n) {
        int const y = clampi(U.y, b.top, b.top + (b.show - 1) * ROW), in = row_in(y);
        lit_strip(fb, in, y + 2, SCREEN_W - 2 * in, ROW - 5, m[a->cursor < b.n ? a->cursor : 0].on);
    }
    for (int r = 0; r < b.show && r < b.n; r++) {
        int const i = b.first + r, y = b.top + r * ROW, slide = late * (1 + (r & 1));
        bool const sel = i == a->cursor;
        char buf[LINE];
        const char *s = fit(&font_big, m[i].text ? m[i].text : "", prices ? MENU_W_PRICE : icons ? MENU_W_ICON : MENU_W, buf);
        uint16_t const c = !m[i].on ? (a->contrast ? DIM_HI : DIM) : sel || a->contrast ? WHITE : GREY;
        const uint16_t *const pal = m[i].on ? spr_palette : spr_light[LV_OWN + 2];
        int const x = (icons ? TEXT_X : MID - text_w(&font_big, s) / 2) + slide;
        int const id = a->screen != SCR_SHOP ? item_sprite(m[i].icon) : i < 3 ? gear_sprite(a->v.offer[i]) : -1;
        bool const hearts = a->screen == SCR_SHOP && i == 3;
        int const sign = a->screen == SCR_PACK && !i ? 2 : a->screen == SCR_PACK && i > a->g.slots + 1 ? i - a->g.slots - 2 : -1;     /* the chart, the disk, your lamp */
        if (icons) {
            raised(fb, 44 + slide, y + 5, 44, ROW - 12, sel && m[i].on ? RGB(98, 64, 22) : PLATE);
            if (id < 0 && !hearts && !m[i].on) rect(fb, 61 + slide, y + 21, 10, 3, EDGE_LO);
        }
        if (id >= 0) sprite_as(fb, id, 47 + slide, y + 3, pal, 0);
        for (int j = 0; j < 11 && sign >= 0 && sign <= 2; j++) {
            static const uint16_t SIGN[3][11] = { { 0x603, 0x78F, 0x7FF, 0x5FD, 0x5DD, 0x555, 0x5DD, 0x5F5, 0x7FF, 0x78F, 0x603 }, { 0x7FC, 0x60E, 0x60F, 0x60F, 0x7FF, 0x7FF, 0x603, 0x6FB, 0x68B, 0x6FB, 0x7FF },
                                                  { 0x001, 0x019, 0x772, 0x7F4, 0x7F0, 0x7F7, 0x7F0, 0x7F4, 0x772, 0x019, 0x001 } };
            for (int k = 0; k < 11; k++) if (SIGN[sign][j] >> (10 - k) & 1) rect(fb, 55 + slide + k * 2, y + 11 + j * 2, 2, 2, sign == 2 && !a->g.lamp_off ? AMBER : sel ? WHITE : GREY);
        }
        if (hearts) heart(fb, 51 + slide, y + 9, 2, m[i].on);
        text(fb, &font_big, x, y + 32, s, c);
        if (m[i].price) {
            char p[12];
            number(p, m[i].price);
            text(fb, &font_big, PRICE_X - text_w(&font_big, p), y + 32, p, m[i].on ? AMBER : c);
            sprite_as(fb, SPR_MINI_SALVAGE, PRICE_X + 1, y + 9, pal, 0);
        }
    }
    for (int k = 0; k < 9; k++) {               /* there is more above, or below */
        if (b.first > 0) rect(fb, MID - k, b.top - 9 + k, 2 * k + 1, 1, AMBER);
        if (b.first + b.show < b.n) rect(fb, MID - k, b.top + b.show * ROW + 7 - k, 2 * k + 1, 1, AMBER);
    }
}

/* The name of a screen, stencilled on a label with worn stripes. */
static void label(Pen *fb, const char *s)
{
    bool const stripes = text_w(&font_head, s) <= 226;         /* a long name takes their place */
    int const w = text_w(&font_head, s) + (stripes ? 74 : 28), x = MID - w / 2;
    cut_box(fb, x - 1, 13, w + 2, 36, 8, 0);
    cut_box(fb, x, 14, w, 33, 7, EDGE_HI);
    cut_box(fb, x, 15, w, 32, 7, RGB(18, 30, 34));
    if (stripes) { hazard(fb, x + 8, 18, 18, 26); hazard(fb, x + w - 26, 18, 18, 26); }
    text(fb, &font_head, MID - text_w(&font_head, s) / 2, 40, s, WHITE);
}

/* What the highlighted line does, or what just happened: always in the same place, so nothing jumps. */
#define NOTE_ONE   457
#define NOTE_BASE1 445
#define NOTE_BASE2 471
static void note(const App *a, Pen *fb)
{
    const char *s = a->msg ? a->msg : app_note(a);
    if (!s) return;
    recess(fb, 26, 422, SCREEN_W - 52, 58, RGB(7, 16, 19));
    message(fb, s, NOTE_ONE, NOTE_BASE1, NOTE_BASE2, a->msg ? AMBER : GREY);
}

/* ------------------------------------------------------------ other screens */

/* You stand in your own airlock and look out at the wreck. Three layers drift against each other: the stars, the wreck
 * with what floats before it, and the hatch. The last lamp in there flickers, and sometimes something looks out. */
#define HATCH_X   205                           /* the middle of the hatch on screen */
#define HATCH_Y   206
#define HATCH_R   152
#define LOGO_X    ((SCREEN_W - TITLE_LOGO_W) / 2)
#define LOGO_Y    12                             /* its letters begin some 15 px further down */
static struct { uint16_t pal[SCENE_COLOURS]; int lamp, wx, wy, tx, ty; bool there; } T;
static void set_title(const App *a, uint32_t now)
{
    uint32_t const h = hash(now / 90, 5);
    bool const bad = isin((int)(now / 6 & 1023)) > 60;              /* it holds for a while, then stutters */
    T.lamp = a->calm ? 220 : bad ? 120 + (int)(h % 136) : 226 + (int)(h % 30);
    T.wx = a->calm ? 0 : isin((int)(now / 23 & 1023)) * 5 / 256;
    T.wy = a->calm ? 0 : isin((int)(now / 17 & 1023)) * 4 / 256;
    /* Lean the Dot and you look round the edge of the hatch: the nearer a thing, the further it goes. In 1/64 of a pixel. */
    T.tx = a->calm ? 0 : T.tx + (clampi(a->lean_x, -400, 400) * 6 * 64 / 400 - T.tx) / 5;
    T.ty = a->calm ? 0 : T.ty + (clampi(a->lean_y, -400, 400) * 6 * 64 / 400 - T.ty) / 5;
    T.wx = clampi(T.wx + T.tx / 128, -5, 5);
    T.wy = clampi(T.wy + T.ty / 128, -5, 5);
    uint32_t const p = now % 34000;                                 /* half a second, now and then */
    T.there = !a->calm && ((p > 9000 && p < 9500) || (p > 27300 && p < 27850));
    for (int i = 0; i < SCENE_COLOURS; i++) {
        int const k = i >= SCENE_IN0 && i < SCENE_IN1 ? T.lamp : 256;
        T.pal[i] = RGB(scene_rgb[i][0] * k >> 8, scene_rgb[i][1] * k >> 8, scene_rgb[i][2] * k >> 8);
    }
}

static void layer(Pen *fb, const uint8_t *q, int w, int h, int x, int y)
{
    int const i0 = x < fb->win.x0 ? fb->win.x0 - x : 0, i1 = x + w > fb->win.x1 ? fb->win.x1 - x : w;
    int const j0 = y < fb->win.y0 ? fb->win.y0 - y : 0, j1 = y + h > fb->win.y1 ? fb->win.y1 - y : h;
    for (int j = j0; j < j1; j++) {
        const uint8_t *s = q + j * w;
        uint16_t *p = fb->px + (y + j) * SCREEN_W + x;
        for (int i = i0; i < i1; i++) if (s[i]) p[i] = s[i] < SPR_SHADE ? T.pal[s[i]] : shaded(p[i], s[i] - SPR_SHADE);
    }
}

/* Left alone, the title tells how you came here: up past the wreck, behind the diver. Any key ends it. */
static const char *const STORY[] = {
    "Your drive is dead.", "Home is far away.", "",
    "Ships come here", "to die.", "",
    "Five wrecks.", "Five drive cores.", "Enough to get out.", "",
    "No crew ever left.", "Something got in.", "",
    "One tank of air.", "Get in. Take it.", "Come back.", "",
    "If a crate looks", "back at you, run.",
};
enum { STORY_N = sizeof STORY / sizeof *STORY, STORY_STEP = 27, STORY_TOP = 126, STORY_END = 252, STORY_AFTER = 6000, STORY_PX_MS = 42, STORY_REST = 14000 };

static void draw_story(const App *a, uint32_t now, Pen *out)
{
    int const way = STORY_N * STORY_STEP + STORY_END - STORY_TOP + 20;
    uint32_t const idle = since(now, a->press_ms);
    if (a->msg || idle < STORY_AFTER) return;
    uint32_t const t = (idle - STORY_AFTER) % (uint32_t)(way * STORY_PX_MS + STORY_REST);
    int const up = (int)(t / STORY_PX_MS);
    if (up >= way) return;
    int const in = up < 24 ? up : way - up < 24 ? way - up : 24;                    /* the view dims while it is told */
    for (int y = out->win.y0; y < out->win.y1; y++) for (int x = out->win.x0; x < out->win.x1; x++) { uint16_t *const p = out->px + y * SCREEN_W + x; *p = mix(*p, 0, in); }
    enum { PAGE = 4 };
    for (int i = 0; i < STORY_N; i++) {
        /* Calm motion: a few lines at a time, standing still. */
        int const base = a->calm ? STORY_TOP + 34 + i % PAGE * STORY_STEP : STORY_END + 20 + i * STORY_STEP - up;
        if (a->calm && i / PAGE != up * ((STORY_N + PAGE - 1) / PAGE) / way) continue;
        int const from = base - STORY_TOP - 8, to = STORY_END - base, k = a->calm ? 32 : clampi((from < to ? from : to) * 32 / 26, 0, 32);
        if (k > 0) text(out, &font_small, HATCH_X - text_w(&font_small, STORY[i]) / 2, base, STORY[i], mix(0, RGB(236, 214, 170), k));
    }
}

static void draw_title(const App *a, uint32_t now, Pen *fb)
{
    Pen out = { fb->px, meet(fb->win, (Window){ HATCH_X - HATCH_R, HATCH_Y - HATCH_R, HATCH_X + HATCH_R, HATCH_Y + HATCH_R + 6 }) };
    for (int i = 0; i < 150; i++) {             /* the stars, further than anything */
        uint32_t const h = hash((uint32_t)i, 41);
        int const x = HATCH_X - HATCH_R + (int)(h % (2 * HATCH_R)) + T.wx / 4, y = HATCH_Y - HATCH_R + (int)((h >> 10 & 1023) * 2 * HATCH_R / 1024) + T.wy / 4;
        int const twinkle = a->calm ? 24 : 18 + (int)(hash(now / 200 + h, 3) & 13);
        spot(&out, x, y, i % 5 ? RGB(150, 170, 200) : WHITE, h >> 20 & 3 ? twinkle / 2 : twinkle);
    }
    int const wx = HATCH_X - TITLE_WRECK_W / 2 + 8 + T.wx, wy = HATCH_Y - TITLE_WRECK_H / 2 + T.wy;
    layer(&out, title_wreck, TITLE_WRECK_W, TITLE_WRECK_H, wx, wy);
    if (T.there) {                              /* pale, and split by red, where there was nothing */
        Pen in = { fb->px, meet(out.win, (Window){ wx + 134, wy + 146, wx + 166, wy + 176 }) };
        sprite_as(&in, SPR_STALKER_IDLE_S_0, wx + 131, wy + 153, spr_light[LV_OWN + 3], 0);
    }
    glow(&out, wx + 168, wy + 152, 58, RGB(255, 150, 60), T.lamp * 5 / 8);
    glow(&out, wx + 34, wy + 80, 12, RGB(255, 60, 40), a->calm || now % 2400 < 260 ? 220 : 16);
    static const struct { const uint8_t *px; int x, y, by; } bit[3] = { { title_bit_0, 74, 60, 19 }, { title_bit_1, -20, 74, 29 }, { title_bit_2, 40, -88, 41 } };
    for (int k = 0; k < 3; k++) {
        int const t = a->calm ? 0 : (int)(now / (unsigned)bit[k].by & 1023);
        layer(&out, bit[k].px, TITLE_BIT_0_W, TITLE_BIT_0_H, HATCH_X - 20 + bit[k].x + T.tx / 64 + isin(t) * 10 / 256, HATCH_Y - 20 + bit[k].y + T.ty / 64 + icos(t) * 7 / 256);
    }
    for (int i = 0; i < 14 && !a->calm; i++) {  /* dust */
        uint32_t const h = hash((uint32_t)i, 8);
        spot(&out, HATCH_X - HATCH_R + (int)(((h & 255) + now / (60 + (h >> 8 & 63))) % (2 * HATCH_R)), HATCH_Y - HATCH_R + (int)(((h >> 16 & 511) + now / (90 + (h >> 24 & 63))) % (2 * HATCH_R)), RGB(190, 200, 210), 14);
    }
    draw_story(a, now, &out);
    for (int y = fb->win.y0; y < fb->win.y1 && y + 6 < TITLE_RIM_H; y++) {      /* the hatch, two pixels a byte */
        const uint8_t *const q = title_rim + (y + 6) * TITLE_RIM_W / 2;
        for (int x = fb->win.x0; x < fb->win.x1; x++) { int const v = title_rim_key[q[(x + 6) >> 1] >> (x & 1) * 4 & 15]; if (v) fb->px[y * SCREEN_W + x] = T.pal[v]; }
    }
    glow(fb, HATCH_X, HATCH_Y + 104, 50, RGB(255, 150, 60), T.lamp / 6);            /* what comes in of its light */
    layer(fb, title_diver, TITLE_DIVER_W, TITLE_DIVER_H, HATCH_X - TITLE_DIVER_W / 2, 318 - TITLE_DIVER_H);

    /* The name hangs nearest to you, so it moves the other way. Through its tear shines the same lamp. */
    int const lx = LOGO_X - T.tx / 160, ly = LOGO_Y - T.ty / 160;
    Pen gap = { fb->px, meet(fb->win, (Window){ 0, ly + 12, SCREEN_W, ly + TITLE_LOGO_H }) };
    glow(&gap, lx + 233, ly + 56, 34, RGB(255, 140, 50), T.lamp * 3 / 4);
    layer(fb, title_logo, TITLE_LOGO_W, TITLE_LOGO_H, lx, ly);
    if (a->msg) {
        cut_box(fb, 40, 288, SCREEN_W - 80, 26, 6, INK_DARK);
        centred(fb, &font_small, 309, a->msg, SCREEN_W - 96, AMBER);
    }
}

#define SHOP_ROWS 302
/* The way back, always at the same place: the red button. */
static void back_button(Pen *fb)
{
    int const w = text_w(&font_big, "Back") + 40;
    knob(fb, MID - w / 2 + 13, 454, 12, false);
    text(fb, &font_big, MID - w / 2 + 40, 463, "Back", GREY);
}

/* A large picture round cx, cy; one of five views as it turns to and fro. */
static void big(Pen *fb, int id, int cx, int cy, const uint16_t *pal)
{
    const BigPic *s = &big_pic[id];
    int const x = cx + s->x, y = cy + s->y;
    uint16_t c[16];
    for (int k = 0; k < 16; k++) c[k] = pal[s->key[k]];
    for (int j = y < fb->win.y0 ? fb->win.y0 - y : 0; j < s->h && y + j < fb->win.y1; j++) {
        const uint8_t *q = big_data + s->off + (uint32_t)(j * s->w / 2);
        uint16_t *p = fb->px + (y + j) * SCREEN_W + x;
        for (int i = 0; i < s->w; i++) {
            int const v = q[i >> 1] >> (i & 1) * 4 & 15;
            if (v && x + i >= fb->win.x0 && x + i < fb->win.x1) p[i] = c[v];
        }
    }
}
static int view_of(const App *a, uint32_t now, unsigned ms, bool turning)
{
    static const uint8_t to_and_fro[8] = { 2, 3, 4, 4, 3, 2, 1, 0 };
    return a->calm || !turning ? 2 : to_and_fro[now / ms & 7];
}

/* A screen let into the panel: dark glass behind a rim. */
static void monitor(Pen *fb, int x, int y, int w, int h, uint16_t rim, uint16_t inside)
{
    cut_box(fb, x - 2, y - 2, w + 4, h + 4, 9, EDGE_LO);
    cut_box(fb, x - 1, y - 1, w + 2, h + 2, 8, rim);
    cut_box(fb, x + 1, y + 1, w - 2, h - 2, 7, INK_DARK);
    cut_box(fb, x + 3, y + 3, w - 6, h - 6, 6, inside);
}

/* Thin dark lines across a screen, and one lighter band that runs down it. */
static void scan(Pen *fb, const App *a, uint32_t now, int x, int y, int w, int h, uint16_t light)
{
    int const run = a->calm ? -9 : (int)(now / 24) % (h + 40);
    for (int j = 0; j < h; j++) {
        int const py = y + j, near = j - run;
        if (py < fb->win.y0 || py >= fb->win.y1) continue;
        if (!(j & 1) && !(near >= 0 && near < 8)) continue;
        for (int i = x < fb->win.x0 ? fb->win.x0 : x; i < x + w && i < fb->win.x1; i++) { uint16_t *p = &fb->px[py * SCREEN_W + i]; *p = near >= 0 && near < 8 ? mix(*p, light, 3) : mix(*p, 0, 5); }
    }
}

/* The console: a green terminal. The chosen line is lit from behind. */
#define PHOSPHOR  RGB(108, 244, 150)
#define PHOS_LO   RGB(48, 132, 80)
static void draw_console(const App *a, uint32_t now, Pen *fb)
{
    MenuLine m[MENU_MAX];
    ListBox const b = list_box(a, m);
    label(fb, app_heading(a));
    monitor(fb, 22, 60, SCREEN_W - 44, 344, EDGE_HI, RGB(3, 18, 11));
    text(fb, &font_small, 44, 96, a->g.power ? "POWER" : "NO POWER LEFT", a->g.power ? PHOSPHOR : DANGER);
    for (int i = 0; i < 6; i++) {               /* a cell for each order left */
        if (!a->g.power) break;
        rect(fb, 148 + i * 30, 74, 24, 24, PHOS_LO);
        rect(fb, 149 + i * 30, 75, 22, 22, i < a->g.power ? PHOSPHOR : RGB(3, 18, 11));
    }
    rect(fb, 40, 110, SCREEN_W - 80, 2, PHOS_LO);
    int const y = clampi(U.y, b.top, b.top + (b.show - 1) * ROW);
    rect(fb, 36, y + 2, SCREEN_W - 72, ROW - 5, RGB(34, 110, 62));
    rect(fb, 36, y + 2, 5, ROW - 5, PHOSPHOR);
    for (int i = 0; i < b.n; i++) {
        bool const sel = i == a->cursor;
        text(fb, &font_big, 72, b.top + i * ROW + 32, m[i].text, !m[i].on ? PHOS_LO : sel ? WHITE : PHOSPHOR);
        if (sel) text(fb, &font_big, 48, b.top + i * ROW + 32, ">", WHITE);
        if (!m[i].on) rect(fb, 72, b.top + i * ROW + 21, text_w(&font_big, m[i].text), 2, PHOS_LO);         /* struck out */
    }
    if (a->calm || now % 1000 < 560) rect(fb, 48, b.top + b.n * ROW + 14, 13, 22, PHOSPHOR);
    scan(fb, a, now, 26, 64, SCREEN_W - 52, 336, PHOSPHOR);
    note(a, fb);
}

/* The workbench: three things on a shelf, the chosen one lifted into the light and turning. */
#define SHELF_Y  102
#define SHELF_H  142
#define BAY_W    120
#define BAY_X(I) (20 + (I) * 125)
static const int16_t BIG_OF[U_COUNT] = { BIG_REMOTE_0, BIG_GLOVES_0, BIG_TORCH_0, BIG_REBREATHER_0, BIG_BATON_0, BIG_STILL_0, BIG_CROWBAR_0, BIG_CELL_0, BIG_PACK_0,
                                         BIG_BLAST_0, BIG_SUIT_0, BIG_PLATING_0 };
static void draw_shop(const App *a, uint32_t now, Pen *fb)
{
    char s[12];
    MenuLine m[MENU_MAX];
    app_menu(a, m);
    label(fb, app_heading(a));
    number(s, a->v.salvage);                    /* what you have to spend, and how you are */
    int const hearts = clampi(a->v.hp_max, 0, 4), w = 34 + text_w(&font_big, s) + 30 + hearts * 24;
    int x = MID - w / 2;
    icon(fb, SPR_MINI_SALVAGE, x, 60);
    text(fb, &font_big, x + 34, 84, s, AMBER);
    x += 34 + text_w(&font_big, s) + 30;
    for (int i = 0; i < hearts; i++) heart(fb, x + i * 24, 67, 1, i < a->v.hp);
    for (int i = 0; i < 3; i++) {
        int const u = a->v.offer[i], bx = BAY_X(i), mid = bx + BAY_W / 2;
        bool const sel = i == a->cursor, sold = u >= U_COUNT;
        recess(fb, bx, SHELF_Y, BAY_W, SHELF_H, sel ? RGB(48, 32, 12) : STRIP);
        if (!m[i].on) hatched(fb, bx, SHELF_Y, BAY_W, SHELF_H, RGB(18, 30, 35));
        rect(fb, bx + 6, SHELF_Y + 100, BAY_W - 12, 4, EDGE_HI); rect(fb, bx + 6, SHELF_Y + 104, BAY_W - 12, 3, EDGE_LO);
        if (sel) { glow(fb, mid, SHELF_Y + 54, 56, AMBER, 110); cut_edge(fb, bx, SHELF_Y, BAY_W, SHELF_H, 6, 2, AMBER); }
        if (sold) { text(fb, &font_big, mid - text_w(&font_big, "Sold") / 2, SHELF_Y + 66, "Sold", DIM); continue; }
        if (!sel) for (int k = 0; k < 5; k++) rect(fb, mid - 30 + k * 2, SHELF_Y + 97 + k, 60 - k * 4, 1, EDGE_LO);
        big(fb, BIG_OF[u] + view_of(a, now, 190, sel), mid, SHELF_Y + (sel ? 50 : 56), m[i].on || sel ? spr_palette : spr_light[LV_OWN + 3]);
        number(s, m[i].price);
        int const pw = text_w(&font_big, s) + 28;
        text(fb, &font_big, mid - pw / 2, SHELF_Y + 134, s, m[i].on ? AMBER : DIM_HI);
        sprite_as(fb, SPR_MINI_SALVAGE, mid - pw / 2 + text_w(&font_big, s) + 3, SHELF_Y + 111, m[i].on ? spr_palette : spr_light[LV_OWN + 3], 0);
    }
    const char *name = a->cursor < 3 ? m[a->cursor].text : "Repairs, and the way on";
    centred(fb, &font_big, 281, name, 370, a->cursor < 3 ? WHITE : DIM_HI);
    for (int i = 3; i < 5; i++) {               /* two switches under it */
        int const y = SHOP_ROWS + (i - 3) * ROW;
        bool const sel = i == a->cursor;
        if (sel) lit_strip(fb, 24, y + 2, SCREEN_W - 48, ROW - 5, m[i].on); else recess(fb, 24, y + 2, SCREEN_W - 48, ROW - 5, STRIP);
        if (!m[i].on) hatched(fb, 24, y + 2, SCREEN_W - 48, ROW - 5, RGB(20, 34, 39));
        uint16_t const c = !m[i].on ? DIM : sel ? WHITE : GREY;
        if (i == 3) heart(fb, 48, y + 10, 2, m[i].on);
        text(fb, &font_big, i == 3 ? 92 : MID - text_w(&font_big, m[i].text) / 2, y + 32, m[i].text, c);
        if (m[i].price) {
            number(s, m[i].price);
            text(fb, &font_big, 340 - text_w(&font_big, s), y + 32, s, m[i].on ? AMBER : c);
            sprite_as(fb, SPR_MINI_SALVAGE, 342, y + 9, m[i].on ? spr_palette : spr_light[LV_OWN + 3], 0);
        }
    }
    note(a, fb);
}

/* Two monitors, a wreck turning on each, and under it how dangerous, how rich, and what locks its core. */
#define CARD_X   8
#define CARD_Y   58
#define CARD_W   194
#define CARD_H   354
#define CARD_GAP 6
static void draw_route(const App *a, uint32_t now, Pen *fb)
{
    static const int16_t lock_art[L_COUNT] = { SPR_IC_KEYCARD, SPR_IC_BREAKER, SPR_IC_WEIGHT }, spin[K_COUNT] = { SPIN_0_0, SPIN_1_0, SPIN_2_0, SPIN_3_0, SPIN_4_0 };
    static const char *const word[3] = { "Danger", "Salvage", "Lock" };
    label(fb, app_heading(a));
    for (int i = 0; i < 2; i++) {
        int const x = CARD_X + i * (CARD_W + CARD_GAP), y = CARD_Y, mid = x + CARD_W / 2, kind = a->v.route[i].kind % K_COUNT;
        bool const sel = i == a->cursor;
        if (sel) lit_strip(fb, x, y, CARD_W, CARD_H, true); else recess(fb, x, y, CARD_W, CARD_H, STRIP);
        if (sel) cut_box(fb, x + 3, y + 3, CARD_W - 6, CARD_H - 6, 5, RGB(34, 24, 12));
        monitor(fb, x + 9, y + 10, CARD_W - 18, 118, sel ? AMBER : EDGE_HI, RGB(2, 5, 12));
        for (int k = 0; k < 26; k++) {          /* what is behind it */
            uint32_t const h = hash((uint32_t)k, (uint32_t)i + 60);
            int const drift = a->calm ? 0 : (int)(now / 240);
            spot(fb, x + 14 + (int)((h & 1023) + (uint32_t)drift) % (CARD_W - 28), y + 15 + (int)(h >> 12) % 108, WHITE, 8 + (int)(h >> 28));
        }
        const uint16_t *pal = sel ? spr_palette : spr_light[LV_OWN + 5];
        big(fb, spin[kind] + view_of(a, now, 420, sel), mid, y + 68, pal);
        scan(fb, a, now + (uint32_t)i * 900, x + 13, y + 14, CARD_W - 26, 110, RGB(120, 190, 220));
        const char *name = ship_name(kind);
        text(fb, &font_big, mid - text_w(&font_big, name) / 2, y + 162, name, sel ? WHITE : GREY);
        for (int k = 0; k < 3; k++) {
            int const top = y + 176 + k * 59;
            uint16_t const c = k ? AMBER : DANGER;
            int const much = clampi(k ? a->v.route[i].loot : a->v.route[i].danger, 1, 3);
            text(fb, &font_small, x + 14, top + 34, word[k], sel ? WHITE : GREY);
            if (k == 2) { raised(fb, x + CARD_W - 64, top + 5, 48, 42, PLATE); sprite_as(fb, lock_art[a->v.route[i].lock % L_COUNT], x + CARD_W - 59, top + 7, pal, 0); break; }
            for (int n = 0; n < 3; n++) {       /* a gauge of three lamps: it reads by how many, not only by colour */
                int const gx = x + CARD_W - 68 + n * 19;
                rect(fb, gx, top + 10, 16, 30, EDGE_LO);
                rect(fb, gx + 2, top + 12, 12, 26, n < much ? (sel ? c : mix(0, c, 22)) : RGB(12, 20, 24));
                if (n < much) rect(fb, gx + 4, top + 14, 3, 22, mix(c, WHITE, sel ? 18 : 6));
            }
        }
    }
    note(a, fb);
}

/* The end of a wreck: five sockets for five cores, lit one by one, and the numbers count up. */
static void draw_end(const App *a, uint32_t now, Pen *fb)
{
    char s[16];
    int const t = a->calm ? 99999 : (int)since(now, U.open);
    label(fb, app_heading(a));
    paragraph(fb, &font_small, 84, 30, app_end_text(a), GREY);
    int const done = a->v.ship + (a->g.outcome == G_WON);           /* the cores brought home, of five */
    recess(fb, 24, 134, SCREEN_W - 48, 72, STRIP);
    for (int i = 0; i < SHIPS; i++) {
        int const cx = MID + (i - SHIPS / 2) * 66;
        bool const lit = i < done && t > 200 + i * 220;
        disc(fb, cx, 170, 27, EDGE_LO); disc(fb, cx, 170, 25, EDGE_MID); disc(fb, cx, 170, 22, lit ? RGB(14, 60, 70) : RGB(6, 14, 17));
        if (lit) glow(fb, cx, 170, 34, RGB(60, 220, 230), t < 420 + i * 220 ? 256 : 120);
        sprite_as(fb, SPR_IC_PART, cx - HALF, 170 - HALF, lit ? spr_palette : spr_light[LV_OWN], 0);
    }
    static const struct { int16_t art; const char *word; } what[3] = { { SPR_IC_TURNS, "turns" }, { SPR_IC_AIR, "air left" }, { SPR_IC_SALVAGE, "salvage" } };
    int const value[3] = { a->g.turn, a->g.air, a->g.salvage };
    for (int i = 0; i < 3; i++) {
        int const x = 24 + i * 122, cx = x + 59;
        recess(fb, x, 216, 118, 84, STRIP);
        number(s, t < 700 ? value[i] * t / 700 : value[i]);
        int const w = 40 + text_w(&font_big, s);
        icon(fb, what[i].art, cx - w / 2, 220);
        text(fb, &font_big, cx - w / 2 + 41, 251, s, WHITE);
        text(fb, &font_small, cx - text_w(&font_small, what[i].word) / 2, 287, what[i].word, GREY);
    }
}

static const char *const HELP[6] = { "Walk. Push boxes.", "Use what you face.", "Pack, or go back.", "Follow the arrow.", "Red stripes: move!", "Chased? Reach a door." };
#define HELP_X 86
static void draw_help(const char *title, Pen *fb)
{
    label(fb, title);
    for (int i = 0; i < 6; i++) {
        int const y = 58 + i * 59, cx = 49, cy = y + 28;
        recess(fb, 16, y + 1, SCREEN_W - 32, 54, STRIP);
        raised(fb, 24, y + 5, 50, 44, PLATE);
        switch (i) {
        case 0: icon(fb, SPR_IC_DPAD, 30, y + 8); break;
        case 1: knob(fb, cx, cy, 14, true); break;
        case 2: knob(fb, cx, cy, 14, false); break;
        case 3: for (int k = -16; k <= 15; k++) { int const half = k < 0 ? 5 : 15 - k; rect(fb, cx + k, cy - half, 1, 2 * half + 1, AMBER); } break;
        case 4: hatch(fb, 30, y + 8); break;
        default: icon(fb, SPR_DOOR_SLIDE_0, 30, y + 8); break;
        }
        text(fb, &font_small, HELP_X, y + 37, HELP[i], WHITE);
    }
    back_button(fb);
}

#define CELL 84
#define GAP  12
#define MAP_X ((SCREEN_W - GRID * CELL - (GRID - 1) * GAP) / 2)
#define MAP_Y 60

/* What each kind of room is for, 11 x 11 and drawn three times that size, in the accent colour of the room itself. */
static const struct { uint16_t c, tint, bits[11]; } ROOM_SIGN[R_KINDS] = {
    [R_AIRLOCK]  = { RGB(232, 192, 80),  RGB(50, 46, 34), { 0x0F8, 0x18C, 0x326, 0x623, 0x401, 0x7FF, 0x401, 0x623, 0x326, 0x18C, 0x0F8 } },      /* a hatch */
    [R_CORRIDOR] = { RGB(232, 154, 72),  RGB(48, 42, 38), { 0x020, 0x070, 0x0F8, 0x1FC, 0x070, 0x070, 0x070, 0x1FC, 0x0F8, 0x070, 0x020 } },      /* both ways */
    [R_MEDBAY]   = { RGB(120, 208, 180), RGB(30, 52, 48), { 0x070, 0x070, 0x070, 0x070, 0x7FF, 0x7FF, 0x7FF, 0x070, 0x070, 0x070, 0x070 } },      /* a cross */
    [R_QUARTERS] = { RGB(240, 192, 120), RGB(54, 42, 38), { 0x000, 0x400, 0x400, 0x5C0, 0x5FF, 0x401, 0x7FF, 0x7FF, 0x401, 0x401, 0x000 } },      /* a bed */
    [R_CARGO]    = { RGB(232, 184, 72),  RGB(46, 46, 34), { 0x7FF, 0x401, 0x603, 0x505, 0x489, 0x451, 0x489, 0x505, 0x603, 0x401, 0x7FF } },      /* a box */
    [R_ENGINE]   = { RGB(255, 154, 60),  RGB(58, 38, 30), { 0x070, 0x272, 0x7FF, 0x3FE, 0x78F, 0x707, 0x78F, 0x3FE, 0x7FF, 0x272, 0x070 } },      /* a cog */
    [R_LAB]      = { RGB(128, 208, 240), RGB(32, 44, 60), { 0x1FC, 0x088, 0x088, 0x088, 0x104, 0x104, 0x202, 0x3FE, 0x7FF, 0x7FF, 0x3FE } },      /* a flask */
    [R_BRIDGE]   = { RGB(156, 192, 255), RGB(34, 36, 62), { 0x020, 0x020, 0x070, 0x0D8, 0x18C, 0x7FF, 0x18C, 0x0D8, 0x070, 0x020, 0x020 } },      /* a compass */
    [R_GALLEY]   = { RGB(180, 208, 112), RGB(38, 48, 34), { 0x000, 0x154, 0x0A8, 0x154, 0x000, 0x7FC, 0x7FF, 0x7FD, 0x7FF, 0x3F8, 0x7FC } },      /* a hot cup */
    [R_CRYO]     = { RGB(150, 220, 255), RGB(34, 50, 60), { 0x020, 0x124, 0x0A8, 0x421, 0x272, 0x7FF, 0x272, 0x421, 0x0A8, 0x124, 0x020 } },      /* a snowflake */
    [R_CORE]     = { RGB(255, 120, 190), RGB(54, 32, 54), { 0x0F8, 0x306, 0x401, 0x471, 0x4F9, 0x4F9, 0x4F9, 0x471, 0x401, 0x306, 0x0F8 } },      /* a ring round a light */
};
static void room_sign(Pen *fb, int kind, int x, int y, int z, uint16_t c)
{
    for (int j = 0; j < 11; j++)
        for (int i = 0; i < 11; i++)
            if (ROOM_SIGN[kind].bits[j] >> (10 - i) & 1) rect(fb, x + i * z, y + j * z, z, z, c);
}

static bool room_seen(const Game *g, int r)
{
    for (int y = 1; y < ROOM - 1; y++)
        for (int x = 1; x < ROOM - 1; x++)
            if (g->flag[room_y(r) + y][room_x(r) + x] & F_SEEN) return true;
    return false;
}

/* The way between two cells, round cx, cy: open, locked (a bar with a keyhole), bolted (two bars) or stuck (a cross). */
static void map_door(Pen *fb, int cx, int cy, int south, int t)
{
    if (t == T_DOOR_LOCKED) {
        int const w = south ? 26 : 18, h = south ? 18 : 26;
        rect(fb, cx - w / 2 - 1, cy - h / 2 - 1, w + 2, h + 2, 0);
        rect(fb, cx - w / 2, cy - h / 2, w, h, AMBER);
        disc(fb, cx, cy - 2, 3, 0);
        rect(fb, cx - 1, cy, 3, 6, 0);
    } else if (t == T_DOOR_BOLTED) {
        for (int k = 0; k < 2; k++) rect(fb, cx - (south ? 9 : 6 - k * 8), cy - (south ? 6 - k * 8 : 9), south ? 18 : 4, south ? 4 : 18, BLUE);
    } else if (t == T_DOOR_JAMMED || t == T_DOOR_SEALED) {
        rect(fb, cx - 10, cy - 9, 20, 18, 0);
        for (int k = 0; k < 14; k++) { rect(fb, cx - 8 + k, cy - 7 + k, 4, 3, DANGER); rect(fb, cx + 5 - k, cy - 7 + k, 4, 3, DANGER); }
    } else {
        rect(fb, cx - (south ? 6 : GAP / 2), cy - (south ? GAP / 2 : 6), south ? 12 : GAP, south ? GAP : 12, GREY);
    }
}

static bool holds(const Game *g, int r, int x, int y)               /* walls belong to the rooms on both sides */
{
    (void)g;
    return x >= room_x(r) && x < room_x(r) + ROOM && y >= room_y(r) && y < room_y(r) + ROOM;
}

/* The map; at the console also the target, the creatures, and which rooms can take the order. */
/* What lies across a room, where it lies: a gap with what is left of a way over it, or current that never pauses. */
static void map_band(Pen *fb, const Game *g, int r, int x, int y, bool can)
{
    int const rx = room_x(r), ry = room_y(r);
    bool current = false;
    for (int up = 0; up < 2; up++)              /* bands from side to side, and from top to bottom */
        for (int n = 1; n < ROOM - 1; n++) {
            int open = 0, cross = 0;            /* where one can still walk over it */
            for (int k = 1; k < ROOM - 1; k++) {
                int const tx = rx + (up ? n : k), ty = ry + (up ? k : n);
                if (!(g->flag[ty][tx] & F_SEEN)) continue;
                current |= g->tile[ty][tx] == T_CABLE && g->data[ty][tx] & STEADY;
                if (g->tile[ty][tx] == T_HOLE) open++;
                else if (gangway(g, tx, ty) || plugged(g, tx, ty)) cross = k;
            }
            if (open < 5) continue;
            int const at = 4 + n * (CELL - 12) / (ROOM - 1);
            for (int k = 0; k < CELL - 4; k++) for (int v = 0; v < 8; v++) {
                uint32_t const h = hash((uint32_t)(k + n * 90), (uint32_t)v);
                rect(fb, x + (up ? at + v : 2 + k), y + (up ? 2 + k : at + v), 1, 1, v == 0 || v == 7 ? (can ? RGB(132, 148, 158) : STEEL) : h % 19 == 0 ? GREY : 0);
            }
            if (cross) { int const c = 4 + cross * (CELL - 12) / (ROOM - 1); rect(fb, x + (up ? at - 2 : c), y + (up ? c : at - 2), up ? 12 : 8, up ? 8 : 12, can ? RGB(206, 134, 84) : STEEL); }
        }
    if (!current) return;                       /* a bolt, in the colour of that current */
    static const uint8_t bolt[9] = { 0x0E, 0x1C, 0x38, 0x7F, 0x7F, 0x0E, 0x1C, 0x38, 0x60 };
    for (int pass = 0; pass < 2; pass++) for (int j = 0; j < 9; j++) for (int i = 0; i < 7; i++) if (bolt[j] >> (6 - i) & 1) { if (pass) rect(fb, x + CELL - 24 + i * 2, y + 6 + j * 2, 2, 2, can ? RGB(170, 150, 255) : STEEL); else rect(fb, x + CELL - 26 + i * 2, y + 4 + j * 2, 6, 6, 0); }
}

static void draw_map(const App *a, Pen *fb)
{
    const Game *g = &a->g;
    bool const aim = a->screen == SCR_TARGET;
    bool seen[ROOMS];
    for (int y = 52; y < 440; y += 16) rect(fb, 0, y, SCREEN_W, 1, RGB(13, 32, 46));                 /* squared paper, blue */
    for (int x = 13; x < SCREEN_W; x += 16) rect(fb, x, 52, 1, 388, RGB(13, 32, 46));
    label(fb, app_heading(a));
    for (int r = 0; r < ROOMS; r++) seen[r] = g->room_kind[r] && room_seen(g, r);

    for (int r = 0; r < ROOMS; r++) {
        int const kind = g->room_kind[r] % R_KINDS;
        if (!kind) continue;
        bool const goal = S.gx && holds(g, r, S.gx, S.gy);
        bool known = seen[r] || aim;            /* a room you have only seen the door of is an empty outline */
        for (int d = 0; d < 4 && !known; d++) {
            int const q = d == DIR_N ? r - GRID : d == DIR_S ? r + GRID : d == DIR_E ? (r % GRID < GRID - 1 ? r + 1 : -1) : (r % GRID ? r - 1 : -1);
            if (q < 0 || q >= ROOMS || !seen[q]) continue;
            for (int i = 1; i < ROOM - 1; i++) known |= doorlike(g->tile[room_y(r) + (d == DIR_N ? 0 : d == DIR_S ? ROOM - 1 : i)][room_x(r) + (d == DIR_W ? 0 : d == DIR_E ? ROOM - 1 : i)]);
        }
        if (!known && !goal) continue;
        int const x = MAP_X + (r % GRID) * (CELL + GAP), y = MAP_Y + (r / GRID) * (CELL + GAP);
        bool const can = !aim || a->order != A_BREACH || game_can_breach(g, r), lost = g->breach[r] == AIRLESS;
        const uint16_t *const pal = can ? spr_palette : spr_light[LV_OWN + 2];
        rect(fb, x, y, CELL, CELL, !seen[r] ? 0 : !can ? RGB(14, 18, 22) : lost ? RGB(16, 32, 70) : ROOM_SIGN[kind].tint);
        frame(fb, x, y, CELL, CELL, r == g->room || goal ? 4 : 2, !can ? RGB(56, 66, 74) : goal ? AMBER : r == g->room ? WHITE : seen[r] ? DIM_HI : DIM);
        if (seen[r]) map_band(fb, g, r, x, y, can);
        bool const alone = r != g->room && !(goal && S.goal != GOAL_EXIT);
        if (seen[r] || aim) room_sign(fb, kind, alone ? x + CELL / 2 - 16 : x + 9, alone ? y + CELL / 2 - 16 : y + 9, alone ? 3 : 2, !can ? RGB(70, 78, 84) : seen[r] ? ROOM_SIGN[kind].c : DIM);
        if (goal && S.goal != GOAL_EXIT)
            sprite_as(fb, S.goal == GOAL_CARD ? SPR_IC_KEYCARD : S.goal == GOAL_BREAKER ? SPR_IC_BREAKER : S.goal == GOAL_FUSE ? SPR_FUSE_0 : S.goal == GOAL_WEIGHT ? SPR_IC_WEIGHT : SPR_IC_PART,
                      x + (r == g->room ? 5 : 40), y + 41, pal, 0);
        if (r == g->room) sprite_as(fb, SPR_DIVER_IDLE_S_0, x + 41, y + 38, pal, 0);
        for (int k = 0, m = 0; aim && k < C_KINDS; k++) {
            const Creature *c = &g->c[k];
            if (!c->on || game_disguised(c) || c->x < room_x(r) || c->x >= room_x(r) + ROOM - 1 || c->y < room_y(r) || c->y >= room_y(r) + ROOM - 1) continue;
            disc(fb, x + CELL - 15 - m * 19, y + 15, 9, 0);
            disc(fb, x + CELL - 15 - m++ * 19, y + 15, 7, DANGER);
        }
    }
    /* doors between neighbours, known from either side */
    for (int r = 0; r < ROOMS; r++)
        for (int south = 0; south < 2; south++) {
            int const col = r % GRID, row = r / GRID;
            if (south ? row == GRID - 1 : col == GRID - 1) continue;
            int const q = r + (south ? GRID : 1), x = MAP_X + col * (CELL + GAP), y = MAP_Y + row * (CELL + GAP);
            if (!g->room_kind[r] || !g->room_kind[q] || (!aim && !seen[r] && !seen[q])) continue;
            for (int i = 1; i < ROOM - 1; i++) {
                int const t = g->tile[room_y(r) + (south ? ROOM - 1 : i)][room_x(r) + (south ? i : ROOM - 1)];
                if (t == T_WEAK_WALL && g->flag[room_y(r) + (south ? ROOM - 1 : i)][room_x(r) + (south ? i : ROOM - 1)] & F_SEEN) {        /* a crack: it could be opened */
                    int const cx = x + (south ? CELL / 2 : CELL + GAP / 2), cy = y + (south ? CELL + GAP / 2 : CELL / 2);
                    for (int pass = 0; pass < 2; pass++) for (int k = -10; k < 11; k++) {
                        int const w = abs((k + 14) % 10 - 5) * 2 - 5, z = pass ? 3 : 7;
                        rect(fb, cx + (south ? k : w) - z / 2, cy + (south ? w : k) - z / 2, z, z, pass ? RGB(214, 224, 218) : 0);
                    }
                    break;
                }
                if (!doorlike(t)) continue;
                map_door(fb, x + (south ? CELL / 2 : CELL + GAP / 2), y + (south ? CELL + GAP / 2 : CELL / 2), south, t);
                break;
            }
        }
    for (int r = 0; r < ROOMS; r++) {           /* over everything: the goal's pointer, as in the room, and the target */
        int const x = MAP_X + (r % GRID) * (CELL + GAP), y = MAP_Y + (r / GRID) * (CELL + GAP);
        if (g->room_kind[r] && S.gx && holds(g, r, S.gx, S.gy))
            for (int k = 0; k < 15; k++) { rect(fb, x + CELL / 2 - 15 + k, y - 9 + k, 31 - 2 * k, 1, 0); if (k < 11) rect(fb, x + CELL / 2 - 11 + k, y - 7 + k, 23 - 2 * k, 1, AMBER); }
        if (aim && r == a->target) { frame(fb, x - 6, y - 6, CELL + 12, CELL + 12, 5, TEAL); frame(fb, x - 1, y - 1, CELL + 2, CELL + 2, 1, 0); }
    }
    int const r = aim ? a->target % ROOMS : g->room;
    bool const can = !aim || a->order != A_BREACH || game_can_breach(g, r);
    {
        /* the room's name, and what the button does to it */
        const char *const name = room_name(g->room_kind[r]), *const what = !aim ? "Back" : a->order == A_LURE ? "LURE" : a->order == A_BOLT ? "BOLT" : "BREACH";
        int const w = text_w(&font_small, name) + 26 + 32 + text_w(&font_big, what);
        int const x = MID - w / 2;
        text(fb, &font_small, x, 474, name, can ? WHITE : DIM_HI);
        knob(fb, x + text_w(&font_small, name) + 26 + 10, 465, 12, aim);
        text(fb, &font_big, x + text_w(&font_small, name) + 26 + 32, 475, what, !can ? DIM : aim ? WHITE : GREY);
    }
}

/* ------------------------------------------------------------ the interface */

/* The end of a run plays out in the room before its screen comes up. */
static bool last_scene(const App *a, uint32_t now)
{
    return a->screen == SCR_END && a->end_ms && since(now, a->end_ms) < END_SCENE_MS;
}
void draw_corner(int radius) { glass_r = radius; s_square = radius < 60; }

static bool in_room_screen(const App *a, uint32_t now) { return a->screen == SCR_PLAY || a->screen == SCR_AIM || last_scene(a, now); }

void draw_prepare(const App *a, uint32_t now)
{
    static int made = -1;
    if (made != glass_r) for (int y = 0; y < SCREEN_H; y++) glass[y] = (uint8_t)glass_left(y);
    made = glass_r;
    set_corners();
    if (a->screen == SCR_MAP || a->screen == SCR_TARGET) find_ways(a);
    if (!in_room_screen(a, now)) {
        make_tables(8);
        set_menu(a, now);
        if (a->screen == SCR_TITLE) set_title(a, now);
        return;
    }
    U.a = NULL;                                 /* the next menu is a new one */
    remember(a, now);
    set_mood(a, now);
    set_flash(a, now);
    set_colours(a);
    light_map(a, now);
    if (S.oy != ROOM_TOP) shade(a, now, 0, ROOM);       /* a shaking room reads across the middle: then it is all done here */
    ready_bands(a, now);
}

void draw_frame_part(const App *a, uint32_t now, uint16_t *px, int part)
{
    enum { ROWS = 6 };                          /* of tiles in the upper half */
    int const split = ROOM_TOP + ROWS * ART;
    Pen pen = { px, { 0, part ? split : 0, SCREEN_W, part ? SCREEN_H : split } }, *const fb = &pen;
    if (in_room_screen(a, now)) {
        if (S.oy == ROOM_TOP) shade(a, now, part ? ROWS : 0, part ? ROOM : ROWS);
        draw_play(a, now, fb);
        int const left = a->screen == SCR_END ? END_SCENE_MS - (int)since(now, a->end_ms) : 999;
        if (left < 260)                         /* it sinks into the dark */
            for (int i = pen.win.y0 * SCREEN_W; i < pen.win.y1 * SCREEN_W; i++) px[i] = mix(0, px[i], left * 32 / 260);
        return;
    }
    if (a->screen == SCR_TITLE) memset(px + pen.win.y0 * SCREEN_W, 0, sizeof *px * (size_t)(SCREEN_W * (pen.win.y1 - pen.win.y0)));
    else {
        steel(fb);
        if (s_square) square_frame(fb, 2, 2, SCREEN_W - 4, SCREEN_H - 4, true);
    }
    switch (a->screen) {
    case SCR_MAP: case SCR_TARGET: draw_map(a, fb); break;
    case SCR_HELP:    draw_help(app_heading(a), fb); break;
    case SCR_TITLE:   draw_title(a, now, fb); list(a, now, fb); break;
    case SCR_ROUTE:   draw_route(a, now, fb); break;
    case SCR_END:     draw_end(a, now, fb); list(a, now, fb); break;
    case SCR_CONSOLE: draw_console(a, now, fb); break;
    case SCR_SHOP:    draw_shop(a, now, fb); break;
    default:
        label(fb, app_heading(a)); list(a, now, fb); note(a, fb);
        if (a->screen == SCR_CONFIRM && a->asking) {                /* this is what it is about */
            int const x = MID - 8 + (a->calm ? 0 : isin((int)(now * 1024 / 1100 & 511)) * 7 / 256);
            glow(fb, x, 120, 44, AMBER, 80);
            for (int k = -28; k <= 28; k++) { int const half = k < 0 ? 9 : 28 - k; rect(fb, x + k, 120 - half, 1, 2 * half + 1, AMBER); }
        }
        break;
    }
    for (int y = pen.win.y0; y < pen.win.y1; y++) { rect(fb, 0, y, glass[y], 1, 0); rect(fb, SCREEN_W - glass[y], y, glass[y], 1, 0); }
}

void draw_frame(const App *a, uint32_t now, uint16_t *fb)
{
    draw_prepare(a, now);
    draw_frame_part(a, now, fb, 0);
    draw_frame_part(a, now, fb, 1);
}

/* From the same numbers as the drawing. */
int draw_hit(const App *a, int x, int y)
{
    MenuLine m[MENU_MAX];
    switch (a->screen) {
    case SCR_PLAY: return y < 44 ? HIT_STATUS : y >= ROOM_END + 4 ? HIT_ACTION : HIT_NONE;
    case SCR_AIM:  return y >= ROOM_END + 4 ? HIT_BACK : HIT_NONE;
    case SCR_MAP: case SCR_HELP: return y >= 432 ? HIT_BACK : HIT_NONE;
    case SCR_TARGET:
        if (y >= 458) return a->target;         /* the button does what is chosen */
        for (int r = 0; r < ROOMS; r++) {
            int const left = MAP_X + (r % GRID) * (CELL + GAP) - GAP / 2, top = MAP_Y + (r / GRID) * (CELL + GAP) - GAP / 2;
            if (a->g.room_kind[r] && x >= left && x < left + CELL + GAP && y >= top && y < top + CELL + GAP) return r;
        }
        return HIT_NONE;
    case SCR_ROUTE: return y < CARD_Y ? HIT_NONE : x >= CARD_X + CARD_W + CARD_GAP / 2;
    case SCR_SHOP:                              /* three bays, then two rows */
        if (y >= SHELF_Y - 8 && y < SHOP_ROWS) return clampi((x - BAY_X(0) + 2) / (BAY_X(1) - BAY_X(0)), 0, 2);
        return y >= SHOP_ROWS && y < SHOP_ROWS + 2 * ROW ? 3 + (y - SHOP_ROWS) / ROW : HIT_NONE;
    default: break;
    }
    ListBox const b = list_box(a, m);
    int const r = (y - b.top) / ROW;
    return y >= b.top && r < b.show && r < b.n ? b.first + r : HIT_NONE;
}

bool draw_busy(const App *a, uint32_t now)
{
    if (last_scene(a, now)) return true;
    if (a->screen != SCR_PLAY && a->screen != SCR_AIM)               /* a menu: something slides */
        return !a->calm && U.a == a && (U.cursor != a->cursor || U.screen != a->screen || since(now, U.ms) < SLIDE_MS + 40 || since(now, U.open) < OPEN_MS + 40);
    if (S.a == a && L.wave < 17) return true;   /* the room is still coming up */
    if (a->move_ms && now - a->move_ms < STEP_MS + FADE_MS + 40) return true;
    if (now - a->flash_ms < flash_len(a->flash)) return true;
    for (int i = 0; i < FX_MAX; i++)
        if (a->fx[i].e.type && now - a->fx[i].ms < event_ms(&a->fx[i].e) + 40) return true;
    return false;
}

bool draw_animating(const App *a, uint32_t now)
{
    return a->screen == SCR_PLAY || a->screen == SCR_AIM || (!a->calm && (a->screen == SCR_TITLE || a->screen == SCR_SHOP || a->screen == SCR_ROUTE || a->screen == SCR_CONSOLE || a->asking
               || (a->screen == SCR_END && since(now, U.open) < 1800))) || draw_busy(a, now);
}

uint32_t draw_led(const App *a)
{
    if (!a->has_game || a->g.outcome != G_PLAY || a->screen == SCR_TITLE || a->screen == SCR_SHOP || a->screen == SCR_ROUTE || a->screen == SCR_DANGER) return 0;
    return a->g.air > 150 ? 0x00FF00 : a->g.air > 60 ? 0xFF9000 : 0xFF0000;
}
