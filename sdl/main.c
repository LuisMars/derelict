/* SPDX-License-Identifier: GPL-3.0-or-later */
/* PC and browser: window, keys, gamepad, pointer, sound, vibration and saves. */
#define SDL_MAIN_USE_CALLBACKS
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "draw.h"
#include "fx.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#define CORNER 0                /* square: only the Dot has round glass */
#define SHOT_SEED 12345u
#define KEY_MS 260              /* made-up time per key: presses right after a scare are ignored */
#define FILM_MS 33
#define SENSE_MS 50
#define GRAVITY 9.80665f

#ifdef __EMSCRIPTEN__
#define AUDIO_FRAMES "1024"     /* the page mixes on its one thread: less than this crackles */
#else
#define AUDIO_FRAMES "512"
#endif

/* A gamepad's motion sensor, turned into what app_sense() wants. */
typedef struct {
    float low[3];               /* low-passed accelerometer: points up */
    float bias[3];              /* what the gyro reads at rest, degrees a second */
    float yaw, shake;           /* degrees to the right; 1/1000 g */
    uint64_t accel_ns, gyro_ns, sent_ms;
    bool fresh;                 /* a reading since the last app_sense() */
} Motion;

typedef struct {
    App app, drawn;             /* drawn: the state last put on screen */
    uint16_t fb[SCREEN_W * SCREEN_H];
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    SDL_AudioStream *audio;
    SDL_Gamepad *pad;
    Synth synth;                /* shared with the audio thread: lock the stream */
    Pulse pulses[4];
    int n_pulses, pulse;
    uint64_t pulse_at, tick_at;
    uint64_t still_at;          /* the motor has stopped and the case settled */
    Motion motion;
    uint32_t seed, save_count;
    bool fixed_seed, redraw, animating, saving, hidden, closing;
    int hold_x, hold_y;         /* where a finger or the mouse is down */
    uint64_t hold_at, saved_at; /* hold_at: when that becomes a long press; 0: nothing down */
} Shell;

static Shell shell;

/* ---- saves: two slots, each a counter then app_save(); the newest that loads wins ---- */

#define SLOT_MAX (APP_SAVE_MAX + 4)

#ifdef __EMSCRIPTEN__
EM_JS(void, slot_write, (int slot, const uint8_t *data, int n), {
    try {
        localStorage.setItem("derelict.save" + slot, btoa(String.fromCharCode.apply(null, HEAPU8.subarray(data, data + n))));
    } catch (e) {}
});
EM_JS(int, slot_read, (int slot, uint8_t *data, int max), {
    try {
        const s = atob(localStorage.getItem("derelict.save" + slot) || "");
        if (s.length > max) return 0;
        for (let i = 0; i < s.length; i++) HEAPU8[data + i] = s.charCodeAt(i);
        return s.length;
    } catch (e) { return 0; }
});
EM_JS(int, coarse_pointer, (void), { return matchMedia("(pointer: coarse)").matches ? 1 : 0; });
EM_JS(void, web_vibrate, (const uint8_t *p, int n), {
    if (!navigator.vibrate) return;
    const list = [];
    for (let i = 0; i < n; i++) list.push(HEAPU8[p + 3 * i], HEAPU8[p + 3 * i + 1]);
    const total = list.reduce((a, b) => a + b, 0);
    Module.buzzUntil = performance.now() + total + 60;      /* the page's motion sensor ignores this long */
    try { navigator.vibrate(list); } catch (e) {}
});
#else
static char *slot_path(int slot, const char *suffix)
{
    char *dir = SDL_GetPrefPath("", "derelict"), *path = NULL;
    if (dir) SDL_asprintf(&path, "%ssave%d%s", dir, slot, suffix);
    SDL_free(dir);
    return path;
}

static void slot_write(int slot, const uint8_t *data, int n)
{
    char *tmp = slot_path(slot, ".tmp"), *path = slot_path(slot, "");
    if (!tmp || !path || !SDL_SaveFile(tmp, data, (size_t)n) || !SDL_RenamePath(tmp, path))
        SDL_Log("save failed: %s", SDL_GetError());
    SDL_free(tmp);
    SDL_free(path);
}

static int slot_read(int slot, uint8_t *data, int max)
{
    char *path = slot_path(slot, "");
    size_t n = 0;
    void *file = path ? SDL_LoadFile(path, &n) : NULL;
    SDL_free(path);
    if (!file || n > (size_t)max) n = 0;
    if (n) SDL_memcpy(data, file, n);
    SDL_free(file);
    return (int)n;
}
#endif

static void save(Shell *s)
{
    static uint8_t buf[SLOT_MAX];
    if (!s->app.dirty) return;
    /* Writing can take a while on a slow disk: in play, wait for a quiet moment, and not every turn. */
    uint64_t const now = SDL_GetTicks();
    if (s->app.screen == SCR_PLAY && !s->closing && !s->hidden && (now < s->saved_at + 2000 || now < s->app.press_ms + 400u)) return;
    s->saved_at = now;
    s->app.dirty = 0;
    if (!s->saving) return;
    size_t n = app_save(&s->app, buf + 4);
    s->save_count++;
    for (int i = 0; i < 4; i++) buf[i] = (uint8_t)(s->save_count >> (8 * i));
    slot_write((int)(s->save_count & 1), buf, (int)n + 4);
}

static void load(Shell *s)
{
    static uint8_t buf[2][SLOT_MAX];
    int n[2];
    uint32_t count[2] = { 0, 0 };
    for (int k = 0; k < 2; k++) {
        n[k] = slot_read(k, buf[k], SLOT_MAX);
        if (n[k] > 4)
            count[k] = buf[k][0] | (uint32_t)buf[k][1] << 8 | (uint32_t)buf[k][2] << 16 | (uint32_t)buf[k][3] << 24;
    }
    int newer = count[1] > count[0];
    for (int i = 0; i < 2; i++) {
        int k = i ? !newer : newer;
        if (n[k] > 4 && app_load(&s->app, buf[k] + 4, (size_t)n[k] - 4)) {
            s->save_count = count[k];       /* so the next save overwrites the other slot */
            return;
        }
    }
}

/* ---- sound and vibration ---- */

static void SDLCALL feed_audio(void *userdata, SDL_AudioStream *stream, int need, int total)
{
    Shell *s = userdata;
    int16_t chunk[512];
    (void)total;
    while (need > 0) {
        int frames = SDL_min((need + 1) / 2, 480);        /* 10 ms */
        synth_render(&s->synth, chunk, frames);
        SDL_PutAudioStreamData(stream, chunk, frames * 2);
        need -= frames * 2;
    }
}

static void buzz_step(Shell *s)
{
    if (s->pulse >= s->n_pulses || SDL_GetTicks() < s->pulse_at) return;
    Pulse p = s->pulses[s->pulse++];
    Uint16 level = (Uint16)(p.gain * 0xFFFF / 100);
    if (s->pad) SDL_RumbleGamepad(s->pad, level, level, p.ms_on);
    s->pulse_at = SDL_GetTicks() + p.ms_on + p.ms_off;
}

/* The hum and the heartbeat follow the game; nothing sounds when switched off or out of sight. */
static void mood(Shell *s)
{
    if (!s->audio) return;
    SDL_LockAudioStream(s->audio);
    if (s->app.sound && !s->hidden) synth_mood(&s->synth, &s->app);
    else synth_stop(&s->synth);
    SDL_UnlockAudioStream(s->audio);
}

static void play(Shell *s, const Events *ev)
{
    Pulse best[4];
    int best_n = 0, best_weight = 0;
    for (int i = 0; i < ev->n; i++) {
        if (s->app.sound && !s->hidden && s->audio) {
            SDL_LockAudioStream(s->audio);
            synth_play(&s->synth, ev->e[i]);
            SDL_UnlockAudioStream(s->audio);
        }
        /* One motor: the strongest event of the turn has it. */
        Pulse p[4];
        int n = fx_pulses(ev->e[i], p), weight = 0;
        for (int k = 0; k < n; k++) weight += p[k].ms_on * p[k].gain;
        if (weight > best_weight) {
            best_weight = weight;
            best_n = n;
            SDL_memcpy(best, p, sizeof best);
        }
    }
    if (!best_n || !s->app.vibrate || s->hidden) return;
    SDL_memcpy(s->pulses, best, sizeof best);
    s->n_pulses = best_n;
    s->pulse = 0;
    s->pulse_at = 0;
    s->still_at = SDL_GetTicks() + 60;
    for (int i = 0; i < best_n; i++) s->still_at += best[i].ms_on + best[i].ms_off;
#ifdef __EMSCRIPTEN__
    _Static_assert(sizeof(Pulse) == 3, "web_vibrate reads packed pulses");
    web_vibrate((const uint8_t *)s->pulses, best_n);
#endif
    buzz_step(s);
}

/* ---- input ---- */

static uint32_t entropy(const Shell *s)
{
    uint64_t t = SDL_GetPerformanceCounter();
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    return s->fixed_seed ? s->seed : (uint32_t)(t ^ (t >> 32) ^ (uint64_t)now ^ ((uint64_t)now >> 32));
}

static void tap(Shell *s, int x, int y)
{
    Events ev = { 0 };
    app_touch(&s->app, x, y, draw_hit(&s->app, x, y), (uint32_t)SDL_GetTicks(), entropy(s), &ev);
    play(s, &ev);
    save(s);
    s->redraw = true;
}

static void press(Shell *s, Button b, bool repeat)
{
    if (repeat && (b > B_LEFT || !app_repeat_ok(&s->app))) return;
    Events ev = { 0 };
    app_press(&s->app, b, (uint32_t)SDL_GetTicks(), entropy(s), &ev);
    play(s, &ev);
    save(s);
    s->redraw = true;
}

#ifdef __EMSCRIPTEN__
/* The page's own buttons, its motion sensor and its visibility. */
EMSCRIPTEN_KEEPALIVE void web_press(int button, int repeat)
{
    if (shell.renderer && button >= B_UP && button <= B_RED) press(&shell, (Button)button, repeat != 0);
}
#endif

static void sense(Shell *s, const Sense *m)
{
    Events ev = { 0 };
    app_sense(&s->app, m, (uint32_t)SDL_GetTicks(), &ev);
    play(s, &ev);
    save(s);
}

#ifdef __EMSCRIPTEN__
EMSCRIPTEN_KEEPALIVE void web_sense(int tilt_x, int tilt_y, int shake, int yaw)
{
    const Sense m = { (int16_t)tilt_x, (int16_t)tilt_y, (uint16_t)shake, yaw };
    if (shell.renderer) sense(&shell, &m);
}

EMSCRIPTEN_KEEPALIVE int web_title(void) { return shell.app.screen == SCR_TITLE; }

EMSCRIPTEN_KEEPALIVE void web_hidden(int hidden)
{
    if (!shell.renderer) return;
    shell.hidden = hidden != 0;
    mood(&shell);       /* now: a hidden tab stops iterating but goes on playing */
}
#endif

/* SDL's pad axes: x right, y out of its face, z towards you. Screen down is towards you. */
static void motion_read(Shell *s, int sensor, const float *d, uint64_t ns)
{
    Motion *m = &s->motion;
    if (sensor == SDL_SENSOR_ACCEL) {
        float dt = m->accel_ns ? (float)(ns - m->accel_ns) * 1e-9f : 1.0f, k = dt / (dt + 0.15f), far = 0;
        m->accel_ns = ns;
        for (int i = 0; i < 3; i++) {
            m->low[i] += (d[i] - m->low[i]) * k;
            far += (d[i] - m->low[i]) * (d[i] - m->low[i]);
        }
        far = SDL_sqrtf(far) * 1000 / GRAVITY;
        if (SDL_GetTicks() < s->still_at) m->shake = 0;
        else if (far > m->shake) m->shake = far;
        m->fresh = true;
    } else if (sensor == SDL_SENSOR_GYRO) {
        float dt = m->gyro_ns ? (float)(ns - m->gyro_ns) * 1e-9f : 0, turn = 0, up = 0, w[3];
        m->gyro_ns = ns;
        if (dt > 0.1f) dt = 0.1f;
        bool still = true;
        for (int i = 0; i < 3; i++) {
            w[i] = d[i] * (180 / SDL_PI_F);
            if (SDL_fabsf(w[i] - m->bias[i]) > 3) still = false;
            up += m->low[i] * m->low[i];
        }
        if (up <= 0) return;
        for (int i = 0; i < 3; i++) {
            if (still) m->bias[i] += (w[i] - m->bias[i]) * dt / (dt + 1.0f);
            turn += (w[i] - m->bias[i]) * m->low[i];
        }
        m->yaw -= turn / SDL_sqrtf(up) * dt;       /* turning about "up" is turning left */
    }
}

static void motion_send(Shell *s, uint64_t ticks)
{
    Motion *m = &s->motion;
    if (!m->fresh || ticks - m->sent_ms < SENSE_MS) return;
    float x = -m->low[0] * 1000 / GRAVITY, y = -m->low[2] * 1000 / GRAVITY;
    const Sense out = { (int16_t)SDL_clamp(x, -4000, 4000), (int16_t)SDL_clamp(y, -4000, 4000),
                        (uint16_t)SDL_min(m->shake, 65000), (int32_t)(m->yaw * 10) };
    m->shake = 0;
    m->fresh = false;
    m->sent_ms = ticks;
    sense(s, &out);
}

static int key_button(SDL_Scancode code)
{
    switch (code) {
    case SDL_SCANCODE_UP: case SDL_SCANCODE_W: return B_UP;
    case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_D: return B_RIGHT;
    case SDL_SCANCODE_DOWN: case SDL_SCANCODE_S: return B_DOWN;
    case SDL_SCANCODE_LEFT: case SDL_SCANCODE_A: return B_LEFT;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: case SDL_SCANCODE_Z:
    case SDL_SCANCODE_J: return B_BLUE;
    case SDL_SCANCODE_BACKSPACE: case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_X:
    case SDL_SCANCODE_K: return B_RED;
    default: return -1;
    }
}

static int pad_button(Uint8 button)
{
    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return B_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return B_RIGHT;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return B_DOWN;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return B_LEFT;
    case SDL_GAMEPAD_BUTTON_SOUTH: return B_BLUE;
    case SDL_GAMEPAD_BUTTON_EAST: return B_RED;
    default: return -1;
    }
}

/* ---- the window ---- */

static void present(Shell *s, uint32_t now)
{
    draw_frame(&s->app, now, s->fb);
    SDL_UpdateTexture(s->texture, NULL, s->fb, SCREEN_W * 2);
    SDL_SetRenderDrawColor(s->renderer, 0, 0, 0, 255);
    SDL_RenderClear(s->renderer);
    SDL_RenderTexture(s->renderer, s->texture, NULL, NULL);
    uint64_t const before = SDL_GetTicksNS();
    SDL_RenderPresent(s->renderer);
    static bool told, tell;                     /* DERELICT_FPS=1: how smoothly it runs, once a second */
    if (!told) { told = true; tell = SDL_getenv("DERELICT_FPS") != NULL; }
    if (tell) {
        static uint64_t since, last, longest, waited;
        static int frames;
        uint64_t const now = SDL_GetTicksNS();
        waited += now - before;
        if (last && now - last > longest) longest = now - last;
        last = now;
        frames++;
        if (now - since > SDL_NS_PER_SECOND) {
            SDL_Log("%d frames a second, longest gap %.1f ms, showing one takes %.2f ms", frames, (double)longest / 1e6, (double)waited / frames / 1e6);
            since = now;
            longest = waited = 0;
            frames = 0;
        }
    }
    s->drawn = s->app;
}

static bool open_window(Shell *s)
{
    int scale = 1;
#ifndef __EMSCRIPTEN__
    SDL_Rect area;
    if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &area) && area.w >= SCREEN_W * 2 && area.h >= SCREEN_H * 2 + 40)
        scale = 2;
#endif
    if (!SDL_CreateWindowAndRenderer("Derelict", SCREEN_W * scale, SCREEN_H * scale,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &s->window, &s->renderer))
        return false;
    SDL_SetRenderLogicalPresentation(s->renderer, SCREEN_W, SCREEN_H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    s->texture = SDL_CreateTexture(s->renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
    if (!s->texture) return false;
    SDL_SetTextureScaleMode(s->texture, SDL_SCALEMODE_PIXELART);
    return true;
}

/* ---- --shot and --film: feed keys with a made-up clock and save the picture ---- */

typedef struct { uint32_t now, frame_at; const char *dir; int frames; } Clock;

static bool picture(Shell *s, uint32_t now, const char *file)
{
    draw_frame(&s->app, now, s->fb);
    SDL_Surface *shot = SDL_CreateSurfaceFrom(SCREEN_W, SCREEN_H, SDL_PIXELFORMAT_RGB565, s->fb, SCREEN_W * 2);
    bool ok = shot && SDL_SaveBMP(shot, file);
    if (!ok) SDL_Log("shot failed: %s", SDL_GetError());
    SDL_DestroySurface(shot);
    return ok;
}

static bool pass(Shell *s, Clock *c, int ms)
{
    for (; ms > 0; ms--) {
        c->now++;
        if (c->now % 20 == 0) {
            Events ev = { 0 };
            app_tick(&s->app, c->now, &ev);
        }
        if (c->dir && c->now >= c->frame_at) {
            char name[1024];
            SDL_snprintf(name, sizeof name, "%s/%04d.bmp", c->dir, c->frames++);
            if (!picture(s, c->now, name)) return false;
            c->frame_at += FILM_MS;
        }
    }
    return true;
}

/* One of file (a single picture at the end) and dir (a film). */
static SDL_AppResult script(Shell *s, const char *file, const char *dir, const char *keys)
{
    static const char names[] = "urdlbx";   /* in Button order */
    Clock c = { .now = 1000, .frame_at = 1000, .dir = dir };
    if (dir && !SDL_CreateDirectory(dir)) {
        SDL_Log("%s", SDL_GetError());
        return SDL_APP_FAILURE;
    }
    for (const char *k = keys; *k; k++) {
        const char *at = SDL_strchr(names, *k);
        if (at) {
            Events ev = { 0 };
            app_press(&s->app, (Button)(at - names), c.now, s->seed, &ev);
            s->app.dirty = 0;
        } else if (*k != '.') {
            SDL_Log("unknown key '%c'", *k);
            return SDL_APP_FAILURE;
        }
        if (!pass(s, &c, at ? KEY_MS : 500)) return SDL_APP_FAILURE;
    }
    return !file || picture(s, c.now, file) ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
}

/* ---- SDL callbacks ---- */

SDL_AppResult SDL_AppInit(void **appstate, int argc, char **argv)
{
    draw_corner(CORNER);
    Shell *s = &shell;
    const char *file = NULL, *dir = NULL, *keys = "";
    *appstate = s;
    for (int i = 1; i < argc; i++) {
        if (!SDL_strcmp(argv[i], "--shot") && i + 2 < argc) {
            file = argv[++i];
            keys = argv[++i];
        } else if (!SDL_strcmp(argv[i], "--film") && i + 2 < argc) {
            dir = argv[++i];
            keys = argv[++i];
        } else if (!SDL_strcmp(argv[i], "--seed") && i + 1 < argc) {
            s->seed = (uint32_t)SDL_strtoul(argv[++i], NULL, 0);
            s->fixed_seed = true;
        } else {
            SDL_Log("usage: %s [--seed N] [--shot FILE.bmp KEYS | --film DIR KEYS]", argv[0]);
            return SDL_APP_FAILURE;
        }
    }
    SDL_SetAppMetadata("Derelict", NULL, "derelict");
    app_init(&s->app);
    if (file || dir) {
        if (!s->fixed_seed) s->seed = SHOT_SEED;
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            SDL_Log("%s", SDL_GetError());
            return SDL_APP_FAILURE;
        }
        return script(s, file, dir, keys);
    }

#ifndef __EMSCRIPTEN__
    SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, "50");
#endif
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, AUDIO_FRAMES);
    if (!SDL_Init(SDL_INIT_VIDEO) || !open_window(s)) {
        SDL_Log("%s", SDL_GetError());
        return SDL_APP_FAILURE;
    }
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);        /* optional, as is sound */
#ifdef __EMSCRIPTEN__
    synth_init(&s->synth, coarse_pointer());    /* a phone's small speaker */
#else
    synth_init(&s->synth, false);
#endif
    if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        const SDL_AudioSpec spec = { SDL_AUDIO_S16, 1, FX_RATE };
        s->audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed_audio, s);
        if (s->audio) SDL_ResumeAudioStreamDevice(s->audio);
    }
    if (!s->audio) SDL_Log("no sound: %s", SDL_GetError());
    s->saving = true;
    load(s);
    s->redraw = true;
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *e)
{
    Shell *s = appstate;
    int b;
    switch (e->type) {
    case SDL_EVENT_QUIT:
        return SDL_APP_SUCCESS;
    case SDL_EVENT_KEY_DOWN:
        if (e->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) break;
        b = key_button(e->key.scancode);
        if (b >= 0) press(s, (Button)b, e->key.repeat);
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
        if (s->pad) break;
        s->pad = SDL_OpenGamepad(e->gdevice.which);
#ifndef __EMSCRIPTEN__      /* the page reads its own sensor */
        if (s->pad && SDL_GamepadHasSensor(s->pad, SDL_SENSOR_ACCEL)) {
            SDL_SetGamepadSensorEnabled(s->pad, SDL_SENSOR_ACCEL, true);
            if (SDL_GamepadHasSensor(s->pad, SDL_SENSOR_GYRO)) SDL_SetGamepadSensorEnabled(s->pad, SDL_SENSOR_GYRO, true);
        }
#endif
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (s->pad && SDL_GetGamepadID(s->pad) == e->gdevice.which) {
            SDL_CloseGamepad(s->pad);
            s->pad = NULL;
            s->motion = (Motion){ 0 };
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        b = pad_button(e->gbutton.button);
        if (b >= 0) press(s, (Button)b, false);
        break;
    case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
        if (s->pad && SDL_GetGamepadID(s->pad) == e->gsensor.which)
            motion_read(s, e->gsensor.sensor, e->gsensor.data, e->gsensor.timestamp);
        break;
    case SDL_EVENT_WINDOW_HIDDEN:
    case SDL_EVENT_WINDOW_MINIMIZED:
        s->hidden = true;
        mood(s);
        break;
    case SDL_EVENT_WINDOW_SHOWN:
    case SDL_EVENT_WINDOW_RESTORED:
        s->hidden = false;
        s->redraw = true;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:           /* touches arrive as this too */
        SDL_ConvertEventToRenderCoordinates(s->renderer, e);
        if (e->button.x >= 0 && e->button.x < SCREEN_W && e->button.y >= 0 && e->button.y < SCREEN_H) {
            s->hold_x = (int)e->button.x;
            s->hold_y = (int)e->button.y;
            s->hold_at = SDL_GetTicks() + 450;  /* a tap when let go before that, a look when held */
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (s->hold_at) { s->hold_at = 0; tap(s, s->hold_x, s->hold_y); }
        break;
    default:
        if ((e->type >= SDL_EVENT_WINDOW_FIRST && e->type <= SDL_EVENT_WINDOW_LAST)
            || e->type == SDL_EVENT_RENDER_TARGETS_RESET || e->type == SDL_EVENT_RENDER_DEVICE_RESET)
            s->redraw = true;
        break;
    }
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void *appstate)
{
    Shell *s = appstate;
    uint64_t ticks = SDL_GetTicks();
    if (ticks >= s->tick_at) {
        Events ev = { 0 };
        s->tick_at = ticks + 20;
        app_tick(&s->app, (uint32_t)ticks, &ev);
        play(s, &ev);
        save(s);
        mood(s);
    }
    motion_send(s, ticks);
    if (s->hold_at && ticks >= s->hold_at) {
        s->hold_at = 0;
        app_hold(&s->app, s->hold_x, s->hold_y, (uint32_t)ticks);
        s->redraw = true;
    }
    buzz_step(s);
    bool animating = draw_animating(&s->app, (uint32_t)ticks);
    /* One more frame after an animation ends, to leave its last state on screen. */
    if (s->redraw || animating || s->animating || SDL_memcmp(&s->app, &s->drawn, sizeof s->app)) {
        present(s, (uint32_t)ticks);
        s->redraw = false;
    }
    s->animating = animating;
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result)
{
    Shell *s = appstate;
    (void)result;
    s->closing = true;
    if (s->saving) save(s);
    SDL_DestroyAudioStream(s->audio);
    if (s->pad) SDL_CloseGamepad(s->pad);
}
