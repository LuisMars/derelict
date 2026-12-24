/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What took how long, and when: kept in a small ring and printed only when a
 * frame or a block of sound was slow. */
#pragma once
#include <stdint.h>

/* what: static text; it ran from from_us (esp_timer) until now. Any task. */
void trace_add(const char *what, int64_t from_us);
void trace_trip(void);      /* something was too slow. Any task. */
void trace_dump(void);      /* print what led up to it, if anything tripped; from the AO */
