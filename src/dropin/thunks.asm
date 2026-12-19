; Register-preserving entry points between the game's Watcom code and our C code.
; Watcom callers expect every register except EAX to survive a call; our C code
; (cdecl) only preserves EBX, ESI, EDI and EBP, so each thunk saves the rest.
; Open Watcom assembler (wasm); 386 instructions only.
        .386
        .model  flat
        include gamesyms.inc            ; the game's names (python3 brr.py game-symbols)

        extrn   _brr_timer_start:near
        extrn   _brr_timer_stop:near
        extrn   _brr_clock_read:near
        extrn   _brr_retrace:near
        extrn   _brr_before_tick:near
        extrn   _brr_after_tick:near
        extrn   _brr_before_draw:near
        extrn   _brr_after_draw:near
        extrn   _brr_after_camera_update:near
        extrn   _brr_rotation_fine:near
        extrn   _brr_timer_count:dword
        extrn   _brr_reciprocals:dword
        extrn   _brr_proj_scale:dword
        extrn   _brr_count_project:dword
        extrn   _brr_count_backface:dword, _brr_weld_rings:dword
        extrn   _brr_count_clip:dword
        extrn   _brr_count_unlit:dword
        extrn   _brr_shading_threshold:near
        extrn   _brr_lod_select:near
        extrn   _brr_lod_scale:near
        extrn   _brr_landscape_width:near
        extrn   _brr_hud_begin:near
        extrn   _brr_hud_end:near
        extrn   _brr_hud_sprite:near
        extrn   _brr_hud_drawing:dword
        extrn   _brr_orig_hud_draw:dword
        extrn   _brr_orig_hud_icon:dword
        extrn   _brr_raw_loaded:near
        extrn   _brr_splash_shown:near
        extrn   _brr_splash_hold:near
        extrn   _brr_persp_setup:near
        extrn   _brr_persp_setup_original:dword
        extrn   _brr_persp_setup_objects:near
        extrn   _brr_persp_bias:dword
        extrn   _brr_tunnel_near:near
        extrn   _brr_tunnel_go:dword
        extrn   _brr_horizon_cull:near
        extrn   _brr_horizon_drawn:near
        extrn   _brr_join_stretch:near
        extrn   _brr_menu3d_prepare:near
        extrn   _brr_menu3d_high_begin:near
        extrn   _brr_menu3d_high_end:near
        extrn   _brr_menu3d_go:dword
        extrn   _brr_results_radius:near
        extrn   _brr_results_column:dword
        extrn   _brr_sound_debug:near
        extrn   _brr_sound_debug_on:dword
        extrn   _brr_ds_pans:dword
        extrn   _brr_loop_load:near, _brr_loop_stop:near, _brr_loop_cut:near
        extrn   _brr_orig_race_tick:dword
        extrn   _brr_orig_race_draw:dword
        extrn   _brr_orig_playback_tick:dword
        extrn   _brr_orig_playback_draw:dword
        extrn   _brr_orig_preview_tick:dword
        extrn   _brr_orig_preview_draw:dword
        extrn   _brr_orig_camera_update:dword
        extrn   _brr_fine_angles_active:dword
        ; trampolines.asm (generated): each runs the instructions its site replaced, then goes on in the game
        extrn   _brr_tramp_present:near, _brr_tramp_set_view:near, _brr_tramp_dd_setup:near
        extrn   _brr_tramp_sound_play:near, _brr_sound_play_filter:near
        extrn   _brr_tramp_render_view:near, _brr_tramp_sprite_scaled:near, _brr_tramp_rotation:near
        extrn   _brr_tramp_split_resize:near, _brr_tramp_shadow_polygon:near
        extrn   _brr_before_present_window:near
        extrn   _brr_display_choice:near
        extrn   _brr_before_joystick:near
        extrn   _brr_orig_joystick_to_keys:dword
        extrn   _brr_before_menu_hotspots:near
        extrn   _brr_after_menu_hotspots:near
        extrn   _brr_orig_menu_hotspots:dword
        extrn   _brr_orig_hotspot_draw:dword
        extrn   _brr_orig_text_draw:dword
        extrn   _brr_orig_font_char:dword, _nav_font_at:near
        extrn   _nav_label_font:near
        extrn   _brr_orig_sprite_draw:dword
        extrn   _nav_sprite_frame:near
        public  _brr_sound_sprite_down, _brr_sound_sprite_up, _brr_sound_sprite_up2, _brr_knob_sprite
        extrn   _brr_sound_cd_draw:near
        public  _brr_hook_sound_draw
        extrn   _nav_before_draw:near
        extrn   _nav_after_draw:near
        public  _brr_hook_hotspot_draw, _brr_hook_label_draw, _brr_hook_face_draw
        extrn   _brr_present_gdi:near
        extrn   _brr_gdi_present:dword
        extrn   _brr_display_windowed:dword
        extrn   _brr_display_fullscreen:dword
        extrn   _brr_display_prompt:dword
        extrn   _brr_orig_present_window:dword
        extrn   _brr_render_before_present:near
        extrn   _brr_sky_draw:near
        extrn   _brr_mark:near
        extrn   _brr_render_after_present:near
        extrn   _brr_menu_mouse:near
        extrn   _brr_music_reassert:near
        extrn   _brr_render_mode:near
        extrn   _brr_orig_music_check:dword
        extrn   _brr_draw_vision:dword
        extrn   _brr_draw_texture:dword
        extrn   _brr_landscape_walk:near
        extrn   _brr_landscape_walk_fn:dword
        extrn   _brr_landscape_walk_loop:dword
        extrn   _brr_landscape_tables_fn:dword
        extrn   _brr_credit_text:near
        extrn   _brr_view_size:near
        extrn   _brr_orig_credit_lookup:dword
        extrn   _brr_shade_lo:dword
        extrn   _brr_shade_hi:dword
        extrn   _brr_shade_side_off:dword
        extrn   _brr_shade_delta:dword, _brr_shade_depths_delta:dword
        extrn   _brr_shade_vertex_delta:dword
        extrn   _brr_light_level_fn:dword
        extrn   _brr_menu_pad_commit:near
        extrn   _brr_menu_pad_append:near

        public  _brr_TIMER_Init, _brr_TIMER_Shutdown, _brr_TIMER_Handler
        public  _brr_hook_clock_read, _brr_hook_retrace, _brr_hook_race_tick
        public  _brr_hook_race_draw, _brr_hook_camera_update, _brr_hook_rotation
        public  _brr_hook_playback_tick, _brr_hook_playback_draw
        public  _brr_hook_preview_tick, _brr_hook_preview_draw
        public  _brr_call_rotation_original
        public  _brr_hook_cam4, _brr_hook_present_window
        public  _brr_hook_display_choice, _brr_hook_present, _brr_hook_joystick
        public  _brr_hook_menu_hotspots, _brr_hook_menu_mouse, _brr_hook_music_check
        public  _brr_hook_dd_setup, _brr_hook_render_view, _brr_hook_landscape_walk
        public  _brr_hook_sky_draw
        public  _brr_call_landscape_walk, _brr_call_landscape_tables, _brr_call_landscape_far_walk
        public  _brr_hook_credit_lookup, _brr_hook_set_view, _brr_hook_sound_play
        public  _brr_span_gouraud, _brr_span_gouraud_z, _brr_poly_light_smooth
        public  _brr_hook_scn_commit, _brr_hook_scn_end
        public  _brr_hook_sprite_rows, _brr_hook_sprite_columns
        public  _brr_hook_hud_draw, _brr_hook_hud_icon, _brr_hook_sprite_scaled
        public  _brr_hook_raw_name, _brr_hook_persp_setup, _brr_hook_scenery_pos, _brr_hook_display_list
        public  _brr_hook_object_matrix, _brr_hook_menu_object
        public  _brr_hook_results_vehicle, _brr_hook_results_radius, _brr_hook_sample_path
        public  _brr_hook_demo_courses, _brr_hook_add_cell, _brr_hook_fade_detail
        public  _brr_hook_persp_objects, _brr_hook_setup_read
        public  _brr_hook_tunnel_section, _brr_hook_tunnel_mouth
        public  _brr_hook_splash_present, _brr_hook_frame_message
        public  _brr_hook_sound_nearest, _brr_hook_ds_pan
        public  _brr_hook_loop_load, _brr_hook_loop_stop, _brr_hook_loop_cut
        public  _brr_hook_proj_scale, _brr_hook_landscape_width
        public  _brr_backface, _brr_clip_t_x, _brr_clip_t_y, _brr_cull_margin, _brr_shading_restore
        public  _brr_light_texture_vertex
        public  _brr_hook_head_race, _brr_hook_head_preview, _brr_hook_head_jeep
        extrn   _brr_head_slot:near
        public  _brr_hook_finished_tick, _brr_hook_finished_hit, _brr_hook_finished_controls
        extrn   _brr_finished_tick:near, _brr_finished_hit_type:near
        public  _brr_project_x, _brr_project_y, _brr_hook_shading_threshold, _brr_hook_lod
        public  _brr_hook_fit_depth, _brr_hook_model_link
        public  _brr_hook_split_resize, _brr_hook_split_divider
        public  _brr_hook_texture_alloc, _brr_hook_texture_loaded, _brr_hook_near_clip
        extrn   _brr_near_clip_check:near
        extrn   _brr_texture_page:dword, _brr_texture_loaded:near
        extrn   _brr_split_resize_skip:near, _brr_split_divider:near
        extrn   _brr_content_model:near, _brr_flat_linked:near
        extrn   _brr_data_sample_path:near
        extrn   _brr_data_courses_added:dword
        extrn   _brr_fog_cell:near, _brr_fog_pass:near, _brr_fog_drawn:near, _brr_shade_list_drawn:near
        extrn   _brr_flat_nodes:near
        public  _brr_hook_corner_entry, _brr_hook_corner_exit, _brr_hook_corner_behind, _brr_hook_results_next
        extrn   _brr_snap_op:near, _brr_snap_begin:near, _brr_snap_end:near
        extrn   _brr_snap_op_at:dword
        public  _brr_hook_weld_flat, _brr_hook_weld_textured, _brr_hook_weld_stipple
        public  _brr_op_texels_fine, _brr_op_texels_back
        extrn   _brr_weld_op:near, _brr_weld_split:near, _brr_weld_list_begin:near, _brr_weld_list_end:near, _brr_weld_facing:near
        extrn   _brr_weld_op_at:dword, _brr_weld_hash:byte
        extrn   _brr_fog_fade_add:dword
        extrn   _brr_stamp_live:dword, _brr_stamp_node:near
        public  _brr_hook_light_sun, _brr_hook_shadow_polygon
        extrn   _brr_vehicle_shadows_now:dword
        extrn   _brr_light_on:dword, _brr_light_sun:near

        .code

; The game's TIMER.DLL exports, which PATCH.DLL provides (named in dropin_build.py's linker directives).
; TIMER_Init_ takes hInstance in EAX.
_brr_TIMER_Init:
        push    ecx
        push    edx
        push    eax
        call    _brr_timer_start
        add     esp, 4
        pop     edx
        pop     ecx
        ret

_brr_TIMER_Shutdown:
        push    ecx
        push    edx
        call    _brr_timer_stop
        pop     edx
        pop     ecx
        ret

; The original's exported multimedia-timer callback (__stdcall, 5 arguments).
_brr_TIMER_Handler:
        lock inc dword ptr [_brr_timer_count]
        ret     20

; Patch targets.
_brr_hook_clock_read:                   ; returns the count in EAX (the game uses AX)
        push    ecx
        push    edx
        call    _brr_clock_read
        pop     edx
        pop     ecx
        ret

_brr_hook_retrace:                      ; reached by JMP from vga_wait_retrace
        pushad
        call    _brr_retrace
        popad
        ret

_brr_hook_race_tick:
        pushad
        call    _brr_before_tick
        popad
        call    dword ptr [_brr_orig_race_tick]
        pushad
        call    _brr_after_tick
        popad
        ret

_brr_hook_race_draw:
        pushad
        call    _brr_before_draw
        popad
        call    dword ptr [_brr_orig_race_draw]
        pushad
        call    _brr_after_draw
        popad
        ret

; "Load Recording" playback (screen 0x83): its tick and draw, wrapped like the race's
_brr_hook_playback_tick:
        pushad
        call    _brr_before_tick
        popad
        call    dword ptr [_brr_orig_playback_tick]
        pushad
        call    _brr_after_tick
        popad
        ret

_brr_hook_playback_draw:
        pushad
        call    _brr_before_draw
        popad
        call    dword ptr [_brr_orig_playback_draw]
        pushad
        call    _brr_after_draw
        popad
        ret

; Track select's View (screen 0x10, track_preview: the helicopter flyover): its tick and draw,
; wrapped like the race's, for interpolation and the mouse's first second
_brr_hook_preview_tick:
        pushad
        call    _brr_before_tick
        popad
        call    dword ptr [_brr_orig_preview_tick]
        pushad
        call    _brr_after_tick
        popad
        ret

_brr_hook_preview_draw:
        pushad
        call    _brr_before_draw
        popad
        call    dword ptr [_brr_orig_preview_draw]
        pushad
        call    _brr_after_draw
        popad
        ret

; render_view's call to camera_update (record in EAX; its result in EAX is used).
_brr_hook_camera_update:
        push    eax
        call    dword ptr [_brr_orig_camera_update]
        pushad
        push    dword ptr [esp + 32]
        call    _brr_after_camera_update
        add     esp, 4
        popad
        add     esp, 4
        ret

; FUN_00446670 (the 3D engine's rotation-matrix builder) is entered by a JMP to here.
; EAX pitch, EBX yaw, ECX roll (low 16 bits), EBP the 3x3 matrix to fill. During the race
; draw with fine angles on, our C version builds it; otherwise the original runs.
_brr_hook_rotation:
        cmp     dword ptr [_brr_fine_angles_active], 0
        je      _brr_tramp_rotation
        push    edi
        push    esi
        sub     esp, 16                 ; regs[4]: what the original leaves in EAX..EDX
        mov     esi, esp
        push    esi
        push    ebp
        push    ecx
        push    ebx
        push    eax
        call    _brr_rotation_fine
        add     esp, 20
        mov     eax, [esp]
        mov     ebx, [esp + 4]
        mov     ecx, [esp + 8]
        mov     edx, [esp + 12]
        add     esp, 16
        pop     esi
        pop     edi
        ret

; void brr_call_rotation_original(pitch, yaw, roll, int32_t *m, uint32_t *regs): for the proof
_brr_call_rotation_original:
        push    ebp
        push    ebx
        push    esi
        push    edi
        mov     eax, [esp + 20]
        mov     ebx, [esp + 24]
        mov     ecx, [esp + 28]
        mov     ebp, [esp + 32]
        call    _brr_tramp_rotation         ; the original routine
        mov     esi, [esp + 36]
        mov     [esi], eax
        mov     [esi + 4], ebx
        mov     [esi + 8], ecx
        mov     [esi + 12], edx
        pop     edi
        pop     esi
        pop     ebx
        pop     ebp
        ret

; The present's call to the windowed blit (0x42CD2C): wait for the vertical blank first
; if vsync is on, then continue into the original routine (it returns to the present).
_brr_hook_present_window:
        pushad
        call    _brr_before_present_window
        popad
        jmp     dword ptr [_brr_orig_present_window]

; WinMain's colour-depth test (CMP EDI,8; JZ at 0x4010E9) calls here instead, with
; EDI = the desktop's bits per pixel x planes. Continue WinMain where brr_display_choice
; says (EAX is free on all three paths).
_brr_hook_display_choice:
        pushad
        push    edi
        call    _brr_display_choice
        add     esp, 4
        mov     [esp + 28], eax         ; into the saved EAX
        popad
        add     esp, 4                  ; drop the return address
        test    eax, eax
        jz      display_windowed
        dec     eax
        jz      display_fullscreen
        jmp     dword ptr [_brr_display_prompt]
display_windowed:
        jmp     dword ptr [_brr_display_windowed]
display_fullscreen:
        jmp     dword ptr [_brr_display_fullscreen]

; The present (0x42CE78) is entered by a JMP to here. First the menus' scaling may put our
; picture in its place (render.c); then, in a window on a desktop that isn't 256 colours,
; brr_present_gdi draws the frame (the present returns 1); otherwise the original runs,
; called as a subroutine (it takes no stack arguments and ends with a plain RET); finally
; the game's buffer is put back. EAX is the present's result throughout.
_brr_hook_present:
        pushad
        call    _brr_render_before_present
        mov     [esp + 28], eax                 ; EAX after POPAD: 1 = presented in full colour
        popad
        test    eax, eax
        jz      present_not_done
        mov     eax, 1
        jmp     present_done
present_not_done:
        cmp     dword ptr [_brr_gdi_present], 0
        je      present_game
        pushad
        call    _brr_present_gdi
        mov     [esp + 28], eax
        popad
        test    eax, eax
        jz      present_game
        mov     eax, 1
        jmp     present_done
present_game:
        call    _brr_tramp_present              ; the original, as a subroutine
present_done:
        pushad
        call    _brr_render_after_present
        popad
        ret

; Site sky_draw_call (render_view, 0x4176F6): CALL sky_draw(ground, sky), stdcall, with the
; game's code keeping every register but EAX. brr_sky_draw (cdecl) records the view and calls it.
; brr_mark (frametime.c) times the frame's stages: 2 the sky, 3 what follows it.
_brr_hook_sky_draw:
        pushad
        push    2
        call    _brr_mark
        add     esp, 4
        popad
        push    ecx
        push    edx
        push    dword ptr [esp + 16]            ; sky
        push    dword ptr [esp + 16]            ; ground
        call    _brr_sky_draw
        add     esp, 8
        pop     edx
        pop     ecx
        pushad
        push    3
        call    _brr_mark
        add     esp, 4
        popad
        ret     8

; Site scn_commit_call: scn_load's CALL menu_hotspot_commit (0x427FAC, which keeps EBX, ECX
; and EDX): the game's commit, then brr_menu_pad_commit(the count before it)
_brr_hook_scn_commit:
        push    ecx
        push    edx
        movsx   eax, word ptr ds:[G_menu_hotspot_count]
        push    eax
        mov     eax, G_menu_hotspot_commit
        call    eax
        call    _brr_menu_pad_commit
        add     esp, 4
        pop     edx
        pop     ecx
        ret

; Site scn_end_call: scn_load's last call, menu_background_save (0x412EAC): our twins are
; added first, then the game's routine runs as before (a tail jump)
_brr_hook_scn_end:
        push    ecx
        push    edx
        call    _brr_menu_pad_append
        pop     edx
        pop     ecx
        mov     eax, G_menu_background_save
        jmp     eax

; Site menu_mouse (0x4274FC's mapping of the mouse into the menu): CX = the menu's x and
; BX = its y for the stores that follow; EAX is free there, EDX must survive.
_brr_hook_menu_mouse:
        push    edx
        call    _brr_menu_mouse
        pop     edx
        mov     ecx, eax
        shr     eax, 16
        mov     ebx, eax
        ret

; Site hotspot_draw_call: menu_draw_group's CALL menu_hotspot_draw (0x427C7C, the hotspot's
; index in AX, which keeps EBX, ECX and EDX): the joystick menu navigation's notes either
; side of it (menunav.c: what was drawn, the selected item's font or frame, where its text
; ends). Every register is kept.
_brr_hook_hotspot_draw:
        push    eax
        pushad
        movsx   eax, ax
        push    eax
        call    _nav_before_draw
        add     esp, 4
        popad
        call    dword ptr [_brr_orig_hotspot_draw]
        pushad
        movsx   eax, word ptr [esp + 32]
        push    eax
        call    _nav_after_draw
        add     esp, 4
        popad
        add     esp, 4
        ret

; Site label_draw_call: joystick_options_draw_type's CALL text_draw (0x4124A0; EAX the text,
; EDX 0, EBX 0x7FFF, text_x and text_y already set): nav_label_font gives the label its line's
; font (menunav.c), then text_draw, returning to the game's caller. Every register is kept.
_brr_hook_label_draw:
        pushad
        call    _nav_label_font
        popad
        jmp     dword ptr [_brr_orig_text_draw]

; Site faces_draw_call: network_draw's CALL font_draw_sprite_char (0x412918) of a player-count
; face (EAX the character, EDX the font: text_font, as the last script text left it; EBX x, ECX
; y): nav_font_at gives it the font of the row it's in (menunav.c), then font_draw_sprite_char,
; returning to the game's caller. Every register but EDX as the game's call had them.
_brr_hook_face_draw:
        pushad
        cld
        push    edx
        push    ecx
        push    ebx
        call    _nav_font_at
        add     esp, 12
        mov     dword ptr [esp + 20], eax       ; pushad's EDX
        popad
        jmp     dword ptr [_brr_orig_font_char]

; sound_options_draw's CALL sprite_draw (0x426D48) of a button (EDX its frame, EBX x, ECX y;
; sites sound_button_*): the frame nav_sprite_frame gives (its step of the screen's animation
; kept in the joystick's selection, menunav.c), then sprite_draw. Each entry is how the
; button's frame follows the step; _brr_knob_sprite (sites slider_knob_*: the display and
; damage screens' knobs, drawn from animation 1's frame) passes 0.
_brr_knob_sprite:
        push    0
        jmp     short sound_sprite
_brr_sound_sprite_down:
        push    -1
        jmp     short sound_sprite
_brr_sound_sprite_up:
        push    1
        jmp     short sound_sprite
_brr_sound_sprite_up2:
        push    2
sound_sprite:
        pushad
        push    dword ptr [esp + 32]
        push    ecx
        push    ebx
        movsx   edx, dx
        push    edx
        call    _nav_sprite_frame
        add     esp, 16
        mov     [esp + 20], eax
        popad
        add     esp, 4
        jmp     dword ptr [_brr_orig_sprite_draw]

; sound_options_draw's CALL menu_draw_group with EAX 1 (0x40B020; site sound_cd_draw): the CD
; volume's -, + and level first (music.c), then groups 1 and 21 (the CD's name), as DOS's
; sound_options_draw does. menu_draw_group (0x427DD8) takes the group in EAX; what follows the
; site (present, then the pops) needs no register kept.
_brr_hook_sound_draw:
        pushad
        call    _brr_sound_cd_draw
        popad
        mov     eax, 1
        mov     edx, G_menu_draw_group
        call    edx
        mov     eax, 15h
        mov     edx, G_menu_draw_group
        jmp     edx

; run_screen_frame's call to joystick_to_keys (0x428D1D): the pad's state goes into
; the game's joystick variables first, then the original runs.
_brr_hook_joystick:
        pushad
        call    _brr_before_joystick
        popad
        jmp     dword ptr [_brr_orig_joystick_to_keys]

; run_screen_frame's per-tick call to menu_hotspots_tick (0x428D31): our code before
; and after it (keys.c); the original runs in between, unchanged. DL is the frame's
; tick counter, so every register is kept.
_brr_hook_menu_hotspots:
        pushad
        call    _brr_before_menu_hotspots
        popad
        call    dword ptr [_brr_orig_menu_hotspots]
        pushad
        call    _brr_after_menu_hotspots
        popad
        ret

; WinMain's call to its music check (0x409F00), just after the DirectDraw set-up: put our
; mciSendCommandA back in the import slot (cnc-ddraw's hooks replace it), then run the check.
_brr_hook_music_check:
        pushad
        call    _brr_music_reassert
        popad
        jmp     dword ptr [_brr_orig_music_check]

; set_view (0x425F78; width in EAX, height in EDX) is entered by a JMP to here (site
; set_view_entry): brr_view_size may give a bigger race view (render.c, Max). Then set_view's
; first instructions (replaced by the JMP) and on, through its trampoline. set_view itself
; changes EAX and EDX.
_brr_hook_set_view:
        push    ecx
        push    edx
        push    eax
        call    _brr_view_size
        add     esp, 8
        pop     ecx
        mov     edx, eax
        shr     edx, 16
        and     eax, 0FFFFh
        jmp     _brr_tramp_set_view

; sound_play_sample (0x415A28; the sample's name in EAX; keeps every register but EAX) is entered
; by a JMP to here (site sound_play_entry, [sound] quiet_intros, the Modern experience):
; brr_sound_play_filter (sound.c) gives the name to play (the soft click in place of the game's
; own sounds around a course's spoken introduction), or 0 for nothing; then sound_play_sample's
; first instructions (replaced by the JMP) and on, through its trampoline, with that name.
_brr_hook_sound_play:
        push    ecx
        push    edx
        push    eax
        call    _brr_sound_play_filter
        add     esp, 4
        pop     edx
        pop     ecx
        test    eax, eax
        jz      sound_play_skip
        jmp     _brr_tramp_sound_play
sound_play_skip:
        ret

; ---- The 3D engine's maths at any resolution ([display] precise_3d; KNOWLEDGE "Exact 3D maths") ----
; The engine was written for 320x200 and 640x480, where its 32-bit products never overflowed.
; Projection scales grow with the picture's height (1,536 at 1,440 rows), so they do now.

; Sites project_x and project_y (model_op_vertices 0x4413B0, 0x4413C5: IMUL EAX,[scale]; CDQ,
; before IDIV by the depth): the product in EDX:EAX. x and y are view space x 256, so the game's
; 32-bit product overflowed for corners more than about 10.7 squares to the side at 1,440 rows
; (32 at 640x480). The quotient stays within 3.4 million (|x| < 2^23, scale < 6,600, depth >=
; 16,384): the IDIV can't overflow. Each product that wouldn't fit 32 bits is counted (OF).
_brr_project_x:
        imul    dword ptr ds:[G_proj_scale_x]
        jno     px_ok
        inc     dword ptr [_brr_count_project]
px_ok:
        ret

_brr_project_y:
        imul    dword ptr ds:[G_proj_scale_y]
        jno     py_ok
        inc     dword ptr [_brr_count_project]
py_ok:
        ret

; Sites backface_model (poly_cull_outcodes 0x445C19) and backface_polygon (poly_cull_visible
; 0x445E39): the screen cross product (x1 - x0)(y2 - y0) - (x2 - x0)(y1 - y0), whose sign drops
; back faces, in 64 bits. On entry, as at the site: EAX = x2 - x0, EDX = y1 - y0, EDI = x1,
; EBX = x0, ECX = y0, ESI = the third vertex (y at +0Ch). Leaves SF the result's sign for the
; game's JS; EAX, EBX, EDX and EDI are reloaded after it. While a level has polygons with gained
; corners (solid joins, brr_weld_rings), brr_weld_facing (weld.c) may answer instead: a ring the
; near clipper started again that holds one faces as its whole outline does, as its first three
; corners can then lie in a line.
_brr_backface:
        sub     edi, ebx
        mov     ebx, dword ptr [esi + 0Ch]
        sub     ebx, ecx
        imul    edx
        push    edx
        push    eax
        mov     eax, edi
        imul    ebx
        sub     eax, dword ptr [esp]
        sbb     edx, dword ptr [esp + 4]
        lea     esp, [esp + 8]
        mov     edi, edx                        ; the game's 32-bit result is EAX: counted when
        xor     edi, eax                        ; its sign differs from the true one's
        jns     bf_same
        inc     dword ptr [_brr_count_backface]
bf_same:
        cmp     dword ptr [_brr_weld_rings], 0
        jne     bf_ring
bf_sign:
        test    edx, edx                        ; SF: the true sign, for the game's JS
        mov     edi, edx
        ret
bf_ring:
        pushad
        cld
        push    edx
        push    esi
        call    _brr_weld_facing
        add     esp, 8
        mov     dword ptr [esp + 20], eax       ; pushad's EDX: the sign to go by
        popad
        jmp     bf_sign

; Sites clip_x_t (clip_edge_x 0x4431F9) and clip_y_t (clip_edge_y 0x443289): the fraction of the
; edge at the screen's edge, (v0 - edge) x 65536 / (v0 - v1), with the dividend in 64 bits (the
; game shifts it left 16 in 32: wrong beyond 32,767 pixels off screen). On entry EAX = v0 - edge,
; ECX = v1 - v0, EBX = the edge, ESI = the new vertex; leaves the fraction in ECX and the vertex
; on the edge, or ECX = 0 for a level edge, as the game.
_brr_clip_t_x:
        neg     ecx
        jz      ctx_done
        lea     edx, [eax + 8000h]              ; counted when the game's << 16 would overflow
        cmp     edx, 0FFFFh
        jbe     ctx_fits
        inc     dword ptr [_brr_count_clip]
ctx_fits:
        cdq
        shld    edx, eax, 16
        shl     eax, 16
        idiv    ecx
        mov     dword ptr [esi + 10h], ebx
        mov     ecx, eax
ctx_done:
        ret

_brr_clip_t_y:
        neg     ecx
        jz      cty_done
        lea     edx, [eax + 8000h]
        cmp     edx, 0FFFFh
        jbe     cty_fits
        inc     dword ptr [_brr_count_clip]
cty_fits:
        cdq
        shld    edx, eax, 16
        shl     eax, 16
        idiv    ecx
        mov     dword ptr [esi + 0Ch], ebx
        mov     ecx, eax
cty_done:
        ret

; Site cull_margin (object_cull_sphere 0x4487B8: SHL [0x54B498],7, the radius x 128): the radius
; x the larger projection scale, so an object is culled at the screen's edges only once all of
; it is off screen (x 128 was half the radius at 320 wide, a twelfth at 1,440 rows). EAX and EDX
; are reloaded after it.
_brr_cull_margin:
        mov     eax, dword ptr ds:[G_proj_scale_y]
        cmp     eax, dword ptr ds:[G_proj_scale_x]
        jge     cm_mul
        mov     eax, dword ptr ds:[G_proj_scale_x]
cm_mul:
        imul    eax, dword ptr ds:[G_object_radius]
        mov     dword ptr ds:[G_object_radius], eax
        ret

; Sites unlit_restore_6 and unlit_restore_9 (display_list_draw 0x42BAFF, 0x42BB26): after an
; unlit node (effects: dust, smoke) the game put back the near objects' smooth lighting (mode 2)
; but, before the list reached them (DI = 0), left the engine unlit, so every far object drawn
; after it came out unlit until a mode-1 node. Here: mode 2 if DI = 2, else 1 (flat, as the far
; objects are drawn). engine_set_shading (0x446860) takes its mode on the stack and changes EAX.
_brr_shading_restore:
        mov     eax, 1
        cmp     di, 2
        je      sr_near
        inc     dword ptr [_brr_count_unlit]    ; where the game left the far objects unlit
        jmp     sr_set
sr_near:
        mov     eax, 2
sr_set:
        push    eax
        mov     eax, G_engine_set_shading
        call    eax
        ret

; Sites head_slot_race, head_slot_preview and head_slot_jeep ([data] hair_colours): a driver's
; head's shape slot from brr_head_slot (datafix.c; first slot, driver, colour), where the game
; took the first slot + the driver. cdecl: EAX, ECX and EDX are the C function's.
;
; vehicle_part_model 0x404D5F (MOV EDX,[EDX+2Ch]; MOV EAX,[EAX+18h]; SAR EDX,16; ADD EAX,EDX):
; EAX the part, EDX the vehicle (+28h its colour, +2Eh its driver) -> EAX the slot. The game's
; EDX (the driver) isn't read after.
_brr_hook_head_race:
        push    ecx
        movzx   ecx, byte ptr [edx + 28h]
        push    ecx
        movsx   ecx, word ptr [edx + 2Eh]
        push    ecx
        push    dword ptr [eax + 18h]
        call    _brr_head_slot
        add     esp, 12
        pop     ecx
        ret

; vehicle_part_model_preview 0x404CED (ADD EBX,[EAX+18h]; MOV ECX,[EBX*4+shape_table]): EAX the
; part, EBX the character, EDX the colour (unless the part takes a colour too, flag 80h, which
; added its first slot to EDX) -> ECX the model, EBX the first slot + the character, as the game
; leaves them.
_brr_hook_head_preview:
        push    eax
        push    edx
        test    byte ptr [eax + 36h], 80h
        jz      hp_colour
        xor     edx, edx
hp_colour:
        push    edx
        push    ebx
        push    dword ptr [eax + 18h]
        call    _brr_head_slot
        add     esp, 12
        mov     ecx, dword ptr [eax*4 + G_shape_table]
        pop     edx
        pop     eax
        add     ebx, dword ptr [eax + 18h]
        ret

; menu_jeep_setup 0x41113C (MOV EAX,[44BB5Eh]; SAR EAX,16; ADD EAX,EDX: team_head_shape_base +
; the character): ECX the colour, EDX the character -> EAX the slot.
_brr_hook_head_jeep:
        push    ecx
        push    edx
        push    ecx
        push    edx
        movsx   eax, word ptr ds:[G_team_head_shape_base]
        push    eax
        call    _brr_head_slot
        add     esp, 12
        pop     edx
        pop     ecx
        ret

; Sites finished_tick, finished_hit and finished_controls ([fixes] finished_trucks, finish.c):
; finished computer trucks that move when hit.
;
; race_tick 0x415410 (CALL vehicle_tick_mode0, EAX the vehicle, every register but EAX kept):
; brr_finished_tick, which calls the game's routine unless the truck is a released one.
_brr_hook_finished_tick:
        push    ecx
        push    edx
        push    eax
        call    _brr_finished_tick
        add     esp, 4
        pop     edx
        pop     ecx
        ret

; vehicle_hit_vehicle 0x40ED79 (MOV AX,[game_type], then the response by game type; ECX the other
; truck; EAX free): AX the game type, or split screen's for two trucks the physics moves.
_brr_hook_finished_hit:
        push    ecx
        push    edx
        push    ecx
        call    _brr_finished_hit_type
        add     esp, 4
        pop     edx
        pop     ecx
        ret

; vehicle_physics 0x41992C (CMP dword ptr [ESI+38Dh],0, then JGE to read the keys; ESI the truck):
; a truck in state 0, which only a released one is in the physics, reads no controls, as a wrecked
; truck doesn't: the flags of -1 against 0.
_brr_hook_finished_controls:
        cmp     word ptr [esi + 30h], 0
        je      fc_none
        cmp     dword ptr [esi + 38Dh], 0
        ret
fc_none:
        push    eax
        or      eax, -1
        cmp     eax, 0
        pop     eax
        ret

; Site light_texture_vertex (poly_light_smooth_texture 0x446F2F: AND EAX,0xFF; MOV word ptr
; [EDI+0x22],AX: a corner's light level, 0-255 from light_level, as the high word of the 16.16
; value at +0x20 the span interpolates; the low word kept whatever an earlier polygon left, so
; each corner had a random fraction). span_persp_gouraud_z and _gouraud (0x444CE0, 0x444EA0)
; light a texel by level (value >> 16) & 0xFF: stepping down an edge or a span to a corner at
; level 0 with no fraction, the rounding could take it just under 0, which wraps to 255, a
; full-bright pixel. Here the whole value, the level and half a level (8000h): no wrap within
; the rounding, and each texel's level the nearest, not the one below. EAX changed, as the
; original did. (2026-12-10, found while looking into Australia's north walls, whose lines
; turned out to be shade.c's side words.)
_brr_light_texture_vertex:
        and     eax, 0FFh
        shl     eax, 16
        or      eax, 8000h
        mov     [edi+20h], eax
        ret

; Site lod_select (object_draw 0x4411BE: CMP dword ptr [0x54B488],0 before the level-of-detail
; loop; ESI = the model's table of (depth, offset) pairs, ended by -1; the depth at 0x54B488 is
; 16.16) -> CALL here: brr_lod_select (render.c) sets brr_lod_depth, which the loop's compare
; reads (site lod_compare); then the game's CMP, for its JS after.
_brr_hook_lod:
        pushad
        push    esi
        call    _brr_lod_select
        add     esp, 4
        popad
        cmp     dword ptr ds:[G_object_view_pos+08h], 0
        ret

; Site fit_depth (scenery_fit_lods_to_ground 0x42B744, where its two branches meet: XOR EAX,EAX;
; MOV AX,[ECX+22h]; ESI = the object's centre depth, ECX its model) -> CALL here and a NOP:
; ESI the depth as the level-of-detail choice sees it (brr_lod_scale), so the version that's
; drawn is the one fitted to the ground; then the two instructions. EBX and EDX are reloaded
; after.
_brr_hook_fit_depth:
        push    ecx
        push    esi
        call    _brr_lod_scale
        add     esp, 4
        mov     esi, eax
        pop     ecx
        xor     eax, eax
        mov     ax, word ptr [ecx + 22h]
        ret

; Site shading_threshold (display_list_draw 0x42B8BA, 31 bytes: EBP = clamp(vision - 9, 3, 8),
; the distance in squares inside which objects get smooth vertex lighting, and XOR EDI,EDI)
; -> CALL here, then XOR EDI,EDI: brr_shading_threshold ([display] object_shading) chooses it.
_brr_hook_shading_threshold:
        push    ecx
        push    edx
        call    _brr_shading_threshold
        mov     ebp, eax
        pop     edx
        pop     ecx
        ret

; Site proj_scale_store (set_view 0x425FA1: MOV [0x542000],EAX, the horizontal projection
; scale, width x 256 / 320) -> CALL here: a widescreen view's from its height instead
; (brr_proj_scale, render.c; 0 = the game's), so the view shows more at the sides rather than
; less from top to bottom. The vertical scale follows from EAX as before; EDX (the
; high-resolution flag) and the rest kept.
_brr_hook_proj_scale:
        cmp     dword ptr [_brr_proj_scale], 0
        je      ps_store
        mov     eax, dword ptr [_brr_proj_scale]
ps_store:
        mov     dword ptr ds:[G_proj_scale_x], eax
        ret

; Site landscape_width (landscape_setup 0x41CD16, EAX = 7 x vision: MOV EDX,EAX; MOV EBX,10;
; SAR EDX,31; IDIV EBX, the visible ground's half-width - 1) -> CALL here: the same division,
; then brr_landscape_width (render.c) widens it for a widescreen view. EBX 10 and the
; remainder in EDX, as the game leaves them.
_brr_hook_landscape_width:
        mov     edx, eax
        mov     ebx, 0Ah
        sar     edx, 1Fh
        idiv    ebx
        push    ecx
        push    edx
        push    eax
        call    _brr_landscape_width
        add     esp, 4
        pop     edx
        pop     ecx
        ret

; Sites hud_draw_call (render_view 0x417865) and hud_icon_call (0x417877): CALL hud_draw
; (0x423658, the vehicle in EAX) and CALL hud_draw_playback_icon (0x4236F0) -> here: the game's
; 2D drawing pointed at our 320x200 layers around them (hud.c). Every register as the game's
; own call leaves it, but EAX, which render_view doesn't read after either.
_brr_hook_hud_draw:
        pushad
        push    7                               ; brr_mark: the HUD
        call    _brr_mark
        push    1
        call    _brr_hud_begin
        add     esp, 8
        popad
        call    dword ptr [_brr_orig_hud_draw]
        pushad
        call    _brr_hud_end
        push    8                               ; brr_mark: the rest of the view
        call    _brr_mark
        add     esp, 4
        popad
        ret

; Site split_resize (view_resize_split 0x426170's first instructions, its six PUSHes) -> JMP here:
; with split screen's views drawn as ours (render.c brr_split_resize_skip) straight back to its
; callers (present_split, view_set_race), as if the views were already the size it wants; else its
; own code, from the PUSHes (the trampoline).
_brr_hook_split_resize:
        pushad
        cld
        call    _brr_split_resize_skip
        test    eax, eax
        popad                                   ; keeps the flags from TEST
        jnz     short sr_skip
        jmp     _brr_tramp_split_resize
sr_skip:
        ret

; Site split_divider (present_split 0x426394: XOR EDX,EDX; CALL memset, with EAX the display's
; middle row in the view buffer and EBX the display's width) -> CALL here: render.c's
; brr_split_divider clears the line between our views, or that row as the game did. EDX 0 after,
; as the game's XOR left it; every other register kept.
_brr_hook_split_divider:
        pushad
        cld
        push    ebx
        push    eax
        call    _brr_split_divider
        add     esp, 8
        popad
        xor     edx, edx
        ret

; Site near_clip_entry (0x443330, JMP here): clip_poly_near's entry, reached by a jump from
; poly_output or poly_output_unlit after their PUSH EDI, ESI, EBP. brr_near_clip_check (nearclip.c)
; says whether the game's clipper can clip the polygon: then its first instruction (MOV EAX,
; [poly_desc]) and on; if not, the polygon's end in poly_clip_and_fill (0x442BFF: POP EBP, ESI,
; EDI; JMP [ESI]), as for a polygon off the screen.
_brr_hook_near_clip:
        pushad
        cld
        call    _brr_near_clip_check
        test    eax, eax
        popad
        jz      short near_clip_drop
        mov     eax, dword ptr ds:[G_poly_desc]
        push    G_clip_poly_near + 5
        ret
near_clip_drop:
        push    G_poly_clip_and_fill + 105h
        ret

; Sites texture_alloc_file (0x411EFC) and texture_alloc_entry (0x411F93): file_load_aligned's
; CALL engine_alloc (stdcall, the size on the stack; the caller keeps nothing in EAX). A
; 49,152-byte file, a texture page, gets 64 KB, noted for brr_hook_texture_loaded (persp.c).
_brr_hook_texture_alloc:
        cmp     dword ptr [esp+4], 0C000h
        je      short texture_page
        mov     eax, G_engine_alloc
        jmp     eax
texture_page:
        push    10000h
        mov     eax, G_engine_alloc
        call    eax
        mov     dword ptr ds:[_brr_texture_page], eax
        ret     4

; Site texture_loaded (0x411FB8, JMP here): file_load_aligned's end, MOV EAX,ECX (the data),
; then its own POPs and RET, after brr_texture_loaded fills a texture page's spare rows.
_brr_hook_texture_loaded:
        push    ecx
        cld
        push    ecx
        call    _brr_texture_loaded
        add     esp, 4
        pop     eax
        pop     edi
        pop     esi
        pop     edx
        pop     ecx
        pop     ebx
        ret

; Site persp_setup_hook (engine_draw_polygon type 4 stores this in poly_setup_hook 0x5430D4
; instead of poly_setup_perspective 0x446FF0; called once per polygon by 0x442B04 and 0x442C42,
; which rely on EBX, ECX, ESI and EBP afterwards): without the depth buffer (render_flags
; 0x542008 bit 0x10, how the ground is drawn) brr_persp_setup (persp.c) sets the polygon up
; with more precision; with it, or if that declines (returns 0), the game's own set-up.
_brr_hook_persp_setup:
        test    dword ptr ds:[G_render_flags], 10h
        jz      short ps_game                   ; depth buffer on: the game's set-up
        pushfd
        pushad
        cld
        call    _brr_persp_setup                ; EAX = 1 done, 0 not
        test    eax, eax
        popad                                   ; keeps the flags from TEST
        jz      short ps_fallback
        popfd
        ret
ps_fallback:
        popfd
ps_game:
        jmp     dword ptr [_brr_persp_setup_original]   ; 0x446FF0, which returns to our caller

; Site object_persp_setup (model_op_poly_textured stores this in poly_setup_hook 0x5430D4 instead
; of poly_setup_perspective; called as _brr_hook_persp_setup is): with the depth buffer (how
; models are drawn) brr_persp_setup_objects (persp.c) sets the polygon up with more precision and
; sets brr_persp_bias to match; without it, or if that declines, the game's own set-up.
_brr_hook_persp_objects:
        test    dword ptr ds:[G_render_flags], 10h
        jnz     short po_game                   ; no depth buffer: the game's set-up
        pushfd
        pushad
        cld
        call    _brr_persp_setup_objects        ; EAX = 1 done, 0 not
        test    eax, eax
        popad
        jz      short po_fallback
        popfd
        ret
po_fallback:
        popfd
po_game:
        jmp     dword ptr [_brr_persp_setup_original]

; Sites object_persp_reset_fill and _unlit (poly_clip_and_fill 0x442AFA, poly_output_unlit
; 0x442C38: MOV EAX,[poly_setup_hook], once per polygon before its set-up) -> CALL here: the
; perspective spans' bias back to the game's 0x8000, then the same load. Flags and every other
; register as they were (a CMP EAX,0 follows).
_brr_hook_setup_read:
        mov     dword ptr [_brr_persp_bias], 8000h
        mov     eax, dword ptr ds:[G_poly_setup_hook]
        ret

; Site sound_nearest_first (sound_update_vehicles 0x416695-0x4166D3, its loop choosing the next
; vehicle whose sounds to gather: the lowest-numbered one not yet done, active (+0x26 >= 0) and
; nearer than 0x7FFF) -> CALL here + NOPs: the nearest such vehicle instead (ties: the lower
; number), in ESI, or -1. The caller's frame: distances at [ESP+0x1C] (dwords), done flags at
; [ESP+0x48] (bytes); here 4 more for the return address. EAX, EBX and EDX are set afresh after
; it; EDI (0, the priority) and EBP are kept.
_brr_hook_sound_nearest:
        cmp     dword ptr [_brr_sound_debug_on], 0
        je      short sn_start
        pushad
        lea     eax, [esp + 32 + 4]             ; the caller's frame: pans, then distances at +0x1C
        push    eax
        call    _brr_sound_debug
        add     esp, 4
        popad
sn_start:
        mov     esi, -1
        mov     ebx, 7FFFh
        xor     eax, eax
sn_loop:
        cmp     byte ptr [esp + eax + 4 + 48h], 0
        jne     short sn_next
        imul    edx, eax, 395h
        cmp     word ptr [edx + G_vehicles + 26h], 0
        jl      short sn_next
        mov     edx, [esp + eax*4 + 4 + 1Ch]
        cmp     edx, ebx
        jge     short sn_next
        mov     ebx, edx
        mov     esi, eax
sn_next:
        inc     eax
        cmp     eax, 7
        jl      short sn_loop
        ret

; Site ds_pan_curve (ds_set_pan 0x42ECC3-0x42ECF0: pan x 10,000 / 127, clamped) -> CALL here +
; NOPs: EDX, the pan (-127 to 127, sign-extended), becomes DirectSound's from brr_ds_pans (sound.c).
; EBX (the channel) is kept; EAX and ECX are set afresh after it.
_brr_hook_ds_pan:
        cmp     edx, -127
        jge     short dp_low
        mov     edx, -127
dp_low:
        cmp     edx, 127
        jle     short dp_high
        mov     edx, 127
dp_high:
        mov     edx, dword ptr [_brr_ds_pans + 127 * 4 + edx * 4]
        ret

; Site loop_load (sound_channel_play 0x41374D: CALL ds_load_sample, EAX the channel, EDX the
; samples, EBX their length, ESI the sample's descriptor) -> CALL here: brr_loop_load (loops.c)
; loads the channel's buffer through ds_load_sample, laid out for the loop points. Every register
; is kept (the caller reads ECX, which ds_load_sample keeps).
_brr_hook_loop_load:
        pushad
        cld
        push    esi
        push    ebx
        push    edx
        push    eax
        call    _brr_loop_load
        add     esp, 16
        popad
        ret

; Sites loop_stop_* (vehicle_sounds' and sound_stop_vehicles' CALL sound_channel_stop, EAX the
; channel) -> CALL here: brr_loop_stop (loops.c) lets a loop with n4 = 0 finish its pass, as DOS
; does, and calls sound_channel_stop. Every register is kept (sound_channel_stop keeps EBX, ECX
; and EDX, and the callers then use ECX or EBX).
_brr_hook_loop_stop:
        pushad
        cld
        push    eax
        call    _brr_loop_stop
        add     esp, 4
        popad
        ret

; Site loop_cut (sound_stop_all 0x41387B: CALL sound_channel_stop, EAX the channel) -> CALL here:
; brr_loop_cut (loops.c) ends a loop still finishing its pass, then calls sound_channel_stop.
_brr_hook_loop_cut:
        pushad
        cld
        push    eax
        call    _brr_loop_cut
        add     esp, 4
        popad
        ret

; Site display_list_call (render_view 0x417808: CALL display_list_draw) -> here: horizon culling
; (horizon.c) takes out what nearer ground will paint over, the flat objects are lit by face
; (flatobj.c), the ground pass (fog.c), then display_list_draw (0x42B8B4), which returns to
; render_view; after it, smooth shading's side words drawn over are cleared (shade.c).
_brr_hook_display_list:
        pushad
        cld
        call    _brr_horizon_cull
        call    _brr_flat_nodes
        call    _brr_fog_pass
        call    _brr_snap_begin
        call    _brr_weld_list_begin
        popad
        mov     eax, G_display_list_draw
        call    eax
        pushad
        cld
        call    _brr_weld_list_end
        call    _brr_snap_end
        call    _brr_horizon_drawn
        call    _brr_fog_drawn
        call    _brr_shade_list_drawn
        popad
        ret

; Site results_next_globe (results_next_screen 0x40AAFB: MOV EDX,8, the main menu after a single
; race, a series' last race or a network game) -> CALL here: EDX = 0, the globe, after a single
; race (game_type 0x1E) played (game_mode 0: not a recording's playback), else 8. A MOV follows,
; so the flags don't matter ([controller] globe_after_race; the director, 2026-12-14).
_brr_hook_results_next:
        mov     edx, 8
        cmp     word ptr ds:[G_game_type], 1Eh
        jne     results_next_done
        cmp     word ptr ds:[G_game_mode], 0
        jne     results_next_done
        xor     edx, edx
results_next_done:
        ret

; ---- Corners worked out again ([display] close_gaps: weld.c's shared corners; with [debug]
; old_gaps, snap.c's snapped ones) ----
; Site corner_op_entry (model_op_vertices 0x4412F0: MOV EDI,[ESI+4]; MOV EAX,EDI) -> JMP here: the
; op's address kept for its exits (brr_weld_op_at, brr_snap_op_at), then the same two and on at
; 0x4412F5.
_brr_hook_corner_entry:
        mov     dword ptr [_brr_weld_op_at], esi
        mov     dword ptr [_brr_snap_op_at], esi
        mov     edi, dword ptr [esi + 4]
        mov     eax, edi
        push    G_model_op_vertices + 5
        ret

; Site corner_op_exit (model_op_vertices 0x4413F5: JMP [ESI], on to the next op, after the last
; corner) -> JMP here: the op's shared corners from their one place (brr_weld_op), or its corners
; snapped (brr_snap_op), each doing nothing unless on; then JMP [ESI]. Every register kept.
_brr_hook_corner_exit:
        pushad
        cld
        call    _brr_weld_op
        call    _brr_snap_op
        popad
        jmp     dword ptr [esi]

; Site corner_op_behind (model_op_vertices 0x441400, after a corner behind the near plane: POP ESI;
; POP EAX; POP ECX; ADD EDI,40h, then DEC ECX; JNZ 0x441304; JMP [ESI]) -> JMP here: the same,
; leaving through corner_op_exit's thunk after the last corner.
_brr_hook_corner_behind:
        pop     esi
        pop     eax
        pop     ecx
        add     edi, 40h
        dec     ecx
        jz      corner_behind_last
        push    G_model_op_vertices + 14h
        ret
corner_behind_last:
        jmp     _brr_hook_corner_exit

; ---- Solid joins' polygons ([display] close_gaps; weld.c) ----
; Sites weld_poly_flat (model_op_poly_flat 0x441640), weld_poly_textured (model_op_poly_textured
; 0x4417E0) and weld_poly_stipple (model_op_poly_stipple 0x441890): each handler's first
; instruction, MOV EAX,<its fill descriptors>, -> JMP here, ESI the op. An op whose address hashes
; where weld.c has a polygon with corners gained (brr_weld_hash, (ESI >> 2) & 4095) asks
; brr_weld_split: given our copy of the polygon, ESI moves there and it runs (JMP [ESI]: the same
; op with the gained corners, then a jump back past the original). Otherwise the MOV and on in the
; handler. The flags don't matter there (an ADD follows the MOV).
_brr_hook_weld_flat:
        mov     eax, esi
        shr     eax, 2
        and     eax, 0FFFh
        cmp     byte ptr [_brr_weld_hash + eax], 0
        jne     weld_flat_ask
weld_flat_plain:
        mov     eax, G_fill_descriptors
        push    G_model_op_poly_flat + 5
        ret
weld_flat_ask:
        call    weld_split_ask
        jz      weld_flat_plain
        jmp     dword ptr [esi]

_brr_hook_weld_textured:
        mov     eax, esi
        shr     eax, 2
        and     eax, 0FFFh
        cmp     byte ptr [_brr_weld_hash + eax], 0
        jne     weld_textured_ask
weld_textured_plain:
        mov     eax, G_fill_descriptors + 240h
        push    G_model_op_poly_textured + 5
        ret
weld_textured_ask:
        call    weld_split_ask
        jz      weld_textured_plain
        jmp     dword ptr [esi]

_brr_hook_weld_stipple:
        mov     eax, esi
        shr     eax, 2
        and     eax, 0FFFh
        cmp     byte ptr [_brr_weld_hash + eax], 0
        jne     weld_stipple_ask
weld_stipple_plain:
        mov     eax, G_fill_descriptors + 60h
        push    G_model_op_poly_stipple + 5
        ret
weld_stipple_ask:
        call    weld_split_ask
        jz      weld_stipple_plain
        jmp     dword ptr [esi]

; Two model ops of ours, for those copies of textured polygons (weld.c, make_split). A gained
; corner's texel coordinates lie part-way between its edge's ends, rarely on whole texels, and
; op 5 (model_op_texture_uvs 0x4417A0) takes whole ones (<< 16 into uv_list 0x543030, room for 16
; corners): rounded, a start grid's half-texel came to 17 units and bent its squares (the
; director, 2026-12-19: "odd warped parts where it curves"). brr_op_texels_fine is op 5 with
; them 16.16 already, read where they stand (poly_uv_list_ptr 0x542B98, which op 6 reads: [op,
; texture offset, n, n x (u, v)], as op 5), worked out from those the op 5 that ran set
; (brr_weld_split), whose texture it keeps: a billboard picks one of six pictures by its state,
; each branch with its own op 5 before the one op 6. brr_op_texels_back, after op 6, points that
; back at uv_list for the polygons after, as engine_draw_polygon leaves it. EDI is left alone
; (op 5's own scratch).
_brr_op_texels_fine:
        add     esi, 4
        mov     ecx, dword ptr [esi + 4]
        lea     eax, [esi + 8]
        mov     dword ptr ds:[G_poly_uv_list_ptr], eax
        lea     esi, [esi + ecx * 8 + 8]
        jmp     dword ptr [esi]

_brr_op_texels_back:
        mov     dword ptr ds:[G_poly_uv_list_ptr], G_uv_list
        add     esi, 4
        jmp     dword ptr [esi]

; brr_weld_split(ESI): ZF clear and ESI our copy if the polygon has one; ZF set and ESI as it was
; if not. Every other register kept (EAX is the handler's to set).
weld_split_ask:
        pushad
        cld
        push    esi
        call    _brr_weld_split
        add     esp, 4
        test    eax, eax
        jz      weld_split_none
        mov     dword ptr [esp + 4], eax        ; pushad's ESI
weld_split_none:
        popad
        ret

; Site fog_cell (display_list_add_cell 0x42BC54: PUSH EBX; PUSH EDX; MOV EDX,[0x52D6F4]) -> JMP
; here: brr_fog_cell (fog.c) on the record about to be linked, every register kept; then those
; three instructions and on at 0x42BC5C. The flags don't matter there (a CMP follows).
_brr_hook_add_cell:
        pushad
        cld
        call    _brr_fog_cell
        popad
        push    ebx
        push    edx
        mov     edx, dword ptr ds:[G_display_list_next]
        push    G_display_list_add_cell + 8
        ret

; Sites fade_* (MOV EAX,[detail_level] where the game works out its darkening with distance) ->
; CALL here: the vision distance plus brr_fog_fade_add (fog.c). Each site's next instruction
; sets the flags itself.
_brr_hook_fade_detail:
        cmp     dword ptr [_brr_stamp_live], 0      ; the list being painted: ESI is the node (fog.c)
        je      short fade_detail_value
        push    eax
        push    ecx
        push    edx
        push    esi
        call    _brr_stamp_node
        add     esp, 4
        pop     edx
        pop     ecx
        pop     eax
fade_detail_value:
        mov     eax, dword ptr ds:[G_detail_level]
        add     eax, dword ptr [_brr_fog_fade_add]
        ret

; Site light_sun (light_type_handlers 0x54A344's entry for type 0x11, the sun: light_add_directional
; 0x4469C0) -> here, jumped to by light_level's loop (0x44694A) with EAX the light's transform, ESI
; the object's matrix, EDI the normal and the loop's count on the stack. In a race's view with sun
; lighting (light.c, brr_light_on) the level brr_light_sun works out is added to light_sum, and on
; to the loop's tail light_next (0x44694C), as the game's handler goes; otherwise the game's
; handler. Every register as it came.
_brr_hook_light_sun:
        cmp     dword ptr [_brr_light_on], 0
        je      short light_sun_game
        pushad
        cld
        push    edi
        push    esi
        push    eax
        call    _brr_light_sun
        add     esp, 12
        add     dword ptr ds:[G_light_sum], eax
        popad
        push    G_light_next
        ret
light_sun_game:
        push    G_light_add_directional
        ret

; Site vehicle_shadow_add (display_list_add_polygon 0x42C434's first instructions, its six PUSHes;
; its only caller is vehicle_draw_shadow 0x4258E0, the vehicles' hexagons) -> JMP here: in a race's
; view whose vehicles cast shadows from the sun (shadow.c, brr_vehicle_shadows_now) straight back,
; the triangle not queued; else its own code, from the PUSHes (the trampoline). Every register as
; it came.
_brr_hook_shadow_polygon:
        cmp     dword ptr [_brr_vehicle_shadows_now], 0
        jne     short shadow_polygon_skip
        jmp     _brr_tramp_shadow_polygon
shadow_polygon_skip:
        ret

; Site scenery_snap (object_transform 0x448D06: MOV EAX,[ESI]; MOV EBX,[ESI+4]; MOV ECX,[ESI+8],
; the object's position, for drawing) -> CALL here + 3 NOPs: the same loads; then, for the level's
; own objects (scenery_objects, 39-byte records from *0x498054, the count a word at 0x498572),
; an x or z one unit past a multiple of 256 is put back on it. The level editor placed about half
; the pieces meant to meet (tunnel sections, the start's billboards) one unit apart, a slit of
; sky at today's resolutions. Drawing only: the records themselves aren't changed. EDX and the
; flags are kept (both paths into 0x448D06 have EDX set).
_brr_hook_scenery_pos:
        mov     eax, [esi]
        mov     ebx, [esi + 4]
        mov     ecx, [esi + 8]
        pushfd
        push    edx
        push    ebx
        mov     edx, dword ptr ds:[G_scenery_objects]
        cmp     esi, edx
        jb      short sp_done
        movzx   ebx, word ptr ds:[G_scenery_object_count]
        imul    ebx, ebx, 39
        add     ebx, edx
        cmp     esi, ebx
        jae     short sp_done
        mov     edx, eax
        and     edx, 0FFh
        cmp     edx, 1
        jne     short sp_z
        dec     eax
sp_z:
        mov     edx, ecx
        and     edx, 0FFh
        cmp     edx, 1
        jne     short sp_done
        dec     ecx
sp_done:
        pop     ebx
        pop     edx
        popfd
        ret

; Site join_runs (object_draw 0x4411A2: CALL matrix_multiply, camera_matrix x the object's world
; matrix into object_view_matrix 0x542BA0) -> CALL here: the same call, entered with every
; register as object_draw set it (the return address pushed, then a RET into it), then
; brr_join_stretch (joins.c), which draws a level piece in a straight run longer towards its
; neighbours. object_draw reloads what it needs and sets the flags before it tests them.
_brr_hook_object_matrix:
        push    offset om_joined
        push    G_matrix_multiply
        ret
om_joined:
        pushad
        call    _brr_join_stretch
        popad
        ret

; Sites tunnel_order_section (scenery_gather_object 0x416D68, class 19: CALL
; display_list_add_object_far 0x42C0C4) and tunnel_order_mouth (0x416E35, class 27: CALL
; display_list_add_ground_object_far 0x42C358), EAX the object -> CALL here: brr_tunnel_near
; (tunnels.c) says whether the camera is inside the tunnel the piece belongs to; then the near
; adder (display_list_add_object 0x42BCF8, display_list_add_ground_object 0x42C1A0) if so, or
; the far one as ever, entered with every register as on entry; it returns to
; scenery_gather_object, which reads no flags. Both adders keep every register.
_brr_hook_tunnel_section:
        pushad
        push    eax
        call    _brr_tunnel_near
        add     esp, 4
        mov     _brr_tunnel_go, eax
        popad
        cmp     dword ptr [_brr_tunnel_go], 0
        jne     short ts_near
        push    G_display_list_add_object_far
        ret
ts_near:
        push    G_display_list_add_object
        ret

_brr_hook_tunnel_mouth:
        pushad
        push    eax
        call    _brr_tunnel_near
        add     esp, 4
        mov     _brr_tunnel_go, eax
        popad
        cmp     dword ptr [_brr_tunnel_go], 0
        jne     short tm_near
        push    G_display_list_add_ground_object_far
        ret
tm_near:
        push    G_display_list_add_ground_object
        ret

; Sites menu_models_* (the CALL object_draw of menu_vehicle_draw_nodes, menu_jeep_draw_nodes and
; character_select_draw_models; the object on the stack, which object_draw, a stack call, pops)
; -> CALL here: brr_menu3d_prepare first (a frame's first model: the picture kept, the layer
; cleared), then object_draw into the game's picture with every register as on entry, then, if
; prepare said so, object_draw again with the engine on the layer (menu3d.c). The caller gets
; the registers and result of the first draw, as from one object_draw (which keeps ESI, EDI and
; EBP, as both calls here do).
_brr_hook_menu_object:
        pushad
        call    _brr_menu3d_prepare
        mov     _brr_menu3d_go, eax
        popad
        push    dword ptr [esp + 4]
        mov     eax, G_object_draw
        call    eax
        cmp     dword ptr [_brr_menu3d_go], 0
        je      mo_done
        pushad
        call    _brr_menu3d_high_begin
        push    dword ptr [esp + 32 + 4]
        mov     eax, G_object_draw
        call    eax
        call    _brr_menu3d_high_end
        popad
mo_done:
        ret     4

; Site results_vehicle_call (results_draw_column 0x40A389: CALL menu_draw_vehicle_model) -> CALL
; here: the next radius read is a results column's (brr_results_column), then on to
; menu_draw_vehicle_model with our caller's return address and arguments, as the CALL left them.
_brr_hook_results_vehicle:
        mov     dword ptr [_brr_results_column], 1
        push    G_menu_draw_vehicle_model
        ret

; Site sample_folder (sound_sample_load 0x4157E2: CALL file_load_direct, EAX the sample's path)
; -> CALL here: the path through datafix.c's brr_data_sample_path (a level folder a Data tab fix
; sends elsewhere), then on to file_load_direct, which returns to sound_sample_load. It keeps
; EBX, ECX and EDX (__watkeep_bcd); the C function may change ECX and EDX.
_brr_hook_sample_path:
        push    ecx
        push    edx
        cld
        push    eax
        call    _brr_data_sample_path
        add     esp, 4
        pop     edx
        pop     ecx
        push    G_file_load_direct
        ret

; Site demo_courses (main_menu_tick 0x406417: MOV ECX,[tourn_races_in_round], the count of the
; single race's courses, which the attract demo divides a random number by to pick one from
; track_names) -> CALL here: the count less the courses the Data tab's cut content added at the
; list's end (datafix.c), so the demo picks only the courses with laps for every truck.
_brr_hook_demo_courses:
        mov     ecx, dword ptr ds:[G_tourn_races_in_round]
        sub     ecx, dword ptr [_brr_data_courses_added]
        ret

; Site results_radius (menu_draw_vehicle_model 0x411792: MOV EBX,[EDX+EAX+0xC]; SAR EBX,16, the
; vehicle's bounding-sphere radius; EAX shape_info, EDX the shape's offset) -> CALL here: the same
; radius in EBX; for a results column (brr_results_column, cleared here) the one all six are drawn
; at (menu3d.c brr_results_radius). Every other register as it was.
_brr_hook_results_radius:
        mov     ebx, dword ptr [edx + eax + 0Ch]
        sar     ebx, 10h
        cmp     dword ptr [_brr_results_column], 0
        je      short rr_done
        mov     dword ptr [_brr_results_column], 0
        pushfd
        pushad
        cld
        push    ebx
        call    _brr_results_radius
        add     esp, 4
        mov     dword ptr [esp + 16], eax       ; popad's EBX
        popad
        popfd
rr_done:
        ret

; Site raw_name_call (raw_picture_load 0x412B2F: CALL file_open, the .RAW's name in EAX) -> here:
; brr_raw_loaded notes it (render.c, the widescreen menu backgrounds), then file_open (0x411B78),
; which returns to raw_picture_load.
_brr_hook_raw_name:
        pushad
        push    eax
        call    _brr_raw_loaded
        add     esp, 4
        popad
        mov     edx, G_file_open
        jmp     edx

; Site splash_present (game_init 0x4240D4: CALL present_view, just after BRS2.RAW is loaded) ->
; CALL here: brr_splash_shown notes the start-up splash (splash.c), then present_view (0x426360),
; which returns to game_init. Every register kept (game_init has set ESI).
_brr_hook_splash_present:
        pushad
        call    _brr_splash_shown
        popad
        push    G_present_view
        ret

; Site frame_message (WndProc 0x401749: JZ 0x401972, the frame message 0x9000) -> JZ here.
; While brr_splash_hold says the start-up splash is held (splash.c), WndProc returns 0 (its
; exit at 0x4025E1) and no frame runs; otherwise on to the frame message as before (0x401972).
; Every register kept; POPAD leaves the flags alone.
_brr_hook_frame_message:
        pushad
        call    _brr_splash_hold
        test    eax, eax
        popad
        jnz     fm_hold
        push    G_WndProc+0302h
        ret
fm_hold:
        push    G_WndProc+0F71h
        ret

_brr_hook_hud_icon:
        pushad
        push    7                               ; brr_mark: the HUD
        call    _brr_mark
        push    0
        call    _brr_hud_begin
        add     esp, 8
        popad
        call    dword ptr [_brr_orig_hud_icon]
        pushad
        call    _brr_hud_end
        push    8                               ; brr_mark: the rest of the view
        call    _brr_mark
        add     esp, 4
        popad
        ret

; Site sprite_scaled_entry: sprite_draw_scaled's first instructions (0x426F90: PUSH ESI;
; PUSH EDI; PUSH EBP; SUB ESP,50h) -> JMP here. While the HUD draws, brr_hud_sprite(its
; caller, the bank in EAX, the index in DX, x in BX, y in CX) picks the element's layer and
; measures it; then those instructions and on from 0x426F96.
_brr_hook_sprite_scaled:
        cmp     dword ptr [_brr_hud_drawing], 0
        je      hss_continue
        pushad
        movsx   esi, cx
        push    esi                             ; y (640-wide units)
        movsx   esi, bx
        push    esi                             ; x
        movsx   esi, dx
        push    esi                             ; the sprite's index
        push    eax                             ; its bank
        push    dword ptr [esp + 48]            ; the return address (above PUSHAD and 4 pushes)
        call    _brr_hud_sprite
        add     esp, 20
        popad
hss_continue:
        jmp     _brr_tramp_sprite_scaled

; sprite_draw_scaled (0x426F90), the HUD's sprite routine, steps through the sprite with an
; error term starting at half the drawn size; drawn more than twice as big, the last row and
; column it reads are one past the sprite (bytes of whatever follows it), which Max's views
; wider than 1,280 pixels show. Sites sprite_scale_rows (0x42717A) and sprite_scale_columns
; (0x427199) call these instead: the start is max(drawn / 2, drawn - source), the game's own
; value up to twice the size, and never past the sprite's last pixel above it. EDX is free.
; Rows: drawn height in EBX, the sprite's height at [ESP+18h] in the caller (+4 here).
_brr_hook_sprite_rows:
        mov     eax, ebx
        cdq
        sub     eax, edx
        sar     eax, 1
        mov     edx, ebx
        sub     edx, dword ptr [esp + 1Ch]
        cmp     edx, eax
        jle     ssr_done
        mov     eax, edx
ssr_done:
        ret

; Columns: drawn width in ESI, the sprite's width at [ESP+30h] in the caller (+4 here).
_brr_hook_sprite_columns:
        mov     eax, esi
        cdq
        sub     eax, edx
        sar     eax, 1
        mov     edx, esi
        sub     edx, dword ptr [esp + 34h]
        cmp     edx, eax
        jle     ssc_done
        mov     eax, edx
ssc_done:
        ret

; Site model_link_hook: the model cache's post-load hook (0x542AA0, model_link 0x445F20; EAX
; the .3DW data as loaded, in the game's register convention) -> here: the content patches
; (patch.c, brr_content_model) on the data, then model_link, with every register as the cache
; gave them, then brr_flat_linked (flatobj.c) on the linked model, and back to the cache
; with model_link's registers.
_brr_hook_model_link:
        pushad
        push    eax
        call    _brr_content_model
        add     esp, 4
        popad
        push    eax                     ; the data, for after
        push    offset ml_linked        ; model_link returns here
        push    G_model_link
        ret
ml_linked:
        pushad
        cld
        push    dword ptr [esp + 32]
        call    _brr_flat_linked
        add     esp, 4
        popad
        add     esp, 4
        ret

; The credits ticker's text lookup (0x423511, site credit_lookup_call): EAX = the entry's
; name. brr_credit_text gives our line, or 0 for the game's own lookup (0x42818C) of the
; name, which it may have renumbered. Returns the text in EAX; every other register kept.
_brr_hook_credit_lookup:
        push    ecx
        push    edx
        push    eax
        call    _brr_credit_text
        pop     edx
        test    eax, eax
        jnz     credit_done
        mov     eax, edx
        call    dword ptr [_brr_orig_credit_lookup]
credit_done:
        pop     edx
        pop     ecx
        ret

; The DirectDraw set-up (0x42C590) is entered by a JMP to here (site dd_setup_entry). Its
; arguments: EAX the window, EDX and EBX the display mode's width and height, ECX the frame's
; width, then on the stack the frame's height, the frame buffer and the windowed flag. With the
; new renderer in full screen (render.c), the mode becomes the screen's own size; the frame
; stays the game's. Then the set-up's first instructions (replaced by the JMP) and on, through
; its trampoline.
_brr_hook_dd_setup:
        push    eax
        push    ecx
        push    edx
        movzx   eax, byte ptr [esp + 18h]
        push    eax
        call    _brr_render_mode
        add     esp, 4
        test    eax, eax
        pop     edx
        pop     ecx
        jz      dd_setup_keep
        movzx   edx, ax
        shr     eax, 16
        mov     ebx, eax
dd_setup_keep:
        pop     eax
        jmp     _brr_tramp_dd_setup

; camera_mode4: AX = [ESI+10h] as before, but "previous" ([ESI+46h]) is only
; updated when this frame ran at least one tick (frame_ticks, 44BF80h).
_brr_hook_cam4:
        mov     ax, word ptr [esi + 10h]
        cmp     byte ptr ds:[G_frame_ticks], 0
        je      cam4_done
        mov     word ptr [esi + 46h], ax
cam4_done:
        ret

; Experimental "max out draw distance" (site render_view_entry, 0x4176C4). render_view draws
; one view; its only argument is EAX (no stack arguments; it ends with a plain RET). Every
; reader of the vision distance (detail_level, 44B044h) and texture distance (44B048h) in a
; drawn frame runs inside it, so it runs with ours and the player's are put back afterwards:
; the options, the config file and auto detail never see ours (the game's own trick for its
; special screens, 0x423B5C). EAX, render_view's result, is kept.
_brr_hook_render_view:
        pushad
        push    1
        call    _brr_mark
        add     esp, 4
        popad
        push    dword ptr ds:[G_texture_distance]
        push    dword ptr ds:[G_detail_level]
        push    eax
        mov     eax, [_brr_draw_vision]
        mov     dword ptr ds:[G_detail_level], eax
        mov     eax, [_brr_draw_texture]
        test    eax, eax                        ; 0: the player's own texture distance
        jz      rv_texture_kept
        mov     dword ptr ds:[G_texture_distance], eax
rv_texture_kept:
        pop     eax
        call    _brr_tramp_render_view
        pop     dword ptr ds:[G_detail_level]
        pop     dword ptr ds:[G_texture_distance]
        pushad
        push    0
        call    _brr_mark
        add     esp, 4
        popad
        ret

; Site landscape_walk_call: render_view's CALL 0x41D5E4 (the landscape walk) comes here:
; distance.c runs the walk, then the far passes. EAX is the walk's result.
_brr_hook_landscape_walk:
        pushad
        call    _brr_landscape_walk
        mov     [esp + 28], eax
        popad
        ret

; For distance.c: the game's landscape walk (0x41D5E4) and camera-space tables (0x41D24C),
; with every register kept.
_brr_call_landscape_walk:
        pushad
        call    dword ptr [_brr_landscape_walk_fn]
        mov     [esp + 28], eax
        popad
        ret
_brr_call_landscape_tables:
        pushad
        call    dword ptr [_brr_landscape_tables_fn]
        popad
        ret

; One far pass: the walk on the grid as distance.c filled it. Its first instructions as
; at 0x41D5E4 (the six PUSHes its end POPs, then the grid and the first column), but not
; its CALL 0x42B854, which would start the landscape's polygon records again; then its
; loop at 0x41D618, which returns here.
_brr_call_landscape_far_walk:
        pushad
        call    far_walk_entry
        popad
        ret
far_walk_entry:
        push    ebx
        push    ecx
        push    edx
        push    esi
        push    edi
        push    ebp
        mov     eax, dword ptr ds:[G_landscape_grid_view+GF_view_buffer]
        mov     dword ptr ds:[G_landscape_walk_grid], eax
        mov     ax, word ptr ds:[G_landscape_grid_x_min]
        mov     word ptr ds:[G_landscape_walk_grid_x], ax
        mov     ax, word ptr ds:[G_landscape_map_x_first]
        mov     word ptr ds:[G_landscape_walk_map_x], ax
        jmp     dword ptr [_brr_landscape_walk_loop]

; ---- Smooth shading (shade.c): copies of the 3D engine's Gouraud spans and smooth lighting ----
; Each does exactly what the original does, instruction for instruction, plus one store. The
; spans keep each drawn pixel's palette index and the bits 8-15 of its 16.16 shade (which the
; original drops) as a word in shade.c's side buffer, at brr_shade_side_off + 2 x the pixel's
; address; a polygon outside the memory the side buffer covers goes to the original.

; span_gouraud_z (0x4438D0): ESI the left edge, EBP the right edge (0x34-byte records), EDI
; the row, EAX the rows left (16.16); depth at [0x54203C] + 2 x the pixel's address.
_brr_span_gouraud_z:
        cmp     edi, _brr_shade_lo
        jb      sgz_original
        mov     ebx, eax
        sar     ebx, 16
        inc     ebx
        imul    ebx, dword ptr ds:[G_view_stride]
        add     ebx, edi
        cmp     ebx, _brr_shade_hi
        ja      sgz_original
        mov     ebx, _brr_shade_side_off
        sub     ebx, dword ptr ds:[G_depth_offset]
        mov     _brr_shade_delta, ebx           ; side word = depth pointer + delta
sgz_row:
        xor     ebx, ebx
        xor     ecx, ecx
        mov     bx, word ptr [esi + 1Ah]
        push    edi
        add     edi, ebx
        mov     cx, word ptr [ebp + 1Ah]
        sub     cx, bx
        jle     sgz_next
        push    eax
        mov     ebx, dword ptr [ecx*4 + _brr_reciprocals + 4]  ; the bigger table (recip_* sites)
        push    esi
        push    ebp
        mov     dword ptr ds:[G_span_pixels_left], ecx
        mov     ecx, dword ptr [esi + 1Ch]
        mov     eax, dword ptr [ebp + 1Ch]
        push    ecx
        sub     eax, ecx
        imul    ebx
        mov     eax, dword ptr [ebp + 20h]
        mov     ebp, edx
        mov     ecx, dword ptr [esi + 20h]
        mov     esi, dword ptr ds:[G_depth_offset]
        sub     eax, ecx
        imul    ebx
        lea     esi, [esi + edi*2]
        pop     eax
sgz_pixel:
        shld    ebx, eax, 16
        add     eax, ebp
        cmp     bx, word ptr [esi]
        jc      sgz_hidden
        mov     word ptr [esi], bx
        add     esi, _brr_shade_delta
        add     esi, _brr_shade_depths_delta
        mov     word ptr [esi], bx              ; ours: the depth it's drawn at (shade.c)
        sub     esi, _brr_shade_depths_delta
        shld    ebx, ecx, 16
        mov     byte ptr [edi], bl
        mov     ebx, ecx                        ; ours: BH the index, BL the fraction
        shr     ebx, 8
        mov     word ptr [esi], bx
        sub     esi, _brr_shade_delta
sgz_hidden:
        add     ecx, edx
        add     esi, 2
        inc     edi
        dec     dword ptr ds:[G_span_pixels_left]
        jnz     sgz_pixel
        pop     ebp
        pop     esi
        pop     eax
sgz_next:
        mov     ebx, dword ptr [ebp]
        mov     ecx, dword ptr [ebp + 4]
        mov     edx, dword ptr [ebp + 8]
        add     dword ptr [ebp + 18h], ebx
        add     dword ptr [ebp + 1Ch], ecx
        add     dword ptr [ebp + 20h], edx
        pop     edi
        mov     ebx, dword ptr [esi]
        mov     ecx, dword ptr [esi + 4]
        mov     edx, dword ptr [esi + 8]
        add     dword ptr [esi + 18h], ebx
        add     dword ptr [esi + 1Ch], ecx
        add     dword ptr [esi + 20h], edx
        add     edi, dword ptr ds:[G_view_stride]
        sub     eax, 10000h
        js      sgz_done
        cmp     eax, dword ptr [esi + 30h]
        js      sgz_left
        cmp     eax, dword ptr [ebp + 30h]
        jns     sgz_row
        add     ebp, 34h
        jmp     sgz_row
sgz_left:
        add     esi, 34h
        cmp     eax, dword ptr [ebp + 30h]
        jns     sgz_row
        add     ebp, 34h
        jmp     sgz_row
sgz_done:
        inc     word ptr ds:[G_object_gouraud_count]
        ret
sgz_original:
        push    G_span_gouraud_z
        ret

; span_gouraud (0x443710): the same without depth; EAX is free in the pixel loop
_brr_span_gouraud:
        cmp     edi, _brr_shade_lo
        jb      sg_original
        mov     ebx, eax
        sar     ebx, 16
        inc     ebx
        imul    ebx, dword ptr ds:[G_view_stride]
        add     ebx, edi
        cmp     ebx, _brr_shade_hi
        ja      sg_original
sg_row:
        mov     ebx, dword ptr [esi + 18h]
        mov     ecx, dword ptr [ebp + 18h]
        sar     ebx, 16
        sar     ecx, 16
        push    edi
        add     edi, ebx
        sub     ecx, ebx
        jle     sg_next
        mov     ebx, dword ptr [ecx*4 + _brr_reciprocals + 4]  ; the bigger table (recip_* sites)
        push    eax
        push    ebp
        mov     eax, dword ptr [ebp + 20h]
        mov     ebp, dword ptr [esi + 20h]
        sub     eax, ebp
        imul    ebx
        shld    ebx, ebp, 16
        lea     eax, [edi + edi]                ; ours: the side word's address
        add     eax, _brr_shade_side_off
sg_pixel:
        mov     byte ptr [edi], bl
        mov     ebx, ebp                        ; ours: BH the index, BL the fraction
        shr     ebx, 8
        mov     word ptr [eax], bx
        add     eax, 2
        add     ebp, edx
        mov     ebx, ebp
        inc     edi
        shr     ebx, 16
        dec     ecx
        jnz     sg_pixel
        pop     ebp
        pop     eax
sg_next:
        mov     ebx, dword ptr [ebp]
        mov     edx, dword ptr [ebp + 8]
        add     dword ptr [ebp + 18h], ebx
        add     dword ptr [ebp + 20h], edx
        pop     edi
        mov     ebx, dword ptr [esi]
        mov     edx, dword ptr [esi + 8]
        add     dword ptr [esi + 18h], ebx
        add     dword ptr [esi + 20h], edx
        add     edi, dword ptr ds:[G_view_stride]
        sub     eax, 10000h
        js      sg_done
        cmp     eax, dword ptr [esi + 30h]
        js      sg_left
        cmp     eax, dword ptr [ebp + 30h]
        jns     sg_row
        add     ebp, 34h
        jmp     sg_row
sg_left:
        add     esi, 34h
        cmp     eax, dword ptr [ebp + 30h]
        jns     sg_row
        add     ebp, 34h
        jmp     sg_row
sg_done:
        inc     word ptr ds:[G_object_gouraud_count]
        ret
sg_original:
        push    G_span_gouraud
        ret

; poly_light_smooth (0x446D70): for each corner of the polygon ring (0x542B70), light_level
; (0x4468E0, EAX = 1) and the shade table's index for it and the colour (0x542B74); ours
; writes the whole 16.16 shade at +18h, with shade.c's fraction, where the original wrote
; only the index at +1Ah
_brr_poly_light_smooth:
        mov     eax, dword ptr ds:[G_vertex_normals]
        mov     edi, dword ptr ds:[G_poly_ring]
        mov     dword ptr ds:[G_light_normals], eax
pls_corner:
        mov     ecx, dword ptr [edi + 8]
        mov     eax, dword ptr [edi]
        sar     ecx, 16
        mov     ebx, dword ptr [edi + 4]
        mov     dword ptr ds:[G_poly_centre], eax
        mov     dword ptr ds:[G_poly_centre+04h], ebx
        mov     ebx, dword ptr [edi + 30h]
        mov     dword ptr ds:[G_poly_centre+08h], ecx
        mov     dword ptr ds:[G_face_vertex_list], ebx
        mov     eax, 1
        call    dword ptr [_brr_light_level_fn]
        mov     ebx, dword ptr ds:[G_poly_colour]
        shl     eax, 8
        and     ebx, 0FFh
        mov     ecx, dword ptr ds:[G_shade_table]
        add     ebx, eax
        movzx   eax, byte ptr [ecx + ebx]
        push    edx                             ; ours: index x 65536 + the fraction
        push    eax
        mov     edx, _brr_shade_vertex_delta
        movsx   edx, word ptr [edx + ebx*2]
        shl     eax, 16
        add     eax, edx
        mov     dword ptr [edi + 18h], eax
        pop     eax
        pop     edx
        mov     edi, dword ptr [edi + 28h]
        cmp     edi, dword ptr ds:[G_poly_ring]
        jnz     pls_corner
        ret

        end
