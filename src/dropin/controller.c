/* The controller layer (round 2, item 9): modern pads (XInput) as the game's two joysticks.
 *
 * The game reads two joysticks through Windows' joystick messages (joySetCapture in
 * joystick_start 0x41A7E0; joystick1_message and joystick2_message store them only while
 * their "captured" bytes, 0x44B9C8 and 0x44B9C9, are set): X and Y, 0..65535, at 0x44B9CA
 * and 0x44B9CC (joystick 2: 0x44B9D0 and 0x44B9D2), buttons at 0x44B9D6 (0x44B9D7). Each
 * tick, run_screen_frame calls joystick_to_keys (0x41A950, at 0x428D1D), which turns them
 * into key-table entries 0x73-0x7E (joystick 1: buttons 0x73/0x74, axes 0x77-0x7A;
 * joystick 2: 0x75/0x76, 0x7B-0x7E) and inverted analogue values (0x4546D0...) that the
 * steering reads proportionally (0x41AA64, 0x41AAE8), using the calibration at 0x44B9E4
 * (max, centre, min per axis, 6 bytes each; axes 0-1 joystick 1, 2-3 joystick 2). Each
 * player picks Keys, JS1, JS2 or pedals in the game's controls menu (0x44B010, 0x44B028).
 *
 * The pads: XInput's four slots are read (connected ones every tick, an empty one now and
 * then, as XInputGetState is slow on an empty slot on Windows). A pad becomes JS1 when it's
 * first used, the next one used becomes JS2, as "press a button to join": an idle device
 * (Steam's own pad, the Steam Deck's controls) never takes a joystick, and a slot that only
 * mirrors JS1's pad (the same pad seen twice) doesn't become JS2. While any XInput pad is
 * connected the game's own joystick messages are switched off (both captured bytes 0), so
 * the same pad can't also drive a joystick through Windows (under Proton the pad was both
 * JS1, through XInput, and JS2, through Windows' messages: 2026-11-15); with none, Windows'
 * own joysticks (a pad without XInput, such as an 8BitDo in D-input mode) are read each tick
 * and driven the same way (drive_windows_joysticks), and without XInput at all (Windows
 * 95-ME) they work as in 1996. Each tick, just before joystick_to_keys, each pad's state goes
 * into its joystick's variables: left stick X (or the D-pad's left and right) steers
 * (deadzone, sensitivity and a response curve), the triggers (or stick Y) are the pedals, A
 * and B are buttons 1 and 2, the calibration matches, and with analogue=1 the per-axis
 * analogue flags (0x44B9D8) are set once the pad has shown it's analogue (a stick or trigger
 * held part of the way; a pad with only a D-pad and digital triggers never does, so it
 * steers as the keyboard does). A joystick without a pad reads as centred. In a race, any pad's Start is Break (key-table index 0x72: pause, and
 * again to carry on) and Back is Esc (0x01: end the race), as race_keys_tick (0x414240)
 * reads them through the key hotspots; each is set while the button is held and cleared on
 * release, so a key held on the keyboard is left alone. The game's code is unchanged: only what it's given.
 *
 * Vibration, read only, for each player's vehicle in a race (+0x30: 1 player one, 2 player
 * two), on the pad of the joystick in that player's controls (JS1 or pedals: JS1; JS2:
 * JS2; keys: none), looked at the same moment each tick:
 * - [controller] vibration=1: when its damage points (+0x38D: only impacts over 1,499 add
 *   any, and only with the game's damage option on; -1 when wrecked) have gone up, a
 *   buzz of both motors at vibration_intensity for 0.2 s (0.45 s for the wreck);
 * - nitro_rumble=1: while its exhaust flames show (+0x34D: the boost, boost_ticks +0x342,
 *   then up to 16 steps dying away), a steady rumble at half that (the low-frequency
 *   motor; the high one at a quarter).
 * Each motor runs at the stronger of the two. A timer (every 50 ms) applies the end of a
 * buzz, repeats a running command every 0.5 s and turns the motors off once the race's
 * ticks stop advancing or it's paused (race_paused 0x44B744: Break; the tick count carries
 * on), on Alt-Tab and at the end of the race. Under Wine and Proton each command lasts
 * 1 s (winebus cutoff_time_ms) and Wine's XInputSetState drops one equal to the last
 * (xinput1_3 HID_set_state), so each repeat changes a motor by one step in 65,535. */
#include "brrfix.h"
#include <mmsystem.h>
#include <string.h>
#include <stdlib.h>

#define JOY_CAPTURED  ((volatile uint8_t *)G_joystick1_captured)   /* [j]: joystick j+1's messages are stored */
#define JOY_X(j)      ((volatile uint16_t *)(G_joystick1_x + 6 * (j)))
#define JOY_Y(j)      ((volatile uint16_t *)(G_joystick1_y + 6 * (j)))
#define JOY_BUTTONS   ((volatile uint8_t *)G_joystick1_buttons)   /* [j] */
#define JOY_CALIBRATE ((volatile uint16_t *)G_joystick_calibration)  /* axis n: [3n] max, [3n+1] centre, [3n+2] min */
#define JOY_ANALOGUE  ((volatile uint8_t *)G_joystick_analogue)   /* per axis: use the position, not just on/off */
#define PLAYER_TYPE(p) (*(volatile uint8_t *)((p) ? G_controls_player2_type : G_controls_player1_type))  /* 0 keys, 1 JS1, 2 JS2, 3-4 pedals */
#define PLAYER_KEYS(p) ((volatile uint8_t *)((p) ? G_controls_player2 : G_controls_player1))  /* accelerate, brake, left, right, nitro, respot */
#define SCREEN        ((volatile uint16_t *)G_screen_current)  /* screen_current: 0x80 a race */
#define GAME_TYPE     (*(volatile int16_t *)G_game_type)  /* 0x20 split screen, 0x21 its player 2 choosing */
#define RACE_PAUSED   ((volatile int32_t *)G_race_paused)   /* race_paused: Break; the tick count goes on */
#define V_MODEL       0x26   /* short: -1 an unused slot */
#define V_STATE       0x30   /* short: 1 player one, 2 player two */
#define V_DAMAGE      0x38D  /* int: damage points; -1 at the wreck, then counting down */
#define V_FLAME       0x34D  /* byte: the exhaust flames, 1-0x20 boosting, then dying away; 0x80+ an empty puff */
#define BUZZ_MS       200
#define WRECK_MS      450
#define STALL_MS      100    /* no race tick for this long: the motors stop */
#define REFRESH_MS    500    /* Wine and Proton end each rumble after 1 s (winebus cutoff_time_ms) */
#define SLOTS         4
#define JOYSTICKS     2
#define PAD_UP        0x0001  /* the D-pad */
#define PAD_DOWN      0x0002
#define PAD_LEFT      0x0004
#define PAD_RIGHT     0x0008
#define PAD_START     0x0010
#define PAD_BACK      0x0020
#define KEY_BREAK     0x72   /* key-table index of Break: action 11, pause (race_add_keys) */
#define KEY_ESC       0x01   /* Esc: action 10, race_quit */

typedef struct {
    WORD buttons;
    BYTE left_trigger, right_trigger;
    SHORT left_x, left_y, right_x, right_y;
} pad_state;
typedef struct { DWORD packet; pad_state pad; } xinput_state;
typedef DWORD (WINAPI *xinput_get_state_fn)(DWORD, xinput_state *);
typedef struct { WORD left_motor, right_motor; } xinput_vibration;  /* low and high frequency */
typedef DWORD (WINAPI *xinput_set_state_fn)(DWORD, xinput_vibration *);

struct rumble {
    int64_t buzz_until;    /* QPC: the end of the damage buzz */
    int boosting;          /* a player of this joystick has nitro flames */
    WORD low, high;        /* what the pad was last told to do */
    int64_t last_send;     /* QPC */
    int nudge;             /* the last repeat was one step lower */
    DWORD result;          /* the pad's answer: 0 done, else not connected */
};

uint32_t brr_orig_joystick_to_keys = G_joystick_to_keys;
static void vibration_start(void);
static xinput_get_state_fn get_state;
static xinput_set_state_fn set_state;
static int simulated = -1;  /* tests: the simulated pad has been logged */
static int slot_connected[SLOTS], probe_slot, probe_wait, probed, mirror_logged[SLOTS];
static volatile int joystick_slot[JOYSTICKS] = {-1, -1};  /* each joystick's XInput slot (read by the timer) */
static uint8_t windows_captured[JOYSTICKS];  /* the game's own captured bytes, while switched off */
static int windows_off = -1;                 /* the game's own joysticks switched off (-1: not yet known) */
static UINT vibration_timer;
static CRITICAL_SECTION motor_lock;
static struct rumble rumble[JOYSTICKS];
static int64_t last_tick_time;               /* QPC: the last running race tick */
static int damage_known[2];                  /* per player: damage_seen is from the last tick */
static int32_t damage_seen[2], last_tick;
static int analogue_seen[JOYSTICKS];          /* each joystick's pad has moved part of the way */

void brr_controller_start(void)
{
    static const char *const libraries[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
    size_t i;
    if (!cfg.controller && !cfg.debug_pad_test)
        return;
    for (i = 0; i < sizeof libraries / sizeof libraries[0] && !get_state; i++) {
        HMODULE x = LoadLibraryA(libraries[i]);
        if (x) {
            get_state = (xinput_get_state_fn)GetProcAddress(x, "XInputGetState");
            set_state = (xinput_set_state_fn)GetProcAddress(x, "XInputSetState");
        }
    }
    vibration_start();
    brr_log("controller: %s (deadzone %d%%, sensitivity %d%%, curve %d, layout %s; vibration on damage %s at "
            "%d%%, nitro rumble %s at %d%%)",
            get_state ? "XInput found; pads drive the game's joysticks, JS1 the first used, JS2 the next"
                      : "no XInput here (Windows 9x?): off",
            cfg.pad_deadzone, cfg.pad_sensitivity, cfg.pad_curve, cfg.pad_triggers ? "triggers" : "stick",
            cfg.pad_vibration && set_state ? "on" : "off", cfg.pad_damage_strength,
            cfg.pad_nitro_rumble && set_state ? "on" : "off", cfg.pad_nitro_strength);
}

/* ---- vibration ---- */
static int64_t ms_from_now(int ms) { return brr_qpc() + brr_qpc_freq() * ms / 1000; }

/* Each joystick's motors from the state: the stronger of the damage buzz and the nitro
 * rumble, nothing once the race's ticks have stopped. Tells the pad when it changes, and
 * again every REFRESH_MS while it runs, one step different (Wine drops an equal command). */
static void apply_motors(void)
{
    int64_t now = brr_qpc();
    int running, j;
    EnterCriticalSection(&motor_lock);
    running = now - last_tick_time < brr_qpc_freq() * STALL_MS / 1000;
    for (j = 0; j < JOYSTICKS; j++) {
        struct rumble *r = &rumble[j];
        long low = 0, high = 0;
        int slot = joystick_slot[j], changed, due;
        xinput_vibration v;
        if (slot < 0)
            continue;
        if (running) {
            if (now < r->buzz_until)
                low = high = 65535L * cfg.pad_damage_strength / 100;
            if (r->boosting) {
                long level = 65535L * cfg.pad_nitro_strength / 100;
                if (level > low)
                    low = level;
                if (level / 2 > high)
                    high = level / 2;
            }
        }
        changed = (WORD)low != r->low || (WORD)high != r->high;
        due = (low || high) && now - r->last_send >= brr_qpc_freq() * REFRESH_MS / 1000;
        if (!changed && !due)
            continue;
        r->nudge = changed ? 0 : !r->nudge;
        v.left_motor = (WORD)(low && r->nudge ? low - 1 : low);
        v.right_motor = (WORD)(!low && high && r->nudge ? high - 1 : high);
        r->result = set_state((DWORD)slot, &v);
        r->low = (WORD)low;
        r->high = (WORD)high;
        r->last_send = now;
        if (changed)
            brr_log("controller: JS%d's pad (XInput slot %d): motors %ld%% (low frequency), %ld%% (high)%s", j + 1,
                    slot, low * 100 / 65535, high * 100 / 65535, r->result == 0 ? "" : "; not connected");
    }
    LeaveCriticalSection(&motor_lock);
}

static void CALLBACK vibration_tick(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR a, DWORD_PTR b)
{
    (void)id; (void)msg; (void)user; (void)a; (void)b;
    apply_motors();
}

static void vibration_start(void)
{
    if (!set_state || (!cfg.pad_vibration && !cfg.pad_nitro_rumble))
        return;
    InitializeCriticalSection(&motor_lock);
    vibration_timer = timeSetEvent(50, 10, vibration_tick, 0, TIME_PERIODIC);
}

/* A joystick's pad goes still (it's leaving the joystick, or the game is ending) */
static void motors_off(int j)
{
    xinput_vibration v;
    if (!vibration_timer || joystick_slot[j] < 0)
        return;
    EnterCriticalSection(&motor_lock);
    v.left_motor = v.right_motor = 0;
    set_state((DWORD)joystick_slot[j], &v);
    rumble[j].low = rumble[j].high = 0;
    rumble[j].boosting = 0;
    rumble[j].buzz_until = 0;
    LeaveCriticalSection(&motor_lock);
}

void brr_controller_stop(void)
{
    int j;
    if (vibration_timer) {
        timeKillEvent(vibration_timer);
        for (j = 0; j < JOYSTICKS; j++)
            motors_off(j);
        vibration_timer = 0;
    }
    if (windows_off == 1)  /* the game's own captures, so joystick_stop releases them */
        for (j = 0; j < JOYSTICKS; j++)
            JOY_CAPTURED[j] = windows_captured[j];
}

/* The joystick in player p's controls: JS1 (or pedals, which steer with JS1), JS2, or none */
static int player_joystick(int p)
{
    uint8_t type = PLAYER_TYPE(p);
    return type == 2 ? 1 : type == 1 || type == 3 || type == 4 ? 0 : -1;
}

/* Both players' damage and nitro this tick: a buzz on their pad when the damage has gone up */
static void check_vehicles(void)
{
    int32_t tick = *GAME_TICK_COUNT;
    int boosting[JOYSTICKS] = {0, 0}, seen[2] = {0, 0};
    int i, j;
    if (tick != last_tick) {
        last_tick = tick;
        if (*SCREEN == 0x80 && !*RACE_PAUSED) {  /* the race is running */
            EnterCriticalSection(&motor_lock);  /* 64-bit: shared with the timer's thread */
            last_tick_time = brr_qpc();
            LeaveCriticalSection(&motor_lock);
        }
    }
    for (i = 0; i < GAME_VEHICLE_COUNT && *SCREEN == 0x80; i++) {
        const uint8_t *v = (const uint8_t *)(GAME_VEHICLES + (uint32_t)i * GAME_VEHICLE_SIZE);
        int16_t state = *(const int16_t *)(v + V_STATE);
        int p = state - 1, joystick;
        int32_t damage;
        uint8_t flame;
        if (*(const int16_t *)(v + V_MODEL) < 0 || (state != 1 && state != 2) || seen[p])
            continue;
        seen[p] = 1;
        joystick = player_joystick(p);
        memcpy(&damage, v + V_DAMAGE, sizeof damage);
        /* as long as the flames show: the boost (boost_ticks +0x342), then up to 16 steps dying away */
        flame = v[V_FLAME];
        if (joystick >= 0 && cfg.pad_nitro_rumble && flame > 0 && flame < 0x80)
            boosting[joystick] = 1;
        /* up, or wrecked (-1); not the wreck's countdown, or a new race's reset to 0 */
        if (cfg.pad_vibration && joystick >= 0 && damage_known[p] && damage_seen[p] >= 0
            && (damage > damage_seen[p] || damage < 0)) {
            EnterCriticalSection(&motor_lock);
            rumble[joystick].buzz_until = ms_from_now(damage < 0 ? WRECK_MS : BUZZ_MS);
            LeaveCriticalSection(&motor_lock);
            brr_log("controller: vibration: player %d's damage %ld -> %ld%s (tick %ld; JS%d)", p + 1,
                    (long)damage_seen[p], (long)damage, damage < 0 ? ", wrecked" : "", (long)tick, joystick + 1);
        }
        damage_seen[p] = damage;
        damage_known[p] = 1;
    }
    for (i = 0; i < 2; i++)
        if (!seen[i])
            damage_known[i] = 0;
    for (j = 0; j < JOYSTICKS; j++)
        if (boosting[j] != rumble[j].boosting) {
            brr_log("controller: nitro flames %s on JS%d's pad (tick %ld)", boosting[j] ? "on: rumble" : "out", j + 1,
                    (long)tick);
            EnterCriticalSection(&motor_lock);
            rumble[j].boosting = boosting[j];
            LeaveCriticalSection(&motor_lock);
        }
    apply_motors();
}

/* ---- the pads ---- */
/* -1..1 with deadzone (scaled so movement starts smoothly), curve and sensitivity */
static float shape(float v, int deadzone, int curve, int sensitivity)
{
    float dz = (float)deadzone / 100.0f, a = v < 0 ? -v : v, out, power = (float)curve / 100.0f;
    if (a <= dz)
        return 0.0f;
    a = (a - dz) / (1.0f - dz);
    /* curve 100 = straight, 200 = squared (gentler near the centre); no maths library */
    out = a + (a * a - a) * (power - 1.0f);
    if (out < 0.0f) out = 0.0f;
    out *= (float)sensitivity / 100.0f;
    if (out > 1.0f) out = 1.0f;
    return v < 0 ? -out : out;
}

static uint16_t to_axis(float v)  /* -1..1 -> 0..65535, 32767 at the centre */
{
    long n = 32767L + (long)(v * 32767.0f);
    return (uint16_t)(n < 0 ? 0 : n > 65535 ? 65535 : n);
}

static int pad_in_use(const pad_state *p)
{
    return p->buttons || p->left_trigger > 30 || p->right_trigger > 30 || p->left_x > 16000 || p->left_x < -16000
        || p->left_y > 16000 || p->left_y < -16000;
}

static int close_to(int a, int b, int by) { return a - b <= by && b - a <= by; }

/* The same pad seen in two slots: the same buttons, triggers and sticks at the same moment */
static int mirrors(const pad_state *a, const pad_state *b)
{
    return a->buttons == b->buttons && close_to(a->left_trigger, b->left_trigger, 16)
        && close_to(a->right_trigger, b->right_trigger, 16) && close_to(a->left_x, b->left_x, 2048)
        && close_to(a->left_y, b->left_y, 2048) && close_to(a->right_x, b->right_x, 2048) && close_to(a->right_y, b->right_y, 2048);
}

/* The game's own joysticks off while any XInput pad is connected, back on without one */
static void windows_joysticks(int off)
{
    int j;
    if (windows_off == off)
        return;
    if (off) {
        for (j = 0; j < JOYSTICKS; j++) {
            windows_captured[j] = JOY_CAPTURED[j];
            JOY_CAPTURED[j] = 0;
        }
    } else if (windows_off == 1)
        for (j = 0; j < JOYSTICKS; j++)
            JOY_CAPTURED[j] = windows_captured[j];
    if (windows_off != -1 || off)
        brr_log("controller: the game's own joystick messages %s", off ? "off: XInput pads drive JS1 and JS2"
                                                                         : "back on: no XInput pad");
    windows_off = off;
}

/* Reads every connected slot into states (ok[slot] set), finds new and gone pads, and gives
 * JS1 and then JS2 to pads as they're first used */
static void read_pads(xinput_state states[SLOTS], int ok[SLOTS])
{
    int i, j, any = 0;
    if (--probe_wait <= 0) {  /* every slot at the start, then one empty slot every 18 ticks */
        probe_wait = 18;
        for (i = 0; i < SLOTS; i++) {
            probe_slot = (probe_slot + 1) % SLOTS;
            if (!slot_connected[probe_slot] && get_state((DWORD)probe_slot, &states[0]) == 0) {
                slot_connected[probe_slot] = 1;
                brr_log("controller: a pad in XInput slot %d", probe_slot);
            }
            if (probed)
                break;
        }
        probed = 1;
    }
    for (i = 0; i < SLOTS; i++) {
        ok[i] = 0;
        if (!slot_connected[i])
            continue;
        if (get_state((DWORD)i, &states[i]) != 0) {
            slot_connected[i] = 0;
            mirror_logged[i] = 0;
            brr_log("controller: the pad in XInput slot %d is gone", i);
            for (j = 0; j < JOYSTICKS; j++)
                if (joystick_slot[j] == i) {
                    joystick_slot[j] = -1;
                    brr_log("controller: JS%d has no pad", j + 1);
                }
            continue;
        }
        ok[i] = any = 1;
    }
    windows_joysticks(any);
    for (i = 0; i < SLOTS; i++) {
        if (!ok[i] || !pad_in_use(&states[i].pad) || joystick_slot[0] == i || joystick_slot[1] == i)
            continue;
        for (j = 0; j < JOYSTICKS && joystick_slot[j] >= 0; j++)
            ;
        if (j == JOYSTICKS)
            break;
        if (j == 1 && ok[joystick_slot[0]] && mirrors(&states[i].pad, &states[joystick_slot[0]].pad)) {
            if (!mirror_logged[i])
                brr_log("controller: XInput slot %d mirrors JS1's pad (slot %d): left out", i, joystick_slot[0]);
            mirror_logged[i] = 1;
            continue;
        }
        motors_off(j);
        joystick_slot[j] = i;
        analogue_seen[j] = 0;
        brr_log("controller: JS%d is the pad in XInput slot %d (first used)", j + 1, i);
    }
}

static int held_start;  /* a pad's Start is down in a race (tkl_pause_key keeps Break down for it) */

/* In a race, Start and Back on any pad (the buttons of every joystick's pad) are Break and Esc
 * in the game's key table */
static void race_buttons(WORD buttons)
{
    static int held_back;
    uint8_t *keys = *(uint8_t **)G_imp_KEY_pressed;  /* KEY.DLL's _KEY_pressed */
    int start, back;
    start = *SCREEN == 0x80 && (buttons & PAD_START);
    back = *SCREEN == 0x80 && (buttons & PAD_BACK);
    if (start || held_start)  /* the game clears Break when it pauses: held, it stays set */
        keys[KEY_BREAK] = (uint8_t)start;
    if (back || held_back)
        keys[KEY_ESC] = (uint8_t)back;
    if (start && !held_start)
        brr_log("controller: Start: Break (pause, or carry on) (tick %ld)", (long)*GAME_TICK_COUNT);
    if (back && !held_back)
        brr_log("controller: Back: Esc (end the race) (tick %ld)", (long)*GAME_TICK_COUNT);
    held_start = start;
    held_back = back;
    {
        static int32_t was_paused;
        if (*RACE_PAUSED != was_paused && *SCREEN == 0x80)
            brr_log("controller: the race is %s (tick %ld)", *RACE_PAUSED ? "paused" : "running again",
                    (long)*GAME_TICK_COUNT);
        was_paused = *RACE_PAUSED;
    }
}

/* Part of the way: a stick between a quarter and nine tenths over, a trigger between an
 * eighth and seven eighths pulled; a D-pad, or a digital trigger, is never seen there */
static int part_way(long v) { return (v > 8191 && v < 29491) || (v < -8191 && v > -29491); }
static int part_pulled(int t) { return t > 31 && t < 224; }

/* A pad's state into joystick j's variables. triggers: the pad's triggers are the pedals (an
 * XInput pad's, an 8BitDo's L2 and R2), with layout=triggers; else stick up and down */
static void drive_joystick(int j, const pad_state *pad, int triggers)
{
    float steer, pedal;
    int i;
    steer = shape((float)pad->left_x / 32767.0f, cfg.pad_deadzone, cfg.pad_curve, cfg.pad_sensitivity);
    /* the D-pad's left and right push the stick all the way: in the menus (which read its
     * left and right through the game's joystick keys, keys.c) and in races, where it steers
     * as the keyboard does (a pad without a stick: the director, 2026-11-24) */
    if (pad->buttons & PAD_LEFT)
        steer = -1.0f;
    else if (pad->buttons & PAD_RIGHT)
        steer = 1.0f;
    if (triggers)
        pedal = ((float)pad->left_trigger - (float)pad->right_trigger) / 255.0f;  /* up = accelerate */
    else
        pedal = -shape((float)pad->left_y / 32767.0f, cfg.pad_deadzone, 100, 100);
    /* menus: up and down are the stick's (or the D-pad's), whichever the layout, for the
     * joystick menu navigation (menunav.c), which reads them as the game's joystick keys */
    if (cfg.menu_navigation && *SCREEN != 0x80) {
        if (pad->buttons & PAD_UP)
            pedal = -1.0f;
        else if (pad->buttons & PAD_DOWN)
            pedal = 1.0f;
        else
            pedal = -shape((float)pad->left_y / 32767.0f, cfg.pad_deadzone, 100, 100);
    }
    *JOY_X(j) = to_axis(steer);
    *JOY_Y(j) = to_axis(pedal);
    JOY_BUTTONS[j] = (uint8_t)((pad->buttons & 0x1000 ? 1 : 0) | (pad->buttons & 0x2000 ? 2 : 0));
    /* an analogue pad shows itself by a stick or trigger held part of the way: until then (and
     * always, on a pad with only a D-pad and digital triggers, as the 8BitDo Micro) its steering
     * and pedals are on or off, ramping as the keyboard's do, and the joysticks screen's
     * Analogue box is unticked (the director, 2026-11-24) */
    if (part_way(pad->left_x) || part_way(pad->left_y)
        || (triggers && (part_pulled(pad->left_trigger) || part_pulled(pad->right_trigger)))) {
        if (!analogue_seen[j])
            brr_log("controller: JS%d moved part of the way: analogue%s", j + 1,
                    cfg.pad_analogue ? "" : " (off in BRRFIX.INI: analogue=0)");
        analogue_seen[j] = 1;
    }
    for (i = 2 * j; i < 2 * j + 2; i++) {  /* the calibration of a perfect stick, on the inverted values */
        JOY_CALIBRATE[3 * i] = 65535;
        JOY_CALIBRATE[3 * i + 1] = 32767;
        JOY_CALIBRATE[3 * i + 2] = 0;
        /* analogue steering and pedals, through the game's own analogue code (vehicle_control_axis
         * 0x4183EC); with analogue=0 the game's own Analogue box decides, as in 1996 */
        if (cfg.pad_analogue)
            JOY_ANALOGUE[i] = (uint8_t)analogue_seen[j];
    }
}

/* tests: the joysticks as found before this tick's writes (what Windows' messages left), when changed */
static void log_joysticks(void)
{
    static uint16_t last[6] = {1, 1, 1, 1, 1, 1};
    uint16_t now[6];
    int j;
    for (j = 0; j < JOYSTICKS; j++) {
        now[3 * j] = *JOY_X(j);
        now[3 * j + 1] = *JOY_Y(j);
        now[3 * j + 2] = JOY_BUTTONS[j];
    }
    if (memcmp(now, last, sizeof now)) {
        brr_log("joysticks: JS1 %u,%u buttons %u; JS2 %u,%u buttons %u (tick %ld; captured %u %u)", now[0], now[1],
                now[2], now[3], now[4], now[5], (long)*GAME_TICK_COUNT, JOY_CAPTURED[0], JOY_CAPTURED[1]);
        memcpy(last, now, sizeof now);
    }
}

/* A joystick that Windows doesn't deliver (its captured byte 0: joySetCapture found none) and
 * no pad drives reads 0,0 in the game, which joystick_to_keys (0x41A950) turns into the stick
 * held left and up (key-table 0x77, 0x79) on every tick: unnoticed in 1996, as no menu used
 * them, but the menu navigation's left (keys.c) would fire with every key press. Centred. */
static void centre_absent_joysticks(void)
{
    int j;
    if (windows_off == 1)  /* pads connected: their joysticks are driven, the others centred */
        return;
    for (j = 0; j < JOYSTICKS; j++)
        if (!JOY_CAPTURED[j]) {
            *JOY_X(j) = 32767;
            *JOY_Y(j) = 32767;
        }
}

/* Windows' own joystick functions, looked up (Windows 95 has them) */
typedef MMRESULT (WINAPI *getposex_fn)(UINT, JOYINFOEX *);
typedef MMRESULT (WINAPI *getdevcaps_fn)(UINT, JOYCAPSA *, UINT);

static MMRESULT joystick_read(int j, DWORD flags, JOYINFOEX *info)
{
    static getposex_fn getposex;
    static int looked;
    if (!looked) {
        looked = 1;
        getposex = (getposex_fn)GetProcAddress(GetModuleHandleA("winmm.dll"), "joyGetPosEx");
    }
    memset(info, 0, sizeof *info);
    info->dwSize = sizeof *info;
    info->dwFlags = flags;
    return getposex ? getposex(JOYSTICKID1 + j, info) : JOYERR_NOCANDO;
}

/* A hat's position (joyGetPosEx's POV, in hundredths of a degree from up; diagonals count
 * both ways) as the D-pad's buttons */
static WORD hat_buttons(DWORD pov)
{
    if (pov >= 36000)
        return 0;
    return (WORD)((pov >= 31500 || pov <= 4500 ? PAD_UP : pov >= 13500 && pov <= 22500 ? PAD_DOWN : 0)
                  | (pov >= 4500 && pov <= 13500 ? PAD_RIGHT : pov >= 22500 && pov <= 31500 ? PAD_LEFT : 0));
}

/* The D-pad of a joystick Windows delivers itself, without the controller layer (Windows
 * 95-ME, or [controller] enabled=0) is a hat, which the game's joystick messages don't carry:
 * in the menus, with the menu navigation, it pushes joystick 1's stick all the way, as an
 * XInput pad's D-pad does (drive_joystick; the director, 2026-11-24: "I like to use the D-pad
 * to navigate menus"). The stick's own position is put back when the hat is let go, unless a
 * joystick message has brought a new one. */
static void hat_to_stick(void)
{
    static int pushed;
    static uint16_t saved_x, saved_y, forced_x, forced_y;
    int dx = 0, dy = 0;
    JOYINFOEX info;
    if (*SCREEN != 0x80 && JOY_CAPTURED[0] && joystick_read(0, JOY_RETURNPOV, &info) == JOYERR_NOERROR) {
        WORD d = hat_buttons(info.dwPOV);
        dy = d & PAD_UP ? -1 : d & PAD_DOWN ? 1 : 0;
        dx = d & PAD_LEFT ? -1 : d & PAD_RIGHT ? 1 : 0;
    }
    if (dx || dy) {
        if (!pushed || *JOY_X(0) != forced_x)
            saved_x = *JOY_X(0);
        if (!pushed || *JOY_Y(0) != forced_y)
            saved_y = *JOY_Y(0);
        forced_x = (uint16_t)(dx < 0 ? 0 : dx > 0 ? 65535 : saved_x);
        forced_y = (uint16_t)(dy < 0 ? 0 : dy > 0 ? 65535 : saved_y);
        *JOY_X(0) = forced_x;
        *JOY_Y(0) = forced_y;
        if (!pushed)
            brr_log("controller: the joystick's hat (D-pad) pushes the stick in the menus (POV %d,%d)", dx, dy);
        pushed = 1;
    } else if (pushed) {
        if (*JOY_X(0) == forced_x)
            *JOY_X(0) = saved_x;
        if (*JOY_Y(0) == forced_y)
            *JOY_Y(0) = saved_y;
        pushed = 0;
    }
}

/* Windows' own joysticks, with the controller layer, while no XInput pad is connected: a pad
 * without XInput, such as an 8BitDo in its D-input mode (the director's Micro, 2026-11-24).
 * Read each tick (joyGetPosEx) and driven as a pad is (drive_joystick): the D-pad (a hat,
 * which the game's joystick messages don't carry) navigates and steers, the stick gets the
 * deadzone, curve and sensitivity, and the Analogue box follows what the pad shows.
 * Which button is which comes from SDL's controller database (padmaps.h, made by dropin-build;
 * the director, 2026-11-27: plug and play on as many pads as possible), found by the pad's USB
 * vendor and product (joyGetDevCaps' wMid and wPid): its A and B (by position, as an Xbox pad's:
 * the bottom face button is A) are buttons 1 and 2, its triggers or shoulders the pedals with
 * layout=triggers, its Back and Start a race's, its D-pad from its hat, buttons or stick. Axes
 * beyond the stick's X and Y aren't read (Windows' numbering of the others isn't SDL's), so a
 * pad with analogue triggers only keeps its stick's up and down as the pedals. A pad the
 * database doesn't know: an 8BitDo (USB vendor 0x2DC8) by the Micro's numbering (SDL's: L2 9,
 * R2 10, Select 11, Start 12), any other by its first two buttons and its hat, the stick's up and
 * down the pedals. Returns the D-pad's, Back's and Start's buttons (race_buttons). */
#include "padmaps.h"
enum { PM_A, PM_B, PM_BACK, PM_START, PM_LT, PM_RT, PM_LS, PM_RS, PM_UP, PM_DOWN, PM_LEFT, PM_RIGHT };

static const struct padmap *padmap_find(unsigned vendor, unsigned product)
{
    int lo = 0, hi = PADMAP_COUNT - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        unsigned key = (unsigned)padmaps[mid].vendor << 16 | padmaps[mid].product, want = vendor << 16 | product;
        if (key == want)
            return &padmaps[mid];
        if (key < want)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return NULL;
}

/* One of padmaps.h's inputs, now: a button, the hat (SDL's mask: 1 up, 2 right, 4 down, 8
 * left) or half of the stick's X or Y */
static int padmap_input(unsigned char in, const JOYINFOEX *info)
{
    if (in >= 1 && in <= 32)
        return (info->dwButtons >> (in - 1)) & 1;
    if ((in & 0xC0) == 0x40) {
        WORD d = hat_buttons(info->dwPOV);
        int mask = (d & PAD_UP ? 1 : 0) | (d & PAD_RIGHT ? 2 : 0) | (d & PAD_DOWN ? 4 : 0) | (d & PAD_LEFT ? 8 : 0);
        return (mask & in & 0x0F) != 0;
    }
    if (in & 0x80) {
        int axis = (in >> 2) & 7;
        long v = axis == 0 ? (long)info->dwXpos : axis == 1 ? (long)info->dwYpos : 32768L;
        return in & 2 ? v < 16384L : v > 49151L;
    }
    return 0;
}

/* whether an input can be read here (not an axis beyond X and Y) */
static int padmap_readable(unsigned char in)
{
    return in && (!(in & 0x80) || ((in >> 2) & 7) <= 1);
}

static void padmap_describe(char *out, unsigned char in)
{
    if (!in)
        lstrcpyA(out, "-");
    else if (in <= 32)
        wsprintfA(out, "b%d", in - 1);
    else if ((in & 0xC0) == 0x40)
        wsprintfA(out, "h0.%d", in & 0x0F);
    else
        wsprintfA(out, "%sa%d%s", in & 2 ? "-" : "+", (in >> 2) & 7, padmap_readable(in) ? "" : " (not read)");
}

static WORD drive_windows_joysticks(void)
{
    static getdevcaps_fn getdevcaps;
    static int known[JOYSTICKS], eightbitdo[JOYSTICKS];
    static const struct padmap *mapped[JOYSTICKS];
    WORD all = 0;
    int j;
    for (j = 0; j < JOYSTICKS; j++) {
        JOYINFOEX info;
        pad_state pad;
        DWORD b;
        int triggers;
        if (!JOY_CAPTURED[j]
            || joystick_read(j, JOY_RETURNX | JOY_RETURNY | JOY_RETURNPOV | JOY_RETURNBUTTONS, &info) != JOYERR_NOERROR)
            continue;
        if (!known[j]) {
            JOYCAPSA caps;
            known[j] = 1;
            analogue_seen[j] = 0;
            if (!getdevcaps)
                getdevcaps = (getdevcaps_fn)GetProcAddress(GetModuleHandleA("winmm.dll"), "joyGetDevCapsA");
            if (getdevcaps && getdevcaps(JOYSTICKID1 + j, &caps, sizeof caps) == JOYERR_NOERROR) {
                if (j == 0 && cfg.debug_padmap[0]) {  /* tests: another pad's mapping (a virtual pad's IDs aren't real) */
                    caps.wMid = (WORD)strtoul(cfg.debug_padmap, NULL, 16);
                    caps.wPid = (WORD)strtoul(cfg.debug_padmap + 5, NULL, 16);
                }
                mapped[j] = padmap_find(caps.wMid, caps.wPid);
                eightbitdo[j] = !mapped[j] && caps.wMid == 0x2DC8;
                brr_log("controller: JS%d is a joystick Windows reads itself (USB %04X:%04X, %u axes, %u buttons%s)%s",
                        j + 1, caps.wMid, caps.wPid, caps.wNumAxes, caps.wNumButtons,
                        caps.wCaps & JOYCAPS_HASPOV ? ", a hat" : "",
                        mapped[j] ? ": in SDL's controller database"
                        : eightbitdo[j] ? ": an 8BitDo, L2 and R2 its triggers, Select and Start"
                        : ": not in SDL's controller database, its first two buttons and its hat");
                if (mapped[j]) {
                    static const char *const names[] = {"A", "B", "Back", "Start", "left trigger", "right trigger",
                                                        "left shoulder", "right shoulder", "up", "down", "left", "right"};
                    char line[640], one[24];
                    int i;
                    wsprintfA(line, "controller: JS%d is \"%s\":", j + 1, mapped[j]->name);
                    for (i = 0; i < PM_RIGHT + 1; i++) {
                        padmap_describe(one, mapped[j]->in[i]);
                        wsprintfA(line + lstrlenA(line), " %s %s%s", names[i], one, i < PM_RIGHT ? "," : "");
                    }
                    brr_log("%s", line);
                }
            }
        }
        memset(&pad, 0, sizeof pad);
        pad.left_x = (SHORT)((long)info.dwXpos - 32768L);
        pad.left_y = (SHORT)(32767L - (long)info.dwYpos);
        b = info.dwButtons;
        triggers = 0;
        if (mapped[j]) {
            const unsigned char *in = mapped[j]->in;
            int brake = (padmap_readable(in[PM_LT]) && padmap_input(in[PM_LT], &info))
                        || (padmap_readable(in[PM_LS]) && padmap_input(in[PM_LS], &info));
            int accelerate = (padmap_readable(in[PM_RT]) && padmap_input(in[PM_RT], &info))
                             || (padmap_readable(in[PM_RS]) && padmap_input(in[PM_RS], &info));
            pad.buttons = (WORD)((padmap_input(in[PM_A], &info) ? 0x1000 : 0) | (padmap_input(in[PM_B], &info) ? 0x2000 : 0)
                                 | (padmap_input(in[PM_BACK], &info) ? PAD_BACK : 0)
                                 | (padmap_input(in[PM_START], &info) ? PAD_START : 0));
            if (in[PM_UP] || in[PM_DOWN] || in[PM_LEFT] || in[PM_RIGHT])
                pad.buttons |= (WORD)((padmap_input(in[PM_UP], &info) ? PAD_UP : 0)
                                      | (padmap_input(in[PM_DOWN], &info) ? PAD_DOWN : 0)
                                      | (padmap_input(in[PM_LEFT], &info) ? PAD_LEFT : 0)
                                      | (padmap_input(in[PM_RIGHT], &info) ? PAD_RIGHT : 0));
            else
                pad.buttons |= hat_buttons(info.dwPOV);
            /* a D-pad on the stick's axes: the stick itself isn't one */
            if ((in[PM_UP] & 0x80) || (in[PM_LEFT] & 0x80))
                pad.left_x = pad.left_y = 0;
            pad.left_trigger = (BYTE)(brake ? 255 : 0);
            pad.right_trigger = (BYTE)(accelerate ? 255 : 0);
            triggers = padmap_readable(in[PM_LT]) || padmap_readable(in[PM_RT])
                       || padmap_readable(in[PM_LS]) || padmap_readable(in[PM_RS]);
        } else {
            pad.buttons = (WORD)((b & 1 ? 0x1000 : 0) | (b & 2 ? 0x2000 : 0) | hat_buttons(info.dwPOV));
            if (eightbitdo[j]) {
                pad.left_trigger = (BYTE)(b & 0x100 ? 255 : 0);
                pad.right_trigger = (BYTE)(b & 0x200 ? 255 : 0);
                pad.buttons |= (WORD)((b & 0x400 ? PAD_BACK : 0) | (b & 0x800 ? PAD_START : 0));
                triggers = 1;
            }
        }
        drive_joystick(j, &pad, cfg.pad_triggers && triggers);
        all |= pad.buttons;
    }
    return all;
}

/* A button on any pad or joystick, read now (the start-up splash's skip, splash.c, before any
 * tick has read them): an XInput pad's (not the D-pad's) or a trigger pulled, as a tick reads
 * them (a pad used becomes JS1, as it would on the first tick); or one of Windows' own
 * joysticks' (joyGetPosEx: a gameport stick on Windows 95-ME, a pad without XInput), only
 * those the game captured, so absent ones are never asked */
int brr_controller_any_button(void)
{
    xinput_state states[SLOTS];
    int ok[SLOTS], i, any = 0;
    if (cfg.controller && get_state && !cfg.debug_pad_test) {
        read_pads(states, ok);
        for (i = 0; i < SLOTS; i++)
            if (ok[i] && ((states[i].pad.buttons & ~0x000Fu) || states[i].pad.left_trigger > 64
                          || states[i].pad.right_trigger > 64))
                any = 1;
    }
    for (i = 0; i < JOYSTICKS; i++)
        if (JOY_CAPTURED[i]) {
            JOYINFOEX info;
            if (joystick_read(i, JOY_RETURNBUTTONS, &info) == JOYERR_NOERROR && info.dwButtons)
                any = 1;
        }
    return any;
}

/* Joystick button 2 respots, in both renderers and in the DOS patch (brrdos.c) (the director's
 * playtest, 2026-11-26). A joystick player's controls come from a fixed layout
 * (controls_joystick_layouts 0x44B8E8: JS1 accelerate 0x79, brake 0x7A, left 0x77, right 0x78,
 * nitro 0x73, its button 1; JS2 0x7D, 0x7E, 0x7B, 0x7C, 0x75; the pedals steer and boost with
 * JS1), and vehicle_physics (0x4197F8) copies in only the player's own respot key, so button 2
 * (0x74, JS2's 0x76) did nothing in a race. While it's held, the player's respot key is set in
 * the key table, as if pressed, and cleared when it's let go, as Start and Break above.
 * A press that began while the race was paused or END RACE? was up (where button 2 goes back,
 * pause.c) respots nothing, even once the race carries on, until it's let go (the director,
 * 2026-12-03: button 2 cancelling END RACE? respotted as the race carried on). */
static void respot_buttons(void)
{
    static uint8_t set_key[2];  /* the respot key each player's button 2 is holding down, or 0 */
    static uint8_t spent[2];    /* button 2 went down while paused: not a respot until let go */
    uint8_t *keys = *(uint8_t **)G_imp_KEY_pressed;
    int p;
    for (p = 0; p < 2; p++) {
        uint8_t type = PLAYER_TYPE(p), key = PLAYER_KEYS(p)[5];
        int j = type == 2 ? 1 : 0, down = type >= 1 && type <= 4 && (JOY_BUTTONS[j] & 2);
        if (!down)
            spent[p] = 0;
        else if (*SCREEN == 0x80 && !set_key[p] && !spent[p] && (*RACE_PAUSED || brr_quit_open)) {
            spent[p] = 1;
            brr_log("controller: player %d's JS%d button 2 while paused: no respot until let go (tick %ld)", p + 1,
                    j + 1, (long)*GAME_TICK_COUNT);
        }
        if (*SCREEN == 0x80 && key && down && !spent[p]) {
            if (!set_key[p])
                brr_log("controller: player %d's JS%d button 2: respot (key 0x%02X, tick %ld)", p + 1, j + 1, key,
                        (long)*GAME_TICK_COUNT);
            keys[key] = 1;
            set_key[p] = key;
        } else if (set_key[p]) {
            keys[set_key[p]] = 0;
            set_key[p] = 0;
        }
    }
}

/* The pads' (or Windows' own joysticks') state into the game's joystick variables */
static void pads_before_joystick(void)
{
    xinput_state states[SLOTS];
    int ok[SLOTS], j;
    static const pad_state centred;
    for (j = 0; j < 2; j++)  /* tests: the players' controls, as chosen in the game's menu */
        if (cfg.debug_player_type[j] >= 0 && *SCREEN == 0x80)
            PLAYER_TYPE(j) = (uint8_t)cfg.debug_player_type[j];
    if (cfg.debug_pad_test) {  /* tests: a pad on JS1 steering right (pad_test=1 half, 2 full lock) with full throttle from race tick 380 */
        int32_t tick = *GAME_TICK_COUNT;
        uint8_t *map = *(uint8_t **)G_controls_current;
        memset(&states[0], 0, sizeof states[0]);
        if (*SCREEN == 0x80 && map) {
            /* as choosing the joystick in the controls menu: accelerate, brake, left, right */
            map[0] = 0x79; map[1] = 0x7A; map[2] = 0x77; map[3] = 0x78;
        }
        if (*SCREEN == 0x80 && tick >= 380 && tick < 1500) {
            states[0].pad.left_x = (SHORT)(cfg.debug_pad_test == 2 ? 32767 : 16384);
            states[0].pad.right_trigger = 255;
        }
        if (simulated != 1) {
            brr_log("controller: pad connected (simulated, JS1; vibration to XInput slot 0)");
            simulated = 1;
            joystick_slot[0] = 0;
            PLAYER_TYPE(0) = 1;
        }
        if (tick == 400) {  /* what the game sees */
            const uint8_t *keys = *(const uint8_t **)G_imp_KEY_pressed;
            char line[160];
            int k, n = 0;
            for (k = 0; k < 12 && map; k++)
                n += wsprintfA(line + n, "%02X ", map[k]);
            brr_log("controller test: player 1's control map %s; keys 0x73-0x7E %d%d%d%d%d%d%d%d%d%d%d%d", line,
                    keys[0x73], keys[0x74], keys[0x75], keys[0x76], keys[0x77], keys[0x78], keys[0x79], keys[0x7A],
                    keys[0x7B], keys[0x7C], keys[0x7D], keys[0x7E]);
        }
        analogue_seen[0] = 1;  /* the simulated pad is analogue */
        drive_joystick(0, &states[0].pad, cfg.pad_triggers);
    } else {
        WORD buttons = 0;
        if (!cfg.controller || !get_state) {
            if (cfg.menu_navigation) {
                centre_absent_joysticks();
                hat_to_stick();
            }
            return;
        }
        read_pads(states, ok);
        for (j = 0; j < JOYSTICKS; j++)
            if (joystick_slot[j] >= 0 && ok[joystick_slot[j]]) {
                drive_joystick(j, &states[joystick_slot[j]].pad, cfg.pad_triggers);
                buttons |= states[joystick_slot[j]].pad.buttons;
            } else if (windows_off == 1)  /* no pad yet: a centred joystick, not Windows' last message */
                drive_joystick(j, &centred, cfg.pad_triggers);
        centre_absent_joysticks();
        if (windows_off != 1)  /* Windows' own joysticks, driven as pads */
            buttons |= drive_windows_joysticks();
        race_buttons(buttons);
    }
    if (vibration_timer)
        check_vehicles();
}

/* [controller] player1, player2 (Big Red Launcher's Input tab; the director, 2026-11-28):
 * each player's controls, set as the main menu follows the name screen, the player's config (its
 * saved controls among them) having just been loaded (name_entry_finish 0x409AF4,
 * name_entry_answer_new 0x409BC4), so the game's own controls menu can still change them for
 * the session. Controller: the next joystick, player 1 JS1, player 2 JS2 (or JS1 if player 1 is on
 * the keys: pads become JS1 and JS2 in the order they're first used); keyboard: the keys (type
 * 0); auto: player 1 on JS1 if a pad or a Windows joystick is connected, player 2 on the keys. */
static int any_joystick(void)
{
    JOYINFOEX info;
    int i;
    for (i = 0; i < SLOTS; i++)
        if (slot_connected[i])
            return 1;
    for (i = 0; i < 2; i++)  /* the game's two joysticks, as Windows numbers them */
        if (joystick_read(i, JOY_RETURNALL, &info) == JOYERR_NOERROR)
            return 1;
    return 0;
}

/* [controller] player1_tkl, player2_tkl (the director, 2026-12-03; the Modern experience): keys
 * for a keyboard without a numeric keypad ("tenkeyless"), set with each player's controls in
 * place of the 1996 keys (the game's own, controls_player1/2: key-table indices for accelerate,
 * brake, left, right, nitro, respot). Only a player whose keys are still the ones being replaced
 * changes: keys chosen in the game's own menu (saved in the player's .CFG) are kept; off, or in
 * the 1996 experience, the TKL keys go back to the 1996 ones. */
static const uint8_t keys_1996[2][6] = {{0x68, 0x64, 0x6B, 0x6D, 0x52, 0x59},  /* arrows, keypad 0, right Ctrl */
                                        {0x10, 0x1E, 0x13, 0x14, 0x38, 0x1D}}; /* Q A R T, left Alt, left Ctrl */
static const uint8_t keys_tkl[2][6] = {{0x68, 0x64, 0x6B, 0x6D, 0x39, 0x0F},   /* arrows, Space, Tab */
                                       {0x11, 0x1F, 0x1E, 0x20, 0x1D, 0x38}};  /* W S A D, Ctrl, Alt */

static int tkl_on(int p)
{
    return brr_renderer_active && cfg.player_tkl[p];
}

static void tkl_keys(int p)
{
    volatile uint8_t *keys = PLAYER_KEYS(p);
    int on = tkl_on(p), i;
    const uint8_t *from = on ? keys_1996[p] : keys_tkl[p], *to = on ? keys_tkl[p] : keys_1996[p];
    for (i = 0; i < 6; i++)
        if (keys[i] != from[i]) {
            if (on && memcmp((const void *)keys, keys_tkl[p], 6))
                brr_log("controller: player %d's own keys kept (not the 1996 ones, so not the TKL keys)", p + 1);
            return;
        }
    for (i = 0; i < 6; i++)
        keys[i] = to[i];
    brr_log("controller: player %d's keys: %s ([controller] player%d_tkl=%d%s)", p + 1,
            on ? "the TKL keys" : "the 1996 keys again", p + 1, cfg.player_tkl[p],
            brr_renderer_active ? "" : ", the 1996 experience");
}

/* In a race, a TKL player's Ctrl or Alt is either one, left or right (the game's key table has
 * each on its own: left 0x1D and 0x38, right 0x59 and 0x5A), unless another control has the
 * other one. Before joystick_to_keys and respot_buttons (which may hold a respot key down). */
static void tkl_either_side(void)
{
    static const uint8_t sides[2][2] = {{0x1D, 0x59}, {0x38, 0x5A}};
    static int noted[2];
    uint8_t *table = *(uint8_t **)G_imp_KEY_pressed;
    int s, p, c;
    if (*SCREEN != 0x80 || brr_key_held(0) < 0)
        return;
    for (s = 0; s < 2; s++) {
        int used = -1, tkl = 0, both = 0;
        uint8_t down;
        for (p = 0; p < 2; p++)
            for (c = 0; c < 6; c++) {
                int k = PLAYER_KEYS(p)[c];
                if (k != sides[s][0] && k != sides[s][1])
                    continue;
                both |= used >= 0 && used != k;
                used = k;
                tkl |= tkl_on(p);
            }
        if (used < 0 || !tkl || both)
            continue;
        down = (uint8_t)(brr_key_held(sides[s][0]) | brr_key_held(sides[s][1]));
        if (down && !table[used] && !noted[s]) {
            noted[s] = 1;
            brr_log("controller: the %s %s down: the game's %s %s too (TKL keys, tick %ld)",
                    used == sides[s][0] ? "right" : "left", s ? "Alt" : "Ctrl",
                    used == sides[s][0] ? "left" : "right", s ? "Alt" : "Ctrl", (long)*GAME_TICK_COUNT);
        }
        table[used] = down;
    }
}

/* P pauses a race and carries it on, as Break does, when either player's TKL keys are on (the
 * director, 2026-12-15: laptops without a Pause key, where a race paused by Alt+Tab couldn't be
 * carried on). Break's key-table entry is held down while P is, as a pad's Start holds it
 * (race_buttons), so the game's own rules decide: one pause or carry-on a press (its key latch,
 * menu_hotspots_tick), not in network play or the demo (race_add_keys gives them no Break), not
 * before the green light or with END RACE? up (pause.c). Not if either player's keys use P (the
 * game's Define Controls); nothing in a race does otherwise. */
#define KEY_P 0x19
static void tkl_pause_key(void)
{
    static int held_p;
    uint8_t *table = *(uint8_t **)G_imp_KEY_pressed;
    int p, c, on = *SCREEN == 0x80 && (tkl_on(0) || tkl_on(1)), down;
    if (!table)
        return;
    for (p = 0; p < 2; p++)
        for (c = 0; c < 6; c++)
            if (PLAYER_KEYS(p)[c] == KEY_P)
                on = 0;
    down = on && table[KEY_P];
    if (down || held_p)  /* the game clears Break when it pauses: held, it stays set */
        table[KEY_BREAK] = (uint8_t)(down || held_start);
    if (down && !held_p)
        brr_log("controller: P: Break (pause, or carry on; TKL keys) (tick %ld)", (long)*GAME_TICK_COUNT);
    held_p = down;
}

static void players_preset(void)
{
    static uint16_t last = 0xFFFF;
    uint16_t now = *SCREEN;
    int p;
    if (now == last)
        return;
    if (last == 0x0F) {
        int pad = -1, sticks = 0;
        for (p = 0; p < 2; p++) {
            int want = cfg.player_controls[p], type;
            if (want == 2) {
                if (pad < 0)
                    pad = any_joystick();
                want = p == 0 && pad;
            }
            type = want ? ++sticks : 0;
            if (PLAYER_TYPE(p) != type)
                brr_log("controller: player %d's controls set to %s ([controller] player%d=%s; the game's were type %d)",
                        p + 1, type == 1 ? "JS1" : type == 2 ? "JS2" : "the keys", p + 1,
                        cfg.player_controls[p] == 1 ? "controller" : cfg.player_controls[p] == 0 ? "keyboard" : "auto",
                        PLAYER_TYPE(p));
            PLAYER_TYPE(p) = (uint8_t)type;
            tkl_keys(p);
        }
    }
    last = now;
}

/* Split screen's player 2 on the vehicle and character screens (the director, 2026-12-03: "Let
 * P2 control these 2 specific screens when it's their turn"). The menus read joystick 1's
 * key-table entries (0x73 and 0x74 its buttons, 0x77-0x7A left, right, up, down: joystick_to_keys
 * 0x41A950), the scripts' own joystick keys and the navigation alike; joystick 2's are 0x75,
 * 0x76 and 0x7B-0x7E. When it's player 2's turn (game_type 0x21: car_select_tick and
 * character_select_tick switch it from 0x20 once player 1 has chosen) and player 2 is on JS2,
 * joystick 2's entries replace joystick 1's, each tick after joystick_to_keys has written them
 * (it writes all twelve every tick) and before the menus read them (the menus' tick, hooks.c):
 * player 1's pad is ignored until the turn ends (the director, 2026-12-03: "P1's controller
 * input should be ignored"), when player 2's OK or Back leaves the screen (car_select_leave
 * and character_select_leave put game_type back to 0x20). The keyboard is left alone. */
void brr_player2_menu_pad(void)
{
    static const uint8_t js2[6] = {0x75, 0x76, 0x7B, 0x7C, 0x7D, 0x7E}, js1[6] = {0x73, 0x74, 0x77, 0x78, 0x79, 0x7A};
    static uint16_t logged = 0xFFFF;
    uint8_t *keys = *(uint8_t **)G_imp_KEY_pressed;
    uint16_t screen = *SCREEN;
    int i;
    if (!keys || (screen != 0x03 && screen != 0x0A) || GAME_TYPE != 0x21 || PLAYER_TYPE(1) != 2) {
        if (screen != 0x03 && screen != 0x0A)
            logged = 0xFFFF;
        return;
    }
    if (logged != screen) {
        logged = screen;
        brr_log("controller: player 2's turn on the %s screen: JS2 in place of JS1 there",
                screen == 0x03 ? "vehicle" : "character");
    }
    for (i = 0; i < 6; i++)
        keys[js1[i]] = keys[js2[i]];
}

/* run_screen_frame's per-tick call to joystick_to_keys (site joystick_call; thunks.asm), before it */
void __cdecl brr_before_joystick(void)
{
    players_preset();
    if (cfg.debug_log_joysticks)
        log_joysticks();
    pads_before_joystick();
    tkl_either_side();
    tkl_pause_key();  /* after race_buttons (in pads_before_joystick), which also sets Break */
    respot_buttons();
}
