/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A bare picture for trying the platform layer while draw.c is being rewritten: build with STUB_DRAW=1. */
#include "draw.h"

static void box(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) fb[j * SCREEN_W + i] = c;
}

void draw_frame(const App *a, uint32_t now_ms, uint16_t *fb)
{
    box(fb, 0, 0, SCREEN_W, SCREEN_H, 0x0000);
    if (a->screen == SCR_PLAY) {
        for (int y = 0; y < ROOM; y++)
            for (int x = 0; x < ROOM; x++)
                box(fb, ROOM_LEFT + x * TILE_PX, ROOM_TOP + y * TILE_PX, TILE_PX - 1, TILE_PX - 1,
                    a->g.tile[room_y(a->g.room) + y][room_x(a->g.room) + x] == T_FLOOR ? 0x39E7 : 0x8410);
        box(fb, ROOM_LEFT + (a->g.px - room_x(a->g.room)) * TILE_PX + 4,
            ROOM_TOP + (a->g.py - room_y(a->g.room)) * TILE_PX + 4, TILE_PX - 8, TILE_PX - 8, 0xFD20);
    } else {
        MenuLine m[MENU_MAX];
        int n = app_menu(a, m);
        for (int i = 0; i < n; i++)     /* one bar a line, the chosen one amber */
            box(fb, 80, 90 + i * 40, 250, 30, i == a->cursor ? 0xFD20 : m[i].on ? 0x8410 : 0x39E7);
    }
    box(fb, 100, 470, (int)(now_ms / 10 % 200), 4, 0x07FF);     /* shows frames are moving */
}

bool draw_animating(const App *a, uint32_t now_ms) { return a->move_ms && now_ms - a->move_ms < 200; }
uint32_t draw_led(const App *a) { (void)a; return 0; }
