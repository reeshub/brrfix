/* Solid joins ([display] close_gaps): level pieces meant to meet, drawn meeting.
 *
 * Why the engine leaves cracks. It gives every corner a whole pixel, and two polygons that share
 * an edge fill it without a crack only if both have the same pixels at its ends (renderer/world.md
 * 2.4: left < x + 1 <= right, with close_gaps' exact edge slopes). Three things break that between
 * level pieces, and between pieces and the ground:
 *   1. A corner two pieces share is worked out twice, each time through its own object's matrix
 *      (camera x rotation, >> 15, from a sine table whose quarter turn is 32,767 / 32,768), so the
 *      two results differ by a fraction of a unit and can round to neighbouring pixels. A corner on
 *      a ground corner is worked out a third way, the ground's (whole units, x scale / z).
 *   2. The level editor placed many pieces meant to meet a little apart: one unit (close_gaps'
 *      MAP.DAT copies move those), two (BARRIER, LONGBAR, the city blocks and the water levels'
 *      platforms are 510 long in runs 512 apart), up to four (fences, some barriers on slopes).
 *   3. T-junctions: a corner lying part-way along another piece's edge, or a ground corner along
 *      a piece's edge where the ground has a hole for it (Hawaii's tunnels: three along each floor
 *      edge and each portal's top; the start grids). The piece's edge is one straight line between
 *      its two end pixels; the ground's is a chain through the corner's own pixel, a fraction of a
 *      pixel off that line; pixels between the two belong to neither, and the sky shows through.
 * The fixes before this one drew pieces bigger or longer (joins.c's stretching, which opened a
 * step inside Italy's tunnels and left ramps' rims without their shadows), moved corners after
 * the fact (snap.c) and painted over what was left (fog.c's crack filling). This replaces them.
 *
 * What this does instead, once a level (the first view that shows a new one):
 *   - Every corner of every drawn version of every level piece is placed in the world as the
 *     engine places it (its position, rotation_matrix's turn, and for the ground-following
 *     classes the drape, scenery_fit_mesh_to_ground 0x42B600, repeated exactly).
 *   - Corners of different pieces within TOL (8 model units, 4 world units) of each other, or of
 *     a map point, become one shared corner: closest pairs first, never two different corners of
 *     one piece, never more than TOL across. A shared corner's place is the map point's, or the
 *     pieces' average (those turned by whole quarters first), in whole model units.
 *   - A polygon edge with another piece's corner lying along it (within ON_EDGE of its line, more
 *     than END_CLEAR from its ends), or a map point beside a hole in the ground, gains that corner:
 *     the polygon is drawn as the same polygon with the new corners in its outline, so its edge
 *     follows the neighbour's corner by corner (the engine fills any convex outline, collinear
 *     corners included, up to 31 corners).
 * Each view:
 *   - Sites corner_op_*: as model_op_vertices (0x4412F0) finishes a vertex op, each of the drawn
 *     piece's shared corners in it is worked out again from its one place: the camera's matrix
 *     times (place - 2 x camera), in whole numbers, then projected as model_op_vertices does
 *     (x 256, x scale / z, truncated). Every piece sharing a corner gets the very same record, so
 *     the same pixel. A corner on a map point takes the pixel the ground gives it in this view
 *     (fog.c's fog_cell notes each one as the list is made), as the ground can't move.
 *   - Sites weld_poly_*: as a polygon op with new corners starts (model_op_poly_flat 0x441640,
 *     model_op_poly_textured 0x4417E0, model_op_poly_stipple 0x441890), our copy of it runs
 *     instead: the same op (colour, face, texture and texel coordinates), its outline with the new
 *     corners, then a jump back past the polygon. The new corners' records are ours, filled from
 *     their shared corners in the same way, lit by the normal of the nearer old corner.
 * Pieces whose corners all lie apart stay as the engine draws them. Drawing only: collisions,
 * the race and the level's records are as they were; the models aren't changed. The ground is
 * never moved. */
#include "brrfix.h"
#include <string.h>

double brr_sine_units(int32_t angle);  /* angles.c */
double brr_square_root(double v);      /* angles.c */

#define OBJECT_SIZE   39
#define RECORD        64          /* the engine's vertex records */
#define TOL           8.0         /* model units: different pieces' corners this close are one */
#define ON_EDGE       2.0         /* model units: a corner this near an edge's line lies on it */
#define END_CLEAR     8.0         /* ... if it's more than this from both its ends */
#define MAX_VERSIONS  8
#define MAX_STEPS     8192        /* ops walked in a version at most */
#define MAX_POLY      16          /* a polygon's corners (models.md) */
#define MAX_OUTLINE   24          /* with its new ones: poly_cull_outcodes takes 31, the clippers add some */
#define MAX_RECORDS   4096        /* a version's vertices at most */
#define NEAR_Z        0x4000      /* model_op_vertices projects a corner whose z x 256 is at least this */
#define FAR_UNITS     32000       /* view space within this (world units), as the records' 16.16 z holds */
#define CELL          16.0        /* the pairs' grid, model units (2 x TOL) */
#define EDGE_CELL     64.0        /* the edges' grid, model units */
#define HASH_BITS     16
#define HASH_SIZE     (1 << HASH_BITS)
#define SPLIT_HASH    4096        /* thunks.asm's quick test of a polygon op's address */

#define OBJECTS       (*(uint8_t *const volatile *)G_scenery_objects)
#define OBJECT_COUNT  (*(const volatile uint16_t *)G_scenery_object_count)
#define OBJECT_NOW    (*(const uint8_t *const volatile *)G_object_current)
#define VERTICES      (*(uint8_t *const volatile *)G_vertices)
#define HEIGHTS       ((const uint8_t *)G_land_heights)
#define TILES         ((const uint8_t *)G_land_tiles)
#define SINES         ((const int16_t *)G_sine_table)
#define MODEL_OPS     ((const uint32_t *)(G_model_ops + 4))  /* op n's handler */
#define LEVEL_NAME    ((const char *)G_level_name)
#define CAMERA_MATRIX   ((const volatile int32_t *)G_camera_matrix)
#define CAMERA_POSITION ((const volatile int32_t *)G_camera_position)
#define SCALE_X       (*(volatile int32_t *)G_proj_scale_x)
#define SCALE_Y       (*(volatile int32_t *)G_proj_scale_y)
#define CENTRE_X      (*(volatile int32_t *)G_view_centre_x)
#define CENTRE_Y      (*(volatile int32_t *)G_view_centre_y)

/* ---- what a level keeps ---- */

struct point {                 /* a shared corner */
    int32_t w[3];              /* its place, model units (twice the world's) */
    int32_t map;               /* its map point (z x 256 + x), or -1 */
};

struct entry {                 /* a drawn piece's corner that is a shared one */
    const int32_t *op;         /* the vertex op that makes it */
    int32_t point;
    uint16_t record;           /* its record (the op's first + its place in the op) */
    uint8_t moved;             /* its shared corner isn't where the piece has it */
    uint8_t pad;
};

struct extra {                 /* a corner a polygon gains */
    int32_t point;
    int32_t light;             /* the record whose normal lights it (smooth lighting) */
};

struct split {                 /* a polygon drawn with corners gained */
    const int32_t *op;         /* its op */
    int32_t *stream;           /* our ops: the polygon again, then a jump back past it */
    uint8_t *records;          /* the gained corners' records (ours) */
    const uint8_t *made_for;   /* the vertex array its offsets were worked out for */
    struct extra *extras;
    uint8_t *fix_at;           /* the stream's dwords that hold a gained corner's offset ... */
    uint8_t *fix_extra;        /* ... and which */
    int n_extras, n_fixes;
};

struct piece {                 /* a level object's part of it */
    int32_t at[3];             /* where it was when it was made, to know it hasn't moved */
    int16_t angles[3];
    int32_t first_entry, n_entries;
    int32_t first_split, n_splits;
};

static struct point *points;
static int n_points, cap_points;
static struct entry *entries;
static int n_entries;
static struct split *splits;
static int n_splits;
static struct piece *pieces;
static int n_pieces;
static uint8_t *pool;          /* the streams, extras and records, in one block */
static uint32_t pool_used, pool_size;
static uint32_t level_key = 0xFFFFFFFFu;
static int level_ready;
uint8_t brr_weld_hash[SPLIT_HASH];  /* thunks.asm: nonzero where a split polygon's op may hash */
const int32_t *brr_weld_op_at;      /* thunks.asm: the vertex op model_op_vertices is running */

/* the ground's pixels, by map point, for the view noted */
struct ground_pixel { int32_t x, y; uint32_t stamp; };
static struct ground_pixel *ground;
static uint32_t stamp;
static int level_on;           /* this view's level has its table */
static int painting;           /* ... and its list is being painted */

static uint32_t n_corner_draws, n_split_draws, n_views, n_ground_pixels;
static uint32_t check_same, check_one, check_more, check_most;
static DWORD report_at;

int brr_weld_wanted(void)
{
    return cfg.close_gaps && !cfg.debug_old_gaps && brr_renderer_active;
}

/* [debug] weld_check (tests): the piece logged in detail (P << 8), and the race tick (T << 20) */
static int detail_piece(void) { return (cfg.debug_weld_check >> 8) & 0xFFF; }
static int detail_tick(void) { return cfg.debug_weld_check >> 20; }

/* ---- small helpers ---- */

static void *alloc(uint32_t size)
{
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size ? size : 1);
}

static void release(void *p)
{
    if (p)
        HeapFree(GetProcessHeap(), 0, p);
}

/* the nearest whole number (ties to even), without the library's conversion (|v| < 2^31) */
static int32_t nearest(double v)
{
    union { double d; int32_t i[2]; } u;
    u.d = v + 6755399441055744.0;
    return u.i[0];
}

static double square(double v) { return v * v; }

static double distance2(const double *a, const double *b)
{
    return square(a[0] - b[0]) + square(a[1] - b[1]) + square(a[2] - b[2]);
}

static double absolute(double v) { return v < 0 ? -v : v; }

static void *from_pool(uint32_t size)
{
    uint8_t *p;
    size = (size + 15) & ~15u;
    if (pool_used + size > pool_size)
        return NULL;
    p = pool + pool_used;
    pool_used += size;
    return p;
}

static int add_point(int32_t x, int32_t y, int32_t z, int32_t map)
{
    if (n_points == cap_points) {
        int cap = cap_points ? cap_points * 2 : 4096;
        struct point *grown = (struct point *)alloc(sizeof *grown * (uint32_t)cap);
        if (!grown)
            return -1;
        if (points) {
            memcpy(grown, points, sizeof *grown * (uint32_t)n_points);
            release(points);
        }
        points = grown;
        cap_points = cap;
    }
    points[n_points].w[0] = x;
    points[n_points].w[1] = y;
    points[n_points].w[2] = z;
    points[n_points].map = map;
    return n_points++;
}

/* landscape_height_at (0x41D754), step by step: the ground's y (down) at world x, z, on the two
 * triangles each square is split into, the sum divided by 512 truncated toward zero */
static int32_t height_at(int32_t x, int32_t z)
{
    int32_t fx = x & 0x1FF, fz = z & 0x1FF;
    int32_t cx = (x >> 9) & 0xFF, cz = (z >> 9) & 0xFF, cx1 = (cx + 1) & 0xFF, cz1 = (cz + 1) & 0xFF;
    int32_t h00 = -16 * HEIGHTS[cz * 256 + cx], h11 = -16 * HEIGHTS[cz1 * 256 + cx1], base, sum;
    if (fx > fz) {
        base = -16 * HEIGHTS[cz * 256 + cx1];
        sum = (0x200 - fx) * (h00 - base) + fz * (h11 - base);
    } else {
        base = -16 * HEIGHTS[cz1 * 256 + cx];
        sum = (0x200 - fz) * (h00 - base) + fx * (h11 - base);
    }
    return base + sum / 512;
}

static int hole(int cx, int cz)
{
    return TILES[(cz & 255) * 256 + (cx & 255)] >= 0xF0;
}

/* a map point with the ground drawn on one side and a hole on the other: the ground's edge */
static int hole_edge(int mx, int mz)
{
    int holes = hole(mx - 1, mz - 1) + hole(mx, mz - 1) + hole(mx - 1, mz) + hole(mx, mz);
    return holes > 0 && holes < 4;
}

/* ---- the one record ---- */

/* A shared corner's record, as model_op_vertices would make it if the corner were worked out once
 * for everything that uses it: view = the camera's matrix x (place - 2 x camera), then the
 * projection from view x 256. False (record untouched) if it's too far to matter */
static int fill_record(const struct point *p, uint8_t *r)
{
    const volatile int32_t *c = CAMERA_MATRIX;
    int64_t d0 = (int64_t)p->w[0] - 2 * (int64_t)CAMERA_POSITION[0];
    int64_t d1 = (int64_t)p->w[1] - 2 * (int64_t)CAMERA_POSITION[1];
    int64_t d2 = (int64_t)p->w[2] - 2 * (int64_t)CAMERA_POSITION[2];
    int64_t vx = (int64_t)c[0] * d0 + (int64_t)c[1] * d1 + (int64_t)c[2] * d2;
    int64_t vy = (int64_t)c[3] * d0 + (int64_t)c[4] * d1 + (int64_t)c[5] * d2;
    int64_t vz = (int64_t)c[6] * d0 + (int64_t)c[7] * d1 + (int64_t)c[8] * d2;
    int32_t x, y, z, z8, sx, sy;
    const int64_t limit = (int64_t)FAR_UNITS << 16;
    if (vx > limit || vx < -limit || vy > limit || vy < -limit || vz > limit || vz < -limit)
        return 0;
    x = (int32_t)vx;
    y = (int32_t)vy;
    z = (int32_t)vz;
    *(int32_t *)(r + 0x0) = x >> 16;
    *(int32_t *)(r + 0x4) = y >> 16;
    *(int32_t *)(r + 0x8) = z;
    z8 = z >> 8;
    if (z8 < NEAR_Z)  /* behind the near plane: not projected (the clipper works from x, y, z) */
        return 1;
    if (p->map >= 0 && ground && ground[p->map].stamp == stamp) {  /* the ground's own pixel */
        sx = ground[p->map].x;
        sy = ground[p->map].y;
    } else if (cfg.precise_3d) {  /* brr_project_x and _y: the product in 64 bits */
        sx = (int32_t)((int64_t)(x >> 8) * SCALE_X / z8) + CENTRE_X;
        sy = (int32_t)((int64_t)(y >> 8) * SCALE_Y / z8) + CENTRE_Y;
    } else {  /* the game's IMUL, 32 bits */
        sx = (int32_t)((uint32_t)(x >> 8) * (uint32_t)SCALE_X) / z8 + CENTRE_X;
        sy = (int32_t)((uint32_t)(y >> 8) * (uint32_t)SCALE_Y) / z8 + CENTRE_Y;
    }
    *(int32_t *)(r + 0x10) = sx;
    *(int32_t *)(r + 0x0C) = sy;
    *(int32_t *)(r + 0x14) = (int32_t)(0x1FFFFFFFFFFFFFLL / z);
    return 1;
}

/* ---- each view ---- */

/* sky.c, as each 3D view starts (the level's table made first if the level is new) */
void brr_weld_view_begin(void)
{
    level_on = painting = 0;
    if (!brr_weld_wanted())
        return;
    if (!ground) {
        ground = (struct ground_pixel *)VirtualAlloc(NULL, sizeof *ground * 65536, MEM_COMMIT | MEM_RESERVE,
                                                     PAGE_READWRITE);
        if (!ground)
            return;
        report_at = GetTickCount() + 10000;
    }
    if (++stamp == 0) {
        memset(ground, 0, sizeof *ground * 65536);
        stamp = 1;
    }
    brr_weld_level();
    level_on = level_ready;
    if (level_on)
        n_views++;
    if (n_views && (int32_t)(GetTickCount() - report_at) >= 0) {
        brr_log("weld: %lu views: %lu shared corners drawn, %lu polygons drawn with corners gained, %lu ground "
                "pixels noted", (unsigned long)n_views, (unsigned long)n_corner_draws, (unsigned long)n_split_draws,
                (unsigned long)n_ground_pixels);
        if (cfg.debug_weld_check & 1)
            brr_log("weld: check: shared corners where their pieces have them, against the engine's own pixel: "
                    "%lu the same, %lu a pixel apart, %lu more (at most %lu)", (unsigned long)check_same,
                    (unsigned long)check_one, (unsigned long)check_more, (unsigned long)check_most);
        n_views = n_corner_draws = n_split_draws = n_ground_pixels = 0;
        check_same = check_one = check_more = check_most = 0;
        report_at = GetTickCount() + 10000;
    }
}

/* fog.c, brr_fog_cell: whether to note this view's ground pixels */
int brr_weld_noting(void)
{
    return level_on;
}

/* thunks.asm, brr_hook_display_list: the view's list is painted between these */
void __cdecl brr_weld_list_begin(void)
{
    painting = level_on;
}

void __cdecl brr_weld_list_end(void)
{
    painting = 0;
}

/* fog.c, brr_fog_cell, as the list is made: the ground's corner at map point mx, mz, in a
 * triangle with view-space corners (v: x, y, z in whole units, projected later by
 * engine_draw_polygon 0x441DE4-0x441E0B) or screen corners (v: x, y) */
void brr_weld_ground(int mx, int mz, int view_space, const int32_t *v)
{
    struct ground_pixel *g;
    int32_t x, y;
    if (!level_on || !ground)
        return;
    if (view_space) {
        if (v[2] < 64)  /* nearer than the near plane: clipped, so not its pixel */
            return;
        x = (int32_t)((uint32_t)v[0] * (uint32_t)SCALE_X) / v[2] + CENTRE_X;
        y = (int32_t)((uint32_t)v[1] * (uint32_t)SCALE_Y) / v[2] + CENTRE_Y;
    } else {
        x = v[0];
        y = v[1];
    }
    g = &ground[(mz & 255) * 256 + (mx & 255)];
    if (detail_tick() && *GAME_TICK_COUNT == detail_tick()
        && detail_piece() < n_pieces) {  /* tests: the detail piece's map points */
        const struct piece *p = &pieces[detail_piece()];
        int i;
        for (i = 0; i < p->n_entries; i++)
            if (points[entries[p->first_entry + i].point].map == (mz & 255) * 256 + (mx & 255)) {
                brr_log("weld: ground %d,%d, view %lu: %s %ld,%ld,%ld pixel %ld,%ld%s", mx & 255, mz & 255,
                        (unsigned long)n_views, view_space ? "view" : "screen", (long)v[0], (long)v[1],
                        view_space ? (long)v[2] : 0L, (long)x, (long)y, g->stamp == stamp ? " (again)" : "");
                break;
            }
    }
    g->x = x;
    g->y = y;
    g->stamp = stamp;
    n_ground_pixels++;
}

/* The level object being drawn, if it's one we keep and it hasn't moved */
static const struct piece *piece_now(void)
{
    const uint8_t *base = OBJECTS, *obj = OBJECT_NOW;
    uint32_t offset;
    const struct piece *p;
    if (!painting || !base || obj < base)
        return NULL;
    offset = (uint32_t)(obj - base);
    if (offset >= (uint32_t)n_pieces * OBJECT_SIZE || offset % OBJECT_SIZE)
        return NULL;
    p = &pieces[offset / OBJECT_SIZE];
    if (!p->n_entries && !p->n_splits)
        return NULL;
    if (*(const int32_t *)obj != p->at[0] || *(const int32_t *)(obj + 4) != p->at[1]
        || *(const int32_t *)(obj + 8) != p->at[2] || *(const int16_t *)(obj + 0xC) != p->angles[0]
        || *(const int16_t *)(obj + 0xE) != p->angles[1] || *(const int16_t *)(obj + 0x10) != p->angles[2])
        return NULL;
    return p;
}

/* [debug] weld_check=8 (tests): each piece's first shared corners and gained corners, logged */
static uint8_t logged[1024 / 8 * 2];

static void log_piece(const struct piece *p, int what, int count)
{
    int i = (int)(p - pieces), bit = 2 * i + what;
    const uint8_t *o = OBJECTS + (size_t)i * OBJECT_SIZE;
    if (i >= 1024 || (logged[bit >> 3] & (1 << (bit & 7))))
        return;
    logged[bit >> 3] |= (uint8_t)(1 << (bit & 7));
    brr_log("weld: piece %d (class %d) drawn: %d %s", i, *(const int16_t *)(o + 0x22), count,
            what ? "gained corners' polygon" : "shared corners in its first vertex op");
}

/* thunks.asm, model_op_vertices' exits: the op's shared corners from their one place */
void __cdecl brr_weld_op(void)
{
    const struct piece *p = piece_now();
    const int32_t *op = brr_weld_op_at;
    uint8_t *v = VERTICES;
    int i, matched = 0;
    if (!p || !p->n_entries || (cfg.debug_weld_check & 4))
        return;
    if (cfg.debug_weld_check & 8) {
        for (i = 0; i < p->n_entries; i++)
            matched += entries[p->first_entry + i].op == op;
        if (matched)
            log_piece(p, 0, matched);
    }
    for (i = 0; i < p->n_entries; i++) {
        const struct entry *e = &entries[p->first_entry + i];
        uint8_t *r;
        if (e->op != op)
            continue;
        r = v + (uint32_t)e->record * RECORD;
        if ((cfg.debug_weld_check & 1) && !e->moved && (*(const int32_t *)(r + 8) >> 8) >= NEAR_Z) {
            int32_t ex = *(const int32_t *)(r + 0x10), ey = *(const int32_t *)(r + 0x0C);
            if (fill_record(&points[e->point], r) && (*(const int32_t *)(r + 8) >> 8) >= NEAR_Z) {
                int32_t dx = *(const int32_t *)(r + 0x10) - ex, dy = *(const int32_t *)(r + 0x0C) - ey;
                uint32_t d = (uint32_t)((dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy));
                if (d == 0)
                    check_same++;
                else if (d == 1)
                    check_one++;
                else
                    check_more++;
                if (d > check_most)
                    check_most = d;
            }
            n_corner_draws++;
            continue;
        }
        if (fill_record(&points[e->point], r))
            n_corner_draws++;
        if (detail_piece() == (int)(p - pieces)
            && (detail_tick() ? *GAME_TICK_COUNT == detail_tick() : n_views < 4)) {
            const struct point *q = &points[e->point];
            brr_log("weld: piece %d, view %lu, tick %ld: record %d: view %ld,%ld,%ld pixel %ld,%ld; the ground's %ld,%ld (%s)",
                    (int)(p - pieces), (unsigned long)n_views, (long)*GAME_TICK_COUNT, e->record, (long)*(const int32_t *)r,
                    (long)*(const int32_t *)(r + 4), (long)(*(const int32_t *)(r + 8) >> 16),
                    (long)*(const int32_t *)(r + 0x10), (long)*(const int32_t *)(r + 0xC),
                    q->map >= 0 ? (long)ground[q->map].x : -1L, q->map >= 0 ? (long)ground[q->map].y : -1L,
                    q->map >= 0 && ground[q->map].stamp == stamp ? "this view" : "not noted");
        }
    }
}

/* thunks.asm, sites weld_poly_*: a polygon op that may have gained corners; our copy, or NULL */
int32_t *__cdecl brr_weld_split(const int32_t *op)
{
    const struct piece *p = piece_now();
    uint8_t *v = VERTICES;
    struct split *s = NULL;
    int i;
    if (!p || !p->n_splits)
        return NULL;
    for (i = 0; i < p->n_splits; i++)
        if (splits[p->first_split + i].op == op) {
            s = &splits[p->first_split + i];
            break;
        }
    if (!s)
        return NULL;
    if (s->made_for != v) {  /* the gained corners' records as offsets from this vertex array */
        for (i = 0; i < s->n_fixes; i++)
            s->stream[s->fix_at[i]] = (int32_t)(s->records + (uint32_t)s->fix_extra[i] * RECORD - v);
        s->made_for = v;
    }
    for (i = 0; i < s->n_extras; i++) {
        uint8_t *r = s->records + (uint32_t)i * RECORD;
        if (!fill_record(&points[s->extras[i].point], r))
            return NULL;  /* too far to matter: the polygon as it is */
        *(int32_t *)(r + 0x30) = s->extras[i].light;
    }
    n_split_draws++;
    if (cfg.debug_weld_check & 8)
        log_piece(p, 1, s->n_extras);
    return s->stream;
}

/* ---- making a level's table ---- */

/* A vertex of a drawn version of a level object, as the build gathers them */
struct gv {
    double w[3];               /* where it's drawn: model units (twice the world's) */
    const int32_t *op;         /* its vertex op */
    int32_t obj;               /* the level object, or -1 for a map point */
    int32_t root;              /* its group (union-find) */
    int32_t next;              /* the next in its group */
    int32_t point;             /* its shared corner, or -1 */
    uint16_t record;
    uint8_t exact;             /* turned by whole quarters: its place is whole model units */
    uint8_t counted;
};

struct group {                 /* a group's root keeps */
    double lo[3], hi[3];
    int32_t head, tail, count;
    int32_t map;               /* its map point, or -1 */
};

struct gpoly {                 /* a polygon of a drawn version */
    const int32_t *op;
    const int32_t *uvs;        /* op 6: the op 5 before it */
    int32_t obj;
    int32_t corner;            /* its corners' vertices: corners[corner ...] */
    uint8_t kind, n;
};

static struct gv *gvs;
static int n_gvs, cap_gvs;
static struct group *groups;   /* by root */
static struct gpoly *polys;
static int n_polys, cap_polys;
static int32_t *corners;
static int n_corners, cap_corners;
static int32_t *map_node;      /* 65,536: the map point's vertex, or -1 */
static int32_t *map_pt;        /* 65,536: the map point's shared corner, or -1 */

static int grow(void **array, int *cap, int need, uint32_t size)
{
    void *grown;
    int c;
    if (need <= *cap)
        return 1;
    c = *cap ? *cap : 4096;
    while (c < need)
        c *= 2;
    grown = alloc(size * (uint32_t)c);
    if (!grown)
        return 0;
    if (*array) {
        memcpy(grown, *array, size * (uint32_t)*cap);
        release(*array);
    }
    *array = grown;
    *cap = c;
    return 1;
}

static int add_gv(const double *w, const int32_t *op, int obj, int record, int exact)
{
    struct gv *g;
    if (!grow((void **)&gvs, &cap_gvs, n_gvs + 1, sizeof *gvs))
        return -1;
    g = &gvs[n_gvs];
    g->w[0] = w[0];
    g->w[1] = w[1];
    g->w[2] = w[2];
    g->op = op;
    g->obj = obj;
    g->root = n_gvs;
    g->next = -1;
    g->point = -1;
    g->record = (uint16_t)record;
    g->exact = (uint8_t)exact;
    g->counted = 0;
    return n_gvs++;
}

static int op_of(uint32_t handler)
{
    int k;
    for (k = 0; k < 18; k++)
        if (MODEL_OPS[k] == handler)
            return k;
    return -1;
}

/* A version's block (k from 0), or NULL */
static const int32_t *version_block(const uint8_t *model, int k)
{
    const int32_t *entry = (const int32_t *)(model + 0x20);
    int i;
    for (i = 0; i <= k; i++)
        if (entry[2 * i] == -1)
            return NULL;
    return (const int32_t *)((const uint8_t *)(entry + 2 * k) + entry[2 * k + 1]);
}

static int ground_class(int c)
{
    return (c >= 21 && c <= 31) || c == 35 || c == 36;
}

/* classes left alone: those not drawn, and those that fall or play a hit animation */
static int skipped_class(int c)
{
    return c == 10 || c == 11 || c == 14 || c == 15 || c == 4 || c == 5 || c == 9;
}

/* What the walk of one version collects */
struct walk {
    const uint8_t *obj;
    int index, count;
    double m[9], pos2[3];      /* rotation_matrix's rows (unit), 2 x the object's position */
    int exact;
    int32_t drape[256];        /* a ground-following version's points' y, model units */
    int n_drape;
    const int32_t *first_op;   /* the version's first op: the drape writes its points */
    int32_t *rec;              /* per record: its vertex, or -1 */
    int bad;
};

/* the ops the walk has seen (a small set, cleared for each version) */
#define SEEN_SIZE 2048
static const int32_t *seen[SEEN_SIZE];
static uint16_t seen_mark[SEEN_SIZE], seen_now;

static int seen_before(const int32_t *op)
{
    uint32_t h = ((uint32_t)(uintptr_t)op >> 2) * 2654435761u >> (32 - 11), i;
    for (i = 0; i < SEEN_SIZE; i++) {
        uint32_t k = (h + i) & (SEEN_SIZE - 1);
        if (seen_mark[k] != seen_now) {
            seen_mark[k] = seen_now;
            seen[k] = op;
            return 0;
        }
        if (seen[k] == op)
            return 1;
    }
    return 1;
}

static void vertex_op(struct walk *wk, const int32_t *op)
{
    int first = op[1], n = op[2], i;
    const int32_t *q = op + 3;
    for (i = 0; i < n; i++, q += 3) {
        int r = first + i, g;
        double px = q[0], py = q[1], pz = q[2], w[3];
        if (r < 0 || r >= wk->count)
            continue;
        if (op == wk->first_op && i < wk->n_drape)
            py = wk->drape[i];
        w[0] = wk->pos2[0] + wk->m[0] * px + wk->m[1] * py + wk->m[2] * pz;
        w[1] = wk->pos2[1] + wk->m[3] * px + wk->m[4] * py + wk->m[5] * pz;
        w[2] = wk->pos2[2] + wk->m[6] * px + wk->m[7] * py + wk->m[8] * pz;
        if (wk->rec[r] >= 0) {  /* a second op for the same record: states or frames; left alone */
            wk->bad = 1;
            return;
        }
        g = add_gv(w, op, wk->index, r, wk->exact);
        if (g < 0) {
            wk->bad = 1;
            return;
        }
        wk->rec[r] = g;
    }
}

static void polygon_op(struct walk *wk, const int32_t *op, int kind, const int32_t *uvs)
{
    int n = op[1], i, j;
    const int32_t *offsets = kind == 6 ? op + 3 : op + 4;
    struct gpoly *p;
    if (n < 3 || n > MAX_POLY)
        return;
    for (i = 0; i < n; i++)
        for (j = i + 1; j < n; j++)
            if (offsets[i] == offsets[j])
                return;  /* a corner listed twice (models.md, Quirks) */
    if (!grow((void **)&polys, &cap_polys, n_polys + 1, sizeof *polys)
        || !grow((void **)&corners, &cap_corners, n_corners + n, sizeof *corners))
        return;
    p = &polys[n_polys++];
    p->op = op;
    p->uvs = uvs;
    p->obj = wk->index;
    p->corner = n_corners;
    p->kind = (uint8_t)kind;
    p->n = (uint8_t)n;
    for (i = 0; i < n; i++)
        corners[n_corners++] = (int32_t)((uint32_t)offsets[i] >> 6);  /* records for now; vertices once walked */
}

/* Every op of a version, both ways at each test (the drawn polygons, whatever the state) */
static void walk_version(struct walk *wk, const int32_t *start)
{
    const int32_t *stack[256], *op;
    int sp = 0, steps = 0, first_poly = n_polys, i;
    if (++seen_now == 0) {
        memset(seen_mark, 0, sizeof seen_mark);
        seen_now = 1;
    }
    stack[sp++] = start;
    while (sp > 0 && !wk->bad) {
        op = stack[--sp];
        while (op && !wk->bad) {
            int k;
            if (++steps > MAX_STEPS || seen_before(op)) {
                if (steps > MAX_STEPS)
                    wk->bad = 1;
                break;
            }
            k = op_of((uint32_t)op[0]);
            switch (k) {
            case 0:
                op = NULL;
                break;
            case 1:
                vertex_op(wk, op);
                op += 3 + 3 * op[2];
                break;
            case 2: case 14:
                polygon_op(wk, op, k, NULL);
                op += 4 + op[1];
                break;
            case 3:
                op += 2 + op[1];
                break;
            case 4:
                op += 3 + op[1];
                break;
            case 5: {
                const int32_t *next = op + 3 + 2 * op[2];
                if (op_of((uint32_t)next[0]) == 6 && next[1] <= op[2] && !seen_before(next)) {
                    polygon_op(wk, next, 6, op);
                    steps++;
                    op = next + 3 + next[1];
                } else {
                    op = next;
                }
                break;
            }
            case 6:
                polygon_op(wk, op, 6, NULL);  /* its texels from elsewhere: kept as it is */
                op += 3 + op[1];
                break;
            case 7:
                op = (const int32_t *)((const uint8_t *)(op + 1) + op[1]);
                break;
            case 8:
                if (sp >= 255) {
                    wk->bad = 1;
                    break;
                }
                stack[sp++] = op + 2;
                op = (const int32_t *)((const uint8_t *)(op + 1) + op[1]);
                break;
            case 9: case 15:
                if (sp >= 255) {
                    wk->bad = 1;
                    break;
                }
                stack[sp++] = op + 5;
                op += 3;
                break;
            case 10:
                if (sp >= 255) {
                    wk->bad = 1;
                    break;
                }
                stack[sp++] = op + 6;
                op += 4;
                break;
            case 11: case 13:
                op += 4;
                break;
            case 12:
                op += 10;
                break;
            case 16:
                op += 2;
                break;
            case 17:
                op += 6;
                break;
            default:
                wk->bad = 1;
                break;
            }
        }
    }
    if (wk->bad)
        return;
    for (i = first_poly; i < n_polys; i++) {  /* the polygons' records to their vertices */
        struct gpoly *p = &polys[i];
        int c, ok = 1;
        for (c = 0; c < p->n; c++) {
            int r = corners[p->corner + c];
            if (r < 0 || r >= wk->count || wk->rec[r] < 0) {
                ok = 0;
                break;
            }
            corners[p->corner + c] = wk->rec[r];
        }
        if (!ok)
            p->n = 0;
    }
}

/* scenery_fit_mesh_to_ground (0x42B600), step by step: template point i's y for the drawn version */
static void drape(struct walk *wk, const int32_t *tpl, const int32_t *drawn_first_op)
{
    const uint8_t *obj = wk->obj;
    int32_t ox = *(const int32_t *)obj, oy = *(const int32_t *)(obj + 4), oz = *(const int32_t *)(obj + 8);
    int idx = ((uint16_t)*(const int16_t *)(obj + 0xE) >> 6) & 0x3FF, n, i;
    int32_t c = SINES[256 + idx], s = SINES[idx];
    const int32_t *q;
    wk->n_drape = 0;
    if (op_of((uint32_t)tpl[3]) != 1 || op_of((uint32_t)drawn_first_op[0]) != 1)
        return;
    n = tpl[5] & 0xFF;
    if (n > drawn_first_op[2])
        n = drawn_first_op[2];
    if (n > 256)
        n = 256;
    q = tpl + 6;
    for (i = 0; i < n; i++, q += 3) {
        int32_t xs = q[0] >> 1, zs = q[2] >> 1;
        int32_t wx = ((xs * c + zs * s) >> 15) + ox, wz = ((zs * c - xs * s) >> 15) + oz;
        wk->drape[i] = (height_at(wx, wz) + (q[1] >> 1) - oy) * 2;
    }
    wk->n_drape = n;
}

static int stat_versions_left;

static void walk_object(int index, const uint8_t *obj, int32_t *rec_scratch)
{
    const uint8_t *model = *(const uint8_t *const *)(obj + 0x18);
    int cls = *(const int16_t *)(obj + 0x22), v, r;
    int16_t pitch = *(const int16_t *)(obj + 0xC), yaw = *(const int16_t *)(obj + 0xE), roll = *(const int16_t *)(obj + 0x10);
    double sp, cp, sy, cy, sr, cr;
    struct walk wk;
    if (skipped_class(cls) || !model || *(const int32_t *)(model + 4) == 0)
        return;
    memset(&wk, 0, sizeof wk);
    wk.obj = obj;
    wk.index = index;
    sp = brr_sine_units(pitch); cp = brr_sine_units(pitch + 0x4000);
    sy = brr_sine_units(yaw);   cy = brr_sine_units(yaw + 0x4000);
    sr = brr_sine_units(roll);  cr = brr_sine_units(roll + 0x4000);
    /* rotation_matrix (0x446670), rows: world = position + M x (model / 2) */
    wk.m[0] = cy * cr + sp * sy * sr; wk.m[1] = cy * sr - sp * sy * cr; wk.m[2] = cp * sy;
    wk.m[3] = -cp * sr;               wk.m[4] = cp * cr;                wk.m[5] = sp;
    wk.m[6] = sp * cy * sr - sy * cr; wk.m[7] = -(sp * cy * cr + sy * sr); wk.m[8] = cp * cy;
    wk.exact = 1;
    for (r = 0; r < 9; r++)
        if (wk.m[r] != 0 && wk.m[r] != 1 && wk.m[r] != -1)
            wk.exact = 0;
    wk.pos2[0] = 2.0 * *(const int32_t *)obj;
    wk.pos2[1] = 2.0 * *(const int32_t *)(obj + 4);
    wk.pos2[2] = 2.0 * *(const int32_t *)(obj + 8);
    wk.rec = rec_scratch;
    for (v = 0; v < MAX_VERSIONS; v++) {
        const int32_t *block = version_block(model, v);
        int first_gv = n_gvs, first_poly = n_polys, first_corner = n_corners;
        if (!block)
            break;
        if (ground_class(cls) && (v & 1))
            continue;  /* a template: never drawn */
        wk.count = block[0];
        if (wk.count <= 0 || wk.count > MAX_RECORDS)
            continue;
        for (r = 0; r < wk.count; r++)
            wk.rec[r] = -1;
        wk.first_op = block + 3;
        wk.n_drape = 0;
        if (ground_class(cls)) {
            const int32_t *tpl = version_block(model, v + 1);
            if (tpl)
                drape(&wk, tpl, block + 3);
        }
        wk.bad = 0;
        walk_version(&wk, block + 3);
        if (wk.bad) {  /* the version left as the engine draws it */
            n_gvs = first_gv;
            n_polys = first_poly;
            n_corners = first_corner;
            stat_versions_left++;
        }
    }
}

/* the pairs' grid: model units to a cell, and a cell to a hash slot */
static int32_t *cell_head, *cell_next;

static uint32_t cell_hash(int32_t x, int32_t y, int32_t z)
{
    return ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) & (HASH_SIZE - 1);
}

static int32_t cell_of(double v, double size)
{
    double f = v / size;
    int32_t i = nearest(f);
    return i > f ? i - 1 : i;
}

static int find(int a)
{
    while (gvs[a].root != a) {
        gvs[a].root = gvs[gvs[a].root].root;
        a = gvs[a].root;
    }
    return a;
}

/* Two groups made one, if that keeps them one corner: no piece with two different corners in it,
 * at most one map point, no more than TOL across */
static void merge(int a, int b, struct group *gr)
{
    struct group *ga, *gb;
    int i, j, k;
    a = find(a);
    b = find(b);
    if (a == b)
        return;
    ga = &gr[a];
    gb = &gr[b];
    if (ga->map >= 0 && gb->map >= 0)
        return;
    for (k = 0; k < 3; k++) {
        double lo = ga->lo[k] < gb->lo[k] ? ga->lo[k] : gb->lo[k];
        double hi = ga->hi[k] > gb->hi[k] ? ga->hi[k] : gb->hi[k];
        if (hi - lo > TOL)
            return;
    }
    for (i = ga->head; i >= 0; i = gvs[i].next)
        for (j = gb->head; j >= 0; j = gvs[j].next)
            if (gvs[i].obj >= 0 && gvs[i].obj == gvs[j].obj && distance2(gvs[i].w, gvs[j].w) > 0.01)
                return;
    if (ga->count < gb->count) {  /* the bigger keeps its root */
        struct group *t = ga;
        int ti = a;
        ga = gb; gb = t;
        a = b; b = ti;
    }
    gvs[b].root = a;
    gvs[ga->tail].next = gb->head;
    ga->tail = gb->tail;
    ga->count += gb->count;
    if (gb->map >= 0)
        ga->map = gb->map;
    for (k = 0; k < 3; k++) {
        if (gb->lo[k] < ga->lo[k]) ga->lo[k] = gb->lo[k];
        if (gb->hi[k] > ga->hi[k]) ga->hi[k] = gb->hi[k];
    }
}

/* the pairs, by distance: buckets of 1/64 unit */
#define BUCKETS ((int)(TOL * 64) + 1)
struct pair { int32_t a, b, next; };

static int add_pair(struct pair **pairs, int *n, int *cap, int32_t *bucket, int a, int b, double d2)
{
    int k;
    if (!grow((void **)pairs, cap, *n + 1, sizeof **pairs))
        return 0;
    k = nearest(brr_square_root(d2) * 64.0);
    if (k >= BUCKETS)
        k = BUCKETS - 1;
    (*pairs)[*n].a = a;
    (*pairs)[*n].b = b;
    (*pairs)[*n].next = bucket[k];
    bucket[k] = (*n)++;
    return 1;
}

static int build_groups(void)
{
    int i, n_real = n_gvs, n_pairs = 0, cap_pairs = 0, b, ok = 0;
    struct pair *pairs = NULL;
    int32_t *bucket = (int32_t *)alloc(sizeof(int32_t) * BUCKETS);
    cell_head = (int32_t *)alloc(sizeof(int32_t) * HASH_SIZE);
    cell_next = (int32_t *)alloc(sizeof(int32_t) * (uint32_t)(n_gvs + 1));
    map_node = (int32_t *)alloc(sizeof(int32_t) * 65536);
    map_pt = (int32_t *)alloc(sizeof(int32_t) * 65536);
    if (!bucket || !cell_head || !cell_next || !map_node || !map_pt)
        goto done;
    for (i = 0; i < BUCKETS; i++)
        bucket[i] = -1;
    for (i = 0; i < HASH_SIZE; i++)
        cell_head[i] = -1;
    for (i = 0; i < 65536; i++)
        map_node[i] = map_pt[i] = -1;
    for (i = 0; i < n_real; i++) {
        uint32_t h = cell_hash(cell_of(gvs[i].w[0], CELL), cell_of(gvs[i].w[1], CELL), cell_of(gvs[i].w[2], CELL));
        cell_next[i] = cell_head[h];
        cell_head[h] = i;
    }
    /* each vertex's neighbours within TOL (other pieces, or the same piece's twin), and its map point */
    for (i = 0; i < n_real; i++) {
        double w[3];
        int32_t cx, cy, cz, dx, dy, dz, obj = gvs[i].obj;
        int mx, mz;
        w[0] = gvs[i].w[0]; w[1] = gvs[i].w[1]; w[2] = gvs[i].w[2];
        cx = cell_of(w[0], CELL); cy = cell_of(w[1], CELL); cz = cell_of(w[2], CELL);
        for (dx = -1; dx <= 1; dx++)
            for (dy = -1; dy <= 1; dy++)
                for (dz = -1; dz <= 1; dz++) {
                    int j;
                    for (j = cell_head[cell_hash(cx + dx, cy + dy, cz + dz)]; j >= 0; j = cell_next[j]) {
                        double d2;
                        if (j <= i)
                            continue;
                        d2 = distance2(w, gvs[j].w);
                        if (d2 > TOL * TOL || (obj == gvs[j].obj && d2 > 0.01))
                            continue;
                        if (!add_pair(&pairs, &n_pairs, &cap_pairs, bucket, i, j, d2))
                            goto done;
                    }
                }
        mx = nearest(w[0] / 1024.0);
        mz = nearest(w[2] / 1024.0);
        if (mx >= 0 && mx < 256 && mz >= 0 && mz < 256) {
            double m[3], d2;
            m[0] = 1024.0 * mx;
            m[1] = -32.0 * HEIGHTS[mz * 256 + mx];
            m[2] = 1024.0 * mz;
            d2 = distance2(w, m);
            if (d2 <= TOL * TOL) {
                int node = map_node[mz * 256 + mx];
                if (node < 0) {
                    node = add_gv(m, NULL, -1, 0, 1);
                    if (node < 0)
                        goto done;
                    map_node[mz * 256 + mx] = node;
                }
                if (!add_pair(&pairs, &n_pairs, &cap_pairs, bucket, node, i, d2))
                    goto done;
            }
        }
    }
    groups = (struct group *)alloc(sizeof *groups * (uint32_t)n_gvs);
    if (!groups)
        goto done;
    for (i = 0; i < n_gvs; i++) {
        struct group *gr = &groups[i];
        int k;
        gvs[i].root = i;
        gvs[i].next = -1;
        for (k = 0; k < 3; k++)
            gr->lo[k] = gr->hi[k] = gvs[i].w[k];
        gr->head = gr->tail = i;
        gr->count = 1;
        gr->map = gvs[i].obj < 0 ? (int32_t)(nearest(gvs[i].w[2] / 1024.0) * 256 + nearest(gvs[i].w[0] / 1024.0)) : -1;
    }
    for (b = 0; b < BUCKETS; b++) {  /* closest first */
        int p;
        for (p = bucket[b]; p >= 0; p = pairs[p].next)
            merge(pairs[p].a, pairs[p].b, groups);
    }
    ok = 1;
done:
    release(pairs);
    release(bucket);
    return ok;
}

/* Each group of two pieces or more, or with a map point, made a shared corner */
static void make_points(void)
{
    int i;
    for (i = 0; i < n_gvs; i++) {
        struct group *gr = &groups[i];
        int j, first = -1, two = 0, exact = 0, pt;
        if (gvs[i].root != i)
            continue;
        for (j = gr->head; j >= 0; j = gvs[j].next) {
            if (gvs[j].obj < 0)
                continue;
            if (first < 0)
                first = gvs[j].obj;
            else if (gvs[j].obj != first)
                two = 1;
            if (gvs[j].exact)
                exact = 1;
        }
        if (gr->map < 0 && !two)
            continue;
        if (gr->map >= 0) {
            int mx = gr->map & 255, mz = gr->map >> 8;
            pt = add_point(1024 * mx, -32 * HEIGHTS[mz * 256 + mx], 1024 * mz, gr->map);
            if (pt >= 0)
                map_pt[gr->map] = pt;
        } else {
            /* the pieces' average (each piece's corners averaged first), from the exact ones if any */
            double sum[3] = {0, 0, 0}, n = 0;
            int k;
            for (j = gr->head; j >= 0; j = gvs[j].next) {
                double piece_sum[3] = {0, 0, 0}, piece_n = 0;
                int o = gvs[j].obj, m;
                if (o < 0 || (exact && !gvs[j].exact) || gvs[j].counted)
                    continue;
                for (m = j; m >= 0; m = gvs[m].next)
                    if (gvs[m].obj == o && !gvs[m].counted && (!exact || gvs[m].exact)) {
                        for (k = 0; k < 3; k++)
                            piece_sum[k] += gvs[m].w[k];
                        piece_n++;
                        gvs[m].counted = 1;
                    }
                for (k = 0; k < 3; k++)
                    sum[k] += piece_sum[k] / piece_n;
                n++;
            }
            for (j = gr->head; j >= 0; j = gvs[j].next)
                gvs[j].counted = 0;
            if (n == 0)
                continue;
            pt = add_point(nearest(sum[0] / n), nearest(sum[1] / n), nearest(sum[2] / n), -1);
        }
        if (pt < 0)
            return;
        for (j = gr->head; j >= 0; j = gvs[j].next)
            gvs[j].point = pt;
    }
}

/* A vertex's place for the edges' tests: its shared corner's, or its own */
static void place_of(int g, double *w)
{
    if (gvs[g].point >= 0) {
        const struct point *p = &points[gvs[g].point];
        w[0] = p->w[0]; w[1] = p->w[1]; w[2] = p->w[2];
    } else {
        w[0] = gvs[g].w[0]; w[1] = gvs[g].w[1]; w[2] = gvs[g].w[2];
    }
}

/* A vertex's shared corner, made now if it has none (one for all its piece's vertices at that place) */
static int point_of(int g)
{
    int32_t cx, cy, cz, dx, dy, dz;
    int pt;
    if (gvs[g].point >= 0)
        return gvs[g].point;
    pt = add_point(nearest(gvs[g].w[0]), nearest(gvs[g].w[1]), nearest(gvs[g].w[2]), -1);
    if (pt < 0)
        return -1;
    cx = cell_of(gvs[g].w[0], CELL);
    cy = cell_of(gvs[g].w[1], CELL);
    cz = cell_of(gvs[g].w[2], CELL);
    for (dx = -1; dx <= 1; dx++)
        for (dy = -1; dy <= 1; dy++)
            for (dz = -1; dz <= 1; dz++) {
                int j;
                for (j = cell_head[cell_hash(cx + dx, cy + dy, cz + dz)]; j >= 0; j = cell_next[j])
                    if (j < n_gvs && gvs[j].obj == gvs[g].obj && gvs[j].point < 0 && distance2(gvs[j].w, gvs[g].w) <= 0.01)
                        gvs[j].point = pt;
            }
    gvs[g].point = pt;
    return pt;
}

/* A map point beside a hole, as a shared corner */
static int map_point(int mx, int mz)
{
    int map = mz * 256 + mx, pt;
    if (map_pt[map] >= 0)
        return map_pt[map];
    pt = add_point(1024 * mx, -32 * HEIGHTS[map], 1024 * mz, map);
    if (pt >= 0)
        map_pt[map] = pt;
    return pt;
}

/* what one edge gains */
struct gain { double t; int32_t point; };

static int add_gain(struct gain *gains, int n, int most, double t, int point)
{
    int i;
    for (i = 0; i < n; i++)
        if (gains[i].point == point || absolute(gains[i].t - t) < 1e-6)
            return n;
    if (n >= most)
        return most + 1;  /* too many: the caller gives up on the polygon */
    gains[n].t = t;
    gains[n].point = point;
    return n + 1;
}

/* the edges' grid: every vertex of a piece by its place */
static int32_t *edge_head, *edge_next;

static int make_edge_grid(void)
{
    int i;
    edge_head = (int32_t *)alloc(sizeof(int32_t) * HASH_SIZE);
    edge_next = (int32_t *)alloc(sizeof(int32_t) * (uint32_t)(n_gvs + 1));
    if (!edge_head || !edge_next)
        return 0;
    for (i = 0; i < HASH_SIZE; i++)
        edge_head[i] = -1;
    for (i = 0; i < n_gvs; i++) {
        double w[3];
        uint32_t h;
        if (gvs[i].obj < 0)
            continue;
        place_of(i, w);
        h = cell_hash(cell_of(w[0], EDGE_CELL), cell_of(w[1], EDGE_CELL), cell_of(w[2], EDGE_CELL));
        edge_next[i] = edge_head[h];
        edge_head[h] = i;
    }
    return 1;
}

/* One candidate for edge a-b (d = b - a): its way along, if it lies on the edge between its ends */
static int on_edge(const double *a, const double *d, double len2, double len, const double *w, double *t_out)
{
    double t = ((w[0] - a[0]) * d[0] + (w[1] - a[1]) * d[1] + (w[2] - a[2]) * d[2]) / len2, e2;
    if (t * len <= END_CLEAR || (1 - t) * len <= END_CLEAR)
        return 0;
    e2 = square(a[0] + t * d[0] - w[0]) + square(a[1] + t * d[1] - w[1]) + square(a[2] + t * d[2] - w[2]);
    if (e2 > ON_EDGE * ON_EDGE)
        return 0;
    *t_out = t;
    return 1;
}

/* The corners lying along edge a-b of piece obj, between its ends, in order from a; more than
 * most if there are too many */
static int edge_gains(int obj, const double *a, const double *b, struct gain *gains, int most)
{
    double d[3], len2, len, lo[3], hi[3];
    int n = 0, k, steps, s;
    int32_t last[3] = {0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF};
    for (k = 0; k < 3; k++) {
        d[k] = b[k] - a[k];
        lo[k] = (a[k] < b[k] ? a[k] : b[k]) - ON_EDGE;
        hi[k] = (a[k] > b[k] ? a[k] : b[k]) + ON_EDGE;
    }
    len2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    if (len2 <= square(2 * END_CLEAR + 1))
        return 0;
    len = brr_square_root(len2);
    /* other pieces' corners: the cells along the edge, and those round them */
    steps = (int)(len / EDGE_CELL) + 1;
    for (s = 0; s <= steps && n <= most; s++) {
        double f = (double)s / steps;
        int32_t c[3], dx, dy, dz;
        for (k = 0; k < 3; k++)
            c[k] = cell_of(a[k] + f * d[k], EDGE_CELL);
        if (c[0] == last[0] && c[1] == last[1] && c[2] == last[2])
            continue;
        last[0] = c[0]; last[1] = c[1]; last[2] = c[2];
        for (dx = -1; dx <= 1; dx++)
            for (dy = -1; dy <= 1; dy++)
                for (dz = -1; dz <= 1; dz++) {
                    int j;
                    for (j = edge_head[cell_hash(c[0] + dx, c[1] + dy, c[2] + dz)]; j >= 0; j = edge_next[j]) {
                        double w[3], t;
                        int pt;
                        if (gvs[j].obj == obj)
                            continue;
                        place_of(j, w);
                        if (w[0] < lo[0] || w[0] > hi[0] || w[1] < lo[1] || w[1] > hi[1] || w[2] < lo[2] || w[2] > hi[2])
                            continue;
                        if (!on_edge(a, d, len2, len, w, &t))
                            continue;
                        pt = point_of(j);
                        if (pt >= 0)
                            n = add_gain(gains, n, most, t, pt);
                    }
                }
    }
    /* map points beside holes */
    {
        int32_t mx0 = cell_of(lo[0], 1024.0) + 1, mx1 = cell_of(hi[0], 1024.0);
        int32_t mz0 = cell_of(lo[2], 1024.0) + 1, mz1 = cell_of(hi[2], 1024.0);
        int32_t mx, mz;
        if (mx0 < 0) mx0 = 0;
        if (mz0 < 0) mz0 = 0;
        if (mx1 > 255) mx1 = 255;
        if (mz1 > 255) mz1 = 255;
        if ((int64_t)(mx1 - mx0 + 1) * (mz1 - mz0 + 1) <= 1024)
            for (mx = mx0; mx <= mx1 && n <= most; mx++)
                for (mz = mz0; mz <= mz1 && n <= most; mz++) {
                    double w[3], t;
                    int pt;
                    if (!hole_edge(mx, mz))
                        continue;
                    w[0] = 1024.0 * mx;
                    w[1] = -32.0 * HEIGHTS[mz * 256 + mx];
                    w[2] = 1024.0 * mz;
                    if (!on_edge(a, d, len2, len, w, &t))
                        continue;
                    pt = map_point(mx, mz);
                    if (pt >= 0)
                        n = add_gain(gains, n, most, t, pt);
                }
    }
    if (n > most)
        return n;
    /* in order along the edge */
    for (k = 1; k < n; k++) {
        struct gain g = gains[k];
        int j = k - 1;
        while (j >= 0 && gains[j].t > g.t) {
            gains[j + 1] = gains[j];
            j--;
        }
        gains[j + 1] = g;
    }
    return n;
}

/* a polygon with corners gained, as gathered */
struct pending {
    int poly;
    int n_outline, start;
    int32_t outline[MAX_OUTLINE];   /* >= 0: the polygon's corner c (as c); < 0: point -1 - p */
    int32_t light[MAX_OUTLINE];     /* a new corner's lighting record */
    double t[MAX_OUTLINE];          /* a new corner's way along its edge (for its texels) ... */
    int32_t from[MAX_OUTLINE];      /* ... and its edge's first corner */
};

static int32_t handler(int op) { return (int32_t)MODEL_OPS[op]; }

static void outline_place(const struct pending *pd, int j, double *w)
{
    const struct gpoly *p = &polys[pd->poly];
    int o = pd->outline[j];
    if (o >= 0) {
        place_of(corners[p->corner + o], w);
    } else {
        const struct point *q = &points[-1 - o];
        w[0] = q->w[0]; w[1] = q->w[1]; w[2] = q->w[2];
    }
}

/* Where the outline starts: the engine tells a polygon's facing from its first three corners
 * (poly_cull_outcodes, the sign of their screen cross product), so they should be three that
 * aren't in a line: an old corner and the outline's corners either side of it, the widest such */
static int outline_start(const struct pending *pd)
{
    int m = pd->n_outline, j, best = 0;
    double most = -1;
    if (pd->outline[0] == 0 && pd->outline[1] == 1 && pd->outline[2] == 2)
        return 0;  /* the polygon's own first three, as the engine had them */
    for (j = 0; j < m; j++) {
        double a[3], b[3], c[3], u[3], v[3], x, y, z, area2;
        if (pd->outline[j] < 0)
            continue;
        outline_place(pd, (j + m - 1) % m, a);
        outline_place(pd, j, b);
        outline_place(pd, (j + 1) % m, c);
        u[0] = a[0] - b[0]; u[1] = a[1] - b[1]; u[2] = a[2] - b[2];
        v[0] = c[0] - b[0]; v[1] = c[1] - b[1]; v[2] = c[2] - b[2];
        x = u[1] * v[2] - u[2] * v[1];
        y = u[2] * v[0] - u[0] * v[2];
        z = u[0] * v[1] - u[1] * v[0];
        area2 = x * x + y * y + z * z;
        if (area2 > most) {
            most = area2;
            best = (j + m - 1) % m;
        }
    }
    return best;
}

/* The polygon's op again with its gained corners, into the pool; false if it doesn't fit */
static int make_split(const struct pending *pd, struct split *s)
{
    const struct gpoly *p = &polys[pd->poly];
    const int32_t *op = p->op;
    int n = p->n, m = pd->n_outline, j, q, n_extras = 0, f = 0;
    int words = (p->kind == 6 ? (3 + 2 * m) + (3 + m) : 4 + m) + 2;
    int32_t *stream, *offs, extra_of[MAX_OUTLINE];
    const int32_t *offsets = p->kind == 6 ? op + 3 : op + 4;
    for (j = 0; j < m; j++)
        extra_of[j] = pd->outline[j] < 0 ? n_extras++ : -1;
    s->op = op;
    s->stream = stream = (int32_t *)from_pool(4 * (uint32_t)words);
    s->records = (uint8_t *)from_pool(RECORD * (uint32_t)n_extras);
    s->extras = (struct extra *)from_pool(sizeof(struct extra) * (uint32_t)n_extras);
    s->fix_at = (uint8_t *)from_pool((uint32_t)n_extras);
    s->fix_extra = (uint8_t *)from_pool((uint32_t)n_extras);
    if (!stream || !s->records || !s->extras || !s->fix_at || !s->fix_extra)
        return 0;
    s->n_extras = n_extras;
    s->made_for = NULL;
    for (j = 0; j < m; j++)
        if (extra_of[j] >= 0) {
            s->extras[extra_of[j]].point = -1 - pd->outline[j];
            s->extras[extra_of[j]].light = pd->light[j];
        }
    if (p->kind == 6) {  /* op 5: the same texture slot and the outline's texels; then op 6 */
        const int32_t *uv = p->uvs;
        int32_t *t = stream;
        t[0] = handler(5);
        t[1] = (int32_t)(((const uint8_t *)(uv + 1) + uv[1]) - (const uint8_t *)(t + 1));
        t[2] = m;
        for (q = 0; q < m; q++) {
            int o;
            j = (pd->start + q) % m;
            o = pd->outline[j];
            if (o >= 0) {
                t[3 + 2 * q] = uv[3 + 2 * o];
                t[4 + 2 * q] = uv[4 + 2 * o];
            } else {  /* along its edge, from corner a to the next */
                int a = pd->from[j], b = (a + 1) % n;
                double tt = pd->t[j];
                t[3 + 2 * q] = nearest(uv[3 + 2 * a] + tt * (uv[3 + 2 * b] - uv[3 + 2 * a]));
                t[4 + 2 * q] = nearest(uv[4 + 2 * a] + tt * (uv[4 + 2 * b] - uv[4 + 2 * a]));
            }
        }
        t += 3 + 2 * m;
        t[0] = handler(6);
        t[1] = m;
        t[2] = op[2];               /* the face */
        offs = t + 3;
    } else {
        stream[0] = (int32_t)op[0];  /* op 2 or 14, as the polygon */
        stream[1] = m;
        stream[2] = op[2];          /* the colour */
        stream[3] = op[3];          /* the face */
        offs = stream + 4;
    }
    for (q = 0; q < m; q++) {
        j = (pd->start + q) % m;
        if (extra_of[j] >= 0) {
            offs[q] = 0;  /* filled in as it's drawn */
            s->fix_at[f] = (uint8_t)((offs + q) - stream);
            s->fix_extra[f] = (uint8_t)extra_of[j];
            f++;
        } else {
            offs[q] = offsets[pd->outline[j]];
        }
    }
    {   /* then on past the polygon */
        int32_t *jump = offs + m;
        const int32_t *after = offsets + n;
        jump[0] = handler(7);
        jump[1] = (int32_t)((const uint8_t *)after - (const uint8_t *)(jump + 1));
    }
    s->n_fixes = f;
    return 1;
}

static int compare_entries(const struct entry *a, const struct entry *b)
{
    if (a->op != b->op)
        return a->op < b->op ? -1 : 1;
    return a->record - b->record;
}

static void free_level(void)
{
    memset(logged, 0, sizeof logged);
    release(points); points = NULL; n_points = cap_points = 0;
    release(entries); entries = NULL; n_entries = 0;
    release(splits); splits = NULL; n_splits = 0;
    release(pieces); pieces = NULL; n_pieces = 0;
    if (pool)
        VirtualFree(pool, 0, MEM_RELEASE);
    pool = NULL;
    pool_used = pool_size = 0;
    memset(brr_weld_hash, 0, sizeof brr_weld_hash);
    level_ready = 0;
}

static void free_build(void)
{
    release(gvs); gvs = NULL; n_gvs = cap_gvs = 0;
    release(groups); groups = NULL;
    release(polys); polys = NULL; n_polys = cap_polys = 0;
    release(corners); corners = NULL; n_corners = cap_corners = 0;
    release(map_node); map_node = NULL;
    release(map_pt); map_pt = NULL;
    release(cell_head); cell_head = NULL;
    release(cell_next); cell_next = NULL;
    release(edge_head); edge_head = NULL;
    release(edge_next); edge_next = NULL;
}

/* What the table is made for: the level (its name, objects and where they stand, their models)
 * and its ground. As shadow.c's course key: not the heights or angles objects change as they're
 * knocked down (those are left as the engine draws them, piece_now) */
static uint32_t key_now(void)
{
    const uint8_t *objects = OBJECTS;
    const char *name = LEVEL_NAME;
    int count = OBJECT_COUNT, i;
    uint32_t key = (uint32_t)(uintptr_t)objects * 31 + (uint32_t)count;
    for (i = 0; i < 16 && name[i] && name[i] != '.'; i++)
        key = key * 31 + (uint8_t)name[i];
    if (objects)
        for (i = 0; i < count; i++) {
            const uint8_t *o = objects + (size_t)i * OBJECT_SIZE;
            key = key * 31 + *(const uint32_t *)(o + 0);
            key = key * 31 + *(const uint32_t *)(o + 8);
            key = key * 31 + *(const uint32_t *)(o + 0x18);
        }
    for (i = 0; i < 65536; i += 61)
        key = key * 31 + HEIGHTS[i];
    return key;
}

/* the build's numbers, for the log */
static int stat_vertices, stat_points, stat_map_points, stat_moved, stat_split, stat_gained, stat_skipped;
static double stat_most;

static void build(void)
{
    const uint8_t *objects = OBJECTS;
    int count = OBJECT_COUNT, i, c;
    int32_t *rec = (int32_t *)alloc(sizeof(int32_t) * MAX_RECORDS);
    struct pending *pd = (struct pending *)alloc(sizeof *pd);
    DWORD started = GetTickCount();
    stat_vertices = stat_points = stat_map_points = stat_moved = stat_split = stat_gained = stat_skipped = 0;
    stat_versions_left = 0;
    stat_most = 0;
    if (!rec || !pd || !objects || count <= 0)
        goto done;
    pieces = (struct piece *)alloc(sizeof *pieces * (uint32_t)count);
    if (!pieces)
        goto done;
    n_pieces = count;
    for (i = 0; i < count; i++) {
        const uint8_t *o = objects + (size_t)i * OBJECT_SIZE;
        struct piece *p = &pieces[i];
        p->at[0] = *(const int32_t *)o;
        p->at[1] = *(const int32_t *)(o + 4);
        p->at[2] = *(const int32_t *)(o + 8);
        p->angles[0] = *(const int16_t *)(o + 0xC);
        p->angles[1] = *(const int16_t *)(o + 0xE);
        p->angles[2] = *(const int16_t *)(o + 0x10);
        walk_object(i, o, rec);
    }
    stat_vertices = n_gvs;
    if (!build_groups())
        goto done;
    make_points();
    /* the polygons' edges: corners gained where other corners lie along them */
    pool_size = 8u << 20;
    pool = (uint8_t *)VirtualAlloc(NULL, pool_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!pool || !make_edge_grid())
        goto done;
    splits = (struct split *)alloc(sizeof *splits * (uint32_t)(n_polys ? n_polys : 1));
    if (!splits)
        goto done;
    if (!(cfg.debug_weld_check & 2))
        for (i = 0; i < n_polys; i++) {
            const struct gpoly *p = &polys[i];
            int n = p->n, m = 0, gained = 0, ok = 1;
            if (n < 3 || (p->kind == 6 && !p->uvs))
                continue;
            for (c = 0; c < n && ok; c++) {
                struct gain gains[MAX_OUTLINE];
                double a[3], b[3];
                int k, g;
                place_of(corners[p->corner + c], a);
                place_of(corners[p->corner + (c + 1) % n], b);
                g = edge_gains(p->obj, a, b, gains, MAX_OUTLINE);
                if (m + 1 + g > MAX_OUTLINE) {
                    ok = 0;
                    break;
                }
                pd->outline[m] = c;
                pd->light[m] = 0;
                pd->t[m] = 0;
                pd->from[m] = c;
                m++;
                for (k = 0; k < g; k++) {
                    int nearer = corners[p->corner + (gains[k].t < 0.5 ? c : (c + 1) % n)];
                    pd->outline[m] = -1 - gains[k].point;
                    pd->light[m] = gvs[nearer].record;
                    pd->t[m] = gains[k].t;
                    pd->from[m] = c;
                    m++;
                    gained++;
                }
            }
            if (!ok) {
                stat_skipped++;
                continue;
            }
            if (!gained)
                continue;
            pd->poly = i;
            pd->n_outline = m;
            pd->start = outline_start(pd);
            if (!make_split(pd, &splits[n_splits])) {
                stat_skipped++;
                continue;
            }
            {   /* polygons come piece by piece, so a piece's splits are together */
                struct piece *pc = &pieces[p->obj];
                if (!pc->n_splits)
                    pc->first_split = n_splits;
                pc->n_splits++;
            }
            brr_weld_hash[((uint32_t)(uintptr_t)p->op >> 2) & (SPLIT_HASH - 1)] = 1;
            n_splits++;
            stat_split++;
            stat_gained += gained;
        }
    /* each piece's entries (vertices come piece by piece; sorted by op within each) */
    {
        int n = 0, k;
        for (i = 0; i < n_gvs; i++)
            if (gvs[i].obj >= 0 && gvs[i].point >= 0)
                n++;
        entries = (struct entry *)alloc(sizeof *entries * (uint32_t)(n ? n : 1));
        if (!entries)
            goto done;
        for (i = 0; i < n_gvs; i++) {
            struct gv *g = &gvs[i];
            const struct point *pt;
            struct piece *p;
            double d;
            if (g->obj < 0 || g->point < 0)
                continue;
            p = &pieces[g->obj];
            if (!p->n_entries)
                p->first_entry = n_entries;
            pt = &points[g->point];
            d = brr_square_root(square(pt->w[0] - g->w[0]) + square(pt->w[1] - g->w[1]) + square(pt->w[2] - g->w[2]));
            entries[n_entries].op = g->op;
            entries[n_entries].record = g->record;
            entries[n_entries].point = g->point;
            entries[n_entries].moved = d > 0.01;
            entries[n_entries].pad = 0;
            n_entries++;
            p->n_entries++;
            if (d > 0.01)
                stat_moved++;
            if (d > stat_most)
                stat_most = d;
        }
        for (i = 0; i < n_pieces; i++) {
            struct piece *p = &pieces[i];
            for (k = 1; k < p->n_entries; k++) {
                struct entry e = entries[p->first_entry + k];
                int j = k - 1;
                while (j >= 0 && compare_entries(&entries[p->first_entry + j], &e) > 0) {
                    entries[p->first_entry + j + 1] = entries[p->first_entry + j];
                    j--;
                }
                entries[p->first_entry + j + 1] = e;
            }
        }
    }
    if (cfg.debug_weld_check & 8)
        for (i = 0; i < n_pieces; i++)
            if (pieces[i].n_entries || pieces[i].n_splits)
                brr_log("weld: piece %d: %d shared corners, %d polygons gaining corners", i, pieces[i].n_entries,
                        pieces[i].n_splits);
    if (detail_piece() > 0 && detail_piece() < n_pieces) {  /* one piece in detail */
        const struct piece *p = &pieces[detail_piece()];
        for (i = 0; i < p->n_entries; i++) {
            const struct entry *e = &entries[p->first_entry + i];
            const struct point *q = &points[e->point];
            brr_log("weld: piece %d: op %p record %d: shared corner %d at %ld,%ld,%ld (map %ld)%s",
                    detail_piece(), (const void *)e->op, e->record, e->point, (long)q->w[0], (long)q->w[1],
                    (long)q->w[2], (long)q->map, e->moved ? ", moved" : "");
        }
        for (i = 0; i < n_gvs; i++)
            if (gvs[i].obj == detail_piece())
                brr_log("weld: piece %d: op %p record %d at %.1f,%.1f,%.1f%s", detail_piece(),
                        (const void *)gvs[i].op, gvs[i].record, gvs[i].w[0], gvs[i].w[1], gvs[i].w[2],
                        gvs[i].exact ? " (exact)" : "");
    }
    stat_points = n_points;
    for (i = 0; i < n_points; i++)
        if (points[i].map >= 0)
            stat_map_points++;
    level_ready = 1;
done:
    release(rec);
    release(pd);
    free_build();
    if (!level_ready)
        free_level();
    brr_log("weld: %s for %.16s: %d corners of %d pieces gathered (%d versions left as they are), %d shared "
            "corners (%d on map points), %d corners moved (at most %.1f model units), %d polygons gaining %d "
            "corners (%d too many to take), %lu KB, %lu ms",
            level_ready ? "made" : "failed", LEVEL_NAME, stat_vertices, n_pieces, stat_versions_left, stat_points,
            stat_map_points, stat_moved, stat_most, stat_split, stat_gained, stat_skipped,
            (unsigned long)(pool_used / 1024), (unsigned long)(GetTickCount() - started));
}

/* The level's table, made again when the level is another (from the first view of each) */
void brr_weld_level(void)
{
    uint32_t key = key_now();
    if (key == level_key)
        return;
    level_key = key;
    free_level();
    free_build();
    build();
}
