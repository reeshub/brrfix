/* Camera fixes and smoothing, at draw time only. render_view's call to camera_update
 * is redirected here: the game computes its camera as usual, then, for drawing only,
 *  - the follow camera's roll (mode 4, the default "Elasticam") is recomputed from the
 *    yaw rate over 7 ticks of real time. The game banks it by 4 x (yaw change since the
 *    last frame that ran a tick) / ticks: an average over 7 ticks at the 10 fps of 1996,
 *    but over a single tick of a yaw quantised to 1/1024 of a turn at today's frame
 *    rates, so it flicks between 0 and 2 degrees about 35 times a second;
 *  - with camera_smoothing > 0, a time-based low-pass filter on height, pitch and roll
 *    (yaw follows four times faster) takes out the truck's own jitter, which the camera
 *    is welded to; started afresh at a cut (CUT_DISTANCE, below);
 *  - with [camera] tunnels, kept out of the hill over a tunnel (tunnels.c, brr_tunnel_camera).
 * The result goes into the global camera position and angles the renderer reads (no
 * tick code reads them); the game's own values are put back after the race is drawn. */
#include "brrfix.h"
#include <math.h>
#include <string.h>

#define CAMERA_POS    ((int32_t *)GAME_CAMERA_POS)     /* x, y, z */
#define CAMERA_ANGLES ((int16_t *)GAME_CAMERA_ANGLES)  /* pitch, yaw, roll */
#define HISTORY 64
#define ROLL_WINDOW 7.0f  /* ticks: one frame at the developers' 10 fps */
/* A cut: the view starts afresh, as on a change of mode, rather than being smoothed from the last
 * place's height and angles to the new one's. The trackside cameras (mode 3) stand still between
 * cuts, so any move is one; elsewhere a move of more than CUT_DISTANCE in a frame (the follow
 * camera, which the tick moves every second tick, was seen moving up to about 320 in one), or
 * another truck watched (F1). Smoothed across, a cut to a trackside point higher up a hill drew
 * the camera inside the hill for up to a sixth of a second: sky (Germany's demo at tick 3,400, 560
 * units under) */
#define CUT_DISTANCE 1024.0f

struct view_state {
    int valid, mode;
    float last_time;           /* ticks */
    float y, pitch, yaw, roll; /* filtered */
    float unwrapped_yaw;       /* continuous yaw for rates */
    int16_t last_yaw;
    int32_t last_pos[3];       /* the game's camera in the last frame */
    uint32_t vehicle;          /* the truck it watches (+0x40) */
    float hist_time[HISTORY], hist_yaw[HISTORY];
    int hist_next, hist_count;
};

static struct view_state views[2];
static int32_t game_pos[3];
static int16_t game_angles[3];
static int have_game_values;
static uint32_t frames_smoothed, cuts;

static float wrap_angle(float a)  /* to -32768..32767 */
{
    while (a >= 32768.0f) a -= 65536.0f;
    while (a < -32768.0f) a += 65536.0f;
    return a;
}

/* first-order low-pass, time-based: the same feel at any frame rate */
static float follow(float current, float target, float dt_ticks, float tau_ticks)
{
    if (tau_ticks <= 0.0f)
        return target;
    return current + (target - current) * (dt_ticks / (tau_ticks + dt_ticks));
}

static float yaw_at(struct view_state *v, float when)
{
    /* the recorded continuous yaw at time `when`, interpolated; oldest if too old */
    int n = v->hist_count, newest = (v->hist_next + HISTORY - 1) % HISTORY;
    float best = v->hist_yaw[(v->hist_next + HISTORY - n) % HISTORY];
    for (int k = 0; k < n - 1; k++) {
        int b = (newest - k + HISTORY) % HISTORY, a = (b + HISTORY - 1) % HISTORY;
        if (v->hist_time[a] <= when && when <= v->hist_time[b]) {
            float span = v->hist_time[b] - v->hist_time[a];
            float t = span > 0.0f ? (when - v->hist_time[a]) / span : 1.0f;
            return v->hist_yaw[a] + (v->hist_yaw[b] - v->hist_yaw[a]) * t;
        }
    }
    return best;
}

void __cdecl brr_after_camera_update(uint32_t record)
{
    int index = record == ((uint32_t)G_camera_view1) ? 0 : record == ((uint32_t)G_camera_view2) ? 1 : -1;
    if (index < 0)
        return;
    memcpy(game_pos, CAMERA_POS, sizeof game_pos);  /* the game's own, for after the draw */
    memcpy(game_angles, CAMERA_ANGLES, sizeof game_angles);
    have_game_values = 1;
    struct view_state *v = &views[index];
    int mode = *(uint16_t *)record;
    float now = (float)*GAME_TICK_COUNT + brr_clock_frame_fraction();
    float y = (float)CAMERA_POS[1];
    int16_t yaw16 = CAMERA_ANGLES[1];
    uint32_t vehicle = *(const uint32_t *)(record + 0x40);
    int cut = 0;
    if (v->valid && v->mode == mode) {
        float dx = (float)(CAMERA_POS[0] - v->last_pos[0]), dy = (float)(CAMERA_POS[1] - v->last_pos[1]);
        float dz = (float)(CAMERA_POS[2] - v->last_pos[2]);
        cut = vehicle != v->vehicle || (mode == 3 ? dx != 0.0f || dz != 0.0f
                                                  : dx * dx + dy * dy + dz * dz > CUT_DISTANCE * CUT_DISTANCE);
        if (cut && cfg.camera_smoothing > 0 && cuts++ < 4)
            brr_log("camera: a cut at race tick %lu (mode %d, %s %.0f units): the smoothing starts afresh",
                    (unsigned long)*GAME_TICK_COUNT, mode, vehicle != v->vehicle ? "another truck," : "moved",
                    sqrt(dx * dx + dy * dy + dz * dz));
    }
    if (!v->valid || v->mode != mode || cut || now < v->last_time || now - v->last_time > 35.0f) {
        memset(v, 0, sizeof *v);
        v->valid = 1;
        v->mode = mode;
        v->y = y;
        v->pitch = CAMERA_ANGLES[0];
        v->yaw = yaw16;
        v->roll = CAMERA_ANGLES[2];
        v->unwrapped_yaw = yaw16;
        v->last_yaw = yaw16;
        v->last_time = now;
    }
    if (cfg.fine_angles && brr_fine_angles_active)
        brr_fine_camera_angles(record, CAMERA_ANGLES);
    yaw16 = CAMERA_ANGLES[1];
    if (cfg.debug_hold_roll && mode == 4)  /* stutter hunt H3: a diagnostic, never a fix */
        CAMERA_ANGLES[2] = 0;
    float dt = now - v->last_time;
    v->unwrapped_yaw += (float)(int16_t)(yaw16 - v->last_yaw);
    v->last_yaw = yaw16;
    v->hist_time[v->hist_next] = now;
    v->hist_yaw[v->hist_next] = v->unwrapped_yaw;
    v->hist_next = (v->hist_next + 1) % HISTORY;
    if (v->hist_count < HISTORY)
        v->hist_count++;

    float roll_target = CAMERA_ANGLES[2];
    if (cfg.camera_roll_fix && mode == 4) {
        /* 4 x yaw change per tick, measured over the last 7 ticks (or what we have) */
        float oldest = v->hist_time[(v->hist_next + HISTORY - v->hist_count) % HISTORY];
        float span = now - oldest < ROLL_WINDOW ? now - oldest : ROLL_WINDOW;
        roll_target = span > 0.5f ? 4.0f * (yaw_at(v, now - span) - v->unwrapped_yaw) / span : 0.0f;
    }
    memcpy(v->last_pos, game_pos, sizeof v->last_pos);
    v->vehicle = vehicle;
    float tau = (float)cfg.camera_smoothing / 10.0f;  /* time constant in ticks: 50 -> 5 ticks = 71 ms */
    float y_target = y, pitch_target = CAMERA_ANGLES[0];
    if (cfg.camera_smoothing > 0) {
        v->y = follow(v->y, y_target, dt, tau);
        v->pitch = v->pitch + wrap_angle(pitch_target - v->pitch) * (tau > 0 ? dt / (tau + dt) : 1.0f);
        v->roll = follow(v->roll, roll_target, dt, tau);
        v->yaw = v->yaw + wrap_angle((float)yaw16 - v->yaw) * (dt / (tau / 4.0f + dt));
    } else {
        v->y = y_target;
        v->pitch = pitch_target;
        v->roll = roll_target;
        v->yaw = yaw16;
    }
    v->last_time = now;
    if (cfg.debug_hold_pitch) {  /* stutter hunt H2: a diagnostic, never a fix */
        static int held_valid;
        static int16_t held;
        if (!held_valid) {
            held = CAMERA_ANGLES[0];
            held_valid = 1;
        }
        CAMERA_ANGLES[0] = held;
        frames_smoothed++;
        return;
    }
    if (cfg.camera_roll_fix || cfg.camera_smoothing > 0) {
        CAMERA_POS[1] = (int32_t)(v->y >= 0 ? v->y + 0.5f : v->y - 0.5f);
        CAMERA_ANGLES[0] = (int16_t)(int32_t)wrap_angle(v->pitch);
        CAMERA_ANGLES[1] = (int16_t)(int32_t)wrap_angle(v->yaw);
        CAMERA_ANGLES[2] = (int16_t)(int32_t)wrap_angle(v->roll);
        frames_smoothed++;
    }
    brr_tunnel_camera(record, CAMERA_POS, CAMERA_ANGLES);  /* tunnels.c: [camera] tunnels */
    brr_debug_camera_pin();  /* debug.c: [debug] camera_at */
}

/* After the race is drawn: put back the game's own last camera values. */
void brr_camera_restore(void)
{
    if (!have_game_values)
        return;
    memcpy(CAMERA_POS, game_pos, sizeof game_pos);
    memcpy(CAMERA_ANGLES, game_angles, sizeof game_angles);
    have_game_values = 0;
}

void brr_camera_before_draw(void) { have_game_values = 0; }

/* ---- The race camera's mouse, gathered per camera tick ([camera] mouse_per_tick; the Modern
 * renderer) ----
 * The race draw (race_draw 0x414DBC; the track preview's race_draw_scene 0x414B60) stores the
 * pointer's movement since the last drawn frame in mouse_move_x/_y, and every camera tick of the
 * next frame (the even ticks: camera_follow_mouse, camera_mouse_look, camera_control) turns the
 * camera by it. Above 35 frames a second, the movement of frames that run no even tick is
 * overwritten unused (at 144 fps about three quarters of it); below, it is used on each of the
 * frame's camera ticks, two or more times. Here each camera tick gets the movement since the
 * last camera tick instead, once: the same turn for the same movement at any frame rate, as at
 * 35 frames a second in 1996, when every frame ran exactly one camera tick. The buttons stay as
 * the draw reads them. */
#define MOUSE_POS_X  (*(volatile int16_t *)G_mouse_x)
#define MOUSE_POS_Y  (*(volatile int16_t *)G_mouse_y)
#define MOUSE_MOVE_X (*(volatile int16_t *)G_mouse_move_x)
#define MOUSE_MOVE_Y (*(volatile int16_t *)G_mouse_move_y)
#define SCREEN       (*(volatile uint16_t *)G_screen_current)
static int16_t gathered_from[2];  /* the pointer's position at the last camera tick */
static int32_t gather_last_tick = -1;

static int gather_on(void)
{
    return cfg.camera_mouse_per_tick && brr_renderer_active && (SCREEN == 0x80 || SCREEN == 0x10);
}

/* tests ([debug] log_mouse): the movement each camera tick uses, gathered or the game's own */
static void log_camera_tick_mouse(int32_t tick)
{
    if (cfg.debug_log_mouse && !(tick & 1) && (MOUSE_MOVE_X || MOUSE_MOVE_Y) && (SCREEN == 0x80 || SCREEN == 0x10))
        brr_log("mouse: camera tick at race tick %ld uses %d,%d%s", (long)tick, MOUSE_MOVE_X, MOUSE_MOVE_Y,
                gather_on() ? " (gathered)" : "");
}

/* render.c's brr_mouse_settle, while the race's first second (or a change of picture size)
 * holds the mouse still: movement up to now doesn't count */
void brr_mouse_gather_hold(void)
{
    gathered_from[0] = MOUSE_POS_X;
    gathered_from[1] = MOUSE_POS_Y;
}

/* before each race (and track preview) tick */
void brr_mouse_before_tick(void)
{
    int32_t tick = *GAME_TICK_COUNT;
    if (!gather_on()) {
        log_camera_tick_mouse(tick);
        return;
    }
    if (gather_last_tick < 0 || tick < gather_last_tick) {  /* a new screen: from here */
        brr_mouse_gather_hold();
        if (gather_last_tick < 0)
            brr_log("mouse: the race camera's mouse movement gathered and used once per camera tick");
    }
    gather_last_tick = tick;
    if (brr_mouse_held()) {  /* render.c: a race's first second, or cnc-ddraw's new coordinates */
        MOUSE_MOVE_X = MOUSE_MOVE_Y = 0;
        return;
    }
    if (tick & 1) {  /* no camera tick: nothing reads it */
        MOUSE_MOVE_X = MOUSE_MOVE_Y = 0;
        return;
    }
    MOUSE_MOVE_X = (int16_t)(MOUSE_POS_X - gathered_from[0]);
    MOUSE_MOVE_Y = (int16_t)(MOUSE_POS_Y - gathered_from[1]);
    brr_mouse_gather_hold();
    log_camera_tick_mouse(tick);
}
