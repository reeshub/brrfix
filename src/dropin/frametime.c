/* Measuring frames, and pacing the present (docs/OPTIMISATION.md, F1 and C1).
 *
 * A frame here runs from one picture handed over to the next. Its time is split into parts:
 * the pacing's wait (clock.c, or the present's wait below), the game's ticks and its drawing
 * up to the present (hooks.c, races only), our composing (render.c: the palette to full
 * colour, the sky, the shading, the HUD's layers) and the handing over (the rest of the
 * present: cnc-ddraw's Lock, Unlock and Flip, or the game's own copy and Flip); "other" is
 * what's left of the interval (the menus' ticks and drawing, the game's work after the present).
 *
 * - [display] frame_display (the Modern renderer): the frame rate, or the frame rate and a
 *   graph of the last 64 frames, drawn into the final picture's bottom right corner (render.c
 *   calls brr_frame_display_draw after the HUD).
 * - The clock log (every 10 s, with clock.c's report): the presents' intervals against the
 *   display's refresh, and the race frames' split, the race draw's own part split further by
 *   marks at hooks that already exist: render_view's entry and exit (site render_view_entry),
 *   the sky (sky_draw_call), the landscape walk and the far passes (landscape_walk_call,
 *   distance.c) and the HUD (hud_draw_call). The display list is sorted as its nodes are added
 *   (an insertion sort: renderer/objects.md), so the sort's cost lies in the gathering and the
 *   walks; "painting the list" is display_list_draw (transforming, lighting and filling) with
 *   the cockpit.
 * - The refresh: GetDeviceCaps' VREFRESH (a whole number), DwmGetCompositionTimingInfo's rate
 *   (Windows Vista onwards) and, with the Modern renderer, the display's vertical blanks timed
 *   by a thread waiting in D3DKMTWaitForVerticalBlankEvent (the call cnc-ddraw's own limiter
 *   uses). All looked up at run time, so PATCH.DLL still loads on Windows 95.
 * - [clock] pace=present (C1; the Modern renderer, with a frame limit): the game's clock and
 *   the interpolation are given the moment the picture will be handed over (the deadline)
 *   instead of the frame's start; the frame ticks and draws, then the present waits for the
 *   deadline. The deadlines are a steady grid, at the frame limit, or with frame_limit=auto at
 *   the measured refresh, a little before each vertical blank. cnc-ddraw's Flip doesn't wait
 *   for the display, so the presents themselves can't measure it. */
#include "brrfix.h"
#include <math.h>
#include <string.h>

#define HISTORY 64              /* frames in the graph */
#define FPS_WINDOW_MS 500       /* the frame rate shown is over this long */
#define VBLANKS 256             /* vertical blanks kept */
#define VBLANK_MARGIN_US 2000   /* deadlines this far before a vertical blank */

int brr_measuring;
int64_t brr_draw_began;         /* hooks.c: the race draw's start (brr_qpc), 0 when consumed */
int64_t brr_paced_waited;       /* every wait for a deadline in a present, in total */

static int64_t freq;
static int64_t parts[FT_PARTS];              /* this frame so far, QPC counts */
static int64_t present_began, compose_before, present_wait;
static int64_t present_ended, after_now;  /* from the present's end to the next frame's start (for the log) */
static int64_t handover_at, last_handover, frame_interval;
static int handed;

/* the graph's frames: microseconds per part, and the interval */
static struct { uint16_t part[FT_PARTS]; uint32_t interval; } history[HISTORY];
static int history_next, history_count;
static int64_t fps_since;
static uint32_t fps_frames, fps_shown_milli, interval_shown_us;

/* race frames' split, for the log: render_view's marks */
static int64_t view_now[MARKS], mark_at;
static int mark_last, views_now;
static int64_t race_parts[FT_PARTS], race_views[MARKS], race_interval, race_after;
static int64_t compose_now[5], race_compose[5];  /* full colour's composing: preparing, the sky, the pixels, the HUD, this display */
static uint32_t race_frames;
static const char *const mark_names[MARKS] = {
    "", "camera", "sky", "scenery and vehicles gathered", "ground walk", "far passes", "painting the list",
    "HUD", "rest of the view"};

/* presents */
static uint32_t pr_count, pr_bins[4], pr_late;
static int64_t pr_sum, pr_sq, pr_min, pr_max, pr_late_sum, pr_wait_sum;  /* microseconds */
static uint32_t pr_waits;
static int64_t frame_moment, lag_sum, lag_sq;  /* the moment the frame shows; lag: from it to the handover (us) */
static uint32_t lag_count;
static int moment_paced;

/* [clock] pace=auto: present while the frames' own work fits the frame, start while it doesn't.
 * Each window of AUTO_WINDOW frames counts the tight ones (work over AUTO_TIGHT_PERCENT of the
 * period, waits excluded): present gives way after more than a tenth, start returns to present
 * after a whole window without one, so the choice doesn't flicker. */
#define AUTO_WINDOW 60
#define AUTO_TIGHT_PERCENT 90
static int pace_auto, auto_present;
static uint32_t auto_frames, auto_tight, auto_switches, auto_present_frames, auto_all_frames;

/* the refresh */
static uint32_t limit_hz, whole_hz;
static int pace_on, pending;
static int64_t deadline16;   /* brr_qpc() << 16 */
static uint32_t slots_skipped;
static int64_t dwm_period;   /* QPC counts, 0 if none */

static CRITICAL_SECTION vb_lock;
static HANDLE vb_thread;
static volatile LONG vb_running;
static int64_t vb_times[VBLANKS];     /* brr_qpc() of each blank */
static uint32_t vb_count;
static int vb_valid, vb_logged;
static int64_t vb_period16, vb_ref16;  /* the fit: blanks at ref + n x period (brr_qpc() << 16) */
static int64_t vb_spread_us;

static int64_t us(int64_t counts) { return counts * 1000000 / freq; }

/* ---- the frame's parts ---- */

void brr_frames_add(int part, int64_t counts)
{
    if (part >= 0 && part < FT_PARTS && counts > 0)
        parts[part] += counts;
}

void __cdecl brr_mark(int mark)
{
    int64_t now;
    if (!brr_measuring)
        return;
    now = brr_qpc();
    if (mark_last)
        view_now[mark_last] += now - mark_at;
    if (mark == MARK_VIEW) {
        views_now++;
        if (cfg.debug_count_pixels)
            brr_count_pixels_view((int)*(volatile int16_t *)G_view_record
                                  * (int)*(volatile int16_t *)(G_view_record + GF_view_height));
    }
    mark_last = mark;
    mark_at = now;
}

/* clock.c: the moment the frame is worked out for (brr_qpc() units): its start, or its deadline */
void brr_frames_moment(int64_t moment, int pace_present)
{
    if (pace_present != moment_paced) {  /* [debug] pace_ab switched: start the deadlines again */
        moment_paced = pace_present;
        pace_on = pace_present && limit_hz > 0;
        if (!pace_present) {
            pending = 0;
            deadline16 = 0;
        }
    }
    frame_moment = moment;
}

/* render.c: full colour's composing, split */
void brr_frames_compose_split(int64_t preparing, int64_t sky, int64_t pixels, int64_t hud, int64_t display)
{
    compose_now[0] += preparing;
    compose_now[1] += sky;
    compose_now[2] += pixels;
    compose_now[3] += hud;
    compose_now[4] += display;
}

/* At each frame's start (clock.c): the time since the last present's end */
void brr_frames_frame_start(void)
{
    int64_t now = brr_qpc();
    if (present_ended)
        after_now += now - present_ended;
    present_ended = 0;
}

void brr_frames_present_begin(void)
{
    present_began = brr_qpc();
    compose_before = parts[FT_COMPOSE];
    present_wait = 0;
    handed = 0;
    if (brr_draw_began && present_began > brr_draw_began)
        parts[FT_DRAW] += present_began - brr_draw_began;
    brr_draw_began = 0;
}

static void wait_deadline(void)
{
    int64_t now = brr_qpc(), deadline = deadline16 >> 16, late;
    pending = 0;
    late = now - deadline;
    if (late > 0) {
        if (late * 2000 > freq) {  /* half a millisecond or more */
            pr_late++;
            pr_late_sum += us(late);
        }
        return;
    }
    brr_clock_wait_until(deadline);
    present_wait = brr_qpc() - now;
    brr_paced_waited += present_wait;
    parts[FT_WAIT] += present_wait;
    pr_wait_sum += us(present_wait);
    pr_waits++;
}

/* Just before the picture is handed over: the wait for the deadline, then the time noted */
void brr_frames_handover(void)
{
    int64_t interval;
    if (handed)
        return;
    handed = 1;
    if (pending)
        wait_deadline();
    handover_at = brr_qpc();
    if (frame_moment) {
        int64_t lag = us(handover_at - frame_moment);
        lag_sum += lag;
        lag_sq += lag * lag;
        lag_count++;
        frame_moment = 0;
    }
    interval = last_handover ? handover_at - last_handover : 0;
    last_handover = handover_at;
    frame_interval = interval;
    if (interval > 0) {
        int64_t i = us(interval), period = whole_hz ? 1000000 / whole_hz : 0;
        if (vb_valid)
            period = us(vb_period16 >> 16);
        pr_count++;
        pr_sum += i;
        pr_sq += i * i;
        if (!pr_min || i < pr_min) pr_min = i;
        if (i > pr_max) pr_max = i;
        if (period > 0)
            pr_bins[i * 2 < period ? 0 : i * 2 < period * 3 ? 1 : i * 2 < period * 5 ? 2 : 3]++;
    }
    fps_frames++;
    if (!fps_since)
        fps_since = handover_at;
    else if (handover_at - fps_since >= freq * FPS_WINDOW_MS / 1000) {
        int64_t span = handover_at - fps_since;
        fps_shown_milli = (uint32_t)((int64_t)fps_frames * freq * 1000 / span);
        interval_shown_us = (uint32_t)(us(span) / fps_frames);
        fps_since = handover_at;
        fps_frames = 0;
    }
}

/* the period the frames are paced to, QPC counts (0 without a limit) */
static int64_t pace_period(void)
{
    if (cfg.frame_limit == FRAME_LIMIT_AUTO && vb_valid)
        return vb_period16 >> 16;
    if (cfg.frame_limit == FRAME_LIMIT_AUTO && dwm_period)
        return dwm_period;
    return limit_hz ? freq / limit_hz : 0;
}

/* pace=auto: this frame's work against the period (see AUTO_WINDOW) */
static void auto_frame(void)
{
    int64_t period = pace_period(), work = frame_interval - parts[FT_WAIT];
    int want = auto_present;
    if (!pace_auto || period <= 0)
        return;
    auto_all_frames++;
    if (auto_present)
        auto_present_frames++;
    if (work * 100 > period * AUTO_TIGHT_PERCENT)
        auto_tight++;
    if (++auto_frames < AUTO_WINDOW)
        return;
    if (auto_present && auto_tight * 10 > AUTO_WINDOW)
        want = 0;
    else if (!auto_present && !auto_tight)
        want = 1;
    if (want != auto_present) {
        auto_present = want;
        if (auto_switches++ < 20)
            brr_log("pace=auto: %s (%lu of the last %d frames tight)", want ? "the frames keep up: pace=present"
                    : "the frames don't keep up: pace=start", (unsigned long)auto_tight, AUTO_WINDOW);
    }
    auto_frames = auto_tight = 0;
}

/* clock.c, each frame with pace=auto: 1 for present pacing, 0 for start */
int brr_frames_auto_present(void) { return auto_present; }

/* Called as the present returns: the frame is closed */
void brr_frames_present_end(void)
{
    int64_t now = brr_qpc(), handover;
    int i;
    if (!handed)
        brr_frames_handover();
    handover = now - present_began - (parts[FT_COMPOSE] - compose_before) - present_wait;
    if (handover > 0)
        parts[FT_HANDOVER] += handover;
    if (frame_interval > 0)
        auto_frame();
    if (frame_interval > 0) {
        for (i = 0; i < FT_PARTS; i++) {
            int64_t v = us(parts[i]);
            history[history_next].part[i] = (uint16_t)(v > 65535 ? 65535 : v);
        }
        history[history_next].interval = (uint32_t)us(frame_interval);
        history_next = (history_next + 1) % HISTORY;
        if (history_count < HISTORY)
            history_count++;
        if (views_now) {
            race_frames++;
            race_interval += frame_interval;
            race_after += after_now;
            for (i = 0; i < 5; i++)
                race_compose[i] += compose_now[i];
            for (i = 0; i < FT_PARTS; i++)
                race_parts[i] += parts[i];
            for (i = 0; i < MARKS; i++)
                race_views[i] += view_now[i];
        }
    }
    for (i = 0; i < FT_PARTS; i++)
        parts[i] = 0;
    for (i = 0; i < MARKS; i++)
        view_now[i] = 0;
    views_now = 0;
    after_now = 0;
    for (i = 0; i < 5; i++)
        compose_now[i] = 0;
    present_ended = brr_qpc();
}

/* ---- the refresh ---- */

typedef LONG (WINAPI *kmt_fn)(void *);
static kmt_fn kmt_open, kmt_wait, kmt_close;
static struct { HDC dc; UINT adapter; LUID luid; UINT source; } kmt_adapter;  /* D3DKMT_OPENADAPTERFROMHDC */

/* The fit, from the blanks kept: the median interval, then the period over the whole span
 * (counting the blanks a late wake-up missed), then the reference: the mean of each blank's
 * difference from the grid. In the blank thread, after each blank. */
static void vblank_fit(void)
{
    int64_t gaps[32], first, last, span, period16, ref16, err16 = 0, sq = 0;
    uint32_t n = vb_count < VBLANKS ? vb_count : VBLANKS, i, k;
    int64_t median, steps;
    if (n < 64)
        return;
    for (i = 0; i < 32; i++) {  /* the last 32 intervals, sorted */
        int64_t g = vb_times[(vb_count - 1 - i) % VBLANKS] - vb_times[(vb_count - 2 - i) % VBLANKS];
        for (k = i; k > 0 && gaps[k - 1] > g; k--)
            gaps[k] = gaps[k - 1];
        gaps[k] = g;
    }
    median = gaps[16];
    if (median * 500 < freq || median * 20 > freq) {  /* outside 2-50 ms */
        if (vb_valid || vb_count == 64)
            brr_log("refresh: the vertical blanks come %ld us apart: not a display's; not used", (long)us(median));
        vb_valid = 0;
        return;
    }
    first = vb_times[(vb_count - n) % VBLANKS];
    last = vb_times[(vb_count - 1) % VBLANKS];
    span = last - first;
    steps = (span + median / 2) / median;
    if (steps <= 0)
        return;
    period16 = (span << 16) / steps;
    ref16 = last << 16;
    for (i = 0, k = vb_count - n; i < n; i++, k++) {
        int64_t d16 = (vb_times[k % VBLANKS] << 16) - ref16;
        int64_t m = (d16 >= 0 ? d16 + period16 / 2 : d16 - period16 / 2) / period16;
        int64_t e = d16 - m * period16;
        err16 += e;
        sq += us(e >> 16) * us(e >> 16);
    }
    ref16 += err16 / (int64_t)n;
    EnterCriticalSection(&vb_lock);
    vb_period16 = period16;
    vb_ref16 = ref16;
    vb_spread_us = (int64_t)sqrt((double)sq / n);
    if (whole_hz > 1) {  /* the measured rate within 10% of what Windows says */
        int64_t hz_milli = (freq << 16) * 1000 / period16;
        vb_valid = hz_milli * 10 > (int64_t)whole_hz * 9000 && hz_milli * 10 < (int64_t)whole_hz * 11000;
    } else
        vb_valid = 1;
    LeaveCriticalSection(&vb_lock);
}

static DWORD WINAPI vblank_thread(LPVOID unused)
{
    struct { UINT adapter, device, source; } wait;  /* D3DKMT_WAITFORVERTICALBLANKEVENT */
    uint32_t failures = 0, quick = 0;
    (void)unused;
    wait.adapter = kmt_adapter.adapter;
    wait.device = 0;
    wait.source = kmt_adapter.source;
    while (vb_running) {
        LONG status = kmt_wait(&wait);
        int64_t now = brr_qpc();
        if (status != 0) {
            if (++failures == 10) {
                brr_log("refresh: D3DKMTWaitForVerticalBlankEvent failed (0x%08lX); no blanks measured",
                        (unsigned long)status);
                break;
            }
            Sleep(10);
            continue;
        }
        if (vb_count && (now - vb_times[(vb_count - 1) % VBLANKS]) * 1000 < freq) {
            if (++quick == 120) {
                brr_log("refresh: D3DKMTWaitForVerticalBlankEvent returns at once here; no blanks measured");
                break;
            }
        } else
            quick = 0;
        vb_times[vb_count % VBLANKS] = now;
        vb_count++;
        vblank_fit();
    }
    if (kmt_close)
        kmt_close(&kmt_adapter.adapter);
    vb_valid = 0;
    return 0;
}

/* gdi32's D3DKMT functions (Windows Vista onwards; Wine's gdi32 has no
 * D3DKMTWaitForVerticalBlankEvent, so there the blanks aren't timed, as by cnc-ddraw's limiter) */
static void vblank_start(void)
{
    HMODULE gdi = GetModuleHandleA("gdi32.dll");
    DWORD id;
    LONG status;
    if (gdi) {
        kmt_open = (kmt_fn)GetProcAddress(gdi, "D3DKMTOpenAdapterFromHdc");
        kmt_wait = (kmt_fn)GetProcAddress(gdi, "D3DKMTWaitForVerticalBlankEvent");
        kmt_close = (kmt_fn)GetProcAddress(gdi, "D3DKMTCloseAdapter");
    }
    if (!kmt_open || !kmt_wait) {
        brr_log("refresh: no D3DKMTWaitForVerticalBlankEvent here (Windows Vista onwards; not in Wine's gdi32); "
                "the blanks aren't timed");
        return;
    }
    memset(&kmt_adapter, 0, sizeof kmt_adapter);
    kmt_adapter.dc = GetDC(NULL);
    status = kmt_adapter.dc ? kmt_open(&kmt_adapter) : -1;
    if (kmt_adapter.dc)
        ReleaseDC(NULL, kmt_adapter.dc);
    if (status != 0) {
        /* by the display's name instead (D3DKMT_OPENADAPTERFROMGDIDISPLAYNAME; Windows 7 onwards, Wine) */
        kmt_fn by_name = gdi ? (kmt_fn)GetProcAddress(gdi, "D3DKMTOpenAdapterFromGdiDisplayName") : NULL;
        struct { WCHAR name[32]; UINT adapter; LUID luid; UINT source; } named;
        LONG named_status = -1;
        memset(&named, 0, sizeof named);
        {
            static const char display[] = "\\\\.\\DISPLAY1";
            int i;
            for (i = 0; display[i]; i++)
                named.name[i] = (WCHAR)display[i];
        }
        if (by_name)
            named_status = by_name(&named);
        if (named_status != 0) {
            brr_log("refresh: the display's adapter couldn't be opened (by its DC 0x%08lX, by its name 0x%08lX); the "
                    "blanks aren't measured", (unsigned long)status, (unsigned long)named_status);
            return;
        }
        kmt_adapter.adapter = named.adapter;
        kmt_adapter.source = named.source;
    }
    brr_log("refresh: timing the vertical blanks (D3DKMTWaitForVerticalBlankEvent)");
    vb_running = 1;
    vb_thread = CreateThread(NULL, 0, vblank_thread, NULL, 0, &id);
    if (vb_thread)
        SetThreadPriority(vb_thread, THREAD_PRIORITY_HIGHEST);
}

/* DwmGetCompositionTimingInfo's DWM_TIMING_INFO (dwmapi.h, packed), up to the fields we read */
#pragma pack(push, 1)
struct dwm_timing {
    UINT32 size;
    UINT32 refresh_num, refresh_den;
    int64_t refresh_period;   /* QPC counts */
    UINT32 compose_num, compose_den;
    int64_t vblank;
    uint8_t rest[292 - 36];
};
#pragma pack(pop)

static void dwm_rate(void)
{
    typedef HRESULT (WINAPI *timing_fn)(HWND, struct dwm_timing *);
    HMODULE dwm = LoadLibraryA("dwmapi.dll");
    timing_fn timing = dwm ? (timing_fn)GetProcAddress(dwm, "DwmGetCompositionTimingInfo") : NULL;
    struct dwm_timing t;
    HRESULT result;
    if (!timing) {
        brr_log("refresh: no DwmGetCompositionTimingInfo here (Windows Vista onwards)");
        return;
    }
    memset(&t, 0, sizeof t);
    t.size = sizeof t;
    result = timing(NULL, &t);
    if (result != 0) {
        brr_log("refresh: DwmGetCompositionTimingInfo failed (0x%08lX; composition off?)", (unsigned long)result);
        return;
    }
    if (t.refresh_den && t.refresh_num) {
        int64_t milli = (int64_t)t.refresh_num * 1000 / t.refresh_den;
        brr_log("refresh: the desktop compositor's rate %lu/%lu (%ld.%03ld Hz), its period %ld us",
                (unsigned long)t.refresh_num, (unsigned long)t.refresh_den, (long)(milli / 1000), (long)(milli % 1000),
                (long)us(t.refresh_period));
    }
    if (t.refresh_period > freq / 1000 && t.refresh_period < freq / 10)
        dwm_period = t.refresh_period;
}

/* The ddraw.ini beside PATCH.DLL: cnc-ddraw's own vsync, for the log */
static void log_cnc_vsync(void)
{
    char path[MAX_PATH], value[16];
    brr_path_beside_dll(path, sizeof path, "ddraw.ini");
    GetPrivateProfileStringA("ddraw", "vsync", "?", value, sizeof value, path);
    brr_log("refresh: cnc-ddraw's vsync=%s (ddraw.ini); its Flip doesn't wait for the display, so the presents "
            "can't measure the refresh", value);
}

/* At the first frame (clock.c, choose_pacing): the frame limit, the display's whole-number rate,
 * and whether we pace the presents (pace=present with the Modern renderer and a limit). */
void brr_frames_pacing(uint32_t frame_limit_hz, uint32_t vrefresh_hz, int pace_present)
{
    freq = brr_qpc_freq();
    limit_hz = frame_limit_hz;
    whole_hz = vrefresh_hz;
    pace_auto = pace_present == 2 && frame_limit_hz > 0;
    pace_on = pace_present == 1 && frame_limit_hz > 0;
    InitializeCriticalSection(&vb_lock);
    if (!brr_renderer_active)
        return;
    brr_log("refresh: GetDeviceCaps VREFRESH %lu Hz", (unsigned long)vrefresh_hz);
    dwm_rate();
    if (brr_cnc_ddraw)
        log_cnc_vsync();
    vblank_start();
    if (pace_present == 2)
        brr_log("pacing: [clock] pace=auto: frames worked out for their start, or for the moment they're handed "
                "over while they keep up with the %s", frame_limit_hz ? "frame limit" : "(missing) frame limit: as at the start");
    else if (pace_present)
        brr_log("pacing: [clock] pace=present: each frame is worked out for the moment it's handed over, "
                "%s", pace_on ? (cfg.frame_limit == FRAME_LIMIT_AUTO
                                 ? "at the display's measured refresh where it can be measured, else its whole-number rate"
                                 : "at the frame limit")
                              : "but the frame rate isn't limited, so there's no moment to wait for: as at the frame's start");
}

static int vblank_locked(int64_t *period16, int64_t *ref16)
{
    int ok;
    if (!vb_running)
        return 0;
    EnterCriticalSection(&vb_lock);
    ok = vb_valid;
    *period16 = vb_period16;
    *ref16 = vb_ref16;
    LeaveCriticalSection(&vb_lock);
    if (ok && !vb_logged) {
        int64_t hz_milli = (freq << 16) * 1000 / *period16;
        vb_logged = 1;
        brr_log("refresh: measured from %lu vertical blanks: %ld.%03ld Hz (%ld us apart, spread %ld us)%s",
                (unsigned long)vb_count, (long)(hz_milli / 1000), (long)(hz_milli % 1000), (long)us(*period16 >> 16),
                (long)vb_spread_us, pace_on && cfg.frame_limit == FRAME_LIMIT_AUTO ? "; the presents follow it" : "");
    }
    return ok;
}

/* The moment this frame's picture is to be handed over (brr_qpc() units), from the frame's
 * start, now (clock.c, pace=present). The last frame's deadline, if no present took it, is
 * waited for first, so the clock never runs more than a frame ahead. */
int64_t brr_frames_deadline(int64_t now)
{
    int64_t now16, period16, ref16;
    int locked = 0;
    if (pending) {
        int64_t before = brr_qpc();
        brr_clock_wait_until(deadline16 >> 16);
        parts[FT_WAIT] += brr_qpc() - before;
        pending = 0;
        now = brr_qpc();
    }
    now16 = now << 16;
    if (cfg.frame_limit == FRAME_LIMIT_AUTO && vblank_locked(&period16, &ref16))
        locked = 1;
    else if (cfg.frame_limit == FRAME_LIMIT_AUTO && dwm_period)
        period16 = dwm_period << 16;
    else
        period16 = (freq << 16) / limit_hz;
    if (!deadline16 || now16 - deadline16 > 8 * period16)
        deadline16 = now16 + period16;  /* the first frame, or after a long one: start again */
    else
        deadline16 += period16;
    if (locked) {  /* onto the grid of blanks, a margin before one */
        int64_t target16 = deadline16 + ((int64_t)VBLANK_MARGIN_US * freq / 1000000 << 16) - ref16;
        int64_t m = (target16 >= 0 ? target16 + period16 / 2 : target16 - period16 / 2) / period16;
        deadline16 -= target16 - m * period16;
    }
    if (deadline16 <= now16) {  /* the frame starts after its deadline */
        slots_skipped++;
        if (locked)  /* the next blank's (as vsync would show it) */
            while (deadline16 <= now16)
                deadline16 += period16;
        else  /* no blanks to keep in step with: a frame from now, as pace=start does */
            deadline16 = now16 + period16;
    }
    pending = 1;
    return deadline16 >> 16;
}

/* ---- the log ---- */

static void log_ms(char *text, int *n, const char *name, int64_t counts, uint32_t frames)
{
    int64_t t = us(counts) / (int64_t)frames;
    *n += wsprintfA(text + *n, "%s%s %s%ld.%02ld", *n ? ", " : "", name, t < 0 ? "-" : "", (long)((t < 0 ? -t : t) / 1000),
                    (long)((t < 0 ? -t : t) % 1000 / 10));
}

void brr_frames_report(int final)
{
    static const char *const part_names[FT_PARTS] = {"waiting", "ticks", "drawing", "composing", "handing over"};
    char text[900];
    int n = 0, i;
    (void)final;
    if (!freq)
        return;
    if (pr_count) {
        int64_t mean = pr_sum / pr_count, var = pr_sq / pr_count - mean * mean;
        int64_t sd = var > 0 ? (int64_t)sqrt((double)var) : 0;
        int64_t period = vb_valid ? us(vb_period16 >> 16) : whole_hz ? 1000000 / whole_hz : 0;
        brr_log("presents: %lu, %ld.%03ld ms apart on average (sd %ld.%03ld, min %ld.%03ld, max %ld.%03ld); against "
                "the refresh (%ld us, %s): under half a refresh %lu, about one %lu, about two %lu, more %lu",
                (unsigned long)pr_count, (long)(mean / 1000), (long)(mean % 1000), (long)(sd / 1000), (long)(sd % 1000),
                (long)(pr_min / 1000), (long)(pr_min % 1000), (long)(pr_max / 1000), (long)(pr_max % 1000),
                (long)period, vb_valid ? "measured" : "VREFRESH", (unsigned long)pr_bins[0], (unsigned long)pr_bins[1],
                (unsigned long)pr_bins[2], (unsigned long)pr_bins[3]);
        if (lag_count) {
            int64_t mean = lag_sum / lag_count, v = lag_sq / lag_count - mean * mean;
            brr_log("presents: from the moment each frame shows to its handover (pace=%s): %ld.%03ld ms on average, "
                    "sd %ld.%03ld ms", moment_paced ? "present" : "start", (long)(mean / 1000), (long)(mean % 1000),
                    (long)((v > 0 ? (int64_t)sqrt((double)v) : 0) / 1000), (long)((v > 0 ? (int64_t)sqrt((double)v) : 0) % 1000));
        }
        if (pace_on)
            brr_log("pace=present: waited for the deadline %lu times (%ld us on average); %lu late by half a ms or "
                    "more (%ld us on average); %lu frames started after their deadline (given the next blank's, or "
                    "one a frame on)",
                    (unsigned long)pr_waits, (long)(pr_waits ? pr_wait_sum / pr_waits : 0), (unsigned long)pr_late,
                    (long)(pr_late ? pr_late_sum / pr_late : 0), (unsigned long)slots_skipped);
    }
    if (pace_auto && auto_all_frames) {
        brr_log("pace=auto: pace=present for %lu of %lu frames; %lu switches so far", (unsigned long)auto_present_frames,
                (unsigned long)auto_all_frames, (unsigned long)auto_switches);
        auto_present_frames = auto_all_frames = 0;
    }
    if (vb_valid)
        brr_log("refresh: %ld us apart, from %lu vertical blanks (spread %ld us)", (long)us(vb_period16 >> 16),
                (unsigned long)vb_count, (long)vb_spread_us);
    pr_count = pr_late = pr_waits = slots_skipped = lag_count = 0;
    lag_sum = lag_sq = 0;
    pr_sum = pr_sq = pr_min = pr_max = pr_late_sum = pr_wait_sum = 0;
    for (i = 0; i < 4; i++)
        pr_bins[i] = 0;
    if (race_frames) {
        int64_t views = 0, other = race_interval;
        for (i = 1; i < MARKS; i++)
            views += race_views[i];
        for (i = 0; i < FT_PARTS; i++)
            other -= race_parts[i];
        other -= race_after;
        n = 0;
        log_ms(text, &n, "frame", race_interval, race_frames);
        log_ms(text, &n, part_names[FT_TICKS], race_parts[FT_TICKS], race_frames);
        log_ms(text, &n, "drawing up to the present", race_parts[FT_DRAW], race_frames);
        {
            char inside[400];
            int m = 0;
            for (i = 1; i < MARKS; i++)
                if (race_views[i])
                    log_ms(inside, &m, mark_names[i], race_views[i], race_frames);
            log_ms(inside, &m, "outside the views", race_parts[FT_DRAW] - views, race_frames);
            n += wsprintfA(text + n, " (%s)", inside);
        }
        log_ms(text, &n, part_names[FT_COMPOSE], race_parts[FT_COMPOSE], race_frames);
        if (race_compose[2]) {
            char inside[300];
            int m = 0;
            log_ms(inside, &m, "preparing", race_compose[0], race_frames);
            log_ms(inside, &m, "the sky's table", race_compose[1], race_frames);
            log_ms(inside, &m, "the pixels", race_compose[2], race_frames);
            log_ms(inside, &m, "the HUD's layers", race_compose[3], race_frames);
            log_ms(inside, &m, "this display", race_compose[4], race_frames);
            n += wsprintfA(text + n, " (%s)", inside);
        }
        log_ms(text, &n, part_names[FT_HANDOVER], race_parts[FT_HANDOVER], race_frames);
        log_ms(text, &n, part_names[FT_WAIT], race_parts[FT_WAIT], race_frames);
        log_ms(text, &n, "after the present (the rest of the race draw, the frame loop)", race_after, race_frames);
        log_ms(text, &n, "other (the frame loop's own per-tick work)", other, race_frames);
        brr_log("frame split: %lu race frames, ms each: %s", (unsigned long)race_frames, text);
    }
    race_frames = 0;
    race_interval = race_after = 0;
    for (i = 0; i < 5; i++)
        race_compose[i] = 0;
    for (i = 0; i < FT_PARTS; i++)
        race_parts[i] = 0;
    for (i = 0; i < MARKS; i++)
        race_views[i] = 0;
    brr_count_pixels_report();
}

void brr_frames_setup(void)
{
    freq = brr_qpc_freq();
    brr_measuring = (cfg.log && cfg.log_clock) || cfg.debug_count_pixels;
    brr_count_pixels_setup();
    brr_stamp_setup();  /* after the pixel count: wraps its stubs */
}

/* ---- the frame display ---- */

/* 3x5 letters, a row in each 3 bits (bit 2 the left) */
static const struct { char c; uint8_t rows[5]; } glyphs[] = {
    {'0', {7, 5, 5, 5, 7}}, {'1', {2, 6, 2, 2, 7}}, {'2', {7, 1, 7, 4, 7}}, {'3', {7, 1, 7, 1, 7}},
    {'4', {5, 5, 7, 1, 1}}, {'5', {7, 4, 7, 1, 7}}, {'6', {7, 4, 7, 5, 7}}, {'7', {7, 1, 1, 1, 1}},
    {'8', {7, 5, 7, 5, 7}}, {'9', {7, 5, 7, 1, 7}}, {'.', {0, 0, 0, 0, 2}}, {'F', {7, 4, 6, 4, 4}},
    {'P', {6, 5, 6, 4, 4}}, {'S', {3, 4, 2, 1, 6}}, {'M', {5, 7, 7, 5, 5}}, {'T', {7, 2, 2, 2, 2}},
    {'G', {3, 4, 5, 5, 3}}, {'C', {3, 4, 4, 4, 3}}, {'W', {5, 5, 7, 7, 5}}, {'-', {0, 0, 7, 0, 0}},
};

enum { C_BOX, C_TEXT, C_TICKS, C_DRAW, C_COMPOSE, C_HANDOVER, C_OTHER, C_WAIT, C_LINE, COLOURS };
static const uint32_t rgb[COLOURS] = {0, 0xFFFFFF, 0x3C8CFF, 0x3CC83C, 0xFFC83C, 0xFF4646, 0xA0A0A0, 0x383838,
                                      0xFFFFFF};

struct canvas {
    void *out;
    int w, h, pitch, k;
    uint32_t value[COLOURS];  /* 32-bit colours, or palette indices */
    int full;                 /* 32 bits a pixel */
};

static void put(const struct canvas *c, int x, int y, int w, int h, int colour)
{
    int r, i;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > c->w) w = c->w - x;
    if (y + h > c->h) h = c->h - y;
    for (r = 0; r < h; r++) {
        if (c->full) {
            uint32_t *o = (uint32_t *)c->out + (size_t)(y + r) * (size_t)c->pitch + x;
            for (i = 0; i < w; i++)
                o[i] = c->value[colour];
        } else
            memset((uint8_t *)c->out + (size_t)(y + r) * (size_t)c->pitch + x, (int)c->value[colour], (size_t)(w > 0 ? w : 0));
    }
}

/* the box behind: darkened in full colour, the darkest colour in 256 */
static void box(const struct canvas *c, int x, int y, int w, int h)
{
    int r, i;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > c->w) w = c->w - x;
    if (y + h > c->h) h = c->h - y;
    if (!c->full) {
        put(c, x, y, w, h, C_BOX);
        return;
    }
    for (r = 0; r < h; r++) {
        uint32_t *o = (uint32_t *)c->out + (size_t)(y + r) * (size_t)c->pitch + x;
        for (i = 0; i < w; i++)
            o[i] = o[i] >> 2 & 0x3F3F3Fu;
    }
}

static int text(const struct canvas *c, int x, int y, const char *s, int colour)
{
    for (; *s; s++, x += 4 * c->k) {
        unsigned g;
        int r, b;
        for (g = 0; g < sizeof glyphs / sizeof glyphs[0] && glyphs[g].c != *s; g++)
            ;
        if (g == sizeof glyphs / sizeof glyphs[0])
            continue;
        for (r = 0; r < 5; r++)
            for (b = 0; b < 3; b++)
                if (glyphs[g].rows[r] >> (2 - b) & 1)
                    put(c, x + b * c->k, y + r * c->k, c->k, c->k, colour);
    }
    return x;
}

/* In 256 colours: the palette's nearest to each of ours */
static void nearest_colours(struct canvas *c)
{
    const PALETTEENTRY *p = (const PALETTEENTRY *)G_dd_palette_entries;
    int i, j;
    for (i = 0; i < COLOURS; i++) {
        long best = -1;
        for (j = 0; j < 256; j++) {
            long dr = (long)p[j].peRed - (long)(rgb[i] >> 16 & 0xFF), dg = (long)p[j].peGreen - (long)(rgb[i] >> 8 & 0xFF);
            long db = (long)p[j].peBlue - (long)(rgb[i] & 0xFF), d = dr * dr + dg * dg + db * db;
            if (best < 0 || d < best) {
                best = d;
                c->value[i] = (uint32_t)j;
            }
        }
    }
}

static void number(char *out, uint32_t milli)  /* "60.0" */
{
    wsprintfA(out, "%lu.%lu", (unsigned long)(milli / 1000), (unsigned long)(milli % 1000 / 100));
}

/* Into the final picture (render.c, after the HUD): out_w x out_h, rows out_pitch pixels (32
 * bits, colours given) or bytes (8 bits, colours NULL) apart. The letters are about a 40th of
 * the picture's height, which cnc-ddraw then enlarges to the screen. */
void brr_frame_display_draw(void *out, int out_w, int out_h, int out_pitch, const uint32_t *colours)
{
    struct canvas c;
    char fps[16], ms[16], line[40];
    int k, margin, graph_w, graph_h, x0, y0, w, h, i;
    static const int part_colour[FT_PARTS] = {C_WAIT, C_TICKS, C_DRAW, C_COMPOSE, C_HANDOVER};
    static const int stack[] = {FT_TICKS, FT_DRAW, FT_COMPOSE, FT_HANDOVER, -1, FT_WAIT};  /* -1: other */
    if (!cfg.frame_display || !brr_renderer_active || !out || out_w < 64 || out_h < 48)
        return;
    k = (out_h + 100) / 200;
    if (k < 1)
        k = 1;
    c.out = out;
    c.w = out_w;
    c.h = out_h;
    c.pitch = out_pitch;
    c.k = k;
    c.full = colours != NULL;
    if (c.full)
        memcpy(c.value, rgb, sizeof rgb);
    else
        nearest_colours(&c);
    number(fps, fps_shown_milli);
    number(ms, interval_shown_us);
    margin = 2 * k;
    if (cfg.frame_display == 1) {
        wsprintfA(line, "%s FPS", fps);
        w = (int)strlen(line) * 4 * k + k;
        h = 7 * k;
        x0 = out_w - margin - w;
        y0 = out_h - margin - h;
        box(&c, x0, y0, w, h);
        text(&c, x0 + k, y0 + k, line, C_TEXT);
        return;
    }
    /* the frame rate and the mean interval above the graph, the key below */
    graph_w = HISTORY * k;
    graph_h = 20 * k;
    w = graph_w + 2 * k;
    h = 7 * k + graph_h + 8 * k;
    x0 = out_w - margin - w;
    y0 = out_h - margin - h;
    box(&c, x0, y0, w, h);
    wsprintfA(line, "%s FPS", fps);
    text(&c, x0 + w - (int)strlen(line) * 4 * k, y0 + k, line, C_TEXT);
    if (strlen(ms) + 4 + strlen(line) <= HISTORY / 4) {  /* the interval too, if there's room */
        wsprintfA(line, "%s MS", ms);
        text(&c, x0 + k, y0 + k, line, C_TEXT);
    }
    {
        /* each frame a column k wide, its parts stacked from the bottom, the whole column its
         * interval; the dotted line is one frame at the limit (or 60 fps), the graph's height
         * two, or as many whole frames as the slowest column needs */
        int gx = x0 + k, gy = y0 + 7 * k, bottom = gy + graph_h, line_y;
        uint32_t target_us = limit_hz ? 1000000 / limit_hz : 16667, full_us, slowest = 0;
        if (pace_on && vb_valid && cfg.frame_limit == FRAME_LIMIT_AUTO)
            target_us = (uint32_t)us(vb_period16 >> 16);
        for (i = 0; i < history_count; i++)
            if (history[i].interval > slowest)
                slowest = history[i].interval;
        /* two frames at the limit, or more whole frames if the slowest needs them (at most 30) */
        full_us = 2 * target_us;
        while (full_us < slowest && full_us < 30 * target_us)
            full_us += target_us;
        line_y = bottom - (int)((uint64_t)target_us * (uint32_t)graph_h / full_us);
        for (i = 0; i < history_count; i++) {
            int slot = (history_next - history_count + i + HISTORY) % HISTORY, s, y = bottom;
            uint32_t sum = 0, value;
            int x = gx + (HISTORY - history_count + i) * k;
            for (s = 0; s < (int)(sizeof stack / sizeof stack[0]); s++) {
                int top, colour;
                if (stack[s] < 0) {
                    uint32_t known = 0;
                    int p;
                    for (p = 0; p < FT_PARTS; p++)
                        known += history[slot].part[p];
                    value = history[slot].interval > known ? history[slot].interval - known : 0;
                    colour = C_OTHER;
                } else {
                    value = history[slot].part[stack[s]];
                    colour = part_colour[stack[s]];
                }
                sum += value;
                top = bottom - (int)((uint64_t)sum * (uint32_t)graph_h / full_us);
                if (top < gy)
                    top = gy;
                if (top < y)
                    put(&c, x, top, k, y - top, colour);
                y = top;
            }
        }
        for (i = 0; i < graph_w; i += 2 * k)
            put(&c, gx + i, line_y, k, k > 1 ? k / 2 : 1, C_LINE);
        /* the key: Ticks, Game drawing, Composing (ours), Presenting, Waiting (and grey: the rest) */
        {
            static const struct { const char *s; int colour; } key[] = {
                {"T", C_TICKS}, {"G", C_DRAW}, {"C", C_COMPOSE}, {"P", C_HANDOVER}, {"-", C_OTHER}, {"W", C_WAIT}};
            int kx = x0 + k;
            for (i = 0; i < (int)(sizeof key / sizeof key[0]); i++) {
                put(&c, kx, bottom + 2 * k, 2 * k, 4 * k, key[i].colour);
                kx = text(&c, kx + 3 * k, bottom + 2 * k, key[i].s, C_TEXT) + 2 * k;
            }
        }
    }
}
