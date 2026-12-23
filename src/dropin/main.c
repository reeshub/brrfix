/* DLL start-up, configuration (BRRFIX.INI), logging (BRRFIX.LOG) and the game's
 * TIMER.DLL interface, which WINRACEP.EXE imports from PATCH.DLL: TIMER_Init_, TIMER_Shutdown_, _TIMER_Count
 * and _TIMER_Handler@20 (thin register-preserving thunks in thunks.asm call these). */
#include "brrfix.h"
#include "settings.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>

struct brr_config cfg;
volatile LONG brr_timer_count;

static HINSTANCE self;
static FILE *log_file;
static CRITICAL_SECTION log_lock;
static int timer_running;
static int attached;

static void attach(void);

void brr_path_beside_dll(char *out, DWORD size, const char *name)
{
    DWORD n = GetModuleFileNameA(self, out, size);
    while (n > 0 && out[n - 1] != '\\' && out[n - 1] != '/')
        n--;
    out[n] = 0;
    lstrcpynA(out + n, name, (int)(size - n));
}

void brr_log(const char *format, ...)
{
    va_list args;
    if (!log_file)
        return;
    EnterCriticalSection(&log_lock);
    int64_t ms = brr_qpc_freq() ? brr_qpc() * 1000 / brr_qpc_freq() : 0;
    fprintf(log_file, "%7ld.%03ld ", (long)(ms / 1000 % 10000000), (long)(ms % 1000));
    va_start(args, format);
    vfprintf(log_file, format, args);
    va_end(args);
    fputc('\n', log_file);
    fflush(log_file);
    LeaveCriticalSection(&log_lock);
}

static int ini_int(const char *path, const char *section, const char *key, int fallback)
{
    return (int)GetPrivateProfileIntA(section, key, fallback, path);
}

static int ini_milli(const char *path, const char *section, const char *key, int fallback)
{
    char text[64];
    GetPrivateProfileStringA(section, key, "", text, sizeof text, path);
    if (!text[0])
        return fallback;
    /* Parse "70.0" without floating point: whole part, then up to three decimals. */
    int value = 0, decimals = -1, negative = 0;
    const char *p = text;
    if (*p == '-') { negative = 1; p++; }
    for (; *p; p++) {
        if (*p == '.' && decimals < 0) { decimals = 0; continue; }
        if (*p < '0' || *p > '9') break;
        if (decimals >= 3) continue;
        value = value * 10 + (*p - '0');
        if (decimals >= 0) decimals++;
    }
    for (int i = decimals < 0 ? 0 : decimals; i < 3; i++)
        value *= 10;
    return negative ? -value : value;
}

static int setting_word(const struct setting *s, const char *text, int *number)
{
    const struct setting_word *w;
    for (w = s->words; w && w->word; w++)
        if (!lstrcmpiA(text, w->word)) {
            *number = w->number;
            return 1;
        }
    return 0;
}

/* Every setting in data/dropin-settings.json but the custom ones, into cfg (settings.h) */
static void read_settings(const char *path)
{
    const struct setting *s;
    char text[32];
    for (s = SETTINGS; s->section; s++) {
        char *field = (char *)&cfg + s->offset;
        int value;
        if (s->kind == SET_TEXT) {
            GetPrivateProfileStringA(s->section, s->key, s->text, field, s->size, path);
            continue;
        }
        if (s->words) {
            GetPrivateProfileStringA(s->section, s->key, s->text, text, sizeof text, path);
            if (setting_word(s, text, &value)) {
                *(int *)field = value;
                continue;
            }
            if (s->kind == SET_CHOICE) {
                *(int *)field = s->invalid;
                continue;
            }
        }
        value = s->kind == SET_MILLI ? ini_milli(path, s->section, s->key, s->value)
                                     : ini_int(path, s->section, s->key, s->value);
        if ((s->flags & SET_RANGE) && (value < s->min || value > s->max))
            value = !(s->flags & SET_CLAMP) ? s->invalid : value < s->min ? s->min : s->max;
        *(int *)field = value;
    }
}

static void load_config(void)
{
    char path[MAX_PATH];
    char text[32];
    brr_path_beside_dll(path, sizeof path, "BRRFIX.INI");
    read_settings(path);
    /* "1/2" (the default, director 2026-11-16) to "1/5": that part of the screen's (or window's)
     * height; "screen": all of it; a number (before 2026-11-16: 1080, 1440): at most those rows */
    GetPrivateProfileStringA("display", "render_max_height", DEFAULT_DISPLAY_RENDER_MAX_HEIGHT, text, sizeof text, path);
    cfg.render_max_part = 1;
    cfg.render_max_rows = 0;
    if (text[0] == '1' && text[1] == '/' && atoi(text + 2) >= 1 && atoi(text + 2) <= 8)
        cfg.render_max_part = atoi(text + 2);
    else if (lstrcmpiA(text, "screen") != 0) {
        cfg.render_max_rows = atoi(text);
        if (cfg.render_max_rows < 200) {  /* unreadable: the default */
            cfg.render_max_rows = 0;
            cfg.render_max_part = 2;
        }
    }
    cfg.max_draw_distance = ini_int(path, "display", "max_draw_distance", DRAW_DISTANCE_FAR_MAX);
    if (cfg.max_draw_distance < 0)
        cfg.max_draw_distance = 0;
    else if (cfg.max_draw_distance > 0 && cfg.max_draw_distance < DRAW_DISTANCE_GRID_MAX)
        cfg.max_draw_distance = DRAW_DISTANCE_GRID_MAX;  /* 1 (the first experiment) means the most */
    else if (cfg.max_draw_distance > DRAW_DISTANCE_FAR_MAX)
        cfg.max_draw_distance = DRAW_DISTANCE_FAR_MAX;
    GetPrivateProfileStringA("display", "texture_distance", DEFAULT_DISPLAY_TEXTURE_DISTANCE, text, sizeof text, path);
    cfg.texture_distance = !lstrcmpiA(text, "draw") ? -1 : !lstrcmpiA(text, "slider") ? 0 : atoi(text);
    /* still with Inverted, animated with Original-ish, unless set (the launcher sets it) */
    cfg.menu_still_titles = ini_int(path, "controller", "still_titles", cfg.menu_animations);
    cfg.pad_nitro_strength = cfg.pad_damage_strength / 2;
    /* auto (the default, or anything else): 8, as the game, on Windows 95, 98 and ME, where
     * DirectSound mixes each sound playing on a 1990s processor; 32 elsewhere. The original
     * renderer always has the game's 8 (patch.c, once the renderer is decided). */
    cfg.sound_channels = ini_int(path, "sound", "channels", 0);
    if (cfg.sound_channels != 8 && cfg.sound_channels != 16 && cfg.sound_channels != 32)
        cfg.sound_channels = (GetVersion() & 0x80000000u) ? 8 : 32;
    if (cfg.clock_original)
        cfg.fix_clock = 0;
    if (!cfg.fix_clock && cfg.fix_interpolation) {
        cfg.fix_interpolation = 0;  /* needs the fractional clock */
    }
}

static void open_log(void)
{
    char path[MAX_PATH];
    InitializeCriticalSection(&log_lock);
    if (!cfg.log)
        return;
    brr_path_beside_dll(path, sizeof path, "BRRFIX.LOG");
    log_file = fopen(path, "w");
}

uint32_t __cdecl brr_timer_start(uint32_t instance)
{
    (void)instance;
    attach();
    brr_timer_count = 0;
    if (!timer_running) {
        timer_running = 1;
        brr_clock_start();
        brr_log("TIMER_Init_: clock started (%s, %u.%03u Hz)",
                cfg.clock_original ? "original 14 ms callback" : "QueryPerformanceCounter",
                cfg.rate_milli / 1000, cfg.rate_milli % 1000);
    }
    return 1;
}

uint32_t __cdecl brr_timer_stop(void)
{
    if (attached && timer_running) {
        timer_running = 0;
        brr_clock_stop();
        brr_controller_stop();
        brr_clock_report(1);
        brr_loops_summary();
        brr_log("TIMER_Shutdown_: count %ld", (long)brr_timer_count);
    }
    return (uint32_t)brr_timer_count;
}

/* Whether the program that loaded PATCH.DLL is the game: WINRACEP.EXE, which the launcher
 * makes, or WINRACE.EXE with PATCH.DLL renamed TIMER.DLL by hand. Anywhere else (rundll32, say,
 * which antivirus sandboxes use to try each DLL's exports) it reads no settings, opens no log and
 * patches nothing, unless that program starts the game's timer (attach, from brr_timer_start). */
static int game_host(void)
{
    char path[MAX_PATH];
    const char *name = path;
    DWORD i, n = GetModuleFileNameA(NULL, path, sizeof path);
    if (!n || n >= sizeof path)
        return 0;
    for (i = 0; i < n; i++)
        if (path[i] == '\\' || path[i] == '/')
            name = path + i + 1;
    return !lstrcmpiA(name, "WINRACEP.EXE") || !lstrcmpiA(name, "WINRACE.EXE");
}

static void attach(void)
{
    if (attached)
        return;
    attached = 1;
    brr_clock_setup();
    load_config();
    open_log();
    brr_log("Big Red Launcher %s (PATCH.DLL)", BRRFIX_VERSION);
    brr_log("config: vga=%d clock=%d cap=%d interpolation=%d camera=%d menu_keys=%d source=%s "
            "tick_rate=%u.%03u catch_up_cap=%d frame_limit=%d vsync=%d pacing=%s delay=%d.%03u camera_smoothing=%d fine_angles=%d roll_fix=%d "
            "resolution=%s renderer=%s render_resolution=%s render_max_height=1/%d,%d widescreen=%d hud=%s aspect=%s max_draw_distance=%d",
            cfg.fix_vga, cfg.fix_clock, cfg.fix_cap, cfg.fix_interpolation, cfg.fix_camera, cfg.fix_menu_keys,
            cfg.clock_original ? "original" : "qpc", cfg.rate_milli / 1000,
            cfg.rate_milli % 1000, cfg.cap, cfg.frame_limit, cfg.vsync, cfg.pacing_dropin ? "dropin" : "cnc-ddraw",
            cfg.interp_delay_milli / 1000, cfg.interp_delay_milli % 1000, cfg.camera_smoothing, cfg.fine_angles, cfg.camera_roll_fix,
            cfg.resolution_high ? "high" : "low", cfg.renderer_new ? "new" : "original",
            cfg.render_max ? "max" : "original", cfg.render_max_part, cfg.render_max_rows, cfg.widescreen,
            cfg.hud_lowres ? "lowres" : "game",
            cfg.window_aspect43 ? "4:3" : "square", cfg.max_draw_distance);
    brr_sound_setup();
    brr_patch_all();
    brr_interp_setup();
    brr_debug_setup();
    brr_shade_census_setup();
    brr_frames_setup();  /* after the census: the pixel count wraps its stubs */
}

/* Export 1 (the timer's follow it, and the game imports those by name): rundll32 and the like
 * call a DLL's first export to try it, which was the timer's count, a variable, and crashed. */
void __stdcall brr_no_op(HWND window, HINSTANCE instance, LPSTR command, int show)
{
    (void)window;
    (void)instance;
    (void)command;
    (void)show;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        self = instance;
        DisableThreadLibraryCalls(instance);
        if (game_host())
            attach();
    } else if (reason == DLL_PROCESS_DETACH && attached) {
        brr_interp_close();
        if (log_file) {
            brr_log("unloading");
            fclose(log_file);
            log_file = NULL;
        }
    }
    return TRUE;
}
