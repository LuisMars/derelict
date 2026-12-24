/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The game's synth through the SDK's audio stream. A task of its own renders
 * and writes, so that neither a long turn nor a long frame is heard: only that
 * task touches the Synth, and the Active Object talks to it through a queue.
 * The Active Object opens and closes the stream, which is open only while
 * something plays and someone is there to hear it. */
#pragma once
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "kode_sys.h"
#include "fx.h"

void sound_start(QActive *owner, BaseType_t core);  /* once, from the owner */
void sound_play(Event e);                   /* dropped unless the last pump was told to sound */
void sound_mood(const App *a);              /* the ship's hum, dread and alarm: every tick */
/* Open or close the stream as needed; with on false everything is dropped and
 * it closes at once. From the owner, every tick and after sound_play(). */
void sound_pump(bool on);
uint32_t sound_worst_us(void);              /* the longest render of one block so far */
void sound_opened(kode_status_t rc);        /* the open's answer */
void sound_closed(void);                    /* the close's answer */
