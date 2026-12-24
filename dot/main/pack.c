/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Run lengths: a byte c below 128 is followed by c + 1 bytes as they are; from
 * 128 up, by one byte to repeat c - 125 times. */
#include "pack.h"

#include <string.h>

#define RUN_MIN 3U
#define RUN_MAX 130U
#define LIT_MAX 128U

static size_t run_at(const uint8_t *p, size_t i, size_t n)
{
    size_t r = 1;

    while (i + r < n && r < RUN_MAX && p[i + r] == p[i]) {
        r++;
    }
    return r;
}

static size_t squeeze(const uint8_t *in, size_t n, uint8_t *out)
{
    size_t o = 0;

    for (size_t i = 0; i < n;) {
        size_t r = run_at(in, i, n);

        if (r >= RUN_MIN) {
            out[o++] = (uint8_t)(r + 125U);
            out[o++] = in[i];
        } else {
            for (r = 1; i + r < n && r < LIT_MAX && run_at(in, i + r, n) < RUN_MIN; r++) {
            }
            out[o++] = (uint8_t)(r - 1U);
            memcpy(out + o, in + i, r);
            o += r;
        }
        i += r;
    }
    return o;
}

size_t pack(const uint8_t *in, size_t n, uint8_t *work, uint8_t *out, size_t cap)
{
    size_t const len = squeeze(in, n, work);
    size_t code = 0, o = 1;
    uint8_t run = 1;                /* COBS: bytes to the next zero */

    for (size_t i = 0; i < len; i++) {
        if (o + 1 >= cap) {
            return 0;
        }
        if (work[i] != 0) {
            out[o++] = work[i];
            run++;
        }
        if (work[i] == 0 || run == 0xFF) {
            out[code] = run;
            code = o++;
            run = 1;
        }
    }
    if (code >= cap) {
        return 0;
    }
    out[code] = run;
    return o;
}

size_t unpack(const uint8_t *in, size_t n, uint8_t *work, uint8_t *out, size_t cap)
{
    size_t len = 0, o = 0;

    for (size_t i = 0; i < n;) {
        uint8_t const code = in[i++];

        if (code == 0 || i + code - 1U > n) {
            return 0;
        }
        memcpy(work + len, in + i, code - 1U);
        len += code - 1U;
        i += code - 1U;
        if (code != 0xFF && i < n) {
            work[len++] = 0;
        }
    }
    for (size_t i = 0; i < len;) {
        uint8_t const c = work[i++];
        size_t const r = c < LIT_MAX ? c + 1U : c - 125U;

        if (o + r > cap || i + (c < LIT_MAX ? r : 1U) > len) {
            return 0;
        }
        if (c < LIT_MAX) {
            memcpy(out + o, work + i, r);
            i += r;
        } else {
            memset(out + o, work[i++], r);
        }
        o += r;
    }
    return o;
}
