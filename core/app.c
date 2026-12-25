/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "app.h"
#include "internal.h"

enum { PING_IDLE_MS = 12000, STARTLE_MS = 200 };

static void go(App *a, Screen s)
{
    a->asking = 0;
    MenuLine m[MENU_MAX];
    a->screen = (uint8_t)s;
    a->cursor = s == SCR_SHOP ? 4 : 0;          /* starts on going on, so a stray press buys nothing */
    int const n = app_menu(a, m);
    while (a->cursor < n && !m[a->cursor].on) a->cursor++;
    if (a->cursor >= n) a->cursor = 0;
}

void app_init(App *a)
{
    memset(a, 0, sizeof *a);
    a->sound = a->vibrate = 1;
    go(a, SCR_TITLE);
}

const char *app_heading(const App *a)
{
    static const char *const SHIP[SHIPS] = { "Wreck 1 done", "Wreck 2 done", "Wreck 3 done", "Wreck 4 done", "You made it" };
    switch (a->screen) {
        case SCR_TITLE:    return "DERELICT";
        case SCR_PACK:     return "Pack";
        case SCR_AIM:      return "Which way?";
        case SCR_MAP:      return "Map";
        case SCR_HELP:     return "How to play";
        case SCR_SETTINGS: return "Settings";
        case SCR_CONFIRM:  return a->asking ? "Keep the arrows?" : "Leave this run?";
        case SCR_CONSOLE:  return "Ship console";
        case SCR_TARGET:   return a->order == A_LURE ? "Lure to" : a->order == A_BOLT ? "Bolt" : "Breach";
        case SCR_SHOP:     return "Refit";
        case SCR_ROUTE:    return "Next wreck";
        case SCR_END:      return a->g.outcome == G_WON ? SHIP[a->v.ship < SHIPS ? a->v.ship : SHIPS - 1]
                                : a->g.outcome == G_DEAD_AIR ? "Out of air" : "You died";
        default:           return room_name(a->g.room_kind[a->g.room]);
    }
}

const char *app_act_text(const App *a)
{
    static const char *const T[ACT_COUNT] = {
        [ACT_WAIT] = "WAIT", [ACT_SEARCH] = "OPEN CRATE", [ACT_TAKE] = "TAKE", [ACT_OPEN] = "OPEN DOOR", [ACT_SHUT] = "SHUT DOOR",
        [ACT_SHUT_BEHIND] = "SHUT BEHIND", [ACT_UNLOCK] = "UNLOCK", [ACT_LOCKED] = "LOCKED", [ACT_FORCE] = "FORCE DOOR",
        [ACT_SEALED] = "SEALED", [ACT_HIDE] = "HIDE", [ACT_HOLD] = "HOLD STILL", [ACT_TERMINAL] = "CONSOLE",
        [ACT_TAKE_CARD] = "TAKE KEYCARD", [ACT_TAKE_PART] = "TAKE THE CORE", [ACT_VALVE] = "BURST PIPE",
        [ACT_SWITCH_ON] = "SHOCK PLATES", [ACT_SWITCH_OFF] = "RECHARGING", [ACT_LEVER] = "BREACH ROOM",
        [ACT_BREAKER] = "THROW BREAKER", [ACT_BATON] = "STUN IT", [ACT_REMOTE] = "WORK DOOR", [ACT_PULL] = "PULL",
        [ACT_EXIT] = "LEAVE SHIP", [ACT_NO_EXIT] = "AIRLOCK", [ACT_FUSE] = "PULL FUSE" };
    Act const act = game_act(&a->g);
    if (act == ACT_SHUT)                    /* something in the doorway: that is a weapon */
        for (int i = 0; i < C_KINDS; i++) {
            const Creature *c = &a->g.c[i];
            if (c->on && !c->vent && c->x == a->g.px + DX[a->g.dir] && c->y == a->g.py + DY[a->g.dir]) return "CRUSH IT";
        }
    return T[act] ? T[act] : "";
}

const char *app_goal_text(const App *a)
{
    int x, y, side;
    switch (game_goal(&a->g, &x, &y, &side)) {
        case GOAL_CARD:    return "Get the keycard";
        case GOAL_BREAKER: return a->g.breakers == 1 ? "Throw the last breaker" : "Throw two breakers";
        case GOAL_WEIGHT:  return "Weigh down the plate";
        case GOAL_PART:    return "Take the drive core";
        case GOAL_FUSE:    return "Pull the fuse";
        default:           return "Back to the airlock";
    }
}

const char *app_note(const App *a)
{
    static const char *const ITEM[IT_COUNT] = { [IT_AIR] = "40 more turns of air.", [IT_MEDKIT] = "One heart back.",
        [IT_NOISE] = "Throw it. They go to the noise.", [IT_MINE] = "Set it down. Hurts what steps on it." };
    static const char *const SET[] = { "Sound and the ship's noises.", "The motor: only for real danger.", "Brighter, flatter picture.",
        "Calm: no shake, no flashes.", "Point the way to your goal." };
    int const c = a->cursor;
    switch (a->screen) {
        case SCR_CONSOLE:
            return c == 0 ? "A speaker draws them to any room." : c == 1 ? "Doors of a room hold twice as long."
                : c == 2 ? "Open a room to space. Kills all inside." : NULL;
        case SCR_SHOP: return c < 3 ? a->v.offer[c] == NO_GEAR ? NULL : gear_text(a->v.offer[c]) : c == 3 ? "One heart back." : "To the next wreck.";
        case SCR_PACK:
            return !c ? a->g.lamp_off ? "Light, tracker and arrow. They see it." : "Hard to see. No tracker, no arrow."
                : c <= a->g.slots ? ITEM[a->g.pack[c - 1] % IT_COUNT] : c == a->g.slots + 1 ? "Stuns. Sets off barrels. Very loud."
                : c == a->g.slots + 2 ? "Where you have been." : "Your run is kept.";
        case SCR_SETTINGS:
            if (c == 4 && !a->no_guide) return "They point the way. Off: more air.";
            return c < 5 ? SET[c] : c == 5 && a->has_sense ? "Tilt to look further, turn to listen." : "Tips appear again as you play.";
        case SCR_CONFIRM: return !a->asking ? "The run you have will be lost." : c ? "You find the way, with more air." : "They point the way to your goal.";
        case SCR_ROUTE: {
            static const char *const KIND[K_COUNT] = { "Boxes to push. Floors that give way.", "Barrels, steam, and oil that burns.",
                "Medkits. Water and loose cables. Sleepers.", "Shock plates, mines and rounds.", "No lights, little air. Double salvage." };
            return KIND[a->v.route[c & 1].kind % K_COUNT];
        }
        default: return NULL;
    }
}

int app_price(int gear)
{
    static const uint8_t P[U_COUNT] = { [U_REMOTE] = 24, [U_GLOVES] = 12, [U_TORCH] = 14, [U_AIR] = 14, [U_BATON] = 26, [U_HEART] = 16,
                                        [U_CROWBAR] = 16, [U_CELL] = 18, [U_PACK] = 12, [U_BLAST] = 22, [U_SUIT] = 14, [U_PLATING] = 28 };
    return gear >= 0 && gear < U_COUNT ? P[gear] : 0;
}
#define HEAL_PRICE 10

static int add(MenuLine *m, int n, const char *text, int on, int icon)
{
    m[n] = (MenuLine){ .text = text, .on = on != 0, .icon = (uint8_t)icon };
    return n + 1;
}

static bool tips_told(const App *a)
{
    for (int i = 0; i < TIPS; i++) if (a->told[i]) return true;
    return false;
}

int app_menu(const App *a, MenuLine m[MENU_MAX])
{
    int n = 0;
    switch (a->screen) {
        case SCR_TITLE:
            n = add(m, n, "Continue", a->has_game, 0);
            n = add(m, n, "New run", 1, 0);
            n = add(m, n, "How to play", 1, 0);
            n = add(m, n, "Settings", 1, 0);
            break;
        case SCR_SETTINGS:
            n = add(m, n, a->sound ? "Sound: on" : "Sound: off", 1, 0);
            n = add(m, n, a->vibrate ? "Vibration: on" : "Vibration: off", 1, 0);
            n = add(m, n, a->contrast ? "Contrast: high" : "Contrast: normal", 1, 0);
            n = add(m, n, a->calm ? "Motion: calm" : "Motion: full", 1, 0);
            n = add(m, n, a->no_guide ? "Arrows: off" : "Arrows: on", 1, 0);
            if (a->has_sense) n = add(m, n, a->sense_off ? "Tilt and turn: off" : "Tilt and turn: on", 1, 0);
            n = add(m, n, "Show tips again", tips_told(a), 0);
            break;
        case SCR_CONSOLE:
            n = add(m, n, "Lure", a->g.power, 0);
            n = add(m, n, "Bolt", a->g.power, 0);
            n = add(m, n, "Breach", a->g.power, 0);
            n = add(m, n, "Step away", 1, 0);
            break;
        case SCR_SHOP:
            for (int i = 0; i < 3; i++) {
                int const u = a->v.offer[i], p = app_price(u);
                n = add(m, n, u == NO_GEAR ? "Sold" : gear_name(u), u != NO_GEAR && a->v.salvage >= p, 0);
                m[n - 1].price = (uint16_t)(u == NO_GEAR ? 0 : p);
            }
            n = add(m, n, "Heal", a->v.hp < a->v.hp_max && a->v.salvage >= HEAL_PRICE, 0);
            m[n - 1].price = HEAL_PRICE;
            n = add(m, n, "Go on", 1, 0);
            break;
        case SCR_ROUTE:
            n = add(m, n, ship_name(a->v.route[0].kind), 1, 0);
            n = add(m, n, ship_name(a->v.route[1].kind), 1, 0);
            break;
        case SCR_PACK:
            n = add(m, n, a->g.lamp_off ? "Turn lamp on" : "Turn lamp off", 1, 0);        /* first: red, blue */
            for (int i = 0; i < a->g.slots; i++) n = add(m, n, item_name(a->g.pack[i]), a->g.pack[i] != IT_NONE, a->g.pack[i]);
            n = add(m, n, a->g.rounds == 0 ? "Gun: empty" : a->g.rounds == 1 ? "Gun: 1 round" : a->g.rounds == 2
                    ? "Gun: 2 rounds" : "Gun: 3 rounds", a->g.rounds != 0, IT_ROUND);
            n = add(m, n, "Map", 1, 0);
            n = add(m, n, "Save and stop", 1, 0);
            break;
        case SCR_CONFIRM:       /* starts on the safe answer */
            n = add(m, n, a->asking ? "Keep them" : "No, go back", 1, 0);
            n = add(m, n, a->asking ? "Turn them off" : "Yes, start again", 1, 0);
            break;
        case SCR_END:
            if (a->g.outcome == G_WON && a->v.ship < SHIPS - 1) { n = add(m, n, "Refit", 1, 0); break; }
            n = add(m, n, "New run", 1, 0);
            n = add(m, n, "Title", 1, 0);
            break;
        default: break;
    }
    return n;
}

static void take(App *a, const Events *ev, unsigned from, uint32_t now)
{
    for (unsigned i = from; i < ev->n; i++) {
        uint8_t const t = ev->e[i].type;
        if (ev->e[i].x || t == EV_STEP) {
            a->fx[a->fx_next].e = ev->e[i];
            a->fx[a->fx_next].fromx = a->was.px;
            a->fx[a->fx_next].fromy = a->was.py;
            a->fx[a->fx_next].ms = now;
            a->fx_next = (uint8_t)((a->fx_next + 1) % FX_MAX);
        }
        if (t == EV_HIT || t == EV_SHOT || t == EV_POWER_CUT || t == EV_WIN || t == EV_DEATH) {
            if (t != EV_DEATH || a->flash != EV_HIT || a->flash_ms != now) a->flash = t;
            a->flash_ms = now;
        }
    }
}

/* Where a creature in view is about to strike, or the ship is about to hurt you. */
static bool marked(const Game *g, int x, int y)
{
    if (g->steam[y][x] || g->fire[y][x] || game_hazard(g, x, y) == 2) return true;
    for (int i = 0; i < C_KINDS; i++) {
        const Creature *c = &g->c[i];
        if (!c->on || !c->wind || !game_visible(g, c)) continue;
        for (int k = 1; k <= c->wind; k++) if (c->x + DX[c->dir] * k == x && c->y + DY[c->dir] * k == y) return true;
    }
    return false;
}

bool app_repeat_ok(const App *a)
{
    if (a->screen != SCR_PLAY) return a->screen != SCR_AIM && a->screen != SCR_END;
    if (a->warned || a->g.hidden) return false;
    for (int i = 0; i < C_KINDS; i++) {
        const Creature *c = &a->g.c[i];
        if (game_disguised(c)) continue;
        if (game_visible(&a->g, c) || game_blip(&a->g, c) || (c->on && c->state == S_HUNT)) return false;
    }
    return true;
}

/* One short prompt the first time each thing matters. The most urgent first. */
/* Whether to show a tip now: once in each room, and in the first few rooms where it applies, as one is easily missed. */
static bool tell(App *a, int tip)
{
    uint64_t *const here = &a->told_here[a->g.room];
    if (a->told[tip] >= TIP_ROOMS || *here >> tip & 1) return false;
    *here |= 1ULL << tip;
    if (!a->told[tip]) a->first_here[a->g.room] |= 1ULL << tip;
    a->told[tip]++;
    return true;
}

/* The first time you meet something, one line about it, and where it is. The most urgent comes first. */
static const char *hint(App *a)
{
    enum { H_WIND, H_HUNT, H_FIRE, H_LEAK, H_WATER, H_CRACK, H_HOLE, H_STALKER, H_CRAWLER, H_SLEEP, H_HURT, H_AIRLESS, H_OIL, H_PLATES,
           H_TRACK, H_BREACH, H_VALVE, H_SWITCH, H_BARREL, H_WEIGHT, H_BOX, H_TERM, H_LOCKER, H_CRATE, H_BREAKER, H_LOCKED, H_JAMMED,
           H_VENT, H_SALVAGE, H_NOISE, H_MINE, H_LAMP, H_ALL };
    static const char *const T[H_ALL] = {
        [H_WIND] = "Red tiles get hit. Get off!", [H_HUNT] = "Run! Doors slam behind you.", [H_FIRE] = "Fire spreads and eats your air.",
        [H_LEAK] = "Leaking pipe. Cross as it drips.", [H_WATER] = "Live water. Cross between sparks.",
        [H_CRACK] = "Weak floor. Don't stop on it.", [H_HOLE] = "Open to space. A box can plug it.",
        [H_STALKER] = "A stalker. Stay out of its sight.", [H_CRAWLER] = "A crawler. It moves through vents.",
        [H_SLEEP] = "Asleep. Noise wakes it.", [H_HURT] = "Red button: use a medkit.", [H_AIRLESS] = "No air here. Turns cost triple.",
        [H_OIL] = "Oil. Any spark sets it on fire.", [H_PLATES] = "A switch makes these plates live.",
        [H_TRACK] = "Teal rings: it moves there.", [H_BREACH] = "Kills all in this room.", [H_VALVE] = "Scalds the marked line.",
        [H_SWITCH] = "Shocks all on the plates.", [H_BARREL] = "Push it. Shoot it. Boom.", [H_WEIGHT] = "Push the box onto the plate.",
        [H_BOX] = "Walk into boxes to push.", [H_TERM] = "Runs the ship.", [H_LOCKER] = "Hide here if unseen.",
        [H_CRATE] = "Loot, but noisy.", [H_BREAKER] = "Opens the core door.", [H_LOCKED] = "Force it, or do its task.",
        [H_JAMMED] = "Force it, but it is loud.", [H_VENT] = "A vent. Crawlers come out. Block it.",
        [H_SALVAGE] = "Salvage buys upgrades later.", [H_NOISE] = "Noisemakers draw them away.", [H_MINE] = "Mines: set one in its path.",
        [H_LAMP] = "Red, blue: go dark. Hidden, blind." };
    const Game *g = &a->g;
    static const struct { uint8_t tip; const char *text; } ODD[C_KINDS] = { [C_SHADE] = { TIP_SHADE, "A shade. Your light stops it." },
        [C_LISTENER] = { TIP_LISTENER, "It is blind, but hears steps." }, [C_MIMIC] = { TIP_MIMIC, "A mimic. Look twice at crates." } };
    const Creature *odd = NULL;                             /* the kinds that need telling even as they come */
    uint8_t bars[4], at[H_ALL][2] = { { 0 } };
    uint32_t on = 0;
#define MEET(H, X, Y) (on |= 1U << (H), at[H][0] = (uint8_t)(X), at[H][1] = (uint8_t)(Y))
    for (int i = 0; i < C_KINDS; i++) {
        const Creature *c = &g->c[i];
        if (!game_visible(g, c) || game_disguised(c)) continue;
        MEET(c->wind ? H_WIND : c->state == S_HUNT ? H_HUNT : i == C_SLEEPER ? H_SLEEP : i == C_CRAWLER ? H_CRAWLER : H_STALKER, c->x, c->y);
        if (i >= C_SHADE && !c->wind) odd = c;
    }
    for (int i = 0; i < g->slots; i++) {
        if (g->pack[i] == IT_MEDKIT && g->hp < g->hp_max) MEET(H_HURT, 0, 0);
        if (g->pack[i] == IT_NOISE) MEET(H_NOISE, 0, 0);
        if (g->pack[i] == IT_MINE) MEET(H_MINE, 0, 0);
    }
    if (game_tracker(g, bars)) { MEET(H_TRACK, 0, 0); if (!g->lamp_off) MEET(H_LAMP, 0, 0); }
    if (g->breach[g->room] == AIRLESS) MEET(H_AIRLESS, 0, 0);

    /* Things of the wreck near enough to matter, the nearest of each kind. */
    enum { NEAR = 3 };
    for (int d = NEAR; d >= 1; d--) {
        for (int y = g->py - d; y <= g->py + d; y++) {
            for (int x = g->px - d; x <= g->px + d; x++) {
                if (!in_room(g->room, x, y) || !(g->flag[y][x] & F_SEEN)) continue;
                int const t = g->tile[y][x];
                int const h = g->fire[y][x] ? H_FIRE : t == T_LEAK ? H_LEAK : t == T_WATER || t == T_CABLE ? H_WATER : t == T_CRACK ? H_CRACK
                    : t == T_HOLE ? H_HOLE : t == T_OIL ? H_OIL : t == T_PLATE ? H_PLATES : t == T_BREAKER ? H_BREAKER
                    : d > 1 ? -1 : t == T_VENT ? H_VENT : t == T_SALVAGE ? H_SALVAGE : -1;
                if (h >= 0) MEET(h, x, y);
            }
        }
    }
    /* Devices once you stand before them, when the tip can be tried at once. */
    Act const act = game_act(g);
    int const x = g->px + DX[g->dir], y = g->py + DY[g->dir], t = x >= 0 && y >= 0 && x < WORLD && y < WORLD ? g->tile[y][x] : T_VOID;
    int const h = act == ACT_LEVER ? H_BREACH : act == ACT_VALVE ? H_VALVE : act == ACT_SWITCH_ON ? H_SWITCH : act == ACT_TERMINAL ? H_TERM
        : act == ACT_HIDE ? H_LOCKER : act == ACT_SEARCH ? H_CRATE : t == T_BARREL ? H_BARREL : t == T_DOOR_LOCKED ? H_LOCKED
        : t == T_DOOR_JAMMED ? H_JAMMED : t == T_BOX ? (g->lock == L_WEIGHT ? H_WEIGHT : H_BOX) : -1;
    if (h >= 0) MEET(h, x, y);
#undef MEET
    a->tip_x = a->tip_y = 0;
    if (odd && tell(a, ODD[odd->kind].tip)) {
        a->tip_x = odd->x;
        a->tip_y = odd->y;
        return ODD[odd->kind].text;
    }
    int const kind = g->room_kind[g->room];                                     /* where you are comes before what is in it */
    if (game_room_rule(kind) && !(on & (1U << H_WIND | 1U << H_HUNT)) && tell(a, TIP_ROOM_RULE + kind)) return game_room_rule(kind);
    if (act == ACT_FUSE && tell(a, TIP_FUSE)) {
        a->tip_x = (uint8_t)x;
        a->tip_y = (uint8_t)y;
        return "A fuse. It feeds a live cable.";
    }
    for (int i = 0; i < H_ALL; i++) {
        if (!(on & 1U << i) || !tell(a, i)) continue;
        a->tip_x = at[i][0];
        a->tip_y = at[i][1];
        return T[i];
    }
    /* Nothing new. In the room where you first met a thing its tip is there whenever you are near it: what you face, then
     * the most urgent, then the rule of the room. */
    uint64_t const first = a->first_here[g->room];
    if (act == ACT_FUSE && first >> TIP_FUSE & 1) { a->tip_x = (uint8_t)x; a->tip_y = (uint8_t)y; return "A fuse. It feeds a live cable."; }
    if (odd && first >> ODD[odd->kind].tip & 1) { a->tip_x = odd->x; a->tip_y = odd->y; return ODD[odd->kind].text; }
    for (int k = -1; k < H_ALL; k++) {
        int const i = k < 0 ? h : k;
        if (i < 0 || !(on & 1U << i) || !(first >> i & 1) || !at[i][0]) continue;       /* only what has a place */
        a->tip_x = at[i][0];
        a->tip_y = at[i][1];
        return T[i];
    }
    return first >> (TIP_ROOM_RULE + kind) & 1 ? game_room_rule(kind) : NULL;
}

const char *app_end_text(const App *a)
{
    const Game *g = &a->g;
    if (g->outcome == G_WON) return a->v.ship < SHIPS - 1 ? "Core aboard. Now spend the salvage." : "Five cores. You are going home.";
    if (g->outcome == G_DEAD_AIR) return g->part ? "Core in hand, but no air left." : "Head for the goal sooner.";
    switch (g->killer) {
        case C_CRAWLER:   return "A crawler got you. Boxes block vents.";
        case C_SLEEPER:   return "You woke a sleeper. Keep your distance.";
        case C_SHADE:     return "The shade got you. Keep your light on it.";
        case C_LISTENER:  return "It heard you. Stand still near it.";
        case C_MIMIC:     return "Not a crate. Look twice, lamp on.";
        case C_KINDS:     return "Your own trap got you. Watch the marks.";
        case C_KINDS + 2: return "The wreck itself. Watch its rhythm.";
        case C_KINDS + 1: return "Lost to space. Get out within three turns.";
        default:          return "The stalker got you. Run for any door.";
    }
}

/* ------------------------------------------------------------ the voyage */

static uint32_t roll(Voyage *v, uint32_t n)
{
    v->rng ^= v->rng << 13;
    v->rng ^= v->rng >> 17;
    v->rng ^= v->rng << 5;
    return (v->rng >> 4) % n;
}

/* Three things you do not have, and two different wrecks further on. */
static void restock(Voyage *v)
{
    for (int i = 0; i < 3; i++) {
        v->offer[i] = NO_GEAR;
        for (int tries = 0; tries < 60 && v->offer[i] == NO_GEAR; tries++) {
            uint8_t const u = (uint8_t)roll(v, U_COUNT);
            if (v->gear >> u & 1 || (i > 0 && v->offer[0] == u) || (i > 1 && v->offer[1] == u)) continue;
            v->offer[i] = u;
        }
    }
    int const next = v->ship + 1;                       /* 1..4 */
    for (int i = 0; i < 2; i++) {
        do v->route[i].kind = (uint8_t)roll(v, K_COUNT); while (i && v->route[1].kind == v->route[0].kind);
        /* The left one is the safer: fewer creatures, less to find. */
        v->route[i].danger = (uint8_t)(next < 2 ? 1 + i : next < 4 ? 2 : 2 + i);
        v->route[i].lock = (uint8_t)roll(v, L_COUNT);
        v->route[i].loot = v->route[i].kind == K_HULK ? 3 : v->route[i].danger;
    }
}

static void board(App *a, int kind, int danger, int lock, uint32_t now)
{
    ShipPlan const p = { .seed = roll(&a->v, 0x0FFFFFFF) + 1, .kind = (uint8_t)kind, .danger = (uint8_t)danger, .lock = (uint8_t)lock,
                         .hp = a->v.hp, .hp_max = a->v.hp_max, .gear = a->v.gear, .wreck = a->v.ship, .no_guide = a->no_guide };
    game_new(&a->g, &p);
    a->has_game = 1;
    a->dirty = 1;
    a->flash = EV_NONE;
    a->warned = 0;
    a->move_ms = a->end_ms = a->danger_ms = 0;
    memset(a->fx, 0, sizeof a->fx);
    memset(a->told_here, 0, sizeof a->told_here);
    memset(a->first_here, 0, sizeof a->first_here);
    a->tip = 0;
    a->msg = a->v.ship == 0 ? "Steal the drive core. Get out alive." : NULL;
    a->msg_ms = now;
    go(a, SCR_PLAY);
}

static void set_out(App *a, uint32_t now, uint32_t entropy)
{
    a->v = (Voyage){ .rng = entropy * 2654435761U | 1U, .hp = 3, .hp_max = 3 };
    board(a, K_FREIGHTER, 1, L_CARD, now);
}

static void turn(App *a, Action act, uint32_t now, Events *ev)
{
    uint8_t bars[4];
    unsigned const from = ev->n;
    int const before = game_tracker(&a->g, bars);
    a->was.px = a->g.px;
    a->was.py = a->g.py;
    a->was.room = a->g.room;
    for (int i = 0; i < C_KINDS; i++) { a->was.cx[i] = a->g.c[i].x; a->was.cy[i] = a->g.c[i].y; }
    bool const passed = game_do(&a->g, act, ev);

    if (passed) a->move_ms = now;
    enum { TIP_MS = 1500 };
    bool const unread = a->tip && a->msg && !ev->msg && now - a->msg_ms < TIP_MS && a->was.room == a->g.room;
    if (!unread) {
        a->msg = ev->msg;
        a->msg_ms = now;
        a->tip = a->tip_x = a->tip_y = 0;
    }
    for (unsigned i = from; i < ev->n; i++) {
        uint8_t const e = ev->e[i].type;
        if (e == EV_NOTICE || e == EV_WINDUP || e == EV_HIT) a->danger_ms = now;
    }
    take(a, ev, from, now);
    if (passed && a->g.outcome == G_PLAY) {
        int const after = game_tracker(&a->g, bars);
        if (after > before && ev->n < EVENTS_MAX) {     /* closer: hear it at once */
            ev->e[ev->n++] = (Event){ .type = EV_PING, .a = (uint8_t)after };
            a->ping_ms = now;
        }
    }
    if (a->g.outcome == G_PLAY && !a->msg) {
        a->msg = hint(a);
        if (a->msg) a->dirty = a->tip = 1;
    }
    for (unsigned i = from; i < ev->n; i++) if (ev->e[i].type == EV_TERMINAL) { a->msg = NULL; go(a, SCR_CONSOLE); }
    if (a->g.outcome != G_PLAY) {
        bool const won = a->g.outcome == G_WON, last = a->v.ship >= SHIPS - 1;
        a->end_ms = now;
        a->has_game = won && !last ? 2 : 0;
        if (won) {
            a->v.hp = a->g.hp;
            a->v.salvage = (uint16_t)(a->v.salvage + a->g.salvage);
            if (!last) restock(&a->v);
        }
        a->runs = (uint16_t)(a->runs + (!won || last));
        a->wins = (uint16_t)(a->wins + (won && last));
        a->dirty = 1;
        go(a, SCR_END);
    } else if (passed) {
        a->dirty = 1;
    }
}

static void choose(App *a, uint32_t now, uint32_t entropy, Events *ev)
{
    MenuLine m[MENU_MAX];
    int const n = app_menu(a, m), c = a->cursor;
    if (c >= n || !m[c].on) return;
    switch (a->screen) {
        case SCR_TITLE:
            if (c == 0) go(a, a->has_game == 2 ? SCR_SHOP : SCR_PLAY);
            else if (c == 1) { if (a->has_game) go(a, SCR_CONFIRM); else set_out(a, now, entropy); }
            else if (c == 2) go(a, SCR_HELP);
            else go(a, SCR_SETTINGS);
            break;
        case SCR_SETTINGS:
            if (c == 0) a->sound = !a->sound;
            else if (c == 1) a->vibrate = !a->vibrate;
            else if (c == 2) a->contrast = !a->contrast;
            else if (c == 3) a->calm = !a->calm;
            else if (c == 4) { a->no_guide = !a->no_guide; a->asked = 1; if (!a->no_guide) game_guided(&a->g); }
            else if (c == 5 && a->has_sense) { a->sense_off = !a->sense_off; a->sweep = 0; game_lean(&a->g, 0); }
            else { memset(a->told, 0, sizeof a->told); memset(a->told_here, 0, sizeof a->told_here); memset(a->first_here, 0, sizeof a->first_here); a->cursor = 0; }
            a->dirty = 1;
            break;
        case SCR_CONFIRM:
            if (a->asking) {                            /* then on to the ship that was chosen */
                uint8_t const ship = (uint8_t)(a->asking - 1);
                a->no_guide = c == 1;
                a->asked = 1;
                go(a, SCR_ROUTE);
                a->cursor = ship;
                choose(a, now, entropy, ev);
                break;
            }
            if (c == 0) go(a, SCR_TITLE); else set_out(a, now, entropy); break;
        case SCR_CONSOLE:
            if (c == 3) { go(a, SCR_PLAY); break; }
            a->order = (uint8_t)(c == 0 ? A_LURE : c == 1 ? A_BOLT : A_BREACH);
            a->target = a->g.room;
            go(a, SCR_TARGET);
            break;
        case SCR_SHOP:
            if (c < 3) {
                int const u = a->v.offer[c];
                a->v.salvage = (uint16_t)(a->v.salvage - app_price(u));
                a->v.gear |= (uint16_t)(1U << u);
                a->v.offer[c] = NO_GEAR;
                if (u == U_PLATING) { a->v.hp_max++; a->v.hp++; }
            } else if (c == 3) {
                a->v.salvage = (uint16_t)(a->v.salvage - HEAL_PRICE);
                a->v.hp++;
            } else {
                go(a, SCR_ROUTE);
                break;
            }
            if (ev->n < EVENTS_MAX) ev->e[ev->n++] = (Event){ .type = EV_USE };
            a->dirty = 1;
            break;
        case SCR_ROUTE: {
            if (!a->asked && a->v.ship == 0) { go(a, SCR_CONFIRM); a->asking = (uint8_t)(1 + c); break; }
            int const k = a->v.route[c].kind, d = a->v.route[c].danger, l = a->v.route[c].lock;
            a->v.ship++;
            board(a, k, d, l, now);
            break;
        }
        case SCR_PACK:
            if (c == 0) {
                game_lamp(&a->g);
                a->dirty = 1;
                if (ev->n < EVENTS_MAX) ev->e[ev->n++] = (Event){ .type = EV_LAMP, .a = !a->g.lamp_off };
                go(a, SCR_PLAY);
            } else if (c <= a->g.slots) {
                int const slot = c - 1;
                if (a->g.pack[slot] == IT_NOISE || a->g.pack[slot] == IT_MINE) { a->aim_slot = (uint8_t)slot; go(a, SCR_AIM); break; }
                go(a, SCR_PLAY);
                turn(a, (Action){ A_USE, 0, (uint8_t)slot }, now, ev);
            } else if (c == a->g.slots + 1) {
                a->aim_slot = PACK;
                go(a, SCR_AIM);
            } else if (c == a->g.slots + 2) {
                go(a, SCR_MAP);
            } else {
                a->dirty = 1;
                go(a, SCR_TITLE);
            }
            break;
        case SCR_END:
            if (a->has_game == 2) go(a, SCR_SHOP);
            else if (c == 0) set_out(a, now, entropy);
            else go(a, SCR_TITLE);
            break;
        default: break;
    }
}

void app_press(App *a, Button b, uint32_t now, uint32_t entropy, Events *ev)
{
    if (a->screen == SCR_END && a->end_ms && now - a->end_ms < END_SCENE_MS) return;
    a->press_ms = now;
    a->going = 0;
    if (a->screen == SCR_PLAY) {
        /* Something just happened: a press already on its way is not an answer to it. */
        if (a->danger_ms && now - a->danger_ms < STARTLE_MS) return;
        int const x = a->g.px + DX[b & 3], y = a->g.py + DY[b & 3];
        if (b <= B_LEFT && a->warned != b + 1 && !a->g.hidden && walkable(a->g.tile[y][x]) && marked(&a->g, x, y)) {
            a->warned = (uint8_t)(b + 1);
            a->tip = 0;
            a->msg = game_hazard(&a->g, x, y) == 2 ? "That will hurt! Sure?" : "It will strike there! Sure?";
            a->msg_ms = now;
            return;
        }
        a->warned = 0;
        if (b <= B_LEFT) turn(a, (Action){ A_MOVE, (uint8_t)b, 0 }, now, ev);
        else if (b == B_BLUE) turn(a, (Action){ A_ACT, 0, 0 }, now, ev);
        else {
            a->msg = NULL;                                      /* the pack explains itself */
            a->tip = 0;
            go(a, SCR_PACK);
        }
        return;
    }
    if (ev->n < EVENTS_MAX) ev->e[ev->n++] = (Event){ .type = EV_MENU, .a = (uint8_t)b };
    if (a->screen == SCR_AIM) {
        if (b <= B_LEFT) {
            go(a, SCR_PLAY);
            turn(a, a->aim_slot == PACK ? (Action){ A_SHOOT, (uint8_t)b, 0 } : (Action){ A_USE, (uint8_t)b, a->aim_slot },
                 now, ev);
        } else if (b == B_RED) {
            go(a, SCR_PACK);
        }
        return;
    }
    if (a->screen == SCR_HELP || a->screen == SCR_MAP) {
        if (b == B_BLUE || b == B_RED) go(a, a->screen == SCR_HELP ? SCR_TITLE : SCR_PLAY);
        return;
    }
    if (a->screen == SCR_TARGET) {
        if (b <= B_LEFT) {                  /* the next room that way, a step aside if there is none straight on */
            for (int far = 1; far < GRID; far++) {
                for (int side = 0; side < 3; side++) {
                    int const s = side == 2 ? -1 : side;
                    int const x = a->target % GRID + DX[b] * far + (DY[b] ? s : 0), y = a->target / GRID + DY[b] * far + (DX[b] ? s : 0);
                    if (x < 0 || y < 0 || x >= GRID || y >= GRID || !a->g.room_kind[y * GRID + x]) continue;
                    a->target = (uint8_t)(y * GRID + x);
                    return;
                }
            }
        } else if (b == B_BLUE) {
            go(a, SCR_PLAY);
            turn(a, (Action){ a->order, 0, a->target }, now, ev);
        } else {
            go(a, SCR_CONSOLE);
        }
        return;
    }
    if (a->screen == SCR_ROUTE && (b == B_LEFT || b == B_RIGHT)) { a->cursor = b == B_RIGHT; return; }
    if (b == B_UP || b == B_DOWN) {
        MenuLine m[MENU_MAX];
        int const n = app_menu(a, m), step = b == B_DOWN ? 1 : n - 1;
        for (int k = 0, c = a->cursor; k < n; k++) {
            c = (c + step) % n;
            if (m[c].on) { a->cursor = (uint8_t)c; break; }
        }
    } else if (b == B_BLUE) {
        choose(a, now, entropy, ev);
    } else if (b == B_RED) {
        if (a->screen == SCR_PACK || a->screen == SCR_CONSOLE) go(a, SCR_PLAY);
        else if (a->screen == SCR_ROUTE) go(a, SCR_SHOP);
        else if (a->screen == SCR_END && a->has_game == 2) go(a, SCR_SHOP);
        else if (a->screen != SCR_TITLE) go(a, SCR_TITLE);
    }
}

void app_hold(App *a, int x, int y, uint32_t now)
{
    static const char *const CREATURE[C_KINDS] = { "The stalker. Hunts by sight.", "The crawler. Uses the vents.",
                                                   "A sleeper. Keep quiet.", "A shade. Keep your light on it.",
                                                   "The listener. Blind. Stand still.", "The mimic. It was a crate." };
    int const tx = (x - ROOM_LEFT) / TILE_PX, ty = (y - ROOM_TOP) / TILE_PX;
    if (a->screen != SCR_PLAY || x < ROOM_LEFT || y < ROOM_TOP || tx >= ROOM || ty >= ROOM) return;
    int const wx = room_x(a->g.room) + tx, wy = room_y(a->g.room) + ty;
    a->going = 0;
    a->tip = 0;
    a->msg = a->g.flag[wy][wx] & F_SEEN ? tile_name(a->g.tile[wy][wx]) : "Too dark to tell.";
    if (game_mimic_at(&a->g, wx, wy) && a->g.flag[wy][wx] & F_SEEN) { a->msg = tile_name(T_CRATE); a->msg_ms = now; return; }
    for (int i = 0; i < C_KINDS; i++)
        if (a->g.c[i].x == wx && a->g.c[i].y == wy && game_visible(&a->g, &a->g.c[i])) a->msg = CREATURE[i];
    a->msg_ms = now;
}

/* The way a tap on the player's surroundings points. */
static Button towards(const Game *g, int wx, int wy)
{
    int const dx = wx - g->px, dy = wy - g->py;
    return (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? dx > 0 ? B_RIGHT : B_LEFT : dy > 0 ? B_DOWN : B_UP;
}

/* From the door you stand in to the first tile of the next room. False where that wants a decision of your own. */
static bool out_of_door(App *a, bool sure)
{
    const Game *g = &a->g;
    int const x = g->px - room_x(g->room), y = g->py - room_y(g->room), d = x == 0 ? DIR_W : x == ROOM - 1 ? DIR_E : y == 0 ? DIR_N : y == ROOM - 1 ? DIR_S : -1;
    if (d < 0 || !is_door(g->tile[g->py][g->px])) return false;
    int const nx = g->px + DX[d], ny = g->py + DY[d];
    if (!sure && (!walkable(g->tile[ny][nx]) || g->breach[room_of(nx, ny)])) return false;      /* no push and no airless room by surprise */
    a->going = 1;
    a->go_x = (uint8_t)nx;
    a->go_y = (uint8_t)ny;
    a->go_use = a->go_out = 0;
    return true;
}

/* One tap: go there, or go and face it. On a door: go through it. A tap on what you already face uses it. */
static void tap_tile(App *a, int wx, int wy, uint32_t now, uint32_t entropy, Events *ev)
{
    const Game *g = &a->g;
    int const fx = g->px + DX[g->dir], fy = g->py + DY[g->dir], t = game_mimic_at(g, wx, wy) ? T_CRATE : g->tile[wy][wx];
    bool const next = (wx == g->px) != (wy == g->py) && wx - g->px < 2 && g->px - wx < 2 && wy - g->py < 2 && g->py - wy < 2;
    bool const push = t == T_BOX || t == T_BARREL || t == T_WEIGHT_BOX || t == T_WEIGHT_BARREL;
    bool const door = t == T_DOOR_SHUT || t == T_DOOR_BOLTED || t == T_DOOR_OPEN || t == T_DOOR_BROKEN;

    if (a->going) { a->going = 0; if (wx == a->go_x && wy == a->go_y) return; }     /* a second tap on the way: stop */
    if (g->hidden) { app_press(a, wx == g->px && wy == g->py ? B_BLUE : towards(g, wx, wy), now, entropy, ev); return; }
    if (wx == g->px && wy == g->py && out_of_door(a, true)) {                       /* in the doorway: on, whatever is behind you */
        int const x = a->go_x, y = a->go_y;
        app_press(a, towards(g, x, y), now, entropy, ev);
        return;
    }
    if (wx == g->px && wy == g->py) { app_press(a, B_BLUE, now, entropy, ev); return; }
    if (next && door) {
        app_press(a, towards(g, wx, wy), now, entropy, ev);
        if (g->px == wx && g->py == wy && app_repeat_ok(a) && out_of_door(a, false)) a->go_ms = now ? now : 1;
        return;
    }
    if (next && (walkable(t) || door || push)) { app_press(a, towards(g, wx, wy), now, entropy, ev); return; }
    if (next) {
        if (wx == fx && wy == fy) app_press(a, B_BLUE, now, entropy, ev);
        else app_press(a, towards(g, wx, wy), now, entropy, ev);            /* turning is free, and shows what it would hit */
        return;
    }
    if (!(g->flag[wy][wx] & F_SEEN) || t == T_WALL || t == T_VOID) return;
    a->going = 1;
    a->go_x = (uint8_t)wx;
    a->go_y = (uint8_t)wy;
    a->go_use = !(walkable(t) || door);
    a->go_out = door;
    a->go_ms = 0;
}

/* The next step of a tapped walk. It ends by itself when anything stirs. */
static void walk_on(App *a, uint32_t now, Events *ev)
{
    enum { STEP_MS = 150 };
    const Game *g = &a->g;
    int const x = a->go_x, y = a->go_y, how = P_KNOWN | P_SHUT | P_CAREFUL;
    if (a->screen != SCR_PLAY || (a->go_ms && !app_repeat_ok(a))) { a->going = 0; return; }
    if (now - a->go_ms < STEP_MS) return;
    const uint16_t *d = path_to(g, x, y, how);
    int best = FAR, dir = -1;
    for (int k = 0; k < 4; k++) {
        int const nx = g->px + DX[k], ny = g->py + DY[k];
        if (nx == x && ny == y) { best = 0; dir = k; break; }
        if (step_cost(g, nx, ny, how) && AT(d, nx, ny) < best) { best = AT(d, nx, ny); dir = k; }
    }
    if (dir >= 0 && marked(g, g->px + DX[dir], g->py + DY[dir])) { a->going = 0; a->msg = "Dangerous. You stop."; a->tip = 0; a->msg_ms = now; return; }
    if (dir < 0 || best == FAR) {
        a->going = 0;
        a->tip = 0;
        a->msg = "No way there.";
        a->msg_ms = now;
        return;
    }
    int const turn_was = g->turn;
    bool const out = a->go_out;
    app_press(a, (Button)dir, now, 1, ev);
    a->going = 1;                           /* a press ends a walk; this one is the walk */
    a->go_ms = now ? now : 1;
    if (out && g->px == x && g->py == y && app_repeat_ok(a) && out_of_door(a, false)) return;
    if ((g->px == x && g->py == y) || (best == 0 && a->go_use) || g->turn == turn_was || ev->msg) a->going = 0;
}

void app_touch(App *a, int x, int y, int line, uint32_t now, uint32_t entropy, Events *ev)
{
    if (a->screen == SCR_PLAY) {
        if (line == HIT_ACTION) { app_press(a, B_BLUE, now, entropy, ev); return; }
        if (line == HIT_STATUS) { app_press(a, B_RED, now, entropy, ev); return; }
    } else if (line == HIT_BACK) {
        app_press(a, B_RED, now, entropy, ev);
        return;
    }
    if (a->screen == SCR_PLAY || a->screen == SCR_AIM) {
        if (x < ROOM_LEFT || y < ROOM_TOP) return;
        int const tx = (x - ROOM_LEFT) / TILE_PX, ty = (y - ROOM_TOP) / TILE_PX;
        if (tx >= ROOM || ty >= ROOM) return;
        int const wx = room_x(a->g.room) + tx, wy = room_y(a->g.room) + ty;
        if (a->screen == SCR_PLAY) tap_tile(a, wx, wy, now, entropy, ev);
        else if (wx != a->g.px || wy != a->g.py) app_press(a, towards(&a->g, wx, wy), now, entropy, ev);
        return;
    }
    if (a->screen == SCR_TARGET) {
        if (line < 0 || line >= ROOMS || !a->g.room_kind[line]) return;
        if (a->target == line) app_press(a, B_BLUE, now, entropy, ev);      /* once to look, once more to do it */
        else a->target = (uint8_t)line;
        return;
    }
    if (a->screen == SCR_HELP || a->screen == SCR_MAP) { app_press(a, B_RED, now, entropy, ev); return; }
    MenuLine m[MENU_MAX];
    if (line < 0 || line >= app_menu(a, m) || !m[line].on) return;
    if (a->screen == SCR_END && a->end_ms && now - a->end_ms < END_SCENE_MS) return;
    bool const twice = a->screen == SCR_SHOP || a->screen == SCR_ROUTE || a->screen == SCR_CONFIRM;
    if (twice && a->cursor != line) { a->cursor = (uint8_t)line; return; }  /* spending and leaving want a second tap */
    a->cursor = (uint8_t)line;
    app_press(a, B_BLUE, now, entropy, ev);
}

void app_tick(App *a, uint32_t now, Events *ev)
{
    if (a->going) walk_on(a, now, ev);
    static const uint16_t EVERY[4] = { 0, 2200, 1200, 600 };
    uint8_t bars[4];
    if (a->screen != SCR_PLAY || now - a->press_ms > PING_IDLE_MS) return;
    int n = game_tracker(&a->g, bars);
    if (n && a->sweep) n = a->sweep;            /* turning on the spot: it answers to where you face */
    if (n && now - a->ping_ms >= EVERY[n] && ev->n < EVENTS_MAX) {
        ev->e[ev->n++] = (Event){ .type = EV_PING, .a = (uint8_t)n };
        a->ping_ms = now;
    }
}

enum { TOLD_AT = 10, HEAD = TOLD_AT + (TIPS + 3) / 4, HEAD_5 = 18 };         /* HEAD_5: saves from before tips were counted */

static uint8_t head_sum(const uint8_t *b, int head)
{
    uint8_t x = 0x5A;
    for (int i = 0; i < head; i++) x = (uint8_t)(x * 31 + b[i]);
    return x;
}

enum { VOYAGE = 26 };
static void voyage_bytes(Voyage *v, uint8_t *b, bool write)
{
    uint8_t *const one[] = { &v->ship, &v->hp, &v->hp_max, &v->offer[0], &v->offer[1], &v->offer[2],
        &v->route[0].kind, &v->route[0].danger, &v->route[0].lock, &v->route[0].loot,
        &v->route[1].kind, &v->route[1].danger, &v->route[1].lock, &v->route[1].loot };
    if (write) {
        for (int i = 0; i < 4; i++) b[i] = (uint8_t)(v->rng >> 8 * i);
        b[4] = (uint8_t)v->gear; b[5] = (uint8_t)(v->gear >> 8); b[6] = (uint8_t)v->salvage; b[7] = (uint8_t)(v->salvage >> 8);
    } else {
        v->rng = b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
        v->gear = (uint16_t)(b[4] | b[5] << 8);
        v->salvage = (uint16_t)(b[6] | b[7] << 8);
    }
    for (int i = 0; i < 14; i++) { if (write) b[8 + i] = *one[i]; else *one[i] = b[8 + i]; }
    if (write) {
        uint32_t h = 2166136261U;
        for (int i = 0; i < 22; i++) h = (h ^ b[i]) * 16777619U;
        for (int i = 0; i < 4; i++) b[22 + i] = (uint8_t)(h >> 8 * i);
    }
}
static bool voyage_ok(const Voyage *v, const uint8_t *b)
{
    uint32_t h = 2166136261U;
    for (int i = 0; i < 22; i++) h = (h ^ b[i]) * 16777619U;
    for (int i = 0; i < 4; i++) if (b[22 + i] != (uint8_t)(h >> 8 * i)) return false;
    for (int i = 0; i < 3; i++) if (v->offer[i] != NO_GEAR && v->offer[i] >= U_COUNT) return false;
    for (int i = 0; i < 2; i++) if (v->route[i].kind >= K_COUNT || v->route[i].lock >= L_COUNT || v->route[i].danger > 3) return false;
    return v->rng && v->ship < SHIPS && v->hp && v->hp <= v->hp_max && v->hp_max <= 4;
}

void app_sense(App *a, const Sense *s, uint32_t now, Events *ev)
{
    enum { LEAN = 200, KNOCK = 450, KNOCK_REST = 1500, SWEEP_TURN = 200, SWEEP_MS = 2500 };
    if (!a->has_sense) {
        a->has_sense = 1;
        a->tilt_x = s->tilt_x * 256;
        a->tilt_y = s->tilt_y * 256;
        a->yaw0 = s->yaw;
    }
    /* However you hold it is level: only a change from that, for a moment, is a lean. */
    int const dx = s->tilt_x - a->tilt_x / 256, dy = s->tilt_y - a->tilt_y / 256;
    a->tilt_x += dx * 4;
    a->tilt_y += dy * 4;
    a->yaw = s->yaw;
    a->lean_x = a->sense_off ? 0 : (int16_t)(dx < -999 ? -999 : dx > 999 ? 999 : dx);
    a->lean_y = a->sense_off ? 0 : (int16_t)(dy < -999 ? -999 : dy > 999 ? 999 : dy);
    if (a->sense_off || a->screen != SCR_PLAY || a->g.outcome != G_PLAY) { a->sweep = 0; a->yaw0 = s->yaw; return; }

    int const ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    game_lean(&a->g, ax < LEAN && ay < LEAN ? 0 : 1 + (ax > ay ? dx > 0 ? DIR_E : DIR_W : dy > 0 ? DIR_S : DIR_N));

    if (a->g.hidden && s->shake > KNOCK && now - a->knock_ms > KNOCK_REST) {
        a->knock_ms = now;
        game_knock(&a->g, ev);
        if (ev->msg) { a->msg = ev->msg; a->msg_ms = now; a->tip = 0; }
        a->dirty = 1;
    }

    /* Turn yourself round: the way the top of the screen points is the way you listen. */
    int32_t const turned = s->yaw - a->yaw0;
    if (turned > SWEEP_TURN || turned < -SWEEP_TURN) { a->yaw0 = s->yaw; a->sweep_ms = now; a->press_ms = now; }
    a->sweep = 0;
    if (!a->sweep_ms || now - a->sweep_ms > SWEEP_MS) return;
    int best = 0x7FFFFFFF, bx = 0, by = 0;
    for (int i = 0; i < C_KINDS; i++) {
        const Creature *c = &a->g.c[i];
        int const x = c->x - a->g.px, y = c->y - a->g.py;
        if (c->on && c->moved && x * x + y * y < best) { best = x * x + y * y; bx = x; by = y; }
    }
    if (!best || best == 0x7FFFFFFF) return;
    /* The cosine between the two, without a maths library: heading in eighths of a turn is plenty. */
    static const int16_t COS[8] = { 100, 71, 0, -71, -100, -71, 0, 71 };
    int const eighth = (int)(((s->yaw % 3600 + 3600 + 225) / 450) % 8);
    int const hx = COS[(eighth + 6) & 7], hy = -COS[eighth];         /* right, and down the screen */
    int const dot = bx * hx + by * hy;
    a->sweep = dot > 0 && (long)dot * dot * 100 > 75L * 10000 * best ? 3 : dot > 0 ? 2 : 1;
}

size_t app_save(const App *a, uint8_t *b)
{
    uint8_t const h[TOLD_AT] = { 'A', 6, a->sound, a->vibrate,
        (uint8_t)(a->contrast | a->calm << 1 | a->sense_off << 2 | a->no_guide << 3 | a->asked << 4), a->has_game,
        (uint8_t)a->wins, (uint8_t)(a->wins >> 8), (uint8_t)a->runs, (uint8_t)(a->runs >> 8) };
    size_t n = HEAD + 1;
    memset(b, 0, HEAD);
    memcpy(b, h, TOLD_AT);
    for (int i = 0; i < TIPS; i++) b[TOLD_AT + i / 4] |= (uint8_t)((a->told[i] & 3) << i % 4 * 2);
    b[HEAD] = head_sum(b, HEAD);
    if (a->has_game) { Voyage v = a->v; voyage_bytes(&v, b + n, true); n += VOYAGE; }
    if (a->has_game == 1) n += game_save(&a->g, b + n);
    return n;
}

bool app_load(App *a, const uint8_t *b, size_t n)
{
    static Game in;
    if (n < HEAD_5 + 1 || b[0] != 'A' || (b[1] != 5 && b[1] != 6)) return false;
    int const head = b[1] == 5 ? HEAD_5 : HEAD;
    if (n < (size_t)head + 1 || b[head] != head_sum(b, head)) return false;
    Voyage v = { 0 };
    size_t const at = (size_t)head + 1, plays = at + VOYAGE;
    if (b[5] > 2 || (b[5] ? n < plays : n != at)) return false;
    if (b[5]) {
        voyage_bytes(&v, (uint8_t *)b + at, false);
        if (!voyage_ok(&v, b + at)) return false;
    }
    if (b[5] == 2 && n != plays) return false;
    if (b[5] == 1 && (!game_load(&in, b + plays, n - plays) || in.outcome != G_PLAY)) return false;
    if (b[5] == 1) a->g = in;
    if (b[5]) a->v = v;
    a->sound = b[2] != 0;
    a->vibrate = b[3] != 0;
    a->contrast = b[4] & 1;
    a->calm = b[4] >> 1 & 1;
    a->sense_off = b[4] >> 2 & 1;
    a->has_game = b[5];
    a->wins = (uint16_t)(b[6] | b[7] << 8);
    a->runs = (uint16_t)(b[8] | b[9] << 8);
    a->no_guide = b[4] >> 3 & 1;
    a->asked = b[4] >> 4 & 1;
    for (int i = 0; i < TIPS; i++)                              /* the old format had a bit for each */
        a->told[i] = b[1] == 5 ? b[TOLD_AT + i / 8] >> i % 8 & 1 : b[TOLD_AT + i / 4] >> i % 4 * 2 & 3;
    memset(a->told_here, 0, sizeof a->told_here);
    memset(a->first_here, 0, sizeof a->first_here);
    go(a, SCR_TITLE);
    return true;
}
