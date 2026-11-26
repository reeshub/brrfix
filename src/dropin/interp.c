/* Smooth drawing without touching the physics. After each race tick, each vehicle's
 * drawn state (world position, angles, the bottom corners' heights) is compared with
 * the last snapshot; when it has changed, the old snapshot becomes "previous". Before
 * the race is drawn, a blend of previous and current (at the time of drawing, minus
 * a delay of two ticks, the physics step) is written into the vehicle records; after
 * drawing, the blended fields are put back exactly, so the physics never sees the
 * blend. (The draw itself also writes each vehicle's model set, +0x13 and +0x18..+0x57:
 * outside, cockpit or wreck, chosen by the view and the damage. That is the game's own
 * render state and is left as the draw wrote it, as in the original.)
 * With the Modern renderer the blend rounds to the nearest unit instead of toward zero, and
 * ([interpolation] curve) follows a curve through the last three physics steps instead of the
 * straight line between the last two: a cubic Hermite segment whose end slopes are those of
 * the parabola through the three, limited (Fritsch-Carlson) so that it never leaves the range
 * between the two samples it joins. Speed then changes smoothly between steps instead of
 * jumping at each one; steady motion is drawn exactly as before.
 * Also writes the optional verification logs: per-tick vehicle state (BRRFIX-STATE.CSV)
 * and per-frame camera (BRRFIX-CAMERA.CSV). */
#include "brrfix.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define WHEELS 8
#define TELEPORT 4000  /* world units between snapshots: a reset, not motion */

struct look {
    int32_t pos[3];        /* +0x000 world position */
    int16_t angle[3];      /* +0x00C angles */
    int32_t wheel[WHEELS]; /* +0x252, every 8 bytes: the bottom four corners' y and ground height */
};

struct sample {
    int valid;
    int steps;                 /* distinct samples held, up to 3 (older, prev, cur) */
    struct look older, prev, cur;
    int32_t older_tick, prev_tick, cur_tick;
};

static struct sample samples[GAME_VEHICLE_COUNT];
static struct look saved[GAME_VEHICLE_COUNT];

/* The follow camera (mode 4, the default) keeps its own position in its record
 * (+2/+6/+0xA), moved during the tick by camera_mode4_tick; the draw only aims it at
 * the vehicle. That position is interpolated too, and put back after the draw. Other
 * modes compute their position from the (blended) vehicle while drawing. */
static const uint32_t camera_records[2] = {G_camera_view1, G_camera_view2};
struct cam_sample {
    int valid;
    int steps;
    int32_t older[3], prev[3], cur[3];
    int32_t older_tick, prev_tick, cur_tick;
};
static struct cam_sample cams[2];
static int32_t cam_saved[2][3];
static int cam_saved_valid[2];
/* Modern renderer: the follow camera's extra delay, in ticks. At a race's start (and after a
 * respot) its rope shortens on every second camera tick only, so it moves every 4 ticks, and
 * a blend over the usual 2 ticks moved it half the time and held it the other half. While it
 * moves every 3 or 4 ticks it is drawn 1 or 2 ticks later still, so its blend spans the whole
 * gap; the delay changes by at most a quarter of a tick per tick, so there's no jump. */
static float cam_lag[2], cam_lag_when[2];

/* Modern renderer: the other views' settings. The camera ticks (35 a second) ease the orbit
 * views' shown pitch, yaw, look offsets and distance (+0x1E-+0x26) and, in mode 0, the yaw
 * (+0x10); the in-car view's look offsets (the mouse, the nod after a crash) and the smooth moves
 * between views (mode 5, F3) the same. Each frame places the camera from them, so those views
 * moved in tick steps. They are blended between the last two camera ticks like the follow
 * camera's position, for modes 0, 1, 2 and 5, and put back after the draw (unless the draw
 * itself wrote a field). A change of more than 45 degrees or 1,024 units in one camera tick is
 * a cut, drawn as it is. */
#define VIEW_FIELDS 6
static const uint8_t view_field[VIEW_FIELDS] = {0x10, 0x1E, 0x20, 0x22, 0x24, 0x26};  /* the last a distance */
struct view_sample {
    int valid, mode;
    uint32_t vehicle;  /* the truck watched (+0x40): another one is a cut */
    int16_t prev[VIEW_FIELDS], cur[VIEW_FIELDS];
    int32_t prev_tick, cur_tick;
};
static struct view_sample views[2];
static int16_t view_saved[2][VIEW_FIELDS], view_written[2][VIEW_FIELDS];
static int view_saved_valid[2];
static uint32_t n_views_blended;

static int camera_mode(int c) { return *(uint16_t *)camera_records[c]; }
static void view_read(int c, int16_t out[VIEW_FIELDS])
{
    for (int k = 0; k < VIEW_FIELDS; k++)
        out[k] = *(int16_t *)(camera_records[c] + view_field[k]);
}
static void camera_pos(int c, int32_t out[3]) { memcpy(out, (void *)(camera_records[c] + 2), 12); }
static void set_camera_pos(int c, const int32_t in[3]) { memcpy((void *)(camera_records[c] + 2), in, 12); }
static int saved_valid[GAME_VEHICLE_COUNT];
static uint8_t changed_offsets[GAME_VEHICLE_SIZE];  /* restore check: offsets the draw changed */
static uint8_t before_draw_copy[GAME_VEHICLE_COUNT][GAME_VEHICLE_SIZE];
static int32_t last_tick_seen = -1;
static FILE *state_csv, *camera_csv;
static uint32_t frames_drawn, restore_problems;
/* why vehicles were or weren't blended, reported every 1,400 race frames */
static uint32_t n_blended, n_inactive, n_changed, n_current, n_teleport, n_curved;

static uint8_t *vehicle(int i) { return (uint8_t *)(GAME_VEHICLES + (uint32_t)i * GAME_VEHICLE_SIZE); }
static int active(int i) { return *(int16_t *)(vehicle(i) + 0x26) >= 0; }

static void read_look(int i, struct look *out)
{
    uint8_t *v = vehicle(i);
    memset(out, 0, sizeof *out);  /* padding too, for memcmp */
    memcpy(out->pos, v, 12);
    memcpy(out->angle, v + 0x0C, 6);
    for (int w = 0; w < WHEELS; w++)
        memcpy(&out->wheel[w], v + 0x252 + 8 * w, 4);
}

static void write_look(int i, const struct look *in)
{
    uint8_t *v = vehicle(i);
    memcpy(v, in->pos, 12);
    memcpy(v + 0x0C, in->angle, 6);
    for (int w = 0; w < WHEELS; w++)
        memcpy(v + 0x252 + 8 * w, &in->wheel[w], 4);
}

static int32_t lerp32(int32_t a, int32_t b, float t) { return a + (int32_t)((float)(b - a) * t); }
static int16_t lerp_angle(int16_t a, int16_t b, float t)
{
    int16_t d = (int16_t)(b - a);  /* shortest way round */
    return (int16_t)(a + (int16_t)((float)d * t));
}

/* The Modern renderer's blend (see the top): rounded to the nearest unit */
static int32_t nearest(float x) { return (int32_t)(x >= 0.0f ? x + 0.5f : x - 0.5f); }

struct curve {
    int on;     /* the three samples are evenly spaced: the curve, else the straight line */
    float u;    /* where the drawn moment falls between prev (0) and cur (1) */
    float h01, h10, h11;  /* the Hermite weights at u */
};

/* How far from prev toward cur (0 to 1) the value is drawn: before = older - prev, delta =
 * cur - prev. The slopes, in units of the segment, are the parabola's through the three samples
 * (at prev (cur - older) / 2, at cur (3 cur - 4 prev + older) / 2), kept to the region where
 * the segment can't turn back or overshoot (Fritsch and Carlson, 1980) */
static float curve_part(const struct curve *c, float before, float delta)
{
    if (!c->on || delta == 0.0f)
        return c->u;
    float a = (delta - before) * 0.5f / delta, b = (3.0f * delta + before) * 0.5f / delta;
    if (a < 0.0f)
        a = 0.0f;
    if (b < 0.0f)
        b = 0.0f;
    float r = a * a + b * b;
    if (r > 9.0f) {
        float k = 3.0f / (float)sqrt(r);
        a *= k;
        b *= k;
    }
    return c->h01 + a * c->h10 + b * c->h11;
}

static int32_t blend32(const struct curve *c, int32_t older, int32_t prev, int32_t cur)
{
    int32_t delta = cur - prev;
    return prev + nearest((float)delta * curve_part(c, (float)(older - prev), (float)delta));
}

static int16_t blend_angle(const struct curve *c, int16_t older, int16_t prev, int16_t cur)
{
    int16_t delta = (int16_t)(cur - prev), before = (int16_t)(older - prev);  /* the short way round */
    struct curve line = *c;
    if (delta > 0x2000 || delta < -0x2000 || before > 0x2000 || before < -0x2000)
        line.on = 0;  /* a flip end over end turns yaw and roll by half a turn at once */
    return (int16_t)(prev + nearest((float)delta * curve_part(&line, (float)before, (float)delta)));
}

static void curve_at(struct curve *c, float u, int on)
{
    float u2 = u * u, u3 = u2 * u;
    c->on = on && cfg.interp_curve;
    c->u = u;
    c->h01 = 3.0f * u2 - 2.0f * u3;
    c->h10 = u3 - 2.0f * u2 + u;
    c->h11 = u3 - u2;
}

static uint32_t fnv1a(const uint8_t *p, size_t n)
{
    uint32_t h = 2166136261u;
    while (n--)
        h = (h ^ *p++) * 16777619u;
    return h;
}

void brr_interp_setup(void)
{
    char path[MAX_PATH];
    if (!brr_patched)
        return;
    if (cfg.log_state) {
        brr_path_beside_dll(path, sizeof path, "BRRFIX-STATE.CSV");
        state_csv = fopen(path, "w");
        if (state_csv)
            fprintf(state_csv, "tick,slot,state,x,y,z,o1,o2,o3,fwd,side,spin1,spin2,spin3,contacts,record_fnv1a\n");
    }
    if (cfg.fix_interpolation && brr_renderer_active)
        brr_log("interpolation: the Modern renderer's blend, rounded to the nearest unit%s",
                cfg.interp_curve ? ", on a curve through the last three physics steps" : "");
    if (cfg.log_camera) {
        brr_path_beside_dll(path, sizeof path, "BRRFIX-CAMERA.CSV");
        camera_csv = fopen(path, "w");
        if (camera_csv)
            fprintf(camera_csv, "frame,qpc_us,tick_count,fraction_milli,cam_x,cam_y,cam_z,cam_a1,cam_a2,cam_a3,cam_mode,cam_vehicle,drawn_x,drawn_z,"
                                "drawn_y,drawn_a1,drawn_a2,drawn_a3,cam_lag_milli\n");
    }
}

void brr_interp_close(void)
{
    if (brr_patched && cfg.fix_interpolation)
        brr_log("interpolation: %lu race frames drawn; restore check: %lu vehicle offsets changed by the draw",
                (unsigned long)frames_drawn, (unsigned long)restore_problems);
    if (state_csv) { fclose(state_csv); state_csv = NULL; }
    if (camera_csv) { fclose(camera_csv); camera_csv = NULL; }
}

static void log_state(int32_t tick)
{
    for (int i = 0; i < GAME_VEHICLE_COUNT; i++) {
        if (!active(i))
            continue;
        uint8_t *v = vehicle(i);
        fprintf(state_csv, "%ld,%d,%d,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%d,%08lx\n",
                (long)tick, i, *(int16_t *)(v + 0x30),
                (long)*(int32_t *)(v + 0x242), (long)*(int32_t *)(v + 0x246), (long)*(int32_t *)(v + 0x24A),
                (long)*(int32_t *)(v + 0x224), (long)*(int32_t *)(v + 0x228), (long)*(int32_t *)(v + 0x22C),
                (long)*(int32_t *)(v + 0x23A), (long)*(int32_t *)(v + 0x23E),
                (long)*(int32_t *)(v + 0x218), (long)*(int32_t *)(v + 0x21C), (long)*(int32_t *)(v + 0x220),
                *(uint16_t *)(v + 0x2D7), (unsigned long)fnv1a(v, GAME_VEHICLE_SIZE));
    }
}

static int race_reached;

/* After every race tick (hooks.c, the race's hook points) */
void brr_interp_after_tick(void)
{
    int32_t tick = *GAME_TICK_COUNT;
    if (tick < last_tick_seen) {  /* a new race screen: start again */
        memset(samples, 0, sizeof samples);
        memset(cams, 0, sizeof cams);
        memset(cam_lag, 0, sizeof cam_lag);
        brr_log("interpolation: race screen restarted at tick %ld", (long)tick);
    }
    last_tick_seen = tick;
    if (!race_reached) {
        race_reached = 1;
        brr_log("race: first race tick (tick %ld)", (long)tick);
    }
    if (cfg.debug_dump_count > 0 && tick >= cfg.debug_dump_tick && tick < cfg.debug_dump_tick + cfg.debug_dump_count) {
        /* diagnostic: every vehicle record, raw, after this tick (BRRFIX-RECORDS.BIN: tick, then the records) */
        char path[MAX_PATH];
        FILE *f;
        brr_path_beside_dll(path, sizeof path, "BRRFIX-RECORDS.BIN");
        f = fopen(path, tick == cfg.debug_dump_tick ? "wb" : "ab");
        if (f) {
            fwrite(&tick, sizeof tick, 1, f);
            fwrite(vehicle(0), GAME_VEHICLE_SIZE, GAME_VEHICLE_COUNT, f);
            fclose(f);
        }
    }
    if (cfg.debug_camera_mode >= 0 && cfg.debug_camera_mode <= 5)
        *(uint16_t *)camera_records[0] = (uint16_t)cfg.debug_camera_mode;  /* as a finished view change does */
    if (state_csv)
        log_state(tick);
    if (!cfg.fix_interpolation)
        return;
    for (int c = 0; c < 2 && brr_renderer_active; c++) {
        struct view_sample *v = &views[c];
        int16_t now[VIEW_FIELDS];
        view_read(c, now);
        uint32_t watched = *(uint32_t *)(camera_records[c] + 0x40);
        if (!v->valid || v->mode != camera_mode(c) || v->vehicle != watched || tick < v->cur_tick) {
            v->valid = 1;
            v->mode = camera_mode(c);
            v->vehicle = watched;
            memcpy(v->prev, now, sizeof now);
            memcpy(v->cur, now, sizeof now);
            v->prev_tick = v->cur_tick = tick;
        } else if (memcmp(now, v->cur, sizeof now) != 0) {
            memcpy(v->prev, v->cur, sizeof now);
            v->prev_tick = v->cur_tick;
            memcpy(v->cur, now, sizeof now);
            v->cur_tick = tick;
        }
    }
    for (int c = 0; c < 2; c++) {
        struct cam_sample *s = &cams[c];
        int32_t now[3];
        camera_pos(c, now);
        if (!s->valid) {
            s->valid = 1;
            s->steps = 1;
            memcpy(s->prev, now, 12);
            memcpy(s->cur, now, 12);
            s->prev_tick = s->cur_tick = tick;
        } else if (memcmp(now, s->cur, 12) != 0) {
            memcpy(s->older, s->prev, 12);
            s->older_tick = s->prev_tick;
            memcpy(s->prev, s->cur, 12);
            s->prev_tick = s->cur_tick;
            memcpy(s->cur, now, 12);
            s->cur_tick = tick;
            if (s->steps < 3)
                s->steps++;
        }
    }
    for (int i = 0; i < GAME_VEHICLE_COUNT; i++) {
        struct sample *s = &samples[i];
        struct look now;
        if (!active(i)) {
            s->valid = 0;
            continue;
        }
        read_look(i, &now);
        if (!s->valid) {
            s->valid = 1;
            s->steps = 1;
            s->prev = s->cur = now;
            s->prev_tick = s->cur_tick = tick;
        } else if (memcmp(now.pos, s->cur.pos, sizeof now.pos) != 0 ||
                   memcmp(now.angle, s->cur.angle, sizeof now.angle) != 0) {
            /* a physics step (position and angles change only then; the corner values
             * change on other ticks too, so they don't count as a new step) */
            s->older = s->prev;
            s->older_tick = s->prev_tick;
            s->prev = s->cur;
            s->prev_tick = s->cur_tick;
            s->cur = now;
            s->cur_tick = tick;
            if (s->steps < 3)
                s->steps++;
        } else {
            memcpy(s->cur.wheel, now.wheel, sizeof now.wheel);
        }
    }
}

/* Before race_draw (hooks.c, after the fine angles, the camera and the debug tools) */
void brr_interp_before_draw(void)
{
    frames_drawn++;
    if (cfg.check_restore)
        for (int i = 0; i < GAME_VEHICLE_COUNT; i++)
            memcpy(before_draw_copy[i], vehicle(i), GAME_VEHICLE_SIZE);
    if (!cfg.fix_interpolation)
        return;
    /* the moment being drawn, in ticks since the race screen started */
    float shown = (float)*GAME_TICK_COUNT + brr_clock_frame_fraction()
                - (float)cfg.interp_delay_milli / 1000.0f;
    for (int i = 0; i < GAME_VEHICLE_COUNT; i++) {
        struct sample *s = &samples[i];
        saved_valid[i] = 0;
        if (!s->valid || !active(i)) {
            n_inactive++;
            continue;
        }
        struct look now;
        read_look(i, &now);
        if (memcmp(&now, &s->cur, sizeof now) != 0) {
            n_changed++;
            continue;
        }  /* changed outside the tick (e.g. a reset): draw it as it is */
        int32_t t0 = s->prev_tick, t1 = s->cur_tick;
        if (t1 - t0 > 2)
            t0 = t1 - 2;  /* it had been still: it started moving one physics step ago */
        if (t1 <= t0 || shown >= (float)t1) {
            n_current++;
            continue;
        }  /* nothing to blend: the current state is right */
        float t = shown <= (float)t0 ? 0.0f : (shown - (float)t0) / (float)(t1 - t0);
        const struct look *a = &s->prev, *b = &s->cur;
        int teleport = 0, older_jump = 0;
        for (int k = 0; k < 3; k++) {
            int32_t d = b->pos[k] - a->pos[k], e = a->pos[k] - s->older.pos[k];
            teleport |= d > TELEPORT || d < -TELEPORT;
            older_jump |= e > TELEPORT || e < -TELEPORT;
        }
        if (teleport) {
            n_teleport++;
            continue;
        }
        n_blended++;
        struct look blend;
        memset(&blend, 0, sizeof blend);
        if (brr_renderer_active) {
            /* the curve needs three steps evenly spaced (not a start from rest) */
            struct curve c;
            curve_at(&c, t, s->steps >= 3 && !older_jump && t0 == s->prev_tick
                            && s->prev_tick - s->older_tick == t1 - t0);
            n_curved += c.on;
            for (int k = 0; k < 3; k++) {
                blend.pos[k] = blend32(&c, s->older.pos[k], a->pos[k], b->pos[k]);
                blend.angle[k] = blend_angle(&c, s->older.angle[k], a->angle[k], b->angle[k]);
            }
            for (int w = 0; w < WHEELS; w++)
                blend.wheel[w] = blend32(&c, s->older.wheel[w], a->wheel[w], b->wheel[w]);
        } else {
            for (int k = 0; k < 3; k++) {
                blend.pos[k] = lerp32(a->pos[k], b->pos[k], t);
                blend.angle[k] = lerp_angle(a->angle[k], b->angle[k], t);
            }
            for (int w = 0; w < WHEELS; w++)
                blend.wheel[w] = lerp32(a->wheel[w], b->wheel[w], t);
        }
        saved[i] = now;
        saved_valid[i] = 1;
        write_look(i, &blend);
    }
    for (int c = 0; c < 2; c++) {
        struct cam_sample *s = &cams[c];
        cam_saved_valid[c] = 0;
        int32_t now[3];
        camera_pos(c, now);
        int32_t gap = s->cur_tick - s->prev_tick;
        int even = s->valid && s->steps >= 3 && s->prev_tick - s->older_tick == gap;
        float shown_c = shown;
        if (brr_renderer_active) {  /* the swoop's extra delay (above) */
            float when = (float)*GAME_TICK_COUNT + brr_clock_frame_fraction();
            float target = camera_mode(c) == 4 && even && (gap == 3 || gap == 4) ? (float)(gap - 2) : 0.0f;
            float step = when - cam_lag_when[c];
            step = step >= 0.0f && step < 8.0f ? 0.25f * step : 2.0f;
            cam_lag_when[c] = when;
            cam_lag[c] = cam_lag[c] < target ? (cam_lag[c] + step < target ? cam_lag[c] + step : target)
                                             : (cam_lag[c] - step > target ? cam_lag[c] - step : target);
            shown_c = shown - cam_lag[c];
        }
        if (!s->valid || camera_mode(c) != 4 || memcmp(now, s->cur, 12) != 0)
            continue;
        int32_t t0 = s->prev_tick, t1 = s->cur_tick;
        if (t1 - t0 > 2 && !(brr_renderer_active && even && gap <= 4))
            t0 = t1 - 2;
        if (t1 <= t0 || shown_c >= (float)t1)
            continue;
        float t = shown_c <= (float)t0 ? 0.0f : (shown_c - (float)t0) / (float)(t1 - t0);
        int32_t blend[3];
        int jump = 0, older_jump = 0;
        for (int k = 0; k < 3; k++) {
            int32_t d = s->cur[k] - s->prev[k], e = s->prev[k] - s->older[k];
            jump |= d > TELEPORT || d < -TELEPORT;
            older_jump |= e > TELEPORT || e < -TELEPORT;
            blend[k] = lerp32(s->prev[k], s->cur[k], t);
        }
        if (jump)
            continue;
        if (brr_renderer_active) {
            struct curve cv;
            curve_at(&cv, t, even && !older_jump && t0 == s->prev_tick);
            for (int k = 0; k < 3; k++)
                blend[k] = blend32(&cv, s->older[k], s->prev[k], s->cur[k]);
        }
        memcpy(cam_saved[c], now, 12);
        cam_saved_valid[c] = 1;
        set_camera_pos(c, blend);
    }
    for (int c = 0; c < 2 && brr_renderer_active; c++) {
        struct view_sample *v = &views[c];
        int mode = camera_mode(c);
        int16_t now[VIEW_FIELDS], blend[VIEW_FIELDS];
        view_saved_valid[c] = 0;
        if (!v->valid || v->mode != mode || v->vehicle != *(uint32_t *)(camera_records[c] + 0x40)
            || (mode != 0 && mode != 1 && mode != 2 && mode != 5))
            continue;
        view_read(c, now);
        if (memcmp(now, v->cur, sizeof now) != 0)
            continue;
        int32_t t0 = v->prev_tick, t1 = v->cur_tick;
        if (t1 - t0 > 2)
            t0 = t1 - 2;
        if (t1 <= t0 || shown >= (float)t1)
            continue;
        float t = shown <= (float)t0 ? 0.0f : (shown - (float)t0) / (float)(t1 - t0);
        int cut = 0;
        for (int k = 0; k < VIEW_FIELDS; k++) {
            int32_t d = k == VIEW_FIELDS - 1 ? (int32_t)v->cur[k] - v->prev[k] : (int16_t)(v->cur[k] - v->prev[k]);
            cut |= k == VIEW_FIELDS - 1 ? d > 0x1000 || d < -0x1000 : d > 0x2000 || d < -0x2000;
            blend[k] = k == 0 && mode != 0 ? now[k] : (int16_t)(v->prev[k] + nearest((float)d * t));
        }
        if (cut)
            continue;
        for (int k = 0; k < VIEW_FIELDS; k++)
            *(int16_t *)(camera_records[c] + view_field[k]) = blend[k];
        memcpy(view_saved[c], now, sizeof now);
        memcpy(view_written[c], blend, sizeof blend);
        view_saved_valid[c] = 1;
        n_views_blended++;
    }
}

/* After race_draw: put the true values back, and optionally check that the draw left
 * the vehicle records exactly as they were (hooks.c: after the debug tools' frame capture) */
void brr_interp_after_draw(void)
{
    uint8_t *camera = (uint8_t *)G_camera_view1;  /* camera_view1 */
    uint32_t followed = *(uint32_t *)(camera + 0x40);
    int slot = (followed >= GAME_VEHICLES && followed < GAME_VEHICLES + GAME_VEHICLE_COUNT * GAME_VEHICLE_SIZE)
             ? (int)((followed - GAME_VEHICLES) / GAME_VEHICLE_SIZE) : -1;
    int32_t drawn_x = slot >= 0 ? *(int32_t *)vehicle(slot) : 0;
    int32_t drawn_y = slot >= 0 ? *(int32_t *)(vehicle(slot) + 4) : 0;
    int32_t drawn_z = slot >= 0 ? *(int32_t *)(vehicle(slot) + 8) : 0;
    int16_t drawn_angle[3] = {0, 0, 0};
    if (slot >= 0)
        memcpy(drawn_angle, vehicle(slot) + 0x0C, 6);
    if ((cfg.fix_interpolation || cfg.fine_angles) && frames_drawn % 1400 == 0) {
        brr_fine_angles_report();
        brr_log("interpolation: last 1400 frames: vehicles blended %lu (on the curve %lu), current %lu, "
                "changed outside a tick %lu, inactive %lu, jumped %lu; other views' settings blended %lu",
                (unsigned long)n_blended, (unsigned long)n_curved, (unsigned long)n_current,
                (unsigned long)n_changed, (unsigned long)n_inactive, (unsigned long)n_teleport,
                (unsigned long)n_views_blended);
        n_blended = n_current = n_changed = n_inactive = n_teleport = n_curved = n_views_blended = 0;
    }
    for (int i = 0; i < GAME_VEHICLE_COUNT; i++)
        if (saved_valid[i]) {
            write_look(i, &saved[i]);
            saved_valid[i] = 0;
        }
    for (int c = 0; c < 2; c++)
        if (cam_saved_valid[c]) {
            set_camera_pos(c, cam_saved[c]);
            cam_saved_valid[c] = 0;
        }
    for (int c = 0; c < 2; c++)
        if (view_saved_valid[c]) {
            for (int k = 0; k < VIEW_FIELDS; k++) {
                int16_t *field = (int16_t *)(camera_records[c] + view_field[k]);
                if (*field == view_written[c][k])  /* else the draw wrote it: its own value stays */
                    *field = view_saved[c][k];
            }
            view_saved_valid[c] = 0;
        }
    if (camera_csv) {
        int32_t *pos = (int32_t *)GAME_CAMERA_POS;
        int16_t *ang = (int16_t *)GAME_CAMERA_ANGLES;
        int64_t us = brr_qpc() * 1000000 / brr_qpc_freq();
        fprintf(camera_csv, "%lu,%lld,%ld,%lu,%ld,%ld,%ld,%d,%d,%d,%d,%d,%ld,%ld,%ld,%d,%d,%d,%d\n",
                (unsigned long)frames_drawn, (long long)us, (long)*GAME_TICK_COUNT,
                (unsigned long)(brr_clock_frame_fraction() * 1000.0f), (long)pos[0], (long)pos[1],
                (long)pos[2], ang[0], ang[1], ang[2], *(uint16_t *)camera, slot, (long)drawn_x,
                (long)drawn_z, (long)drawn_y, drawn_angle[0], drawn_angle[1], drawn_angle[2],
                (int)(cam_lag[0] * 1000.0f));
    }
    if (cfg.check_restore) {
        for (int i = 0; i < GAME_VEHICLE_COUNT; i++)
            for (uint32_t b = 0; b < GAME_VEHICLE_SIZE; b++)
                if (vehicle(i)[b] != before_draw_copy[i][b] && !changed_offsets[b]) {
                    changed_offsets[b] = 1;
                    restore_problems++;
                    brr_log("restore check: frame %lu: the draw changed vehicle %d byte +0x%03lX "
                            "(first time this offset changed)", (unsigned long)frames_drawn, i,
                            (unsigned long)b);
                }
    }
}
