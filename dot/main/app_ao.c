/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The app's Active Object: screen, input, motion, sound, vibration, LED and saving. */
#include "app_ao.h"

#include <string.h>

#include "esp_heap_caps.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "kode_sys.h"
#include "kscreen.h"
#include "kui.h"
#include "kui_tokens.h"

#include "app.h"
#include "draw.h"
#include "fx.h"
#include "sense.h"
#include "sound.h"
#include "store.h"
#include "trace.h"

#define TAG "derelict"

#define TICK_MS          40U
#define FRAME_MS         33U    /* between frames while draw_busy() or after input */
#define AMBIENT_MS       100U   /* for draw_animating() alone */
#define FRAMES_LOGGED    200U
#define FRAME_GAP_MS     12U    /* least wait after a frame: kscreen's tick (10 ms) gets in and shows it */
#define SLOW_FRAME_US    60000U     /* a slower frame is printed with what led up to it */
#define TRACED_US        2000       /* a turn that takes longer is kept in the trace */
#define TAP_MS           450U   /* a finger down longer than this is a hold */
#define TAP_SLOP         15     /* and one that moves further is neither */
#define SENSE_MS         45U    /* between IMU samples */
#define SENSE_ERRORS_MAX 5U     /* failed reads in a row before there is no IMU */
#define MOTOR_TAIL_MS    60U    /* the motor is still felt after it stops */
#define LEFT_WAIT_MS     60U    /* a Left press waits this long for a Red */
#define LED_PCT          6U     /* of full brightness */
#define BLINK_MS         666U   /* the hunted LED: 1.5 times a second */
#define REPEAT_DELAY_MS  350U
#define REPEAT_MS        160U
#define DIM_AFTER_MS     30000U
#define HOME_RETRY_MS    5U     /* the deferral can be asked too early */
#define HOME_TRIES       20U
#define BUZZ_GAP_MS      10U    /* the least rest between pulses: the motor must be free */
#define PULSES_MAX       16U
#define NO_BUTTON        0xFFU
/* draw_frame and the core may use 8 KB of locals, on top of LVGL's render
 * pass, which runs on this stack too. */
#define STACK_BYTES      32768U
#define WORKER_BYTES     16384U /* the lower half of a frame */
#define IMU_LOG_MS       1000U  /* every raw sample of the first second is logged */
#define IMU_WAIT_MS      3000U  /* for the first one */

_Static_assert(SCREEN_W == 410 && SCREEN_H == 502, "the Dot's glass");

enum AppSignals {
    APP_SCREEN_SIG = MAX_SIG,   /* kscreen's render pass */
    APP_TICK_SIG,
    APP_FRAME_SIG,
    APP_VIB_SIG,
    APP_REPEAT_SIG,
    APP_LEFT_SIG,
    APP_SENSE_SIG,
    APP_HOME_SIG
};

typedef struct {
    QActive        super;
    kscreen_t      screen;
    QTimeEvt       tick, frame, vib, repeat, home, left, sense;

    kscreen_pic_t *pic;         /* the frame, in PSRAM */
    lv_obj_t      *view;

    uint32_t       frame_ms;    /* when the last one was drawn */
    uint32_t       due_ms;      /* when the pending one is to be */
    uint32_t       end_ms;      /* when the last one was finished */
    uint32_t       prepare_us, upper_us, wait_us;   /* of the frame being drawn */
    uint32_t       frames, draw_us, draw_max_us;    /* since the last log line */
    uint32_t       input_ms;
    bool           dim;
    uint32_t       led;         /* 0xRRGGBB, as last sent */

    Pulse          pulse[PULSES_MAX];
    uint8_t        pulses, pulse_i;

    uint8_t        held;        /* the d-pad button that repeats, or NO_BUTTON */
    bool           red_down, red_spoilt;
    bool           touch_down, touch_spent; /* spent: what is left of this contact does nothing */
    int16_t        touch_x, touch_y;        /* where it began */
    uint32_t       touch_ms;                /* and when */
    bool           left_waiting;

    bool           sense_pending, sense_absent;
    uint8_t        sense_errors;
    uint32_t       motor_ms;    /* when the last pulse ends */

    TaskHandle_t   worker;      /* draws the lower half; NULL: the AO draws it all */
    uint32_t       imu_from_ms; /* when the first sample was asked for, then came */
    uint16_t       imu_logged;
    bool           imu_probed, stack_logged;

    bool           leaving;     /* BOT held: kodeOS waits for the save */
    uint8_t        home_tries;
} AppAO;

/* Room for the touch samples that queue behind a slow frame. */
static QEvtPtr     l_queue[2U * KQP_AO_QUEUE_LEN];
static StackType_t l_stack[STACK_BYTES / sizeof(StackType_t)];
static AppAO       l_ao;
static App         l_app;
static bool        l_whole;

static QState AppAO_initial(AppAO * const me, void const * const par);
static QState AppAO_waiting(AppAO * const me, QEvt const * const e);
static QState AppAO_running(AppAO * const me, QEvt const * const e);
static QState AppAO_damaged(AppAO * const me, QEvt const * const e);

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/* A one-shot that may or may not be pending. */
static void arm(QTimeEvt *t, uint32_t ms)
{
    (void)QTimeEvt_rearm(t, KQP_TICKS_PER_MS(ms ? ms : 1U));
}

/* ---- The screen ----------------------------------------------------------- */

/* ---- Drawing on two cores ------------------------------------------------- */

/* What the worker draws: written only while it is idle. */
static struct {
    uint16_t *fb;
    uint32_t  now;
    uint32_t  lower_us;     /* how long its half took: read once it is done */
} l_scene;
static SemaphoreHandle_t l_drawn;
static StaticSemaphore_t l_drawn_buf;

/* The other core's task: the lower half each time it is told to. No LVGL, no kode_sys. */
static void draw_worker(void *arg)
{
    (void)arg;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        int64_t const from = esp_timer_get_time();

        draw_frame_part(&l_app, l_scene.now, l_scene.fb, 1);
        l_scene.lower_us = (uint32_t)(esp_timer_get_time() - from);
        trace_add("lower half", from);
        (void)xSemaphoreGive(l_drawn);
    }
}

/* Call from the AO's own task. */
static void draw_init(AppAO * const me)
{
    /* The AO's task is created unpinned, and ESP-IDF pins a task to its core at
     * its first use of the FPU, so that the other core stays the other one. */
    static volatile float pin = 1.0f;

    pin = pin * 2.0f;

    BaseType_t const core = xPortGetCoreID();

    l_drawn = xSemaphoreCreateBinaryStatic(&l_drawn_buf);
    if (xTaskCreatePinnedToCore(draw_worker, "derelict_draw", WORKER_BYTES, NULL,
                                uxTaskPriorityGet(NULL), &me->worker, 1 - core) != pdPASS) {
        me->worker = NULL;
        KLOG_E(TAG, "no drawing task; one core draws it all");
        return;
    }
    KLOG_N(TAG, "drawing on cores %d and %d", (int)core, (int)(1 - core));
}

static void draw(AppAO * const me, uint32_t now, uint16_t *fb)
{
    int64_t from = esp_timer_get_time();

    draw_prepare(&l_app, now);      /* before the worker starts: both halves read what it leaves */
    me->prepare_us = (uint32_t)(esp_timer_get_time() - from);
    trace_add("draw_prepare", from);
    if (me->worker != NULL) {
        l_scene.fb = fb;
        l_scene.now = now;
        (void)xTaskNotifyGive(me->worker);
    }
    from = esp_timer_get_time();
    draw_frame_part(&l_app, now, fb, 0);
    if (me->worker == NULL) {
        draw_frame_part(&l_app, now, fb, 1);
    }
    me->upper_us = (uint32_t)(esp_timer_get_time() - from);
    trace_add("upper half", from);
    from = esp_timer_get_time();
    if (me->worker != NULL) {
        (void)xSemaphoreTake(l_drawn, portMAX_DELAY);
    }
    me->wait_us = (uint32_t)(esp_timer_get_time() - from);
}

/* A frame at least gap after the last one; a sooner request wins. */
static void request_draw_after(AppAO * const me, uint32_t gap)
{
    uint32_t const now = now_ms();
    uint32_t const since = now - me->frame_ms;
    uint32_t wait = since < gap ? gap - since : 1U;
    uint32_t const rested = now - me->end_ms;

    if (rested < FRAME_GAP_MS && wait < FRAME_GAP_MS - rested) {
        wait = FRAME_GAP_MS - rested;
    }

    if (QTimeEvt_getCtr(&me->frame) == 0U || (int32_t)(now + wait - me->due_ms) < 0) {
        me->due_ms = now + wait;
        arm(&me->frame, wait);
    }
}

static void request_draw(AppAO * const me)
{
    request_draw_after(me, FRAME_MS);
}

/* The next frame of whatever moves. */
static void request_motion(AppAO * const me, uint32_t now)
{
    if (draw_busy(&l_app, now)) {
        request_draw_after(me, FRAME_MS);
    } else if (draw_animating(&l_app, now)) {
        request_draw_after(me, AMBIENT_MS);
    }
}

static void render(AppAO * const me)
{
    if (me->view == NULL || me->screen.parked || !store_loaded()) {
        return;                 /* DISPLAY_REPAINT_SIG and the load ask again */
    }
    uint32_t const now = now_ms();
    int64_t const from = esp_timer_get_time();
    uint16_t *const fb = (uint16_t *)me->pic->buf.data; /* kscreen's rows have no padding */

    draw(me, now, fb);
    if (me->dim) {              /* in the pixels: the user's brightness is left alone */
        uint32_t *const w = (uint32_t *)fb;

        for (int i = 0; i < SCREEN_W * SCREEN_H / 2; i++) {
            w[i] = (w[i] >> 1) & 0x7BEF7BEFU;
        }
    }
    lv_obj_invalidate(me->view);
    me->frame_ms = now;

    uint32_t const took = (uint32_t)(esp_timer_get_time() - from);

    me->end_ms = now_ms();
    if (took > SLOW_FRAME_US) {
        KLOG_N(TAG, "a frame took %u ms on screen %u: prepare %u, upper %u, lower %u, waited %u ms",
               (unsigned)(took / 1000U), (unsigned)l_app.screen, (unsigned)(me->prepare_us / 1000U),
               (unsigned)(me->upper_us / 1000U), (unsigned)(l_scene.lower_us / 1000U),
               (unsigned)(me->wait_us / 1000U));
        trace_trip();
    }
    trace_add("frame", from);

    me->draw_us += took;
    if (took > me->draw_max_us) {
        me->draw_max_us = took;
    }
    if (++me->frames == FRAMES_LOGGED) {
        KLOG_N(TAG, "draw over %u frames: avg %u ms, max %u ms", (unsigned)me->frames,
               (unsigned)(me->draw_us / me->frames / 1000U), (unsigned)(me->draw_max_us / 1000U));
        me->frames = me->draw_us = me->draw_max_us = 0U;
        if (!me->stack_logged) {
            me->stack_logged = true;
            KLOG_N(TAG, "stack never used: app %u of %u, draw %u of %u bytes; longest audio block %u us",
                   (unsigned)uxTaskGetStackHighWaterMark(NULL), (unsigned)STACK_BYTES,
                   me->worker != NULL ? (unsigned)uxTaskGetStackHighWaterMark(me->worker) : 0U,
                   (unsigned)WORKER_BYTES, (unsigned)sound_worst_us());
        }
    }
    request_motion(me, now);
}

/* The air's colour, or a red alarm while something hunts you. */
static void led_update(AppAO * const me)
{
    uint32_t led = 0U;

    if (!me->screen.parked && store_loaded()) {
        if (l_app.screen == SCR_PLAY && l_app.g.outcome == G_PLAY && game_hunted(&l_app.g)) {
            led = l_app.calm || now_ms() % BLINK_MS < BLINK_MS / 2U ? 0xFF0000U : 0U;
        } else {
            led = draw_led(&l_app);
        }
    }
    /* It sits right beside the screen: a glimmer is enough. */
    led = (led >> 16) * LED_PCT / 100U << 16 | (led >> 8 & 0xFFU) * LED_PCT / 100U << 8 | (led & 0xFFU) * LED_PCT / 100U;
    if (led != me->led && kode_sys_led_set_rgb((uint8_t)(led >> 16), (uint8_t)(led >> 8), (uint8_t)led) == KODE_OK) {
        me->led = led;          /* a refused value goes again next time */
    }
}

/* ---- Sound and vibration -------------------------------------------------- */

static void pump(AppAO * const me)
{
    /* Dim means nothing was pressed for a while: nobody to hum for. */
    sound_pump(l_app.sound && !me->screen.parked && !me->dim && store_loaded());
}

/* A turn of the game: kept in the trace when it was long, as a new ship is. */
static void traced(uint32_t seed, int64_t from, char const *what)
{
    if (l_app.g.seed != seed) {
        trace_add("game_new", from);
    } else if (esp_timer_get_time() - from > TRACED_US) {
        trace_add(what, from);
    }
}

/* The next pulse of the queue; the one after it waits for this one to end. */
static void buzz_next(AppAO * const me)
{
    while (me->pulse_i < me->pulses) {
        Pulse const p = me->pulse[me->pulse_i++];

        if (p.ms_on != 0U && kode_sys_haptic_play_buzz(p.ms_on, p.gain) == KODE_OK) {
            me->motor_ms = now_ms() + p.ms_on;
            arm(&me->vib, p.ms_on + (p.ms_off > BUZZ_GAP_MS ? p.ms_off : BUZZ_GAP_MS));
            return;
        }
    }
    me->pulses = me->pulse_i = 0U;
}

static void buzz_queue(AppAO * const me, Event e)
{
    Pulse p[4];
    bool const idle = me->pulses == 0U;

    if (e.type == EV_PING && !idle) {
        return;                 /* never late, and never on top of an alarm */
    }
    int const n = fx_pulses(e, p);

    for (int i = 0; i < n && p[i].ms_on != 0U && me->pulses < PULSES_MAX; i++) {
        me->pulse[me->pulses++] = p[i];
    }
    if (idle) {
        buzz_next(me);
    }
}

static void play(AppAO * const me, Events const *ev)
{
    pump(me);                   /* first, so that a woken or unmuted synth takes these */
    for (int i = 0; i < ev->n && !me->screen.parked; i++) {
        sound_play(ev->e[i]);
        if (l_app.vibrate) {
            buzz_queue(me, ev->e[i]);
        }
    }
    if (!l_app.vibrate) {
        me->pulses = me->pulse_i = 0U;
    }
    pump(me);
}

/* ---- Saving and leaving --------------------------------------------------- */

static void save(AppAO * const me, bool now)
{
    store_mark(&l_app);
    if (now) {
        store_flush();
    } else if (l_app.screen == SCR_END) {
        store_hurry();
    }
    if (store_pump(&me->super, &l_app, now_ms())) {
        me->input_ms = now_ms();    /* the card never answered: start without it */
        request_draw(me);
    }
    if (me->leaving && store_idle()) {
        (void)kode_sys_home_now();
    }
}

static void home_defer(AppAO * const me)
{
    if (kode_sys_home_defer() == KODE_DENIED && ++me->home_tries < HOME_TRIES) {
        arm(&me->home, HOME_RETRY_MS);
    }
}

/* ---- Input ---------------------------------------------------------------- */

static void after_input(AppAO * const me, Events const *ev)
{
    play(me, ev);
    save(me, false);
    led_update(me);
    request_draw(me);
}

static void woken(AppAO * const me)
{
    me->input_ms = now_ms();
    if (me->dim) {
        me->dim = false;
        request_draw(me);
    }
}

static void press(AppAO * const me, Button b)
{
    Events ev = { .n = 0 };
    uint32_t const seed = l_app.g.seed;
    int64_t const from = esp_timer_get_time();

    app_press(&l_app, b, now_ms(), esp_random(), &ev);
    traced(seed, from, "press");
    after_input(me, &ev);
}

static void repeat_stop(AppAO * const me)
{
    me->held = NO_BUTTON;
    (void)QTimeEvt_disarm(&me->repeat);
}

/* A press that changes the screen does not repeat into the new one. */
static void dpad_press(AppAO * const me, uint8_t id, Button b, uint32_t wait)
{
    uint8_t const was = l_app.screen;

    press(me, b);
    if (l_app.screen == was) {
        me->held = id;
        arm(&me->repeat, wait);
    } else {
        repeat_stop(me);
    }
}

static Button button_of(uint8_t id)
{
    switch (id) {
        case KODE_SYS_BUTTON_UP:    return B_UP;
        case KODE_SYS_BUTTON_DOWN:  return B_DOWN;
        case KODE_SYS_BUTTON_LEFT:  return B_LEFT;
        case KODE_SYS_BUTTON_RIGHT: return B_RIGHT;
        case KODE_SYS_BUTTON_TOP:   return B_BLUE;
        default:                    return B_RED;
    }
}

static void left_drop(AppAO * const me)
{
    me->left_waiting = false;
    (void)QTimeEvt_disarm(&me->left);
}

/* The Left press held back, if there is one. */
static void left_press(AppAO * const me)
{
    if (!me->left_waiting) {
        return;
    }
    left_drop(me);
    dpad_press(me, KODE_SYS_BUTTON_LEFT, B_LEFT, REPEAT_DELAY_MS - LEFT_WAIT_MS);
}

/* Back + left is KodeOS's way out, so red acts on release, and only when left
 * had no part in it. */
static void button(AppAO * const me, ButtonEvt const *be)
{
    uint8_t const id = (uint8_t)be->id;
    uint32_t const mask = kode_sys_button_read_mask();
    bool const deaf = me->screen.parked || !store_loaded();

    if (id >= KODE_SYS_BUTTON_COUNT) {
        return;
    }
    woken(me);
    if (id == KODE_SYS_BUTTON_BOT) {
        if (be->pressed) {
            left_drop(me);          /* it was the way out, not a step */
            me->red_down = true;
            me->red_spoilt = deaf || (mask & (1U << KODE_SYS_BUTTON_LEFT)) != 0U;
            if (me->red_spoilt && !deaf) {  /* the board may reset in two seconds */
                repeat_stop(me);
                save(me, true);
            }
        } else if (me->red_down) {
            me->red_down = false;
            if (!me->red_spoilt && !deaf && (mask & (1U << KODE_SYS_BUTTON_LEFT)) == 0U) {
                press(me, B_RED);
            }
        }
        return;
    }
    if (!be->pressed) {
        if (id == me->held) {
            repeat_stop(me);
        }
        return;
    }
    if (deaf) {
        return;
    }
    if (id == KODE_SYS_BUTTON_LEFT && (me->red_down || (mask & (1U << KODE_SYS_BUTTON_BOT)) != 0U)) {
        me->red_spoilt = true;
        repeat_stop(me);
        save(me, true);
        return;
    }
    left_press(me);             /* presses keep their order */
    if (id == KODE_SYS_BUTTON_LEFT) {
        repeat_stop(me);
        me->left_waiting = true;
        arm(&me->left, LEFT_WAIT_MS);
    } else if (id == KODE_SYS_BUTTON_TOP) {
        press(me, B_BLUE);
    } else {
        dpad_press(me, id, button_of(id), REPEAT_DELAY_MS);
    }
}

/* A tap acts when the finger lifts soon and near where it came down; a finger
 * that rests asks what is there. */
static void touch(AppAO * const me, TouchEvt const *t)
{
    if (t->pressed) {
        if (!me->touch_down) {
            me->touch_down = true;
            me->touch_x = t->x;
            me->touch_y = t->y;
            me->touch_ms = now_ms();
            /* Not one that wakes the glass, or that the battery notice takes. */
            me->touch_spent = me->screen.parked || !store_loaded() || me->screen.critical != NULL;
        }
        int const dx = t->x - me->touch_x, dy = t->y - me->touch_y;

        if (dx * dx + dy * dy > TAP_SLOP * TAP_SLOP) {
            me->touch_spent = true;
        }
        if (!me->screen.parked) {
            woken(me);
        }
        return;
    }
    if (!me->touch_down) {
        return;
    }
    me->touch_down = false;
    if (me->touch_spent || t->stale || me->screen.parked || now_ms() - me->touch_ms >= TAP_MS) {
        return;
    }
    Events ev = { .n = 0 };
    int const x = me->touch_x, y = me->touch_y;

    left_press(me);             /* presses keep their order */
    repeat_stop(me);
    uint32_t const seed = l_app.g.seed;
    int64_t const from = esp_timer_get_time();

    app_touch(&l_app, x, y, draw_hit(&l_app, x, y), now_ms(), esp_random(), &ev);
    traced(seed, from, "touch");
    after_input(me, &ev);
}

static void hold_check(AppAO * const me, uint32_t now)
{
    if (!me->touch_down || me->touch_spent || now - me->touch_ms < TAP_MS) {
        return;
    }
    me->touch_spent = true;     /* once */
    app_hold(&l_app, me->touch_x, me->touch_y, now);
    request_draw(me);
}

/* ---- The motion sensor ---------------------------------------------------- */

static bool playing(void)
{
    return l_app.screen == SCR_PLAY && !l_app.sense_off;
}

/* The game listens while playing; at the start a second is read for the log. */
static bool sensing(AppAO const * const me)
{
    return !me->sense_absent && !me->screen.parked && store_loaded() && (playing() || !me->imu_probed);
}

static void probe_log(AppAO * const me, kode_sys_imu_sample_t const * const s)
{
    if (me->imu_logged == 0U) {
        me->imu_from_ms = now_ms();
    }
    me->imu_logged++;
    KLOG_N(TAG, "imu %u ms a %d %d %d mg w %d %d %d mdps", (unsigned)(now_ms() - me->imu_from_ms),
           (int)s->a_mg[0], (int)s->a_mg[1], (int)s->a_mg[2],
           (int)s->w_mdps[0], (int)s->w_mdps[1], (int)s->w_mdps[2]);
}

static void probe_check(AppAO * const me)
{
    if (me->imu_probed || me->imu_from_ms == 0U) {
        return;
    }
    uint32_t const since = now_ms() - me->imu_from_ms;

    if (me->sense_absent || since >= (me->imu_logged != 0U ? IMU_LOG_MS : IMU_WAIT_MS)) {
        me->imu_probed = true;
        KLOG_N(TAG, "imu: %u samples in the first second%s", (unsigned)me->imu_logged,
               me->imu_logged != 0U ? "" : ": none arrive");
    }
}

static void sensed(AppAO * const me, kode_sys_imu_answer_t const * const r)
{
    me->sense_pending = false;
    if (r->rc != KODE_OK) {
        if (r->rc == KODE_IO_ERROR && ++me->sense_errors >= SENSE_ERRORS_MAX) {
            me->sense_absent = true;
            KLOG_W(TAG, "no IMU");
        }
        return;
    }
    me->sense_errors = 0U;
    if (!me->imu_probed) {
        probe_log(me, &r->sample);
    }
    if (!sensing(me) || !playing()) {
        return;
    }
    uint32_t const now = now_ms();
    uint8_t const sweep = l_app.sweep, lean = l_app.g.lean;
    char const *const msg = l_app.msg;
    Events ev = { .n = 0 };
    Sense s;

    sense_feed(r->sample.a_mg, r->sample.w_mdps, now, (int32_t)(now - me->motor_ms - MOTOR_TAIL_MS) < 0, &s);
    app_sense(&l_app, &s, now, &ev);
    if (ev.n != 0U) {
        play(me, &ev);
    }
    save(me, false);
    if (ev.n != 0U || sweep != l_app.sweep || lean != l_app.g.lean || msg != l_app.msg) {
        request_draw(me);
    }
}

/* ---- Time ----------------------------------------------------------------- */

static void tick(AppAO * const me)
{
    uint32_t const now = now_ms();

    if (!me->screen.parked && store_loaded()) {
        uint8_t const screen = l_app.screen, cursor = l_app.cursor, flash = l_app.flash;
        char const *const msg = l_app.msg;
        Events ev = { .n = 0 };

        uint32_t const seed = l_app.g.seed;
        int64_t const from = esp_timer_get_time();

        app_tick(&l_app, now, &ev);
        traced(seed, from, "app_tick");
        sound_mood(&l_app);
        play(me, &ev);
        hold_check(me, now);
        if (!me->dim && now - me->input_ms >= DIM_AFTER_MS) {
            me->dim = true;
            request_draw(me);
        }
        if (ev.n != 0U || l_app.dirty || screen != l_app.screen || cursor != l_app.cursor || flash != l_app.flash
            || msg != l_app.msg) {
            request_draw(me);
        } else {
            request_motion(me, now);
        }
        if (sensing(me) && QTimeEvt_getCtr(&me->sense) == 0U) {
            if (me->imu_from_ms == 0U) {
                me->imu_from_ms = now;
            }
            arm(&me->sense, SENSE_MS);
        }
        probe_check(me);
        if (l_app.screen == SCR_TITLE) {
            char const *const notice = store_notice();

            if (notice != NULL) {   /* the title shows the App's message */
                l_app.msg = notice;
                l_app.msg_ms = now;
                request_draw(me);
            }
        }
    }
    save(me, false);
    led_update(me);
    trace_dump();
}

/* ---- The AO --------------------------------------------------------------- */

static bool view_build(AppAO * const me)
{
    lv_obj_t * const scr = lv_screen_active();

    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    me->pic = kscreen_pic_create(SCREEN_W, SCREEN_H);
    if (me->pic != NULL) {
        me->view = kscreen_frame_create(scr, me->pic);
    }
    if (me->view == NULL) {
        KLOG_E(TAG, "no frame buffer");
    }
    return me->view != NULL;
}

void AppAO_ctor(bool whole)
{
    AppAO * const me = &l_ao;

    l_whole = whole;

    QActive_ctor(&me->super, Q_STATE_CAST(&AppAO_initial));
    kscreen_ctor(&me->screen, &me->super, (enum_t)APP_SCREEN_SIG);
    QTimeEvt_ctorX(&me->tick, &me->super, (enum_t)APP_TICK_SIG, 0U);
    QTimeEvt_ctorX(&me->frame, &me->super, (enum_t)APP_FRAME_SIG, 0U);
    QTimeEvt_ctorX(&me->vib, &me->super, (enum_t)APP_VIB_SIG, 0U);
    QTimeEvt_ctorX(&me->repeat, &me->super, (enum_t)APP_REPEAT_SIG, 0U);
    QTimeEvt_ctorX(&me->home, &me->super, (enum_t)APP_HOME_SIG, 0U);
    QTimeEvt_ctorX(&me->left, &me->super, (enum_t)APP_LEFT_SIG, 0U);
    QTimeEvt_ctorX(&me->sense, &me->super, (enum_t)APP_SENSE_SIG, 0U);
    me->held = NO_BUTTON;
    app_init(&l_app);
}

void AppAO_start(void)
{
    QActive_setAttr(&l_ao.super, TASK_NAME_ATTR, "derelict");
    /* The level the SDK keeps for a renderer, as in its display_lvgl example. */
    QACTIVE_START(&l_ao.super, KODE_PRIO_USER_GUI,
                  l_queue, Q_DIM(l_queue),
                  l_stack, sizeof(l_stack),
                  (void *)0);
}

static QState AppAO_initial(AppAO * const me, void const * const par)
{
    (void)par;
    QActive_subscribe(&me->super, BUTTON_EVT_SIG);
    QActive_subscribe(&me->super, HOME_SIG);
    kscreen_start(&me->screen); /* subscribes, then asks for the panel */
    return Q_TRAN(&AppAO_waiting);
}

/* Waiting for AO_Display's answer: LVGL is not started yet. */
static QState AppAO_waiting(AppAO * const me, QEvt const * const e)
{
    if ((e->sig == DISPLAY_STATE_SIG)
        && (kscreen_open(&me->screen, (DisplayStateEvt const *)e) == KODE_OK)) {
        return Q_TRAN(l_whole ? &AppAO_running : &AppAO_damaged);
    }
    return Q_SUPER(&QHsm_top);
}

/* The tables did not unpack: nothing of the game is drawn or played. Holding
 * the red button still leaves, which KodeOS sees to. */
static QState AppAO_damaged(AppAO * const me, QEvt const * const e)
{
    switch (e->sig) {
        case Q_ENTRY_SIG: {
            lv_obj_t * const scr = lv_screen_active();
            lv_obj_t * const label = lv_label_create(scr);

            lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
            lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
            lv_obj_set_style_text_font(label, &kui_font_heading, 0);
            lv_obj_set_style_text_color(label, KUI_COLOR_TEXT_ON_BG, 0);
            lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
            lv_label_set_text(label, "Derelict is damaged.\nInstall it again.");
            lv_obj_center(label);
            return Q_HANDLED();
        }

        case APP_SCREEN_SIG:
            kscreen_tick(&me->screen);
            return Q_HANDLED();

        case TOUCH_EVT_SIG:
            kscreen_touch(&me->screen, (TouchEvt const *)e);
            return Q_HANDLED();

        case DISPLAY_REPAINT_SIG:
            kscreen_repaint(&me->screen);
            return Q_HANDLED();

        case DISPLAY_PARK_SIG:
            kscreen_park(&me->screen, ((DisplayParkEvt const *)e)->seq);
            return Q_HANDLED();

        case POWER_CRITICAL_SIG:
            kscreen_critical(&me->screen, (PowerCriticalEvt const *)e);
            return Q_HANDLED();

        default:
            return Q_SUPER(&QHsm_top);
    }
}

static QState AppAO_running(AppAO * const me, QEvt const * const e)
{
    switch (e->sig) {
        case Q_ENTRY_SIG:
            (void)view_build(me);
            draw_init(me);
            /* The other core has only its half of a frame to draw. */
            sound_start(&me->super, 1 - xPortGetCoreID());
            me->input_ms = now_ms();
            store_start(&me->super, now_ms());
            KLOG_N(TAG, "free after start: %u kB internal, %u kB PSRAM",
                   (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024U),
                   (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024U));
            arm(&me->tick, TICK_MS);
            return Q_HANDLED();

        case APP_SCREEN_SIG:
            kscreen_tick(&me->screen); /* re-arms its own one-shot */
            return Q_HANDLED();

        case APP_TICK_SIG:
            arm(&me->tick, TICK_MS);
            tick(me);
            return Q_HANDLED();

        case APP_FRAME_SIG:
            render(me);
            return Q_HANDLED();

        case APP_VIB_SIG:
            buzz_next(me);
            return Q_HANDLED();

        case APP_REPEAT_SIG:
            /* Once the game says no, the button stays quiet until pressed again. */
            if (me->held != NO_BUTTON && !me->screen.parked && app_repeat_ok(&l_app)
                && (kode_sys_button_read_mask() & (1U << me->held)) != 0U) {
                me->input_ms = now_ms();
                dpad_press(me, me->held, button_of(me->held), REPEAT_MS);
            } else {
                me->held = NO_BUTTON;   /* also when the release was lost */
            }
            return Q_HANDLED();

        case APP_LEFT_SIG:
            if (!me->screen.parked) {
                left_press(me);
            }
            return Q_HANDLED();

        case APP_SENSE_SIG:
            if (sensing(me)) {      /* else it rests, and the tick starts it again */
                arm(&me->sense, SENSE_MS);
                if (!me->sense_pending) {
                    me->sense_pending = kode_sys_imu_read(&me->super) == KODE_OK;
                }
            }
            return Q_HANDLED();

        case IMU_SAMPLE_RSP_SIG:
            sensed(me, (kode_sys_imu_answer_t const *)e);
            return Q_HANDLED();

        case APP_HOME_SIG:
            home_defer(me);
            return Q_HANDLED();

        case HOME_SIG:          /* BOT held: kodeOS is about to reset the board */
            me->red_down = false;
            store_mark(&l_app);
            if (!store_idle()) {
                me->leaving = true;
                me->home_tries = 0U;
                home_defer(me);
                save(me, true);
            }
            return Q_HANDLED();

        case FILE_FOLDER_RSP_SIG:
        case FILE_READ_RSP_SIG:
        case FILE_WRITE_RSP_SIG:
            if (store_answer(&me->super, e, &l_app)) {
                me->input_ms = now_ms();
                led_update(me);
                request_draw(me);
            } else {
                save(me, false);
            }
            return Q_HANDLED();

        case AUDIO_STREAM_OPEN_RSP_SIG:
            sound_opened((kode_status_t)((kode_sys_audio_answer_t const *)e)->rc);
            pump(me);
            return Q_HANDLED();

        case AUDIO_STREAM_CLOSE_RSP_SIG:
            sound_closed();
            pump(me);           /* a sound may have begun meanwhile */
            return Q_HANDLED();

        case BUTTON_EVT_SIG:
            button(me, (ButtonEvt const *)e);
            return Q_HANDLED();

        case TOUCH_EVT_SIG:
            kscreen_touch(&me->screen, (TouchEvt const *)e);
            touch(me, (TouchEvt const *)e);
            return Q_HANDLED();

        case DISPLAY_REPAINT_SIG:
            kscreen_repaint(&me->screen);
            woken(me);
            led_update(me);
            request_draw(me);
            return Q_HANDLED();

        case DISPLAY_PARK_SIG:  /* the glass is going to sleep */
            kscreen_park(&me->screen, ((DisplayParkEvt const *)e)->seq);
            repeat_stop(me);
            left_drop(me);
            me->red_down = false;
            me->touch_down = false;
            l_app.going = 0;        /* no walking blind */
            me->pulses = me->pulse_i = 0U;
            save(me, true);
            led_update(me);
            pump(me);
            return Q_HANDLED();

        case POWER_CRITICAL_SIG:
            kscreen_critical(&me->screen, (PowerCriticalEvt const *)e);
            save(me, true);
            return Q_HANDLED();

        default:
            return Q_SUPER(&QHsm_top);
    }
}
