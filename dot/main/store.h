/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Two save slots on /storage, written in turn through AO_Storage, so that no
 * write blocks the game's Active Object. While the card fails, the save is
 * packed into the SDK's settings store (NVS) instead and the card is tried
 * again once a minute. Nothing is ever deleted or formatted. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "kode_sys.h"
#include "app.h"

void store_start(QActive *me, uint32_t now_ms);     /* make the folder, read both slots */
bool store_loaded(void);                    /* the newest good save is in the App */
/* FILE_FOLDER_RSP_SIG, FILE_READ_RSP_SIG and FILE_WRITE_RSP_SIG. True when the
 * load has just ended. */
bool store_answer(QActive *me, QEvt const *e, App *a);
void store_mark(App *a);                    /* take app->dirty; call after every input and tick */
void store_hurry(void);                     /* what is pending matters: do not wait out the usual spacing */
void store_flush(void);                     /* the board may go: write it all now, whatever it costs */
/* Writes when it is time; call every tick. True when a load that the card never
 * answered has just been given up. */
bool store_pump(QActive *me, App *a, uint32_t now_ms);
bool store_idle(void);                      /* nothing left to write */
const char *store_notice(void);             /* once, when the card has failed; else NULL */
