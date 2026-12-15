/* Flat object face lighting ([display] flat_objects=1, the default; the Modern renderer; the
 * launcher's Renderer tab, Engine fixes: "Plain billboard bases" under Engine enhancements at
 * first, then "Billboard face lighting", and since 2026-12-02 "Flat object face lighting"; the
 * director, 2026-12-01: "The gradient underneath the trackside billboards has always looked
 * "off" to me ... replace all of the bottom part underneath these billboards with the dark grey";
 * 2026-12-02: "a construction fence in the middle of the Australia track ... a gradient is being
 * applied along its bottom edge. Please apply the same fix and attempt to find any other flat
 * objects that may be affected").
 *
 * A flat object drawn from both sides (a billboard, a fence panel, a sign, a flag, a banner, a
 * palm's or a plant's leaves) has corners shared by a front and a back face, whose normals cancel,
 * so the loader gives them no smooth-lighting normal (model_vertex_normal stores nothing and the
 * corner keeps whatever the new array held), or, where the two only nearly cancel, one in
 * whatever direction the rounding left (models.md, "What the loader does to a model"). Lit
 * smoothly, which the Modern renderer does at every distance, those polygons show a gradient that
 * follows nothing in the scene. Lit by face (Object lighting: Flat) each polygon has one shade,
 * from its own face's normal. model-check --normals works the loader's normals out for every
 * model; the 109 scenery models with such corners (in the courses' archives: not the vehicles or
 * the menus' figures) are data/dropin-patches.json's flat_objects, which patch.c recognises as
 * they load (their first 32 bytes, then size and SHA-256).
 *
 * The billboards (BILBORD1, 2 and 3, in 23 levels' archives) are one board drawn from both sides
 * above a panel drawn from both sides: a back in colour 47 (face 0), the panel's front and back
 * in the greys 46 and 45 (faces 1 and 2, on corners 0, 1, 4 and 5) and the picture (face 3, on
 * 2, 3, 4 and 5). Every corner belongs to a front and a back face. Lit by face the panel is a
 * light grey where it faces the sun and a dark grey (its own colour, light level 0: there is no
 * ambient light) where it doesn't. From 2026-12-01 its faces had no normal, so the dark grey
 * throughout; since 2026-12-03 (the director: "too dark - use the later lighting fix that we came
 * up with for the other flat-faced objects") they're lit by face like the rest.
 *
 * So, with the setting on (the billboards recognised before model_link by their first three
 * polygons, the same 96 bytes at +0xCC in all seven distinct copies and in no other model:
 * model-check; listed or not, site model_link_hook keeps them):
 *  - a flat object (the billboards among them) is lit by face, as SNOW1's billboards already are
 *    (their class, 36, is the game's own "always lit by face", levels.md): just before the list is
 *    drawn (site display_list_call), its node goes from type 0 or 3 to the game's mode-1 types 4
 *    or 5, which display_list_draw draws with engine_set_shading(1) and then puts smooth lighting
 *    back. Type 5 also fits it to the ground first, as 3 does; its darkening with distance starts
 *    2 squares nearer, which the distance fog moves out of the way (fog.c). The rest of the
 *    scenery, and every vehicle, keeps smooth lighting.
 *  - the tunnels' pieces (scenery classes 19, the sections, and 27, the mouths) are lit by face
 *    too (the director, 2026-12-14: "multi-segment tunnels (like Italy's) have different lighting
 *    gradients in each segment, which looks inconsistent"): lit smoothly, each piece's corners
 *    take their normals from its own faces alone and the sun's angle to its own yaw, so every
 *    section had a gradient of its own, stepping at each seam. By face, every wall, roof and
 *    floor of a straight run has one shade, the same in every piece.
 *  - so are the bridges' pieces (the director, 2026-12-15: "Could the same lighting fix that we
 *    used for the interior of tunnels also be applied here to make the bridge walls appear as one
 *    continuous run, lighting-wise? (bridge walls and top coping stones)"): Italy's and Spain's 16
 *    BRIDGE pieces and Spain's BRIJBIT decks, Mars's BRIDGE and BRIDGEND, Venus's VBRIDGE and
 *    VBRIDGEN, Kenya's WOODBRIJ, France's NEWBRIJ1 and 2, the Arctic's and Scotland's ICEBRIJ2,
 *    Germany's and Norway's BR_END and BR_MID: by name (the model cache's), as their classes are
 *    shared with other scenery; each model's answer kept by its address. */
#include "brrfix.h"
#include <string.h>

#define LIST_SENTINEL ((uint8_t *)G_display_list)
#define MAX_MODELS    96
#define SIGNATURE_AT  0xCC

static const uint8_t signature[96] = {
    0x02, 0, 0, 0, 0x04, 0, 0, 0, 0x2F, 0, 0, 0, 0x00, 0, 0, 0,  /* poly_flat 4 corners, colour 47, face 0 */
    0x05, 0, 0, 0, 0x04, 0, 0, 0, 0x03, 0, 0, 0, 0x02, 0, 0, 0,  /* 5, 4, 3, 2 */
    0x02, 0, 0, 0, 0x04, 0, 0, 0, 0x2E, 0, 0, 0, 0x01, 0, 0, 0,  /* colour 46, face 1 */
    0x01, 0, 0, 0, 0x00, 0, 0, 0, 0x04, 0, 0, 0, 0x05, 0, 0, 0,  /* 1, 0, 4, 5 */
    0x02, 0, 0, 0, 0x04, 0, 0, 0, 0x2D, 0, 0, 0, 0x02, 0, 0, 0,  /* colour 45, face 2 */
    0x05, 0, 0, 0, 0x04, 0, 0, 0, 0x00, 0, 0, 0, 0x01, 0, 0, 0}; /* 5, 4, 0, 1 */

static const uint8_t *models[MAX_MODELS];  /* the flat objects loaded (the cache's addresses) */
static uint32_t added[MAX_MODELS], adds;   /* when each was kept, to reuse the oldest */
static char table_level[9];                /* the course they're of (level_name, up to its '.') */
static const uint8_t *pending;             /* recognised, its link to come */
static const char *pending_name;           /* its file (NULL: a billboard not in the list) */
static int pending_billboard, model_count;
static uint32_t retyped, frames;

static int readable(const void *address, uint32_t size)
{
    MEMORY_BASIC_INFORMATION info;
    if (!VirtualQuery(address, &info, sizeof info) || info.State != MEM_COMMIT)
        return 0;
    return (uintptr_t)address + size <= (uintptr_t)info.BaseAddress + info.RegionSize;
}

int brr_flat_wanted(void)
{
    return cfg.flat_objects && brr_renderer_active;
}

static int known(const uint8_t *model)
{
    int i;
    for (i = 0; i < MAX_MODELS; i++)
        if (models[i] && models[i] == model)
            return i;
    return -1;
}

/* A model as loaded, before model_link (patch.c, brr_content_model): a billboard, or a flat
 * object of the list (listed: its file name, from patch.c)? */
void brr_flat_loaded(const uint8_t *data, const char *listed)
{
    pending = NULL;
    if (!brr_flat_wanted())
        return;
    pending_billboard = readable(data, SIGNATURE_AT + sizeof signature)
                     && memcmp(data + SIGNATURE_AT, signature, sizeof signature) == 0;
    if (pending_billboard || listed) {
        pending = data;
        pending_name = listed;
    }
}

/* Just after model_link (thunks.asm, brr_hook_model_link): the model kept as a flat object. Any
 * other model at an address a flat object had (a new level's cache) is forgotten. A course loads
 * at most 17 flat objects, but its cache rarely puts them where the last course's were, so until
 * 2026-12-10 the slots of courses played before filled up (seven or eight courses: a tournament,
 * or the attract mode's demos; the director: England's billboard bases "still" had the gradient,
 * "towards the end of a long tournament"). The table now holds one course's: the first flat
 * object loaded for another course (level_name 0x44AF5A, which the game sets before it loads a
 * level) empties it (the director, 2026-12-11: "There's no need to maintain lists like this
 * outside of the specific race that it applies to"). Were it ever full, the slot taken longest ago
 * is reused (each slot's `added` stamp). */
void __cdecl brr_flat_linked(uint8_t *data)
{
    int i = known(data);
    if (data != pending) {
        if (i >= 0) {
            models[i] = NULL;
            model_count--;
        }
        return;
    }
    pending = NULL;
    {
        const char *level = (const char *)G_level_name;
        char now[sizeof table_level];
        int k;
        for (k = 0; k < (int)sizeof now - 1 && level[k] && level[k] != '.'; k++)
            now[k] = level[k];
        now[k] = 0;
        if (strcmp(now, table_level) != 0) {
            memset(models, 0, sizeof models);
            memset(added, 0, sizeof added);
            model_count = 0;
            i = -1;
            strcpy(table_level, now);
        }
    }
    if (i < 0) {
        int j;
        for (i = 0; i < MAX_MODELS && models[i]; i++)
            ;
        if (i == MAX_MODELS) {
            for (i = 0, j = 1; j < MAX_MODELS; j++)
                if (added[j] < added[i])
                    i = j;
            model_count--;
        }
        models[i] = data;
        added[i] = ++adds;
        model_count++;
    }
    {
        static int logged;
        if (logged++ < 40)
            brr_log("flat objects: %s at 0x%08lX lit by face", pending_name ? pending_name : "a billboard",
                    (unsigned long)(uintptr_t)data);
    }
}

/* Whether a model is one of the bridges' pieces, by its name (up to its '.', any case): each
 * model's answer kept by its address, forgotten when the course changes (brr_flat_nodes) */
#define BRIDGE_MODELS 64
static const void *bridge_model[BRIDGE_MODELS];
static uint8_t bridge_answer[BRIDGE_MODELS];
static int bridge_next;
static char bridge_level[9];
static int bridge_piece(const void *model)
{
    static const char *const names[] = {"BRIDGE", "BRIDGEND", "BRIJBIT", "VBRIDGE", "VBRIDGEN", "WOODBRIJ",
                                        "NEWBRIJ1", "NEWBRIJ2", "ICEBRIJ2", "BR_END", "BR_MID"};
    const char *name;
    char upper[16];
    int i, answer = 0;
    if (!model)
        return 0;
    for (i = 0; i < BRIDGE_MODELS; i++)
        if (bridge_model[i] == model)
            return bridge_answer[i];
    name = brr_model_name(model);
    for (i = 0; i < (int)sizeof upper - 1 && name[i] && name[i] != '.'; i++)
        upper[i] = (char)(name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i]);
    upper[i] = 0;
    for (i = 0; i < (int)(sizeof names / sizeof names[0]); i++)
        if (!strcmp(upper, names[i]))
            answer = 1;
    bridge_model[bridge_next] = model;
    bridge_answer[bridge_next] = (uint8_t)answer;
    bridge_next = (bridge_next + 1) % BRIDGE_MODELS;
    return answer;
}

/* the kept answers forgotten when the course changes: another course's models reuse addresses */
static void bridge_course(void)
{
    const char *level = (const char *)G_level_name;
    char now[sizeof bridge_level];
    int k;
    for (k = 0; k < (int)sizeof now - 1 && level[k] && level[k] != '.'; k++)
        now[k] = level[k];
    now[k] = 0;
    if (strcmp(now, bridge_level) != 0) {
        memset(bridge_model, 0, sizeof bridge_model);
        bridge_next = 0;
        strcpy(bridge_level, now);
    }
}

/* Whether a node's item is one of the level's tunnel pieces (class 19 or 27) or a bridge's piece */
static int tunnel_piece(const uint8_t *object)
{
    const uint8_t *base = *(const uint8_t *const *)G_scenery_objects;
    int count = *(const uint16_t *)G_scenery_object_count;
    int16_t kind;
    if (!object || !base || object < base || object >= base + (size_t)count * 39 || (size_t)(object - base) % 39)
        return 0;
    memcpy(&kind, object + 0x22, 2);
    return kind == 19 || kind == 27 || bridge_piece(*(const void *const *)(object + 0x18));
}

/* Site display_list_call, before display_list_draw: each flat object, and each tunnel piece, lit
 * by face (node types 0 and 3, plain and ground-following, become the mode-1 types 4 and 5) */
void __cdecl brr_flat_nodes(void)
{
    uint8_t *node;
    int count = 0;
    if (!brr_flat_wanted())
        return;
    bridge_course();
    for (node = *(uint8_t **)(LIST_SENTINEL + 4); node && node != LIST_SENTINEL && count < BRR_RECORDS + BRR_NODES + 16;
         node = *(uint8_t **)(node + 4), count++) {
        uint8_t type = node[0xC];
        const uint8_t *object;
        if (type != 0 && type != 3)
            continue;
        object = *(const uint8_t **)(node + 0xD);
        if (object && ((model_count && known(*(const uint8_t *const *)(object + 0x18)) >= 0) || tunnel_piece(object))) {
            node[0xC] = (uint8_t)(type == 0 ? 4 : 5);
            retyped++;
        }
    }
    frames++;
}

void brr_flat_report(void)
{
    if (frames)
        brr_log("flat objects: %lu lit by face over %lu lists", (unsigned long)retyped, (unsigned long)frames);
    retyped = frames = 0;
}
