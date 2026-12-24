/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "app.h"
/* Draws the whole 410 x 502 RGB565 screen (native byte order). Integer maths only, no allocation.
 * It remembers a little between calls to smooth things, so draw one App at a time. */
void draw_frame(const App *a, uint32_t now_ms, uint16_t *fb);
/* The same frame in steps, for two cores: draw_prepare on one of them (it calls the rules, which share a scratch table),
 * then part 0, the upper half, and part 1, the lower, in any order or at the same time. Each part only reads what
 * draw_prepare left and writes its own rows of fb. */
void draw_prepare(const App *a, uint32_t now_ms);
void draw_frame_part(const App *a, uint32_t now_ms, uint16_t *fb, int part);
/* How round the corners of the screen are, in pixels. 114, the Dot's glass, unless told otherwise before the first frame. */
void draw_corner(int radius);
/* True while something on screen moves, so the platform should keep drawing. */
bool draw_animating(const App *a, uint32_t now_ms);
/* True while something needs about 30 pictures a second: a step, a door, a blast. For the slow life of the ship
 * (draw_animating without this) ten are enough. */
bool draw_busy(const App *a, uint32_t now_ms);
/* What is drawn at a point, for app_touch: a menu line, a room on a map, a card, or HIT_... */
int draw_hit(const App *a, int x, int y);
/* Status light colour for the air, 0xRRGGBB; 0 is off. */
uint32_t draw_led(const App *a);
