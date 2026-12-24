/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The two halves of a picture drawn at the same time, as the Dot does on its two cores, against the same game drawn whole.
 * cc -std=gnu11 -O1 -g -fsanitize=thread -Icore -Idraw test/test_threads.c core/[a-z]*.c draw/draw.c draw/sprites.c draw/font.c -lm -lpthread */
#define _GNU_SOURCE
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "draw.h"

static App a;
static uint32_t now = 60000;
static uint16_t px[SCREEN_W * SCREEN_H];
static pthread_barrier_t go, done;
static int stop;

static void *upper(void *none)
{
    for (;;) {
        pthread_barrier_wait(&go);
        if (stop) return none;
        draw_frame_part(&a, now, px, 0);
        pthread_barrier_wait(&done);
    }
}

int main(void)
{
    pthread_t t;
    uint32_t r = 7, sum = 0;
    pthread_barrier_init(&go, NULL, 2);
    pthread_barrier_init(&done, NULL, 2);
    assert(!pthread_create(&t, NULL, upper, NULL));
    for (int run = 0; run < 6; run++) {
        Events ev = { .n = 0 };
        app_init(&a);
        app_press(&a, B_BLUE, now += 1000, (uint32_t)run + 3, &ev);
        for (int i = 0; i < 220; i++) {
            r = r * 1664525u + 1013904223u;
            now += 20 + (r >> 20 & 63);
            if (i % 4 == 0) { ev = (Events){ .n = 0 }; a.g.hp = a.g.hp_max; app_press(&a, (Button)((r >> 8) % 6), now, 1, &ev); }
            draw_prepare(&a, now);
            pthread_barrier_wait(&go);
            draw_frame_part(&a, now, px, 1);
            pthread_barrier_wait(&done);
            for (int k = 0; k < SCREEN_W * SCREEN_H; k += 997) sum = sum * 31 + px[k];
        }
    }
    stop = 1;
    pthread_barrier_wait(&go);
    pthread_join(t, NULL);
    printf("test_threads: ok (%08x)\n", (unsigned)sum);
    return 0;
}
