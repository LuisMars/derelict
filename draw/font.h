/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

/* x, y: from the pen position on the baseline to the glyph's top left. */
typedef struct { uint8_t w, h; int8_t x, y; uint8_t adv; uint16_t off; } Glyph;
typedef struct { const Glyph *g; const uint8_t *bits; } Font;   /* ASCII 32..126 */
extern const Font font_big, font_small;                         /* to read: cells of 34 px and 28 px, measured on "Hdxpg" */
extern const Font font_head;                                    /* stencil, for headings only: 30 px */
