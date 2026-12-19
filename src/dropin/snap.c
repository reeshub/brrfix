/* Snapped corners ([display] close_gaps, with snap_corners; the director, 2026-12-12: "making the
 * polygon edges of these cutouts snap together to eliminate these gaps once and for all").
 *
 * The engine gives every corner a whole pixel, and two polygons that share an edge fill it without
 * a crack only if their corners are the same pixels (renderer/world.md 2.4: left < x + 1 <= right,
 * an edge's steps worked out from its two ends). Neighbouring ground squares share their corners,
 * so the ground has no cracks of its own; but an object's corner that lies on a ground corner is
 * projected separately: model_op_vertices (0x4412F0) from view space x 256 through the object's
 * matrix, the near ground's triangles (engine_draw_polygon's view-space path, 0x441DB0) from whole
 * units; and so is a corner two objects share, each through its own matrix. They land a pixel
 * apart now and then, and where the ground has a hole under the objects (the start grids'
 * markings, tunnel mouths) the sky shows through the slit.
 *
 * Pieces meant to meet stand on a lattice of half squares (256 units; the level editor's grid),
 * so only corners within SNAP_ON_GRID units of a lattice point take part (each one's world
 * position worked back from view space through the camera's matrix): about one in ten. As the
 * list is built, the near ground's corners are noted by map point (brr_snap_ground, from fog.c's
 * fog_cell hook, which matches each record's corners to the grid's). While it is painted, an
 * object's corner on a map point within a unit in view space of the ground corner noted there
 * takes the pixel the engine gives that ground corner (the same whole-number sums: x x scale / z,
 * truncated, plus the centre); any other lattice corner within a unit of one an object has already
 * drawn takes that one's pixel, or is noted for the next. The ground is left as it is, so it still
 * meets the far ground's squares; a corner's depth and everything else are its own. Drawing only,
 * and only in the list. Needs fog.c's pass (fog or ground lighting, both on by default). */
#include "brrfix.h"
#include <string.h>

#define SNAP_REACH   1       /* view units: an object's corner this close to the ground's is on it */
#define SNAP_ON_GRID 4.0     /* world units from a lattice point (worked back from whole view units: up to about 3 out) */
#define LATTICE      256.0   /* half a square */
#define SLOTS        32768   /* objects' lattice corners per view at most (a power of two) */
#define PROBES       64
#define SNAP_NEAR    64      /* the near plane: nearer corners aren't projected */
#define SNAP_FAR     30000   /* farther corners are left alone */
#define RECORD       64      /* the engine's vertex records (GT_engine_vertex) */

#define CAMERA_MATRIX   ((const volatile int32_t *)G_camera_matrix)
#define CAMERA_POSITION ((const volatile int32_t *)G_camera_position)
#define SCALE_X         (*(volatile int32_t *)G_proj_scale_x)
#define SCALE_Y         (*(volatile int32_t *)G_proj_scale_y)
#define CENTRE_X        (*(volatile int32_t *)G_view_centre_x)
#define CENTRE_Y        (*(volatile int32_t *)G_view_centre_y)

double brr_square_root(double v);  /* angles.c */

typedef struct {
    int32_t x, y, z;         /* the ground corner's view position, whole units (as its records hold it) */
    uint32_t stamp;          /* the view it was noted in: other values are empty */
} ground_corner;

typedef struct {
    int32_t lx, lz;          /* the lattice point */
    int32_t x, y, z;         /* the corner's view position */
    int32_t sx, sy;          /* its pixel */
    uint32_t stamp;
} object_corner;

const uint32_t *brr_snap_op_at;  /* the op model_op_vertices is running (thunks.asm) */
static ground_corner *ground;    /* 256 x 256, by map point (z x 256 + x) */
static object_corner *objects;   /* SLOTS, by lattice point */
static uint32_t stamp;
static int noting, on;
static double axis[3][3], camera[3];  /* the camera matrix's rows, unit length; its position */
static uint32_t snapped, moved, shared, views, full;
static DWORD report_at;

int brr_snap_wanted(void)
{
    return cfg.close_gaps && cfg.snap_corners && brr_renderer_active && !brr_weld_wanted();  /* solid joins replace it */
}

/* sky.c, as each 3D view starts: its ground corners are noted from here on */
void brr_snap_view_begin(void)
{
    noting = 0;
    if (!brr_snap_wanted())
        return;
    if (!ground) {
        ground = (ground_corner *)VirtualAlloc(NULL, sizeof(ground_corner) * 65536, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        objects = (object_corner *)VirtualAlloc(NULL, sizeof(object_corner) * SLOTS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!ground || !objects) {
            ground = NULL;
            return;
        }
        report_at = GetTickCount() + 10000;
        brr_log("snap: objects' corners on the ground's drawn at the ground's pixels ([display] snap_corners=%d)",
                cfg.snap_corners);
    }
    if (++stamp == 0) {  /* every slot's stamp is stale again */
        memset(ground, 0, sizeof(ground_corner) * 65536);
        memset(objects, 0, sizeof(object_corner) * SLOTS);
        stamp = 1;
    }
    noting = 1;
}

/* fog.c, brr_fog_cell: a near ground triangle's corner v (view space, whole units) is map point mx, mz */
void brr_snap_ground(int mx, int mz, const int32_t *v)
{
    ground_corner *g;
    if (!noting)
        return;
    g = &ground[(mz & 255) * 256 + (mx & 255)];
    g->x = v[0];
    g->y = v[1];
    g->z = v[2];
    g->stamp = stamp;
}

/* thunks.asm, brr_hook_display_list: the view's list is about to be painted */
void __cdecl brr_snap_begin(void)
{
    int r, c;
    if (!noting)
        return;
    for (r = 0; r < 3; r++) {
        double length = brr_square_root((double)CAMERA_MATRIX[3 * r] * CAMERA_MATRIX[3 * r]
                                        + (double)CAMERA_MATRIX[3 * r + 1] * CAMERA_MATRIX[3 * r + 1]
                                        + (double)CAMERA_MATRIX[3 * r + 2] * CAMERA_MATRIX[3 * r + 2]);
        if (length <= 0)
            return;
        for (c = 0; c < 3; c++)
            axis[r][c] = CAMERA_MATRIX[3 * r + c] / length;
        camera[r] = CAMERA_POSITION[r];
    }
    on = 1;
    views++;
}

/* ... and has been */
void __cdecl brr_snap_end(void)
{
    DWORD now;
    noting = 0;
    if (!on)
        return;
    on = 0;
    now = GetTickCount();
    if ((int32_t)(now - report_at) >= 0) {
        brr_log("snap: %lu views, %lu objects' corners on the ground's, %lu on another object's; %lu of them moved a "
                "pixel or more; %lu not noted (table full)", (unsigned long)views, (unsigned long)snapped,
                (unsigned long)shared, (unsigned long)moved, (unsigned long)full);
        views = snapped = shared = moved = full = 0;
        report_at = now + 10000;
    }
}

/* the nearest whole number (ties to even) without the library's conversion, which sets the
 * FPU's rounding each time: 1.5 x 2^52 added leaves it in the low word of the double */
static int32_t nearest(double v)
{
    union { double d; int32_t i[2]; } u;
    u.d = v + 6755399441055744.0;
    return u.i[0];
}

static uint32_t hash(int32_t lx, int32_t lz)
{
    uint32_t h = (uint32_t)lx * 73856093u ^ (uint32_t)lz * 19349663u;
    return (h ^ (h >> 13)) & (SLOTS - 1);
}

static int near_enough(int32_t ax, int32_t ay, int32_t az, int32_t bx, int32_t by, int32_t bz)
{
    int32_t dx = ax - bx, dy = ay - by, dz = az - bz;
    return dx <= SNAP_REACH && dx >= -SNAP_REACH && dy <= SNAP_REACH && dy >= -SNAP_REACH
        && dz <= SNAP_REACH && dz >= -SNAP_REACH;
}

static void set_pixel(uint8_t *r, int32_t sx, int32_t sy)
{
    if (sx != *(int32_t *)(r + 0x10) || sy != *(int32_t *)(r + 0xC))
        moved++;
    *(int32_t *)(r + 0x10) = sx;
    *(int32_t *)(r + 0xC) = sy;
}

/* thunks.asm, model_op_vertices' exits: the op's corners (first, count at +4, +8) are projected */
void __cdecl brr_snap_op(void)
{
    const uint32_t *op = brr_snap_op_at;
    uint8_t *r;
    int32_t count;
    if (!on || !op)
        return;
    r = *(uint8_t **)G_vertices + op[1] * RECORD;
    for (count = (int32_t)op[2]; count > 0; count--, r += RECORD) {
        int32_t x = *(int32_t *)r, y = *(int32_t *)(r + 4), z = *(int32_t *)(r + 8) >> 16, lx, lz;
        uint32_t h, i;
        double vz, wx, wz;
        if (z < SNAP_NEAR || z > SNAP_FAR)
            continue;
        vz = *(int32_t *)(r + 8) / 65536.0;
        wx = camera[0] + x * axis[0][0] + y * axis[1][0] + vz * axis[2][0];
        lx = nearest(wx * (1.0 / LATTICE));
        if (wx - lx * LATTICE > SNAP_ON_GRID || lx * LATTICE - wx > SNAP_ON_GRID)
            continue;
        wz = camera[2] + x * axis[0][2] + y * axis[1][2] + vz * axis[2][2];
        lz = nearest(wz * (1.0 / LATTICE));
        if (wz - lz * LATTICE > SNAP_ON_GRID || lz * LATTICE - wz > SNAP_ON_GRID)
            continue;
        if (!(lx & 1) && !(lz & 1)) {  /* a map point: the ground's corner there, if it's this one */
            const ground_corner *g = &ground[((lz >> 1) & 255) * 256 + ((lx >> 1) & 255)];
            if (g->stamp == stamp && g->z >= SNAP_NEAR && near_enough(g->x, g->y, g->z, x, y, z)) {
                /* engine_draw_polygon's view-space projection, 0x441DE4-0x441E0B */
                set_pixel(r, g->x * SCALE_X / g->z + CENTRE_X, g->y * SCALE_Y / g->z + CENTRE_Y);
                snapped++;
                continue;
            }
        }
        h = hash(lx, lz);
        for (i = 0; i < PROBES; i++) {
            object_corner *o = &objects[(h + i) & (SLOTS - 1)];
            if (o->stamp != stamp) {  /* the first here: noted */
                o->lx = lx; o->lz = lz;
                o->x = x; o->y = y; o->z = z;
                o->sx = *(int32_t *)(r + 0x10);
                o->sy = *(int32_t *)(r + 0xC);
                o->stamp = stamp;
                break;
            }
            if (o->lx == lx && o->lz == lz && near_enough(o->x, o->y, o->z, x, y, z)) {
                set_pixel(r, o->sx, o->sy);
                shared++;
                break;
            }
        }
        if (i == PROBES)
            full++;
    }
}
