/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A card slot is a magic word, a counter that only goes up, a length and
 * app_save()'s bytes, which carry their own checksum. An NVS bank is the
 * counter and those bytes, packed and cut into strings. The newest of the four
 * that app_load() takes wins. */
#include "store.h"

#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"

#include "esp_timer.h"

#include "pack.h"
#include "trace.h"

#define TAG         "store"
#define ROOT        "/storage/.kode"
#define DATA        ROOT "/appsdata"
#define FOLDER      DATA "/derelict"
#define PROBE       FOLDER "/probe"
#define MAGIC       0x31524544U     /* "DER1" */
#define HEAD        12U
#define SPACE_MS    20000U          /* at least this long between two card writes: each holds a core for 0.4 s */
/* A write to the flash keeps the task that makes it busy for as long as an erase
 * takes, above the game's priority: unhurried writes stay out of the way. */
#define QUIET_MS    2500U           /* and in play, this long after a press: then nobody notices */
#define SETTLE_MS   10000U          /* after boarding a ship */
#define CHUNK_MS    200U            /* between two NVS strings */
#define RETRY_MS    60000U          /* between two tries of a failing card */
#define LOAD_MS     8000U           /* then the game starts without the card */
#define HUNG_MS     10000U          /* a write with no answer for this long has failed */
#define NVS_MS      30000U          /* between two unhurried NVS saves */
#define CHECK_MS    1000U           /* then an NVS save is read back */
#define BLIND       0x10000U        /* see load() */
#define CHUNK       190U
#define CHUNKS      16U             /* a bank: 3 kB of the apps' 16 kB share */
#define PACKED_MAX  (CHUNKS * CHUNK)
#define PLAIN_MAX   (4U + APP_SAVE_MAX)
#define WORK_MAX    (PLAIN_MAX + PLAIN_MAX / 128U + 2U)
#define SLOT_MAX    (HEAD + APP_SAVE_MAX)

_Static_assert(SLOT_MAX <= KODE_SYS_FILE_READ_MAX, "a slot is one write");
_Static_assert(CHUNK < KODE_SYS_NVS_VALUE_MAX && CHUNKS < 100, "a chunk is one value");

static const char *const FOLDERS[] = { ROOT, DATA, FOLDER };
static const char *const SLOTS[2] = { FOLDER "/save0.bin", FOLDER "/save1.bin" };

/* In PSRAM. The first three are lent to AO_Storage from a request to its answer. */
static uint8_t *l_read[2], *l_write, *l_plain, *l_work, *l_packed;
static uint32_t l_got[2];

static enum { LOADING_FOLDERS, LOADING_SLOTS, LOADED } l_stage;
static int      l_step;             /* within the stage */
static uint32_t l_began_ms;
static uint32_t l_count;            /* of the newest save anywhere */
static bool     l_had_run, l_hurry, l_urgent;
static uint32_t l_seed, l_settle_ms;    /* the ship aboard, and when it was boarded */
static int64_t  l_ask_us;               /* when the card was last asked */
static uint32_t l_chunk_ms;

/* The card. */
static int      l_owed;             /* writes still to make */
static int      l_next;             /* the slot the next one goes to */
static bool     l_writing, l_probing, l_wrote;
static bool     l_bad, l_stale;     /* failing; and behind the game */
static int      l_remake;           /* folders still to make before a retry, plus one */
static bool     l_making;           /* one is being made */
static uint32_t l_last_ms;

/* NVS. */
static int      l_nvs_owed, l_nvs_next;
static unsigned l_chunk, l_chunks;  /* of the bank being sent */
static int      l_bank;
static size_t   l_len;              /* of l_packed */
static bool     l_nvs_used, l_nvs_wrote, l_check, l_nvs_good, l_known;
static uint32_t l_nvs_ms;
static bool     l_told;

static void key_of(char key[KODE_SYS_NVS_KEY_MAX], int bank, unsigned chunk)
{
    (void)snprintf(key, KODE_SYS_NVS_KEY_MAX, "derelict%u.%02u", (unsigned)bank & 1U, chunk % 100U);
}

static uint32_t word(const uint8_t *p)
{
    uint32_t v;

    memcpy(&v, p, sizeof v);
    return v;
}

/* A bank into l_plain: its length, 0 when there is none. */
static size_t nvs_read(int bank)
{
    char key[KODE_SYS_NVS_KEY_MAX], value[KODE_SYS_NVS_VALUE_MAX];
    size_t n = 0;
    unsigned chunks = 1;

    for (unsigned k = 0; k < chunks; k++) {
        key_of(key, bank, k);
        if (kode_sys_nvs_get(key, value, sizeof value) != KODE_OK) {
            return 0;
        }
        size_t const len = strlen(value);

        if (k == 0) {
            chunks = (uint8_t)value[0];
            if (chunks == 0 || chunks > CHUNKS) {
                return 0;
            }
        }
        if (n + len > PACKED_MAX) {
            return 0;
        }
        memcpy(l_packed + n, value, len);
        n += len;
    }
    return n > 1 ? unpack(l_packed + 1, n - 1, l_work, l_plain, PLAIN_MAX) : 0;
}

/* ---- Loading ------------------------------------------------------------- */

static bool loading_ask(QActive *me)
{
    if (l_stage == LOADING_FOLDERS) {
        return kode_sys_file_create_folder(me, FOLDERS[l_step]) == KODE_OK;
    }
    return kode_sys_file_read(me, SLOTS[l_step], 0, l_read[l_step], SLOT_MAX) == KODE_OK;
}

static bool slot_ok(int i)
{
    return l_got[i] >= HEAD && word(l_read[i]) == MAGIC && word(l_read[i] + 8) == l_got[i] - HEAD;
}

static void load(App *a)
{
    uint32_t count[4] = { 0, 0, 0, 0 };     /* the two slots, the two banks; 0: none */
    bool tried[4] = { false };

    for (int i = 0; i < 2; i++) {
        if (slot_ok(i)) {
            count[i] = word(l_read[i] + 4);
        }
        size_t const n = nvs_read(i);

        if (n > 4) {
            count[2 + i] = word(l_plain);
            l_nvs_used = true;
        }
    }
    for (int i = 0; i < 4; i++) {
        l_count = count[i] > l_count ? count[i] : l_count;
    }
    /* Nothing from the card may mean it could not be read. Count far ahead,
     * so that an old slot found there later does not pass for the newest. */
    if (!count[0] && !count[1]) {
        l_count += BLIND;
    }
    for (int k = 0; k < 4; k++) {
        int best = -1;

        for (int i = 0; i < 4; i++) {
            if (!tried[i] && count[i] && (best < 0 || count[i] > count[best])) {
                best = i;
            }
        }
        if (best < 0) {
            return;
        }
        tried[best] = true;

        bool ok;

        if (best < 2) {
            ok = app_load(a, l_read[best] + HEAD, l_got[best] - HEAD);
        } else {
            size_t const n = nvs_read(best - 2);

            ok = n > 4 && app_load(a, l_plain + 4, n - 4);
        }
        if (ok) {
            l_next = best == 0;             /* not over the one that was good */
            l_nvs_next = best == 2;
            l_had_run = a->has_game;
            KLOG_N(TAG, "loaded %s %d", best < 2 ? "slot" : "NVS bank", best & 1);
            return;
        }
    }
}

/* The reads are done with, or given up on: a small write tells whether the card
 * takes any. */
static void loaded(QActive *me, App *a, uint32_t now_ms)
{
    l_stage = LOADED;
    load(a);
    memcpy(l_write, "ok", 2);
    l_probing = l_writing = kode_sys_file_write(me, PROBE, l_write, 2, false) == KODE_OK;
    l_last_ms = now_ms;
}

void store_start(QActive *me, uint32_t now_ms)
{
    uint8_t **const want[] = { &l_read[0], &l_read[1], &l_write, &l_plain, &l_work, &l_packed };
    size_t const size[] = { SLOT_MAX, SLOT_MAX, SLOT_MAX, PLAIN_MAX, WORK_MAX, PACKED_MAX };

    for (unsigned i = 0; i < sizeof want / sizeof want[0]; i++) {
        *want[i] = heap_caps_malloc(size[i], MALLOC_CAP_SPIRAM);
        configASSERT(*want[i] != NULL);
    }
    l_began_ms = now_ms;
    l_stage = LOADING_FOLDERS;
    l_step = 0;
    (void)loading_ask(me);          /* if refused, LOAD_MS ends the wait */
}

bool store_loaded(void)
{
    return l_stage == LOADED;
}

static void failed(void)
{
    if (!l_bad) {
        KLOG_W(TAG, "the card does not take the save; keeping it in NVS");
        l_hurry = true;
        l_nvs_owed = l_nvs_owed ? l_nvs_owed : 1;   /* what the card refused */
    }
    l_bad = l_stale = true;
    l_owed = 0;
    l_remake = 0;
}

bool store_answer(QActive *me, QEvt const *e, App *a)
{
    kode_sys_file_answer_t const *const f = (kode_sys_file_answer_t const *)e;

    if (e->sig == FILE_WRITE_RSP_SIG) {
        trace_add(f->rc == KODE_OK ? "card write answered" : "card write failed", l_ask_us);
        l_writing = false;
        if (f->rc != KODE_OK) {
            l_probing = false;
            failed();
        } else if (l_probing) {
            l_probing = false;
        } else {
            l_next = !l_next;
            if (l_bad) {
                KLOG_N(TAG, "the card takes saves again");
                l_bad = l_stale = false;
            }
        }
        return false;
    }
    if (l_stage == LOADED) {
        if (e->sig == FILE_FOLDER_RSP_SIG) {
            trace_add("card mkdir answered", l_ask_us);
        }
        /* A folder made for a retry: on to the next, then the write. One that
         * exists already is refused, which is as good. */
        if (e->sig == FILE_FOLDER_RSP_SIG && l_making) {
            l_making = false;
            l_remake -= l_remake > 1;
        }
        return false;
    }
    if (e->sig == FILE_READ_RSP_SIG && l_stage == LOADING_SLOTS) {
        l_got[l_step] = f->rc == KODE_OK ? f->got : 0;
    }
    l_step++;
    if (l_stage == LOADING_FOLDERS && l_step == 3) {
        l_stage = LOADING_SLOTS;
        l_step = 0;
    }
    if (l_stage == LOADING_SLOTS && l_step == 2) {
        loaded(me, a, l_began_ms);
        return true;
    }
    (void)loading_ask(me);
    return false;
}

/* ---- Saving -------------------------------------------------------------- */

void store_mark(App *a)
{
    if (!a->dirty || !store_loaded()) {
        return;
    }
    a->dirty = 0;
    bool const ended = l_had_run && !a->has_game;
    int const copies = ended ? 2 : 1;   /* a finished run must not live on in the other one */

    l_had_run = a->has_game;
    l_hurry |= ended;
    if (l_bad) {
        l_stale = true;
    } else if (l_owed < copies) {
        l_owed = copies;
    }
    if ((l_bad || (ended && l_nvs_used)) && l_nvs_owed < copies) {
        l_nvs_owed = copies;
    }
}

void store_hurry(void)
{
    l_hurry = l_owed > 0 || l_nvs_owed > 0;
}

void store_flush(void)
{
    store_hurry();
    l_urgent = l_hurry || l_chunk < l_chunks;
}

static size_t snapshot(const App *a, uint8_t *to)
{
    l_count++;
    return app_save(a, to);
}

static void card_pump(QActive *me, const App *a, uint32_t now_ms)
{
    if (l_writing) {
        if (!l_bad && now_ms - l_last_ms >= HUNG_MS) {
            failed();               /* the buffer stays lent until it answers */
        }
        return;
    }
    if (l_bad) {
        if (l_remake == 0) {
            if (!l_stale || now_ms - l_last_ms < RETRY_MS) {
                return;
            }
            l_remake = 4;           /* the folders may never have been made */
            l_last_ms = now_ms;
        }
        if (l_remake > 1) {
            if (!l_making) {
                l_ask_us = esp_timer_get_time();
                l_making = kode_sys_file_create_folder(me, FOLDERS[4 - l_remake]) == KODE_OK;
            }
            return;
        }
    } else if (l_owed == 0 || (!l_hurry && l_wrote && now_ms - l_last_ms < SPACE_MS)) {
        return;
    }
    size_t const n = snapshot(a, l_write + HEAD);
    uint32_t const head[3] = { MAGIC, l_count, (uint32_t)n };

    memcpy(l_write, head, sizeof head);
    l_ask_us = esp_timer_get_time();
    trace_add("card write asked", l_ask_us);
    if (kode_sys_file_write(me, SLOTS[l_next], l_write, (uint32_t)(HEAD + n), false) != KODE_OK) {
        return;                     /* asked again at the next pump */
    }
    l_writing = l_wrote = true;
    l_remake = 0;
    l_last_ms = now_ms;
    if (l_owed > 0) {
        l_owed--;
    }
}

/* The next string of the bank in hand, or all that are taken when urgent. */
static void nvs_send(uint32_t now_ms)
{
    char key[KODE_SYS_NVS_KEY_MAX], value[KODE_SYS_NVS_VALUE_MAX];

    if (!l_urgent && now_ms - l_chunk_ms < CHUNK_MS) {
        return;
    }
    while (l_chunk < l_chunks) {
        size_t const at = l_chunk * CHUNK;
        size_t const len = l_len - at < CHUNK ? l_len - at : CHUNK;

        key_of(key, l_bank, l_chunk);
        memcpy(value, l_packed + at, len);
        value[len] = '\0';
        int64_t const from = esp_timer_get_time();

        if (kode_sys_nvs_set(key, value) != KODE_OK) {
            return;
        }
        trace_add("nvs set asked", from);       /* AO_Boot writes it; no answer comes */
        l_chunk_ms = now_ms;
        if (++l_chunk == l_chunks) {
            l_check = true;
            l_nvs_ms = now_ms;
        }
        if (!l_urgent) {
            return;
        }
    }
}

/* The SDK answers no write: read the bank back. */
static void nvs_check(void)
{
    char key[KODE_SYS_NVS_KEY_MAX], value[KODE_SYS_NVS_VALUE_MAX];

    int64_t const from = esp_timer_get_time();

    l_nvs_good = true;
    for (unsigned k = 0; k < l_chunks && l_nvs_good; k++) {
        size_t const at = k * CHUNK;
        size_t const len = l_len - at < CHUNK ? l_len - at : CHUNK;

        key_of(key, l_bank, k);
        l_nvs_good = kode_sys_nvs_get(key, value, sizeof value) == KODE_OK && strlen(value) == len
                     && memcmp(value, l_packed + at, len) == 0;
    }
    l_known = true;
    trace_add("nvs read back", from);
    if (!l_nvs_good) {
        KLOG_W(TAG, "NVS did not take the save");
    }
}

static void nvs_pump(const App *a, uint32_t now_ms)
{
    if (l_chunk < l_chunks) {
        nvs_send(now_ms);
        return;
    }
    if (l_check && (now_ms - l_nvs_ms >= CHECK_MS)) {
        l_check = false;
        nvs_check();
    }
    if (l_nvs_owed == 0 || (!l_hurry && l_nvs_wrote && now_ms - l_nvs_ms < NVS_MS)) {
        return;
    }
    int64_t const from = esp_timer_get_time();
    size_t const n = snapshot(a, l_plain + 4);

    memcpy(l_plain, &l_count, 4);

    size_t const packed = pack(l_plain, 4 + n, l_work, l_packed + 1, PACKED_MAX - 1);

    trace_add("save packed", from);
    l_nvs_owed--;
    l_nvs_ms = now_ms;
    l_nvs_wrote = true;
    if (packed == 0) {
        KLOG_W(TAG, "a save of %u bytes does not fit in NVS", (unsigned)n);
        l_nvs_owed = 0;
        l_known = true;
        l_nvs_good = false;
        return;
    }
    l_len = packed + 1;
    l_chunks = (unsigned)((l_len + CHUNK - 1) / CHUNK);
    l_packed[0] = (uint8_t)l_chunks;
    l_chunk = 0;
    l_bank = l_nvs_next;
    l_nvs_next = !l_nvs_next;
    l_check = false;
    l_nvs_used = true;
    nvs_send(now_ms);
}

bool store_pump(QActive *me, App *a, uint32_t now_ms)
{
    if (!store_loaded()) {
        if (now_ms - l_began_ms < LOAD_MS) {
            return false;
        }
        KLOG_W(TAG, "no answer from the card");
        l_got[0] = l_got[1] = 0;
        loaded(me, a, now_ms);
        failed();
        return true;
    }
    if (a->has_game == 1 && a->g.seed != l_seed) {
        l_seed = a->g.seed;
        l_settle_ms = now_ms;
    }

    bool const playing = a->screen == SCR_PLAY;

    /* Not in the middle of a move, a chase or a ship's first moments. */
    if (l_urgent || (now_ms - a->press_ms >= QUIET_MS && !(playing && game_hunted(&a->g))
                     && !(playing && now_ms - l_settle_ms < SETTLE_MS))) {
        card_pump(me, a, now_ms);
        nvs_pump(a, now_ms);
    }
    if (l_owed == 0 && l_nvs_owed == 0 && l_chunk >= l_chunks) {
        l_hurry = l_urgent = false;
    }
    return false;
}

bool store_idle(void)
{
    return !(l_writing && !l_bad) && l_owed == 0 && l_nvs_owed == 0 && l_chunk >= l_chunks;
}

const char *store_notice(void)
{
    if (l_told || !l_bad || !l_known) {
        return NULL;
    }
    l_told = true;
    return l_nvs_good ? "Card error: saving on the Dot" : "Saving isn't possible";
}
