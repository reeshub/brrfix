/* Joystick menu navigation: WINRACE.EXE v2.25's addresses for the shared core (menunav.c).
 * Each has a DOS twin in ../dospatch/navdos.h. */
#ifndef NAVWIN_H
#define NAVWIN_H
#include "brrfix.h"

#define NAV_HOTSPOTS     ((unsigned char *)G_menu_hotspots)               /* menu_hotspots: 0x24 bytes each */
#define NAV_COUNT        (*(volatile short *)G_menu_hotspot_count)             /* menu_hotspot_count */
#define NAV_ACTION       (*(volatile short *)G_hotspot_action)             /* hotspot_action: fired this tick */
#define NAV_SCREEN       (*(volatile unsigned short *)G_screen_current)    /* screen_current */
#define NAV_KEYS         (*(volatile unsigned char **)G_imp_KEY_pressed)    /* KEY.DLL's _KEY_pressed */
#define NAV_KEY_DOWN     (**(volatile unsigned char **)G_imp_KEY_down)   /* KEY.DLL's _KEY_down: the last key typed */
#define NAV_KEY_CHARS    ((const unsigned char *)G_key_char_table)         /* key_char_table */
#define NAV_IDLE         (*(volatile short *)G_menu_idle_ticks)             /* menu_idle_ticks: 15 s on the main menu, the demo */
#define NAV_TEXT_X       (*(volatile short *)G_text_x)             /* text_x: text_draw's cursor */
#define NAV_TEXT_Y       (*(volatile short *)G_text_y)             /* text_y */
#define NAV_TEXT_FONT    (*(volatile short *)G_text_font)             /* text_font: text_draw's font */
#define NAV_ANIMS        ((volatile unsigned char *)G_anims)      /* anims: 0x31 bytes each, +7 the frame */
#define NAV_NAME         ((unsigned char *)G_name_entry_text)               /* name_entry_text: up to 8 + NUL */
#define NAV_NAME_LEN     (*(volatile short *)G_name_entry_length)             /* name_entry_length */
#define NAV_NAME_ASK     (*(volatile short *)G_name_entry_ask_new)             /* name_entry_ask_new: "CREATE NEW FILE?" */
#define NAV_PLAYER1      (*(volatile unsigned char *)G_controls_player1_type)     /* controls_player1_type: 0 keys, 1 JS1 */
#define NAV_GAME_MODE    (*(volatile short *)G_game_mode)             /* game_mode: 2 the attract demo */
#define NAV_TICK_COUNT   (*GAME_TICK_COUNT)                        /* tick_count: ticks since the screen started */
#define NAV_CREDITS_TICK (*(volatile int *)G_credits_last_tick)               /* credits_last_tick: tick_count at the ticker's last line */
#define NAV_SOUND_STEP   (*(volatile short *)G_sound_options_anim)             /* sound_options_anim: the sound screen's buttons' step */
#define NAV_SOUND_CD     (cfg.cd_volume)                           /* our CD volume row (music.c; the game's draws none) */
#define NAV_KEY_SLOT     (*(volatile short *)G_key_options_slot)             /* key_options_slot: the keys screen's row being set */
#define NAV_KEY_PREV     ((volatile unsigned char *)G_key_options_prev_pressed)  /* key_options_prev_pressed: the key table as its capture last saw it */
#define NAV_GLOBE_TRACK  (*(volatile short *)(G_globe_cursor + 0x2))             /* globe_cursor's track: -1 until one is picked */
#define NAV_GLOBE_RACES  (*(volatile int *)G_series_races)               /* series_races: the races chosen on the globe */
#define NAV_GLOBE_CHOSEN (*(volatile short *)G_series_tracks)              /* series_tracks: the first race chosen */
#define NAV_GAME_TYPE    (*(volatile short *)G_game_type)              /* game_type: 0x23 a network game */
#define NAV_ENABLED      (cfg.menu_navigation)                     /* [controller] menu_navigation: 1 controller, 2 auto */
#define NAV_AT_START     (cfg.menu_navigation == 1)                /* the menus start with the navigation */
#define NAV_LOCKED       (cfg.menu_navigation == 1)                /* and keep it: the mouse is ignored */
#define NAV_INVERTED     (cfg.menu_animations == 1)                /* [controller] menu_animations=inverted */
#define NAV_STILL_TITLES (cfg.menu_still_titles)                   /* [controller] still_titles */
#define NAV_RESULTS_OK   1  /* the results screen starts on OK (the director, 2026-11-27; not in the DOS patch) */
#define NAV_CAR_ARROWS   1  /* car select shows the globe's arrows in place of Next (not in the DOS patch) */
const void *nav_globe_arrows(void);  /* GLOBESCN.SPR, or NULL (navwin.c) */
void nav_draw_sprite(const void *bank, int frame, int x, int y);  /* sprite_draw */

#endif
