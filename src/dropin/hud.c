/* The race HUD on layers of its own (the Modern renderer; [display] hud=lowres, the default).
 *
 * The game draws its HUD (the map, place, nitro, damage, messages and laps; the attract mode's
 * credits ticker; a recording's playback icon) with hud_draw (0x423658) and
 * hud_draw_playback_icon (0x4236F0) at the end of render_view, straight into the 3D view,
 * scaled by the view's width: at high resolution from GAMESVGA.SPR, the 1996 art enlarged
 * about 1.9 times. Here those two calls draw instead into 320x200 layers of ours, with the
 * view's size set to 320x200 and the high-resolution flag clear for the duration, so the game
 * draws exactly the HUD of its 320x200 mode (GAMEVGA.SPR, the 64x64 map), with its own code.
 * Its 2D routines use only the view's width and height (0x44BE60/62), the high-resolution flag
 * (0x44BE5C) and the buffer at 0x542030 (KNOWLEDGE, "The HUD on its own layers").
 *
 * Each HUD element has a layer of its own (site sprite_scaled_entry: the caller says which):
 * the map, the place, the nitro, the laps, the messages (damage, FINAL LAP and the like), the
 * ticker and the playback icon. Each sprite that defines an element's edges (not the map's
 * moving dots) adds its visible pixels to the element's box. When the race picture is
 * composed (render.c), each layer is laid over it enlarged by whole numbers (with
 * [display] hud_size=small, the default, about a 400th of the picture's height; large, a
 * 200th, as the 1996 low resolution filled the screen; square, as the race picture's pixels
 * are: the director, 2026-11-28, found the 4:3 monitor's shape, 1.2 times taller than wide,
 * stretched), and placed by its box:
 * the map at the top left and the place at the top right, the same margin from each edge; the
 * nitro and the laps right-aligned with the place below it, the nitro about halfway between
 * them (the director, 2026-11-28: it sat too low; 2026-11-29: then too high, 2 back down) and
 * fixed whatever place is shown; the messages and
 * the ticker centred at the top; the playback icon at the bottom left. The map is the same
 * scale as the rest (the director, 2026-11-24: twice the rest's, from 2026-11-16, was too big).
 * The 3D view itself never holds the HUD.
 *
 * Split screen (the director, 2026-11-28: the new HUD there too): each view's hud_draw goes to a
 * set of layers of its own, laid out the same way in its half of the picture (render.c
 * brr_split_picture), at the scale of a single race's whole picture, as the game's HUD kept its
 * size in split screen. The game leaves the map out of the bottom view (view_target 0x44BE94 = 2).
 *
 * A prompt in the middle of the picture, on a layer of its own (the director, 2026-11-24):
 * PAUSED while the race is paused, or END RACE? with YES and NO (pause.c asks), in the menus'
 * shimmering letters (font slots 2-6, WIBS1-5.SPR, drawn by the game's own
 * font_draw_sprite_char), typed out a letter a tick and changing font every 5 ticks, as the
 * menus' texts do. It scales with the rest of the HUD; the race picture and the rest of the
 * HUD are darkened behind it.
 *
 * The new HUD art ([display] hud_art, the default; the director, 2026-12-21: the art "as it would
 * have looked had higher resolutions been available in 1996"): the place's digits and suffixes,
 * FINAL LAP, WRONG WAY, MISSED CHECK, DAMAGE: and its digits, the nitro and the map's car dots
 * (GAMEVGA.SPR's sprites) and the level's map (TOPMAP.SPR, known by a hash of its 128x128 sprite)
 * are redrawn as outlines (hudart.c, hudart.json by python3 brr.py hud-art). The sprite hook
 * notes each such sprite's place and returns without drawing it (brr_hud_skip); when the picture
 * is composed, our drawing of it at the picture's own pixels per HUD pixel goes over its
 * element's layer at that place, before the layer's own pixels (the nitro bar's fill). A map we
 * don't know (a mod's) is drawn from a copy with its greys made plain (map_swap). The lap counter
 * is the game's. Earlier tries (2026-12-19: a 5x7 pixel font, then the game's letters cleaned up)
 * are in KNOWLEDGE, "New HUD art". */
#include "brrfix.h"
#include <string.h>
#include "hudart_api.h"

#define VIEW_W        (*(volatile int16_t *)G_view_record)
#define VIEW_H        (*(volatile int16_t *)(G_view_record + GF_view_height))
#define VIEW_HIRES    (*(volatile int32_t *)G_view_hires)
#define VIEW_TARGET   (*(uint8_t *volatile *)G_view_picture)  /* where the 2D routines draw */
#define VIEW_BUFFER   (*(uint8_t *volatile *)G_view_buffer)
#define VIEW_PART     (*(volatile int16_t *)G_view_target)    /* split screen: 1 the top view, 2 the bottom */
#define SPLIT_SCREEN  (*(volatile int32_t *)G_view_split)
#define SCREEN        (*(volatile uint16_t *)G_screen_current)
#define RACE_PAUSED   (*(volatile int32_t *)G_race_paused)   /* race_paused: Break, or a pad's Start */
#define FONTS         ((void *const volatile *)G_fonts) /* fonts: 8 slots (fonts_load) */
#define FONT_GLYPHS   ((const volatile uint8_t *)G_font_heights) /* character -> glyph + 0x20 */
#define TOPMAP        (*(uint8_t *volatile *)G_topmap_sprites)  /* the level's TOPMAP.SPR, or 0 */
#define HUD_SPRITES   (*(uint8_t *volatile *)G_hud_sprites)     /* GAMEVGA.SPR: the HUD's 320x200 art */
#define ART_WHITE 16
#define ART_BLACK 19
#define HUD_W 320
#define HUD_H 200
#define HUD_PIXELS (HUD_W * HUD_H)
#define MARGIN 8                   /* HUD pixels from the picture's edges (to the art's light pixels) */
#define GAP_PLACE 6                /* HUD pixels under the tallest place (3rd-5th), before the nitro */
#define GAP 5                      /* HUD pixels between the nitro and the laps (the director,
                                    * 2026-11-29: the nitro 2 lower than 2026-11-28's 4 and 7) */
/* The menus' texts: 'anim 5,5,7, 2,3,4,5,6' in every screen script (menu_animate_text 0x405114) */
#define PROMPT_FONT 2              /* the first of the shimmering fonts, WIBS1.SPR */
#define PROMPT_FONTS 5             /* WIBS1-5.SPR in slots 2-6 */
#define PROMPT_FONT_TICKS 5        /* each for 5 ticks of the game's 70 a second */
#define PROMPT_LINE 30             /* the glyphs are 29 rows (their line height, 16, overlaps) */
#define PROMPT_ITEMS 3             /* END RACE?, YES, NO */
#define PROMPT_GAP 8               /* HUD pixels between END RACE? and its answers */
#define ANSWER_OFFSET 40           /* YES and NO centred this far left and right of the middle */

enum { MAP, PLACE, NITRO, LAPS, MESSAGE, TICKER, ICON, OTHER, PROMPT, LAYERS };  /* drawn in this order */
#define SETS 2  /* a set of layers for each of split screen's views (the top one's for a single view) */


struct box { int x0, y0, x1, y1; };  /* HUD pixels, x1 and y1 past the end; empty if x1 <= x0 */

int brr_hud_active;                /* decided at patch time */
int brr_hud_drawing;               /* inside hud_draw: thunks.asm's sprite hook reads it */
int brr_hud_skip;                  /* set by brr_hud_sprite: the hook returns without drawing (our art instead) */
uint32_t brr_orig_hud_draw = G_hud_draw, brr_orig_hud_icon = G_hud_draw_playback_icon;

static uint8_t *layers;            /* SETS x LAYERS layers */
static int touched[SETS][LAYERS];
static struct box boxes[SETS][LAYERS];
static int set_drawn[SETS];        /* the set holds this frame's HUD for its view */
static int cur;                    /* the set being drawn */
static int split_view_h;           /* split screen: each view's height in the picture (0: a single view) */
static int place_height;           /* the tallest place as drawn, so the nitro and laps don't move */
static int drawing_first;          /* inside hud_draw (not the playback icon's call) */
static int prompt_key;             /* the prompt up: 0 none, 1 PAUSED, 2 + n the n-th END RACE? */
static int32_t prompt_since;       /* the tick it first showed */
static int item_font[PROMPT_ITEMS]; /* each of its texts' font, -1 before it first shows */
static int prompt_drawn;           /* this frame's HUD has a prompt: the picture darkened behind it */
static int valid;                  /* the layers hold the HUD of the race picture below */
static const uint8_t *for_picture; /* that picture: the view buffer, its size, the screen */
static int for_w, for_h;
static unsigned for_screen;
static int16_t saved_w, saved_h;
static int32_t saved_hires;
static uint8_t *saved_target;
static int art_on;                 /* [display] hud_art with our HUD */
/* The new art's items this frame, per set: each in place of one of the game's sprites, at its
 * 640-unit position, laid over its element's layer (before the layer's own pixels, so the nitro
 * bar's fill, a rectangle the game draws after the frame, stays on top) */
#define ITEMS 64
struct art_use { const struct art_item *item; const struct brr_art_bitmap *bm; int16_t x, y; uint8_t element; };
static struct art_use items[SETS][ITEMS];
static int item_count[SETS];
static const struct art_item *map_art;  /* the level's map redrawn, or NULL (then map_swap) */
static const uint8_t *map_art_for;      /* the TOPMAP.SPR it was looked up for, and its hash */
static uint32_t map_art_hash;
static uint8_t *saved_topmap;      /* the level's map, while the HUD draws with our copy */
static uint8_t *map_copy, *map_orig;  /* the copy with its greys made plain; the map it was made from */
static size_t map_size, map_cap;

/* Each of sprite_draw_scaled's HUD callers, by its return address (the CALL's address + 5;
 * WINRACE.EXE v2.25): its element, and whether it defines the element's edges. Anything else
 * goes to OTHER, drawn where the game put it. */
static const struct { uint32_t ret; uint8_t element, edges; } callers[] = {
    {(G_hud_draw_position + 0x35), PLACE, 1}, {(G_hud_draw_position + 0x6B), PLACE, 1},   /* hud_draw_position: the place and its suffix */
    {(G_hud_draw_nitro + 0xBC), NITRO, 1}, {(G_hud_draw_nitro + 0xE7), NITRO, 1},   /* hud_draw_nitro: bottles, or the bar's frame (its bar follows) */
    {(G_hud_draw_map + 0x98), MAP, 1}, {(G_hud_draw_map + 0xF8), MAP, 0},       /* hud_draw_map: the map, and the vehicles' dots on it */
    {(G_hud_draw_messages + 0x12E), MESSAGE, 1},                       /* hud_draw_messages: FINAL LAP, MISSED CHECK, WRONG WAY */
    {(G_hud_draw_messages + 0x16B), LAPS, 1}, {(G_hud_draw_messages + 0x184), LAPS, 1}, {(G_hud_draw_messages + 0x1A6), LAPS, 1},  /* hud_draw_messages: lap N / laps */
    {(G_hud_draw_damage + 0x58), MESSAGE, 1}, {(G_hud_draw_damage + 0x7E), MESSAGE, 1}, {(G_hud_draw_damage + 0xC0), MESSAGE, 1}, {(G_hud_draw_damage + 0xF8), MESSAGE, 1},
    {(G_hud_draw_damage + 0x128), MESSAGE, 1},                       /* hud_draw_damage: DAMAGE: N% */
    {(G_credits_tick + 0x56), TICKER, 1},                        /* credits_tick: the ticker's box (its text follows) */
    {(G_hud_draw_playback_icon + 0x67), ICON, 1},                          /* hud_draw_playback_icon */
};

void brr_hud_setup(void)
{
    brr_hud_active = brr_renderer_active && cfg.hud_lowres;
    if (!brr_hud_active)
        return;
    layers = (uint8_t *)VirtualAlloc(NULL, SETS * LAYERS * HUD_PIXELS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!layers) {
        brr_log("hud: out of memory; the game's own HUD");
        brr_hud_active = 0;
        return;
    }
    brr_log("hud: the race HUD drawn from the game's 320x200 art on layers of its own, enlarged by "
            "whole numbers (%s, %s) and laid out by element ([display] hud=lowres)",
            cfg.hud_large ? "large" : "small", "square pixels");
    art_on = cfg.hud_art != 0;
    if (art_on)
        brr_log("hud: the new HUD art: the lettering, nitro, car dots and maps redrawn at the screen's resolution ([display] hud_art)");
}

/* A sprite bank's size: its count (16 bits), the sprites' offsets (32 bits each), then each
 * sprite's header (16-bit width and height, 4 more bytes) and its pixels */
static size_t bank_size(const uint8_t *bank)
{
    int count = *(const uint16_t *)bank, i;
    size_t end = 2 + 4 * (size_t)count;
    for (i = 0; i < count; i++) {
        const uint8_t *s = bank + *(const int32_t *)(bank + 2 + 4 * i);
        size_t e = (size_t)(s - bank) + 8 + (size_t)*(const uint16_t *)s * *(const uint16_t *)(s + 2);
        if (e > end)
            end = e;
    }
    return end;
}

/* While the HUD draws, the level's map as a copy with its greys made plain: the light grey
 * (17, its edges' smoothing) white and the dark grey (18) black. Made again when the map changes. */
static void map_swap(void)
{
    uint8_t *map = TOPMAP;
    int count, i;
    size_t size;
    if (!map)
        return;
    size = bank_size(map);
    if (!map_copy || size != map_size || memcmp(map, map_orig, size)) {
        if (size > map_cap) {
            if (map_copy) {
                HeapFree(GetProcessHeap(), 0, map_copy);
                HeapFree(GetProcessHeap(), 0, map_orig);
            }
            map_copy = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, size);
            map_orig = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, size);
            map_cap = map_copy && map_orig ? size : 0;
            if (!map_cap)
                return;
        }
        memcpy(map_copy, map, size);
        memcpy(map_orig, map, size);
        map_size = size;
        count = *(const uint16_t *)map;
        for (i = 0; i < count; i++) {
            uint8_t *s = map_copy + *(const int32_t *)(map_copy + 2 + 4 * i), *p = s + 8;
            size_t n = (size_t)*(const uint16_t *)s * *(const uint16_t *)(s + 2), k;
            for (k = 0; k < n; k++)
                if (p[k] == 17)
                    p[k] = ART_WHITE;
                else if (p[k] == 18)
                    p[k] = ART_BLACK;
        }
    }
    saved_topmap = map;
    TOPMAP = map_copy;
}

static uint8_t *layer_of(int set, int element)
{
    return layers + ((size_t)set * LAYERS + (size_t)element) * HUD_PIXELS;
}

/* How far font_draw_sprite_char moves on after character ch of font slot font (sprite header
 * +4, as sprite_read_header gives it); 0 for a character the font doesn't have */
static int glyph_advance(int font, int ch)
{
    const uint8_t *bank = (const uint8_t *)FONTS[font];
    int index = FONT_GLYPHS[(uint8_t)ch] - 0x20;
    if (!bank || index < 0 || index >= *(const uint16_t *)bank)
        return 0;
    return *(const int16_t *)(bank + *(const int32_t *)(bank + 2 + index * 4) + 4);
}

static int text_width(const char *text)
{
    int width = 0;
    for (; *text; text++)
        width += glyph_advance(PROMPT_FONT, *text);  /* every font's advances are the same */
    return width;
}

/* A text centred on cx with its top at y, drawn by the game in font slot font, as far as the
 * letters still to show allow (shown, counted down) */
static void draw_text(const char *text, int cx, int y, int font, int *shown)
{
    int x = cx - text_width(text) / 2;
    for (; *text && *shown > 0; text++, (*shown)--)
        if (glyph_advance(font, *text))
            x += GC_font_draw_sprite_char((uint8_t)*text, font, (int16_t)x, (int16_t)y);
}

/* Inside hud_draw's view (320x200, our layers): the prompt into its layer, drawn by the game.
 * PAUSED while the race is paused (race_enter clears the flag, so it can't outlive a race);
 * END RACE? with YES and NO while pause.c asks. Typed out a letter a tick from when it first
 * shows (as menu_hotspots_tick reveals a screen's texts), each text in the font of the menus'
 * animation for this tick (anim_advance_all, anim_frame), or held still at the font it last
 * had (or first had), as the menus hold their items: PAUSED always moves (the director: it's the
 * only text on the screen); in the question, as menu_animations has the menus, original-ish
 * holds the chosen answer and moves the rest, inverted moves only the chosen answer. */
static void prompt_draw(void)
{
    static const char *const question[PROMPT_ITEMS] = {"END RACE?", "YES", "NO"};
    static int logged_pause, logged_question;
    const char *const *texts;
    int32_t now = *GAME_TICK_COUNT;
    int key, count, i, shown, anim, top, animated[PROMPT_ITEMS], cx[PROMPT_ITEMS], y[PROMPT_ITEMS];
    if (brr_quit_open || brr_quit_ending)
        key = 2 + (brr_quit_serial & 0xFFFF);
    else if (SCREEN == 0x80 && RACE_PAUSED)
        key = 1;
    else {
        prompt_key = 0;
        return;
    }
    for (i = 0; i < PROMPT_FONTS; i++)
        if (!FONTS[PROMPT_FONT + i])
            return;
    if (key != prompt_key || now < prompt_since) {  /* a new prompt: typed out afresh */
        prompt_key = key;
        prompt_since = now;
        for (i = 0; i < PROMPT_ITEMS; i++)
            item_font[i] = -1;
        if (key == 1 && !logged_pause++)
            brr_log("hud: PAUSED in the middle of the race picture, in the menus' letters (fonts 2-6), "
                    "the picture darkened");
        if (key > 1 && !logged_question++)
            brr_log("hud: END RACE? YES NO in the middle of the race picture (menu animations %s)",
                    cfg.menu_animations ? "inverted" : "original-ish");
    }
    anim = PROMPT_FONT + (int)((uint32_t)now / PROMPT_FONT_TICKS % PROMPT_FONTS);
    if (key == 1) {
        static const char *const paused[1] = {"PAUSED"};
        texts = paused;
        count = 1;
        cx[0] = HUD_W / 2;
        y[0] = (HUD_H - PROMPT_LINE) / 2;
        animated[0] = 1;
    } else {
        int inverted = cfg.menu_animations != 0, chosen = 1 + (brr_quit_choice != 0);
        texts = question;
        count = PROMPT_ITEMS;
        top = (HUD_H - 2 * PROMPT_LINE - PROMPT_GAP) / 2;
        cx[0] = HUD_W / 2;
        cx[1] = HUD_W / 2 - ANSWER_OFFSET;
        cx[2] = HUD_W / 2 + ANSWER_OFFSET;
        y[0] = top;
        y[1] = y[2] = top + PROMPT_LINE + PROMPT_GAP;
        animated[0] = !inverted;
        animated[chosen] = inverted;
        animated[3 - chosen] = !inverted;
    }
    VIEW_TARGET = layer_of(0, PROMPT);
    touched[0][PROMPT] = 1;
    prompt_drawn = 1;
    shown = (int)(now - prompt_since) + 1;  /* letters so far, the texts one after another */
    for (i = 0; i < count && shown > 0; i++) {
        if (animated[i] || item_font[i] < 0)
            item_font[i] = anim;
        draw_text(texts[i], cx[i], y[i], item_font[i], &shown);
    }
}

/* The darkened picture behind a prompt: each colour at half its brightness. In 256 colours,
 * each palette entry's nearest at half its brightness in the palette on the screen
 * (0x52D758, PALETTEENTRY), worked out again when that palette changes. */
static uint8_t dim_map[256];
static PALETTEENTRY dim_palette[256];
static int dim_ready;

static void dim_map_update(void)
{
    const PALETTEENTRY *p = (const PALETTEENTRY *)G_dd_palette_entries;
    int i, j;
    if (dim_ready && !memcmp(p, dim_palette, sizeof dim_palette))
        return;
    memcpy(dim_palette, p, sizeof dim_palette);
    dim_ready = 1;
    for (i = 0; i < 256; i++) {
        int r = p[i].peRed / 2, g = p[i].peGreen / 2, b = p[i].peBlue / 2, best = i, best_d = 0x7FFFFFFF;
        for (j = 0; j < 256; j++) {
            int dr = p[j].peRed - r, dg = p[j].peGreen - g, db = p[j].peBlue - b;
            int d = dr * dr + dg * dg + db * db;
            if (d < best_d) {
                best_d = d;
                best = j;
            }
        }
        dim_map[i] = (uint8_t)best;
    }
}

static uint32_t dim32(uint32_t c) { return c >> 1 & 0x7F7F7Fu; }

/* The race picture's part of out (x, y, w x h, clipped), darkened */
static void dim_picture(void *out, int out_w, int out_h, int out_pitch, int x, int y, int w, int h, int full_colour)
{
    int x1 = x + w > out_w ? out_w : x + w, y1 = y + h > out_h ? out_h : y + h, r, c;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    for (r = y; r < y1; r++) {
        if (full_colour) {
            uint32_t *o = (uint32_t *)out + (size_t)r * (size_t)out_pitch;
            for (c = x; c < x1; c++)
                o[c] = dim32(o[c]);
        } else {
            uint8_t *o = (uint8_t *)out + (size_t)r * (size_t)out_pitch;
            for (c = x; c < x1; c++)
                o[c] = dim_map[o[c]];
        }
    }
}

/* Before hud_draw (first = 1, a view's HUD) or hud_draw_playback_icon (first = 0) in
 * render_view: the 2D routines pointed at our OTHER layer, at 320x200, low resolution. In split
 * screen each view has its own set of layers, if render.c draws the views as ours; otherwise
 * split screen keeps the game's own HUD. */
void __cdecl brr_hud_begin(int first)
{
    int i, set = 0, pw, ph, vh;
    if (!brr_hud_active)
        return;
    if (SPLIT_SCREEN) {
        if (!brr_split_picture(&pw, &ph, &vh)) {
            valid = 0;
            return;
        }
        set = VIEW_PART == 2;
    }
    if (first) {
        if (set == 0) {  /* a new frame's HUD */
            for (i = 0; i < SETS; i++)
                set_drawn[i] = 0;
            prompt_drawn = 0;
            if (SPLIT_SCREEN) {
                for_picture = VIEW_BUFFER;  /* the views are presented together, from the buffer's start */
                for_w = pw;
                for_h = ph;
                split_view_h = vh;
            } else {
                for_picture = VIEW_TARGET;
                for_w = VIEW_W;
                for_h = VIEW_H;
                split_view_h = 0;
            }
            for_screen = SCREEN;
            valid = 0;
        } else if (!split_view_h) {
            return;  /* a bottom view without its top one */
        }
        for (i = 0; i < LAYERS; i++) {
            if (touched[set][i]) {
                memset(layer_of(set, i), 0, HUD_PIXELS);
                touched[set][i] = 0;
            }
            boxes[set][i].x0 = boxes[set][i].y0 = HUD_W + HUD_H;
            boxes[set][i].x1 = boxes[set][i].y1 = -1;
        }
        set_drawn[set] = 1;
        item_count[set] = 0;
    } else if (!valid || !set_drawn[set]) {
        return;
    }
    cur = set;
    drawing_first = first;
    saved_w = VIEW_W;
    saved_h = VIEW_H;
    saved_hires = VIEW_HIRES;
    saved_target = VIEW_TARGET;
    VIEW_W = HUD_W;
    VIEW_H = HUD_H;
    VIEW_HIRES = 0;
    VIEW_TARGET = layer_of(cur, OTHER);
    touched[cur][OTHER] = 1;  /* anything drawn before a sprite (text) lands here */
    if (art_on) {
        const uint8_t *map = TOPMAP;
        if (map) {  /* its 128x128 sprite's pixels name the map */
            const uint8_t *big = map + *(const int32_t *)(map + 2);
            uint32_t hash = brr_art_hash(big + 8, (size_t)*(const uint16_t *)big * *(const uint16_t *)(big + 2));
            if (map != map_art_for || hash != map_art_hash) {
                map_art_for = map;
                map_art_hash = hash;
                map_art = brr_art_map(hash);
                brr_log("hud: the level's map (hash %08X): %s", hash, map_art ? "redrawn" : "not one we know; its own, in plain white and black");
            }
        } else {
            map_art = NULL;
        }
        if (!map_art)
            map_swap();
    }
    brr_hud_drawing = 1;
}

/* Whether the HUD is ours in split screen (pause.c: then END RACE? can be asked there too) */
int brr_hud_split(void)
{
    int w, h, vh;
    return brr_hud_active && SPLIT_SCREEN && brr_split_picture(&w, &h, &vh);
}

void __cdecl brr_hud_end(void)
{
    if (!brr_hud_drawing)
        return;
    if (drawing_first && cur == 0)
        prompt_draw();  /* once a frame, in the middle of the whole picture */
    VIEW_W = saved_w;
    VIEW_H = saved_h;
    VIEW_HIRES = saved_hires;
    VIEW_TARGET = saved_target;
    if (saved_topmap) {
        TOPMAP = saved_topmap;
        saved_topmap = NULL;
    }
    brr_hud_drawing = 0;
    valid = 1;
}

/* A sprite's light pixels (not its dark outline or shadow, whose thickness differs from one
 * piece of art to another, so the spacing looks even), as sprite_draw_scaled draws it into a
 * 320-wide view: header (16-bit width and height, four bytes; byte 5 bit 7 = drawn for 640,
 * halved here), then width x height bytes, colour 0 transparent. Light: a channel of its
 * colour in the game's own palette (0x44A008, 6 bits a channel; not the one on screen, which
 * is black while the race fades in, as the HUD is first drawn) at least 32 of 63 (the
 * outlines are about 16; the art white, red, yellow); if none is, every pixel counts. Kept
 * for the sprites seen. */
static int light_colour(uint8_t v)
{
    const uint8_t *entry = (const uint8_t *)G_palette_current + (size_t)v * 3;
    return entry[0] >= 32 || entry[1] >= 32 || entry[2] >= 32;
}

static struct box sprite_box(const uint8_t *sprite)
{
    static struct { const uint8_t *sprite; struct box box; } cache[64];
    static int count;
    struct box b;
    int w = *(const int16_t *)sprite, h = *(const int16_t *)(sprite + 2);
    int x, y, i;
    for (i = 0; i < count; i++)
        if (cache[i].sprite == sprite)
            return cache[i].box;
    for (i = 0; i < 2; i++) {  /* the light pixels; failing those, any */
        b.x0 = w;
        b.y0 = h;
        b.x1 = b.y1 = 0;
        for (y = 0; y < h && w > 0 && w < 1024 && h < 1024; y++)
            for (x = 0; x < w; x++) {
                uint8_t v = sprite[8 + y * w + x];
                if (v && (i || light_colour(v))) {
                    if (x < b.x0) b.x0 = x;
                    if (y < b.y0) b.y0 = y;
                    if (x + 1 > b.x1) b.x1 = x + 1;
                    if (y + 1 > b.y1) b.y1 = y + 1;
                }
            }
        if (b.x1 > b.x0)
            break;
    }
    if (count < 64) {
        cache[count].sprite = sprite;
        cache[count].box = b;
        count++;
    }
    return b;
}

/* A place sprite's rows in the 320-wide layer */
static struct box place_sprite_box(const uint8_t *bank, int i)
{
    const uint8_t *sprite = bank + *(const int32_t *)(bank + i * 4 + 2);
    struct box b = sprite_box(sprite);
    if (sprite[5] & 0x80) {  /* drawn for 640: half its size in the 320-wide layer */
        b.y0 /= 2;
        b.y1 = (b.y1 + 1) / 2;
    }
    return b;
}

/* The tallest place as hud_draw_position draws it: its number (sprite place + 1, 1-7) and its
 * suffix (10 + the place, at most 13) at the same height, so one starting higher and the other
 * ending lower make it taller than either. The nitro and the laps go below that, so they stay
 * put whatever place is shown (until 2026-11-29 the tallest single sprite: they could move). */
static void measure_place(const uint8_t *bank)
{
    int place, tallest = 0;
    for (place = 0; place < 7; place++) {
        struct box number = place_sprite_box(bank, place + 1), suffix = place_sprite_box(bank, 10 + (place < 3 ? place : 3));
        int y0 = number.y0 < suffix.y0 ? number.y0 : suffix.y0, y1 = number.y1 > suffix.y1 ? number.y1 : suffix.y1;
        if (y1 - y0 > tallest)
            tallest = y1 - y0;
    }
    place_height = tallest;
}

/* sprite_draw_scaled's entry while the HUD draws (thunks.asm): the sprite (bank, index, at x,
 * y in 640-wide units) goes to its caller's element's layer; a rectangle or text after it
 * follows. Sprites that define an element's edges add their visible pixels to its box. */
void __cdecl brr_hud_sprite(uint32_t ret, const uint8_t *bank, int32_t index, int32_t x, int32_t y)
{
    int element = OTHER, edges = 0;
    size_t i;
    for (i = 0; i < sizeof callers / sizeof callers[0]; i++)
        if (callers[i].ret == ret) {
            element = callers[i].element;
            edges = callers[i].edges;
            break;
        }
    VIEW_TARGET = layer_of(cur, element);
    touched[cur][element] = 1;
    if (edges && bank && index >= 0 && index < 256) {
        const uint8_t *sprite = bank + *(const int32_t *)(bank + index * 4 + 2);
        struct box b = sprite_box(sprite);
        int lw = HUD_W, for640 = (sprite[5] & 0x80) != 0;
        int left = x * lw / 640, top = y * lw / 640;  /* as sprite_draw_scaled places it */
        struct box *e = &boxes[cur][element];
        /* as sprite_draw_scaled sizes it: x the view's width / 640 if drawn for 640, / 320 if not */
        b.x0 = b.x0 * lw / (for640 ? 640 : 320);
        b.y0 = b.y0 * lw / (for640 ? 640 : 320);
        b.x1 = (b.x1 * lw + (for640 ? 639 : 319)) / (for640 ? 640 : 320);
        b.y1 = (b.y1 * lw + (for640 ? 639 : 319)) / (for640 ? 640 : 320);
        if (b.x1 > b.x0 && b.y1 > b.y0) {
            if (left + b.x0 < e->x0) e->x0 = left + b.x0;
            if (top + b.y0 < e->y0) e->y0 = top + b.y0;
            if (left + b.x1 > e->x1) e->x1 = left + b.x1;
            if (top + b.y1 > e->y1) e->y1 = top + b.y1;
        }
        if (element == PLACE && !place_height)
            measure_place(bank);
    }
    if (art_on && bank && index >= 0 && item_count[cur] < ITEMS) {
        const struct art_item *a = NULL;
        if (bank == HUD_SPRITES)
            a = brr_art_sprite(index);
        else if (element == MAP && bank == TOPMAP && map_art)
            a = map_art;
        if (a) {
            struct art_use *u = &items[cur][item_count[cur]++];
            u->item = a;
            u->bm = NULL;
            u->x = (int16_t)x;
            u->y = (int16_t)y;
            u->element = (uint8_t)element;
            brr_hud_skip = 1;  /* not the game's sprite */
        }
    }
}

/* The scale: kx x ky screen pixels per HUD pixel */
static void hud_scale(int h, int w, int *kx, int *ky)
{
    int y = cfg.hud_large ? (h + HUD_H / 2) / HUD_H : (h + HUD_H) / (2 * HUD_H);
    if (!cfg.hud_large && y < 2 && h >= 480)
        y = 2;  /* 640x480 keeps the 1996 low resolution's size */
    if (y < 1)
        y = 1;
    *ky = y;
    *kx = y;  /* square, as the race picture's pixels */
    if (*kx * HUD_W > w)
        *kx = w / HUD_W;
    if (*kx < 1)
        *kx = 1;
}

/* Where each element's layer of a set goes: its origin in the picture's pixels. The set's view
 * is rows top to top + vh of the w x h picture; the prompt goes in the middle of the whole. */
static void layout(int set, int w, int h, int top, int vh, int kx, int ky, int *ox, int *oy)
{
    const struct box *b;
    int i, right_top;
    for (i = 0; i < LAYERS; i++) {  /* by default, where the game put it, the layer centred */
        ox[i] = (w - HUD_W * kx) / 2;
        oy[i] = top;
    }
    oy[PROMPT] = (h - HUD_H * ky) / 2;  /* the prompt in the middle */
    b = &boxes[set][MAP];
    if (b->x1 > b->x0) {
        ox[MAP] = (MARGIN - b->x0) * kx;
        oy[MAP] = top + (MARGIN - b->y0) * ky;
    }
    right_top = MARGIN;
    b = &boxes[set][PLACE];
    if (b->x1 > b->x0) {
        ox[PLACE] = w - (MARGIN + b->x1) * kx;
        oy[PLACE] = top + (MARGIN - b->y0) * ky;
        right_top = MARGIN + (place_height > b->y1 - b->y0 ? place_height : b->y1 - b->y0) + GAP_PLACE;
    }
    b = &boxes[set][NITRO];
    if (b->x1 > b->x0) {
        ox[NITRO] = w - (MARGIN + b->x1) * kx;
        oy[NITRO] = top + (right_top - b->y0) * ky;
        right_top += b->y1 - b->y0 + GAP;
    }
    b = &boxes[set][LAPS];
    if (b->x1 > b->x0) {
        ox[LAPS] = w - (MARGIN + b->x1) * kx;
        oy[LAPS] = top + (right_top - b->y0) * ky;
    }
    for (i = MESSAGE; i <= TICKER; i++) {  /* centred on what's drawn, at the top */
        b = &boxes[set][i];
        if (b->x1 > b->x0) {
            ox[i] = (w - (b->x1 - b->x0) * kx) / 2 - b->x0 * kx;
            oy[i] = top + (MARGIN - b->y0) * ky;
        }
    }
    b = &boxes[set][ICON];
    if (b->x1 > b->x0) {
        ox[ICON] = (MARGIN - b->x0) * kx;
        oy[ICON] = top + vh - (MARGIN + b->y1) * ky;
    }
}

/* The lay-over worked out for the picture being composed (brr_hud_prepare), for brr_hud_rows:
 * per set, its layers' origins and its view's rows (clip), the game picture's */
static struct {
    int out_w, out_h, out_pitch, w, h, px, py, sx, sy, kx, ky, sets;
    int ox[SETS][LAYERS], oy[SETS][LAYERS], clip0[SETS], clip1[SETS];
    const uint32_t *colours;
    struct art_use items[SETS][ITEMS];
    int item_count[SETS];
} lay;

/* Before laying the HUD over a composed race picture. origin, w x h: the game's picture (it must
 * be the one the HUD was drawn for, unless again = 1: a fade's step re-showing the last picture);
 * it is composed into a picture of out_w x out_h (rows out_pitch pixels apart) at px, py, each
 * of its pixels sx x sy. colours: the palette in 32 bits, or NULL for an 8-bit picture. 1 if
 * there's a HUD to lay: then brr_hud_rows lays it, a band of rows at a time (on any thread). */
/* [display] hud_colour_fix (the director, 2026-12-01): FINAL LAP, MISSED CHECK and WRONG WAY are
 * drawn in the palette's grey ramp (32 its brightest, 46 its darkest, 47 the outline), whose shades
 * each level's palette sets: a light grey at best on most, darker on CHOPPER1, CITY4, RIG3 and RIG4,
 * tinted on CITY1, WATER1-3, MOON2 and MOON3. DAMAGE uses 16-19, the same in every palette. The
 * message layer's 32-47 are drawn as neutral greys, each as bright against colour 16 (DAMAGE's
 * white) as it is against 32 in the palette on screen: 32 is 16, the outline stays dark, and a
 * fade dims them with everything else. In 8 bits each takes the nearest of 16-19. */
#define GREY_FIRST 32
#define GREYS      16
static uint32_t message_greys[GREYS];   /* 32-bit: the colours; */
static uint8_t message_indices[GREYS];  /* 8-bit: DAMAGE's colours */
static int message_fix;

static int luminance(uint32_t c)
{
    return (int)(((c >> 16) & 0xFF) * 299 + ((c >> 8) & 0xFF) * 587 + (c & 0xFF) * 114);
}

static void message_colours(const uint32_t *colours)
{
    int i;
    message_fix = cfg.hud_colour_fix;
    if (!message_fix)
        return;
    if (colours) {
        int top = luminance(colours[GREY_FIRST]);
        uint32_t white = colours[16];
        for (i = 0; i < GREYS; i++) {
            uint32_t c = colours[GREY_FIRST + i], out = 0;
            int lum = luminance(c), shift;
            if (top <= 0) {
                message_greys[i] = c;
                continue;
            }
            for (shift = 0; shift < 24; shift += 8) {
                uint32_t v = ((white >> shift) & 0xFF) * (uint32_t)(lum > top ? top : lum) / (uint32_t)top;
                out |= v << shift;
            }
            message_greys[i] = out | (white & 0xFF000000u);
        }
    } else {
        const PALETTEENTRY *p = (const PALETTEENTRY *)G_dd_palette_entries;
        int top = p[GREY_FIRST].peRed * 299 + p[GREY_FIRST].peGreen * 587 + p[GREY_FIRST].peBlue * 114;
        for (i = 0; i < GREYS; i++) {
            const PALETTEENTRY *e = &p[GREY_FIRST + i];
            int lum = e->peRed * 299 + e->peGreen * 587 + e->peBlue * 114;
            int k = top <= 0 ? 0 : lum * 6 / top;  /* 16 white, 17 two thirds, 18 a third, 19 black */
            message_indices[i] = (uint8_t)(k >= 5 ? 16 : k >= 3 ? 17 : k >= 1 ? 18 : 19);
        }
    }
}

int brr_hud_prepare(const uint8_t *origin, int w, int h, int out_w, int out_h, int out_pitch,
                    int px, int py, int sx, int sy, const uint32_t *colours, int again)
{
    static int logged_w, logged_h, logged_split;
    int i, set;
    if (!brr_hud_active || !valid)
        return 0;
    if (!again && (origin != for_picture || w != for_w || h != for_h || SCREEN != for_screen))
        return 0;
    hud_scale(h, w, &lay.kx, &lay.ky);
    lay.sets = split_view_h ? SETS : 1;
    for (set = 0; set < lay.sets; set++) {
        int top = split_view_h ? set * split_view_h : 0, vh = split_view_h ? split_view_h : h;
        layout(set, w, h, top, vh, lay.kx, lay.ky, lay.ox[set], lay.oy[set]);
        lay.clip0[set] = top;
        lay.clip1[set] = top + vh < h ? top + vh : h;
    }
    if (prompt_drawn && !colours)
        dim_map_update();
    if (w != logged_w || h != logged_h || split_view_h != logged_split) {
        static const char *const names[LAYERS] = {"map", "place", "nitro", "laps", "message", "ticker", "icon", "other",
                                                  "prompt"};
        logged_w = w;
        logged_h = h;
        logged_split = split_view_h;
        if (split_view_h)
            brr_log("hud: on the %dx%d split-screen picture (two views %d rows tall): the 320x200 HUD's pixels %dx%d, "
                    "each view's laid out by element", w, h, split_view_h, lay.kx, lay.ky);
        else
            brr_log("hud: on the %dx%d race picture (composed at %dx%d, %dx%d to its pixel): the 320x200 HUD's pixels %dx%d, "
                    "laid out by element", w, h, out_w, out_h, sx, sy, lay.kx, lay.ky);
        for (set = 0; set < lay.sets; set++)
            for (i = 0; i < LAYERS; i++)
                if (boxes[set][i].x1 > boxes[set][i].x0)
                    brr_log("hud: %s%s: drawn at %d,%d-%d,%d in the game's layout; placed at %d,%d in the picture",
                            split_view_h ? (set ? "bottom view's " : "top view's ") : "", names[i],
                            boxes[set][i].x0, boxes[set][i].y0, boxes[set][i].x1, boxes[set][i].y1,
                            lay.ox[set][i] + boxes[set][i].x0 * lay.kx, lay.oy[set][i] + boxes[set][i].y0 * lay.ky);
    }
    lay.out_w = out_w;
    lay.out_h = out_h;
    lay.out_pitch = out_pitch;
    lay.w = w;
    lay.h = h;
    lay.px = px;
    lay.py = py;
    lay.sx = sx;
    lay.sy = sy;
    lay.colours = colours;
    message_colours(colours);
    brr_art_reserve(SETS * ITEMS);
    for (set = 0; set < lay.sets; set++) {  /* the art drawn here, on one thread; brr_hud_rows only reads it */
        lay.item_count[set] = set_drawn[set] ? item_count[set] : 0;
        for (i = 0; i < lay.item_count[set]; i++) {
            lay.items[set][i] = items[set][i];
            lay.items[set][i].bm = brr_art_draw(items[set][i].item, lay.kx * sx, lay.ky * sy);
        }
    }
    return 1;
}

/* One HUD pixel's colour v of layer i over out's row r, columns fx to fx + cols - 1 */
static void put_run(void *out, int r, int fx, int cols, uint8_t v, int i, int dim)
{
    const uint32_t *colours = lay.colours;
    int grey = message_fix && i == MESSAGE && v >= GREY_FIRST && v < GREY_FIRST + GREYS, c;
    if (cols <= 0)
        return;
    if (colours) {
        uint32_t *o = (uint32_t *)out + (size_t)r * (size_t)lay.out_pitch + fx;
        uint32_t c32 = grey ? message_greys[v - GREY_FIRST] : colours[v];
        uint32_t value = dim ? dim32(c32) : c32;
        for (c = 0; c < cols; c++)
            o[c] = value;
    } else {
        if (grey)
            v = message_indices[v - GREY_FIRST];
        if (dim)
            v = dim_map[v];
        memset((uint8_t *)out + (size_t)r * (size_t)lay.out_pitch + fx, v, (size_t)cols);
    }
}

/* The new art's items of layer i of a set over out's rows y0 to y1 - 1: each at its sprite's
 * place, at the picture's own resolution, clipped to the view's rows (lo to hi, in the game
 * picture's) and the picture */
static void art_rows(void *out, int set, int i, int lo, int hi, int y0, int y1, int dim)
{
    int n, sx = lay.sx, sy = lay.sy;
    int top = lay.py + lo * sy, bottom = lay.py + hi * sy, left = lay.px, right = lay.px + lay.w * sx;
    if (top < y0) top = y0;
    if (bottom > y1) bottom = y1;
    if (bottom > lay.out_h) bottom = lay.out_h;
    if (right > lay.out_w) right = lay.out_w;
    if (left < 0) left = 0;
    for (n = 0; n < lay.item_count[set]; n++) {
        const struct art_use *u = &lay.items[set][n];
        const struct brr_art_bitmap *bm = u->bm;
        int bx, by, y, x;
        if (u->element != i || !bm)
            continue;
        bx = lay.px + lay.ox[set][i] * sx + u->x * lay.kx * sx / 2 - bm->ox;
        by = lay.py + lay.oy[set][i] * sy + u->y * lay.ky * sy / 2 - bm->oy;
        for (y = by < top ? top : by; y < by + bm->h && y < bottom; y++) {
            const uint8_t *p = bm->pixels + (size_t)(y - by) * (size_t)bm->w;
            for (x = bx < left ? left : bx; x < bx + bm->w && x < right; x++) {
                uint8_t v = p[x - bx];
                int e;
                if (!v)
                    continue;
                for (e = x + 1; e < bx + bm->w && e < right && p[e - bx] == v; e++)
                    ;
                put_run(out, y, x, e - x, v, i, dim);
                x = e - 1;
            }
        }
    }
}

/* The prepared HUD laid over out's rows y0 to y1 - 1, only those (so bands of rows can be done
 * at the same time): the picture darkened behind a prompt, then each set's layers in turn, each
 * HUD pixel a block of the race picture's pixels, clipped to its view (the prompt to the whole
 * picture). */
void brr_hud_rows(void *out, int y0, int y1)
{
    const uint32_t *colours = lay.colours;
    int w = lay.w, h = lay.h, sx = lay.sx, sy = lay.sy, out_w = lay.out_w, out_pitch = lay.out_pitch, i, set;
    if (y0 < 0)
        y0 = 0;
    if (y1 > lay.out_h)
        y1 = lay.out_h;
    if (prompt_drawn) {  /* the race picture and the rest of the HUD darkened behind the prompt */
        int top = lay.py > y0 ? lay.py : y0, bottom = lay.py + h * sy < y1 ? lay.py + h * sy : y1;
        if (bottom > top)
            dim_picture(out, out_w, lay.out_h, out_pitch, lay.px, top, w * sx, bottom - top, colours != NULL);
    }
    for (set = 0; set < lay.sets; set++)
    for (i = 0; i < LAYERS; i++) {
        const uint8_t *layer = layer_of(set, i);
        int x, y, bx = lay.kx, by = lay.ky, dim = prompt_drawn && i != PROMPT;
        int lo = i == PROMPT ? 0 : lay.clip0[set], hi = i == PROMPT ? h : lay.clip1[set];
        if (!touched[set][i] || !set_drawn[set])
            continue;
        art_rows(out, set, i, lo, hi, y0, y1, dim);
        for (y = 0; y < HUD_H; y++) {
            const uint8_t *p = layer + (size_t)y * HUD_W;
            int gy = lay.oy[set][i] + y * by, rows, fy, top, r0, r1, r;
            if (gy >= hi || gy + by <= lo)
                continue;
            /* the row of blocks, clipped to the view, in out's rows; then to the band */
            top = gy < lo ? lo : gy;
            rows = (gy + by > hi ? hi : gy + by) - top;
            if (rows <= 0)
                continue;
            fy = lay.py + top * sy;
            rows *= sy;
            if (fy + rows > lay.out_h)
                rows = lay.out_h - fy;
            r0 = fy > y0 ? fy : y0;
            r1 = fy + rows < y1 ? fy + rows : y1;
            if (r1 <= r0)
                continue;
            for (x = 0; x < HUD_W; x++) {
                int gx, cols, fx, c, left;
                uint8_t v = p[x];
                int grey;
                if (!v)
                    continue;
                grey = message_fix && i == MESSAGE && v >= GREY_FIRST && v < GREY_FIRST + GREYS;
                if (grey && !colours)
                    v = message_indices[v - GREY_FIRST];
                if (dim && !colours)
                    v = dim_map[v];
                gx = lay.ox[set][i] + x * bx;
                left = gx < 0 ? 0 : gx;
                cols = (gx + bx > w ? w : gx + bx) - left;
                if (cols <= 0)
                    continue;
                fx = lay.px + left * sx;
                cols *= sx;
                if (fx + cols > out_w)
                    cols = out_w - fx;
                for (r = r0; r < r1; r++) {
                    if (colours) {
                        uint32_t *o = (uint32_t *)out + (size_t)r * (size_t)out_pitch + fx;
                        uint32_t c32 = grey ? message_greys[v - GREY_FIRST] : colours[v];
                        uint32_t value = dim ? dim32(c32) : c32;
                        for (c = 0; c < cols; c++)
                            o[c] = value;
                    } else if (cols > 0) {
                        memset((uint8_t *)out + (size_t)r * (size_t)out_pitch + fx, v, (size_t)cols);
                    }
                }
            }
        }
    }
}

/* The whole HUD over a composed race picture, on this thread: brr_hud_prepare's arguments */
int brr_hud_overlay(const uint8_t *origin, int w, int h, void *out, int out_w, int out_h, int out_pitch,
                    int px, int py, int sx, int sy, const uint32_t *colours, int again)
{
    if (!brr_hud_prepare(origin, w, h, out_w, out_h, out_pitch, px, py, sx, sy, colours, again))
        return 0;
    brr_hud_rows(out, 0, out_h);
    return 1;
}
