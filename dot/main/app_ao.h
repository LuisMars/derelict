/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The app's Active Object: screen, input, sound, vibration, LED and saving. */
#pragma once

#include <stdbool.h>

/* After kode_init(). Without whole, the app's tables are damaged: it says so
 * and does nothing else. */
void AppAO_ctor(bool whole);
void AppAO_start(void);
