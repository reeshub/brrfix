/* Polygons the game's near-plane clipper can't clip, left out (fix near_clip; the director,
 * 2026-11-29: a hard crash jumping over the white steps into Italy's town, "An integer divide by
 * zero was encountered at address 0044343b", and a hang). The Modern renderer's safety net only
 * (the director, 2026-11-30): the broken models themselves are corrected as they load (the
 * content patches, [data] model_fixes, both renderers), and the Original renderer and DOS have
 * just those.
 *
 * A polygon with corners behind the camera's near plane (view z under 64) and in front of it goes
 * to clip_poly_near (0x443330). The op that built its ring (model_op_poly_flat and its kin, or
 * engine_draw_polygon) linked the corners through +0x28 (next) and +0x2C (previous), counted the
 * corners behind in poly_mode's low word (0x5430CC: the whole part of the depth, the word at +0xA,
 * under 64) and kept the last of them in poly_last_near (0x542B78). clip_poly_near walks the ring
 * from that corner for one in front (depth above 0x400000), cuts its edges there with
 * clip_edge_near (0x4433F0), which divides by the whole parts' difference (0x44343B), and trusts
 * all of this. A ring it can't clip:
 *   - a polygon listing a corner twice. Italy's STATUE.3DW has five, [78, 84, 78] and the like:
 *     the linking makes the repeated corner its own next and previous, so with it behind the walk
 *     goes round that one corner forever (the hang, 0x44338F-0x443397), and it's counted twice;
 *     INGAME.WAP's FLAMES.3DW (the nitro flames) has [4, 4, 1, 3], counted twice too, so the
 *     second cut can reach the clipper's own new corner (depth exactly 0x400000);
 *   - an edge from a corner the walk takes as behind (depth up to 0x400000) to one in front whose
 *     depths have the same whole part: a depth of exactly 64.0, behind for the clipper but not
 *     for the count, divided by zero (0x44343B);
 *   - no corner in front for the clipper (all at 64.0 or behind), another endless walk.
 * Such a polygon has no area or lies on the near plane, so leaving it out of that one picture
 * shows nothing. Every other ring goes on to the game's own clipper unchanged. */
#include "brrfix.h"

#define NEAR_DEPTH  0x400000L     /* 64.0 in 16.16: the near plane */
#define RING_MAX    64            /* corners a ring may have (a clipped triangle has at most 8) */

#define LAST_NEAR   (*(uint8_t *volatile *)G_poly_last_near)
#define NEAR_COUNT  (*(volatile uint16_t *)G_poly_mode)   /* the low word: corners counted behind */

static uint32_t dropped, logged, checks, corners_walked;
static int64_t timed_ticks;   /* [debug] near_clip_time: the clock's ticks for TIME_REPEAT checks, summed */
static uint32_t timed_checks;
#define TIME_REPEAT 100

/* As the counting ops: CMP word [corner+0xA],0x40; JS (the whole part's signed word, under 64) */
static int counted_behind(int32_t z)
{
    return (int16_t)(uint16_t)((uint16_t)((uint32_t)z >> 16) - 0x40u) < 0;
}

/* As clip_poly_near: MOV EAX,0x400000; CMP EAX,[corner+8]; JNS (behind or on the plane) */
static int clipped_behind(int32_t z)
{
    return (int32_t)((uint32_t)NEAR_DEPTH - (uint32_t)z) >= 0;
}

struct ring {
    int corners, behind, in_front, zero_edge, linked, closed;
};

/* Walks the ring from start as clip_poly_near would; 1 if it can clip it */
static int ring_check(uint8_t *start, struct ring *r)
{
    uint8_t *corner = start;
    int corners = 0, behind = 0, in_front = 0, zero_edge = 0, linked = 1;
    do {
        uint8_t *next = *(uint8_t **)(corner + 0x28);
        int32_t z = *(int32_t *)(corner + 8), z_next;
        if (!next || *(uint8_t **)(next + 0x2C) != corner) {
            linked = 0;
            break;
        }
        z_next = *(int32_t *)(next + 8);
        behind += counted_behind(z);
        in_front += !clipped_behind(z);
        if (clipped_behind(z) != clipped_behind(z_next) && (z >> 16) == (z_next >> 16))
            zero_edge = 1;
        corner = next;
        corners++;
    } while (corner != start && corners < RING_MAX);
    r->corners = corners;
    r->behind = behind;
    r->in_front = in_front;
    r->zero_edge = zero_edge;
    r->linked = linked;
    r->closed = corner == start;
    return linked && corner == start && corners >= 3 && behind == NEAR_COUNT && in_front > 0 && !zero_edge;
}

/* thunks.asm, site near_clip_entry: 1 if clip_poly_near can clip the current polygon, 0 to leave it out */
int __cdecl brr_near_clip_check(void)
{
    uint8_t *start = LAST_NEAR;
    struct ring r;
    int ok;
    if (!start)
        return 0;
    if (cfg.debug_near_clip_time) {  /* repeated, so the clock's own cost doesn't swamp it */
        int64_t t = brr_qpc();
        int i;
        for (i = 0; i < TIME_REPEAT; i++)
            ring_check(start, &r);
        timed_ticks += brr_qpc() - t;
        timed_checks++;
    }
    ok = ring_check(start, &r);
    checks++;
    corners_walked += r.corners;
    if (ok)
        return 1;
    dropped++;
    if (logged < 5) {
        logged++;
        brr_log("near clip: a polygon the game's clipper can't clip left out (%d corner(s) round its ring%s, "
                "%d behind the near plane of %u counted, %d in front%s)%s", r.corners,
                !r.linked ? ", broken links" : !r.closed ? ", not closed" : "", r.behind, (unsigned)NEAR_COUNT,
                r.in_front, r.zero_edge ? ", an edge across the plane in the same unit" : "",
                logged == 5 ? "; further ones not logged" : "");
    }
    return 0;
}

/* render.c's report: how many polygons crossed the near plane (each checked once), and with
 * [debug] near_clip_time the check's cost */
void brr_near_clip_report(void)
{
    if (checks) {
        if (timed_checks)
            brr_log("near clip: %lu polygons across the near plane checked (%lu corners), %lu left out; a check "
                    "takes %ld ns, %ld us in all", (unsigned long)checks, (unsigned long)corners_walked,
                    (unsigned long)dropped,
                    (long)(timed_ticks * 1000000000 / brr_qpc_freq() / TIME_REPEAT / timed_checks),
                    (long)(timed_ticks * 1000000 / brr_qpc_freq() / TIME_REPEAT * checks / timed_checks));
        else
            brr_log("near clip: %lu polygons across the near plane checked (%lu corners), %lu left out",
                    (unsigned long)checks, (unsigned long)corners_walked, (unsigned long)dropped);
    }
    checks = corners_walked = dropped = timed_checks = 0;
    timed_ticks = 0;
}
