/* Perspective-correct ground at any distance (fix ground_perspective, the Modern renderer;
 * [display] ground_perspective, the director 2026-11-16: banks' textures twitched close up).
 *
 * The game drew a ground square two ways: within 4 squares (landscape_near_range 0x46BBB0)
 * perspective-correct in camera space (landscape_draw_cell_near 0x41C9CC), beyond it as two
 * affine screen-space triangles; the texture jumped by up to 1.7 texels where they met. Sites
 * ground_ring_routine and ground_near_range draw every textured square the first way; this
 * keeps the far ones precise.
 *
 * The engine draws a perspective-textured polygon (engine_draw_polygon type 4, 0x442020; the
 * landscape's nearest squares, fill 0x204 from landscape_draw_cell_near 0x41C9CC) by storing
 * poly_setup_perspective (0x446FF0) in poly_setup_hook (0x5430D4, site persp_setup_hook at
 * 0x442057). poly_clip_and_fill (0x442B04) and poly_output_unlit (0x442C42) call the hook once
 * per polygon, after near-plane clipping and before the screen-edge clippers, edge set-up and
 * span_persp (0x444870).
 *
 * The clip vertices of the polygon form a ring (GT_engine_vertex, 0x40 bytes each, in the pool
 * 0x543410 or the vertex array *0x54A1F8):
 *   +0x08  z, 16.16 view depth: (z << 16) + 1 from engine_draw_polygon's view-space path
 *          (0x441DD8-0x441DDC), 0x400000 (64.0) on a vertex made by clip_edge_near (0x443444);
 *          at least 0x400000 once near clipping has run
 *   +0x14  w = 1/z: (2^53 - 1) / [+0x08] (IDIV at 0x441E18, the same in model_op_vertices
 *          0x4413E2), 0x7FFFFFFF from clip_edge_near (0x44343D): 2^37 / z for whole z
 *   +0x18  u, then u/z: on entry the texture column, 16.16 (0-255 within the 256x256 page; the
 *          landscape writes the tile's (t % 48 & 7) x 0x200000 and + 0x1F0000, so fraction 0),
 *          copied from the polygon record's UV list at 0x441FAC-0x441FB3 / 0x44209C-0x4420A3
 *   +0x1C  v, then v/z: the texture row, likewise
 *   +0x28  the next vertex of the ring; poly_ring (0x542B70) is the first
 *
 * What the game's set-up does (0x446FF0-0x447025, for every vertex of the ring):
 *   word [+0x1A] = (u << 13) / [+0x08]   (64-bit IDIV; the low 16 bits of the quotient)
 *   word [+0x1E] = (v << 13) / [+0x08]
 * so the dword at +0x18 is (u x 2^13 / z) << 16 with u's own fraction left in the low word,
 * and +0x14 stays 2^37 / z. Each pixel, span_persp interpolates the three dwords (from the
 * edges, which take +0x14, +0x18, +0x1C as their +0x1C, +0x20, +0x24) and computes
 *   texel = exp[log(u/z >> 16) - log(w >> 16)]
 * with 4,096-per-octave tables at 0x54B740 (log of 0-32,766, read at index + 1; exp built so
 * that the texel is 256 x (u/z) / w, rounded). Only the whole parts are used: u/z is a whole
 * number at each vertex, and w >> 16 is 2^21 / z, about 4,096 / squares. At 4 squares that is
 * 1,024 (a texel to within a quarter); at 25 squares 164 and at 60 squares 68, so at the
 * distances the far draw passes reach the game's set-up is out by 2.5 to 5 texels (simulated:
 * work/logs/texture-twitch/sim.txt).
 *
 * What this does instead, for polygons drawn without a depth buffer (render_flags 0x542008 bit
 * 0x10, how the landscape is drawn; the thunk runs the game's set-up for everything else):
 *   - w is scaled by 2^s, the same s for the whole polygon, the largest that keeps every w
 *     at most W_LIMIT; w is first limited to W_LIMIT (only clip_edge_near's 0x7FFFFFFF is
 *     over it, 0.003%), as index 0x7FFF would read past the log table into the exp table;
 *   - u/z = u x w' / 2^24 as a full 16.16 value (64-bit product). With s = 0 its whole part is
 *     the game's word (u x 2^29 / [+0x08] = (u x 2^13 / z) x 2^16), and the fraction is kept;
 *     likewise v/z.
 * u/z, v/z and w are all multiplied by 2^s, so each pixel's ratio, and so the texel, is the
 * game's, but the whole parts the tables see are up to 2^s larger: about 0.5 texel (the
 * rounding) at any distance. Without a depth buffer nothing else reads w: the clippers and
 * edges interpolate it (64-bit products) and only span_persp uses it.
 *
 * Returns 1 when done, 0 to have the thunk run the game's own set-up instead (a ring this
 * wasn't written for: a non-positive w, a texture coordinate of 256 or more, or no end). */
#include "brrfix.h"

#define POLY_RING   (*(GT_engine_vertex *volatile *)G_poly_ring)  /* the polygon's first clip vertex */

/* w's whole part at most 0x7FFE: span_persp reads the log table at (w >> 16) + 1, and its
 * 32,767 entries end at index 0x7FFF; edge and span steps can't overshoot by a whole unit */
#define W_LIMIT     0x7FFEFFFFL
/* a texture coordinate, 16.16, under 256: the game's quotient then fits its word too */
#define UV_LIMIT    0x01000000L
/* a triangle clipped by the near plane and four screen edges has 8 corners; far more is a
 * broken ring */
#define RING_MAX    64

uint32_t brr_persp_setup_original = G_poly_setup_perspective;  /* poly_setup_perspective, for the thunk */
uint32_t brr_count_persp;                      /* polygons set up here (for a log line) */

int __cdecl brr_persp_setup(void)
{
    GT_engine_vertex *first = POLY_RING, *v;
    uint32_t top = 0;
    int count = 0, shift = 0;

    if (!first)
        return 1;  /* no polygon: nothing to set up */

    /* pass 1: check the ring and find the largest w, changing nothing */
    v = first;
    do {
        int32_t w = v->depth, u = v->u, t = v->v;
        if (w <= 0 || u >= UV_LIMIT || u <= -UV_LIMIT || t >= UV_LIMIT || t <= -UV_LIMIT
            || ++count > RING_MAX)
            return 0;
        if ((uint32_t)w > top)
            top = (uint32_t)w;
        v = v->next;
        if (!v)
            return 0;
    } while (v != first);

    if (top > (uint32_t)W_LIMIT)
        top = (uint32_t)W_LIMIT;
    while ((top << 1) <= (uint32_t)W_LIMIT) {  /* top > 0 and under 2^31: ends by s = 30 */
        top <<= 1;
        shift++;
    }

    /* pass 2: the same vertices, now known to be good */
    v = first;
    do {
        int32_t w = v->depth;
        int64_t scaled;
        if (w > W_LIMIT)
            w = W_LIMIT;
        scaled = (int64_t)w << shift;  /* at most W_LIMIT */
        v->depth = (int32_t)scaled;
        /* |u| < 2^24 and w' < 2^31: the product fits 55 bits, the result 31 */
        v->u = (int32_t)(((int64_t)v->u * scaled) >> 24);
        v->v = (int32_t)(((int64_t)v->v * scaled) >> 24);
        v = v->next;
    } while (v != first);

    brr_count_persp++;
    return 1;
}

/* Steady object textures ([display] object_perspective, experimental; fix object_perspective;
 * the director's Italy playtest, 2026-11-26: the shop fronts glitched). The models' textured
 * polygons are perspective-correct already (model_op_poly_textured 0x4417E0 installs the same
 * poly_setup_perspective, site object_persp_setup at 0x4417EB), but they're drawn with the depth
 * buffer, so the spans (span_persp_z 0x4446C0, span_persp_lit_z 0x4449E0, span_persp_gouraud_z
 * 0x444CE0) test and write w's whole part as the depth: w can't be scaled as above. The model's
 * vertices are also shared between its polygons, and only +0x18 and +0x1C are written afresh
 * for each one, so w mustn't change anyway.
 *
 * Each pixel those spans compute exp[log(u/z) - (log(w) - 0x8000)], whole parts only, the log
 * table being log2(n) x 4,096 read at n + 1 (0x54B740; n = 2 gives 0x1000). So instead:
 *   - u/z = u x (w + 0x8000) / 2^24 with its fraction, and likewise v/z: at s = 0 the game's
 *     value, except that w + 1/2 cancels on average the span's log(w + 1) of a w rounded down;
 *   - both scaled by 2^s, the same s for the whole polygon, the largest (up to 15) that keeps
 *     them at most W_LIMIT and keeps (w's whole part + 1) x 2^s under 0x10000. The span's
 *     index, log(u/z) - log(w) + bias, is taken to 16 bits: the game's own never falls below
 *     -0x7000, but with 4,096 s less a u/z near 0 would fall past -0x8000 and wrap round to a
 *     large texel (the director's Italy playtest, 2026-11-27: RUBBERFX's small texture read
 *     at row 235, past its end, an access violation in span_persp_z at 0x444780). Simulated
 *     with the game's tables: no texel past the texture, the same precision as without the
 *     cap (work/logs/italy-crash/sim2.py);
 *   - brr_persp_bias = 0x8000 - 4,096 s, which the three spans subtract instead of 0x8000
 *     (sites object_persp_bias_*: SUB EBX,0x8000 -> SUB EBX,[brr_persp_bias], also 6 bytes),
 *     so that the 2^s cancels exactly. Sites object_persp_reset_* put 0x8000 back before
 *     every polygon's set-up (poly_clip_and_fill 0x442AFA and poly_output_unlit 0x442C38 read
 *     poly_setup_hook there), so a polygon set up by the game always gets the game's bias.
 * u/z's rounding (up to a texel at 8,192 units, two at 16,384) goes; w's remains, half as much
 * on average. Without the depth buffer, or for a ring this wasn't written for, the thunk runs
 * the game's own set-up. */
int32_t brr_persp_bias = 0x8000;
uint32_t brr_count_persp_objects;              /* polygons set up here (for a log line) */
uint32_t brr_count_persp_held;                 /* of them, s held down by w (the log line) */
uint32_t brr_count_persp_wrapped;              /* of those, a corner's index would have wrapped */

#define SHIFT_MAX   15

/* For the log line: whether, at the scale chosen without w's limit (as built on 2026-11-26), a
 * corner's u/z or v/z would have sent the span's index past -0x8000, so that it wrapped:
 * log2(m + 1) - log2(W + 1) + 8 - s < -8, m and W the whole parts at that scale. */
static int persp_would_wrap(GT_engine_vertex *first, int old_shift)
{
    GT_engine_vertex *v = first;
    do {
        int64_t big = (int64_t)v->depth + 0x8000;
        uint64_t m = (uint64_t)(((int64_t)v->u * big) >> 24), n = (uint64_t)(((int64_t)v->v * big) >> 24);
        if (n < m)
            m = n;
        m = (m << old_shift) >> 16;
        if (((m + 1) << 16) < ((uint64_t)((v->depth >> 16) + 1) << old_shift))
            return 1;
        v = v->next;
    } while (v != first);
    return 0;
}

int __cdecl brr_persp_setup_objects(void)
{
    GT_engine_vertex *first = POLY_RING, *v;
    uint32_t top = 0, w_top = 0;
    int count = 0, shift = 0, old_shift;

    if (!first)
        return 1;

    v = first;
    do {
        int32_t w = v->depth, u = v->u, t = v->v;
        int64_t big;
        uint32_t a, b;
        if (w <= 0 || u < 0 || u >= UV_LIMIT || t < 0 || t >= UV_LIMIT || ++count > RING_MAX)
            return 0;
        big = (int64_t)w + 0x8000;
        a = (uint32_t)(((int64_t)u * big) >> 24);  /* under 2^24 x 2^31.1 / 2^24 */
        b = (uint32_t)(((int64_t)t * big) >> 24);
        if (a > top)
            top = a;
        if (b > top)
            top = b;
        if ((uint32_t)w > w_top)
            w_top = (uint32_t)w;
        v = v->next;
        if (!v)
            return 0;
    } while (v != first);

    if (top > (uint32_t)W_LIMIT)
        return 0;  /* only right at the near plane: the game's set-up */
    /* every value is under (top + 1) x 2^s once scaled, with its fraction; and the span's
     * 16-bit index mustn't wrap where u/z or v/z is near 0 (above) */
    w_top = (w_top >> 16) + 1;
    while (shift < SHIFT_MAX && (((uint64_t)top + 1) << (shift + 1)) - 1 <= (uint64_t)W_LIMIT
           && ((uint64_t)w_top << (shift + 1)) < 0x10000)
        shift++;
    old_shift = shift;
    while (old_shift < SHIFT_MAX && (((uint64_t)top + 1) << (old_shift + 1)) - 1 <= (uint64_t)W_LIMIT)
        old_shift++;
    if (old_shift > shift) {
        brr_count_persp_held++;
        if (persp_would_wrap(first, old_shift))
            brr_count_persp_wrapped++;
    }

    v = first;
    do {
        int64_t big = (int64_t)v->depth + 0x8000;
        v->u = (int32_t)(((int64_t)v->u * big) >> (24 - shift));
        v->v = (int32_t)(((int64_t)v->v * big) >> (24 - shift));
        v = v->next;
    } while (v != first);

    brr_persp_bias = 0x8000 - (shift << 12);
    brr_count_persp_objects++;
    return 1;
}

/* Texture pages in 64 KB (fix texture_pages, the Modern renderer; 2026-11-29: SNOW1 crashed at
 * the start's Carstol board, 61 units away: span_persp_lit_z's texel read at 0x444AA0 took row
 * 0xF5 of a 192-row page, a v of -11 as a byte, and read past the page's end). The spans index
 * a page with 16 bits, row:column, so a texel just outside its 192 rows reads up to 16 KB past
 * it: in 1996 whatever came next in memory, today often nothing. file_load_aligned loads each
 * 49,152-byte file into 65,536 bytes (thunks.asm, sites texture_alloc_*), and here the spare
 * rows repeat the edges: 192-223 the last row, for a texel just past the bottom, and 224-255
 * the first, for one just above the top. */
uint8_t *brr_texture_page;  /* the 64 KB block being loaded (thunks.asm), until it's filled */

void __cdecl brr_texture_loaded(uint8_t *page)
{
    static int logged;
    int row;
    if (page && page == brr_texture_page) {
        for (row = 192; row < 224; row++)
            memcpy(page + row * 256, page + 191 * 256, 256);
        for (row = 224; row < 256; row++)
            memcpy(page + row * 256, page, 256);
        if (!logged) {
            logged = 1;
            brr_log("textures: texture pages loaded into 64 KB, their 64 spare rows repeating their edges, so the "
                    "1996 texel index can't read past them (fix texture_pages)");
        }
    }
    brr_texture_page = NULL;
}
