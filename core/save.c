/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "internal.h"

#define VERSION 8
enum { KINDS_7 = 4 };            /* version 7 knew four creatures */
typedef struct { uint8_t *p; bool write; } Io;

static void b1(Io *io, uint8_t *v) { if (io->write) *io->p = *v; else *v = *io->p; io->p++; }
static void b2(Io *io, uint16_t *v)
{
    uint8_t a = (uint8_t)*v, b = (uint8_t)(*v >> 8);
    b1(io, &a); b1(io, &b);
    *v = (uint16_t)(a | b << 8);
}
static void s2(Io *io, int16_t *v) { uint16_t u = (uint16_t)*v; b2(io, &u); *v = (int16_t)u; }
static void b4(Io *io, uint32_t *v)
{
    uint16_t a = (uint16_t)*v, b = (uint16_t)(*v >> 16);
    b2(io, &a); b2(io, &b);
    *v = a | (uint32_t)b << 16;
}
static void bytes(Io *io, void *v, size_t n) { uint8_t *b = v; while (n--) b1(io, b++); }

/* Reading and writing are the same walk, so they cannot drift apart. */
static void walk(Io *io, Game *g, int kinds)
{
    b4(io, &g->rng); b4(io, &g->seed);
    b1(io, &g->danger); b1(io, &g->outcome); b1(io, &g->killer);
    b2(io, &g->turn); s2(io, &g->air); s2(io, &g->tension);
    b1(io, &g->px); b1(io, &g->py); b1(io, &g->dir); b1(io, &g->room); b1(io, &g->hidden);
    b1(io, &g->hp); b1(io, &g->hp_max); b1(io, &g->slots); b1(io, &g->power); b1(io, &g->ship_kind); b1(io, &g->lock);
    b1(io, &g->breakers); b1(io, &g->baton); b2(io, &g->gear); b2(io, &g->salvage); b1(io, &g->rounds); b1(io, &g->keycard); b1(io, &g->part); b1(io, &g->power_cut);
    bytes(io, g->pack, PACK);
    b1(io, &g->key_room); b1(io, &g->part_room); b1(io, &g->lock_room_known);
    b1(io, &g->jam_x); b1(io, &g->jam_y);
    for (int i = 0; i < kinds; i++) bytes(io, &g->c[i], sizeof g->c[i]);     /* all uint8_t: no padding, no order */
    bytes(io, g->vent_x, ROOMS); bytes(io, g->vent_y, ROOMS); bytes(io, g->room_kind, ROOMS);
    bytes(io, g->tile, sizeof g->tile); bytes(io, g->flag, sizeof g->flag);
    bytes(io, g->data, sizeof g->data); bytes(io, g->blood, sizeof g->blood);
    bytes(io, g->steam, sizeof g->steam); bytes(io, g->fire, sizeof g->fire); bytes(io, g->breach, ROOMS); bytes(io, g->live, ROOMS); b1(io, &g->lean); b1(io, &g->lamp_off); bytes(io, &g->burnt, sizeof g->burnt); b1(io, &g->wreck); b2(io, &g->built);
}

static uint32_t sum(const uint8_t *p, size_t n)     /* FNV-1a */
{
    uint32_t h = 2166136261U;
    while (n--) h = (h ^ *p++) * 16777619U;
    return h;
}

size_t game_save(const Game *g, uint8_t *buf)
{
    static Game copy;
    copy = *g;
    Io io = { buf + 8, true };
    walk(&io, &copy, C_KINDS);
    size_t const n = (size_t)(io.p - buf);
    uint32_t v = 0x44524C00U | VERSION, h = sum(buf + 8, n - 8);
    Io head = { buf, true };
    b4(&head, &v); b4(&head, &h);
    return n;
}

static bool sane(const Game *g)
{
    if (g->px >= WORLD || g->py >= WORLD || g->px == 0 || g->py == 0 || g->dir > 3 || g->room >= ROOMS || !g->rng
        || g->outcome > G_DEAD_AIR || g->rounds > ROUNDS_MAX || g->killer > C_KINDS + 2 || !g->hp_max || g->hp_max > 4 || g->hp > g->hp_max || g->slots > PACK || g->lean > 4 || g->lamp_off > 1
        || g->ship_kind >= K_COUNT || g->lock >= L_COUNT || g->key_room >= ROOMS
        || g->part_room >= ROOMS || g->jam_x >= WORLD || g->jam_y >= WORLD || !in_room(g->room, g->px, g->py)) return false;
    for (int i = 0; i < PACK; i++) if (g->pack[i] >= IT_COUNT) return false;
    for (int i = 0; i < ROOMS; i++)
        if (g->vent_x[i] >= WORLD || g->vent_y[i] >= WORLD || g->room_kind[i] >= R_KINDS) return false;
    for (int i = 0; i < C_KINDS; i++) {
        const Creature *c = &g->c[i];
        if (c->x >= WORLD || c->y >= WORLD || c->tx >= WORLD || c->ty >= WORLD || c->dir > 3 || c->state > S_ASLEEP
            || c->kind >= C_KINDS || c->loop_n > 12 || c->wind > 3 || (c->loop_n && c->loop_i >= c->loop_n)) return false;
        if (c->on && (!c->x || !c->y)) return false;
        for (int k = 0; k < 12; k++) if (c->loop[k] >= ROOMS) return false;
    }
    for (int y = 0; y < WORLD; y++)
        for (int x = 0; x < WORLD; x++)
            if (g->tile[y][x] >= T_COUNT || (g->tile[y][x] == T_CRATE && g->data[y][x] >= IT_COUNT)) return false;
    return true;
}

bool game_load(Game *g, const uint8_t *buf, size_t n)
{
    static Game in;
    static uint8_t probe[SAVE_MAX];
    static size_t size;
    if (!size) { Io io = { probe, true }; memset(&in, 0, sizeof in); walk(&io, &in, C_KINDS); size = (size_t)(io.p - probe) + 8; }
    bool const old = n == size - (C_KINDS - KINDS_7) * sizeof(Creature);
    if (n != size && !old) return false;
    uint32_t v = 0, h = 0;
    Io head = { (uint8_t *)buf, false };        /* reading never writes through p */
    b4(&head, &v); b4(&head, &h);
    if (v != (0x44524C00U | (old ? 7 : VERSION)) || h != sum(buf + 8, n - 8)) return false;
    Io io = { (uint8_t *)buf + 8, false };
    memset(&in, 0, sizeof in);
    walk(&io, &in, old ? KINDS_7 : C_KINDS);
    if (old && in.killer >= KINDS_7) in.killer = (uint8_t)(in.killer + C_KINDS - KINDS_7);     /* a trap, space or the ship */
    if (!sane(&in)) return false;
    *g = in;
    return true;
}
