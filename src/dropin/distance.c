/* The landscape drawn further than the game's 64x64 visible-area grid allows
 * (Phase 3e; KNOWLEDGE "How far the draw distance can go").
 *
 * The game draws the ground near the camera as before (render_view's own steps, with the
 * vision distance at 25, the most its grid holds: site render_view_entry). Then, at its call
 * to the landscape walk (site landscape_walk_call), we add the squares further out, up to
 * [display] max_draw_distance, in extra passes that reuse the game's own code:
 *   - which squares: those in front of the camera, within its field of view and the far
 *     distance, that the near pass didn't draw (from the game's camera matrix);
 *   - for each 61x61 window over them, nearest first: the grid (0x44BA14) filled with those
 *     squares, the camera-space tables rebuilt by the game's FUN_0041D24C with the camera's
 *     square shifted to the window's centre, and the game's walk loop (from 0x41D618, which
 *     skips its first step: that would start the landscape's records again).
 * Corners shared with the near pass come out identical (the shift is whole squares of 512
 * units, and 512 / 8 divides exactly), so there are no cracks between the passes. The game's
 * own check that its list of polygon records isn't full (0x523980) still stops the drawing.
 */
#include "brrfix.h"
#include <math.h>
#include <string.h>

#define GRID_PTR      (*(uint8_t *volatile *)(G_landscape_grid_view + GF_view_buffer))  /* 64x64 bytes: 0x80 + ring = drawn */
#define DETAIL_LEVEL  (*(volatile int32_t *)G_detail_level)  /* the vision distance */
#define LIST_WRITE    (*(volatile uint32_t *)G_display_list_next)  /* next polygon record */
#define LIST_LIMIT    brr_record_limit                  /* the walk's own limit (site record_limit) */
#define BOUND_X_MIN   (*(volatile int32_t *)G_landscape_grid_x_min)   /* the walk's grid bounds */
#define BOUND_X_MAX   (*(volatile int32_t *)G_landscape_grid_x_max)
#define BOUND_Y_MIN   (*(volatile int32_t *)G_landscape_grid_y_min)
#define BOUND_Y_MAX   (*(volatile int32_t *)G_landscape_grid_y_max)
#define MAP_X_FIRST   (*(volatile int16_t *)G_landscape_map_x_first)   /* map square of BOUND_X_MIN */
#define MAP_X_LAST    (*(volatile int16_t *)G_landscape_map_x_last)
#define MAP_Y_FIRST   (*(volatile int16_t *)G_landscape_map_y_first)   /* map square of BOUND_Y_MIN */
#define MAP_Y_LAST    (*(volatile int16_t *)G_landscape_map_y_last)
#define CAMERA_X      (*(volatile int32_t *)(GAME_CAMERA_POS + 0))
#define CAMERA_Z      (*(volatile int32_t *)(GAME_CAMERA_POS + 8))
#define ENGINE_CAMERA ((volatile int32_t *)G_camera_position)    /* x, y, z */
#define ENGINE_MATRIX ((volatile int32_t *)G_camera_matrix)    /* rows: camera x, y, z */
#define FOCAL_X       (*(volatile int32_t *)G_proj_scale_x)
#define HALF_WIDTH    (*(volatile int32_t *)G_view_centre_x)

#define REACH 94                    /* squares either side of the camera considered (60 x 1.5 + 4) */
#define SIDE (2 * REACH + 1)
#define WINDOW 61                   /* squares per window side: grid 1..61, corners up to 62 */
/* The squares wanted beyond the near pass: their centres up to SIDE_SPARE units outside the
 * field of view's sides and from NEAREST deep (the director, 2026-11-28: ground still popped in
 * at the screen's edges on Kenya's tight turns; 2 squares and 2 squares out before) */
#define SIDE_SPARE 1536.0           /* 3 squares */
#define NEAREST    (-256.0)         /* half a square behind the camera: a square's front still shows */

/* The display list's two buffers, bigger (patch group big_lists, always with the Modern renderer; sites
 * record_* and node_*): the game's 2,000 landscape records of 0xBD bytes (0x4CA430; its walk
 * stops 64 short, at 1,936) and its 999 object nodes of 17 bytes (0x5268D1-0x52AB28). At 44
 * squares in 16:9 the records were 93% full; at 60 they would run out. The list's sentinel
 * (0x5268C0) and the 100 shadow polygons (0x52AB28) stay where they are. */
uint8_t brr_records[BRR_RECORDS * 0xBD];
uint8_t brr_nodes[BRR_NODES * 17];
uint32_t brr_record_limit = ((uint32_t)G_display_records + 1936 * 0xBD);  /* the game's until the sites are patched */

uint32_t brr_landscape_walk_fn = G_landscape_walk, brr_landscape_walk_loop = (G_landscape_walk + 0x34);
uint32_t brr_landscape_tables_fn = G_landscape_camera_tables;
int brr_far_distance;               /* squares; 0 = no far passes */
int brr_far_shift_x, brr_far_shift_z;  /* during a far window's walk: its camera square's shift (fog.c's ground lighting) */

static uint8_t near_drawn[SIDE][SIDE], wanted[SIDE][SIDE];  /* [dz][dx], + REACH; wanted: its ring, or 0 */
uint32_t brr_edge_squares;          /* squares added within 8 squares (the near area's sides), for the log */
static int64_t far_t_choose, far_t_setup, far_t_walk;  /* the far passes' time, for the clock log's report */
static uint32_t far_frames, far_windows, far_squares, far_records;

/* ---- which squares: in front, within the far distance and the field of view ----
 * Each square is tested by the same expressions as ever (square_wanted, the same doubles in the
 * same order), but only where its row can pass: the tests are linear along a row, so each row's
 * possible squares are an interval, worked out once per row and widened by 3 squares. Testing
 * all 189 x 189 squares took about 6 ms a frame under this compiler (its slow double-to-int
 * conversion and a square root per square). [debug] far_check=1 tests every square as before
 * too, each frame, and logs any difference. */
struct cone {
    int square_x, square_z, ring;
    int32_t m[9], cam[3];
    double row_x, row_z, ratio, nearest, furthest;
};

static uint8_t ring_of[REACH + 1][REACH + 1];  /* a square's ring, by |dz| and |dx| */
static int ring_ready;

static int cone_setup(struct cone *v, int square_x, int square_z, int ring)
{
    int i;
    for (i = 0; i < 9; i++)
        v->m[i] = ENGINE_MATRIX[i];
    for (i = 0; i < 3; i++)
        v->cam[i] = ENGINE_CAMERA[i];
    v->square_x = square_x;
    v->square_z = square_z;
    v->ring = ring;
    /* centre in front (or just behind), within the far distance and the field of view (with
     * SIDE_SPARE at the sides), from the game's camera matrix */
    v->row_x = sqrt((double)v->m[0] * v->m[0] + (double)v->m[1] * v->m[1] + (double)v->m[2] * v->m[2]);
    v->row_z = sqrt((double)v->m[6] * v->m[6] + (double)v->m[7] * v->m[7] + (double)v->m[8] * v->m[8]);
    if (v->row_x <= 0 || v->row_z <= 0)
        return 0;
    v->ratio = (double)HALF_WIDTH / FOCAL_X;
    /* from NEAREST, so that wider views get the sides the near pass's 4:3-shaped area leaves
     * out, even turning (it was 2 squares, before that 8, and before that ring - 6, 19); each
     * square drawn by its own distance's routine (the near ones with near-plane clipping) */
    v->nearest = NEAREST;
    v->furthest = brr_far_distance * 512.0 + 256;
    if (!ring_ready) {
        int a, b;
        for (a = 0; a <= REACH; a++)
            for (b = 0; b <= REACH; b++)
                ring_of[a][b] = (uint8_t)(int)(sqrt((double)b * b + (double)a * a) + 0.5);
        ring_ready = 1;
    }
    return 1;
}

/* One square: 0x80 + its ring if wanted, else 0 (and its centre's depth) */
static uint8_t square_wanted(const struct cone *v, int dx, int dz, double *depth_out)
{
    double rel_z = (double)(v->square_z + dz) * 512 + 256 - v->cam[2];
    double rel_y = -(double)v->cam[1];
    double rel_x = (double)(v->square_x + dx) * 512 + 256 - v->cam[0];
    double depth = (v->m[6] * rel_x + v->m[7] * rel_y + v->m[8] * rel_z) / v->row_z;
    double side = (v->m[0] * rel_x + v->m[1] * rel_y + v->m[2] * rel_z) / v->row_x;
    int square_ring;
    *depth_out = depth;
    if (!(depth >= v->nearest && depth <= v->furthest && fabs(side) <= depth * v->ratio + SIDE_SPARE))
        return 0;
    square_ring = ring_of[dz < 0 ? -dz : dz][dx < 0 ? -dx : dx];
    if (square_ring > v->ring)
        square_ring = v->ring;
    return (uint8_t)(0x80 | square_ring);
}

/* The nearest whole number, without the library's slow conversion (|v| < 2^31) */
static int32_t round_whole(double v)
{
    union { double d; int32_t i[2]; } u;
    u.d = v + 6755399441055744.0;
    return u.i[0];
}

/* k dx <= m narrows [lo, hi]; 0 if no dx in the area can pass. Slopes under 0.01 a square
 * move the test by under one unit across the area, so they're left to the squares' own test. */
static int narrow(double k, double m, double *lo, double *hi)
{
    if (k > 0.01) {
        double t = m / k;
        if (t < *hi) *hi = t;
    } else if (k < -0.01) {
        double t = m / k;
        if (t > *lo) *lo = t;
    } else if (m < -2.0)
        return 0;
    return 1;
}

/* A row's squares that can pass, widened by 3: 0 if none */
static int row_span(const struct cone *v, int dz, int *lo_out, int *hi_out)
{
    double rel_z = (double)(v->square_z + dz) * 512 + 256 - v->cam[2];
    double rel_y = -(double)v->cam[1];
    double rel_x = (double)v->square_x * 512 + 256 - v->cam[0];
    /* along the row: depth = b + a dx, side = e + c dx */
    double b = (v->m[6] * rel_x + v->m[7] * rel_y + v->m[8] * rel_z) / v->row_z, a = v->m[6] * 512.0 / v->row_z;
    double e = (v->m[0] * rel_x + v->m[1] * rel_y + v->m[2] * rel_z) / v->row_x, c = v->m[0] * 512.0 / v->row_x;
    double lo = -REACH, hi = REACH;
    if (!narrow(-a, b - v->nearest, &lo, &hi) || !narrow(a, v->furthest - b, &lo, &hi)
        || !narrow(c - v->ratio * a, SIDE_SPARE + v->ratio * b - e, &lo, &hi)
        || !narrow(-c - v->ratio * a, SIDE_SPARE + v->ratio * b + e, &lo, &hi))
        return 0;
    if (lo > hi + 6)
        return 0;
    *lo_out = lo <= -REACH ? -REACH : round_whole(lo) - 3;
    *hi_out = hi >= REACH ? REACH : round_whole(hi) + 3;
    if (*lo_out < -REACH) *lo_out = -REACH;
    if (*hi_out > REACH) *hi_out = REACH;
    return *lo_out <= *hi_out;
}

/* [debug] far_check: every square tested, as before this change */
static uint32_t check_frames, check_differ, check_squares;
static void choose_check(const struct cone *v, int count)
{
    int dx, dz, n = 0, differ = 0;
    for (dz = -REACH; dz <= REACH; dz++)
        for (dx = -REACH; dx <= REACH; dx++) {
            double depth;
            uint8_t want = near_drawn[dz + REACH][dx + REACH] ? 0 : square_wanted(v, dx, dz, &depth);
            n += want != 0;
            differ += want != wanted[dz + REACH][dx + REACH];
        }
    check_frames++;
    check_squares += n;
    check_differ += differ + (n != count);
}

static void far_passes(int ring)
{
    uint8_t *grid = GRID_PTR;
    int camera_x = CAMERA_X, camera_z = CAMERA_Z;
    int square_x = camera_x >> 9, square_z = camera_z >> 9;
    int x0 = BOUND_X_MIN, x1 = BOUND_X_MAX, y0 = BOUND_Y_MIN, y1 = BOUND_Y_MAX;
    int gx, gy, dx, dz, min_x = SIDE, max_x = -1, min_z = SIDE, max_z = -1, count = 0;
    struct cone v;
    static int logged;
    int64_t t0 = brr_qpc(), t1;
    uint32_t list0 = LIST_WRITE;

    if (!grid || FOCAL_X <= 0 || HALF_WIDTH <= 0 || ring < 7 || ring > 31)
        return;
    /* the squares the near pass drew, by the map word the walk reads for each grid byte:
     * x = camera + gx - 31, y = camera + 32 - gy (the square drawn is one row south of the
     * word, so grid byte (31, 31) is the camera's own square) */
    memset(near_drawn, 0, sizeof near_drawn);
    for (gy = y0 < 0 ? 0 : y0; gy <= y1 && gy < 64; gy++)
        for (gx = x0 < 0 ? 0 : x0; gx <= x1 && gx < 64; gx++)
            if (grid[gx + gy * 64] >= 0x80)
                near_drawn[32 - gy + REACH][gx - 31 + REACH] = 1;

    if (!cone_setup(&v, square_x, square_z, ring))
        return;
    memset(wanted, 0, sizeof wanted);
    for (dz = -REACH; dz <= REACH; dz++) {
        int lo, hi;
        if (!row_span(&v, dz, &lo, &hi))
            continue;
        for (dx = lo; dx <= hi; dx++) {
            double depth;
            uint8_t want = near_drawn[dz + REACH][dx + REACH] ? 0 : square_wanted(&v, dx, dz, &depth);
            if (want) {
                wanted[dz + REACH][dx + REACH] = want;
                count++;
                if (depth < 8 * 512.0)
                    brr_edge_squares++;
                if (dx + REACH < min_x) min_x = dx + REACH;
                if (dx + REACH > max_x) max_x = dx + REACH;
                if (dz + REACH < min_z) min_z = dz + REACH;
                if (dz + REACH > max_z) max_z = dz + REACH;
            }
        }
    }
    if (cfg.debug_far_check)
        choose_check(&v, count);
    t1 = brr_qpc();
    far_t_choose += t1 - t0;
    far_frames++;
    far_squares += count;
    if (!logged++)
        brr_log("draw distance: first frame: %d more squares beyond the near pass, out to %d", count,
                brr_far_distance);
    if (!count)
        return;

    /* the windows, nearest first, so that if the list of records fills, the furthest go */
    {
        struct window { int x0, z0, distance; } windows[16], swap;
        int n = 0, i, j, wx, wz;
        for (wz = min_z; wz <= max_z && n < 16; wz += WINDOW)
            for (wx = min_x; wx <= max_x && n < 16; wx += WINDOW) {
                int cx = wx - REACH + WINDOW / 2, cz = wz - REACH + WINDOW / 2;
                windows[n].x0 = wx;
                windows[n].z0 = wz;
                windows[n].distance = cx * cx + cz * cz;
                n++;
            }
        for (i = 1; i < n; i++)
            for (j = i; j > 0 && windows[j].distance < windows[j - 1].distance; j--) {
                swap = windows[j];
                windows[j] = windows[j - 1];
                windows[j - 1] = swap;
            }
        for (i = 0; i < n; i++) {
            /* window squares dx = x0..x0+60, dz = z0..z0+60 (relative to the camera's square);
             * shifted camera square (sx, sz) = the window's centre: grid x = dx - sx + 31 and
             * grid y = sz - dz + 32 run from 1 to 61 */
            int ax = windows[i].x0 - REACH, az = windows[i].z0 - REACH;
            int sx = ax + WINDOW / 2, sz = az + WINDOW / 2 - 1;
            int gx_min = 64, gx_max = -1, gy_min = 64, gy_max = -1;
            if (LIST_WRITE >= LIST_LIMIT)
                break;
            t1 = brr_qpc();
            memset(grid, 0, 64 * 64);
            for (dz = az; dz < az + WINDOW && dz <= REACH; dz++)
                for (dx = ax; dx < ax + WINDOW && dx <= REACH; dx++) {
                    if (!wanted[dz + REACH][dx + REACH])
                        continue;
                    gx = dx - sx + 31;
                    gy = sz - dz + 32;
                    grid[gx + gy * 64] = wanted[dz + REACH][dx + REACH];
                    if (gx < gx_min) gx_min = gx;
                    if (gx > gx_max) gx_max = gx;
                    if (gy < gy_min) gy_min = gy;
                    if (gy > gy_max) gy_max = gy;
                }
            if (gx_max < 0)
                continue;
            BOUND_X_MIN = gx_min;
            BOUND_X_MAX = gx_max;
            BOUND_Y_MIN = gy_min;
            BOUND_Y_MAX = gy_max;
            /* as FUN_0041CC80 sets them, for the shifted square */
            MAP_X_FIRST = (int16_t)((gx_min - 0x1F + square_x + sx) & 0xFF);
            MAP_X_LAST = (int16_t)((gx_max - 0x1F + square_x + sx) & 0xFF);
            MAP_Y_FIRST = (int16_t)((0x20 - gy_min + square_z + sz) & 0xFF);
            MAP_Y_LAST = (int16_t)((0x20 - gy_max + square_z + sz) & 0xFF);
            /* the camera-space tables, by the game's own code, with the camera's square moved */
            CAMERA_X = camera_x + sx * 512;
            CAMERA_Z = camera_z + sz * 512;
            brr_call_landscape_tables();
            CAMERA_X = camera_x;
            CAMERA_Z = camera_z;
            t0 = brr_qpc();
            far_t_setup += t0 - t1;
            far_windows++;
            /* the walk sees the camera's own square again, but the grid is the window's */
            brr_far_shift_x = sx;
            brr_far_shift_z = sz;
            brr_call_landscape_far_walk();
            brr_far_shift_x = brr_far_shift_z = 0;
            t1 = brr_qpc();
            far_t_walk += t1 - t0;
        }
        far_records += (LIST_WRITE - list0) / 0xBD;
    }
}

/* Site landscape_walk_call: render_view's call to the landscape walk (0x41D5E4). The near
 * pass ran its set-up at vision 25 (site render_view_entry); the walks, the flat squares'
 * fade (FUN_0041C4C4) and the display list's fade (FUN_0042B8B4) use the far distance.
 * render_view_entry puts the player's own values back when the view is drawn. */
uint32_t __cdecl brr_landscape_walk(void)
{
    int ring = DETAIL_LEVEL;
    uint32_t result;
    DETAIL_LEVEL = brr_far_distance;
    brr_shadow_cast_early();  /* the vehicles' shadow maps made meanwhile (shadow.c) */
    brr_mark(MARK_WALK);  /* the frame's stages, for the clock log (frametime.c) */
    result = brr_call_landscape_walk();
    brr_mark(MARK_FAR);
    far_passes(ring);
    brr_mark(MARK_PAINT);
    return result;
}

void brr_far_report(void)
{
    int64_t f = brr_qpc_freq();
    if (far_frames)
        brr_log("far passes: %lu frames: %lu squares, %lu records and %lu windows a frame; us a frame: choosing the squares %ld, "
                "the windows' set-up %ld, the game's walk %ld", (unsigned long)far_frames, (unsigned long)(far_squares / far_frames),
                (unsigned long)(far_records / far_frames), (unsigned long)(far_windows / far_frames),
                (long)(far_t_choose * 1000000 / f / far_frames), (long)(far_t_setup * 1000000 / f / far_frames),
                (long)(far_t_walk * 1000000 / f / far_frames));
    if (check_frames)
        brr_log("far passes: check: %lu frames, %lu squares chosen; %lu differ from testing every square",
                (unsigned long)check_frames, (unsigned long)check_squares, (unsigned long)check_differ);
    check_frames = check_differ = check_squares = 0;
    far_t_choose = far_t_setup = far_t_walk = 0;
    far_frames = far_windows = far_squares = far_records = 0;
}
