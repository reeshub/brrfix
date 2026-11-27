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
 * from FOG_START of the way to the edge to full just before it, faster as it goes. Not in split
 * screen.
 *
 * Only the rows the fog can reach are drawn, split in bands across the thread pool (threads.c):
 * far things stand on the far ground, which the camera sees above the near ground, so nothing
 * below the lowest far polygon is fogged, and in each 16-pixel strip of columns the near ground
 * (full nearness, no fog) needn't be drawn below that strip's lowest far polygon. */
#include "brrfix.h"
#include "fixes.h"
#include <string.h>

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

int brr_fog_active;      /* the fix is on (features.c, FIX_fog) */
int brr_fog_horizon;     /* the haze below the horizon in the horizon's colour (sky.c) */
int brr_fog_fade_add;    /* added to the vision distance by the game's fades (site fade_*) */

static uint16_t *ground;  /* per pixel: 2^24 / z of the ground painted there, 0 = none */
static uint8_t *snap;     /* the picture as the list left it */
static uint8_t table[65536];  /* fog (0-255) by the nearer of 2^24 / z */
static size_t capacity;
static int table_r0 = -1, table_r1 = -1;
static int this_view;     /* the fog applies to the view being drawn */
static struct {
    int valid, w, h, stride, rows;
    const uint8_t *picture;
    const uint16_t *depth;
    uint32_t serial;
} frame;
static uint32_t cells, cells_unmatched, frames_logged;
static int unmatched_logged;
static int64_t t_pass, t_copy, t_fill;   /* the passes' time, for the report */
static uint32_t timed_frames, timed_triangles;
static int view_w, view_h, view_stride;
static double scale_x, scale_y, centre_x, centre_y;

void brr_fog_setup(void)
{
    brr_fog_active = brr_fix_on(FIX_fog) == 1;
    brr_fog_horizon = brr_fog_active && cfg.fog_colour == 1;
    if (brr_fog_active)
        brr_log("fog: distance fog, fading into the %s; the game's own darkening with distance moved past the "
                "edge (sites fade_*)", brr_fog_horizon ? "horizon's colour (the haze below the horizon too)"
                                                       : "level's haze below the horizon and the sky above it");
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
    this_view = brr_fog_active && !SPLIT_SCREEN && VIEW_TARGET == 0;
    brr_fog_fade_add = this_view ? FADE_AWAY : 0;
    frame.valid = 0;
}

/* Site fog_cell (through brr_hook_add_cell): the record about to be linked into the list */
void __cdecl brr_fog_cell(void)
{
    static const int around[4] = {0, 1, 64, 65};
    uint8_t *record = LIST_WRITE;
    int cell = LANDSCAPE_CELL, t, k, c;
    if (!this_view || !record || cell < 0 || cell + 65 >= GRID_CORNERS)
        return;
    cells++;
    for (t = 0; t < 2; t++) {
        uint8_t *tri = record + (t ? 0x65 : 0x0D);
        int32_t *v = (int32_t *)(tri + 0xC);
        if (*(const uint32_t *)tri & 0x300)
            continue;  /* camera-space corners carry their own z */
        for (k = 0; k < 3; k++) {
            int32_t z = 0;
            for (c = 0; c < 4; c++) {
                const int32_t *s = CORNER_SCREEN + (cell + around[c]) * 2;
                if (s[0] == v[3 * k] && s[1] == v[3 * k + 1]) {
                    z = CORNER_CAM[(cell + around[c]) * 3 + 2];
                    break;
                }
            }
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
struct poly {
    int32_t ya[4], yb[4], xa[4], dx[4];  /* each edge from its top corner; dy = yb - ya > 0 */
    double a, b, c;
    int edges, row0, row1, near_only, valid, x_min, x_max;  /* x_min, x_max: the corners' columns */
};
static struct poly *polys;      /* two slots per ground record of the list, in its order */
static uint32_t *poly_rows;     /* each slot's rows, first << 16 | end (0: nothing to draw), for the bands' scan;
                                 * bit 31: some of it lies beyond the fog's start */
static int fog_rows;            /* rows from the top that can be fogged: down to the lowest far polygon's */
#define STRIP 16                /* columns per strip of strip_low */
static int strip_low[MAX_VIEW_W / STRIP + 2];  /* per strip of columns: the lowest row any far polygon reaches */
static int dirty_rows;          /* rows of the ground buffer the last frame may have written */
static int clear_rows;          /* the rows this frame clears and fills: those, or the fog's if more */
static uint8_t **records;       /* the list's ground records, in painting order */
static int record_count, polys_drawn;
static double z_start;          /* the fog's start: nearer everywhere, a polygon has none */

/* One convex screen polygon (n corners in whole pixels, y down, facing the camera) into its slot,
 * the view depth z at each corner given; w = 2^24 / z is affine across it (from its first three) */
static void add_polygon(struct poly *q, const int32_t *x, const int32_t *y, const double *z, int n)
{
    double det, w[3];
    int32_t ymin = y[0], ymax = y[0];
    int i;
    det = (double)(x[1] - x[0]) * (y[2] - y[0]) - (double)(x[2] - x[0]) * (y[1] - y[0]);
    if (det == 0)
        return;
    q->near_only = 1;
    q->x_min = q->x_max = x[0];
    for (i = 0; i < n; i++) {
        if (y[i] < ymin) ymin = y[i];
        if (y[i] > ymax) ymax = y[i];
        if (x[i] < q->x_min) q->x_min = x[i];
        if (x[i] > q->x_max) q->x_max = x[i];
        if (z[i] > z_start)
            q->near_only = 0;
    }
    q->row0 = ymin < 0 ? 0 : ymin;  /* rows from the top corner's to the bottom one's, not included */
    q->row1 = ymax > view_h ? view_h : ymax;
    if (q->row1 <= q->row0)
        return;
    q->edges = 0;
    for (i = 0; i < n; i++) {
        int j = (i + 1) % n, k = q->edges;
        int32_t ya = y[i], yb = y[j], xa = x[i], xb = x[j];
        if (ya == yb)
            continue;
        if (ya > yb) {
            int32_t t = ya; ya = yb; yb = t;
            t = xa; xa = xb; xb = t;
        }
        q->ya[k] = ya;
        q->yb[k] = yb;
        q->xa[k] = xa;
        q->dx[k] = xb - xa;
        q->edges++;
    }
    if (!q->near_only) {
        for (i = 0; i < 3; i++)
            w[i] = z[i] > 0 ? W_SCALE / z[i] : W_MAX;
        q->a = ((w[1] - w[0]) * (y[2] - y[0]) - (w[2] - w[0]) * (y[1] - y[0])) / det;
        q->b = ((double)(x[1] - x[0]) * (w[2] - w[0]) - (double)(x[2] - x[0]) * (w[1] - w[0])) / det;
        q->c = w[0] - q->a * x[0] - q->b * y[0];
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

/* n / d rounded down (d > 0) */
static int32_t floor_quotient(int32_t n, int32_t d)
{
    int32_t q = n / d;
    return (n % d != 0 && n < 0) ? q - 1 : q;
}

/* The polygons' rows from b0 to b1 - 1 into the ground buffer, in the list's order, as the
 * engine's fill rule fills them (rows top to bottom, pixels from floor(left) to floor(right),
 * where each edge crosses the row: exactly, in whole numbers, stepped row by row); a polygon
 * nearer than the fog everywhere as the near value, 0xFFFF */
static void fill_rows(int b0, int b1)
{
    int i, n = 2 * record_count;
    for (i = 0; i < n; i++) {
        const struct poly *q;
        uint32_t r = poly_rows[i];
        int row = (int)(r >> 16 & 0x7FFF), end = (int)(r & 0xFFFF), e, edges;
        int32_t ex[4], rem[4], div[4], mod[4], dy[4];
        if (end <= b0 || row >= b1 || row >= end)
            continue;
        q = &polys[i];
        if (row < b0) row = b0;
        if (end > b1) end = b1;
        edges = q->edges;
        for (e = 0; e < edges; e++) {  /* x = xa + floor(dx (row - ya) / dy) at the first row it's used */
            int32_t t = row > q->ya[e] ? row - q->ya[e] : 0;
            double prod = (double)q->dx[e] * t;
            dy[e] = q->yb[e] - q->ya[e];
            div[e] = floor_quotient(q->dx[e], dy[e]);
            mod[e] = q->dx[e] - div[e] * dy[e];
            if (prod > 2.0e9 || prod < -2.0e9) {
                int32_t f = round_int(prod / dy[e] - 0.4999999);
                ex[e] = q->xa[e] + f;
                rem[e] = round_int(prod - (double)f * dy[e]);
                if (rem[e] < 0) rem[e] = 0;
                if (rem[e] >= dy[e]) rem[e] = dy[e] - 1;
            } else {
                int32_t whole = round_int(prod);  /* a product of whole numbers: exact */
                int32_t f = floor_quotient(whole, dy[e]);
                ex[e] = q->xa[e] + f;
                rem[e] = whole - f * dy[e];
            }
        }
        for (; row < end; row++) {
            int32_t x0 = 0x7FFFFFFF, x1 = -0x7FFFFFFF;
            int k;
            uint16_t *out;
            for (e = 0; e < edges; e++)  /* the edges this row crosses, half-open in y */
                if (row >= q->ya[e] && row < q->yb[e]) {
                    if (ex[e] < x0) x0 = ex[e];
                    if (ex[e] > x1) x1 = ex[e];
                    ex[e] += div[e];
                    rem[e] += mod[e];
                    if (rem[e] >= dy[e]) {
                        rem[e] -= dy[e];
                        ex[e]++;
                    }
                }
            if (x0 < 0) x0 = 0;
            if (x1 > view_w) x1 = view_w;
            if (x1 <= x0)
                continue;
            out = ground + (size_t)row * (size_t)view_stride + x0;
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

static void triangle(const uint8_t *tri, struct poly *slot);

/* A slice of the list's ground records made into polygons (on any of the pool's threads) */
static void __cdecl prepare_band(void *ctx, int band, int bands)
{
    int k, k0 = record_count * band / bands, k1 = record_count * (band + 1) / bands;
    (void)ctx;
    for (k = k0; k < k1; k++) {
        int t;
        triangle(records[k] + 0x0D, &polys[2 * k]);
        triangle(records[k] + 0x65, &polys[2 * k + 1]);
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
    fill_rows(b0, b1);
}

/* A ground triangle of the list (the record's polygon at tri): screen corners with the z the
 * hook wrote, or camera-space corners, projected as engine_draw_polygon does (0x441CF0: x *
 * scale / z + centre, divided as whole numbers) and cut at the near plane as clip_edge_near
 * (0x4433F0) does */
static void triangle(const uint8_t *tri, struct poly *slot)
{
    uint32_t type = *(const uint32_t *)tri;
    const int32_t *v = (const int32_t *)(tri + 0xC);
    int32_t x[4], y[4];
    double z[4], area;
    int i, n = 0;
    slot->valid = 0;
    if ((type & 0xFF) != 0 && (type & 0xFF) != 3 && (type & 0xFF) != 4)
        return;
    if (!(type & 0x300)) {
        for (i = 0; i < 3; i++) {
            x[i] = v[3 * i];
            y[i] = v[3 * i + 1];
            z[i] = v[3 * i + 2];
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
                z[n++] = p[2];
            }
            if (in_p != in_q) {
                const int32_t *out = in_p ? q : p, *in = in_p ? p : q;
                int32_t t = round_int(((double)(NEAR_Z - out[2]) * 65536.0) / (double)(in[2] - out[2]) - 0.4999999);
                int32_t nx = round_int(floor_div((double)(in[0] - out[0]) * t)) + out[0];
                int32_t ny = round_int(floor_div((double)(in[1] - out[1]) * t)) + out[1];
                x[n] = nx * sx / (int32_t)NEAR_Z + cx;
                y[n] = ny * sy / (int32_t)NEAR_Z + cy;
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
    add_polygon(slot, x, y, z, n);
}

/* Site display_list_call, before display_list_draw (after horizon culling): the ground's
 * distances, in the order the list paints it */
void __cdecl brr_fog_pass(void)
{
    uint8_t *node;
    int r1, r0, count = 0, far_passes = brr_far_distance > 0, depth = DETAIL_LEVEL;
    size_t need;
    int64_t started = brr_qpc();
    if (!this_view)
        return;
    view_w = VIEW_W;
    view_h = VIEW_H;
    view_stride = VIEW_STRIDE;
    scale_x = SCALE_X;
    scale_y = SCALE_Y;
    centre_x = CENTRE_X;
    centre_y = CENTRE_Y;
    need = (size_t)view_stride * (size_t)view_h;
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
        if (ground)
            HeapFree(GetProcessHeap(), 0, ground);
        if (snap)
            HeapFree(GetProcessHeap(), 0, snap);
        dirty_rows = 1 << 15;
        ground = (uint16_t *)HeapAlloc(GetProcessHeap(), 0, need * 2);
        snap = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, need);
        capacity = ground && snap ? need : 0;
        if (!capacity)
            return;
    }
    /* full at the edge: the far passes keep squares whose centre is within the distance (a
     * square's nearest part 106 units nearer), the game's rings end 1 square either side of it */
    r1 = far_passes ? depth * 512 - 192 : depth * 512 - 768;
    r0 = (int)(r1 * FOG_START);
    if (r0 != table_r0 || r1 != table_r1)
        make_table(r0, r1);
    z_start = r0;
    record_count = 0;
    for (node = *(uint8_t **)(LIST_SENTINEL + 4); node && node != LIST_SENTINEL && count < LIST_MAX_NODES;
         node = *(uint8_t **)(node + 4), count++)
        if (node[0xC] == 7 && record_count < BRR_RECORDS)
            records[record_count++] = node;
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
        /* near ground needn't be recorded below everything far in its columns */
        for (k = 0; k < 2 * record_count; k++) {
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
        clear_rows = dirty_rows > fog_rows ? dirty_rows : fog_rows;
        if (clear_rows > view_h)
            clear_rows = view_h;
        dirty_rows = fog_rows;
        timed_triangles += (uint32_t)polys_drawn;
        filling = brr_qpc();
        if (bands > clear_rows / 8)
            bands = clear_rows / 8 > 0 ? clear_rows / 8 : 1;
        if (clear_rows > 0)
            brr_threads_run(bands, fill_band, NULL);
        t_fill += brr_qpc() - filling;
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
}

/* After display_list_draw: the picture as the list left it; the frame is ready */
void __cdecl brr_fog_drawn(void)
{
    int64_t started = brr_qpc();
    if (!this_view || !capacity || view_w != VIEW_W || view_h != VIEW_H)
        return;
    memcpy(snap, VIEW_PICTURE, (size_t)view_stride * (size_t)fog_rows);
    t_copy += brr_qpc() - started;
    timed_frames++;
    frame.picture = VIEW_PICTURE;
    frame.depth = DEPTH_BUFFER;
    frame.w = view_w;
    frame.h = view_h;
    frame.stride = view_stride;
    frame.rows = fog_rows;
    frame.serial++;
    frame.valid = frame.depth != NULL;
    if (cfg.debug_fog_log > 0 && frame.valid) {
        static const int at[5][2] = {{50, 85}, {78, 62}, {50, 50}, {25, 40}, {85, 30}};
        int i;
        cfg.debug_fog_log--;
        for (i = 0; i < 5; i++) {
            int x = view_w * at[i][0] / 100, y = view_h * at[i][1] / 100;
            size_t k = (size_t)y * (size_t)view_stride + (size_t)x;
            uint32_t g = ground[k], d = frame.depth[k];
            uint32_t w = g > d * 8 ? g : d * 8;
            brr_log("fog check: pixel %d,%d colour %u: ground %lu, depth %lu (x 8: %lu): fog %u", x, y,
                    (unsigned)snap[k], (unsigned long)g, (unsigned long)d, (unsigned long)d * 8,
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
    if (!frame.valid || origin != frame.picture || w != frame.w || h != frame.h || pitch != frame.stride)
        return 0;
    out->ground = ground;
    out->rows = frame.rows;
    out->depth = frame.depth;
    out->snap = snap;
    out->table = table;
    return 1;
}

/* Every report (render.c): what the fog's passes cost a frame */
void brr_fog_report(void)
{
    int64_t f = brr_qpc_freq();
    if (timed_frames)
        brr_log("fog: %lu frames, %lu ground polygons drawn a frame; us a frame: the ground's distances %ld (of "
                "which drawing them, in bands, %ld), the picture's copy %ld", (unsigned long)timed_frames,
                (unsigned long)(timed_triangles / timed_frames), (long)(t_pass * 1000000 / f / timed_frames),
                (long)(t_fill * 1000000 / f / timed_frames), (long)(t_copy * 1000000 / f / timed_frames));
    t_pass = t_copy = t_fill = 0;
    timed_frames = timed_triangles = 0;
}
