/* The hook points several features share, each a list of what runs there, in order, and of
 * the features that use it; the hook's sites are patched when any of them wants it
 * (features.c: groups race_hooks, camera_hook, menu_tick_hook). A new feature that needs to
 * run at one of these points adds its function to the list here, and its wish to the users,
 * instead of editing another feature's code.
 *
 * The race's tick and draw: sites race_tick_callback, race_draw_callback, and the recording
 * playback's and the track preview's twins, through thunks.asm (brr_hook_race_tick and the
 * rest, which call these around the game's own routine). */
#include "brrfix.h"
#include "menunav.h"

extern int64_t brr_prof_draw, brr_prof_ticks;  /* clock.c: the clock log's split of a frame */
static int64_t prof_mark, waited_before;

static void (*const BEFORE_TICK[])(void) = {
    brr_debug_before_tick,      /* debug.c: scripted inputs and the write-set */
    brr_mouse_before_tick,      /* camera.c: the camera's mouse movement, once per camera tick */
};
static void (*const AFTER_TICK[])(void) = {
    brr_interp_after_tick,      /* interp.c: the trucks' and the follow camera's samples, the state log */
};
static void (*const BEFORE_DRAW[])(void) = {
    brr_fine_angles_before_draw,  /* angles.c: the finer rotation on (and the proof, once) */
    brr_camera_before_draw,     /* camera.c: the lean over 7 ticks, smoothing */
    brr_mouse_settle,           /* render.c: no mouse-camera jump at a race's start */
    brr_debug_before_draw,      /* debug.c */
    brr_interp_before_draw,     /* interp.c: the blend written into the records */
};
static void (*const AFTER_DRAW[])(void) = {
    brr_debug_after_draw,       /* debug.c: frame capture, before anything is put back */
    brr_interp_after_draw,      /* interp.c: the true values back, the camera log, the restore check */
    brr_camera_restore,         /* camera.c */
    brr_debug_end_of_draw,      /* debug.c: after every restore */
    brr_fine_angles_after_draw, /* angles.c: the game's own rotation again */
};

/* who wants the race's hooks */
static int interp_wants(void)
{
    return cfg.fix_interpolation || cfg.log_state || cfg.log_camera || cfg.check_restore || cfg.debug_dump_count > 0;
}
static int camera_wants(void)
{
    return cfg.camera_roll_fix || cfg.camera_smoothing > 0 || cfg.debug_hold_pitch || cfg.debug_hold_roll;
}
static int debug_wants(void)
{
    return cfg.debug_capture_frames > 0 || cfg.debug_input[0] || cfg.debug_writeset_frames > 0;
}
static int fine_angles_wants(void)
{
    return cfg.fine_angles || cfg.debug_prove_fine_angles;
}
static int mouse_wants(void)
{
    return (cfg.camera_mouse_per_tick || cfg.debug_log_mouse) && brr_renderer_active;
}
static int (*const RACE_USERS[])(void) = {interp_wants, camera_wants, debug_wants, fine_angles_wants, mouse_wants};

#define RUN(list) do { size_t i_; for (i_ = 0; i_ < sizeof list / sizeof list[0]; i_++) list[i_](); } while (0)

int brr_race_hooks_wanted(void)
{
    size_t i;
    for (i = 0; i < sizeof RACE_USERS / sizeof RACE_USERS[0]; i++)
        if (RACE_USERS[i]())
            return 1;
    return 0;
}

void __cdecl brr_before_tick(void)
{
    prof_mark = brr_qpc();
    RUN(BEFORE_TICK);
}

void __cdecl brr_after_tick(void)
{
    int64_t ticked = brr_qpc() - prof_mark;
    brr_prof_ticks += ticked;
    brr_frames_add(FT_TICKS, ticked);
    RUN(AFTER_TICK);
}

void __cdecl brr_before_draw(void)
{
    prof_mark = brr_draw_began = brr_qpc();
    waited_before = brr_paced_waited;
    RUN(BEFORE_DRAW);
}

void __cdecl brr_after_draw(void)
{
    brr_prof_draw += brr_qpc() - prof_mark - (brr_paced_waited - waited_before);  /* not the present's wait */
    brr_draw_began = 0;
    RUN(AFTER_DRAW);
}

/* The camera's update in the race draw (site camera_update_call: render_view's call of
 * camera_update; brr_after_camera_update, camera.c, then changes the drawn camera) */
int brr_camera_hook_wanted(void)
{
    return camera_wants() || cfg.fine_angles || cfg.debug_camera_at[0] || (cfg.camera_tunnels && brr_renderer_active);
}

/* The menus' tick (site menu_hotspots_call: run_screen_frame's per-tick call of
 * menu_hotspots_tick, with the game's own routine between these) */
static void (*const MENU_BEFORE[])(void) = {
    brr_player2_menu_pad,       /* controller.c: split screen's player 2 choosing with their own pad */
    nav_before_tick,            /* menunav.c: the joystick and arrow keys' navigation, as the key table really is */
    brr_keys_before_tick,       /* keys.c: our keyboard hook, one action per key press, the key log */
};
static void (*const MENU_AFTER[])(void) = {
    brr_keys_after_tick,        /* keys.c */
    nav_after_tick,             /* menunav.c: its answers, before the screen's tick reads them */
    brr_sound_cd_action,        /* music.c: the sound screen's CD volume, which Windows' tick doesn't take */
    brr_pause_tick,             /* pause.c: a race's pause and END RACE? */
    brr_menu_sounds_tick,       /* sound.c: the Modern experience's menu sounds; no Network or Modem */
    brr_loops_tick,             /* loops.c: loop points' start-ups written over, finishing loops ended */
};

/* Always: keys.c hides the number keys from the menus (the director, 2026-12-01) */
int brr_menu_tick_wanted(void)
{
    return 1;
}

void __cdecl brr_before_menu_hotspots(void)
{
    RUN(MENU_BEFORE);
}

void __cdecl brr_after_menu_hotspots(void)
{
    RUN(MENU_AFTER);
}
