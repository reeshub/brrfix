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
 * distance), so a near-sorted piece's brightness is put back to its far key's: brr_tunnel_fade,
 * from site join_runs' hook after object_draw's matrix, before any vertex is lit (light_level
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

/* joins.c's brr_join_stretch, for each level object drawn: a near-sorted piece lit as if far-sorted */
void brr_tunnel_fade(const uint8_t *obj, int index)
{
    if (obj == built_base + index * OBJECT_SIZE && fades && index < fades_size && fades[index])
        *(volatile uint8_t *)G_draw_fade = (uint8_t)(fades[index] - 1);
}
