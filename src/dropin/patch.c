/* Verified in-memory patching. Nothing is written unless the running program on disk is the
 * exact v2.25 WINRACE.EXE, or WINRACEP.EXE made from it by the launcher (SHA-256), every patch
 * site in memory holds its original bytes, and every protected range its SHA-256. The sites,
 * their original bytes and site_bytes(), which makes each one's new bytes, are generated from
 * data/dropin-patches.json by "python3 brr.py dropin-build" (sites.h; the groups in fixes.h,
 * whose rules are features.c's). Patches are all-or-nothing; the result is logged. */
#include "brrfix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fixes.h"
#include "exe.h"
#include "sha256.h"

int brr_patched;
uint32_t brr_orig_race_tick = GAME_RACE_TICK, brr_orig_race_draw = GAME_RACE_DRAW;
uint32_t brr_orig_playback_tick = G_replay_tick, brr_orig_playback_draw = G_replay_draw;
uint32_t brr_orig_preview_tick = G_track_preview_tick, brr_orig_preview_draw = G_track_preview_draw;
uint32_t brr_orig_camera_update = G_camera_update;
uint32_t brr_orig_present_window = G_dd_blit_to_window;
uint32_t brr_orig_music_check = G_cd_audio_detect;
uint32_t brr_draw_vision = DRAW_DISTANCE_GRID_MAX, brr_draw_texture = DRAW_DISTANCE_GRID_MAX;
int32_t brr_object_vision = DRAW_DISTANCE_GRID_MAX;
/* shown on the main menu instead of the build date: "V2.25WR FIX0.1.0" (it fits where
 * "V2.24WR (09-05-96)" was) */
static const char version_text[] = "FIX" BRRFIX_VERSION;
static const char version_number[] = "V2.25";  /* the installed patch; the game still said V2.24 */
/* The main menu's credits ticker (0x4234D8): every 128 ticks it shows CRED_<n> from the
 * language's text file (TOURN.<language> in TOURN.WAP), n counting 0 to 27 at 0x44BCE0. Ours
 * is step 2, after the publisher's and the developer's lines: the count goes to 29 (site
 * credit_count) and the lookup (site credit_lookup_call) gives our line there and CRED_<n-1>
 * after it. Written like the file's own entries (position and colour, the line, a blank
 * line); the game's font draws it in capitals, as it does theirs. */
#define CREDIT_INDEX ((volatile int32_t *)G_credits_line)
#define CREDIT_STEP 2
uint32_t brr_orig_credit_lookup = G_text_lookup;
static const char credit_text[] = "@X50,28 @C5\r\nCamera / Modern Windows fix by ctrl-alt-rees\r\n\r\n";
static char language_code[4];       /* the game's start-up language, from [display] language (site language_start) */
static char language_scratch[256];  /* where the config files' lang lines go instead (site language_config) */

static void put_u16(uint8_t *out, uint16_t value) { memcpy(out, &value, 2); }
static void put_u32(uint8_t *out, uint32_t value) { memcpy(out, &value, 4); }

/* the sites: name, group, length, address, original bytes; and site_bytes(i, out) */
struct site_info { const char *name; uint8_t fix; uint8_t length; uint32_t address; const uint8_t *original; };
struct content_info {
    const char *name; uint8_t fix; const char *file; uint32_t size; const char *sha256;
    uint32_t offset, length; const uint8_t *original, *replacement;
    const uint32_t *moves; uint32_t move_count;  /* a rearrangement: (from, length) pairs, no original */
    const int32_t *adjust; uint32_t adjust_count; /* then (offset, delta): added to the 32-bit value there */
};
struct flat_info { const char *file; uint32_t size; const char *sha256; const uint8_t *head; };
#include "sites.h"

static void hash_hex(const void *data, size_t size, char out[65])
{
    uint8_t digest[32];
    brr_sha256(data, size, digest);
    brr_sha256_hex(digest, out);
}

/* The credits lookup (site credit_lookup_call): our line, or NULL for the game's own lookup of
 * the name, "CRED_<n>" in the game's 20-byte buffer, renumbered after our step. */
const char *__cdecl brr_credit_text(char *name)
{
    int32_t n = *CREDIT_INDEX;
    if (n == CREDIT_STEP)
        return credit_text;
    if (n > CREDIT_STEP)
        wsprintfA(name, "CRED_%ld", (long)(n - 1));
    return NULL;
}

/* The DirectDraw the game loaded: cnc-ddraw by its own name (WINRACEP.EXE imports it as
 * CNC_DDRAW_DLL when the launcher found it), or ddraw.dll (Windows' own, Wine's, or cnc-ddraw
 * under that name, as before 2026-11-15). Static imports are loaded before our code runs. */
HMODULE brr_ddraw_module(void)
{
    HMODULE ddraw = GetModuleHandleA(CNC_DDRAW_DLL);
    return ddraw ? ddraw : GetModuleHandleA("ddraw.dll");
}

/* cnc-ddraw exports GameHandlesClose, which no real DirectDraw does */
int brr_is_cnc_ddraw(HMODULE ddraw)
{
    return ddraw && GetProcAddress(ddraw, "GameHandlesClose") != NULL;
}

/* ---- checks ---- */
static int exe_matches(void)
{
    char path[MAX_PATH], hex[65];
    GetModuleFileNameA(NULL, path, sizeof path);
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                              OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        brr_log("check: can't open %s to check it", path);
        return 0;
    }
    DWORD size = GetFileSize(file, NULL), got = 0;
    uint8_t *buffer = size == EXPECTED_EXE_SIZE ? HeapAlloc(GetProcessHeap(), 0, size) : NULL;
    int ok = buffer && ReadFile(file, buffer, size, &got, NULL) && got == size;
    CloseHandle(file);
    if (!ok) {
        brr_log("check: %s is %lu bytes, not the v2.25 WINRACE.EXE (%lu bytes)", path,
                (unsigned long)size, (unsigned long)EXPECTED_EXE_SIZE);
        if (buffer)
            HeapFree(GetProcessHeap(), 0, buffer);
        return 0;
    }
    hash_hex(buffer, size, hex);
    HeapFree(GetProcessHeap(), 0, buffer);
    if (strcmp(hex, EXPECTED_WINRACEP_SHA256) == 0 || strcmp(hex, EXPECTED_WINRACEP_PLAIN_SHA256) == 0) {
        brr_log("check: %s is WINRACEP.EXE, made from the v2.25 WINRACE.EXE, %s (SHA-256 matches)", path,
                strcmp(hex, EXPECTED_WINRACEP_SHA256) == 0 ? "with cnc-ddraw (" CNC_DDRAW_DLL ")"
                                                           : "with Windows' own DirectDraw");
        return 1;
    }
    if (strcmp(hex, EXPECTED_EXE_CORRECTED_SHA256) == 0) {
        brr_log("check: %s is the v2.25 WINRACE.EXE with corrected section headers (SHA-256 matches)", path);
        return 1;
    }
    if (strcmp(hex, EXPECTED_EXE_SHA256) != 0) {
        brr_log("check: %s has SHA-256 %s, not the v2.25 WINRACE.EXE (%s)", path, hex,
                EXPECTED_EXE_SHA256);
        return 0;
    }
    brr_log("check: %s is the v2.25 WINRACE.EXE (SHA-256 matches)", path);
    return 1;
}

static int readable(uint32_t address, uint32_t size)
{
    MEMORY_BASIC_INFORMATION info;
    if (!VirtualQuery((void *)address, &info, sizeof info) || info.State != MEM_COMMIT)
        return 0;
    return address + size <= (uint32_t)info.BaseAddress + info.RegionSize;
}

static unsigned ranges_left_out;  /* after patching: ranges a group that's on patched on purpose */

/* after: leave out the ranges whose group (patched_by) is on, which changed them on purpose */
static int ranges_match(const char *when, int after)
{
    char hex[65];
    int bad = 0;
    for (size_t i = 0; i < sizeof PROTECTED / sizeof PROTECTED[0]; i++) {
        const struct range_info *r = &PROTECTED[i];
        if (after && r->fix >= 0 && brr_fix_on(r->fix) == 1) {
            ranges_left_out++;
            brr_log("%s: protected %s left out: patched on purpose by %s", when, r->name, brr_fix_names[r->fix]);
            continue;
        }
        if (!readable(r->address, r->size)) {
            brr_log("%s: protected %s at 0x%06lX is not readable", when, r->name, (unsigned long)r->address);
            bad++;
            continue;
        }
        hash_hex((const void *)r->address, r->size, hex);
        if (strcmp(hex, r->sha256) != 0) {
            brr_log("%s: protected %s at 0x%06lX differs from v2.25", when, r->name, (unsigned long)r->address);
            bad++;
        }
    }
    return bad;
}

/* ---- patches ---- */
static void bytes_hex(const uint8_t *data, size_t size, char *out)
{
    static const char digits[] = "0123456789ABCDEF";
    size_t i;
    for (i = 0; i < size; i++) {
        out[3 * i] = digits[data[i] >> 4];
        out[3 * i + 1] = digits[data[i] & 15];
        out[3 * i + 2] = i + 1 < size ? ' ' : 0;
    }
    if (!size)
        out[0] = 0;
}

/* ---- content patches: slips in the game's own files that break it, corrected as they load ----
 * Called by brr_hook_model_link (thunks.asm; site model_link_hook) with a .3DW model's data as
 * the model cache loaded it, before the game links it. An entry applies only to the very file
 * it was made for: the bytes at its offset first (cheap), then the whole file's size and SHA-256.
 * A file may have several (STATUE.3DW five, FLAMES.3DW fifteen): each is checked against the file
 * as loaded, and only then are they made. */
#define CONTENT_COUNT (sizeof CONTENT / sizeof CONTENT[0])
#define FLAT_COUNT (sizeof FLAT / sizeof FLAT[0])

/* A flat object's file name (data/dropin-patches.json, flat_objects; flatobj.c), or NULL: the
 * model's first 32 bytes first (cheap), then its size and SHA-256, as the game's file has them */
static const char *flat_listed(const uint8_t *data)
{
    char hex[65];
    uint32_t hashed = 0;
    size_t i;
    if (!readable((uint32_t)data, 32))
        return NULL;
    for (i = 0; i < FLAT_COUNT; i++) {
        const struct flat_info *f = &FLAT[i];
        if (!f->size || memcmp(data, f->head, 32) != 0 || !readable((uint32_t)data, f->size))
            continue;
        if (hashed != f->size) {
            hash_hex(data, f->size, hex);
            hashed = f->size;
        }
        if (strcmp(hex, f->sha256) == 0)
            return f->file;
    }
    return NULL;
}

void __cdecl brr_content_model(uint8_t *data)
{
    static uint8_t logged[CONTENT_COUNT];
    uint8_t apply[CONTENT_COUNT];
    char hex[65];
    uint32_t hashed = 0;  /* the size the hash in hex is of (0: none yet) */
    size_t i, first = CONTENT_COUNT, count = 0;
    brr_flat_loaded(data, brr_flat_wanted() ? flat_listed(data) : NULL);
    for (i = 0; i < CONTENT_COUNT; i++) {
        const struct content_info *c = &CONTENT[i];
        apply[i] = 0;
        if (!c->length || brr_fix_on(c->fix) != 1 || !readable((uint32_t)data, c->size)
            || (c->original && memcmp(data + c->offset, c->original, c->length) != 0))
            continue;
        if (hashed != c->size) {
            hash_hex(data, c->size, hex);
            hashed = c->size;
        }
        apply[i] = strcmp(hex, c->sha256) == 0;
    }
    /* rearrangements first, from the model as loaded (each its own range); then the byte patches */
    for (i = 0; i < CONTENT_COUNT; i++)
        if (apply[i] && CONTENT[i].moves) {
            uint8_t *region = (uint8_t *)malloc(CONTENT[i].length);
            uint32_t k, at = 0;
            if (!region) {
                apply[i] = 0;
                continue;
            }
            for (k = 0; k < CONTENT[i].move_count; k++) {
                memcpy(region + at, data + CONTENT[i].moves[2 * k], CONTENT[i].moves[2 * k + 1]);
                at += CONTENT[i].moves[2 * k + 1];
            }
            memcpy(data + CONTENT[i].offset, region, CONTENT[i].length);
            free(region);
            for (k = 0; k < CONTENT[i].adjust_count; k++) {
                int32_t value;
                memcpy(&value, data + CONTENT[i].adjust[2 * k], 4);
                value += CONTENT[i].adjust[2 * k + 1];
                memcpy(data + CONTENT[i].adjust[2 * k], &value, 4);
            }
        }
    for (i = 0; i < CONTENT_COUNT; i++)
        if (apply[i]) {
            if (!CONTENT[i].moves)
                memcpy(data + CONTENT[i].offset, CONTENT[i].replacement, CONTENT[i].length);
            if (first == CONTENT_COUNT)
                first = i;
            count++;
        }
    if (count && !logged[first]++)
        brr_log("content: %s corrected (%lu patch(es), the first %s, %lu bytes at +0x%lX)", CONTENT[first].file,
                (unsigned long)count, CONTENT[first].name, (unsigned long)CONTENT[first].length,
                (unsigned long)CONTENT[first].offset);
}

/* What the sites point at, once the renderer is decided: the draw distance's (sites
 * render_view_entry, landscape_walk_call, object_radius_vision) and the display list's limit
 * (record_limit, with our bigger buffers) */
static void prepare_targets(void)
{
    static const char codes[7][4] = {"ENG", "USA", "FRE", "GER", "ITA", "SPA", "JAP"};
    /* textures as far as the ground is drawn (the game's own limit is 14), a distance of
     * their own, or the player's slider (0: the hook leaves it) */
    brr_draw_texture = cfg.texture_distance < 0 ? (uint32_t)cfg.max_draw_distance
                     : cfg.texture_distance > cfg.max_draw_distance ? (uint32_t)cfg.max_draw_distance
                     : (uint32_t)cfg.texture_distance;
    brr_far_distance = cfg.max_draw_distance;
    brr_object_vision = cfg.max_draw_distance;  /* objects as far as the ground */
    if (brr_fix_on(FIX_big_lists) == 1)
        brr_record_limit = (uint32_t)brr_records + (BRR_RECORDS - 64) * 0xBD;
    if (cfg.language >= 1 && cfg.language <= 7)
        memcpy(language_code, codes[cfg.language - 1], 4);
}

static void write_code(uint32_t address, const uint8_t *bytes, uint32_t size)
{
    DWORD old;
    VirtualProtect((void *)address, size, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void *)address, bytes, size);
    VirtualProtect((void *)address, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)address, size);
}

/* A crash report in BRRFIX.LOG (once): where, the registers, and the top of the stack, whose
 * return addresses give the calls that led there. The crash then goes on as before (the
 * game's own handler, "Application Error"). */
static void report_crash(const EXCEPTION_RECORD *rec, const CONTEXT *ctx)
{
    const uint32_t *stack = (const uint32_t *)ctx->Esp;
    char line[160];
    int i, j, n;
    brr_log("crash: exception 0x%08lX at 0x%08lX%s 0x%08lX", (unsigned long)rec->ExceptionCode,
            (unsigned long)ctx->Eip, rec->NumberParameters >= 2 && rec->ExceptionInformation[0] ? ", writing" : ", reading",
            rec->NumberParameters >= 2 ? (unsigned long)rec->ExceptionInformation[1] : 0ul);
    brr_log("crash: eax %08lX ebx %08lX ecx %08lX edx %08lX esi %08lX edi %08lX ebp %08lX esp %08lX",
            (unsigned long)ctx->Eax, (unsigned long)ctx->Ebx, (unsigned long)ctx->Ecx, (unsigned long)ctx->Edx,
            (unsigned long)ctx->Esi, (unsigned long)ctx->Edi, (unsigned long)ctx->Ebp, (unsigned long)ctx->Esp);
    if (!readable((uint32_t)stack, 128 * 4))
        return;
    for (i = 0; i < 128; i += 8) {
        n = sprintf(line, "crash: stack +%03X", i * 4);
        for (j = 0; j < 8; j++)
            n += sprintf(line + n, " %08lX", (unsigned long)stack[i + j]);
        brr_log("%s", line);
    }
    {   /* the 3D engine's object being drawn (object_draw: object_current 0x5430B8, its model at
         * +0x18, the model's table of (depth, offset) versions at +0x20), and its depth */
        const uint32_t *object = *(const uint32_t *const *)G_object_current;
        brr_log("crash: 3D object %08lX, model %s, depth %ld/512 squares (the version chosen by %ld)",
                (unsigned long)object, object && readable((uint32_t)object, 0x20) ? brr_model_name((const void *)object[6]) : "?",
                (long)(*(volatile int32_t *)(G_object_view_pos + 0x8) >> 16), (long)(brr_lod_depth >> 16));
        if (object && readable((uint32_t)object, 0x20)) {
            const uint32_t *model = (const uint32_t *)object[6];
            n = sprintf(line, "crash: object");
            for (j = 0; j < 8; j++)
                n += sprintf(line + n, " %08lX", (unsigned long)object[j]);
            brr_log("%s", line);
            if (model && readable((uint32_t)model, 0x60))
                for (i = 0; i < 24; i += 8) {
                    n = sprintf(line, "crash: model +%02X", i * 4);
                    for (j = 0; j < 8; j++)
                        n += sprintf(line + n, " %08lX", (unsigned long)model[i + j]);
                    brr_log("%s", line);
                }
        }
    }
}

/* ---- the safety net: skip any IN/OUT the patches missed (e.g. -TIMER's border
 * flashing), instead of the "privileged instruction" crash. IN from 0x3DA
 * alternates retrace bits so wait loops end. ---- */
static LONG CALLBACK io_handler(EXCEPTION_POINTERS *info)
{
    static uint32_t logged[32];
    static int logged_count, toggle, crash_reported;
    EXCEPTION_RECORD *rec = info->ExceptionRecord;
    CONTEXT *ctx = info->ContextRecord;
    if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && !crash_reported) {
        crash_reported = 1;
        report_crash(rec, ctx);
    }
    if (rec->ExceptionCode != EXCEPTION_PRIV_INSTRUCTION)
        return EXCEPTION_CONTINUE_SEARCH;
    const uint8_t *ip = (const uint8_t *)ctx->Eip;
    int length = 0, prefix = ip[0] == 0x66;
    uint8_t op = ip[prefix];
    switch (op) {
    case 0xEC: case 0xED:  /* IN AL/AX/EAX,DX */
        length = 1;
        if (op == 0xEC)
            ctx->Eax = (ctx->Eax & ~0xFFu) | (((ctx->Edx & 0xFFFF) == 0x3DA) ? ((toggle ^= 1) ? 0x09 : 0x00) : 0xFF);
        else
            ctx->Eax = prefix ? (ctx->Eax & ~0xFFFFu) : 0;
        break;
    case 0xEE: case 0xEF: length = 1; break;  /* OUT DX,AL/AX/EAX */
    case 0xE4: case 0xE5: length = 2; ctx->Eax &= ~0xFFu; break;  /* IN AL,imm8 */
    case 0xE6: case 0xE7: length = 2; break;  /* OUT imm8,AL */
    default: return EXCEPTION_CONTINUE_SEARCH;
    }
    uint32_t at = (uint32_t)ctx->Eip;
    int seen = 0;
    for (int i = 0; i < logged_count; i++)
        seen |= logged[i] == at;
    if (!seen && logged_count < 32) {
        logged[logged_count++] = at;
        brr_log("safety net: skipped %s at 0x%06lX (port 0x%04lX)", (op == 0xEC || op == 0xED || op == 0xE4 || op == 0xE5) ? "IN" : "OUT",
                (unsigned long)at, (unsigned long)(ctx->Edx & 0xFFFF));
    }
    ctx->Eip += (DWORD)(length + prefix);
    return EXCEPTION_CONTINUE_EXECUTION;
}

static void patch_all(void)
{
    char expected[3 * 64], found[3 * 64];
    uint8_t bytes[64];
    int bad = 0;
    size_t count = sizeof SITES / sizeof SITES[0];
    if (!exe_matches()) {
        if (!cfg.debug_ignore_exe_checksum) {
            brr_log("result: no patches applied; only the game's timer (as its own TIMER.DLL)");
            return;
        }
        brr_log("debug: ignore_exe_checksum=1, so checking the patch sites anyway");
    }
    brr_reciprocals_fill();
    for (size_t i = 0; i < count; i++) {
        const struct site_info *s = &SITES[i];
        if (!readable(s->address, s->length)) {
            brr_log("check: site %s at 0x%06lX is not readable", s->name, (unsigned long)s->address);
            bad++;
            continue;
        }
        if (memcmp((const void *)s->address, s->original, s->length) != 0) {
            bytes_hex(s->original, s->length, expected);
            bytes_hex((const uint8_t *)s->address, s->length, found);
            brr_log("check: site %s at 0x%06lX differs from v2.25: %s, not %s", s->name, (unsigned long)s->address,
                    found, expected);
            bad++;
        }
        if (s->length > sizeof bytes || !site_bytes(i, bytes)) {
            brr_log("check: site %s: a value out of its range (data/dropin-patches.json)", s->name);
            bad++;
        }
        if (brr_fix_on(s->fix) < 0) {
            brr_log("check: site %s: its group %s has no rule in features.c", s->name, brr_fix_names[s->fix]);
            bad++;
        }
    }
    bad += ranges_match("check", 0);
    if (cfg.music)
        bad += brr_music_check();
    if (bad) {
        brr_log("result: %d check(s) failed; no patches applied; only the game's timer (as its own TIMER.DLL)", bad);
        return;
    }
    brr_renderer_active = brr_renderer_decide(brr_is_cnc_ddraw(brr_ddraw_module()));
    if (!brr_renderer_active) {
        /* The original renderer is the 1996 game's picture (the director's renderer split,
         * 2026-11-15): its window at the game's own size and shape, and its own draw distance */
        cfg.max_draw_distance = 0;
        cfg.window_scale = 1;
        cfg.window_aspect43 = 0;
        cfg.render_max = 0;
        cfg.sound_channels = 8;  /* the game's own 8 (the director, 2026-11-24) */
        brr_log("render: the original renderer draws as in 1996: a window at the game's own size, "
                "the game's draw distance sliders, the game's 8 sound channels");
    }
    brr_modern_window = brr_renderer_active && cfg.display_mode == DISPLAY_WINDOWED;
    cfg.window_aspect43 = 0;  /* the 4:3 shape is cnc-ddraw's scaling preset's now (Modern), or square (Original) */
    brr_full_colour = brr_renderer_active;  /* the Modern renderer is always full colour (the director, 2026-11-27) */
    brr_sky_active = brr_full_colour && cfg.smooth_sky;
    brr_shade_active = brr_full_colour && cfg.smooth_shading;
    brr_shade_setup();  /* may turn it off (memory) */
    brr_hud_setup();
    brr_light_setup();  /* before the fog's: the ground's fill light */
    brr_fog_setup();
    if (brr_renderer_active)
        brr_log("render: full colour (32-bit pictures from the game's palette)%s%s",
                brr_sky_active ? "; the sky as a smooth gradient" : "",
                brr_shade_active ? "; lit polygons shaded smoothly" : "");
    brr_data_prepare();  /* the Data tab's copies, before the sites that use them are decided */
    prepare_targets();
    int applied = 0, sound_sites = 0;
    for (size_t i = 0; i < count; i++) {
        const struct site_info *s = &SITES[i];
        if (brr_fix_on(s->fix) != 1)
            continue;
        site_bytes(i, bytes);
        write_code(s->address, bytes, s->length);
        applied++;
        if (s->fix == FIX_sound_channels) {
            sound_sites++;
            continue;  /* one line for all of them, below */
        }
        brr_log("patched %s at 0x%06lX (%s, %lu bytes)", s->name, (unsigned long)s->address,
                brr_fix_names[s->fix], (unsigned long)s->length);
    }
    if (sound_sites)
        brr_log("patched %d sites of the sound channel layer (sound_channels): %d channels, %d requests, "
                "every vehicle's engine", sound_sites, cfg.sound_channels, cfg.sound_channels);
    else if (cfg.sound_channels == 8)
        brr_log("sound: the game's own 8 channels%s",
                brr_renderer_active ? "" : " (always, with the original renderer)");
    if (cfg.fix_mode_switch && brr_fix_on(FIX_mode_switch) != 1)
        brr_log("display: the game's switch between a window and full screen (Tab, the Modes menu's Full screen) "
                "kept, as with Windows' own DirectDraw it works; a game started full screen stays full screen, "
                "as in 1996");
    if (cfg.fix_vga) {
        /* Windows XP onwards, so looked up at run time: on Windows 95/98/ME the game's
         * port reads work natively, and the safety net isn't needed */
        typedef PVOID (WINAPI *add_handler_fn)(ULONG, LONG (CALLBACK *)(EXCEPTION_POINTERS *));
        add_handler_fn add_handler = (add_handler_fn)GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                                    "AddVectoredExceptionHandler");
        if (add_handler)
            add_handler(1, io_handler);
        else
            brr_log("port safety net: not available on this Windows (not needed on Windows 95/98/ME)");
    }
    brr_patched = 1;
    brr_music_start();
    brr_controller_start();
    int changed = ranges_match("after patching", 1);
    brr_log("result: %d of %u sites patched; %u protected game functions (%s) %s",
            applied, (unsigned)count, (unsigned)(sizeof PROTECTED / sizeof PROTECTED[0] - ranges_left_out),
            ranges_left_out ? "everything else the race tick calls, the ones left out above aside"
                            : "vehicle_physics, bounce_pitch, bounce_roll and everything else the race tick calls",
            changed ? "CHANGED (this is a bug)" : "unchanged (SHA-256 identical before and after)");
}

/* [debug] patch_dump=1 (patch-matrix): BRRFIX-PATCHES.TXT beside the DLL, every site's bytes as
 * they are after patching (patched or not), the state patching leaves, and the DLL's own place
 * in memory, so two builds can be compared once our own addresses are named from their maps. */
static void dump_patches(void)
{
    static const struct { const char *name; const void *at; unsigned size; } globals[] = {
        {"brr_patched", &brr_patched, 4}, {"brr_renderer_active", &brr_renderer_active, 4},
        {"brr_full_colour", &brr_full_colour, 4}, {"brr_sky_active", &brr_sky_active, 4},
        {"brr_shade_active", &brr_shade_active, 4}, {"brr_hud_active", &brr_hud_active, 4},
        {"brr_modern_window", &brr_modern_window, 4}, {"brr_widescreen", &brr_widescreen, 4},
        {"brr_view_max_w", &brr_view_max_w, 4}, {"brr_view_max_h", &brr_view_max_h, 4},
        {"brr_draw_vision", &brr_draw_vision, 4}, {"brr_draw_texture", &brr_draw_texture, 4},
        {"brr_far_distance", &brr_far_distance, 4}, {"brr_object_vision", &brr_object_vision, 4},
        {"brr_record_limit", &brr_record_limit, 4}, {"language_code", language_code, 4},
        {"cfg", &cfg, sizeof cfg}};
    char path[MAX_PATH];
    MEMORY_BASIC_INFORMATION info;
    const IMAGE_NT_HEADERS *nt;
    size_t i;
    unsigned k;
    FILE *out;
    brr_path_beside_dll(path, sizeof path, "BRRFIX-PATCHES.TXT");
    out = fopen(path, "w");
    if (!out)
        return;
    VirtualQuery((const void *)dump_patches, &info, sizeof info);
    nt = (const IMAGE_NT_HEADERS *)((const uint8_t *)info.AllocationBase
                                    + ((const IMAGE_DOS_HEADER *)info.AllocationBase)->e_lfanew);
    fprintf(out, "dll %08lX %08lX\n", (unsigned long)info.AllocationBase,
            (unsigned long)nt->OptionalHeader.SizeOfImage);
    for (i = 0; i < sizeof SITES / sizeof SITES[0]; i++) {
        const uint8_t *p = (const uint8_t *)SITES[i].address;
        fprintf(out, "site %06lX %lu ", (unsigned long)SITES[i].address, (unsigned long)SITES[i].length);
        for (k = 0; k < SITES[i].length; k++)
            fprintf(out, "%02X", p[k]);
        fputc('\n', out);
    }
    for (i = 0; i < sizeof globals / sizeof globals[0]; i++) {
        const uint8_t *p = (const uint8_t *)globals[i].at;
        fprintf(out, "global %s ", globals[i].name);
        for (k = 0; k < globals[i].size; k++)
            fprintf(out, "%02X", p[k]);
        fputc('\n', out);
    }
    fclose(out);
}

void brr_patch_all(void)
{
    patch_all();
    if (cfg.debug_patch_dump)
        dump_patches();
}
