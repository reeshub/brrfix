/* The menus' 3D at a higher resolution ([display] hires_menu_models, the Menus tab's "Vehicles
 * and characters"; the director's playtest, 2026-11-26; Modern renderer, full colour): highest =
 * the final picture's (the menus' enlargement, sx x sy: whole rows, and the whole number of
 * columns at least as many as the final picture's, as the widescreen menus' columns aren't
 * whole: 4 x 4 for their 3.33 x 4 at 900 rows); higher (the default since 2026-12-01, the
 * director: the highest looked too sharp beside the rest of the menus) = half that each way,
 * rounded up, at least 2 (4 x 5 at 1080p becomes 2 x 3), each of its pixels stretched over the
 * final picture's as it's composed.
 *
 * The menus are 320x200 pictures (render.c), enlarged into the final picture (cw columns wide,
 * sy rows a pixel), so their rotating vehicles and characters were drawn at 320x200 too. The models the
 * menus draw go through object_draw (0x4410C0) from three routines, at seven sites (site group
 * menu_models): menu_vehicle_draw_nodes (0x411334: car select, the results, the network
 * line-up), menu_jeep_draw_nodes (0x41119C: the logo screen) and character_select_draw_models
 * (0x40592C). Each CALL object_draw goes to brr_hook_menu_object (thunks.asm), which draws the
 * object into the game's picture as ever, then again into our layer: the engine's view globals
 * (0x542000-0x54203C: projection scales, size, stride, centre, picture, depth buffer and its
 * offset, row table) pointed at a picture sx x sy times bigger, the scales and the centre
 * multiplied to match, then put back. The game's picture, and so everything drawn over the
 * models, is unchanged.
 *
 * Which pixels the layer may show (worked out as the picture is composed, render.c): those the
 * menu didn't draw over after its 3D (the picture still as it was after the frame's last
 * model: s1), nor between one model and the next unless a later model drew there (covered: the
 * results screen draws each vehicle, then its place's text, so the first five places' text was
 * drawn before the last vehicle; the director's playtest, 2026-11-27, saw the vehicles over it).
 * There, the layer's pixel wherever it drew one; where it didn't but the game's 3D
 * did (the model's edge, now finer), what was there before the frame's first model (s0: the
 * background, widened if render.c widens it, or 2D drawn first). Elsewhere the picture as
 * composed. */
#include "brrfix.h"
#include "fixes.h"
#include <string.h>

#define MENU_W 320
#define MENU_H 200
#define VIEW_W         (*(volatile int16_t *)G_view_record)
#define VIEW_H         (*(volatile int16_t *)(G_view_record + GF_view_height))
#define VIEW_BUFFER    (*(uint8_t *volatile *)G_view_buffer)
#define SCREEN         (*(volatile uint16_t *)G_screen_current)
#define DEPTH_CLEAR    ((uint16_t)*(volatile int32_t *)G_depth_clear_value)
#define RENDER_FLAGS   (*(volatile int32_t *)G_render_flags)
#define NO_DEPTH_BUFFER 0x10
#define MAX_SCALE      16
#define MARGIN         3      /* menu pixels around the game's 3D that the layer's models may reach */

/* The engine's view globals the layer takes over */
static volatile int32_t *const view_globals[] = {
    (volatile int32_t *)G_proj_scale_x, (volatile int32_t *)G_proj_scale_y, (volatile int32_t *)G_view_width,
    (volatile int32_t *)G_view_stride, (volatile int32_t *)G_view_centre_x, (volatile int32_t *)G_view_height,
    (volatile int32_t *)G_view_centre_y, (volatile int32_t *)G_view_bytes, (volatile int32_t *)G_view_picture,
    (volatile int32_t *)G_depth_buffer, (volatile int32_t *)G_view_row_table, (volatile int32_t *)G_depth_offset};
enum { SCALE_X, SCALE_Y, WIDTH, STRIDE, CENTRE_X, HEIGHT, CENTRE_Y, BYTES, PICTURE, DEPTH, ROWS, DEPTH_OFFSET, GLOBALS };
static int32_t saved[GLOBALS];

static uint8_t *layer;                 /* the layer's 8-bit picture, layer_w x layer_h */
static uint16_t *layer_depth;
static int32_t *layer_rows;
static int layer_w, layer_h, layer_capacity, rows_capacity;
static int want_cw, want_sy;           /* the menus' width and rows a pixel, from the last menu picture composed */
static int layer_sx, layer_sy;         /* the layer's, this frame */
static int frame_sx, frame_sy, frame_cw;  /* the menus' enlargement the layer was drawn for, this frame */
static uint8_t s0[MENU_W * MENU_H], s1[MENU_W * MENU_H];
static uint8_t covered[MENU_W * MENU_H];  /* 2D drawn between two models and no model over it since */
static uint32_t frame_started = 0xFFFFFFFFu;  /* brr_menu3d_frame when this frame's first model was drawn */
static int drawn;                      /* the layer has models this frame */
static int box_x0, box_y0, box_x1, box_y1;  /* the layer's part to clear for the next frame (layer pixels):
                                             * everything drawn into it since it was last cleared */
static int foot_x0, foot_y0, foot_x1 = -1, foot_y1;  /* menu pixels holding the game's 3D after the last model */
static int logged;
uint32_t brr_menu3d_frame;             /* render.c: counts the pictures composed (not a fade's repeats) */
int brr_menu3d_go;                     /* thunks.asm: draw this object into the layer too */

/* render.c, as it composes a menu picture: its enlargement (cw final columns for its 320, sy rows
 * a pixel) */
void brr_menu3d_layout(int cw, int sy)
{
    want_cw = cw;
    want_sy = sy;
}

static void *alloc(uint32_t size) { return HeapAlloc(GetProcessHeap(), 0, size ? size : 1); }

static int layer_ready(int sx, int sy)
{
    int w = MENU_W * sx, h = MENU_H * sy, y;
    if (w * h > layer_capacity) {
        if (layer)
            HeapFree(GetProcessHeap(), 0, layer);
        if (layer_depth)
            HeapFree(GetProcessHeap(), 0, layer_depth);
        layer = (uint8_t *)alloc((uint32_t)(w * h));
        layer_depth = (uint16_t *)alloc((uint32_t)(w * h) * 2);
        layer_capacity = layer && layer_depth ? w * h : 0;
        if (!layer_capacity)
            return 0;
    }
    if (h > rows_capacity) {
        if (layer_rows)
            HeapFree(GetProcessHeap(), 0, layer_rows);
        layer_rows = (int32_t *)alloc((uint32_t)h * 4);
        rows_capacity = layer_rows ? h : 0;
        if (!rows_capacity)
            return 0;
    }
    if (w != layer_w || h != layer_h) {
        layer_w = w;
        layer_h = h;
        for (y = 0; y < h; y++)
            layer_rows[y] = y * w;
        for (y = 0; y < w * h; y++)
            layer_depth[y] = DEPTH_CLEAR;
        box_x0 = box_y0 = 0;
        box_x1 = box_y1 = -1;
        brr_log("menus: models drawn at %dx%d (%d x %d the menu picture)", w, h, sx, sy);
    }
    return 1;
}

/* The game's depth buffer for its 320x200 picture (with the game's globals in place) */
static const uint16_t *game_depth(void)
{
    return (const uint16_t *)((uintptr_t)VIEW_BUFFER * 2 + (uintptr_t)(intptr_t)*view_globals[DEPTH_OFFSET]);
}

/* Whether the game's 3D since the frame's first model (foot_*) is still in its depth buffer */
static int depth_left(void)
{
    const uint16_t *depth = game_depth();
    uint16_t clear = DEPTH_CLEAR;
    int x, y;
    for (y = foot_y0; y <= foot_y1; y++)
        for (x = foot_x0; x <= foot_x1; x++)
            if (depth[y * MENU_W + x] != clear)
                return 1;
    return 0;
}

/* brr_hook_menu_object, before each model a menu draws: 1 to draw it into the layer too */
int __cdecl brr_menu3d_prepare(void)
{
    int sx = (want_cw + MENU_W - 1) / MENU_W, sy = want_sy, limit, y;
    brr_light_menu_model();  /* the menus' sun lighting (light.c), for both draws */
    if (brr_fix_on(FIX_menu_models) != 1 || SCREEN == 0x80 || VIEW_W != MENU_W || VIEW_H != MENU_H
        || (const uint8_t *)*view_globals[PICTURE] != VIEW_BUFFER || (RENDER_FLAGS & NO_DEPTH_BUFFER))
        return 0;
    limit = brr_fix_on(FIX_render_max) == 1 ? RECIPROCALS - 1 : 1023;  /* the reciprocal table in use */
    if (sx > MAX_SCALE)
        sx = MAX_SCALE;
    if (sy > MAX_SCALE)
        sy = MAX_SCALE;
    while (sx > 1 && MENU_W * sx > limit)
        sx--;
    while (sy > 1 && MENU_H * sy > limit)
        sy--;
    if (sx < 2 || sy < 2)
        return 0;
    {   /* the layer's scale: the menus' (highest), or half of it (higher) */
        int lsx = sx, lsy = sy;
        if (cfg.hires_menu_models == 2) {
            lsx = (sx + 1) / 2 < 2 ? 2 : (sx + 1) / 2;
            lsy = (sy + 1) / 2 < 2 ? 2 : (sy + 1) / 2;
        }
        if (!layer_ready(lsx, lsy))
            return 0;
        if (frame_started != brr_menu3d_frame) {
            layer_sx = lsx;
            layer_sy = lsy;
        }
    }
    if (frame_started == brr_menu3d_frame && foot_x1 >= 0 && !depth_left()) {
        /* the game's 3D was wiped since the last model, with no picture shown in between: a
         * new frame (results_enter draws the leader's big car, saves it as the background,
         * clears the depth and draws the columns before its first picture; the director's
         * playtest, 2026-11-28, saw the big car's pixels at the vehicles' bottoms) */
        static int wiped_logged;
        frame_started = brr_menu3d_frame - 1;
        if (wiped_logged++ < 3)
            brr_log("menus: the game's 3D wiped between two models with no picture shown (screen 0x%02X): the layer "
                    "starts again", SCREEN);
    }
    if (frame_started != brr_menu3d_frame) {  /* this frame's first model */
        frame_started = brr_menu3d_frame;
        for (y = box_y0; y <= box_y1; y++)
            memset(layer_depth + y * layer_w + box_x0, 0, (size_t)(box_x1 - box_x0 + 1) * 2);
        if (DEPTH_CLEAR)
            for (y = box_y0; y <= box_y1; y++) {
                int x;
                for (x = box_x0; x <= box_x1; x++)
                    layer_depth[y * layer_w + x] = DEPTH_CLEAR;
            }
        box_x0 = box_y0 = 0;
        box_x1 = box_y1 = -1;
        foot_x1 = -1;
        memcpy(s0, VIEW_BUFFER, sizeof s0);
        memcpy(s1, VIEW_BUFFER, sizeof s1);
        memset(covered, 0, sizeof covered);
        frame_sx = sx;
        frame_sy = sy;
        frame_cw = want_cw;
        drawn = 0;
    } else {  /* what the menu drew since the last model is over it */
        const uint8_t *pic = VIEW_BUFFER;
        int i;
        for (i = 0; i < MENU_W * MENU_H; i++)
            if (pic[i] != s1[i]) {
                covered[i] = 1;
                s1[i] = pic[i];
            }
    }
    if (sx != frame_sx || sy != frame_sy || layer_w != MENU_W * layer_sx || layer_h != MENU_H * layer_sy)
        return 0;
    if (!logged++)
        brr_log("menus: the models drawn again at %d x %d the menu picture, shown %d wide and %d rows a pixel "
                "(screen 0x%02X)", layer_sx, layer_sy, frame_cw, sy, SCREEN);
    return 1;
}

/* Before the second draw: the engine on the layer */
void __cdecl brr_menu3d_high_begin(void)
{
    int i;
    for (i = 0; i < GLOBALS; i++)
        saved[i] = *view_globals[i];
    *view_globals[SCALE_X] = saved[SCALE_X] * layer_sx;
    *view_globals[SCALE_Y] = saved[SCALE_Y] * layer_sy;
    *view_globals[WIDTH] = layer_w;
    *view_globals[STRIDE] = layer_w;
    *view_globals[HEIGHT] = layer_h;
    *view_globals[CENTRE_X] = saved[CENTRE_X] * layer_sx;
    *view_globals[CENTRE_Y] = saved[CENTRE_Y] * layer_sy;
    *view_globals[BYTES] = layer_w * layer_h;
    *view_globals[PICTURE] = (int32_t)layer;
    *view_globals[DEPTH] = (int32_t)layer_depth;
    *view_globals[ROWS] = (int32_t)layer_rows;
    *view_globals[DEPTH_OFFSET] = (int32_t)layer_depth - 2 * (int32_t)layer;
}

/* After it: the engine back on the game's picture, and the picture as the model left it (where
 * the model drew, it's in front of anything covering it) */
void __cdecl brr_menu3d_high_end(void)
{
    const uint8_t *pic = VIEW_BUFFER;
    int i;
    for (i = 0; i < GLOBALS; i++)
        *view_globals[i] = saved[i];
    for (i = 0; i < MENU_W * MENU_H; i++)
        if (pic[i] != s1[i]) {
            covered[i] = 0;
            s1[i] = pic[i];
        }
    drawn = 1;
    {  /* where the game's 3D is now, and so (with a margin) what the layer may hold to clear */
        const uint16_t *depth = game_depth();
        uint16_t clear = DEPTH_CLEAR;
        int x, y, x0 = MENU_W, y0 = MENU_H, x1 = -1, y1 = -1;
        for (y = 0; y < MENU_H; y++)
            for (x = 0; x < MENU_W; x++)
                if (depth[y * MENU_W + x] != clear) {
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    if (y < y0) y0 = y;
                    if (y > y1) y1 = y;
                }
        if (x1 >= 0) {
            foot_x0 = x0;
            foot_y0 = y0;
            foot_x1 = x1;
            foot_y1 = y1;
            x0 = x0 > MARGIN ? x0 - MARGIN : 0;
            y0 = y0 > MARGIN ? y0 - MARGIN : 0;
            x1 = x1 + MARGIN < MENU_W ? x1 + MARGIN : MENU_W - 1;
            y1 = y1 + MARGIN < MENU_H ? y1 + MARGIN : MENU_H - 1;
            if (box_x1 < 0) {
                box_x0 = x0 * layer_sx;
                box_y0 = y0 * layer_sy;
                box_x1 = (x1 + 1) * layer_sx - 1;
                box_y1 = (y1 + 1) * layer_sy - 1;
            } else {
                if (x0 * layer_sx < box_x0) box_x0 = x0 * layer_sx;
                if (y0 * layer_sy < box_y0) box_y0 = y0 * layer_sy;
                if ((x1 + 1) * layer_sx - 1 > box_x1) box_x1 = (x1 + 1) * layer_sx - 1;
                if ((y1 + 1) * layer_sy - 1 > box_y1) box_y1 = (y1 + 1) * layer_sy - 1;
            }
        }
    }
}

/* ---- composing (render.c) ---- */

static uint8_t kind[MENU_W * MENU_H];  /* per menu pixel: 0 as composed, 1 the layer where it drew, 2 also the background */
static int overlay;                    /* the layer goes over the picture being composed */
static int over_x0, over_y0, over_x1, over_y1;  /* menu pixels the layer may change */

/* As a fresh menu picture (the game's, 320x200 at pic) is composed: which pixels the layer shows.
 * replaying: a fade's repeat of the last picture, whose answer stands. */
int brr_menu3d_compose_begin(const uint8_t *pic, int replaying)
{
    const uint16_t *depth;
    uint16_t clear = DEPTH_CLEAR;
    int x, y;
    if (replaying)
        return overlay;
    overlay = drawn && frame_started == brr_menu3d_frame && pic == VIEW_BUFFER;
    brr_menu3d_frame++;
    if (!overlay)
        return 0;
    depth = (const uint16_t *)((uintptr_t)pic * 2 + (uintptr_t)(intptr_t)*view_globals[DEPTH_OFFSET]);
    over_x0 = MENU_W;
    over_y0 = MENU_H;
    over_x1 = over_y1 = -1;
    for (y = 0; y < MENU_H; y++)
        for (x = 0; x < MENU_W; x++) {
            int i = y * MENU_W + x;
            int model = depth[i] != clear;
            kind[i] = (uint8_t)(pic[i] != s1[i] || covered[i] ? 0 : model ? 2 : 1);
            if (model) {
                if (x < over_x0) over_x0 = x;
                if (x > over_x1) over_x1 = x;
                if (y < over_y0) over_y0 = y;
                if (y > over_y1) over_y1 = y;
            }
        }
    if (over_x1 < 0) {
        overlay = 0;
        return 0;
    }
    over_x0 = over_x0 > MARGIN ? over_x0 - MARGIN : 0;
    over_y0 = over_y0 > MARGIN ? over_y0 - MARGIN : 0;
    over_x1 = over_x1 + MARGIN < MENU_W ? over_x1 + MARGIN : MENU_W - 1;
    over_y1 = over_y1 + MARGIN < MENU_H ? over_y1 + MARGIN : MENU_H - 1;
    return 1;
}

/* The layer over the composed picture's rows y0 to y1 - 1 (on any thread): out 32-bit, rows
 * out_pitch pixels apart, the menu at (lx, ly), its 320 columns cw final pixels wide (render.c's
 * col_start and col_of: menu column x starts at (x * cw + 319) / 320, final column o shows
 * o * 320 / cw) and sy rows a pixel; colours the palette; bg(x, y) the widened background's
 * palette index at a final pixel, or -1 */
void brr_menu3d_rows(uint32_t *out, int out_pitch, int y0, int y1, int lx, int ly, int cw, int sy,
                     const uint32_t *colours, int (*bg)(int x, int y))
{
    uint16_t clear = DEPTH_CLEAR;
    int y, top = ly + over_y0 * sy, bottom = ly + (over_y1 + 1) * sy;
    int left = lx + (over_x0 * cw + MENU_W - 1) / MENU_W, right = lx + ((over_x1 + 1) * cw + MENU_W - 1) / MENU_W;
    if (!overlay || cw != frame_cw || sy != frame_sy)
        return;
    if (y0 < top)
        y0 = top;
    if (y1 > bottom)
        y1 = bottom;
    for (y = y0; y < y1; y++) {
        int hy = y - ly, my = hy / sy, x;
        int layer_y = hy * layer_sy / sy;  /* the layer's row for this one (the same, at highest) */
        uint32_t *o = out + (size_t)y * (size_t)out_pitch;
        const uint8_t *k = kind + my * MENU_W;
        const uint8_t *row = layer + (size_t)layer_y * (size_t)layer_w;
        const uint16_t *drow = layer_depth + (size_t)layer_y * (size_t)layer_w;
        for (x = left; x < right; x++) {
            int hx = x - lx, mx = hx * MENU_W / cw, lx2 = hx * layer_w / cw, v;
            uint8_t what = k[mx];
            if (!what)
                continue;
            if (drow[lx2] != clear)
                o[x] = colours[row[lx2]];
            else if (what == 2) {
                v = s0[my * MENU_W + mx];
                if (bg) {
                    int b = bg(x, y);
                    if (b >= 0 && v == brr_menu_background_at(mx, my))
                        v = b;
                }
                o[x] = colours[v];
            }
        }
    }
}

/* ---- the results screen's vehicles to one scale ([display] results_same_scale; the director,
 * 2026-11-27: the Beetles looked smaller than the Minis) ----
 * menu_draw_vehicle_model (0x411714) puts the camera at (radius x 512) / zoom, the radius the
 * vehicle's bounding sphere (its first shape's .FT record, shape_info +0x0E), and the results
 * (results_draw_column 0x40A314) pass the same zoom for every place, so each vehicle filled its
 * frame. Sites results_vehicle_call and results_radius (thunks.asm) give a results column the
 * largest radius of the vehicles placed instead: the biggest is drawn as before, the others to
 * its scale. */
#define RACE_ORDER      ((volatile int32_t *)G_race_order)              /* 6: each place's vehicle, bit 0x80 finished */
#define RACER_COUNT     (*(volatile uint8_t *)G_racer_count)
#define VEHICLE_MODEL   ((volatile int16_t *)G_player_vehicle_model)    /* each vehicle's model */
#define FIRST_SHAPE     ((volatile int16_t *)G_vehicle_model_first_shape)
#define SHAPE_INFO      (*(const uint8_t *volatile *)G_shape_info)      /* 0x76-byte .FT records */
int brr_results_column;  /* thunks.asm: the radius about to be read is a results column's */

int __cdecl brr_results_radius(int own)
{
    static int logged;
    const uint8_t *shapes = SHAPE_INFO;
    int places = RACER_COUNT, place, largest = own;
    if (!shapes || places < 1 || places > 6)
        return own;
    for (place = 0; place < places; place++) {
        int vehicle = RACE_ORDER[place] & 0x7F, model, shape, radius;
        if (vehicle > 6)
            continue;
        model = VEHICLE_MODEL[vehicle];
        if (model < 0 || model > 63)
            continue;
        shape = FIRST_SHAPE[model];
        if (shape < 0 || shape > 255)
            continue;
        radius = *(const int16_t *)(shapes + shape * 0x76 + 0x0E);
        if (radius > largest)
            largest = radius;
    }
    if (!logged++)
        brr_log("results: the vehicles drawn to one scale, the largest radius %d (the first drawn's own %d)", largest, own);
    return largest;
}
