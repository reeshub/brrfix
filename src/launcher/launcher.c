/* Big Red Racing.exe: Big Red Launcher by ctrl-alt-rees (round 2, item 8). Our own program, so Steam
 * shows a proper name. It shows a settings window (which can be skipped), checks the
 * game's files, then starts the game and waits for it to exit.
 *
 * The layout: the launcher and our files at the top, the installed game in Game (BRRFIX.INI
 * [launcher] game: another folder name or a full path) and the ripped CD tracks in Music.
 * The game's files are left as they are: the launcher makes WINRACEP.EXE beside itself,
 * WINRACE.EXE with its section headers corrected, our PATCH.DLL imported instead of the
 * game's TIMER.DLL and, if it's here (and not on Windows 95, 98 or ME, which can't load it),
 * cnc-ddraw (CNCDD.DLL) instead of DirectDraw (winfix.c), and starts that in the game's
 * folder. Windows looks for DLLs beside the program first, so the game gets ours (and
 * DPLAY.DLL), and its own KEY.DLL from the game's folder (the current folder, and added to
 * PATH), which is why WINRACEP.EXE started by itself can't find KEY.DLL. Under Wine and
 * Proton cnc-ddraw's own name means no DLL override is needed.
 *
 * Settings live in BRRFIX.INI (the drop-in's) and ddraw.ini (cnc-ddraw's). They're
 * changed with WritePrivateProfileStringA, value by value (only those that differ), so comments,
 * layout and keys the launcher doesn't know about are kept. Windows 95 compatible: ANSI functions
 * that Windows 95 has; anything newer is looked up at run time.
 *
 * From Play until the game's window shows, a small note says the game is starting (saving the
 * settings, then patching the game), in place of the settings window.
 *
 * Command line: -play starts the game straight away; -setup always shows the window;
 * holding Shift while starting also shows it. Anything else goes to the game. The launcher
 * ends with the game (the director, 2026-12-03: "there's no longer a requirement to return to
 * Big Red Launcher after quitting the game"; until then its window came back).
 *
 * Before it first starts, it checks the game's files (gamecheck.c), until GAMEFILES.INI says
 * they're confirmed; without them it says to run Install Game Files.ps1, and quits.
 *
 * The window's settings are on nine tabs (General, Display, Renderer, Data, Audio, Input,
 * Menus, Advanced, Updates; Updates always last), with the buttons below them. General has the
 * two experiences (the director, 2026-12-01): the 1996 experience (the Original renderer) and
 * the Modern experience (the Modern renderer), each setting every setting; which renderer runs
 * follows the one chosen. Choices that are the 1996 game's own are marked "(1996)" (the
 * director, 2026-11-16). On Windows NT onwards (Wine and Proton too) the window asks GitHub
 * whether a newer release is out (Updates tab, Check for updates automatically).
 *
 * The Advanced tab's "Patch the DOS .EXE" button patches (or restores) the DOS version's
 * RACING.EXE on disk, with the same code as BRRPATCH.EXE, for players on modern Windows. */
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <stddef.h>
#include <string.h>
#include "resource.h"
#include "version.h"
#include "game.h"
#include "tracks.h"
#include "brrpatch.h"
#include "winfix.h"
#include "gamecheck.h"

static char folder[MAX_PATH], game_folder[MAX_PATH], brrfix_ini[MAX_PATH], ddraw_ini[MAX_PATH];
static char gamefiles_ini[MAX_PATH];
static int windows_9x;
/* Windows 95, 98 and ME offer the Modern experience too ([launcher] allow_modern_on_legacy=1;
 * the director, 2026-12-19: off by default, for testing); read as the window opens */
static int legacy_modern_allowed;
/* the experience chosen: 1 the Modern one (the Modern renderer), 0 the 1996 one (the Original
 * renderer); from [display] renderer, and set by the General tab's buttons */
static int modern;

/* made from HELP.md by dropin-build */
#define HELP_FILE "Big Red Launcher Help.txt"

/* ---- choices, in the order the combo boxes show them ---- */
struct choice { const char *label, *value; };

/* the settings' choice lists and the rows load and save handle, with each setting's default
 * (DEFAULT_<SECTION>_<KEY>) and Period default (PERIOD_...): made by dropin-build from
 * data/dropin-settings.json */
#include "settings_ui.h"
/* The Resolution box's items (their item data): the 1996 Low and High (resolutions, from
 * settings_ui.h), and with the Modern experience Max's sizes, a whole part of the screen's
 * (or the window's) height (resolution=high, render_resolution=max and render_max_height in
 * BRRFIX.INI). RES_MAX + N is a part, 1/N; RES_ROWS + N, an older BRRFIX.INI's "at most N
 * rows", is shown as the nearest part. */
#define RES_LOW  0
#define RES_HIGH 1
#define RES_MAX  100
#define RES_ROWS 10000
static int wanted_resolution = RES_HIGH;  /* the player's choice, kept when the box is filled again */
/* cnc-ddraw's scaling presets, each under its Scaling aspect (the director, 2026-11-16: the same
 * names in each), with its ddraw.ini keys: boxing, maintas, aspect_ratio, shader, d3d9_filter.
 * Integer is square only: cnc-ddraw's whole-number scaling keeps the picture's own shape. */
#define SHADER_SHARP   "Shaders\\interpolation\\lanczos2-sharp.glsl"
#define SHADER_NEAREST "Shaders\\nearest-neighbor.glsl"
#define SHADER_SMOOTH  "Shaders\\interpolation\\catmull-rom-bilinear.glsl"
static const struct preset {
    int square;
    const char *label, *value, *keys[5];
} presets[] = {
    {0, "Sharp", "43sharp", {"false", "true", "4:3", SHADER_SHARP, "0"}},
    {0, "Nearest", "43nearest", {"false", "true", "4:3", SHADER_NEAREST, "0"}},
    {0, "Smooth", "43smooth", {"false", "true", "4:3", SHADER_SMOOTH, "1"}},
    {0, "Stretch", "43stretch", {"false", "false", "", SHADER_NEAREST, "0"}},
    {1, "Sharp", "squaresharp", {"false", "true", "", SHADER_SHARP, "0"}},
    {1, "Nearest", "squarenearest", {"false", "true", "", SHADER_NEAREST, "0"}},
    {1, "Smooth", "smooth", {"false", "true", "", SHADER_SMOOTH, "1"}},
    {1, "Integer", "integer", {"true", "true", "", SHADER_NEAREST, "0"}},
    {1, "Stretch", "stretch", {"false", "false", "", SHADER_NEAREST, "0"}}};
#define PRESET_COUNT ((int)(sizeof presets / sizeof presets[0]))
#define PRESET_ORIGINAL DEFAULT_DISPLAY_FULLSCREEN_SCALING /* the Original renderer's (Nearest: director, 2026-12-03) */
#define PRESET_MODERN DEFAULT_DISPLAY_MODERN_SCALING      /* the Modern renderer's (Nearest: director, 2026-12-01) */
#define PRESET_WINDOW "stretch"       /* the Original renderer's own window: no letterbox */
static const struct choice aspects[] = {{"4:3", "4:3"}, {"Square", "square"}, {0, 0}};

/* the scaling preset each renderer uses (index into presets): 0 the Original's
 * (fullscreen_scaling), 1 the Modern one's (modern_scaling); the combo box shows the chosen
 * renderer's, shown_fresh says whose it is showing */
static int preset_of[2];
static int shown_fresh = -1;

/* ---- a note while the launcher works: checking the game's files, and starting the game ---- */
/* Play: the window gives way to the note at once, and the note stays until the game's own window
 * shows (start_game), as saving, making WINRACEP.EXE and PATCH.DLL's patching (in the game, before
 * its window) can take seconds, and with nothing on screen players pressed Play again (the
 * director, 2026-12-15) */
#define NOTE_SAVING   "Starting Big Red Racing: saving the settings..."
#define NOTE_PATCHING "Starting Big Red Racing: patching the game..."

static HWND note_window;
static POINT note_centre;  /* the settings window's centre, for every note after it */

/* the note's own messages, so it stays painted while the launcher works */
static void note_pump(void)
{
    MSG msg;
    while (note_window && PeekMessageA(&msg, note_window, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

static void note_close(void)
{
    if (note_window)
        DestroyWindow(note_window);
    note_window = NULL;
}

/* text in the note, made if need be: centred over the window over, or where the last was, or on
 * the screen; topmost for the check of the game's files only, so the game's window covers it */
static void note_show(HWND over, const char *text, int topmost)
{
    if (!note_window) {
        HDC screen = GetDC(NULL);
        int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSY) : 96, w, h;
        RECT r;
        if (screen)
            ReleaseDC(NULL, screen);
        w = 340 * dpi / 96;
        h = 44 * dpi / 96;
        if (over && GetWindowRect(over, &r)) {
            note_centre.x = (r.left + r.right) / 2;
            note_centre.y = (r.top + r.bottom) / 2;
        } else if (!note_centre.x && !note_centre.y) {
            note_centre.x = GetSystemMetrics(SM_CXSCREEN) / 2;
            note_centre.y = GetSystemMetrics(SM_CYSCREEN) / 2;
        }
        note_window = CreateWindowExA(WS_EX_TOOLWINDOW | (topmost ? WS_EX_TOPMOST : 0), "STATIC", text,
                                      WS_POPUP | WS_BORDER | WS_VISIBLE | SS_CENTER | SS_CENTERIMAGE,
                                      note_centre.x - w / 2, note_centre.y - h / 2, w, h, NULL, NULL,
                                      GetModuleHandleA(NULL), NULL);
        if (note_window)
            SendMessageA(note_window, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    } else
        SetWindowTextA(note_window, text);
    if (note_window)
        UpdateWindow(note_window);
    note_pump();
}

/* ---- the INI files ---- */
/* file NULL: just the fallback (the defaults) */
static void ini_get(const char *file, const char *section, const char *key, const char *fallback, char *out, int size)
{
    if (file)
        GetPrivateProfileStringA(section, key, fallback, out, size, file);
    else
        lstrcpynA(out, fallback, size);
}

static int ini_flag(const char *section, const char *key, int fallback)
{
    return (int)GetPrivateProfileIntA(section, key, fallback, brrfix_ini) != 0;
}

/* Only a value that differs (or is missing: "\1" is no value) is written, as each write rewrites
 * the whole file, and saving sets about a hundred values */
static void ini_set(const char *file, const char *section, const char *key, const char *value)
{
    char now[MAX_PATH * 2];
    GetPrivateProfileStringA(section, key, "\1", now, sizeof now, file);
    if (strcmp(now, value))
        WritePrivateProfileStringA(section, key, value, file);
    note_pump();
}

/* ---- combo boxes ---- */
/* the first count choices of list (all with -1) */
static void fill_first(HWND dialog, int id, const struct choice *list, const char *value, int count)
{
    HWND box = GetDlgItem(dialog, id);
    int i, chosen = 0;
    SendMessageA(box, CB_RESETCONTENT, 0, 0);
    for (i = 0; list[i].label && (count < 0 || i < count); i++) {
        SendMessageA(box, CB_ADDSTRING, 0, (LPARAM)list[i].label);
        if (!lstrcmpiA(list[i].value, value))
            chosen = i;
    }
    SendMessageA(box, CB_SETCURSEL, (WPARAM)chosen, 0);  /* unreadable values fall back to the first */
}

static void fill(HWND dialog, int id, const struct choice *list, const char *value)
{
    fill_first(dialog, id, list, value, -1);
}

static const char *chosen(HWND dialog, int id, const struct choice *list)
{
    LRESULT i = SendDlgItemMessageA(dialog, id, CB_GETCURSEL, 0, 0);
    return i >= 0 ? list[i].value : list[0].value;
}

/* value if the list has it, else fallback (a value from an older launcher) */
static const char *listed(const struct choice *list, const char *value, const char *fallback)
{
    int i;
    for (i = 0; list[i].label; i++)
        if (!lstrcmpiA(list[i].value, value))
            return value;
    return fallback;
}

static int preset_index(const char *value, const char *fallback)
{
    int i;
    for (i = 0; i < PRESET_COUNT; i++)
        if (!lstrcmpiA(presets[i].value, value))
            return i;
    return fallback ? preset_index(fallback, NULL) : 0;
}

/* The Scaling box: the presets of one Scaling aspect, want chosen, or its namesake in this
 * aspect (Sharp for Sharp), or the first */
static void fill_presets(HWND dialog, int square, int want)
{
    HWND box = GetDlgItem(dialog, IDC_PRESET);
    int i, chosen_item = 0;
    SendMessageA(box, CB_RESETCONTENT, 0, 0);
    for (i = 0; i < PRESET_COUNT; i++) {
        LRESULT item;
        if (presets[i].square != square)
            continue;
        item = SendMessageA(box, CB_ADDSTRING, 0, (LPARAM)presets[i].label);
        SendMessageA(box, CB_SETITEMDATA, (WPARAM)item, (LPARAM)i);
        if (i == want || (presets[want].square != square && !lstrcmpA(presets[i].label, presets[want].label)))
            chosen_item = (int)item;
    }
    SendMessageA(box, CB_SETCURSEL, (WPARAM)chosen_item, 0);
}

/* the preset the Scaling box shows (index into presets), or -1 */
static int shown_preset(HWND dialog)
{
    LRESULT item = SendDlgItemMessageA(dialog, IDC_PRESET, CB_GETCURSEL, 0, 0);
    return item >= 0 ? (int)SendDlgItemMessageA(dialog, IDC_PRESET, CB_GETITEMDATA, (WPARAM)item, 0) : -1;
}

/* both boxes showing a preset */
static void show_preset(HWND dialog, int preset)
{
    fill(dialog, IDC_ASPECT, aspects, presets[preset].square ? "square" : "4:3");
    fill_presets(dialog, presets[preset].square, preset);
}

static void check(HWND dialog, int id, int on) { CheckDlgButton(dialog, id, on ? BST_CHECKED : BST_UNCHECKED); }
static int checked(HWND dialog, int id) { return IsDlgButtonChecked(dialog, id) == BST_CHECKED; }
static void enable(HWND dialog, int id, int on) { EnableWindow(GetDlgItem(dialog, id), on); }

/* ---- the tabs ---- */
/* All the settings are in one dialog; a tab shows its own controls and hides the rest.
 * resource.h numbers each tab's controls in its own hundred (tab_pages, in the tabs' order).
 * Every tab is there with either experience; Updates is always the last tab (the director,
 * 2026-11-25), with a "*" when a newer version is out. Cut content has had a tab of its own since
 * 2026-12-10 (the director: "maybe move "Cut Content" to its own tab"), named Content since
 * 2026-12-11 (the director: "We could perhaps use this for other things in future"); the tabs'
 * padding is narrowed only as much as ten need to fit across (add_tabs). */
static const char *const tab_names[] = {"General", "Display", "Renderer", "Data", "Content", "Audio",
                                        "Input", "Menus", "Advanced", "Updates"};
static const int tab_pages[] = {IDC_PAGE_GENERAL, IDC_PAGE_DISPLAY, IDC_PAGE_RENDERER, IDC_PAGE_DATA, IDC_PAGE_CUT,
                                IDC_PAGE_AUDIO, IDC_PAGE_PAD, IDC_PAGE_MENUS, IDC_PAGE_ADVANCED, IDC_PAGE_UPDATES};
#define TAB_COUNT ((int)(sizeof tab_names / sizeof tab_names[0]))

/* controls that this PC never shows (Windows 9x, Proton), whichever tab is chosen */
static int never_shown[48], never_shown_count;
static HFONT title_font;
static int current_page;  /* the page shown (tab_pages), kept when the window comes back after the game */
static int returning;     /* the window is back after the checks refused to start the game */

/* controls numbered outside their tab's hundred (resource.h), and their tab's first number */
static const int other_page[][2] = {
    {IDC_INTERP_CURVE, IDC_PAGE_RENDERER}, {IDC_THREADS, IDC_PAGE_ADVANCED}, {IDC_THREADS_LABEL, IDC_PAGE_ADVANCED}};

static int page_of(int id)
{
    int i;
    for (i = 0; i < (int)(sizeof other_page / sizeof other_page[0]); i++)
        if (other_page[i][0] == id)
            id = other_page[i][1];
    if (id >= IDC_ADVANCED_MORE && id <= IDC_ADVANCED_MORE_LAST)  /* the Advanced tab's Frames group */
        id = IDC_PAGE_ADVANCED;
    for (i = 0; i < TAB_COUNT; i++)
        if (id >= tab_pages[i] && id < tab_pages[i] + 100)
            return i;
    return -1;
}

static void hide_for_good(HWND dialog, int id)
{
    if (never_shown_count < (int)(sizeof never_shown / sizeof never_shown[0]))
        never_shown[never_shown_count++] = id;
    ShowWindow(GetDlgItem(dialog, id), SW_HIDE);
}

static int hidden_by_choice(HWND dialog, int id);

/* Accessibility tools learn which controls are showing from the events ShowWindow sends
 * (EVENT_OBJECT_SHOW and _HIDE), and with redrawing off the dialog isn't visible, so none were sent:
 * Proton's gamepad navigation (Xalia) kept the first page it saw, moving between the General tab's
 * two buttons on every tab and never reaching the other tabs' controls (the director, 2026-12-11).
 * show_page sends them itself once redrawing is back on. NotifyWinEvent is Windows 98's and NT's,
 * so it's looked up (Windows 95 has none, nor anything listening). */
#ifndef EVENT_OBJECT_SHOW
#define EVENT_OBJECT_SHOW 0x8002
#define EVENT_OBJECT_HIDE 0x8003
#endif
typedef void (WINAPI *notify_win_event_fn)(DWORD, HWND, LONG, LONG);

static void notify_shown(HWND control, int shown)
{
    static notify_win_event_fn notify;
    static int looked;
    if (!looked) {
        looked = 1;
        notify = (notify_win_event_fn)GetProcAddress(GetModuleHandleA("USER32.DLL"), "NotifyWinEvent");
    }
    if (notify)
        notify(shown ? EVENT_OBJECT_SHOW : EVENT_OBJECT_HIDE, control, 0 /* OBJID_WINDOW */, 0 /* CHILDID_SELF */);
}

static void show_page(HWND dialog, int page)
{
    HWND child, changed[512];
    char shown[512];
    int count = 0, n;
    /* not before the window first appears: turning redrawing back on would show it early */
    int visible = IsWindowVisible(dialog);
    if (visible)
        SendMessageA(dialog, WM_SETREDRAW, FALSE, 0);
    for (child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        int id = GetDlgCtrlID(child), i, show = page_of(id) == page;
        int was = (GetWindowLongA(child, GWL_STYLE) & WS_VISIBLE) != 0;
        if (page_of(id) < 0)
            continue;
        for (i = 0; i < never_shown_count; i++)
            if (never_shown[i] == id)
                show = 0;
        if (show && hidden_by_choice(dialog, id))
            show = 0;
        ShowWindow(child, show ? SW_SHOWNA : SW_HIDE);
        if (was != show && count < (int)(sizeof changed / sizeof changed[0])) {
            changed[count] = child;
            shown[count++] = (char)show;
        }
    }
    if (visible) {
        SendMessageA(dialog, WM_SETREDRAW, TRUE, 0);
        RedrawWindow(dialog, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN);
        for (n = 0; n < count; n++)
            notify_shown(changed[n], shown[n]);
    }
}

/* The tabs (each tab's item keeps its page), the shown page's selected */
static void add_tabs(HWND dialog)
{
    HWND tabs = GetDlgItem(dialog, IDC_TABS);
    TCITEMA item;
    int i;
    if (!SendMessageA(tabs, TCM_GETITEMCOUNT, 0, 0)) {
        /* each tab's text Windows' own 6 pixels (4 dialog units) from its sides, less only what
         * all ten need to fit across (the director, 2026-12-11: the tabs not "squashed up"): a
         * pixel less a side makes each tab 2 narrower. The control lays its tabs out with a new
         * padding only as they're inserted, so they're measured, then put in again. comctl32
         * 4.70 onwards (Windows 95's first has neither message: its tabs scroll) */
        RECT pad = {0, 0, 4, 2}, last, inside;
        int round;
        MapDialogRect(dialog, &pad);
        GetWindowRect(tabs, &inside);  /* no border: its width is its inside's */
        inside.right -= inside.left;
        for (round = 0; round < 2; round++) {
            SendMessageA(tabs, TCM_DELETEALLITEMS, 0, 0);
            SendMessageA(tabs, TCM_SETPADDING, 0, MAKELPARAM(pad.right, pad.bottom));
            for (i = 0; i < TAB_COUNT; i++) {
                memset(&item, 0, sizeof item);
                item.mask = TCIF_TEXT | TCIF_PARAM;
                item.pszText = (LPSTR)tab_names[i];
                item.lParam = i;
                SendMessageA(tabs, TCM_INSERTITEMA, (WPARAM)i, (LPARAM)&item);
            }
            if (round || !SendMessageA(tabs, TCM_GETITEMRECT, (WPARAM)(TAB_COUNT - 1), (LPARAM)&last)
                || last.right + 4 <= inside.right)
                break;
            {
                int narrower = (last.right + 4 - inside.right + 2 * TAB_COUNT - 1) / (2 * TAB_COUNT);
                pad.right = pad.right - narrower > 2 ? pad.right - narrower : 2;
            }
        }
    }
    SendMessageA(tabs, TCM_SETCURSEL, (WPARAM)current_page, 0);
    show_page(dialog, current_page);
}

/* the page of the tab chosen */
static int chosen_page(HWND dialog)
{
    TCITEMA item;
    int tab = (int)SendDlgItemMessageA(dialog, IDC_TABS, TCM_GETCURSEL, 0, 0);
    memset(&item, 0, sizeof item);
    item.mask = TCIF_PARAM;
    if (tab < 0 || !SendDlgItemMessageA(dialog, IDC_TABS, TCM_GETITEMA, (WPARAM)tab, (LPARAM)&item))
        return current_page;
    return (int)item.lParam;
}

/* the title on the General tab, in bold */
#define RELEASES_URL "https://github.com/reeshub/brrfix/releases"
#define PADDB_URL "https://github.com/mdqinc/SDL_GameControllerDB"

/* The Updates tab's version line: the version and the day this launcher was built (the
 * compiler's __DATE__, "Nov 17 2026") */
static void show_version(HWND dialog)
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    static const char *const names[] = {"January", "February", "March", "April", "May", "June", "July",
                                        "August", "September", "October", "November", "December"};
    const char *date = __DATE__;
    char text[128];
    int month;
    for (month = 0; month < 12; month++)
        if (!memcmp(months + month * 3, date, 3))
            break;
    if (month < 12)
        wsprintfA(text, "Big Red Launcher %s, built %d %s %s", BRRFIX_VERSION,
                  (date[4] == ' ' ? 0 : date[4] - '0') * 10 + date[5] - '0', names[month], date + 7);
    else
        wsprintfA(text, "Big Red Launcher %s, built %s", BRRFIX_VERSION, date);
    SetDlgItemTextA(dialog, IDC_VERSION, text);
}

static void set_title(HWND dialog)
{
    char text[96];
    LOGFONTA font;
    HFONT normal = (HFONT)SendMessageA(dialog, WM_GETFONT, 0, 0);
    wsprintfA(text, "Big Red Launcher %s by ctrl-alt-rees", BRRFIX_VERSION);
    SetDlgItemTextA(dialog, IDC_TITLE, text);
    if (normal && GetObjectA(normal, sizeof font, &font)) {
        font.lfWeight = FW_BOLD;
        title_font = CreateFontIndirectA(&font);
        if (title_font)
            SendDlgItemMessageA(dialog, IDC_TITLE, WM_SETFONT, (WPARAM)title_font, FALSE);
    }
}

/* Whether the Modern experience is chosen (on Windows 95, 98 and ME only with [launcher]
 * allow_modern_on_legacy=1, after a warning: the director, 2026-12-19, to see whether fast 9x
 * PCs gain from it) */
static int new_renderer(HWND dialog)
{
    (void)dialog;
    return modern && (!windows_9x || legacy_modern_allowed);
}

/* The director's renderer split (2026-11-15), the experiences since 2026-12-01: the 1996
 * experience (the Original renderer) offers only what the 1996 game and cnc-ddraw did (mode,
 * resolution, the full-screen scaling, smoothness, the game's 8 sound channels); the Modern one
 * (always full colour since 2026-11-27) its own resolutions and shape, draw distance, more sound
 * channels, its engine enhancements and fixes and the track fixes it alone reads. The colour
 * animation, and the Data tab's model fixes and cut content (2026-11-30), are for both; Japan's
 * hay bales and Return to globe screen after race are the Modern experience's (the director,
 * 2026-12-14: not offered with the 1996 experience). */
static int hidden_by_choice(HWND dialog, int id)
{
    int fresh = new_renderer(dialog);
    switch (id) {
    case IDC_CHANNELS:
    case IDC_CHANNELS_LABEL:
    case IDC_WIDESCREEN:
    case IDC_CONTRAST:
    case IDC_FULL_PALETTE:
    case IDC_DRAWDIST:
    case IDC_DRAWDIST_LABEL:
    case IDC_WORLD_GROUP:
    case IDC_TEXTURES:
    case IDC_TEXTURES_LABEL:
    case IDC_LIGHTING:
    case IDC_LIGHTING_LABEL:
    case IDC_DETAIL:
    case IDC_DETAIL_LABEL:
    case IDC_FOG_COLOUR_LABEL:
    case IDC_FOG_COLOUR:
    case IDC_SUN_LIGHT_LABEL:
    case IDC_SUN_LIGHT:
    case IDC_SUN_GLOW:
    case IDC_RACE_FADE:
    case IDC_MENU_LIGHTING:
    case IDC_HUDSIZE:
    case IDC_HUDSIZE_LABEL:
    case IDC_HUD_GROUP:
    case IDC_HUD_COLOUR:
    case IDC_HUD_ART:
    case IDC_MENU_COLOUR:
    case IDC_WIDEMENUS:
    case IDC_GROUND_PERSP:
    case IDC_SORT_FOOT:
    case IDC_CLOSE_GAPS:
    case IDC_GROUND_DEPTH:
    case IDC_GROUND_LIGHT:
    case IDC_GROUND_SHADOWS:
    case IDC_FLAT_OBJECTS:
    case IDC_QUIET_INTROS:
    case IDC_DATA_GAPS:
    case IDC_DATA_COLLISION:
    case IDC_DATA_SKIES:
    case IDC_DATA_GERMANY:
    case IDC_DATA_AUSTRALIA:
    case IDC_DATA_MARS:
    case IDC_DATA_HAWAII:
    case IDC_DATA_EGYPT:
    case IDC_DATA_HAIR:
    case IDC_DATA_LIGHTS:
    case IDC_DATA_CAMERAS:
    case IDC_DATA_JOIN:
    case IDC_RESULTS_SCALE:
    case IDC_OBJECT_PERSP:
    case IDC_DATA_TUNNEL_JOIN:
    case IDC_DATA_TUNNEL_ORDER:
    case IDC_MENU_3D_GROUP:
    case IDC_MENU_HIRES:
    case IDC_MENU_HIRES_LABEL:
    case IDC_THREADS:
    case IDC_THREADS_LABEL:
    case IDC_FRAME_GROUP:
    case IDC_FRAME_DISPLAY:
    case IDC_FRAME_DISPLAY_LABEL:
    case IDC_PACE:
    case IDC_PACE_LABEL:
    case IDC_INTERP_CURVE:
    case IDC_PLAYER1_TKL:
    case IDC_PLAYER2_TKL:
    case IDC_FINISHED_TRUCKS:
    case IDC_GLOBE_AFTER_RACE:
    case IDC_DATA_BALES:
    case IDC_DATA_LEVELS:
        return !fresh;
    }
    return 0;
}

/* The controllers connected now, for the Input tab's Player 1 and Player 2 (the director,
 * 2026-11-28: detected as the launcher opens): Windows' joysticks (every XInput pad is one
 * too), or failing those the XInput pads (Proton lists each pad twice there, so they're only
 * the fallback). Looked up at run time, so the imports stay Windows 95's. */
typedef UINT (WINAPI *joy_devs_fn)(void);
typedef MMRESULT (WINAPI *joy_pos_fn)(UINT, JOYINFOEX *);
typedef DWORD (WINAPI *xinput_state_fn)(DWORD, void *);
static int count_controllers(void)
{
    static const char *const xinputs[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
    HMODULE winmm = LoadLibraryA("winmm.dll");
    int n = 0, i;
    if (winmm) {
        joy_devs_fn devs = (joy_devs_fn)GetProcAddress(winmm, "joyGetNumDevs");
        joy_pos_fn pos = (joy_pos_fn)GetProcAddress(winmm, "joyGetPosEx");
        UINT count = devs && pos ? devs() : 0, j;
        for (j = 0; j < count && j < 16; j++) {
            JOYINFOEX info;
            memset(&info, 0, sizeof info);
            info.dwSize = sizeof info;
            info.dwFlags = JOY_RETURNALL;
            if (pos(j, &info) == JOYERR_NOERROR)
                n++;
        }
    }
    for (i = 0; !n && !windows_9x && i < (int)(sizeof xinputs / sizeof xinputs[0]); i++) {
        HMODULE x = LoadLibraryA(xinputs[i]);
        xinput_state_fn get = x ? (xinput_state_fn)GetProcAddress(x, "XInputGetState") : NULL;
        DWORD slot;
        unsigned char state[16];
        if (!get)
            continue;
        for (slot = 0; slot < 4; slot++)
            if (get(slot, state) == 0)
                n++;
        break;
    }
    return n;
}

/* a control's place, in dialog units */
static void place(HWND dialog, int id, int x, int y, int w, int h)
{
    RECT r;
    r.left = x;
    r.top = y;
    r.right = x + w;
    r.bottom = y + h;
    MapDialogRect(dialog, &r);
    SetWindowPos(GetDlgItem(dialog, id), NULL, r.left, r.top, r.right - r.left, r.bottom - r.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

/* whether this PC and the chosen experience show a control */
static int shown_here(HWND dialog, int id)
{
    int i;
    for (i = 0; i < never_shown_count; i++)
        if (never_shown[i] == id)
            return 0;
    return !hidden_by_choice(dialog, id);
}

/* A full-width group's rows, by launcher.rc's rules: cells in two columns (x 18 and 180, or the
 * grid's own right column: the Renderer tab's halves, 18 and 164, the director, 2026-12-01) or
 * across the whole row, 14 units apart, only those shown here, so each group is as tall as the
 * rows it shows (the director, 2026-12-01). A row starting with a tick box under a row with a
 * box of choices is 4 units lower (BELOW_BOX), and a group whose last row has a box of choices
 * 4 units taller, so the gaps look even (the box is 12 units tall, a tick box 10). */
#define BELOW_BOX 4
struct grid { HWND dialog; int top, y, column, used, row_box, last_row_box, right; };

static void grid_start(struct grid *g, HWND dialog, int top)
{
    g->dialog = dialog;
    g->top = top;
    g->y = top + 12;
    g->column = 0;
    g->used = 0;
    g->row_box = g->last_row_box = 0;
    g->right = 180;
}

static void grid_next(struct grid *g, int whole)
{
    if (whole || g->column) {
        g->y += 14;
        g->column = 0;
        g->last_row_box = g->row_box;
        g->row_box = 0;
    } else
        g->column = 1;
}

/* a tick box in the next column, or across a row of its own */
static void grid_check(struct grid *g, int id, int whole)
{
    if (!shown_here(g->dialog, id))
        return;
    if (whole && g->column)
        grid_next(g, 1);
    if (!g->column && g->last_row_box) {
        g->y += BELOW_BOX;
        g->last_row_box = 0;
    }
    place(g->dialog, id, g->column ? g->right : 18, g->y,
          whole ? 288 : g->column ? 306 - g->right : (g->right - 22 < 144 ? g->right - 22 : 144), 10);
    g->used = 1;
    grid_next(g, whole);
}

/* a label (label_w wide, 2 units lower) and its box in the next column */
static void grid_combo(struct grid *g, int label, int box, int label_w, int box_w, int list_h)
{
    int x = g->column ? g->right : 18;
    if (!shown_here(g->dialog, box))
        return;
    place(g->dialog, label, x, g->y + 2, label_w, 8);
    place(g->dialog, box, x + label_w + 2, g->y, box_w, list_h);
    g->used = 1;
    g->row_box = 1;
    grid_next(g, 0);
}

/* the group round its rows (down to the last row's 10 units and 8 below them); the next
 * group's top, 4 units under it (or this one's, if it shows nothing) */
static int grid_end(struct grid *g, int group)
{
    int bottom;
    if (!g->used)
        return g->top;
    if (g->column)
        grid_next(g, 1);
    bottom = g->y - 14 + 10 + 8 + (g->last_row_box ? BELOW_BOX : 0);  /* a box's row: 4 more */
    place(g->dialog, group, 12, g->top, 300, bottom - g->top);
    return bottom + 4;
}

/* The Display tab: Display (Mode, Resolution and, with the Modern experience, Native
 * widescreen) and Frame rate beside it, as tall as each other, and under them Scaling
 * (cnc-ddraw), which Windows 95, 98 and ME don't show */
static int under_wine(void);

/* Vsync: only where there's no cnc-ddraw (Windows 95, 98 and ME; not Wine): with it, its own
 * render thread already waits for the refresh (ddraw.ini maxfps=-1), and a compositor (Windows
 * 10 and 11, Proton, the Steam Deck) shows no tearing (the director, 2026-12-01: removed) */
static int vsync_shown(void)
{
    return windows_9x && !under_wine();
}

static void layout_display(HWND dialog)
{
    int y = 36, height, rate;
#define ROW(label, box, list) (place(dialog, label, 18, y + 2, 54, 8), place(dialog, box, 74, y, 88, list), y += 14)
    ROW(IDC_MODE_LABEL, IDC_MODE, 60);
    ROW(IDC_RESOLUTION_LABEL, IDC_RESOLUTION, 90);
#undef ROW
    if (new_renderer(dialog)) {
        place(dialog, IDC_WIDESCREEN, 18, y + BELOW_BOX, 144, 10);
        y += 14 + BELOW_BOX;
        height = y - 14 + 10 + 8 - 24;  /* down to the last row's 10 units and 8 below them */
    } else
        height = y - 14 + 10 + 8 + BELOW_BOX - 24;  /* a box last: 4 more */
    rate = vsync_shown() ? 48 : 34;  /* Frame rate: Target, and Vsync under it */
    if (height < rate)
        height = rate;
    place(dialog, IDC_DISPLAY_GROUP, 12, 24, 156, height);
    place(dialog, IDC_FRAME_RATE_GROUP, 174, 24, 138, height);
    place(dialog, IDC_VSYNC, 180, 36 + 14 + BELOW_BOX, 126, 10);
    /* Scaling (cnc-ddraw) and HUD side by side under them, as wide as Display and Frame rate (the
     * director, 2026-12-01): two rows each, a box over a box and a box over a tick box */
    y = 24 + height + 4;
    place(dialog, IDC_SCALING_GROUP, 12, y, 156, 62);
    place(dialog, IDC_ASPECT_LABEL, 18, y + 14, 54, 8);
    place(dialog, IDC_ASPECT, 74, y + 12, 88, 60);
    place(dialog, IDC_PRESET_LABEL, 18, y + 28, 54, 8);
    place(dialog, IDC_PRESET, 74, y + 26, 88, 80);
    place(dialog, IDC_HUD_GROUP, 174, y, 138, 62);
    place(dialog, IDC_HUDSIZE_LABEL, 180, y + 14, 56, 8);
    place(dialog, IDC_HUDSIZE, 238, y + 12, 68, 60);
    place(dialog, IDC_HUD_COLOUR, 180, y + 26 + BELOW_BOX, 126, 10);
    place(dialog, IDC_HUD_ART, 180, y + 40 + BELOW_BOX, 126, 10);
}

/* The Renderer tab: Camera smoothness (launcher.rc places it), then the Modern experience's
 * Engine enhancements (its five boxes of choices, the sixth place HUD size's until it moved to the
 * Display tab, then its tick boxes) and Engine fixes (the 1996
 * experience: only its colour animation); in two equal halves (the director, 2026-12-01) */
#define RENDERER_RIGHT 164
static void layout_renderer(HWND dialog)
{
    struct grid g;
    int y;
    grid_start(&g, dialog, 62);
    g.right = RENDERER_RIGHT;
    /* the right column's labels as wide as Camera smoothness's Extra smoothing, so its boxes
     * line up under that one (launcher.rc: 226) */
    grid_combo(&g, IDC_DRAWDIST_LABEL, IDC_DRAWDIST, 48, 92, 60);
    grid_combo(&g, IDC_LIGHTING_LABEL, IDC_LIGHTING, 60, 80, 60);
    grid_combo(&g, IDC_TEXTURES_LABEL, IDC_TEXTURES, 48, 92, 60);
    grid_combo(&g, IDC_DETAIL_LABEL, IDC_DETAIL, 60, 80, 60);
    grid_combo(&g, IDC_FOG_COLOUR_LABEL, IDC_FOG_COLOUR, 48, 92, 60);
    grid_combo(&g, IDC_SUN_LIGHT_LABEL, IDC_SUN_LIGHT, 60, 80, 60);  /* HUD size's old place (2026-12-17) */
    grid_check(&g, IDC_GROUND_LIGHT, 0);
    grid_check(&g, IDC_GROUND_SHADOWS, 0);
    grid_check(&g, IDC_SORT_FOOT, 0);
    grid_check(&g, IDC_CONTRAST, 0);
    grid_check(&g, IDC_FINISHED_TRUCKS, 0);  /* the director, 2026-12-11 (the Content tab for a day) */
    grid_check(&g, IDC_FULL_PALETTE, 0);  /* the director, 2026-12-15 */
    grid_check(&g, IDC_SUN_GLOW, 0);  /* the director, 2026-12-19 */
    grid_check(&g, IDC_RACE_FADE, 0);
    y = grid_end(&g, IDC_WORLD_GROUP);
    grid_start(&g, dialog, y);
    g.right = RENDERER_RIGHT;
    grid_check(&g, IDC_GROUND_PERSP, 0);
    grid_check(&g, IDC_OBJECT_PERSP, 0);
    grid_check(&g, IDC_CLOSE_GAPS, 0);
    grid_check(&g, IDC_DATA_JOIN, 0);
    grid_check(&g, IDC_DATA_TUNNEL_JOIN, 0);
    grid_check(&g, IDC_DATA_TUNNEL_ORDER, 0);
    grid_check(&g, IDC_COLOUR_ANIM, 0);
    grid_check(&g, IDC_FLAT_OBJECTS, 0);
    grid_check(&g, IDC_GROUND_DEPTH, 0);  /* the director, 2026-12-14 */
    grid_end(&g, IDC_FIXES_GROUP);
}

/* The Data tab: with the Modern experience every row, as launcher.rc places them; with the
 * 1996 one (and on Windows 95, 98 and ME) only the fixes it reads, each group moved up below
 * the last */
static void layout_data(HWND dialog)
{
    struct grid g;
    int y;
    grid_start(&g, dialog, 46);
    grid_check(&g, IDC_DATA_MODELS, 1);
    grid_check(&g, IDC_DATA_GAPS, 1);
    grid_check(&g, IDC_DATA_COLLISION, 1);
    grid_check(&g, IDC_DATA_CAMERAS, 1);
    grid_check(&g, IDC_DATA_HAIR, 1);
    grid_check(&g, IDC_DATA_LIGHTS, 1);
    y = grid_end(&g, IDC_DATA_GROUP);
    grid_start(&g, dialog, y);
    grid_check(&g, IDC_DATA_BALES, 1);
    grid_check(&g, IDC_DATA_SKIES, 1);
    grid_check(&g, IDC_DATA_GERMANY, 1);
    grid_check(&g, IDC_DATA_AUSTRALIA, 1);
    grid_check(&g, IDC_DATA_MARS, 1);
    grid_check(&g, IDC_DATA_HAWAII, 1);
    grid_check(&g, IDC_DATA_EGYPT, 1);
    grid_end(&g, IDC_DATA_LEVELS);
}

/* The Content tab (Cut content: the Data tab's last group until 2026-12-10): its note, then the courses */
static void layout_cut(HWND dialog)
{
    struct grid g;
    grid_start(&g, dialog, 24);
    place(dialog, IDC_DATA_CUT_NOTE, 18, g.y, 288, 16);
    g.y += 20;
    grid_check(&g, IDC_DATA_TEST1, 1);
    grid_check(&g, IDC_DATA_CITY3, 1);
    grid_check(&g, IDC_DATA_RACEABLE, 1);
    grid_end(&g, IDC_DATA_CUT_GROUP);
}

/* The Advanced tab: Game and Clock (launcher.rc places them), the Modern experience's Frames,
 * the DOS version, and Troubleshooting last, with Log its last row (the director, 2026-12-01) */
static void layout_advanced(HWND dialog)
{
    int fresh = new_renderer(dialog), y = fresh ? 166 : 114, top;
    place(dialog, IDC_DOS_GROUP, 12, y, 300, 34);
    place(dialog, IDC_DOSPATCH, 18, y + 12, 96, 14);
    place(dialog, IDC_DOS_NOTE, 120, y + 12, 186, 16);
    top = y + 38;
    y = top + 12;
    if (fresh) {  /* the box and the tick box below it 4 units further apart than rows of tick boxes */
        place(dialog, IDC_THREADS_LABEL, 18, y + 2, 60, 8);
        place(dialog, IDC_THREADS, 80, y, 64, 80);
        y += 14 + BELOW_BOX;
    }
    place(dialog, IDC_LOG, 18, y, 200, 10);
    place(dialog, IDC_TROUBLE_GROUP, 12, top, 300, y + 10 + 8 - top);
}

/* the Updates tab's news, from the check (update_check below): 0 not known (yet), 1 this is
 * the latest, 2 a newer one is out */
static volatile LONG update_state;

/* The Updates tab: Check for updates automatically (not on Windows 95, 98 and ME), the news
 * (two lines when a newer version is out) and the Releases button, 8 units under it */
static void layout_updates(HWND dialog)
{
    int y = 70, tall = update_state == 2 ? 16 : 8;
    if (!windows_9x) {
        place(dialog, IDC_CHECK_UPDATES, 18, y, 200, 10);
        y += 14;
    }
    place(dialog, IDC_UPDATE_TEXT, 18, y, 288, tall);
    y += tall + 8;
    place(dialog, IDC_RELEASES, 18, y, 100, 14);
    place(dialog, IDC_NEW_GROUP, 12, 58, 300, y + 14 + 6 - 58);
}

/* A static text's height in dialog units, wrapped at width (units) as the control wraps it */
static int text_height(HWND dialog, int id, int width)
{
    char text[640];
    RECT units = {0, 0, 0, 8}, box = {0, 0, 0, 0};
    HWND control = GetDlgItem(dialog, id);
    HDC dc = GetDC(control);
    HFONT font = (HFONT)SendMessageA(control, WM_GETFONT, 0, 0), old = NULL;
    units.right = width;
    MapDialogRect(dialog, &units);
    GetDlgItemTextA(dialog, id, text, sizeof text);
    if (!dc)
        return 40;
    if (font)
        old = (HFONT)SelectObject(dc, font);
    box.right = units.right;
    DrawTextA(dc, text, -1, &box, DT_CALCRECT | DT_WORDBREAK | DT_CENTER | DT_NOPREFIX);
    if (old)
        SelectObject(dc, old);
    ReleaseDC(control, dc);
    return units.bottom > 0 ? (box.bottom * 8 + units.bottom - 1) / units.bottom : 40;
}

/* The General tab: each experience's button centred, its text under it, and the group round
 * them, as much room below the last text as above the first button (the director, 2026-12-01) */
static void layout_general(HWND dialog)
{
    int y = 104, h;
    place(dialog, IDC_PERIOD, 107, y, 110, 20);
    y += 24;
    h = text_height(dialog, IDC_PERIOD_TEXT, 288);
    place(dialog, IDC_PERIOD_TEXT, 18, y, 288, h);
    y += h + 12;
    place(dialog, IDC_MODERN, 107, y, 110, 20);
    y += 24;
    h = text_height(dialog, IDC_MODERN_TEXT, 288);
    place(dialog, IDC_MODERN_TEXT, 18, y, 288, h);
    y += h;
    /* the frame's line is drawn about 4 units below the group's top, so 10 above the button */
    place(dialog, IDC_DEFAULTS_GROUP, 12, 94, 300, y + 6 - 94);
}

/* The Menus tab: the Navigation group as tall as its rows ("Suppress menu sound FX when track
 * intro is playing" and "Return to globe screen after race" are the Modern experience's, the
 * director, 2026-12-03 and 2026-12-14) */
static void layout_menus(HWND dialog)
{
    int modern = new_renderer(dialog);
    place(dialog, IDC_MENU_GROUP, 12, 24, 300, modern ? 76 : 48);
}

/* every tab's places for the chosen experience, then the page shown again */
static void layout_all(HWND dialog)
{
    layout_general(dialog);
    layout_display(dialog);
    layout_renderer(dialog);
    layout_data(dialog);
    layout_cut(dialog);
    layout_menus(dialog);
    layout_advanced(dialog);
    layout_updates(dialog);
    show_page(dialog, current_page);
}

/* The tabs as tall as the tallest page the chosen experience shows here (its lowest control, 6
 * units above the tabs' bottom, as at their sides), the controls under them and the window moved
 * to match: on Windows 95, 98 and ME, whose pages are shorter, the window is too, and fits an
 * 800x600 screen (the director, 2026-12-19; 640x480 until then, before 9x offered the Modern
 * experience: 486x448 with the 1996 experience, 486x520 with Modern); on Windows 2000 onwards it's as tall as the experience's pages need (the
 * director, 2026-11-27: bigger than 640x480 allows, if need be), and changes when the experience
 * does (the director, 2026-12-01), staying centred where it was. Measured with GetWindowRect only
 * (the game imports it, so Windows 95 has it): the window's inside starts where the tabs' screen
 * position less their place in launcher.rc says. */
#define TABS_X 6
#define TABS_Y 4
static void fit_window(HWND dialog)
{
    static const int below[] = {IDC_SKIP, IDC_HELPFILE, IDOK, IDC_SAVE, IDCANCEL};
    HWND tabs = GetDlgItem(dialog, IDC_TABS), child;
    RECT r, units = {TABS_X, TABS_Y, 0, 6}, work, credit = {0, 0, 0, 8 + 16};
    int lowest = 0, shift, i, origin_x, origin_y, top, pinned = shown_here(dialog, IDC_PADDB);
    layout_all(dialog);
    MapDialogRect(dialog, &units);
    MapDialogRect(dialog, &credit);
    for (child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        int id = GetDlgCtrlID(child);
        if (page_of(id) < 0 || !shown_here(dialog, id) || id == IDC_PADDB || id == IDC_PADDB_NOTE)
            continue;
        GetWindowRect(child, &r);
        if (id == IDC_VIB_GROUP && pinned)  /* room under it for the credit, 8 units down */
            r.bottom += credit.bottom;
        if (!lowest || r.bottom > lowest)
            lowest = r.bottom;
    }
    GetWindowRect(tabs, &r);
    shift = r.bottom - (lowest + units.bottom);
    origin_x = r.left - units.left;
    origin_y = r.top - units.top;
    /* the Input tab's SDL_GameControllerDB credit and button at the foot of the tab (the
     * director, 2026-12-01), the credit's last line 6 units above the tabs' bottom */
    if (pinned) {
        RECT note = {18, 0, 18 + 196, 16}, button = {222, 0, 222 + 84, 14};
        int foot = r.bottom - shift - origin_y - units.bottom;
        MapDialogRect(dialog, &note);
        MapDialogRect(dialog, &button);
        SetWindowPos(GetDlgItem(dialog, IDC_PADDB_NOTE), NULL, note.left, foot - (note.bottom - note.top),
                     note.right - note.left, note.bottom - note.top, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(GetDlgItem(dialog, IDC_PADDB), NULL, button.left,
                     foot - (note.bottom - note.top + button.bottom - button.top) / 2,
                     button.right - button.left, button.bottom - button.top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (!lowest || !shift)
        return;
    SetWindowPos(tabs, NULL, 0, 0, r.right - r.left, r.bottom - r.top - shift, SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
    for (i = 0; i < (int)(sizeof below / sizeof below[0]); i++) {
        GetWindowRect(GetDlgItem(dialog, below[i]), &r);
        SetWindowPos(GetDlgItem(dialog, below[i]), NULL, r.left - origin_x, r.top - origin_y - shift, 0, 0,
                     SWP_NOZORDER | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    GetWindowRect(dialog, &r);  /* still centred (DS_CENTER placed it), and on the screen */
    top = r.top + shift / 2;
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    if (top + (r.bottom - r.top - shift) > work.bottom)
        top = work.bottom - (r.bottom - r.top - shift);
    if (top < work.top)
        top = work.top;
    SetWindowPos(dialog, NULL, r.left, top, r.right - r.left, r.bottom - r.top - shift, SWP_NOZORDER | SWP_NOACTIVATE);
    RedrawWindow(dialog, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN);
}

/* Whether native widescreen can apply: the screen is wider than 4:3 */
static int wide_screen(void)
{
    return GetSystemMetrics(SM_CXSCREEN) * 3 > GetSystemMetrics(SM_CYSCREEN) * 4;
}

/* The Modern renderer's window (cnc-ddraw's), the largest that fits 85% of the desktop's work
 * area, so that races at Full and Half are enlarged by whole numbers (the director, 2026-12-01:
 * the game first): 4:3, a multiple of 32 wide (1216x912 at 1080p); or with wide (native
 * widescreen) the screen's shape, as near as a multiple of 32 wide allows, and a multiple of 200
 * tall, so the menus fill its height in whole rows (1408x800 at 1080p). A window_scale of 1 to 8 in
 * BRRFIX.INI (set by hand; the launcher no longer offers it) is that multiple of 640x480. */
static void modern_window_size(int wide, int *w, int *h)
{
    char v[16];
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN), most_w, most_h, ww, hh;
    RECT work;
    ini_get(brrfix_ini, "display", "window_scale", DEFAULT_DISPLAY_WINDOW_SCALE, v, sizeof v);
    if (v[0] >= '1' && v[0] <= '8' && !v[1]) {
        *w = 640 * (v[0] - '0');
        *h = 480 * (v[0] - '0');
        return;
    }
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    most_w = (work.right - work.left) * 85 / 100;
    most_h = (work.bottom - work.top) * 85 / 100;
    ww = hh = 0;
    if (wide && sw > 0 && sh > 0)
        for (hh = most_h / 200 * 200; hh >= 600; hh -= 200) {
            ww = (hh * sw / sh + 16) & ~31;
            if (ww <= most_w)
                break;
        }
    if (hh < 600) {  /* 4:3 (or too small for a wide one) */
        ww = most_h * 4 / 3 < most_w ? most_h * 4 / 3 : most_w;
        ww &= ~31;
        hh = ww * 3 / 4;
    }
    if (ww < 640 || hh < 480) {
        ww = 640;
        hh = 480;
    }
    *w = ww;
    *h = hh;
}

/* What the Modern experience's races are drawn for: the screen, or in a window the window (of
 * the screen's shape with Native widescreen ticked) */
static void max_area(HWND dialog, int *w, int *h)
{
    if (!lstrcmpiA(chosen(dialog, IDC_MODE, modes), "windowed"))
        modern_window_size(checked(dialog, IDC_WIDESCREEN) && wide_screen(), w, h);
    else {
        *w = GetSystemMetrics(SM_CXSCREEN);
        *h = GetSystemMetrics(SM_CYSCREEN);
    }
}

/* A Max race's size for an area, as PATCH.DLL works it out (render.c, race_view_size): part of
 * its height, at its shape with native widescreen or else 4:3, a multiple of 16 wide */
static void race_size(int area_w, int area_h, int part, int wide, int *w, int *h)
{
    int sw = wide ? area_w : 4, sh = wide ? area_h : 3, ww, hh = area_h / part;
    ww = hh * sw / sh;
    if (ww > area_w)
        ww = area_w;
    ww &= ~15;
    *w = ww;
    *h = ww * sh / sw;
}

/* The Resolution box (the director, 2026-12-01). With the Modern experience: the races' size at
 * the screen's (or the window's) own height, then at half, a quarter and an eighth of it, at the
 * screen's shape with Native widescreen ticked or else 4:3 (1920x1080 (Full), 960x540 (Half) on
 * 1080p; 1440x1080, 720x540 in 4:3), while bigger than 640x480 and not 640x480 itself; then the
 * 1996 High and Low, which are all the 1996 experience has. want is chosen, or else the nearest
 * Max size by its rows, or else High. */
static void fill_resolutions(HWND dialog, int want)
{
    static const char *const parts[] = {"", "Full", "Half", "", "Quarter", "", "", "", "Eighth"};
    HWND box = GetDlgItem(dialog, IDC_RESOLUTION);
    int chosen_item = -1, best_rows = -1, i;
    SendMessageA(box, CB_RESETCONTENT, 0, 0);
    if (new_renderer(dialog)) {
        int w, h, part, rows, wide;
        max_area(dialog, &w, &h);
        wide = checked(dialog, IDC_WIDESCREEN) && w * 3 > h * 4;
        rows = want >= RES_ROWS ? want - RES_ROWS : want > RES_MAX ? h / (want - RES_MAX) : -1;
        if (rows > h)
            rows = h;
        for (part = 1; part <= 8; part *= 2) {
            char label[48];
            LRESULT item;
            int pw, ph, off;
            race_size(w, h, part, wide, &pw, &ph);
            if (pw < 640 || ph < 480 || (pw == 640 && ph == 480))
                break;
            wsprintfA(label, "%dx%d (%s)", pw, ph, parts[part]);
            item = SendMessageA(box, CB_ADDSTRING, 0, (LPARAM)label);
            SendMessageA(box, CB_SETITEMDATA, (WPARAM)item, RES_MAX + part);
            off = h / part > rows ? h / part - rows : rows - h / part;
            if (rows >= 0 && (best_rows < 0 || off < best_rows)) {
                best_rows = off;
                chosen_item = (int)item;
            }
        }
    }
    for (i = 0; resolutions[i].label; i++)
        ;
    while (i-- > 0) {  /* High above Low: the whole list largest first (the director, 2026-12-01) */
        LRESULT item = SendMessageA(box, CB_ADDSTRING, 0, (LPARAM)resolutions[i].label);
        SendMessageA(box, CB_SETITEMDATA, (WPARAM)item, !lstrcmpiA(resolutions[i].value, "low") ? RES_LOW : RES_HIGH);
        if ((want == RES_LOW) == !lstrcmpiA(resolutions[i].value, "low") && (want <= RES_HIGH || chosen_item < 0))
            chosen_item = (int)item;
    }
    SendMessageA(box, CB_SETCURSEL, (WPARAM)chosen_item, 0);
}

/* the Resolution box's choice: RES_LOW, RES_HIGH or RES_MAX + its part */
static int chosen_resolution(HWND dialog)
{
    LRESULT item = SendDlgItemMessageA(dialog, IDC_RESOLUTION, CB_GETCURSEL, 0, 0);
    return item >= 0 ? (int)SendDlgItemMessageA(dialog, IDC_RESOLUTION, CB_GETITEMDATA, (WPARAM)item, 0) : RES_HIGH;
}

/* Native widescreen in effect: a Max size with Native widescreen ticked, on a screen wider than
 * 4:3, in full screen or (since 2026-12-01) in a window, which then has the screen's shape. The
 * pictures then have that shape, so cnc-ddraw keeps it (save); the 4:3 content in them (the
 * menus, the races' 1996 vertical stretch) is drawn at the 1996 monitor's shape already, and the
 * HUD with square pixels, so Scaling aspect has nothing to do (the director, 2026-11-27). */
static int native_widescreen(HWND dialog)
{
    return new_renderer(dialog) && checked(dialog, IDC_WIDESCREEN) && chosen_resolution(dialog) > RES_MAX
        && wide_screen();
}

/* The display's refresh rate now, or 0 if Windows doesn't say (Windows 95 may answer 0 or 1,
 * "the hardware's default") */
static int refresh_rate(void)
{
    DEVMODEA mode;
    memset(&mode, 0, sizeof mode);
    mode.dmSize = sizeof mode;
    if (!EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &mode) || mode.dmDisplayFrequency <= 1)
        return 0;
    return (int)mode.dmDisplayFrequency;
}

/* The Target box (Framerate cap until 2026-12-01): Display rate, Unlocked and the rates up to the
 * display's refresh rate, where Windows says what it is (the director: none above it). A rate
 * not offered shows as Display rate. Each item's data is its place in frame_limits. */
static void fill_frame_limits(HWND dialog, const char *value)
{
    HWND box = GetDlgItem(dialog, IDC_FRAMES);
    int i, chosen_item = 0, refresh = refresh_rate();
    SendMessageA(box, CB_RESETCONTENT, 0, 0);
    for (i = 0; frame_limits[i].label; i++) {
        const char *v = frame_limits[i].value;
        int rate = 0;
        LRESULT item;
        while (*v >= '0' && *v <= '9')
            rate = rate * 10 + *v++ - '0';
        if (refresh && rate > refresh)
            continue;
        item = SendMessageA(box, CB_ADDSTRING, 0, (LPARAM)frame_limits[i].label);
        SendMessageA(box, CB_SETITEMDATA, (WPARAM)item, i);
        if (!lstrcmpiA(frame_limits[i].value, value))
            chosen_item = (int)item;
    }
    SendMessageA(box, CB_SETCURSEL, (WPARAM)chosen_item, 0);
}

static const char *chosen_frame_limit(HWND dialog)
{
    LRESULT item = SendDlgItemMessageA(dialog, IDC_FRAMES, CB_GETCURSEL, 0, 0);
    return item >= 0 ? frame_limits[SendDlgItemMessageA(dialog, IDC_FRAMES, CB_GETITEMDATA, (WPARAM)item, 0)].value
                     : frame_limits[0].value;
}

/* Grey out what the other choices make irrelevant, and lay the tabs out for the experience */
static void update_enabled(HWND dialog)
{
    static const int music_controls[] = {IDC_VOLUME_LABEL, IDC_VOLUME, IDC_FOLDER_LABEL, IDC_FOLDER, IDC_BROWSE,
                                         IDC_TRACKS};
    static const int pad_controls[] = {IDC_PAD_L1, IDC_DEADZONE, IDC_PAD_L2, IDC_SENSITIVITY, IDC_PAD_L3, IDC_LAYOUT,
                                       IDC_VIBRATION, IDC_NITRO_RUMBLE};
    const char *mode = chosen(dialog, IDC_MODE, modes);
    int full = lstrcmpiA(mode, "windowed") != 0, fresh = new_renderer(dialog);
    size_t i;
    /* the texture distance, with a draw distance of the launcher's */
    {
        int own = lstrcmpiA(chosen(dialog, IDC_DRAWDIST, distances), "0") != 0;
        enable(dialog, IDC_TEXTURES_LABEL, own);
        enable(dialog, IDC_TEXTURES, own);
    }
    /* widescreen, for the Max sizes only */
    {
        int max = chosen_resolution(dialog) > RES_MAX;
        enable(dialog, IDC_WIDESCREEN, max);
        /* the menus' backgrounds across the picture: for native widescreen only (Menus tab) */
        enable(dialog, IDC_WIDEMENUS, max && checked(dialog, IDC_WIDESCREEN));
    }
    /* the cut tracks' raceable versions, with either track */
    enable(dialog, IDC_DATA_RACEABLE, checked(dialog, IDC_DATA_TEST1) || checked(dialog, IDC_DATA_CITY3));
    /* the hills' shadows fall on the lit ground, and with sun lighting on the objects too, with the
     * scenery's shadows as well */
    enable(dialog, IDC_GROUND_SHADOWS, checked(dialog, IDC_GROUND_LIGHT)
                                       || lstrcmpiA(chosen(dialog, IDC_SUN_LIGHT, sun_lightings), "off") != 0);
    /* the sky's glow and the menus' models in the light are Sun lighting's (sky.c, light.c) */
    {
        int sun = lstrcmpiA(chosen(dialog, IDC_SUN_LIGHT, sun_lightings), "off") != 0;
        enable(dialog, IDC_SUN_GLOW, sun);
        enable(dialog, IDC_MENU_LIGHTING, sun);
    }
    /* the joins' stretching is read only with Close gaps between polygons off: with it, solid joins
     * meets those pieces at their own corners (joins.c, weld.c) */
    enable(dialog, IDC_DATA_JOIN, !checked(dialog, IDC_CLOSE_GAPS));
    enable(dialog, IDC_DATA_TUNNEL_JOIN, !checked(dialog, IDC_CLOSE_GAPS));
    /* the curve is the interpolation's */
    enable(dialog, IDC_INTERP_CURVE, checked(dialog, IDC_INTERP));
    /* pacing needs a frame rate to keep to (clock.c: unlocked, frames go as they come) */
    {
        int capped = lstrcmpiA(chosen_frame_limit(dialog), "0") != 0;
        enable(dialog, IDC_PACE_LABEL, capped);
        enable(dialog, IDC_PACE, capped);
    }
    /* cnc-ddraw's scaling presets: the Original renderer's full screen; the Modern renderer's
     * pictures in full screen and in its window. The boxes show the chosen experience's own. */
    if (shown_fresh != fresh) {
        int shown = shown_preset(dialog);
        if (shown_fresh >= 0 && shown >= 0)
            preset_of[shown_fresh] = shown;
        show_preset(dialog, preset_of[fresh]);
        shown_fresh = fresh;
    }
    enable(dialog, IDC_PRESET_LABEL, full || fresh);
    enable(dialog, IDC_PRESET, full || fresh);
    /* native widescreen's pictures have the screen's shape already (the menus 4:3 inside) */
    enable(dialog, IDC_ASPECT_LABEL, (full || fresh) && !native_widescreen(dialog));
    enable(dialog, IDC_ASPECT, (full || fresh) && !native_widescreen(dialog));
    layout_all(dialog);
    for (i = 0; i < sizeof music_controls / sizeof music_controls[0]; i++)
        enable(dialog, music_controls[i], checked(dialog, IDC_MUSIC));
    for (i = 0; i < sizeof pad_controls / sizeof pad_controls[0]; i++)
        enable(dialog, pad_controls[i], checked(dialog, IDC_PAD));
    /* the intensity of whichever vibration is on */
    {
        int shaking = checked(dialog, IDC_PAD) && (checked(dialog, IDC_VIBRATION) || checked(dialog, IDC_NITRO_RUMBLE));
        enable(dialog, IDC_INTENSITY_LABEL, shaking);
        enable(dialog, IDC_INTENSITY, shaking);
    }
    /* the menus' animations are the controller and keyboard navigation's (Controller / keyboard, Auto) */
    {
        int nav = lstrcmpA(chosen(dialog, IDC_MENU_NAV, menu_devices), "0") != 0;
        enable(dialog, IDC_MENU_ANIM_LABEL, nav);
        enable(dialog, IDC_MENU_ANIM, nav);
        enable(dialog, IDC_MENU_TITLES, nav);
    }
}

/* One line on each setting, shown when the mouse rests on it */
static const struct { int id; const char *text; } tips[] = {
    {IDC_MODE, "Full screen, or a window: the 1996 experience, the game's own with its 1996 menu bar; the Modern "
               "experience, the largest that fits (4:3, or the screen's shape with Native widescreen), Alt+Enter for "
               "full screen."},
    {IDC_RESOLUTION, "Full, Half, Quarter: races at your screen's (or window's) own height, or a part of it, at its "
                     "shape (Native widescreen) or 4:3, enlarged to fill it. Half is the default (Rees's favourite - "
                     "retro looks and great performance). Low and High: the game's own 1996 sizes."},
    {IDC_WIDESCREEN, "With Full, Half or Quarter on a wide screen: races (and a window) at the screen's own shape, "
                     "seeing more at the sides, Scaling aspect Square; the menus 4:3 in the middle (their backgrounds "
                     "across: Menus tab). Unticked: 4:3, Scaling aspect 4:3."},
    {IDC_WIDEMENUS, "With native widescreen: each menu's background picture across the whole screen, sharp, "
                    "its top (or top and bottom) cropped; off: the menus 4:3 with black bars."},
    {IDC_GROUND_PERSP, "Ground textures drawn the same way at every distance: the game switched method 4 squares away, "
                       "so banks beside the road twitched as you came near."},
    {IDC_FLAT_OBJECTS, "Flat objects drawn from both sides (billboards, fences, signs, flags, banners, leaves) lit by "
                       "face, one shade per surface, as the developers lit the Arctic's billboards. "
                       "Off: lit from corners the game never gave a light direction, so they show gradients."},
    {IDC_SORT_FOOT, "Objects put in drawing order by their footprint, not their height, so trees and buildings stop "
                    "showing through the hills in front of them."},
    {IDC_CLOSE_GAPS, "Pieces meant to meet (tunnel sections, barriers, signs, start grids) drawn meeting: the "
                     "corners they share land on the same pixel, edges follow their neighbours' corners, and the "
                     "holes the tracks leave in the ground under start grids, ramps and buildings are drawn as "
                     "ground. No daylight between them; only the picture changes."},
    {IDC_GROUND_DEPTH, "The ground hides exactly what's behind it, and is never painted over what's in front of it: "
                       "no fences, tunnels or barriers popping out of hills as the camera turns."},
    {IDC_GROUND_LIGHT, "The ground lit by the track's own sun, as trees, buildings and trucks are: "
                       "slopes facing the sun brighter, slopes facing away darker, flat ground as painted."},
    {IDC_GROUND_SHADOWS, "Shadows from the track's sun (low on most tracks, so they're long). Hills cast them on the "
                         "ground with Ground lighting. With Sun lighting too, buildings, trees, bridges, tunnels "
                         "and the trucks cast them as well (the trucks' soft and their own shape, instead of 1996's "
                         "black patches), and every shadow falls on trees, buildings and trucks as well as the "
                         "ground."},
    {IDC_DATA_MODELS, "3D models that crash or freeze the game, corrected as they load: Italy's statue and the nitro "
                      "flames (when the camera comes close), and a driver's mouth in the attract demo's close-ups. "
                      "Your game's files are never changed."},
    {IDC_DATA_GAPS, "Track pieces the track editor placed one unit apart (tunnels, billboards, fences, bridges) "
                    "moved together in the copies: no slits of sky, and trucks hit them where they're drawn."},
    {IDC_DATA_COLLISION, "Objects the track left partly out of its collision zones (China's jetties, Ireland's "
                         "hedges and more) made solid all over, as they look."},
    {IDC_DATA_CAMERAS, "Trackside camera points the tracks put inside hills or right on the ground, raised just clear "
                       "of it, so the trackside view shows the race. The races themselves don't change."},
    {IDC_DATA_HAIR, "The drivers in their team colour in races: Derek's hair and Georgio's hat as the driver "
                    "screen shows them, instead of always red, and the dinghy driver's suit, which was grey."},
    {IDC_DATA_LIGHTS, "The start lights' glow, a solid block round the lit lamps that read as a glow at "
                      "320x200, taken away: the housing as round unlit lamps. The lamps stay as they are."},
    {IDC_DATA_JOIN, "Crash barriers, city blocks and the water tracks' platforms, which the tracks "
                    "place a little further apart than they are long, drawn longer towards each other, so no "
                    "sky shows between them. Only what's drawn changes: nothing is copied, and the races don't change. "
                    "Only with Close gaps between polygons off."},
    {IDC_OBJECT_PERSP, "The textures of buildings, vehicles and other objects worked out with more "
                       "precision than the engine kept, so they stay put as the camera moves (Italy's shop fronts)."},
    {IDC_DATA_TUNNEL_JOIN, "The pieces of the tracks' tunnels drawn overlapping a little where they "
                           "meet, so no slits show between them. Only what's drawn changes. Only with Close gaps "
                           "between polygons off."},
    {IDC_DATA_TUNNEL_ORDER, "While the camera is inside a tunnel, that tunnel is drawn after the "
                            "ground around it, so grass beyond its end no longer shows through its walls (Italy)."},
    {IDC_DATA_BALES, "Japan's seven hay bales and three chevrons, which the track left out, so they were never "
                     "drawn and trucks drove through them: put back."},
    {IDC_DATA_SKIES, "Lighter skies instead of the deep purple: Norway's blue for Italy and Australia, the Arctic's "
                     "pale purple for Scotland and Russia. Windows and rotors drawn in the sky's colours, and the fog, follow it."},
    {IDC_DATA_GERMANY, "Germany: the chequered start line moved to the middle between its two start-light towers, and "
                       "the last checkpoint's banner, whose top the footbridge hid, hung under the bridge."},
    {IDC_DATA_AUSTRALIA, "Australia: the two crash barriers beside the construction site checkpoint, which leant into "
                         "the ground and through the banner's post, stood upright on the slope."},
    {IDC_DATA_MARS, "Mars: the spire's warning lights flash, as on the later Epson promotional release; a slip in the "
                    "track's file left them unlit in this version."},
    {IDC_DATA_EGYPT, "Egypt: the palm trees without the dark red square at their feet, and the rocks along the start "
                     "without the dark red squares painted into the ground under them."},
    {IDC_DATA_HAWAII, "Hawaii: the palm trees without the grey square at their feet, made for the city tracks' "
                      "pavements, so the grass shows."},
    {IDC_DATA_TEST1, "Developer's square: the developers' test track of ramps, decks and tunnels, "
                     "with its own recorded opponents, on the single race's globe (England) as it was left: no "
                     "checkpoints, so drive around and leave with Esc. CD music no track played."},
    {IDC_DATA_CITY3, "Unfinished city: a city track that was never finished, on the single race's globe (the USA) as it "
                     "was left: its recorded opponents drive another track's laps across it, and there are no "
                     "checkpoints. Its track picture is the 1996 placeholder."},
    {IDC_DATA_RACEABLE, "The cut tracks made raceable: a start line and two checkpoints added, placed as the other "
                        "tracks' are; Developer's square over 3 laps, Unfinished city alone (its opponents' laps were "
                        "another track's), its START banner lifted off the road."},
    {IDC_FINISHED_TRUCKS, "Single races and tournaments: a computer truck that has finished is pushed and bounces "
                          "when it's hit, as the player's truck does, then brakes to a stop, instead of standing like a wall."},
    {IDC_CONTRAST, "Races with more contrast: the game's colours stop well short of white, so the highlights are "
                   "brightened and the shadows kept. Not the menus or the race dashboard."},
    {IDC_FULL_PALETTE, "Every colour of the game's palettes, as the DOS version shows them: the 1996 Windows version "
                       "kept 20 of the 256 for Windows' own colours. Few pictures use them; Developer's square's "
                       "picture (Content tab) does."},
    {IDC_COLOUR_ANIM, "The colour cycling of four tracks (Hawaii, Italy, Venus and Spain) that the DOS version "
                      "had and the Windows version lost."},
    {IDC_ASPECT, "The shape cnc-ddraw shows the picture at: 4:3, as a 1996 monitor showed the game's 320x200, "
                 "or square pixels. Native widescreen draws the 4:3 shape itself, so it's greyed out then."},
    {IDC_PRESET, "How cnc-ddraw enlarges the picture to fill the screen's (or window's) height: Sharp, Nearest "
                 "(plain pixels), Smooth, Integer (whole numbers, black borders) or Stretch (the whole screen)."},
    {IDC_INTERP, "Draws the vehicles and the camera between the game's 35 physics steps a second, for smooth motion."},
    {IDC_INTERP_CURVE, "With interpolation: vehicles and the camera follow a smooth curve through the physics steps, so their speed changes gradually instead of 35 times a second."},
    {IDC_SMOOTHING, "Softens the camera's movement further, on top of interpolation. Not needed for the stutter fix."},
    {IDC_FRAMES, "The most pictures drawn a second: Display rate, your screen's refresh rate (the default, and with "
                 "Pacing the steadiest); Unlocked, as many as your PC can. The game runs at the same speed either way."},
    {IDC_VSYNC, "Waits for the screen's refresh before each picture: no tearing, slightly more input lag."},
    {IDC_DISTANCE_VOL, "Other vehicles' sounds fade with distance, as the game meant (on Windows every sound "
                       "played almost at full volume); also gives the game's effects volume its full range."},
    {IDC_STEREO_PAN, "Vehicles to the right sound more from the right speaker, smoothly; the game's own panning sent "
                     "anything a little off centre almost entirely to one side."},
    {IDC_LOOP_POINTS, "Engines, nitros and water noises play their start-up once, then loop only the part marked for "
                      "looping, as in the DOS version; the Windows version looped each whole recording, start-up "
                      "included."},
    {IDC_CHANNELS, "How many sounds play at once (Modern experience): the game's 8, or 16 or 32, with every truck's "
                   "engine (the game allowed 3), so more of the field is heard at once. The 1996 experience always "
                   "has the game's 8."},
    {IDC_MUSIC, "Plays the CD music from ripped tracks (trackNN.flac, .ogg or .wav) instead of the CD."},
    {IDC_VOLUME, "Music volume, on top of the game's own CD volume option."},
    {IDC_FOLDER, "The folder with the ripped tracks: Music next to the launcher, or a full path."},
    {IDC_BROWSE, "Choose the folder with the ripped tracks."},
    {IDC_PAD, "Use an Xbox-style pad, or another pad Windows reads, as the game's joystick (Players, above, chooses "
              "who uses it). The D-pad steers too."},
    {IDC_JOYCPL, "Opens Windows' game controller settings, to set up and calibrate a joystick or pad."},
    {IDC_PLAYER1, "Player 1's controls in the game: Controller (joystick 1) or Keyboard. Set from the controllers "
                  "connected when the launcher opens; you can still change them in the game's Options, Joysticks."},
    {IDC_PLAYER2, "Player 2's controls in the game (split screen): Controller (joystick 2) or Keyboard. Set from the "
                  "controllers connected when the launcher opens; you can still change them in the game."},
    {IDC_PLAYER1_TKL, "Player 1's keys for a keyboard without a numeric keypad: the arrow keys, Space for nitro, Tab "
                      "to respot; P pauses. Off: the 1996 keys (keypad 0 for nitro, right Ctrl to respot)."},
    {IDC_PLAYER2_TKL, "Player 2's keys for a keyboard without a numeric keypad: W, S, A and D, Ctrl for nitro, Alt to "
                      "respot (left or right); P pauses. Off: the 1996 keys (Q, A, R, T, Alt for nitro, Ctrl to "
                      "respot)."},
    {IDC_PADDB, "Opens github.com/mdqinc/SDL_GameControllerDB, the community's list of which button is which on "
                "hundreds of pads, which the launcher uses for pads without XInput."},
    {IDC_LANGUAGE, "The game's language, as in its window's Language menu."},
    {IDC_DEADZONE, "How far the stick moves before steering starts."},
    {IDC_SENSITIVITY, "How much stick gives full lock: above 100% reaches it sooner."},
    {IDC_LAYOUT, "Triggers: right accelerates, left brakes. Up / down (1996): push the stick up and down, as the "
                 "original."},
    {IDC_VIBRATION, "A brief buzz from the pad when player one's vehicle is damaged (with the game's damage option on)."},
    {IDC_NITRO_RUMBLE, "A steady rumble from the pad while player one's nitro flames show."},
    {IDC_INTENSITY, "How strong the damage buzz is; the nitro rumble is half as strong."},
    {IDC_MENU_NAV, "Controller / keyboard: a joystick, a pad (stick or D-pad) or the arrow keys run the menus: up and "
                   "down step through the items, left and right move sliders, button 1 (A) or Return chooses, button "
                   "2 (B) goes back; the mouse is ignored. Mouse (1996): the menus as in 1996. Auto: the mouse to "
                   "start with; a controller or the keyboard takes over when used, the mouse when moved."},
    {IDC_MENU_HIRES, "The menus' vehicles and characters: Higher, at half your screen's resolution (the default, in "
                     "keeping with the menus); Highest, at your screen's own, as sharp as the races; Original (1996), "
                     "at the menus' own 320x200."},
    {IDC_MENU_COLOUR, "The menus' letters, buttons and tick boxes in pure white on every screen, instead of the tint "
                      "each screen's colours give them (mint, pink, blue, yellow...)."},
    {IDC_MENU_LIGHTING, "The menus' vehicles and characters lit by the same sun as the races (Renderer tab, Sun "
                        "lighting), instead of the 1996 menus' light."},
    {IDC_RESULTS_SCALE, "The results screen's six vehicles drawn to one scale, so a Beetle is bigger than a Mini, as in "
                        "a race; off: each fills its place, as in 1996."},
    {IDC_GLOBE_AFTER_RACE, "After a single race, finished or ended with Esc, the results screen goes back to the globe to choose "
                           "the next track, instead of the main menu (the 1996 game's way, and the 1996 experience's)."},
    {IDC_QUIET_INTROS, "While a track's spoken introduction plays (commentary on), the menus' own sounds give way to a "
                       "soft click, starting with the globe's OK; the navigation's click still plays."},
    {IDC_MENU_ANIM, "Inverted: only the selected item animates. Original-ish: the selected item stops animating, the rest animate."},
    {IDC_MENU_TITLES, "Hold the menus' headings still. Ticked with Inverted, unticked with Original-ish; your choice either way. "
                      "The name, globe, vehicle, driver, logo and recording screens keep theirs animated."},
    {IDC_RATE, "Game ticks a second: 70.0 as the DOS version (real time), or 71.43 as the 1996 Windows version ran (2% fast)."},
    {IDC_CAP, "After a pause, how much missed game time is caught up at once: 8 ticks, or 35 as the original (see Help)."},
    {IDC_LOG, "Writes BRRFIX.LOG next to the launcher: what was fixed, for bug reports."},
    {IDC_THREADS, "Modern experience: how many processor cores make each picture at once. Automatic uses "
                  "them all (up to 9); 1 turns it off. The picture is the same either way (see Help)."},
    {IDC_FRAME_DISPLAY, "Shows the frame rate in the picture's bottom right corner, or the frame rate and a graph of "
                        "the last frames' times, split into what took them (see Help)."},
    {IDC_PACE, "With a Target. Automatic: When shown while your PC keeps up, Frame start while it doesn't. "
               "When shown: each picture worked out for the moment it's handed to the screen. Frame start: as before."},
    {IDC_RELEASES, "Opens github.com/reeshub/brrfix/releases in your web browser, to see if there's a newer version."},
    {IDC_CHECK_UPDATES, "When you open this tab, ask GitHub whether a newer Big Red Launcher is out, and say so "
                        "here (the tab then shows a *)."},
    {IDC_DRAWDIST, "How far the ground, scenery and other vehicles are drawn: the options menu's sliders, or 25, "
                   "44 or 60 squares (the most the engine's numbers allow). Further costs frame rate."},
    {IDC_TEXTURES, "How far the ground is textured with a draw distance chosen here: as far as it's drawn, 25 "
                   "squares, or the options menu's slider. Beyond, it's plain shaded colour, which is quicker."},
    {IDC_LIGHTING, "How trees, buildings and vehicles are lit. Smooth: from their corners, everywhere. Original: "
                   "smooth near, flat beyond 8 squares (they change as they pass). Flat: by face, everywhere."},
    {IDC_SUN_LIGHT, "One light for the ground and everything on it: trees, buildings and trucks lit by the track's "
                    "sun with the same light from the sky as the ground, in their own painted shades, and darker in "
                    "the hills' shadows. How dark the sides away from the sun are: Strong, Medium or Soft. Original: "
                    "objects lit as in 1996."},
    {IDC_SUN_GLOW, "With Sun lighting: the sky lightens softly round the track's sun, as it does when you look "
                   "towards it."},
    {IDC_RACE_FADE, "A race starts on a black screen, its clock held until its lighting and shadows are ready, then "
                    "fades in, so nothing pops in or stutters at the start. Off: the race shows at once."},
    {IDC_DETAIL, "Which of a model's versions is drawn. Highest: always the most detailed. Matched: picked by its size "
                 "on screen, so fences and barriers don't change shape close up. Original: by distance, for the 1996 "
                 "picture."},
    {IDC_FOG_COLOUR, "The ground and everything on it fade, over the second half of the draw distance, into what "
                     "lies behind them, so nothing pops into view at the edge, instead of the game's own darkening "
                     "with distance. Track haze: into the track's own haze, below the horizon. Horizon colour: into "
                     "the sky's colour at the horizon, which then fills the haze below it too. Above the horizon "
                     "things fade into the sky with either. Disabled: the game's darkening."},
    {IDC_HUD_ART, "The map in crisp white with a black outline, like the menus' letters, its grey edges made "
                  "plain. Unticked: the game's own map."},
    {IDC_HUD_COLOUR, "FINAL LAP, MISSED CHECK and WRONG WAY in the same white as DAMAGE on every track, instead of "
                     "the track's own grey, which is darker or tinted on some."},
    {IDC_HUDSIZE, "The race dashboard's size: Small (the default, about half) or Large, as big as the 1996 "
                  "low-resolution picture showed it."},
    {IDC_PERIOD, "Every setting as the 1996 experience: the game's own drawing, full screen at 320x200, with the "
                 "fixes (press Save or Play to keep them)."},
    {IDC_MODERN, "Every setting as the Modern experience: the Modern renderer, races at half your screen's resolution, "
                 "drawn as far as the engine allows, modern pads (press Save or Play to keep them)."},
    {IDC_SKIP, "Start the game straight away next time. Hold Shift while starting to see this window again."},
    {IDC_DOSPATCH, "Fixes the DOS version's RACING.EXE and three broken 3D models, for DOS PCs and DOSBox, keeping "
                   "the originals as .ORI files."},
    {IDC_HELPFILE, "Opens the help file, which explains every setting (F1)."},
    {IDOK, "Saves the settings and starts the game."},
    {IDC_SAVE, "Saves the settings without starting the game."},
    {IDCANCEL, "Closes this window without saving."}};

#ifndef TTTOOLINFOA_V1_SIZE
#define TTTOOLINFOA_V1_SIZE offsetof(TOOLINFOA, lParam)
#endif

static void add_tips(HWND dialog)
{
    HWND tip = CreateWindowExA(0, TOOLTIPS_CLASSA, NULL, WS_POPUP | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT,
                               CW_USEDEFAULT, CW_USEDEFAULT, dialog, NULL, GetModuleHandleA(NULL), NULL);
    TOOLINFOA info;
    size_t i;
    if (!tip)
        return;
    SendMessageA(tip, TTM_SETMAXTIPWIDTH, 0, 360);
    for (i = 0; i < sizeof tips / sizeof tips[0]; i++) {
        memset(&info, 0, sizeof info);
        info.cbSize = TTTOOLINFOA_V1_SIZE;  /* the size Windows 95's first common controls accept */
        info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        info.hwnd = dialog;
        info.uId = (UINT)(DWORD)GetDlgItem(dialog, tips[i].id);
        info.lpszText = (LPSTR)tips[i].text;
        SendMessageA(tip, TTM_ADDTOOLA, 0, (LPARAM)&info);
    }
}

static void open_help(HWND dialog)
{
    char path[MAX_PATH];
    wsprintfA(path, "%s\\%s", folder, HELP_FILE);
    if ((DWORD)ShellExecuteA(dialog, "open", path, NULL, folder, SW_SHOWNORMAL) <= 32)
        MessageBoxA(dialog, "The help file (" HELP_FILE ") isn't next to the launcher.", "Big Red Launcher",
                    MB_OK | MB_ICONINFORMATION);
}

/* a folder setting: a full path, or a folder next to the launcher */
static void folder_from(const char *setting, const char *fallback, char *out)
{
    if (setting[0] && (setting[1] == ':' || setting[0] == '\\'))
        lstrcpynA(out, setting, MAX_PATH);
    else
        wsprintfA(out, "%s\\%s", folder, setting[0] ? setting : fallback);
}

static void music_folder(const char *setting, char *out) { folder_from(setting, "Music", out); }

static void show_track_count(HWND dialog)
{
    char setting[MAX_PATH], path[MAX_PATH], text[96];
    int count;
    GetDlgItemTextA(dialog, IDC_FOLDER, setting, sizeof setting);
    music_folder(setting, path);
    count = brr_count_tracks(path);
    if (count)
        wsprintfA(text, "%d tracks found.", count);
    else
        lstrcpyA(text, "No tracks found (trackNN.flac, .ogg or .wav).");
    SetDlgItemTextA(dialog, IDC_TRACKS, text);
}

/* Put the settings into the window: from the files, or one of the two sets of defaults (SPEC:
 * period for 1990s PCs, which can't draw the 640x480 3D quickly, and modern for the rest) */
enum { FROM_FILES, MODERN_DEFAULTS, PERIOD_DEFAULTS };

/* The rows of data/dropin-settings.json that need nothing special (settings_ui.h): a tick
 * box for a 0/1 setting, or a box of choices */
static void load_rows(HWND dialog, int defaults)
{
    char v[MAX_PATH];
    const struct row *r;
    for (r = rows; r->id; r++) {
        const char *fallback = defaults == PERIOD_DEFAULTS ? r->period : r->modern;
        if (defaults && (r->flags & ROW_KEEP))
            continue;
        if (!r->list || (r->flags & ROW_FLAG)) {
            int on = defaults ? lstrcmpA(fallback, "0") != 0 : ini_flag(r->section, r->key, lstrcmpA(fallback, "0") != 0);
            if (!r->list) {
                check(dialog, r->id, on);
                continue;
            }
            lstrcpyA(v, on ? "1" : "0");
        } else
            ini_get(defaults ? NULL : brrfix_ini, r->section, r->key, fallback, v, sizeof v);
        if (r->alias && !lstrcmpiA(v, r->alias))
            lstrcpyA(v, r->alias_to);
        fill(dialog, r->id, r->list, (r->flags & ROW_LISTED) ? listed(r->list, v, fallback) : v);
    }
}

static void load(HWND dialog, int defaults)
{
    char v[MAX_PATH];
    const char *f = defaults ? NULL : brrfix_ini, *d = defaults ? NULL : ddraw_ini;
    int period = defaults == PERIOD_DEFAULTS;
#define GET(file, section, key, fallback) (ini_get(file, section, key, fallback, v, sizeof v), v)
#define DEFAULT(name) (period ? PERIOD_##name : DEFAULT_##name)
    /* the experience: the renderer the file names (the Modern one unless it says original), or
     * the button's */
    modern = defaults ? defaults == MODERN_DEFAULTS
                      : lstrcmpiA(GET(f, "display", "renderer", DEFAULT_DISPLAY_RENDERER), "original") != 0;
    load_rows(dialog, defaults);  /* first: the resolutions offered follow the mode */
    {   /* Max, in Half of the screen's height, is the Modern experience's default (the director,
         * 2026-11-15 and 2026-12-01) */
        char resolution[16];
        ini_get(f, "display", "resolution", DEFAULT(DISPLAY_RESOLUTION), resolution, sizeof resolution);
        wanted_resolution = !lstrcmpiA(resolution, "low") ? RES_LOW : RES_HIGH;
        if (wanted_resolution == RES_HIGH
            && !lstrcmpiA(GET(f, "display", "render_resolution", DEFAULT(DISPLAY_RENDER_RESOLUTION)), "max")) {
            int part = 0;
            GET(f, "display", "render_max_height", DEFAULT_DISPLAY_RENDER_MAX_HEIGHT);
            if (!lstrcmpiA(v, "screen"))
                part = 1;
            else if (v[0] == '1' && v[1] == '/' && v[2] >= '1' && v[2] <= '8' && !v[3])
                part = v[2] - '0';
            else if (v[0] >= '1' && v[0] <= '9') {  /* rows, from before 2026-11-16 */
                const char *c;
                int rows = 0;
                for (c = v; *c >= '0' && *c <= '9' && rows < 100000; c++)
                    rows = rows * 10 + *c - '0';
                wanted_resolution = rows >= 200 ? RES_ROWS + rows : RES_MAX + 2;
            }
            if (wanted_resolution == RES_HIGH)
                wanted_resolution = RES_MAX + (part ? part : 2);  /* unreadable: the default, half */
        }
        fill_resolutions(dialog, wanted_resolution);
    }
    {   /* the full-screen preset: as saved in BRRFIX.INI, or else whichever ddraw.ini matches,
         * by its boxing, maintas, aspect_ratio and shader */
        char boxing[16], aspect[16], shader[MAX_PATH], maintas[16];
        int i, found = 0;
        ini_get(f, "display", "fullscreen_scaling", "", v, sizeof v);
        found = preset_index(v, PRESET_ORIGINAL);
        if (!v[0] && d) {  /* a BRRFIX.INI from before the setting: ddraw.ini's keys say which */
            ini_get(d, "ddraw", "boxing", "true", boxing, sizeof boxing);
            ini_get(d, "ddraw", "maintas", "true", maintas, sizeof maintas);
            ini_get(d, "ddraw", "aspect_ratio", "", aspect, sizeof aspect);
            ini_get(d, "ddraw", "shader", SHADER_NEAREST, shader, sizeof shader);
            for (i = 0; i < PRESET_COUNT; i++)
                if (!lstrcmpiA(boxing, presets[i].keys[0]) && !lstrcmpiA(maintas, presets[i].keys[1])
                    && !lstrcmpiA(aspect, presets[i].keys[2]) && !lstrcmpiA(shader, presets[i].keys[3]))
                    found = i;
        }
        preset_of[0] = found;
        /* Square, Nearest: the Modern renderer's default (director, 2026-12-01) */
        preset_of[1] = preset_index(GET(f, "display", "modern_scaling", PRESET_MODERN), PRESET_MODERN);
        shown_fresh = -1;  /* update_enabled fills the boxes with the chosen renderer's */
    }
    fill_frame_limits(dialog, GET(f, "clock", "frame_limit", DEFAULT(CLOCK_FRAME_LIMIT)));
    if (windows_9x || defaults)
        check(dialog, IDC_VSYNC, defaults ? 0 : ini_flag("clock", "vsync", 0));
    else {  /* with cnc-ddraw, vsync is its setting */
        GET(d, "ddraw", "vsync", "false");
        check(dialog, IDC_VSYNC, !lstrcmpiA(v, "true"));
    }
    /* auto (BRRFIX.INI's default): 32; Period defaults 8. Shown only with the Modern renderer: the
     * Original always has the game's 8 (the director, 2026-11-24), so on Windows 95, 98 and ME too,
     * where each sound playing costs a 1990s processor time */
    fill(dialog, IDC_CHANNELS, channel_counts,
         listed(channel_counts, GET(f, "sound", "channels", DEFAULT_SOUND_CHANNELS),
                period || (windows_9x && !defaults) ? PERIOD_SOUND_CHANNELS : "32"));
    SetDlgItemTextA(dialog, IDC_FOLDER, GET(f, "music", "folder", DEFAULT_MUSIC_FOLDER));
    {   /* Distance fog: two keys in one box ([display] fog, fog_colour; the director, 2026-12-01) */
        int on = defaults ? lstrcmpA(DEFAULT(DISPLAY_FOG), "0") != 0
                          : ini_flag("display", "fog", lstrcmpA(DEFAULT(DISPLAY_FOG), "0") != 0);
        GET(f, "display", "fog_colour", DEFAULT_DISPLAY_FOG_COLOUR);
        fill(dialog, IDC_FOG_COLOUR, fog_modes,
             !on ? "off" : !lstrcmpiA(v, "horizon") ? "horizon" : "haze");
    }
    {  /* still titles with Inverted, animated with Original-ish, unless set */
        int inverted = lstrcmpiA(chosen(dialog, IDC_MENU_ANIM, menu_animations), "original") != 0;
        check(dialog, IDC_MENU_TITLES, defaults ? inverted : ini_flag("controller", "still_titles", inverted));
    }
#undef DEFAULT
#undef GET
    show_track_count(dialog);
    update_enabled(dialog);
}

/* Wine (and Proton), whichever Windows version it reports: ntdll exports wine_get_version.
 * Real Windows 95, 98 and ME have no ntdll of that kind. */
static int under_wine(void)
{
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    return ntdll && GetProcAddress(ntdll, "wine_get_version") != NULL;
}

static void save(HWND dialog)
{
    char text[MAX_PATH];
    const char *mode = chosen(dialog, IDC_MODE, modes);
    int preset = shown_preset(dialog), i, fresh_now = new_renderer(dialog);
    static const char *const preset_names[5] = {"boxing", "maintas", "aspect_ratio", "shader", "d3d9_filter"};
    const struct row *r;
    for (r = rows; r->id; r++)
        if (!(r->flags & ROW_NOT_9X) || !windows_9x || new_renderer(dialog))
            ini_set(brrfix_ini, r->section, r->key,
                    r->list ? chosen(dialog, r->id, r->list) : checked(dialog, r->id) ? "1" : "0");
    {   /* the experience's renderer, and Max's part of the height (only when a Max size is chosen) */
        int resolution = chosen_resolution(dialog), max = resolution > RES_MAX;
        ini_set(brrfix_ini, "display", "resolution", resolution == RES_LOW ? "low" : "high");
        /* on Windows 95, 98 and ME too, where it says the settings were saved there; Modern there
         * also writes [launcher] legacy_modern=1, so the next start keeps it (see WM_INITDIALOG) */
        ini_set(brrfix_ini, "display", "renderer", fresh_now ? "new" : "original");
        if (windows_9x)
            ini_set(brrfix_ini, "launcher", "legacy_modern", fresh_now ? "1" : "0");
        if (!windows_9x || fresh_now)
            ini_set(brrfix_ini, "display", "render_resolution", max ? "max" : "original");
        if (max) {
            char part[8];
            wsprintfA(part, "1/%d", resolution - RES_MAX);
            ini_set(brrfix_ini, "display", "render_max_height", resolution == RES_MAX + 1 ? "screen" : part);
        }
    }
    if (preset >= 0 && preset < PRESET_COUNT)
        preset_of[fresh_now] = preset;
    preset = preset_of[fresh_now];
    ini_set(brrfix_ini, "display", "fullscreen_scaling", presets[preset_of[0]].value);
    if (!windows_9x || fresh_now)
        ini_set(brrfix_ini, "display", "modern_scaling", presets[preset_of[1]].value);
    GetDlgItemTextA(dialog, IDC_FOLDER, text, sizeof text);
    ini_set(brrfix_ini, "music", "folder", text[0] ? text : DEFAULT_MUSIC_FOLDER);
    ini_set(brrfix_ini, "controller", "still_titles", checked(dialog, IDC_MENU_TITLES) ? "1" : "0");
    {   /* Distance fog: Disabled keeps the colour chosen before */
        const char *fog = chosen(dialog, IDC_FOG_COLOUR, fog_modes);
        ini_set(brrfix_ini, "display", "fog", lstrcmpiA(fog, "off") ? "1" : "0");
        if (lstrcmpiA(fog, "off"))
            ini_set(brrfix_ini, "display", "fog_colour", fog);
    }
    ini_set(brrfix_ini, "sound", "channels", chosen(dialog, IDC_CHANNELS, channel_counts));
    ini_set(brrfix_ini, "clock", "frame_limit", chosen_frame_limit(dialog));
    if (windows_9x)
        ini_set(brrfix_ini, "clock", "vsync", checked(dialog, IDC_VSYNC) ? "1" : "0");
    else {
        /* cnc-ddraw: the window mode follows ours, and the full-screen preset */
        int full = !lstrcmpiA(mode, "fullscreen"), fresh = new_renderer(dialog);
        ini_set(ddraw_ini, "ddraw", "windowed", full ? "false" : "true");
        /* The Original renderer's window is the game's own: the drop-in draws and scales the
         * picture and the mouse itself, so cnc-ddraw mustn't lock the pointer to its 320x200
         * idea of the window, scale the mouse again, or hook the window. Full screen, and the
         * Modern renderer's window (the game runs full screen; cnc-ddraw makes the window,
         * director 2026-11-15), are cnc-ddraw's job, with hook=3: what it chose itself from its
         * default hook=4 while WINRACEP.EXE imported it as ddraw.dll. Under Wine and Proton
         * without cnc-ddraw's cursor lock (devmode=true): it takes the lock only when the window
         * is activated or clicked, which under Wine often doesn't happen, and until then it drops
         * every mouse move and press, and the system's cursor shows (the director, 2026-11-24:
         * "the in-game menu cursor doesn't track it"). Unlocked, the moves reach the game scaled
         * and the game's own ShowCursor hides the cursor over its window. */
        ini_set(ddraw_ini, "ddraw", "hook", full || fresh ? "3" : "0");
        ini_set(ddraw_ini, "ddraw", "adjmouse", full || fresh ? "true" : "false");
        ini_set(ddraw_ini, "ddraw", "devmode", (full || fresh) && !under_wine() ? "false" : "true");
        /* at the desktop's own resolution: otherwise Windows switches to the game's (blurry) */
        ini_set(ddraw_ini, "ddraw", "fullscreen", full ? "true" : "false");
        /* Alt+Enter: the Modern renderer's window <-> full screen upscaled at the desktop's own
         * resolution, not a change of the screen's mode */
        ini_set(ddraw_ini, "ddraw", "toggle_upscaled", fresh ? "true" : "false");
        ini_set(ddraw_ini, "ddraw", "vsync", checked(dialog, IDC_VSYNC) ? "true" : "false");
        /* cnc-ddraw's singlecpu (its default true) keeps the whole game on the first core: the
         * Modern renderer composes its pictures on several ([display] threads) */
        ini_set(ddraw_ini, "ddraw", "singlecpu", fresh ? "false" : "true");
        /* The Modern renderer hands cnc-ddraw its pictures at their own size (the menus' 320x200,
         * races' own), which the chosen preset enlarges, in full screen and in the window (whose
         * size, a multiple of 640x480, is width and height; 0 in full screen). The Original
         * renderer's window: no letterbox, as under Wine cnc-ddraw otherwise moves the mouse by
         * the borders it would have drawn (playtest 2026-11-10: 60 pixels at 960x720). */
        {
            char number[16];
            int w = 0, h = 0;
            if (fresh && !full)
                modern_window_size(native_widescreen(dialog), &w, &h);
            wsprintfA(number, "%d", w);
            ini_set(ddraw_ini, "ddraw", "width", number);
            wsprintfA(number, "%d", h);
            ini_set(ddraw_ini, "ddraw", "height", number);
        }
        if (!fresh && !full)
            preset = preset_index(PRESET_WINDOW, NULL);
        for (i = 0; i < 5; i++)
            ini_set(ddraw_ini, "ddraw", preset_names[i], presets[preset].keys[i]);
        /* Native widescreen (a Max size, full screen, a screen wider than 4:3): the pictures already
         * have the screen's shape, the menus 4:3 inside them, so cnc-ddraw keeps their shape */
        if (native_widescreen(dialog))
            ini_set(ddraw_ini, "ddraw", "aspect_ratio", "");
    }
}

static void browse(HWND dialog)
{
    char path[MAX_PATH];
    BROWSEINFOA info;
    LPITEMIDLIST chosen_item;
    memset(&info, 0, sizeof info);
    info.hwndOwner = dialog;
    info.pszDisplayName = path;
    info.lpszTitle = "The folder with the ripped CD tracks (trackNN.flac, .ogg or .wav):";
    info.ulFlags = BIF_RETURNONLYFSDIRS;
    chosen_item = SHBrowseForFolderA(&info);
    if (chosen_item && SHGetPathFromIDListA(chosen_item, path)) {
        SetDlgItemTextA(dialog, IDC_FOLDER, path);
        show_track_count(dialog);
    }
}

/* Patch the DOS version's RACING.EXE, or put the original back. The DOS and Windows
 * versions install into the same folder, so look in the game's folder first. */
static void patch_dos(HWND dialog)
{
    static const char title[] = "Big Red Racing: the DOS version";
    char dos_folder[MAX_PATH], text[MAX_PATH + 500], message[1200];
    int state, result;
    HCURSOR cursor;
    lstrcpynA(dos_folder, game_folder, MAX_PATH);
    state = brr_dos_state(dos_folder);
    if (state == BRR_DOS_MISSING) {
        BROWSEINFOA info;
        LPITEMIDLIST item;
        char name[MAX_PATH];
        memset(&info, 0, sizeof info);
        info.hwndOwner = dialog;
        info.pszDisplayName = name;
        info.lpszTitle = "The DOS version's folder, with RACING.EXE in it (for example C:\\BIGRED):";
        info.ulFlags = BIF_RETURNONLYFSDIRS;
        item = SHBrowseForFolderA(&info);
        if (!item || !SHGetPathFromIDListA(item, dos_folder))
            return;
        state = brr_dos_state(dos_folder);
    }
    if (state == BRR_DOS_ORIGINAL) {
        wsprintfA(text, "Patch the DOS version in %s?\n\nThis fixes the camera stutter and smooths the picture "
                  "on fast PCs (patch %s), and corrects three broken 3D models that can crash the game; the "
                  "physics is unchanged. The originals are kept as RACING.ORI, CITY4.ORI, INGAME.ORI and "
                  "TEAMS.ORI, and this button can put them back.", dos_folder, brr_dos_version());
        if (MessageBoxA(dialog, text, title, MB_YESNO | MB_ICONQUESTION) != IDYES)
            return;
    } else if (state == BRR_DOS_PATCHED) {
        wsprintfA(text, "The DOS version's RACING.EXE in %s is already patched.\n\nPut the originals back "
                  "(from RACING.ORI and the other .ORI files)?", dos_folder);
        if (MessageBoxA(dialog, text, title, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
            return;
    } else if (state == BRR_DOS_EARLIER) {
        wsprintfA(text, "The DOS version's RACING.EXE in %s has an earlier version of this patch.\n\n"
                  "Update it to patch %s? This also corrects three broken 3D models that can crash the "
                  "game. The originals are kept as .ORI files, and this button can put them back.",
                  dos_folder, brr_dos_version());
        if (MessageBoxA(dialog, text, title, MB_YESNO | MB_ICONQUESTION) != IDYES)
            return;
    }
    cursor = SetCursor(LoadCursorA(NULL, IDC_WAIT));
    result = state == BRR_DOS_PATCHED ? brr_dos_restore(dos_folder, message, sizeof message)
                                      : brr_dos_patch(dos_folder, NULL, message, sizeof message);
    SetCursor(cursor);
    if (result == 0 && state != BRR_DOS_PATCHED)
        lstrcatA(message, "\n\nStart the DOS version as usual, with RACING. To undo, press this button again.");
    MessageBoxA(dialog, message, title, MB_OK | (result < 0 ? MB_ICONERROR : MB_ICONINFORMATION));
}

/* ---- the update check (the director, 2026-12-01) ---- */
/* On Windows NT onwards (Wine and Proton too), with Check for updates automatically ticked, the
 * first time the Updates tab is shown or the box is ticked there (start_update_check; at every
 * start until 2026-12-10): GitHub's latest release of brrfix (its tag, such as "v0.1.2"; drafts
 * and pre-releases aren't "latest") against this version, in a thread of its own, through
 * WinINet, looked up at run time so the imports stay Windows 95's. The answer is kept in
 * update_state, for the window's comebacks after the game, and posted to the window. */
#define LATEST_URL "https://api.github.com/repos/reeshub/brrfix/releases/latest"
#define WM_UPDATE_CHECKED (WM_APP + 1)
#define UPDATE_TEXT "An updated version of Big Red Launcher is available. Please visit GitHub to download it."
static HWND settings_window;
typedef void *internet_handle;
typedef internet_handle (WINAPI *inet_open_fn)(LPCSTR, DWORD, LPCSTR, LPCSTR, DWORD);
typedef internet_handle (WINAPI *inet_open_url_fn)(internet_handle, LPCSTR, LPCSTR, DWORD, DWORD, DWORD);
typedef BOOL (WINAPI *inet_read_fn)(internet_handle, LPVOID, DWORD, LPDWORD);
typedef BOOL (WINAPI *inet_close_fn)(internet_handle);
typedef BOOL (WINAPI *inet_option_fn)(internet_handle, DWORD, LPVOID, DWORD);

/* a version's first four numbers ("v0.1.10" or "0.1.10") */
static void version_numbers(const char *text, int out[4])
{
    int i;
    for (i = 0; i < 4; i++)
        out[i] = 0;
    if (*text == 'v' || *text == 'V')
        text++;
    for (i = 0; i < 4 && *text >= '0' && *text <= '9'; i++) {
        while (*text >= '0' && *text <= '9' && out[i] < 100000)
            out[i] = out[i] * 10 + *text++ - '0';
        if (*text++ != '.')
            break;
    }
}

static int newer_than_this(const char *version)
{
    int latest[4], mine[4], i;
    version_numbers(version, latest);
    version_numbers(BRRFIX_VERSION, mine);
    for (i = 0; i < 4; i++)
        if (latest[i] != mine[i])
            return latest[i] > mine[i];
    return 0;
}

static DWORD WINAPI update_check(LPVOID unused)
{
    static char body[16384];
    HMODULE wininet = LoadLibraryA("wininet.dll");
    inet_open_fn inet_open = wininet ? (inet_open_fn)GetProcAddress(wininet, "InternetOpenA") : NULL;
    inet_open_url_fn inet_url = wininet ? (inet_open_url_fn)GetProcAddress(wininet, "InternetOpenUrlA") : NULL;
    inet_read_fn inet_read = wininet ? (inet_read_fn)GetProcAddress(wininet, "InternetReadFile") : NULL;
    inet_close_fn inet_close = wininet ? (inet_close_fn)GetProcAddress(wininet, "InternetCloseHandle") : NULL;
    inet_option_fn inet_option = wininet ? (inet_option_fn)GetProcAddress(wininet, "InternetSetOptionA") : NULL;
    internet_handle session, request;
    char agent[48], *tag, *end;
    DWORD got = 0, n, timeout = 10000;
    (void)unused;
    if (!inet_open || !inet_url || !inet_read || !inet_close)
        return 0;
    wsprintfA(agent, "BigRedLauncher/%s", BRRFIX_VERSION);  /* GitHub's API wants a User-Agent */
    session = inet_open(agent, 0 /* INTERNET_OPEN_TYPE_PRECONFIG */, NULL, NULL, 0);
    if (!session)
        return 0;
    if (inet_option) {  /* connect, send and receive: 10 seconds each at most */
        inet_option(session, 2, &timeout, sizeof timeout);
        inet_option(session, 5, &timeout, sizeof timeout);
        inet_option(session, 6, &timeout, sizeof timeout);
    }
    /* INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_UI */
    request = inet_url(session, LATEST_URL, "Accept: application/vnd.github+json\r\n", (DWORD)-1, 0x84000200u, 0);
    if (request) {
        while (got < sizeof body - 1 && inet_read(request, body + got, sizeof body - 1 - got, &n) && n)
            got += n;
        inet_close(request);
    }
    inet_close(session);
    body[got] = 0;
    tag = strstr(body, "\"tag_name\"");
    if (tag && (tag = strchr(tag + 10, '"')) != NULL && (end = strchr(++tag, '"')) != NULL && end - tag < 32) {
        *end = 0;
        update_state = newer_than_this(tag) ? 2 : 1;
        if (settings_window)
            PostMessageA(settings_window, WM_UPDATE_CHECKED, 0, 0);
    }
    return 0;
}

/* The Updates tab once a newer version is known: its label "Updates*", and the news in bold */
static void show_update(HWND dialog)
{
    TCITEMA item;
    if (update_state != 2)
        return;
    SetDlgItemTextA(dialog, IDC_UPDATE_TEXT, UPDATE_TEXT);
    if (title_font)
        SendDlgItemMessageA(dialog, IDC_UPDATE_TEXT, WM_SETFONT, (WPARAM)title_font, TRUE);
    memset(&item, 0, sizeof item);
    item.mask = TCIF_TEXT;
    item.pszText = (LPSTR)"Updates*";
    SendDlgItemMessageA(dialog, IDC_TABS, TCM_SETITEMA, (WPARAM)(TAB_COUNT - 1), (LPARAM)&item);
    layout_updates(dialog);
    RedrawWindow(dialog, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN);
}

/* The check, once a run: only when the player looks at the Updates tab with the box ticked */
static void start_update_check(HWND dialog)
{
    static int started;
    DWORD id;
    HANDLE thread;
    if (started || windows_9x || current_page != TAB_COUNT - 1 || !IsDlgButtonChecked(dialog, IDC_CHECK_UPDATES))
        return;
    started = 1;
    thread = CreateThread(NULL, 0, update_check, NULL, 0, &id);
    if (thread)
        CloseHandle(thread);
}

static BOOL CALLBACK settings_proc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam)
{
    (void)lparam;
    if (message == WM_INITDIALOG) {
        static const int pad_controls[] = {IDC_PAD, IDC_DEADZONE, IDC_SENSITIVITY, IDC_LAYOUT,
                                           IDC_PAD_L1, IDC_PAD_L2, IDC_PAD_L3, IDC_VIBRATION, IDC_NITRO_RUMBLE,
                                           IDC_VIB_GROUP, IDC_INTENSITY_LABEL, IDC_INTENSITY, IDC_PADDB,
                                           IDC_PADDB_NOTE};
        char title[96], steam[8];
        size_t i;
        never_shown_count = 0;  /* a new window each time (it comes back after the game) */
        settings_window = dialog;
        wsprintfA(title, "Big Red Launcher %s by ctrl-alt-rees", BRRFIX_VERSION);
        SetWindowTextA(dialog, title);
        SendMessageA(dialog, WM_SETICON, ICON_BIG, (LPARAM)LoadIconA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(IDI_APP)));
        set_title(dialog);
        show_version(dialog);
        legacy_modern_allowed = windows_9x && ini_flag("launcher", "allow_modern_on_legacy", 0);
        load(dialog, FROM_FILES);
        /* Windows 95, 98 and ME start with the 1996 experience's settings (the director,
         * 2026-12-01) until the launcher has saved there: renderer=original, or the Modern
         * experience chosen there after its warning, where allow_modern_on_legacy=1 (renderer=new
         * with legacy_modern=1; the zip's BRRFIX.INI says new without it). The settings the
         * experiences leave alone stay the file's. */
        if (windows_9x) {
            char renderer[16];
            ini_get(brrfix_ini, "display", "renderer", DEFAULT_DISPLAY_RENDERER, renderer, sizeof renderer);
            if (lstrcmpiA(renderer, "original") && !(legacy_modern_allowed && ini_flag("launcher", "legacy_modern", 0)))
                load(dialog, PERIOD_DEFAULTS);
        }
        {  /* each player's controls from the controllers connected now (changeable before Play) */
            int pads = count_controllers();
            fill(dialog, IDC_PLAYER1, player_controls, pads >= 1 ? "controller" : "keyboard");
            fill(dialog, IDC_PLAYER2, player2_controls, pads >= 2 ? "controller" : "keyboard");
        }
        add_tips(dialog);
        if (windows_9x) {  /* no cnc-ddraw (DirectDraw does full screen itself), no XInput */
            static const int not_here[] = {IDC_SCALING_GROUP, IDC_PRESET, IDC_PRESET_LABEL, IDC_ASPECT,
                                           IDC_ASPECT_LABEL, IDC_CHECK_UPDATES},
                             /* the experiences: only the 1996 one here (the director, 2026-12-01:
                              * the group hidden), unless allow_modern_on_legacy=1 (2026-12-19) */
                             experiences[] = {IDC_DEFAULTS_GROUP, IDC_PERIOD, IDC_PERIOD_TEXT, IDC_MODERN,
                                              IDC_MODERN_TEXT};
            for (i = 0; i < sizeof not_here / sizeof not_here[0]; i++)
                hide_for_good(dialog, not_here[i]);
            for (i = 0; !legacy_modern_allowed && i < sizeof experiences / sizeof experiences[0]; i++)
                hide_for_good(dialog, experiences[i]);
            for (i = 0; i < sizeof pad_controls / sizeof pad_controls[0]; i++)
                hide_for_good(dialog, pad_controls[i]);
            /* the note in a group of two rows under Players (menu navigation, which works with a
             * 1996 joystick too, is on the Menus tab) */
            place(dialog, IDC_PAD_GROUP, 12, 76, 300, 44);
        } else
            hide_for_good(dialog, IDC_PAD_NOTE);
        if (!vsync_shown())
            hide_for_good(dialog, IDC_VSYNC);
        /* under Proton, Steam Input sets up controllers */
        if (GetEnvironmentVariableA("STEAM_COMPAT_DATA_PATH", steam, sizeof steam))
            hide_for_good(dialog, IDC_JOYCPL);
        fit_window(dialog);
        add_tabs(dialog);
        show_update(dialog);
        start_update_check(dialog);
        /* the tabs have the focus, so the arrow keys change tab and Return still plays */
        SetFocus(GetDlgItem(dialog, IDC_TABS));
        if (returning)  /* in front again after a refused start */
            SetForegroundWindow(dialog);
        return FALSE;
    }
    if (message == WM_NOTIFY) {
        const NMHDR *header = (const NMHDR *)lparam;
        if (header->idFrom == IDC_TABS && header->code == TCN_SELCHANGE) {
            current_page = chosen_page(dialog);
            show_page(dialog, current_page);
            start_update_check(dialog);
            return TRUE;
        }
        return FALSE;
    }
    if (message == WM_UPDATE_CHECKED) {
        show_update(dialog);
        return TRUE;
    }
    if (message == WM_DESTROY) {
        settings_window = NULL;
        if (title_font)
            DeleteObject(title_font);
        title_font = NULL;
        return FALSE;
    }
    if (message == WM_HELP) {
        open_help(dialog);
        return TRUE;
    }
    if (message == WM_COMMAND) {
        switch (LOWORD(wparam)) {
        case IDC_MODE:  /* the Max sizes follow the screen or the window */
            if (HIWORD(wparam) == CBN_SELCHANGE) {
                fill_resolutions(dialog, wanted_resolution);
                update_enabled(dialog);
            }
            return TRUE;
        case IDC_RESOLUTION:
            if (HIWORD(wparam) == CBN_SELCHANGE) {
                wanted_resolution = chosen_resolution(dialog);
                update_enabled(dialog);
            }
            return TRUE;
        case IDC_DRAWDIST:
        case IDC_FRAMES:
        case IDC_MENU_NAV:
        case IDC_SUN_LIGHT:
            if (HIWORD(wparam) == CBN_SELCHANGE)
                update_enabled(dialog);
            return TRUE;
        case IDC_ASPECT:  /* the same preset in the other aspect: Sharp stays Sharp */
            if (HIWORD(wparam) == CBN_SELCHANGE) {
                int shown = shown_preset(dialog);
                fill_presets(dialog, !lstrcmpiA(chosen(dialog, IDC_ASPECT, aspects), "square"),
                             shown >= 0 ? shown : 0);
            }
            return TRUE;
        case IDC_WIDESCREEN:  /* the sizes follow the shape, and Scaling aspect with them: Square or 4:3 */
            if (HIWORD(wparam) == BN_CLICKED) {
                int shown = shown_preset(dialog), square = checked(dialog, IDC_WIDESCREEN);
                fill(dialog, IDC_ASPECT, aspects, square ? "square" : "4:3");
                fill_presets(dialog, square, shown >= 0 ? shown : 0);
                fill_resolutions(dialog, wanted_resolution);
                update_enabled(dialog);
            }
            return TRUE;
        case IDC_MUSIC:
        case IDC_PAD:
        case IDC_CLOSE_GAPS:
        case IDC_INTERP:
        case IDC_VIBRATION:
        case IDC_NITRO_RUMBLE:
        case IDC_GROUND_LIGHT:
        case IDC_DATA_TEST1:
        case IDC_DATA_CITY3:
            update_enabled(dialog);
            return TRUE;
        case IDC_DATA_MODELS:  /* a crash fix: off only if the player means it (the director, 2026-11-30) */
            if (HIWORD(wparam) == BN_CLICKED && !checked(dialog, IDC_DATA_MODELS)
                && MessageBoxA(dialog,
                               "These fixes stop crashes. Without them the game can stop with an error, or freeze, "
                               "when the camera comes close to a broken 3D model: Italy's statue, by the white "
                               "steps into the town, and a driver's close-ups in the attract demo.\n\n"
                               "Turn them off anyway?",
                               "Big Red Launcher", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
                check(dialog, IDC_DATA_MODELS, 1);
            return TRUE;
        case IDC_MENU_ANIM:  /* still titles go with Inverted, animated with Original-ish (then the player's) */
            if (HIWORD(wparam) == CBN_SELCHANGE)
                check(dialog, IDC_MENU_TITLES, lstrcmpiA(chosen(dialog, IDC_MENU_ANIM, menu_animations), "original") != 0);
            return TRUE;
        case IDC_HELPFILE:
            open_help(dialog);
            return TRUE;
        case IDOK:  /* the note first (above), so there's no window left to press Play in again */
            note_show(dialog, NOTE_SAVING, 0);
            ShowWindow(dialog, SW_HIDE);
            save(dialog);
            EndDialog(dialog, IDOK);
            return TRUE;
        case IDCANCEL:
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        case IDC_SAVE:
            save(dialog);
            return TRUE;
        case IDC_PERIOD:  /* every setting the experience's, its renderer, and the window to fit */
        case IDC_MODERN:
            /* Windows 95, 98 and ME: the Modern experience only after a warning (the director,
             * 2026-12-19, his words) */
            if (LOWORD(wparam) == IDC_MODERN && windows_9x
                && MessageBoxA(dialog, "Are you sure? This option is intended for modern systems only - "
                                       "hope you have a fast PC!", "Big Red Launcher",
                               MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
                return TRUE;
            load(dialog, LOWORD(wparam) == IDC_MODERN ? MODERN_DEFAULTS : PERIOD_DEFAULTS);
            fit_window(dialog);
            MessageBoxA(dialog, modern ? "Modern experience loaded." : "1996 experience loaded.", "Big Red Launcher",
                        MB_OK | MB_ICONINFORMATION);
            return TRUE;
        case IDC_BROWSE:
            browse(dialog);
            return TRUE;
        case IDC_DOSPATCH:
            patch_dos(dialog);
            return TRUE;
        case IDC_PADDB:
            if ((DWORD)ShellExecuteA(dialog, "open", PADDB_URL, NULL, NULL, SW_SHOWNORMAL) <= 32)
                MessageBoxA(dialog, "No web browser could be opened. SDL_GameControllerDB is at:\n" PADDB_URL,
                            "Big Red Launcher", MB_OK | MB_ICONINFORMATION);
            return TRUE;
        case IDC_CHECK_UPDATES:
            start_update_check(dialog);
            return FALSE;
        case IDC_RELEASES:
            if ((DWORD)ShellExecuteA(dialog, "open", RELEASES_URL, NULL, NULL, SW_SHOWNORMAL) <= 32)
                MessageBoxA(dialog, "No web browser could be opened. The releases are at:\n" RELEASES_URL,
                            "Big Red Launcher", MB_OK | MB_ICONINFORMATION);
            return TRUE;
        case IDC_JOYCPL:
            if ((DWORD)ShellExecuteA(dialog, "open", "control.exe", "joy.cpl", NULL, SW_SHOWNORMAL) <= 32)
                MessageBoxA(dialog, "Windows' game controller settings (joy.cpl) aren't available here.",
                            "Big Red Launcher", MB_OK | MB_ICONINFORMATION);
            return TRUE;
        case IDC_FOLDER:
            if (HIWORD(wparam) == EN_KILLFOCUS)
                show_track_count(dialog);
            return TRUE;
        }
    }
    return FALSE;
}

/* ---- checks before starting ---- */
/* a message box, the note set aside for it (start_game shows it again) */
static int message_box(const char *text, UINT type)
{
    note_close();
    return MessageBoxA(NULL, text, "Big Red Racing", type);
}

static int ask(const char *text)
{
    return message_box(text, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON1) == IDYES;
}

static int file_contains(const char *path, const char *needle)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD size, got = 0, i, n = (DWORD)lstrlenA(needle);
    char *data;
    int found = 0;
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    size = GetFileSize(f, NULL);
    data = (char *)HeapAlloc(GetProcessHeap(), 0, size ? size : 1);
    if (data && ReadFile(f, data, size, &got, NULL) && got == size)
        for (i = 0; i + n <= size && !found; i++)
            found = !memcmp(data + i, needle, n);
    if (data)
        HeapFree(GetProcessHeap(), 0, data);
    CloseHandle(f);
    return found;
}

static int checks_pass(void)
{
    char path[MAX_PATH], setting[MAX_PATH], message[MAX_PATH + 300];
    int state = brr_win_game_state(game_folder), cnc_ddraw;
    if (state == BRR_WIN_MISSING) {
        wsprintfA(path, "%s\\WINRACE.EXE", folder);
        if (GetFileAttributesA(path) != 0xFFFFFFFFu)  /* dropped into the game's folder, as earlier versions were */
            wsprintfA(message, "Big Red Launcher now goes in the folder above the game's files: make a folder "
                      "called Game next to Big Red Racing.exe and move the game's files (WINRACE.EXE and the "
                      "rest) into it. README.txt explains.");
        else
            wsprintfA(message, "WINRACE.EXE isn't in %s.\n\nPut the game's files there, installed and updated "
                      "to v2.25.", game_folder);
        message_box(message, MB_OK | MB_ICONERROR);
        return 0;
    }
    if (state == BRR_WIN_OTHER && !ask("WINRACE.EXE isn't the v2.25 version (from the official v2.25 patch). "
                                       "Big Red Launcher will leave the game unchanged.\n\nStart anyway?"))
        return 0;
    /* the copy the game runs as: the game's own files stay as they are */
    /* cnc-ddraw: used when it's here, but never on Windows 95, 98 or ME, which can't load it:
     * its header asks for Windows XP (5.1), so WINRACEP.EXE wouldn't start ("CNCDD.DLL expects
     * a newer version of Windows", the director's Windows ME, 2026-11-17); their own DirectDraw
     * does full screen. Wine reporting Windows 95-ME loads it all the same, and needs it, as
     * Wine's own DirectDraw can't change the display mode. */
    wsprintfA(path, "%s\\" CNC_DDRAW_DLL, folder);
    cnc_ddraw = GetFileAttributesA(path) != 0xFFFFFFFFu && (!windows_9x || under_wine());
    if (!cnc_ddraw && !windows_9x
        && !ask("cnc-ddraw (" CNC_DDRAW_DLL ") isn't next to Big Red Racing.exe. On modern Windows and Proton "
                "the game needs it to fill the screen.\n\nStart anyway?"))
        return 0;
    wsprintfA(path, "%s\\WINRACEP.EXE", folder);
    if (brr_win_make_copy(game_folder, path, cnc_ddraw, message, sizeof message) < 0) {
        message_box(message, MB_OK | MB_ICONERROR);
        return 0;
    }
    wsprintfA(path, "%s\\PATCH.DLL", folder);
    if (!file_contains(path, "BRRFIX.INI")) {
        message_box("PATCH.DLL, Big Red Launcher's fix, isn't next to Big Red Racing.exe, so the game can't "
                    "start. Copy it there again from the Big Red Launcher zip.", MB_OK | MB_ICONERROR);
        return 0;
    }
    if (ini_flag("music", "music", 1)) {
        ini_get(brrfix_ini, "music", "folder", "Music", setting, sizeof setting);
        music_folder(setting, path);
        if (!brr_count_tracks(path) && !ask("There are no music tracks in the music folder, so there'll be no "
                                            "music (unless there's a real CD).\n\nStart anyway?"))
            return 0;
    }
    return 1;
}

/* ---- the game's files, before the first start (the director, 2026-12-01) ---- */
#define INSTALLER "Install Game Files.ps1"
#define GAME_PAGE "https://www.myabandonware.com/game/big-red-racing-2n8"  /* GAMEFILES.INI's, if it has none */

/* the check's progress, in the note (kept painted while the check runs) */
static void check_progress(int done, int total, void *context)
{
    char text[96];
    MSG msg;
    (void)context;
    if (!note_window)
        return;
    wsprintfA(text, "Checking the game's files: %d of %d", done, total);
    SetWindowTextA(note_window, text);
    UpdateWindow(note_window);
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

/* Until GAMEFILES.INI says the game's files are confirmed: ask to check them (there's no going on
 * without: OK checks, Cancel quits), check every one (gamecheck.c), and if they're all right note
 * it there and go on. If none are there, say to run Install Game Files.ps1 (where it can run: Windows
 * NT onwards with PowerShell, not Wine or Proton; the player starts it, as antivirus programs
 * suspect a program that starts a PowerShell script), or say what's needed; if some are missing or
 * different, say which, and to delete the Game folder and install them again. Returns 1 to go on,
 * 0 to quit. */
static int confirm_game_files(void)
{
    static const char title[] = "Big Red Launcher";
    struct brr_game_check result;
    char message[1100], path[MAX_PATH + 32], page[300];
    int i, n, can_install;
    if (GetPrivateProfileIntA("game", "confirmed", 0, gamefiles_ini))
        return 1;
    wsprintfA(path, "%s\\WINRACE.EXE", game_folder);
    if (GetFileAttributesA(path) == 0xFFFFFFFFu) {
        wsprintfA(path, "%s\\WINRACE.EXE", folder);
        if (GetFileAttributesA(path) != 0xFFFFFFFFu) {  /* dropped into the game's folder, as earlier versions were */
            MessageBoxA(NULL, "Big Red Launcher now goes in the folder above the game's files: make a folder called "
                        "Game next to Big Red Racing.exe and move the game's files (WINRACE.EXE and the rest) into "
                        "it. README.txt explains.", title, MB_OK | MB_ICONERROR);
            return 0;
        }
    }
    if (MessageBoxA(NULL, "Before it first starts the game, Big Red Launcher checks the game's files in the Game "
                    "folder, one by one, against Big Red Racing v2.25. It takes a few seconds.\n\n"
                    "Press OK to check them now, or Cancel to quit.", title,
                    MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
        return 0;
    note_show(NULL, "Checking the game's files", 1);
    brr_check_game_files(game_folder, &result, check_progress, NULL);
    note_close();
    if (!result.wrong) {
        WritePrivateProfileStringA("game", "confirmed", "1", gamefiles_ini);
        wsprintfA(message, "All %d of the game's files are there and correct.", result.total);
        MessageBoxA(NULL, message, title, MB_OK | MB_ICONINFORMATION);
        return 1;
    }
    ini_get(gamefiles_ini, "download", "page", GAME_PAGE, page, sizeof page);
    wsprintfA(path, "%s\\" INSTALLER, folder);
    /* One message for Windows and for Wine and Proton (which have no PowerShell), so the launcher
     * doesn't look for Wine here: antivirus sandboxes start it without the game's files, and
     * read a look for Wine as a look for a sandbox (since 2026-12-10; before, two messages). */
    can_install = !windows_9x && GetFileAttributesA(path) != 0xFFFFFFFFu;
    if (!result.present) {
        n = wsprintfA(message, "The game's files aren't in the Game folder (%s).\n\n", game_folder);
        if (windows_9x)
            lstrcatA(message, INSTALLER " needs Windows PowerShell (Windows 10 and 11): run it on a newer PC and "
                     "copy the Game folder across, or install the game yourself from its CD and the official "
                     "v2.25 patch, as README.txt explains.");
        else {
            n += wsprintfA(message + n, can_install
                           ? INSTALLER ", in the same folder as Big Red Racing.exe, installs them from your own "
                             "copy of the game's two zips, and can download them from myabandonware.com first. "
                             "Right-click it and choose Run with PowerShell (on Windows 11 it may be under Show "
                             "more options), then start Big Red Racing.exe again."
                           : "Put " INSTALLER " (from the Big Red Launcher zip) next to Big Red Racing.exe and "
                             "run it: it installs them from the game's two zips.");
            wsprintfA(message + n, "\n\nWine and Proton have no PowerShell: there, run it on a Windows PC and copy "
                      "the Game folder across, or install the game yourself from its two zips (%s), as README.txt "
                      "explains.", page);
        }
        MessageBoxA(NULL, message, title, MB_OK | (can_install ? MB_ICONINFORMATION : MB_ICONERROR));
        return 0;
    }
    n = wsprintfA(message, "%d of the game's %d files in the Game folder (%s) are missing or not as they should be:\n\n",
                  result.wrong, result.total, game_folder);
    for (i = 0; i < result.listed; i++)
        n += wsprintfA(message + n, "    %s\n", result.names[i]);
    if (result.wrong > result.listed)
        n += wsprintfA(message + n, "    and %d more\n", result.wrong - result.listed);
    lstrcatA(message, can_install ? "\nDelete the Game folder, then run " INSTALLER " again to install the game "
                                    "afresh (with Wine or Proton, install the game's files again as README.txt "
                                    "explains)."
                                  : "\nDelete the Game folder, then install the game's files again, as README.txt "
                                    "explains.");
    MessageBoxA(NULL, message, title, MB_OK | MB_ICONWARNING);
    return 0;
}

/* EnumWindows: stops at a shown window of the process whose ID is found[0], setting found[1] */
static BOOL CALLBACK find_shown(HWND window, LPARAM lparam)
{
    DWORD *found = (DWORD *)lparam, id = 0;
    GetWindowThreadProcessId(window, &id);
    if (id != found[0] || !IsWindowVisible(window))
        return TRUE;
    found[1] = 1;
    return FALSE;
}

/* until the game shows a window (its own, or a message), ends, or a minute passes, keeping the note
 * painted: PATCH.DLL patches the game as it loads, before the game makes its window */
static void wait_for_window(HANDLE process, DWORD id)
{
    DWORD start = GetTickCount(), found[2];
    MSG msg;
    for (;;) {
        found[0] = id;
        found[1] = 0;
        EnumWindows(find_shown, (LPARAM)found);
        if (found[1] || GetTickCount() - start > 60000 || WaitForSingleObject(process, 50) == WAIT_OBJECT_0)
            return;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }
}

static DWORD start_game(const char *arguments)
{
    char command[MAX_PATH * 2], exe[MAX_PATH], *path;
    STARTUPINFOA startup;
    PROCESS_INFORMATION process;
    DWORD code = 1, size;
    note_show(NULL, NOTE_PATCHING, 0);  /* again, if a question set it aside */
    /* the game's KEY.DLL is found in the current folder; PATH as well, in case a PC leaves that out */
    size = GetEnvironmentVariableA("PATH", NULL, 0);
    path = (char *)HeapAlloc(GetProcessHeap(), 0, size + MAX_PATH + 2);
    if (path) {
        if (!size || GetEnvironmentVariableA("PATH", path, size) >= size)
            path[0] = 0;
        if (path[0])
            lstrcatA(path, ";");
        lstrcatA(path, game_folder);
        SetEnvironmentVariableA("PATH", path);
        HeapFree(GetProcessHeap(), 0, path);
    }
    wsprintfA(exe, "%s\\WINRACEP.EXE", folder);
    wsprintfA(command, "\"%s\"%s%s", exe, arguments[0] ? " " : "", arguments);
    memset(&startup, 0, sizeof startup);
    startup.cb = sizeof startup;
    if (!CreateProcessA(exe, command, NULL, NULL, FALSE, 0, NULL, game_folder, &startup, &process)) {
        char text[300];
        DWORD error = GetLastError();
        int n = wsprintfA(text, "WINRACEP.EXE couldn't be started.\n\nWindows error %lu: ", (unsigned long)error);
        if (!FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, error, 0,
                            text + n, (DWORD)(sizeof text - n), NULL))
            text[n - 2] = 0;
        message_box(text, MB_OK | MB_ICONERROR);
        return 1;
    }
    CloseHandle(process.hThread);
    wait_for_window(process.hProcess, process.dwProcessId);
    note_close();
    /* stay running until the game exits, so Steam counts play time and Proton waits */
    WaitForSingleObject(process.hProcess, INFINITE);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    return code;
}

/* the command line after the program's own name, minus -play and -setup */
static void split_arguments(const char *line, char *rest, int *play, int *setup)
{
    const char *p = line;
    rest[0] = 0;
    if (*p == '"') {
        p++;
        while (*p && *p != '"')
            p++;
        if (*p)
            p++;
    } else
        while (*p && *p != ' ' && *p != '\t')
            p++;
    while (*p) {
        const char *start;
        int length;
        while (*p == ' ' || *p == '\t')
            p++;
        start = p;
        while (*p && *p != ' ' && *p != '\t')
            p++;
        length = (int)(p - start);
        if (length == 5 && !strncmp(start, "-play", 5))
            *play = 1;
        else if (length == 6 && !strncmp(start, "-setup", 6))
            *setup = 1;
        else if (length > 0 && lstrlenA(rest) + length + 2 < MAX_PATH) {
            if (rest[0])
                lstrcatA(rest, " ");
            strncat(rest, start, (size_t)length);
        }
    }
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
{
    char arguments[MAX_PATH], *slash;
    int play = 0, setup = 0, show_window;
    (void)previous; (void)command_line; (void)show;
    GetModuleFileNameA(NULL, folder, sizeof folder);
    slash = strrchr(folder, '\\');
    if (slash)
        *slash = 0;
    wsprintfA(brrfix_ini, "%s\\BRRFIX.INI", folder);
    wsprintfA(ddraw_ini, "%s\\ddraw.ini", folder);
    wsprintfA(gamefiles_ini, "%s\\GAMEFILES.INI", folder);
    {
        char setting[MAX_PATH];
        ini_get(brrfix_ini, "launcher", "game", "Game", setting, sizeof setting);
        folder_from(setting, "Game", game_folder);
    }
    windows_9x = (GetVersion() & 0x80000000u) != 0;
    split_arguments(GetCommandLineA(), arguments, &play, &setup);
    InitCommonControls();
    show_window = !ini_flag("launcher", "skip", 0);
    if (setup || (GetAsyncKeyState(VK_SHIFT) & 0x8000))
        show_window = 1;
    else if (play)
        show_window = 0;
    if (!confirm_game_files())
        return 1;
    /* The launcher ends with the game, window or not, so Steam goes back to its library
     * afterwards. With the window, a start the checks refuse brings it back. The note shows from
     * Play (or, without the window, from here) until the game's window does. */
    for (;;) {
        if (show_window && DialogBoxParamA(instance, MAKEINTRESOURCEA(IDD_SETTINGS), NULL, settings_proc, 0) != IDOK)
            return 0;
        note_show(NULL, NOTE_PATCHING, 0);
        if (!checks_pass()) {
            note_close();
            if (!show_window)
                return 1;
            returning = 1;
            continue;
        }
        return (int)start_game(arguments);
    }
}
