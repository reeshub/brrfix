/* Phase 3c, the Modern renderer (SPEC Phase 3c). Since 2026-11-15 (the director: no black
 * borders, "everything handed to cnc-ddraw super crisp and ready for scaling", a deliberate
 * relaxation of the golden rule) DirectDraw's mode is always the size of the game's picture,
 * and cnc-ddraw enlarges it with the launcher's scaling preset (squarenearest, Square and Nearest, by default):
 *   - the menus: their own 320x200 (the doubling into 640x480, 0x4262B4, is removed: site
 *     menu_double_call), with the menu's mouse 1:1 (site menu_mouse);
 *   - races: the game's 640x480 (or 320x200 at low resolution), or with Max the bigger view
 *     below, chosen for the screen's height.
 * The game's set-up (0x42C590) gets the size through site dd_setup_entry (site dd_mode_check
 * lets any size through its 320x200-or-640x480 check). When the picture's size changes (a race
 * starts or ends), the present re-creates DirectDraw at the new size through the game's own
 * dd_set_mode (0x42D044), as its high and low resolution commands do. Each present, our copy
 * of the picture takes the place of the game's buffer, with the frame size the copy uses
 * (0x44BFB8) set to it, only for the present. The game itself still runs at its own 320x200
 * or 640x480 display size. In a window the game runs full screen too, and cnc-ddraw shows it
 * in a window of the size the launcher writes into ddraw.ini (Alt+Enter: full screen).
 * [display] render_resolution=max (the default; "Max" in the launcher): single-view races
 * and the attract-mode demo drawn bigger than 640x480, at [display] render_max_height's part
 * (1/2 by default) of the screen's (or the window's) height, 4:3 or with widescreen the
 * screen's shape (race_view_size, worked out once at start-up): the recip_* sites point the 3D
 * engine at a reciprocal table of ours, bigger than its own 1,024 entries; site view_max raises
 * the view record's maximum before the engine allocates its picture, depth buffer and row
 * table from it, and site set_view_entry turns the game's 640x480 race view into ours (and split
 * screen's two views into halves of a picture that size). The game's display stays 640x480 (menus,
 * the window, DirectDraw and the menu mouse are unchanged); the HUD is laid over
 * the composed picture by hud.c ([display] hud=lowres), or with hud=game is the game's own,
 * scaled by its own code to the view's width.
 * Full colour ([display] full_colour, 2026-11-15): the final picture is made in 32 bits, each
 * of the game's pixels through its live palette (0x52D758), so effects beyond its 256 colours
 * can be added; the first is the smooth sky (sky.c). In full screen the game asks DirectDraw
 * for a 32-bit mode (site dd_mode_bpp, its PUSH 8 at 0x42C7D7), and the present (site
 * present_entry) composes straight into the back surface and flips, instead of the game's
 * 8-bit copy (dd_copy_frame 0x42CAC0). A 32-bit surface takes no palette, so the game's
 * dd_set_palette (0x42D1FC), which fills its palette entries first, would create a new
 * palette object each time while dd_palette_pending (0x44BFC4) stayed set: it's cleared here.
 * In a window, display.c draws the 32-bit picture with GDI.
 * Windows NT family only (Wine, Proton, Windows 2000 onwards): on Windows 95/98/ME the
 * original renderer stays. Docs: KNOWLEDGE "The renderer (Phase 3c)". */
#include "brrfix.h"
#include "menunav.h"
#include <math.h>
#include <string.h>

#define VIEW_W         (*(volatile int16_t *)G_view_record)
#define VIEW_H         (*(volatile int16_t *)(G_view_record + GF_view_height))
#define VIEW_BUFFER    (*(uint8_t *volatile *)G_view_buffer)
#define DISPLAY_W      (*(volatile int32_t *)G_display_width)
#define DISPLAY_H      (*(volatile int32_t *)G_display_height)
#define FRAME_W        (*(volatile int32_t *)G_frame_width)
#define FRAME_H        (*(volatile int32_t *)G_frame_height)
#define PRESENT_SOURCE (*(uint8_t *volatile *)G_present_buffer)
#define MOUSE_X        (*(volatile int16_t *)G_mouse_x)  /* in the final picture's pixels */
#define MOUSE_Y        (*(volatile int16_t *)G_mouse_y)
#define DETAIL_LEVEL   (*(volatile int32_t *)G_detail_level)  /* the vision distance */
#define SPLIT_SCREEN   (*(volatile int32_t *)G_view_split)  /* -1: two views, one above the other */

#define MENU_W 320
#define MENU_H 200
#define RACE_MIN_W 320  /* Max's smallest race picture */
#define RACE_MIN_H 200

int brr_renderer_active;               /* the new renderer's sites are patched */
int brr_full_colour;                   /* it presents 32-bit pictures */
static int screen_w, screen_h;         /* the screen's own resolution */
static int mode_w, mode_h;             /* the mode we gave DirectDraw (0: the game's own window) */
static int want_w, want_h;             /* the size the next set-up is for (0: the menus') */
static int switching;                  /* re-creating DirectDraw, from the present */
static int mode_switches;
static int window_w, window_h;         /* cnc-ddraw's window (ddraw.ini width, height; 0: the game's size) */
static int final_w, final_h;           /* the last final picture's size, for the mouse */
static int race_w, race_h;             /* Max: the race view we last gave the game (0: none) */
static int split_w, split_h, split_pic_h;  /* Max: split screen's two views, each split_w x split_h, in a
                                            * picture split_w x split_pic_h (0: none) */
static int race_max_w, race_max_h;     /* Max: the race picture's size for this screen or window */

/* ---- deciding (at patch time) ---- */

uint32_t brr_reciprocals[RECIPROCALS];       /* the 3D engine's reciprocal table, bigger (recip_* sites) */
int brr_view_max_w = 640, brr_view_max_h = 480;  /* the engine's buffers' size (site view_max) */
/* Native widescreen ([display] widescreen, with Max, full screen on a screen wider than 4:3):
 * races drawn at the screen's own shape, with the field of view from the height (sites
 * proj_scale_store and landscape_width), and every picture handed to cnc-ddraw at that size,
 * the menus enlarged into it at 4:3 by whole numbers, with black bars at the sides. */
int brr_widescreen;
int32_t brr_proj_scale;  /* set_view's horizontal scale for the view being set (0: the game's) */
static int wide_out_w, wide_out_h;  /* widescreen: the screen's (or window's) shape */
static int race_view_size(int out_w, int out_h, int *w, int *h);
static void widescreen_mode(int w, int h, int *mode_w_out, int *mode_h_out);

/* 2^32 / n, as the engine's own table at 0x54A380 (engine_init_core 0x447950: entry 1 is
 * 0xFFFFFFFF, entry 0 is never written), for n up to RECIPROCALS - 1 instead of 1,023 */
void brr_reciprocals_fill(void)
{
    uint32_t n;
    brr_reciprocals[0] = 0;
    brr_reciprocals[1] = 0xFFFFFFFFu;
    for (n = 2; n < RECIPROCALS; n++)  /* floor(2^32 / n), from floor((2^32 - 1) / n) */
        brr_reciprocals[n] = 0xFFFFFFFFu / n + (0xFFFFFFFFu % n == n - 1);
}

/* The screen's own resolution. cnc-ddraw replaces EnumDisplaySettingsA in our imports and
 * in GetProcAddress's answers (it reports the game's mode); the Ex version it leaves alone. */
static int find_screen_size(void)
{
    typedef BOOL (WINAPI *enum_ex_fn)(LPCSTR, DWORD, DEVMODEA *, DWORD);
    enum_ex_fn enum_ex = (enum_ex_fn)GetProcAddress(GetModuleHandleA("user32.dll"), "EnumDisplaySettingsExA");
    DEVMODEA mode;
    memset(&mode, 0, sizeof mode);
    mode.dmSize = sizeof mode;
    if (!enum_ex || !enum_ex(NULL, ENUM_CURRENT_SETTINGS, &mode, 0))
        return 0;
    screen_w = (int)mode.dmPelsWidth;
    screen_h = (int)mode.dmPelsHeight;
    return screen_w >= 640 && screen_h >= 480;
}

/* Whether cnc-ddraw shows the picture at its own shape, as native widescreen needs: not with
 * a fixed aspect_ratio (the 4:3 presets but Stretch), which would squeeze it; the launcher
 * writes it empty for widescreen, so only a hand-edited ddraw.ini keeps 4:3 pictures. Logs why
 * not. */
static int keeps_shape(void)
{
    char path[MAX_PATH], aspect[32], maintas[16], boxing[16];
    brr_path_beside_dll(path, sizeof path, "ddraw.ini");
    GetPrivateProfileStringA("ddraw", "aspect_ratio", "", aspect, sizeof aspect, path);
    GetPrivateProfileStringA("ddraw", "maintas", "false", maintas, sizeof maintas, path);
    GetPrivateProfileStringA("ddraw", "boxing", "false", boxing, sizeof boxing, path);
    if (aspect[0] && !lstrcmpiA(maintas, "true") && lstrcmpiA(boxing, "true")) {
        brr_log("render: native widescreen: off, as ddraw.ini keeps the picture at %s (aspect_ratio); "
                "Big Red Launcher writes it empty for widescreen", aspect);
        return 0;
    }
    return 1;
}

/* Whether the new renderer can run; logs why not. cnc_ddraw: the loaded DirectDraw is cnc-ddraw. */
int brr_renderer_decide(int cnc_ddraw)
{
    if (!cfg.renderer_new) {
        brr_log("render: the original renderer ([display] renderer=original)");
        return 0;
    }
    if (GetVersion() & 0x80000000u) {  /* allowed for testing since 2026-12-19: it still needs cnc-ddraw */
        if (!cfg.allow_modern_on_legacy) {
            brr_log("render: the new renderer is for Windows 2000 onwards, Wine and Proton; "
                    "on Windows 95, 98 and ME the game keeps its original renderer "
                    "([launcher] allow_modern_on_legacy=1 lets it try)");
            return 0;
        }
        brr_log("render: the Modern renderer on Windows 95, 98 or ME ([launcher] allow_modern_on_legacy=1): "
                "made for Windows 2000 onwards, Wine and Proton");
    }
    if (!find_screen_size()) {
        brr_log("render: can't read the screen's resolution; the original renderer instead");
        return 0;
    }
    if (!cnc_ddraw) {
        brr_log("render: the Modern renderer needs cnc-ddraw (CNCDD.DLL beside the launcher); "
                "the original renderer instead");
        return 0;
    }
    if (cfg.display_mode == DISPLAY_WINDOWED) {
        char path[MAX_PATH];
        brr_path_beside_dll(path, sizeof path, "ddraw.ini");
        window_w = (int)GetPrivateProfileIntA("ddraw", "width", 0, path);
        window_h = (int)GetPrivateProfileIntA("ddraw", "height", 0, path);
    }
    brr_log("render: the Modern renderer: DirectDraw at the picture's own size (menus 320x200, races "
            "their own), enlarged by cnc-ddraw's scaling preset%s",
            cfg.display_mode == DISPLAY_WINDOWED ? ", in cnc-ddraw's window (Alt+Enter: full screen)" : "");
    if (window_w > 0 && window_h > 0)
        brr_log("render: cnc-ddraw's window: %dx%d (ddraw.ini)", window_w, window_h);
    if (cfg.render_max) {  /* Max's view, for the engine's buffers (it can't change later) */
        int windowed = cfg.display_mode == DISPLAY_WINDOWED && window_w > 0 && window_h > 0;
        int out_w = windowed ? window_w : screen_w, out_h = windowed ? window_h : screen_h, part;
        brr_widescreen = cfg.widescreen && out_w * 3 > out_h * 4 && keeps_shape();
        wide_out_w = out_w;
        wide_out_h = out_h;
        part = race_view_size(out_w, out_h, &race_max_w, &race_max_h);
        /* the engine's buffers: also for the game's own 640x480 pictures (split screen) */
        brr_view_max_w = race_max_w > 640 ? race_max_w : 640;
        brr_view_max_h = race_max_h > 480 ? race_max_h : 480;
        brr_log("render: Max: races at %dx%d, 1/%d of the %dx%d %s's height%s", race_max_w, race_max_h,
                part, out_w, out_h, windowed ? "window" : "screen", cfg.render_max_rows > 0 ? " or fewer" : "");
        if (part != cfg.render_max_part && !cfg.render_max_rows)
            brr_log("render: 1/%d (render_max_height) would be smaller than 640x480, which the launcher "
                    "doesn't offer: 1/%d instead", cfg.render_max_part, part);
        if (brr_widescreen)
            brr_log("render: native widescreen: races at %dx%d (the %dx%d %s's shape), the field of view from "
                    "the height; menus 4:3 by whole numbers in the middle of a picture of the screen's shape, "
                    "which cnc-ddraw enlarges to fill its height", race_max_w, race_max_h,
                    out_w, out_h, windowed ? "window" : "screen");
        else if (cfg.widescreen && out_w * 3 <= out_h * 4)
            brr_log("render: native widescreen: off, as the %s is %dx%d (no wider than 4:3)",
                    windowed ? "window" : "screen", out_w, out_h);
    }
    return 1;
}

/* ---- the layout: a picture enlarged by whole numbers, centred ---- */
/* sx x sy: the enlargement; cw: the enlarged picture's width in final pixels, w x sx, except for
 * the widescreen menus at 4:3 (fit), whose columns aren't a whole number each */
struct layout { int sx, sy, x, y, cw; };

/* Where picture column x (of w) starts in the enlarged picture, and which picture column an
 * enlarged picture's column o shows: each other's inverse, nearest pixel (x * sx and o / sx
 * when whole) */
static int col_start(const struct layout *l, int w, int x)
{
    return (x * l->cw + w - 1) / w;
}

static int col_of(const struct layout *l, int w, int o)
{
    return o * w / l->cw;
}

/* All the game's pictures were made for a 4:3 screen: 640x480 has square pixels, 320x200
 * pixels 1.2 times taller than wide. With aspect=4:3: as many rows as fit, then the whole
 * number across nearest that shape; with square: the same whole number both ways. The
 * widescreen menus (320x200 at 4:3) take whole rows and exactly the 1996 shape across (the
 * director, 2026-12-02: the nearest whole number, 3 x 4 at 800 and 900 rows, left them 10%
 * too narrow, 4 x 5 at 1080 4%): each menu pixel 3 or 4 final columns at 900 rows, the 320
 * columns 1067 wide, nearest pixel. */
static int menu_square;  /* widescreen: the globe screen's menu picture with square pixels */

static void fit(int w, int h, int out_w, int out_h, struct layout *l)
{
    int sx, sy, aspect43 = cfg.window_aspect43 || brr_widescreen;  /* widescreen: menus at 4:3 */
    if (menu_square && w == MENU_W && h == MENU_H)
        aspect43 = 0;  /* the globe round: its 3D and its text were drawn for square pixels */
    sy = out_h / h;
    if (sy < 1)
        sy = 1;
    if (aspect43 && w == MENU_W && h == MENU_H) {
        int cw = (sy * h * 8 + 3) / 6;  /* sy * h * 4 / 3, rounded */
        while (cw > out_w && sy > 1) {
            sy--;
            cw = (sy * h * 8 + 3) / 6;
        }
        if (cw > out_w)
            cw = out_w;
        l->cw = cw;
        l->sx = (cw + w - 1) / w;
        l->sy = sy;
        l->x = (out_w - cw) / 2;
        l->y = (out_h - sy * h) / 2;
        if (l->y < 0) l->y = 0;
        return;
    }
    if (aspect43)  /* sx / sy = 4h / 3w, rounded to the nearest */
        sx = (sy * 8 * h + 3 * w) / (6 * w);
    else
        sx = sy;
    if (sx < 1)
        sx = 1;
    if (sx * w > out_w) {  /* too wide for the screen (rare: tall screens): width decides */
        sx = out_w / w;
        if (sx < 1)
            sx = 1;
        sy = aspect43 ? (sx * 6 * w + 4 * h) / (8 * h) : sx;
        if (sy < 1)
            sy = 1;
        if (sy * h > out_h && out_h / h >= 1)
            sy = out_h / h;
    }
    l->sx = sx;
    l->sy = sy;
    l->cw = sx * w;
    l->x = (out_w - sx * w) / 2;
    l->y = (out_h - sy * h) / 2;
    if (l->x < 0) l->x = 0;
    if (l->y < 0) l->y = 0;
}

/* What the game is showing: the 320x200 picture its menus (and low resolution, and recording
 * playback) draw at the start of the view buffer, or else the display-sized picture the
 * original present would have copied. */
static int game_picture(const uint8_t **pixels, int *w, int *h, int *pitch)
{
    const uint8_t *source = PRESENT_SOURCE;
    if (!source)
        return 0;
    if (source == VIEW_BUFFER && VIEW_W == MENU_W && VIEW_H == MENU_H) {
        *w = MENU_W;
        *h = MENU_H;
    } else if (race_w && source == VIEW_BUFFER && VIEW_W == race_w && VIEW_H == race_h) {
        *w = race_w;  /* Max: our race view (a multiple of 16 wide, so the rows are packed) */
        *h = race_h;
    } else if (split_w && SPLIT_SCREEN && source == VIEW_BUFFER && VIEW_W == split_w && VIEW_H == split_h) {
        *w = split_w;  /* Max: split screen's two views, one above the other, as one picture */
        *h = split_pic_h;
    } else {
        *w = DISPLAY_W;
        *h = DISPLAY_H;
    }
    if (*w <= 0 || *h <= 0 || *w > brr_view_max_w || *h > brr_view_max_h)
        return 0;
    *pixels = source;
    *pitch = *w;
    return 1;
}

static void log_layout(int w, int h, int out_w, int out_h, const struct layout *l)
{
    static struct { int w, h, out_w, out_h; } seen[8];
    static int count;
    int i;
    for (i = 0; i < count; i++)
        if (seen[i].w == w && seen[i].h == h && seen[i].out_w == out_w && seen[i].out_h == out_h)
            return;
    if (count == 8)
        return;
    seen[count].w = w; seen[count].h = h; seen[count].out_w = out_w; seen[count].out_h = out_h;
    count++;
    if (l->cw != l->sx * w)
        brr_log("render: %dx%d picture enlarged to %dx%d (each pixel %d.%02d x %d final pixels, the 1996 4:3 shape), "
                "at %d,%d in the %dx%d final picture", w, h, l->cw, h * l->sy, l->cw / w, l->cw * 100 / w % 100,
                l->sy, l->x, l->y, out_w, out_h);
    else
        brr_log("render: %dx%d picture enlarged %dx%d to %dx%d, at %d,%d in the %dx%d final picture", w, h, l->sx,
                l->sy, w * l->sx, h * l->sy, l->x, l->y, out_w, out_h);
}

/* Compose the final picture: the game's picture enlarged as laid out (fit), centred, on black. */
static void compose(const uint8_t *in, int w, int h, int in_pitch, uint8_t *out, int out_w, int out_h,
                    int out_pitch, const struct layout *l)
{
    int y, row = 0, cols = w, rows = h, whole = l->cw == l->sx * w;
    int left = l->x, width = l->cw;
    if (left + width > out_w) {  /* never more than fits (smaller than the picture: cropped) */
        cols = col_of(l, w, out_w - left);
        width = col_start(l, w, cols);
    }
    if (l->y + rows * l->sy > out_h)
        rows = (out_h - l->y) / l->sy;
    for (y = 0; y < out_h; y++) {
        uint8_t *o = out + (size_t)y * (size_t)out_pitch;
        int inside = y >= l->y && row < rows;
        if (!inside) {
            memset(o, 0, (size_t)out_w);
            continue;
        }
        if ((y - l->y) % l->sy) {  /* a repeat of the row above */
            memcpy(o, o - out_pitch, (size_t)out_w);
        } else {
            const uint8_t *p = in + (size_t)row * (size_t)in_pitch;
            uint8_t *q = o + left;
            int x, k;
            memset(o, 0, (size_t)left);
            if (l->sx == 1 && whole)
                memcpy(q, p, (size_t)cols);
            else if (whole)
                for (x = 0; x < cols; x++) {
                    uint8_t v = p[x];
                    for (k = 0; k < l->sx; k++)
                        *q++ = v;
                }
            else
                for (x = 0, k = 0; x < cols; x++) {
                    int end = col_start(l, w, x + 1);
                    for (; k < end; k++)
                        q[k] = p[x];
                }
            memset(o + left + width, 0, (size_t)(out_w - left - width));
        }
        if ((y - l->y) % l->sy == l->sy - 1)
            row++;
    }
}

/* ---- widescreen menu backgrounds ([display] widescreen_menus, the director 2026-11-16) ----
 * Each screen's background is the .RAW picture its set-up loads (raw_picture_load 0x412B2C,
 * site raw_name_call notes the name) and saves (menu_background_save: the pointer at
 * 0x44BDAC, 320x200), then each frame the game restores it and draws the menu on top. In
 * widescreen the menu stays 4:3 in the middle of a wider picture; here the background is
 * drawn across the whole width instead, nearest pixel (sharp), with the menu's own pixel
 * shape: pinned to the bottom (its top cropped), the globe screen's centred (THIRD3.RAW,
 * cropped top and bottom), each level's picture (VIEW.RAW) placed to keep its title. Inside
 * the menu's 4:3 area, the menu's own pixels (text, sprites, 3D) are drawn where they were; the
 * rest is the widened background. A pixel is the menu's if it differs from the background or
 * the menu's 3D wrote its depth there: the menus clear the depth buffer with the background
 * each frame (menu_background_restore 0x412EE4), and a model's pixel the same colour as the
 * background under it (the jeep's black seats over CARSEL.RAW's black lettering) would
 * otherwise show the widened background through the model (the director's playtest,
 * 2026-11-26: "vehicle seats were transparent"). */
#define MENU_BACKGROUND (*(const uint8_t *volatile *)G_menu_background)
#define LEVEL_NAME      ((const char *)G_level_name)
#define MENU_SCREEN     (*(volatile uint16_t *)G_screen_current)  /* screen_current */
static char raw_name[16], raw_level[16];       /* the last picture loaded, and the level then */
static uint8_t bg_copy[MENU_W * MENU_H];       /* the background of the menu picture composed */
static uint8_t menu_own[MENU_W * MENU_H];      /* 1: the menu drew this pixel (menu_pixels_take) */
static char bg_name[16], bg_level[16];
static int bg_valid;

static void copy_word(char *to, const char *from, int size)
{
    int i;
    for (i = 0; i < size - 1 && from[i] && from[i] != '.' && from[i] != ' '; i++)
        to[i] = (char)(from[i] >= 'a' && from[i] <= 'z' ? from[i] - 32 : from[i]);
    to[i] = 0;
}

/* Site raw_name_call: raw_picture_load's CALL file_open, the name in EAX (thunks.asm) */
void __cdecl brr_raw_loaded(const char *name)
{
    static int logged;
    if (!name)
        return;
    lstrcpynA(raw_name, name, sizeof raw_name);
    CharUpperA(raw_name);
    copy_word(raw_level, LEVEL_NAME, sizeof raw_level);
    if (logged++ < 24)
        brr_log("menu: background %s (level %s)", raw_name, raw_level);
}

/* For a fresh menu picture: the game's saved background, and which picture it is */
static void menu_background_take(void)
{
    const uint8_t *bg = MENU_BACKGROUND;
    bg_valid = 0;
    if (!bg)
        return;
    memcpy(bg_copy, bg, sizeof bg_copy);
    lstrcpyA(bg_name, raw_name);
    lstrcpyA(bg_level, raw_level);
    bg_valid = 1;
}

/* Site depth_clear (thunks.asm, brr_hook_depth_clear): the engine's depth buffer filled with its
 * clear value as depth_clear (0x440890) fills it, view_bytes 16-bit entries four bytes at a time
 * (the value's 32 bits), but in bands on the pool: a megabyte a view at 960x540, which took a
 * twentieth of the game's thread (the performance study's profile, 2026-12-21) */
struct depth_job {
    uint32_t *at;
    uint32_t pairs, value;
};

static void __cdecl depth_band(void *ctx, int band, int bands)
{
    const struct depth_job *j = (const struct depth_job *)ctx;
    uint32_t chunk = j->pairs / (uint32_t)bands, a = chunk * (uint32_t)band;
    uint32_t b = band == bands - 1 ? j->pairs : a + chunk, v = j->value, *o = j->at + a;
    for (; a < b; a++)
        *o++ = v;
}

void __cdecl brr_depth_clear(void)
{
    struct depth_job job;
    int32_t count = *(volatile int32_t *)G_view_bytes;
    job.at = *(uint32_t *volatile *)G_depth_buffer;
    job.pairs = count > 0 ? (uint32_t)count / 2 : 0;
    job.value = (uint32_t)*(volatile int32_t *)G_depth_clear_value;
    if (job.at && job.pairs)
        brr_threads_run(brr_threads_bands(), depth_band, &job);
}

/* Which pixels of a fresh menu picture (the game's view picture, 320 x 200) the menu drew:
 * those that differ from the background, and those whose depth the 3D wrote (when the engine's
 * depth buffer is on and holds this picture's depths) */
#define VIEW_PICTURE_NOW (*(const uint8_t *volatile *)G_view_picture)
#define VIEW_STRIDE_NOW  (*(volatile int32_t *)G_view_stride)
#define DEPTH_OFFSET     (*(volatile int32_t *)G_depth_offset)
#define DEPTH_CLEAR      ((uint16_t)*(volatile int32_t *)G_depth_clear_value)
#define RENDER_FLAGS     (*(volatile int32_t *)G_render_flags)
#define NO_DEPTH_BUFFER  0x10
static void menu_pixels_take(const uint8_t *pic, int pitch)
{
    const uint16_t *depth = NULL;
    uint16_t clear = DEPTH_CLEAR;
    int x, y;
    if (pic == VIEW_PICTURE_NOW && pitch == VIEW_STRIDE_NOW && !(RENDER_FLAGS & NO_DEPTH_BUFFER))
        depth = (const uint16_t *)((uintptr_t)pic * 2 + (uintptr_t)(intptr_t)DEPTH_OFFSET);
    for (y = 0; y < MENU_H; y++)
        for (x = 0; x < MENU_W; x++) {
            int i = y * MENU_W + x;
            menu_own[i] = (uint8_t)(pic[y * pitch + x] != bg_copy[i] || (depth && depth[y * pitch + x] != clear));
        }
}

static int globe_screen(void)
{
    return bg_valid && !lstrcmpA(bg_name, "THIRD3.RAW");
}

/* Each level's picture (VIEW.RAW): the rows its title spans (of 200), to keep in view */
static const struct { const char *level; uint8_t y0, y1; } title_rows[] = {
    {"CHOPPER1", 35, 150}, {"CHOPPER2", 30, 70}, {"CHOPPER3", 40, 80}, {"CITY1", 35, 110},
    {"CITY2", 3, 76}, {"CITY4", 76, 161}, {"DIRT1", 10, 76}, {"DIRT2", 32, 112}, {"DIRT3", 47, 122},
    {"MOON1", 14, 170}, {"MOON2", 7, 87}, {"MOON3", 23, 93}, {"RIG1", 25, 95}, {"RIG3", 75, 150},
    {"RIG4", 10, 90}, {"RUF1", 5, 85}, {"RUF2", 51, 126}, {"RUF3", 36, 116}, {"SNOW1", 6, 196},
    {"SNOW2", 6, 86}, {"SNOW3", 77, 162}, {"WATER1", 62, 137}, {"WATER2", 62, 142}, {"WATER3", 68, 148},
};

/* The first source row shown, for visible rows: bottom-pinned, centred, or around a title */
static double background_top(double visible)
{
    size_t i;
    if (visible >= MENU_H)
        return (MENU_H - visible) / 2;
    if (globe_screen())
        return (MENU_H - visible) / 2;
    if (!lstrcmpA(bg_name, "VIEW.RAW")) {
        for (i = 0; i < sizeof title_rows / sizeof title_rows[0]; i++)
            if (!lstrcmpA(bg_level, title_rows[i].level)) {
                double top = (title_rows[i].y0 + title_rows[i].y1) / 2.0 - visible / 2;
                if (top < 0) top = 0;
                if (top > MENU_H - visible) top = MENU_H - visible;
                return top;
            }
        return (MENU_H - visible) / 2;
    }
    return MENU_H - visible;
}

/* The widened background worked out for the picture being composed (widen_prepare), for widen_rows */
static struct {
    const uint8_t *pic;
    int pitch, out_w, out_pitch;
    struct layout l;
    const uint32_t *colours;
    double ky, top;
    int16_t source_x[RENDER_LIMIT_W], menu_x[RENDER_LIMIT_W];
} widen;

/* Before the background is widened under a menu picture composed into a picture of out_w x out_h
 * (rows out_pitch apart; 32-bit with colours, else 8-bit). pic: the menu picture composed. 1 if
 * it is to be: then widen_rows widens it, a band of rows at a time (on any thread). */
static int widen_prepare(const uint8_t *pic, int pitch, int out_w, int out_h, int out_pitch,
                         const struct layout *l, const uint32_t *colours)
{
    static int logged;
    double kx;
    int i, n = 0, same = 0, x;
    if (!bg_valid || out_w > RENDER_LIMIT_W || out_w <= l->cw || MENU_SCREEN == 0x12)
        return 0;  /* 0x12: the end video, which reads its chunks into the background's buffer */
    for (i = 0; i < MENU_W * MENU_H; i += 97, n++)  /* this picture is drawn on this background? */
        same += pic[(i / MENU_W) * pitch + i % MENU_W] == bg_copy[i];
    if (same * 5 < n)
        return 0;
    kx = (double)out_w / MENU_W;
    widen.ky = kx * l->sy * MENU_W / l->cw;  /* the menu's pixel shape */
    widen.top = background_top(out_h / widen.ky);
    if (!logged++)
        brr_log("menu: widescreen backgrounds: %s widened %.2f x %.2f to %dx%d, rows from %.1f shown", bg_name, kx,
                widen.ky, out_w, out_h, widen.top);
    for (x = 0; x < out_w; x++) {
        int sxp = (int)((x + 0.5) / kx);
        widen.source_x[x] = (int16_t)(sxp > MENU_W - 1 ? MENU_W - 1 : sxp);
        widen.menu_x[x] = (int16_t)(x >= l->x && x < l->x + l->cw ? col_of(l, MENU_W, x - l->x) : -1);
    }
    widen.pic = pic;
    widen.pitch = pitch;
    widen.out_w = out_w;
    widen.out_pitch = out_pitch;
    widen.l = *l;
    widen.colours = colours;
    return 1;
}

/* The prepared background widened under the menu in out's rows y0 to y1 - 1 */
static void widen_rows(void *out, int y0, int y1)
{
    const struct layout *l = &widen.l;
    const uint32_t *colours = widen.colours;
    int x, y, out_w = widen.out_w;
    for (y = y0; y < y1; y++) {
        int sy = (int)(widen.top + (y + 0.5) / widen.ky + 1000) - 1000;
        int my = y >= l->y && y < l->y + MENU_H * l->sy ? (y - l->y) / l->sy : -1;
        const uint8_t *menu_row = my >= 0 ? widen.pic + (size_t)my * widen.pitch : NULL;
        const uint8_t *src = sy >= 0 && sy < MENU_H ? bg_copy + sy * MENU_W : NULL;
        for (x = 0; x < out_w; x++) {
            int mx = widen.menu_x[x];
            uint8_t v;
            if (menu_row && mx >= 0 && menu_own[my * MENU_W + mx])
                continue;  /* the menu's own pixel */
            v = src ? src[widen.source_x[x]] : 0;
            if (colours)
                ((uint32_t *)out)[(size_t)y * widen.out_pitch + x] = src ? colours[v] : 0;
            else
                ((uint8_t *)out)[(size_t)y * widen.out_pitch + x] = v;
        }
    }
}

/* The menu background's palette index at a menu pixel (menu3d.c) */
int brr_menu_background_at(int mx, int my)
{
    return bg_copy[my * MENU_W + mx];
}

/* The widened background's palette index at a final pixel, as widen_rows shows it, or -1 */
static int widen_index(int x, int y)
{
    int sy = (int)(widen.top + (y + 0.5) / widen.ky + 1000) - 1000;
    if (sy < 0 || sy >= MENU_H || x < 0 || x >= widen.out_w)
        return -1;
    return bg_copy[sy * MENU_W + widen.source_x[x]];
}

/* After a menu picture is composed: the background widened under it, on this thread */
static void widen_background(const uint8_t *pic, int pitch, void *out, int out_w, int out_h, int out_pitch,
                             const struct layout *l, const uint32_t *colours)
{
    if (widen_prepare(pic, pitch, out_w, out_h, out_pitch, l, colours))
        widen_rows(out, 0, out_h);
}

static int wide_menus(int w, int h)
{
    return brr_widescreen && cfg.widescreen_menus && w == MENU_W && h == MENU_H;
}

/* ---- the start-up splash in widescreen (the director, 2026-11-24) ----
 * game_init shows BRS2.RAW (320x200) while it loads, held by splash.c. With the widescreen menus,
 * where that picture would have bars at its sides, a widescreen version made for Big Red Launcher
 * is shown instead (BRS2.RAW-wide.png here, built in by dropin-build as splashw.h:
 * the same picture's first 180 rows, the copyright line and Domark's logo moved up): 320x180
 * with square pixels, so 16:9, enlarged to fill the picture's width (or its height, if wider
 * than 16:9), nearest pixel (sharp, as the widened backgrounds), centred: the menus' picture of
 * the screen's shape is filled on a 16:9 screen, with bars above and below on a 16:10 one. It
 * uses BRS2.RAW's palette, so the game's fades work on it; if the game's palette then isn't
 * that one, the 1996 picture stays. A picture closer to 16:10 than to 16:9 (the Steam Deck's
 * 1280x800, 16:10 laptops, a MacBook's 16:10-ish screen) has the 1996 picture itself instead
 * (the director, 2026-12-03: it fills a 16:10 screen): 320x200 at square pixels, as big as fits
 * (whole numbers where the picture is a multiple of 320x200, nearest pixel otherwise), centred. */
#include "splashw.h"
#define SCREEN_PALETTE ((const uint8_t *)G_screen_palette)  /* the palette raw_picture_load read (6 bits a channel) */
static int splash_shown;  /* the picture last composed (full colour: not a fade's step) is the splash */

static int splash_palette_ok(void)
{
    static int ok = -1;
    if (ok < 0) {
        ok = !memcmp(splash_wide_palette, SCREEN_PALETTE, sizeof splash_wide_palette);
        if (!ok)
            brr_log("splash: the widescreen version's palette isn't the game's BRS2.RAW's: the 1996 picture kept");
    }
    return ok;
}

/* The splash in widescreen into out (32-bit with colours, else 8-bit); 0 when the 1996 picture,
 * as laid out (l), is as wide or wider, so it's kept. frame: the game's own 320x200 picture
 * (BRS2.RAW), drawn at square pixels when the picture is closer to 16:10. A 320x180 version is drawn at square
 * pixels, filling the picture; a version 200 rows tall (the director's, 2026-11-27) at the
 * menus' own pixel shape (l: their enlargement, 1.2 times taller than wide), as tall as the
 * picture (by whole numbers where its height is a
 * multiple of 200; nearest pixel otherwise, as the widened backgrounds), centred and cropped at
 * the sides as the screen's shape needs */
static int draw_splash_wide(const uint8_t *frame, int frame_pitch, void *out, int out_w, int out_h, int out_pitch,
                            const struct layout *l, const uint32_t *colours)
{
    static int16_t source_x[RENDER_LIMIT_W];
    static int logged;
    /* closer to 16:10 (1.6) than to 16:9 (1.78): below 1.689 = 152/90 */
    int sixteen_ten = (long)out_w * 90 < (long)out_h * 152;
    const uint8_t *source = sixteen_ten ? frame : splash_wide;
    int source_w = sixteen_ten ? MENU_W : SPLASH_WIDE_W, source_h = sixteen_ten ? MENU_H : SPLASH_WIDE_H;
    int source_pitch = sixteen_ten ? frame_pitch : SPLASH_WIDE_W;
    int dw, dh, x0, y0, x, y, last = -1, menu_shape = !sixteen_ten && SPLASH_WIDE_H == MENU_H;
    if (out_w > RENDER_LIMIT_W || !source)
        return 0;
    if (menu_shape) {  /* the menus' pixel shape, as tall as the picture (the menu may be less: 1080 rows) */
        dh = out_h;
        dw = (int)((double)SPLASH_WIDE_W * l->cw * out_h / ((double)MENU_W * MENU_H * l->sy));
    } else if ((long)out_w * source_h <= (long)out_h * source_w) {
        dw = out_w;
        dh = out_w * source_h / source_w;
    } else {
        dh = out_h;
        dw = out_h * source_w / source_h;
    }
    if (dw <= l->cw || out_w <= l->cw || dh < source_h || (!sixteen_ten && !splash_palette_ok()))
        return 0;
    x0 = (out_w - dw) / 2;  /* below 0: cropped at both sides */
    y0 = menu_shape ? 0 : (out_h - dh) / 2;
    if (!logged++)
        brr_log("splash: %s, %dx%d drawn %dx%d at %d,%d in %dx%d (the 1996 one at the menus' 4:3 %dx%d)%s",
                sixteen_ten ? "the 1996 picture filling a 16:10 picture" : "the widescreen version", source_w,
                source_h, dw, dh, x0, y0, out_w, out_h, l->cw, MENU_H * l->sy,
                menu_shape ? ", at the menus' pixel shape" : ", at square pixels");
    for (x = 0; x < out_w; x++) {  /* -1: outside it */
        int at = x - x0;
        source_x[x] = (int16_t)(at < 0 || at >= dw ? -1 : (2 * at + 1) * source_w / (2 * dw));
    }
    for (y = 0; y < out_h; y++) {
        int row = y - y0, sy;
        const uint8_t *p;
        if (row < 0 || row >= dh) {
            if (colours)
                memset((uint32_t *)out + (size_t)y * (size_t)out_pitch, 0, (size_t)out_w * 4);
            else
                memset((uint8_t *)out + (size_t)y * (size_t)out_pitch, 0, (size_t)out_w);
            last = -1;
            continue;
        }
        sy = (2 * row + 1) * source_h / (2 * dh);
        p = source + sy * source_pitch;
        if (colours) {
            uint32_t *o = (uint32_t *)out + (size_t)y * (size_t)out_pitch;
            if (sy == last) {
                memcpy(o, o - out_pitch, (size_t)out_w * 4);
                continue;
            }
            for (x = 0; x < out_w; x++)
                o[x] = source_x[x] < 0 ? 0 : colours[p[source_x[x]]];
        } else {
            uint8_t *o = (uint8_t *)out + (size_t)y * (size_t)out_pitch;
            if (sy == last) {
                memcpy(o, o - out_pitch, (size_t)out_w);
                continue;
            }
            for (x = 0; x < out_w; x++)
                o[x] = source_x[x] < 0 ? 0 : p[source_x[x]];
        }
        last = sy;
    }
    return 1;
}

static uint8_t *picture;
static size_t picture_size;

static uint8_t *picture_of(size_t need)
{
    if (need > picture_size) {
        uint8_t *bigger = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, need);
        if (!bigger)
            return NULL;
        if (picture)
            HeapFree(GetProcessHeap(), 0, picture);
        picture = bigger;
        picture_size = need;
    }
    return picture;
}

/* The final picture at out_w x out_h (rows out_pitch bytes apart), or NULL when there's
 * nothing to compose: then the present shows the game's frame as it is. */
const uint8_t *brr_render_compose(int out_w, int out_h, int out_pitch)
{
    static int failed;
    const uint8_t *pixels;
    int w, h, pitch;
    struct layout l;
    uint8_t *out;
    if (!brr_renderer_active || out_w <= 0 || out_h <= 0 || !game_picture(&pixels, &w, &h, &pitch))
        return NULL;
    out = picture_of((size_t)out_pitch * (size_t)out_h);
    if (!out) {
        if (!failed++)
            brr_log("render: no memory for a %dx%d picture", out_w, out_h);
        return NULL;
    }
    if (brr_widescreen && w == MENU_W && h == MENU_H) {
        menu_background_take();
        if (bg_valid)
            menu_pixels_take(pixels, pitch);
    }
    menu_square = brr_widescreen && globe_screen();
    fit(w, h, out_w, out_h, &l);
    if (!(wide_menus(w, h) && brr_splash_on && draw_splash_wide(pixels, pitch, out, out_w, out_h, out_pitch, &l, NULL))) {
        compose(pixels, w, h, pitch, out, out_w, out_h, out_pitch, &l);
        if (wide_menus(w, h))
            widen_background(pixels, pitch, out, out_w, out_h, out_pitch, &l, NULL);
    }
    brr_hud_overlay(pixels, w, h, out, out_w, out_h, out_pitch, l.x, l.y, l.sx, l.sy, NULL, 0);
    brr_frame_display_draw(out, out_w, out_h, out_pitch, NULL);
    final_w = out_w;
    final_h = out_h;
    log_layout(w, h, out_w, out_h, &l);
    return out;
}

/* ---- full colour ---- */
static uint32_t colours[256];

static PALETTEENTRY shown_palette[256];  /* the colours of the last full-colour picture */

static void palette_colours(void)
{
    const PALETTEENTRY *p = (const PALETTEENTRY *)G_dd_palette_entries;
    int i;
    memcpy(shown_palette, p, sizeof shown_palette);
    for (i = 0; i < 256; i++)
        colours[i] = (uint32_t)p[i].peRed << 16 | (uint32_t)p[i].peGreen << 8 | p[i].peBlue;
    if (brr_light_grey)  /* [debug] light_check=2 with sun lighting: index L is light level L, grey as the ground's */
        for (i = 0; i < 256; i++)
            colours[i] = (uint32_t)(127 * i >> 7) * 0x010101u;
}

/* ---- enhanced contrast ([display] enhanced_contrast; the director's playtest, 2026-11-26) ----
 * The races' pictures use little of the range: in 24 courses' fault-scan pictures the median
 * brightness is 72 of 255, 95% of pixels are below 158 and 99.5% below 196, while shadows reach 0
 * (the levels' shade ramps stop well short of white). With full colour, each channel of a race's
 * picture (the 3D view and its sky; not the HUD or the menus) goes through a curve: x 1.25 with a
 * soft shoulder from 0.8, scaled so white stays white, then gamma 1.1, which keeps the shadows
 * where they were: 16 -> 16, 64 -> 72, 128 -> 156, 192 -> 232, 255 -> 255. The 256 colours are
 * mapped, not the pixels, so it costs nothing per pixel. */
#define CONTRAST_GAIN  1.25
#define CONTRAST_KNEE  0.8
#define CONTRAST_GAMMA 1.1
#define SCREEN_RACE    0x80
#define SCREEN_PREVIEW 0x10
static uint8_t contrast_curve[256];
static int contrast_made;
int brr_contrast_now;  /* this picture's colours go through the curve (sky.c reads it) */

static double contrast_shoulder(double t)
{
    double s = t * CONTRAST_GAIN;
    return s <= CONTRAST_KNEE ? s : CONTRAST_KNEE + (1 - CONTRAST_KNEE) * (1 - exp(-(s - CONTRAST_KNEE) / (1 - CONTRAST_KNEE)));
}

static void contrast_make(void)
{
    double top = contrast_shoulder(1.0);
    int i;
    for (i = 0; i < 256; i++) {
        double v = 255 * pow(contrast_shoulder(i / 255.0) / top, CONTRAST_GAMMA) + 0.5;
        contrast_curve[i] = (uint8_t)(v > 255 ? 255 : v);
    }
    contrast_made = 1;
    brr_log("render: enhanced contrast: 16 -> %d, 64 -> %d, 128 -> %d, 192 -> %d, 255 -> %d",
            contrast_curve[16], contrast_curve[64], contrast_curve[128], contrast_curve[192], contrast_curve[255]);
}

/* A colour (0xRRGGBB) through the curve */
uint32_t brr_contrast(uint32_t c)
{
    return (uint32_t)contrast_curve[(c >> 16) & 0xFF] << 16 | (uint32_t)contrast_curve[(c >> 8) & 0xFF] << 8
         | contrast_curve[c & 0xFF];
}

/* Whether the picture being composed gets the curve: a race's (or the course preview's) */
static int contrast_wanted(void)
{
    uint16_t screen = MENU_SCREEN;
    if (!cfg.enhanced_contrast || (screen != SCREEN_RACE && screen != SCREEN_PREVIEW))
        return 0;
    if (!contrast_made)
        contrast_make();
    return 1;
}

static uint32_t race_colours[256];  /* colours through the curve, for a race's picture */

static void fill32(uint32_t *o, uint32_t value, int count)
{
    while (count-- > 0)
        *o++ = value;
}

/* a + (b - a) x t / 256, per channel */
static uint32_t blend256(uint32_t a, uint32_t b, uint32_t t)
{
    return (((a & 0xFF00FFu) * (256 - t) + (b & 0xFF00FFu) * t) >> 8 & 0xFF00FFu)
         | (((a & 0x00FF00u) * (256 - t) + (b & 0x00FF00u) * t) >> 8 & 0x00FF00u);
}

/* One full-colour picture being composed, shared by its bands (brr_threads_run): only read
 * while they run. */
struct compose_job {
    const uint8_t *in, *origin;
    int w, h, in_pitch;
    uint32_t *out;
    int out_w, out_h, out_pitch;
    struct layout l;
    const uint32_t *palette;  /* the picture's colours: colours, or race_colours with enhanced contrast */
    int sky;      /* the smooth sky's views are ready (sky.c) */
    int picture;  /* compose the game's picture (not when the widescreen splash was drawn instead) */
    int widen;    /* then widen the menu's background under it (prepared: widen_prepare) */
    int hud;      /* then lay the race HUD over it (prepared: hud.c) */
    int menu3d;   /* then the menu's models at the final picture's resolution (menu3d.c) */
    int fog;      /* the distance fog (fog.c): its buffers for this picture */
    struct brr_fog_view fog_view;
    uint32_t fog_colour;  /* what it fades into where the sky's colours aren't known */
    int veil;     /* the race's start veil: the picture's brightness, 0-256 (256: untouched) */
};

/* A receiver's pixel (fog.c: a ramp's, deck's or platform's face, 2^24 / z = rx; 0 none) is the
 * face's own where the engine's depth there (d, x 8) is the face's, within a 32nd and a step of the
 * depth's rounding: not where something else was drawn in front, or where a see-through texel shows
 * what lies behind (the director, 2026-12-19: Kenya's bridge, "the transparent part is no longer
 * fully transparent") */
static int rx_same(uint32_t rx, uint32_t d)
{
    uint32_t slack = (rx >> 5) + 8;
    return rx && d + slack >= rx && d <= rx + slack;
}

/* Ground lighting (fog.c): a colour at a brightness of l / 128 */
static uint32_t lit(uint32_t c, uint32_t l)
{
    uint32_t r = (c >> 16 & 0xFF) * l >> 7, g = (c >> 8 & 0xFF) * l >> 7, b = (c & 0xFF) * l >> 7;
    return (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
}

/* As compose, in 32 bits, for the final picture's rows y0 to y1 - 1: each game pixel through the
 * palette, a smoothly shaded one (shade.c) blended between its shade and the next, and the sky's
 * marker pixels (sky.c) coloured per final pixel, so a row with sky in it is worked out afresh
 * each time. origin: where the picture is in the game's memory (in may be a copy of it). A row
 * repeating the one above is copied from it, except at y0, which belongs to another band's. */
static void compose32_rows(const struct compose_job *j, int y0, int y1)
{
    const struct layout *l = &j->l;
    const uint8_t *in = j->in;
    uint32_t *out = j->out;
    int y, cols = j->w, rows = j->h, view = -1, marked = 0, out_w = j->out_w, in_pitch = j->in_pitch;
    int left = l->x, width = l->cw, whole = l->cw == j->w * l->sx, check = cfg.debug_light_check;
    int fog_on = j->fog && j->fog_view.fog_on;
    const uint32_t *palette = j->palette;
    const uint8_t *fog_table = j->fog ? j->fog_view.table : NULL;
    const uint16_t *f_ground = NULL, *f_depth = NULL, *f_rx = NULL;
    const uint8_t *f_snap = NULL, *f_light = NULL, *f_rx_light = NULL;
    if (left + width > out_w) {
        cols = col_of(l, j->w, out_w - left);
        width = col_start(l, j->w, cols);
    }
    if (l->y + rows * l->sy > j->out_h)
        rows = (j->out_h - l->y) / l->sy;
    for (y = y0; y < y1; y++) {
        uint32_t *o = out + (size_t)y * (size_t)j->out_pitch;
        int row = (y - l->y) / l->sy, first = (y - l->y) % l->sy == 0 || y == y0;
        int32_t fog_s = 0, fog_ds = 0;
        if (!(y >= l->y && row < rows)) {
            fill32(o, 0, out_w);
            continue;
        }
        if (first) {  /* marked: whether the row has the sky's markers in it, found as it's composed */
            view = j->sky ? brr_sky_view_of_row(row) : -1;
            marked = 0;
        }
        if (!first && !marked) {  /* a repeat of the row above */
            memcpy(o, o - j->out_pitch, (size_t)out_w * 4);
        } else {
            const uint8_t *p = in + (size_t)row * (size_t)in_pitch;
            const uint16_t *side = brr_shade_row(j->origin + (size_t)row * (size_t)in_pitch, cols);
            uint32_t *q;
            size_t at = (size_t)row * (size_t)in_pitch;  /* the fog's buffers are laid out as the picture */
            int x, k, fog_lo = 0, fog_hi = 0, fog_row, a = 0, b;  /* picture column x: final columns a to b - 1 */
            if (j->fog) {  /* the fogged rows of the view this row is in (split screen: two views) */
                for (k = 0; k < 2; k++)
                    if (row >= j->fog_view.y0[k] && row < j->fog_view.y1[k]) {
                        fog_lo = j->fog_view.y0[k];
                        fog_hi = j->fog_view.y1[k];
                    }
            }
            fog_row = fog_hi > fog_lo;
            if (j->fog && view >= 0) {  /* the sky behind each pixel: its first final pixel's */
                fog_s = brr_sky_s(view, left, y);
                fog_ds = brr_sky_ds(view);
            }
            fill32(o, 0, left);
            if (fog_row) {  /* the fog's buffers, at this row */
                const struct brr_fog_view *f = &j->fog_view;
                f_ground = f->ground + at;
                f_depth = f->depth + at;
                f_snap = f->snap + at;
                f_light = f->light ? f->light + at : NULL;
                f_rx = f->light && f->rx_w ? f->rx_w + at : NULL;
                f_rx_light = f->rx_light ? f->rx_light + at : NULL;
            }
            for (x = 0; x < cols; x++, a = b) {
                uint8_t v = p[x];
                b = whole ? a + l->sx : col_start(l, j->w, x + 1);
                q = o + left + a;
                if (v == SKY_MARKER && view >= 0) {  /* a run of sky at once: the same colours as pixel by pixel */
                    int run = 1;
                    marked = 1;
                    while (x + run < cols && p[x + run] == SKY_MARKER)
                        run++;
                    b = whole ? a + run * l->sx : col_start(l, j->w, x + run);
                    brr_sky_span(q, left + a, y, b - a, view);
                    x += run - 1;
                } else {
                    uint32_t c = palette[v];
                    if (side && (side[x] & 0xFF) && (side[x] >> 8) == v && v != 255
                        && (!cfg.debug_shade_split || x < cols / 2))
                        c = blend256(c, palette[v + 1], side[x] & 0xFF);
                    /* the ground's light, then the fog: by the nearer of the ground's distance and
                     * the objects', for pixels the list painted (not the cockpit or icons drawn
                     * after it); the light where the ground is in front, the fog into the sky's
                     * colour behind them. The fog's distance of a pixel (fog.c): the nearer of the
                     * ground's and the objects', as 2^24 / z (fog_w) */
#define FOG_W(i) (f_ground[i] > (uint32_t)f_depth[i] << 3 ? (uint32_t)f_ground[i] : (uint32_t)f_depth[i] << 3)
                    if (fog_row && f_snap[x] == v) {
                        int from = x;
                        uint32_t w = FOG_W(x), t;
                        if (!w) {  /* no distance (a model's line, an edge pixel): a neighbour's */
                            uint32_t n;
                            if (row + 1 < fog_hi && (n = FOG_W(x + in_pitch)) > w) { w = n; from = x + in_pitch; }
                            if (x > 0 && (n = FOG_W(x - 1)) > w) { w = n; from = x - 1; }
                            if (x + 1 < cols && (n = FOG_W(x + 1)) > w) { w = n; from = x + 1; }
                            if (row > fog_lo && (n = FOG_W(x - in_pitch)) > w) { w = n; from = x - in_pitch; }
                        }
                        if (f_light) {
                            uint32_t d = (uint32_t)f_depth[from] << 3, rx = f_rx ? f_rx[from] : 0, l = 0;
                            if (rx && rx_same(rx, d))
                                l = check ? 1 : f_rx_light[from] | 0x100;
                            else if (f_ground[from] && f_ground[from] >= d)
                                l = check ? 2 : f_light[from] | 0x100;
                            if (l & 0x100) {  /* lit (c, l), inline */
                                uint32_t r_ = (c >> 16 & 0xFF) * (l & 0xFF) >> 7, g_ = (c >> 8 & 0xFF) * (l & 0xFF) >> 7;
                                uint32_t b_ = (c & 0xFF) * (l & 0xFF) >> 7;
                                c = (r_ > 255 ? 255 : r_) << 16 | (g_ > 255 ? 255 : g_) << 8 | (b_ > 255 ? 255 : b_);
                            } else if (l) {  /* [debug] light_check */
                                uint32_t lv = l == 1 ? f_rx_light[from] : f_light[from];
                                c = check == 1 ? (l == 1 ? 0x00FFFFu : 0xFF00FFu)
                                    : check >= 2 && check <= 4 ? lit(0x7F7F7Fu, lv) : lit(c, lv);
                            }
                        }
                        t = fog_on && w < 65536 ? fog_table[w] : 0;
                        if (t)
                            c = blend256(c, view >= 0 ? brr_sky_glow(view, left + a, y, brr_sky_lut(view, fog_s + fog_ds * a))
                                                      : j->fog_colour,
                                         t + (t >> 7));
                    }
#undef FOG_W
                    if (b - a == 2) {
                        q[0] = c;
                        q[1] = c;
                    } else
                        for (k = 0; k < b - a; k++)
                            q[k] = c;
                }
            }
            fill32(o + left + width, 0, out_w - left - width);
        }
    }
}

/* ---- the race's start veil ----
 * The director, 2026-12-18: "Is it possible to add a delay and a fade in from black at the
 * beginning of races? It seems like a convenient way to hide both the second where the lighting
 * is being calculated and the 'ping' resolution switch as the picture stretches." From a race's
 * first picture ([display] race_fade=1): black, with the race's clock held (clock.c: the count
 * stands still, so the countdown waits), until the scenery's shadows are made (shadow.c, on
 * their own thread) and the picture's size has stood VEIL_SETTLE seconds (DirectDraw re-created
 * at the race's size, which cnc-ddraw shows stretched for a moment), at most VEIL_MOST seconds;
 * then the clock runs and the picture fades in over VEIL_FADE seconds. */
#define VEIL_SETTLE  0.35
#define VEIL_MOST    4.0
#define VEIL_FADE    0.6
static int veil;                 /* 0 none, 1 black (the race's clock held), 2 fading in */
static int veil_was_race, veil_switches;
static int64_t veil_began, veil_switched, veil_lifted;
static uint32_t veil_frames;

/* clock.c, each frame: whether the race's clock stands still */
int brr_veil_holds(void)
{
    return veil == 1 && brr_qpc() - veil_began < (int64_t)(VEIL_MOST * brr_qpc_freq());
}

/* Each picture composed: the veil's brightness (0-256) */
static int veil_level(void)
{
    int64_t now = brr_qpc(), f = brr_qpc_freq();
    int race = MENU_SCREEN == SCREEN_RACE;
    double t;
    if (race && !veil_was_race && cfg.race_fade) {
        veil = 1;
        veil_began = veil_switched = now;
        veil_switches = mode_switches;
        veil_frames = 0;
    }
    veil_was_race = race;
    if (!race)
        veil = 0;
    if (veil == 1) {
        veil_frames++;
        if (mode_switches != veil_switches) {
            veil_switches = mode_switches;
            veil_switched = now;
        }
        if (now - veil_began < (int64_t)(VEIL_MOST * f)
            && (!brr_shadow_ready() || now - veil_switched < (int64_t)(VEIL_SETTLE * f) || veil_frames < 3))
            return 0;
        veil = 2;
        veil_lifted = now;
        brr_log("render: the race's start: black for %ld ms (%lu pictures; the shadows %s), then a fade in",
                (long)((now - veil_began) * 1000 / f), (unsigned long)veil_frames,
                brr_shadow_ready() ? "ready" : "not ready: the veil's longest");
    }
    if (veil != 2)
        return 256;
    t = (double)(now - veil_lifted) / (VEIL_FADE * f);
    if (t >= 1) {
        veil = 0;
        return 256;
    }
    return (int)(t * t * (3 - 2 * t) * 256);
}

/* A band's rows at the veil's brightness */
static void veil_rows(const struct compose_job *j, int y0, int y1)
{
    uint32_t k = (uint32_t)j->veil;
    int y, x;
    for (y = y0; y < y1; y++) {
        uint32_t *o = j->out + (size_t)y * j->out_pitch;
        if (!k) {
            fill32(o, 0, j->out_w);
            continue;
        }
        for (x = 0; x < j->out_w; x++) {
            uint32_t c = o[x];
            o[x] = ((((c & 0xFF00FFu) * k) >> 8) & 0xFF00FFu) | ((((c & 0x00FF00u) * k) >> 8) & 0x00FF00u);
        }
    }
}

/* Where band b of n starts in the final picture: at the start of a row of the game's picture,
 * so that a band copies repeated rows only from its own */
static int band_start(const struct compose_job *j, int b, int n)
{
    int y = j->out_h * b / n, sy = j->l.sy, ly = j->l.y;
    if (b <= 0)
        return 0;
    if (b >= n)
        return j->out_h;
    if (y > ly)
        y = ly + (y - ly + sy - 1) / sy * sy;
    return y < j->out_h ? y : j->out_h;
}

/* A band of the picture: composed, a menu's background widened under it, then the HUD laid over
 * it, as the whole picture would be one step after another (on any of the pool's threads) */
static void __cdecl compose_band(void *ctx, int band, int bands)
{
    const struct compose_job *j = (const struct compose_job *)ctx;
    int y0 = band_start(j, band, bands), y1 = band_start(j, band + 1, bands);
    if (y1 <= y0)
        return;
    if (j->picture)
        compose32_rows(j, y0, y1);
    if (j->widen)
        widen_rows(j->out, y0, y1);
    if (j->menu3d)
        brr_menu3d_rows(j->out, j->out_pitch, y0, y1, j->l.x, j->l.y, j->l.cw, j->l.sy, j->palette,
                        j->widen ? widen_index : NULL);
    if (j->hud)
        brr_hud_rows(j->out, y0, y1);
    if (j->veil < 256)
        veil_rows(j, y0, y1);
}

/* [debug] threads_check: each picture composed in bands is composed again, as one band on this
 * thread, and the two compared (not when the widescreen splash was drawn instead, before the
 * bands); logged every 10 seconds, with the first few differences, and the time each way */
static void threads_check(const struct compose_job *j, int bands, int64_t in_bands)
{
    static uint32_t *copy;
    static size_t copy_size;
    static uint32_t checked, differed, pixels, examples, window;
    static int64_t time_bands, time_one;
    static DWORD since;
    struct compose_job serial = *j;
    int64_t started;
    size_t need = (size_t)j->out_pitch * (size_t)j->out_h * 4;
    uint32_t diff = 0;
    int x, y, fx = 0, fy = 0;
    if (need > copy_size) {
        if (copy)
            HeapFree(GetProcessHeap(), 0, copy);
        copy = (uint32_t *)HeapAlloc(GetProcessHeap(), 0, need);
        copy_size = copy ? need : 0;
        if (!copy)
            return;
    }
    serial.out = copy;
    started = brr_qpc();
    compose_band(&serial, 0, 1);
    time_one += brr_qpc() - started;
    time_bands += in_bands;
    for (y = 0; y < j->out_h; y++) {
        const uint32_t *a = j->out + (size_t)y * (size_t)j->out_pitch, *b = copy + (size_t)y * (size_t)j->out_pitch;
        for (x = 0; x < j->out_w; x++)
            if (a[x] != b[x] && !diff++) {
                fx = x;
                fy = y;
            }
    }
    checked++;
    if (diff) {
        differed++;
        pixels += diff;
        if (examples++ < 5)
            brr_log("threads check: the %dx%d picture in %d bands differs from one band's in %lu pixels, the first at "
                    "%d,%d (screen 0x%02X)", j->out_w, j->out_h, bands, (unsigned long)diff, fx, fy,
                    (unsigned)*(volatile uint16_t *)G_screen_current);
    }
    if (!since)
        since = GetTickCount();
    if (GetTickCount() - since >= 10000) {
        int64_t freq = brr_qpc_freq();
        brr_log("threads check: %lu pictures composed both ways (in %d bands, and in one): %lu differed (%lu pixels); "
                "the last 10 s, %ld us a picture in the bands, %ld in one", (unsigned long)checked, bands,
                (unsigned long)differed, (unsigned long)pixels, (long)(time_bands * 1000000 / freq / (checked - window)),
                (long)(time_one * 1000000 / freq / (checked - window)));
        since = GetTickCount();
        window = checked;
        time_bands = time_one = 0;
    }
}

/* The time composing takes, for the log every 10 seconds: in all, and in the bands */
static int64_t compose_time, compose_worst, compose_since, compose_bands, compose_sky;
static uint32_t compose_frames;

static void compose_timed(int64_t started, int64_t in_sky, int64_t in_bands, int out_w, int out_h, int bands)
{
    int64_t now = brr_qpc(), took = now - started, freq = brr_qpc_freq();
    compose_time += took;
    compose_bands += in_bands;
    compose_sky += in_sky;
    if (took > compose_worst)
        compose_worst = took;
    compose_frames++;
    if (!compose_since)
        compose_since = now;
    if (now - compose_since < freq * 10)
        return;
    brr_log("threads: composing: %ld us a picture on average (the sky's tables %ld, the bands %ld), %ld at most, over "
            "%lu pictures (the last %dx%d, in %d band(s)); the sky's colour tables: %lu made, %lu kept as they were",
            (long)(compose_time * 1000000 / freq / compose_frames),
            (long)(compose_sky * 1000000 / freq / compose_frames), (long)(compose_bands * 1000000 / freq / compose_frames),
            (long)(compose_worst * 1000000 / freq), (unsigned long)compose_frames, out_w, out_h, bands,
            (unsigned long)sky_luts_built, (unsigned long)sky_luts_kept);
    sky_luts_built = sky_luts_kept = 0;
    compose_since = now;
    compose_time = compose_worst = compose_bands = compose_sky = 0;
    compose_frames = 0;
}

/* The game picture last shown, kept for a fade's steps: an 8-bit screen keeps showing the
 * last picture presented while the palette changes, even once the game has drawn the next
 * screen's picture into its buffer (the screens' set-ups draw it, then fade the old palette
 * out and the new one in). */
static uint8_t *shown_pixels;
static const uint8_t *shown_origin;
static int shown_w, shown_h, replaying, shown_hud;
static uint32_t shown_fog;  /* the fog's frame the picture shown had (fog.c), 0 for none */

/* ---- the menus' white ([display] menu_colour_fix; the director, 2026-12-03) ----
 * Each menu screen's picture (.RAW) brings its own palette, and its colour 16, which the menus'
 * letters (the five WIBS fonts), buttons, arrows and tick boxes are drawn in (47 their outline,
 * black on every screen), is tinted to suit the screen: mint on the keys screen (55, 63, 58),
 * pink on the game screen (63, 45, 63), blue on the joysticks screen (50, 54, 63), yellow on the
 * results (63, 56, 37); white on a few (options, choose). With the fix, colour 16 is a neutral
 * white as bright as its brightest channel (63 on every screen), so a fade dims it with the rest.
 * The backgrounds hardly use it. Menus only: 320x200 pictures, not a race or the track preview. */
static uint32_t menu_colours[256];

static const uint32_t *menu_palette(int w, int h, const uint32_t *palette)
{
    static uint16_t logged = 0xFFFF;
    uint16_t screen = MENU_SCREEN;
    uint32_t c = palette[16], m = (c >> 16) & 0xFF;
    if (!cfg.menu_colour_fix || w != MENU_W || h != MENU_H || screen == SCREEN_RACE || screen == SCREEN_PREVIEW)
        return palette;
    if (((c >> 8) & 0xFF) > m)
        m = (c >> 8) & 0xFF;
    if ((c & 0xFF) > m)
        m = c & 0xFF;
    memcpy(menu_colours, palette, sizeof menu_colours);
    menu_colours[16] = m << 16 | m << 8 | m;
    if (screen != logged && m >= 240) {  /* at full brightness (the game's white is 252), not mid-fade */
        logged = screen;
        brr_log("render: screen 0x%02X: its white, colour 16 (%lu, %lu, %lu), drawn pure white ([display] menu_colour_fix)",
                (unsigned)screen, (unsigned long)(c >> 16) & 0xFF, (unsigned long)(c >> 8) & 0xFF, (unsigned long)c & 0xFF);
    }
    return menu_colours;
}

/* The copy of the game picture last composed (for [debug] shot_every); 0 if there is none */
int brr_render_shown(const uint8_t **pixels, int *w, int *h)
{
    if (!shown_pixels || !shown_origin)
        return 0;
    *pixels = shown_pixels;
    *w = shown_w;
    *h = shown_h;
    return 1;
}

/* The final picture in 32 bits at out_w x out_h into out (rows out_pitch pixels apart);
 * 0 when there's nothing to compose. */
int brr_render_compose32(uint32_t *out, int out_w, int out_h, int out_pitch)
{
    static struct compose_job job;
    const uint8_t *pixels, *origin;
    int w, h, pitch, bands;
    int64_t started, in_sky, in_bands, hud_began, in_hud;
    struct layout l;
    int64_t began = brr_qpc(), sky_began, prepared, filled, laid;  /* the clock log's split of composing */
    if (!brr_full_colour || out_w <= 0 || out_h <= 0)
        return 0;
    if (replaying && shown_origin) {
        pixels = shown_pixels;
        origin = shown_origin;
        w = pitch = shown_w;
        h = shown_h;
    } else {
        if (!game_picture(&origin, &w, &h, &pitch))
            return 0;
        pixels = origin;
        if (brr_widescreen && w == MENU_W && h == MENU_H) {
            menu_background_take();
            if (bg_valid)
                menu_pixels_take(origin, pitch);
        }
        if (!shown_pixels)
            shown_pixels = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, (size_t)brr_view_max_w * brr_view_max_h);
        shown_origin = NULL;
        if (shown_pixels && pitch == w) {
            memcpy(shown_pixels, origin, (size_t)w * (size_t)h);
            shown_origin = origin;
            shown_w = w;
            shown_h = h;
        }
    }
    started = brr_qpc();
    menu_square = brr_widescreen && globe_screen();
    fit(w, h, out_w, out_h, &l);
    palette_colours();
    brr_contrast_now = contrast_wanted();
    if (brr_contrast_now) {
        int i;
        for (i = 0; i < 256; i++)
            race_colours[i] = brr_contrast(colours[i]);
    }
    job.palette = brr_contrast_now ? race_colours : menu_palette(w, h, colours);
    /* the fog, for a race's picture whose distances fog.c has: a fade's steps only if it's
     * still the frame they were taken for */
    {
        uint16_t screen = MENU_SCREEN;
        int race = brr_fog_active && (screen == SCREEN_RACE || screen == SCREEN_PREVIEW);
        if (!replaying)
            shown_fog = race ? brr_fog_serial() : 0;
        job.fog = race && shown_fog && shown_fog == brr_fog_serial()
               && brr_fog_frame(origin, w, h, pitch, &job.fog_view);
        job.fog_colour = job.palette[brr_fog_horizon ? 224 : 223];
    }
    /* everything the bands read is made first: the palette, the sky's tables, the HUD's layout */
    job.in = pixels;
    job.origin = origin;
    job.w = w;
    job.h = h;
    job.in_pitch = pitch;
    job.out = out;
    job.out_w = out_w;
    job.out_h = out_h;
    job.out_pitch = out_pitch;
    job.l = l;
    sky_began = brr_qpc();
    job.sky = brr_sky_begin(origin, w, h, pitch, l.sx, l.sy, l.x, l.y) > 0;
    prepared = brr_qpc();
    in_sky = prepared - sky_began;
    if (!replaying)  /* a fade's steps keep the splash the picture was shown as */
        splash_shown = brr_splash_on;
    job.picture = !(wide_menus(w, h) && splash_shown
                    && draw_splash_wide(pixels, pitch, out, out_w, out_h, out_pitch, &l, colours));
    job.widen = job.picture && wide_menus(w, h)
             && widen_prepare(pixels, pitch, out_w, out_h, out_pitch, &l, job.palette);
    if (!replaying && w == MENU_W && h == MENU_H)
        brr_menu3d_layout(l.cw, l.sy);
    job.menu3d = brr_menu3d_compose_begin(origin, replaying) && job.picture && w == MENU_W && h == MENU_H;
    /* the race HUD (hud.c) on top; a fade's steps keep the HUD the picture was shown with */
    hud_began = brr_qpc();
    if (!replaying)
        job.hud = shown_hud = brr_hud_prepare(origin, w, h, out_w, out_h, out_pitch, l.x, l.y, l.sx, l.sy, colours, 0);
    else
        job.hud = shown_hud && brr_hud_prepare(origin, w, h, out_w, out_h, out_pitch, l.x, l.y, l.sx, l.sy, colours, 1);
    in_hud = brr_qpc() - hud_began;
    job.veil = veil_level();
    bands = brr_threads_bands();
    if (bands > out_h)
        bands = out_h;
    in_bands = brr_qpc();
    brr_threads_run(bands, compose_band, &job);
    filled = brr_qpc();
    in_bands = filled - in_bands;
    if (cfg.debug_threads_check && bands > 1 && job.picture)
        threads_check(&job, bands, in_bands);
    compose_timed(started, in_sky, in_bands, out_w, out_h, bands);
    laid = brr_qpc();
    brr_frame_display_draw(out, out_w, out_h, out_pitch, colours);
    /* the clock log's split: the HUD's rows are laid in the same bands as the pixels, so its
     * share is its preparation only */
    if (!replaying)
        brr_frames_compose_split(sky_began - began, in_sky, filled - prepared - in_hud, in_hud, brr_qpc() - laid);
    final_w = out_w;
    final_h = out_h;
    log_layout(w, h, out_w, out_h, &l);
    return 1;
}

/* Full screen in full colour: our picture straight into the back surface, then the flip
 * (as dd_present 0x42CE78 does, without dd_copy_frame's 8-bit copy). 1 when done. */
#define DD_PRIMARY         (*(void *volatile *)G_dd_primary)
#define DD_BACK            (*(void *volatile *)G_dd_back)
#define DD_READY           (*(volatile uint8_t *)G_dd_ready)
#define DD_PALETTE_PENDING (*(volatile uint8_t *)G_dd_palette_pending)
#define DD_CLEAR_PENDING   (*(volatile uint8_t *)G_dd_clear_pending)
#define DDERR_LOST         ((HRESULT)0x887601C2L)
#define METHOD(object, offset) (*(void **)(*(uint8_t **)(object) + (offset)))
typedef HRESULT (__stdcall *lock_fn)(void *self, RECT *rect, void *desc, DWORD flags, HANDLE event);
typedef HRESULT (__stdcall *unlock_fn)(void *self, void *rect);
typedef HRESULT (__stdcall *flip_fn)(void *self, void *target, DWORD flags);
typedef HRESULT (__stdcall *restore_fn)(void *self);

static int present_full_colour(void)
{
    static int failures, logged;
    uint8_t desc[0x6C];  /* DDSURFACEDESC */
    void *back = DD_BACK, *primary = DD_PRIMARY;
    HRESULT result;
    uint32_t bits, width, height;
    int32_t pitch;
    uint8_t *surface;
    if (!DD_READY || !back || !primary)
        return 0;
    DD_PALETTE_PENDING = 0;  /* no palette on a 32-bit surface: the game just keeps its entries */
    DD_CLEAR_PENDING = 0;    /* the whole picture is drawn each time */
    memset(desc, 0, sizeof desc);
    *(DWORD *)desc = sizeof desc;
    result = ((lock_fn)METHOD(back, 0x64))(back, NULL, desc, 1 /* DDLOCK_WAIT */, NULL);
    if (result == DDERR_LOST) {
        ((restore_fn)METHOD(back, 0x6C))(back);
        return 1;  /* this frame is skipped */
    }
    if (result != 0) {
        if (failures++ < 4)
            brr_log("render: full colour: Lock failed (0x%08lX)", (unsigned long)result);
        return 1;
    }
    height = *(DWORD *)(desc + 0x08);
    width = *(DWORD *)(desc + 0x0C);
    pitch = *(int32_t *)(desc + 0x10);
    surface = *(uint8_t **)(desc + 0x24);
    bits = *(DWORD *)(desc + 0x54);  /* ddpfPixelFormat.dwRGBBitCount */
    if (bits == 32 && surface) {
        int64_t composing = brr_qpc();
        int composed = brr_render_compose32((uint32_t *)surface, (int)width, (int)height, pitch / 4);
        if (!replaying)  /* a fade's steps aren't a frame's */
            brr_frames_add(FT_COMPOSE, brr_qpc() - composing);
        if (composed)
            brr_debug_frame_shot((const uint32_t *)surface, (int)width, (int)height, pitch / 4);
        else
            for (; height > 0; height--)
                memset(surface + (size_t)(height - 1) * (size_t)pitch, 0, (size_t)width * 4);
    }
    ((unlock_fn)METHOD(back, 0x80))(back, NULL);
    if (bits != 32) {
        if (failures++ < 4)
            brr_log("render: full colour: the surface has %lu bits per pixel, not 32", (unsigned long)bits);
        return 1;
    }
    brr_frames_handover();  /* pace=present: the wait for the deadline (frametime.c) */
    result = ((flip_fn)METHOD(primary, 0x2C))(primary, NULL, 0);
    if (result == DDERR_LOST)
        ((restore_fn)METHOD(primary, 0x6C))(primary);
    if (!logged++)
        brr_log("render: full colour: %lux%lu, 32 bits, drawn straight into DirectDraw's back surface",
                (unsigned long)width, (unsigned long)*(DWORD *)(desc + 0x08));
    return 1;
}

/* Called by brr_retrace (vga_wait_retrace): full-screen fades step the palette once per
 * retrace without presenting, as an 8-bit screen shows new colours at once (palette_set_level
 * 0x412F48); in full colour the last picture is presented again in the new colours. */
void brr_render_palette_check(void)
{
    static int fade_logged;
    if (!brr_full_colour || *GAME_WINDOWED || !mode_w
        || !memcmp(shown_palette, (const void *)G_dd_palette_entries, sizeof shown_palette))
        return;
    if (!fade_logged++)
        brr_log("render: full colour: a palette fade, shown a step at a time (on the picture last shown)");
    {
        static int ahead_logged;
        const uint8_t *now;
        int w, h, pitch;
        if (ahead_logged < 3 && shown_origin && game_picture(&now, &w, &h, &pitch)
            && (now != shown_origin || w != shown_w || h != shown_h
                || memcmp(now, shown_pixels, (size_t)w * (size_t)h))) {
            ahead_logged++;
            brr_log("render: full colour: a fade step while the game's buffer already holds a picture not yet "
                    "shown (screen 0x%02X); the one on screen is used", (unsigned)*(volatile uint16_t *)G_screen_current);
        }
    }
    replaying = 1;
    present_full_colour();
    replaying = 0;
}

/* ---- Max: races drawn bigger ---- */

/* The race view for a final picture of out_w x out_h, which cnc-ddraw enlarges to the screen:
 * 4:3 (the game's own field of view, and the shape its landscape grid is drawn for) or, with
 * native widescreen, the picture's own shape; a multiple of 16 wide; [display]
 * render_max_height's part of the picture's height (the launcher's "Max limit": half by default;
 * the game draws in software, so rows cost frame rate), within RENDER_LIMIT_W x RENDER_LIMIT_H,
 * and never smaller than 320 wide and 200 rows (the game's own low resolution; the HUD's art
 * is 320 wide). A whole part of a common screen is enlarged exactly: 960x540 (half) on
 * 1920x1080, 384x216 (a fifth) on 1920x1080; 4:3: 720x540 on 1920x1080. As in the launcher's
 * Resolution box, a part smaller than 640x480 (or 640x480 itself, the 1996 High) isn't used:
 * the next bigger one is, so Half is Full on the Steam Deck (1280x800) and 1366x768, as the
 * launcher shows it before Save (the director, 2026-12-01: "Full is fine on the Steam Deck").
 * Returns the part used. */
static void view_at(int out_w, int out_h, int part, int *w, int *h)
{
    int sw = brr_widescreen ? out_w : 4, sh = brr_widescreen ? out_h : 3;  /* the shape */
    int hh = out_h / part, ww;
    if (cfg.render_max_rows > 0 && hh > cfg.render_max_rows)
        hh = cfg.render_max_rows;
    if (hh > RENDER_LIMIT_H)
        hh = RENDER_LIMIT_H;
    ww = hh * sw / sh;
    if (ww > out_w)
        ww = out_w;
    if (ww > RENDER_LIMIT_W)
        ww = RENDER_LIMIT_W;
    ww &= ~15;
    hh = ww * sh / sw;
    if (ww < RACE_MIN_W || hh < RACE_MIN_H)
        for (ww = RACE_MIN_W; ww * sh / sw < RACE_MIN_H; ww += 16)
            ;
    hh = ww * sh / sw;
    if (ww == MENU_W && hh == MENU_H) {  /* that size is the menus' (game_picture) */
        ww += 16;
        hh = ww * sh / sw;
    }
    *w = ww;
    *h = hh;
}

static int race_view_size(int out_w, int out_h, int *w, int *h)
{
    int part = cfg.render_max_part > 0 ? cfg.render_max_part : 1;
    view_at(out_w, out_h, part, w, h);
    while (part > 1 && !cfg.render_max_rows && (*w < 640 || *h < 480 || (*w == 640 && *h == 480)))
        view_at(out_w, out_h, --part, w, h);
    return part;
}

/* Site set_view_entry: every call of the game's set_view (0x425F78; width in EAX, height in
 * EDX). The single-view 640x480 race view becomes ours; anything else is left alone. Only the
 * race screens ask for 640x480 (menus are 320x200, split screen 640x240 or 640x238); not only
 * with the high-resolution flag set, as the race's set-up clears it for its first frame
 * (0x426014). Returns height << 16 | width. */
uint32_t __cdecl brr_view_size(uint32_t width, uint32_t height)
{
    static int logged_w, logged_h, split_logged_w, split_logged_h;
    int out_w = screen_w, out_h = screen_h, w, h;  /* races chosen for the screen's height */
    int split = SPLIT_SCREEN && (width & 0xFFFF) == 640 && ((height & 0xFFFF) == 240 || (height & 0xFFFF) == 238);
    if (brr_modern_window && window_w > 0 && window_h > 0) {  /* or the window's: cnc-ddraw only enlarges */
        out_w = window_w;
        out_h = window_h;
    }
    brr_proj_scale = 0;
    if (out_w <= 0 || (!split && ((width & 0xFFFF) != 640 || (height & 0xFFFF) != 480 || SPLIT_SCREEN)))
        return (height & 0xFFFF) << 16 | (width & 0xFFFF);
    race_view_size(out_w, out_h, &w, &h);
    if (w > race_max_w || h > race_max_h) {  /* the engine's buffers were made for this */
        w = race_max_w;
        h = race_max_h;
    }
    if (split) {
        /* split screen (view_split_on 0x426404 and WndProc ask for 640x240 at high resolution,
         * view_resize_split 0x426170 for 640x238): the single race's picture, cut in two across,
         * each view its full width and half its height, the bottom one straight after the top one
         * in the buffer (view_select_bottom 0x425DF0); the projection the single view's, as the
         * game's 640x240 views had 640x480's, so each shows as much across and less from top to
         * bottom (set_view puts the centre at 6/10 of the view's height) */
        split_w = w;
        split_h = h / 2;
        split_pic_h = h;
        if (brr_widescreen && w * 3 != h * 4)
            brr_proj_scale = h * 16 / 15;
        if (w != split_logged_w || h != split_logged_h) {
            split_logged_w = w;
            split_logged_h = h;
            brr_log("render: Max: split screen drawn as two %dx%d views in a %dx%d picture, instead of 640x%d each",
                    split_w, split_h, w, h, (int)(height & 0xFFFF));
        }
        return (uint32_t)split_h << 16 | (uint32_t)split_w;
    }
    race_w = w;
    race_h = h;
    /* widescreen: the scale of the 4:3 view as tall (width x 256 / 320 with width = height x 4 / 3),
     * so the picture shows as much from top to bottom as a 4:3 one, and more at the sides */
    if (brr_widescreen && w * 3 != h * 4)
        brr_proj_scale = h * 16 / 15;
    if (w != logged_w || h != logged_h) {
        logged_w = w;
        logged_h = h;
        brr_log("render: Max: races drawn at %dx%d instead of 640x480, for the %dx%d %s", w, h,
                out_w, out_h, out_w == screen_w && out_h == screen_h ? "screen" : "window");
    }
    return (uint32_t)h << 16 | (uint32_t)w;
}

/* Site landscape_width (landscape_setup 0x41CC80, through thunks.asm): the visible ground's
 * half-width at its far edge, less one, for the vision distance d: the game's 7d / 10 (q)
 * suits the 4:3 view; a widescreen view needs it wider by its shape against 4:3. The shape is
 * drawn into a 64x64 grid around the camera, so its far corners must stay within 31 cells
 * (d^2 + width^2 <= 961, as at the game's maximum of 25 with 4:3: KNOWLEDGE, draw distance);
 * where they wouldn't, the width stops there and the farthest corners go undrawn. */
int __cdecl brr_landscape_width(int q)
{
    static int logged_w, logged_d;
    int d = DETAIL_LEVEL, w, cap, pw, ph;
    if (race_w && VIEW_W == race_w && VIEW_H == race_h) {
        pw = race_w;
        ph = race_h;
    } else if (split_w && SPLIT_SCREEN && VIEW_W == split_w && VIEW_H == split_h) {
        pw = split_w;  /* a split view sees as far across as the whole picture would */
        ph = split_pic_h;
    } else {
        return q;
    }
    if (!brr_widescreen || pw * 3 <= ph * 4 || d < 1 || d > 30)
        return q;
    w = 7 * d * pw * 3 / (10 * ph * 4);
    for (cap = 0; d * d + (cap + 2) * (cap + 2) <= 961; cap++)  /* the largest width - 1 that fits */
        ;
    if (w > cap)
        w = cap;
    if (w < q)
        w = q;
    if (w != logged_w || d != logged_d) {
        static int logs;
        logged_w = w;
        logged_d = d;
        if (logs++ < 6)
            brr_log("landscape: widescreen: the visible ground %d cells either side at vision %d (4:3: %d)%s",
                    w + 1, d, q + 1, w == cap && 7 * d * pw * 3 / (10 * ph * 4) > cap
                    ? ", the most the 64x64 grid holds" : "");
    }
    return w;
}

/* ---- split screen (fix split_screen, the Modern renderer) ----
 * The game's two-player race draws two views one above the other in the view buffer and
 * presents them as one picture (present_split 0x426370). In 1996's Windows version, WndProc
 * set the views to 640x240 every frame and present_split's view_resize_split (0x426170) then
 * shrank them to 640x238, clearing their edges and presenting a second time: two presents a
 * frame, and the divider it clears (the display's middle row) two rows inside the bottom view.
 * Here the views keep the size set_view gave them (640x240, or at Max brr_view_size's), so
 * view_resize_split is skipped, and the divider is a black line between them. */

/* The split-screen picture now being drawn: its size, and each view's height (the bottom one
 * starts that many rows down). 0 when there's no split screen, or it isn't drawn as ours. */
int brr_split_picture(int *w, int *h, int *view_h)
{
    int pw, ph;
    if (!brr_renderer_active || !SPLIT_SCREEN || VIEW_W <= 0 || VIEW_H <= 0)
        return 0;
    if (split_w && VIEW_W == split_w && VIEW_H == split_h) {
        pw = split_w;
        ph = split_pic_h;
    } else if (VIEW_W == DISPLAY_W && VIEW_H * 2 == DISPLAY_H) {
        pw = DISPLAY_W;  /* the game's own views (Max off): 640x240 at high resolution */
        ph = DISPLAY_H;
    } else {
        return 0;
    }
    *w = pw;
    *h = ph;
    *view_h = VIEW_H;
    return 1;
}

/* Site split_resize (through thunks.asm): 1 to skip view_resize_split, whose resizing would
 * clear the views' edges and present a second time */
int __cdecl brr_split_resize_skip(void)
{
    int w, h, vh;
    return brr_split_picture(&w, &h, &vh);
}

/* Site split_divider (present_split's memset of the display's middle row, through thunks.asm):
 * a black line between the views, about as thick as 1996's one row at 480 rows, and any row
 * below the bottom view cleared; or, for views that aren't ours, the game's own row. */
void __cdecl brr_split_divider(uint8_t *at, uint32_t count)
{
    static int logged;
    int w, h, vh, d, top;
    uint8_t *buffer = VIEW_BUFFER;
    if (!buffer || !brr_split_picture(&w, &h, &vh)) {
        memset(at, 0, count);
        return;
    }
    d = (h + 240) / 480;
    if (d < 1)
        d = 1;
    top = vh - d / 2;
    memset(buffer + (size_t)top * (size_t)w, 0, (size_t)d * (size_t)w);
    if (h > 2 * vh)
        memset(buffer + (size_t)(2 * vh) * (size_t)w, 0, (size_t)(h - 2 * vh) * (size_t)w);
    if (!logged++)
        brr_log("render: split screen: two %dx%d views in a %dx%d picture, a %d-row black line between them; "
                "one present a frame (view_resize_split skipped)", w, vh, w, h, d);
}

/* ---- DirectDraw at the picture's own size ---- */

/* the game's dd_set_mode (0x42D044; EAX width, EDX height, BL 0: no window swap) is called as
 * GC_dd_set_mode (gamesyms.c) */

/* Site dd_setup_entry: the DirectDraw set-up's mode, given its windowed flag. Returns the
 * mode as height << 16 | width, or 0 to keep the game's (its own window: the original
 * renderer). The first set-up is for the menus' 320x200 (the first screen is a menu). */
uint32_t __cdecl brr_render_mode(uint32_t windowed)
{
    static int logged;
    if (!brr_renderer_active || (windowed & 0xFF)) {
        mode_w = mode_h = 0;
        return 0;
    }
    mode_w = want_w > 0 ? want_w : MENU_W;
    mode_h = want_h > 0 ? want_h : MENU_H;
    if (brr_widescreen)  /* the race's size, or the menus' of the screen's shape */
        widescreen_mode(want_w > 0 ? want_w : MENU_W, want_h > 0 ? want_h : MENU_H, &mode_w, &mode_h);
    if (logged++ < 12)
        brr_log("render: DirectDraw at %dx%d, the picture's own size%s (screen 0x%02X; the game's display %ldx%ld)",
                mode_w, mode_h, brr_modern_window ? ", in cnc-ddraw's window" : "",
                (unsigned)*(volatile uint16_t *)G_screen_current, (long)DISPLAY_W, (long)DISPLAY_H);
    return (uint32_t)mode_h << 16 | (uint32_t)mode_w;
}

/* Widescreen: the DirectDraw mode for a picture of w x h. Races: the race picture (and the
 * game's own pictures that fit in it, such as split screen's 640x480, in its middle; bigger
 * ones get a picture of the screen's shape as tall as theirs). Menus (320x200): with the
 * widescreen backgrounds (the director, 2026-12-01), the screen's (or the window's) own size, so
 * cnc-ddraw shows it as it is: the menu at its largest whole-number enlargement in the middle
 * (1280x1000 at 1080 rows, 40 rows above and below), its background widened across the whole
 * picture, top and bottom too, by widen_rows (pinned as before). Without them: as tall as that
 * enlargement (whatever the Resolution: below 600 rows there's no 4:3 whole-number shape for
 * them), at the screen's shape, so cnc-ddraw enlarges the whole picture to fill the screen's
 * height (1.08 times at 1080 rows, 1.125 at 900), the menu 4:3 in its middle with black bars at
 * the sides. The two are the same where the height is a multiple of 200. */
static void widescreen_mode(int w, int h, int *mode_w_out, int *mode_h_out)
{
    int k, mh, mw, out_w = wide_out_w, out_h = wide_out_h;
    if (out_h <= 0) {
        *mode_w_out = brr_view_max_w;
        *mode_h_out = brr_view_max_h;
        return;
    }
    if (out_w > RENDER_LIMIT_W)
        out_w = RENDER_LIMIT_W;
    if (out_h > RENDER_LIMIT_H)
        out_h = RENDER_LIMIT_H;
    if (w != MENU_W || h != MENU_H) {
        if (w <= race_max_w && h <= race_max_h) {
            *mode_w_out = race_max_w;
            *mode_h_out = race_max_h;
        } else {
            mw = ((h * wide_out_w + wide_out_h / 2) / wide_out_h) & ~1;
            *mode_w_out = mw > w ? mw : w;
            *mode_h_out = h;
        }
        return;
    }
    k = out_h / MENU_H;
    if (k < 1)
        k = 1;
    mh = cfg.widescreen_menus ? out_h : MENU_H * k;
    mw = ((mh * wide_out_w + wide_out_h / 2) / wide_out_h) & ~1;
    if (mw > out_w)
        mw = out_w;
    *mode_w_out = mw;
    *mode_h_out = mh;
}

/* Before a present: DirectDraw re-created at the picture's size when it has changed */
static void follow_picture_size(void)
{
    const uint8_t *pixels;
    int w, h, pitch;
    if (switching || !game_picture(&pixels, &w, &h, &pitch))
        return;
    if (brr_widescreen) {
        int ww, wh;
        widescreen_mode(w, h, &ww, &wh);
        if (ww == mode_w && wh == mode_h)
            return;
    } else if (w == mode_w && h == mode_h)
        return;
    switching = 1;
    want_w = w;
    want_h = h;
    mode_switches++;
    GC_dd_set_mode((int16_t)w, (int16_t)h, 0);  /* no swap between window and full screen */
    switching = 0;
}

/* Called on entry to the present (0x42CE78), before the game copies its frame. Returns 1
 * when it has presented the frame itself (full colour, full screen). */
/* ---- the display list's fill, for the clock log (KNOWLEDGE: the display list) ----
 * Read after each race frame is drawn (nothing resets them until the next view): the node pool
 * (objects, vehicles, effects: 999 nodes of 17 bytes from 0x5268D1, full at 0x52AB28) and the
 * landscape records (0xBD bytes from 0x4CA430; the walk stops at 0x523980, 1,936 records). */
#define NODE_NEXT    (*(volatile uint32_t *)G_display_node_next)
#define RECORD_NEXT  (*(volatile uint32_t *)G_display_list_next)
static uint32_t list_frames, list_full_frames, nodes_max, records_max, records_sum, nodes_sum;

/* the buffers in use: the game's, or ours (sites node_first and record_rewind, distance.c) */
static void list_buffers(uint32_t *node_base, uint32_t *node_count, uint32_t *record_base, uint32_t *record_count)
{
    int ours = brr_record_limit != ((uint32_t)G_display_records + 1936 * 0xBD);
    *node_base = ours ? (uint32_t)brr_nodes : ((uint32_t)G_display_nodes);
    *node_count = ours ? BRR_NODES : 999;
    *record_base = ours ? (uint32_t)brr_records : ((uint32_t)G_display_records);
    *record_count = ours ? BRR_RECORDS - 64 : 1936;
}

static void display_list_sample(void)
{
    uint32_t nodes, records, node_base, node_count, record_base, record_count;
    list_buffers(&node_base, &node_count, &record_base, &record_count);
    if (*(volatile uint16_t *)G_screen_current != 0x80 || NODE_NEXT < node_base || RECORD_NEXT < record_base)
        return;
    nodes = (NODE_NEXT - node_base) / 17;
    records = (RECORD_NEXT - record_base) / 0xBD;
    list_frames++;
    nodes_sum += nodes;
    records_sum += records;
    if (nodes > nodes_max) nodes_max = nodes;
    if (records > records_max) records_max = records;
    if (nodes + 1 >= node_count || records >= record_count)
        list_full_frames++;
}

/* thunks.asm counts what the game's 32-bit maths would have got wrong (precise_3d) */
uint32_t brr_count_project, brr_count_backface, brr_count_clip, brr_count_unlit;

/* ---- level of detail by the picture's size (sites lod_select, lod_compare) ----
 * object_draw (0x4410C0) picks each model's level of detail from its depth: the first entry of
 * the model's table whose depth is at least the object's, and nothing at all beyond the last.
 * The depths suit the game's 640-wide picture; at today's sizes an object at the same depth is
 * drawn several times bigger, so the switch to a coarser model (a fence's thickness, a barrier's
 * detail) shows, and objects vanish nearer than they look. [display] object_detail: highest (the
 * default since 2026-11-16, the director) always the most detailed; matched picks by the depth the
 * object would have at 640 wide (its depth x 512 / the scale); original as the game. */
int32_t brr_lod_depth;

static void lod_log(const int32_t *table)
{
    static const int32_t *seen[96];
    static int count;
    char text[200];
    int i, n = 0;
    for (i = 0; i < count; i++)
        if (seen[i] == table)
            return;
    if (count == 96)
        return;
    seen[count++] = table;
    for (i = 0; i < 6 && table[2 * i] != -1; i++)
        n += wsprintfA(text + n, " %ld", (long)(table[2 * i] >> 16) * 10 / 512);
    text[n] = 0;
    brr_log("lod: model table %08lX, %d levels, up to depths (tenths of a square):%s%s", (unsigned long)table,
            i, text, table[2 * i] == -1 ? ", then not drawn" : ", ...");
}

/* A depth (in any units) as the level-of-detail choices see it: the depth the object would
 * have in the game's 640-wide picture, divided by [display] detail_distance (matched), 0
 * (highest: the nearest of everything), or itself. Also for the ground fitting (site
 * fit_depth) and the models' own distance tests (site if_distance_depth, through
 * brr_lod_depth), so all three agree. Matched never goes past the game's usual last version
 * (39 squares): a model whose last version reaches it is drawn with that version on to the
 * draw distance, as with highest, where the game stopped drawing it; a model that ends
 * nearer (a detail drawn only close by) still stops where its last version ends. */
#define LAST_VERSION 0x4E200000L  /* 20,000 units (39 squares), 16.16: the last version of 407 of 476 single-version models */
int32_t __cdecl brr_lod_scale(int32_t depth)
{
    int32_t scale = *(volatile int32_t *)G_proj_scale_x;
    int64_t matched;
    if (cfg.object_detail == 2)
        return depth < 0 ? depth : 0;
    if (cfg.object_detail != 1)
        return depth;
    matched = (int64_t)depth * 512 * 1000 / ((int64_t)(scale > 512 ? scale : 512)
                                             * (cfg.detail_distance_milli > 0 ? cfg.detail_distance_milli : 1000));
    return matched > LAST_VERSION ? LAST_VERSION : (int32_t)matched;
}

/* The drivers' heads (HEADnn.3DW in TEAMS.TEA) have a close-up version the game draws only within
 * 80 units (0.156 squares) of the camera, so never in a race; the next smallest band of any model
 * is a wheel's 0.78 squares. Team 4's (HEAD41) has a mouth drawn textured with no texture of its
 * own (the only such version in the game's 130 models with versions), so it takes whatever
 * texture was last used, and when that was a flat polygon's colour the engine reads the colour
 * as an address: the attract demo's crash (2026-11-23). Matched and highest don't pick a version
 * ending this near unless the game itself would. */
#define CLOSE_UP_VERSION (128L << 16)  /* a quarter of a square, 16.16 */
uint32_t brr_close_ups_skipped;

/* [debug] lod_census=1 (tests; the performance study): for every object drawn, the version each
 * rule would take and its corners (vertices), counted per rule and per model, logged with the clock
 * log's report, so one run tells what each rule would draw. The rules: highest; original (nothing past
 * the last version); matched (the depth x 512 / the scale); matched times 1.5, 2, 3 and 4 (the
 * switches that much further out); and original, matched and matched x2 with the last version kept
 * to the draw distance instead of nothing. */
#define CENSUS_RULES 10
#define CENSUS_MODELS 1024
#define CENSUS_KEEP 0x100  /* the last version kept past its limit */
static const int census_rule[CENSUS_RULES] = {   /* the matched depth divided by this (tenths); 0 highest; 1 original */
    0, 1, 10, 15, 20, 30, 40, 1 | CENSUS_KEEP, 10 | CENSUS_KEEP, 20 | CENSUS_KEEP};
static const char *const census_names[CENSUS_RULES] = {
    "highest", "original", "matched", "matched x1.5", "matched x2", "matched x3", "matched x4",
    "original, kept", "matched, kept", "matched x2, kept"};
static struct census_model { const int32_t *table; uint32_t draws, far_draws; uint64_t corners[CENSUS_RULES]; }
    census_models[CENSUS_MODELS];
static int census_count;
static uint64_t census_objects[CENSUS_RULES], census_corners[CENSUS_RULES];
static uint32_t census_bands[6];  /* objects by depth: < 5, 10, 20, 39, 60 squares, beyond */
static uint32_t census_frames;
static int32_t census_last_tick = -1;

static int32_t census_vertices(const int32_t *table, int k)
{
    const int32_t *block = (const int32_t *)((const uint8_t *)(table + 2 * k) + table[2 * k + 1]);
    return block[0];
}

static void census_add(const int32_t *table, int32_t depth)
{
    int32_t scale = *(volatile int32_t *)G_proj_scale_x;
    struct census_model *m = NULL;
    int r, i, versions;
    double squares = depth / 65536.0 / 512.0;
    if (*GAME_TICK_COUNT != census_last_tick) {
        census_last_tick = *GAME_TICK_COUNT;
        census_frames++;
    }
    for (versions = 0; versions < 16 && table[2 * versions] != -1; versions++)
        ;
    if (!versions)
        return;
    for (i = 0; i < census_count; i++)
        if (census_models[i].table == table) {
            m = &census_models[i];
            break;
        }
    if (!m && census_count < CENSUS_MODELS) {
        m = &census_models[census_count++];
        m->table = table;
    }
    census_bands[squares < 5 ? 0 : squares < 10 ? 1 : squares < 20 ? 2 : squares < 39 ? 3 : squares < 60 ? 4 : 5]++;
    if (m) {
        m->draws++;
        if (squares >= 39)
            m->far_draws++;
    }
    for (r = 0; r < CENSUS_RULES; r++) {
        int rule = census_rule[r] & 0xFF, keep = (census_rule[r] & CENSUS_KEEP) != 0;
        int32_t d;
        int k = -1;
        if (rule == 0)
            d = depth < 0 ? depth : 0;
        else if (rule == 1)  /* original */
            d = depth;
        else {
            int64_t scaled = scale > 512 ? (int64_t)depth * 512 / scale : depth;
            d = (int32_t)(scaled * 10 / rule);
        }
        if (d < 0)
            k = 0;
        else
            for (i = 0; i < versions; i++)
                if (table[2 * i] >= d) {
                    k = i;
                    break;
                }
        if (k < 0 && keep)
            k = versions - 1;
        if (k < 0)
            continue;
        census_objects[r]++;
        census_corners[r] += (uint32_t)census_vertices(table, k);
        if (m)
            m->corners[r] += (uint32_t)census_vertices(table, k);
    }
}

void brr_lod_census_report(void)
{
    char text[900];
    int r, n = 0, i, shown;
    if (!cfg.debug_lod_census || !census_frames)
        return;
    for (r = 0; r < CENSUS_RULES; r++)
        n += wsprintfA(text + n, "%s%s %lu objects, %lu corners", r ? "; " : "", census_names[r],
                       (unsigned long)(census_objects[r] / census_frames), (unsigned long)(census_corners[r] / census_frames));
    brr_log("lod census: %lu frames, a frame: %s", (unsigned long)census_frames, text);
    brr_log("lod census: objects drawn by depth (squares), a frame: under 5 %lu, 5-10 %lu, 10-20 %lu, 20-39 %lu, "
            "39-60 %lu, beyond %lu", (unsigned long)(census_bands[0] / census_frames),
            (unsigned long)(census_bands[1] / census_frames), (unsigned long)(census_bands[2] / census_frames),
            (unsigned long)(census_bands[3] / census_frames), (unsigned long)(census_bands[4] / census_frames),
            (unsigned long)(census_bands[5] / census_frames));
    for (shown = 0; shown < 40; shown++) {   /* the models with the most corners under highest */
        int best = -1;
        for (i = 0; i < census_count; i++)
            if (census_models[i].draws && (best < 0 || census_models[i].corners[0] > census_models[best].corners[0]))
                best = i;
        if (best < 0)
            break;
        {
            struct census_model *m = &census_models[best];
            const uint8_t *model = (const uint8_t *)m->table - 0x20;
            int versions;
            for (versions = 0; versions < 16 && m->table[2 * versions] != -1; versions++)
                ;
            n = 0;
            for (r = 0; r < CENSUS_RULES; r++)
                n += wsprintfA(text + n, " %lu", (unsigned long)(m->corners[r] / census_frames));
            brr_log("lod census: %-12s %d version(s), %lu drawn a frame (%lu beyond 39 squares), corners a frame by rule:%s",
                    brr_model_name(model), versions, (unsigned long)(m->draws / census_frames),
                    (unsigned long)(m->far_draws / census_frames), text);
            m->draws = 0;  /* shown */
        }
    }
    for (i = 0; i < census_count; i++)
        memset(&census_models[i], 0, sizeof census_models[i]);
    census_count = 0;
    for (r = 0; r < CENSUS_RULES; r++)
        census_objects[r] = census_corners[r] = 0;
    for (i = 0; i < 6; i++)
        census_bands[i] = 0;
    census_frames = 0;
}

void __cdecl brr_lod_select(const int32_t *table)
{
    int32_t depth = *(volatile int32_t *)(G_object_view_pos + 0x8);
    if (cfg.debug_lod_log)
        lod_log(table);
    if (cfg.debug_lod_census)
        census_add(table, depth);
    brr_lod_depth = brr_lod_scale(depth);
    if (table[0] != -1 && table[0] < CLOSE_UP_VERSION && table[2] != -1 && depth > table[0]
        && brr_lod_depth <= table[0] && !cfg.debug_close_ups) {
        brr_lod_depth = table[0] + 1;  /* past the close-up: the next version, as the game */
        brr_close_ups_skipped++;
    }
}

/* The name the model cache (the .3DW cache, 0x542A90: a byte count at +4 and a list at +8 of
 * entries of (their size, the data, the name)) keeps for a model's data, or "?" (crash reports) */
const char *brr_model_name(const void *model)
{
    const uint8_t *entry = *(const uint8_t *const *)(G_model_cache + 0x8);
    int32_t left = *(const int32_t *)(G_model_cache + 0x4);
    while (entry && left > 0) {
        uint32_t size = *(const uint32_t *)entry;
        if (*(const void *const *)(entry + 4) == model)
            return (const char *)(entry + 8);
        if (size < 12)
            break;
        left -= (int32_t)size;
        entry += size;
    }
    return "?";
}

/* Site shading_threshold: the distance in squares inside which display_list_draw lights objects
 * smoothly (vertex normals), flat (face normals) beyond: the game's clamp(vision - 9, 3, 8), or
 * every object smooth, or every object flat ([display] object_shading). */
int __cdecl brr_shading_threshold(void)
{
    int d = DETAIL_LEVEL - 9;
    if (cfg.object_shading == 1)
        return 4096;
    if (cfg.object_shading == 2)
        return -4096;
    return d < 3 ? 3 : d > 8 ? 8 : d;
}

void brr_display_list_report(void)
{
    if (brr_count_project || brr_count_backface || brr_count_clip)
        brr_log("precise 3D: the game's 32-bit maths would have got %lu projected corners, %lu faces' facing and "
                "%lu screen-edge clips wrong", (unsigned long)brr_count_project, (unsigned long)brr_count_backface,
                (unsigned long)brr_count_clip);
    if (brr_horizon_frames)
        brr_log("horizon culling: %lu of %lu ground squares and %lu of %lu objects skipped (painted over by nearer "
                "ground); the pass took %ld us a frame, drawing the list %ld us", (unsigned long)brr_horizon_records_culled,
                (unsigned long)brr_horizon_records, (unsigned long)brr_horizon_objects_culled,
                (unsigned long)brr_horizon_objects,
                (long)(brr_horizon_time * 1000000 / brr_qpc_freq() / brr_horizon_frames),
                (long)(brr_horizon_draw_time * 1000000 / brr_qpc_freq() / brr_horizon_frames));
    brr_horizon_records = brr_horizon_records_culled = brr_horizon_objects = brr_horizon_objects_culled = 0;
    brr_horizon_time = brr_horizon_frames = brr_horizon_draw_time = 0;
    if (brr_count_persp)
        brr_log("ground perspective: %lu ground polygons set up with the precise perspective",
                (unsigned long)brr_count_persp);
    brr_count_persp = 0;
    if (brr_count_persp_objects)
        brr_log("object perspective: %lu object polygons set up with the precise perspective; %lu with the "
                "scale held down so the spans' texture index can't wrap (%lu of them would have wrapped)",
                (unsigned long)brr_count_persp_objects, (unsigned long)brr_count_persp_held,
                (unsigned long)brr_count_persp_wrapped);
    brr_count_persp_objects = brr_count_persp_held = brr_count_persp_wrapped = 0;
    if (brr_edge_squares)
        brr_log("draw distance: %lu squares at the screen's sides nearer than 8 squares filled in (the near "
                "area's 4:3 shape left them out)", (unsigned long)brr_edge_squares);
    brr_edge_squares = 0;
    brr_far_report();
    brr_fog_report();
    brr_shadow_report();
    brr_flat_report();
    brr_near_clip_report();
    if (brr_count_unlit)
        brr_log("object lighting: %lu times the game would have left far objects unlit after an effect",
                (unsigned long)brr_count_unlit);
    if (brr_close_ups_skipped)
        brr_log("object detail: %lu times a model's close-up version (the drivers' heads) left to the game's own "
                "choice", (unsigned long)brr_close_ups_skipped);
    brr_close_ups_skipped = 0;
    brr_lod_census_report();
    brr_count_project = brr_count_backface = brr_count_clip = brr_count_unlit = 0;
    if (list_frames) {
        uint32_t node_base, node_count, record_base, record_count;
        list_buffers(&node_base, &node_count, &record_base, &record_count);
        brr_log("display list: %lu race frames: object nodes %lu on average, %lu at most (of %lu), landscape "
                "records %lu on average, %lu at most (of %lu); a buffer full in %lu frames",
                (unsigned long)list_frames, (unsigned long)(nodes_sum / list_frames), (unsigned long)nodes_max,
                (unsigned long)node_count, (unsigned long)(records_sum / list_frames), (unsigned long)records_max,
                (unsigned long)record_count, (unsigned long)list_full_frames);
    }
    list_frames = list_full_frames = nodes_max = records_max = records_sum = nodes_sum = 0;
}

/* ---- the mouse camera at a race's start ----
 * race_draw (0x414DBC) swings the follow camera by the mouse's movement since the last race
 * frame: the display position (0x44BBEC/EE) less the last one (0x44BF3A/3C). On a race's first
 * frame the last one is the menus' mapped position, and when DirectDraw changes size (the menus'
 * picture to the race's) cnc-ddraw rescales the pointer, so the first differences can be
 * hundreds of pixels: a violent twitch (the director, 2026-11-16, a laptop's touchpad). So for
 * a second from a race's first frame and from each change of size, the last position is kept
 * equal to the current one. cnc-ddraw gives the new size's coordinates only from the pointer's
 * next movement, which can come long after that second: so from each change of size, the
 * pointer's first change of position is taken as the new coordinates, not as a movement (the
 * director's playtest, 2026-11-27: the twitch back; under Wine, -788,-405 two seconds into a
 * race, the pointer's first movement since the menus' 1778x1000 became the race's 960x540).
 * Called before each race (and playback) draw (interp.c), and before each tick by the movement
 * gathered per camera tick (camera.c, [camera] mouse_per_tick), which since 2026-11-26 is what
 * the camera ticks read. */
#define MOUSE_LAST_X (*(volatile int16_t *)G_menu_mouse_x)
#define MOUSE_LAST_Y (*(volatile int16_t *)G_menu_mouse_y)
static int64_t settle_last_draw, settle_until;
static int settle_switches = -1, resync_pending, settle_logged, resync_logged;
static int16_t resync_x, resync_y;

static int mouse_hold(int64_t now)
{
    int64_t freq = brr_qpc_freq();
    int held;
    if (mode_switches != settle_switches) {
        settle_switches = mode_switches;
        settle_until = now + freq;
        resync_pending = 1;
        resync_x = MOUSE_X;
        resync_y = MOUSE_Y;
    }
    held = now < settle_until || now - settle_last_draw > freq / 4;  /* or before a race's first draw */
    if (resync_pending && (MOUSE_X != resync_x || MOUSE_Y != resync_y)) {
        if (resync_logged++ < 4)
            brr_log("mouse: the pointer's first change since the picture's size changed (%d,%d to %d,%d) taken as "
                    "cnc-ddraw's new coordinates, not a movement", resync_x, resync_y, MOUSE_X, MOUSE_Y);
        resync_pending = 0;
        held = 1;
    }
    if (held) {
        MOUSE_LAST_X = MOUSE_X;
        MOUSE_LAST_Y = MOUSE_Y;
        brr_mouse_gather_hold();
    }
    return held;
}

/* before each tick that gathers the camera's mouse movement: 1 if it's held at 0 now */
int brr_mouse_held(void)
{
    return mouse_hold(brr_qpc());
}

void brr_mouse_settle(void)
{
    int64_t now = brr_qpc();
    if (now - settle_last_draw > brr_qpc_freq() / 4) {
        settle_until = now + brr_qpc_freq();
        if (settle_logged++ < 4)
            brr_log("mouse: the race's first second (or a picture size change): the mouse camera's movement held at 0");
    }
    settle_last_draw = now;
    mouse_hold(now);
}

static int64_t present_mark;  /* for the clock log's presenting time */
extern int64_t brr_prof_present;

static int handed_over(int result)
{
    brr_frames_handover();  /* the game's own Flip (or the window's blit) follows */
    return result;
}

int __cdecl brr_render_before_present(void)
{
    present_mark = brr_qpc();
    brr_frames_present_begin();
    brr_light_frame_end();  /* the game's own shade table and light for what's drawn next (light.c) */
    display_list_sample();
    brr_shade_census_report();
    brr_debug_every_frame();
    if (!brr_renderer_active || *GAME_WINDOWED || !mode_w || switching)
        return handed_over(0);  /* the game's own window: display.c */
    follow_picture_size();
    if (!DD_READY || !mode_w)
        return handed_over(0);
    /* always full colour since 2026-11-27 (the director: no 256 colours in the Modern renderer) */
    return handed_over(present_full_colour());
}

void __cdecl brr_render_after_present(void)
{
    static int64_t waited;
    brr_prof_present += brr_qpc() - present_mark - (brr_paced_waited - waited);  /* not pace=present's wait */
    waited = brr_paced_waited;
    brr_frames_present_end();
}

/* The menu pointer's pixels around the mouse (menu_hotspot_draw 0x427C7C draws ALWAYS.SPR's
 * frame 0x44BF47 at x - 4, y - 4; frames 0 to the count at 0x44BF46, pointer_anim), over every
 * frame: x0..x1, y0..y1, inclusive. 0 if the sprites aren't loaded. */
#define ALWAYS_SPRITES (*(const uint8_t *volatile *)G_always_sprites)
#define POINTER_FRAMES (*(volatile uint8_t *)(G_pointer_anim + 0x6))

static int pointer_extent(int *x0, int *y0, int *x1, int *y1)
{
    static const uint8_t *bank_seen;
    static int ok, ex0, ey0, ex1, ey1;
    const uint8_t *bank = ALWAYS_SPRITES;
    int frames = POINTER_FRAMES, f, x, y;
    if (!bank)
        return 0;
    if (bank != bank_seen) {
        bank_seen = bank;
        ex0 = ey0 = 1000;
        ex1 = ey1 = -1000;
        if (frames < 1 || frames > 32)
            frames = 1;
        for (f = 0; f < frames; f++) {
            const uint8_t *s = bank + *(const int32_t *)(bank + f * 4 + 2);
            int w = *(const int16_t *)s, h = *(const int16_t *)(s + 2);
            if (w <= 0 || h <= 0 || w > 64 || h > 64)
                continue;
            for (y = 0; y < h; y++)
                for (x = 0; x < w; x++)
                    if (s[8 + y * w + x]) {
                        if (x - 4 < ex0) ex0 = x - 4;
                        if (x - 4 > ex1) ex1 = x - 4;
                        if (y - 4 < ey0) ey0 = y - 4;
                        if (y - 4 > ey1) ey1 = y - 4;
                    }
        }
        ok = ex1 >= ex0 && ey1 >= ey0;
        if (ok)
            brr_log("menu: the pointer's pixels reach %d,%d to %d,%d from the mouse (%d frames)", ex0, ey0, ex1, ey1,
                    frames);
    }
    *x0 = ex0;
    *y0 = ey0;
    *x1 = ex1;
    *y1 = ey1;
    return ok;
}

/* Site menu_mouse (in 0x4274FC, only when the race view isn't set): the menu's mouse
 * position from the pointer's position in the final picture, the inverse of the layout
 * above (the original mapped only at 640x480, to its doubled picture: x / 2, (y - 40) / 2).
 * With the Original renderer (the site is there for the joystick menu navigation) the
 * original's own mapping, exactly. Then the navigation (menunav.c) has its say: while the
 * joystick has the menus, the pointer is at the selection and button 1 is the left button.
 * Returns x | y << 16. */
#define BUTTONS_NOW (*(volatile int16_t *)G_mouse_buttons_now)  /* mouse_buttons_now, just read from 0x4988B0 */
uint32_t __cdecl brr_menu_mouse(void)
{
    static int last_x = -32768, last_y;
    int x = MOUSE_X, y = MOUSE_Y, moved;
    short menu_x, menu_y, buttons = BUTTONS_NOW;
    if (!brr_renderer_active) {
        if (DISPLAY_W == 640 && DISPLAY_H == 480) {
            x = (int16_t)x >> 1;
            if (y < 40) y = 40;
            if (y > 440) y = 440;
            y = (int16_t)(y - 40) >> 1;
        }
    } else {
        if (final_w > 0 && final_h > 0) {
            struct layout l;
            fit(MENU_W, MENU_H, final_w, final_h, &l);
            x = x >= l.x ? col_of(&l, MENU_W, x - l.x) : -1;
            y = y >= l.y ? (y - l.y) / l.sy : -1;
        }
        if (x < 0) x = 0;
        if (x > MENU_W - 1) x = MENU_W - 1;
        if (y < 0) y = 0;
        if (y > MENU_H - 1) y = MENU_H - 1;
        /* with the widescreen backgrounds, the menu's left and right edges are no longer the
         * picture's: the pointer stops where it would start to be cut off (the director,
         * 2026-11-16). The menu is as tall as the picture, so its top and bottom are the screen's
         * edges, as in 1996 (and stopping 23 rows short would leave bottom buttons out of reach). */
        if (brr_widescreen && cfg.widescreen_menus) {
            int x0, y0, x1, y1;
            if (pointer_extent(&x0, &y0, &x1, &y1)) {
                if (x < -x0) x = -x0;
                if (x > MENU_W - 1 - x1) x = MENU_W - 1 - x1;
            }
        }
    }
    if (cfg.debug_log_mouse) {  /* each new position (the same one is asked for every tick) */
        static int logged, last_logged_x = -1, last_logged_y = -1;
        if ((MOUSE_X != last_logged_x || MOUSE_Y != last_logged_y) && logged++ < 40)
            brr_log("mouse: pointer %d,%d in the %dx%d picture -> menu %d,%d", MOUSE_X, MOUSE_Y, final_w, final_h, x, y);
        last_logged_x = MOUSE_X;
        last_logged_y = MOUSE_Y;
    }
    moved = last_x != -32768 && (MOUSE_X != last_x || MOUSE_Y != last_y);
    last_x = MOUSE_X;
    last_y = MOUSE_Y;
    menu_x = (short)x;
    menu_y = (short)y;
    nav_mouse(moved, buttons, &menu_x, &menu_y, &buttons);
    BUTTONS_NOW = buttons;
    return (uint32_t)(uint16_t)menu_x | (uint32_t)(uint16_t)menu_y << 16;
}
