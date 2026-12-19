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
 *      edge and each portal's top; the start grids), or a piece's corner part-way along the
 *      ground's edge beside a hole (the start grids, half a square out from the map's). The edge
 *      without the corner is one straight line between its two end pixels; the other is a chain
 *      through the corner's own pixel, a fraction of a pixel off that line; pixels between the two
 *      belong to neither, and the sky shows through.
 * And a fourth, of the levels' own making: the holes they leave in the ground (tiles 0xF0 and up)
 * under start grids, ramps and city blocks as well as tunnels, through which the sky shows wherever
 * the piece over the hole doesn't close it exactly (a block's flat base over a slope).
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
 *   - A corner part-way along the ground's edge beside a hole (within TOL of it) becomes a shared
 *     corner on that edge, tied to it (make_ties, tie_to_ground).
 *   - A polygon edge with another piece's corner lying along it (within ON_EDGE of its line, more
 *     than END_CLEAR from its ends), or a map point (the ground's corner), gains that corner:
 *     the polygon is drawn as the same polygon with the new corners in its outline, so its edge
 *     follows the neighbour's corner by corner (the engine fills any convex outline, collinear
 *     corners included, up to 31 corners).
 *   - Holes in the ground that no piece reaches far under (all but the tunnels') are drawn as
 *     ground, with the texture round them (make_fills); driving is unchanged.
 * Each view:
 *   - Sites corner_op_*: as model_op_vertices (0x4412F0) finishes a vertex op, each of the drawn
 *     piece's shared corners in it is worked out again from its one place: the camera's matrix
 *     times (place - 2 x camera), in whole numbers, then projected as model_op_vertices does
 *     (x 256, x scale / z, truncated). Every piece sharing a corner gets the very same record, so
 *     the same pixel. A corner on a map point takes the pixel the ground gives it in this view
 *     (fog.c's fog_cell notes each one as the list is made), as the ground can't move; a corner
 *     tied to the ground's edge goes a pixel past that edge's line, onto the ground's side, unless
 *     the hole is drawn as ground (ours, or a hole tile with a texture of its own) wherever the
 *     ground is.
 *   - Sites weld_poly_*: as a polygon op with new corners starts (model_op_poly_flat 0x441640,
 *     model_op_poly_textured 0x4417E0, model_op_poly_stipple 0x441890), our copy of it runs
 *     instead: the same op (colour, face, texture and texel coordinates), its outline with the new
 *     corners, then a jump back past the polygon. A textured one's texels go 16.16 through an op
 *     of ours (thunks.asm, brr_op_texels_fine), so a new corner's are where its edge has them:
 *     op 5 takes whole texels, and a start grid's half-texel, 17 units, bent its squares
 *     (2026-12-19). The new corners' records are ours, filled from
 *     their shared corners in the same way, lit by the normal of the nearer old corner, and kept
 *     in row order between the polygon's own corners (keep_rows): the engine's fill walks each side
 *     down the screen, and a pixel's rounding along a long, nearly level edge had sent a side back
 *     up (Germany's start line lost wedges).
 *   - Sites backface_model and backface_polygon (thunks.asm, brr_backface): a ring the near
 *     clipper started again that holds a new corner faces as its whole outline does
 *     (brr_weld_facing). The engine takes the first three corners, and once the clipper had
 *     trimmed a corner behind the camera those could be three along one edge: a piece seen from
 *     above with a corner behind the camera was dropped.
 * Pieces whose corners all lie apart stay as the engine draws them. Drawing only: collisions,
 * the race and the level's records are as they were; the models aren't changed. The ground is
 * never moved. */
#include "brrfix.h"
#include <string.h>

double brr_sine_units(int32_t angle);  /* angles.c */
double brr_square_root(double v);      /* angles.c */

#define OBJECT_SIZE   39
#define RECORD        64          /* the engine's vertex records */
#define CLIP_POOL     256         /* the clippers' records (clip_vertex_pool 0x543410) */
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
#define TILES_W       ((uint8_t *)G_land_tiles)
#define COLOUR_A      ((uint8_t *)G_tile_colour_a)     /* MAP.CHT: what driving reads */
#define COLOUR_B      ((uint8_t *)G_tile_colour_b)
#define TEXTURE       ((uint8_t *)G_tile_texture)      /* below 0xC0: a texture square */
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
    int32_t tie;               /* the ground's edge it lies along (ties), or -1 */
};

struct tie {                   /* a hole's edge in the ground, with a shared corner part-way along it */
    uint16_t a, b;             /* its map points (z x 256 + x) */
    uint16_t q[2];             /* the drawn square's other two: the ground's side */
    uint16_t hole;             /* the hole's square (z x 256 + x) ... */
    uint8_t filled, pad;       /* ... and whether it's drawn as ground (make_fills, or a tile with a texture) */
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
    /* a textured one's texels, worked out as it's drawn from those the op 5 that ran set (a
     * billboard picks one of six pictures by its state, each branch with its own op 5, all
     * before the one op 6): outline corner q takes the texels of the polygon's corners uv_a[q]
     * and uv_b[q], uv_t[q] / 65536 of the way from a to b */
    uint8_t *uv_a, *uv_b;
    uint16_t *uv_t;
    int n_uv;
    /* its outline as drawn: m corners, their offsets at stream[offs_at ...], gained ones marked */
    int m, offs_at;
    uint8_t *gained;
};

struct piece {                 /* a level object's part of it */
    int32_t at[3];             /* where it was when it was made, to know it hasn't moved */
    int16_t angles[3];
    int32_t first_entry, n_entries;
    int32_t first_split, n_splits;
    int32_t left;              /* a version left as the engine draws it (not gathered) */
};

static struct point *points;
static int n_points, cap_points;
static struct tie *ties;
static int n_ties, cap_ties;

/* fog.c's receivers (shadow.c: the faces of ramps, decks and platforms, which the ground's pass fills
 * again for their shadows) are worked out from the pieces as they stand, and filled with their own
 * arithmetic: a pixel off the drawn face here and there, the face's edge left unlit in a dotted
 * line (Australia's ramp; the 1996 build's too). So every corner of theirs is drawn from one place,
 * shared or not, and found here by where the piece has it: the faces are filled from the very
 * pixels the engine draws them at */
#define RX_CLASS(c)   ((c) == 17 || (c) == 18 || (c) == 23 || (c) == 25)  /* shadow.c's */
#define MOVE_CELL     64.0        /* the receivers' corners' grid, model units */
#define MOVE_NEAR     4.0         /* model units: a receiver's corner this near a piece's corner is it */
#define MOVE_HASH     4096
struct move { double w[3]; int32_t point, next; };
static struct move *moves;
static int n_moves;
static int32_t *move_head;     /* MOVE_HASH: a cell's first receiver's corner, or -1 */
static uint32_t n_received, n_received_pixels;
struct rx_edge { int32_t a, b, first, n; };  /* a receiver's edge from corner a to b, drawn with corners gained */
static struct rx_edge *rx_edges;
static int n_rx_edges, cap_rx_edges;
static int32_t *rx_gained;     /* their gained corners, in order from a */
static int n_rx_gained, cap_rx_gained;

struct fill { uint16_t cell; uint8_t tile; uint8_t pad; };  /* a hole drawn as ground, and its tile */
struct fill_tile { uint8_t tile, from, texture, pad; };     /* a tile of ours: a hole tile's colours, a texture */
static struct fill *fills;
static int n_fills;
static struct fill_tile fill_tiles[16];
static int n_fill_tiles;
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

static uint32_t n_corner_draws, n_split_draws, n_views, n_ground_pixels, n_tied, n_rows_kept, most_rows_kept;
static uint32_t n_outlines, n_outlines_kept, n_outlines_dropped;  /* brr_weld_facing */
uint32_t brr_weld_rings;       /* thunks.asm: nonzero while a level's polygons may have gained corners */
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
    points[n_points].tie = -1;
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

/* ---- the one record ---- */

static int64_t floor_div(int64_t n, int64_t d)
{
    int64_t q = n / d;
    return (n % d != 0 && ((n < 0) != (d < 0))) ? q - 1 : q;
}

static int64_t ceil_div(int64_t n, int64_t d)
{
    return -floor_div(-n, d);
}

#define TIE_MOST 4  /* pixels a tied corner may move; more, and something else is wrong: left as it is */

/* The holes drawn as ground are drawn wherever the ground is: ours (make_fills) and the hole tiles
 * with a texture of their own (SNOW2's and SNOW3's since 1996, CITY1's with the Data tab's ramps'
 * ground) are drawn by the textured writers, and the ground is textured as far as it's drawn
 * (texture_distance=draw, the default). With a shorter texture distance the flat writers leave them
 * out beyond it, as holes */
static int fills_everywhere(void)
{
    return !(cfg.debug_weld_check & 64) && brr_far_distance > 0 && brr_draw_texture >= (uint32_t)brr_far_distance;
}

/* A shared corner part-way along a hole's edge in the ground. The ground's edge is one straight line
 * between its map points' pixels (it can't gain corners); the pieces' edges bend through the
 * corner's own pixel, up to a pixel to either side of that line, and on the hole's side the sky
 * shows between them (Italy's start grid, half a square out from the map's). So the corner's pixel
 * goes a pixel past the ground's line, onto the ground's side: the pieces then overlap the ground's
 * edge instead of falling short of it. Across a mostly level line it moves up or down, along a mostly
 * upright one left or right, as the engine fills a polygon row by row. Pixels as the ground has
 * them this view; unchanged if it doesn't have them all. Not where the hole is drawn as ground
 * (fills_everywhere): there the pixel past the line only bent the piece's edge, which the ground's
 * own corners along it (gained, on the ground's pixels) leave on the line */
static void tie_to_ground(const struct tie *t, int32_t *sx, int32_t *sy)
{
    const struct ground_pixel *a = &ground[t->a], *b = &ground[t->b], *q = NULL;
    int64_t dx, dy, side;
    int32_t want;
    int k;
    if (a->stamp != stamp || b->stamp != stamp)
        return;
    for (k = 0; k < 2 && !q; k++)
        if (ground[t->q[k]].stamp == stamp)
            q = &ground[t->q[k]];
    if (!q)
        return;
    dx = (int64_t)b->x - a->x;
    dy = (int64_t)b->y - a->y;
    if ((dx < 0 ? -dx : dx) >= (dy < 0 ? -dy : dy)) {
        /* the line's y at x is a.y + dy (x - a.x) / dx; the ground below it (greater y), or above */
        int64_t num = dy * ((int64_t)*sx - a->x);
        if (dx == 0)
            return;
        side = ((int64_t)q->y - a->y) * dx - dy * ((int64_t)q->x - a->x);
        if (side == 0)
            return;
        if ((side > 0) == (dx > 0)) {
            want = (int32_t)(a->y + 1 + ceil_div(num, dx));
            if (*sy >= want || want - *sy > TIE_MOST)
                return;
        } else {
            want = (int32_t)(a->y - 1 + floor_div(num, dx));
            if (*sy <= want || *sy - want > TIE_MOST)
                return;
        }
        *sy = want;
    } else {
        /* the line's x at y is a.x + dx (y - a.y) / dy; the ground to its right, or left */
        int64_t num = dx * ((int64_t)*sy - a->y);
        side = ((int64_t)q->x - a->x) * dy - dx * ((int64_t)q->y - a->y);
        if (side == 0)
            return;
        if ((side > 0) == (dy > 0)) {
            want = (int32_t)(a->x + 1 + ceil_div(num, dy));
            if (*sx >= want || want - *sx > TIE_MOST)
                return;
        } else {
            want = (int32_t)(a->x - 1 + floor_div(num, dy));
            if (*sx <= want || *sx - want > TIE_MOST)
                return;
        }
        *sx = want;
    }
    n_tied++;
}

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
    if (p->tie >= 0 && p->map < 0 && ground && !(cfg.debug_weld_check & 32)
        && !(ties[p->tie].filled && fills_everywhere()))
        tie_to_ground(&ties[p->tie], &sx, &sy);
    *(int32_t *)(r + 0x10) = sx;
    *(int32_t *)(r + 0x0C) = sy;
    *(int32_t *)(r + 0x14) = (int32_t)(0x1FFFFFFFFFFFFFLL / z);
    return 1;
}

/* ---- each view ---- */

/* The holes drawn as ground (make_fills): their squares given our tiles, each view, as loading a
 * course again reads the map afresh. Driving reads only a tile's colours, and ours have the hole
 * tile's own; the textured ground writers draw any tile with a texture, holes' too (world.md 3.3) */
static void apply_fills(void)
{
    int i;
    if (cfg.debug_weld_check & 64)
        return;
    for (i = 0; i < n_fill_tiles; i++) {
        const struct fill_tile *f = &fill_tiles[i];
        COLOUR_A[f->tile] = COLOUR_A[f->from];
        COLOUR_B[f->tile] = COLOUR_B[f->from];
        TEXTURE[f->tile] = f->texture;
    }
    for (i = 0; i < n_fills; i++)
        TILES_W[fills[i].cell] = fills[i].tile;
}

/* ... and taken back, where a square still has our tile (no course uses tiles 0xF1 to 0xFF) */
static void unapply_fills(void)
{
    int i, k;
    for (i = 0; i < n_fills; i++)
        for (k = 0; k < n_fill_tiles; k++)
            if (fill_tiles[k].tile == fills[i].tile && TILES_W[fills[i].cell] == fills[i].tile) {
                TILES_W[fills[i].cell] = fill_tiles[k].from;
                break;
            }
}

/* sky.c, as each 3D view starts (the level's table made first if the level is new) */
void brr_weld_view_begin(void)
{
    level_on = painting = 0;
    brr_weld_rings = 0;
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
    if (level_on) {
        n_views++;
        apply_fills();
    }
    brr_weld_rings = level_on && n_splits > 0 && pool_used > 0;
    if (n_views && (int32_t)(GetTickCount() - report_at) >= 0) {
        brr_log("weld: %lu views: %lu shared corners drawn (%lu tied to the ground's edge), %lu polygons drawn with "
                "corners gained (%lu of those corners kept in row order, moved at most %lu rows), %lu ground pixels "
                "noted, %lu receivers' corners where they're drawn (%lu at the engine's own pixel); %lu clipped "
                "polygons facing by their whole outline (%lu kept that the first three corners would have dropped, "
                "%lu dropped that they'd have kept)",
                (unsigned long)n_views, (unsigned long)n_corner_draws, (unsigned long)n_tied,
                (unsigned long)n_split_draws, (unsigned long)n_rows_kept, (unsigned long)most_rows_kept,
                (unsigned long)n_ground_pixels, (unsigned long)n_received, (unsigned long)n_received_pixels,
                (unsigned long)n_outlines, (unsigned long)n_outlines_kept, (unsigned long)n_outlines_dropped);
        if (cfg.debug_weld_check & 1)
            brr_log("weld: check: shared corners where their pieces have them, against the engine's own pixel: "
                    "%lu the same, %lu a pixel apart, %lu more (at most %lu)", (unsigned long)check_same,
                    (unsigned long)check_one, (unsigned long)check_more, (unsigned long)check_most);
        n_views = n_corner_draws = n_split_draws = n_ground_pixels = n_tied = n_rows_kept = most_rows_kept = 0;
        n_received = 0;
        n_received_pixels = 0;
        n_outlines = n_outlines_kept = n_outlines_dropped = 0;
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
        && detail_piece() > 0 && detail_piece() < n_pieces) {  /* tests: the detail piece's map points */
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
        if (detail_piece() > 0 && detail_piece() == (int)(p - pieces)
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

/* The engine fills a polygon row by row between a left and a right side, each walked from its top
 * corner down (edge_scan): a side must only go down the screen. Gained corners lie on their edge's
 * line in the world, but on the screen each has its own pixel (a ground corner the ground's, any
 * other its own projection), which can fall a pixel off the line between the polygon's own corners;
 * across a long, nearly level edge (a start grid's, seen from its side) that pixel above or below
 * the line goes up where the side goes down, and the fill lost a wedge of the polygon and left
 * streaks under it (Germany's start line, "odd warped parts where it curves"). So between two of
 * the polygon's own corners its gained ones keep their order down the screen: each row between
 * those two corners' rows, and none above the one before it (or below, up the screen); columns
 * are left as they are. Corners behind the near plane are left to the clipper */
static int on_screen(const uint8_t *r)
{
    return (*(const int32_t *)(r + 8) >> 8) >= NEAR_Z;
}

static void keep_rows(const struct split *s, uint8_t *v)
{
    const int32_t *offs = s->stream + s->offs_at;
    int m = s->m, first, a;
    for (first = 0; first < m && s->gained[first]; first++)
        ;
    if (first == m)
        return;
    a = first;
    do {
        int b = (a + 1) % m, k;
        while (s->gained[b])
            b = (b + 1) % m;
        if (b != (a + 1) % m && on_screen(v + offs[a]) && on_screen(v + offs[b])) {
            int32_t ya = *(const int32_t *)(v + offs[a] + 0xC), yb = *(const int32_t *)(v + offs[b] + 0xC);
            int32_t lo = ya < yb ? ya : yb, hi = ya < yb ? yb : ya, last = ya;
            for (k = (a + 1) % m; k != b; k = (k + 1) % m)
                if (!on_screen(v + offs[k]))
                    break;
            if (k == b)
                for (k = (a + 1) % m; k != b; k = (k + 1) % m) {
                    int32_t *y = (int32_t *)(v + offs[k] + 0xC);
                    int32_t want = *y < lo ? lo : *y > hi ? hi : *y;
                    if (ya <= yb ? want < last : want > last)
                        want = last;
                    if (want != *y) {
                        uint32_t moved = (uint32_t)(want > *y ? want - *y : *y - want);
                        if (moved > most_rows_kept)
                            most_rows_kept = moved;
                        *y = want;
                        n_rows_kept++;
                    }
                    last = want;
                }
        }
        a = b;
    } while (a != first);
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
    if (s->n_uv) {  /* the texels the op 5 that ran left for this polygon (u, v << 16, by corner) */
        const int32_t *live = *(const int32_t *const *)G_poly_uv_list_ptr;
        int32_t *t = s->stream + 3;
        for (i = 0; i < s->n_uv; i++) {
            const int32_t *a = live + 2 * s->uv_a[i], *b = live + 2 * s->uv_b[i];
            int64_t f = s->uv_t[i];
            t[2 * i] = a[0] + (int32_t)(((int64_t)(b[0] - a[0]) * f + 32768) >> 16);
            t[2 * i + 1] = a[1] + (int32_t)(((int64_t)(b[1] - a[1]) * f + 32768) >> 16);
        }
    }
    if (!(cfg.debug_weld_check & 128))
        keep_rows(s, v);
    n_split_draws++;
    if (cfg.debug_weld_check & 8)
        log_piece(p, 1, s->n_extras);
    return s->stream;
}

/* thunks.asm, _brr_backface (sites backface_model and backface_polygon), while brr_weld_rings is
 * set: which way the ring through THIRD, the facing test's third corner, faces. The engine takes
 * the screen cross product of a ring's first three corners (outline_start picks ours so they
 * aren't in a line). But the near clipper (clip_poly_near 0x443330) starts the ring again: with
 * one corner behind the camera, at the second of the two corners it made on the near plane, then
 * the two after it; with more, at the two it made, then the first corner in front. In a copy of
 * ours the first can be three along one edge that gained corners, in a line, and the product's
 * sign was whatever the pixels' rounding made it: a piece seen from above with a corner behind
 * the camera was dropped whole (Germany's start grid, the attract demo's 50th picture: the ground
 * showed through). So a ring the clipper started again (at a record of its pool) that holds a
 * gained corner (a record of ours, in our pool) faces as its whole outline does, by the sign of
 * its area, in 64 bits (a corner on the near plane can lie millions of pixels off the screen).
 * Other rings keep the engine's test, a product of 0 drawn: their first three are outline_start's,
 * and an outline's area is no surer for a sliver a pixel or two wide, which the engine draws.
 * HIGH is the product's high dword, returned as it is for those; for ours, -1 (turned away) or 0 */
int32_t __cdecl brr_weld_facing(const uint8_t *third, int32_t high)
{
    const uint8_t *lo = pool, *hi = pool + pool_used, *r = third;
    const uint8_t *start = *(const uint8_t *const *)(*(const uint8_t *const *)(third + 0x2C) + 0x2C);
    int64_t area = 0;
    int n = 0;
    if (start < (const uint8_t *)G_clip_vertex_pool
        || start >= (const uint8_t *)G_clip_vertex_pool + CLIP_POOL * RECORD)
        return high;
    while (r < lo || r >= hi) {  /* a ring has 31 corners at most (poly_cull_outcodes) */
        r = *(const uint8_t *const *)(r + 0x28);
        if (r == third || ++n == 32)
            return high;
    }
    r = third;
    n = 0;
    do {
        const uint8_t *next = *(const uint8_t *const *)(r + 0x28);
        area += (int64_t)*(const int32_t *)(r + 0x10) * *(const int32_t *)(next + 0x0C)
                - (int64_t)*(const int32_t *)(next + 0x10) * *(const int32_t *)(r + 0x0C);
        r = next;
    } while (r != third && ++n < 32);
    n_outlines++;
    if (area >= 0 && high < 0)
        n_outlines_kept++;
    else if (area < 0 && high >= 0)
        n_outlines_dropped++;
    return area < 0 ? -1 : 0;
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
            pieces[index].left = 1;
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

static uint32_t move_hash(int32_t cx, int32_t cz)
{
    return ((uint32_t)cx * 73856093u ^ (uint32_t)cz * 83492791u) & (MOVE_HASH - 1);
}

/* fog.c's receivers, each view: a ramp's, deck's or platform's corner (world units, as shadow.c
 * has it) put at the place it's drawn from, and its pixel as the engine draws it this view
 * (screen: x, y, and z in whole units of view space), from the same record brr_weld_op gives the
 * engine. 2 with the pixel; 1 with the place only (nearer than the near plane, where the clipper
 * works from the place); 0 if it isn't one of theirs */
int brr_weld_receiver(float *corner, int32_t *screen, int32_t *id)
{
    double w[3], best_d2 = MOVE_NEAR * MOVE_NEAR;
    int32_t x0, x1, z0, z1, cx, cz, k, best = -1;
    uint8_t r[RECORD];
    const struct point *p;
    *id = -1;
    if (!level_on || !n_moves || !move_head || (cfg.debug_weld_check & 4))
        return 0;
    w[0] = corner[0] * 2.0;
    w[1] = corner[1] * 2.0;
    w[2] = corner[2] * 2.0;
    x0 = cell_of(w[0] - MOVE_NEAR, MOVE_CELL);
    x1 = cell_of(w[0] + MOVE_NEAR, MOVE_CELL);
    z0 = cell_of(w[2] - MOVE_NEAR, MOVE_CELL);
    z1 = cell_of(w[2] + MOVE_NEAR, MOVE_CELL);
    for (cx = x0; cx <= x1; cx++)
        for (cz = z0; cz <= z1; cz++)
            for (k = move_head[move_hash(cx, cz)]; k >= 0; k = moves[k].next) {
                double d2 = distance2(moves[k].w, w);
                if (d2 <= best_d2) {
                    best_d2 = d2;
                    best = k;
                }
            }
    if (best < 0)
        return 0;
    *id = moves[best].point;
    p = &points[moves[best].point];
    corner[0] = (float)(p->w[0] * 0.5);
    corner[1] = (float)(p->w[1] * 0.5);
    corner[2] = (float)(p->w[2] * 0.5);
    n_received++;
    if (!fill_record(p, r) || (*(const int32_t *)(r + 8) >> 8) < NEAR_Z)
        return 1;
    screen[0] = *(const int32_t *)(r + 0x10);
    screen[1] = *(const int32_t *)(r + 0x0C);
    screen[2] = *(const int32_t *)(r + 0x8) >> 16;
    n_received_pixels++;
    return 2;
}

/* ... and the corners its edge from corner a to corner b (brr_weld_receiver's ids) gained, as the
 * engine draws them (brr_weld_split): in order from a, each with its place (world units) and its
 * pixel this view, as brr_weld_receiver gives them. Their count (at most `most`; 0 if none), or -1
 * if one of them has no pixel this view */
int brr_weld_receiver_edge(int32_t a, int32_t b, float (*place)[3], int32_t (*screen)[3], int most)
{
    const struct rx_edge *e = NULL;
    int i, k, reverse = 0;
    uint8_t r[RECORD];
    if (!level_on || a < 0 || b < 0 || (cfg.debug_weld_check & 4))
        return 0;
    for (i = 0; i < n_rx_edges && !e; i++)
        if (rx_edges[i].a == a && rx_edges[i].b == b)
            e = &rx_edges[i];
        else if (rx_edges[i].a == b && rx_edges[i].b == a) {
            e = &rx_edges[i];
            reverse = 1;
        }
    if (!e)
        return 0;
    if (e->n > most)
        return -1;
    for (k = 0; k < e->n; k++) {
        const struct point *p = &points[rx_gained[e->first + (reverse ? e->n - 1 - k : k)]];
        place[k][0] = (float)(p->w[0] * 0.5);
        place[k][1] = (float)(p->w[1] * 0.5);
        place[k][2] = (float)(p->w[2] * 0.5);
        if (!fill_record(p, r) || (*(const int32_t *)(r + 8) >> 8) < NEAR_Z)
            return -1;
        screen[k][0] = *(const int32_t *)(r + 0x10);
        screen[k][1] = *(const int32_t *)(r + 0x0C);
        screen[k][2] = *(const int32_t *)(r + 0x8) >> 16;
    }
    return e->n;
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

/* A map point along a piece's edge, as a shared corner */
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

/* Corners lying along a hole's edge in the ground, part-way between its map points (more than
 * END_CLEAR from both, within TOL of the line between them): each made a shared corner, put on
 * the line (in whole model units), and tied to it (tie_to_ground, each view). The hole is a
 * square whose tile is 0xF0 or more; the edge is a side it shares with a drawn square */
static int stat_ties;

static void make_ties(void)
{
    int i, axis;
    for (i = 0; i < n_gvs; i++) {
        double w[3];
        if (gvs[i].obj < 0)
            continue;
        place_of(i, w);
        for (axis = 0; axis < 2; axis++) {  /* 0: along a line of the map's x (the edge runs in z); 1: of its z */
            double across = axis ? w[2] : w[0], along = axis ? w[0] : w[2], t, y, ya, yb;
            int32_t line = nearest(across / 1024.0), c0 = cell_of(along, 1024.0);
            int ax, az, bx, bz, hole_low, hole_high, k, pt, drawn_low;
            struct tie *tie;
            if (absolute(across - 1024.0 * line) > TOL || line < 1 || line > 254 || c0 < 1 || c0 > 253)
                continue;
            t = along / 1024.0 - c0;
            if (t * 1024.0 <= END_CLEAR || (1 - t) * 1024.0 <= END_CLEAR)
                continue;
            if (axis) {
                ax = c0; az = line; bx = c0 + 1; bz = line;
                hole_low = hole(c0, line - 1);   /* the square on the lower side of the line ... */
                hole_high = hole(c0, line);      /* ... and on the higher */
            } else {
                ax = line; az = c0; bx = line; bz = c0 + 1;
                hole_low = hole(line - 1, c0);
                hole_high = hole(line, c0);
            }
            if (hole_low == hole_high)
                continue;
            ya = -32.0 * HEIGHTS[az * 256 + ax];
            yb = -32.0 * HEIGHTS[bz * 256 + bx];
            y = ya + t * (yb - ya);
            if (square(across - 1024.0 * line) + square(w[1] - y) > TOL * TOL)
                continue;
            pt = point_of(i);
            if (pt < 0 || points[pt].map >= 0 || points[pt].tie >= 0)
                continue;
            if (!grow((void **)&ties, &cap_ties, n_ties + 1, sizeof *ties))
                return;
            tie = &ties[n_ties];
            tie->a = (uint16_t)(az * 256 + ax);
            tie->b = (uint16_t)(bz * 256 + bx);
            if (axis)
                tie->hole = (uint16_t)((hole_low ? line - 1 : line) * 256 + c0);
            else
                tie->hole = (uint16_t)(c0 * 256 + (hole_low ? line - 1 : line));
            tie->filled = TEXTURE[TILES[tie->hole]] < 0xC0;  /* the textured writers draw it already */
            drawn_low = !hole_low;  /* the drawn square's far side: the line - 1, or the line + 1 */
            for (k = 0; k < 2; k++) {
                int f = drawn_low ? line - 1 : line + 1;
                tie->q[k] = (uint16_t)(axis ? f * 256 + (c0 + k) : (c0 + k) * 256 + f);
            }
            points[pt].tie = n_ties++;
            if (axis) {  /* on the line, where the ground's edge is */
                points[pt].w[2] = 1024 * line;
            } else {
                points[pt].w[0] = 1024 * line;
            }
            points[pt].w[1] = nearest(y);
            stat_ties++;
            break;
        }
    }
}

/* ---- holes drawn as ground ---- */

/* The levels leave holes in the ground (tiles 0xF0 to 0xFF, which the flat and far writers skip and
 * the textured ones draw only if the tile has a texture; every course's are tile 0xF0, without one)
 * under tunnel mouths, and also under start grids, ramps and city blocks. Only a tunnel needs its
 * hole: its inside lies under the hill (350 to 1,100 units under the ground). Elsewhere the hole only
 * shows the sky wherever the piece over it doesn't close it exactly: a block's flat base over a
 * slope (Italy's BLOCK2 229 stands 288 units over the ground at one end), corners a little apart.
 * So a hole where no piece reaches more than FILL_DEEPEST under the ground is drawn as ground (the
 * pieces over it stand on it or a little into it, so they hide it), with the texture of the ground
 * round it, through a tile of ours that keeps the hole tile's colours: driving reads only those. */
#define FILL_DEEPEST  64.0         /* model units (32 world): pieces on slopes go 34 under at most */
#define CLIP_MOST     40

static int stat_holes, stat_fills;

/* the ground's y in square (cx, cz) at x, z, model units, as its two triangles are drawn */
static double ground_at(int cx, int cz, double x, double z)
{
    double fx = x / 1024.0 - cx, fz = z / 1024.0 - cz;
    double h00 = -32.0 * HEIGHTS[(cz & 255) * 256 + (cx & 255)];
    double h10 = -32.0 * HEIGHTS[(cz & 255) * 256 + ((cx + 1) & 255)];
    double h01 = -32.0 * HEIGHTS[((cz + 1) & 255) * 256 + (cx & 255)];
    double h11 = -32.0 * HEIGHTS[((cz + 1) & 255) * 256 + ((cx + 1) & 255)];
    return fx > fz ? h00 + fx * (h10 - h00) + fz * (h11 - h10) : h00 + fz * (h01 - h00) + fx * (h11 - h01);
}

/* How far a polygon (n corners, model units) reaches under the ground inside square (cx, cz): the
 * polygon cut to the square's column, at its corners and where its edges cross the square's diagonal
 * (the polygon is flat and the ground two flat triangles, so the deepest point is one of those).
 * Very negative if it doesn't reach into the square */
static double depth_under(double (*v)[3], int n, int cx, int cz)
{
    static double buf[2][CLIP_MOST][3];
    double (*a)[3] = buf[0], (*b)[3] = buf[1], (*swap)[3], lim[4], most = -1e30;
    int side, i, k, na = n, nb;
    lim[0] = 1024.0 * cx;
    lim[1] = lim[0] + 1024.0;
    lim[2] = 1024.0 * cz;
    lim[3] = lim[2] + 1024.0;
    for (i = 0; i < n; i++)
        for (k = 0; k < 3; k++)
            a[i][k] = v[i][k];
    for (side = 0; side < 4; side++) {
        int axis = side < 2 ? 0 : 2, keep_more = !(side & 1);
        double value = lim[side];
        nb = 0;
        for (i = 0; i < na; i++) {
            const double *p = a[i], *q = a[(i + 1) % na];
            int in_p = keep_more ? p[axis] >= value : p[axis] <= value;
            int in_q = keep_more ? q[axis] >= value : q[axis] <= value;
            if (in_p && nb < CLIP_MOST) {
                for (k = 0; k < 3; k++)
                    b[nb][k] = p[k];
                nb++;
            }
            if (in_p != in_q && nb < CLIP_MOST) {
                double f = (value - p[axis]) / (q[axis] - p[axis]);
                for (k = 0; k < 3; k++)
                    b[nb][k] = p[k] + f * (q[k] - p[k]);
                nb++;
            }
        }
        swap = a; a = b; b = swap;
        na = nb;
        if (!na)
            return -1e30;
    }
    for (i = 0; i < na; i++) {
        const double *p = a[i], *q = a[(i + 1) % na];
        double d = p[1] - ground_at(cx, cz, p[0], p[2]);
        double dp = (p[0] - lim[0]) - (p[2] - lim[2]), dq = (q[0] - lim[0]) - (q[2] - lim[2]);
        if (d > most)
            most = d;
        if ((dp > 0) != (dq > 0) && dp != dq) {
            double f = dp / (dp - dq), c[3];
            for (k = 0; k < 3; k++)
                c[k] = p[k] + f * (q[k] - p[k]);
            d = c[1] - ground_at(cx, cz, c[0], c[2]);
            if (d > most)
                most = d;
        }
    }
    return most;
}

/* the commonest texture of the drawn, textured squares within r of (cx, cz), or -1 */
static int texture_round(int cx, int cz, int r)
{
    uint16_t count[0xC0];
    int dx, dz, best = -1, most = 0;
    memset(count, 0, sizeof count);
    for (dz = -r; dz <= r; dz++)
        for (dx = -r; dx <= r; dx++) {
            int t = TILES[((cz + dz) & 255) * 256 + ((cx + dx) & 255)], tex = TEXTURE[t];
            if (t >= 0xF0 || tex >= 0xC0)
                continue;
            if (++count[tex] > most) {
                most = count[tex];
                best = tex;
            }
        }
    return best;
}

#define MAX_KINDS 64

static void make_fills(void)
{
    float *deep = (float *)alloc(sizeof(float) * 65536);
    uint8_t used[16];
    struct { int32_t from_tex, count, tile; } kinds[MAX_KINDS];  /* hole tile x 256 + texture; how many; our tile */
    int i, c, k, cx, cz, n = 0, n_kinds = 0;
    if (!deep)
        return;
    memset(used, 0, sizeof used);
    for (i = 0; i < 65536; i++) {
        deep[i] = -1e30f;
        if (TILES[i] >= 0xF0) {
            used[TILES[i] - 0xF0] = 1;
            if (TEXTURE[TILES[i]] >= 0xC0)  /* holes already drawn (a tile with a texture) left alone */
                n++;
        }
    }
    stat_holes = n;
    if (!n || (cfg.debug_weld_check & 64))
        goto done;
    for (i = 0; i < n_polys; i++) {  /* how far under the ground each hole's pieces reach */
        const struct gpoly *p = &polys[i];
        double v[MAX_POLY][3], lo[2] = {1e30, 1e30}, hi[2] = {-1e30, -1e30};
        if (p->n < 3)
            continue;
        for (c = 0; c < p->n; c++) {
            const struct gv *g = &gvs[corners[p->corner + c]];
            for (k = 0; k < 3; k++)
                v[c][k] = g->w[k];
            if (g->w[0] < lo[0]) lo[0] = g->w[0];
            if (g->w[0] > hi[0]) hi[0] = g->w[0];
            if (g->w[2] < lo[1]) lo[1] = g->w[2];
            if (g->w[2] > hi[1]) hi[1] = g->w[2];
        }
        if (hi[0] - lo[0] > 64 * 1024.0 || hi[1] - lo[1] > 64 * 1024.0)
            continue;
        for (cz = cell_of(lo[1], 1024.0); cz <= cell_of(hi[1], 1024.0); cz++)
            for (cx = cell_of(lo[0], 1024.0); cx <= cell_of(hi[0], 1024.0); cx++) {
                int cell = cz * 256 + cx;
                double d;
                if (cx < 0 || cx > 254 || cz < 0 || cz > 254 || TILES[cell] < 0xF0)
                    continue;
                d = depth_under(v, p->n, cx, cz);
                if (d > deep[cell])
                    deep[cell] = (float)d;
            }
    }
    for (i = 0; i < n_pieces; i++)  /* pieces not gathered: the holes round them kept */
        if (pieces[i].left) {
            int px = pieces[i].at[0] >> 9, pz = pieces[i].at[2] >> 9, dx, dz;
            for (dz = -3; dz <= 3; dz++)
                for (dx = -3; dx <= 3; dx++)
                    deep[((pz + dz) & 255) * 256 + ((px + dx) & 255)] = 1e30f;
        }
    fills = (struct fill *)alloc(sizeof *fills * (uint32_t)n);
    if (!fills)
        goto done;
    for (cz = 1; cz < 255; cz++)  /* each hole that can go: its hole tile and the ground's texture round it */
        for (cx = 1; cx < 255; cx++) {
            int cell = cz * 256 + cx, from = TILES[cell], tex, f;
            if (from < 0xF0 || TEXTURE[from] < 0xC0 || deep[cell] > FILL_DEEPEST)
                continue;
            tex = texture_round(cx, cz, 1);
            if (tex < 0)
                tex = texture_round(cx, cz, 3);
            if (tex < 0)
                continue;
            for (f = 0; f < n_kinds && kinds[f].from_tex != from * 256 + tex; f++)
                ;
            if (f == n_kinds) {
                if (n_kinds == MAX_KINDS)
                    continue;
                kinds[n_kinds].from_tex = from * 256 + tex;
                kinds[n_kinds].count = 0;
                kinds[n_kinds].tile = -1;
                n_kinds++;
            }
            kinds[f].count++;
            fills[n_fills].cell = (uint16_t)cell;
            fills[n_fills].tile = (uint8_t)f;  /* the kind, for now */
            n_fills++;
        }
    for (;;) {  /* tiles of ours for the commonest kinds, while there are tiles left (0xF1 to 0xFF, unused) */
        int best = -1, t;
        for (k = 0; k < n_kinds; k++)
            if (kinds[k].tile < 0 && (best < 0 || kinds[k].count > kinds[best].count))
                best = k;
        for (t = 1; t < 16 && used[t]; t++)
            ;
        if (best < 0 || t == 16)
            break;
        used[t] = 1;
        kinds[best].tile = n_fill_tiles;
        fill_tiles[n_fill_tiles].tile = (uint8_t)(0xF0 + t);
        fill_tiles[n_fill_tiles].from = (uint8_t)(kinds[best].from_tex >> 8);
        fill_tiles[n_fill_tiles].texture = (uint8_t)(kinds[best].from_tex & 255);
        n_fill_tiles++;
    }
    for (k = 0; k < n_kinds; k++)  /* the rest share the commonest tile made from the same hole tile */
        if (kinds[k].tile < 0) {
            int j, best = -1;
            for (j = 0; j < n_kinds; j++)
                if (kinds[j].tile >= 0 && kinds[j].from_tex >> 8 == kinds[k].from_tex >> 8
                    && (best < 0 || kinds[j].count > kinds[best].count))
                    best = j;
            kinds[k].tile = best >= 0 ? kinds[best].tile : -1;
        }
    for (i = k = 0; i < n_fills; i++)
        if (kinds[fills[i].tile].tile >= 0) {
            fills[k].cell = fills[i].cell;
            fills[k].tile = fill_tiles[kinds[fills[i].tile].tile].tile;
            k++;
        }
    n_fills = k;
    stat_fills = n_fills;
    for (i = 0; i < n_ties; i++)  /* a hole drawn as ground needs no corner tied to its edge */
        for (k = 0; k < n_fills; k++)
            if (fills[k].cell == ties[i].hole) {
                ties[i].filled = 1;
                break;
            }
done:
    release(deep);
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
    /* map points: the ground's corners along the edge. Beside a hole the sky shows through the
     * T-junction; elsewhere too where the ground on the piece's side is turned away from the camera
     * (RIG3's sunken road, its floor's far edge against the ground beyond: a line of sky from the
     * side), so every one */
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
    int words = (p->kind == 6 ? (3 + 2 * m) + (3 + m) + 1 : 4 + m) + 2;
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
    s->n_uv = 0;
    s->m = m;
    s->gained = (uint8_t *)from_pool((uint32_t)m);
    if (!s->gained)
        return 0;
    for (j = 0; j < m; j++)
        if (extra_of[j] >= 0) {
            s->extras[extra_of[j]].point = -1 - pd->outline[j];
            s->extras[extra_of[j]].light = pd->light[j];
        }
    if (p->kind == 6) {  /* op 5's like (ours: thunks.asm): the outline's texels, 16.16 (a gained
                          * corner's lie between whole texels; rounded, a start grid's squares
                          * bent), from the op 5 that ran (brr_weld_split); then op 6, then the
                          * texels' pointer back */
        const int32_t *uv = p->uvs;
        int32_t *t = stream;
        s->uv_a = (uint8_t *)from_pool((uint32_t)m);
        s->uv_b = (uint8_t *)from_pool((uint32_t)m);
        s->uv_t = (uint16_t *)from_pool(2 * (uint32_t)m);
        if (!s->uv_a || !s->uv_b || !s->uv_t)
            return 0;
        s->n_uv = m;
        t[0] = (int32_t)(uintptr_t)brr_op_texels_fine;
        t[1] = 0;  /* (op 5's texture offset: unused, the texture is the one the op 5 that ran set) */
        t[2] = m;
        for (q = 0; q < m; q++) {  /* as the walk's op 5 has them, until drawn */
            int o;
            j = (pd->start + q) % m;
            o = pd->outline[j];
            if (o >= 0) {
                s->uv_a[q] = s->uv_b[q] = (uint8_t)o;
                s->uv_t[q] = 0;
                t[3 + 2 * q] = uv[3 + 2 * o] * 65536;
                t[4 + 2 * q] = uv[4 + 2 * o] * 65536;
            } else {  /* along its edge, from corner a to the next */
                int a = pd->from[j], b = (a + 1) % n;
                double tt = pd->t[j];
                int32_t f = nearest(65536.0 * tt);
                s->uv_a[q] = (uint8_t)a;
                s->uv_b[q] = (uint8_t)b;
                s->uv_t[q] = (uint16_t)(f < 0 ? 0 : f > 65535 ? 65535 : f);
                t[3 + 2 * q] = nearest(65536.0 * (uv[3 + 2 * a] + tt * (uv[3 + 2 * b] - uv[3 + 2 * a])));
                t[4 + 2 * q] = nearest(65536.0 * (uv[4 + 2 * a] + tt * (uv[4 + 2 * b] - uv[4 + 2 * a])));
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
    s->offs_at = (int)(offs - stream);
    for (q = 0; q < m; q++) {
        j = (pd->start + q) % m;
        s->gained[q] = extra_of[j] >= 0;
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
        if (p->kind == 6)
            *jump++ = (int32_t)(uintptr_t)brr_op_texels_back;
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
    release(ties); ties = NULL; n_ties = cap_ties = 0;
    unapply_fills();
    release(fills); fills = NULL; n_fills = n_fill_tiles = 0;
    release(moves); moves = NULL; n_moves = 0;
    release(move_head); move_head = NULL;
    release(rx_edges); rx_edges = NULL; n_rx_edges = cap_rx_edges = 0;
    release(rx_gained); rx_gained = NULL; n_rx_gained = cap_rx_gained = 0;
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
/* A receiver's polygon drawn with corners gained: each edge's, for fog.c (brr_weld_receiver_edge) */
static void rx_edges_of(const struct gpoly *p, const struct pending *pd)
{
    int j = 0;
    while (j < pd->n_outline) {
        int c = pd->outline[j], k = j + 1, g;
        int32_t a, b;
        while (k < pd->n_outline && pd->outline[k] < 0)
            k++;
        g = k - j - 1;
        if (c < 0 || !g) {
            j = k;
            continue;
        }
        a = gvs[corners[p->corner + c]].point;
        b = gvs[corners[p->corner + (c + 1) % p->n]].point;
        if (a >= 0 && b >= 0 && grow((void **)&rx_edges, &cap_rx_edges, n_rx_edges + 1, sizeof *rx_edges)
            && grow((void **)&rx_gained, &cap_rx_gained, n_rx_gained + g, sizeof *rx_gained)) {
            struct rx_edge *e = &rx_edges[n_rx_edges++];
            int m;
            e->a = a;
            e->b = b;
            e->first = n_rx_gained;
            e->n = g;
            for (m = 0; m < g; m++)
                rx_gained[n_rx_gained++] = -1 - pd->outline[j + 1 + m];
        }
        j = k;
    }
}

static int stat_vertices, stat_points, stat_map_points, stat_moved, stat_split, stat_gained, stat_skipped;
static int stat_rx_moved, stat_rx_own;
static double stat_most;

static void build(void)
{
    const uint8_t *objects = OBJECTS;
    int count = OBJECT_COUNT, i, c;
    int32_t *rec = (int32_t *)alloc(sizeof(int32_t) * MAX_RECORDS);
    struct pending *pd = (struct pending *)alloc(sizeof *pd);
    DWORD started = GetTickCount();
    int rx_first = 0, rx_end = 0;  /* the receivers' corners of their own: points rx_first to rx_end - 1 */
    stat_vertices = stat_points = stat_map_points = stat_moved = stat_split = stat_gained = stat_skipped = 0;
    stat_rx_moved = stat_rx_own = 0;
    stat_ties = stat_holes = stat_fills = 0;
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
    make_ties();
    make_fills();
    /* the receivers' corners not shared, each drawn from a place of its own (its own, in whole model
     * units), so that fog.c finds every corner of theirs where it's drawn (brr_weld_receiver) */
    rx_first = n_points;
    for (i = 0; i < n_gvs; i++)
        if (gvs[i].obj >= 0 && gvs[i].point < 0
            && RX_CLASS(*(const int16_t *)(objects + (size_t)gvs[i].obj * OBJECT_SIZE + 0x22)))
            point_of(i);
    rx_end = n_points;
    stat_rx_own = rx_end - rx_first;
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
            if (RX_CLASS(*(const int16_t *)(objects + (size_t)p->obj * OBJECT_SIZE + 0x22)))
                rx_edges_of(p, pd);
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
        moves = (struct move *)alloc(sizeof *moves * (uint32_t)(n ? n : 1));
        move_head = (int32_t *)alloc(sizeof(int32_t) * MOVE_HASH);
        if (!entries || !moves || !move_head)
            goto done;
        for (k = 0; k < MOVE_HASH; k++)
            move_head[k] = -1;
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
            if (RX_CLASS(*(const int16_t *)(objects + (size_t)g->obj * OBJECT_SIZE + 0x22))) {
                struct move *mv = &moves[n_moves];  /* a receiver's corner: where the piece has it */
                uint32_t h = move_hash(cell_of(g->w[0], MOVE_CELL), cell_of(g->w[2], MOVE_CELL));
                mv->w[0] = g->w[0];
                mv->w[1] = g->w[1];
                mv->w[2] = g->w[2];
                mv->point = g->point;
                mv->next = move_head[h];
                move_head[h] = n_moves++;
                if (d > 0.01 && (g->point < rx_first || g->point >= rx_end))
                    stat_rx_moved++;
            }
            if (g->point >= rx_first && g->point < rx_end)  /* a receiver's own: in whole model units, not moved */
                continue;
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
    stat_points = n_points - stat_rx_own;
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
            "corners (%d on map points, %d along the ground's edge beside a hole), %d corners moved (at most %.1f "
            "model units; %d of them ramps', decks' or platforms'), %d more of theirs drawn from a place of their "
            "own, %d polygons gaining %d corners (%d too many to take); %d of %d holes in the ground drawn as ground "
            "(%d tiles of ours), %lu KB, %lu ms",
            level_ready ? "made" : "failed", LEVEL_NAME, stat_vertices, n_pieces, stat_versions_left, stat_points,
            stat_map_points, stat_ties, stat_moved, stat_most, stat_rx_moved, stat_rx_own, stat_split, stat_gained,
            stat_skipped, stat_fills, stat_holes, n_fill_tiles,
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
