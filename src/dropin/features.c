/* Which patch groups are on. Every site in data/dropin-patches.json belongs to a group (its
 * fix; dropin-build makes them FIX_<name> in fixes.h), and its group's rule here says, from the
 * settings and what patch.c has decided by the time it patches (the renderer, full colour, the
 * HUD...), whether the site is patched. A group that's off leaves its sites as they were in
 * 1996. Three groups are hook points that several features share (hooks.c): the race's
 * tick and draw, the camera's update and the menus' tick; each is installed when any of its
 * users wants it. dropin-build checks that every group has a rule. */
#include "brrfix.h"
#include "fixes.h"

/* The level being loaded or raced is NAME (level_name 0x44AF5A; level_load and race_load_assets
 * add an extension while they read it) */
static int level_is(const char *name)
{
    const char *level = (const char *)G_level_name;
    int i;
    for (i = 0; name[i]; i++)
        if ((level[i] & ~0x20) != (name[i] & ~0x20))
            return 0;
    return level[i] == 0 || level[i] == '.';
}

static int rule(int fix, int *known)
{
    *known = 1;
    switch (fix) {
    case FIX_vga: return cfg.fix_vga;
    case FIX_clock: return cfg.fix_clock;
    case FIX_cap: return cfg.fix_cap;
    case FIX_race_hooks: return brr_race_hooks_wanted();
    case FIX_camera_hook: return brr_camera_hook_wanted();
    case FIX_menu_tick_hook: return brr_menu_tick_wanted();
    case FIX_version: return cfg.show_version;
    /* always: joystick button 2 respots (controller.c); also the pads, and centring absent joysticks for the menu navigation */
    case FIX_controller: return 1;
    case FIX_cd_volume: return cfg.cd_volume;
    case FIX_display: return cfg.display_mode != DISPLAY_ASK;
    case FIX_present: return cfg.display_mode != DISPLAY_ASK || brr_renderer_active;  /* our window drawing, and the new renderer */
    case FIX_renderer: return brr_renderer_active;
    case FIX_renderer_resolution: return brr_renderer_active;  /* the Modern renderer chooses the size itself */
    case FIX_vsync: return cfg.vsync;
    case FIX_fine_angles: return cfg.fine_angles;
    case FIX_music: return cfg.music;
    case FIX_camera: return cfg.fix_camera;
    /* The game's switch between a window and full screen broke cnc-ddraw's window (director,
     * 2026-11-10); with Windows' own DirectDraw (Windows 95, 98 and ME) it works, so it stays
     * there, as in 1996 (director, 2026-11-22) */
    case FIX_mode_switch: return cfg.fix_mode_switch && brr_is_cnc_ddraw(brr_ddraw_module());
    /* the window's taskbar button and Alt+Tab entry on Windows 10 (director, 2026-12-03; display.c):
     * with cnc-ddraw, whose Direct3D 9 full screen handles the window; not Windows 95-ME's own DirectDraw */
    case FIX_taskbar: return brr_is_cnc_ddraw(brr_ddraw_module());
    case FIX_language: return cfg.language >= 1 && cfg.language <= 7;
    case FIX_resolution: return cfg.resolution_high;
    case FIX_credits: return 1;
    case FIX_render_max: return cfg.render_max && brr_renderer_active;
    case FIX_split_screen: return brr_renderer_active;  /* split screen's views as one picture (render.c) */
    case FIX_full_colour: return brr_full_colour;
    case FIX_sky: return brr_sky_active || brr_shade_active || brr_snap_wanted() || brr_light_wanted() || brr_weld_wanted();  /* the 3D view's start, for all five */
    case FIX_sun_light: return brr_light_wanted();
    case FIX_shading: return brr_shade_active;
    case FIX_hud: return brr_hud_active;
    case FIX_precise_3d: return cfg.precise_3d && brr_renderer_active;
    /* the facing tests in 64 bits; with solid joins, a polygon with gained corners that the near
     * clipper cut by its whole outline (weld.c, brr_weld_facing), so with close_gaps whatever
     * precise_3d says */
    case FIX_facing: return (cfg.precise_3d && brr_renderer_active) || brr_weld_wanted();
    case FIX_object_lighting: return cfg.object_lighting && brr_renderer_active;
    case FIX_sort_footprint: return cfg.sort_footprint && brr_renderer_active;
    case FIX_ground_perspective: return cfg.ground_perspective && brr_renderer_active;
    /* objects' textures from u/z with its fraction (persp.c; experimental) */
    case FIX_object_perspective: return cfg.object_perspective && brr_renderer_active;
    /* texture pages in 64 KB, so a texel index just past a page stays inside it (persp.c) */
    case FIX_texture_pages: return brr_renderer_active;
    case FIX_close_gaps: return cfg.close_gaps && brr_renderer_active;
    /* level pieces drawn on the multiple of 256, unless the Data tab's copies have them there (close_gaps
     * before solid joins: [debug] old_gaps) */
    case FIX_scenery_snap: return cfg.close_gaps && brr_renderer_active && !brr_data_gaps_everywhere && !brr_weld_wanted();
    /* barriers and blocks in straight runs, and tunnels, drawn joined (joins.c; experimental, the
     * Data tab); its hook also lights tunnel_order's near-sorted pieces as before (tunnels.c), and
     * draws the tunnel mouths, tunnel sections and ramps over their edges (close_gaps, joins.c).
     * With solid joins (weld.c) the pieces meet as they are, so only tunnel_order's part is left */
    case FIX_join_runs: return (cfg.data_tunnel_order
                                || (!brr_weld_wanted() && (cfg.data_join_runs || cfg.data_tunnel_joins || cfg.close_gaps)))
                               && brr_renderer_active;
    /* the tunnel the camera is in painted after the ground around it (tunnels.c; experimental) */
    case FIX_tunnel_order: return cfg.data_tunnel_order && brr_renderer_active;
    /* the menus' models drawn again at the final picture's resolution (menu3d.c) */
    case FIX_menu_models: return cfg.hires_menu_models && brr_renderer_active;
    /* the results screen's vehicles to one scale (menu3d.c) */
    case FIX_results_scale: return cfg.results_same_scale && brr_renderer_active;
    case FIX_data: return brr_data_active;  /* the game reads the Data tab's copies (datafix.c) */
    case FIX_distance_volume: return cfg.distance_volume;  /* both renderers */
    case FIX_stereo_pan: return cfg.stereo_pan;
    /* both experiences: a bugfix (the director, 2026-12-15; loops.c) */
    case FIX_loop_points: return cfg.loop_points;
    case FIX_sound_channels: return cfg.sound_channels > 8;
    case FIX_quiet_intros: return cfg.quiet_intros && brr_renderer_active;
    case FIX_distance_volume_order: return cfg.distance_volume || cfg.debug_sound_log;  /* the hook carries the sound log too */
    /* its cover assumes close_gaps' exact edges: the game's could fall short by pixels */
    /* horizon culling, the fog, the flat objects, smooth shading's side words drawn over (shade.c) */
    case FIX_display_list: return brr_horizon_wanted() || brr_fix_on(FIX_fog) == 1 || brr_flat_wanted() || brr_shade_active
                                  || brr_snap_wanted() || brr_weld_wanted();
    /* distance fog (fog.c): full colour's */
    case FIX_fog: return (cfg.fog || cfg.ground_lighting || cfg.ground_depth) && brr_full_colour;  /* the ground's pass (fog.c): the fog, ground lighting, the ground's depth */
    /* each ground record as the list is made (fog.c): for the ground's pass, and solid joins' ground pixels (weld.c) */
    case FIX_ground_cells: return brr_fix_on(FIX_fog) == 1 || brr_weld_wanted();
    case FIX_object_shading: return cfg.object_shading && brr_renderer_active;
    case FIX_object_detail: return (cfg.object_detail != 0 || cfg.debug_lod_log) && brr_renderer_active;
    case FIX_widescreen: return brr_widescreen && brr_fix_on(FIX_render_max) == 1;
    case FIX_wide_menus: return brr_fix_on(FIX_widescreen) == 1 && cfg.widescreen_menus;
    /* the start-up splash held (splash.c), and its widescreen version with the menus' (render.c) */
    case FIX_splash: return cfg.splash_seconds > 0 || brr_fix_on(FIX_wide_menus) == 1;
    case FIX_menu_pad: return cfg.menu_navigation;
    case FIX_menu_nav: return cfg.menu_navigation;  /* the selection (menunav.c) */
    /* the menu's mouse: the Modern renderer's mapping, or the joystick navigation's pointer */
    case FIX_menu_mouse: return brr_renderer_active || cfg.menu_navigation;
    case FIX_no_screenshot: return brr_renderer_active;  /* ours is to come (the director) */
    case FIX_draw_distance: return cfg.max_draw_distance > 0;  /* on unless max_draw_distance=0 */
    /* beyond the near pass's grid; also at 25 in widescreen, where the grid can't hold the
     * wider area (16:9 wants 24 squares either side at 25, it holds 18) and these fill the sides */
    case FIX_draw_distance_far:
        return cfg.max_draw_distance > DRAW_DISTANCE_GRID_MAX
            || (cfg.max_draw_distance == DRAW_DISTANCE_GRID_MAX && brr_widescreen);
    case FIX_big_lists: return brr_renderer_active;
    /* both renderers (and Windows 95, 98 and ME): broken 3D models that can crash the game, corrected
     * as they load ([data] model_fixes, the Data tab, on by default) */
    case FIX_content: return cfg.data_model_fixes;
    /* Derek's hair and Georgio's hat in the driver's colour ([data] hair_colours, the Data tab:
     * datafix.c's copies of the heads, then sites head_slot_* pick them; brr_head_slot checks the
     * copies are in use and loaded) */
    case FIX_head_colours: return cfg.data_hair_colours && brr_renderer_active;
    /* The palms' grey bases on grass ([data] hawaii_palms, the Data tab): Hawaii's and Australia's;
     * CITY2's palms are the same files on paving, so only while CHOPPER3's or CITY1's are loading
     * (content patches only, no sites) */
    case FIX_hawaii_palms: return cfg.data_hawaii_palms && brr_renderer_active && (level_is("CHOPPER3") || level_is("CITY1"));
    /* Egypt's palms' dark red bases ([data] egypt, with its ground's squares under the rocks, a
     * data fix: the director, 2026-12-14); Egypt's palm files are its own */
    case FIX_egypt_palms: return cfg.data_egypt && brr_renderer_active && level_is("RUF2");
    /* finished computer trucks move when hit ([fixes] finished_trucks, finish.c): the Modern
     * experience's only (the director, 2026-12-11) */
    case FIX_finished_trucks: return cfg.fix_finished_trucks && brr_renderer_active;
    /* every palette entry the game's, none kept for Windows' 20 static colours ([display]
     * full_palette; the director, 2026-12-15): the Modern renderer reads the palette itself */
    case FIX_full_palette: return cfg.full_palette && brr_renderer_active;
    /* the content patches' and the flat objects' hook */
    case FIX_model_link: return cfg.data_model_fixes || brr_flat_wanted() || ((cfg.data_hawaii_palms || cfg.data_egypt) && brr_renderer_active)
                                || (cfg.sort_footprint && brr_renderer_active);
    /* signs' posts drawn before their panels, so they stay behind them at any distance (content
     * patches only, made by model-check --write-order; with Better draw order) */
    case FIX_sign_order: return cfg.sort_footprint && brr_renderer_active;
    /* vehicles' logos drawn after the body polygons just behind them, so the body doesn't show
     * through a logo at a distance (the same) */
    case FIX_decal_order: return cfg.sort_footprint && brr_renderer_active;
    /* a single race's results go back to the globe ([controller] globe_after_race; the Modern
     * experience's since 2026-12-14, the director: not offered with the 1996 experience) */
    case FIX_globe_after_race: return cfg.globe_after_race && brr_renderer_active;
    /* corners worked out again as model_op_vertices finishes: solid joins' shared corners from their
     * one place (weld.c), or before them ([debug] old_gaps) snapped together (snap.c) */
    case FIX_corner_ops: return brr_snap_wanted() || brr_weld_wanted();
    /* polygons drawn with the corners along their edges (weld.c; [display] close_gaps) */
    case FIX_solid_joins: return brr_weld_wanted();
    /* the Modern renderer's safety net: polygons the game's near clipper would hang or crash on (nearclip.c) */
    case FIX_near_clip: return brr_renderer_active;
    case FIX_demo_length: return cfg.debug_demo_ticks > 0;  /* tests: a longer attract demo */
    }
    *known = 0;
    return 0;
}

/* 1: patch the group's sites; 0: leave them; -1: no rule (nothing at all is then patched) */
int brr_fix_on(int fix)
{
    int known, on = rule(fix, &known);
    return known ? on != 0 : -1;
}
