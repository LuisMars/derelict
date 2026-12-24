/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sense.h"

#include <math.h>
#include <string.h>

/* Which chip axis points along the screen's right, its up and out of the glass.
 * Taken from the dice app, not yet seen on a device. To check, log out's
 * tilt_x, tilt_y and yaw and:
 *   stand the Dot upright facing you: tilt_y is about +1000, tilt_x about 0.
 *     tilt_y near -1000: flip UP_SIGN. tilt_x near 1000 instead: swap the axes.
 *   dip its right edge: tilt_x goes up. If it goes down, flip RIGHT_SIGN.
 *   lay it flat, screen up, and turn it clockwise: yaw goes up. If it goes
 *     down, flip OUT_SIGN. */
#define RIGHT_AXIS  0
#define UP_AXIS     1
#define OUT_AXIS    2
#define RIGHT_SIGN  1.0f
#define UP_SIGN     1.0f
#define OUT_SIGN    1.0f

#define GRAVITY_MS  100.0f      /* the low pass that finds gravity */
#define BIAS_MS     2000.0f     /* and the gyro's offset, while still */
#define GAP_MS      200U        /* longer than this, sampling had stopped */
#define STILL_MG    60.0f       /* still: no jolt, ... */
#define STILL_STEP  1500.0f     /* ... a gyro that hardly changes, mdps ... */
#define STILL_MDPS  15000.0f    /* ... and no more than an offset can be */

static float    l_g[3];         /* the accelerometer, low passed: it points up */
static float    l_bias[3], l_last[3];
static float    l_yaw_mdeg;
static uint32_t l_ms;
static bool     l_started;

void sense_feed(const int32_t a_mg[3], const int32_t w_mdps[3], uint32_t now_ms, bool muted, Sense *out)
{
    static const int   AXIS[3] = { RIGHT_AXIS, UP_AXIS, OUT_AXIS };
    static const float SIGN[3] = { RIGHT_SIGN, UP_SIGN, OUT_SIGN };
    float a[3], w[3], jolt = 0, step = 0, rate = 0;
    uint32_t const dt = now_ms - l_ms;
    bool const fresh = !l_started || dt > GAP_MS;

    for (int i = 0; i < 3; i++) {
        a[i] = SIGN[i] * (float)a_mg[AXIS[i]];
        w[i] = SIGN[i] * (float)w_mdps[AXIS[i]];
        if (fresh) {
            l_g[i] = a[i];
            l_last[i] = w[i];
        }
        jolt += (a[i] - l_g[i]) * (a[i] - l_g[i]);
        step += (w[i] - l_last[i]) * (w[i] - l_last[i]);
        rate += w[i] * w[i];
        l_last[i] = w[i];
    }
    jolt = sqrtf(jolt);
    bool const still = !muted && jolt < STILL_MG && step < STILL_STEP * STILL_STEP
                       && rate < STILL_MDPS * STILL_MDPS;
    float const t = fresh ? 0.0f : (float)dt;
    float g2 = 0, turn = 0;

    for (int i = 0; i < 3; i++) {
        l_g[i] += (a[i] - l_g[i]) * t / (t + GRAVITY_MS);
        if (still) {
            l_bias[i] += (w[i] - l_bias[i]) * t / (t + BIAS_MS);
        }
        g2 += l_g[i] * l_g[i];
        turn += (w[i] - l_bias[i]) * l_g[i];
    }
    /* l_g points up, and a turn to the right is one about down. */
    if (g2 > 1.0f) {
        l_yaw_mdeg -= turn / sqrtf(g2) * t / 1000.0f;
    }
    l_ms = now_ms;
    l_started = true;

    out->tilt_x = (int16_t)-l_g[0];     /* gravity is against l_g: right ... */
    out->tilt_y = (int16_t)l_g[1];      /* ... and down the screen, against up */
    out->shake = muted ? 0 : (uint16_t)(jolt < 65535.0f ? jolt : 65535.0f);
    out->yaw = (int32_t)(l_yaw_mdeg / 100.0f);
}
