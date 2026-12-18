/* Scenery shadows: every placed object casts a shadow from the course's own sun, onto the ground
 * pixel by pixel and onto every object corner by corner ([display] ground_shadows, the launcher's
 * "Sun shadows", with sun lighting; [display] scenery_shadows=0, hidden, leaves only the hills';
 * the Modern renderer; docs/LIGHTING.md sections 4.3 and 11).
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
 * from shading itself (the shadow-mapping standard, "normal offset"). */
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
    double sx = floor(x / 512.0), sz = floor(z / 512.0), fx = x - sx * 512.0, fz = z - sz * 512.0;
    int cx = (int)sx, cz = (int)sz;
    double h00 = height_at(cx, cz), h10 = height_at(cx + 1, cz), h01 = height_at(cx, cz + 1), h11 = height_at(cx + 1, cz + 1);
    if (fz < fx)
        return h10 + ((h00 - h10) * (512.0 - fx) + (h11 - h10) * fz) / 512.0;
    return h01 + ((h00 - h01) * (512.0 - fz) + (h11 - h01) * fx) / 512.0;
}

/* ---- the sun's map ---- */

static void free_maps(void)
{
    int i;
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
static void put(int i, int j, float d)
{
    struct sun_tile *t;
    int k;
    if (i < 0 || j < 0 || i >= tiles_u * TILE || j >= tiles_v * TILE)
        return;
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

/* A point in the map's texels (texel centres at whole numbers) and depth */
struct sp { double u, v, d; };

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

static struct sp to_sun(double x, double y, double z)
{
    struct sp p;
    p.u = x * tu_x + z * tu_z + tu_0;
    p.v = x * tv_x + y * tv_y + z * tv_z + tv_0;
    p.d = x * dx + y * dy + z * dz;
    return p;
}

static void line(struct sp a, struct sp b)
{
    double du = b.u - a.u, dv = b.v - a.v, n = fabs(du) > fabs(dv) ? fabs(du) : fabs(dv);
    int steps = (int)ceil(n), k;
    if (steps < 1)
        steps = 1;
    if (steps > 4096)
        return;
    for (k = 0; k <= steps; k++) {
        double t = (double)k / steps;
        put(round_int(a.u + du * t), round_int(a.v + dv * t), (float)(a.d + (b.d - a.d) * t));
    }
}

static void triangle(struct sp a, struct sp b, struct sp c)
{
    double area = (b.u - a.u) * (c.v - a.v) - (c.u - a.u) * (b.v - a.v);
    int i0, i1, j0, j1, i, j;
    line(a, b);
    line(b, c);
    line(c, a);
    if (fabs(area) < 1e-6)
        return;
    i0 = (int)ceil(a.u < b.u ? (a.u < c.u ? a.u : c.u) : (b.u < c.u ? b.u : c.u));
    i1 = (int)floor(a.u > b.u ? (a.u > c.u ? a.u : c.u) : (b.u > c.u ? b.u : c.u));
    j0 = (int)ceil(a.v < b.v ? (a.v < c.v ? a.v : c.v) : (b.v < c.v ? b.v : c.v));
    j1 = (int)floor(a.v > b.v ? (a.v > c.v ? a.v : c.v) : (b.v > c.v ? b.v : c.v));
    if ((double)(i1 - i0) * (j1 - j0) > 4.0e6)
        return;
    for (j = j0; j <= j1; j++)
        for (i = i0; i <= i1; i++) {
            double w0 = ((b.u - i) * (c.v - j) - (c.u - i) * (b.v - j)) / area;
            double w1 = ((c.u - i) * (a.v - j) - (a.u - i) * (c.v - j)) / area;
            double w2 = 1.0 - w0 - w1;
            if (w0 >= 0 && w1 >= 0 && w2 >= 0)
                put(i, j, (float)(w0 * a.d + w1 * b.d + w2 * c.d));
        }
}

/* A sprite: an ellipse hw by hh units, facing the sun, at depth c.d */
static void ellipse(struct sp c, double hw, double hh)
{
    double ru = hw / TEXEL, rv = hh / TEXEL;
    int i, j;
    if (ru <= 0 || rv <= 0 || ru > 256 || rv > 256)
        return;
    for (j = (int)ceil(c.v - rv); j <= (int)floor(c.v + rv); j++)
        for (i = (int)ceil(c.u - ru); i <= (int)floor(c.u + ru); i++) {
            double a = (i - c.u) / ru, b = (j - c.v) / rv;
            if (a * a + b * b <= 1.0)
                put(i, j, (float)c.d);
        }
    put(round_int(c.u), round_int(c.v), (float)c.d);
}

/* ---- the objects ---- */

static double vert[MAX_VERTICES][3];  /* the object's vertices in the world */
static double drape[MAX_VERTICES];    /* a ground-following object's points' heights (model units) */
static int drape_count;
static double m[9], pos[3];           /* the object's matrix (rotation_matrix's rows) and position */
static uint32_t ops[18];
static uint32_t n_objects, n_polygons, n_sprites, n_flat, n_bad, n_skipped;
static int pass;                      /* 0: the bounds, 1: drawing */
static double bound_u0, bound_u1, bound_v0, bound_v1;

static int op_of(uint32_t h)
{
    int k;
    for (k = 0; k < 18; k++)
        if (ops[k] == h)
            return k;
    return -1;
}

static void bound(double x, double y, double z)
{
    double u = x * ux + z * uz, v = x * vx + y * vy + z * vz;
    if (u < bound_u0) bound_u0 = u;
    if (u > bound_u1) bound_u1 = u;
    if (v < bound_v0) bound_v0 = v;
    if (v > bound_v1) bound_v1 = v;
}

/* A polygon of the program (n corners, as vertex records' offsets) */
static void polygon(const int32_t *corners, int n)
{
    struct sp p[16];
    int i, low = 1;
    if (n < 2 || n > 16)
        return;
    for (i = 0; i < n; i++) {
        uint32_t k = (uint32_t)corners[i] >> 6;
        if (k >= MAX_VERTICES)
            return;
        if (ground_y(vert[k][0], vert[k][2]) - vert[k][1] >= ON_GROUND)
            low = 0;
    }
    if (low) {
        n_flat++;
        return;
    }
    n_polygons++;
    for (i = 0; i < n; i++) {
        const double *v = vert[(uint32_t)corners[i] >> 6];
        if (pass == 0)
            bound(v[0], v[1], v[2]);
        else
            p[i] = to_sun(v[0], v[1], v[2]);
    }
    if (pass == 0)
        return;
    if (n == 2)
        line(p[0], p[1]);
    for (i = 1; i + 1 < n; i++)
        triangle(p[0], p[i], p[i + 1]);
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
static int walk(const int32_t *op, int count, int state)
{
    const int32_t *stack[MAX_CALLS];
    int sp = 0, steps, first_points = 1;
    for (steps = 0; steps < MAX_STEPS; steps++) {
        int k = op_of((uint32_t)op[0]);
        switch (k) {
        case 0:
            if (sp == 0)
                return 1;
            op = stack[--sp];
            break;
        case 1: {
            int first = op[1], n = op[2], i;
            const int32_t *p = op + 3;
            for (i = 0; i < n; i++, p += 3) {
                int v = first + i;
                double px = p[0] * 0.5, py = p[1] * 0.5, pz = p[2] * 0.5;
                if (v < 0 || v >= MAX_VERTICES || v >= count)
                    continue;
                if (first_points && first == 0 && i < drape_count)
                    py = drape[i] * 0.5;
                vert[v][0] = pos[0] + m[0] * px + m[1] * py + m[2] * pz;
                vert[v][1] = pos[1] + m[3] * px + m[4] * py + m[5] * pz;
                vert[v][2] = pos[2] + m[6] * px + m[7] * py + m[8] * pz;
            }
            first_points = 0;
            op += 3 + 3 * n;
            break;
        }
        case 2: case 14:
            polygon(op + 4, op[1]);
            op += 4 + op[1];
            break;
        case 3:
            op += 2 + op[1];
            break;
        case 4: case 6:
            polygon(op + 3, op[1]);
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
            if (v < MAX_VERTICES) {
                n_sprites++;
                if (pass == 0)
                    bound(vert[v][0], vert[v][1], vert[v][2]);
                else
                    ellipse(to_sun(vert[v][0], vert[v][1], vert[v][2]), op[2], op[3]);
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

static void cast(const uint8_t *obj)
{
    const uint8_t *model = *(const uint8_t *const *)(obj + 0x18);
    int c = *(const int16_t *)(obj + 0x22), state = obj[0x13];
    const int32_t *block, *tpl;
    const char *name;
    double p, y, r, sp_, cp, sy_, cy, sr, cr;
    if (c == 10 || c == 11 || c == 14 || c == 15 || !model)
        return;
    name = brr_model_name(model);
    if (name[0] == 'C' && name[1] == 'L' && name[2] == 'O' && name[3] == 'U' && name[4] == 'D') {
        n_skipped++;  /* the clouds: flat cut-outs hung in the sky */
        return;
    }
    block = version(model, 0);
    if (!block || block[0] <= 0 || block[0] > MAX_VERTICES) {
        n_bad++;
        return;
    }
    pos[0] = *(const int32_t *)(obj + 0);
    pos[1] = *(const int32_t *)(obj + 4);
    pos[2] = *(const int32_t *)(obj + 8);
    p = ((uint16_t)*(const int16_t *)(obj + 0xC) >> 6) * (3.14159265358979 / 512.0);
    y = ((uint16_t)*(const int16_t *)(obj + 0xE) >> 6) * (3.14159265358979 / 512.0);
    r = ((uint16_t)*(const int16_t *)(obj + 0x10) >> 6) * (3.14159265358979 / 512.0);
    sp_ = sin(p); cp = cos(p); sy_ = sin(y); cy = cos(y); sr = sin(r); cr = cos(r);
    m[0] = cy * cr + sp_ * sy_ * sr; m[1] = cy * sr - sp_ * sy_ * cr; m[2] = cp * sy_;
    m[3] = -cp * sr;                 m[4] = cp * cr;                  m[5] = sp_;
    m[6] = sp_ * cy * sr - sy_ * cr; m[7] = -(sp_ * cy * cr + sy_ * sr); m[8] = cp * cy;
    drape_count = 0;
    if (ground_class(c) && (tpl = version(model, 1)) != NULL && op_of((uint32_t)tpl[3]) == 1 && tpl[4] == 0) {
        int n = tpl[5], i;
        const int32_t *q = tpl + 6;
        for (i = 0; i < n && i < MAX_VERTICES; i++, q += 3) {
            double tx = (q[0] >> 1), tz = (q[2] >> 1);
            double wx = pos[0] + tx * cy + tz * sy_, wz = pos[2] - tx * sy_ + tz * cy;
            drape[i] = (ground_y(wx, wz) + (q[1] >> 1) - pos[1]) * 2.0;
        }
        drape_count = i;
    }
    if (pass == 1)
        n_objects++;
    if (!walk(block + 3, block[0], state))
        n_bad++;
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
    struct sp p = to_sun(x, y, z);
    int i = floor_int(p.u), j = floor_int(p.v), a, b;
    double fu = p.u - i, fv = p.v - j, lit = 0, d = p.d + BIAS;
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

/* The ground's map for the squares in a band of rows (on any of the pool's threads) */
static void __cdecl ground_band(void *ctx, int band, int bands)
{
    int z0 = 256 * band / bands, z1 = 256 * (band + 1) / bands, sx, sz;
    uint8_t buffer[GROUND_POINTS];
    (void)ctx;
    for (sz = z0; sz < z1; sz++)
        for (sx = 0; sx < 256; sx++) {
            struct sp c[4];
            double lo_u = 1e30, hi_u = -1e30, lo_v = 1e30, hi_v = -1e30, low_d = 1e30;
            double h00 = height_at(sx, sz), h10 = height_at(sx + 1, sz), h01 = height_at(sx, sz + 1), h11 = height_at(sx + 1, sz + 1);
            int k, i, j, shaded = 0;
            for (k = 0; k < 4; k++) {
                int cx = sx + (k & 1), cz = sz + (k >> 1);
                c[k] = to_sun(cx * 512.0, height_at(cx, cz) - LIFT_GROUND, cz * 512.0);
                if (c[k].u < lo_u) lo_u = c[k].u;
                if (c[k].u > hi_u) hi_u = c[k].u;
                if (c[k].v < lo_v) lo_v = c[k].v;
                if (c[k].v > hi_v) hi_v = c[k].v;
                if (c[k].d < low_d) low_d = c[k].d;
            }
            if (!reaches(lo_u - 1, hi_u + 1, lo_v - 1, hi_v + 1, low_d))
                continue;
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
            if (shaded) {
                uint8_t *t = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, GROUND_POINTS);
                if (t) {
                    memcpy(t, buffer, GROUND_POINTS);
                    ground_map[sz * 256 + sx] = t;
                    InterlockedIncrement((volatile LONG *)&n_shaded_squares);
                }
            }
        }
}

static void build(void)
{
    uint8_t *objects = OBJECTS;
    int count = OBJECT_COUNT, i, k;
    int64_t t0 = brr_qpc(), t1, t2;
    size_t bytes;
    free_maps();
    built = 1;
    for (k = 0; k < 18; k++)
        ops[k] = MODEL_OPS[k];
    sun_axes();
    if (!objects || count <= 0 || sine_e < 0.05)
        return;
    n_objects = n_polygons = n_sprites = n_flat = n_bad = n_skipped = 0;
    bound_u0 = bound_v0 = 1e30;
    bound_u1 = bound_v1 = -1e30;
    pass = 0;
    for (i = 0; i < count; i++)
        cast(objects + (size_t)i * OBJECT_SIZE);
    if (bound_u1 < bound_u0)
        return;
    u_origin = bound_u0 - 2 * TEXEL;
    v_origin = bound_v0 - 2 * TEXEL;
    map_axes();
    tiles_u = (int)((bound_u1 - u_origin) / (TEXEL * TILE)) + 2;
    tiles_v = (int)((bound_v1 - v_origin) / (TEXEL * TILE)) + 2;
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
    n_objects = n_polygons = n_sprites = n_flat = n_bad = n_skipped = 0;
    pass = 1;
    for (i = 0; i < count; i++)
        cast(objects + (size_t)i * OBJECT_SIZE);
    t1 = brr_qpc();
    n_shaded_squares = 0;
    ground_band(NULL, 0, 1);  /* on the build's own thread: the pool is the frame's */
    t2 = brr_qpc();
    for (bytes = 0, k = 0; k < tiles_u * tiles_v; k++)
        bytes += tiles[k] ? sizeof **tiles : 0;
    {
        double flat = brr_ground_fill + (1 - brr_ground_fill) * (sine_e > 0.05 ? sine_e : 0.05);
        double least = brr_light_least(), hidden = brr_ground_fill / flat;
        floor_light = round_int((hidden > least ? hidden : least) * 128.0);
    }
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
    brr_log("shadow: the scenery's shadows for a sun %.1f degrees up: %lu objects, %lu polygons and %lu sprites cast "
            "(%lu on the ground left out, %lu clouds, %lu models not read); the sun's map %d x %d tiles of %d texels "
            "(%.0f units), %lu KB in use; the ground's map %lu squares; %ld ms and %ld ms",
            asin(sine_e) * 57.2957795, (unsigned long)n_objects, (unsigned long)n_polygons, (unsigned long)n_sprites,
            (unsigned long)n_flat, (unsigned long)n_skipped, (unsigned long)n_bad, tiles_u, tiles_v, TILE, TEXEL,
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
    InterlockedExchange(&ready, 1);
    return 0;
}

/* light.c, at the start of each race view (after the ground's map is ready): the maps for this
 * course, made on a thread of their own the first time (the race doesn't wait: about a second on
 * Italy, so the scenery's shadows come in during the countdown), and no camera yet */
void brr_shadow_view_begin(void)
{
    uint32_t key;
    brr_shadow_on = 0;
    view_ready = 0;
    if (!brr_shadow_active)
        return;
    key = course_key();
    if (key != built_key) {
        DWORD id;
        if (worker) {  /* a build still going (a race left within a second): let it finish first */
            WaitForSingleObject(worker, INFINITE);
            CloseHandle(worker);
            worker = NULL;
        }
        InterlockedExchange(&ready, 0);
        built_key = key;
        worker = CreateThread(NULL, 0, build_thread, NULL, 0, &id);  /* 9x needs somewhere for the ID */
        if (!worker)
            build_thread(NULL);
    } else if (worker && ready) {
        CloseHandle(worker);
        worker = NULL;
    }
    LIGHTS_NEED_CENTRE = 1;  /* flat-lit faces' centres for the sun's handler (light.c) */
}

/* fog.c, the ground's pass, each view: the camera (as snap.c and fog.c's world_triangle take it)
 * and the projection */
void brr_shadow_view(double sx, double sy, double cx, double cy)
{
    int r, c;
    if (!brr_shadow_active || !ready || !tiles || !brr_light_on)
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
    base_z = axis[2][2] - cx / sx * axis[0][2];
    step_x_ = axis[0][0] / sx;
    step_z_ = axis[0][2] / sx;
    view_ready = 1;
    brr_shadow_on = 1;
}

/* fog.c: whether map square z x 256 + x has the scenery's shadows */
int brr_shadow_square(int square)
{
    return ground_map[square & 0xFFFF] != NULL;
}

/* fog.c, fill_poly: a ground polygon's row from x0 to x1 - 1, its light at out (x 128), its
 * depth plane w = wa x + wb row + wc (2^24 / z): each pixel's light towards the floor by the
 * share of the sun the ground's map gives at its place */
void brr_shadow_span(uint8_t *out, int x0, int x1, int row, double wa, double wb, double wc)
{
    double w_row = wb * row + wc, fy = (row - centre_y) * inv_scale_y;
    double bx = base_x + fy * axis[1][0], sx = step_x_, bz = base_z + fy * axis[1][2], sz = step_z_;
    int k = x0, lowest = floor_light;
    int32_t gx, gz;
    /* the place at pixel x, in 16-unit steps, 16.16; exact every SPAN_STEP pixels, straight between */
#define PLACE(x, ox, oz) do { double w_ = wa * (x) + w_row, z_ = W_SCALE / (w_ > 1 ? w_ : 1); \
        ox = round_int((cam[0] + z_ * (bx + (x) * sx)) * 4096.0); oz = round_int((cam[2] + z_ * (bz + (x) * sz)) * 4096.0); } while (0)
    n_spans++;
    n_span_pixels += (uint32_t)(x1 - x0);
    PLACE(k, gx, gz);
    while (k < x1) {
        int n = x1 - k < SPAN_STEP ? x1 - k : SPAN_STEP, i;
        int32_t ex, ez, step_x, step_z;
        PLACE(k + n, ex, ez);
        if (((gx ^ ex) | (gz ^ ez)) >> 21 == 0 && !ground_map[((gz >> 21) & 255) * 256 + ((gx >> 21) & 255)]) {
            k += n;  /* both ends in one square without shadows: so is everything between */
            out += n;
            gx = ex;
            gz = ez;
            continue;
        }
        step_x = (ex - gx) / n;
        step_z = (ez - gz) / n;
        for (i = 0; i < n; i++, k++, out++, gx += step_x, gz += step_z) {
            int32_t ti = gx >> 16, tj = gz >> 16, fx, fz, s, top, bottom;
            const uint8_t *t;
            if (*out <= lowest)
                continue;
            t = ground_map[((tj >> 5) & 255) * 256 + ((ti >> 5) & 255)];
            if (!t)
                continue;
            t += (tj & 31) * GROUND_SIDE + (ti & 31);
            if (*(const uint16_t *)t == 0xFFFF && *(const uint16_t *)(t + GROUND_SIDE) == 0xFFFF)
                continue;  /* all four round it in the sun */
            fx = (gx & 0xFFFF) >> 8;
            fz = (gz & 0xFFFF) >> 8;
            top = t[0] * 256 + (t[1] - t[0]) * fx;
            bottom = t[GROUND_SIDE] * 256 + (t[GROUND_SIDE + 1] - t[GROUND_SIDE]) * fx;
            s = (top * 256 + (bottom - top) * fz) >> 16;  /* 0-255 */
            s += s >> 7;                                  /* 0-256 */
            *out = (uint8_t)(lowest + (((*out - lowest) * s) >> 8));
        }
        gx = ex;
        gz = ez;
    }
#undef PLACE
}

/* light.c, the sun's handler: the share of the sun (0-1) the scenery and the hills leave at the
 * corner or face being lit; matrix the object's (its world position at [-3], [-1]), n its normal
 * (world, into the surface, any length) */
double brr_shadow_share(const int32_t *matrix, double nx, double ny, double nz)
{
    double v[3], w[3], s, h;
    int r;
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
    /* off the surface: the normal points into it, 512 long through the Q15 matrix >> 16, so 256 */
    w[0] -= nx * (NORMAL_OFFSET / 256.0);
    w[1] -= ny * (NORMAL_OFFSET / 256.0);
    w[2] -= nz * (NORMAL_OFFSET / 256.0);
    n_tested++;
    s = share_at(w[0], w[1], w[2]);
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
    if (!brr_shadow_active || (int32_t)(now - report_at) < 0)
        return;
    report_at = now + 10000;
    if (n_tested)
        brr_log("shadow: %lu corners and faces tested against the scenery's shadows, %lu of them in one; "
                "%lu under the hills (tunnels)", (unsigned long)n_tested, (unsigned long)n_shaded, (unsigned long)n_buried);
    if (n_spans)
        brr_log("shadow: the ground's rows tested: %lu, %lu pixels", (unsigned long)n_spans, (unsigned long)n_span_pixels);
    n_spans = n_span_pixels = 0;
    if (n_tested && cfg.debug_light_check == 6)
        brr_log("shadow: [debug] light_check=6: corners from their object's place: %.0f units on average, at most %.0f; "
                "%lu over 4096", check_sum / n_tested, check_most, (unsigned long)check_far);
    n_tested = n_shaded = n_buried = check_far = 0;
    check_sum = check_most = 0;
}
