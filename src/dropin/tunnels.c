/* Tunnels drawn in front of the ground from inside ([data] tunnel_order, experimental; the
 * Data tab's "Tunnel draw order"; the director's Italy playtest, 2026-11-26: grass popped up
 * near the end of the left-hand tunnel; Modern renderer).
 *
 * The ground is painted without the depth buffer, in the display list's far-to-near order with
 * the objects. The tunnels' inner sections (class 19) and mouths (class 27) go into the list by
 * their far side (display_list_add_object_far 0x42C0C4, display_list_add_ground_object_far
 * 0x42C358: key = centre depth + the .FT sphere's radius), so that from outside the hill they
 * run through paints over them. From inside, ground squares beyond the tunnel's end then sort
 * nearer than the pieces around the camera, and paint over their walls.
 *
 * So while the camera is inside a tunnel (in any of its pieces' .FT boxes, with INSIDE units to
 * spare), that tunnel's pieces (every piece of classes 19, 20, 27 and 28 whose box, MARGIN
 * units larger, touches another's: a run) are added by their near side instead, as other
 * objects are (display_list_add_object 0x42BCF8, display_list_add_ground_object 0x42C1A0: node
 * types 0 and 3, as the far adders' 0 and 8 but for the key), and so painted after the ground
 * squares around them. Everything else is as it was, the other tunnels included.
 *
 * display_list_draw also lights an object from its key (draw_fade 0x44BD9F, darker with
 * distance), so a near-sorted piece's brightness is put back to its far key's: brr_tunnel_object,
 * from site tunnel_fade's hook after object_draw's matrix, before any vertex is lit (light_level
 * 0x4468E0 reads it per vertex). With [display] object_shading=game, where the list switches
 * from face to vertex lighting at the first node within a few squares, the pieces ahead can be
 * lit by vertex instead of by face while the camera is inside. */
#include "brrfix.h"
#include <math.h>
#include <string.h>

#define OBJECT_SIZE   39
#define FT_SIZE       0x76
#define MARGIN        16                 /* world units between boxes that still touch */
#define INSIDE        8                  /* world units the camera may be outside a box */
#define MAX_TUNNELS   256

struct tunnel {
    int index;                           /* the level object */
    int32_t x, y, z;
    float c, s;                          /* the yaw's cosine and sine */
    int16_t box[6];                      /* max x, min x, max y, min y, max z, min z */
    int32_t wx0, wx1, wz0, wz1;          /* its box's extent in the world */
    int run;
    /* the .FT's profile (levels.md, "The profile"): x across, z along; heights from y, up negative */
    int16_t side_l, side_r, half_l, half_r, ceiling, ceiling_change;
    int roofed;                          /* a ceiling the camera can rise through (flags 0x02, 0x20 clear) */
};

static struct tunnel tunnels[MAX_TUNNELS];
static int tunnel_count;
static const uint8_t *built_base;
static int built_count = -1;
static uint8_t *fades;                   /* per level object: 0, or its far key's brightness + 1 */
static int fades_size;
static int32_t cam_seen[3];
static int run_seen = -1, cam_known;
static int logged;
static int roof_run[2] = {-1, -1};      /* per view: the run whose roof that camera was under, or -1 */
volatile uint32_t brr_tunnel_go;         /* thunks.asm: the decision just made */

static int32_t i32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static int16_t i16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }

static int tunnel_class(int c) { return c == 19 || c == 20 || c == 27 || c == 28; }

static int find_run(int i)
{
    while (tunnels[i].run != i)
        i = tunnels[i].run = tunnels[tunnels[i].run].run;
    return i;
}

static void build(const uint8_t *base, int count)
{
    const uint8_t *info = *(const uint8_t *const *)G_shape_info;
    int i, j, runs = 0;
    built_base = base;
    built_count = count;
    tunnel_count = 0;
    cam_known = 0;
    roof_run[0] = roof_run[1] = -1;
    if (count > fades_size) {
        if (fades)
            HeapFree(GetProcessHeap(), 0, fades);
        fades = (uint8_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (uint32_t)count);
        fades_size = fades ? count : 0;
    } else if (fades) {
        memset(fades, 0, (size_t)fades_size);
    }
    if (!info)
        return;
    for (i = 0; i < count && tunnel_count < MAX_TUNNELS; i++) {
        const uint8_t *obj = base + i * OBJECT_SIZE, *box;
        struct tunnel *t = &tunnels[tunnel_count];
        int16_t shape = i16(obj + 0x20);
        float a;
        int k;
        if (!tunnel_class(i16(obj + 0x22)) || shape < 0 || i16(obj + 0xC) || i16(obj + 0x10))
            continue;
        box = info + FT_SIZE * shape;
        t->index = i;
        t->x = i32(obj);
        t->y = i32(obj + 4);
        t->z = i32(obj + 8);
        a = (float)(uint16_t)i16(obj + 0xE) * (float)(6.283185307179586 / 65536.0);
        t->c = (float)cos(a);
        t->s = (float)sin(a);
        for (k = 0; k < 6; k++)
            t->box[k] = i16(box + 2 * k);
        t->side_l = i16(box + 0x20);
        t->side_r = i16(box + 0x22);
        t->half_l = i16(box + 0x24);
        t->half_r = i16(box + 0x26);
        t->ceiling = i16(box + 0x28);
        t->ceiling_change = i16(box + 0x2A);
        t->roofed = !(i16(box + 0x30) & 0x22) && t->side_r > t->side_l && t->half_l > 0 && t->half_r > 0
                    && t->ceiling < 0;
        /* the box's corners in the world: +x goes to (c, -s), +z to (s, c) (joins.c) */
        t->wx0 = t->wz0 = 0x7FFFFFFF;
        t->wx1 = t->wz1 = -0x7FFFFFFF;
        for (k = 0; k < 4; k++) {
            float mx = t->box[k & 1 ? 1 : 0], mz = t->box[k & 2 ? 5 : 4];
            int32_t wx = t->x + (int32_t)floor(t->c * mx + t->s * mz + 0.5f);
            int32_t wz = t->z + (int32_t)floor(-t->s * mx + t->c * mz + 0.5f);
            if (wx < t->wx0) t->wx0 = wx;
            if (wx > t->wx1) t->wx1 = wx;
            if (wz < t->wz0) t->wz0 = wz;
            if (wz > t->wz1) t->wz1 = wz;
        }
        t->run = tunnel_count++;
    }
    for (i = 0; i < tunnel_count; i++)
        for (j = i + 1; j < tunnel_count; j++) {
            const struct tunnel *a = &tunnels[i], *b = &tunnels[j];
            if (a->wx0 - MARGIN > b->wx1 || b->wx0 - MARGIN > a->wx1
                || a->wz0 - MARGIN > b->wz1 || b->wz0 - MARGIN > a->wz1
                || a->y + a->box[3] - MARGIN > b->y + b->box[2] || b->y + b->box[3] - MARGIN > a->y + a->box[2])
                continue;
            tunnels[find_run(i)].run = find_run(j);
        }
    for (i = 0; i < tunnel_count; i++)
        if (find_run(i) == i)
            runs++;
    for (i = 0; i < tunnel_count; i++)
        tunnels[i].run = find_run(i);
    if (logged++ < 8)
        brr_log("tunnels: %d tunnel pieces in %d tunnels (of %d objects; [data] tunnel_order)", tunnel_count, runs, count);
}

/* the run whose pieces hold the camera, or -1 */
static int camera_run(void)
{
    const volatile int32_t *cam = (const volatile int32_t *)G_camera_pos;
    int32_t cx = cam[0], cy = cam[1], cz = cam[2];
    int i;
    if (cam_known && cx == cam_seen[0] && cy == cam_seen[1] && cz == cam_seen[2])
        return run_seen;
    cam_seen[0] = cx;
    cam_seen[1] = cy;
    cam_seen[2] = cz;
    cam_known = 1;
    run_seen = -1;
    for (i = 0; i < tunnel_count; i++) {
        const struct tunnel *t = &tunnels[i];
        float dx = (float)(cx - t->x), dz = (float)(cz - t->z);
        float vx = dx * t->c - dz * t->s, vz = dx * t->s + dz * t->c;
        int32_t dy = cy - t->y;
        if (vx >= t->box[1] - INSIDE && vx <= t->box[0] + INSIDE && vz >= t->box[5] - INSIDE && vz <= t->box[4] + INSIDE
            && dy >= t->box[3] - INSIDE && dy <= t->box[2] + INSIDE) {
            run_seen = t->run;
            break;
        }
    }
    return run_seen;
}

/* draw_fade as display_list_draw would give it for the far adder's node */
static int far_fade(const uint8_t *obj)
{
    const volatile int32_t *cam = (const volatile int32_t *)G_camera_pos;
    const volatile int32_t *row = (const volatile int32_t *)G_camera_matrix + 6;  /* the view's forward row */
    const uint8_t *info = *(const uint8_t *const *)G_shape_info;
    uint32_t sum = (uint32_t)(i32(obj + 4) - cam[1]) * (uint32_t)row[1]
                 + (uint32_t)(i32(obj) - cam[0]) * (uint32_t)row[0]
                 + (uint32_t)(i32(obj + 8) - cam[2]) * (uint32_t)row[2];
    int32_t key = ((int32_t)sum >> 15) + i16(info + FT_SIZE * i16(obj + 0x20) + 0xC);
    int32_t level = *(const volatile int32_t *)G_detail_level;
    int32_t f = (i16(obj + 0x22) == 27 ? level : level - 2) * 512 - key;  /* node types 8 and 0 */
    if (f < 0)
        f = 0;
    f >>= 4;
    return f > 255 ? 255 : f;
}

static int level_index(const uint8_t *obj, const uint8_t **base_out, int *count_out)
{
    const uint8_t *base = *(const uint8_t *const *)G_scenery_objects;
    int count = *(const uint16_t *)G_scenery_object_count;
    uint32_t offset;
    if (!base || obj < base)
        return -1;
    offset = (uint32_t)(obj - base);
    if (offset >= (uint32_t)count * OBJECT_SIZE || offset % OBJECT_SIZE)
        return -1;
    *base_out = base;
    *count_out = count;
    return (int)(offset / OBJECT_SIZE);
}

/* thunks.asm, sites tunnel_order_*: 1 to add the piece by its near side */
int __cdecl brr_tunnel_near(const uint8_t *obj)
{
    const uint8_t *base;
    int count, i = level_index(obj, &base, &count), k, run;
    if (i < 0)
        return 0;
    if (base != built_base || count != built_count)
        build(base, count);
    if (!fades || i >= fades_size)
        return 0;
    fades[i] = 0;
    run = camera_run();
    if (run < 0)
        return 0;
    for (k = 0; k < tunnel_count; k++)
        if (tunnels[k].index == i) {
            if (tunnels[k].run != run)
                return 0;
            fades[i] = (uint8_t)(far_fade(obj) + 1);
            return 1;
        }
    return 0;
}

/* thunks.asm, after object_draw's camera x object product (site tunnel_fade), for each object
 * drawn: a level piece sorted by its near side lit as if far-sorted */
void __cdecl brr_tunnel_object(void)
{
    const uint8_t *obj = *(const uint8_t *const *)G_object_current, *base;
    int count, index = level_index(obj, &base, &count);
    if (index >= 0 && obj == built_base + index * OBJECT_SIZE && fades && index < fades_size && fades[index])
        *(volatile uint8_t *)G_draw_fade = (uint8_t)(fades[index] - 1);
}

/* ---- The camera kept out of the hill ([camera] tunnels; the director's play-test, 2026-12-19:
 * "flashes of sky when flying through the tunnels") ----
 *
 * A tunnel section is a box with a roof under the hill, and the hill is ground: drawn from above
 * only. A camera above the roof, inside the hill, sees the roof from behind (left out) and the hill
 * from below (left out): sky, with the tunnel's inside below it, as if roofless. Within 64 units
 * under the roof the near plane cuts the roof away over the camera: sky again. The follow camera
 * gets there: in a tunnel it hangs 90 above the truck (camera.md, "Mode 4 in a tunnel"), and
 * Hawaii's helicopters fly in tunnels 400 tall; and as the truck leaves a tunnel, the camera
 * behind it, still inside, climbs back toward its preset's height over the truck through the rock
 * (on the higher Elasticam presets, F2: 700 and 1,400, for up to a third of a second).
 *
 * So, with the Modern renderer and for drawing only (the game's camera and everything the race
 * reads are as they were): while the drawn camera is over a roofed piece's footprint (classes 19,
 * 20, 27, 28 with a ceiling in their .FT profile), it's kept ROOF_CLEAR under the roof if the
 * truck it watches is in that tunnel, or if the camera itself was under that tunnel's roof in the
 * last picture and the truck hasn't gone up over its hill (the truck has gone out ahead of it: it
 * follows it out through the portal, not up through the rock). Past each open end of such a
 * tunnel the limit rises by as much as the camera is past it, for RAMP_LENGTH, so it's brought
 * down as it comes in rather than at the portal, and climbs no steeper than that as it leaves.
 * A camera inside the hill otherwise goes under the roof if the truck is coming up to an open end
 * at the tunnel's height (the limit rising past that end in the same way), and else GROUND_CLEAR
 * over the ground, as the game keeps cameras. Lowered or raised, it's turned to look at the same
 * point above the truck. */
#define ROOF_CLEAR    72      /* world units under a roof: the near plane (64) and a little */
#define GROUND_CLEAR  50      /* over the ground, as camera_keep_above_ground keeps it */
#define RAMP_LENGTH   2048    /* how far past an open end the limit reaches */
#define LAND_HEIGHTS  ((const volatile uint8_t *)G_land_heights)

static uint32_t camera_moves, camera_moved, camera_frames;

/* landscape_height_at (0x41D754), as weld.c's height_at: the ground's y (down) at x, z */
static int32_t ground_y(int32_t x, int32_t z)
{
    int32_t fx = x & 0x1FF, fz = z & 0x1FF;
    int32_t cx = (x >> 9) & 0xFF, cz = (z >> 9) & 0xFF, cx1 = (cx + 1) & 0xFF, cz1 = (cz + 1) & 0xFF;
    int32_t h00 = -16 * LAND_HEIGHTS[cz * 256 + cx], h11 = -16 * LAND_HEIGHTS[cz1 * 256 + cx1], base, sum;
    if (fx > fz) {
        base = -16 * LAND_HEIGHTS[cz * 256 + cx1];
        sum = (0x200 - fx) * (h00 - base) + fz * (h11 - base);
    } else {
        base = -16 * LAND_HEIGHTS[cz1 * 256 + cx];
        sum = (0x200 - fz) * (h00 - base) + fx * (h11 - base);
    }
    return base + sum / 512;
}

static int ensure_built(void)
{
    const uint8_t *base = *(const uint8_t *const *)G_scenery_objects;
    int count = *(const uint16_t *)G_scenery_object_count;
    if (!base || count <= 0 || !*(const uint8_t *const *)G_shape_info)
        return 0;
    if (base != built_base || count != built_count)
        build(base, count);
    return tunnel_count;
}

/* the run of the piece whose box holds a point (INSIDE units to spare), or -1 */
static int run_at(int32_t x, int32_t y, int32_t z)
{
    int i;
    for (i = 0; i < tunnel_count; i++) {
        const struct tunnel *t = &tunnels[i];
        float dx = (float)(x - t->x), dz = (float)(z - t->z);
        float vx = dx * t->c - dz * t->s, vz = dx * t->s + dz * t->c;
        int32_t dy = y - t->y;
        if (vx >= t->box[1] - INSIDE && vx <= t->box[0] + INSIDE && vz >= t->box[5] - INSIDE && vz <= t->box[4] + INSIDE
            && dy >= t->box[3] - INSIDE && dy <= t->box[2] + INSIDE)
            return t->run;
    }
    return -1;
}

/* Where x, z is against a roofed piece: 0 if beside it (outside its sides); else how far past its
 * nearer open end (*past, 0 or less over its footprint) and the roof's y over there (*roof_y) */
static int against(const struct tunnel *t, int32_t x, int32_t z, float *past, int32_t *roof_y)
{
    float dx = (float)(x - t->x), dz = (float)(z - t->z);
    float vx = dx * t->c - dz * t->s, vz = dx * t->s + dz * t->c, half, along;
    if (!t->roofed || vx < t->side_l || vx > t->side_r)
        return 0;
    /* the half-length runs straight across from the left side's to the right side's */
    half = t->half_l + (t->half_r - t->half_l) * (vx - t->side_l) / (float)(t->side_r - t->side_l);
    along = vz < -half ? -half : vz > half ? half : vz;
    *past = (vz < 0 ? -vz : vz) - half;
    *roof_y = t->y + (int32_t)floor(t->ceiling + t->ceiling_change * along / half + 0.5f);
    return 1;
}

/* The y the camera at x, y, z should be drawn at (y itself if it's clear), given its truck (at
 * tx, ty, tz, in tunnel run truck_run or -1) and *run: the run whose roof the camera was under in
 * the last picture (or -1), which it sets for this one: the run it's under, or the one whose open
 * end it's within RAMP_LENGTH of and kept by. A run is the camera's to keep to while the truck is
 * in it, or comes up to an open end of it under its roof's height (within RAMP_LENGTH, between its
 * sides), or the camera was under its roof, unless the truck has since gone up over its hill. */
static int32_t camera_clear_y(int32_t x, int32_t y, int32_t z, int truck_run, int32_t tx, int32_t ty,
                              int32_t tz, int *run)
{
    int32_t ramp_y = y, limit, ground, roof;
    int i, held = *run, coming = -1, ramp_run = -1;
    float past;
    for (i = 0; i < tunnel_count; i++) {  /* where the truck is against the tunnels */
        const struct tunnel *t = &tunnels[i];
        if (!against(t, tx, tz, &past, &roof))
            continue;
        if (past <= 0 && ty < roof && t->run == held && held != truck_run)
            held = -1;  /* the truck has gone up over that tunnel's hill: the camera goes after it */
        if (past > 0 && past < RAMP_LENGTH && ty > roof && coming < 0)
            coming = t->run;  /* the truck in front of an open end, at the tunnel's height */
    }
    *run = -1;
    for (i = 0; i < tunnel_count; i++) {
        const struct tunnel *t = &tunnels[i];
        int keep = t->run == truck_run || t->run == held, nearby = keep || t->run == coming;
        if (!against(t, x, z, &past, &limit))
            continue;
        limit += ROOF_CLEAR;
        if (past <= 0) {  /* over the footprint: this piece decides */
            if (y >= limit || keep) {  /* under the roof, or kept there */
                *run = t->run;
                return y >= limit ? y : limit;
            }
            ground = ground_y(x, z) - GROUND_CLEAR;
            if (y <= ground)
                return y;  /* over the hill */
            if (!nearby)
                return ground;  /* in the hill, the truck elsewhere: out over the hill, as the game keeps it */
            *run = t->run;
            return limit;  /* in the hill, the truck coming to the tunnel: under the roof */
        }
        if (nearby && past < RAMP_LENGTH) {  /* past an open end of a tunnel it keeps to */
            ramp_run = keep ? t->run : ramp_run;
            limit -= (int32_t)past;
            if (y < limit && limit > ramp_y)
                ramp_y = limit;
        }
    }
    *run = ramp_run;
    return ramp_y;
}

/* camera.c, after the drawn camera is settled (position x, y, z and angles pitch, yaw, roll, as
 * camera_update leaves them for the renderer): the record's camera, with its truck at +0x40 */
void brr_tunnel_camera(uint32_t record, int32_t *pos, int16_t *angles)
{
    const uint8_t *camera = (const uint8_t *)record, *vehicle;
    int mode = *(const uint16_t *)camera, truck_run = -1;
    int32_t vx, vy, vz, y, aim;
    double r, before, after, pitch;
    /* not with the Original renderer (frozen: SPEC), in the cab (mode 1) or at the trackside points (mode 3) */
    if (!cfg.camera_tunnels || !brr_renderer_active || mode == 1 || mode == 3)
        return;
    vehicle = *(const uint8_t *const *)(camera + 0x40);
    if (!vehicle || !ensure_built())
        return;
    if (++camera_frames % 2800 == 0)
        brr_log("tunnels: the camera kept out of the hill in %lu of the last 2800 pictures ([camera] tunnels)",
                (unsigned long)camera_moved);
    if (camera_frames % 2800 == 0)
        camera_moved = 0;
    vx = i32(vehicle);
    vy = i32(vehicle + 4);
    vz = i32(vehicle + 8);
    if (vehicle[0x2DB])  /* in_tunnel (scenery_tunnel_check) */
        truck_run = run_at(vx, vy, vz);
    y = camera_clear_y(pos[0], pos[1], pos[2], truck_run, vx, vy, vz, &roof_run[record == G_camera_view2]);
    if (y == pos[1])
        return;
    /* looking at the same point: the aim's height over the truck (+0x54, blended as camera_mode4 does) */
    aim = i32(camera + 0x54);
    if (mode == 4 && (camera[0x44] & 0x7F))
        aim += (i32(camera + 0x48) - aim) * (int32_t)(camera[0x44] & 0x7F) / 100;
    r = sqrt((double)(vx - pos[0]) * (vx - pos[0]) + (double)(vz - pos[2]) * (vz - pos[2]));
    before = atan2((double)(vy - aim - pos[1]), r);
    after = atan2((double)(vy - aim - y), r);
    pitch = angles[0] + (after - before) * (65536.0 / 6.283185307179586);
    if (pitch > 0x2000)
        pitch = 0x2000;
    if (pitch < -0x2000)
        pitch = -0x2000;
    angles[0] = (int16_t)floor(pitch + 0.5);
    camera_moved++;
    if (camera_moves++ < 4)
        brr_log("tunnels: the camera kept out of the hill at race tick %lu (y %ld to %ld at %ld, %ld; the truck %s)",
                (unsigned long)*GAME_TICK_COUNT, (long)pos[1], (long)y, (long)pos[0], (long)pos[2],
                truck_run >= 0 ? "in a tunnel" : "elsewhere");
    pos[1] = y;
}
