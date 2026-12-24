/* SPDX-License-Identifier: GPL-3.0-or-later */
/* How clean the mix is: a busy minute of play, for a large and a small speaker. Writes build-sounds/mix_*.wav. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fx.h"
#include "sounds.h"
static void wav(const char *name, const int16_t *x, uint32_t n)
{
    FILE *f = fopen(name, "wb");
    if (!f) return;
    uint32_t const h[11] = { 0x46464952, 36 + n * 2, 0x45564157, 0x20746d66, 16, 0x00010001, FX_RATE, FX_RATE * 2, 0x00100002, 0x61746164, n * 2 };
    fwrite(h, 4, 11, f);
    fwrite(x, 2, n, f);
    fclose(f);
}
int main(void)
{
    enum { SEC = 40, N = FX_RATE * SEC, B = 480 };
    static int16_t out[N];
    static const uint8_t BUSY[] = { EV_STEP, EV_STEP, EV_DOOR, EV_STEAM, EV_HIT, EV_SHOT, EV_BLAST, EV_STEP, EV_BREAK, EV_SHOCK, EV_FIRE, EV_CRACK, EV_FALL, EV_BREACH };
    int bad = 0;
    for (int small = 0; small < 2; small++) {
        static Synth s;
        static App a;
        Events ev = { 0 };
        app_init(&a);
        app_press(&a, B_BLUE, 1000, 42, &ev);
        synth_init(&s, small);
        unsigned k = 0;
        for (int i = 0; i < N; i += B) {
            if (i % (FX_RATE / 4) == 0) synth_mood(&s, &a);
            /* 10 s of ship alone, then ever more at once */
            if (i > FX_RATE * 10 && i % (i > FX_RATE * 25 ? FX_RATE / 5 : FX_RATE / 2) == 0) synth_play(&s, (Event){ .type = BUSY[k++ % sizeof BUSY] });
            synth_render(&s, out + i, B);
        }
        long flat = 0, over = 0;
        double quiet = 0, loud = 0;
        int jump = 0;
        for (int i = 1; i < N; i++) {
            int const v = abs(out[i]), d = abs(out[i] - out[i - 1]);
            over += v > 29010;
            flat += v > 24000 && d < 40;                /* pressed flat against the ceiling */
            if (i < FX_RATE * 10) { quiet += (double)v * v; if (d > jump) jump = d; }
            if (i > FX_RATE * 25) loud += (double)v * v;
        }
        printf("%s speaker: ship alone %.0f rms, largest step %d; busy %.0f rms, %.2f%% of samples over the ceiling, %.2f%% flattened\n",
               small ? "small" : "large", sqrt(quiet / (FX_RATE * 10)), jump, sqrt(loud / (FX_RATE * 15)), over * 100.0 / N, flat * 100.0 / N);
        bad += flat * 1000 > N;
        wav(small ? "build-sounds/mix_small.wav" : "build-sounds/mix_large.wav", out, N);
    }
    return bad != 0;
}
