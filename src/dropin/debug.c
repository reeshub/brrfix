/* Diagnostics for the stutter hunt (docs/reports/stutter-hunt.md). Off unless set in
 * [debug] in BRRFIX.INI:
 *  - capture_frames=N, capture_from_tick=T: from race tick T, keep every presented
 *    frame (the game's own 8-bit buffer, before any scaling, with its palette and the
 *    times, tick, interpolation fraction and drawn camera) in memory, and write all N
 *    to BRRFIX-CAPTURE.BIN once the last one is in, so the disk isn't touched while
 *    capturing. Read by "python3 brr.py stutter-meter".
 *  - input=NAME:FIRST-LAST,...: before each race tick, hold keys in the game's key table
 *    for those race ticks (inclusive), so runs are repeatable tick for tick. NAME is
 *    accel, brake, left, right, nitro or reset (player 1's control set at 0x44B00A, in
 *    that order: likely), or kXX for key-table index XX in hex.
 *  - writeset_frames=N, writeset_from_tick=T: for N race frames from tick T, snapshot the
 *    game's writable sections (0x44A000-0x56C000: DGROUP, .bss, VIRTEK_D) before each
 *    race draw (ahead of any blending) and after it (after any restore), and count per
 *    byte how often it changed between draws on frames that ran a tick, between draws on
 *    frames that didn't, and during the draw. Written to BRRFIX-WRITESET.CSV as address
 *    ranges. Memory the game allocates at run time isn't covered.
 *  - level=NAME (for example CITY4, Italy): races are on that level whatever the menus
 *    chose (level_name 0x44AF5A, written every frame until the race starts).
 *  - shot_tick=N: the first full-colour picture presented at or after race tick N, as it
 *    went to the screen, to BRRFIX-SHOT.BMP ("dropin-run" makes it a PNG). With
 *    [fixes] interpolation=0 and a pause (input=k72:T-T), the same frame in every run.
 *  - camera_at=X,Y,Z,PITCH,YAW[,TURN,FROM[,DX,DY,DZ]]: every race picture drawn from there (world
 *    units, y down; 16-bit angles), for pictures of a place no lap passes close to (drawing only;
 *    camera.c's hook calls brr_debug_camera_pin); with TURN, the yaw turned TURN a race tick from
 *    race tick FROM, and with DX, DY, DZ the camera moved that far a tick, so a shot_every series
 *    sweeps the view across a place or approaches it.
 *  - shot_every=N, shot_count=M: a series instead: every N race ticks from shot_tick (or the
 *    race's start), up to M pictures, each with the game's 8-bit picture and its sky model
 *    (BRRFIX-SHOT-*.BMP, BRRFIX-GAP-*.BIN: "python3 brr.py fault-scan").
 *  - demo_ticks=N: the attract demo's race lasts N ticks instead of 2,101 (site demo_length).
 *  - span_census=1, shade_split=1, shade_no_corners=1: the 3D engine's fills and smooth
 *    shading (shade.c, render.c).
 * None of this changes how the game runs: input is what a player would press. */
#include "brrfix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEY_TABLE_IMPORT ((uint32_t)G_imp_KEY_pressed)   /* WINRACE.EXE's import slot for KEY.DLL's _KEY_pressed */
#define CONTROL_SET      ((uint32_t)G_controls_player1)   /* player 1's six key-table indices */
#define FRAME_BUFFER_PTR ((uint32_t)G_present_buffer)   /* the buffer the present copies */
#define FRAME_WIDTH      ((uint32_t)G_frame_width)
#define FRAME_HEIGHT     ((uint32_t)G_frame_height)
#define PALETTE          ((uint32_t)G_dd_palette_entries)   /* 256 PALETTEENTRY (r, g, b, flags) */
#define MAX_INPUTS 16

struct capture_header {             /* 64 bytes, little-endian */
    char magic[4];                  /* "BRRC" */
    uint32_t version, frame, width, height;
    int32_t tick_count;
    uint32_t fraction_milli;
    uint32_t draw_start_us, draw_end_us;  /* QueryPerformanceCounter, microseconds since load */
    int32_t cam_pos[3];
    int16_t cam_angles[3];
    uint8_t interpolation, frame_ticks;
    uint8_t reserved[8];
};
/* the capture header must be 64 bytes: this array gets a negative size, and the build fails, if not */
typedef char capture_header_is_64_bytes[sizeof(struct capture_header) == 64 ? 1 : -1];

struct input_span { int index; int32_t first, last; };

static struct input_span inputs[MAX_INPUTS];
static int input_count, input_held[MAX_INPUTS];
static uint8_t *capture;
static uint32_t capture_record, capture_count, capture_width, capture_height, capture_done;
static uint32_t draw_start_us;

#define WS_START ((uint32_t)G_section_DGROUP)
#define WS_END   ((uint32_t)G_section_idata)
static uint8_t *ws_snap;
static uint16_t *ws_tick, *ws_notick, *ws_draw;
static uint32_t ws_frames, ws_tick_frames, ws_done;
static int ws_active;

static int control_index(const char *name)
{
    static const char *names[6] = {"accel", "brake", "left", "right", "nitro", "reset"};
    for (int i = 0; i < 6; i++)
        if (!lstrcmpiA(name, names[i]))
            return ((uint8_t *)CONTROL_SET)[i];
    if ((name[0] == 'k' || name[0] == 'K') && name[1])
        return (int)strtol(name + 1, NULL, 16) & 0xFF;
    return -1;
}

void brr_debug_setup(void)
{
    char text[512], *p, *next;
    if (cfg.debug_input[0]) {
        lstrcpynA(text, cfg.debug_input, sizeof text);
        for (p = text; p && *p && input_count < MAX_INPUTS; p = next) {
            next = strchr(p, ',');
            if (next)
                *next++ = 0;
            char *colon = strchr(p, ':'), *dash = colon ? strchr(colon, '-') : NULL;
            if (!colon || !dash) {
                brr_log("debug input: can't read \"%s\"", p);
                continue;
            }
            *colon = 0;
            struct input_span *s = &inputs[input_count];
            s->index = control_index(p);
            s->first = atoi(colon + 1);
            s->last = atoi(dash + 1);
            if (s->index < 0) {
                brr_log("debug input: unknown key \"%s\"", p);
                continue;
            }
            brr_log("debug input: key-table index 0x%02X (%s) held for race ticks %ld-%ld",
                    s->index, p, (long)s->first, (long)s->last);
            input_count++;
        }
    }
    if (cfg.debug_capture_frames > 0)
        brr_log("debug capture: %d frames from race tick %d", cfg.debug_capture_frames,
                cfg.debug_capture_from_tick);
}

/* Before each race tick: the scheduled keys. */
void brr_debug_before_tick(void)
{
    if (!input_count)
        return;
    uint8_t *keys = *(uint8_t **)KEY_TABLE_IMPORT;
    int32_t tick = *GAME_TICK_COUNT;
    for (int i = 0; i < input_count; i++) {
        int on = tick >= inputs[i].first && tick <= inputs[i].last;
        if (on)
            keys[inputs[i].index] = 1;
        else if (input_held[i])
            keys[inputs[i].index] = 0;
        input_held[i] = on;
    }
}

static void ws_compare(uint16_t *counts)
{
    const uint8_t *now = (const uint8_t *)WS_START;
    for (uint32_t i = 0; i < WS_END - WS_START; i++)
        if (now[i] != ws_snap[i]) {
            if (counts[i] < 0xFFFF)
                counts[i]++;
            ws_snap[i] = now[i];
        }
}

static void ws_write(void)
{
    char path[MAX_PATH];
    brr_path_beside_dll(path, sizeof path, "BRRFIX-WRITESET.CSV");
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "# frames %lu, frames with ticks %lu, from race tick %d, interpolation %d\n",
                (unsigned long)ws_frames, (unsigned long)ws_tick_frames, cfg.debug_writeset_from_tick,
                cfg.fix_interpolation);
        fprintf(f, "start,end,tick_max,notick_max,draw_max\n");
        uint32_t n = WS_END - WS_START, i = 0;
        while (i < n) {
            if (!ws_tick[i] && !ws_notick[i] && !ws_draw[i]) { i++; continue; }
            uint32_t start = i, gap = 0, end = i;
            unsigned t = 0, nt = 0, d = 0;
            for (; i < n && gap <= 3; i++) {
                if (ws_tick[i] || ws_notick[i] || ws_draw[i]) {
                    gap = 0; end = i;
                    if (ws_tick[i] > t) t = ws_tick[i];
                    if (ws_notick[i] > nt) nt = ws_notick[i];
                    if (ws_draw[i] > d) d = ws_draw[i];
                } else gap++;
            }
            fprintf(f, "0x%06lX,0x%06lX,%u,%u,%u\n", (unsigned long)(WS_START + start),
                    (unsigned long)(WS_START + end), t, nt, d);
        }
        fclose(f);
    }
    brr_log("debug writeset: %lu frames (%lu with ticks) written to %s", (unsigned long)ws_frames,
            (unsigned long)ws_tick_frames, path);
}

/* [debug] camera_at: the drawn camera put there (camera.c's hook, after the game's camera_update;
 * camera.c puts the game's own values back after the draw) */
void brr_debug_camera_pin(void)
{
    long x, y, z, pitch, yaw, turn = 0, from = 0, dx = 0, dy = 0, dz = 0, tick = *GAME_TICK_COUNT;
    int32_t *pos = (int32_t *)GAME_CAMERA_POS;
    int16_t *angles = (int16_t *)GAME_CAMERA_ANGLES;
    if (!cfg.debug_camera_at[0]
        || sscanf(cfg.debug_camera_at, "%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld", &x, &y, &z, &pitch, &yaw, &turn, &from,
                  &dx, &dy, &dz) < 5)
        return;
    if (tick > from) {
        yaw += turn * (tick - from);
        x += dx * (tick - from);
        y += dy * (tick - from);
        z += dz * (tick - from);
    }
    pos[0] = (int32_t)x;
    pos[1] = (int32_t)y;
    pos[2] = (int32_t)z;
    angles[0] = (int16_t)pitch;
    angles[1] = (int16_t)yaw;
    angles[2] = 0;
}

void brr_debug_before_draw(void)
{
    draw_start_us = (uint32_t)(brr_qpc() * 1000000 / brr_qpc_freq());
    if (cfg.debug_writeset_frames <= 0 || ws_done || *GAME_TICK_COUNT < cfg.debug_writeset_from_tick)
        return;
    if (!ws_snap) {
        uint32_t n = WS_END - WS_START;
        ws_snap = VirtualAlloc(NULL, n * 7, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!ws_snap) { ws_done = 1; return; }
        ws_tick = (uint16_t *)(ws_snap + n);
        ws_notick = ws_tick + n;
        ws_draw = ws_notick + n;
        memcpy(ws_snap, (void *)WS_START, n);
        ws_active = 1;
        brr_log("debug writeset: started at race tick %ld", (long)*GAME_TICK_COUNT);
        return;
    }
    int ticked = *GAME_FRAME_TICKS != 0;
    ws_compare(ticked ? ws_tick : ws_notick);
    ws_tick_frames += ticked;
    ws_active = 1;
}

/* At the very end of the race draw hook, after every restore. */
void brr_debug_end_of_draw(void)
{
    if (!ws_active)
        return;
    ws_compare(ws_draw);
    ws_active = 0;
    if (++ws_frames >= (uint32_t)cfg.debug_writeset_frames) {
        ws_done = 1;
        ws_write();
    }
}

static void write_capture(void)
{
    char path[MAX_PATH];
    brr_path_beside_dll(path, sizeof path, "BRRFIX-CAPTURE.BIN");
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD written = 0, total = 0;
    uint64_t size = (uint64_t)capture_record * capture_count;
    if (file != INVALID_HANDLE_VALUE) {
        for (uint64_t at = 0; at < size; at += written) {
            DWORD chunk = (DWORD)(size - at > (1u << 24) ? (1u << 24) : size - at);
            if (!WriteFile(file, capture + at, chunk, &written, NULL) || !written)
                break;
            total += written;
        }
        CloseHandle(file);
    }
    brr_log("debug capture: wrote %lu frames of %lux%lu (%lu bytes) to %s", (unsigned long)capture_count,
            (unsigned long)capture_width, (unsigned long)capture_height, (unsigned long)total, path);
    VirtualFree(capture, 0, MEM_RELEASE);
    capture = NULL;
}

/* After each race draw, before anything is restored: keep the frame just presented. */
void brr_debug_after_draw(void)
{
    if (cfg.debug_capture_frames <= 0 || capture_done || *GAME_TICK_COUNT < cfg.debug_capture_from_tick)
        return;
    uint32_t width = *(uint32_t *)FRAME_WIDTH, height = *(uint32_t *)FRAME_HEIGHT & 0xFFFF;
    const uint8_t *pixels = *(const uint8_t **)FRAME_BUFFER_PTR;
    if (!pixels || width == 0 || width > 1024 || height == 0 || height > 768)
        return;
    if (!capture) {
        capture_width = width;
        capture_height = height;
        capture_record = sizeof(struct capture_header) + 1024 + width * height;
        capture = VirtualAlloc(NULL, (SIZE_T)capture_record * (SIZE_T)cfg.debug_capture_frames,
                               MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!capture) {
            brr_log("debug capture: couldn't allocate %lu bytes", (unsigned long)(capture_record * cfg.debug_capture_frames));
            capture_done = 1;
            return;
        }
        brr_log("debug capture: started at race tick %ld, %lux%lu", (long)*GAME_TICK_COUNT,
                (unsigned long)width, (unsigned long)height);
    }
    if (width != capture_width || height != capture_height) {
        brr_log("debug capture: the frame size changed; stopping early");
        capture_done = 1;
        write_capture();
        return;
    }
    uint8_t *record = capture + (size_t)capture_record * capture_count;
    struct capture_header h;
    memset(&h, 0, sizeof h);
    memcpy(h.magic, "BRRC", 4);
    h.version = 1;
    h.frame = capture_count;
    h.width = width;
    h.height = height;
    h.tick_count = *GAME_TICK_COUNT;
    h.fraction_milli = (uint32_t)(brr_clock_frame_fraction() * 1000.0f);
    h.draw_start_us = draw_start_us;
    h.draw_end_us = (uint32_t)(brr_qpc() * 1000000 / brr_qpc_freq());
    memcpy(h.cam_pos, (void *)GAME_CAMERA_POS, 12);
    memcpy(h.cam_angles, (void *)GAME_CAMERA_ANGLES, 6);
    h.interpolation = (uint8_t)cfg.fix_interpolation;
    h.frame_ticks = *GAME_FRAME_TICKS;
    {   /* spare bytes: view 1's camera "nearly still" flag (+0x45), mode, and its pitch and yaw */
        const uint8_t *camera = (const uint8_t *)G_camera_view1;
        h.reserved[0] = camera[0x45];
        h.reserved[1] = camera[0];
        memcpy(&h.reserved[2], camera + 0x0E, 2);
        memcpy(&h.reserved[4], camera + 0x10, 2);
    }
    memcpy(record, &h, sizeof h);
    memcpy(record + sizeof h, (void *)PALETTE, 1024);
    memcpy(record + sizeof h + 1024, pixels, width * height);
    if (++capture_count >= (uint32_t)cfg.debug_capture_frames) {
        capture_done = 1;
        write_capture();
    }
}

/* Once a frame, every screen: [debug] level writes the level's name (level_name 0x44AF5A,
 * which the race screen's set-up loads) until the race starts. */
void brr_debug_every_frame(void)
{
    static int logged;
    if (!cfg.debug_level[0] || *(volatile uint16_t *)G_screen_current == 0x80)
        return;
    lstrcpynA((char *)G_level_name, cfg.debug_level, 9);
    if (!logged++)
        brr_log("debug level: races will be on %s", cfg.debug_level);
}

static int write_bmp(const char *name, const uint32_t *picture, int width, int height, int pitch)
{
    char path[MAX_PATH];
    BITMAPFILEHEADER file_header;
    BITMAPINFOHEADER header;
    DWORD written;
    HANDLE file;
    int row;
    brr_path_beside_dll(path, sizeof path, name);
    file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return 0;
    memset(&file_header, 0, sizeof file_header);
    memset(&header, 0, sizeof header);
    file_header.bfType = 0x4D42;
    file_header.bfOffBits = sizeof file_header + sizeof header;
    file_header.bfSize = file_header.bfOffBits + (DWORD)width * (DWORD)height * 4;
    header.biSize = sizeof header;
    header.biWidth = width;
    header.biHeight = -height;
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    WriteFile(file, &file_header, sizeof file_header, &written, NULL);
    WriteFile(file, &header, sizeof header, &written, NULL);
    for (row = 0; row < height; row++)
        WriteFile(file, picture + (size_t)row * (size_t)pitch, (DWORD)width * 4, &written, NULL);
    CloseHandle(file);
    return 1;
}

struct gap_header {                 /* 128 bytes, little-endian */
    char magic[4];                  /* "BRRG" */
    uint32_t version, tick, width, height, final_width, final_height, views;
    int32_t cam_pos[3];             /* the race camera (camera_pos) and its angles */
    int16_t cam_angles[3];
    char level[8];
    int8_t sx, sy;                  /* the game's picture enlarged sx by sy ... */
    int16_t lx, ly;                 /* ... at (lx, ly) in the final one */
    int32_t view_matrix[9];         /* the engine's camera matrix (rows right, down, forward; 1.15) */
    int32_t view_pos[3];            /* and its position: world to view as horizon.c's view_space */
    uint32_t number;                /* the picture's number in the series */
    uint8_t reserved[12];
};
typedef char gap_header_is_128_bytes[sizeof(struct gap_header) == 128 ? 1 : -1];
typedef char sky_info_is_80_bytes[sizeof(struct brr_sky_info) == 80 ? 1 : -1];

/* The game's 8-bit picture as composed, with what a gap finder needs: the palette, the camera
 * and each view's sky model (sky.c). The sky is drawn in the marker colour (SKY_MARKER) with
 * smooth_sky, so a marker pixel whose direction is below the horizon is sky seen through the
 * ground or between pieces of scenery. */
static int write_gap(const char *name, int final_w, int final_h, int number)
{
    char path[MAX_PATH];
    struct gap_header h;
    struct brr_sky_info views[2];
    const uint8_t *pixels;
    int w, h_rows, layout[4], n;
    DWORD written;
    HANDLE file;
    if (!brr_render_shown(&pixels, &w, &h_rows))
        return 0;
    n = brr_sky_views(views, 2, layout);
    memset(&h, 0, sizeof h);
    memcpy(h.magic, "BRRG", 4);
    h.version = 1;
    h.tick = (uint32_t)*GAME_TICK_COUNT;
    h.width = (uint32_t)w;
    h.height = (uint32_t)h_rows;
    h.final_width = (uint32_t)final_w;
    h.final_height = (uint32_t)final_h;
    h.views = (uint32_t)n;
    memcpy(h.cam_pos, (void *)GAME_CAMERA_POS, 12);
    memcpy(h.cam_angles, (void *)GAME_CAMERA_ANGLES, 6);
    memcpy(h.level, (void *)G_level_name, 8);
    h.sx = (int8_t)layout[0];
    h.sy = (int8_t)layout[1];
    h.lx = (int16_t)layout[2];
    h.ly = (int16_t)layout[3];
    memcpy(h.view_matrix, (void *)G_camera_matrix, sizeof h.view_matrix);
    memcpy(h.view_pos, (void *)G_camera_position, sizeof h.view_pos);
    h.number = (uint32_t)number;
    brr_path_beside_dll(path, sizeof path, name);
    file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return 0;
    WriteFile(file, &h, sizeof h, &written, NULL);
    if (n)
        WriteFile(file, views, (DWORD)(n * sizeof views[0]), &written, NULL);
    WriteFile(file, (void *)PALETTE, 1024, &written, NULL);
    WriteFile(file, pixels, (DWORD)w * (DWORD)h_rows, &written, NULL);
    CloseHandle(file);
    return 1;
}

/* After each full-colour present of a race picture:
 *  - [debug] shot_tick=N (tests): the first picture presented at or after race tick N, as it
 *    went to the screen, to BRRFIX-SHOT.BMP beside the DLL (32 bits, top-down);
 *  - [debug] shot_every=N (tests, the fault catalogue): instead, from race tick shot_tick (or
 *    the race's start), the first picture at or after every Nth race tick, up to shot_count of
 *    them, to BRRFIX-SHOT-<number>-<tick>.BMP, each with BRRFIX-GAP-<number>-<tick>.BIN (write_gap
 *    above), numbered from 0. A new race (the tick going back) starts the ticks again; the count
 *    and the numbers are for the whole run. */
void brr_debug_frame_shot(const uint32_t *picture, int width, int height, int pitch)
{
    static int done, series_count;
    static int32_t next_tick, last_tick;
    int32_t tick = *GAME_TICK_COUNT;
    char name[32];
    if (*(volatile uint16_t *)G_screen_current != 0x80 || width <= 0 || height <= 0)
        return;
    if (cfg.debug_shot_every > 0) {
        int32_t first = cfg.debug_shot_tick > 0 ? cfg.debug_shot_tick : 1;
        if (series_count >= cfg.debug_shot_count)
            return;
        if (tick < last_tick || !next_tick)
            next_tick = first;
        last_tick = tick;
        if (tick < next_tick)
            return;
        while (next_tick <= tick)
            next_tick += cfg.debug_shot_every;
        wsprintfA(name, "BRRFIX-SHOT-%03d-%05ld.BMP", series_count, (long)tick);
        if (!write_bmp(name, picture, width, height, pitch))
            return;
        wsprintfA(name, "BRRFIX-GAP-%03d-%05ld.BIN", series_count, (long)tick);
        if (!write_gap(name, width, height, series_count))
            brr_log("debug shot: race tick %ld: no 8-bit picture to keep", (long)tick);
        if (!series_count++)
            brr_log("debug shot: every %d race ticks from tick %ld, up to %d pictures (%dx%d)",
                    cfg.debug_shot_every, (long)tick, cfg.debug_shot_count, width, height);
        if (series_count == cfg.debug_shot_count)
            brr_log("debug shot: the last of %d pictures, race tick %ld", series_count, (long)tick);
        return;
    }
    if (cfg.debug_shot_tick <= 0 || done || tick < cfg.debug_shot_tick)
        return;
    done = 1;
    if (write_bmp("BRRFIX-SHOT.BMP", picture, width, height, pitch))
        brr_log("debug shot: race tick %ld, %dx%d, BRRFIX-SHOT.BMP", (long)tick, width, height);
}
