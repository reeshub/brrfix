/* Scenery and vehicle shadows: every placed object and every vehicle casts a shadow from the
 * course's own sun, onto the ground pixel by pixel and onto every object corner by corner
 * ([display] ground_shadows, the launcher's "Sun shadows", with sun lighting; the hidden
 * [display] scenery_shadows=0 and vehicle_shadows=0 leave either out, both the hills' alone; the
 * Modern renderer; docs/LIGHTING.md sections 4.3, 4.4, 11 and 12).
 *
 * Once a course and sun (brr_shadow_view_begin notices a new one):
 *  - The sun's map. Every level object (scenery_objects 0x498054, 39 bytes each: position +0,
 *    angles +0xC, state +0x13, model +0x18, class +0x22) but the undrawn classes (10, 11, 14, 15)
 *    and the clouds, in its nearest version, its program walked as object_draw runs it. In memory
 *    each op is its handler's address (model_ops 0x54A214 + 4 x op) and a polygon's corners are
 *    vertex records' offsets (x 64), op 1's points unchanged (model_link's handlers, 0x446090 and
 *    0x4460C0). The ground-following classes (21-31, 35, 36) are draped as
 *    scenery_fit_mesh_to_ground (0x42B600) drapes them: the template version's points, turned by
 *    the yaw alone, set the drawn version's first points' heights over the ground. A vertex is at
 *    the object's position + its matrix x the point / 2 (rotation_matrix's rows; models' units are
 *    half a world unit). Every polygon is drawn into a map seen from the sun: per texel (TEXEL
 *    units across the sun's rays), the depth towards the sun of the surface nearest it, its edges
 *    drawn too so thin posts and rails aren't lost between the texels' centres. A polygon whose
 *    corners all lie within ON_GROUND units of the ground (markings, the grid, helipads) casts
 *    nothing; a sprite casts an ellipse its size, facing the sun. The map is kept in tiles, only
 *    where something is.
 *  - The ground's map: per map square that a shadow can reach (a tile of the sun's map over it
 *    holds a surface nearer the sun than the square's lowest corner), the share of the sun at
 *    33 x 33 points (16 units apart), each tested a little above the ground.
 * Each view:
 *  - the ground's pass (fog.c, fill_poly) gives brr_shadow_span each row of a ground polygon with
 *    its depth plane; each pixel's place in the world is worked out from it through the camera,
 *    and its light darkened towards the floor (the light with the sun hidden) by the ground's map;
 *  - the sun's light handler (light.c) gives brr_shadow_share the corner or face it lights: the
 *    view-space position the lighting set-ups leave at poly_centre (0x54B4A4; flat-lit faces have
 *    it only when lights_need_centre 0x54A360 is set, which only point lights do and nothing
 *    clears, so it is set), turned back into the world, moved NORMAL_OFFSET units off its surface
 *    and tested against the sun's map with a 2 x 2 blend.
 * A corner more than BURIED units under the ground (inside a tunnel: the hill over it is the ground,
 * which isn't in the sun's map) is shaded by a march towards the sun through the hills instead of
 * the ground's hill shadows, the holes under tunnel mouths letting the sun in.
 * No ids: a tunnel's roof shades its own floor. Moving the point off its surface keeps a face
 * from shading itself (the shadow-mapping standard, "normal offset").
 *
 * The vehicles, each view (brr_shadow_view, before the ground's bands): each vehicle within the
 * game's draw radius is drawn into a small map of its own seen from the sun (VSIDE x VSIDE texels
 * round it, VTEXEL units or coarser far away), its body and its casting parts posed as
 * vehicle_draw poses them, in the versions object_draw would take at its distance; only the faces
 * towards the sun, which cover a closed shape's shadow. The map is blurred into a soft edge (a
 * tent, SOFT texels each way) for whatever is farther from the sun than every surface round it (the
 * ground, mostly); nearer (another vehicle alongside, or the vehicle itself) it is tested texel by
 * texel. A contact shadow, the sky's light blocked under the vehicle, darkens the ground's fill
 * light over its footprint, fading as it rises (CONTACT_HEIGHT). Squares its shadows can reach are
 * marked, so the ground's spans test them only there. With them on, the 1996 hexagons
 * (vehicle_draw_shadow 0x4258E0, through display_list_add_polygon 0x42C434) aren't queued
 * (thunks.asm, brr_hook_shadow_polygon), and a vehicle in its cockpit set (the in-car view) isn't
 * shaded by its own map. */
#include "brrfix.h"
#include <math.h>
#include <string.h>

#define OBJECTS        (*(uint8_t *const volatile *)G_scenery_objects)
#define OBJECT_COUNT   (*(volatile int16_t *)G_scenery_object_count)
#define OBJECT_SIZE    39
#define LAND_HEIGHTS   ((const volatile uint8_t *)G_land_heights)
#define LAND_TILES     ((const volatile uint8_t *)G_land_tiles)     /* 0xF0 and over: no ground there */
#define SUN_PITCH      (*(volatile int16_t *)(G_light_record + 0x0C))
#define SUN_YAW        (*(volatile int16_t *)(G_light_record + 0x0E))
#define MODEL_OPS      ((const volatile uint32_t *)(G_model_ops + 4))  /* op n's handler */
#define POLY_CENTRE    ((const volatile int32_t *)G_poly_centre)
#define LIGHTS_NEED_CENTRE (*(volatile int32_t *)G_lights_need_centre)
#define CAMERA_MATRIX  ((const volatile int32_t *)G_camera_matrix)
#define CAMERA_POSITION ((const volatile int32_t *)G_camera_position)

#define TEXEL          16.0      /* the sun's map: units a texel, across the sun's rays */
#define TILE_SHIFT     5
#define TILE           (1 << TILE_SHIFT)   /* texels a tile's side */
#define EMPTY          (-1.0e30f)
#define GROUND_SIDE    33        /* the ground's map: points a square's side, 16 units apart */
#define GROUND_POINTS  (GROUND_SIDE * GROUND_SIDE)
#define LIFT_GROUND    16.0      /* units above the ground its points are tested at */
#define NORMAL_OFFSET  24.0      /* units an object's corner is moved off its surface */
#define BIAS           8.0       /* units nearer the sun a surface must be to shade */
#define ON_GROUND      20.0      /* a polygon with all its corners this near the ground casts nothing */
#define BURIED         64.0      /* units a ray must be under the hills to be shaded by them (tunnels) */
#define BURIED_SOFT    48.0      /* and units more for a full shadow, as the ground's hill shadows */
#define MARCH_STEP     256.0     /* the march through the hills: units along the ground a step */
#define MARCH_STEPS    64
#define MAX_VERTICES   4096
#define MAX_CALLS      16
#define MAX_STEPS      100000
#define W_SCALE        16777216.0  /* the ground's depth plane gives 2^24 / z */
#define SPAN_STEP      16        /* the ground's pixels between places worked out exactly */

#define VEHICLES       ((const uint8_t *)G_vehicles)
#define VEHICLE_SIZE   0x395
#define MAX_VEHICLES   7
#define MODEL_PARTS    ((const uint8_t *)G_vehicle_model_parts)          /* 0x38 bytes a part, 0x348 a model */
#define PART_COUNT     ((const volatile int16_t *)G_vehicle_model_part_count)
#define FIRST_SHAPE    ((const volatile int16_t *)G_vehicle_model_first_shape)
#define TYPE_BOX       ((const uint8_t *)G_vehicle_type_box)             /* 0x70 bytes a type (model / 2) */
#define SHAPES         ((const uint8_t *const volatile *)G_shape_table)
#define NODES          (*(const uint8_t *const volatile *)(G_node_array + 8))  /* the transform nodes, 0x6C bytes each */
#define NODE_SIZE      0x6C
#define DRAW_RADIUS    (*(const volatile int32_t *)G_object_draw_radius)
#define VTEXEL         6.0       /* a vehicle's map: units a texel at least */
#define VSIDE          96        /* its texels a side */
#define SOFT           2         /* its shadow's soft edge: texels blurred each way (a tent) */
#define CONTACT        0.6       /* the contact shadow: the share of the sky's light it takes under a vehicle on the ground */
#define CONTACT_HEIGHT 400.0     /* ... gone this many units up */
#define MAX_REACH      6000.0    /* units along the ground a vehicle's shadow is looked for at most */
#define MAX_OWNERS     16384     /* transform nodes known to belong to a vehicle */
#define MAX_MARKED     4096      /* map squares a view's vehicle shadows can mark */

int brr_shadow_active;           /* scenery shadows wanted (light.c, brr_light_setup) */
int brr_shadow_on;               /* this view has them: the maps are made and the camera known */

static double dx, dy, dz;        /* towards the sun (y down) */
static double ux, uz;            /* across it, level */
static double vx, vy, vz;        /* the third: D x U */
static double sine_e;            /* the sun's elevation */
static double march_x, march_y, march_z;  /* a step of the march towards the sun through the hills */
static double tunnel_light;       /* the least share of the sun under the hills: [display] tunnel_light / 100 */

struct sun_tile {
    float depth[TILE * TILE];
    float most;                  /* the nearest to the sun in it */
};
static struct sun_tile **tiles;  /* tiles_u x tiles_v, NULL where nothing is */
static int tiles_u, tiles_v;
static double u_origin, v_origin;  /* the map's corner, units */
static uint8_t *ground_map[65536];  /* per map square (z x 256 + x): NULL, or GROUND_POINTS shares of the sun (255 all) */
static uint32_t built_key = 0xFFFFFFFFu;
static int built;                /* the maps are made for built_key */
static volatile LONG ready;      /* ... and finished: the frame's threads may read them */
static HANDLE worker;            /* the thread making them */

static int floor_light;          /* the ground's light x 128 with the sun hidden */

/* the camera, each view */
static double cam[3], axis[3][3];
static double scale_x, scale_y, centre_x, centre_y;
static double inv_scale_y, base_x, base_z, step_x_, step_z_;  /* a row's rays: the ground's spans */
static int view_ready;

/* the counts for the report */
static uint32_t n_tested, n_shaded, n_buried, check_far;
static volatile uint32_t n_spans, n_span_pixels;  /* the ground's (counted loosely across threads) */
static double check_sum, check_most;  /* [debug] light_check=6 */
static DWORD report_at;

/* The nearest whole number, without the library's slow conversion (|v| < 2^31) */
static int32_t round_int(double v)
{
    union { double d; int32_t i[2]; } u;
    u.d = v + 6755399441055744.0;
    return u.i[0];
}

/* v rounded down (|v| < 2^30), without the library's conversion: a whole number's half-way case
 * rounds to even, so an exact whole number can come out one less (callers take the fraction from
 * it, which is then 1: the same blend) */
static int32_t floor_int(double v)
{
    return round_int(v - 0.5);
}

static int height_at(int x, int z)
{
    return -16 * LAND_HEIGHTS[(z & 255) * 256 + (x & 255)];
}

/* The ground's y (down) at world x, z, on the two triangles landscape_height_at (0x41D754) splits
 * each square into, along its (0,0)-(1,1) diagonal */
static double ground_y(double x, double z)
{
    int cx = brr_floor_int(x / 512.0), cz = brr_floor_int(z / 512.0);
    double sx = cx, sz = cz, fx = x - sx * 512.0, fz = z - sz * 512.0;
    double h00 = height_at(cx, cz), h10 = height_at(cx + 1, cz), h01 = height_at(cx, cz + 1), h11 = height_at(cx + 1, cz + 1);
    if (fz < fx)
        return h10 + ((h00 - h10) * (512.0 - fx) + (h11 - h10) * fz) / 512.0;
    return h01 + ((h00 - h01) * (512.0 - fz) + (h11 - h01) * fx) / 512.0;
}

/* ---- maps seen from the sun ---- */

/* A vehicle's map, made each view: VSIDE x VSIDE texels round it, VTEXEL units or more */
struct vmap {
    double u0, v0;               /* its corner, units across the sun's rays */
    double texel, inv;           /* units a texel, and 1 / that */
    int i0, i1, j0, j1;          /* the texels its shadow is in, soft edge included */
    float most;                  /* the nearest to the sun in it */
    float depth[VSIDE * VSIDE];  /* per texel the depth towards the sun of its nearest surface, EMPTY where none */
    float behind[VSIDE * VSIDE]; /* the farthest of those round it (SOFT texels): a point farther still is shaded
                                    by all of them, so takes the soft edge */
    uint8_t cover[VSIDE * VSIDE];  /* the share of the texels round it that something covers (255 all), a tent */
};

/* A point in the map's texels (texel centres at whole numbers) and depth */
struct sp { double u, v, d; };

/* What a walk through models needs: the course's on the build's thread, the vehicles' on the
 * game's, so the two can run at once */
struct caster {
    double (*vert)[3];           /* the object's vertices in the world */
    double *drape;               /* a ground-following object's points' heights (model units) */
    struct sp *proj;             /* a vehicle's: its vertices in its map */
    int drape_count;
    double m[9], pos[3];         /* the object's matrix (rotation_matrix's rows) and position */
    uint32_t ops[18];            /* op n's handler */
    int pass;                    /* 0: the bounds, 1: drawing */
    int vehicle;                 /* a vehicle: no ground rule, no sprites */
    int measure;                 /* its body and wheels: their extent measured */
    double depth;                /* a vehicle: units from the camera (its models' versions, its map's texels) */
    struct vmap *target;         /* a vehicle's map, or NULL: the course's tiles */
    double bound_u0, bound_u1, bound_v0, bound_v1;
    double ax, az, bx, bz, ox, oz;  /* a vehicle: its level axes and position, for its extent */
    double lo_a, hi_a, lo_b, hi_b, low_y, top_y;  /* ... and the extent: along them, lowest, highest */
    int collect;                 /* the course: this object's faces are kept as receivers too */
    int box_i0, box_i1, box_j0, box_j1;  /* the course: the texels the object put (knocked down, below) */
    uint32_t n_objects, n_polygons, n_sprites, n_flat, n_bad, n_skipped, n_back;
};
static double course_vert[MAX_VERTICES][3], course_drape[MAX_VERTICES];
static struct caster course = {course_vert, course_drape, NULL};
/* the vehicles': one each, as their maps are made at once on the pool's threads (vehicles_view) */
static double vehicle_vert[MAX_VEHICLES][MAX_VERTICES][3];
static struct sp vehicle_proj[MAX_VEHICLES][MAX_VERTICES];
static struct caster vcasts[MAX_VEHICLES];

/* Receivers (2026-12-18, the director: "The lack of shadows on ramps is very jarring. Could this
 * be implemented?"): the faces of the ramps, decks and platforms (classes 17, 18, 23 and 25), which
 * the trucks drive on, kept in the world as the build walks them. Lit a corner at a time, a big
 * face can't show a truck's shadow; so the ground's pass (fog.c) fills these faces itself each
 * view and works out their shadows pixel by pixel, as the ground's, and their corners take only
 * the hills' shadows here. The objects are found again by their place (a small table) */
#define RX_CLASS(c)  ((c) == 17 || (c) == 18 || (c) == 23 || (c) == 25)
#define RX_MOST      16384     /* faces kept at most */
#define RX_HASH      4096      /* the objects' table: a power of two, well over their number */
static struct brr_rx *rx_faces;
static int rx_count, rx_cap, rx_objects;
static int32_t rx_at[RX_HASH][2];
static uint8_t rx_used[RX_HASH];

static unsigned rx_slot(int32_t x, int32_t z)
{
    return (((uint32_t)x * 2654435761u) ^ ((uint32_t)z * 40503u)) >> 12 & (RX_HASH - 1);
}

static void rx_add_object(int32_t x, int32_t z)
{
    unsigned h = rx_slot(x, z), k;
    if (rx_objects >= RX_HASH / 2)
        return;
    for (k = 0; k < RX_HASH; k++, h = (h + 1) & (RX_HASH - 1)) {
        if (!rx_used[h]) {
            rx_used[h] = 1;
            rx_at[h][0] = x;
            rx_at[h][1] = z;
            rx_objects++;
            return;
        }
        if (rx_at[h][0] == x && rx_at[h][1] == z)
            return;
    }
}

static int rx_object(int32_t x, int32_t z)
{
    unsigned h = rx_slot(x, z), k;
    if (!rx_objects)
        return 0;
    for (k = 0; k < RX_HASH && rx_used[h]; k++, h = (h + 1) & (RX_HASH - 1))
        if (rx_at[h][0] == x && rx_at[h][1] == z)
            return 1;
    return 0;
}

/* A receiver's face: its corners in the world and its normal (Newell's, either way out) */
static void rx_add_face(const struct caster *cs, const int32_t *corners, int n)
{
    struct brr_rx *f;
    int i;
    if (n < 3 || n > BRR_RX_CORNERS || rx_count >= RX_MOST)
        return;
    if (rx_count >= rx_cap) {
        int cap = rx_cap ? rx_cap * 2 : 1024;
        struct brr_rx *grown = (struct brr_rx *)HeapAlloc(GetProcessHeap(), 0, sizeof *rx_faces * (size_t)cap);
        if (!grown)
            return;
        if (rx_faces) {
            memcpy(grown, rx_faces, sizeof *rx_faces * (size_t)rx_count);
            HeapFree(GetProcessHeap(), 0, rx_faces);
        }
        rx_faces = grown;
        rx_cap = cap;
    }
    f = rx_faces + rx_count;
    f->n = n;
    f->nx = f->ny = f->nz = 0;
    for (i = 0; i < n; i++) {
        const double *a = cs->vert[(uint32_t)corners[i] >> 6], *b = cs->vert[(uint32_t)corners[(i + 1) % n] >> 6];
        f->c[i][0] = (float)a[0];
        f->c[i][1] = (float)a[1];
        f->c[i][2] = (float)a[2];
        f->nx += (float)((a[1] - b[1]) * (a[2] + b[2]));
        f->ny += (float)((a[2] - b[2]) * (a[0] + b[0]));
        f->nz += (float)((a[0] - b[0]) * (a[1] + b[1]));
    }
    rx_count++;
}

/* Knocked down (2026-12-18, the director: "Shadows of destructible items ... remain after the item
 * has been destroyed. If it's easier, just destroy the shadow when the item gets destroyed as
 * they're cut down to ground level anyway."): the objects a truck knocks over (class 4, state bit
 * 0x40) or sets playing their hit animation (classes 5 and 9: 0x40, then 0x60-0x7E; road signs,
 * cones, the moon markers, RIG3's sheep) are cast standing at the build. Each view the ground's
 * pass looks at their state bytes; when one goes down (or is stood up again, at a restart on the
 * same course) the texels it put are cleared, every other object over them that is standing is
 * cast again, and the ground's map is worked out again for the squares whose points fall there */
#define DOWN_CLASS(c)  ((c) == 4 || (c) == 5 || (c) == 9)
#define DOWN(state)    (((state) & 0x40) != 0)
struct down_box { int32_t i0, i1, j0, j1; };
static struct down_box *boxes;   /* per object: the texels it put (i0 > i1: none) */
static int n_boxes;
static int *downable;            /* the objects of DOWN_CLASS that put any */
static uint8_t *was_down;        /* ... and whether each was down when last looked at */
static int n_downable;
static int recasting;            /* cast: casting again over a cleared box, not building */
static float (*corner_uv)[2];    /* the ground's corners (257 x 257) in the sun's map, where there are any */
static uint32_t n_downed, n_stood, n_recast, n_resquared, n_relit, n_reshaded;
static int64_t downed_time;

static void free_maps(void)
{
    int i;
    if (boxes)
        HeapFree(GetProcessHeap(), 0, boxes);
    if (downable)
        HeapFree(GetProcessHeap(), 0, downable);
    if (was_down)
        HeapFree(GetProcessHeap(), 0, was_down);
    if (corner_uv)
        HeapFree(GetProcessHeap(), 0, corner_uv);
    boxes = NULL;
    downable = NULL;
    was_down = NULL;
    corner_uv = NULL;
    n_boxes = n_downable = 0;
    if (rx_faces)
        HeapFree(GetProcessHeap(), 0, rx_faces);
    rx_faces = NULL;
    rx_count = rx_cap = rx_objects = 0;
    memset(rx_used, 0, sizeof rx_used);
    if (tiles) {
        for (i = 0; i < tiles_u * tiles_v; i++)
            if (tiles[i])
                HeapFree(GetProcessHeap(), 0, tiles[i]);
        HeapFree(GetProcessHeap(), 0, tiles);
        tiles = NULL;
    }
    for (i = 0; i < 65536; i++)
        if (ground_map[i]) {
            HeapFree(GetProcessHeap(), 0, ground_map[i]);
            ground_map[i] = NULL;
        }
    tiles_u = tiles_v = 0;
}

/* A texel (in the map's texels) takes depth d if it's nearer the sun than what it holds */
static void put(struct caster *cs, int i, int j, float d)
{
    struct sun_tile *t;
    int k;
    if (cs->target) {
        struct vmap *vm = cs->target;
        if (i < 0 || j < 0 || i >= VSIDE || j >= VSIDE)
            return;
        k = j * VSIDE + i;
        if (d > vm->depth[k])
            vm->depth[k] = d;
        if (d > vm->most)
            vm->most = d;
        if (i < vm->i0) vm->i0 = i;
        if (i > vm->i1) vm->i1 = i;
        if (j < vm->j0) vm->j0 = j;
        if (j > vm->j1) vm->j1 = j;
        return;
    }
    if (i < 0 || j < 0 || i >= tiles_u * TILE || j >= tiles_v * TILE)
        return;
    if (i < cs->box_i0) cs->box_i0 = i;
    if (i > cs->box_i1) cs->box_i1 = i;
    if (j < cs->box_j0) cs->box_j0 = j;
    if (j > cs->box_j1) cs->box_j1 = j;
    k = (j >> TILE_SHIFT) * tiles_u + (i >> TILE_SHIFT);
    t = tiles[k];
    if (!t) {
        int n;
        t = (struct sun_tile *)HeapAlloc(GetProcessHeap(), 0, sizeof *t);
        if (!t)
            return;
        for (n = 0; n < TILE * TILE; n++)
            t->depth[n] = EMPTY;
        t->most = EMPTY;
        tiles[k] = t;
    }
    k = (j & (TILE - 1)) * TILE + (i & (TILE - 1));
    if (d > t->depth[k])
        t->depth[k] = d;
    if (d > t->most)
        t->most = d;
}

static double tu_x, tu_z, tu_0, tv_x, tv_y, tv_z, tv_0;  /* the axes over TEXEL, from the map's corner */

static void map_axes(void)
{
    tu_x = ux / TEXEL;
    tu_z = uz / TEXEL;
    tu_0 = -u_origin / TEXEL - 0.5;
    tv_x = vx / TEXEL;
    tv_y = vy / TEXEL;
    tv_z = vz / TEXEL;
    tv_0 = -v_origin / TEXEL - 0.5;
}

/* Into *p, not returned: Open Watcom returns a C-convention function's structure in one static
 * place, which the ground's threads (fog.c) then shared, each now and then reading another's
 * point: specks of shadow on ramps that changed every frame (the director, 2026-12-21: "a
 * strange 'speckled' effect, like they're sparkling") */
static void to_sun(struct sp *p, double x, double y, double z)
{
    p->u = x * tu_x + z * tu_z + tu_0;
    p->v = x * tv_x + y * tv_y + z * tv_z + tv_0;
    p->d = x * dx + y * dy + z * dz;
}

/* The same in a vehicle's map */
static void to_vehicle_map(struct sp *p, const struct vmap *vm, double x, double y, double z)
{
    p->u = (x * ux + z * uz - vm->u0) * vm->inv - 0.5;
    p->v = (x * vx + y * vy + z * vz - vm->v0) * vm->inv - 0.5;
    p->d = x * dx + y * dy + z * dz;
}

static void line(struct caster *cs, struct sp a, struct sp b)
{
    double du = b.u - a.u, dv = b.v - a.v, n = fabs(du) > fabs(dv) ? fabs(du) : fabs(dv), dd = b.d - a.d, t;
    int steps, k;
    if (n > 4096)
        return;
    steps = floor_int(n) + 1;
    t = 1.0 / steps;
    for (k = 0; k <= steps; k++)
        put(cs, round_int(a.u + du * k * t), round_int(a.v + dv * k * t), (float)(a.d + dd * k * t));
}

/* A triangle's texels: per row, the run between its edges (the long one, from the top corner to the
 * bottom one, and the short one on that side of the middle corner), the depth from its plane. Its
 * edges are drawn too, so a thin one isn't lost between the texels' centres. In a vehicle's map only
 * a small one's (under 4 texels: 8, twice the cross product), and of those only a long one's; the
 * rest, mostly the wheels' faces, put their corners and middle */
static void triangle(struct caster *cs, struct sp a, struct sp b, struct sp c)
{
    double area = (b.u - a.u) * (c.v - a.v) - (c.u - a.u) * (b.v - a.v), di, dj, d0, s02, s01, s12;
    int last_i = cs->target ? VSIDE - 1 : tiles_u * TILE - 1, last_j = cs->target ? VSIDE - 1 : tiles_v * TILE - 1;
    int j0, j1, j;
    struct sp p0, p1, p2, t;
    if (cs->target && fabs(area) < 8.0) {  /* a vehicle's: a small one's corners and middle, a thin one's edges */
        double reach = fabs(b.u - a.u) + fabs(b.v - a.v) + fabs(c.u - a.u) + fabs(c.v - a.v);
        if (reach <= 6.0) {
            put(cs, round_int(a.u), round_int(a.v), (float)a.d);
            put(cs, round_int(b.u), round_int(b.v), (float)b.d);
            put(cs, round_int(c.u), round_int(c.v), (float)c.d);
            put(cs, round_int((a.u + b.u + c.u) * (1.0 / 3)), round_int((a.v + b.v + c.v) * (1.0 / 3)),
                (float)((a.d + b.d + c.d) * (1.0 / 3)));
            return;
        }
        line(cs, a, b);
        line(cs, b, c);
        line(cs, c, a);
    } else if (!cs->target) {  /* the course's: every one's */
        line(cs, a, b);
        line(cs, b, c);
        line(cs, c, a);
    }
    if (fabs(area) < 1e-6)
        return;
    di = ((b.d - a.d) * (c.v - a.v) - (c.d - a.d) * (b.v - a.v)) / area;
    dj = ((c.d - a.d) * (b.u - a.u) - (b.d - a.d) * (c.u - a.u)) / area;
    d0 = a.d - a.u * di - a.v * dj;
    p0 = a; p1 = b; p2 = c;  /* by v */
    if (p1.v < p0.v) { t = p0; p0 = p1; p1 = t; }
    if (p2.v < p1.v) { t = p1; p1 = p2; p2 = t; }
    if (p1.v < p0.v) { t = p0; p0 = p1; p1 = t; }
    if ((p2.v - p0.v) * (fabs(b.u - a.u) + fabs(c.u - a.u) + fabs(c.u - b.u)) > 8.0e6)
        return;
    s02 = p2.v - p0.v > 1e-9 ? (p2.u - p0.u) / (p2.v - p0.v) : 0;
    s01 = p1.v - p0.v > 1e-9 ? (p1.u - p0.u) / (p1.v - p0.v) : 0;
    s12 = p2.v - p1.v > 1e-9 ? (p2.u - p1.u) / (p2.v - p1.v) : 0;
    j0 = -floor_int(-p0.v);
    j1 = floor_int(p2.v) + 1;
    if (j1 > p2.v) j1--;
    if (j0 < 0) j0 = 0;
    if (j1 > last_j) j1 = last_j;
    for (j = j0; j <= j1; j++) {
        double xa = p0.u + (j - p0.v) * s02, xb = j < p1.v ? p0.u + (j - p0.v) * s01 : p1.u + (j - p1.v) * s12;
        double lo = xa < xb ? xa : xb, hi = xa < xb ? xb : xa, d;
        int i0 = -floor_int(-lo), i1 = floor_int(hi) + 1, i;
        if (i1 > hi) i1--;
        if (i0 < 0) i0 = 0;
        if (i1 > last_i) i1 = last_i;
        d = d0 + i0 * di + j * dj;
        if (cs->target && i0 <= i1) {  /* a vehicle's map: straight into its row */
            struct vmap *vm = cs->target;
            float *q = vm->depth + j * VSIDE + i0, start = (float)d, end = (float)(d + (i1 - i0) * di);
            for (i = i0; i <= i1; i++, d += di, q++) {
                float f = (float)d;
                if (f > *q)
                    *q = f;
            }
            if (start > vm->most) vm->most = start;  /* the depth along a row is straight: its most at an end */
            if (end > vm->most) vm->most = end;
            if (i0 < vm->i0) vm->i0 = i0;
            if (i1 > vm->i1) vm->i1 = i1;
            if (j < vm->j0) vm->j0 = j;
            if (j > vm->j1) vm->j1 = j;
            continue;
        }
        for (i = i0; i <= i1; i++, d += di)
            put(cs, i, j, (float)d);
    }
}

/* A sprite: an ellipse hw by hh units, facing the sun, at depth c.d (the course's map) */
static void ellipse(struct caster *cs, struct sp c, double hw, double hh)
{
    double ru = hw / TEXEL, rv = hh / TEXEL;
    int i, j;
    if (ru <= 0 || rv <= 0 || ru > 256 || rv > 256)
        return;
    for (j = (int)ceil(c.v - rv); j <= (int)floor(c.v + rv); j++)
        for (i = (int)ceil(c.u - ru); i <= (int)floor(c.u + ru); i++) {
            double a = (i - c.u) / ru, b = (j - c.v) / rv;
            if (a * a + b * b <= 1.0)
                put(cs, i, j, (float)c.d);
        }
    put(cs, round_int(c.u), round_int(c.v), (float)c.d);
}

/* ---- the objects ---- */

static int op_of(const struct caster *cs, uint32_t h)
{
    int k;
    for (k = 0; k < 18; k++)
        if (cs->ops[k] == h)
            return k;
    return -1;
}

static void bound(struct caster *cs, double x, double y, double z)
{
    double u = x * ux + z * uz, v = x * vx + y * vy + z * vz;
    if (u < cs->bound_u0) cs->bound_u0 = u;
    if (u > cs->bound_u1) cs->bound_u1 = u;
    if (v < cs->bound_v0) cs->bound_v0 = v;
    if (v > cs->bound_v1) cs->bound_v1 = v;
}

/* A polygon of the program (n corners, as vertex records' offsets) */
static void polygon(struct caster *cs, const int32_t *corners, int n)
{
    struct sp p[16];
    int i, low = !cs->vehicle;
    if (n < 2 || n > 16)
        return;
    if (cs->collect) {
        for (i = 0; i < n; i++)
            if ((uint32_t)corners[i] >> 6 >= MAX_VERTICES)
                return;
        rx_add_face(cs, corners, n);
    }
    for (i = 0; i < n; i++) {
        uint32_t k = (uint32_t)corners[i] >> 6;
        if (k >= MAX_VERTICES)
            return;
        if (low && ground_y(cs->vert[k][0], cs->vert[k][2]) - cs->vert[k][1] >= ON_GROUND)
            low = 0;
    }
    if (low) {
        cs->n_flat++;
        return;
    }
    cs->n_polygons++;
    for (i = 0; i < n; i++) {
        const double *v = cs->vert[(uint32_t)corners[i] >> 6];
        if (cs->pass == 0)
            bound(cs, v[0], v[1], v[2]);
        else if (cs->target)
            p[i] = cs->proj[(uint32_t)corners[i] >> 6];
        else
            to_sun(&p[i], v[0], v[1], v[2]);
    }
    if (cs->pass == 0)
        return;
    /* a vehicle's faces turned from the sun left out: front faces run clockwise on the screen (y
     * down; poly_cull_outcodes 0x445C00), and seen from the sun the screen's x is u and its y -v, so
     * a front face's first three corners turn the other way in u, v. A closed shape's faces towards
     * the sun cover all of its shadow, and are the nearer to it */
    if (cs->target && n >= 3 && (p[1].u - p[0].u) * (p[2].v - p[0].v) - (p[2].u - p[0].u) * (p[1].v - p[0].v) > 0) {
        cs->n_back++;
        return;
    }
    if (n == 2)
        line(cs, p[0], p[1]);
    for (i = 1; i + 1 < n; i++)
        triangle(cs, p[0], p[i], p[i + 1]);
}

static int test(int cond, int state, int value)
{
    switch (cond) {
    case 0: return (state & value) != 0;
    case 1: return state == value;
    case 2: return state > value;
    case 3: return state < value;
    case 4: return state >= value;
    case 5: return state <= value;
    default: return state != value;
    }
}

/* Runs a version's program as object_draw would, from op; vertices to the world, polygons to the
 * map (or the bounds). False if an op isn't one of the 18 */
static int walk(struct caster *cs, const int32_t *op, int count, int state)
{
    const int32_t *stack[MAX_CALLS];
    int sp = 0, steps, first_points = 1;
    for (steps = 0; steps < MAX_STEPS; steps++) {
        int k = op_of(cs, (uint32_t)op[0]);
        switch (k) {
        case 0:
            if (sp == 0)
                return 1;
            op = stack[--sp];
            break;
        case 1: {
            int first = op[1], n = op[2], i;
            const int32_t *p = op + 3;
            const double *m = cs->m;
            for (i = 0; i < n; i++, p += 3) {
                int v = first + i;
                double px = p[0] * 0.5, py = p[1] * 0.5, pz = p[2] * 0.5, *w;
                if (v < 0 || v >= MAX_VERTICES || v >= count)
                    continue;
                if (first_points && first == 0 && i < cs->drape_count)
                    py = cs->drape[i] * 0.5;
                w = cs->vert[v];
                w[0] = cs->pos[0] + m[0] * px + m[1] * py + m[2] * pz;
                w[1] = cs->pos[1] + m[3] * px + m[4] * py + m[5] * pz;
                w[2] = cs->pos[2] + m[6] * px + m[7] * py + m[8] * pz;
                if (cs->target)  /* a vehicle's: once a vertex, not once a polygon's corner */
                    to_vehicle_map(&cs->proj[v], cs->target, w[0], w[1], w[2]);
                if (cs->measure) {  /* its extent, for the contact shadow and how far its shadow reaches */
                    double a = (w[0] - cs->ox) * cs->ax + (w[2] - cs->oz) * cs->az;
                    double b = (w[0] - cs->ox) * cs->bx + (w[2] - cs->oz) * cs->bz;
                    if (a < cs->lo_a) cs->lo_a = a;
                    if (a > cs->hi_a) cs->hi_a = a;
                    if (b < cs->lo_b) cs->lo_b = b;
                    if (b > cs->hi_b) cs->hi_b = b;
                    if (w[1] > cs->low_y) cs->low_y = w[1];
                    if (w[1] < cs->top_y) cs->top_y = w[1];
                }
            }
            first_points = 0;
            op += 3 + 3 * n;
            break;
        }
        case 2: case 14:
            polygon(cs, op + 4, op[1]);
            op += 4 + op[1];
            break;
        case 3:
            op += 2 + op[1];
            break;
        case 4: case 6:
            polygon(cs, op + 3, op[1]);
            op += 3 + op[1];
            break;
        case 5:
            op += 3 + 2 * op[2];
            break;
        case 7:
            op = (const int32_t *)((const uint8_t *)(op + 1) + op[1]);
            break;
        case 8:
            if (sp >= MAX_CALLS)
                return 0;
            stack[sp++] = op + 2;
            op = (const int32_t *)((const uint8_t *)(op + 1) + op[1]);
            break;
        case 9:
            op += test(op[1], state, op[2]) ? 3 : 5;
            break;
        case 10:
            op += 4;  /* if_facing: every group casts, facing the camera or not */
            break;
        case 11:
            op += 4;
            break;
        case 12:
            op += 10;
            break;
        case 13: {
            uint32_t v = (uint32_t)op[1] >> 6;
            if (v < MAX_VERTICES && !cs->vehicle) {  /* a vehicle's sprites are its flames and smoke */
                cs->n_sprites++;
                if (cs->pass == 0)
                    bound(cs, cs->vert[v][0], cs->vert[v][1], cs->vert[v][2]);
                else {
                    struct sp c;
                    to_sun(&c, cs->vert[v][0], cs->vert[v][1], cs->vert[v][2]);
                    ellipse(cs, c, op[2], op[3]);
                }
            }
            op += 4;
            break;
        }
        case 15:
            op += 3;  /* if_distance: no model uses it; as if true */
            break;
        case 16:
            op += 2;
            break;
        case 17:
            op += 6;
            break;
        default:
            return 0;
        }
    }
    return 0;
}

/* A version's block (k from 0), or NULL */
static const int32_t *version(const uint8_t *model, int k)
{
    const int32_t *entry = (const int32_t *)(model + 0x20);
    int i;
    for (i = 0; i < k; i++)
        if (entry[2 * i] == -1)
            return NULL;
    if (entry[2 * k] == -1)
        return NULL;
    return (const int32_t *)((const uint8_t *)(entry + 2 * k) + entry[2 * k + 1]);
}

static int ground_class(int c)
{
    return (c >= 21 && c <= 31) || c == 35 || c == 36;
}

/* rotation_matrix's rows for 16-bit angles (the engine's 1,024-step table) */
static void angles_matrix(double *m, int pitch, int yaw, int roll)
{
    double p = ((uint16_t)pitch >> 6) * (3.14159265358979 / 512.0);
    double y = ((uint16_t)yaw >> 6) * (3.14159265358979 / 512.0);
    double r = ((uint16_t)roll >> 6) * (3.14159265358979 / 512.0);
    double sp_ = sin(p), cp = cos(p), sy_ = sin(y), cy = cos(y), sr = sin(r), cr = cos(r);
    m[0] = cy * cr + sp_ * sy_ * sr; m[1] = cy * sr - sp_ * sy_ * cr; m[2] = cp * sy_;
    m[3] = -cp * sr;                 m[4] = cp * cr;                  m[5] = sp_;
    m[6] = sp_ * cy * sr - sy_ * cr; m[7] = -(sp_ * cy * cr + sy_ * sr); m[8] = cp * cy;
}

/* a x b, 3 x 3 */
static void matrix_times(double *out, const double *a, const double *b)
{
    int r, c;
    for (r = 0; r < 3; r++)
        for (c = 0; c < 3; c++)
            out[3 * r + c] = a[3 * r] * b[c] + a[3 * r + 1] * b[3 + c] + a[3 * r + 2] * b[6 + c];
}

static void cast(struct caster *cs, const uint8_t *obj)
{
    const uint8_t *model = *(const uint8_t *const *)(obj + 0x18);
    int c = *(const int16_t *)(obj + 0x22), state = obj[0x13];
    const int32_t *block, *tpl;
    if (DOWN_CLASS(c) && DOWN(state))
        state = obj[0x26];  /* standing: the state the race starts with (scenery_objects_reset) */
    const char *name;
    if (c == 10 || c == 11 || c == 14 || c == 15 || !model)
        return;
    name = brr_model_name(model);
    if (name[0] == 'C' && name[1] == 'L' && name[2] == 'O' && name[3] == 'U' && name[4] == 'D') {
        cs->n_skipped++;  /* the clouds: flat cut-outs hung in the sky */
        return;
    }
    block = version(model, 0);
    if (!block || block[0] <= 0 || block[0] > MAX_VERTICES) {
        cs->n_bad++;
        return;
    }
    cs->pos[0] = *(const int32_t *)(obj + 0);
    cs->pos[1] = *(const int32_t *)(obj + 4);
    cs->pos[2] = *(const int32_t *)(obj + 8);
    angles_matrix(cs->m, *(const int16_t *)(obj + 0xC), *(const int16_t *)(obj + 0xE), *(const int16_t *)(obj + 0x10));
    cs->drape_count = 0;
    if (ground_class(c) && (tpl = version(model, 1)) != NULL && op_of(cs, (uint32_t)tpl[3]) == 1 && tpl[4] == 0) {
        double yaw = ((uint16_t)*(const int16_t *)(obj + 0xE) >> 6) * (3.14159265358979 / 512.0);
        double sy_ = sin(yaw), cy = cos(yaw);
        int n = tpl[5], i;
        const int32_t *q = tpl + 6;
        for (i = 0; i < n && i < MAX_VERTICES; i++, q += 3) {
            double tx = (q[0] >> 1), tz = (q[2] >> 1);
            double wx = cs->pos[0] + tx * cy + tz * sy_, wz = cs->pos[2] - tx * sy_ + tz * cy;
            cs->drape[i] = (ground_y(wx, wz) + (q[1] >> 1) - cs->pos[1]) * 2.0;
        }
        cs->drape_count = i;
    }
    if (cs->pass == 1)
        cs->n_objects++;
    cs->collect = cs == &course && cs->pass == 1 && !recasting && cfg.ramp_shadows && RX_CLASS(c);
    if (cs->collect)
        rx_add_object(*(const int32_t *)(obj + 0), *(const int32_t *)(obj + 8));
    if (!walk(cs, block + 3, block[0], state))
        cs->n_bad++;
    cs->collect = 0;
}

static void sun_axes(void)
{
    double pitch = SUN_PITCH * 3.14159265358979 / 32768.0, yaw = SUN_YAW * 3.14159265358979 / 32768.0, len;
    /* the light's forward axis (cos P sin Y, sin P, cos P cos Y, y down) is the way the light
     * travels; towards the sun is the other way (fog.c, map_light_update) */
    dx = -cos(pitch) * sin(yaw);
    dy = -sin(pitch);
    dz = -cos(pitch) * cos(yaw);
    sine_e = -dy;
    len = sqrt(dx * dx + dz * dz);
    if (len < 1e-6) {
        ux = 1;
        uz = 0;
    } else {
        ux = dz / len;
        uz = -dx / len;
    }
    vx = dy * uz;
    vy = dz * ux - dx * uz;
    vz = -dy * ux;
    march_x = len < 1e-6 ? 0 : dx / len * MARCH_STEP;
    march_z = len < 1e-6 ? 0 : dz / len * MARCH_STEP;
    march_y = len < 1e-6 ? -MARCH_STEP : dy / len * MARCH_STEP;
    tunnel_light = cfg.tunnel_light <= 0 ? 0 : cfg.tunnel_light >= 100 ? 1 : cfg.tunnel_light / 100.0;
}

/* The share of the sun (0-1) the hills leave a corner well under the ground, or -1 for one that
 * isn't. Inside a tunnel the hill over it is the ground, which isn't in the sun's map (and the
 * ground's own hill shadows, brr_sun_at, are for its surface): a march towards the sun, half a
 * square a step, as the ground's (fog.c, light_band), the ray shaded where it is more than BURIED
 * units under the hills. The squares the ground leaves out (tiles 0xF0 and over: the holes under
 * tunnel mouths) let the sun through, so it reaches a mouth that faces it. At least
 * [display] tunnel_light (percent, 50 by default): the light from the openings, and readable
 * walls and floors; 0 leaves a tunnel's dark greys on their ramp's darkest shade, black. */
static double under_hills(double x, double y, double z)
{
    double shade = 0;
    int k;
    if (y - ground_y(x, z) < BURIED)
        return -1;
    for (k = 0; k < MARCH_STEPS && y > -4096.0 - BURIED; k++, x += march_x, y += march_y, z += march_z) {
        int cx = floor_int(x / 512.0), cz = floor_int(z / 512.0);
        double over;
        if (LAND_TILES[(cz & 255) * 256 + (cx & 255)] >= 0xF0)
            continue;
        over = (y - ground_y(x, z) - BURIED) / BURIED_SOFT;
        if (over > shade) {
            shade = over;
            if (shade >= 1)
                return tunnel_light;
        }
    }
    shade = 1 - shade;
    return shade > tunnel_light ? shade : tunnel_light;
}

/* The share of the sun (0-1) at a world point: the sun's map with a 2 x 2 blend */
static double share_at(double x, double y, double z)
{
    struct sp p;
    int i, j, a, b;
    double fu, fv, lit = 0, d;
    to_sun(&p, x, y, z);
    i = floor_int(p.u);
    j = floor_int(p.v);
    fu = p.u - i;
    fv = p.v - j;
    d = p.d + BIAS;
    if (i < 0 || j < 0 || i + 1 >= tiles_u * TILE || j + 1 >= tiles_v * TILE)
        return 1;  /* outside the map, which reaches past every caster */
    if ((i & (TILE - 1)) != TILE - 1 && (j & (TILE - 1)) != TILE - 1) {  /* all four in one tile */
        const struct sun_tile *t = tiles[(j >> TILE_SHIFT) * tiles_u + (i >> TILE_SHIFT)];
        const float *q;
        if (!t || t->most <= d)
            return 1;
        q = t->depth + (j & (TILE - 1)) * TILE + (i & (TILE - 1));
        if (q[0] <= d) lit += (1 - fu) * (1 - fv);
        if (q[1] <= d) lit += fu * (1 - fv);
        if (q[TILE] <= d) lit += (1 - fu) * fv;
        if (q[TILE + 1] <= d) lit += fu * fv;
        return lit;
    }
    for (b = 0; b < 2; b++)
        for (a = 0; a < 2; a++) {
            int ti = i + a, tj = j + b;
            const struct sun_tile *t;
            double w = (a ? fu : 1 - fu) * (b ? fv : 1 - fv);
            if (ti < 0 || tj < 0 || ti >= tiles_u * TILE || tj >= tiles_v * TILE) {
                lit += w;
                continue;
            }
            t = tiles[(tj >> TILE_SHIFT) * tiles_u + (ti >> TILE_SHIFT)];
            if (!t || t->depth[(tj & (TILE - 1)) * TILE + (ti & (TILE - 1))] <= d)
                lit += w;
        }
    return lit;
}

/* Whether any tile over the map texels i0-i1, j0-j1 holds a surface nearer the sun than d */
static int reaches(double i0, double i1, double j0, double j1, double d)
{
    int a0 = floor_int(i0) >> TILE_SHIFT, a1 = floor_int(i1) >> TILE_SHIFT, b0 = floor_int(j0) >> TILE_SHIFT,
        b1 = floor_int(j1) >> TILE_SHIFT, a, b;
    if (a0 < 0) a0 = 0;
    if (b0 < 0) b0 = 0;
    if (a1 >= tiles_u) a1 = tiles_u - 1;
    if (b1 >= tiles_v) b1 = tiles_v - 1;
    for (b = b0; b <= b1; b++)
        for (a = a0; a <= a1; a++) {
            const struct sun_tile *t = tiles[b * tiles_u + a];
            if (t && t->most > d + BIAS)
                return 1;
        }
    return 0;
}

static uint32_t n_shaded_squares;

/* One square of the ground's map (GROUND_POINTS shares of the sun) into buffer; whether any is shaded */
static int ground_square(int sx, int sz, uint8_t *buffer)
{
    struct sp c[4];
    double lo_u = 1e30, hi_u = -1e30, lo_v = 1e30, hi_v = -1e30, low_d = 1e30;
    double h00 = height_at(sx, sz), h10 = height_at(sx + 1, sz), h01 = height_at(sx, sz + 1), h11 = height_at(sx + 1, sz + 1);
    int k, i, j, shaded = 0;
    for (k = 0; k < 4; k++) {
        int cx = sx + (k & 1), cz = sz + (k >> 1);
        to_sun(&c[k], cx * 512.0, height_at(cx, cz) - LIFT_GROUND, cz * 512.0);
        if (c[k].u < lo_u) lo_u = c[k].u;
        if (c[k].u > hi_u) hi_u = c[k].u;
        if (c[k].v < lo_v) lo_v = c[k].v;
        if (c[k].v > hi_v) hi_v = c[k].v;
        if (c[k].d < low_d) low_d = c[k].d;
    }
    if (!reaches(lo_u - 1, hi_u + 1, lo_v - 1, hi_v + 1, low_d))
        return 0;
    for (j = 0; j < GROUND_SIDE; j++)
        for (i = 0; i < GROUND_SIDE; i++) {
            double x = sx * 512.0 + i * 16.0, z = sz * 512.0 + j * 16.0, fx = i * 16.0, fz = j * 16.0, y;
            int s;
            if (fz < fx)  /* ground_y, in this square */
                y = h10 + ((h00 - h10) * (512.0 - fx) + (h11 - h10) * fz) / 512.0;
            else
                y = h01 + ((h00 - h01) * (512.0 - fz) + (h11 - h01) * fx) / 512.0;
            s = round_int(255.0 * share_at(x, y - LIFT_GROUND, z));
            buffer[j * GROUND_SIDE + i] = (uint8_t)s;
            shaded |= s < 255;
        }
    return shaded;
}

/* The ground's map for the squares in a band of rows (on any of the pool's threads) */
static void __cdecl ground_band(void *ctx, int band, int bands)
{
    int z0 = 256 * band / bands, z1 = 256 * (band + 1) / bands, sx, sz;
    uint8_t buffer[GROUND_POINTS];
    (void)ctx;
    for (sz = z0; sz < z1; sz++)
        for (sx = 0; sx < 256; sx++)
            if (ground_square(sx, sz, buffer)) {
                uint8_t *t = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, GROUND_POINTS);
                if (t) {
                    memcpy(t, buffer, GROUND_POINTS);
                    ground_map[sz * 256 + sx] = t;
                    InterlockedIncrement((volatile LONG *)&n_shaded_squares);
                }
            }
}

static void build(void)
{
    uint8_t *objects = OBJECTS;
    int count = OBJECT_COUNT, i, k;
    int64_t t0 = brr_qpc(), t1, t2;
    size_t bytes;
    struct caster *cs = &course;
    free_maps();
    built = 1;
    for (k = 0; k < 18; k++)
        cs->ops[k] = MODEL_OPS[k];
    if (!objects || count <= 0 || sine_e < 0.05)  /* the sun's axes: brr_shadow_view_begin, before this thread */
        return;
    cs->vehicle = cs->measure = 0;
    cs->target = NULL;
    cs->n_objects = cs->n_polygons = cs->n_sprites = cs->n_flat = cs->n_bad = cs->n_skipped = 0;
    cs->bound_u0 = cs->bound_v0 = 1e30;
    cs->bound_u1 = cs->bound_v1 = -1e30;
    cs->pass = 0;
    for (i = 0; i < count; i++)
        cast(cs, objects + (size_t)i * OBJECT_SIZE);
    if (cs->bound_u1 < cs->bound_u0)
        return;
    u_origin = cs->bound_u0 - 2 * TEXEL;
    v_origin = cs->bound_v0 - 2 * TEXEL;
    map_axes();
    tiles_u = (int)((cs->bound_u1 - u_origin) / (TEXEL * TILE)) + 2;
    tiles_v = (int)((cs->bound_v1 - v_origin) / (TEXEL * TILE)) + 2;
    if ((double)tiles_u * tiles_v > 4.0e6) {
        brr_log("shadow: the scenery's extent seen from the sun is too big (%d x %d tiles): no scenery shadows",
                tiles_u, tiles_v);
        tiles_u = tiles_v = 0;
        return;
    }
    tiles = (struct sun_tile **)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *tiles * (size_t)tiles_u * tiles_v);
    if (!tiles) {
        tiles_u = tiles_v = 0;
        return;
    }
    cs->n_objects = cs->n_polygons = cs->n_sprites = cs->n_flat = cs->n_bad = cs->n_skipped = 0;
    cs->pass = 1;
    boxes = (struct down_box *)HeapAlloc(GetProcessHeap(), 0, sizeof *boxes * (size_t)count);
    n_boxes = boxes ? count : 0;
    for (i = 0; i < count; i++) {
        cs->box_i0 = cs->box_j0 = 0x7FFFFFFF;
        cs->box_i1 = cs->box_j1 = -0x7FFFFFFF;
        cast(cs, objects + (size_t)i * OBJECT_SIZE);
        if (boxes) {
            boxes[i].i0 = cs->box_i0;
            boxes[i].i1 = cs->box_i1;
            boxes[i].j0 = cs->box_j0;
            boxes[i].j1 = cs->box_j1;
        }
    }
    for (k = i = 0; i < n_boxes; i++)  /* the objects that can be knocked down */
        if (DOWN_CLASS(*(const int16_t *)(objects + (size_t)i * OBJECT_SIZE + 0x22)) && boxes[i].i0 <= boxes[i].i1)
            k++;
    if (k) {
        downable = (int *)HeapAlloc(GetProcessHeap(), 0, sizeof *downable * (size_t)k);
        was_down = (uint8_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (size_t)k);
        if (downable && was_down)
            for (i = 0; i < n_boxes; i++)
                if (DOWN_CLASS(*(const int16_t *)(objects + (size_t)i * OBJECT_SIZE + 0x22)) && boxes[i].i0 <= boxes[i].i1)
                    downable[n_downable++] = i;
    }
    if (n_downable) {
        corner_uv = (float (*)[2])HeapAlloc(GetProcessHeap(), 0, sizeof *corner_uv * 257 * 257);
        if (corner_uv)
            for (k = 0; k <= 256 * 257 + 256; k++) {
                struct sp p;
                to_sun(&p, (k % 257) * 512.0, height_at(k % 257, k / 257) - LIFT_GROUND, (k / 257) * 512.0);
                corner_uv[k][0] = (float)p.u;
                corner_uv[k][1] = (float)p.v;
            }
    }
    t1 = brr_qpc();
    n_shaded_squares = 0;
    ground_band(NULL, 0, 1);  /* on the build's own thread: the pool is the frame's */
    t2 = brr_qpc();
    for (bytes = 0, k = 0; k < tiles_u * tiles_v; k++)
        bytes += tiles[k] ? sizeof **tiles : 0;
    if (cfg.debug_light_check == 8) {  /* the ground's map seen from above, every other point: SHADOWS.PGM */
        HANDLE f = CreateFileA("SHADOWS.PGM", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            static uint8_t line[4096];
            DWORD put_;
            int x, z;
            WriteFile(f, "P5 4096 4096 255\n", 18, &put_, NULL);
            for (z = 0; z < 4096; z++) {
                for (x = 0; x < 4096; x++) {
                    const uint8_t *t = ground_map[(z >> 4) * 256 + (x >> 4)];
                    line[x] = t ? t[(z & 15) * 2 * GROUND_SIDE + (x & 15) * 2] : 255;
                }
                WriteFile(f, line, 4096, &put_, NULL);
            }
            CloseHandle(f);
        }
    }
    brr_log("shadow: %d faces of %d ramps, decks and platforms take their shadows pixel by pixel; "
            "%d objects that can be knocked down cast theirs until they are", rx_count, rx_objects, n_downable);
    brr_log("shadow: the scenery's shadows for a sun %.1f degrees up: %lu objects, %lu polygons and %lu sprites cast "
            "(%lu on the ground left out, %lu clouds, %lu models not read); the sun's map %d x %d tiles of %d texels "
            "(%.0f units), %lu KB in use; the ground's map %lu squares; %ld ms and %ld ms",
            asin(sine_e) * 57.2957795, (unsigned long)cs->n_objects, (unsigned long)cs->n_polygons, (unsigned long)cs->n_sprites,
            (unsigned long)cs->n_flat, (unsigned long)cs->n_skipped, (unsigned long)cs->n_bad, tiles_u, tiles_v, TILE, TEXEL,
            (unsigned long)(bytes / 1024), (unsigned long)n_shaded_squares,
            (long)((t1 - t0) * 1000 / brr_qpc_freq()), (long)((t2 - t1) * 1000 / brr_qpc_freq()));
}

/* What the maps are made for: the objects (where, what, which model), the sun, the ground */
static uint32_t course_key(void)
{
    const uint8_t *objects = OBJECTS;
    int count = OBJECT_COUNT, i;
    uint32_t key = (uint32_t)(uintptr_t)objects * 31 + (uint32_t)count;
    key = key * 31 + (uint16_t)SUN_PITCH;
    key = key * 31 + (uint16_t)SUN_YAW;
    if (objects)
        for (i = 0; i < count; i++) {
            const uint8_t *o = objects + (size_t)i * OBJECT_SIZE;
            key = key * 31 + *(const uint32_t *)(o + 0);
            key = key * 31 + *(const uint32_t *)(o + 8);
            key = key * 31 + *(const uint32_t *)(o + 0x18);
        }
    for (i = 0; i < 65536; i += 61)
        key = key * 31 + LAND_HEIGHTS[i];
    return key;
}

static DWORD WINAPI build_thread(LPVOID unused)
{
    (void)unused;
    build();
    if (cfg.debug_light_check == 11)  /* [debug] a slow build: the race's start veil holds the clock meanwhile */
        Sleep(2000);
    InterlockedExchange(&ready, 1);
    return 0;
}

/* An object went down or stood up: the texels it put (and one round them) cleared, every standing
 * object over them cast again, and the ground's squares whose points fall there worked out again
 * (on the game's thread, before the ground's bands; nothing else reads the maps meanwhile) */
static void redo_box(struct down_box b)
{
    const uint8_t *objects = OBJECTS;
    struct caster *cs = &course;
    uint8_t buffer[GROUND_POINTS];
    int a, i, j, sx, sz;
    b.i0 = b.i0 > 0 ? b.i0 - 1 : 0;
    b.j0 = b.j0 > 0 ? b.j0 - 1 : 0;
    b.i1 = b.i1 + 1 < tiles_u * TILE ? b.i1 + 1 : tiles_u * TILE - 1;
    b.j1 = b.j1 + 1 < tiles_v * TILE ? b.j1 + 1 : tiles_v * TILE - 1;
    if (b.i0 > b.i1 || b.j0 > b.j1)
        return;
    for (j = b.j0; j <= b.j1; j++)
        for (i = b.i0; i <= b.i1; i++) {
            struct sun_tile *t = tiles[(j >> TILE_SHIFT) * tiles_u + (i >> TILE_SHIFT)];
            if (t)
                t->depth[(j & (TILE - 1)) * TILE + (i & (TILE - 1))] = EMPTY;  /* its most stays: only a bound */
        }
    recasting = 1;
    cs->pass = 1;
    cs->target = NULL;
    cs->vehicle = cs->measure = 0;
    for (a = 0; a < n_boxes; a++) {
        const uint8_t *o = objects + (size_t)a * OBJECT_SIZE;
        const struct down_box *q = &boxes[a];
        if (q->i0 > b.i1 || q->i1 < b.i0 || q->j0 > b.j1 || q->j1 < b.j0)
            continue;
        if (DOWN_CLASS(*(const int16_t *)(o + 0x22)) && DOWN(o[0x13]))
            continue;
        cast(cs, o);
        n_recast++;
    }
    recasting = 0;
    if (!corner_uv)
        return;
    for (sz = 0; sz < 256; sz++)
        for (sx = 0; sx < 256; sx++) {
            const float *c0 = corner_uv[sz * 257 + sx], *c1 = c0 + 2, *c2 = corner_uv[(sz + 1) * 257 + sx], *c3 = c2 + 2;
            double lo_u = c0[0], hi_u = c0[0], lo_v = c0[1], hi_v = c0[1];
            uint8_t *t;
            const float *c[3];
            int k, shaded;
            c[0] = c1; c[1] = c2; c[2] = c3;
            for (k = 0; k < 3; k++) {
                if (c[k][0] < lo_u) lo_u = c[k][0];
                if (c[k][0] > hi_u) hi_u = c[k][0];
                if (c[k][1] < lo_v) lo_v = c[k][1];
                if (c[k][1] > hi_v) hi_v = c[k][1];
            }
            if (hi_u + 2 < b.i0 || lo_u - 2 > b.i1 || hi_v + 2 < b.j0 || lo_v - 2 > b.j1)
                continue;
            n_resquared++;
            t = ground_map[sz * 256 + sx];
            shaded = ground_square(sx, sz, buffer);
            for (k = 0; k < GROUND_POINTS; k++) {  /* the points lit again, or shaded again (the log) */
                int was = t ? t[k] : 255, now = shaded ? buffer[k] : 255;
                n_relit += now > was + 64;
                n_reshaded += now + 64 < was;
            }
            if (shaded) {
                if (!t)
                    t = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, GROUND_POINTS);
                if (t) {
                    memcpy(t, buffer, GROUND_POINTS);
                    ground_map[sz * 256 + sx] = t;
                }
            } else if (t) {
                HeapFree(GetProcessHeap(), 0, t);
                ground_map[sz * 256 + sx] = NULL;
            }
        }
}

/* Each view: the objects that went down or stood up since the last */
static void knocked_down(void)
{
    const uint8_t *objects = OBJECTS;
    int k;
    if (!n_downable || !objects || OBJECT_COUNT != n_boxes)
        return;
    for (k = 0; k < n_downable; k++) {
        int d = DOWN(objects[(size_t)downable[k] * OBJECT_SIZE + 0x13]);
        int64_t t0;
        if (d == was_down[k])
            continue;
        if (cfg.debug_light_check == 10) {  /* [debug] each logged, the shadows kept: before and after */
            const uint8_t *o = objects + (size_t)downable[k] * OBJECT_SIZE;
            brr_log("shadow: [debug] light_check=10: object %d (class %d, %s) at %ld, %ld %s at tick %ld",
                    downable[k], *(const int16_t *)(o + 0x22), brr_model_name(*(const uint8_t *const *)(o + 0x18)),
                    (long)*(const int32_t *)(o + 0), (long)*(const int32_t *)(o + 8), d ? "down" : "up", (long)*GAME_TICK_COUNT);
            was_down[k] = (uint8_t)d;
            continue;
        }
        t0 = brr_qpc();
        was_down[k] = (uint8_t)d;
        if (d)
            n_downed++;
        else
            n_stood++;
        redo_box(boxes[downable[k]]);
        downed_time += brr_qpc() - t0;
    }
}

/* ---- the vehicles' shadows, each view ---- */

struct piece {                   /* a vehicle's body or one of its parts, posed */
    const uint8_t *model;
    int state, measure;
    double pos[3], m[9];
};

struct vehicle_shadow {
    int on;                      /* cast this view */
    double cx, cz, ax, az, bx, bz, ha, hb;  /* the contact shadow: its centre, the vehicle's level axes, half sizes */
    double contact;              /* its strength: CONTACT on the ground, less as the vehicle rises */
    double radius, reach, step_x, step_z;  /* the squares its shadow can reach (vehicles_view marks them) */
    struct vmap map;
};
static struct vehicle_shadow vshadows[MAX_VEHICLES];
static int n_vshadows;           /* how many are on */
static unsigned all_bits;        /* a bit for each that is */
static int vehicles_on;          /* this view's vehicles cast shadows */
static int course_ok;            /* this view has the course's maps */
int brr_vehicle_shadows_now;     /* this race view's vehicles take ours, not 1996's hexagons (thunks.asm) */
static uint8_t vmask[65536];     /* per map square, the vehicles whose shadows can reach it (a bit each) */
static uint16_t marked[MAX_MARKED];
static int n_marked, mask_full;
static uint8_t owner[MAX_OWNERS];  /* per transform node, 1 + the vehicle it belongs to, or 0 */
static uint16_t owned[MAX_VEHICLES * 16];
static int n_owned;
static double base_y, step_y_;
static uint32_t n_vehicle_views, n_vehicles_cast, n_vehicle_polygons, n_vehicle_bad, n_vehicle_back;
static int64_t vehicle_time;

/* A vehicle's body and the parts that cast (wheels, rudders, fans and rotors; the fixed ones, the
 * driver's head and the spare wheels, but not on a wreck, which vehicle_wreck_part_draw leaves out),
 * posed as vehicle_draw (0x4174D4) draws them: the record's model and angles, each part's model,
 * angles and place (+0x38, 0x20 bytes each, its place in world units from the vehicle's, through the
 * vehicle's matrix; its matrix the vehicle's x its own, as object_transform combines them). With the
 * cockpit's set in use (+0x22 = 1: vehicle_cockpit_draw, the in-car view) the outside set instead,
 * as vehicle_set_model (0x404D88) would make it: the body the model's first shape (+ the colour with
 * 6 or more), the parts from the type's list as they rest (vehicle_part_model's choice: + the
 * driver's head for flag 0x40, + the colour for 0x80). The flames, smoke and explosion are lights. */
static int vehicle_pieces(const uint8_t *v, struct piece *pc)
{
    int model = *(const int16_t *)(v + 0x26), set = *(const int16_t *)(v + 0x22), colour = v[0x28];
    int driver = *(const int16_t *)(v + 0x2E), wreck = *(const int32_t *)(v + 0x38D) < 0, n, count, i, k;
    const uint8_t *records;
    double vpos[3], vm[9];
    if (model < 0 || model >= 28)
        return 0;
    for (k = 0; k < 3; k++)
        vpos[k] = *(const int32_t *)(v + 4 * k);
    angles_matrix(vm, *(const int16_t *)(v + 0xC), *(const int16_t *)(v + 0xE), *(const int16_t *)(v + 0x10));
    if (set == 1) {
        int shapes = *(const int32_t *)(TYPE_BOX + (size_t)(model / 2) * 0x70 + 0x6C);
        pc[0].model = SHAPES[FIRST_SHAPE[model] + (shapes >= 6 ? colour : 0)];
    } else
        pc[0].model = *(const uint8_t *const *)(v + 0x18);
    if (!pc[0].model)
        return 0;
    pc[0].state = v[0x13];
    pc[0].measure = 1;
    memcpy(pc[0].pos, vpos, sizeof vpos);
    memcpy(pc[0].m, vm, sizeof vm);
    n = 1;
    count = PART_COUNT[model];
    records = MODEL_PARTS + (size_t)model * 0x348;
    for (i = 0; i < count && i < 15; i++) {
        const uint8_t *rec = records + i * 0x38, *src = set == 1 ? rec : v + 0x38 + i * 0x20;
        int kind = *(const uint16_t *)(rec + 0x32), flags = rec[0x36];
        struct piece *p = pc + n;
        double rel[3], own[9];
        if (!(kind <= 0x81 || kind == 0x83 || (kind == 0xFF && !wreck)))
            continue;
        if (set == 1)
            p->model = SHAPES[*(const int32_t *)(rec + 0x18) + (flags & 0x40 ? driver : flags & 0x80 ? colour : 0)];
        else
            p->model = *(const uint8_t *const *)(src + 0x18);
        if (!p->model)
            continue;
        p->state = src[0x13];
        p->measure = kind < 0x80;
        for (k = 0; k < 3; k++)
            rel[k] = *(const int32_t *)(src + 4 * k);
        for (k = 0; k < 3; k++)
            p->pos[k] = vpos[k] + vm[3 * k] * rel[0] + vm[3 * k + 1] * rel[1] + vm[3 * k + 2] * rel[2];
        angles_matrix(own, *(const int16_t *)(src + 0xC), *(const int16_t *)(src + 0xE), *(const int16_t *)(src + 0x10));
        matrix_times(p->m, vm, own);
        n++;
    }
    return n;
}

/* The version object_draw would take at a depth (units): the first whose limit (16.16) reaches it,
 * or past them all the last */
static const int32_t *version_at(const uint8_t *model, double depth)
{
    const int32_t *entry = (const int32_t *)(model + 0x20);
    int k;
    if (entry[0] == -1)
        return NULL;
    for (k = 0; k < 16; k++)
        if (entry[2 * k + 2] == -1 || entry[2 * k] / 65536.0 >= depth)
            return (const int32_t *)((const uint8_t *)(entry + 2 * k) + entry[2 * k + 1]);
    return NULL;
}

static void walk_piece(struct caster *cs, const struct piece *p)
{
    const int32_t *block = version_at(p->model, cs->depth);
    if (!block || block[0] <= 0 || block[0] > MAX_VERTICES) {
        cs->n_bad++;
        return;
    }
    memcpy(cs->pos, p->pos, sizeof cs->pos);
    memcpy(cs->m, p->m, sizeof cs->m);
    cs->measure = p->measure;
    cs->drape_count = 0;
    if (!walk(cs, block + 3, block[0], p->state))
        cs->n_bad++;
}

/* The soft edge: per texel, the share of the texels round it (a tent SOFT texels each way) that
 * something covers, and the farthest from the sun of their depths; the map's bounds grow to hold it */
struct soften_scratch {
    float row_least[VSIDE * VSIDE];
    uint16_t row_sum[VSIDE * VSIDE];
};
static struct soften_scratch soften_scratch[MAX_VEHICLES];

static void soften(struct vmap *vm, struct soften_scratch *scratch)
{
    float *row_least = scratch->row_least;
    uint16_t *row_sum = scratch->row_sum;
    const int e = SOFT + 1, total = e * e * e * e;
    int i0 = vm->i0 - e, i1 = vm->i1 + e, j0 = vm->j0 - e, j1 = vm->j1 + e, i, j, k;
    if (i0 < 0) i0 = 0;
    if (j0 < 0) j0 = 0;
    if (i1 > VSIDE - 1) i1 = VSIDE - 1;
    if (j1 > VSIDE - 1) j1 = VSIDE - 1;
    for (j = vm->j0; j <= vm->j1; j++)
        for (i = i0; i <= i1; i++) {
            int sum = 0;
            float least = 1e30f;
            for (k = -SOFT; k <= SOFT; k++) {
                int ii = i + k;
                float d;
                if (ii < 0 || ii >= VSIDE)
                    continue;
                d = vm->depth[j * VSIDE + ii];
                if (d != EMPTY) {
                    sum += e - (k < 0 ? -k : k);
                    if (d < least)
                        least = d;
                }
            }
            row_sum[j * VSIDE + i] = (uint16_t)sum;
            row_least[j * VSIDE + i] = least;
        }
    for (j = j0; j <= j1; j++)
        for (i = i0; i <= i1; i++) {
            int sum = 0;
            float least = 1e30f;
            for (k = -SOFT; k <= SOFT; k++) {
                int jj = j + k;
                if (jj < vm->j0 || jj > vm->j1)
                    continue;
                sum += row_sum[jj * VSIDE + i] * (e - (k < 0 ? -k : k));
                if (row_least[jj * VSIDE + i] < least)
                    least = row_least[jj * VSIDE + i];
            }
            vm->cover[j * VSIDE + i] = (uint8_t)((sum * 255 + total / 2) / total);
            vm->behind[j * VSIDE + i] = least;
        }
    vm->i0 = i0;
    vm->i1 = i1;
    vm->j0 = j0;
    vm->j1 = j1;
}

/* The share of the sun (0-1) a vehicle's map leaves at a point (its texels u, v and its depth towards
 * the sun, the bias added: vehicle_share works them out from a world point). Farther from the sun than
 * everything round it (the ground and whatever else is under a vehicle): the soft edge; else
 * (another vehicle alongside, or the vehicle itself) a 2 x 2 test of its depths */
static double vehicle_sample(const struct vmap *vm, double u, double v, double d)
{
    double fu, fv, lit = 0;
    int i, j, k;
    if (d >= vm->most)
        return 1;
    i = floor_int(u);
    j = floor_int(v);
    if (i < vm->i0 || j < vm->j0 || i >= vm->i1 || j >= vm->j1)
        return 1;
    fu = u - i;
    fv = v - j;
    k = j * VSIDE + i;
    if (d < vm->behind[k] && d < vm->behind[k + 1] && d < vm->behind[k + VSIDE] && d < vm->behind[k + VSIDE + 1]) {
        double c = (vm->cover[k] * (1 - fu) + vm->cover[k + 1] * fu) * (1 - fv)
                   + (vm->cover[k + VSIDE] * (1 - fu) + vm->cover[k + VSIDE + 1] * fu) * fv;
        return 1 - c * (1.0 / 255.0);
    }
    if (vm->depth[k] <= d) lit += (1 - fu) * (1 - fv);
    if (vm->depth[k + 1] <= d) lit += fu * (1 - fv);
    if (vm->depth[k + VSIDE] <= d) lit += (1 - fu) * fv;
    if (vm->depth[k + VSIDE + 1] <= d) lit += fu * fv;
    return lit;
}

static double vehicle_share(const struct vmap *vm, double x, double y, double z)
{
    return vehicle_sample(vm, (x * ux + z * uz - vm->u0) * vm->inv - 0.5, (x * vx + y * vy + z * vz - vm->v0) * vm->inv - 0.5,
                          x * dx + y * dy + z * dz + BIAS);
}

static void mark_box(double x0, double z0, double x1, double z1, int bit)
{
    int a0 = (int)floor(x0 / 512.0), a1 = (int)floor(x1 / 512.0), b0 = (int)floor(z0 / 512.0), b1 = (int)floor(z1 / 512.0), a, b;
    if (a0 < 0) a0 = 0;
    if (b0 < 0) b0 = 0;
    if (a1 > 255) a1 = 255;
    if (b1 > 255) b1 = 255;
    for (b = b0; b <= b1; b++)
        for (a = a0; a <= a1; a++) {
            int sq = b * 256 + a;
            if (!vmask[sq]) {
                if (n_marked < MAX_MARKED)
                    marked[n_marked++] = (uint16_t)sq;
                else
                    mask_full = 1;
            }
            vmask[sq] |= (uint8_t)bit;
        }
}

/* Its map seen from the sun (its extent first, so the map's texels can be small: VTEXEL units, or
 * more for a big vehicle), the soft edge, the contact shadow, and the map squares its shadow can reach */
static void cast_vehicle(int slot, double depth)
{
    struct vehicle_shadow *vs = vshadows + slot;
    struct vmap *vm = &vs->map;
    struct caster *cs = &vcasts[slot];
    struct piece pc[16];
    const uint8_t *v = VEHICLES + (size_t)slot * VEHICLE_SIZE;
    int n = vehicle_pieces(v, pc), k;
    double len, texel, extent, gy, gap, fade, reach, radius, hlen;
    vs->on = 0;
    if (n == 0)
        return;
    /* its level axes: the model's z (its length) on the level, and across it */
    cs->bx = pc[0].m[2];
    cs->bz = pc[0].m[8];
    len = sqrt(cs->bx * cs->bx + cs->bz * cs->bz);
    if (len < 0.2) {  /* nose up or down: its y instead */
        cs->bx = pc[0].m[1];
        cs->bz = pc[0].m[7];
        len = sqrt(cs->bx * cs->bx + cs->bz * cs->bz);
    }
    if (len < 1e-6)
        return;
    cs->bx /= len;
    cs->bz /= len;
    cs->ax = cs->bz;
    cs->az = -cs->bx;
    cs->ox = pc[0].pos[0];
    cs->oz = pc[0].pos[2];
    cs->lo_a = cs->lo_b = cs->top_y = 1e30;
    cs->hi_a = cs->hi_b = cs->low_y = -1e30;
    cs->vehicle = 1;
    cs->depth = depth;
    cs->n_polygons = cs->n_bad = cs->n_back = 0;
    /* the map round it: the type's collision box (vehicle_type_box, its 8 corners from the outside
     * model's .FT, in units from the vehicle's place), a quarter more and 64 units for the wheels
     * and parts; seen from the sun, a vehicle stays inside its sphere */
    {
        const int32_t *box = (const int32_t *)(TYPE_BOX + (size_t)(*(const int16_t *)(v + 0x26) / 2) * 0x70);
        double most = 0, cu, cv;
        for (k = 0; k < 8; k++) {
            double r = (double)box[3 * k] * box[3 * k] + (double)box[3 * k + 1] * box[3 * k + 1] + (double)box[3 * k + 2] * box[3 * k + 2];
            if (r > most)
                most = r;
        }
        extent = 2 * (sqrt(most) * 1.25 + 64);
        if (extent > 4000)
            return;
        cu = pc[0].pos[0] * ux + pc[0].pos[2] * uz;
        cv = pc[0].pos[0] * vx + pc[0].pos[1] * vy + pc[0].pos[2] * vz;
        texel = extent / (VSIDE - 2 * (SOFT + 3));
        if (texel < VTEXEL)
            texel = VTEXEL;
        if (texel < depth / 600.0)  /* a far one coarser: VTEXEL units 3,600 away, 10 at 6,000 */
            texel = depth / 600.0;
        vm->texel = texel;
        vm->inv = 1.0 / texel;
        vm->u0 = cu - VSIDE * 0.5 * texel;
        vm->v0 = cv - VSIDE * 0.5 * texel;
    }
    for (k = 0; k < VSIDE * VSIDE; k++)
        vm->depth[k] = EMPTY;
    vm->most = EMPTY;
    vm->i0 = vm->j0 = VSIDE;
    vm->i1 = vm->j1 = -1;
    cs->target = vm;
    cs->pass = 1;
    for (k = 0; k < n; k++)
        walk_piece(cs, pc + k);
    if (vm->i1 < vm->i0 || cs->hi_a < cs->lo_a)
        return;
    soften(vm, &soften_scratch[slot]);
    /* the contact shadow: the footprint of its body and wheels, fading as it rises */
    vs->ax = cs->ax;
    vs->az = cs->az;
    vs->bx = cs->bx;
    vs->bz = cs->bz;
    vs->cx = cs->ox + (cs->lo_a + cs->hi_a) * 0.5 * cs->ax + (cs->lo_b + cs->hi_b) * 0.5 * cs->bx;
    vs->cz = cs->oz + (cs->lo_a + cs->hi_a) * 0.5 * cs->az + (cs->lo_b + cs->hi_b) * 0.5 * cs->bz;
    vs->ha = (cs->hi_a - cs->lo_a) * 0.5;
    vs->hb = (cs->hi_b - cs->lo_b) * 0.5;
    if (vs->ha < 16) vs->ha = 16;
    if (vs->hb < 16) vs->hb = 16;
    gy = ground_y(vs->cx, vs->cz);
    gap = gy - cs->low_y;  /* y down: its lowest point's height over the ground */
    fade = gap <= 0 ? 1 : gap >= CONTACT_HEIGHT ? 0 : (1 - gap / CONTACT_HEIGHT) * (1 - gap / CONTACT_HEIGHT);
    vs->contact = CONTACT * fade;
    /* the squares: along the ground away from the sun, as far as its top's shadow falls on level
     * ground, and half as far again for slopes falling away */
    radius = sqrt(vs->ha * vs->ha + vs->hb * vs->hb) + (SOFT + 2) * texel + 64;
    hlen = sqrt(dx * dx + dz * dz);
    reach = hlen < 1e-6 ? 0 : (gy - cs->top_y) * hlen / sine_e * 1.5 + 128;
    if (reach < 0) reach = 0;
    if (reach > MAX_REACH) reach = MAX_REACH;
    vs->radius = radius;
    vs->reach = reach;
    vs->step_x = hlen < 1e-6 ? 0 : -dx / hlen;
    vs->step_z = hlen < 1e-6 ? 0 : -dz / hlen;
    vs->on = 1;
}

/* Its squares: along the ground away from the sun, as far as its top's shadow falls on level
 * ground, and half as far again for slopes falling away (on the game's thread: the marks are shared) */
static void mark_vehicle(int slot)
{
    const struct vehicle_shadow *vs = vshadows + slot;
    double t;
    for (t = 0;; t += 256) {
        double px, pz;
        if (t > vs->reach)
            t = vs->reach;
        px = vs->cx + vs->step_x * t;
        pz = vs->cz + vs->step_z * t;
        mark_box(px - vs->radius, pz - vs->radius, px + vs->radius, pz + vs->radius, 1 << slot);
        if (t >= vs->reach)
            break;
    }
}

/* The pool's band: one vehicle's map (cast_vehicle touches only its own caster, map and scratch) */
struct cast_job {
    int slot[MAX_VEHICLES];
    double depth[MAX_VEHICLES];
};

static void __cdecl cast_band(void *ctx, int band, int bands)
{
    const struct cast_job *j = (const struct cast_job *)ctx;
    (void)bands;
    cast_vehicle(j->slot[band], j->depth[band]);
}

/* The transform nodes of a vehicle and its parts (each record's +0x1C, an offset into node_array's
 * data, 0x6C bytes a node), so a corner being lit can be known as one of its own */
static void own(const uint8_t *v, int slot)
{
    int i;
    for (i = -1; i < 15; i++) {
        uint32_t off = *(const uint32_t *)((i < 0 ? v : v + 0x38 + i * 0x20) + 0x1C), idx;
        if (!off || off % NODE_SIZE)
            continue;
        idx = off / NODE_SIZE;
        if (idx >= MAX_OWNERS || n_owned >= MAX_VEHICLES * 16)
            continue;
        owner[idx] = (uint8_t)(slot + 1);
        owned[n_owned++] = (uint16_t)idx;
    }
}

/* The vehicle whose node a matrix is (the sun's handler's: a node's +0x20), or -1 */
static int owner_of(const int32_t *matrix)
{
    const uint8_t *nodes = NODES;
    uint32_t off = (uint32_t)((const uint8_t *)matrix - 0x20 - nodes), idx;
    if (!nodes || off % NODE_SIZE)
        return -1;
    idx = off / NODE_SIZE;
    return idx < MAX_OWNERS ? (int)owner[idx] - 1 : -1;
}

/* Each view: every vehicle in the game's draw radius (render_in_object_radius's, so none casts
 * that isn't drawn) cast afresh. In split screen each view casts its own (the views draw at
 * different times, the vehicles' blends between ticks with them: interp.c). The maps are started
 * on the pool's workers before the ground walk (brr_shadow_cast_early, from distance.c), so they
 * are made while the game's thread walks the ground and draws the far passes, and joined here,
 * in the ground's pass; or started here if they weren't. */
static struct cast_job cast_now;  /* the maps being made: their bands read it until joined */
static int cast_started;

static void cast_start(const double *camera)
{
    int slot, k, count = 0;
    double radius = DRAW_RADIUS > 0 ? DRAW_RADIUS : 12000.0;
    for (slot = 0; slot < MAX_VEHICLES; slot++) {
        const uint8_t *v = VEHICLES + (size_t)slot * VEHICLE_SIZE;
        double ex = *(const int32_t *)(v + 0) - camera[0], ez = *(const int32_t *)(v + 8) - camera[2];
        struct caster *cs = &vcasts[slot];
        vshadows[slot].on = 0;
        if (*(const int16_t *)(v + 0x26) < 0 || ex * ex + ez * ez > radius * radius)
            continue;
        cs->vert = vehicle_vert[slot];
        cs->proj = vehicle_proj[slot];
        cs->drape = NULL;
        for (k = 0; k < 18; k++)
            cs->ops[k] = MODEL_OPS[k];
        cast_now.slot[count] = slot;
        cast_now.depth[count] = sqrt(ex * ex + ez * ez);
        count++;
    }
    if (count)  /* each vehicle's map on a thread of the pool, all at once */
        brr_threads_begin(count, cast_band, &cast_now);
    cast_started = 1;
}

/* distance.c, render_view's ground walk about to start (the scenery and the vehicles gathered,
 * the camera set): this view's vehicles' maps started on the pool */
void brr_shadow_cast_early(void)
{
    double camera[3];
    int r;
    if (!brr_shadow_active || !brr_light_on || !vehicles_on || cast_started)
        return;
    for (r = 0; r < 3; r++)
        camera[r] = CAMERA_POSITION[r];
    cast_start(camera);
}

static void vehicles_view(void)
{
    int slot, k;
    int64_t t0 = brr_qpc();
    if (!cast_started)
        cast_start(cam);
    brr_threads_join();
    cast_started = 0;
    if (mask_full)
        memset(vmask, 0, sizeof vmask);
    else
        for (k = 0; k < n_marked; k++)
            vmask[marked[k]] = 0;
    n_marked = mask_full = 0;
    for (k = 0; k < n_owned; k++)
        owner[owned[k]] = 0;
    n_owned = n_vshadows = 0;
    all_bits = 0;
    for (slot = 0; slot < MAX_VEHICLES; slot++)
        if (vshadows[slot].on) {
            const struct caster *cs = &vcasts[slot];
            n_vshadows++;
            all_bits |= 1u << slot;
            own(VEHICLES + (size_t)slot * VEHICLE_SIZE, slot);
            mark_vehicle(slot);
            n_vehicle_polygons += cs->n_polygons;
            n_vehicle_back += cs->n_back;
            n_vehicle_bad += cs->n_bad;
        }
    n_vehicles_cast += (uint32_t)n_vshadows;
    n_vehicle_views++;
    vehicle_time += brr_qpc() - t0;
}

/* light.c, at the start of each race view (after the ground's map is ready): the maps for this
 * course, made on a thread of their own the first time (the race doesn't wait: about a second on
 * Italy, so the scenery's shadows come in during the countdown), and no camera yet. Whether the
 * vehicles cast ours is known now, before render_view adds them and their hexagons to the list */
void brr_shadow_view_begin(void)
{
    uint32_t key;
    brr_shadow_on = 0;
    view_ready = 0;
    if (cast_started) {  /* maps started for a view that never reached its ground pass */
        brr_threads_join();
        cast_started = 0;
    }
    vehicles_on = 0;
    brr_vehicle_shadows_now = 0;
    if (!brr_shadow_active)
        return;
    key = course_key();
    if (key != built_key) {
        if (worker) {  /* a build still going (a race left within a second): let it finish first */
            WaitForSingleObject(worker, INFINITE);
            CloseHandle(worker);
            worker = NULL;
        }
        InterlockedExchange(&ready, 0);
        built_key = key;
        sun_axes();
        if (cfg.scenery_shadows) {
            DWORD id;
            worker = CreateThread(NULL, 0, build_thread, NULL, 0, &id);  /* 9x needs somewhere for the ID */
            if (!worker)
                build_thread(NULL);
        } else
            free_maps();
    } else if (worker && ready) {
        CloseHandle(worker);
        worker = NULL;
    }
    vehicles_on = cfg.vehicle_shadows && sine_e >= 0.05;
    brr_vehicle_shadows_now = vehicles_on;
    LIGHTS_NEED_CENTRE = 1;  /* flat-lit faces' centres for the sun's handler (light.c) */
}

/* fog.c, the ground's pass, each view: the camera (as snap.c and fog.c's world_triangle take it)
 * and the projection; the vehicles' shadows */
void brr_shadow_view(double sx, double sy, double cx, double cy)
{
    int r, c;
    if (!brr_shadow_active || !brr_light_on)
        return;
    course_ok = ready && tiles;
    if (course_ok)
        knocked_down();
    if (!course_ok && !vehicles_on)
        return;
    for (r = 0; r < 3; r++) {
        double length = sqrt((double)CAMERA_MATRIX[3 * r] * CAMERA_MATRIX[3 * r]
                             + (double)CAMERA_MATRIX[3 * r + 1] * CAMERA_MATRIX[3 * r + 1]
                             + (double)CAMERA_MATRIX[3 * r + 2] * CAMERA_MATRIX[3 * r + 2]);
        if (length <= 0)
            return;
        for (c = 0; c < 3; c++)
            axis[r][c] = CAMERA_MATRIX[3 * r + c] / length;
        cam[r] = CAMERA_POSITION[r];
    }
    if (sx <= 0 || sy <= 0)
        return;
    scale_x = sx;
    scale_y = sy;
    centre_x = cx;
    centre_y = cy;
    inv_scale_y = 1.0 / sy;
    base_x = axis[2][0] - cx / sx * axis[0][0];
    base_y = axis[2][1] - cx / sx * axis[0][1];
    base_z = axis[2][2] - cx / sx * axis[0][2];
    step_x_ = axis[0][0] / sx;
    step_y_ = axis[0][1] / sx;
    step_z_ = axis[0][2] / sx;
    {
        double flat = brr_ground_fill + (1 - brr_ground_fill) * (sine_e > 0.05 ? sine_e : 0.05);
        double least = brr_light_least(), hidden = brr_ground_fill / flat;
        floor_light = round_int((hidden > least ? hidden : least) * 128.0);
    }
    if (vehicles_on)
        vehicles_view();
    view_ready = 1;
    brr_shadow_on = 1;
}

/* sky.c, the sun's glow: towards the course's sun, in the world (y down), as sun_axes has it */
void brr_sun_direction(double *d)
{
    double pitch = SUN_PITCH * 3.14159265358979 / 32768.0, yaw = SUN_YAW * 3.14159265358979 / 32768.0;
    d[0] = -cos(pitch) * sin(yaw);
    d[1] = -sin(pitch);
    d[2] = -cos(pitch) * cos(yaw);
}

/* render.c, the race's start veil: whether the scenery's shadows are made, or none are coming */
int brr_shadow_ready(void)
{
    return !brr_shadow_active || !cfg.scenery_shadows || ready;
}

/* fog.c: this view's receivers (ramps, decks, platforms), or none */
int brr_rx_faces(const struct brr_rx **faces)
{
    *faces = rx_faces;
    return course_ok && rx_faces ? rx_count : 0;
}

/* fog.c: whether map square z x 256 + x has the scenery's or a vehicle's shadows */
int brr_shadow_square(int square)
{
    square &= 0xFFFF;
    return (course_ok && ground_map[square] != NULL) || vmask[square];
}

/* The contact shadows' edge: a rounded square (|a|^4 + |b|^4 against the vehicle's half sizes),
 * full inside CONTACT_IN, nothing outside CONTACT_OUT, smooth between */
#define CONTACT_IN     0.13      /* 0.6 of the way out, ^4 */
#define CONTACT_OUT    1.46      /* 1.1 of the way out, ^4 */

/* fog.c, fill_poly: a ground polygon's row from x0 to x1 - 1, its light at out (x 128), its
 * depth plane w = wa x + wb row + wc (2^24 / z): each pixel's light towards the floor by the
 * share of the sun the ground's map and the vehicles' maps give at its place, and the floor itself
 * darkened under a vehicle by its contact shadow.
 * normal: NULL for the ground and what lies on it; a receiver's face (fill_receiver: a ramp, deck
 * or platform, above the ground) gives its unit normal, out on the side seen, and its pixels take
 * the scenery's shadow from the sun's map itself, at the place moved NORMAL_OFFSET units off the
 * face, as an object's corner does (brr_shadow_share). The ground's map is the shadow at the
 * ground's height: under a ramp or a bridge that's the shadow the ramp or the bridge casts, which
 * darkened all of a ramp but its foot (the director, 2026-12-19: "Australia's ramps seem to be
 * almost entirely in shadow apart from a strip across the front / bottom") */
void brr_shadow_span(uint8_t *out, int x0, int x1, int row, double wa, double wb, double wc, const float *normal)
{
    double w_row = wb * row + wc, fy = (row - centre_y) * inv_scale_y;
    double bx = base_x + fy * axis[1][0], sx = step_x_, bz = base_z + fy * axis[1][2], sz = step_z_;
    double by = base_y + fy * axis[1][1], sy = step_y_;
    int k = x0, lowest = floor_light, scenery = course_ok, na;
    int32_t gx, gy, gz;
    struct run {                 /* a vehicle's shadow along a run of pixels: start and step a pixel */
        const struct vmap *map;
        int cast, contact;
        double u, du, v, dv, d, dd, a, da, b, db, strength;
    } runs[MAX_VEHICLES];
    /* the place at pixel x, in 16-unit steps, 16.16; exact every SPAN_STEP pixels, straight between */
#define PLACE(x, ox, oy, oz) do { double w_ = wa * (x) + w_row, z_ = W_SCALE / (w_ > 1 ? w_ : 1); \
        ox = round_int((cam[0] + z_ * (bx + (x) * sx)) * 4096.0); oy = round_int((cam[1] + z_ * (by + (x) * sy)) * 4096.0); \
        oz = round_int((cam[2] + z_ * (bz + (x) * sz)) * 4096.0); } while (0)
    n_spans++;
    n_span_pixels += (uint32_t)(x1 - x0);
    PLACE(k, gx, gy, gz);
    while (k < x1) {
        int n = x1 - k < SPAN_STEP ? x1 - k : SPAN_STEP, i;
        int32_t ex, ey, ez, step_x, step_y, step_z;
        PLACE(k + n, ex, ey, ez);
        step_x = (ex - gx) / n;
        step_y = (ey - gy) / n;
        step_z = (ez - gz) / n;
        /* the vehicles whose shadows can be in this run: their map's texels, depth and contact
         * shadow at both ends (straight between, as the place), the run kept only where it can
         * meet the map's texels, isn't nearer the sun than all of it, or meets the footprint */
        na = 0;
        if (n_vshadows) {
            unsigned bits = vmask[((gz >> 21) & 255) * 256 + ((gx >> 21) & 255)] | vmask[((ez >> 21) & 255) * 256 + ((ex >> 21) & 255)];
            if ((unsigned)((gx >> 21) - (ex >> 21) + 1) > 2u || (unsigned)((gz >> 21) - (ez >> 21) + 1) > 2u)
                bits = all_bits;  /* far away, a run over squares between its ends */
            if (bits) {
                double ax_ = gx * (1.0 / 4096.0), ay_ = gy * (1.0 / 4096.0), az_ = gz * (1.0 / 4096.0);
                double bx_ = ex * (1.0 / 4096.0), by_ = ey * (1.0 / 4096.0), bz_ = ez * (1.0 / 4096.0), per = 1.0 / n;
                int b;
                for (b = 0; bits; b++, bits >>= 1) {
                    const struct vehicle_shadow *vs = vshadows + b;
                    const struct vmap *vm = &vs->map;
                    struct run *r = runs + na;
                    double u0, u1, v0, v1, d0, d1;
                    if (!(bits & 1))
                        continue;
                    u0 = (ax_ * ux + az_ * uz - vm->u0) * vm->inv - 0.5;
                    u1 = (bx_ * ux + bz_ * uz - vm->u0) * vm->inv - 0.5;
                    v0 = (ax_ * vx + ay_ * vy + az_ * vz - vm->v0) * vm->inv - 0.5;
                    v1 = (bx_ * vx + by_ * vy + bz_ * vz - vm->v0) * vm->inv - 0.5;
                    d0 = ax_ * dx + ay_ * dy + az_ * dz + BIAS;
                    d1 = bx_ * dx + by_ * dy + bz_ * dz + BIAS;
                    r->cast = !((u0 < vm->i0 && u1 < vm->i0) || (u0 >= vm->i1 && u1 >= vm->i1)
                                || (v0 < vm->j0 && v1 < vm->j0) || (v0 >= vm->j1 && v1 >= vm->j1)
                                || (d0 >= vm->most && d1 >= vm->most));
                    r->contact = 0;
                    if (vs->contact > 0) {
                        double a0 = ((ax_ - vs->cx) * vs->ax + (az_ - vs->cz) * vs->az) / vs->ha;
                        double a1 = ((bx_ - vs->cx) * vs->ax + (bz_ - vs->cz) * vs->az) / vs->ha;
                        double b0 = ((ax_ - vs->cx) * vs->bx + (az_ - vs->cz) * vs->bz) / vs->hb;
                        double b1 = ((bx_ - vs->cx) * vs->bx + (bz_ - vs->cz) * vs->bz) / vs->hb;
                        r->contact = !((a0 > 1.1 && a1 > 1.1) || (a0 < -1.1 && a1 < -1.1) || (b0 > 1.1 && b1 > 1.1) || (b0 < -1.1 && b1 < -1.1));
                        r->a = a0;
                        r->da = (a1 - a0) * per;
                        r->b = b0;
                        r->db = (b1 - b0) * per;
                        r->strength = vs->contact;
                    }
                    if (!r->cast && !r->contact)
                        continue;
                    r->map = vm;
                    r->u = u0;
                    r->du = (u1 - u0) * per;
                    r->v = v0;
                    r->dv = (v1 - v0) * per;
                    r->d = d0;
                    r->dd = (d1 - d0) * per;
                    na++;
                }
            }
        }
        if (!na && !(scenery && (normal || ground_map[((gz >> 21) & 255) * 256 + ((gx >> 21) & 255)]
                                 || ground_map[((ez >> 21) & 255) * 256 + ((ex >> 21) & 255)]))
            && ((gx ^ ex) | (gz ^ ez)) >> 21 == 0) {
            k += n;  /* in one square without the scenery's shadows, and no vehicle's near */
            out += n;
            gx = ex;
            gy = ey;
            gz = ez;
            continue;
        }
        for (i = 0; i < n; i++, k++, out++, gx += step_x, gy += step_y, gz += step_z) {
            int32_t ti = gx >> 16, tj = gz >> 16, s = 256, c = 256, o = *out;
            const uint8_t *t = scenery && !normal ? ground_map[((tj >> 5) & 255) * 256 + ((ti >> 5) & 255)] : NULL;
            int q;
            if (normal && scenery && o > lowest) {  /* a receiver: the sun's map at its own place */
                double share = share_at(gx * (1.0 / 4096.0) + normal[0] * NORMAL_OFFSET,
                                        gy * (1.0 / 4096.0) + normal[1] * NORMAL_OFFSET,
                                        gz * (1.0 / 4096.0) + normal[2] * NORMAL_OFFSET);
                s = round_int(256.0 * share);
            } else if (t && o > lowest) {
                t += (tj & 31) * GROUND_SIDE + (ti & 31);
                if (*(const uint16_t *)t != 0xFFFF || *(const uint16_t *)(t + GROUND_SIDE) != 0xFFFF) {
                    int32_t fx = (gx & 0xFFFF) >> 8, fz = (gz & 0xFFFF) >> 8;
                    int32_t top = t[0] * 256 + (t[1] - t[0]) * fx;
                    int32_t bottom = t[GROUND_SIDE] * 256 + (t[GROUND_SIDE + 1] - t[GROUND_SIDE]) * fx;
                    s = (top * 256 + (bottom - top) * fz) >> 16;  /* 0-255 */
                    s += s >> 7;                                  /* 0-256 */
                }
            }
            for (q = 0; q < na; q++) {
                const struct run *r = runs + q;
                if (r->cast && o > lowest && s > 0) {
                    int32_t v = round_int(256.0 * vehicle_sample(r->map, r->u + i * r->du, r->v + i * r->dv, r->d + i * r->dd));
                    if (v < s)
                        s = v;
                }
                if (r->contact) {
                    double ea = r->a + i * r->da, eb = r->b + i * r->db, e4;
                    ea *= ea;
                    eb *= eb;
                    e4 = ea * ea + eb * eb;
                    if (e4 < CONTACT_OUT) {
                        double f = e4 <= CONTACT_IN ? 1 : (CONTACT_OUT - e4) / (CONTACT_OUT - CONTACT_IN);
                        int32_t cc = round_int(256.0 * (1 - r->strength * f * f * (3 - 2 * f)));
                        if (cc < c)
                            c = cc;
                    }
                }
            }
            if (s < 256 || c < 256) {
                if (o <= lowest)
                    o = (o * c) >> 8;
                else
                    o = ((lowest * c) >> 8) + (((o - lowest) * s) >> 8);
                *out = (uint8_t)o;
            }
        }
        gx = ex;
        gy = ey;
        gz = ez;
    }
#undef PLACE
}

/* light.c, the sun's handler: the share of the sun (0-1) the scenery, the vehicles and the hills
 * leave at the corner or face being lit; matrix the object's (its world position at [-3], [-1]), n
 * its normal (world, into the surface, any length). A vehicle drawn in its cockpit set (the in-car
 * view) isn't shaded by its own map: its outside model, which casts, isn't the one drawn */
double brr_shadow_share(const int32_t *matrix, double nx, double ny, double nz)
{
    double v[3], w[3], s, h;
    int r, flat;
    if (!view_ready)
        return brr_sun_at(matrix[-3], matrix[-1]) / 256.0;
    v[0] = POLY_CENTRE[0];
    v[1] = POLY_CENTRE[1];
    v[2] = POLY_CENTRE[2];
    for (r = 0; r < 3; r++)
        w[r] = cam[r] + v[0] * axis[0][r] + v[1] * axis[1][r] + v[2] * axis[2][r];
    if (cfg.debug_light_check == 6) {  /* the corner against its object's place: within the model's size */
        double ex = w[0] - matrix[-3], ey = w[1] - matrix[-2], ez = w[2] - matrix[-1], e = sqrt(ex * ex + ey * ey + ez * ez);
        check_sum += e;
        if (e > check_most)
            check_most = e;
        check_far += e > 4096;
    }
    /* markings and the like (lying flat within ON_GROUND units of the ground, facing up: the normal
     * into the surface points down) are lit a face or a few corners at a time, too coarse for a
     * vehicle's small shadow: one corner under a car darkened a grid box's whole bar. They keep
     * the scenery's shadows, and the vehicles' fall on the ground round them */
    if (course_ok && rx_object(matrix[-3], matrix[-1]))  /* a ramp, deck or platform: its shadows per pixel (fog.c) */
        return brr_sun_at(round_int(w[0]), round_int(w[2])) / 256.0;
    flat = ny > 0.9 * sqrt(nx * nx + ny * ny + nz * nz) && ground_y(w[0], w[2]) - w[1] < ON_GROUND;
    /* off the surface: the normal points into it, 512 long through the Q15 matrix >> 16, so 256 */
    w[0] -= nx * (NORMAL_OFFSET / 256.0);
    w[1] -= ny * (NORMAL_OFFSET / 256.0);
    w[2] -= nz * (NORMAL_OFFSET / 256.0);
    n_tested++;
    s = course_ok ? share_at(w[0], w[1], w[2]) : 1;
    if (n_vshadows && s > 0 && !flat) {
        /* only the vehicles whose shadows can reach this map square (mark_vehicle), as on the ground */
        unsigned bits = vmask[(brr_floor_int(w[2] / 512.0) & 255) * 256 + (brr_floor_int(w[0] / 512.0) & 255)];
        int skip = owner_of(matrix), b;
        if (skip >= 0 && *(const int16_t *)(VEHICLES + (size_t)skip * VEHICLE_SIZE + 0x22) != 1)
            skip = -1;
        for (b = 0; bits; b++, bits >>= 1)
            if ((bits & 1) && vshadows[b].on && b != skip) {
                double t = vehicle_share(&vshadows[b].map, w[0], w[1], w[2]);
                if (t < s)
                    s = t;
            }
    }
    n_shaded += s < 1;
    h = under_hills(w[0], w[1], w[2]);
    if (h >= 0) {
        n_buried++;
        return s * h;
    }
    return s * brr_sun_at(round_int(w[0]), round_int(w[2])) / 256.0;
}

/* render.c's report, every so often */
void brr_shadow_report(void)
{
    DWORD now = GetTickCount();
    if (!brr_shadow_active || ((int32_t)(now - report_at) < 0 && !brr_report_forced))
        return;
    report_at = now + 10000;
    if (n_tested)
        brr_log("shadow: %lu corners and faces tested against the scenery's and the vehicles' shadows, %lu of them in one; "
                "%lu under the hills (tunnels)", (unsigned long)n_tested, (unsigned long)n_shaded, (unsigned long)n_buried);
    if (n_spans)
        brr_log("shadow: the ground's rows tested: %lu, %lu pixels", (unsigned long)n_spans, (unsigned long)n_span_pixels);
    if (brr_light_markings)
        brr_log("shadow: %lu faces of flat markings drawn in full sun and lit as the ground", (unsigned long)brr_light_markings);
    brr_light_markings = 0;
    if (n_vehicle_views)
        brr_log("shadow: the vehicles' shadows: %lu views, %.1f vehicles cast a view, %lu polygons a view, %lu of them "
                "turned from the sun (%lu models not read), %.2f ms a view", (unsigned long)n_vehicle_views,
                (double)n_vehicles_cast / n_vehicle_views, (unsigned long)(n_vehicle_polygons / n_vehicle_views),
                (unsigned long)(n_vehicle_back / n_vehicle_views),
                (unsigned long)n_vehicle_bad, (double)vehicle_time * 1000.0 / brr_qpc_freq() / n_vehicle_views);
    if (n_downed || n_stood)
        brr_log("shadow: %lu objects knocked down took their shadows with them, %lu stood up again; %lu objects cast "
                "again, %lu ground squares worked out again (%lu points lit again, %lu shaded again), %.2f ms each",
                (unsigned long)n_downed, (unsigned long)n_stood, (unsigned long)n_recast, (unsigned long)n_resquared,
                (unsigned long)n_relit, (unsigned long)n_reshaded,
                (double)downed_time * 1000.0 / brr_qpc_freq() / (n_downed + n_stood));
    n_downed = n_stood = n_recast = n_resquared = n_relit = n_reshaded = 0;
    downed_time = 0;
    n_spans = n_span_pixels = 0;
    n_vehicle_views = n_vehicles_cast = n_vehicle_polygons = n_vehicle_bad = n_vehicle_back = 0;
    vehicle_time = 0;
    if (n_tested && cfg.debug_light_check == 6)
        brr_log("shadow: [debug] light_check=6: corners from their object's place: %.0f units on average, at most %.0f; "
                "%lu over 4096", check_sum / n_tested, check_most, (unsigned long)check_far);
    n_tested = n_shaded = n_buried = check_far = 0;
    check_sum = check_most = 0;
}
