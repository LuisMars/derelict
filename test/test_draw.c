/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Draws every screen and every effect to build-shots/ as sheets of screens and strips of frames, and checks
 * what a player needs: nothing outside the glass, text of a readable size that fits, things that stand out
 * from the deck, no flashing, and a picture that is quick to draw.
 * cc -std=c11 -O2 -Wall -Wextra -Werror -Icore -Idraw test/test_draw.c core/[a-z]*.c draw/sprites.c draw/font.c -lm */
#define _POSIX_C_SOURCE 200809L
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(PATH, MODE) _mkdir(PATH)
#endif
#include <time.h>
#include "../draw/draw.c"       /* the layers are tested from inside */
#include "internal.h"

#define N (SCREEN_W * SCREEN_H)
#define GUARD 4096
static uint16_t buf[N + 2 * GUARD];
static uint16_t *const fb = buf + GUARD;

/* A PNG with stored (uncompressed) deflate blocks, so there is nothing to link. */
static uint32_t crc(uint32_t c, const uint8_t *p, size_t n)
{
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return c;
}
static void be(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void chunk(FILE *f, const char *type, const uint8_t *data, size_t n)
{
    uint8_t w[4];
    be(w, (uint32_t)n); fwrite(w, 1, 4, f);
    fwrite(type, 1, 4, f); fwrite(data, 1, n, f);
    be(w, ~crc(crc(~0u, (const uint8_t *)type, 4), data, n)); fwrite(w, 1, 4, f);
}
/* A picture of w x h pixels of the screen's kind; grey: as someone without colour vision may see it. */
static void png(const char *name, const uint16_t *px, int w, int h, bool grey)
{
    size_t const size = (size_t)(w * 3 + 1) * (size_t)h;
    uint8_t *raw = malloc(size), *z = malloc(size + size / 60000 * 5 + 64);
    size_t n = 0, zn = 2;
    assert(raw && z);
    for (int y = 0; y < h; y++) {
        raw[n++] = 0;
        for (int x = 0; x < w; x++) {
            uint16_t c = px[y * w + x];
            int r = (c >> 11) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
            if (grey) r = g = b = (r * 54 + g * 183 + b * 19) >> 8;
            raw[n++] = (uint8_t)r; raw[n++] = (uint8_t)g; raw[n++] = (uint8_t)b;
        }
    }
    z[0] = 0x78; z[1] = 1;
    for (size_t at = 0; at < n; ) {
        size_t k = n - at > 60000 ? 60000 : n - at;
        z[zn++] = at + k == n;
        z[zn++] = (uint8_t)k; z[zn++] = (uint8_t)(k >> 8); z[zn++] = (uint8_t)~k; z[zn++] = (uint8_t)(~k >> 8);
        memcpy(z + zn, raw + at, k); zn += k; at += k;
    }
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    be(z + zn, b << 16 | a); zn += 4;
    uint8_t hd[13] = { 0 };
    be(hd, (uint32_t)w); be(hd + 4, (uint32_t)h); hd[8] = 8; hd[9] = 2;
    char path[128];
    snprintf(path, sizeof path, "build-shots/%s.png", name);
    FILE *f = fopen(path, "wb");
    assert(f);
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    chunk(f, "IHDR", hd, 13); chunk(f, "IDAT", z, zn); chunk(f, "IEND", z, 0);
    fclose(f);
    free(raw); free(z);
}

/* Draws and checks the bounds: the guard round the picture, and the corners behind the glass. */
static void draw_checked(const App *a, uint32_t now, const char *name)
{
    memset(buf, 0xA5, sizeof buf);
    draw_frame(a, now, fb);
    for (int i = 0; i < 20 && in_room_screen(a, now) && L.wave < 17; i++) draw_frame(a, now, fb);          /* until the whole room has come up */
    for (int i = 0; i < GUARD; i++) assert(buf[i] == 0xA5A5 && buf[GUARD + N + i] == 0xA5A5);
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < glass_left(y); x++)
            if (fb[y * SCREEN_W + x] || fb[y * SCREEN_W + SCREEN_W - 1 - x]) {
                fprintf(stderr, "%s: drawn outside the glass at %d,%d\n", name, x, y);
                exit(1);
            }
}

/* Whole screens, side by side at their real size. */
enum { ACROSS = 3 };
static uint16_t sheet[ACROSS * SCREEN_W * SCREEN_H];
static int on_sheet, sheets;
static void end_sheet(void)
{
    if (!on_sheet) return;
    char name[32];
    snprintf(name, sizeof name, "screens_%02d", sheets++);
    png(name, sheet, ACROSS * SCREEN_W, SCREEN_H, false);
    if (sheets == 1) png("grey_00", sheet, ACROSS * SCREEN_W, SCREEN_H, true);
    memset(sheet, 0, sizeof sheet);
    on_sheet = 0;
}
static void render(const App *a, uint32_t now, const char *name)
{
    if (!in_room_screen(a, now)) { draw_prepare(a, now); now += 2600; }        /* once everything has slid into place */
    draw_checked(a, now, name);
    printf("screens_%02d %d: %s\n", sheets, on_sheet, name);
    for (int y = 0; y < SCREEN_H; y++) memcpy(sheet + y * ACROSS * SCREEN_W + on_sheet * SCREEN_W, fb + y * SCREEN_W, SCREEN_W * 2);
    if (++on_sheet == ACROSS) end_sheet();
}

/* Frames of one thing happening: a window of w x h round a tile, 5 to a row, twice the size. Also checks that the
 * picture never flashes: no more than three swings of its brightness in a second. */
static uint16_t strip[2 * 5 * 194 * 2 * 194 * 2];
static double brightness(void)
{
    double s = 0;
    for (int i = 0; i < N; i += 7) s += (fb[i] >> 11) * 2 + ((fb[i] >> 5) & 63) * 2 + (fb[i] & 31);
    return s / (N / 7) / 250;
}
static void film(const App *a, uint32_t from, uint32_t step, int ti, int tj, const char *name)
{
    enum { W = 194, FRAMES = 10 };
    int const x0 = clampi(ROOM_LEFT + ti * ART + HALF - W / 2, 0, SCREEN_W - W), y0 = clampi(ROOM_TOP + tj * ART + HALF - W / 2, ROOM_TOP, ROOM_END - W);
    memset(strip, 0, sizeof strip);
    for (int f = 0; f < FRAMES; f++) {
        draw_checked(a, from + (uint32_t)f * step, name);
        for (int y = 0; y < W * 2 - 4; y++)
            for (int x = 0; x < W * 2 - 4; x++)
                strip[((f / 5) * W * 2 + y) * 5 * W * 2 + (f % 5) * W * 2 + x] = fb[(y0 + y / 2) * SCREEN_W + x0 + x / 2];
    }
    char file[64];
    snprintf(file, sizeof file, "film_%s", name);
    png(file, strip, 5 * W * 2, 2 * W * 2, false);

    int swings = 0, dir = 0;
    double last = 0, turn = 0;
    for (int f = 0; f < 60; f++) {
        draw_frame(a, from + (uint32_t)f * 17, fb);
        double const b = brightness();
        if (!f) { last = turn = b; continue; }
        if (dir <= 0 && b > turn + 0.10) { dir = 1; swings++; }
        if ((dir >= 0 && b > turn) || (dir <= 0 && b < turn)) turn = b;
        if (dir > 0 && b < turn - 0.10) { dir = -1; turn = b; }
        assert(b < 0.6);                        /* never the whole screen white */
        last = b;
    }
    (void)last;
    if (swings > 3) { printf("%s flashes %d times a second\n", name, swings); exit(1); }
}

/* ------------------------------------------------------------ text */

static int ink_height(const Font *f, const char *s)
{
    int top = 999, bottom = 0;
    memset(fb, 0, N * sizeof *fb);
    Pen pen = { fb, { 0, 0, SCREEN_W, SCREEN_H } };
    text(&pen, f, 100, 200, s, WHITE);
    for (int y = 150; y < 260; y++)
        for (int x = 80; x < 330; x++) {
            uint16_t c = fb[y * SCREEN_W + x];
            if (((c >> 5) & 63) >= 16) { if (y < top) top = y; if (y > bottom) bottom = y; }
        }
    return bottom - top + 1;
}

static void test_sizes(void)
{
    int big = ink_height(&font_big, "Hdxpg"), bx = ink_height(&font_big, "x");
    int small = ink_height(&font_small, "Hdxpg"), sx = ink_height(&font_small, "x");
    printf("text: big cell %d x-height %d, small cell %d x-height %d\n", big, bx, small, sx);
    assert(big >= 33 && big <= 35 && bx >= 17);
    assert(small >= 27 && small <= 29 && sx >= 14);
}

static int bad;
static bool two_lines(const char *s, int alone, int base1, int base2)
{
    char one[LINE], two[LINE];
    return text_w(&font_small, s) <= width_at(alone) || split(&font_small, s, width_at(base1), width_at(base2), one, two);
}
static void must_fit(const char *s)             /* beside an action, and alone when there is nothing to do */
{
    if (!two_lines(s, GOAL_BASE, MSG_BASE1, MSG_BASE2) || !two_lines(s, 468, 456, 486)) { printf("does not fit the bottom band: \"%s\"\n", s); bad++; }
}

/* Every string literal in the core is something that may reach the screen. */
static void test_strings(const char *file)
{
    char path[512], line[512];
    const char *slash = strrchr(__FILE__, '/');
    snprintf(path, sizeof path, "%.*s../core/%s", slash ? (int)(slash - __FILE__ + 1) : 0, __FILE__, file);
    FILE *f = fopen(path, "r");
    assert(f);
    int found = 0;
    bool elsewhere = false;                     /* the end and the notes have more room, and their own test */
    while (fgets(line, sizeof line, f)) {
        if (strstr(line, "app_end_text(") || strstr(line, "app_note(")) elsewhere = true;
        if (line[0] == '}') elsewhere = false;
        if (line[0] == '#' || elsewhere) continue;
        for (char *p = strchr(line, '"'); p; p = strchr(p, '"')) {
            char *q = strchr(p + 1, '"');
            if (!q) break;
            *q = 0;
            if (q > p + 1) { must_fit(p + 1); found++; }
            p = q + 1;
        }
    }
    fclose(f);
    assert(found > 20);
}

/* ------------------------------------------------------------ contrast */

static double lin(double v) { return v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4); }
static double luminance(uint16_t c)
{
    return 0.2126 * lin((c >> 11) / 31.0) + 0.7152 * lin(((c >> 5) & 63) / 63.0) + 0.0722 * lin((c & 31) / 31.0);
}
static int by_value(const void *a, const void *b) { double d = *(const double *)a - *(const double *)b; return (d > 0) - (d < 0); }
static double median(double *v, int n) { qsort(v, (size_t)n, sizeof *v, by_value); return v[n / 2]; }
/* What the eye takes a thing's shape from: its lighter parts, inside a dark outline. */
static double bright_part(double *v, int n) { qsort(v, (size_t)n, sizeof *v, by_value); return v[n * 4 / 5]; }

/* The brightest the deck gets in view, in any room, with torch, flicker or emergency light: the middle of what a tile shows. */
static uint8_t deck_at(int kind, int x, int y)    /* a pixel of a room, unpacked */
{
    const RoomTile *t = &room_tiles[kind][y / ART * ROOM + x / ART];
    int const at = y % ART * ART + x % ART;
    return t->few ? t->key[room_data[t->off + (uint32_t)at / 2] >> (at & 1) * 4 & 15] : room_data[t->off + (uint32_t)at];
}
static double brightest_floor(int top, bool bright)
{
    double most = 0;
    int at = 0;
    static double v[ART * ART];
    for (int k = 0; k < R_KINDS - 1; k++)
        for (int l = 0; l <= top; l++)
            for (int t = 0; t < 9; t++) if (k != R_CORE - 1 || t != 4) {
                for (int i = 0; i < ART * ART; i++)
                    v[i] = luminance(under(room_rgb[k][deck_at(k, (2 + t % 3 * 3) * ART + i % ART, (2 + t / 3 * 3) * ART + i / ART) >> 3], (float)l / 32, 0, 0, bright));
                double const m = median(v, ART * ART);
                if (m > most) { most = m; at = k * 10000 + l * 100 + t; }
            }
    printf("brightest deck: room %d, light %d, tile %d\n", at / 10000 + 1, at / 100 % 100, at % 100);
    return most;
}

static double worst = 99;
static void stands_out(int id, double deck)
{
    static double v[128 * 128];
    const Pic *s = &spr[id];
    int n = 0;
    for (int i = 0; i < s->w * s->h; i++) {
        uint8_t const c = spr_data[s->off + (uint32_t)i];
        if (c && c < SPR_SHADE && !spr_scenery[c]) v[n++] = luminance(spr_palette[c]);
    }
    assert(n > 20);
    double const r = (bright_part(v, n) + 0.05) / (deck + 0.05);
    if (r < worst) worst = r;
    if (r < 4.5) { printf("contrast %.2f: sprite %d (%dx%d)\n", r, id, s->w, s->h); bad++; }
}

static void test_contrast(void)
{
    double const deck = brightest_floor(7, true), beam = brightest_floor(31, false), night = brightest_floor(0, false);         /* outside the beam, and in the middle of it */
    printf("the deck in the middle of the beam: %.3f\n", beam);          /* there the dark outline of every sprite sets it off, not its brightness */
    assert(beam < 0.40);
    printf("beyond the light: %.4f\n", night);
    assert(night < 0.0075);                     /* nearly black: a quarter of the bright room */
    assert(brightest_floor(7, false) <= deck);  /* so what holds there holds here too */
#define RANGE(from, n) for (int i = 0; i < (n); i++) stands_out((from) + i, deck)
    RANGE(SPR_DOOR_SLIDE_0, 7); RANGE(SPR_DOOR_SIDE_SLIDE_0, 6); RANGE(SPR_DOOR_NEAR_SLIDE_0, 6);
    static const int16_t thing[] = {
        SPR_DOOR_LOCKED, SPR_DOOR_JAMMED, SPR_DOOR_SEALED, SPR_DOOR_BOLTED, SPR_DOOR_BROKEN, SPR_DOOR_SIDE_LOCKED, SPR_DOOR_SIDE_JAMMED,
        SPR_DOOR_SIDE_SEALED, SPR_DOOR_SIDE_BOLTED, SPR_DOOR_SIDE_BROKEN, SPR_DOOR_NEAR_LOCKED, SPR_DOOR_NEAR_JAMMED, SPR_DOOR_NEAR_SEALED,
        SPR_DOOR_NEAR_BOLTED, SPR_DOOR_NEAR_BROKEN, SPR_CRATE_0, SPR_CRATE_1, SPR_BOX, SPR_BARREL, SPR_LOCKER_0, SPR_TERMINAL_0, SPR_VENT, SPR_CORE_0,
        SPR_CARD_0, SPR_VALVE_N_0, SPR_VALVE_E_0, SPR_VALVE_S_0, SPR_VALVE_W_0, SPR_SWITCH_0, SPR_SWITCH_1, SPR_PLATE_LIVE_0, SPR_LEVER_0, SPR_LEVER_1,
        SPR_BREAKER_0, SPR_BREAKER_1, SPR_WEIGHT_0, SPR_WEIGHT_1, SPR_SALVAGE_0, SPR_SALVAGE_1, SPR_SALVAGE_2, SPR_MINE_0, SPR_MINE_1, SPR_AIRLOCK_0,
        SPR_AIRLOCK_1, SPR_IC_BLIP, SPR_IC_AIR, SPR_IC_MEDKIT, SPR_IC_NOISE, SPR_IC_ROUND, SPR_IC_KEYCARD, SPR_IC_PART, SPR_IC_MINE, SPR_IC_SALVAGE,
    };
    for (size_t i = 0; i < sizeof thing / sizeof *thing; i++) stands_out(thing[i], deck);
    RANGE(SPR_DIVER_N_0, 8); RANGE(SPR_DIVER_E_0, 8); RANGE(SPR_DIVER_S_0, 8); RANGE(SPR_SLEEP_0, 4);
#define WHO(K) RANGE(SPR_##K##_N_0, 8); RANGE(SPR_##K##_E_0, 8); RANGE(SPR_##K##_S_0, 8); RANGE(SPR_##K##_IDLE_S_0, 4); RANGE(SPR_##K##_WIND_N_0, 2); \
               RANGE(SPR_##K##_WIND_E_0, 2); RANGE(SPR_##K##_WIND_S_0, 2); RANGE(SPR_##K##_SLASH_S_0, 4); RANGE(SPR_##K##_STUN_0, 4)
    WHO(STALKER); WHO(CRAWLER); WHO(SLEEPER);
    /* the arrows, the danger stripes and the preview */
    const uint16_t flat[] = { TEAL, TEAL_LO, DANGER, AMBER, BLUE };
    for (int i = 0; i < 5; i++) {
        double r = (luminance(flat[i]) + 0.05) / (deck + 0.05);
        if (r < worst) worst = r;
        if (r < 4.5) { printf("contrast %.2f: colour %d\n", r, i); bad++; }
    }
    printf("contrast: deck %.3f, worst thing %.2f:1\n", deck, worst);
    /* scenery stays duller than anything of use: at its brightest, half the light of a crate */
    static double v[128 * 128];
    for (int id = SPR_MACHINE0_0; id < SPR_MACHINE0_0 + 16; id += 4) {
        const Pic *s = &spr[id];
        int n = 0;
        for (int i = 0; i < s->w * s->h; i++) { uint8_t c = spr_data[s->off + (uint32_t)i]; if (c && c < SPR_SHADE) v[n++] = luminance(spr_light[LV_OWN + 5][c]); }
        assert(bright_part(v, n) < 0.16);
    }
    /* the interface is on black */
    const uint16_t ui[] = { WHITE, GREY, AMBER, DANGER, BLUE, TEAL, DIM_HI };
    for (size_t i = 0; i < sizeof ui / sizeof *ui; i++) assert((luminance(ui[i]) + 0.05) / 0.05 >= 7);
}

/* ------------------------------------------------------------ screens, staged in a real Game */

static void put(Game *g, int x, int y, int t) { g->tile[room_y(g->room) + y][room_x(g->room) + x] = (uint8_t)t; }
static void data(Game *g, int x, int y, int d) { g->data[room_y(g->room) + y][room_x(g->room) + x] = (uint8_t)d; }

static Creature creature(const Game *g, int kind, int state, int x, int y, int dir)
{
    return (Creature){ .on = 1, .kind = (uint8_t)kind, .state = (uint8_t)state, .dir = (uint8_t)dir, .hp = (uint8_t)CREATURE_HP[kind],
                       .x = (uint8_t)(room_x(g->room) + x), .y = (uint8_t)(room_y(g->room) + y) };
}
static void stand_at(Game *g, int x, int y, int dir)
{
    g->px = (uint8_t)(room_x(g->room) + x); g->py = (uint8_t)(room_y(g->room) + y); g->dir = (uint8_t)dir;
}
static void event(App *a, int type, int arg, int x, int y, int dir, uint32_t ms)
{
    a->fx[a->fx_next].e = (Event){ (uint8_t)type, (uint8_t)arg, (uint8_t)(room_x(a->g.room) + x), (uint8_t)(room_y(a->g.room) + y), (uint8_t)dir };
    a->fx[a->fx_next].fromx = a->g.px; a->fx[a->fx_next].fromy = a->g.py; a->fx[a->fx_next].ms = ms;
    a->fx_next = (uint8_t)((a->fx_next + 1) % FX_MAX);
}
static void was_here(App *a)
{
    a->was.px = a->g.px; a->was.py = a->g.py; a->was.room = a->g.room;
    for (int k = 0; k < C_KINDS; k++) { a->was.cx[k] = a->g.c[k].x; a->was.cy[k] = a->g.c[k].y; }
}

/* An empty ship of sixteen rooms, with doors in the middle of every wall. */
static void ship(App *a, int kind)
{
    S.a = NULL;                                 /* a new game to the renderer: nothing swings or slides over from the last one */
    app_init(a);
    Game *g = &a->g;
    game_new(g, &(ShipPlan){ .seed = 7, .kind = K_FREIGHTER, .danger = 3, .lock = L_CARD, .hp = 3, .hp_max = 3 });
    memset(g->tile, 0, sizeof g->tile); memset(g->flag, 0, sizeof g->flag); memset(g->blood, 0, sizeof g->blood);
    memset(g->data, 0, sizeof g->data); memset(g->steam, 0, sizeof g->steam);
    memset(g->live, 0, sizeof g->live); memset(g->breach, 0, sizeof g->breach); memset(g->c, 0, sizeof g->c);
    a->screen = SCR_PLAY; a->has_game = 1;
    memset(a->told, TIP_ROOMS, sizeof a->told);
    g->room = 5; g->air = 212; g->rounds = 2; g->hp = g->hp_max = 3;
    g->keycard = g->part = g->hidden = 0;
    g->part_room = 10; g->key_room = 6;
    for (int r = 0; r < ROOMS; r++) g->room_kind[r] = r == 3 || r == 12 ? R_NONE : r == 4 ? R_AIRLOCK : (uint8_t)(1 + r % (R_KINDS - 1));
    g->room_kind[5] = (uint8_t)kind;
    for (int y = 0; y < WORLD; y++)
        for (int x = 0; x < WORLD; x++) g->tile[y][x] = (x % 10 == 0 || y % 10 == 0) ? T_WALL : T_FLOOR;
    for (int i = 0; i < GRID; i++)
        for (int k = 1; k < GRID; k++) { g->tile[i * 10 + 5][k * 10] = T_DOOR_SHUT; g->tile[k * 10][i * 10 + 5] = T_DOOR_SHUT; }
    g->tile[room_y(10) + 5][room_x(10)] = g->tile[room_y(10)][room_x(10) + 5] = T_DOOR_LOCKED;
    g->tile[room_y(10) + 5][room_x(10) + 10] = g->tile[room_y(10) + 10][room_x(10) + 5] = T_WALL;
    g->tile[room_y(10) + 5][room_x(10) + 5] = T_PART;
    g->tile[room_y(6) + 5][room_x(6) + 7] = T_CARD;
    g->tile[room_y(4) + 5][room_x(4)] = T_AIRLOCK;
    stand_at(g, 5, 5, DIR_E);
}

/* A room with one of nearly everything; the game's own rules decide what is in view. */
static void world(App *a, int kind)
{
    ship(a, kind);
    Game *g = &a->g;
    put(g, 5, 0, T_DOOR_OPEN); put(g, 10, 5, T_DOOR_LOCKED); put(g, 0, 5, T_DOOR_SHUT); put(g, 5, 10, T_DOOR_JAMMED);
    put(g, 2, 1, T_LOCKER); put(g, 3, 1, T_TERMINAL); put(g, 7, 2, T_CRATE); put(g, 8, 1, T_MACHINE); put(g, 9, 1, T_MACHINE);
    put(g, 1, 3, T_MACHINE); put(g, 1, 4, T_MACHINE); put(g, 2, 8, T_TABLE); put(g, 3, 8, T_TABLE);
    put(g, 8, 8, T_VENT); put(g, 8, 5, T_BARREL); put(g, 6, 7, T_BOX); put(g, 4, 3, T_SALVAGE); data(g, 4, 3, 6);
    look(g);
}

static void reach_everything(Game *g)           /* every tile of the room in view */
{
    for (int y = 0; y < ROOM; y++) for (int x = 0; x < ROOM; x++) g->flag[room_y(g->room) + y][room_x(g->room) + x] |= F_VIS | F_SEEN;
}

/* Five rooms with the lamp on and off, a fire, the alarm, a tip. */
static void nights(void)
{
    static App a;
    Game *g = &a.g;
    static const uint8_t kind[5] = { R_CARGO, R_LAB, R_ENGINE, R_BRIDGE, R_MEDBAY };
    for (int off = 0; off < 2; off++)
        for (int k = 0; k < 5; k++) {
            world(&a, kind[k]);
            put(g, 9, 3, T_VALVE); data(g, 9, 3, DIR_W); put(g, 1, 7, T_SWITCH); put(g, 9, 8, T_BREAKER); put(g, 4, 9, T_LEVER);
            if (k == 1) { put(g, 5, 2, T_WATER); put(g, 6, 2, T_WATER); put(g, 6, 3, T_WATER); }
            stand_at(g, 4 + (k & 1), 5, k == 2 ? DIR_S : k == 3 ? DIR_N : k == 4 ? DIR_W : DIR_E);
            g->lamp_off = (uint8_t)off;
            reach_everything(g); look(g);
            for (int y = 0; y < ROOM; y++) for (int x = 0; x < ROOM; x++) g->flag[room_y(g->room) + y][room_x(g->room) + x] |= F_SEEN;
            if (k == 0) g->c[0] = creature(g, C_STALKER, S_HUNT, off ? 5 : 7, off ? 4 : 5, DIR_W);
            if (k == 3) g->c[1] = creature(g, C_CRAWLER, S_HUNT, 5, off ? 4 : 3, DIR_S);
            char name[24]; snprintf(name, sizeof name, "night_%s_%d", off ? "off" : "on", k);
            render(&a, 5000, name);
        }
    world(&a, R_ENGINE); g->lamp_off = 1; for (int x = 6; x < 9; x++) { put(g, x, 6, T_OIL); g->fire[room_y(5) + 6][room_x(5) + x] = 5; }
    g->c[0] = creature(g, C_STALKER, S_HUNT, 7, 4, DIR_W); reach_everything(g); render(&a, 5000, "night_fire");
    world(&a, R_LAB); g->power_cut = 1; reach_everything(g); render(&a, 1650, "night_alarm");
    for (int c = 0; c < 2; c++) {               /* suit dark, something about to strike beside you; with high contrast the room stays gone */
        world(&a, R_CARGO); g->lamp_off = 1; a.contrast = (uint8_t)c; reach_everything(g);
        g->c[0] = creature(g, C_STALKER, S_HUNT, 5, 3, DIR_S); g->c[0].wind = 3;
        render(&a, 1000, c ? "dark_contrast" : "dark_strike");
        int lit_ = 0;
        for (int y = ROOM_TOP + 8 * ART + 22; y < ROOM_TOP + 9 * ART + HALF; y++) for (int x = ROOM_LEFT + ART; x < ROOM_LEFT + 10 * ART; x++) lit_ += fb[y * SCREEN_W + x] != 0;
        assert(lit_ < 400);                     /* known deck just beyond the ring: a few points of light at most */
    }
    world(&a, R_CARGO); put(g, 6, 5, T_BARREL); reach_everything(g); a.msg = "Barrels blow up. Not next to you!"; a.tip = 1; a.tip_x = (uint8_t)(room_x(5) + 6); a.tip_y = (uint8_t)(room_y(5) + 5); render(&a, 1000, "tip");
    a.msg = "Teal arrows: it moves there."; a.tip_x = a.tip_y = 0; render(&a, 1000, "tip_only");
    a.msg = NULL; a.tip = 0;
    a.screen = SCR_CONFIRM; a.asking = 1; render(&a, 0, "arrows"); a.asking = 0;
    world(&a, R_CARGO); film(&a, 4000, 60, 5, 5, "steady"); g->lamp_off = 1; look(g); film(&a, 4600, 30, 5, 5, "lamp_off"); g->lamp_off = 0; look(g); film(&a, 5000, 30, 5, 5, "lamp_on");
}

/* The shade: frozen in the light, a pair of eyes out of it. */
static void shades(void)
{
    static App a;
    Game *g = &a.g;
    for (int s = 0; s < 6; s++) {
        world(&a, s & 1 ? R_LAB : R_CARGO);
        put(g, 8, 5, T_FLOOR); stand_at(g, 3, 5, DIR_E); g->lamp_off = s == 2;
        reach_everything(g); look(g); reach_everything(g);
        g->c[C_SHADE] = creature(g, C_SHADE, S_HUNT, s == 1 ? 3 : s == 2 ? 4 : 6, s == 1 ? 7 : s == 2 ? 4 : 5, s == 1 ? DIR_N : DIR_W);
        if (s == 3) { g->c[C_SHADE].x = g->px; g->c[C_SHADE].y = (uint8_t)(g->py + 1); g->c[C_SHADE].dir = DIR_N; g->c[C_SHADE].wind = 1; }
        if (s == 4) g->c[C_SHADE].stun = 2;
        if (s == 5) { g->c[C_STALKER] = creature(g, C_STALKER, S_HUNT, 6, 4, DIR_W); g->c[C_SHADE].x++; }
        assert(game_in_beam(g, g->c[C_SHADE].x, g->c[C_SHADE].y) == (s == 0 || s == 4 || s == 5));
        char name[24]; snprintf(name, sizeof name, "shade_%d", s);
        render(&a, 1000, name);
    }
    /* never still in the dark, never moving in the beam but for a tremble; calm: not even that */
    for (int i = 0; i < STORY_N; i++) assert(text_w(&font_small, STORY[i]) <= 252);         /* the hatch is round */
    {   /* the title left alone: the story comes, and goes as soon as a key is pressed */
        app_init(&a); render(&a, 14000, "story"); a.calm = 1; render(&a, 14000, "story_calm"); a.calm = 0;
        static uint16_t told[SCREEN_W * SCREEN_H]; draw_frame(&a, 16600, fb); memcpy(told, fb, sizeof told);
        a.press_ms = 16500; draw_frame(&a, 16600, fb); assert(memcmp(told, fb, sizeof told));
    }
    /* A mimic is the picture of a crate to the last pixel, except in the light of your lamp now and then. */
    {
        static uint16_t crate[SCREEN_W * SCREEN_H];
        int differs = 0;
        for (int lit = 0; lit < 2; lit++) for (int k = 0; k < 40; k++) {
            uint32_t const at = 60000 + (uint32_t)k * 100;
            world(&a, R_CARGO); stand_at(g, 3, 5, lit ? DIR_E : DIR_W); put(g, 6, 5, T_CRATE); reach_everything(g); was_here(&a); for (int w = 8; w >= 0; w--) draw_frame(&a, at - (uint32_t)w * 100, fb); memcpy(crate, fb, sizeof crate);
            put(g, 6, 5, T_FLOOR); g->c[C_MIMIC] = creature(g, C_MIMIC, S_ASLEEP, 6, 5, DIR_S); was_here(&a); for (int w = 8; w >= 0; w--) draw_frame(&a, at - (uint32_t)w * 100, fb);
            bool const same = !memcmp(crate, fb, sizeof crate);
            if (!lit) assert(same);
            differs += lit && !same;
        }
        assert(differs > 5 && differs < 20);
    }
    for (int s = 0; s < 6; s++) {
        world(&a, R_CARGO); stand_at(g, 3, 5, DIR_E); int const kind = s < 3 ? C_LISTENER : C_MIMIC;
        g->c[kind] = creature(g, kind, s == 0 ? S_PATROL : s == 3 ? S_ASLEEP : S_HUNT, s % 3 == 2 ? 4 : 6, 5, DIR_W); if (s % 3 == 2) g->c[kind].wind = 1;
        reach_everything(g); was_here(&a); char name[24]; snprintf(name, sizeof name, "new_two_%d", s); render(&a, 60300, name);
    }
    world(&a, R_CARGO); stand_at(g, 3, 5, DIR_E); put(g, 8, 5, T_FLOOR); g->c[C_SHADE] = creature(g, C_SHADE, S_HUNT, 6, 5, DIR_W); reach_everything(g); was_here(&a);
    film(&a, 4000, 60, 6, 5, "shade_still");
    g->dir = DIR_N; g->c[C_SHADE].wind = 1; a.move_ms = 5000; draw_frame(&a, 5100, fb);
    g->dir = DIR_E; g->c[C_SHADE].wind = 0; a.move_ms = 5400; draw_frame(&a, 5400, fb); assert(S.caught == 5400); film(&a, 5400, 50, 6, 5, "shade_caught");
    g->c[C_SHADE].on = 0; event(&a, EV_KILL, C_SHADE, 6, 5, DIR_W, 7000); film(&a, 7000, 90, 6, 5, "shade_ash");
}

/* Every kind of room with its rule at work. */
static void themes(void)
{
    static App a;
    Game *g = &a.g;
    for (int k = 1; k < R_KINDS; k++) {
        if (k == R_AIRLOCK || k == R_CORRIDOR || k == R_LAB) continue;
        world(&a, k); stand_at(g, 4, 6, DIR_E);
        if (k == R_CARGO) { put(g, 7, 6, T_BOX); put(g, 6, 3, T_BARREL); }
        if (k == R_CRYO) { for (int i = 1; i < 10; i++) if (i % 3) put(g, i, 3, T_TABLE); g->c[0] = creature(g, C_STALKER, S_HUNT, 7, 6, DIR_W); }
        if (k == R_QUARTERS) { put(g, 7, 1, T_TABLE); put(g, 8, 1, T_TABLE); put(g, 1, 9, T_TABLE); put(g, 2, 9, T_TABLE); }
        if (k == R_CORE) { put(g, 5, 5, T_PART); put(g, 7, 3, T_MACHINE); put(g, 3, 7, T_MACHINE); stand_at(g, 7, 7, DIR_W); }
        if (k == R_MEDBAY) for (int y = 1; y < 10; y++) for (int x = 1; x < 10; x++) g->flag[room_y(5) + y][room_x(5) + x] |= F_LIT;
        reach_everything(g); look(g); reach_everything(g);
        char name[24]; snprintf(name, sizeof name, "theme_%s", room_name(k));
        render(&a, 3000, name);
        if (k == R_BRIDGE) { g->breach[5] = 1; render(&a, 3000, "windows"); g->breach[5] = AIRLESS; render(&a, 3000, "windows_out"); g->breach[5] = 0; }
        if (k == R_MEDBAY) { for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) g->flag[y][x] &= (uint8_t)~F_LIT; g->power_cut = 1; render(&a, 3000, "medbay_out"); }
        if (k == R_CORE) { draw_frame(&a, 9000, fb); g->room_kind[5] = R_CARGO; draw_frame(&a, 9030, fb); assert(S.lamp > 0); }
    }
    world(&a, R_GALLEY); stand_at(g, 3, 5, DIR_E); reach_everything(g); was_here(&a); draw_frame(&a, 6000, fb); g->burnt |= 1U << 5; event(&a, EV_FIRE, 0, 6, 5, 0, 6050);
    for (int y = 1; y < 10; y++) for (int x = 1; x < 10; x++) if (g->tile[room_y(5) + y][room_x(5) + x] == T_FLOOR && (abs(x - 3) > 1 || abs(y - 5) > 1)) g->fire[room_y(5) + y][room_x(5) + x] = 2;
    draw_frame(&a, 6050, fb); assert(S.gas_ms == 6050); film(&a, 6060, 55, 6, 5, "gas");
    /* a box over four tiles, one frame after another, and the name of the room */
    world(&a, R_CARGO); stand_at(g, 3, 5, DIR_E); put(g, 8, 5, T_BOX); put(g, 6, 7, T_FLOOR); reach_everything(g); was_here(&a); draw_frame(&a, 6900, fb);
    a.move_ms = 7000; event(&a, EV_PUSH, 4, 4, 5, DIR_E, 7000); film(&a, 7000, 60, 6, 5, "glide");
    world(&a, R_CRYO); reach_everything(g); draw_frame(&a, 8000, fb); S.name_ms = 8000; render(&a, 8400, "name"); S.name_ms = 0;
    world(&a, R_CORE); put(g, 5, 5, T_PART); stand_at(g, 3, 5, DIR_E); reach_everything(g); g->room_kind[5] = R_ENGINE; draw_frame(&a, 8900, fb); g->room_kind[5] = R_CORE; film(&a, 9000, 60, 4, 5, "core_lamp");
}

/* Bands right across a room, and what lies beyond them. */
static void bands(void)
{
    static App a;
    Game *g = &a.g;
    for (int s = 0; s < 3; s++) {
        ship(&a, s == 1 ? R_ENGINE : R_CARGO);
        put(g, 5, 0, T_DOOR_OPEN);
        for (int i = 1; i < 10; i++) if (s == 1) put(g, 5, i, T_HOLE); else { put(g, i, 5, T_HOLE); if (s == 2) put(g, i, 6, T_HOLE); }
        if (s == 0) put(g, 6, 5, T_CRACK);
        if (s == 1) { put(g, 5, 4, T_CRACK); data(g, 5, 4, 1); }
        if (s == 2) { put(g, 4, 5, T_CRACK); put(g, 4, 6, T_CRACK); }
        for (int i = 0; i < 3; i++) if (s == 1) put(g, 8, 6 + i, T_SALVAGE); else put(g, 6 + i, 2, T_SALVAGE);
        stand_at(g, 3, 8, s == 1 ? DIR_E : DIR_N); reach_everything(g); look(g); reach_everything(g);
        char name[24]; snprintf(name, sizeof name, "gap_%d", s);
        render(&a, 2150, name);
        if (s == 0) { assert(gangway(g, room_x(5) + 6, room_y(5) + 5) == 1); put(g, 7, 5, T_CRACK); assert(!gangway(g, room_x(5) + 6, room_y(5) + 5)); }
    }
}

/* What the ships are built with: fuse, steady and dead current, cracked walls, a plug; and the map of it. */
static void structure(void)
{
    static App a;
    Game *g = &a.g;
    for (int s = 0; s < 3; s++) {
        world(&a, R_CORRIDOR); put(g, 6, 7, T_FLOOR); put(g, 8, 5, T_FLOOR);
        put(g, 5, 0, T_WEAK_WALL); put(g, 5, 10, T_WEAK_WALL); put(g, 0, 5, T_WEAK_WALL); put(g, 10, 5, T_WEAK_WALL);
        put(g, 3, 4, T_FUSE); put(g, 7, 6, T_CABLE); data(g, 7, 6, s ? DEAD : STEADY);
        for (int i = 3; i < 7; i++) put(g, i, 6, T_WATER);
        for (int i = 1; i < 10; i++) put(g, i, 8, T_HOLE);
        put(g, 4, 8, T_FLOOR); data(g, 4, 8, PLUG); put(g, 8, 8, T_BOX); data(g, 8, 8, ON_PLUG);
        reach_everything(g); g->lamp_off = s == 2; stand_at(g, 5, 4, DIR_E); look(g); reach_everything(g);
        if (s) g->flag[room_y(5) + 4][room_x(5) + 3] |= F_OPEN;
        assert(steady_room(g) == !s && plugged(g, room_x(5) + 4, room_y(5) + 8) && plugged(g, room_x(5) + 8, room_y(5) + 8) && pool_at(g, room_x(5) + 4, room_y(5) + 8) == T_HOLE);
        assert(game_hazard(g, room_x(5) + 5, room_y(5) + 6) == (s ? 0 : 2));          /* the marks are core's own */
        assert(!shines(g, room_x(5) + 5, room_y(5) + 4));
        char name[24]; snprintf(name, sizeof name, "built_%d", s);
        render(&a, 3000, name);
    }
    g->tile[room_y(5) + 6][room_x(5) + 7] = T_CABLE; data(g, 7, 6, STEADY);
    for (int i = 1; i < 10; i++) { g->tile[room_y(6) + i][room_x(6) + 6] = i == 4 ? T_CRACK : T_HOLE; g->tile[room_y(9) + 5][room_x(9) + i] = T_HOLE; }
    for (int y = 1; y < 10; y++) for (int x = 1; x < 10; x++) { g->flag[room_y(6) + y][room_x(6) + x] |= F_SEEN; g->flag[room_y(9) + y][room_x(9) + x] |= F_SEEN; }
    a.screen = SCR_MAP; render(&a, 0, "map_built"); a.screen = SCR_PLAY;
}

/* Without the lamp you know only what is beside you: in rooms of real ships, entered for the first time with the suit
 * dark, every tile you do not know is black to the last pixel, whatever stands there and whatever the settings. */
static void test_pitch(void)
{
    static App a;
    Game *g = &a.g;
    int rooms = 0, black = 0;
    bool kinds[R_KINDS] = { false };
    for (uint32_t seed = 1; seed < 26; seed++) {
        app_init(&a);
        a.screen = SCR_PLAY; a.has_game = 1; a.contrast = seed & 1; a.calm = seed % 5 == 0;
        game_new(g, &(ShipPlan){ .seed = seed * 7919u, .kind = K_FREIGHTER, .danger = 3, .lock = (uint8_t)(seed % 3), .hp = 3, .hp_max = 3, .wreck = (uint8_t)(seed % 5) });
        for (int r = 0; r < ROOMS; r++) {
            int const kind = g->room_kind[r], rx = room_x(r), ry = room_y(r);
            if (!kind || kind == R_CORE || kind == R_MEDBAY) continue;               /* these two have light of their own */
            int at = 0;
            for (int i = 1; i < ROOM - 1 && !at; i++) if (doorlike(g->tile[ry + i][rx])) at = i;
            if (!at || g->tile[ry + at][rx + 1] != T_FLOOR) continue;
            for (int y = 0; y < WORLD; y++) for (int x = 0; x < WORLD; x++) g->flag[y][x] &= (uint8_t)~(F_SEEN | F_VIS);
            g->room = (uint8_t)r; g->px = (uint8_t)(rx + 1); g->py = (uint8_t)(ry + at); g->dir = DIR_E; g->lamp_off = 1;
            look(g);
            S.a = NULL;
            uint32_t const now = 40000 + seed * 777;
            for (int f = 0; f < 22; f++) draw_frame(&a, now + (uint32_t)f * 40, fb);
            rooms++; kinds[kind] = true;
            for (int j = 0; j < ROOM; j++)
                for (int i = 0; i < ROOM; i++) {
                    bool near_ = false;         /* a light beside a tile may spill over its edge */
                    for (int v = -1; v < 2; v++) for (int u = -1; u < 2; u++)
                        if (i + u >= 0 && j + v >= 0 && i + u < ROOM && j + v < ROOM) near_ |= (g->flag[ry + j + v][rx + i + u] & (F_SEEN | F_VIS | F_LIT)) || g->fire[ry + j + v][rx + i + u];
                    if (near_) continue;
                    black++;
                    for (int y = 0; y < ART; y++)
                        for (int x = 0; x < ART; x++) {
                            int const px = ROOM_LEFT + i * ART + x, py = ROOM_TOP + j * ART + y;
                            if (px < 0 || px >= SCREEN_W || py >= ROOM_END || !fb[py * SCREEN_W + px]) continue;
                            printf("not black: seed %u, room %d (%s), tile %d,%d of kind %d at %d,%d: %04x\n", seed * 7919u, r, room_name(kind), i, j, g->tile[ry + j][rx + i], px, py, fb[py * SCREEN_W + px]);
                            exit(1);
                        }
                }
        }
    }
    printf("%d dark rooms, %d unknown tiles, all black\n", rooms, black);
    for (int k = 1; k < R_KINDS; k++) assert(kinds[k] || k == R_CORE || k == R_MEDBAY || k == R_AIRLOCK);
    assert(black > 2000);
}

/* A screen without the Dot's glass: filled to its corners, in every menu, and the round one is as it was afterwards. */
static void test_square(void)
{
    static App a;
    static uint16_t round_[N];
    static const uint8_t menus[] = { SCR_TITLE, SCR_SETTINGS, SCR_PACK, SCR_CONSOLE, SCR_SHOP, SCR_ROUTE, SCR_MAP, SCR_HELP, SCR_END };
    world(&a, R_CARGO);
    for (int i = 0; i < 20; i++) draw_frame(&a, 5000, round_);
    assert(!round_[0] && !round_[N - 1]);
    draw_corner(0);
    for (size_t m = 0; m < sizeof menus; m++) {
        a.screen = menus[m]; a.cursor = 0;
        for (int i = 0; i < 3; i++) draw_frame(&a, 5000, fb);
        assert(fb[0] && fb[SCREEN_W - 1] && fb[N - SCREEN_W] && fb[N - 1]);
    }
    a.screen = SCR_PLAY;
    L.bands[0] = L.bands[1] = 0;
    for (int i = 0; i < 20; i++) draw_frame(&a, 5000, fb);
    assert(fb[N - 1] && !memcmp(fb + ROOM_TOP * SCREEN_W + SCREEN_W / 2, round_ + ROOM_TOP * SCREEN_W + SCREEN_W / 2, 100));
    draw_corner(114);
    L.bands[0] = L.bands[1] = 0;
    for (int i = 0; i < 20; i++) draw_frame(&a, 5000, fb);
    assert(!memcmp(fb, round_, sizeof round_));
}

/* The light, staged as in the prototype. */
static void lights(void)
{
    static App a;
    Game *g = &a.g;
    static const int8_t m[8][2] = { { 3, 3 }, { 4, 3 }, { 7, 3 }, { 6, 5 }, { 3, 7 }, { 7, 7 }, { 8, 7 }, { 9, 7 } };
    static const struct { int kind, x, y, dir, cx, cy, cdir; } st[4] = { { R_ENGINE, 2, 5, DIR_E, 5, 5, DIR_W }, { R_ENGINE, 5, 3, DIR_S, 5, 7, DIR_N }, { R_MEDBAY, 4, 5, DIR_N, 7, 2, DIR_W }, { R_BRIDGE, 7, 5, DIR_W, 2, 5, DIR_E } };
    for (int s = 0; s < 4; s++) {
        ship(&a, st[s].kind);
        for (int i = 0; i < 7; i++) put(g, m[i][0], m[i][1], T_MACHINE);
        stand_at(g, st[s].x, st[s].y, st[s].dir);
        look(g);
        g->c[0] = creature(g, C_STALKER, S_HUNT, st[s].cx, st[s].cy, st[s].cdir);
        if (s == 1) event(&a, EV_MINE, 0, 8, 8, 0, 900);
        render(&a, 1000, "light");
        if (s == 2) end_sheet();
    }
    end_sheet();
}

/* What the wreck does by itself: quiet, announced, and happening. */
static void dangers(void)
{
    static App a;
    Game *g = &a.g;
    for (int s = 0; s < 3; s++) {
        static const int kind[3] = { R_CORRIDOR, R_LAB, R_ENGINE };
        ship(&a, kind[s]);
        put(g, 2, 1, T_LEAK); put(g, 9, 4, T_CABLE);
        static const int8_t wet[9][2] = { { 8, 4 }, { 7, 4 }, { 7, 3 }, { 6, 3 }, { 7, 2 }, { 8, 5 }, { 8, 3 }, { 6, 4 }, { 9, 5 } }, oil[8][2] = { { 2, 7 }, { 3, 7 }, { 3, 8 }, { 4, 8 }, { 2, 8 }, { 4, 7 }, { 1, 7 }, { 3, 6 } },
                            crack[6][2] = { { 6, 7 }, { 7, 7 }, { 7, 8 }, { 8, 8 }, { 8, 7 }, { 6, 8 } };
        for (int i = 0; i < 9; i++) put(g, wet[i][0], wet[i][1], T_WATER);
        for (int i = 0; i < 8; i++) put(g, oil[i][0], oil[i][1], T_OIL);
        for (int i = 0; i < 6; i++) put(g, crack[i][0], crack[i][1], s && i < 2 ? T_HOLE : T_CRACK);
        data(g, 7, 8, s > 0);
        put(g, 4, 6, T_BARREL);
        for (int r = 0; r < 32; r++) {          /* the turn of the rhythm that shows this state */
            data(g, 2, 1, DIR_S + 4 * (r % 16)); data(g, 9, 4, r % 16);
            if (game_hazard(g, room_x(5) + 2, room_y(5) + 2) == s && game_hazard(g, room_x(5) + 8, room_y(5) + 4) == s) break;
            assert(r < 31);
        }
        stand_at(g, 4, 4, s == 2 ? DIR_S : DIR_E); look(g);
        if (s == 2) for (int i = 0; i < 5; i++) g->fire[room_y(5) + oil[i][1]][room_x(5) + oil[i][0]] = (uint8_t)(i == 4 ? 1 : 6);
        if (s) g->c[0] = creature(g, s == 1 ? C_CRAWLER : C_STALKER, S_HUNT, 7, s == 1 ? 3 : 5, DIR_W);
        render(&a, 1700, s == 0 ? "quiet" : s == 1 ? "announced" : "happening");
    }
    uint32_t const t0 = 30000;
    film(&a, t0, 90, 2, 6, "fire");
    film(&a, t0, 90, 7, 4, "arcs");
    film(&a, t0, 90, 2, 3, "jet");
    ship(&a, R_CORRIDOR); put(g, 6, 5, T_HOLE); put(g, 7, 5, T_CRACK); look(g); was_here(&a); a.move_ms = t0; event(&a, EV_FALL, 1, 6, 5, 0, t0); event(&a, EV_KILL, C_STALKER, 6, 5, DIR_S, t0); film(&a, t0, 60, 6, 5, "fall");
}

/* Who stands before whom: behind, beside and in front of tall things, half way through a step, and in every doorway. */
static void depths(void)
{
    static App a;
    Game *g = &a.g;
    static uint16_t big[3 * 3 * 130 * 3 * 2 * 130 * 3];
    enum { W = 130 };
    static const uint8_t what[3] = { T_MACHINE, T_BARREL, T_LOCKER };
    for (int k = 0; k < 6; k++) {
        ship(&a, R_CARGO);
        for (int i = 0; i < 3; i++) for (int d = 0; d < 1; d++) put(g, 2 + i * 3, 5, what[i]);
        int tx = 5, ty = 5;
        if (k < 3) {                            /* one behind, one beside, one in front of each */
            stand_at(g, 2 + k * 3, 4, DIR_S);
            g->c[0] = creature(g, C_STALKER, S_HUNT, 3 + k * 3 > 9 ? 7 : 3 + k * 3, 5, DIR_W); g->c[1] = creature(g, C_CRAWLER, S_HUNT, 2 + k * 3, 6, DIR_N);
            tx = 2 + k * 3;
        } else {
            put(g, 5, 0, T_DOOR_OPEN); put(g, 10, 5, T_DOOR_OPEN); put(g, 5, 10, T_DOOR_OPEN); put(g, 8, 5, T_FLOOR);
            if (k == 3) { stand_at(g, 5, 0, DIR_N); ty = 1; } else if (k == 4) { stand_at(g, 10, 5, DIR_E); tx = 9; } else { stand_at(g, 5, 10, DIR_S); ty = 9; }
        }
        reach_everything(g);
        was_here(&a);
        if (k == 1) { a.was.py--; a.was.cy[1]++; a.move_ms = 5000; }      /* half way there */
        draw_checked(&a, 5070, "depth");
        int const x0 = clampi(ROOM_LEFT + tx * ART + HALF - W / 2, 0, SCREEN_W - W), y0 = clampi(ROOM_TOP + ty * ART + HALF - W / 2 - 4, 20, 440 - W);
        for (int y = 0; y < W * 3 - 6; y++) for (int x = 0; x < W * 3 - 6; x++) big[(k / 3 * W * 3 + y) * 3 * W * 3 + k % 3 * W * 3 + x] = fb[(y0 + y / 3) * SCREEN_W + x0 + x / 3];
    }
    png("depth", big, 3 * W * 3, 2 * W * 3, false);
}

static void screens(void)
{
    static App a;
    Game *g = &a.g;
    for (int k = 1; k < R_KINDS; k++) {         /* the nine kinds of room */
        world(&a, k);
        g->c[0] = creature(g, k % 3, S_HUNT, 7, 4, DIR_W);
        if (k & 1) { g->c[1] = creature(g, (k + 1) % 3, S_PATROL, 3, 6, DIR_E); }
        g->hp = (uint8_t)(1 + k % 3); g->keycard = k > 4; g->part = k > 6;
        if (k == 4) a.msg = "Something has seen you!";
        render(&a, 1000 + (uint32_t)k * 130, room_name(k));
    }
    end_sheet();

    world(&a, R_MEDBAY); g->air = 888; g->hp_max = g->hp = 4; g->rounds = 3; g->keycard = g->part = 1;          /* the fullest top band */
    assert(94 + text_w(&font_big, "888") < 163);
    render(&a, 1000, "band");
    world(&a, R_CORRIDOR);                      /* arrows on every side */
    g->c[0] = creature(g, C_STALKER, S_HUNT, 15, 5, DIR_W); g->c[1] = creature(g, C_CRAWLER, S_PATROL, -5, 5, DIR_E);
    g->c[2] = creature(g, C_SLEEPER, S_PATROL, 5, 15, DIR_N);
    g->c[0].moved = g->c[1].moved = g->c[2].moved = 1;
    render(&a, 1000, "tracker");

    ship(&a, R_CARGO);                          /* a strike, and everything that can be pushed or thrown */
    put(g, 3, 5, T_BOX); put(g, 6, 4, T_WEIGHT); put(g, 8, 3, T_WEIGHT_BOX); put(g, 2, 3, T_MINE); put(g, 7, 7, T_BARREL); put(g, 3, 8, T_CRATE);
    data(g, 3, 8, IT_MEDKIT);
    look(g);
    g->flag[room_y(5) + 8][room_x(5) + 3] |= F_OPEN;
    g->c[0] = creature(g, C_STALKER, S_HUNT, 5, 3, DIR_S); g->c[0].wind = 2; g->c[0].hp = 2;
    g->c[1] = creature(g, C_SLEEPER, S_ASLEEP, 7, 5, DIR_S);
    g->hp_max = 4; g->hp = 2; g->rounds = 3; g->keycard = g->part = 1; g->air = 47;
    a.msg = "It rears back. Get off red!";
    render(&a, 1000, "strike");

    ship(&a, R_ENGINE);                         /* the ship's devices */
    put(g, 4, 5, T_VALVE); data(g, 4, 5, DIR_N); put(g, 7, 5, T_SWITCH); put(g, 7, 3, T_LEVER); put(g, 2, 5, T_BREAKER); put(g, 2, 7, T_BREAKER_ON);
    for (int x = 3; x <= 7; x++) put(g, x, 7, T_PLATE);
    put(g, 2, 2, T_CARD); put(g, 8, 8, T_PART); put(g, 6, 2, T_STAND);
    stand_at(g, 5, 5, DIR_W); look(g);
    render(&a, 1000, "devices");
    assert(S.preview >= 3);
    g->live[5] = 2; g->steam[room_y(5) + 4][room_x(5) + 4] = g->steam[room_y(5) + 3][room_x(5) + 4] = 3; g->steam[room_y(5) + 2][room_x(5) + 4] = 1;
    g->flag[room_y(5) + 5][room_x(5) + 4] |= F_OPEN;
    g->c[0] = creature(g, C_CRAWLER, S_HUNT, 5, 7, DIR_W); g->c[0].stun = 2; g->c[0].hp = 1;
    stand_at(g, 5, 5, DIR_E); look(g);
    render(&a, 1500, "live");
    g->live[5] = 0; put(g, 7, 5, T_LEVER); look(g);
    render(&a, 1000, "breach_preview");
    a.g.breach[5] = 2; render(&a, 1700, "breach_countdown");
    a.g.breach[5] = AIRLESS; memset(g->steam, 0, sizeof g->steam); render(&a, 1000, "airless");

    world(&a, R_LAB); g->power_cut = 1; g->part = 1; render(&a, 1650, "alarm");
    world(&a, R_BRIDGE);                        /* emergency light, high contrast, calm */
    for (int y = 1; y <= 9; y++) for (int x = 6; x <= 9; x++) g->flag[room_y(5) + y][room_x(5) + x] |= F_VIS | F_SEEN | F_LIT;
    render(&a, 1000, "lit");
    g->c[0] = creature(g, C_STALKER, S_HUNT, 7, 4, DIR_W);
    a.contrast = 1; a.calm = 1; render(&a, 1000, "contrast_calm");

    world(&a, R_QUARTERS); stand_at(g, 2, 1, DIR_N); g->hidden = 1; g->air = -3; look(g);
    g->c[0] = creature(g, C_CRAWLER, S_INVESTIGATE, 4, 2, DIR_W); g->c[1] = creature(g, C_SLEEPER, S_PATROL, 6, 8, DIR_E); g->c[1].moved = 1;
    a.msg = "Hidden. Any direction gets out.";
    render(&a, 1000, "hidden");
    world(&a, R_GALLEY); a.sweep = 3; g->dir = DIR_N; render(&a, 1000, "sweep");
    world(&a, R_CORRIDOR); g->lean = 1 + DIR_S; look(g); render(&a, 1000, "lean");
    world(&a, R_CARGO); a.screen = SCR_AIM; a.aim_slot = PACK; render(&a, 1000, "aim");
    world(&a, R_CARGO); a.going = 1; a.go_x = (uint8_t)(room_x(5) + 5); a.go_y = (uint8_t)(room_y(5) + 10); put(g, 5, 10, T_DOOR_SHUT); g->tile[room_y(10)][room_x(10) + 5] = T_DOOR_SHUT; render(&a, 1000, "going");
    world(&a, R_MEDBAY); a.flash = EV_HIT; a.flash_ms = 1000; g->hp = 1; event(&a, EV_HIT, 0, 6, 5, DIR_W, 1000); render(&a, 1040, "flash_hit");
    a.flash = EV_POWER_CUT; a.flash_ms = 5000; render(&a, 5100, "flash_cut");
    assert(!flash_left(&a, 5400));
    end_sheet();

    world(&a, R_CARGO);
    for (int r = 0; r < 9; r++) if (r != 3) g->flag[room_y(r) + 5][room_x(r) + 5] |= F_SEEN;
    a.screen = SCR_MAP; g->tile[5][20] = T_DOOR_SEALED; g->tile[10][15] = T_DOOR_BOLTED; render(&a, 0, "map");
    g->c[0] = creature(g, C_STALKER, S_PATROL, 15, 5, DIR_W); g->c[1] = creature(g, C_CRAWLER, S_PATROL, 14, 7, DIR_W); g->c[2] = creature(g, C_SLEEPER, S_ASLEEP, -5, 15, DIR_W);
    a.screen = SCR_TARGET; a.target = 6; a.order = A_LURE; render(&a, 0, "target_lure");
    a.order = A_BREACH; a.target = 1; render(&a, 0, "target_breach");
    a.screen = SCR_CONSOLE; g->power = 3; a.cursor = 1; render(&a, 0, "console");
    g->power = 0; a.cursor = 3; render(&a, 0, "console_empty");

    world(&a, R_CARGO); a.screen = SCR_TITLE; a.cursor = 1; render(&a, 200, "title");
    for (int y = 0; y < TITLE_LOGO_H; y++)      /* the round corners of the glass cut nothing off the name, however you lean */
        for (int x = 0; x < TITLE_LOGO_W; x++) {
            uint8_t const v = title_logo[y * TITLE_LOGO_W + x];
            int const in = glass[LOGO_Y + y - 2] + 2, at = LOGO_X + x;
            if (v && v < SPR_SHADE) assert(at >= in && at < SCREEN_W - in);
        }
    a.lean_x = 999; a.lean_y = -999;            /* leaning moves the title by a few pixels, and not with calm on */
    for (int i = 0; i < 40; i++) { draw_prepare(&a, 5000); assert(T.wx >= -5 && T.wx <= 5 && T.wy >= -5 && T.wy <= 5); }
    assert(T.tx > 5 * 64 && T.tx <= 6 * 64 && T.ty < -5 * 64);
    a.calm = 1; draw_prepare(&a, 5000); assert(!T.tx && !T.ty && !T.wx && !T.wy);
    a.calm = 0; a.lean_x = a.lean_y = 0;
    a.has_game = 1; a.cursor = 0; draw_prepare(&a, 6600); render(&a, 6600, "title_seen"); assert(T.there);
    a.msg = "Saving isn't possible."; render(&a, 300, "title_msg"); a.msg = NULL;
    a.screen = SCR_SETTINGS; a.cursor = 2; a.told[0] = 1; render(&a, 0, "settings");
    g->slots = 6; g->pack[0] = IT_AIR; g->pack[1] = IT_MEDKIT; g->pack[2] = IT_NOISE; g->pack[3] = IT_MINE; g->pack[4] = g->pack[5] = IT_NONE;
    a.screen = SCR_PACK; a.cursor = 3; render(&a, 0, "pack");
    a.msg = "Pack full. Medkit stays here."; a.cursor = 9; render(&a, 0, "pack_msg"); a.msg = NULL;
    a.screen = SCR_CONFIRM; a.cursor = 0; render(&a, 0, "confirm");
    a.v = (Voyage){ .ship = 2, .hp = 2, .hp_max = 4, .salvage = 25, .offer = { U_REMOTE, U_PLATING, NO_GEAR },
                    .route = { { K_LINER, 2, L_BREAKERS, 2 }, { K_HULK, 3, L_WEIGHT, 3 } } };
    a.screen = SCR_SHOP; a.cursor = 0; render(&a, 0, "shop");
    a.screen = SCR_ROUTE; a.cursor = 1; render(&a, 0, "route");
    a.v.route[0].kind = K_FREIGHTER; a.v.route[1].kind = K_TANKER; a.v.route[1].lock = L_CARD; a.v.route[0].danger = 1; a.cursor = 0; render(&a, 0, "route2");
    a.v.route[0].kind = K_WARSHIP; render(&a, 0, "route3");
    a.screen = SCR_END; g->outcome = G_DEAD_HIT; g->killer = C_CRAWLER; g->turn = 212; g->air = 57; g->salvage = 21; a.cursor = 0; render(&a, 0, "end");
    g->outcome = G_WON; render(&a, 0, "end_won");
    a.screen = SCR_HELP; render(&a, 0, "help");
    end_sheet();
}

/* The effects as strips, with everything on the same millisecond as the app gives it. */
static void films(void)
{
    static App a;
    Game *g = &a.g;
    uint32_t const t0 = 20000;
#define STAGE(kind) do { ship(&a, kind); was_here(&a); draw_frame(&a, t0 - 40, fb); } while (0)
#define GO() do { a.move_ms = t0; look(g); } while (0)

    ship(&a, R_CORRIDOR); stand_at(g, 3, 5, DIR_E); look(g);                                /* a walk of three steps */
    for (int k = 0; k < 3; k++) {
        was_here(&a); g->px++; look(g); a.move_ms = t0 + (uint32_t)k * 150;
        if (k < 2) for (int f = 0; f < 9; f++) draw_frame(&a, t0 + (uint32_t)(k * 150 + f * 16), fb);
    }
    film(&a, t0 + 300, 17, 6, 5, "step");

    ship(&a, R_CARGO); stand_at(g, 5, 8, DIR_N); g->c[0] = creature(g, C_STALKER, S_HUNT, 5, 3, DIR_S); look(g); was_here(&a); draw_frame(&a, t0 - 40, fb);
    g->c[0].y++; GO(); film(&a, t0, 17, 5, 4, "stalk");
    ship(&a, R_CARGO); g->c[0] = creature(g, C_STALKER, S_HUNT, 6, 5, DIR_W); look(g); was_here(&a); draw_frame(&a, t0 - 40, fb);
    GO(); g->hp = 2; event(&a, EV_HIT, 0, 6, 5, DIR_W, t0); a.flash = EV_HIT; a.flash_ms = t0; film(&a, t0, 42, 5, 5, "hit");
    ship(&a, R_CARGO); g->c[0] = creature(g, C_SLEEPER, S_HUNT, 5, 3, DIR_S); look(g); was_here(&a); draw_frame(&a, t0 - 40, fb);
    g->px--; GO(); event(&a, EV_MISS, 0, 5, 3, DIR_S, t0); film(&a, t0, 42, 5, 4, "miss");
    ship(&a, R_LAB); stand_at(g, 4, 6, DIR_N); g->c[0] = creature(g, C_STALKER, S_HUNT, 5, 3, DIR_S); g->c[0].wind = 3; look(g); was_here(&a);
    a.move_ms = t0 - 400; draw_frame(&a, t0 - 40, fb); assert(S.wind[0] == 3);              /* crouched, and then the leap */
    a.msg = "It crouches to leap. Get off red!"; render(&a, t0 - 30, "crouch"); a.msg = NULL;
    g->c[0].wind = 0; g->c[0].stun = 1; GO(); event(&a, EV_MISS, 0, 5, 3, DIR_S, t0); film(&a, t0, 34, 5, 5, "leap");
    ship(&a, R_ENGINE); stand_at(g, 5, 3, DIR_N); put(g, 5, 0, T_DOOR_SHUT); look(g); was_here(&a); draw_frame(&a, t0 - 40, fb);
    put(g, 5, 0, T_DOOR_OPEN); GO(); event(&a, EV_DOOR, 1, 5, 0, 0, t0); film(&a, t0, 25, 5, 1, "door");
    ship(&a, R_ENGINE); stand_at(g, 8, 5, DIR_E); look(g); was_here(&a); draw_frame(&a, t0 - 40, fb);
    put(g, 10, 5, T_DOOR_OPEN); GO(); event(&a, EV_DOOR, 1, 10, 5, 0, t0); film(&a, t0, 25, 9, 5, "door_side");
    ship(&a, R_CORRIDOR); stand_at(g, 5, 1, DIR_N); put(g, 5, 0, T_DOOR_JAMMED); GO(); was_here(&a); event(&a, EV_FORCE, 0, 5, 0, DIR_N, t0); film(&a, t0, 42, 5, 1, "force");
    ship(&a, R_CORRIDOR); put(g, 5, 0, T_DOOR_BROKEN); stand_at(g, 5, 1, DIR_N); g->c[0] = creature(g, C_STALKER, S_HUNT, 5, 0, DIR_S); g->c[0].hp = 1; g->c[0].stun = 2;
    GO(); was_here(&a); event(&a, EV_CRUSH, 0, 5, 0, 0, t0); event(&a, EV_HURT, 2, 5, 0, 0, t0); film(&a, t0, 42, 5, 1, "crush");
    ship(&a, R_CARGO); stand_at(g, 3, 5, DIR_E); g->c[0] = creature(g, C_STALKER, S_INVESTIGATE, 7, 5, DIR_W); g->c[0].stun = 5; GO(); was_here(&a);
    event(&a, EV_SHOT, 0, 7, 5, DIR_E, t0); event(&a, EV_STUN, 0, 7, 5, 0, t0); a.flash = EV_SHOT; a.flash_ms = t0; film(&a, t0, 25, 5, 5, "shot");
    ship(&a, R_CARGO); stand_at(g, 2, 5, DIR_E); GO(); was_here(&a); event(&a, EV_NOISEMAKER, 0, 6, 5, DIR_E, t0); film(&a, t0, 100, 4, 5, "noisemaker");
    ship(&a, R_ENGINE); stand_at(g, 3, 5, DIR_E); put(g, 4, 5, T_VALVE); data(g, 4, 5, DIR_E); GO(); g->flag[room_y(5) + 5][room_x(5) + 4] |= F_OPEN; was_here(&a);
    for (int x = 5; x < 9; x++) g->steam[room_y(5) + 5][room_x(5) + x] = 3;
    g->c[0] = creature(g, C_CRAWLER, S_HUNT, 7, 5, DIR_W); g->c[0].hp = 1; event(&a, EV_STEAM, 0, 4, 5, DIR_E, t0); event(&a, EV_HURT, 1, 7, 5, 0, t0); film(&a, t0, 58, 6, 5, "steam");
    ship(&a, R_LAB); for (int x = 4; x < 8; x++) for (int y = 4; y < 7; y++) put(g, x, y, T_PLATE);
    stand_at(g, 3, 5, DIR_W); GO(); g->live[5] = 2; was_here(&a); g->c[0] = creature(g, C_SLEEPER, S_HUNT, 6, 5, DIR_W); g->c[0].hp = 3; g->c[0].stun = 2;
    event(&a, EV_SHOCK, 0, 6, 5, 0, t0); event(&a, EV_HURT, 1, 6, 5, 0, t0); film(&a, t0, 50, 6, 5, "shock");
    ship(&a, R_CARGO); stand_at(g, 3, 5, DIR_E); GO(); was_here(&a); event(&a, EV_BLAST, 3, 6, 5, 0, t0); event(&a, EV_KILL, C_CRAWLER, 7, 5, 0, t0); film(&a, t0, 66, 6, 5, "blast");
    render(&a, t0 + 90, "blast_full");
    ship(&a, R_CARGO); stand_at(g, 3, 5, DIR_E); GO(); was_here(&a); put(g, 6, 5, T_SALVAGE); event(&a, EV_KILL, C_STALKER, 6, 5, DIR_W, t0); film(&a, t0, 130, 6, 5, "kill");
    ship(&a, R_CARGO); g->room = 1; g->room_kind[1] = R_CARGO; stand_at(g, 5, 9, DIR_N); reach_everything(g); a.move_ms = t0; was_here(&a); g->breach[1] = AIRLESS;
    event(&a, EV_BREACH, 1, 5, 5, 0, t0); event(&a, EV_KILL, C_SLEEPER, 6, 5, 0, t0); film(&a, t0, 100, 4, 3, "breach");
    render(&a, t0 + 420, "breach_full");
    ship(&a, R_CARGO); put(g, 6, 5, T_SALVAGE); look(g); was_here(&a); draw_frame(&a, t0 - 40, fb); g->px++; put(g, 6, 5, T_FLOOR); GO();
    event(&a, EV_SALVAGE, 8, 6, 5, 0, t0); film(&a, t0, 90, 6, 5, "salvage");
    ship(&a, R_CARGO); put(g, 6, 5, T_CRATE); GO(); was_here(&a); g->flag[room_y(5) + 5][room_x(5) + 6] |= F_OPEN; event(&a, EV_SEARCH, 0, 6, 5, 0, t0); event(&a, EV_PICKUP, IT_MEDKIT, 6, 5, 0, t0);
    film(&a, t0, 90, 6, 5, "crate");
    ship(&a, R_CARGO); look(g); was_here(&a); draw_frame(&a, t0 - 40, fb); put(g, 7, 5, T_BOX); g->px++; GO(); event(&a, EV_PUSH, 0, 6, 5, DIR_E, t0); film(&a, t0, 17, 6, 5, "push");
    ship(&a, R_LAB); g->part = 1; g->power_cut = 1; put(g, 6, 5, T_STAND); GO(); was_here(&a); event(&a, EV_POWER_CUT, 0, 6, 5, 0, t0); event(&a, EV_PICKUP, IT_PART, 6, 5, 0, t0);
    a.flash = EV_POWER_CUT; a.flash_ms = t0; film(&a, t0, 120, 5, 5, "power_cut");
    ship(&a, R_CARGO); g->c[0] = creature(g, C_STALKER, S_HUNT, 6, 5, DIR_W); GO(); was_here(&a); g->hp = 0; g->outcome = G_DEAD_HIT; a.screen = SCR_END; a.end_ms = t0;
    event(&a, EV_HIT, 0, 6, 5, DIR_W, t0); a.flash = EV_HIT; a.flash_ms = t0; film(&a, t0, 110, 5, 5, "death");
    render(&a, t0 + 700, "death_full");
    end_sheet();

    /* a new room comes up from the dark, and time may jump or another game be drawn without harm */
    ship(&a, R_CARGO); stand_at(g, 9, 5, DIR_E); look(g); draw_frame(&a, t0, fb);
    was_here(&a); g->room = 6; stand_at(g, 1, 5, DIR_E); look(g); a.move_ms = t0 + 20;
    draw_frame(&a, t0 + 24, fb);
    double const early = brightness();
    for (int f = 2; f < 20; f++) draw_frame(&a, t0 + 20 + (uint32_t)f * 16, fb);
    assert(early < brightness());
    draw_checked(&a, 5, "back in time"); draw_checked(&a, 0xFFFFFFF0u, "far ahead"); draw_checked(&a, 16, "past the end of the clock");
    static App b;
    world(&b, R_LAB); draw_checked(&b, 40, "another game"); draw_checked(&a, 60, "and back");
    /* anything at all may be in the list of events, wherever it happened */
    for (int e = 0; e < EV_COUNT; e++)
        for (int age = 0; age < 1600; age += 97) {
            static const uint8_t at[4][2] = { { 5, 5 }, { 0, 0 }, { 10, 10 }, { 15, 3 } };
            ship(&a, 1 + e % 9); look(g); a.move_ms = t0;
            for (int i = 0; i < 4; i++) event(&a, e, i * 85, at[i][0], at[i][1], i, t0);
            a.calm = (uint8_t)(e & 1);
            draw_checked(&a, t0 + (uint32_t)age, "events");
        }
}

/* Every name the blue button can have, every goal, menu line and gear must fit. */
static void test_fit(void)
{
    static App a;
    Game *g = &a.g;
    static const uint8_t lists[] = { SCR_TITLE, SCR_SETTINGS, SCR_PACK, SCR_CONFIRM, SCR_END, SCR_CONSOLE, SCR_SHOP, SCR_ROUTE };
    ship(&a, R_CARGO);
    for (int v = 0; v < 24; v++)
        for (size_t s = 0; s < sizeof lists; s++) {
            MenuLine m[MENU_MAX];
            a.screen = lists[s];
            for (int i = 0; i < g->slots; i++) g->pack[i] = (uint8_t)((v + i) % IT_COUNT);
            g->rounds = (uint8_t)(v % 4); g->outcome = (uint8_t)(v % 4); a.v.ship = (uint8_t)(v % SHIPS);
            for (int i = 0; i < 3; i++) a.v.offer[i] = (uint8_t)((v + i) % U_COUNT);
            a.sound = a.vibrate = a.contrast = a.calm = (uint8_t)(v & 1);
            int const n = app_menu(&a, m), prices = lists[s] == SCR_SHOP;
            assert(n <= MENU_MAX);
            int const max = prices ? 360 : lists[s] == SCR_PACK ? MENU_W_ICON : MENU_W;
            for (int i = 0; i < n; i++) {       /* every line at the one size, a gap before its price, a note that fits its place */
                int const w = text_w(&font_big, m[i].text);
                if (w > max) { printf("menu line too long: %s (%d > %d)\n", m[i].text, w, max); bad++; }
                a.cursor = (uint8_t)i;
                const char *t = app_note(&a);
                if (t && !two_lines(t, NOTE_ONE, NOTE_BASE1, NOTE_BASE2)) { printf("note too long: %s\n", t); bad++; }
            }
            a.cursor = 0;
            const char *hd = app_heading(&a);
            if (text_w(&font_head, hd) > 272) { printf("heading too long: %s\n", hd); bad++; }
        }
    for (int i = 0; i < 6; i++) if (HELP_X + text_w(&font_small, HELP[i]) > SCREEN_W - 12) { printf("help line too long: %s\n", HELP[i]); bad++; }
    /* the names of the blue button, read from the app's own table: capitals only */
    char path[512], line[512];
    const char *slash = strrchr(__FILE__, '/');
    snprintf(path, sizeof path, "%.*s../core/app.c", slash ? (int)(slash - __FILE__ + 1) : 0, __FILE__);
    FILE *f = fopen(path, "r");
    assert(f);
    int found = 0;
    while (fgets(line, sizeof line, f))
        for (char *p = strstr(line, "[ACT_"); p; p = strstr(p, "[ACT_")) {
            char *q = strchr(p, '"'), *r = q ? strchr(q + 1, '"') : NULL;
            if (!r) break;
            *r = 0;
            if (text_w(&font_big, q + 1) > 296) { printf("action too long: %s\n", q + 1); bad++; }
            found++;
            p = r + 1;
        }
    fclose(f);
    assert(found == ACT_COUNT);
}

/* The same moment drawn without anything kept from before. */
static void from_nothing(const App *a, uint32_t now, uint16_t *px)
{
    memset(&L, 0xA5, sizeof L);
    L.ready = 0; L.room_key = 0; L.wave = 0; L.burns = false;
    for (int i = 0; i < 18; i++) draw_frame(a, now, px);
}

/* A real game played at random, with frames of every length, some left out, and visits to the menus. Whenever everything
 * is at rest, nothing may be left in the picture from before. */
static void test_rest(void)
{
    static App a;
    static uint16_t kept[N], anew[N];
    uint32_t r = 12345, now = 100000;
    int compared = 0;
#define RND(n) (r = r * 1664525u + 1013904223u, (int)(r >> 16) % (n))
    for (int run = 0; run < 14; run++) {
        Events ev = { .n = 0 };
        app_init(&a);
        app_press(&a, B_BLUE, now += 1000, (uint32_t)run * 77 + 5, &ev);
        a.calm = run % 5 == 4;
        for (int step = 0; step < 90 && a.has_game == 1 && a.g.outcome == G_PLAY; step++) {
            ev = (Events){ .n = 0 };
            a.g.hp = a.g.hp_max; a.g.air = 300;
            if (step == 40 && run % 3 == 1) a.g.power_cut = 1;
            if (!RND(8)) game_lamp(&a.g);
            if (a.screen == SCR_PLAY && !RND(12)) app_press(&a, B_RED, now, 1, &ev);
            else if (a.screen != SCR_PLAY) app_press(&a, B_RED, now, 1, &ev);
            else app_press(&a, RND(9) ? (Button)RND(4) : B_BLUE, now, 1, &ev);
            for (int f = RND(5); f > 0; f--) { now += 20 + (uint32_t)RND(380); if (RND(4)) draw_frame(&a, now, kept); }
            if (RND(3) || a.screen != SCR_PLAY || a.g.power_cut) { now += 20 + (uint32_t)RND(200); continue; }
            for (int f = 0; f < 60; f++) draw_frame(&a, now += 50, kept);
            from_nothing(&a, now, anew);
            for (int i = 0; i < N; i++) if (kept[i] != anew[i]) { int c = 0, y1 = 0; for (int k = 0; k < N; k++) if (kept[k] != anew[k]) { c++; y1 = k; } printf("%04x anew %04x, %d pixels, last %d,%d; ", kept[i], anew[i], c, y1 % SCREEN_W, y1 / SCREEN_W); printf("run %d, step %d: left over from before at %d,%d (tile %d,%d)\n", run, step, i % SCREEN_W, i / SCREEN_W, (i % SCREEN_W - ROOM_LEFT) / ART, (i / SCREEN_W - ROOM_TOP) / ART); exit(1); }
            compared++;
        }
    }
    printf("nothing left over in %d pictures from random play\n", compared);
    assert(compared > 100);
}

/* Drawing in two halves, in either order and over rubbish, gives the very same picture as drawing it whole. */
static void test_halves(void)
{
    static App a;
    static uint16_t whole[N], parts[N];
    static const uint8_t all[] = { SCR_PLAY, SCR_AIM, SCR_TITLE, SCR_MAP, SCR_TARGET, SCR_HELP, SCR_ROUTE, SCR_SHOP, SCR_PACK, SCR_CONSOLE, SCR_END, SCR_SETTINGS };
    for (size_t s = 0; s < sizeof all; s++)
        for (uint32_t t = 0; t < 900; t += 90) {
            world(&a, 1 + (int)s % 9);
            a.g.c[0] = creature(&a.g, C_STALKER, S_HUNT, 6, 5, DIR_W);
            event(&a, EV_BLAST, 3, 5, 6, 0, 7000); event(&a, EV_HIT, 0, 6, 5, DIR_W, 7000);
            a.move_ms = 7000; a.flash = EV_HIT; a.flash_ms = 7000; a.screen = all[s];
            for (int i = 0; i < 18; i++) draw_frame(&a, 7000 + t, whole);
            memset(parts, 0x5A, sizeof parts);
            draw_prepare(&a, 7000 + t);
            draw_frame_part(&a, 7000 + t, parts, 1);
            draw_frame_part(&a, 7000 + t, parts, 0);
            for (int i = 0; i < N; i++) if (whole[i] != parts[i]) { printf("halves differ: screen %d, time %d, at %d,%d\n", all[s], (int)t, i % SCREEN_W, i / SCREEN_W); exit(1); }
        }
    /* what is kept from the last frame never shows: the same moment drawn from nothing is the same picture */
    world(&a, R_CARGO);
    was_here(&a);
    for (int i = 0; i < 40; i++) {
        a.g.dir = (uint8_t)(i / 10);
        draw_frame(&a, 9000 + (uint32_t)i * 33, parts);
    }
    from_nothing(&a, 9000 + 39 * 33, whole);
    for (int i = 0; i < N; i++) if (whole[i] != parts[i]) { int c = 0; for (int k = 0; k < N; k++) c += whole[k] != parts[k]; printf("left over from before at %d,%d: %04x, anew %04x, %d in all, wave %d\n", i % SCREEN_W, i / SCREEN_W, parts[i], whole[i], c, L.wave); exit(1); }
}

/* A tap in the middle of every line, room and card finds it. */
static void test_hit(void)
{
    static App a;
    static const uint8_t lists[] = { SCR_TITLE, SCR_SETTINGS, SCR_PACK, SCR_CONFIRM, SCR_CONSOLE, SCR_END };
    ship(&a, R_CARGO);
    a.g.slots = 6;
    assert(ROW >= 44);
    for (size_t s = 0; s < sizeof lists; s++) {
        MenuLine m[MENU_MAX];
        a.screen = lists[s];
        int const n = app_menu(&a, m);
        bool found[MENU_MAX] = { false };
        for (a.cursor = 0; a.cursor < n; a.cursor++) {              /* long lists move with the cursor */
            ListBox const b = list_box(&a, m);
            for (int r = 0; r < b.show && r < n; r++)
                for (int x = 60; x < SCREEN_W - 50; x += 140) {
                    int const i = draw_hit(&a, x, b.top + r * ROW + ROW / 2);
                    assert(i == b.first + r);
                    found[i] = true;
                }
            assert(a.cursor >= b.first && a.cursor < b.first + b.show);
        }
        for (int i = 0; i < n; i++) assert(found[i]);
        assert(draw_hit(&a, 200, 10) == HIT_NONE);
    }
    a.screen = SCR_TARGET; a.target = 6;
    for (int r = 0; r < ROOMS; r++)
        assert(draw_hit(&a, MAP_X + r % GRID * (CELL + GAP) + CELL / 2, MAP_Y + r / GRID * (CELL + GAP) + CELL / 2) == (a.g.room_kind[r] ? r : HIT_NONE));
    assert(draw_hit(&a, 200, 482) == 6);
    a.screen = SCR_SHOP;
    for (int i = 0; i < 3; i++) assert(draw_hit(&a, BAY_X(i) + BAY_W / 2, SHELF_Y + SHELF_H / 2) == i);
    for (int i = 3; i < 5; i++) assert(draw_hit(&a, MID, SHOP_ROWS + (i - 3) * ROW + ROW / 2) == i);
    a.screen = SCR_ROUTE;
    for (int i = 0; i < 2; i++) assert(draw_hit(&a, CARD_X + i * (CARD_W + CARD_GAP) + CARD_W / 2, 200) == i);
        a.screen = SCR_MAP; assert(draw_hit(&a, 200, 480) == HIT_BACK && draw_hit(&a, 200, 200) == HIT_NONE);
    a.screen = SCR_HELP; assert(draw_hit(&a, 200, 470) == HIT_BACK);
    a.screen = SCR_AIM; assert(draw_hit(&a, 200, 475) == HIT_BACK && draw_hit(&a, 200, 200) == HIT_NONE);
    a.screen = SCR_PLAY; assert(draw_hit(&a, 200, 20) == HIT_STATUS && draw_hit(&a, 200, 43) == HIT_STATUS && draw_hit(&a, 200, 460) == HIT_ACTION && draw_hit(&a, 200, 200) == HIT_NONE);
}

static void test_speed(void)
{
    static App a;
    struct timespec t0, t1;
    for (int busy = 0; busy < 2; busy++) {
        world(&a, R_CARGO);
        a.g.c[0] = creature(&a.g, C_STALKER, S_HUNT, 7, 4, DIR_W);
        a.g.power_cut = (uint8_t)busy;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        for (int i = 0; i < 300; i++) {
            uint32_t const now = 1000 + (uint32_t)i * 33;
            if (busy && i % 20 == 0) { event(&a, EV_BLAST, 3, 6, 5, 0, now); a.move_ms = now; }
            draw_frame(&a, now, fb);
        }
        clock_gettime(CLOCK_MONOTONIC, &t1);
        printf("%s: %.2f ms\n", busy ? "a frame with a blast" : "play frame", ((t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6) / 300);
    }
}

static void test_flags(void)
{
    static App a;
    world(&a, R_CARGO);
    assert(draw_led(&a) == 0x00FF00);
    a.g.air = 100; assert(draw_led(&a) == 0xFF9000);
    a.g.air = 60; assert(draw_led(&a) == 0xFF0000);
    assert(draw_animating(&a, 50000) && !draw_busy(&a, 50000));
    a.move_ms = 50000; assert(draw_busy(&a, 50040) && !draw_busy(&a, 52000));
    event(&a, EV_BLAST, 3, 5, 5, 0, 60000); assert(draw_busy(&a, 60300) && !draw_busy(&a, 62000));
    a.screen = SCR_MAP; assert(!draw_animating(&a, 80000) && !draw_busy(&a, 80000));
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    mkdir("build-shots", 0755);
    test_sizes();
    test_strings("game.c");
    test_strings("app.c");
    test_contrast();
    test_fit();
    test_flags();
    lights();
    dangers();
    depths();
    screens();
    nights();
    shades();
    themes();
    bands();
    structure();
    test_pitch();
    test_square();
    films();
    test_halves();
    test_rest();
    test_hit();
    test_speed();
    if (bad) { printf("test_draw: %d problems\n", bad); return 1; }
    puts("test_draw: ok");
    return 0;
}
