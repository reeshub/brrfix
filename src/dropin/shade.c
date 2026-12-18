/* Smooth shading (2026-11-15, the director's request: the game's gradients, fixed at their
 * source; [display] smooth_shading, with full_colour), and [debug] span_census.
 *
 * Every polygon is filled by a span routine picked through a fill descriptor (16 bytes: mode,
 * lighting set-up, edge routine 0x442CE0, span routine): the table fill_descriptors
 * (0x5430E0-0x54337F, 42 descriptors, of which the census counts the first 40) and 16 more
 * inside engine_draw_polygon's code (polygon types 3-12). The census swaps each descriptor's span routine for a stub that counts the call and
 * jumps on, and logs the counts every 10 seconds. In races nearly every shaded polygon is a
 * flat-coloured one lit per corner: poly_light_smooth (0x446D70) gives each corner the shade
 * table's palette index for its light level (0-255), and span_gouraud_z (0x4438D0; or
 * span_gouraud 0x443710 without depth) interpolates that index across the polygon in 16.16
 * and writes its whole part. Each colour's shades are consecutive palette entries, one for
 * every 28-37 light levels, so the game's gradients step a whole shade at a time; everything
 * else in a race is flat colour or a texture lit once per polygon.
 *
 * So, with full colour, sites fill_flat_smooth, fill_seethrough_smooth and fill_gouraud point
 * those descriptors at copies in thunks.asm that do exactly what the originals do, plus:
 * the spans store each drawn pixel's index and the fraction the original drops (a word, in
 * a side buffer laid out like the game's picture), and the lighting gives each corner a
 * fraction too, from where its light level falls within its shade's run of levels (the
 * table below). When the frame is shown (render.c), a pixel whose side word still matches
 * it is blended between its palette shade and the next.
 *
 * "Still matches" was only the palette index until 2026-12-10: a later polygon drawn over a
 * smoothly shaded pixel (a building's textured wall over a roof or a wall behind it) leaves the
 * side word as it was, and wherever its own colour happened to be that index the pixel was
 * blended as the old one: along the old gradient's steps, thin slanted lines across the new
 * surface (the director, 2026-12-10: Australia's buildings' north sides, "the texture has
 * diagonal lines across it"; only with smooth object lighting, as only that writes side words
 * under the buildings). So span_gouraud_z's copy also keeps the depth it drew each pixel at
 * (brr_shade_depths, as the side words), and once a view's list is painted (brr_shade_list_drawn)
 * a side word whose pixel the depth buffer now holds another depth for, something drawn over
 * it, is cleared. span_gouraud's (no depth: the ground's one Gouraud polygon, the menus) keeps
 * none, and its side words are kept as they were. */
#include "brrfix.h"
#include <string.h>

#define VIEW_BUFFER    (*(uint8_t *volatile *)G_view_buffer)
#define VIEW_PICTURE   (*(uint8_t *volatile *)G_view_picture)
#define VIEW_WIDTH     (*(volatile int32_t *)G_view_width)
#define VIEW_HEIGHT    (*(volatile int32_t *)G_view_height)
#define VIEW_STRIDE    (*(volatile int32_t *)G_view_stride)
#define SHADE_TABLE    (*(const uint8_t *volatile *)G_shade_table)  /* [level x 256 + colour] */
#define SIDE_PIXELS    ((uint32_t)brr_view_max_w * (uint32_t)brr_view_max_h)  /* the engine's buffer */

#define FILL_DESCRIPTORS ((GT_fill_descriptor *)G_fill_descriptors)
#define FILL_COUNT       40
#define SLOTS            (FILL_COUNT + 16)

static const uint32_t inline_spans[16] = {
    (G_engine_draw_polygon + 0x56B), (G_engine_draw_polygon + 0x57B), (G_engine_draw_polygon + 0x68B), (G_engine_draw_polygon + 0x69B), (G_engine_draw_polygon + 0x7AB), (G_engine_draw_polygon + 0x7BB), (G_engine_draw_polygon + 0x8CA), (G_engine_draw_polygon + 0x8DA),
    (G_engine_draw_polygon + 0x9ED), (G_engine_draw_polygon + 0x9FD), (G_engine_draw_polygon + 0xB1A), (G_engine_draw_polygon + 0xB2A), (G_engine_draw_polygon + 0xC2A), (G_engine_draw_polygon + 0xC3A), (G_engine_draw_polygon + 0xD4B), (G_engine_draw_polygon + 0xD5B),
};

static const struct { uint32_t address; const char *name; } span_names[] = {
    {G_span_flat, "flat"}, {G_span_flat_z, "flat_z"}, {G_span_gouraud, "gouraud"}, {G_span_gouraud_lit, "gouraud_lit"},
    {G_span_gouraud_z, "gouraud_z"}, {G_span_texture, "texture"}, {G_span_texture_z, "texture_z"},
    {G_span_texture_lit, "texture_lit"}, {G_span_texture_lit_z, "texture_lit_z"}, {G_span_texture_gouraud, "texture_gouraud"},
    {G_span_texture_gouraud_z, "texture_gouraud_z"}, {G_span_gouraud_lit_dither, "gouraud_lit_dither"},
    {G_span_gouraud_stipple, "gouraud_stipple"}, {G_span_gouraud_stipple_z, "gouraud_stipple_z"}, {G_span_persp_z, "persp_z"},
    {G_span_persp, "persp"}, {G_span_persp_lit_z, "persp_lit_z"}, {G_span_persp_lit, "persp_lit"},
    {G_span_persp_gouraud_z, "persp_gouraud_z"}, {G_span_persp_gouraud, "persp_gouraud"},
    {G_span_persp_gouraud_opaque, "persp_gouraud_opaque"}, {G_span_gouraud_remap, "gouraud_remap"}, {G_span_table_2d, "table_2d"},
    {G_span_translucent, "translucent"}, {G_span_translucent_gouraud, "translucent_gouraud"},
    {G_span_texture_gouraud_opaque, "texture_gouraud_opaque"}, {G_span_gouraud_lit_blend, "gouraud_lit_blend"},
};
#define NAMES (sizeof span_names / sizeof span_names[0])

static uint32_t *slot_field[SLOTS];      /* where each descriptor holds its span routine */
static uint32_t slot_original[SLOTS];
static volatile uint32_t slot_calls[SLOTS];
static uint32_t slot_reported[SLOTS];
static int slots;
static DWORD census_since;

static const char *span_name(uint32_t address)
{
    unsigned i;
    for (i = 0; i < NAMES; i++)
        if (span_names[i].address == address)
            return span_names[i].name;
    return NULL;
}

void brr_shade_census_setup(void)
{
    uint8_t *stubs;
    int i;
    if (!cfg.debug_span_census)
        return;
    stubs = (uint8_t *)VirtualAlloc(NULL, SLOTS * 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stubs)
        return;
    for (i = 0; i < SLOTS; i++) {
        uint32_t *field = i < FILL_COUNT ? (uint32_t *)&FILL_DESCRIPTORS[i].routines.span
                                         : (uint32_t *)inline_spans[i - FILL_COUNT];
        uint8_t *stub = stubs + 16 * slots;
        DWORD old;
        if (!span_name(*field))
            continue;
        slot_field[slots] = field;
        slot_original[slots] = *field;
        stub[0] = 0xFF;  /* inc dword ptr [calls] */
        stub[1] = 0x05;
        *(uint32_t *)(stub + 2) = (uint32_t)&slot_calls[slots];
        stub[6] = 0xFF;  /* jmp dword ptr [original] */
        stub[7] = 0x25;
        *(uint32_t *)(stub + 8) = (uint32_t)&slot_original[slots];
        VirtualProtect(field, 4, PAGE_EXECUTE_READWRITE, &old);
        *field = (uint32_t)stub;
        VirtualProtect(field, 4, old, &old);
        slots++;
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    census_since = GetTickCount();
    brr_log("span census: %d descriptors counted", slots);
}

/* once a frame: every 10 seconds, the calls per span routine (and per descriptor) since the last report */
void brr_shade_census_report(void)
{
    char line[600];
    int i, n;
    unsigned k;
    if (!slots || GetTickCount() - census_since < 10000)
        return;
    census_since = GetTickCount();
    for (k = 0; k < NAMES; k++) {
        uint32_t total = 0;
        n = 0;
        line[0] = 0;
        for (i = 0; i < slots; i++) {
            uint32_t calls = slot_calls[i] - slot_reported[i];
            if (slot_original[i] != span_names[k].address || !calls)
                continue;
            total += calls;
            if (n < 520)
                n += wsprintfA(line + n, " %08lX:%lu", (unsigned long)(uint32_t)slot_field[i], (unsigned long)calls);
        }
        if (total)
            brr_log("span census: %-24s %8lu calls;%s", span_names[k].name, (unsigned long)total, line);
    }
    for (i = 0; i < slots; i++)
        slot_reported[i] = slot_calls[i];
    brr_log("span census: (screen 0x%02X)", (unsigned)*(volatile uint8_t *)G_screen_current);
}

/* ---- [debug] count_pixels: the pixels the span routines fill, against the picture's ----
 * A span routine fills a whole polygon, row by row: ESI the left edge's record, EBP the right
 * edge's (0x34 bytes each: +0x00 the x step a row, +0x18 x in 16.16, +0x30 the rows-left value
 * below which the next record takes over), EDI the first row, EAX the rows left (16.16); each
 * row from the left x's whole part to the right's. Every one of the 28 routines steps the edges
 * this way (the disassembly). Here each counted descriptor's routine is swapped for a stub that
 * walks the same edges first, reading them only, then calls the routine and times it. So the
 * count is exact for what the routines visit, including the pixels a depth test or a texture's
 * colour 0 then leaves as they were; lines (line_draw) aren't counted. The time includes a
 * QueryPerformanceCounter call per polygon. Pictures other than the race view (the landscape's
 * 64x64 visible-area grid, drawn by the same routines) are counted apart. */
#define PIX_STUB 48
static uint32_t pix_original[SLOTS];
static const char *pix_name[SLOTS];
static uint32_t pix_slots;
static uint64_t pix_slot[SLOTS], pix_race, pix_elsewhere, pix_menus, pix_area;
static uint32_t pix_views;
static int64_t pix_time, pix_entered;

void __cdecl brr_span_enter(uint32_t slot, int32_t rows, const uint8_t *left, const uint8_t *row, const uint8_t *right)
{
    uint32_t n = 0;
    int32_t lx = *(const int32_t *)(left + 0x18), rx = *(const int32_t *)(right + 0x18);
    uint32_t a = (uint32_t)row, base = (uint32_t)VIEW_BUFFER;
    for (;;) {
        int32_t w = (rx >> 16) - (lx >> 16);
        if (w > 0)
            n += (uint32_t)w;
        lx += *(const int32_t *)left;
        rx += *(const int32_t *)right;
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
    pix_entered = 0;
    if (*(volatile uint16_t *)G_screen_current != 0x80) {
        pix_menus += n;
        return;
    }
    if (a >= base && a < base + SIDE_PIXELS) {
        pix_race += n;
        if (slot < SLOTS)
            pix_slot[slot] += n;
    } else
        pix_elsewhere += n;
    pix_entered = brr_qpc();
}

void __cdecl brr_span_leave(void)
{
    if (pix_entered)
        pix_time += brr_qpc() - pix_entered;
}

void brr_count_pixels_view(int pixels)
{
    if (pixels > 0) {
        pix_area += (uint32_t)pixels;
        pix_views++;
    }
}

static void put_call(uint8_t *at, const void *target)
{
    at[0] = 0xE8;
    *(uint32_t *)(at + 1) = (uint32_t)target - ((uint32_t)at + 5);
}

void brr_count_pixels_setup(void)
{
    uint8_t *stubs;
    int i;
    if (!cfg.debug_count_pixels || !brr_patched)
        return;
    stubs = (uint8_t *)VirtualAlloc(NULL, SLOTS * PIX_STUB, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stubs)
        return;
    for (i = 0; i < SLOTS; i++) {
        uint32_t *field = i < FILL_COUNT ? (uint32_t *)&FILL_DESCRIPTORS[i].routines.span
                                         : (uint32_t *)inline_spans[i - FILL_COUNT];
        uint32_t v = *field, routine = v;
        const uint8_t *census = (const uint8_t *)v;
        uint8_t *stub = stubs + PIX_STUB * pix_slots;
        const char *name;
        DWORD old;
        if (!span_name(v) && v && cfg.debug_span_census && census[0] == 0xFF && census[1] == 0x05 && census[6] == 0xFF && census[7] == 0x25)
            routine = **(const uint32_t *const *)(census + 8);  /* the span census's stub: its routine */
        name = span_name(routine);
        if (routine == (uint32_t)brr_span_gouraud)
            name = "gouraud (smooth)";
        else if (routine == (uint32_t)brr_span_gouraud_z)
            name = "gouraud_z (smooth)";
        if (!name)
            continue;
        pix_original[pix_slots] = v;
        pix_name[pix_slots] = name;
        stub[0] = 0x60;                       /* pushad */
        stub[1] = 0x55;                       /* push ebp: the right edge */
        stub[2] = 0x57;                       /* push edi: the row */
        stub[3] = 0x56;                       /* push esi: the left edge */
        stub[4] = 0x50;                       /* push eax: the rows left */
        stub[5] = 0x68;                       /* push the slot */
        *(uint32_t *)(stub + 6) = pix_slots;
        put_call(stub + 10, (const void *)brr_span_enter);
        stub[15] = 0x83;                      /* add esp, 20 */
        stub[16] = 0xC4;
        stub[17] = 0x14;
        stub[18] = 0x61;                      /* popad */
        stub[19] = 0xFF;                      /* call dword ptr [the routine] */
        stub[20] = 0x15;
        *(uint32_t *)(stub + 21) = (uint32_t)&pix_original[pix_slots];
        stub[25] = 0x60;                      /* pushad */
        put_call(stub + 26, (const void *)brr_span_leave);
        stub[31] = 0x61;                      /* popad */
        stub[32] = 0xC3;                      /* ret */
        VirtualProtect(field, 4, PAGE_EXECUTE_READWRITE, &old);
        *field = (uint32_t)stub;
        VirtualProtect(field, 4, old, &old);
        pix_slots++;
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    brr_log("pixel count: %lu descriptors' span routines counted ([debug] count_pixels)", (unsigned long)pix_slots);
}

/* The hairline cracks' stamps (fog.c, [display] ground_depth with close_gaps): every span routine
 * of the fill descriptors and engine_draw_polygon's own wrapped, as the pixel count does (after
 * it, so its stubs too), by a stub that hands brr_stamp_span the polygon's edges and first row
 * (reading only), then jumps to the routine */
#define STAMP_STUB 24
void brr_stamp_setup(void)
{
    static uint32_t original[SLOTS];
    uint8_t *stubs;
    int i, n = 0;
    if (!brr_cracks_wanted() || !brr_patched)
        return;
    stubs = (uint8_t *)VirtualAlloc(NULL, SLOTS * STAMP_STUB, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stubs)
        return;
    for (i = 0; i < SLOTS; i++) {
        uint32_t *field = i < FILL_COUNT ? (uint32_t *)&FILL_DESCRIPTORS[i].routines.span
                                         : (uint32_t *)inline_spans[i - FILL_COUNT];
        uint8_t *stub = stubs + STAMP_STUB * n;
        DWORD old;
        if (!*field)
            continue;
        original[n] = *field;
        stub[0] = 0x60;                       /* pushad */
        stub[1] = 0x55;                       /* push ebp: the right edge */
        stub[2] = 0x57;                       /* push edi: the row */
        stub[3] = 0x56;                       /* push esi: the left edge */
        stub[4] = 0x50;                       /* push eax: the rows left */
        put_call(stub + 5, (const void *)brr_stamp_span);
        stub[10] = 0x83;                      /* add esp, 16 */
        stub[11] = 0xC4;
        stub[12] = 0x10;
        stub[13] = 0x61;                      /* popad */
        stub[14] = 0xFF;                      /* jmp dword ptr [the routine] */
        stub[15] = 0x25;
        *(uint32_t *)(stub + 16) = (uint32_t)&original[n];
        VirtualProtect(field, 4, PAGE_EXECUTE_READWRITE, &old);
        *field = (uint32_t)stub;
        VirtualProtect(field, 4, old, &old);
        n++;
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    brr_log("hairline cracks: %d span routines stamp which piece drew each pixel", n);
}

/* With the clock log's report (frametime.c): per race view, the pixels filled against the
 * view's own, and by routine */
void brr_count_pixels_report(void)
{
    char line[600];
    int n = 0;
    uint32_t i, j;
    if (!pix_slots)
        return;
    if (pix_views && pix_area) {
        uint64_t per_view = pix_race / pix_views, area = pix_area / pix_views;
        uint32_t ratio = (uint32_t)(pix_race * 100 / pix_area);
        brr_log("pixel count: %lu race views of %lu pixels: %lu filled a view (%lu.%02lu times the view's pixels), "
                "%lu more into other pictures (the visible-area grid); the span routines took %ld us a view",
                (unsigned long)pix_views, (unsigned long)area, (unsigned long)per_view, (unsigned long)(ratio / 100),
                (unsigned long)(ratio % 100), (unsigned long)(pix_elsewhere / pix_views),
                (long)(pix_time * 1000000 / brr_qpc_freq() / pix_views));
        for (i = 0; i < pix_slots; i++) {
            uint64_t total = 0;
            for (j = 0; j < i; j++)
                if (pix_name[j] == pix_name[i])
                    break;
            if (j < i)
                continue;  /* this routine is already listed */
            for (j = i; j < pix_slots; j++)
                if (pix_name[j] == pix_name[i])
                    total += pix_slot[j];
            if (total && n < 520)
                n += wsprintfA(line + n, "%s%s %lu%%", n ? ", " : "", pix_name[i],
                               (unsigned long)(total * 100 / (pix_race ? pix_race : 1)));
        }
        line[n] = 0;
        if (n)
            brr_log("pixel count: by span routine: %s", line);
    }
    if (pix_menus)
        brr_log("pixel count: %lu pixels filled outside races (menus)", (unsigned long)pix_menus);
    pix_race = pix_elsewhere = pix_menus = pix_area = 0;
    pix_views = 0;
    pix_time = 0;
    for (i = 0; i < pix_slots; i++)
        pix_slot[i] = 0;
}

/* ---- smooth shading ---- */

int brr_shade_active;
uint16_t *brr_shade_side;            /* per picture pixel: the fraction (low byte), the index (high byte) */
uint32_t brr_shade_lo, brr_shade_hi; /* the picture's memory the side buffer covers (thunks.asm) */
uint32_t brr_shade_side_off;         /* side word of the pixel at address A: side_off + 2 A */
uint32_t brr_shade_delta;            /* the same from span_gouraud_z's depth pointer */
uint16_t *brr_shade_depths;          /* per picture pixel: the depth span_gouraud_z drew it at, 0: none */
uint32_t brr_shade_depths_delta;     /* its word for a pixel: the side word's address + this */
int16_t *brr_shade_vertex_delta;     /* [level x 256 + colour]: the corner's fraction, 16.16 */
uint32_t brr_light_level_fn = G_light_level;  /* light_level, called by brr_poly_light_smooth */

static const uint8_t *built_table;
static uint32_t built_sum;

/* The corner fractions for a shade table: for colour c, the levels map to runs of one index
 * each (40 for levels 0-28, 39 for 29-56 ...). A level in a run is placed between the run's
 * index (at its middle) and the neighbouring run's (at the run's ends), so the shade moves
 * smoothly with the light; an end of the ramp, or a jump of more than one index, gets none. */
static void build_vertex_deltas(const uint8_t *table)
{
    int c;
    for (c = 0; c < 256; c++) {
        int start = 0;
        while (start < 256) {
            int v = table[start * 256 + c], end = start, n, o, before, after;
            while (end < 256 && table[end * 256 + c] == v)
                end++;
            n = end - start;
            before = start > 0 ? table[(start - 1) * 256 + c] - v : 0;
            after = end < 256 ? table[end * 256 + c] - v : 0;
            for (o = 0; o < n; o++) {
                int32_t twice = 2 * o + 1 - n, d = 0;  /* (position - middle) x 2, in levels */
                if (twice < 0 && (before == 1 || before == -1))
                    d = (int32_t)(-twice * 32768L / n) * before;
                else if (twice > 0 && (after == 1 || after == -1))
                    d = (int32_t)(twice * 32768L / n) * after;
                if (d > 32767) d = 32767;
                if (d < -32767) d = -32767;
                brr_shade_vertex_delta[(start + o) * 256 + c] = (int16_t)d;
            }
            start = end;
        }
    }
}

void brr_shade_setup(void)
{
    if (!brr_shade_active)
        return;
    brr_shade_side = (uint16_t *)VirtualAlloc(NULL, SIDE_PIXELS * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    brr_shade_depths = (uint16_t *)VirtualAlloc(NULL, SIDE_PIXELS * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    brr_shade_vertex_delta = (int16_t *)VirtualAlloc(NULL, 65536 * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    brr_shade_depths_delta = (uint32_t)brr_shade_depths - (uint32_t)brr_shade_side;
    if (!brr_shade_side || !brr_shade_depths || !brr_shade_vertex_delta) {
        brr_log("shading: out of memory; the game's own shading");
        brr_shade_active = 0;
    }
}

/* Called as each 3D view starts (render_view's sky_draw call): the side buffer follows the
 * game's picture, and the view's part of it is cleared; the corner fractions follow the
 * shade table. */
void brr_shade_view_begin(void)
{
    uint8_t *buffer = VIEW_BUFFER, *picture = VIEW_PICTURE;
    int32_t width = VIEW_WIDTH, height = VIEW_HEIGHT, stride = VIEW_STRIDE, row;
    uint32_t offset;
    if (!brr_shade_active)
        return;
    if (!buffer || picture < buffer || width <= 0 || height <= 0 || stride < width
        || (uint32_t)(picture - buffer) + (uint32_t)(height - 1) * (uint32_t)stride + (uint32_t)width > SIDE_PIXELS) {
        brr_shade_lo = brr_shade_hi = 0;  /* the copies leave this view to the original spans */
        return;
    }
    brr_shade_lo = (uint32_t)buffer;
    brr_shade_hi = (uint32_t)buffer + SIDE_PIXELS;
    brr_shade_side_off = (uint32_t)brr_shade_side - 2 * (uint32_t)buffer;
    offset = (uint32_t)(picture - buffer);
    for (row = 0; row < height; row++) {
        memset(brr_shade_side + offset + (uint32_t)row * (uint32_t)stride, 0, (size_t)width * 2);
        memset(brr_shade_depths + offset + (uint32_t)row * (uint32_t)stride, 0, (size_t)width * 2);
    }
    brr_shade_table_check();
}

/* The corner fractions for the shade table in use, worked out again if it has changed (each
 * view's start, and light.c's menu models, which take a table of their own) */
void brr_shade_table_check(void)
{
    static int logged;
    const uint8_t *table = SHADE_TABLE;
    uint32_t sum = 0;
    int i;
    if (!brr_shade_active || !table)
        return;
    for (i = 0; i < 16384; i++)
        sum += ((const uint32_t *)table)[i] * (uint32_t)(i | 1);
    if ((table != built_table || sum != built_sum) && !cfg.debug_shade_no_corners) {
        build_vertex_deltas(table);
        built_table = table;
        built_sum = sum;
        if (logged++ < 4)
            brr_log("shading: corner fractions worked out from the shade table at %p", (const void *)table);
    }
}

/* After a view's list is painted (thunks.asm, brr_hook_display_list): each side word whose pixel
 * span_gouraud_z drew at a depth the depth buffer no longer holds, as something was drawn over
 * it, cleared (the depth buffer's word for the pixel at address A is at depth_offset + 2 A, as
 * the spans address it) */
void __cdecl brr_shade_list_drawn(void)
{
    uint8_t *buffer = VIEW_BUFFER, *picture = VIEW_PICTURE;
    int32_t width = VIEW_WIDTH, height = VIEW_HEIGHT, stride = VIEW_STRIDE, row, x;
    uint32_t depth_offset = *(volatile uint32_t *)G_depth_offset, offset;
    if (!brr_shade_active || !brr_shade_lo || !buffer || picture < buffer || width <= 0 || height <= 0
        || stride < width || (uint32_t)picture < brr_shade_lo
        || (uint32_t)(picture - buffer) + (uint32_t)(height - 1) * (uint32_t)stride + (uint32_t)width > SIDE_PIXELS)
        return;
    offset = (uint32_t)(picture - buffer);
    for (row = 0; row < height; row++) {
        uint32_t first = offset + (uint32_t)row * (uint32_t)stride;
        uint16_t *side = brr_shade_side + first, *drawn = brr_shade_depths + first;
        const uint16_t *depth = (const uint16_t *)(depth_offset + 2 * ((uint32_t)buffer + first));
        for (x = 0; x < width; x++)
            if (drawn[x] && side[x] && drawn[x] != depth[x])
                side[x] = 0;
    }
}

/* The side words of the picture's row that starts at the given pixel, or NULL (render.c) */
const uint16_t *brr_shade_row(const uint8_t *pixel, int count)
{
    uint32_t a = (uint32_t)pixel;
    if (!brr_shade_active || !brr_shade_lo || a < brr_shade_lo || a + (uint32_t)count > brr_shade_hi)
        return NULL;
    return brr_shade_side + (a - brr_shade_lo);
}
