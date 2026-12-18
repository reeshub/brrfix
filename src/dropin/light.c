/* Sun lighting: one light for the ground and every object ([display] sun_lighting; the Modern
 * renderer; the director, 2026-12-17: "a universal lighting system to light all in-game objects
 * consistently", the contrast a setting). docs/LIGHTING.md is the plan; this is its stage 1.
 *
 * The engine lights a face or a corner in light_level (0x4468E0): the model's normal (16-bit,
 * length 512) turned by the object's matrix (object_world_matrix 0x542B90, 15-bit fractions),
 * then each light's handler from light_type_handlers (0x54A344) by the light's type, which adds
 * to light_sum (0x54A32C); the sum, capped at 255, is a row of the shade table (shade_table
 * 0x54A35C, DEFAULT.CG + 0x200), whose entry for the polygon's colour (or texel) is drawn. The
 * sun, the only light, is type 0x11, light_add_directional (0x4469C0): the level is I x cos,
 * I the intensity (0x54A364), with no light from the sky, so a face turned from the sun drops to
 * its colour's darkest shade, while the ground's lighting (fog.c) keeps 45% from the sky. A
 * model's normals point into its surfaces (the cockpits and tunnels, seen from inside, the other
 * way: work/logs/lighting/normals.py), so a face is lit when it faces the way the light comes
 * from, as the ground's sun reads it (fog.c).
 *
 * With sun lighting, in a race's views:
 *  - site light_sun (the handler table's entry for the sun) -> brr_hook_light_sun (thunks.asm):
 *    the level is B x 128 (x I / 255: the game's darkening with distance, which the fog moves out
 *    of the way), B the ground's own light model,
 *        B = (a + (1 - a) x cos x v) / (a + (1 - a) x sin e),
 *    a the fill light (Strong 0.20, Medium 0.30, Soft 0.45: the ground takes the same), cos as the
 *    engine works it out, v the share of the sun the hills leave at the object's position (fog.c's
 *    map, with hill shadows) and e the sun's elevation. A horizontal face in full sun has B = 1,
 *    as the ground has. B is at least the default sun's turned-away share (brr_light_least), for
 *    the ground too, so each setting's darkest shade is the same on every course.
 *  - the course's shade table: for each colour c of a shade ramp and each level L, the shade of
 *    c's ramp whose brightness (luma, in the level's palette) is nearest (L / 128) x Y1(c), Y1(c)
 *    the brightness 1996 gives c on a horizontal face in this sun (its shade at level 255 x sin e,
 *    between two entries; in a sun higher than the default's, the default's look in the shade:
 *    build_ramp); beyond the ramp's ends, the end. The hand-shaded runs (RUNS) are lit as ramps where the palette makes them one, Y1(c)
 *    their painted brightness. Other colours stay as they are. Each race view points
 *    shade_table at it, and the frame's present puts the game's own back (brr_light_frame_end),
 *    so the menus, their models and the globe keep theirs. Smooth shading's corner fractions
 *    follow the table (shade.c checksums it at each view's start, after this).
 * The menus' models (2026-12-18, the director: "Apply the new lighting to models in menus as well
 * if possible - ie the character and vehicle select models and the post-race vehicles";
 * [display] menu_lighting=1): before each model a menu draws (menu3d.c's brr_menu3d_prepare, the
 * car and character screens, the results, the logo screen's jeep), a table of the same kind for
 * the palette on the screen (the DirectDraw palette's entries: each menu picture has its own), and
 * the same light model, as if the menus' sun (pitch 0x800, 11.25 degrees, from 45: objects.md)
 * were a default course's, 22.5 degrees up: faces towards it bright, faces away at the fill light.
 * No shadows. A screen's first models are drawn before it fades in, its palette still black: then
 * the last table made, or 1996's light if none has been. The globe keeps its own (GLOBE.CG isn't
 * laid out as DEFAULT.CG).
 *
 * [debug] light_check=2 (with ground lighting's own: the ground grey by its light) makes the
 * objects grey by theirs too: the course table's level L is palette index L, and the picture's
 * palette a grey ramp (render.c), so a wall and a slope facing the same way can be compared.
 * light_check=5 logs the checks of LIGHTING.md's stage 0: the engine's sun against the ground's,
 * and the objects' positions against the ground under them. [debug] light_fill overrides the
 * fill light (0.001 to 1, in thousandths). */

#include "brrfix.h"
#include "fixes.h"
#include <math.h>
#include <string.h>

#define SHADE_TABLE     (*(const uint8_t *volatile *)G_shade_table)
#define LIGHT_INTENSITY (*(volatile int32_t *)G_light_intensity)
#define LEVEL_PALETTE   ((const volatile uint8_t *)G_level_palette)   /* 768 bytes, 0-63 */
#define LAND_HEIGHTS    ((const volatile uint8_t *)G_land_heights)    /* 256 x 256, z x 256 + x */
#define SPLIT_SCREEN    (*(volatile int32_t *)G_view_split)
#define VIEW_TARGET     (*(volatile int16_t *)G_view_target)
#define SUN_PITCH       (*(volatile int16_t *)(G_light_record + 0x0C))
#define SUN_YAW         (*(volatile int16_t *)(G_light_record + 0x0E))

int brr_light_active;            /* sun lighting is on (features.c, FIX_sun_light) */
volatile uint32_t brr_light_on;  /* this view's sun is ours (thunks.asm) */
int brr_light_grey;              /* [debug] light_check=2: the picture's palette a grey ramp (render.c) */

static uint8_t course[65536];       /* the course's shade table, the .CG layout: [level x 256 + colour] */
static const uint8_t *game_table;   /* the game's own while ours is in */
static uint32_t course_key = 0xFFFFFFFFu;
static int course_ok;               /* the table is built and the game's ramps are DEFAULT.CG's */
static double fill;                 /* a */
static double k_fill, k_sun;        /* level = (k_fill + k_sun x dot x v) x I */
static double k_least;              /* ... but at least k_least x I: the default sun's shade */
uint32_t brr_light_markings;        /* faces of markings lit as the ground (shadow.c's log) */
static int runs_lit;                /* how many of RUNS this palette lights (for the log) */
static uint8_t menu_table[65536];   /* the menus' models' table, for the palette on the screen */
static const uint8_t *menu_game_table;  /* the game's own while it's in */
static uint32_t menu_key = 0xFFFFFFFFu;
static int menu_built;              /* menu_table holds a table */
static int menu_on;                 /* the model being drawn takes the menus' light (brr_light_sun) */
static double mk_fill, mk_sun, mk_least;  /* the menus' light model, as k_fill, k_sun and k_least */
static uint32_t menu_tables, menu_models;
static int shadows;                 /* v from the hill shadows */

/* DEFAULT.CG's shade ramps, brightest first (formats/graphics.md, "Shade tables: .CG"): the
 * course table is made only for a table laid out like this (not GLOBE.CG's) */
static const uint8_t RAMPS[14][2] = {
    {20, 31}, {32, 46}, {50, 62}, {66, 78}, {82, 94}, {98, 110}, {114, 126},
    {130, 142}, {144, 158}, {160, 174}, {176, 190}, {192, 206}, {208, 222}, {224, 238}};

/* Runs of colours outside the ramps that the artists shaded by hand, face by face (browns and
 * oranges: LIGHTING.md 3.3), which 1996 never lights: lit as ramps too where the level's
 * palette makes them one (brightest first, each no brighter than the one before, the last at
 * most 85% of the first's brightness). 10-15 are in every level's palette checked; 240-245 are
 * on some (Kenya's, the Arctic's) and a run of hues of one brightness on others (Italy's), left
 * unlit there. */
static const uint8_t RUNS[2][2] = {{10, 15}, {240, 245}};

/* The default sun's elevation, 22.5 degrees (25 of the 26 courses): its sine */
#define SINE_DEFAULT 0.38268343236509

/* stage 0's checks ([debug] light_check=5) */
static uint32_t check_calls, check_near, check_mid, check_far, check_shaded;
static uint32_t check_flat[2], check_flat_lit[2], check_lit, check_all;  /* faces near horizontal: [0] normal up, [1] down */
static int check_logged, check_sun_logged;

static int32_t round_int(double v)
{
    union { double d; int32_t i[2]; } u;
    u.d = v + 6755399441055744.0;
    return u.i[0];
}

int brr_light_wanted(void)
{
    return cfg.sun_lighting != 0 && brr_renderer_active;
}

/* The fill light a for a setting (fog.c's ground takes it whether or not objects are lit) */
static double fill_of(int setting)
{
    if (cfg.debug_light_fill > 0)
        return cfg.debug_light_fill > 1000 ? 1.0 : cfg.debug_light_fill / 1000.0;
    switch (setting) {
    case 1: return 0.20;   /* Strong: as a typical 1996 colour's darkest shade */
    case 2: return 0.30;   /* Medium */
    default: return 0.45;  /* Soft, and the ground's lighting with objects as in 1996 */
    }
}

void brr_light_setup(void)
{
    brr_light_active = brr_fix_on(FIX_sun_light) == 1;
    fill = fill_of(brr_light_active ? cfg.sun_lighting : 0);
    brr_ground_fill = fill;
    shadows = brr_light_active && cfg.ground_shadows;
    brr_shadow_active = shadows && (cfg.scenery_shadows || cfg.vehicle_shadows) && cfg.ground_lighting
                        && brr_fix_on(FIX_fog) == 1;
    brr_light_grey = brr_light_active && cfg.debug_light_check == 2;
    {
        double den = fill + (1 - fill) * SINE_DEFAULT;
        mk_fill = fill / den * 128.0 / 255.0;
        mk_sun = (1 - fill) / den * 128.0 / (131072.0 * 255.0);
        mk_least = fill / den * 128.0 / 255.0;
    }
    if (brr_light_active)
        brr_log("light: sun lighting, one light for the ground and every object: fill light %.2f%s%s%s", fill,
                shadows ? ", objects in the hills' shadows darkened" : "",
                !brr_shadow_active ? ""
                : cfg.scenery_shadows && cfg.vehicle_shadows ? "; the scenery's and the vehicles' shadows on the ground and every object (shadow.c)"
                : cfg.scenery_shadows ? "; the scenery's shadows on the ground and every object (shadow.c)"
                : "; the vehicles' shadows on the ground and every object (shadow.c)",
                brr_light_grey ? "; [debug] light_check=2: objects grey by their light" : "");
}

/* The least light a face or the ground gets, against a horizontal face in full sun: the default
 * sun's turned-away share, a / (a + (1 - a) x sin 22.5 degrees), so that each contrast setting's
 * darkest shade is the same on every course (CITY1's higher sun would make it darker: 0.21 with
 * Strong against 0.40); 0 without sun lighting (fog.c's ground as before) */
double brr_light_least(void)
{
    return brr_light_active ? fill / (fill + (1 - fill) * SINE_DEFAULT) : 0;
}

/* luma of palette entry i, 0-63 */
static double luma(int i)
{
    return 0.299 * LEVEL_PALETTE[3 * i] + 0.587 * LEVEL_PALETTE[3 * i + 1] + 0.114 * LEVEL_PALETTE[3 * i + 2];
}

/* The game's table laid out as DEFAULT.CG's: its ramp table (the 0x200 bytes before it) holds
 * one number per ramp for exactly RAMPS' colours, -1 for the rest */
static int default_ramps(const uint8_t *table)
{
    const int16_t *ramp = (const int16_t *)(table - 0x200);
    int in[256], r, c;
    memset(in, 0, sizeof in);
    for (r = 0; r < 14; r++)
        for (c = RAMPS[r][0]; c <= RAMPS[r][1]; c++) {
            if (ramp[c] < 0 || ramp[c] != ramp[RAMPS[r][0]])
                return 0;
            in[c] = 1;
        }
    for (c = 0; c < 256; c++)
        if (!in[c] && ramp[c] >= 0)
            return 0;
    return 1;
}

/* 1996's shade of ramp colour c at level L, c - L (c - first + 1) / 256, as a brightness (between
 * two entries) */
static double y_at(const double *y, int first, int last, int c, double level)
{
    double p = c - level * (c - first + 1) / 256.0;
    int k0;
    if (p < first)
        p = first;
    k0 = (int)p;
    return k0 >= last ? y[last] : y[k0] + (y[k0 + 1] - y[k0]) * (p - k0);
}

/* One ramp's colours, first (brightest) to last: each level's shade is the ramp's entry nearest
 * (level / 128) x y1(c) in brightness, y1(c) how 1996 shows c on a horizontal face in full sun:
 * its shade at level l1 = 255 x sin e. Where the course's sun is higher than the default's
 * (CITY1's, 67.5 degrees), 1996's horizontal faces wash out to each ramp's brightest shade, and
 * every colour of a texture, multiplied from there, would become one in the shade (the banners'
 * lettering lost: work/logs/lighting/sheet-CITY1.png); so y1 is the default sun's look (l_ref)
 * up to the least light, the course's own at B = 1 and above, and in between, between the two.
 * A hand-shaded run (painted) is as 1996 shows it, whatever the light. */
static void build_ramp(uint8_t *table, const double *y, int first, int last, double l1, double l_ref, int painted)
{
    double least = brr_light_least();
    int c, level;
    for (c = first; c <= last; c++) {
        int best = last;
        for (level = 0; level < 256; level++) {
            double b = level / 128.0, t = least < 1 ? (b - least) / (1 - least) : 1, y1, target, gap = 1e9;
            int k, pick = last;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            y1 = painted ? y[c] : y_at(y, first, last, c, l_ref + (l1 - l_ref) * t);
            target = b * y1;
            for (k = first; k <= last; k++) {
                double d = fabs(y[k] - target);
                if (d < gap) {
                    gap = d;
                    pick = k;
                }
            }
            if (pick > best)  /* never darker as the level rises */
                pick = best;
            best = pick;
            table[level * 256 + c] = (uint8_t)pick;
        }
    }
}

/* A table for a palette's brightnesses y (any scale) and a sun sine_e up: the course's, or the menus' */
static int build_table(uint8_t *table, const double *y, double sine_e)
{
    double l1 = 255.0 * sine_e, l_ref = 255.0 * (sine_e < SINE_DEFAULT ? sine_e : SINE_DEFAULT);
    int r, c, level, runs = 0;
    for (c = 0; c < 256; c++)
        for (level = 0; level < 256; level++)
            table[level * 256 + c] = (uint8_t)c;
    for (r = 0; r < 14; r++)
        build_ramp(table, y, RAMPS[r][0], RAMPS[r][1], l1, l_ref, 0);
    for (r = 0; r < 2; r++) {
        int first = RUNS[r][0], last = RUNS[r][1], ramp = y[last] <= 0.85 * y[first];
        for (c = first; c < last; c++)
            ramp = ramp && y[c + 1] <= y[c];
        if (ramp) {
            build_ramp(table, y, first, last, l1, l_ref, 1);
            runs++;
        }
    }
    return runs;
}

/* The course's table */
static void build(double sine_e)
{
    double y[256];
    int c, level;
    runs_lit = 0;
    if (brr_light_grey) {  /* the level itself, for the grey palette */
        for (level = 0; level < 256; level++)
            memset(course + level * 256, level, 256);
        return;
    }
    for (c = 0; c < 256; c++)
        y[c] = luma(c);
    runs_lit = build_table(course, y, sine_e);
}

/* The course's table and the light model's constants for the sun and palette now */
static int course_ready(void)
{
    uint32_t key = (uint32_t)(uintptr_t)game_table, i;
    double sine_e, den;
    for (i = 0; i < 768; i++)
        key = key * 31 + LEVEL_PALETTE[i];
    key = key * 31 + (uint16_t)SUN_PITCH;
    key = key * 31 + (uint16_t)SUN_YAW;
    if (key == course_key)
        return course_ok;
    course_key = key;
    course_ok = default_ramps(game_table);
    if (!course_ok) {
        brr_log("light: the shade table at %p isn't laid out as DEFAULT.CG's: this view keeps the game's light",
                (const void *)game_table);
        return 0;
    }
    sine_e = brr_ground_light_update();  /* the ground's map (and the hills' shadows) for this sun */
    den = fill + (1 - fill) * sine_e;
    k_fill = fill / den * 128.0 / 255.0;
    k_sun = (1 - fill) / den * 128.0 / (131072.0 * 255.0);
    k_least = brr_light_least() * 128.0 / 255.0;
    build(sine_e);
    check_calls = check_near = check_mid = check_far = check_shaded = 0;
    check_flat[0] = check_flat[1] = check_flat_lit[0] = check_flat_lit[1] = check_lit = check_all = 0;
    check_logged = check_sun_logged = 0;
    brr_log("light: the course's shade table for a sun %.1f degrees up: a face square to the sun %.2f, "
            "one turned away %.2f (at least %.2f), of a horizontal one in the sun (levels %d and %d of 255); "
            "%d of 2 hand-shaded runs lit as ramps", asin(sine_e) * 57.2957795, 1 / den, fill / den,
            brr_light_least(), round_int(128.0 / den),
            round_int(128.0 * (fill / den > brr_light_least() ? fill / den : brr_light_least())), runs_lit);
    return 1;
}

/* From the sky's hook (sky.c), at the start of each 3D view, before smooth shading's: a race's
 * view takes the course's table and the sun's levels */
void brr_light_view_begin(void)
{
    const uint8_t *now = SHADE_TABLE;
    int race;
    if (!brr_light_active)
        return;
    menu_on = 0;
    if (now == menu_table) {  /* a menu model's, still in */
        *(const uint8_t *volatile *)G_shade_table = menu_game_table;
        now = menu_game_table;
    }
    if (now != course)
        game_table = now;
    race = SPLIT_SCREEN ? VIEW_TARGET == 1 || VIEW_TARGET == 2 : VIEW_TARGET == 0;
    if (race && game_table && course_ready()) {
        *(const uint8_t *volatile *)G_shade_table = course;
        brr_light_on = 1;
        brr_shadow_view_begin();  /* the scenery's shadows: the maps for this course (shadow.c) */
    } else {
        brr_shadow_on = 0;
        brr_vehicle_shadows_now = 0;  /* the hexagons, as in 1996 */
        if (now == course)
            *(const uint8_t *volatile *)G_shade_table = game_table;
        brr_light_on = 0;
    }
}

/* Before each frame is shown (render.c): the game's own table and light again, for the menus */
void brr_light_frame_end(void)
{
    static DWORD report_at;
    if (!brr_light_active)
        return;
    if (SHADE_TABLE == course)
        *(const uint8_t *volatile *)G_shade_table = game_table;
    else if (SHADE_TABLE == menu_table)
        *(const uint8_t *volatile *)G_shade_table = menu_game_table;
    brr_light_on = 0;
    menu_on = 0;
    if (menu_models && (int32_t)(GetTickCount() - report_at) >= 0) {
        report_at = GetTickCount() + 10000;
        brr_log("light: %lu menu models drawn in the menus' sun lighting; %lu tables made for their palettes",
                (unsigned long)menu_models, (unsigned long)menu_tables);
        menu_models = 0;
    }
}

/* menu3d.c, before each model a menu draws: the menus' light and a table for the palette on the
 * screen (see the top) */
void brr_light_menu_model(void)
{
    const uint8_t *now = SHADE_TABLE;
    const PALETTEENTRY *p = (const PALETTEENTRY *)G_dd_palette_entries;
    static const uint8_t *checked;
    static int checked_ok;
    double y[256], most = 0;
    uint32_t key;
    int i;
    menu_on = 0;
    if (!brr_light_active || !cfg.menu_lighting)
        return;
    if (now != menu_table && now != course)
        menu_game_table = now;
    if (menu_game_table != checked) {  /* DEFAULT.CG's layout (the menus'), not GLOBE.CG's */
        checked = menu_game_table;
        checked_ok = menu_game_table && default_ramps(menu_game_table);
    }
    if (!checked_ok)
        goto game;
    key = (uint32_t)(uintptr_t)menu_game_table * 31 + (uint32_t)cfg.sun_lighting;
    for (i = 0; i < 256; i++) {
        y[i] = 0.299 * p[i].peRed + 0.587 * p[i].peGreen + 0.114 * p[i].peBlue;
        if (i >= 20 && i <= 238 && y[i] > most)
            most = y[i];
        key = key * 31 + ((uint32_t)p[i].peRed | (uint32_t)p[i].peGreen << 8 | (uint32_t)p[i].peBlue << 16);
    }
    if (key != menu_key && most >= 64) {  /* a dark palette (before a fade in) keeps the last table */
        build_table(menu_table, y, SINE_DEFAULT);
        menu_key = key;
        menu_built = 1;
        if (menu_tables++ < 4)
            brr_log("light: the menus' models lit by the menus' sun as a default course's, a table for the palette "
                    "on the screen (screen 0x%02X)", (unsigned)*(volatile uint16_t *)G_screen_current);
    }
    if (!menu_built)
        goto game;
    *(const uint8_t *volatile *)G_shade_table = menu_table;
    menu_on = 1;
    brr_light_on = 1;
    menu_models++;
    brr_shade_table_check();
    return;
game:
    if (now == menu_table)
        *(const uint8_t *volatile *)G_shade_table = menu_game_table;
    brr_light_on = 0;
}

/* [debug] light_check=5: the engine's sun against the ground's (fog.c reads the light record's
 * angles; the light's forward axis, the third column of its rotation, is the way the light
 * travels: cos P sin Y, sin P, cos P cos Y, y down), and where the objects are */
static void check_light(int32_t lx, int32_t ly, int32_t lz, const int32_t *matrix, double v, int32_t m1, int32_t dot)
{
    /* the faces being lit (those drawn: turned to the camera): which way the near-horizontal ones
     * point, up (y < 0) or down, and how many the engine's sun reaches (dot > 0) */
    check_all++;
    check_lit += dot > 0;
    if (m1 > 230 || m1 < -230) {
        check_flat[m1 > 0]++;
        check_flat_lit[m1 > 0] += dot > 0;
    }
    if (check_all == 200000)
        brr_log("light check: of 200000 normals lit, %lu reached by the sun; near-horizontal ones: %lu pointing up "
                "(%lu reached), %lu pointing down (%lu reached)", (unsigned long)check_lit,
                (unsigned long)check_flat[0], (unsigned long)check_flat_lit[0], (unsigned long)check_flat[1],
                (unsigned long)check_flat_lit[1]);
    if (!check_sun_logged) {
        double p = SUN_PITCH * 3.14159265358979 / 32768.0, w = SUN_YAW * 3.14159265358979 / 32768.0;
        double fx = cos(p) * sin(w) * 512, fy = sin(p) * 512, fz = cos(p) * cos(w) * 512;
        double ll = sqrt((double)lx * lx + (double)ly * ly + (double)lz * lz);
        double c = ll > 0 ? (lx * fx + ly * fy + lz * fz) / (ll * 512) : 0;
        check_sun_logged = 1;
        {
            const volatile int32_t *cam = (const volatile int32_t *)G_camera_position;
            int cx = cam[0] >> 9, cz = cam[2] >> 9, i, j, sun;
            char text[400];
            size_t n = 0;
            for (j = -2; j <= 2; j++)
                for (i = -2; i <= 2; i++) {
                    int l = brr_ground_light_at(cx + i, cz + j, &sun);
                    n += (size_t)wsprintfA(text + n, "%d/%d ", l, sun);
                }
            brr_log("light check: the camera at (%ld, %ld, %ld), map point (%d, %d); the map's light x 128 / sun x 255 "
                    "on the 5 x 5 points around it: %s", (long)cam[0], (long)cam[1], (long)cam[2], cx, cz, text);
        }
        brr_log("light check: the engine's sun axis (%ld, %ld, %ld), length %.0f; the ground's reading of the "
                "light record's angles (%.0f, %.0f, %.0f); %.2f degrees apart",
                (long)lx, (long)ly, (long)lz, ll, fx, fy, fz, acos(c > 1 ? 1 : c < -1 ? -1 : c) * 57.2957795);
    }
    if ((check_calls++ & 63) == 0) {
        /* the object's position (its transform, the matrix's 0x0C bytes before) against the ground
         * there (y down: the ground at -16 x its height) */
        int32_t x = matrix[-3], y = matrix[-2], z = matrix[-1];
        int32_t above = -16 * LAND_HEIGHTS[((z >> 9) & 255) * 256 + ((x >> 9) & 255)] - y;
        if (above < 0)
            above = -above;
        if (above < 256)
            check_near++;
        else if (above < 1024)
            check_mid++;
        else
            check_far++;
        check_shaded += v < 1;
        if (check_near + check_mid + check_far == 4000 && !check_logged) {
            check_logged = 1;
            brr_log("light check: of 4000 objects' positions sampled, %lu within 256 units of the ground under "
                    "them, %lu within 1024, %lu further; %lu in a hill's shadow, at least in part",
                    (unsigned long)check_near, (unsigned long)check_mid, (unsigned long)check_far,
                    (unsigned long)check_shaded);
        }
    }
}

/* brr_hook_light_sun (thunks.asm): the sun's level for one normal, added to light_sum. light: the
 * light's transform (object_transform: its matrix from +0x20, the forward axis +0x28, +0x34,
 * +0x40); matrix: the object's (its position the three numbers before it); normal: 3 x 16 bits */
/* Whether the object at matrix (its world position just before it) is one of this view's flat
 * markings (fog.c): those are drawn in full sun and take the ground's light in the compose. The
 * handler is called face after face for an object, so the last answer is kept */
static int marking_here(const int32_t *matrix)
{
    static const int32_t *last;
    static int32_t last_x, last_z;
    static int last_answer;
    int32_t x = matrix[-3], z = matrix[-1];
    int i;
    if (matrix == last && x == last_x && z == last_z)
        return last_answer;
    last = matrix;
    last_x = x;
    last_z = z;
    last_answer = 0;
    for (i = 0; i < brr_marking_n; i++)
        if (brr_marking_xz[2 * i] == x && brr_marking_xz[2 * i + 1] == z) {
            last_answer = 1;
            break;
        }
    return last_answer;
}

int32_t __cdecl brr_light_sun(const int32_t *light, const int32_t *matrix, const int16_t *normal)
{
    int32_t lx = light[10] >> 6, ly = light[13] >> 6, lz = light[16] >> 6;
    int32_t n0 = normal[0], n1 = normal[1], n2 = normal[2];
    int32_t m0 = (matrix[0] * n0 + matrix[1] * n1 + matrix[2] * n2) >> 16;
    int32_t m1 = (matrix[3] * n0 + matrix[4] * n1 + matrix[5] * n2) >> 16;
    int32_t m2 = (matrix[6] * n0 + matrix[7] * n1 + matrix[8] * n2) >> 16;
    int32_t dot = m0 * lx + m1 * ly + m2 * lz, level;
    double v = 1, b;
    if (menu_on) {  /* a menu's model: no shadows, no markings */
        b = mk_fill + mk_sun * (dot > 0 ? dot : 0);
        level = round_int((b > mk_least ? b : mk_least) * LIGHT_INTENSITY);
        return level < 0 ? 0 : level > 255 ? 255 : level;
    }
    if (brr_markings_lit && marking_here(matrix)) {  /* B = 1, flat sunlit ground's: the compose lights it */
        brr_light_markings++;
        return round_int(128.0 / 255.0 * LIGHT_INTENSITY);
    }
    if (brr_shadow_on && dot > 0)  /* the scenery's and the hills' shadows at this corner or face (shadow.c) */
        v = brr_shadow_share(matrix, m0, m1, m2);
    else if (shadows)
        v = brr_sun_at(matrix[-3], matrix[-1]) / 256.0;
    if (cfg.debug_light_check == 5)
        check_light(lx, ly, lz, matrix, v, m1, dot);
    b = k_fill + k_sun * (dot > 0 ? dot : 0) * v;  /* B x 128 / 255 */
    level = round_int((b > k_least ? b : k_least) * LIGHT_INTENSITY);
    return level < 0 ? 0 : level > 255 ? 255 : level;
}
