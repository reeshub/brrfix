/* Control and resource numbers for the launcher's settings window. Each tab's controls are
 * numbered in its own hundred (launcher.c, tab_pages and page_of): a label or frame with no ID
 * of its own takes its tab's first number, so the tabs can show and hide it too. */
#define IDI_APP          1
#define IDD_SETTINGS     100

#define IDC_TABS         1001

/* General */
#define IDC_PAGE_GENERAL 1100
#define IDC_TITLE        1101
#define IDC_PERIOD       1102
#define IDC_MODERN       1103
#define IDC_MODERN_TEXT  1104
#define IDC_DEFAULTS_GROUP 1106
#define IDC_PERIOD_TEXT  1107

/* Display */
#define IDC_PAGE_DISPLAY 1200
#define IDC_MODE         1201
#define IDC_PRESET       1204
#define IDC_PRESET_LABEL 1205
#define IDC_RESOLUTION   1207
#define IDC_FRAMES       1212
#define IDC_VSYNC        1213
#define IDC_DISPLAY_GROUP 1224
#define IDC_WIDESCREEN   1229
#define IDC_ASPECT       1230
#define IDC_ASPECT_LABEL 1231
#define IDC_MODE_LABEL   1232
#define IDC_RESOLUTION_LABEL 1233
#define IDC_SCALING_GROUP 1235
#define IDC_FRAME_RATE_GROUP 1236
#define IDC_FRAMES_LABEL 1237
#define IDC_HUDSIZE      1238  /* the Renderer tab's (1318) until 2026-12-01 */
#define IDC_HUDSIZE_LABEL 1239
#define IDC_HUD_GROUP    1240
#define IDC_HUD_COLOUR   1241  /* "HUD colour fix" ([display] hud_colour_fix) */
#define IDC_HUD_ART      1242  /* "New HUD art" ([display] hud_art) */

/* Renderer */
#define IDC_PAGE_RENDERER 1300
#define IDC_INTERP       1301
#define IDC_INTERP_CURVE 1850  /* outside the hundred: launcher.c's other_page puts it on this tab */
#define IDC_SMOOTHING    1302
#define IDC_SMOOTH_GROUP 1303
#define IDC_SMOOTHING_LABEL 1304
#define IDC_WORLD_GROUP  1306  /* Engine enhancements (Race world until 2026-12-01) */
#define IDC_DRAWDIST     1307
#define IDC_DRAWDIST_LABEL 1308
#define IDC_TEXTURES     1309
#define IDC_TEXTURES_LABEL 1310
#define IDC_LIGHTING     1311
#define IDC_LIGHTING_LABEL 1312
#define IDC_DETAIL       1313
#define IDC_DETAIL_LABEL 1314
#define IDC_COLOUR_ANIM  1316
#define IDC_FIXES_GROUP  1321
#define IDC_GROUND_PERSP 1322
#define IDC_SORT_FOOT    1323
#define IDC_CLOSE_GAPS   1324
/* Engine fixes' experimental ones (drawing only; on the Data tab until 2026-11-27) */
#define IDC_DATA_JOIN    1327
#define IDC_OBJECT_PERSP 1328
#define IDC_DATA_TUNNEL_JOIN 1329
#define IDC_DATA_TUNNEL_ORDER 1330
#define IDC_FOG_COLOUR_LABEL 1332
#define IDC_FOG_COLOUR   1333
#define IDC_GROUND_LIGHT 1334
#define IDC_GROUND_SHADOWS 1335
#define IDC_CONTRAST     1336  /* "Increase colour depth" (the Display tab's Enhanced contrast until 2026-12-01) */
#define IDC_FLAT_OBJECTS 1337  /* "Flat object face lighting" ([display] flat_objects; "Plain billboard bases" until 2026-12-01, "Billboard face lighting" until 2026-12-02) */
#define IDC_FINISHED_TRUCKS 1338  /* "Finished competitors move when hit" ([fixes] finished_trucks; the Content tab's Gameplay group for a day) */
#define IDC_GROUND_DEPTH 1339    /* "Ground in depth buffer" ([display] ground_depth; the director, 2026-12-14) */
#define IDC_FULL_PALETTE 1340    /* "All 256 colours" ([display] full_palette; the director, 2026-12-15) */
#define IDC_SUN_LIGHT_LABEL 1341
#define IDC_SUN_LIGHT    1342    /* "Sun lighting" ([display] sun_lighting; the director, 2026-12-17) */
#define IDC_SUN_GLOW     1343    /* "Show sun glow in sky" ([display] sun_glow; the director, 2026-12-19) */
#define IDC_RACE_FADE    1344    /* "Pre-race loading fade" ([display] race_fade; the director, 2026-12-19) */

/* Audio */
#define IDC_PAGE_AUDIO   1400
#define IDC_MUSIC        1401
#define IDC_VOLUME       1402
#define IDC_FOLDER       1403
#define IDC_BROWSE       1404
#define IDC_TRACKS       1405
#define IDC_VOLUME_LABEL 1406
#define IDC_FOLDER_LABEL 1407
#define IDC_SFX_GROUP    1408
#define IDC_DISTANCE_VOL 1409
#define IDC_STEREO_PAN   1410
#define IDC_CHANNELS     1411
#define IDC_CHANNELS_LABEL 1412
#define IDC_LOOP_POINTS  1413

/* Input (the Controller tab until 2026-12-03) */
#define IDC_PAGE_PAD     1500
#define IDC_PAD          1501
#define IDC_DEADZONE     1502
#define IDC_SENSITIVITY  1503
#define IDC_LAYOUT       1504
#define IDC_PAD_GROUP    1505
#define IDC_PAD_L1       1506
#define IDC_PAD_L2       1507
#define IDC_PAD_L3       1508
#define IDC_JOYCPL       1509
#define IDC_PAD_NOTE     1510
#define IDC_VIBRATION    1511
#define IDC_NITRO_RUMBLE 1512
#define IDC_VIB_GROUP    1513
#define IDC_INTENSITY_LABEL 1514
#define IDC_INTENSITY    1515
#define IDC_PADDB_NOTE   1516
#define IDC_PADDB        1517
#define IDC_PLAYERS_GROUP 1518
#define IDC_PLAYER1_LABEL 1519
#define IDC_PLAYER1      1520
#define IDC_PLAYER2_LABEL 1521
#define IDC_PLAYER2      1522
#define IDC_PLAYER1_TKL  1523
#define IDC_PLAYER2_TKL  1524

/* Advanced */
#define IDC_PAGE_ADVANCED 1600
#define IDC_LANGUAGE     1601
#define IDC_RATE         1602
#define IDC_CAP          1603
#define IDC_LOG          1604
#define IDC_GAME_GROUP   1605
#define IDC_LANGUAGE_LABEL 1606
#define IDC_CLOCK_GROUP  1607
#define IDC_RATE_LABEL   1608
#define IDC_CAP_LABEL    1609
#define IDC_TROUBLE_GROUP 1610
#define IDC_DOS_GROUP    1611
#define IDC_DOS_NOTE     1612
#define IDC_DOSPATCH     1613  /* under the tabs until 2026-12-01 */
#define IDC_THREADS      2000
#define IDC_THREADS_LABEL 2001

/* Data (shown between Renderer and Content: launcher.c, tab_pages) */
#define IDC_PAGE_DATA    1900
#define IDC_DATA_NOTE    1901
#define IDC_DATA_GROUP   1902
#define IDC_DATA_GAPS    1903
#define IDC_DATA_COLLISION 1904
#define IDC_DATA_LEVELS  1905
#define IDC_DATA_BALES   1906
#define IDC_DATA_CAMERAS 1907
#define IDC_DATA_SKIES   1913
#define IDC_DATA_MODELS  1914
#define IDC_DATA_GERMANY 1915    /* [data] germany (the director's list, 2026-12-10) */
#define IDC_DATA_AUSTRALIA 1916  /* [data] australia_site */
#define IDC_DATA_MARS    1917    /* [data] mars_spire */
#define IDC_DATA_HAWAII  1918    /* [data] hawaii_palms */
#define IDC_DATA_HAIR    1919
#define IDC_DATA_LIGHTS  1920    /* [data] hair_colours (the director, 2026-12-11) */
#define IDC_DATA_EGYPT   1921    /* [data] egypt (the director, 2026-12-14) */

/* Content, with the Cut content group (the Data tab's group until 2026-12-10, the director: "maybe
 * move "Cut Content" to its own tab"; named Content since 2026-12-11; launcher.c, tab_pages) */
#define IDC_PAGE_CUT     2200
#define IDC_DATA_CUT_GROUP 2201
#define IDC_DATA_CUT_NOTE  2202
#define IDC_DATA_TEST1   2203
#define IDC_DATA_CITY3   2204
#define IDC_DATA_RACEABLE 2205

/* the Advanced tab's Frames group (the Modern renderer's): ids 1800-1849, which launcher.c's
 * page_of puts on the Advanced page */
#define IDC_ADVANCED_MORE       1800
#define IDC_ADVANCED_MORE_LAST  1849
#define IDC_FRAME_GROUP         1800
#define IDC_FRAME_DISPLAY_LABEL 1801
#define IDC_FRAME_DISPLAY       1802
#define IDC_PACE_LABEL          1803
#define IDC_PACE                1804

/* Menus (moved from the Controller tab, 2026-11-26; launcher.c, tab_pages) */
#define IDC_PAGE_MENUS   2100
#define IDC_MENU_GROUP   2101
#define IDC_MENU_NAV     2102
#define IDC_MENU_ANIM_LABEL 2103
#define IDC_MENU_ANIM    2104
#define IDC_MENU_TITLES  2105
#define IDC_MENU_3D_GROUP 2106
#define IDC_MENU_HIRES   2107
#define IDC_WIDEMENUS    2108  /* the Renderer tab's until 2026-11-27 */
#define IDC_RESULTS_SCALE 2109
#define IDC_MENU_NAV_LABEL 2110
#define IDC_MENU_HIRES_LABEL 2111
#define IDC_QUIET_INTROS 2112  /* [sound] quiet_intros (the director, 2026-12-02) */
#define IDC_MENU_COLOUR  2113  /* "Menu colour fix" ([display] menu_colour_fix; the director, 2026-12-03) */
#define IDC_GLOBE_AFTER_RACE 2114  /* [controller] globe_after_race (the director, 2026-12-14) */
#define IDC_MENU_LIGHTING 2115  /* "Use new lighting model" ([display] menu_lighting; the director, 2026-12-19) */

/* Updates */
#define IDC_PAGE_UPDATES 1700
#define IDC_VERSION      1701
#define IDC_RELEASES     1702
#define IDC_NEW_GROUP    1703
#define IDC_UPDATE_TEXT  1704
#define IDC_CHECK_UPDATES 1705

/* under the tabs, always shown */
#define IDC_SKIP         1050
#define IDC_SAVE         1051
#define IDC_HELPFILE     1053
