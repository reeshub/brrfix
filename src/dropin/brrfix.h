/* Big Red Launcher's PATCH.DLL (the drop-in fix): it stands in for the game's TIMER.DLL (the
 * launcher's WINRACEP.EXE imports it instead) for the player's own v2.25 WINRACE.EXE. Our own
 * code only; it patches the game in memory, never on disk.
 * See docs/reports/phase-3a-drop-in-fix.md and data/dropin-patches.json. */
#ifndef BRRFIX_H
#define BRRFIX_H

#include <windows.h>
#include <stdint.h>

#include "version.h"
#include "nt/patchnt.h"  /* PATCHNT.DLL's interface (threads.c) */
#include "gamesyms.h"  /* the game's names: G_ addresses, GF_ fields, GS_ sizes (python3 brr.py game-symbols) */

/* Whole numbers from doubles without the C library's conversion: a cast calls __CHP, which sets
 * the FPU's rounding to chop and back (two control-word loads, slow on every processor since the
 * Pentium Pro), and the [debug] profile of a race found it taking a tenth of the game's thread
 * and a third of the pool's busy time (the performance study, 2026-12-21). brr_fist rounds as
 * the FPU's own mode does (FISTP; the nearest, ties to even, unless something changed it);
 * brr_floor_int rounds down and brr_trunc_int towards 0, exactly as the cast does, whatever the
 * mode. |v| < 2^31. */
#ifdef __WATCOMC__
int32_t brr_fist(double v);
#pragma aux brr_fist = \
    "push eax" \
    "fistp dword ptr [esp]" \
    "pop eax" \
    parm [8087] value [eax] modify exact [eax 8087];
#else
static inline int32_t brr_fist(double v) { return (int32_t)(v < 0 ? v - 0.5 : v + 0.5); }
#endif
static inline int32_t brr_floor_int(double v)
{
    int32_t k = brr_fist(v);
    return k > v ? k - 1 : k;
}
static inline int32_t brr_trunc_int(double v)
{
    return v < 0 ? -brr_floor_int(-v) : brr_floor_int(v);
}

/* Addresses in WINRACE.EXE v2.25 (image base 0x400000, never relocated). */
#define GAME_FRAME_TICKS   ((volatile uint8_t *)G_frame_ticks)
#define GAME_TICK_COUNT    ((volatile int32_t *)G_tick_count)
#define GAME_WINDOWED      ((volatile uint8_t *)G_dd_windowed)  /* the present blits into a window */
#define GAME_VEHICLES      ((uint32_t)G_vehicles)
#define GAME_VEHICLE_SIZE  ((uint32_t)GS_vehicle)
#define GAME_VEHICLE_COUNT 7
#define GAME_CAMERA_POS    ((uint32_t)G_camera_pos)
#define GAME_CAMERA_ANGLES ((uint32_t)G_camera_angles)
#define GAME_RACE_TICK     ((uint32_t)G_race_tick)
#define GAME_RACE_DRAW     ((uint32_t)G_race_draw)

struct brr_config {
    int fix_vga, fix_clock, fix_cap, fix_interpolation, fix_camera, fix_mode_switch;
    int fix_menu_keys;       /* one menu action per key press (keys.c) */
    int fix_pause;           /* [fixes] pause: no pause before the start; the effects pause with the race (pause.c) */
    int fix_finished_trucks; /* [fixes] finished_trucks: finished computer trucks move when hit (finish.c) */
    int quit_confirm;        /* [display] quit_confirm: Esc or Back asks END RACE? (pause.c, hud.c; Modern renderer) */
    int resolution_high;     /* [display] resolution=high: the game's 640x480 mode (keypad +) */
    int renderer_new;        /* [display] renderer=new: Phase 3c's renderer (render.c); original = the game's */
    int allow_modern_on_legacy; /* [launcher] allow_modern_on_legacy: the Modern renderer may run on
                              * Windows 95, 98 and ME (render.c; off by default, for testing) */
    int render_max;          /* [display] render_resolution=max (the default): races drawn at
                              * render_max_height's part of the screen's (or window's) height,
                              * 4:3 or widescreen (render.c; the Modern renderer only) */
    int render_max_part;     /* [display] render_max_height=1/N: Max's rows are the screen's (or
                              * window's) height / N (2 by default; 1 = all of it): the game draws in
                              * software, so rows cost frame rate */
    int render_max_rows;     /* [display] render_max_height=ROWS (before 2026-11-16): at most ROWS; 0 = no limit */
    int enhanced_contrast;   /* [display] enhanced_contrast: races' colours through a contrast curve (render.c; full colour) */
    int hires_menu_models;   /* [display] hires_menu_models: the menus' models at the final picture's resolution (menu3d.c) */
    int results_same_scale;  /* [display] results_same_scale: the results screen's vehicles to one scale (results.c) */
    int smooth_sky;          /* [display] smooth_sky (hidden, for tests): the sky as a smooth gradient (sky.c) */
    int smooth_shading;      /* [display] smooth_shading (hidden, for tests): lit polygons shaded smoothly (shade.c) */
    int hud_lowres;          /* [display] hud=lowres: the race HUD from the 320x200 art on its own layers,
                              * enlarged by whole numbers (hud.c; the new renderer only); game = the game's own */
    int hud_large;           /* [display] hud_size=large: the 1996 low resolution's size; small (half) the default */
    int hud_colour_fix;      /* [display] hud_colour_fix: the messages' greys from DAMAGE's white (hud.c) */
    int hud_art;             /* [display] hud_art: the new HUD art, redrawn at the picture's resolution (hud.c, hudart.c) */
    int menu_colour_fix;     /* [display] menu_colour_fix: the menus' white untinted (render.c) */
    int widescreen;          /* [display] widescreen: Max races at the screen's shape (render.c) */
    int widescreen_menus;    /* [display] widescreen_menus: menu backgrounds across the whole width (render.c) */
    int splash_seconds;      /* [display] splash_seconds: the start-up splash held this long, unless skipped (splash.c) */
    int precise_3d;          /* [display] precise_3d: the 3D maths in 64 bits and culling by the real scale */
    int object_lighting;     /* [display] object_lighting: far objects lit after effects (the game left them unlit) */
    int sort_footprint;      /* [display] sort_footprint: objects drawn in order of their footprint, not their height */
    int ground_depth;        /* [display] ground_depth: the ground in the objects' depth buffer, and painted before them (fog.c) */
    int ground_culling;      /* [display] ground_culling: objects wholly behind the ground left out (fog.c, horizon.c); 2 = every other view, for timing */
    int ground_perspective;  /* [display] ground_perspective: every textured ground square perspective-correct (persp.c) */
    int object_perspective;  /* [display] object_perspective: objects' textures from fuller-precision u/z (persp.c) */
    int close_gaps;          /* [display] close_gaps: solid joins (weld.c); exact edge slopes */
    int data_model_fixes;    /* [data] model_fixes: broken 3D models patched as they load (patch.c, content) */
    int data_epson_vehicles; /* [data] epson_vehicles: the Epson CD's distant versions of nine vehicles (datafix.c; built when work/epson-lods/fix.json is there) */
    int data_close_gaps;     /* [data] close_gaps: copies of MAP.DAT with pieces one unit apart moved together (datafix.c) */
    int data_collision;      /* [data] collision: copies of MAP.GRP whose zones cover their objects' footprints */
    int data_dirt1_bales;    /* [data] dirt1_bales: DIRT1's MAP.GRP with a zone for its ten lost objects */
    int data_sky_colours;    /* [data] sky_colours: four levels' purple skies (MAP.COL) made Norway's blue */
    int data_germany;        /* [data] germany: CHOPPER1's start line centred, its last banner under its bridge */
    int data_australia_site; /* [data] australia_site: CITY1's construction site barriers stood on the ground */
    int data_mars_spire;     /* [data] mars_spire: MOON1's spire animated (its warning lights flash) */
    int data_hawaii_palms;   /* [data] hawaii_palms: CHOPPER3's palms without their grey bases (patch.c, content) */
    int data_egypt;          /* [data] egypt: RUF2's palms' bases (content) and the squares under its rocks (a data fix) */
    int data_cameras;        /* [data] cameras: level scripts with trackside cameras raised out of the ground */
    int data_hair_colours;   /* [data] hair_colours: Derek's hair and Georgio's hat in the driver's colour in races */
    int data_start_lights;   /* [data] start_lights: the start lights' glow trimmed to the housing */
    int data_cut_test1;      /* [data] cut_test1: the cut course TEST1 ("Developer's square") on the globe */
    int data_cut_city3;      /* [data] cut_city3: the cut course CITY3 (an unfinished city) on the globe */
    int data_cut_raceable;   /* [data] cut_raceable: the cut courses raceable (checkpoints, laps) */
    int data_tunnel_order;   /* [data] tunnel_order: the tunnel the camera is in drawn after the ground (tunnels.c) */
    int horizon_culling;     /* [display] horizon_culling: skip what nearer ground will paint over (horizon.c) */
    int threads;             /* [display] threads: threads composing the Modern renderer's picture (threads.c,
                              * PATCHNT.DLL); 0 = auto (the processors, up to 9), 1 = the game's thread only */
    int distance_volume;     /* [sound] distance_volume: the effects' full volume range, nearest vehicles first (sound.c) */
    int stereo_pan;          /* [sound] stereo_pan: pans as a balance, not near hard left or right (sound.c) */
    int loop_points;         /* [sound] loop_points: loops play their start-up once, then the loop, as in DOS (loops.c) */
    int full_palette;        /* [display] full_palette: palettes fill all 256 entries, none kept for Windows' colours */
    int sound_channels;      /* [sound] channels: 8 (the game's), 16 or 32 (the default; sound.c) */
    int object_shading;      /* [display] object_shading: 0 game (smooth near, flat beyond 8 squares), 1 smooth, 2 flat */
    int flat_objects;        /* [display] flat_objects: flat objects lit by face, the billboards' bases dark grey (flatobj.c) */
    int texture_distance;    /* [display] texture_distance with max_draw_distance: 0 the slider's, else squares */
    int object_detail;       /* [display] object_detail: 0 original, 1 matched to the resolution, 2 highest */
    int detail_distance_milli; /* [display] detail_distance x 1000: matched detail's versions that much further away (render.c) */
    int fog;                 /* [display] fog: distance fog (fog.c) */
    int fog_colour;          /* [display] fog_colour: 0 the level's haze, 1 the horizon's colour */
    int colour_animation;    /* [display] colour_animation: the levels' palette cycling, as in DOS (palanim.c) */
    int menu_navigation;     /* [controller] menu_navigation: the joystick and arrow keys in menus (menunav.c) */
    int menu_animations;     /* [controller] menu_animations: 0 original (the selection still), 1 inverted */
    int menu_still_titles;   /* [controller] still_titles: menu headings held still in the navigation */
    int globe_after_race;    /* [controller] globe_after_race: a single race's results go back to the globe */
    int cd_volume;           /* [sound] cd_volume: the sound screen's CD volume, as in DOS (music.c) */
    int quiet_intros;        /* [sound] quiet_intros: no menu sounds while a course's spoken introduction plays (sound.c) */
    int language;            /* [display] language: 1-7 (ENG, USA, FRE, GER, ITA, SPA, JAP) */
    int clock_original;      /* emulate the original 14 ms callback timer instead */
    uint32_t rate_milli;     /* ticks per 1000 s: 70000 = 70.0 Hz */
    int cap;                 /* catch-up cap in ticks (original 35) */
    int frame_limit;         /* frames per second; FRAME_LIMIT_AUTO = display refresh, 0 = unlocked */
    int window_scale;        /* 0 = auto (largest whole number that fits), else 1..8 */
    int window_aspect43;     /* [display] aspect=4:3: 320x200 pictures at the 4:3 shape (window; new renderer) */
    int max_draw_distance;   /* [display] max_draw_distance: 0 = the game's own, 25 = the furthest its
                              * grid holds, 26-60 = further, with extra passes (distance.c); 60 default */
    int debug_log_mouse;     /* log mouse positions in a window (tests) */
    int music, music_volume, music_follow_game;  /* [music] */
    int controller, pad_deadzone, pad_sensitivity, pad_curve, pad_triggers, pad_analogue;  /* [controller] */
    int player_controls[2];         /* [controller] player1, player2: 0 keyboard, 1 controller, 2 auto */
    int player_tkl[2];              /* [controller] player1_tkl, player2_tkl: the TKL keys (Modern experience) */
    int ground_lighting, ground_shadows;  /* [display]: the ground lit by the level's sun, with hill shadows (fog.c) */
    int scenery_shadows;     /* [display] scenery_shadows (hidden; with ground_shadows and sun lighting): the scenery's shadows too (shadow.c) */
    int tunnel_light;        /* [display] tunnel_light (hidden, 0-100, default 50): with scenery shadows, the share of the sun inside tunnels, percent (shadow.c) */
    int vehicle_shadows;     /* [display] vehicle_shadows (hidden; with ground_shadows and sun lighting): the vehicles cast shadows from the sun, not 1996's hexagons (shadow.c) */
    int ramp_shadows;       /* [display] ramps, decks and platforms take shadows pixel by pixel (fog.c) */
    int menu_lighting;      /* [display] the menus' models in Sun lighting (light.c) */
    int sun_glow;           /* [display] the sky lightens round the sun, with Sun lighting (sky.c) */
    int race_fade;          /* [display] a race starts black, its clock held until the shadows are made, then fades in (render.c) */
    int sun_lighting;        /* [display] sun_lighting: 0 off (objects lit as in 1996), 1 strong, 2 medium, 3 soft (light.c) */
    int pad_vibration, pad_nitro_rumble;        /* [controller] vibration (a buzz on damage), nitro_rumble */
    int pad_damage_strength, pad_nitro_strength; /* % of the motors: vibration_intensity, and half of it */
    int debug_pad_test;      /* tests: a simulated pad (half right, full throttle) */
    int debug_player_type[2];  /* tests: each player's controller type in a race (-1: the game's) */
    int debug_log_joysticks;   /* tests: the game's two joysticks in BRRFIX.LOG when they change */
    char music_folder[MAX_PATH];
    int show_version;        /* the drop-in's version on the main menu */
    int display_mode;        /* DISPLAY_WINDOWED, DISPLAY_FULLSCREEN or DISPLAY_ASK */
    int vsync;               /* wait for the vertical blank before the windowed present */
    int pacing_dropin;       /* 1 = the drop-in paces frames (default); 0 = leave it to cnc-ddraw if present */
    int pace_present;        /* [clock] pace=present: the Modern renderer's frames worked out for the moment
                              * they're shown, and handed over then (frametime.c); 0 = start, as before;
                              * 2 = auto: present while the frames keep up, else start */
    int frame_display;       /* [display] frame_display: 0 off, 1 the frame rate, 2 with a graph (frametime.c) */
    int interp_delay_milli;  /* display delay in thousandths of a tick (2000) */
    int camera_smoothing;    /* experimental, 0 = off; time constant in tenths of a tick */
    int camera_roll_fix;     /* [camera] roll_fix, 1 by default (0 = off): mode-4 roll over 7 ticks */
    int camera_mouse_per_tick;  /* [camera] mouse_per_tick: the mouse's movement once per camera tick (camera.c; Modern) */
    int camera_tunnels;      /* [camera] tunnels, 1 by default: the drawn camera kept out of the hill over a tunnel (tunnels.c) */
    int interp_curve;        /* [interpolation] curve: a curve through three physics steps (interp.c; Modern) */
    int log, log_clock, log_state, log_camera, check_restore;
    int debug_ignore_exe_checksum;  /* tests only: check the patch sites even if the file differs */
    int debug_camera_mode;          /* diagnostics: request this camera mode each tick (-1 = off) */
    int debug_capture_frames, debug_capture_from_tick;  /* stutter meter frame capture */
    char debug_input[256];          /* scheduled keys, e.g. accel:300-1200 */
    char debug_camera_at[64];       /* tests: the race drawn from X,Y,Z,PITCH,YAW (world units, 16-bit angles) */
    int debug_writeset_frames, debug_writeset_from_tick;  /* tick write-set measurement */
    int debug_dump_tick, debug_dump_count;  /* raw vehicle records after these race ticks */
    int debug_hold_pitch;           /* diagnostic: hold the drawn pitch at its first race value */
    int debug_hold_roll;            /* diagnostic: draw the follow camera with no roll */
    int fine_angles;                /* [camera] fine_angles: draw with angles finer than 64 units */
    int debug_prove_fine_angles;    /* run the proof against the original routine at the first race draw */
    int debug_log_keys;             /* log keyboard events, the key table and menu key hotspots */
    int debug_span_census;          /* log which span routines (polygon fills) are called */
    char debug_level[16];           /* tests: race this level (e.g. CITY1) whatever the menus chose */
    char debug_padmap[16];          /* tests: JS1, a joystick Windows reads itself, taken as this USB VVVV:PPPP */
    int debug_shade_split;          /* tests: smooth shading on the picture's left half only */
    int debug_lod_log;              /* tests: each model's level-of-detail distances, once (render.c) */
    int debug_lod_census;           /* tests: what each level-of-detail rule would draw, logged every 10 s (render.c) */
    int debug_ground_census;        /* tests: the ground's pass by stage and its overdraw, logged every 10 s (fog.c) */
    int debug_profile;              /* tests: N: with bench_ticks, every thread sampled every N ms into PROFILE.BIN (profile.c) */
    int debug_sound_log;            /* tests: each vehicle's pan and distance every 2 s (sound.c) */
    int debug_horizon_log;          /* tests: N: the coverage line for N frames from tick 300; 999: no culling, timed (horizon.c) */
    int debug_light_check;          /* tests: ground lighting's pixels, 1 magenta, 2 grey by their light (and objects, light.c), 3 a checkerboard fixed on the map (render.c, fog.c); 5 sun lighting's checks (light.c) */
    int debug_light_fill;           /* tests: sun lighting's fill light, in thousandths (0: the setting's) */
    int debug_fog_log;              /* tests: N: the ground pass's distances at seven pixels for N frames from [debug] shot_tick (fog.c) */
    int debug_shot_tick;            /* tests: save the full-colour picture at this race tick */
    int debug_focus_test_tick;      /* tests: at this race tick, WM_ACTIVATEAPP off then on, as Alt+Tab away and back (pause.c) */
    int debug_threads_check;        /* tests: each picture composed again on one thread and compared (render.c) */
    int debug_shot_every, debug_shot_count;  /* tests: a series of pictures (and sky models), every N race ticks */
    int debug_demo_ticks;           /* tests: the attract demo's race lasts this many ticks (0: the game's 2,101) */
    int debug_bench_ticks;          /* tests: N: every race frame runs exactly N ticks, unpaced; the game closes after
                                     * the first race (python3 brr.py perf-bench; clock.c) */
    int debug_shade_no_corners;     /* tests: smooth shading without the corners' fractions */
    int debug_patch_dump;           /* tests: BRRFIX-PATCHES.TXT, every site's bytes after patching (patch-matrix) */
    int debug_close_ups;            /* tests: with object_detail, the drivers' heads' close-up versions at any distance too */
    int debug_count_pixels;         /* tests: the pixels the engine's span routines fill, every 10 s (shade.c) */
    int debug_weld_check;           /* tests: solid joins (weld.c): 1 its corners' pixels against the engine's, logged;
                                     * 2 no corners gained; 4 no shared corners; 8 each piece's, logged; 32 corners
                                     * along the ground's edge left
                                     * untied; 64 holes in the ground left as they are; 128 gained corners left where they
                                     * fall, not kept in row order; P << 8 piece P in detail (its corners in the first
                                     * views, or at race tick T with T << 20 added) */
    int debug_pace_ab;              /* tests: with the Modern renderer, pace=start and present by turns, 10 s each */
    int debug_near_clip_time;       /* tests: the near-clip check timed (nearclip.c's report) */
    int debug_far_check;            /* tests: the far passes' squares chosen again by testing every one, compared (distance.c) */
};

extern struct brr_config cfg;
/* weld.c: solid joins ([display] close_gaps) */
int brr_weld_wanted(void);
void brr_weld_view_begin(void);
void brr_weld_level(void);
void brr_weld_ground(int mx, int mz, int view_space, const int32_t *v);
int brr_weld_noting(void);
void __cdecl brr_weld_op(void);
int32_t *__cdecl brr_weld_split(const int32_t *op);
int32_t __cdecl brr_weld_facing(const uint8_t *third, int32_t high);  /* thunks.asm, brr_backface */
extern uint32_t brr_weld_rings;
void __cdecl brr_weld_list_begin(void);
void __cdecl brr_weld_list_end(void);
int brr_weld_receiver(float *corner, int32_t *screen, int32_t *id);  /* fog.c: a receiver's corner where it's drawn, and its pixel */
int brr_weld_receiver_edge(int32_t a, int32_t b, float (*place)[3], int32_t (*screen)[3], int most);  /* ... the corners its edge gained */
uint8_t *brr_archive_file(const char *archive, const char *name, uint32_t *size);  /* datafix.c */
extern volatile LONG brr_timer_count;  /* exported as _TIMER_Count */
extern int brr_patched;                /* 1 when every check passed and patches are in */
extern uint32_t brr_orig_race_tick, brr_orig_race_draw, brr_orig_camera_update;
extern uint32_t brr_orig_playback_tick, brr_orig_playback_draw;
void brr_hook_playback_tick(void);
void brr_hook_playback_draw(void);
extern uint32_t brr_orig_preview_tick, brr_orig_preview_draw;
void brr_hook_preview_tick(void);
void brr_hook_preview_draw(void);

/* main.c */
void brr_log(const char *format, ...);
void brr_path_beside_dll(char *out, DWORD size, const char *name);

/* clock.c */
void brr_clock_setup(void);
void brr_clock_start(void);
void brr_clock_stop(void);
uint32_t brr_clock_ticks_now(void);
uint32_t __cdecl brr_clock_read(void);
void __cdecl brr_retrace(void);
float brr_clock_frame_fraction(void);
int64_t brr_qpc(void);
int64_t brr_qpc_freq(void);
void brr_clock_report(int final);
extern int brr_report_forced;   /* clock.c: [debug] bench_ticks' ends: every module's report now, whatever its own timer */

/* frametime.c: measuring frames (the frame display, the split, present times, the refresh)
 * and pacing the present ([clock] pace=present) */
enum { FT_WAIT, FT_TICKS, FT_DRAW, FT_COMPOSE, FT_HANDOVER, FT_PARTS };
enum { MARK_NONE, MARK_VIEW, MARK_SKY, MARK_GATHER, MARK_WALK, MARK_FAR, MARK_PAINT, MARK_HUD, MARK_AFTER_HUD,
       MARKS };
extern int brr_measuring;              /* the marks below are taken (the clock log, or the pixel count) */
extern int64_t brr_draw_began;         /* the race draw's start (hooks.c sets it) */
extern int64_t brr_paced_waited;       /* pace=present's waits in presents, in total (QPC counts) */
void brr_frames_add(int part, int64_t counts);
void __cdecl brr_mark(int mark);
void brr_frames_frame_start(void);
void brr_frames_present_begin(void);
void brr_frames_compose_split(int64_t preparing, int64_t sky, int64_t pixels, int64_t hud, int64_t display);
void brr_frames_handover(void);
void brr_frames_present_end(void);
void brr_frames_setup(void);
void brr_frames_pacing(uint32_t frame_limit_hz, uint32_t vrefresh_hz, int pace_present);
int64_t brr_frames_deadline(int64_t now);
void brr_frames_report(int final);
void brr_frames_moment(int64_t moment, int pace_present);  /* clock.c: the moment this frame shows */
int brr_frames_auto_present(void);  /* frametime.c: pace=auto's choice, 1 present, 0 start */
void brr_clock_wait_until(int64_t when);  /* clock.c: until brr_qpc() reaches it */
void brr_frame_display_draw(void *out, int out_w, int out_h, int out_pitch, const uint32_t *colours);
void brr_count_pixels_setup(void);
void brr_count_pixels_view(int pixels);
void brr_count_pixels_report(void);
void brr_display_list_report(void);
extern uint32_t sky_luts_built, sky_luts_kept;  /* sky.c: the views' colour tables made and kept */
void brr_far_report(void);             /* distance.c: the far passes' squares and time, every report */
void brr_mouse_settle(void);            /* render.c: no mouse-camera jump at a race's start */  /* render.c: the display list's fill, every report */
int brr_mouse_held(void);
int __cdecl brr_results_radius(int own);  /* menu3d.c: sites results_* */
void brr_hook_results_vehicle(void);       /* thunks.asm: site results_vehicle_call */
void brr_hook_results_radius(void);        /* thunks.asm: site results_radius */
void brr_hook_sample_path(void);           /* thunks.asm: site sample_folder */
void brr_hook_demo_courses(void);          /* thunks.asm: site demo_courses */               /* render.c: the mouse camera held still now (and its positions synced) */

/* patch.c */
void brr_patch_all(void);
void __cdecl brr_content_model(uint8_t *data);  /* content patches on a .3DW model as it loads */
/* flatobj.c: flat object face lighting */
int brr_flat_wanted(void);
void brr_flat_loaded(const uint8_t *data, const char *listed);  /* a model before model_link */
void __cdecl brr_flat_linked(uint8_t *data);                    /* and after it */
void __cdecl brr_flat_nodes(void);            /* site display_list_call, before display_list_draw */
void brr_flat_report(void);
void brr_hook_model_link(void);                  /* thunks.asm: site model_link_hook */
void brr_sha256(const void *data, size_t size, uint8_t out[32]);
extern uint32_t brr_orig_credit_lookup;
const char *__cdecl brr_credit_text(char *name);
void brr_hook_credit_lookup(void);

void brr_debug_camera_pin(void);        /* debug.c: [debug] camera_at, from camera.c's hook */

/* datafix.c: the Data tab's fixes, copies of the game's level files for the Modern renderer */
void brr_data_prepare(void);
extern char brr_data_list[MAX_PATH];   /* the patch list the game reads (site data_patch_list) */
extern int brr_data_active;            /* copies made: the game reads them */
/* light.c: sun lighting, one light for the ground and every object (the Modern renderer) */
extern int brr_light_active, brr_light_grey;
extern volatile uint32_t brr_light_on;     /* thunks.asm: this view's sun is ours */
extern int brr_markings_lit, brr_marking_n;   /* fog.c: this view's flat markings, lit as the ground */
extern int32_t brr_marking_xz[];
extern uint32_t brr_light_markings;          /* light.c: marking faces lit as the ground, for the log */
#define BRR_RX_CORNERS 8
struct brr_rx {                                /* shadow.c: a ramp's, deck's or platform's face */
    int n;
    float c[BRR_RX_CORNERS][3];                /* its corners in the world */
    float nx, ny, nz;                          /* its normal, either way out */
};
int brr_rx_faces(const struct brr_rx **faces); /* shadow.c: this view's, or 0 */
int brr_shadow_ready(void);                  /* shadow.c: the scenery's shadows made, or none coming (render.c's veil) */
int brr_veil_holds(void);                    /* render.c: the race's start veil holds the clock (clock.c) */
int brr_light_wanted(void);
void brr_light_setup(void);
double brr_light_least(void);
/* shadow.c: the scenery's shadows from the sun (lighting stage 2) */
extern int brr_shadow_active, brr_shadow_on, brr_vehicle_shadows_now;
void brr_shadow_view_begin(void);
void brr_shadow_view(double scale_x, double scale_y, double centre_x, double centre_y);
void brr_shadow_cast_early(void);  /* distance.c: the vehicles' shadow maps started before the ground walk */
int brr_shadow_square(int square);
void brr_shadow_span(uint8_t *out, int x0, int x1, int row, double wa, double wb, double wc, const float *normal);
double brr_shadow_share(const int32_t *matrix, double nx, double ny, double nz);
void brr_shadow_report(void);              /* fog.c: the least light, against a horizontal face in sun (0: none) */
void brr_light_view_begin(void);           /* sky.c: each 3D view's start */
void brr_light_frame_end(void);            /* render.c: before each frame is shown */
int32_t __cdecl brr_light_sun(const int32_t *light, const int32_t *matrix, const int16_t *normal);
void brr_hook_light_sun(void);             /* thunks.asm: site light_sun */
void brr_hook_shadow_polygon(void);        /* thunks.asm: site vehicle_shadow_add */

/* fog.c: distance fog (the Modern renderer) */
extern double brr_ground_fill;             /* the light model's fill light (light.c sets it) */
double brr_ground_light_update(void);      /* light.c: the map for this course and sun; sin of its elevation */
int brr_sun_at(int32_t x, int32_t z);      /* light.c: the share of the sun the hills leave there, 0-256 */
int brr_ground_light_at(int x, int z, int *sun);  /* light.c's checks: the map's light and sun at a point */
struct brr_fog_view {                     /* fog.c's ground pass, for the compose (render.c) */
    const uint16_t *ground, *depth;
    const uint8_t *snap, *table;
    const uint8_t *light;                 /* ground lighting: the ground's brightness x 128, or NULL */
    const uint16_t *rx_w;                 /* the receivers' faces (ramps, decks, platforms): 2^24 / z, 0 none, or NULL */
    const uint8_t *rx_light;              /* ... and the share of their light the shadows leave, x 128 */
    int fog_on;
    int y0[2], y1[2];                     /* each view's rows the buffers hold, y0 to y1 - 1 */
};
extern int brr_fog_active, brr_fog_horizon, brr_fog_fade_add;
void brr_fog_setup(void);
int brr_horizon_wanted(void);              /* horizon.c: horizon culling is on */
void brr_ground_cull(const uint16_t *least, int strips, int shift, uint32_t *tested, uint32_t *culled);  /* horizon.c */
int32_t brr_sky_s(int i, int fx, int fy);  /* sky.c: the sky behind final pixels, for the fog */
int32_t brr_sky_ds(int i);
uint32_t brr_sky_lut(int i, int32_t s);
uint32_t brr_sky_glow(int i, int fx, int fy, uint32_t c);  /* sky.c: c with the sun's glow at a final pixel */
void brr_sun_direction(double *d);           /* shadow.c: towards the course's sun, world (y down) */
void brr_fog_view_begin(void);
void __cdecl brr_fog_cell(void);
void __cdecl brr_fog_pass(void);
void __cdecl brr_fog_drawn(void);
uint32_t brr_fog_serial(void);
void brr_fog_report(void);
void brr_lod_census_report(void);         /* render.c: [debug] lod_census */
void __cdecl brr_depth_clear(void);       /* render.c: site depth_clear, the depth buffer cleared on the pool */
void brr_profile_begin(void);             /* profile.c: [debug] profile, the bench begins */
void brr_profile_end(void);               /* ... and ends: PROFILE.BIN written */
void brr_near_clip_report(void);     /* nearclip.c: the polygons checked at the near plane, every report */
int brr_fog_frame(const uint8_t *origin, int w, int h, int pitch, struct brr_fog_view *out);
void brr_hook_add_cell(void);              /* thunks.asm: site fog_cell */
void brr_hook_fade_detail(void);           /* thunks.asm: sites fade_* */
const char *brr_data_sample_path(const char *path);  /* a sample's path, its level folder sent elsewhere (site sample_folder) */
extern int brr_data_courses_added;     /* courses the Data tab's cut content adds (site demo_courses) */
int __cdecl brr_head_slot(int32_t first, int32_t driver, int32_t colour);  /* hair_colours (sites head_slot_*) */
void brr_hook_head_race(void);         /* thunks.asm: site head_slot_race */
void brr_hook_head_preview(void);      /* thunks.asm: site head_slot_preview */
void brr_hook_head_jeep(void);         /* thunks.asm: site head_slot_jeep */

/* finish.c: finished computer trucks that move when hit ([fixes] finished_trucks) */
void __cdecl brr_finished_tick(uint8_t *v);
int __cdecl brr_finished_hit_type(uint8_t *other);
void brr_hook_finished_tick(void);      /* thunks.asm: site finished_tick */
void brr_hook_results_next(void);       /* thunks.asm: site results_next_globe */
void brr_hook_corner_entry(void);       /* thunks.asm: site corner_op_entry */
void brr_hook_corner_exit(void);        /* thunks.asm: site corner_op_exit */
void brr_hook_corner_behind(void);      /* thunks.asm: site corner_op_behind */
void brr_hook_weld_flat(void);          /* thunks.asm: site weld_poly_flat */
void brr_hook_weld_textured(void);      /* thunks.asm: site weld_poly_textured */
void brr_hook_weld_stipple(void);       /* thunks.asm: site weld_poly_stipple */
void brr_op_texels_fine(void);          /* thunks.asm: op 5 with 16.16 texels, for weld.c's copies */
void brr_op_texels_back(void);          /* thunks.asm: after such a copy's op 6, uv_list again */
void brr_hook_finished_hit(void);       /* thunks.asm: site finished_hit */
void brr_hook_finished_controls(void);  /* thunks.asm: site finished_controls */

/* features.c: whether a patch group (FIX_<name>, fixes.h) is on: 1, 0, or -1 for no rule */
int brr_fix_on(int fix);

/* hooks.c: the hook points features share (the race's tick and draw, the camera, the menus' tick) */
void __cdecl brr_before_tick(void);
void __cdecl brr_after_tick(void);
void __cdecl brr_before_draw(void);
void __cdecl brr_after_draw(void);
int brr_race_hooks_wanted(void);
int brr_camera_hook_wanted(void);
int brr_menu_tick_wanted(void);

/* interp.c */
void brr_interp_setup(void);
void brr_interp_close(void);
void brr_interp_after_tick(void);
void brr_interp_before_draw(void);
void brr_interp_after_draw(void);

#define FRAME_LIMIT_AUTO (-2)
#define DISPLAY_WINDOWED 0
#define DISPLAY_FULLSCREEN 1
#define DISPLAY_ASK 2

/* render.c (Phase 3c) */
extern int brr_renderer_active;
int brr_renderer_decide(int cnc_ddraw);
HMODULE brr_ddraw_module(void);
int brr_is_cnc_ddraw(HMODULE ddraw);
const uint8_t *brr_render_compose(int out_w, int out_h, int out_pitch);
/* full colour (render.c, 2026-11-15): the final picture in 32 bits (0x00RRGGBB), from the
 * game's palette, the sky smooth (sky.c); full screen asks DirectDraw for 32 bits (site dd_mode_bpp) */
extern int brr_full_colour;
extern int brr_contrast_now;              /* render.c: this picture gets the enhanced contrast */
uint32_t brr_contrast(uint32_t rgb);     /* render.c: a colour (0xRRGGBB) through its curve */
int brr_render_compose32(uint32_t *out, int out_w, int out_h, int out_pitch);
void brr_render_palette_check(void);
void brr_shade_census_setup(void);
void brr_shade_setup(void);
void brr_colour_anim(uint32_t ticks);
void __cdecl brr_hook_scn_commit(void);
void __cdecl brr_hook_scn_end(void);
extern int brr_modern_window;
void brr_shade_view_begin(void);
void brr_shade_table_check(void);            /* shade.c: the corner fractions for the shade table in use */
void brr_light_menu_model(void);             /* light.c: before each menu model (menu3d.c) */
void __cdecl brr_shade_list_drawn(void);  /* thunks.asm: after each view's list is painted */
const uint16_t *brr_shade_row(const uint8_t *pixel, int count);
extern int brr_shade_active;
void __cdecl brr_span_gouraud(void);
void __cdecl brr_span_gouraud_z(void);
void __cdecl brr_poly_light_smooth(void);
void brr_shade_census_report(void);
void brr_debug_every_frame(void);
void brr_debug_frame_shot(const uint32_t *picture, int width, int height, int pitch);
/* threads.c: work split into bands, on PATCHNT.DLL's threads when it's there (the Modern renderer) */
int brr_threads_bands(void);
int brr_threads_run(int bands, patchnt_band_fn fn, void *ctx);
void brr_threads_begin(int bands, patchnt_band_fn fn, void *ctx);  /* started, joined later */
void brr_threads_join(void);
/* hud.c: the race HUD on layers of its own */
extern int brr_hud_active;
int brr_hud_split(void);                    /* the HUD is ours in split screen (hud.c) */
/* pause.c: the pause's fixes and the END RACE? question, which hud.c draws */
void brr_pause_tick(void);
extern int brr_quit_open, brr_quit_choice, brr_quit_serial;  /* choice: 0 YES, 1 NO */
extern int brr_quit_ending;  /* YES chosen: the question stays up until the race has gone */
void brr_hud_setup(void);
void brr_hook_hud_draw(void);
void brr_hook_hud_icon(void);
void brr_hook_raw_name(void);              /* thunks.asm: site raw_name_call */
void brr_hook_splash_present(void);        /* thunks.asm: site splash_present */
void brr_hook_frame_message(void);         /* thunks.asm: site frame_message */
void __cdecl brr_splash_shown(void);       /* splash.c */
int __cdecl brr_splash_hold(void);
extern int brr_splash_on;                  /* the start-up splash is the game's picture (splash.c, render.c) */
void brr_hook_persp_setup(void);           /* thunks.asm: site persp_setup_hook */
void brr_hook_object_matrix(void);         /* thunks.asm: site tunnel_fade */
void brr_hook_menu_object(void);           /* thunks.asm: sites menu_models_* */
int __cdecl brr_menu3d_prepare(void);     /* menu3d.c, from it */
void __cdecl brr_menu3d_high_begin(void);
void __cdecl brr_menu3d_high_end(void);
void brr_menu3d_layout(int cw, int sy);   /* menu3d.c, from render.c's compose */
int brr_menu3d_compose_begin(const uint8_t *pic, int replaying);
void brr_menu3d_rows(uint32_t *out, int out_pitch, int y0, int y1, int lx, int ly, int cw, int sy,
                     const uint32_t *colours, int (*bg)(int x, int y));
int brr_menu_background_at(int mx, int my);  /* render.c */
extern uint32_t brr_menu3d_frame;
extern int brr_menu3d_go;
void __cdecl brr_tunnel_object(void);     /* tunnels.c */
void brr_hook_tunnel_section(void);        /* thunks.asm: sites tunnel_order_section, tunnel_order_mouth */
void brr_hook_tunnel_mouth(void);
int __cdecl brr_tunnel_near(const uint8_t *obj);  /* tunnels.c */
void brr_tunnel_camera(uint32_t record, int32_t *pos, int16_t *angles);  /* tunnels.c: [camera] tunnels */
extern volatile uint32_t brr_tunnel_go;
void brr_hook_display_list(void);          /* thunks.asm: site display_list_call */
void __cdecl brr_horizon_cull(void);       /* horizon.c */
void brr_hook_sound_nearest(void);         /* thunks.asm: site sound_nearest_first */
extern int32_t brr_ds_volumes[128];          /* sound.c: site ds_volume_curve */
extern int32_t brr_ds_pans[255];             /* sound.c: site ds_pan_curve */
#define SOUND_CHANNELS_MAX 32  /* sound.c: sites snd_* */
#define SOUND_N ((long)cfg.sound_channels)  /* [sound] channels, in the sound sites' formulas */
extern int32_t brr_snd_keep[SOUND_CHANNELS_MAX], brr_snd_data[SOUND_CHANNELS_MAX], brr_snd_busy[SOUND_CHANNELS_MAX];
extern uint8_t brr_snd_requests[SOUND_CHANNELS_MAX * 0x1B], brr_snd_channels[SOUND_CHANNELS_MAX * 0x1B];
extern void *brr_ds_buffers[SOUND_CHANNELS_MAX];
extern int brr_sound_debug_on;
void __cdecl brr_sound_debug(const int32_t *frame);
void brr_hook_ds_pan(void);                 /* thunks.asm: site ds_pan_curve */
void brr_sound_setup(void);
void brr_menu_sounds_tick(void);        /* sound.c: the Modern experience's menu sounds, each menu tick */
const char *__cdecl brr_sound_play_filter(const char *name);  /* site sound_play_entry */
void brr_hook_loop_load(void);             /* thunks.asm: site loop_load */
void brr_hook_loop_stop(void);             /* thunks.asm: sites loop_stop_* */
void brr_hook_loop_cut(void);              /* thunks.asm: site loop_cut */
void __cdecl brr_loop_load(int channel, uint8_t *data, int32_t length, const uint8_t *sample);  /* loops.c */
void __cdecl brr_loop_stop(int channel);
void __cdecl brr_loop_cut(int channel);
void brr_loops_tick(void);                 /* loops.c: each menu tick */
void brr_loops_summary(void);
extern uint32_t brr_horizon_records, brr_horizon_records_culled, brr_horizon_objects, brr_horizon_objects_culled;
extern int64_t brr_horizon_time, brr_horizon_frames, brr_horizon_draw_time;
void __cdecl brr_horizon_drawn(void);
int __cdecl brr_persp_setup(void);         /* persp.c */
extern uint32_t brr_persp_setup_original, brr_count_persp;
void brr_hook_persp_objects(void);         /* thunks.asm: site object_persp_setup */
void brr_hook_setup_read(void);            /* thunks.asm: sites object_persp_reset_* */
int __cdecl brr_persp_setup_objects(void); /* persp.c */
extern int32_t brr_persp_bias;             /* persp.c: sites object_persp_bias_* */
extern uint8_t *brr_texture_page;          /* persp.c: sites texture_alloc_*, texture_loaded */
void __cdecl brr_texture_loaded(uint8_t *page);
void brr_hook_texture_alloc(void);             /* sites texture_alloc_file, texture_alloc_entry */
void brr_hook_texture_loaded(void);            /* site texture_loaded */
void brr_hook_near_clip(void);                 /* site near_clip_entry */
int __cdecl brr_near_clip_check(void);         /* nearclip.c */
extern uint32_t brr_count_persp_objects, brr_count_persp_held, brr_count_persp_wrapped;
void brr_hook_sprite_scaled(void);
int brr_hud_overlay(const uint8_t *origin, int w, int h, void *out, int out_w, int out_h, int out_pitch,
                    int px, int py, int sx, int sy, const uint32_t *colours, int again);
int brr_hud_prepare(const uint8_t *origin, int w, int h, int out_w, int out_h, int out_pitch,
                    int px, int py, int sx, int sy, const uint32_t *colours, int again);
void brr_hud_rows(void *out, int y0, int y1);  /* after brr_hud_prepare: the HUD on those rows only (any thread) */
/* sky.c */
#define SKY_MARKER 255       /* the colour the game's sky bands are drawn in, with smooth_sky */
extern int brr_sky_active;
void __cdecl brr_sky_draw(int16_t *ground, int16_t *sky);
void brr_hook_sky_draw(void);
int brr_sky_begin(const uint8_t *picture, int pic_w, int pic_h, int pitch, int sx, int sy, int lx, int ly);
int brr_sky_view_of_row(int gy);
void brr_sky_span(uint32_t *out, int fx, int fy, int count, int i);
struct brr_sky_info {               /* a view's sky model, for [debug] shot_every (80 bytes) */
    int32_t ox, oy, width, height;  /* the view in the game's picture */
    double cx, cy, psx, psy, nx, ny, height_d, pitch;
};
int brr_sky_views(struct brr_sky_info *out, int max, int *layout);
int brr_render_shown(const uint8_t **pixels, int *w, int *h);
uint32_t __cdecl brr_render_mode(uint32_t windowed);
void brr_hook_dd_setup(void);
/* The draw distance: site render_view_entry (thunks.asm) draws each view with the
 * vision distance at 25 (the most the game's 64x64 visible-area grid holds; the game's own
 * limit is 22) and the texture distance at brr_draw_texture, then puts the player's own back */
extern uint32_t brr_draw_vision, brr_draw_texture;
#define DRAW_DISTANCE_GRID_MAX 25
#define DRAW_DISTANCE_FAR_MAX 60   /* keeps depths under 32,767 and the tables' sums in 32 bits */
#define BRR_RECORDS 8192           /* distance.c: the display list's landscape records and object nodes */
#define BRR_NODES 8192
extern uint8_t brr_records[], brr_nodes[];
extern uint32_t brr_record_limit;
extern uint32_t brr_edge_squares;            /* distance.c: squares added near the screen's sides */
extern int32_t brr_object_vision;           /* the squares objects are gathered from (site object_radius_vision) */
void brr_hook_render_view(void);

/* distance.c: the far passes beyond the grid (site landscape_walk_call) */
extern int brr_far_distance;
extern int brr_far_shift_x, brr_far_shift_z;
extern uint32_t brr_landscape_walk_fn, brr_landscape_walk_loop, brr_landscape_tables_fn;
uint32_t __cdecl brr_landscape_walk(void);
void brr_hook_landscape_walk(void);
uint32_t brr_call_landscape_walk(void);     /* thunks.asm: the game's walk, 0x41D5E4 */
void brr_call_landscape_tables(void);       /* the game's camera-space tables, 0x41D24C */
void brr_call_landscape_far_walk(void);     /* the walk's loop (0x41D618) on our grid */
/* The "Max" render resolution (render.c): site set_view_entry sends the game's
 * set_view (0x425F78) through brr_view_size, which enlarges the single-view 640x480 race view */
uint32_t __cdecl brr_view_size(uint32_t width, uint32_t height);
void brr_hook_set_view(void);
void brr_hook_sound_play(void);   /* site sound_play_entry: [sound] quiet_intros */
/* Split screen with the Modern renderer (render.c; sites split_resize, split_divider): the
 * two views as one picture, w x h, each view_h tall, the bottom one view_h rows down */
int brr_split_picture(int *w, int *h, int *view_h);
int __cdecl brr_split_resize_skip(void);
void __cdecl brr_split_divider(uint8_t *at, uint32_t count);
void brr_hook_split_resize(void);           /* thunks.asm: sites split_resize, split_divider */
void brr_hook_split_divider(void);
/* The 3D engine's reciprocal table (2^32 / n, 0x54A380) has 1,024 entries: spans up to 1,022
 * pixels, edges up to 1,023 rows. Ours has RECIPROCALS, and every reader is pointed at it (the
 * recip_* sites), so Max views can be up to RENDER_LIMIT_W x RENDER_LIMIT_H; a multiple of 16
 * wide (the engine's row stride and the 2D code's agree). */
#define RECIPROCALS 8192
#define RENDER_LIMIT_W 8176
#define RENDER_LIMIT_H 6132
extern uint32_t brr_reciprocals[RECIPROCALS];
extern int brr_view_max_w, brr_view_max_h;  /* the engine's buffers: 640x480, or Max's view */
extern int brr_widescreen;                  /* native widescreen decided (render.c) */
extern int32_t brr_proj_scale;
int __cdecl brr_landscape_width(int q);
void brr_hook_proj_scale(void);             /* thunks.asm: sites proj_scale_store, landscape_width */
void brr_hook_landscape_width(void);
void brr_backface(void);                   /* thunks.asm: [display] precise_3d or close_gaps */
void brr_project_x(void);
void brr_hook_lod(void);                   /* thunks.asm: site lod_select; render.c */
void brr_hook_fit_depth(void);              /* thunks.asm: site fit_depth */
int32_t __cdecl brr_lod_scale(int32_t depth);
extern int32_t brr_lod_depth;
extern uint32_t brr_close_ups_skipped;
const char *brr_model_name(const void *model);
void brr_hook_shading_threshold(void);
int __cdecl brr_shading_threshold(void);
extern uint32_t brr_count_unlit;
void brr_project_y(void);
extern uint32_t brr_count_project, brr_count_backface, brr_count_clip;
void brr_clip_t_x(void);
void brr_clip_t_y(void);
void brr_cull_margin(void);
void brr_shading_restore(void);
void brr_light_texture_vertex(void);  /* thunks.asm: site light_texture_vertex */
void brr_reciprocals_fill(void);
void brr_hook_sprite_rows(void);     /* thunks.asm: sites sprite_scale_rows and _columns */
void brr_hook_sprite_columns(void);
int __cdecl brr_render_before_present(void);  /* 1: it presented the frame itself */
void __cdecl brr_render_after_present(void);
uint32_t __cdecl brr_menu_mouse(void);
void brr_hook_menu_mouse(void);

/* music.c: the sound screen's CD volume, and thunks.asm's way in */
void __cdecl brr_sound_cd_draw(void);
void brr_sound_cd_action(void);
void brr_hook_sound_draw(void);

/* controller.c */
extern uint32_t brr_orig_joystick_to_keys;
void brr_controller_start(void);
void brr_controller_stop(void);
void __cdecl brr_before_joystick(void);
void brr_player2_menu_pad(void);           /* the menus' tick: player 2's pad on their vehicle and character turns */
void brr_hook_joystick(void);
int brr_controller_any_button(void);       /* a button on any pad or joystick, read now (splash.c) */

/* keys.c, and the menus' tick (hooks.c) */
extern uint32_t brr_orig_menu_hotspots;
void __cdecl brr_before_menu_hotspots(void);
void __cdecl brr_after_menu_hotspots(void);
void brr_keys_before_tick(void);
void brr_keys_after_tick(void);
int brr_key_held(int k);                   /* key-table index k down, as our hook saw it; -1 without it */
void brr_hook_menu_hotspots(void);

/* navwin.c, thunks.asm: the joystick menu navigation (the core: menunav.h) */
extern uint32_t brr_orig_hotspot_draw, brr_orig_sprite_draw, brr_orig_text_draw;
void brr_hook_hotspot_draw(void);              /* site hotspot_draw_call */
void brr_hook_label_draw(void);                /* site label_draw_call */
void brr_hook_face_draw(void);                 /* site faces_draw_call */
void brr_sound_sprite_down(void);              /* sites sound_button_*: frame base - step */
void brr_sound_sprite_up(void);                /* base + step */
void brr_sound_sprite_up2(void);               /* base + 2 x step */
void brr_knob_sprite(void);                    /* sites slider_knob_*: animation 1's frame */

/* music.c */
int brr_music_check(void);
void brr_music_start(void);
void __cdecl brr_music_reassert(void);
void brr_hook_music_check(void);

/* display.c */
extern uint32_t brr_display_windowed, brr_display_fullscreen, brr_display_prompt;
int __cdecl brr_display_choice(uint32_t depth);
int __cdecl brr_present_gdi(void);
BOOL WINAPI brr_set_menu(HWND window, HMENU menu);
HWND WINAPI brr_create_window(DWORD ex_style, LPCSTR class_name, LPCSTR title, DWORD style, int x, int y, int w,
                              int h, HWND parent, HMENU menu, HINSTANCE instance, LPVOID param);  /* site create_window_call */
void brr_hook_present(void);
extern int brr_gdi_present;
void brr_hook_display_choice(void);

/* clock.c: frame pacing, decided at the first frame */
extern int brr_cnc_ddraw, brr_vsync_active;
void __cdecl brr_before_present_window(void);
void brr_hook_present_window(void);
extern uint32_t brr_orig_present_window;
extern uint32_t brr_orig_music_check;

/* angles.c */
extern int brr_fine_angles_active;
void brr_fine_angles_before_draw(void);
void brr_fine_angles_after_draw(void);
void __cdecl brr_rotation_fine(uint32_t pitch, uint32_t yaw, uint32_t roll, int32_t *m, uint32_t *regs);
void brr_fine_camera_angles(uint32_t record, int16_t *angles);
void brr_fine_angles_report(void);
void brr_prove_fine_angles(void);
void brr_hook_rotation(void);
void __cdecl brr_call_rotation_original(uint32_t pitch, uint32_t yaw, uint32_t roll, int32_t *m, uint32_t *regs);

/* debug.c */
void brr_debug_setup(void);
void brr_debug_before_tick(void);
void brr_debug_before_draw(void);
void brr_debug_after_draw(void);
void brr_debug_end_of_draw(void);

/* thunks.asm */
void brr_hook_retrace(void);
void brr_hook_depth_clear(void);
void brr_hook_clock_read(void);
void brr_hook_race_tick(void);
void brr_hook_race_draw(void);
void brr_hook_cam4(void);
void brr_hook_camera_update(void);

/* camera.c */
void __cdecl brr_after_camera_update(uint32_t record);
void brr_camera_before_draw(void);
void brr_camera_restore(void);
void brr_mouse_before_tick(void);   /* camera.c: the camera's mouse movement, once per camera tick */
void brr_mouse_gather_hold(void);   /* camera.c: movement up to now doesn't count */

#endif
