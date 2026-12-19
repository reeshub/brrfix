/* Straight runs of level pieces drawn joined ([data] join_runs, the Data tab's "Join barrier and
 * block runs (experimental)"; the director, 2026-11-26; Modern renderer; OPTIMISATION 11.2).
 *
 * Some models are 2 units shorter than the spacing the levels place them at: the barriers
 * BARRIER and LONGBAR (510 long), the city blocks BLOCK1-3 (510 deep) and the water levels'
 * platforms PLAT1, PLAT2 and PLATX (510 long), in runs 512 apart, so every join shows a slit
 * of sky. Moving them would make one end overlap and change what the trucks hit; instead each
 * piece is drawn longer at an end that faces a neighbour in its run, by half the gap, so the two
 * meet exactly with no overlap. Drawing only: the objects, and so collisions and races, are as
 * they were. The level editor's one-unit slips (close_gaps, either version) can leave a join 1
 * or 3 units wide, so 1 to 3 are joined.
 *
 * A join: two level objects of the same shape, both turned a whole quarter with no pitch or roll
 * and with that axis parallel, the shape's length along it (its .FT box) 2 short of a multiple
 * of 512, in line (positions within 1 unit across and 48 in height), their facing ends 1 to 3
 * units apart where they're drawn (scenery_snap's position when that site is on). Invisible
 * classes and those fitted to the ground when drawn are left alone. The 13 BLOCK1 joins that
 * meet at an angle on purpose are never parallel, so they stay as they are.
 *
 * Site join_runs (object_draw 0x4411A2: CALL matrix_multiply, camera x object into
 * object_view_matrix 0x542BA0) -> brr_hook_object_matrix (thunks.asm): the same product, then
 * brr_join_stretch. For a joined piece the matrix column of its length axis is scaled and the
 * view position (object_view_pos 0x54B480, from object_cull_sphere) moved along it, so a model
 * coordinate v along that axis is drawn at s v + c: its ends move out by their extensions.
 * model_op_vertices reads both (view = (matrix x vertex + position) >> 16). The table of joins
 * is made the first time a level's object is drawn, and again whenever an object drawn isn't the
 * one it was made from (another level), so it needs no hook of its own.
 *
 * Tunnels ([data] tunnel_joins, experimental; the director's Italy playtest, 2026-11-26: slits
 * in the tunnels). Their pieces (classes 19, 20, 27 and 28: Italy's ITITUNN1-3, and the other
 * levels' tunnels) meet within a unit once Close map gaps is on, but each is drawn through its
 * own matrix, so their shared edges round to different pixels and a crack can show. Each end
 * that faces another tunnel piece (whole quarters, no pitch or roll, any shapes, on the same
 * line within MAX_ACROSS, the faces -1 to 3 apart) is drawn OVERLAP world units past where the
 * two meet, inside an opaque tunnel where the overlap can't be seen; and a mouth (class 27) with
 * one joined end is drawn MOUTH_EXT model units longer at its open end too, over the line where
 * it meets the ground. The same stretch as the runs above.
 *
 * Site join_runs also carries tunnels.c's brightness for near-sorted tunnel pieces ([data]
 * tunnel_order): brr_tunnel_fade, first, for every level object drawn.
 *
 * Edges ([display] close_gaps, Close gaps between polygons; the director, 2026-12-10: "Tracks
 * with tunnels still have issues where the tunnels meet the surrounding landscape - ie, there's
 * a gap all around it", and Australia's ramps' "daylight gap around them where they meet the
 * ground"). The levels leave holes in the ground under tunnel mouths and some ramps (tiles
 * 0xF0-0xFF, never drawn), so that the ground, painted with no depth test, can't paint over them;
 * each such piece covers its hole exactly, its edges on the ground's (Italy's mouths: the walls'
 * sloping tops meet the hillside's edge, the floor the road's; the tunnel's ceiling meets the
 * hillside over the portal), but the ground and the objects are projected and rounded apart, so
 * a pixel's slit along those edges shows the sky through the hole. So a tunnel mouth (class 27)
 * is drawn EDGE model units bigger all round (its walls out into the hillsides, its floor onto
 * the road) and EDGE_TOP taller over its .FT box's height (its walls' tops just over the
 * hillside's edge, which hides what's below it), a tunnel section (class 19) EDGE_TOP taller (its
 * ceiling over the hillside's edge at the portal) and EDGE wider, as the mouths (wider mouths
 * alone stepped out from the sections at the portal, a slit of their own), and a plain ramp
 * (classes 17 and 25, profile
 * flags PLAIN_RAMP: not RUF3's bridge ends) EDGE bigger all round, onto the ground around its
 * hole. A few units, inside the hills or under the ground: drawing only. */
#include "brrfix.h"
#include "fixes.h"
#include <string.h>

#define OBJECT_SIZE   39                 /* level objects (scenery_objects) */
#define FT_SIZE       0x76               /* shape_info's .FT records; +0 the box, world units */
#define NO_AXIS       0xFF
#define MAX_GAP       3                  /* world units between facing ends */
#define MAX_ACROSS    1
#define MAX_HEIGHT    48
#define OVERLAP       2                  /* tunnels: world units each joint is drawn overlapped */
#define TUNNEL_RISE   1024               /* tunnels: the most two joined pieces' heights differ */
#define MOUTH_EXT     2                  /* model units a mouth's open end is drawn longer */
#define EDGE          4                  /* edges: model units a mouth or ramp is drawn bigger all round */
#define EDGE_TOP      8                  /* edges: model units over the .FT box's height a tunnel piece is drawn taller */
#define PLAIN_RAMP    0x02               /* edges: a ramp's .FT profile flags (+0x30): RAMP, RAMP2, RAMP500 */

/* Classes not drawn, and those fitted to the ground as they're drawn (levels.md) */
static int skipped_class(int c) { return c == 10 || c == 11 || c == 14 || c == 15 || (c >= 21 && c <= 31) || c == 35 || c == 36; }

/* A model's +x and +z in the world, (x, z), for yaw quarters 0-3: rotation_matrix with no pitch
 * or roll is [c 0 s; 0 1 0; -s 0 c] (0x446670), so +x goes to (c, -s) and +z to (s, c) */
static const signed char PLUS_X[4][2] = {{1, 0}, {0, -1}, {-1, 0}, {0, 1}};
static const signed char PLUS_Z[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};

struct piece {
    int32_t x, z;                        /* the record's position, to know it again */
    int16_t shape;
    uint8_t axis;                        /* the model's length axis (0 x, 2 z) or NO_AXIS */
    uint8_t ext_lo, ext_hi;              /* model units (half world units) added at -axis and +axis */
    int16_t lo, hi;                      /* the shape's extent along the axis, world units */
    uint8_t edge[3];                     /* model units added at both ends of x and z, and at y's top */
};

static struct piece *pieces;
static int table_count, table_size;
static const uint8_t *table_base;
static int joins_logged;

static void *alloc(uint32_t size) { return HeapAlloc(GetProcessHeap(), 0, size ? size : 1); }

static int32_t i32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static int16_t i16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }

static int same_record(const struct piece *p, const uint8_t *obj)
{
    return p->x == i32(obj) && p->z == i32(obj + 8) && p->shape == i16(obj + 0x20);
}

/* What one end of a candidate looks like along a world axis */
struct cand {
    int index;
    int16_t shape;
    uint8_t axis, quarter;
    int32_t x, y, z;                     /* where it's drawn */
    int32_t low, high;                   /* its faces along the run's world axis */
    int world;                           /* the run's world axis: 0 x, 2 z */
    int low_is_hi;                       /* 1 when its world-low face is the model's +axis end */
};

static int drawn(int32_t v, int snap) { return snap && (v & 0xFF) == 1 ? v - 1 : v; }

static void extend(struct piece *p, int model_hi_end, int gap)
{
    uint8_t *e = model_hi_end ? &p->ext_hi : &p->ext_lo;
    if (!*e || gap < *e)
        *e = (uint8_t)gap;               /* half the gap in world units: the gap in model units */
}

static int tunnel_class(int c) { return c == 19 || c == 20 || c == 27 || c == 28; }

/* A tunnel piece, for the tunnel pass: its faces along both world axes */
struct tend {
    int index;
    const uint8_t *box;
    int32_t y;
    int32_t at[2];                       /* where it's drawn along world x (0) and z (1) */
    int32_t low[2], high[2];             /* its faces along each */
    uint8_t axis[2];                     /* the model axis along each (0 x, 2 z) */
    signed char sign[2];                 /* 1 when that model axis points along + the world's */
    uint8_t mouth;
};

/* draw a tunnel piece's world-low or world-high face along w ext model units further out */
static int tunnel_extend(struct piece *p, const struct tend *t, int w, int at_high, int ext)
{
    uint8_t *e;
    if (p->axis == NO_AXIS) {
        p->axis = t->axis[w];
        p->lo = p->axis ? i16(t->box + 0xA) : i16(t->box + 2);
        p->hi = p->axis ? i16(t->box + 8) : i16(t->box);
        p->ext_lo = p->ext_hi = 0;
    } else if (p->axis != t->axis[w]) {
        return 0;                        /* drawn longer along one axis only */
    }
    e = (t->sign[w] > 0) == (at_high != 0) ? &p->ext_hi : &p->ext_lo;
    if (ext > *e)
        *e = (uint8_t)ext;
    return 1;
}

static void tunnel_pass(const uint8_t *base, int count, const uint8_t *info, int snap)
{
    struct tend *t = (struct tend *)alloc(sizeof(struct tend) * (uint32_t)(count ? count : 1));
    int n = 0, i, j, w, joints = 0, joined = 0;
    if (!t)
        return;
    for (i = 0; i < count; i++) {
        const uint8_t *obj = base + i * OBJECT_SIZE;
        uint16_t yaw = (uint16_t)i16(obj + 0xE);
        int16_t shape = i16(obj + 0x20), cls = i16(obj + 0x22);
        struct tend *k;
        int m, quarter;
        if (!tunnel_class(cls) || i16(obj + 0xC) || i16(obj + 0x10) || (yaw & 0x3FFF) || shape < 0
            || (pieces[i].axis != NO_AXIS))
            continue;
        quarter = yaw >> 14;
        k = &t[n++];
        k->index = i;
        k->box = info + FT_SIZE * shape;
        k->y = i32(obj + 4);
        k->at[0] = drawn(i32(obj), snap);
        k->at[1] = drawn(i32(obj + 8), snap);
        k->mouth = cls == 27;
        for (m = 0; m <= 2; m += 2) {
            const signed char *dir = m ? PLUS_Z[quarter] : PLUS_X[quarter];
            int world = dir[0] ? 0 : 1, sign = dir[0] ? dir[0] : dir[1];
            int32_t lo = m ? i16(k->box + 0xA) : i16(k->box + 2), hi = m ? i16(k->box + 8) : i16(k->box);
            k->axis[world] = (uint8_t)m;
            k->sign[world] = (signed char)sign;
            k->low[world] = sign > 0 ? k->at[world] + lo : k->at[world] - hi;
            k->high[world] = sign > 0 ? k->at[world] + hi : k->at[world] - lo;
        }
    }
    for (i = 0; i < n; i++)
        for (j = 0; j < n; j++) {
            const struct tend *a = &t[i], *b = &t[j];
            if (i == j || b->y - a->y > TUNNEL_RISE || a->y - b->y > TUNNEL_RISE)
                continue;
            for (w = 0; w < 2; w++) {
                int32_t across = b->at[1 - w] - a->at[1 - w], gap = b->low[w] - a->high[w];
                if (across > MAX_ACROSS || across < -MAX_ACROSS || gap < -1 || gap > MAX_GAP)
                    continue;
                /* each end gap + OVERLAP model units: the two meet OVERLAP world units deep */
                if (tunnel_extend(&pieces[a->index], a, w, 1, gap + OVERLAP)
                    & tunnel_extend(&pieces[b->index], b, w, 0, gap + OVERLAP))
                    joints++;
            }
        }
    for (i = 0; i < n; i++) {
        struct piece *p = &pieces[t[i].index];
        if (p->axis == NO_AXIS)
            continue;
        if (t[i].mouth && !p->ext_lo != !p->ext_hi) {
            if (!p->ext_lo)
                p->ext_lo = MOUTH_EXT;
            else
                p->ext_hi = MOUTH_EXT;
        }
        joined++;
    }
    HeapFree(GetProcessHeap(), 0, t);
    if (joins_logged < 8)
        brr_log("joins: %d tunnel pieces drawn overlapped at %d joints ([data] tunnel_joins)", joined, joints);
}

/* Edges (above): the tunnel mouths, tunnel sections and plain ramps drawn a little bigger */
static void edges_pass(const uint8_t *base, int count, const uint8_t *info)
{
    int i, mouths = 0, sections = 0, ramps = 0;
    for (i = 0; i < count; i++) {
        const uint8_t *obj = base + i * OBJECT_SIZE;
        int16_t shape = i16(obj + 0x20), cls = i16(obj + 0x22);
        struct piece *p = &pieces[i];
        if (shape < 0 || (cfg.snap_corners == 2 && brr_snap_wanted()))  /* tests: snapping alone */
            continue;
        if (cls == 27) {
            p->edge[0] = p->edge[2] = EDGE;
            p->edge[1] = EDGE_TOP;
            mouths++;
        } else if (cls == 19) {
            p->edge[0] = EDGE;  /* as wide as the mouths, or the portal steps out between them */
            p->edge[1] = EDGE_TOP;
            sections++;
        } else if ((cls == 17 || cls == 25) && i16(info + FT_SIZE * shape + 0x30) == PLAIN_RAMP) {
            p->edge[0] = p->edge[2] = EDGE;
            ramps++;
        }
    }
    if (joins_logged < 8)
        brr_log("joins: %d tunnel mouths, %d tunnel sections and %d ramps drawn over their edges ([display] close_gaps)",
                mouths, sections, ramps);
}

static void build(const uint8_t *base, int count)
{
    const uint8_t *info = *(const uint8_t *const *)G_shape_info;
    int snap = brr_fix_on(FIX_scenery_snap) == 1, i, j, n = 0, joins = 0, joined = 0;
    struct cand *c;
    if (count > table_size) {
        if (pieces)
            HeapFree(GetProcessHeap(), 0, pieces);
        pieces = (struct piece *)alloc(sizeof(struct piece) * (uint32_t)count);
        table_size = pieces ? count : 0;
    }
    c = (struct cand *)alloc(sizeof(struct cand) * (uint32_t)(count ? count : 1));
    table_base = base;
    table_count = pieces ? count : 0;
    if (!pieces || !c || !info) {
        table_count = 0;
        if (c)
            HeapFree(GetProcessHeap(), 0, c);
        return;
    }
    for (i = 0; i < count; i++) {
        const uint8_t *obj = base + i * OBJECT_SIZE, *box;
        struct piece *p = &pieces[i];
        uint16_t pitch = (uint16_t)i16(obj + 0xC), yaw = (uint16_t)i16(obj + 0xE), roll = (uint16_t)i16(obj + 0x10);
        int axis, quarter, len_x, len_z;
        p->x = i32(obj);
        p->z = i32(obj + 8);
        p->shape = i16(obj + 0x20);
        p->axis = NO_AXIS;
        p->ext_lo = p->ext_hi = 0;
        p->edge[0] = p->edge[1] = p->edge[2] = 0;
        if (!cfg.data_join_runs || skipped_class(i16(obj + 0x22)) || pitch || roll || (yaw & 0x3FFF) || p->shape < 0)
            continue;
        box = info + FT_SIZE * p->shape;  /* max x, min x, max y, min y, max z, min z */
        len_x = i16(box) - i16(box + 2);
        len_z = i16(box + 8) - i16(box + 0xA);
        if ((len_x + 2) % 512 == 0 && len_x > 0)
            axis = 0;
        else if ((len_z + 2) % 512 == 0 && len_z > 0)
            axis = 2;
        else
            continue;
        quarter = yaw >> 14;
        p->axis = (uint8_t)axis;
        p->lo = axis ? i16(box + 0xA) : i16(box + 2);
        p->hi = axis ? i16(box + 8) : i16(box);
        {
            const signed char *dir = axis ? PLUS_Z[quarter] : PLUS_X[quarter];
            struct cand *k = &c[n++];
            int sign = dir[0] ? dir[0] : dir[1];
            k->index = i;
            k->shape = p->shape;
            k->axis = (uint8_t)axis;
            k->quarter = (uint8_t)quarter;
            k->x = drawn(p->x, snap);
            k->y = i32(obj + 4);
            k->z = drawn(p->z, snap);
            k->world = dir[0] ? 0 : 2;
            k->low_is_hi = sign < 0;
            if (sign > 0) {
                k->low = (k->world ? k->z : k->x) + p->lo;
                k->high = (k->world ? k->z : k->x) + p->hi;
            } else {
                k->low = (k->world ? k->z : k->x) - p->hi;
                k->high = (k->world ? k->z : k->x) - p->lo;
            }
        }
    }
    for (i = 0; i < n; i++)
        for (j = 0; j < n; j++) {
            struct cand *a = &c[i], *b = &c[j];
            int32_t along_a, along_b, across, gap;
            if (i == j || a->shape != b->shape || a->axis != b->axis || ((a->quarter ^ b->quarter) & 1))
                continue;
            along_a = a->world ? a->z : a->x;
            along_b = b->world ? b->z : b->x;
            across = a->world ? b->x - a->x : b->z - a->z;
            if (along_b <= along_a || across > MAX_ACROSS || across < -MAX_ACROSS
                || b->y - a->y > MAX_HEIGHT || a->y - b->y > MAX_HEIGHT)
                continue;
            gap = b->low - a->high;      /* a's high face to b's low face */
            if (gap < 1 || gap > MAX_GAP)
                continue;
            extend(&pieces[a->index], !a->low_is_hi, gap);
            extend(&pieces[b->index], b->low_is_hi, gap);
            joins++;
        }
    for (i = 0; i < n; i++) {
        struct piece *p = &pieces[c[i].index];
        if (p->ext_lo || p->ext_hi)
            joined++;
        else
            p->axis = NO_AXIS;
    }
    HeapFree(GetProcessHeap(), 0, c);
    if (cfg.data_tunnel_joins)
        tunnel_pass(base, count, info, snap);
    if (cfg.close_gaps)
        edges_pass(base, count, info);
    if (joins_logged++ < 8 && cfg.data_join_runs)
        brr_log("joins: %d level pieces drawn joined at %d joins (of %d objects; [data] join_runs)", joined, joins, count);
}

/* (a x b) / d, rounded to the nearest, d > 0 */
static int32_t muldiv(int32_t a, int32_t b, int32_t d)
{
    int64_t v = (int64_t)a * b;
    return (int32_t)(v >= 0 ? (v + d / 2) / d : -((-v + d / 2) / d));
}

/* thunks.asm, after object_draw's camera x object product (site join_runs) */
void __cdecl brr_join_stretch(void)
{
    const uint8_t *base = *(const uint8_t *const *)G_scenery_objects;
    const uint8_t *obj = *(const uint8_t *const *)G_object_current;
    int count = *(const uint16_t *)G_scenery_object_count, i;
    uint32_t offset;
    const struct piece *p;
    if (!base || obj < base)
        return;
    offset = (uint32_t)(obj - base);
    if (offset >= (uint32_t)count * OBJECT_SIZE || offset % OBJECT_SIZE)
        return;
    i = (int)(offset / OBJECT_SIZE);
    if (cfg.data_tunnel_order)
        brr_tunnel_fade(obj, i);
    if ((!cfg.data_join_runs && !cfg.data_tunnel_joins && !cfg.close_gaps) || brr_weld_wanted())
        return;  /* nothing to stretch; or solid joins (weld.c), where the pieces meet as they are */
    if (base != table_base || count != table_count || !pieces || !same_record(&pieces[i], obj))
        build(base, count);
    if (!pieces || i >= table_count)
        return;
    p = &pieces[i];
    if (p->axis == NO_AXIS && !p->edge[0] && !p->edge[1] && !p->edge[2])
        return;
    {
        /* model units along an axis: [2 lo, 2 hi] becomes [2 lo - ext_lo, 2 hi + ext_hi]:
         * v' = v (L + E) / L + c, L = 2 (hi - lo), E = ext_lo + ext_hi, c = -ext_lo - 2 lo E / L */
        volatile int32_t *m = (volatile int32_t *)G_object_view_matrix;  /* rows; x vertex >> 16 */
        volatile int32_t *pos = (volatile int32_t *)G_object_view_pos;
        const uint8_t *info = *(const uint8_t *const *)G_shape_info;
        int a;
        for (a = 0; a < 3; a++) {
            int32_t lo, hi, ext_lo, ext_hi, len, more, shift;
            int r;
            if (a == p->axis) {
                lo = p->lo;
                hi = p->hi;
                ext_lo = p->ext_lo + p->edge[a];
                ext_hi = p->ext_hi + (a == 1 ? 0 : p->edge[a]);
            } else if (p->edge[a] && info) {
                const uint8_t *box = info + FT_SIZE * p->shape;  /* max x, min x, max y, min y, max z, min z */
                lo = i16(box + 4 * a + 2);
                hi = i16(box + 4 * a);
                ext_lo = p->edge[a];                 /* y: the top only (y grows downwards) */
                ext_hi = a == 1 ? 0 : p->edge[a];
            } else {
                continue;
            }
            len = 2 * (hi - lo);
            more = ext_lo + ext_hi;
            if (len <= 0 || !more)
                continue;
            shift = -ext_lo * len - 2 * lo * more;  /* c x L */
            for (r = 0; r < 3; r++) {
                int32_t column = m[3 * r + a];
                pos[r] += muldiv(column, shift, len);
                m[3 * r + a] = muldiv(column, len + more, len);
            }
        }
    }
}
