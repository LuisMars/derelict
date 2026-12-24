/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A save squeezed into bytes none of which is zero, to be kept as strings. A
 * save is mostly runs of the same tile: run lengths, then COBS. */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* Returns the packed length, or 0 when it does not fit in cap. work holds n + n / 128 + 1. */
size_t pack(const uint8_t *in, size_t n, uint8_t *work, uint8_t *out, size_t cap);
/* The reverse: the length, or 0 when damaged or longer than cap. work as large as in. */
size_t unpack(const uint8_t *in, size_t n, uint8_t *work, uint8_t *out, size_t cap);
