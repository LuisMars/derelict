/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "trace.h"

#include <stdatomic.h>
#include <stdbool.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "kode_sys.h"

#define TAG         "trace"
#define RING        64U
#define LINES       14U             /* more would swamp the log, and slow what is measured */
#define BACK_US     1500000         /* how far before the dump */
#define APART_US    3000000         /* between two dumps */

typedef struct {
    const char *what;
    int64_t     end_us;
    uint32_t    took_us;
    uint8_t     core;
} entry_t;

static entry_t      l_ring[RING];
static uint32_t     l_at;
static portMUX_TYPE l_lock = portMUX_INITIALIZER_UNLOCKED;
static atomic_bool  l_tripped;

void trace_add(const char *what, int64_t from_us)
{
    int64_t const now = esp_timer_get_time();
    entry_t const e = { what, now, (uint32_t)(now - from_us), (uint8_t)xPortGetCoreID() };

    portENTER_CRITICAL(&l_lock);
    l_ring[l_at++ % RING] = e;
    portEXIT_CRITICAL(&l_lock);
}

void trace_trip(void)
{
    atomic_store(&l_tripped, true);
}

void trace_dump(void)
{
    static int64_t last_us = -APART_US;
    int64_t const now = esp_timer_get_time();

    if (!atomic_load(&l_tripped) || now - last_us < APART_US) {
        return;
    }
    atomic_store(&l_tripped, false);
    last_us = now;

    static entry_t copy[RING];
    uint32_t at;

    portENTER_CRITICAL(&l_lock);
    for (uint32_t i = 0; i < RING; i++) {
        copy[i] = l_ring[i];
    }
    at = l_at;
    portEXIT_CRITICAL(&l_lock);

    KLOG_N(TAG, "slow: now %u ms, console %s", (unsigned)(now / 1000),
           kode_sys_console_congested() ? "congested" : "clear");

    uint32_t first = at, lines = 0;

    while (first > 0 && at - first < RING && lines < LINES && now - copy[(first - 1) % RING].end_us < BACK_US) {
        first--;
        lines++;
    }
    for (uint32_t i = first; i < at; i++) {
        entry_t const *const e = &copy[i % RING];

        KLOG_N(TAG, "  end %u ms core %u: %s %u us", (unsigned)(e->end_us / 1000), (unsigned)e->core, e->what,
               (unsigned)e->took_us);
    }
}
