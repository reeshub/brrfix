/* The smooth sky (2026-11-15, the director's request; [display] smooth_sky, with full_colour).
 *
 * The game draws the sky as flat bands of 16 palette colours (239 down to 224) and the haze
 * below the horizon in two (222, 223): sky_draw (0x41A4D0), called once per view by
 * render_view (0x4176C4, at 0x4176F6) with two (colour, angle) tables, sky_bands 0x44B86C
 * (239 from 7,000 angle units above the horizon, ... 224 from 0) and ground_bands 0x44B8AC
 * (222 to 1,300 below, 223 to the horizon); the first band reaches 13,000. Each band edge at
 * angle A is a line in the engine's view space: y = -D - 32767 sin(A + pitch), z = 32767
 * cos(A + pitch), turned by the camera's roll, where D is the camera's height (0x54A2D8, set
 * by view_setup) and pitch and roll are camera_angles 0x45131C and 0x451320; projected as
 * the engine does (x * proj_scale / z + view centre). Checked on 3,718 band edges in 200
 * captured race frames: the drawn edges fall a median 0.33 rows from that model.
 *
 * So, with the new renderer presenting in full colour (render.c), site sky_draw_call sends
 * the call here: the view's camera and projection are recorded, and the game draws its bands
 * all in one marker colour (palette index 255, which the game never uses: Windows' own
 * colours, 246-255, aren't in its palettes), as the scenery reuses the sky's colours. When
 * the frame is presented, every marker pixel gets the sky's colour for its own direction:
 * the elevation is worked out from the model above, at the final picture's resolution, and
 * the colour is blended between the bands' colours (the live palette's, at each band's
 * middle), so the sky is a smooth gradient however much it is enlarged.
 *
 * The sun's glow (2026-12-18, the director: "erring on the side of a sun glow in the sky", then
 * "Add the sun glow as discussed"; [display] sun_glow=1, with Sun lighting): the sky lightens
 * towards a warm white round the course's sun, where the light comes from (the light record's
 * angles, as the ground's and the objects' lighting and the shadows take them). Each view keeps
 * the direction towards the sun in its own view space (the camera's matrix, as the shadows' rays
 * use it), and each sky pixel's direction (x, y, 1) from the view's projection; the glow is
 * looked up by the cosine of the angle between them: a core of about 5 degrees and a faint halo
 * of about 20. The fog's far ground fades into the same glowing sky, so the horizon has no seam. */
#include "brrfix.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

#define DEFAULT_SKY    ((int16_t *)G_sky_bands_unused)
#define DEFAULT_GROUND ((int16_t *)G_ground_bands_unused)
#define CAMERA_PITCH   (*(volatile int16_t *)G_camera_angles)
#define CAMERA_ROLL    (*(volatile int16_t *)(G_camera_angles + 0x4))
#define CAMERA_HEIGHT  (*(volatile int32_t *)(G_camera_position + 0x4))
#define PROJ_SCALE_X   (*(volatile int32_t *)G_proj_scale_x)
#define PROJ_SCALE_Y   (*(volatile int32_t *)G_proj_scale_y)
#define VIEW_CENTRE_X  (*(volatile int32_t *)G_view_centre_x)
#define VIEW_CENTRE_Y  (*(volatile int32_t *)G_view_centre_y)
#define VIEW_WIDTH     (*(volatile int32_t *)G_view_width)
#define VIEW_HEIGHT    (*(volatile int32_t *)G_view_height)
#define VIEW_STRIDE    (*(volatile int32_t *)G_view_stride)
#define VIEW_PICTURE   (*(uint8_t *volatile *)G_view_picture)
#define GAME_PALETTE   ((const PALETTEENTRY *)G_dd_palette_entries)
#define BANDS          20
#define LUT_SIZE       4096
#define VIEWS          2
#define TABLE_SCALE    32767.0  /* the game's sine table: 32767 x sin */

double brr_atan2_units(double y, double x);
double brr_square_root(double v);
double brr_sine_units(int32_t angle);

int brr_sky_active;

/* Everything a view's colour table is made from: the same key, the same table (so a paused
 * race, a still camera or the menus' 3D don't make it again) */
struct lut_key {
    double height_d, pitch, s_min, s_max, middle[BANDS];
    uint32_t rgb[BANDS];               /* the live palette's colour of each band */
    int bands, horizon;                /* horizon: the fog's horizon colour below it (fog.c) */
};

struct sky_view {
    const uint8_t *picture;            /* where the engine drew this view */
    int stride, width, height;
    double cx, cy, psx, psy, nx, ny;   /* projection; the rolled "up" direction */
    double height_d, pitch;
    int bands, ground_bands;           /* ground_bands: the haze's, below the horizon */
    uint8_t colour[BANDS];             /* palette index, by angle from the lowest */
    double middle[BANDS];              /* angle units at the band's middle */
    /* for the present: s = the "up" coordinate, as a LUT index in 16.16 fixed point */
    int32_t ds_dx, ds_dy, s0;
    double s_min, s_max;               /* the "up" coordinates the LUT spans */
    int ox, oy;                        /* the view's top-left in the picture being presented */
    uint32_t lut[LUT_SIZE];
    struct lut_key key;                /* what lut was made from */
    int lut_valid, lut_build;          /* lut_build: make it again this frame */
    int glow;                          /* the sun's glow in this view */
    float sun_x, sun_y, sun_z;         /* ... towards the sun, in view space (y down) */
    float gx, gx0, gy, gy0;            /* a final pixel's direction: x = fx gx + gx0, y = fy gy + gy0, z = 1 */
};
static struct sky_view views[VIEWS];
static int view_count, presented;      /* presented: the next sky_draw starts a new frame */
static uint32_t frames_logged;
uint32_t sky_luts_built, sky_luts_kept;  /* the views' colour tables made and kept, for the log */
static int layout_sx, layout_sy, layout_lx, layout_ly;  /* the last brr_sky_begin's enlargement */

#define CAMERA_MATRIX  ((const volatile int32_t *)G_camera_matrix)
#define GLOW_STEPS     65536
#define GLOW_COLOUR    0xFFFAEEu  /* a warm white */
static uint8_t glow_table[GLOW_STEPS];  /* the glow (0-255) by (1 - cos) x 32767.5 */
static int glow_made;

static void glow_make(void)
{
    int i;
    for (i = 0; i < GLOW_STEPS; i++) {
        double c = 1.0 - i / 32767.5, a, g;
        if (c < -1)
            c = -1;
        a = acos(c) * 57.2957795;  /* degrees from the sun */
        g = 0.50 * exp(-(a / 5.0) * (a / 5.0)) + 0.20 * exp(-a / 20.0);
        if (a > 90)
            g = 0;
        glow_table[i] = (uint8_t)(g >= 1 ? 255 : g * 255.0 + 0.5);
    }
    glow_made = 1;
}

/* A colour lightened by the glow at a final pixel's direction */
static uint32_t glow_at(const struct sky_view *v, float x, float y, uint32_t c)
{
    float d = x * v->sun_x + y * v->sun_y + v->sun_z, cosine;
    uint32_t g, r, gr, b;
    int k;
    if (d <= 0)
        return c;
    cosine = d / (float)sqrt((double)(x * x + y * y + 1.0f));
    k = (int)((1.0f - cosine) * 32767.5f);
    g = glow_table[k < 0 ? 0 : k >= GLOW_STEPS ? GLOW_STEPS - 1 : k];
    if (!g)
        return c;
    r = (c >> 16) & 0xFF;
    gr = (c >> 8) & 0xFF;
    b = c & 0xFF;
    r += ((GLOW_COLOUR >> 16) - r) * g >> 8;
    gr += (((GLOW_COLOUR >> 8) & 0xFF) - gr) * g >> 8;
    b += ((GLOW_COLOUR & 0xFF) - b) * g >> 8;
    return r << 16 | gr << 8 | b;
}

/* sky_draw (0x41A4D0, stdcall) is called as GC_sky_draw (gamesyms.c: through a variable holding
 * its address, as Watcom compiles a call through a constant address cast to a function pointer
 * wrongly: call dword ptr [eax] with the wrong EAX) */

/* the (colour, angle) pairs of a table, up to and including the one at angle 0 */
static int table_length(const int16_t *table)
{
    int n = 0;
    while (n < BANDS && table[2 * n + 1] != 0)
        n++;
    return n < BANDS ? n + 1 : BANDS;
}

static void record(int16_t *ground, int16_t *sky)
{
    struct sky_view *v;
    double top = 13000, roll, low;
    int n_sky = table_length(sky), n_ground = table_length(ground), i, k = 0;
    if (presented) {
        view_count = 0;
        presented = 0;
    }
    if (view_count == VIEWS || n_sky + n_ground > BANDS)
        return;
    v = &views[view_count++];
    v->picture = VIEW_PICTURE;
    v->stride = VIEW_STRIDE;
    v->width = VIEW_WIDTH;
    v->height = VIEW_HEIGHT;
    v->cx = VIEW_CENTRE_X;
    v->cy = VIEW_CENTRE_Y;
    v->psx = PROJ_SCALE_X;
    v->psy = PROJ_SCALE_Y;
    roll = -(double)CAMERA_ROLL;  /* sky_draw turns by -roll */
    v->nx = brr_sine_units((int32_t)roll);
    v->ny = brr_sine_units((int32_t)roll + 16384);
    v->height_d = CAMERA_HEIGHT;
    v->pitch = CAMERA_PITCH;
    /* the bands from the lowest angle up: the ground's (its table runs from 13,000 below the
     * horizon up to it), then the sky's (its table runs from 13,000 above down to the horizon) */
    low = -13000;
    for (i = 0; i < n_ground; i++) {
        double edge = -(double)ground[2 * i + 1];
        v->colour[i] = (uint8_t)ground[2 * i];
        v->middle[i] = (low + edge) / 2;
        low = edge;
    }
    k = n_ground;
    for (i = 0; i < n_sky; i++) {
        double edge = sky[2 * i + 1];
        v->colour[k + n_sky - 1 - i] = (uint8_t)sky[2 * i];
        v->middle[k + n_sky - 1 - i] = (top + edge) / 2;
        top = edge;
    }
    v->bands = n_ground + n_sky;
    v->ground_bands = n_ground;
    v->glow = 0;
    if (brr_light_on && cfg.sun_glow) {  /* a race's view with Sun lighting (brr_light_view_begin, just before) */
        double d[3], s[3];
        int r;
        brr_sun_direction(d);
        for (r = 0; r < 3; r++) {
            double x = CAMERA_MATRIX[3 * r], y = CAMERA_MATRIX[3 * r + 1], z = CAMERA_MATRIX[3 * r + 2];
            double length = sqrt(x * x + y * y + z * z);
            s[r] = length > 0 ? (x * d[0] + y * d[1] + z * d[2]) / length : 0;
        }
        v->sun_x = (float)s[0];
        v->sun_y = (float)s[1];
        v->sun_z = (float)s[2];
        v->glow = d[1] < 0;  /* a sun above the horizon */
        if (!glow_made) {
            glow_make();
            brr_log("sky: the sun's glow, round a sun %.1f degrees up (towards it in the first view: %.2f, %.2f, %.2f)",
                    asin(-d[1]) * 57.2957795, s[0], s[1], s[2]);
        }
    }
}

/* Site sky_draw_call (through brr_hook_sky_draw, thunks.asm): render_view's call of sky_draw */
void __cdecl brr_sky_draw(int16_t *ground, int16_t *sky)
{
    int16_t *g = ground ? ground : DEFAULT_GROUND, *s = sky ? sky : DEFAULT_SKY;
    int16_t saved[2 * BANDS];
    int n_sky, n_ground, i;
    brr_weld_view_begin();   /* solid joins (weld.c): a new level's table; this view's ground pixels noted from here */
    brr_light_view_begin();  /* sun lighting (light.c): a race's view takes the course's shade table */
    brr_shade_view_begin();  /* smooth shading (shade.c): this view's part of the side buffer */
    brr_fog_view_begin();    /* the fog (fog.c): whether it applies to this view */
    brr_snap_view_begin();   /* snapped corners (snap.c, [debug] old_gaps): this view's ground corners noted from here */
    if (!brr_sky_active) {
        GC_sky_draw(ground, sky);
        return;
    }
    record(g, s);
    n_sky = table_length(s);
    n_ground = table_length(g);
    for (i = 0; i < n_sky; i++) {
        saved[i] = s[2 * i];
        s[2 * i] = SKY_MARKER;
    }
    for (i = 0; i < n_ground; i++) {
        saved[BANDS + i] = g[2 * i];
        g[2 * i] = SKY_MARKER;
    }
    GC_sky_draw(ground, sky);
    for (i = 0; i < n_sky; i++)
        s[2 * i] = saved[i];
    for (i = 0; i < n_ground; i++)
        g[2 * i] = saved[BANDS + i];
}

/* The angle above the horizon (game units) of the direction whose "up" coordinate is s */
static double elevation(const struct sky_view *v, double s)
{
    double root = brr_square_root(1 + s * s), r = -v->height_d / (TABLE_SCALE * root);
    if (r > 1)
        r = 1;
    if (r < -1)
        r = -1;
    return brr_atan2_units(r, brr_square_root(1 - r * r)) - brr_atan2_units(s, 1) - v->pitch;
}

/* A palette colour as the picture shows it: through the enhanced contrast's curve in a race (render.c) */
static uint32_t rgb(const PALETTEENTRY *p)
{
    uint32_t c = (uint32_t)p->peRed << 16 | (uint32_t)p->peGreen << 8 | p->peBlue;
    return brr_contrast_now ? brr_contrast(c) : c;
}

static uint32_t blend(uint32_t a, uint32_t b, double t)
{
    int i;
    uint32_t out = 0;
    for (i = 0; i < 24; i += 8) {
        double ca = (a >> i) & 0xFF, cb = (b >> i) & 0xFF;
        out |= (uint32_t)(ca + (cb - ca) * t + 0.5) << i;
    }
    return out;
}

/* The colour at an angle: between the middles of the two bands around it */
static uint32_t colour_at(const struct sky_view *v, double e)
{
    int k;
    /* the fog's horizon colour (fog.c): the lowest sky band's, from its middle down */
    if (brr_fog_horizon && v->ground_bands < v->bands && e < v->middle[v->ground_bands])
        return rgb(&GAME_PALETTE[v->colour[v->ground_bands]]);
    if (e <= v->middle[0])
        return rgb(&GAME_PALETTE[v->colour[0]]);
    for (k = 1; k < v->bands; k++)
        if (e < v->middle[k])
            return blend(rgb(&GAME_PALETTE[v->colour[k - 1]]), rgb(&GAME_PALETTE[v->colour[k]]),
                         (e - v->middle[k - 1]) / (v->middle[k] - v->middle[k - 1]));
    return rgb(&GAME_PALETTE[v->colour[v->bands - 1]]);
}

/* A band of every view's LUT (on any of the pool's threads: threads.c) */
static void __cdecl lut_band(void *ctx, int band, int bands)
{
    int i, j, j0 = LUT_SIZE * band / bands, j1 = LUT_SIZE * (band + 1) / bands;
    (void)ctx;
    for (i = 0; i < view_count; i++) {
        struct sky_view *v = &views[i];
        if (!v->bands || !v->lut_build)
            continue;
        for (j = j0; j < j1; j++)
            v->lut[j] = colour_at(v, elevation(v, v->s_min + (v->s_max - v->s_min) * j / (LUT_SIZE - 1)));
    }
}

/* Before a present: each recorded view's colours along its "up" coordinate, and how that
 * coordinate follows the final picture's pixels. picture: the game's picture being shown
 * (rows pitch bytes apart), enlarged sx by sy and placed at (lx, ly). Returns the views. */
int brr_sky_begin(const uint8_t *picture, int pic_w, int pic_h, int pitch, int sx, int sy, int lx, int ly)
{
    int i, j;
    (void)pic_w;
    presented = 1;
    layout_sx = sx;
    layout_sy = sy;
    layout_lx = lx;
    layout_ly = ly;
    if (!brr_sky_active)
        return 0;
    for (i = 0; i < view_count; i++) {
        struct sky_view *v = &views[i];
        ptrdiff_t offset = v->picture - picture;
        double s_min = 1e9, s_max = -1e9, scale, ax, ay, c;
        int corner;
        if (offset < 0 || offset >= (ptrdiff_t)pitch * pic_h || v->psx <= 0 || v->psy <= 0) {
            v->bands = 0;  /* not drawn into this picture */
            v->lut_valid = 0;
            continue;
        }
        v->oy = (int)(offset / pitch);
        v->ox = (int)(offset % pitch);
        /* a final pixel (fx, fy) is at the game picture's ((fx - lx + 0.5) / sx - 0.5, ...);
         * the view's own pixel is that less (ox, oy); s = X nx + Y ny with X = (vx - cx) / psx */
        ax = v->nx / (sx * v->psx);
        ay = v->ny / (sy * v->psy);
        c = (((0.5 - lx) / sx - 0.5 - v->ox - v->cx) / v->psx) * v->nx
          + (((0.5 - ly) / sy - 0.5 - v->oy - v->cy) / v->psy) * v->ny;
        for (corner = 0; corner < 4; corner++) {
            double fx = lx + (corner & 1 ? (v->ox + v->width) * sx : v->ox * sx);
            double fy = ly + (corner & 2 ? (v->oy + v->height) * sy : v->oy * sy);
            double s = ax * fx + ay * fy + c;
            if (s < s_min) s_min = s;
            if (s > s_max) s_max = s;
        }
        if (s_max - s_min < 1e-6)
            s_max = s_min + 1e-6;
        v->gx = (float)(1.0 / (sx * v->psx));
        v->gx0 = (float)(((0.5 - lx) / sx - 0.5 - v->ox - v->cx) / v->psx);
        v->gy = (float)(1.0 / (sy * v->psy));
        v->gy0 = (float)(((0.5 - ly) / sy - 0.5 - v->oy - v->cy) / v->psy);
        v->s_min = s_min;
        v->s_max = s_max;
        scale = (LUT_SIZE - 1) / (s_max - s_min) * 65536.0;
        v->ds_dx = (int32_t)(ax * scale);
        v->ds_dy = (int32_t)(ay * scale);
        v->s0 = (int32_t)((c - s_min) * scale);
        {
            struct lut_key k;
            int b;
            memset(&k, 0, sizeof k);  /* padding too, for memcmp */
            k.height_d = v->height_d;
            k.pitch = v->pitch;
            k.s_min = v->s_min;
            k.s_max = v->s_max;
            k.bands = v->bands;
            k.horizon = brr_fog_horizon;
            for (b = 0; b < v->bands && b < BANDS; b++) {
                k.middle[b] = v->middle[b];
                k.rgb[b] = rgb(&GAME_PALETTE[v->colour[b]]);
            }
            v->lut_build = !v->lut_valid || memcmp(&k, &v->key, sizeof k) != 0;
            memcpy(&v->key, &k, sizeof k);
            v->lut_valid = 1;
            if (v->lut_build)
                sky_luts_built++;
            else
                sky_luts_kept++;
        }
    }
    for (i = 0, j = 0; i < view_count; i++)
        j += views[i].bands > 0 && views[i].lut_build;
    if (j) {  /* the LUTs, in bands (the slow part: an elevation and a colour for each entry) */
        int bands = brr_threads_bands();
        brr_threads_run(bands > LUT_SIZE ? LUT_SIZE : bands, lut_band, NULL);
    }
    if (view_count) {  /* the first frames, and whenever the projection's scales change (a few times) */
        static double last_psx, last_psy;
        static int changes_logged;
        int changed = views[0].psx != last_psx || views[0].psy != last_psy;
        if (frames_logged++ < 3 || (changed && changes_logged++ < 8))
            brr_log("sky: %d view(s); the first: camera height %.0f, pitch %.0f, roll %d, centre %.0f,%.0f, scale %.0f,%.0f",
                    view_count, views[0].height_d, views[0].pitch, (int)CAMERA_ROLL, views[0].cx, views[0].cy,
                    views[0].psx, views[0].psy);
        last_psx = views[0].psx;
        last_psy = views[0].psy;
    }
    return view_count;
}

/* For [debug] shot_every (debug.c): the model of each view in the picture last presented, and
 * that picture's enlargement into the final one (layout[4]: sx, sy, lx, ly). Returns the views. */
int brr_sky_views(struct brr_sky_info *out, int max, int *layout)
{
    int i, n = 0;
    layout[0] = layout_sx;
    layout[1] = layout_sy;
    layout[2] = layout_lx;
    layout[3] = layout_ly;
    if (!brr_sky_active)
        return 0;
    for (i = 0; i < view_count && n < max; i++) {
        const struct sky_view *v = &views[i];
        if (!v->bands)
            continue;
        out[n].ox = v->ox;
        out[n].oy = v->oy;
        out[n].width = v->width;
        out[n].height = v->height;
        out[n].cx = v->cx;
        out[n].cy = v->cy;
        out[n].psx = v->psx;
        out[n].psy = v->psy;
        out[n].nx = v->nx;
        out[n].ny = v->ny;
        out[n].height_d = v->height_d;
        out[n].pitch = v->pitch;
        n++;
    }
    return n;
}

/* The view (or -1) that the game picture's row gy belongs to */
int brr_sky_view_of_row(int gy)
{
    int i;
    for (i = 0; i < view_count; i++)
        if (views[i].bands && gy >= views[i].oy && gy < views[i].oy + views[i].height)
            return i;
    return -1;
}

/* count final pixels from (fx, fy) in the sky of view i. s0, ds_dx and ds_dy are whole numbers,
 * so the starting s is exact, and a run of pixels gets the same colours as each pixel worked
 * out on its own. */
void brr_sky_span(uint32_t *out, int fx, int fy, int count, int i)
{
    const struct sky_view *v = &views[i];
    int32_t s = (int32_t)((double)v->s0 + (double)v->ds_dx * fx + (double)v->ds_dy * fy);
    if (v->glow) {
        float x = fx * v->gx + v->gx0, y = fy * v->gy + v->gy0;
        while (count-- > 0) {
            int32_t k = s >> 16;
            *out++ = glow_at(v, x, y, v->lut[k < 0 ? 0 : k >= LUT_SIZE ? LUT_SIZE - 1 : k]);
            s += v->ds_dx;
            x += v->gx;
        }
        return;
    }
    while (count-- > 0) {
        int32_t k = s >> 16;
        *out++ = v->lut[k < 0 ? 0 : k >= LUT_SIZE ? LUT_SIZE - 1 : k];
        s += v->ds_dx;
    }
}

/* For the fog (render.c): the sky's colour c behind final pixel (fx, fy), with the sun's glow */
uint32_t brr_sky_glow(int i, int fx, int fy, uint32_t c)
{
    const struct sky_view *v = &views[i];
    return v->glow ? glow_at(v, fx * v->gx + v->gx0, fy * v->gy + v->gy0, c) : c;
}

/* For the fog (render.c): the sky's colour behind a final pixel, as brr_sky_span gives it, a row
 * at a time: s at (fx, fy), its step per final pixel, and the colour at an s */
int32_t brr_sky_s(int i, int fx, int fy)
{
    const struct sky_view *v = &views[i];
    return (int32_t)((double)v->s0 + (double)v->ds_dx * fx + (double)v->ds_dy * fy);
}

int32_t brr_sky_ds(int i)
{
    return views[i].ds_dx;
}

uint32_t brr_sky_lut(int i, int32_t s)
{
    int32_t k = s >> 16;
    return views[i].lut[k < 0 ? 0 : k >= LUT_SIZE ? LUT_SIZE - 1 : k];
}
