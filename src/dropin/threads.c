/* Several threads for the Modern renderer ([display] threads; 2026-11-25).
 *
 * PATCHNT.DLL (src/dropin/nt/, built with MinGW-w64 GCC for the Windows NT family) holds a
 * pool of worker threads. PATCH.DLL loads it only when the Modern renderer runs in full colour
 * (which is never on Windows 95, 98 or ME), the first time a picture is composed (not from
 * DllMain, where neither loading a DLL nor starting threads is safe), and only by LoadLibrary
 * and GetProcAddress, so PATCH.DLL itself still loads on Windows 95. If PATCHNT.DLL is missing,
 * of another interface version, or the processor lacks SSE2 (which PATCHNT.DLL is built for),
 * everything runs on the game's thread as before. Logged either way.
 *
 * brr_threads_run splits a piece of work into bands: on the pool if there is one, else one
 * band after another on this thread, with the same band function either way, so the result is
 * the same. Band functions run on other threads at the same time: they must write only their
 * own band, read only what was made before the run, and call nothing of the C runtime that
 * keeps state (this runtime is single-threaded). The workers take the game thread's
 * floating-point control word for each run (patchnt.c), as DirectDraw may have changed it. */
#include "brrfix.h"
#include "nt/patchnt.h"

#define PF_XMMI64_INSTRUCTIONS_AVAILABLE_ 10  /* SSE2, for IsProcessorFeaturePresent */
#define BANDS_PER_THREAD 4                    /* some bands take longer (the sky): more than one each */

static patchnt_run_fn pool_run;
static patchnt_begin_fn pool_begin;
static patchnt_join_fn pool_join;
static int pool_threads = 1;
static int tried;

static unsigned short x87_control(void);
#pragma aux x87_control = \
    "push eax" \
    "fnstcw [esp]" \
    "pop eax" \
    value [ax] \
    modify exact [eax];

static int has_sse2(void)
{
    typedef BOOL (WINAPI *feature_fn)(DWORD);
    feature_fn present = (feature_fn)GetProcAddress(GetModuleHandleA("kernel32.dll"), "IsProcessorFeaturePresent");
    return present && present(PF_XMMI64_INSTRUCTIONS_AVAILABLE_);
}

static void load(void)
{
    char path[MAX_PATH], setting[16];
    HMODULE module;
    patchnt_version_fn version;
    patchnt_processors_fn processors;
    patchnt_start_fn start;
    patchnt_run_fn run;
    patchnt_begin_fn begin;
    patchnt_join_fn join;
    int threads;
    tried = 1;
    if (!brr_renderer_active || (GetVersion() & 0x80000000u))
        return;
    if (cfg.threads == 1) {
        brr_log("threads: off ([display] threads=1): the picture is composed on the game's thread");
        return;
    }
    if (!has_sse2()) {
        brr_log("threads: the processor has no SSE2, which " PATCHNT_DLL " is built for: the picture is "
                "composed on the game's thread");
        return;
    }
    brr_path_beside_dll(path, sizeof path, PATCHNT_DLL);
    module = LoadLibraryA(path);
    if (!module) {
        brr_log("threads: " PATCHNT_DLL " didn't load (error %lu): the picture is composed on the game's thread",
                (unsigned long)GetLastError());
        return;
    }
    version = (patchnt_version_fn)GetProcAddress(module, "patchnt_version");
    processors = (patchnt_processors_fn)GetProcAddress(module, "patchnt_processors");
    start = (patchnt_start_fn)GetProcAddress(module, "patchnt_start");
    run = (patchnt_run_fn)GetProcAddress(module, "patchnt_run");
    begin = (patchnt_begin_fn)GetProcAddress(module, "patchnt_begin");
    join = (patchnt_join_fn)GetProcAddress(module, "patchnt_join");
    if (!version || !processors || !start || !run || !begin || !join || version() != PATCHNT_INTERFACE) {
        brr_log("threads: " PATCHNT_DLL " isn't the one this PATCH.DLL needs (interface %d, not %d): the picture "
                "is composed on the game's thread", version ? version() : -1, PATCHNT_INTERFACE);
        return;
    }
    {
        SYSTEM_INFO system;
        GetSystemInfo(&system);
        if (processors() < (int)system.dwNumberOfProcessors)
            brr_log("threads: the game may use %d of the %lu logical processors (cnc-ddraw's singlecpu=true in "
                    "ddraw.ini keeps it to one; Big Red Launcher writes false for the Modern renderer)",
                    processors(), (unsigned long)system.dwNumberOfProcessors);
    }
    threads = start(cfg.threads);
    if (threads > 1) {
        pool_run = run;
        pool_begin = begin;
        pool_join = join;
    }
    pool_threads = threads > 1 ? threads : 1;
    if (cfg.threads)
        wsprintfA(setting, "%d", cfg.threads);
    else
        lstrcpyA(setting, "auto");
    brr_log("threads: " PATCHNT_DLL " loaded: the picture composed by %d thread(s), the game's and %d worker(s) "
            "(%d logical processors; [display] threads=%s); the game thread's x87 control word 0x%04X",
            pool_threads, pool_threads - 1, processors(), setting, (unsigned)x87_control());
}

/* How many bands to split a picture into (1: on the game's thread alone) */
int brr_threads_bands(void)
{
    if (!tried)
        load();
    return pool_threads > 1 ? pool_threads * BANDS_PER_THREAD : 1;
}

/* fn(ctx, band, bands) for every band: on the pool, or here one after another. 1 if on the pool. */
int brr_threads_run(int bands, patchnt_band_fn fn, void *ctx)
{
    int band;
    if (!tried)
        load();
    if (pool_join)
        pool_join();  /* a run begun (brr_threads_begin) is finished first */
    if (pool_run && bands > 1 && pool_run(bands, fn, ctx))
        return 1;
    for (band = 0; band < bands; band++)
        fn(ctx, band, bands);
    return 0;
}

/* As brr_threads_run, but the bands are started on the pool's workers and this returns at once,
 * so the game's thread can get on with other work while they run: brr_threads_join (or the
 * next brr_threads_run or brr_threads_begin) then takes what bands are left and waits for the
 * rest. ctx must stay as it is until then. Without the pool, every band runs here before this
 * returns. */
void brr_threads_begin(int bands, patchnt_band_fn fn, void *ctx)
{
    int band;
    if (!tried)
        load();
    if (pool_begin && bands > 0 && pool_begin(bands, fn, ctx))
        return;
    for (band = 0; band < bands; band++)
        fn(ctx, band, bands);
}

void brr_threads_join(void)
{
    if (pool_join)
        pool_join();
}
