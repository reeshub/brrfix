/* Distance fog ([display] fog, fog_colour; the director, 2026-11-27: hide the pop-in at the edge
 * of the draw distance; Modern renderer, full colour).
 *
 * The far things fade into what lies behind them: the sky above the horizon, the haze below it
 * (the bands sky.c paints in full colour), so the ground's last squares and the scenery coming
 * into view melt into the background instead of appearing. "Track haze" keeps the level's own
 * haze below the horizon; "Horizon colour" paints it in the sky's colour at the horizon
 * (sky.c), so the ground fades into the horizon. The game's own darkening with distance (the
 * ground's COLTAB.DAT fade and the objects' draw_fade) would darken first: it's pushed beyond
 * the edge (site fade_*: brr_hook_fade_detail reads the vision distance plus FADE_AWAY).
 *
 * The fog needs each pixel's distance when the picture is composed (render.c). Objects leave
 * theirs in the engine's depth buffer (16 bits, about 2^21 / z, larger = nearer; world.md 1.4).
 * The ground uses none: its squares are painted in order, far to near, with screen corners only
 * (the depth field of a screen-space triangle is left over from an earlier use). So:
 *   - site fog_cell (display_list_add_cell 0x42BC54, which every ring routine calls with the
 *     square's record written at display_list_next 0x52D6F4): each screen-space corner's z,
 *     from the grid's camera-space cache (0x45EB60, x y z) at the corner whose projection
 *     (0x456B60) it is, written into the corner's unused depth field;
 *   - before the list is painted (site display_list_call): every ground triangle in the list's
 *     painting order (far to near, after horizon culling) drawn into a buffer of our own, laid
 *     out as the picture: 2^24 / z, affine across the screen, as the engine's fill rule fills
 *     it (rows top to bottom, pixels from floor(left) to floor(right)), back faces dropped; the
 *     camera-space ones (the near squares, and every textured one with Steady ground textures)
 *     projected and cut at the near plane as the engine does;
 *   - after it: a copy of the picture, so whatever is drawn later (the cockpit, the playback
 *     icon) is recognised by its changed pixels and isn't fogged.
 * A pixel's distance is the nearer of the two (2^24 / z = depth x 8): an object painted over
 * the ground is nearer than it, the ground painted over an object farther. Its fog follows the
 * view depth z (the draw distance's edge is a band across the view, not a circle: the far
 * passes keep squares by their depth, distance.c, and the game's rings are bands too), rising
 * from FOG_START of the way to the edge to full just before it, faster as it goes.
 *
 * Ground lighting ([display] ground_lighting, experimental; the director, 2026-11-28: the ground
 * lit by the sun every level has, which only objects used, with hill shadows): the same pass
 * also draws, for every row, each ground triangle's light into a buffer of its own, blended
 * from its corners. A corner's light comes from the map (map_light, worked out once per course
 * from the heights, land_heights 0x487D50, and the sun, the engine's light record 0x44BD8C):
 * how directly its slope faces the sun, less where a hill between it and the sun shades it
 * (ground_shadows), as a brightness factor that leaves flat sunlit ground as painted. Site
 * fog_cell knows each corner's grid point, and so its map point: x = camera + gx - 31, z =
 * camera + 32 - gy, the camera's square plus, in a far pass, its window's shift (distance.c
 * moves the camera's square only while the window's tables are made, not for its walk; until
 * 2026-11-29 the far squares took their light from that far off). The compose multiplies
 * the ground's pixels (where the ground is in front of any object) by it, before the fog.
 *
 * Split screen (since 2026-11-28, the director: everything single races have): each view (the
 * game's view_target 1 and 2) has its part of the buffers, at its own place in the view buffer
 * (the bottom view starts view width x height in), and its own rows; as both views' depths go
 * to the start of the engine's one depth buffer (engine_set_buffer 0x4406E0), each view's are
 * copied after its list is painted.
 *
 * The ground in the depth buffer ([display] ground_depth; the director, 2026-12-14: "finally
 * identify and fix these gaps and z-fighting issues once and for all ... making fundamental
 * changes to the renderer itself"): the engine's objects test and write its depth buffer, but
 * the ground is painted without it, in the list's far-to-near order, so only the sort kept an
 * object behind a hill, and a wrong key put a fence, a tunnel or a barrier in front of the
 * ground that hides it (Australia's checkpoint 4, Hawaii's second tunnel seen from behind its
 * mountain, Italy's barrier under checkpoint 3), or a hill sorted later over an object in front
 * of it. So, with the ground's distances drawn here for every row, each band also seeds the
 * engine's depth buffer with the ground's depth (2^21 / z, its own scale: ours over 8), set back
 * by GROUND_BACK and one step so that what stands or lies on the ground (feet, shadows, markings)
 * still passes, before anything is painted; and the list is relinked with every ground square
 * first, in its own order, then everything else in its order. Every other node is drawn with the
 * depth test, so an object is hidden by exactly the ground in front of it, and no ground square
 * is painted over an object. Within a flat marking's outline the seed is set back as its ground
 * is (fill_marking). The compose's tests (render.c: the ground's light where the ground's
 * distance is at least the depth x 8) still hold where only the seed is.
 * With [display] ground_culling (off by default: it costs more than it saves), each band also
 * keeps its rows' least depth-buffer value per 8 columns once seeded (least_rows), and
 * brr_ground_cull (horizon.c) unlinks the objects whose every pixel would fail the test.
 *
 * Hairline cracks ([display] close_gaps with the ground's depth; the director, 2026-12-14: the
 * hairlines of sky along tunnels' seams and round their mouths, "I'd like to try to find a more
 * universal fix than just patching these as we find them"): pieces drawn apart, each corner
 * rounded to its own pixel, and T-junctions in the models leave pixels neither covers, showing
 * the sky or whatever lies far behind. With every pixel's distance known once the list is
 * painted (the ground's, the objects' depth), and which piece drew it (each polygon's pixels
 * stamped with its level object as the engine fills it: brr_stamp_span), brr_fog_drawn fills each
 * pixel no object covered that is the sky or clearly farther than both its neighbours across it
 * (left and right, or above and below), where those two are two different level objects, or one
 * and the ground in front with the sky between, at about the same distance: a seam between pieces
 * (rounding leaves at most a pixel), never a gap the model has on purpose (between a fence's rails,
 * a see-through window, a helicopter's skid and body: one object), nor a thin thing in front. A filled pixel
 * takes the nearer neighbour's colour, depth and smooth-shading word (shade.c), before the
 * picture's copy is kept, so the fog and the ground's light treat it as that neighbour.
 *
 * Only the rows the fog can reach are drawn, split in bands across the thread pool (threads.c):
 * far things stand on the far ground, which the camera sees above the near ground, so nothing
 * below the lowest far polygon is fogged, and in each 16-pixel strip of columns the near ground
 * (full nearness, no fog) needn't be drawn below that strip's lowest far polygon. */
#include "brrfix.h"
#include "fixes.h"
#include <math.h>
#include <string.h>

double brr_square_root(double v);  /* angles.c */
extern uint32_t brr_shade_depths_delta;  /* shade.c */
double brr_sine_units(int32_t angle);  /* angles.c */

#define LIST_SENTINEL   ((uint8_t *)G_display_list)
#define LIST_WRITE      (*(uint8_t *volatile *)G_display_list_next)
#define LANDSCAPE_CELL  (*(volatile int32_t *)G_landscape_cell)
#define CORNER_SCREEN   ((const int32_t *)G_landscape_corner_screen)  /* x, y per grid corner */
#define CORNER_CAM      ((const int32_t *)G_landscape_corner_cam)     /* x, y, z per grid corner */
#define DETAIL_LEVEL    (*(volatile int32_t *)G_detail_level)
#define VIEW_W          (*(volatile int32_t *)G_view_width)
#define VIEW_H          (*(volatile int32_t *)G_view_height)
#define VIEW_STRIDE     (*(volatile int32_t *)G_view_stride)
#define VIEW_PICTURE    (*(uint8_t *volatile *)G_view_picture)
#define DEPTH_BUFFER    (*(uint16_t *volatile *)G_depth_buffer)
#define SPLIT_SCREEN    (*(volatile int32_t *)G_view_split)
#define VIEW_TARGET     (*(volatile int16_t *)G_view_target)
#define VIEW_BUFFER     (*(uint8_t *volatile *)G_view_buffer)
#define LAND_HEIGHTS    ((const volatile uint8_t *)G_land_heights)   /* 256 x 256, z x 256 + x; 16 units a step */
#define SUN_PITCH       (*(volatile int16_t *)(G_light_record + 0x0C))  /* the sun: the light record's pitch, yaw */
#define SUN_YAW         (*(volatile int16_t *)(G_light_record + 0x0E))
#define WALK_CAMERA_X   (*(volatile int32_t *)(GAME_CAMERA_POS + 0))   /* the camera square (a far window adds brr_far_shift_x, _z) */
#define WALK_CAMERA_Z   (*(volatile int32_t *)(GAME_CAMERA_POS + 8))
#define SCALE_X         (*(volatile int32_t *)G_proj_scale_x)
#define SCALE_Y         (*(volatile int32_t *)G_proj_scale_y)
#define CENTRE_X        (*(volatile int32_t *)G_view_centre_x)
#define CENTRE_Y        (*(volatile int32_t *)G_view_centre_y)

#define GRID_CORNERS    (64 * 64)
#define NEAR_Z          64.0
#define W_SCALE         16777216.0   /* the ground's buffer holds 2^24 / z */
#define W_MAX           65535
#define FOG_START       0.5          /* the fog starts this far to its end */
#define FADE_AWAY       1000         /* squares added to the vision distance for the game's fades */
#define LIST_MAX_NODES  (BRR_RECORDS + BRR_NODES + 16)
#define MAX_VIEW_W      8192

int brr_fog_active;      /* the ground's pass is on (features.c, FIX_fog): for the fog, ground lighting, the depth */
static int fog_on, light_on, shadows_on, depth_on;  /* what it's for */
static uint16_t *seed;   /* depth_on: the engine's depth buffer for the view being drawn, seeded with the ground's */
static int seeded;       /* this view's depth buffer was seeded: the ground goes first in the list */
#define GROUND_BACK_NUM 127  /* the ground's depth in the engine's buffer: 127/128 of it (set back 0.8%), less a step */
#define GROUND_BACK_SHIFT 10 /* and over 8: 2^24 / z to 2^21 / z */
int brr_fog_horizon;     /* the haze below the horizon in the horizon's colour (sky.c) */
int brr_fog_fade_add;    /* added to the vision distance by the game's fades (site fade_*) */

static uint16_t *ground_all;  /* per pixel of the view buffer: 2^24 / z of the ground painted there, 0 = none */
static uint8_t *snap_all;     /* the picture as each view's list left it */
static uint16_t *depth_all;   /* split screen: each view's depths, copied */
static uint16_t *ground;      /* the view being drawn's part of ground_all */
static uint16_t *stamps_all, *stamps;  /* per pixel: the piece that drew it (the hairline cracks, below) */
volatile uint32_t brr_stamp_live;   /* thunks.asm: the list is being painted, stamp its nodes */
static volatile uint32_t stamp_id;
static uint32_t stamp_lo, stamp_hi;  /* the view's picture */
int brr_cracks_wanted(void);
static uint8_t *light_all;    /* ground lighting: per pixel, the ground's brightness x 128 */
static uint8_t *light;        /* the view being drawn's part of light_all */
static uint16_t *rx_w_all, *rx_w;  /* the receivers' faces (ramps, decks, platforms): their 2^24 / z, 0 = none */
static uint8_t *rx_l_all, *rx_l;   /* ... and the share of their light the shadows leave, x 128 */
static uint8_t map_light[256 * 256];  /* per map point: its brightness x 128 (z x 256 + x) */
static uint8_t map_sun[256 * 256];    /* with sun lighting's hill shadows: per map point, the share of the sun its hills leave, x 255 */
static int sun_map_on;                /* map_sun is worked out (light.c's objects in the hills' shadows) */
static uint32_t map_key = 0xFFFFFFFFu;  /* what map_light was worked out for */
static uint8_t *corner_light;  /* per landscape record: its two triangles' corners' brightness (6 bytes) */
static uint16_t *record_square;  /* per landscape record: its map square, z x 256 + x (the scenery's shadows) */
static uint8_t table[65536];  /* fog (0-255) by the nearer of 2^24 / z */
static size_t capacity, depth_capacity;
static int table_r0 = -1, table_r1 = -1;
static int this_view;     /* the fog applies to the view being drawn */
static int slot;          /* which view: 0 a single view or split screen's top one, 1 the bottom one */
static size_t view_offset;  /* the view's start in the view buffer */
static struct {
    int valid, w, h, stride, drawn[2], top[2], rows[2];  /* per view: its first row and its fog's rows */
    const uint8_t *picture;
    const uint16_t *depth;
    uint32_t serial;
} frame;
static uint32_t cells, cells_unmatched, frames_logged, seeded_frames;
static uint32_t verify_n[2], verify_far[2];  /* [debug] light_check=4: corners checked, and over a square out (near pass, far passes) */
static double verify_sum[2];

/* [debug] light_check=4: whether a corner's map point lies where the game put it (the view
 * depth of the point and its height, through the engine's camera, against the corner's own) */
static void verify_corner(int mx, int mz, int32_t z)
{
    const volatile int32_t *m = (const volatile int32_t *)G_camera_matrix, *cam = (const volatile int32_t *)G_camera_position;
    double row = brr_square_root((double)m[6] * m[6] + (double)m[7] * m[7] + (double)m[8] * m[8]), d, e;
    double rx = mx * 512.0 - cam[0], ry = -16.0 * LAND_HEIGHTS[(mz & 255) * 256 + (mx & 255)] - cam[1], rz = mz * 512.0 - cam[2];
    int pass = brr_far_shift_x != 0 || brr_far_shift_z != 0;
    if (row <= 0)
        return;
    d = (m[6] * rx + m[7] * ry + m[8] * rz) / row;
    e = d > z ? d - z : z - d;
    verify_n[pass]++;
    verify_sum[pass] += e;
    verify_far[pass] += e > 512;
}
static int unmatched_logged;
static int64_t t_pass, t_copy, t_fill, t_cracks;   /* the passes' time, for the report */
static uint32_t timed_frames, timed_triangles;
static int view_w, view_h, view_stride;
static double scale_x, scale_y, centre_x, centre_y;
/* objects behind the ground ([display] ground_culling; horizon.c, brr_ground_cull) */
#define LEAST_SHIFT 3            /* columns per strip of `least`: 8 */
static uint16_t *least;          /* per row, per strip: the depth buffer's least value once seeded */
static size_t least_capacity;
static int least_strips;         /* strips a row */
static int culling;              /* this view: `least` made, objects culled */
static int cull_turn;            /* ground_culling=2: every other view */
static uint32_t cull_tested, cull_culled, cull_views;
static int64_t t_cull, list_start, t_list[2];
static uint32_t list_views[2];   /* views painted without [0] and with [1] culling, for the timing */

void brr_fog_setup(void)
{
    brr_fog_active = brr_fix_on(FIX_fog) == 1;
    fog_on = brr_fog_active && cfg.fog;
    light_on = brr_fog_active && cfg.ground_lighting;
    shadows_on = light_on && cfg.ground_shadows;
    depth_on = brr_fog_active && cfg.ground_depth;
    brr_fog_horizon = fog_on && cfg.fog_colour == 1;
    if (fog_on)
        brr_log("fog: distance fog, fading into the %s; the game's own darkening with distance moved past the "
                "edge (sites fade_*)", brr_fog_horizon ? "horizon's colour (the haze below the horizon too)"
                                                       : "level's haze below the horizon and the sky above it");
    if (light_on)
        brr_log("fog: ground lighting from the level's sun (experimental)%s", shadows_on ? ", with hill shadows" : "");
    if (depth_on)
        brr_log("fog: the ground in the depth buffer, painted before everything else%s",
                !cfg.ground_culling ? "" : cfg.ground_culling == 2 ? "; objects behind it left out in every other view (timing)"
                                                                   : "; objects wholly behind it left out");
}

/* ---- ground lighting: the map's light, once per course ---- */
static int32_t round_int(double v);
/* The light model, the objects' too with sun lighting (light.c; docs/LIGHTING.md):
 *     B = (a + (1 - a) x cos x v) / (a + (1 - a) x sin e),
 * a the fill light (brightness with the sun hidden, before the flat ground's is scaled to 1), cos
 * the sun's angle to the slope, v the share of the sun the hills leave, e the sun's elevation.
 * a is 0.45 unless sun lighting sets it (light.c, brr_light_setup). */
double brr_ground_fill = 0.45;
#define SHADOW_SOFT   48.0      /* units of hill above the sun's ray for a full shadow (softer edges) */
#define LIGHT_MOST    1.35      /* the brightest, so sunlit snow and pale ground don't wash out */
static double sun_x, sun_y, sun_z;      /* towards the sun: x east, y up, z north */
static int32_t step_x, step_z, step_rise;  /* the march towards the sun: map 16.16 a step, units up a step */

static int height_at(int x, int z)
{
    return 16 * LAND_HEIGHTS[(z & 255) * 256 + (x & 255)];
}

/* The height (units, up) at map position (px, pz) in 16.16, between its square's four corners */
static int32_t height_between(int32_t px, int32_t pz)
{
    int x = px >> 16, z = pz >> 16;
    int32_t fx = (px & 0xFFFF) >> 4, fz = (pz & 0xFFFF) >> 4;  /* 12 bits */
    int32_t h00 = height_at(x, z), h10 = height_at(x + 1, z), h01 = height_at(x, z + 1), h11 = height_at(x + 1, z + 1);
    int32_t top = h00 + ((h10 - h00) * fx >> 12), bottom = h01 + ((h11 - h01) * fx >> 12);
    return top + ((bottom - top) * fz >> 12);
}

static void __cdecl light_band(void *ctx, int band, int bands)
{
    int z0 = 256 * band / bands, z1 = 256 * (band + 1) / bands, x, z;
    double flat = brr_ground_fill + (1 - brr_ground_fill) * (sun_y > 0.05 ? sun_y : 0.05), lowest = brr_light_least();
    (void)ctx;
    for (z = z0; z < z1; z++)
        for (x = 0; x < 256; x++) {
            int32_t h0 = height_at(x, z);
            double gx = (height_at(x + 1, z) - height_at(x - 1, z)) / 1024.0;
            double gz = (height_at(x, z + 1) - height_at(x, z - 1)) / 1024.0;
            double length = brr_square_root(gx * gx + 1.0 + gz * gz);
            double facing = (-gx * sun_x + sun_y - gz * sun_z) / length, shade = 0, value;
            if (facing < 0)
                facing = 0;
            if (((shadows_on && facing > 0) || sun_map_on) && step_rise > 0) {  /* a hill between the point and the sun */
                int32_t px = x << 16, pz = z << 16, ray = h0 + 8, k;
                for (k = 1; k < 160 && ray < 4096 + 64; k++) {
                    int32_t over;
                    px += step_x;
                    pz += step_z;
                    ray += step_rise;
                    over = height_between(px, pz) - ray;
                    if (over > 0) {
                        double s = over / SHADOW_SOFT;
                        if (s > shade)
                            shade = s;
                        if (shade >= 1) {
                            shade = 1;
                            break;
                        }
                    }
                }
            }
            if (sun_map_on)
                map_sun[z * 256 + x] = (uint8_t)round_int(255 * (1 - shade));
            if (!shadows_on)
                shade = 0;
            value = (brr_ground_fill + (1 - brr_ground_fill) * facing * (1 - shade)) / flat;
            if (value < lowest)  /* sun lighting: no darker than the default sun's shade (light.c) */
                value = lowest;
            value = (value > LIGHT_MOST ? LIGHT_MOST : value) * 128.0;
            if (cfg.debug_light_check == 3)  /* tests: a checkerboard fixed on the map, 3 squares a side */
                value = (x / 3 + z / 3) & 1 ? 200 : 60;
            map_light[z * 256 + x] = (uint8_t)(value <= 0 ? 0 : value >= 255 ? 255 : round_int(value));
        }
}

/* map_light for the course and sun now, if they've changed (a sample of the heights tells) */
static void map_light_update(void)
{
    uint32_t key = ((uint16_t)SUN_PITCH * 65537u ^ (uint16_t)SUN_YAW ^ (uint32_t)shadows_on << 31 ^ (uint32_t)sun_map_on << 30)
                 + (uint32_t)cfg.debug_light_check + (uint32_t)round_int(brr_ground_fill * 1000) * 7919u, i;
    double pitch, yaw, rise;
    for (i = 0; i < 65536; i += 61)
        key = key * 31 + LAND_HEIGHTS[i];
    if (key == map_key)
        return;
    map_key = key;
    pitch = SUN_PITCH * 3.14159265358979 / 32768.0;
    yaw = SUN_YAW * 3.14159265358979 / 32768.0;
    /* the light's forward axis (the third column of its rotation: cos P sin Y, sin P, cos P cos Y,
     * y down) is the way the light travels; towards the sun is the other way, y up */
    sun_x = -cos(pitch) * sin(yaw);
    sun_y = sin(pitch);
    sun_z = -cos(pitch) * cos(yaw);
    rise = sun_y > 0.05 ? 256.0 * sun_y / brr_square_root(1.0 - sun_y * sun_y) : 0;
    step_x = round_int(-sin(yaw) * 32768.0);  /* half a square a step, towards the sun */
    step_z = round_int(-cos(yaw) * 32768.0);
    step_rise = round_int(rise);
    {
        int bands = brr_threads_bands();
        int64_t t0 = brr_qpc();
        uint32_t lit = 0, dark = 0;
        brr_threads_run(bands > 64 ? 64 : bands, light_band, NULL);
        for (i = 0; i < 65536; i++) {
            lit += map_light[i] > 140;
            dark += map_light[i] < 110;
        }
        brr_log("fog: ground lighting: the sun %.1f degrees up, towards %.0f degrees (pitch %d, yaw %d); fill light %.2f; "
                "of the map's 65536 points %lu brighter and %lu darker than flat ground%s%s; %ld us",
                asin(sun_y) * 57.2957795, atan2(sun_x, sun_z) * 57.2957795, (int)SUN_PITCH, (int)SUN_YAW,
                brr_ground_fill, (unsigned long)lit, (unsigned long)dark, shadows_on ? " (hill shadows)" : "",
                sun_map_on ? "; the hills' shadows for objects" : "", (long)((brr_qpc() - t0) * 1000000 / brr_qpc_freq()));
    }
}

/* Sun lighting (light.c): the map for the course and sun now; the sine of the sun's elevation
 * (at least 0.05, as the ground's flat brightness takes it) */
double brr_ground_light_update(void)
{
    sun_map_on = brr_light_active && cfg.ground_shadows;
    map_light_update();
    return sun_y > 0.05 ? sun_y : 0.05;
}

/* [debug] light_check=5 (light.c): the map's brightness x 128 and share of sun at map point x, z */
int brr_ground_light_at(int x, int z, int *sun)
{
    *sun = map_sun[(z & 255) * 256 + (x & 255)];
    return map_light[(z & 255) * 256 + (x & 255)];
}

/* Sun lighting: the share of the sun the hills leave at world position x, z (512 units a
 * square), 0-256, between the map's points; 256 without hill shadows */
int brr_sun_at(int32_t x, int32_t z)
{
    int mx = x >> 9, mz = z >> 9, fx = (x & 511) >> 1, fz = (z & 511) >> 1;
    int a, b, c, d, top, bottom;
    if (!sun_map_on)
        return 256;
    a = map_sun[(mz & 255) * 256 + (mx & 255)];
    b = map_sun[(mz & 255) * 256 + ((mx + 1) & 255)];
    c = map_sun[((mz + 1) & 255) * 256 + (mx & 255)];
    d = map_sun[((mz + 1) & 255) * 256 + ((mx + 1) & 255)];
    top = a * 256 + (b - a) * fx;
    bottom = c * 256 + (d - c) * fx;
    return ((top * 256 + (bottom - top) * fz) >> 16) * 256 / 255;
}

static int32_t round_int(double v);

/* A flat surface's light at world x, z (ground lighting's units, x 128): flat ground's there, in
 * the hills' shadow or not (light_band's formula for a level point). For markings lying where
 * the level leaves the ground out (Kenya's start line) */
static uint8_t flat_light_at(int32_t x, int32_t z)
{
    double flat = brr_ground_fill + (1 - brr_ground_fill) * (sun_y > 0.05 ? sun_y : 0.05), lowest = brr_light_least();
    double facing = sun_y > 0 ? sun_y : 0, v = brr_sun_at(x, z) / 256.0;
    double value = (brr_ground_fill + (1 - brr_ground_fill) * facing * (shadows_on ? v : 1)) / flat;
    if (value < lowest)
        value = lowest;
    value = (value > LIGHT_MOST ? LIGHT_MOST : value) * 128.0;
    return (uint8_t)(value >= 255 ? 255 : round_int(value));
}

/* The nearest whole number, without the library's slow conversion (|v| < 2^31) */
static int32_t round_int(double v)
{
    union { double d; int32_t i[2]; } u;
    u.d = v + 6755399441055744.0;
    return u.i[0];
}

/* From the sky's hook (sky.c), at the start of each view: whether the fog applies to it, for the
 * game's fades (read during the walk and the list) and the passes below */
void brr_fog_view_begin(void)
{
    int w, h, vh;
    if (SPLIT_SCREEN) {
        this_view = brr_fog_active && (VIEW_TARGET == 1 || VIEW_TARGET == 2) && brr_split_picture(&w, &h, &vh);
        slot = VIEW_TARGET == 2;
    } else {
        this_view = brr_fog_active && VIEW_TARGET == 0;
        slot = 0;
    }
    brr_fog_fade_add = this_view && fog_on ? FADE_AWAY : 0;
    if (this_view && light_on)
        map_light_update();
    if (slot == 0) {
        frame.valid = 0;
        frame.drawn[0] = frame.drawn[1] = 0;
    }
}

/* A landscape record's index in the list's buffer (ours, or the game's), or -1 */
static int record_index(const uint8_t *record)
{
    uint32_t at = (uint32_t)(record - brr_records);
    if (record >= brr_records && at / 0xBD < BRR_RECORDS)
        return (int)(at / 0xBD);
    at = (uint32_t)(record - (const uint8_t *)G_display_records);
    if (record >= (const uint8_t *)G_display_records && at / 0xBD < 2000)
        return (int)(at / 0xBD);
    return -1;
}

/* Site fog_cell (through brr_hook_add_cell): the record about to be linked into the list */
void __cdecl brr_fog_cell(void)
{
    static const int around[4] = {0, 1, 64, 65};
    uint8_t *record = LIST_WRITE;
    int cell = LANDSCAPE_CELL, t, k, c, index = -1, mx = 0, mz = 0;
    if ((!this_view && !brr_weld_noting()) || !record || cell < 0 || cell + 65 >= GRID_CORNERS)
        return;
    if (this_view)
        cells++;
    if (this_view && light_on && corner_light) {  /* the square's map point: grid (gx, gy) is map (cx + gx - 31, cz + 32 - gy) */
        index = record_index(record);
        mx = (WALK_CAMERA_X >> 9) + brr_far_shift_x + (cell & 63) - 31;
        mz = (WALK_CAMERA_Z >> 9) + brr_far_shift_z + 32 - (cell >> 6);
        if (index >= 0)  /* its corners are map points (mx, mz) to (mx + 1, mz - 1) */
            record_square[index] = (uint16_t)(((mz - 1) & 255) * 256 + (mx & 255));
    }
    for (t = 0; t < 2; t++) {
        uint8_t *tri = record + (t ? 0x65 : 0x0D);
        int32_t *v = (int32_t *)(tri + 0xC);
        int camera_space = (*(const uint32_t *)tri & 0x300) != 0;
        for (k = 0; k < 3; k++) {
            int32_t z = 0;
            int found = -1;
            for (c = 0; c < 4; c++) {
                if (camera_space) {  /* camera-space corners carry their own z: matched for the light only */
                    const int32_t *q = CORNER_CAM + (cell + around[c]) * 3;
                    if (q[0] == v[3 * k] && q[1] == v[3 * k + 1] && q[2] == v[3 * k + 2]) {
                        found = c;
                        break;
                    }
                } else {
                    const int32_t *q = CORNER_SCREEN + (cell + around[c]) * 2;
                    if (q[0] == v[3 * k] && q[1] == v[3 * k + 1]) {
                        z = CORNER_CAM[(cell + around[c]) * 3 + 2];
                        found = c;
                        break;
                    }
                }
            }
            if (found >= 0) {  /* the ground's corner at this map point, for the pieces' corners on it */
                int gx = (WALK_CAMERA_X >> 9) + brr_far_shift_x + (cell & 63) - 31 + (found & 1);
                int gz = (WALK_CAMERA_Z >> 9) + brr_far_shift_z + 32 - (cell >> 6) - (found >> 1);
                brr_weld_ground(gx, gz, camera_space, v + 3 * k);  /* solid joins (weld.c) */
                if (camera_space)  /* snapped corners (snap.c, [debug] old_gaps) */
                    brr_snap_ground(gx, gz, v + 3 * k);
            }
            if (!this_view)  /* only solid joins' notes: the pass is off */
                continue;
            if (index >= 0)
                corner_light[index * 6 + t * 3 + k] = found < 0 ? 128
                    : map_light[((mz - (found >> 1)) & 255) * 256 + ((mx + (found & 1)) & 255)];
            if (cfg.debug_light_check == 4 && index >= 0 && found >= 0)
                verify_corner(mx + (found & 1), mz - (found >> 1), camera_space ? v[3 * k + 2] : z);
            if (camera_space)
                continue;
            if (!z)
                cells_unmatched++;
            v[3 * k + 2] = z;
        }
    }
}

/* v / 65536, rounded down (an arithmetic shift right by 16) */
static double floor_div(double v)
{
    double q = v / 65536.0;
    int32_t i = round_int(q);
    return (double)(i > q ? i - 1 : i);
}

/* The fog by w (= 2^24 / z): none until r0 units deep, full from r1, rising ever faster between
 * (the square of the way through: a quarter halfway), so the middle distance stays clear */
static void make_table(int r0, int r1)
{
    int w;
    table[0] = 0;
    for (w = 1; w < 65536; w++) {
        double z = W_SCALE / w, t = (z - r0) / (double)(r1 - r0);
        table[w] = t <= 0 ? 0 : t >= 1 ? 255 : (uint8_t)round_int(t * t * 255);
    }
    table_r0 = r0;
    table_r1 = r1;
}

/* A ground polygon ready to draw: its edges (from the top corner of each, x and its step per
 * row), its rows, and w across it (w = a x + b y + c), or the near value throughout */
#define MAX_EDGES 8  /* a triangle cut at the near plane (4 corners), then at the screen's 4 edges */
struct poly {
    int32_t ya[MAX_EDGES], yb[MAX_EDGES];  /* each edge from its top corner; dy = yb - ya > 0 */
    int32_t x16[MAX_EDGES], step[MAX_EDGES];  /* its x at row ya and its step a row, 16.16, as the engine walks it */
    double a, b, c;
    double la, lb, lc;               /* ground lighting: the light across it, la x + lb y + lc */
    double reach;                    /* a marking's: ground up to this many times nearer is under it (fill_marking) */
    int edges, row0, row1, near_only, valid, x_min, x_max;  /* x_min, x_max: the corners' columns */
    int shadowed;                    /* its map square has the scenery's shadows (shadow.c) */
};
static struct poly *polys;      /* two slots per ground record of the list, in its order */
static uint32_t *poly_rows;     /* each slot's rows, first << 16 | end (0: nothing to draw), for the bands' scan;
                                 * bit 31: some of it lies beyond the fog's start */
static int fog_rows;            /* rows from the top that can be fogged: down to the lowest far polygon's */
#define STRIP 16                /* columns per strip of strip_low */
static int strip_low[MAX_VIEW_W / STRIP + 2];  /* per strip of columns: the lowest row any far polygon reaches */
static int dirty_rows[2];       /* rows of each view's part of the ground buffer the last frame may have written */
static int clear_rows;          /* the rows this frame clears and fills: those, or the fog's if more */
static uint8_t **records;       /* the list's ground records, in painting order */
static int record_count, polys_drawn;
/* Ground lighting: the vehicles' shadows (the list's type 2 nodes, vehicle_draw_shadow's
 * near-black triangles 2 units above the ground, drawn with the depth buffer on) count as ground,
 * kept nearer than the ground they lie on. Otherwise the depth a shadow leaves fights the
 * ground's, as close as they are, and the ground painted over part of a shadow (by the list's
 * order) keeps the shadow's depth: unlit, while the ground around it is lit, in a patch that
 * changes shape every frame (the director, 2026-12-01: "the track regularly flickers
 * immediately behind the player vehicle") */
#define MAX_SHADOWS     128     /* the game's buffer holds 100 */
#define SHADOW_NEARER   (65.0 / 64.0)
#define SHADOW_WIDER    2
/* The ground's depth: a shadow is a flat polygon under its vehicle, which on a slope (Hawaii's
 * helicopters over its hillsides) runs into the ground; the 1996 painter drew it whole. Within
 * its outline the seed is set back to the shadow's own depth wherever the ground is no nearer
 * than it by more than this, so it shows whole again, but not through a crest well in front */
#define SHADOW_REACH    (9.0 / 8.0)
static struct poly shadow_polys[MAX_SHADOWS];
static int shadow_count;
/* Ground lighting: the flat markings that lie on the ground (the start grids' S_GRID and S_LINES
 * brackets, the helipads: level objects whose .FT box is at most FLAT_HEIGHT tall), drawn with
 * the depth buffer, are as far as the ground under them, so each of their pixels was lit as
 * ground or not by a rounding, differently every frame (the director, 2026-12-10: "Some vehicle
 * startline ground markers flicker - ex: Kenya and Arctic", wherever the ground's light isn't
 * flat sunlit ground's). Within each marking's outline (MARKING_WIDER pixels wider), ground as
 * far as the marking or farther is set MARKING_FARTHER farther than it, so the marking's pixels
 * are always the object's, lit by the engine as in 1996; ground clearly nearer (a crest in
 * front) and the ground showing through a marking's see-through texels are left as they were */
#define MAX_MARKINGS    96
#define FLAT_HEIGHT     16
#define MARKING_WIDER   2
#define MARKING_FARTHER (63.0 / 64.0)
/* Ground in front of a marking hides it only if it rises more than MARKING_BURIED units above the
 * marking's plane: the levels lay markings flat on sloping ground (Australia's start brackets, 512
 * units long, are up to 10 units under the ground at one end; 80 markings on 17 tracks more than 2),
 * which the 1996 painter drew over the ground anyway. With w = 2^24 / z, the ground's height above
 * the plane at a pixel is H (1 - w_marking / w_ground), H the camera's height above the plane, so
 * ground up to 1 / (1 - BURIED / H) times nearer is under the marking (at most MARKING_REACH_MOST).
 * A fixed ratio (33/32 until 2026-12-15) let the buried end go to the ground by an amount that
 * changed with the camera's height: with the ground in the depth buffer, it flickered (the
 * director, 2026-12-15: "some start line markers flicker (ie Australia at their right hand end)") */
#define MARKING_BURIED  24.0
#define MARKING_REACH_MOST 4.0
/* With sun lighting (light.c), a marking is lit as the ground under it instead (the director,
 * 2026-12-18, Kenya's start grid: "The row on the left is yellow while the row on the right is
 * white"): the engine draws it in full sun (light.c, brr_marking_here), and its pixels take the
 * ground's light in the compose, hill, scenery and vehicle shadows included, so it darkens with
 * the ground as paint on it would. Its shades alone couldn't: in a hill's shadow its ramp's
 * darkest, a saturated orange, was far brighter than the shaded ground round it. Within the
 * outline the ground's distance is made MARKING_NEARER of the marking's, so its pixels count as
 * ground (the compose: the ground's distance at least the objects'), whatever the rounding */
#define MARKING_NEARER  (65.0 / 64.0)
static struct poly marking_polys[2 * MAX_MARKINGS];
static int marking_count;
int brr_markings_lit;                     /* this view's markings are lit as the ground (light.c) */
/* The receivers (shadow.c: ramps, decks and platforms): their faces filled here into buffers of
 * their own (rx_w, rx_l), where they're in front of the ground, with the share of their light the
 * scenery's and the vehicles' shadows leave, x 128 (the engine lights them with the hills' shadows
 * alone, and the compose multiplies), and their distance. The compose gives a pixel that share
 * only where the engine's depth there is the face's own (RX_SAME in render.c): the ground or water
 * seen through a see-through texel (Kenya's bridge, between its slats: the director, 2026-12-19)
 * keeps the ground's light, and a truck on the deck keeps its own. Their corners are where the
 * engine draws them: with solid joins every corner of theirs is drawn from one place, and its
 * pixel this view is the engine's (weld.c, brr_weld_receiver), as are those of the corners its
 * edges gained (brr_weld_receiver_edge), so a face covers just the pixels drawn (filled from its
 * own arithmetic, it missed a pixel here and there along its edges: a dotted unlit line). Before
 * solid joins ([debug] old_gaps) the engine drew bigger copies (close_gaps, joins.c), whose rims
 * go without shadows */
#define MAX_RX_POLYS 4096
static struct poly rx_polys[MAX_RX_POLYS];
static float rx_normal[MAX_RX_POLYS][3];  /* each one's face's normal, out towards the camera, unit length */
static int rx_poly_count;
static uint32_t rx_faces_drawn, rx_views;
static volatile uint32_t marking_census[4];  /* [debug] light_check=9: no ground, ground in front, set; lit by us */
int brr_marking_n;                        /* and where they are: their objects' x and z */
int32_t brr_marking_xz[2 * MAX_MARKINGS];
static double z_start;          /* the fog's start: nearer everywhere, a polygon has none */

/* The engine's arithmetic, for the polygons below to cover exactly its pixels */
static int64_t trunc_div64(int64_t n, int64_t d)  /* IDIV: rounded towards 0 */
{
    uint64_t q = (uint64_t)(n < 0 ? -n : n) / (uint64_t)(d < 0 ? -d : d);
    return (n < 0) != (d < 0) ? -(int64_t)q : (int64_t)q;
}

static int64_t floor_shift64(int64_t v, int bits)  /* SAR, SHRD: rounded down */
{
    return v >= 0 ? v >> bits : -((-v + ((int64_t)1 << bits) - 1) >> bits);
}

static int32_t floor_shift32(int32_t v, int bits)
{
    return v >= 0 ? v >> bits : ~((~v) >> bits);
}

static int precise_clip, precise_edges;  /* sites clip_x_t ... (precise_3d) and edge_slope_* (close_gaps) are on */

/* Where the edge from corner (oc, oo) beyond the screen's edge to (ic, io) inside meets it, as
 * clip_edge_x (0x4431C0) and clip_edge_y (0x443250) place it: from the corner outside, the
 * fraction t = (oc - edge) << 16 / (oc - ic) rounded towards 0, then the other coordinate
 * oo + ((io - oo) x t) >> 16 (sites clip_*_t and clip_*_lerp: the same in 64 bits) */
static void clip_point(int32_t oc, int32_t oo, int32_t ic, int32_t io, int32_t edge, int32_t *rc, int32_t *ro)
{
    int32_t d = oc - ic, t;
    if (d == 0) {  /* level: never with one corner either side */
        *rc = oc;
        *ro = oo;
        return;
    }
    if (precise_clip) {
        t = (int32_t)trunc_div64((int64_t)(oc - edge) * 65536, d);
        *ro = (int32_t)floor_shift64((int64_t)(io - oo) * t, 16) + oo;
    } else {
        t = (int32_t)((uint32_t)(oc - edge) << 16) / d;
        *ro = floor_shift32((int32_t)((uint32_t)(io - oo) * (uint32_t)t), 16) + oo;
    }
    *rc = edge;
}

/* The engine's screen clipping (poly_clip_and_fill 0x442AFA and poly_output_unlit: the left and
 * right edges, then the top and the bottom, each only if a corner is beyond it): each run of
 * corners beyond an edge (x < 0, x >= the view's width, y < 0, y >= its height) becomes two
 * corners on it, one where the edge from the run's first corner to its neighbour inside meets it
 * and one where the edge from its last does. The edges from the remaining corners to the new
 * ones are those the engine fills, a pixel or so from the lines to the corners off screen (the
 * new corners are whole pixels): drawn without the cut, a ground triangle beside an object would
 * cover a pixel the engine leaves to the object, or leave it one the object doesn't draw, along
 * every edge the screen's edge cuts. n corners in ring order; the new count, 0 if none is left */
static int clip_to_view(int32_t *x, int32_t *y, int n)
{
    int side;
    for (side = 0; side < 4; side++) {
        int32_t *c = side < 2 ? x : y, *o = side < 2 ? y : x;
        int32_t edge = side == 1 ? view_w : side == 3 ? view_h : 0;
        int32_t nc[2 * MAX_EDGES], no[2 * MAX_EDGES];
        int out[MAX_EDGES], i, count = 0, m = 0;
        for (i = 0; i < n; i++) {
            out[i] = (side & 1) ? c[i] >= edge : c[i] < edge;
            count += out[i];
        }
        if (!count)
            continue;
        if (count == n)
            return 0;  /* wholly beyond it: dropped */
        for (i = 0; i < n; i++) {
            int before = (i + n - 1) % n, after = (i + 1) % n;
            if (!out[i]) {
                nc[m] = c[i];
                no[m++] = o[i];
                continue;
            }
            if (!out[before]) {
                clip_point(c[i], o[i], c[before], o[before], edge, &nc[m], &no[m]);
                m++;
            }
            if (!out[after]) {
                clip_point(c[i], o[i], c[after], o[after], edge, &nc[m], &no[m]);
                m++;
            }
        }
        if (m > MAX_EDGES)
            return 0;  /* not convex: never for these */
        memcpy(c, nc, sizeof *c * (size_t)m);
        memcpy(o, no, sizeof *o * (size_t)m);
        n = m;
    }
    return n;
}

/* One convex screen polygon (n corners in whole pixels, y down, facing the camera) into its slot,
 * the view depth z at each corner given; w = 2^24 / z is affine across it (from its first three).
 * Its edges are cut at the screen's edges and stepped as the engine does (edge_scan 0x442CE0 and
 * edge_scan_no_depth 0x442E10: x from the top corner's, x << 16, a step of dx x (2^32 / dy, the
 * reciprocal table's, halved) >> 15 a row; sites edge_slope_*, or the game's dx x (that >> 15)),
 * so each row's span is the engine's to the pixel */
static void add_polygon(struct poly *q, const int32_t *x_in, const int32_t *y_in, const double *z, const double *l, int n)
{
    double det, w[3];
    int32_t x[MAX_EDGES], y[MAX_EDGES], ymin, ymax;
    int i;
    det = (double)(x_in[1] - x_in[0]) * (y_in[2] - y_in[0]) - (double)(x_in[2] - x_in[0]) * (y_in[1] - y_in[0]);
    if (det == 0 || n > 4)
        return;
    q->near_only = 1;
    for (i = 0; i < n; i++) {
        x[i] = x_in[i];
        y[i] = y_in[i];
        if (z[i] > z_start || light_on || depth_on)
            q->near_only = 0;
    }
    n = clip_to_view(x, y, n);
    if (n < 3)
        return;
    ymin = ymax = y[0];
    q->x_min = q->x_max = x[0];
    for (i = 1; i < n; i++) {
        if (y[i] < ymin) ymin = y[i];
        if (y[i] > ymax) ymax = y[i];
        if (x[i] < q->x_min) q->x_min = x[i];
        if (x[i] > q->x_max) q->x_max = x[i];
    }
    q->row0 = ymin < 0 ? 0 : ymin;  /* rows from the top corner's to the bottom one's, not included */
    q->row1 = ymax > view_h ? view_h : ymax;
    if (q->row1 <= q->row0)
        return;
    q->edges = 0;
    for (i = 0; i < n; i++) {
        int j = (i + 1) % n, k = q->edges;
        int32_t ya = y[i], yb = y[j], xa = x[i], xb = x[j], dy;
        uint32_t half;
        if (ya == yb)
            continue;
        if (ya > yb) {
            int32_t t = ya; ya = yb; yb = t;
            t = xa; xa = xb; xb = t;
        }
        dy = yb - ya;
        half = (dy < RECIPROCALS ? brr_reciprocals[dy] : 0xFFFFFFFFu / (uint32_t)dy) >> 1;
        q->ya[k] = ya;
        q->yb[k] = yb;
        q->x16[k] = (int32_t)((uint32_t)xa << 16);
        q->step[k] = precise_edges ? (int32_t)floor_shift64((int64_t)(xb - xa) * half, 15)
                                   : (xb - xa) * (int32_t)(half >> 15);
        q->edges++;
    }
    if (!q->near_only) {  /* from the corners as given: the plane is the same, cut or not */
        for (i = 0; i < 3; i++)
            w[i] = z[i] > 0 ? W_SCALE / z[i] : W_MAX;
        q->a = ((w[1] - w[0]) * (y_in[2] - y_in[0]) - (w[2] - w[0]) * (y_in[1] - y_in[0])) / det;
        q->b = ((double)(x_in[1] - x_in[0]) * (w[2] - w[0]) - (double)(x_in[2] - x_in[0]) * (w[1] - w[0])) / det;
        q->c = w[0] - q->a * x_in[0] - q->b * y_in[0];
    }
    if (light_on) {
        q->la = ((l[1] - l[0]) * (y_in[2] - y_in[0]) - (l[2] - l[0]) * (y_in[1] - y_in[0])) / det;
        q->lb = ((double)(x_in[1] - x_in[0]) * (l[2] - l[0]) - (double)(x_in[2] - x_in[0]) * (l[1] - l[0])) / det;
        q->lc = l[0] - q->la * x_in[0] - q->lb * y_in[0];
    }
    q->valid = 1;
}

/* count 16-bit words of v from out, four bytes at a time (the library's memset goes byte by byte) */
static void fill16(uint16_t *out, uint16_t v, size_t count)
{
    uint32_t two = (uint32_t)v << 16 | v, *o;
    if (count && ((uintptr_t)out & 2)) {
        *out++ = v;
        count--;
    }
    o = (uint32_t *)out;
    for (; count >= 8; count -= 8, o += 4) {
        o[0] = two;
        o[1] = two;
        o[2] = two;
        o[3] = two;
    }
    for (; count >= 2; count -= 2)
        *o++ = two;
    if (count)
        *(uint16_t *)o = v;
}

/* The polygons' rows from b0 to b1 - 1 into the ground buffer, in the list's order, as the
 * engine's fill rule fills them (rows top to bottom, pixels from floor(left) to floor(right),
 * where each edge crosses the row, stepped as the engine steps it: add_polygon); a polygon
 * nearer than the fog everywhere as the near value, 0xFFFF */
static void fill_poly(const struct poly *q, int row, int end, int b0, int b1);
static void fill_shadow(const struct poly *q, int b0, int b1);
static void fill_marking(const struct poly *q, int b0, int b1);
static void fill_receiver(const struct poly *q, const float *normal, int b0, int b1);

/* The engine's depth buffer for rows b0 to b1 - 1: the ground's depth where it has one, set back */
static void seed_rows(int b0, int b1)
{
    int row, x;
    for (row = b0; row < b1; row++) {
        const uint16_t *g = ground + (size_t)row * (size_t)view_stride;
        uint16_t *d = seed + (size_t)row * (size_t)view_stride;
        for (x = 0; x < view_w; x++)
            if (g[x]) {
                uint32_t s = ((uint32_t)g[x] * GROUND_BACK_NUM) >> GROUND_BACK_SHIFT;
                d[x] = (uint16_t)(s ? s - 1 : 0);
            }
    }
}

/* ground_culling: each row's least depth-buffer value per strip of columns, as the list will
 * find it (seeded, shadows' and markings' set back); a pixel no ground covers keeps the buffer's
 * clear value, 0, so nothing is culled there */
static void least_rows(int b0, int b1)
{
    int row, s, x;
    for (row = b0; row < b1; row++) {
        const uint16_t *d = seed + (size_t)row * (size_t)view_stride;
        uint16_t *out = least + (size_t)row * (size_t)least_strips;
        for (s = 0, x = 0; s < least_strips; s++) {
            int end = x + (1 << LEAST_SHIFT);
            uint16_t m = 0xFFFF;
            if (end > view_w)
                end = view_w;
            for (; x < end; x++)
                if (d[x] < m)
                    m = d[x];
            out[s] = m;
        }
    }
}

static void fill_rows(int b0, int b1)
{
    int i, n = 2 * record_count;
    for (i = 0; i < n; i++) {
        uint32_t r = poly_rows[i];
        fill_poly(&polys[i], (int)(r >> 16 & 0x7FFF), (int)(r & 0xFFFF), b0, b1);
    }
    if (seed)
        seed_rows(b0, b1);
    for (i = 0; i < shadow_count; i++)  /* after all the ground: kept wherever nearer */
        if (shadow_polys[i].valid)
            fill_shadow(&shadow_polys[i], b0, b1);
    for (i = 0; i < 2 * marking_count; i++)
        if (marking_polys[i].valid)
            fill_marking(&marking_polys[i], b0, b1);
    for (i = 0; i < rx_poly_count; i++)
        fill_receiver(&rx_polys[i], rx_normal[i], b0, b1);
    if (seed && culling)
        least_rows(b0, b1);
}

/* A polygon's span on a row inside it (row0 <= row < row1), as fill_poly finds it: false if none */
static int span_at(const struct poly *q, int row, int32_t *x0, int32_t *x1)
{
    int e;
    *x0 = 0x7FFFFFFF;
    *x1 = -0x7FFFFFFF;
    for (e = 0; e < q->edges; e++)
        if (row >= q->ya[e] && row < q->yb[e]) {
            int32_t x = floor_shift32(q->x16[e] + (row - q->ya[e]) * q->step[e], 16);  /* as fill_poly steps it */
            if (x < *x0) *x0 = x;
            if (x > *x1) *x1 = x;
        }
    return *x1 > *x0;
}

/* A shadow's rows within b0 to b1 - 1, SHADOW_WIDER pixels wider all round than it is drawn (the
 * engine's own projection, in its own fixed point, puts its edges up to two pixels from ours) and 1/64 nearer (its depths, in its own fixed
 * point, are up to a fraction of a percent nearer than ours): its distance wherever there's ground
 * and the shadow is nearer; no light of its own (the ground's under it stays) */
static void fill_shadow(const struct poly *q, int b0, int b1)
{
    int row = q->row0 - SHADOW_WIDER > b0 ? q->row0 - SHADOW_WIDER : b0, d;
    int end = q->row1 + SHADOW_WIDER < b1 ? q->row1 + SHADOW_WIDER : b1;
    for (; row < end; row++) {
        int32_t x0 = 0x7FFFFFFF, x1 = -0x7FFFFFFF, a, b, x;
        uint16_t *out;
        double v, step;
        for (d = -SHADOW_WIDER; d <= SHADOW_WIDER; d++) {
            int r = row + d;
            if (r >= q->row0 && r < q->row1 && span_at(q, r, &a, &b)) {
                if (a < x0) x0 = a;
                if (b > x1) x1 = b;
            }
        }
        if (x1 < x0)
            continue;
        x0 -= SHADOW_WIDER;
        x1 += SHADOW_WIDER;
        if (x0 < 0) x0 = 0;
        if (x1 > view_w) x1 = view_w;
        out = ground + (size_t)row * (size_t)view_stride + x0;
        v = (q->a * x0 + q->b * row + q->c) * SHADOW_NEARER;
        step = q->a * SHADOW_NEARER;
        for (x = x0; x < x1; x++, out++, v += step) {
            uint16_t w = (uint16_t)(v > W_MAX ? W_MAX : v < 1 ? 1 : v);
            if (seed && *out && *out <= v * SHADOW_REACH) {
                uint16_t *s = seed + (out - ground);
                double own = v / SHADOW_NEARER;  /* the shadow's own distance */
                uint32_t back = ((uint32_t)(own > W_MAX ? W_MAX : own) * GROUND_BACK_NUM) >> GROUND_BACK_SHIFT;
                back = back > 1 ? back - 1 : 0;
                if (*s > back)
                    *s = (uint16_t)back;
            }
            if (light_on && *out && w > *out)
                *out = w;
        }
    }
}

/* A flat marking's rows within b0 to b1 - 1, MARKING_WIDER pixels wider all round than it is drawn
 * (as a shadow's): where there's ground no nearer than the marking by its reach (MARKING_BURIED), the ground's
 * distance set MARKING_FARTHER of the marking's, so the marking's own depth is always the nearer */
static void fill_marking(const struct poly *q, int b0, int b1)
{
    int row = q->row0 - MARKING_WIDER > b0 ? q->row0 - MARKING_WIDER : b0, d;
    int end = q->row1 + MARKING_WIDER < b1 ? q->row1 + MARKING_WIDER : b1;
    for (; row < end; row++) {
        int32_t x0 = 0x7FFFFFFF, x1 = -0x7FFFFFFF, a, b, x;
        uint16_t *out;
        double v;
        for (d = -MARKING_WIDER; d <= MARKING_WIDER; d++) {
            int r = row + d;
            if (r >= q->row0 && r < q->row1 && span_at(q, r, &a, &b)) {
                if (a < x0) x0 = a;
                if (b > x1) x1 = b;
            }
        }
        if (x1 < x0)
            continue;
        x0 -= MARKING_WIDER;
        x1 += MARKING_WIDER;
        if (x0 < 0) x0 = 0;
        if (x1 > view_w) x1 = view_w;
        out = ground + (size_t)row * (size_t)view_stride + x0;
        if (brr_markings_lit && row >= q->row0 && row < q->row1 && span_at(q, row, &a, &b)) {
            /* its own pixels with no ground under them (the level leaves it out, as under Kenya's
             * start line): flat ground's light there and the shadows, and its distance, so the
             * compose lights them as the ground round them */
            uint8_t *lo = light + (size_t)row * (size_t)view_stride;
            uint16_t *g = ground + (size_t)row * (size_t)view_stride;
            int32_t xa = a < 0 ? 0 : a, xb = b > view_w ? view_w : b, run = -1;
            double w = q->a * xa + q->b * row + q->c;
            for (x = xa; x <= xb; x++, w += q->a) {
                if (x < xb && !g[x]) {
                    double l = q->la * x + q->lb * row + q->lc, nearer = w * MARKING_NEARER;
                    lo[x] = (uint8_t)(l > 255 ? 255 : l < 0 ? 0 : round_int(l));
                    g[x] = (uint16_t)(nearer > W_MAX ? W_MAX : nearer < 1 ? 1 : nearer);
                    if (run < 0)
                        run = x;
                    if (cfg.debug_light_check == 9)
                        marking_census[3]++;
                } else if (run >= 0) {
                    if (brr_shadow_on)
                        brr_shadow_span(lo + run, run, x, row, q->a, q->b, q->c, NULL);
                    run = -1;
                }
            }
        }
        v = q->a * x0 + q->b * row + q->c;
        for (x = x0; x < x1; x++, out++, v += q->a) {
            double farther = v * MARKING_FARTHER;
            if (cfg.debug_light_check == 9)
                marking_census[!*out ? 0 : *out > v * q->reach ? 1 : 2]++;
            if (*out && *out <= v * q->reach) {
                if (*out > farther) {
                    *out = (uint16_t)(farther < 1 ? 1 : farther);
                    if (seed) {  /* the marking's own depth always passes, as the compose takes it */
                        uint16_t *s = seed + (out - ground);
                        uint32_t back = ((uint32_t)*out * GROUND_BACK_NUM) >> GROUND_BACK_SHIFT;
                        back = back ? back - 1 : 0;
                        if (*s > back)
                            *s = (uint16_t)back;
                    }
                }
                if (brr_markings_lit) {  /* lit as the ground: its pixels count as ground */
                    double nearer = v * MARKING_NEARER;
                    uint16_t w = (uint16_t)(nearer > W_MAX ? W_MAX : nearer < 1 ? 1 : nearer);
                    if (w > *out)
                        *out = w;
                }
            }
        }
    }
}

/* A receiver's face (a ramp's, deck's or platform's), rows b0 to b1 - 1: where it's nearer than
 * the ground and the other receivers, its distance (rx_w: the compose gives the share only where
 * the engine's depth is the face's own) and the share of its light the shadows leave, x 128 (rx_l) */
static void fill_receiver(const struct poly *q, const float *normal, int b0, int b1)
{
    int row = q->row0 > b0 ? q->row0 : b0, end = q->row1 < b1 ? q->row1 : b1;
    double least = brr_light_least() * 128.0;
    uint8_t before[MAX_VIEW_W];
    for (; row < end; row++) {
        int32_t a, b, x, run = -1;
        const uint16_t *g = ground + (size_t)row * (size_t)view_stride;
        uint16_t *rw = rx_w + (size_t)row * (size_t)view_stride;
        uint8_t *lo = rx_l + (size_t)row * (size_t)view_stride;
        double w;
        if (!span_at(q, row, &a, &b))
            continue;
        if (a < 0) a = 0;
        if (b > view_w) b = view_w;
        w = q->a * a + q->b * row + q->c;
        for (x = a; x <= b; x++, w += q->a) {
            if (x < b && w > g[x] && w > rw[x]) {  /* in front of the ground (or none) and the other receivers */
                double l = q->la * x + q->lb * row + q->lc;
                before[x] = (uint8_t)(l > 255 ? 255 : l < 1 ? 1 : round_int(l));
                lo[x] = before[x];
                rw[x] = (uint16_t)(w > W_MAX ? W_MAX : w < 1 ? 1 : w);
                if (run < 0)
                    run = x;
            } else if (run >= 0) {
                int32_t k;
                brr_shadow_span(lo + run, run, x, row, q->a, q->b, q->c, normal);
                for (k = run; k < x; k++) {  /* what's left of its light, as a share */
                    double left = lo[k] < least && before[k] >= least ? least : lo[k];
                    int32_t share = round_int(128.0 * left / before[k]);
                    lo[k] = (uint8_t)(share > 128 ? 128 : share < 0 ? 0 : share);
                }
                run = -1;
            }
        }
    }
}

/* One polygon's rows from row to end - 1, within b0 to b1 - 1 */
static void fill_poly(const struct poly *q, int row, int end, int b0, int b1)
{
    {
        int e, edges;
        int32_t ex[MAX_EDGES];
        if (end <= b0 || row >= b1 || row >= end)
            return;
        if (row < b0) row = b0;
        if (end > b1) end = b1;
        edges = q->edges;
        for (e = 0; e < edges; e++)  /* each edge's x at the first row it's used, 16.16 */
            ex[e] = q->x16[e] + (row > q->ya[e] ? row - q->ya[e] : 0) * q->step[e];
        for (; row < end; row++) {
            int32_t x0 = 0x7FFFFFFF, x1 = -0x7FFFFFFF;
            int k;
            uint16_t *out;
            for (e = 0; e < edges; e++)  /* the edges this row crosses, half-open in y */
                if (row >= q->ya[e] && row < q->yb[e]) {
                    int32_t x = floor_shift32(ex[e], 16);
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    ex[e] += q->step[e];
                }
            if (x0 < 0) x0 = 0;
            if (x1 > view_w) x1 = view_w;
            if (x1 <= x0)
                continue;
            out = ground + (size_t)row * (size_t)view_stride + x0;
            if (light_on) {  /* the light along the row, in 16.16 */
                uint8_t *lo = light + (size_t)row * (size_t)view_stride + x0, *first = lo;
                double start = (q->la * x0 + q->lb * row + q->lc) * 65536.0, step = q->la * 65536.0;
                int32_t acc, inc;
                if (start > 2.0e9) start = 2.0e9;
                if (start < -2.0e9) start = -2.0e9;
                if (step > 1.0e8) step = 1.0e8;
                if (step < -1.0e8) step = -1.0e8;
                acc = round_int(start);
                inc = round_int(step);
                for (k = x1 - x0; k > 0; k--) {
                    int32_t v = acc >> 16;
                    *lo++ = (uint8_t)(v > 255 ? 255 : v < 0 ? 0 : v);
                    acc += inc;
                }
                if (q->shadowed && !q->near_only)  /* the scenery's shadows (shadow.c) */
                    brr_shadow_span(first, x0, x1, row, q->a, q->b, q->c, NULL);
            }
            if (q->near_only) {
                fill16(out, 0xFFFF, (size_t)(x1 - x0));
            } else {
                double start = (q->a * x0 + q->b * row + q->c) * 4096.0, step = q->a * 4096.0;
                int32_t acc, inc, last;
                if (start > 2.0e9) start = 2.0e9;
                if (start < -2.0e9) start = -2.0e9;
                if (step > 1.0e8) step = 1.0e8;
                if (step < -1.0e8) step = -1.0e8;
                acc = round_int(start);
                inc = round_int(step);
                last = acc + inc * (x1 - 1 - x0);
                if (acc >= 4096 && last >= 4096 && acc < (W_MAX + 1) * 4096 && last < (W_MAX + 1) * 4096) {
                    for (k = x1 - x0; k > 0; k--) {  /* in range at both ends, so all along (affine) */
                        *out++ = (uint16_t)(acc >> 12);
                        acc += inc;
                    }
                } else {
                    for (k = x0; k < x1; k++) {
                        int32_t v = acc >> 12;
                        *out++ = (uint16_t)(v > W_MAX ? W_MAX : v < 1 ? 1 : v);
                        acc += inc;
                    }
                }
            }
        }
    }
}

static void triangle(const uint8_t *tri, struct poly *slot, const uint8_t *corner);

/* A slice of the list's ground records made into polygons (on any of the pool's threads) */
static void __cdecl prepare_band(void *ctx, int band, int bands)
{
    int k, k0 = record_count * band / bands, k1 = record_count * (band + 1) / bands;
    (void)ctx;
    for (k = k0; k < k1; k++) {
        int t, index = light_on && corner_light ? record_index(records[k]) : -1;
        triangle(records[k] + 0x0D, &polys[2 * k], index >= 0 ? corner_light + index * 6 : NULL);
        triangle(records[k] + 0x65, &polys[2 * k + 1], index >= 0 ? corner_light + index * 6 + 3 : NULL);
        polys[2 * k].shadowed = polys[2 * k + 1].shadowed = index >= 0 && brr_shadow_on && brr_shadow_square(record_square[index]);
        for (t = 2 * k; t < 2 * k + 2; t++)
            poly_rows[t] = polys[t].valid ? (uint32_t)polys[t].row0 << 16 | (uint32_t)polys[t].row1
                                            | (polys[t].near_only ? 0 : 0x80000000u) : 0;
    }
}

/* A band of the picture's rows (on any of the pool's threads: threads.c) */
static void __cdecl fill_band(void *ctx, int band, int bands)
{
    int b0 = clear_rows * band / bands, b1 = clear_rows * (band + 1) / bands;
    (void)ctx;
    fill16(ground + (size_t)b0 * (size_t)view_stride, 0, (size_t)(b1 - b0) * (size_t)view_stride);
    if (seed && stamps)
        fill16(stamps + (size_t)b0 * (size_t)view_stride, 0, (size_t)(b1 - b0) * (size_t)view_stride);
    if (rx_w)
        fill16(rx_w + (size_t)b0 * (size_t)view_stride, 0, (size_t)(b1 - b0) * (size_t)view_stride);
    fill_rows(b0, b1);
}

/* A ground triangle of the list (the record's polygon at tri): screen corners with the z the
 * hook wrote, or camera-space corners, projected as engine_draw_polygon does (0x441CF0: x *
 * scale / z + centre, divided as whole numbers) and cut at the near plane as clip_edge_near
 * (0x4433F0) does */
static void triangle(const uint8_t *tri, struct poly *slot, const uint8_t *corner)
{
    uint32_t type = *(const uint32_t *)tri;
    const int32_t *v = (const int32_t *)(tri + 0xC);
    int32_t x[4], y[4];
    double z[4], l[4], area;
    int i, n = 0;
    slot->valid = 0;
    if ((type & 0xFF) != 0 && (type & 0xFF) != 3 && (type & 0xFF) != 4)
        return;
    if (!(type & 0x300)) {
        for (i = 0; i < 3; i++) {
            x[i] = v[3 * i];
            y[i] = v[3 * i + 1];
            z[i] = v[3 * i + 2];
            l[i] = corner ? corner[i] : 128;
            if (x[i] > 1000000 || x[i] < -1000000 || y[i] > 1000000 || y[i] < -1000000)
                return;
        }
        n = 3;
    } else if (type & 0x200) {
        int32_t sx = SCALE_X, sy = SCALE_Y, cx = CENTRE_X, cy = CENTRE_Y;
        for (i = 0; i < 3; i++) {
            const int32_t *p = v + 3 * i, *q = v + 3 * ((i + 1) % 3);
            int in_p = p[2] >= NEAR_Z, in_q = q[2] >= NEAR_Z;
            if (in_p) {
                x[n] = p[0] * sx / p[2] + cx;
                y[n] = p[1] * sy / p[2] + cy;
                l[n] = corner ? corner[i] : 128;
                z[n++] = p[2];
            }
            if (in_p != in_q) {
                const int32_t *out = in_p ? q : p, *in = in_p ? p : q;
                int32_t t = round_int(((double)(NEAR_Z - out[2]) * 65536.0) / (double)(in[2] - out[2]) - 0.4999999);
                int32_t nx = round_int(floor_div((double)(in[0] - out[0]) * t)) + out[0];
                int32_t ny = round_int(floor_div((double)(in[1] - out[1]) * t)) + out[1];
                x[n] = nx * sx / (int32_t)NEAR_Z + cx;
                y[n] = ny * sy / (int32_t)NEAR_Z + cy;
                if (corner) {  /* the light where the edge meets the near plane */
                    double l_out = corner[in_p ? (i + 1) % 3 : i], l_in = corner[in_p ? i : (i + 1) % 3];
                    l[n] = l_out + (l_in - l_out) * t / 65536.0;
                } else {
                    l[n] = 128;
                }
                z[n++] = NEAR_Z;
            }
        }
        if (n < 3)
            return;
    } else {
        return;
    }
    for (area = 0, i = 0; i < n; i++)
        area += (double)x[i] * y[(i + 1) % n] - (double)x[(i + 1) % n] * y[i];
    if (area <= 0)
        return;  /* a back face: poly_cull_visible 0x445E20 drops it */
    add_polygon(slot, x, y, z, l, n);
}

/* A shadow triangle (display_list_add_polygon's copy: world corners, type 0x100) made into a
 * polygon as engine_draw_polygon draws it (world_triangle) */
static void world_triangle(const int32_t *v, struct poly *slot);
static void world_triangle_lit(const int32_t *v, struct poly *slot, const uint8_t *lights);
static int front_only;  /* world_triangle_lit: a back face is left out, not turned round (receivers) */

/* This view's receivers (shadow.c) within reach, made into polygons as the engine would draw them
 * (front faces), with their light at each corner as the engine gives it with the hills' shadows
 * (light.c: the ground's model, the face's own normal) */
#define RX_OUTLINE 32  /* a face's corners with those its edges gained (weld.c's outlines: 24 at most) */
static uint8_t rx_light(const float *c, double facing, double flat, double least)
{
    double v = shadows_on ? brr_sun_at(round_int(c[0]), round_int(c[2])) / 256.0 : 1;
    double value = (brr_ground_fill + (1 - brr_ground_fill) * (facing > 0 ? facing : 0) * v) / flat;
    if (value < least)
        value = least;
    value *= 128.0;
    return (uint8_t)(value >= 255 ? 255 : round_int(value));
}

static void receivers(double reach)
{
    const struct brr_rx *faces;
    const volatile int32_t *cam = (const volatile int32_t *)G_camera_position;
    double flat = brr_ground_fill + (1 - brr_ground_fill) * (sun_y > 0.05 ? sun_y : 0.05), least = brr_light_least();
    int n = brr_rx_faces(&faces), i, k;
    rx_views++;
    front_only = 1;
    for (i = 0; i < n && rx_poly_count + RX_OUTLINE <= MAX_RX_POLYS; i++) {
        const struct brr_rx *f = faces + i;
        double ex = f->c[0][0] - cam[0], ey = f->c[0][1] - cam[1], ez = f->c[0][2] - cam[2];
        double nx = f->nx, ny = f->ny, nz = f->nz, length = brr_square_root(nx * nx + ny * ny + nz * nz), facing;
        int32_t corner[BRR_RX_CORNERS][3], tri[9], screen[BRR_RX_CORNERS][3], id[BRR_RX_CORNERS];
        int32_t ring[RX_OUTLINE][3];
        uint8_t lights[BRR_RX_CORNERS], three[3], ring_light[RX_OUTLINE];
        int all = 1, m = 0;
        if (length <= 0 || ex * ex + ey * ey + ez * ez > reach * reach)
            continue;
        if (nx * ex + ny * ey + nz * ez > 0) {  /* out towards the camera, the side drawn */
            nx = -nx;
            ny = -ny;
            nz = -nz;
        }
        facing = (nx * sun_x - ny * sun_y + nz * sun_z) / length;  /* the world's y is down, the sun's up */
        for (k = 0; k < f->n; k++) {
            float c[3];
            c[0] = f->c[k][0];
            c[1] = f->c[k][1];
            c[2] = f->c[k][2];
            if (brr_weld_receiver(c, screen[k], &id[k]) != 2)  /* solid joins: where it's drawn, and its pixel */
                all = 0;
            lights[k] = rx_light(c, facing, flat, least);
            corner[k][0] = round_int(c[0]);
            corner[k][1] = round_int(c[1]);
            corner[k][2] = round_int(c[2]);
        }
        /* with solid joins, the engine's own pixels: the face's outline as drawn, with the corners
         * its edges gained (weld.c, brr_weld_receiver_edge), in screen corners, as a fan */
        for (k = 0; all && k < f->n; k++) {
            float place[RX_OUTLINE][3];
            int32_t got[RX_OUTLINE][3];
            int g, j;
            memcpy(ring[m], screen[k], 12);
            ring_light[m++] = lights[k];
            g = brr_weld_receiver_edge(id[k], id[(k + 1) % f->n], place, got, RX_OUTLINE - m - (f->n - 1 - k));
            if (g < 0) {
                all = 0;
                break;
            }
            for (j = 0; j < g; j++) {
                memcpy(ring[m], got[j], 12);
                ring_light[m++] = rx_light(place[j], facing, flat, least);
            }
        }
        if (all) {
            for (k = 1; k + 1 < m; k++) {
                uint8_t at[0xC + 36];
                int32_t *out = (int32_t *)(at + 0xC);
                *(uint32_t *)at = 0;
                memcpy(out, ring[0], 12);
                memcpy(out + 3, ring[k], 12);
                memcpy(out + 6, ring[k + 1], 12);
                three[0] = ring_light[0];
                three[1] = ring_light[k];
                three[2] = ring_light[k + 1];
                triangle(at, &rx_polys[rx_poly_count], three);
                if (rx_polys[rx_poly_count].valid) {  /* its face's normal too, for the sun's map (shadow.c) */
                    rx_normal[rx_poly_count][0] = (float)(nx / length);
                    rx_normal[rx_poly_count][1] = (float)(ny / length);
                    rx_normal[rx_poly_count][2] = (float)(nz / length);
                    rx_poly_count++;
                }
            }
            rx_faces_drawn++;
            continue;
        }
        for (k = 1; k + 1 < f->n; k++) {  /* otherwise from the corners' places, as engine_draw_polygon projects */
            three[0] = lights[0];
            three[1] = lights[k];
            three[2] = lights[k + 1];
            memcpy(tri, corner[0], 12);
            memcpy(tri + 3, corner[k], 12);
            memcpy(tri + 6, corner[k + 1], 12);
            world_triangle_lit(tri, &rx_polys[rx_poly_count], three);
            if (rx_polys[rx_poly_count].valid) {
                rx_normal[rx_poly_count][0] = (float)(nx / length);
                rx_normal[rx_poly_count][1] = (float)(ny / length);
                rx_normal[rx_poly_count][2] = (float)(nz / length);
                rx_poly_count++;
            }
        }
        rx_faces_drawn++;
    }
    front_only = 0;
}
static void shadow_triangle(const uint8_t *poly, struct poly *slot)
{
    slot->valid = 0;
    if (!poly || *(const uint32_t *)poly != 0x100 || *(const int32_t *)(poly + 8) != 3)
        return;
    world_triangle((const int32_t *)(poly + 0xC), slot);
}

/* A node's level object, if it's a flat marking on the ground (its .FT box at most FLAT_HEIGHT
 * tall, tilted no more than MARKING_TILT): its outline, the box's x and z turned as the engine
 * turns the object, as two polygons into slots; 0 if it isn't one. Russia's start brackets lie
 * pitched on the slope (-256), so tilted ones count too (the director, 2026-12-12: "FIXED, except
 * Russia, oddly"); at whole quarters with no tilt the corners are the same as before */
#define MARKING_TILT 0x1000  /* 22.5 degrees */
static int marking(const uint8_t *obj, struct poly *slots)
{
    const uint8_t *base = *(const uint8_t *const *)G_scenery_objects, *info = *(const uint8_t *const *)G_shape_info, *box;
    int count = *(const uint16_t *)G_scenery_object_count, i;
    int16_t shape, pitch, yaw, roll, lx[4], lz[4];
    int32_t corner[4][3], tri[9], at[3];
    uint8_t lights[4] = {128, 128, 128, 128};
    double sp, cp, sy, cy, sr, cr, m0, m2, m3, m5, m6, m8, reach;
    if (!obj || !base || !info || obj < base || obj >= base + (size_t)count * 39 || (size_t)(obj - base) % 39)
        return 0;
    memcpy(&pitch, obj + 0xC, 2);
    memcpy(&yaw, obj + 0xE, 2);
    memcpy(&roll, obj + 0x10, 2);
    memcpy(&shape, obj + 0x20, 2);
    if (pitch > MARKING_TILT || pitch < -MARKING_TILT || roll > MARKING_TILT || roll < -MARKING_TILT || shape < 0)
        return 0;
    box = info + 0x76 * shape;  /* max x, min x, max y, min y, max z, min z */
    {
        int16_t b[6];
        memcpy(b, box, sizeof b);
        if (b[2] - b[3] > FLAT_HEIGHT || b[0] <= b[1] || b[4] <= b[5])
            return 0;
        lx[0] = b[1]; lz[0] = b[5];
        lx[1] = b[0]; lz[1] = b[5];
        lx[2] = b[0]; lz[2] = b[4];
        lx[3] = b[1]; lz[3] = b[4];
    }
    /* rotation_matrix 0x446670's matrix (world = M x local; brr_rotation_fine, angles.c), its x and z columns */
    sp = brr_sine_units(pitch); cp = brr_sine_units(pitch + 0x4000);
    sy = brr_sine_units(yaw);   cy = brr_sine_units(yaw + 0x4000);
    sr = brr_sine_units(roll);  cr = brr_sine_units(roll + 0x4000);
    m0 = sy * sr * sp + cy * cr; m2 = cp * sy;
    m3 = -cp * sr;               m5 = sp;
    m6 = sp * cy * sr - sy * cr; m8 = cp * cy;
    memcpy(at, obj, sizeof at);
    for (i = 0; i < 4; i++) {
        double x = m0 * lx[i] + m2 * lz[i], y = m3 * lx[i] + m5 * lz[i], z = m6 * lx[i] + m8 * lz[i];
        corner[i][0] = at[0] + (int32_t)(x < 0 ? x - 0.5 : x + 0.5);
        corner[i][1] = at[1] + (int32_t)(y < 0 ? y - 0.5 : y + 0.5);
        corner[i][2] = at[2] + (int32_t)(z < 0 ? z - 0.5 : z + 0.5);
    }
    {   /* the camera's height above the marking's plane, and so its reach (MARKING_BURIED) */
        const volatile int32_t *cam = (const volatile int32_t *)G_camera_position;
        double ux = corner[1][0] - corner[0][0], uy = corner[1][1] - corner[0][1], uz = corner[1][2] - corner[0][2];
        double vx = corner[2][0] - corner[0][0], vy = corner[2][1] - corner[0][1], vz = corner[2][2] - corner[0][2];
        double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        double length = brr_square_root(nx * nx + ny * ny + nz * nz), h;
        h = length > 0 ? ((cam[0] - corner[0][0]) * nx + (cam[1] - corner[0][1]) * ny + (cam[2] - corner[0][2]) * nz) / length : 0;
        if (h < 0)
            h = -h;
        reach = h > MARKING_BURIED ? 1.0 / (1.0 - MARKING_BURIED / h) : MARKING_REACH_MOST;
        if (reach > MARKING_REACH_MOST)
            reach = MARKING_REACH_MOST;
    }
    if (brr_markings_lit)  /* flat ground's light at its corners, for its pixels with no ground under them */
        for (i = 0; i < 4; i++)
            lights[i] = flat_light_at(corner[i][0], corner[i][2]);
    for (i = 0; i < 2; i++) {  /* corners 0 1 2 and 0 2 3 */
        uint8_t three[3];
        three[0] = lights[0];
        three[1] = lights[1 + i];
        three[2] = lights[2 + i];
        memcpy(tri, corner[0], 12);
        memcpy(tri + 3, corner[1 + i], 12);
        memcpy(tri + 6, corner[2 + i], 12);
        world_triangle_lit(tri, &slots[i], brr_markings_lit ? three : NULL);
        slots[i].reach = reach;
    }
    return slots[0].valid || slots[1].valid;
}

/* Three world corners (x, y, z each) made into a polygon as engine_draw_polygon draws a world
 * polygon: each less the camera's position, through the camera's matrix (its rows' lengths taken
 * out: world units, as the ground's camera-space corners are), then cut at the near plane and
 * projected as those are; either winding */
static void world_triangle_lit(const int32_t *v, struct poly *slot, const uint8_t *lights);
static void world_triangle(const int32_t *v, struct poly *slot)
{
    world_triangle_lit(v, slot, NULL);
}


/* ... with a light at each corner (ground lighting's units, x 128), or none */
static void world_triangle_lit(const int32_t *v, struct poly *slot, const uint8_t *lights)
{
    const volatile int32_t *m = (const volatile int32_t *)G_camera_matrix, *cam = (const volatile int32_t *)G_camera_position;
    uint8_t view[0xC + 36], swapped[3];
    int32_t *out = (int32_t *)(view + 0xC);
    double len[3];
    int i, r;
    slot->valid = 0;
    for (r = 0; r < 3; r++) {
        len[r] = brr_square_root((double)m[3 * r] * m[3 * r] + (double)m[3 * r + 1] * m[3 * r + 1]
                                 + (double)m[3 * r + 2] * m[3 * r + 2]);
        if (len[r] <= 0)
            return;
    }
    for (i = 0; i < 3; i++) {
        double rx = (double)v[3 * i] - cam[0], ry = (double)v[3 * i + 1] - cam[1], rz = (double)v[3 * i + 2] - cam[2];
        for (r = 0; r < 3; r++)
            out[3 * i + r] = round_int((m[3 * r] * rx + m[3 * r + 1] * ry + m[3 * r + 2] * rz) / len[r]);
    }
    *(uint32_t *)view = 0x200;
    triangle(view, slot, lights);
    if (!slot->valid && !front_only) {  /* wound the other way (the fan of the outline vehicle_draw_shadow picks): the depth it leaves counts too */
        for (r = 0; r < 3; r++) {
            int32_t t = out[3 + r];
            out[3 + r] = out[6 + r];
            out[6 + r] = t;
        }
        if (lights) {
            swapped[0] = lights[0];
            swapped[1] = lights[2];
            swapped[2] = lights[1];
        }
        triangle(view, slot, lights ? swapped : NULL);
    }
}

/* depth_on: the list relinked with every ground square first (in its order), then the rest (in
 * theirs); nothing if the list doesn't end where it should */
static void ground_first(void)
{
    uint8_t *node, *next, *g_first = NULL, *g_last = NULL, *o_first = NULL, *o_last = NULL, *chain_first, *chain_last;
    int count = 0;
    for (node = *(uint8_t **)(LIST_SENTINEL + 4); node && node != LIST_SENTINEL && count < LIST_MAX_NODES;
         node = *(uint8_t **)(node + 4))
        count++;
    if (node != LIST_SENTINEL)
        return;
    for (node = *(uint8_t **)(LIST_SENTINEL + 4); node != LIST_SENTINEL; node = next) {
        next = *(uint8_t **)(node + 4);
        if (node[0xC] == 7) {
            *(uint8_t **)(node + 8) = g_last;
            if (g_last)
                *(uint8_t **)(g_last + 4) = node;
            else
                g_first = node;
            g_last = node;
        } else {
            *(uint8_t **)(node + 8) = o_last;
            if (o_last)
                *(uint8_t **)(o_last + 4) = node;
            else
                o_first = node;
            o_last = node;
        }
    }
    if (g_last && o_first) {
        *(uint8_t **)(g_last + 4) = o_first;
        *(uint8_t **)(o_first + 8) = g_last;
    }
    chain_first = g_first ? g_first : o_first;
    chain_last = o_last ? o_last : g_last;
    if (!chain_first)
        return;
    *(uint8_t **)(chain_first + 8) = LIST_SENTINEL;
    *(uint8_t **)(chain_last + 4) = LIST_SENTINEL;
    *(uint8_t **)(LIST_SENTINEL + 4) = chain_first;
    *(uint8_t **)(LIST_SENTINEL + 8) = chain_last;
}

/* Site display_list_call, before display_list_draw (after horizon culling): the ground's
 * distances, in the order the list paints it */
void __cdecl brr_fog_pass(void)
{
    uint8_t *node;
    int r1, r0, count = 0, far_passes = brr_far_distance > 0, depth = DETAIL_LEVEL;
    size_t need;
    int64_t started = brr_qpc();
    seed = NULL;
    seeded = 0;
    culling = 0;
    if (!this_view)
        return;
    view_w = VIEW_W;
    view_h = VIEW_H;
    view_stride = VIEW_STRIDE;
    precise_clip = brr_fix_on(FIX_precise_3d) == 1;
    precise_edges = brr_fix_on(FIX_close_gaps) == 1;
    scale_x = SCALE_X;
    scale_y = SCALE_Y;
    centre_x = CENTRE_X;
    centre_y = CENTRE_Y;
    if (light_on)
        brr_shadow_view(scale_x, scale_y, centre_x, centre_y);  /* the scenery's shadows (shadow.c) */
    view_offset = SPLIT_SCREEN && VIEW_PICTURE > VIEW_BUFFER ? (size_t)(VIEW_PICTURE - VIEW_BUFFER) : 0;
    need = view_offset + (size_t)view_stride * (size_t)view_h;
    if (view_w <= 0 || view_h <= 0 || view_w > MAX_VIEW_W || view_stride < view_w || scale_x <= 0 || scale_y <= 0
        || depth <= 2)
        return;
    if (!polys) {
        polys = (struct poly *)HeapAlloc(GetProcessHeap(), 0, sizeof *polys * (size_t)(2 * BRR_RECORDS));
        records = (uint8_t **)HeapAlloc(GetProcessHeap(), 0, sizeof *records * (size_t)BRR_RECORDS);
        poly_rows = (uint32_t *)HeapAlloc(GetProcessHeap(), 0, sizeof *poly_rows * (size_t)(2 * BRR_RECORDS));
        if (!polys || !records || !poly_rows) {
            polys = NULL;
            return;
        }
    }
    if (need > capacity) {
        if (ground_all)
            HeapFree(GetProcessHeap(), 0, ground_all);
        if (snap_all)
            HeapFree(GetProcessHeap(), 0, snap_all);
        if (light_all)
            HeapFree(GetProcessHeap(), 0, light_all);
        if (rx_w_all)
            HeapFree(GetProcessHeap(), 0, rx_w_all);
        if (rx_l_all)
            HeapFree(GetProcessHeap(), 0, rx_l_all);
        rx_w_all = NULL;
        rx_l_all = NULL;
        dirty_rows[0] = dirty_rows[1] = 1 << 15;
        if (stamps_all)
            HeapFree(GetProcessHeap(), 0, stamps_all);
        ground_all = (uint16_t *)HeapAlloc(GetProcessHeap(), 0, need * 2);
        snap_all = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, need);
        light_all = light_on ? (uint8_t *)HeapAlloc(GetProcessHeap(), 0, need) : NULL;
        if (light_on) {  /* zeroed: rows no band has cleared yet hold no receivers */
            rx_w_all = (uint16_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, need * 2);
            rx_l_all = (uint8_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, need);
        }
        stamps_all = brr_cracks_wanted() ? (uint16_t *)HeapAlloc(GetProcessHeap(), 0, need * 2) : NULL;
        capacity = ground_all && snap_all && (light_all || !light_on) && ((rx_w_all && rx_l_all) || !light_on)
                   && (stamps_all || !brr_cracks_wanted()) ? need : 0;
        if (!capacity)
            return;
    }
    if (light_on && !corner_light) {
        corner_light = (uint8_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (size_t)BRR_RECORDS * 6);
        record_square = (uint16_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (size_t)BRR_RECORDS * 2);
        if (!corner_light || !record_square) {
            corner_light = NULL;
            return;
        }
    }
    if (SPLIT_SCREEN && need > depth_capacity) {
        if (depth_all)
            HeapFree(GetProcessHeap(), 0, depth_all);
        depth_all = (uint16_t *)HeapAlloc(GetProcessHeap(), 0, need * 2);
        depth_capacity = depth_all ? need : 0;
        if (!depth_capacity)
            return;
    }
    ground = ground_all + view_offset;
    light = light_all ? light_all + view_offset : NULL;
    rx_w = light_all && rx_w_all ? rx_w_all + view_offset : NULL;
    rx_l = light_all && rx_l_all ? rx_l_all + view_offset : NULL;
    stamps = stamps_all ? stamps_all + view_offset : NULL;
    /* full at the edge: the far passes keep squares whose centre is within the distance (a
     * square's nearest part 106 units nearer), the game's rings end 1 square either side of it */
    r1 = far_passes ? depth * 512 - 192 : depth * 512 - 768;
    r0 = (int)(r1 * FOG_START);
    if (r0 != table_r0 || r1 != table_r1)
        make_table(r0, r1);
    z_start = r0;
    record_count = shadow_count = marking_count = 0;
    brr_markings_lit = light_on && brr_light_on;
    for (node = *(uint8_t **)(LIST_SENTINEL + 4); node && node != LIST_SENTINEL && count < LIST_MAX_NODES;
         node = *(uint8_t **)(node + 4), count++)
        if (node[0xC] == 7 && record_count < BRR_RECORDS)
            records[record_count++] = node;
        else if (node[0xC] == 2 && (light_on || depth_on) && shadow_count < MAX_SHADOWS)
            shadow_triangle(*(const uint8_t **)(node + 0xD), &shadow_polys[shadow_count++]);
        else if (node[0xC] <= 5 && node[0xC] != 1 && node[0xC] != 2 && (light_on || depth_on) && marking_count < MAX_MARKINGS
                 && marking(*(const uint8_t **)(node + 0xD), &marking_polys[2 * marking_count])) {
            const int32_t *at = *(const int32_t **)(node + 0xD);
            brr_marking_xz[2 * marking_count] = at[0];
            brr_marking_xz[2 * marking_count + 1] = at[2];
            marking_count++;
        }
    brr_marking_n = marking_count;
    rx_poly_count = 0;
    if (light_on && brr_shadow_on && cfg.ramp_shadows)
        receivers(r1);
    if (cfg.debug_light_check == 9) {
        static uint32_t rx_logged;
        const struct brr_rx *f_;
        if (rx_logged++ % 60 == 0)
            brr_log("receivers: %d faces known, %lu drawn over %lu views, %d polygons this view (shadows %d, light %d)",
                    brr_rx_faces(&f_), (unsigned long)rx_faces_drawn, (unsigned long)rx_views, rx_poly_count,
                    (int)brr_shadow_on, light_on);
    }
    if (cfg.debug_light_check == 9) {  /* the markings found, once a second or so */
        static uint32_t views;
        int i;
        if (views++ % 60 == 0) {
            brr_log("markings' pixels: no ground under %lu, ground in front %lu, marked %lu; lit here with no ground %lu",
                    (unsigned long)marking_census[0], (unsigned long)marking_census[1], (unsigned long)marking_census[2],
                    (unsigned long)marking_census[3]);
            marking_census[0] = marking_census[1] = marking_census[2] = marking_census[3] = 0;
            for (i = 0; i < marking_count; i++)
                brr_log("marking %d: at %ld, %ld; polygons %d (rows %d-%d) and %d (rows %d-%d)", i,
                        (long)brr_marking_xz[2 * i], (long)brr_marking_xz[2 * i + 1],
                        marking_polys[2 * i].valid, marking_polys[2 * i].row0, marking_polys[2 * i].row1,
                        marking_polys[2 * i + 1].valid, marking_polys[2 * i + 1].row0, marking_polys[2 * i + 1].row1);
        }
    }
    {
        int bands = brr_threads_bands(), k, strips = (view_w + STRIP - 1) / STRIP, b;
        int64_t filling;
        if (bands > view_h / 8)
            bands = view_h / 8 > 0 ? view_h / 8 : 1;
        brr_threads_run(bands > record_count ? (record_count > 0 ? record_count : 1) : bands, prepare_band, NULL);
        /* far things stand on the far ground, which the camera sees above the near ground: the
         * fog can reach down to the lowest row of any polygon beyond its start, and no further
         * (a margin for the neighbours' fallback) */
        fog_rows = 0;
        memset(strip_low, 0, sizeof strip_low);
        for (k = 0, polys_drawn = 0; k < 2 * record_count; k++) {
            uint32_t r = poly_rows[k];
            int low = (int)(r & 0xFFFF), s0, s1;
            polys_drawn += r != 0;
            if (!(r & 0x80000000u))
                continue;
            if (low > fog_rows)
                fog_rows = low;
            s0 = polys[k].x_min / STRIP - 1;  /* a strip either side, for the neighbours' fallback */
            s1 = polys[k].x_max / STRIP + 1;
            if (s0 < 0) s0 = 0;
            if (s1 >= strips) s1 = strips - 1;
            for (b = s0; b <= s1; b++)
                if (strip_low[b] < low)
                    strip_low[b] = low;
        }
        fog_rows = fog_rows ? (fog_rows + 2 < view_h ? fog_rows + 2 : view_h) : 0;
        if (light_on || depth_on)
            fog_rows = view_h;  /* ground lighting, the depth: every row, near ground with its own distance */
        /* near ground needn't be recorded below everything far in its columns */
        for (k = 0; k < 2 * record_count && !light_on && !depth_on; k++) {
            uint32_t r = poly_rows[k];
            int row0 = (int)(r >> 16 & 0x7FFF), row1 = (int)(r & 0xFFFF), s0, s1, low = 0;
            if (!r || (r & 0x80000000u))
                continue;
            s0 = polys[k].x_min / STRIP;
            s1 = polys[k].x_max / STRIP;
            if (s0 < 0) s0 = 0;
            if (s1 >= strips) s1 = strips - 1;
            for (b = s0; b <= s1; b++)
                if (strip_low[b] > low)
                    low = strip_low[b];
            low += 2;
            if (row1 > low)
                row1 = low;
            poly_rows[k] = row1 > row0 ? (uint32_t)row0 << 16 | (uint32_t)row1 : 0;
        }
        clear_rows = dirty_rows[slot] > fog_rows ? dirty_rows[slot] : fog_rows;
        if (clear_rows > view_h)
            clear_rows = view_h;
        dirty_rows[slot] = fog_rows;
        timed_triangles += (uint32_t)polys_drawn;
        filling = brr_qpc();
        if (bands > clear_rows / 8)
            bands = clear_rows / 8 > 0 ? clear_rows / 8 : 1;
        seed = depth_on && DEPTH_BUFFER && clear_rows == view_h ? DEPTH_BUFFER : NULL;
        culling = 0;
        if (seed && cfg.ground_culling && (cfg.ground_culling != 2 || (cull_turn ^= 1))) {
            size_t want;
            least_strips = (view_w + (1 << LEAST_SHIFT) - 1) >> LEAST_SHIFT;
            want = (size_t)least_strips * (size_t)view_h;
            if (want > least_capacity) {
                if (least)
                    HeapFree(GetProcessHeap(), 0, least);
                least = (uint16_t *)HeapAlloc(GetProcessHeap(), 0, want * 2);
                least_capacity = least ? want : 0;
            }
            culling = least != NULL;
        }
        if (clear_rows > 0)
            brr_threads_run(bands, fill_band, NULL);
        t_fill += brr_qpc() - filling;
        if (seed) {
            ground_first();
            seeded = 1;
            seeded_frames++;
            if (culling) {
                int64_t c = brr_qpc();
                brr_ground_cull(least, least_strips, LEAST_SHIFT, &cull_tested, &cull_culled);
                cull_views++;
                t_cull += brr_qpc() - c;
            }
            if (stamps && cfg.close_gaps) {
                stamp_lo = (uint32_t)VIEW_PICTURE;
                stamp_hi = stamp_lo + (uint32_t)view_stride * (uint32_t)view_h;
                stamp_id = 0;
                brr_stamp_live = 1;
            }
        }
        seed = NULL;
    }
    if (frames_logged < 3 || (cells_unmatched && !unmatched_logged)) {
        frames_logged++;
        unmatched_logged = cells_unmatched != 0;
        brr_log("fog: %dx%d view, fog from %d to %d units deep (draw distance %d squares%s); %lu ground squares; "
                "%lu corners not found so far", view_w, view_h, r0, r1, depth, far_passes ? ", far passes" : "",
                (unsigned long)cells, (unsigned long)cells_unmatched);
    }
    cells = 0;
    t_pass += brr_qpc() - started;
    list_start = brr_qpc();
}

/* ---- hairline cracks: each band's fills found first (reading only), then made ----
 * Which piece drew each pixel: while the list is painted (stamp_live), the span routines are
 * wrapped (shade.c, brr_stamp_setup) so each polygon's pixels take the current node's stamp in a
 * buffer laid out as the picture, see-through texels included: a level object's index + 1, or
 * STAMP_OTHER for anything else (vehicles and their parts, effects); 0 where nothing but the ground
 * was painted. The node is the one display_list_draw reads the darkening for (ESI at the sites
 * fade_*, thunks.asm), every object node; a shadow or an effect between keeps the one before. */
#define CRACK_BANDS     64
#define CRACKS_PER_BAND 4096
#define CRACK_SIMILAR(lo, hi) ((lo) * 4 >= (hi) * 3)    /* the two sides at about the same distance */
#define CRACK_SEAM(lo, hi)    ((lo) * 4 >= (hi))        /* sky between two pieces: deep in a tunnel, where its walls
                                                         * are seen edge on, neighbouring pixels can be 1.5 times apart */
#define CRACK_FARTHER(n, lo)  ((n) * 8 < (lo) * 7)       /* this pixel clearly farther than the nearer side */
#define STAMP_OTHER     0xFFFFu
#define OWNER_NONE      0x10000u
#define OWNER_GROUND    0x10001u
static uint32_t *crack_fills;  /* per band: (pixel, the neighbour it takes) pairs */
static int crack_counts[CRACK_BANDS];
static uint32_t crack_total, crack_frames, crack_sky;
static const uint8_t *crack_picture;
static const uint16_t *crack_depth;
static int crack_bands;

/* [debug] crack_off=2 (tests): the fills marked in the 8-bit picture with colour 254, which no
 * palette of the game's uses (Windows' own, 246-254), for fault-scan's pictures to find */
#define CRACK_MARKER 254

int brr_cracks_wanted(void)
{
    /* solid joins (weld.c) leave none to fill; with crack_off=2 the cracks left are marked (tests) */
    return brr_fog_active && cfg.ground_depth && cfg.close_gaps && brr_renderer_active
           && (!brr_weld_wanted() || cfg.debug_crack_off == 2);
}

/* thunks.asm, sites fade_* during the list's painting: the node about to be drawn */
void __cdecl brr_stamp_node(const uint8_t *node)
{
    const uint8_t *base = *(const uint8_t *const *)G_scenery_objects, *item;
    int count = *(const uint16_t *)G_scenery_object_count;
    if (!node)
        return;
    item = *(const uint8_t *const *)(node + 0xD);
    if (base && item >= base && item < base + (size_t)count * 39 && (size_t)(item - base) % 39 == 0)
        stamp_id = (uint32_t)((item - base) / 39) + 1;
    else
        stamp_id = STAMP_OTHER;
}

/* shade.c's wrapper of every span routine: this polygon's pixels take the current stamp (EAX the
 * rows left in 16.16, ESI and EBP the left and right edge records, EDI the first row's start) */
void __cdecl brr_stamp_span(int32_t rows, const uint8_t *left, const uint8_t *row, const uint8_t *right)
{
    uint32_t a = (uint32_t)row, id = stamp_id;
    int32_t lx, rx;
    if (!brr_stamp_live || !id || a < stamp_lo || a >= stamp_hi)
        return;
    lx = *(const int32_t *)(left + 0x18);
    rx = *(const int32_t *)(right + 0x18);
    for (;;) {
        int32_t x0 = lx >> 16, x1 = rx >> 16;
        if (a >= stamp_hi)
            break;
        if (x0 < 0) x0 = 0;
        if (x1 > view_w) x1 = view_w;
        if (x1 > x0) {
            uint16_t *o = stamps + (a - stamp_lo) + (uint32_t)x0;
            int32_t k;
            for (k = x1 - x0; k > 0; k--)
                *o++ = (uint16_t)id;
        }
        lx += *(const int32_t *)left;
        rx += *(const int32_t *)right;
        a += (uint32_t)view_stride;
        rows = (int32_t)((uint32_t)rows - 0x10000u);
        if (rows < 0)
            break;
        if ((int32_t)((uint32_t)rows - *(const uint32_t *)(left + 0x30)) < 0) {
            left += 0x34;
            lx = *(const int32_t *)(left + 0x18);
        }
        if ((int32_t)((uint32_t)rows - *(const uint32_t *)(right + 0x30)) < 0) {
            right += 0x34;
            rx = *(const int32_t *)(right + 0x18);
        }
    }
}

static uint32_t nearness(size_t at)
{
    uint32_t g = ground[at], d = (uint32_t)crack_depth[at] << 3;
    return g > d ? g : d;
}

/* What a pixel shows: a level object (its stamp), the ground in front of everything (OWNER_GROUND),
 * or something else (a vehicle, an effect, the sky: OWNER_NONE) */
static uint32_t owner(size_t at)
{
    uint32_t s = stamps[at];
    if (s && s != STAMP_OTHER)
        return s;
    if (!s && ground[at] && ground[at] >= (uint32_t)crack_depth[at] << 3)
        return OWNER_GROUND;
    return OWNER_NONE;
}

/* Whether the pixel at `at` (nearness n, which no object covered) is a crack between the pixels a
 * and b: two different pieces (or one tunnel piece's own polygons), or a piece and the ground with
 * the sky showing between (not the ground beyond, as under a fence's bottom rail), at about the
 * same distance (the sky between pieces: within 4 times), this pixel clearly farther; 1, and the
 * nearer of the two in *source */
/* Whether a stamp is a tunnel's piece (classes 19, 20, 27): their models have no gaps on purpose,
 * so a crack between a piece's own polygons is one too (Hawaii's sections, seen from outside) */
static int tunnel_stamp(uint32_t s)
{
    const uint8_t *base = *(const uint8_t *const *)G_scenery_objects;
    int count = *(const uint16_t *)G_scenery_object_count;
    int16_t kind;
    if (!base || !s || s > (uint32_t)count)
        return 0;
    memcpy(&kind, base + (size_t)(s - 1) * 39 + 0x22, 2);
    return kind == 19 || kind == 20 || kind == 27;
}

static int crack_between(uint32_t n, size_t a, size_t b, uint32_t *source)
{
    uint32_t oa = owner(a), ob = owner(b), na, nb, lo, hi;
    if (oa == OWNER_NONE || ob == OWNER_NONE || (oa == ob && (oa == OWNER_GROUND || !tunnel_stamp(oa))))
        return 0;
    if ((oa == OWNER_GROUND || ob == OWNER_GROUND) && n)
        return 0;
    na = nearness(a);
    nb = nearness(b);
    lo = na < nb ? na : nb;
    hi = na < nb ? nb : na;
    if (!lo || (n && !CRACK_FARTHER(n, lo)))
        return 0;
    if (!(n || oa == OWNER_GROUND || ob == OWNER_GROUND ? CRACK_SIMILAR(lo, hi) : CRACK_SEAM(lo, hi)))
        return 0;
    *source = (uint32_t)(na >= nb ? a : b);
    return 1;
}

static void __cdecl crack_band(void *ctx, int band, int bands)
{
    int y0 = view_h * band / bands, y1 = view_h * (band + 1) / bands, y, x, count = 0;
    uint32_t *out = crack_fills + (size_t)band * CRACKS_PER_BAND * 2;
    size_t s = (size_t)view_stride;
    (void)ctx;
    for (y = y0 < 1 ? 1 : y0; y < y1 && y < view_h - 1 && count < CRACKS_PER_BAND; y++) {
        const uint16_t *st = stamps + (size_t)y * s, *up = st - s, *down = st + s;
        for (x = 1; x < view_w - 1 && count < CRACKS_PER_BAND; x++) {
            size_t at = (size_t)y * s + (size_t)x;
            uint32_t n, from;
            if (st[x]) {  /* an object covered it (a see-through texel included): not a crack, but */
                size_t k;
                /* a lone see-through texel of a tunnel's piece, as the texture's edge is sampled
                 * along a polygon's edge (Italy's mouths: dotted lines of sky down their sloping
                 * sides), takes a neighbour's: at most one of its four neighbours sky, the
                 * neighbour drawn by the same piece; tunnels have no see-through parts on purpose
                 * that small (a bigger see-through area, two or more sky neighbours a pixel, stays) */
                if (crack_picture[at] != SKY_MARKER
                    || (crack_picture[at - 1] == SKY_MARKER) + (crack_picture[at + 1] == SKY_MARKER)
                       + (crack_picture[at - s] == SKY_MARKER) + (crack_picture[at + s] == SKY_MARKER) > 1
                    || !tunnel_stamp(st[x]))
                    continue;
                k = st[x - 1] == st[x] && crack_picture[at - 1] != SKY_MARKER ? at - 1
                    : st[x + 1] == st[x] && crack_picture[at + 1] != SKY_MARKER ? at + 1
                    : up[x] == st[x] && crack_picture[at - s] != SKY_MARKER ? at - s
                    : down[x] == st[x] && crack_picture[at + s] != SKY_MARKER ? at + s : at;
                if (k != at) {
                    out[2 * count] = (uint32_t)at;
                    out[2 * count + 1] = (uint32_t)k;
                    count++;
                }
                continue;
            }
            if (!(st[x - 1] | st[x + 1] | up[x] | down[x]))
                continue;  /* no piece beside it */
            n = nearness(at);
            if (!n && crack_picture[at] != SKY_MARKER)
                continue;  /* no distance but not the sky: a model's line, an edge pixel */
            if (crack_between(n, at - 1, at + 1, &from) || crack_between(n, at - s, at + s, &from)) {
                out[2 * count] = (uint32_t)at;
                out[2 * count + 1] = from;
                count++;
            }
        }
    }
    crack_counts[band] = count;
}

/* [debug] crack_off=2: the fills painted in the marker colour, after the picture's copy, so the
 * compose leaves them as the palette has it */
static void mark_cracks(void)
{
    uint8_t *picture = VIEW_PICTURE;
    int b, i;
    for (b = 0; b < crack_bands; b++) {
        const uint32_t *f = crack_fills + (size_t)b * CRACKS_PER_BAND * 2;
        for (i = 0; i < crack_counts[b]; i++)
            picture[f[2 * i]] = CRACK_MARKER;
    }
}

static void fill_cracks(void)
{
    uint8_t *picture = VIEW_PICTURE;
    uint16_t *depth = DEPTH_BUFFER, *side = NULL, *drawn = NULL;
    int bands = brr_threads_bands(), b, i;
    if (!picture || !depth || !stamps)
        return;
    if (!crack_fills) {
        crack_fills = (uint32_t *)HeapAlloc(GetProcessHeap(), 0, sizeof *crack_fills * CRACK_BANDS * CRACKS_PER_BAND * 2);
        if (!crack_fills)
            return;
    }
    if (bands > CRACK_BANDS)
        bands = CRACK_BANDS;
    if (bands > view_h / 8)
        bands = view_h / 8 > 0 ? view_h / 8 : 1;
    crack_picture = picture;
    crack_depth = depth;
    crack_bands = bands;
    brr_threads_run(bands, crack_band, NULL);
    {   /* the smooth-shading words, laid out as the picture (shade.c) */
        const uint16_t *row = brr_shade_row(picture, view_w);
        if (row) {
            side = (uint16_t *)row;
            drawn = (uint16_t *)((uint8_t *)side + brr_shade_depths_delta);
        }
    }
    for (b = 0; b < bands; b++) {
        const uint32_t *f = crack_fills + (size_t)b * CRACKS_PER_BAND * 2;
        for (i = 0; i < crack_counts[b]; i++) {
            uint32_t at = f[2 * i], from = f[2 * i + 1];
            static int crack_logs = 200;
            if ((cfg.debug_weld_check & 16) && crack_logs > 0) {  /* tests: what each crack left showed */
                size_t s = (size_t)view_stride;
                crack_logs--;
                brr_log("crack: tick %ld at %lu,%lu: colour %d%s, ground %u, depth %u; stamps %u %u | %u %u, "
                        "depths %u %u | %u %u, grounds %u %u | %u %u", (long)*GAME_TICK_COUNT,
                        (unsigned long)(at % s), (unsigned long)(at / s), picture[at],
                        picture[at] == SKY_MARKER ? " (sky)" : "", ground[at], depth[at], stamps[at - 1],
                        stamps[at + 1], stamps[at - s], stamps[at + s], depth[at - 1], depth[at + 1], depth[at - s],
                        depth[at + s], ground[at - 1], ground[at + 1], ground[at - s], ground[at + s]);
            }
            crack_sky += picture[at] == SKY_MARKER;
            picture[at] = picture[from];
            depth[at] = depth[from];
            ground[at] = ground[from];
            if (light)
                light[at] = light[from];
            if (side) {
                side[at] = side[from];
                drawn[at] = drawn[from];
            }
        }
        crack_total += (uint32_t)crack_counts[b];
    }
    crack_frames++;
}

/* After display_list_draw: the picture as the list left it; the frame is ready */
void __cdecl brr_fog_drawn(void)
{
    int64_t started = brr_qpc();
    int w, h, vh;
    brr_stamp_live = 0;
    if (seeded) {  /* display_list_draw's time, with or without the culling */
        t_list[culling] += started - list_start;
        list_views[culling]++;
    }
    if (!this_view || !capacity || view_w != VIEW_W || view_h != VIEW_H)
        return;
    if (seeded && stamps && cfg.close_gaps && cfg.debug_crack_off != 1) {
        int64_t cracking = brr_qpc();
        fill_cracks();
        t_cracks += brr_qpc() - cracking;
    }
    memcpy(snap_all + view_offset, VIEW_PICTURE, (size_t)view_stride * (size_t)fog_rows);
    if (seeded && stamps && cfg.close_gaps && cfg.debug_crack_off == 2 && crack_fills)
        mark_cracks();
    if (SPLIT_SCREEN) {  /* the next view's depths go to the same place */
        if (!depth_capacity || !DEPTH_BUFFER || !brr_split_picture(&w, &h, &vh))
            return;
        memcpy(depth_all + view_offset, DEPTH_BUFFER, (size_t)view_stride * (size_t)fog_rows * 2);
        frame.picture = VIEW_BUFFER;
        frame.depth = depth_all;
        frame.w = w;
        frame.h = h;
    } else {
        frame.picture = VIEW_PICTURE;
        frame.depth = DEPTH_BUFFER;
        frame.w = view_w;
        frame.h = view_h;
    }
    t_copy += brr_qpc() - started;
    timed_frames++;
    frame.stride = view_stride;
    frame.drawn[slot] = 1;
    frame.top[slot] = (int)(view_offset / (size_t)view_stride);
    frame.rows[slot] = fog_rows;
    if (slot == 0)
        frame.serial++;
    frame.valid = frame.depth != NULL;
    if (cfg.debug_fog_log > 0 && frame.valid && *GAME_TICK_COUNT >= cfg.debug_shot_tick) {  /* tests: from shot_tick's frame */
        static const int at[7][2] = {{50, 85}, {78, 62}, {50, 50}, {25, 40}, {85, 30}, {32, 35}, {35, 34}};
        int i;
        cfg.debug_fog_log--;
        for (i = 0; i < 7; i++) {
            int x = view_w * at[i][0] / 100, y = view_h * at[i][1] / 100;
            size_t k = (size_t)y * (size_t)view_stride + (size_t)x;
            uint32_t g = ground[k], d = frame.depth[view_offset + k];
            uint32_t w = g > d * 8 ? g : d * 8;
            brr_log("fog check: pixel %d,%d colour %u: ground %lu, depth %lu (x 8: %lu): fog %u", x, y,
                    (unsigned)snap_all[view_offset + k], (unsigned long)g, (unsigned long)d, (unsigned long)d * 8,
                    w < 65536 ? (unsigned)table[w] : 0u);
        }
    }
}

uint32_t brr_fog_serial(void)
{
    return frame.valid ? frame.serial : 0;
}

/* For render.c: the fog of the picture at origin (w x h, rows pitch apart), if it's the race
 * view the passes above saw */
int brr_fog_frame(const uint8_t *origin, int w, int h, int pitch, struct brr_fog_view *out)
{
    int i;
    if (!frame.valid || origin != frame.picture || w != frame.w || h != frame.h || pitch != frame.stride)
        return 0;
    out->ground = ground_all;
    out->depth = frame.depth;
    out->snap = snap_all;
    out->table = table;
    out->light = light_on ? light_all : NULL;
    out->rx_w = light_on ? rx_w_all : NULL;
    out->rx_light = light_on ? rx_l_all : NULL;
    out->fog_on = fog_on;
    for (i = 0; i < 2; i++) {
        out->y0[i] = frame.drawn[i] ? frame.top[i] : 0;
        out->y1[i] = frame.drawn[i] ? frame.top[i] + frame.rows[i] : 0;
    }
    return 1;
}

/* Every report (render.c): what the fog's passes cost a frame */
void brr_fog_report(void)
{
    int64_t f = brr_qpc_freq();
    int i;
    for (i = 0; i < 2; i++)
        if (verify_n[i])
            brr_log("fog: light check, %s: %lu corners, their map points %.1f units from their depth on average, %lu over a square",
                    i ? "far passes" : "the game's pass", (unsigned long)verify_n[i], verify_sum[i] / verify_n[i],
                    (unsigned long)verify_far[i]);
    verify_n[0] = verify_n[1] = verify_far[0] = verify_far[1] = 0;
    verify_sum[0] = verify_sum[1] = 0;
    if (seeded_frames)
        brr_log("fog: the ground's depth seeded and the ground painted first in %lu views", (unsigned long)seeded_frames);
    if (crack_frames)
        brr_log("fog: hairline cracks: %lu pixels filled a view on average, %lu of them the sky (%lu views); "
                "the pass %ld us a view", (unsigned long)(crack_total / crack_frames),
                (unsigned long)(crack_sky / crack_frames), (unsigned long)crack_frames,
                (long)(t_cracks * 1000000 / brr_qpc_freq() / crack_frames));
    t_cracks = 0;
    seeded_frames = crack_frames = crack_total = crack_sky = 0;
    if (cull_views)
        brr_log("fog: objects behind the ground: %lu of %lu objects left out a view on average (%lu views); the test "
                "%ld us a view", (unsigned long)(cull_culled / cull_views), (unsigned long)(cull_tested / cull_views),
                (unsigned long)cull_views, (long)(t_cull * 1000000 / f / cull_views));
    if (list_views[0] && list_views[1])
        brr_log("fog: painting the list: %ld us a view without leaving them out (%lu views), %ld us with (%lu views)",
                (long)(t_list[0] * 1000000 / f / list_views[0]), (unsigned long)list_views[0],
                (long)(t_list[1] * 1000000 / f / list_views[1]), (unsigned long)list_views[1]);
    else if (list_views[0] || list_views[1])
        brr_log("fog: painting the list: %ld us a view (%lu views)",
                (long)((t_list[0] + t_list[1]) * 1000000 / f / (list_views[0] + list_views[1])),
                (unsigned long)(list_views[0] + list_views[1]));
    cull_tested = cull_culled = cull_views = list_views[0] = list_views[1] = 0;
    t_cull = t_list[0] = t_list[1] = 0;
    if (timed_frames)
        brr_log("fog: %lu frames, %lu ground polygons drawn a frame; us a frame: the ground's distances %ld (of "
                "which drawing them, in bands, %ld), the picture's copy %ld", (unsigned long)timed_frames,
                (unsigned long)(timed_triangles / timed_frames), (long)(t_pass * 1000000 / f / timed_frames),
                (long)(t_fill * 1000000 / f / timed_frames), (long)(t_copy * 1000000 / f / timed_frames));
    t_pass = t_copy = t_fill = 0;
    timed_frames = timed_triangles = 0;
}
