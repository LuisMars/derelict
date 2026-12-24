/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sound.h"

#include <stdatomic.h>

#include "esp_timer.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "trace.h"

#define TAG         "sound"

_Static_assert(FX_RATE == KODE_SYS_AUDIO_RATE_HZ, "the synth runs at the codec's rate");

#define PER_MS      (FX_RATE / 1000)
/* Queued ahead of the speaker. With the codec's own 30 ms an event is heard
 * within about 90 ms; this much can also pass while a higher task has the core. */
#define AHEAD       (50 * PER_MS)
#define BLOCK       (5 * PER_MS)
#define WAKE_MS     5U
#define HOLD_US     35000           /* the codec settles after it opens */
#define LINGER_US   3000000         /* open this long after the last sound */
#define RETRY_US    500000          /* after a refused or lost stream */
#define SLOW_US     10000           /* a block this slow is traced */
#define STACK_BYTES 6144U
/* Above the AO and the drawing (3), with the SDK's own sound tasks. */
#define PRIORITY    4U
#define QUEUE_LEN   48U

typedef struct {
    enum { PLAY, MOOD, DROP } kind;
    union {
        Event e;
        Mood  mood;
    };
} message_t;

static QueueHandle_t l_queue;
static QActive      *l_owner;

/* What the two tasks tell each other. */
static atomic_bool    l_writable;       /* the stream is ours to write ... */
static _Atomic int64_t l_from_us;       /* ... from this time on */
static atomic_bool    l_busy;           /* the synth has something to say */
static atomic_bool    l_lost;           /* a write was refused */
static atomic_uint    l_worst_us;

/* The task's own. */
static Synth   l_synth;
static int16_t l_block[BLOCK];          /* rendered, and still to be written */
static int     l_pos, l_len;

/* The owner's own. OPENING and CLOSING wait for their one answer. */
static enum { SOUND_OFF, SOUND_OPENING, SOUND_ON, SOUND_CLOSING } l_state;
static int64_t l_retry_us, l_heard_us;
static bool    l_wanted, l_asked;

/* ---- The task ------------------------------------------------------------ */

static bool silent(void)
{
    return synth_silent(&l_synth) && l_pos == l_len;
}

static void take(message_t const *m)
{
    switch (m->kind) {
        case PLAY:
            synth_play(&l_synth, m->e);
            break;
        case MOOD:
            synth_set_mood(&l_synth, m->mood);
            break;
        case DROP:
            synth_stop(&l_synth);
            l_pos = l_len = 0;
            break;
    }
}

/* Fill the stream up to AHEAD; *queued is what is in it and not yet played. */
static void feed(int *queued)
{
    while (*queued < AHEAD) {
        if (l_pos == l_len) {
            if (synth_silent(&l_synth)) {
                return;                 /* the stream plays silence by itself */
            }
            l_len = BLOCK;
            l_pos = 0;

            int64_t const from = esp_timer_get_time();

            synth_render(&l_synth, l_block, l_len);

            uint32_t const took = (uint32_t)(esp_timer_get_time() - from);

            if (took > atomic_load(&l_worst_us)) {
                atomic_store(&l_worst_us, took);
            }
            if (took > SLOW_US) {
                trace_add("sound block", from);
                trace_trip();
            }
        }
        size_t taken = 0;
        kode_status_t const rc = kode_sys_audio_stream_write(l_owner, l_block + l_pos, (size_t)(l_len - l_pos),
                                                             KODE_SYS_AUDIO_CHANNELS_MONO, &taken);
        l_pos += (int)taken;
        *queued += (int)taken;
        if (rc == KODE_TIMEOUT) {
            return;                     /* the ring is full */
        }
        if (rc != KODE_OK) {            /* no longer ours: AO_Audio ended it */
            atomic_store(&l_writable, false);
            atomic_store(&l_lost, true);
            return;
        }
    }
}

static void sound_task(void *arg)
{
    int queued = 0;
    int64_t last_us = 0;
    message_t m;

    (void)arg;
    for (;;) {
        /* With nothing to play or write there is nothing to wake for. */
        bool const idle = !atomic_load(&l_writable) && !atomic_load(&l_busy);

        if (xQueueReceive(l_queue, &m, idle ? portMAX_DELAY : pdMS_TO_TICKS(WAKE_MS)) == pdTRUE) {
            do {
                take(&m);
            } while (xQueueReceive(l_queue, &m, 0) == pdTRUE);
        }
        int64_t const now = esp_timer_get_time();
        int64_t const gone = (now - last_us) * PER_MS / 1000;

        last_us = now;
        queued = gone < queued ? queued - (int)gone : 0;
        if (atomic_load(&l_writable) && now >= atomic_load(&l_from_us)) {
            feed(&queued);
        }
        atomic_store(&l_busy, !silent());
    }
}

/* ---- The owner's side ----------------------------------------------------- */

static void post(message_t m)
{
    if (l_queue != NULL) {
        (void)xQueueSend(l_queue, &m, 0);   /* full: better lost than waited for */
    }
}

void sound_start(QActive *owner, BaseType_t core)
{
    TaskHandle_t task;

    l_owner = owner;
    synth_init(&l_synth, true);
    l_queue = xQueueCreate(QUEUE_LEN, sizeof(message_t));
    if (l_queue == NULL
        || xTaskCreatePinnedToCore(sound_task, "derelict_sound", STACK_BYTES, NULL, PRIORITY, &task, core) != pdPASS) {
        KLOG_E(TAG, "no sound task; playing in silence");
        l_queue = NULL;
    }
}

void sound_play(Event e)
{
    if (l_wanted) {
        post((message_t){ .kind = PLAY, .e = e });
        l_asked = true;
    }
}

void sound_mood(const App *a)
{
    if (l_wanted) {
        post((message_t){ .kind = MOOD, .mood = synth_read_mood(a) });
    }
}

void sound_pump(bool on)
{
    int64_t const now = esp_timer_get_time();

    if (l_wanted && !on) {
        post((message_t){ .kind = DROP });
        l_asked = false;
    }
    l_wanted = on;
    if (l_queue == NULL) {
        return;
    }
    if (atomic_exchange(&l_lost, false) && l_state == SOUND_ON) {
        l_state = SOUND_OFF;
        l_retry_us = now + RETRY_US;
    }

    bool const playing = on && (l_asked || atomic_load(&l_busy));

    if (playing) {
        l_heard_us = now;
    }
    l_asked = false;
    if (l_state == SOUND_OFF && playing && now >= l_retry_us) {
        if (kode_sys_audio_stream_open(l_owner) == KODE_OK) {
            l_state = SOUND_OPENING;
        } else {
            l_retry_us = now + RETRY_US;
        }
    } else if (l_state == SOUND_ON && !playing && (!on || now - l_heard_us > LINGER_US)) {
        atomic_store(&l_writable, false);
        if (kode_sys_audio_stream_close(l_owner) == KODE_OK) {
            l_state = SOUND_CLOSING;    /* what is queued is still heard */
        }
    }
}

uint32_t sound_worst_us(void)
{
    return atomic_load(&l_worst_us);
}

void sound_opened(kode_status_t rc)
{
    if (rc == KODE_OK) {
        l_state = SOUND_ON;
        atomic_store(&l_from_us, esp_timer_get_time() + HOLD_US);
        atomic_store(&l_writable, true);
    } else {
        l_state = SOUND_OFF;
        l_retry_us = esp_timer_get_time() + RETRY_US;
        post((message_t){ .kind = DROP });
    }
}

/* A refused close means there is no stream of ours left either way. */
void sound_closed(void)
{
    l_state = SOUND_OFF;
}
