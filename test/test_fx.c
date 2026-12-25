/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "fx.h"
#undef NDEBUG
#define MAX (FX_RATE * 5)
static int16_t out[MAX];

/* Energy above and below about 480 Hz, by a steep pair of one-pole filters: enough to tell bass from the rest. */
static double high_share(int n)
{
    double k = 1 - exp(-2 * M_PI * 480 / FX_RATE), a = 0, b = 0, hi = 0, all = 0;
    for (int i = 0; i < n; i++) { double const x = out[i]; a += k * (x - a); b += k * (x - a - b); double const h = x - a - b; hi += h * h; all += x * x; }
    return all > 0 ? hi / all : 0;
}

int main(void)
{
    static Synth s;
    double worst = 1;
    for (int small = 0; small < 2; small++)
        for (int type = 1; type < EV_COUNT; type++)
            for (int a = 0; a <= (type == EV_PING ? 3 : type == EV_DOOR || type == EV_BREAK ? 1 : 0); a++) {
                synth_init(&s, small);
                synth_play(&s, (Event){ .type = (uint8_t)type, .a = (uint8_t)a });
                if (type == EV_WAIT || type == EV_EMPTY) { assert(synth_silent(&s)); continue; }
                memset(out, 0, sizeof out);
                int n = 0, peak = 0;
                while (!synth_silent(&s) && n < MAX) { synth_render(&s, out + n, 480); n += 480; }
                assert(n < MAX);                                        /* it ends */
                for (int i = 0; i < n; i++) if (out[i] > peak) peak = out[i]; else if (-out[i] > peak) peak = -out[i];
                if (peak < 1200) { printf("event %d/%d is too quiet: %d\n", type, a, peak); return 1; }
                assert(out[0] > -900 && out[0] < 900 && out[n - 1] > -300 && out[n - 1] < 300);         /* no clicks */
                if (small) { double const h = high_share(n); if (h < worst) worst = h; }
            }
    /* Everything at once stays inside the ceiling and does not hang. */
    synth_init(&s, true);
    for (int i = 0; i < 40; i++) { synth_play(&s, (Event){ .type = EV_BLAST }); synth_play(&s, (Event){ .type = EV_HIT }); synth_render(&s, out, 480); }
    for (int i = 0; i < 480; i++) assert(out[i] > -32200 && out[i] < 32200);
    /* The mood: hum and heartbeat aboard, silence after leaving. */
    static App a;
    app_init(&a);
    Events ev = { 0 };
    app_press(&a, B_BLUE, 1000, 5, &ev);
    synth_init(&s, false);
    a.g.c[0].state = S_HUNT;
    double sum = 0;
    for (int i = 0; i < 300; i++) { synth_mood(&s, &a); synth_render(&s, out, 960); for (int k = 0; k < 960; k++) sum += fabs((double)out[k]); }
    assert(sum / 288000 > 300 && !synth_silent(&s));
    /* The title has its own quiet mood; the end of a run is silent. */
    double low = 0;
    a.screen = SCR_TITLE;
    for (int i = 0; i < 600; i++) { synth_mood(&s, &a); synth_render(&s, out, 960); if (i >= 300) for (int k = 0; k < 960; k++) low += fabs((double)out[k]); }
    assert(!synth_silent(&s) && low / 288000 > 80 && low < sum);
    a.screen = SCR_END;
    for (int i = 0; i < 300; i++) { synth_mood(&s, &a); synth_render(&s, out, 960); }
    assert(synth_silent(&s));
    Pulse p[4];
    /* What happens all the time never runs the motor. */
    static const uint8_t OFTEN[] = { EV_STEP, EV_PING, EV_DOOR, EV_BUMP, EV_PUSH, EV_PICKUP, EV_SEARCH, EV_SALVAGE, EV_STILT, EV_CLICK };
    for (size_t k = 0; k < sizeof OFTEN; k++) assert(!fx_pulses((Event){ .type = OFTEN[k], .a = 3 }, p));
    for (int type = 0; type < EV_COUNT; type++) {
        int const n = fx_pulses((Event){ .type = (uint8_t)type }, p);
        for (int i = 0; i < n; i++) assert(p[i].ms_on >= 15 && p[i].ms_on <= 80 && p[i].gain && p[i].gain <= 100);
    }
    printf("fx ok; on the small speaker every sound has at least %.0f%% of its energy above 480 Hz\n", worst * 100);
    return 0;
}
