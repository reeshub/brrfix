/* PATCHNT.DLL: the Modern renderer's companion for the Windows NT family (Windows 2000 onwards,
 * Wine and Proton), built with MinGW-w64 GCC (python3 brr.py dropin-build): -O2, SSE2, no C
 * runtime (it imports only KERNEL32.DLL). PATCH.DLL loads it with LoadLibrary when the Modern
 * renderer runs; see patchnt.h for the interface.
 *
 * So far it holds a pool of worker threads that PATCH.DLL's composing of the final picture
 * shares out in bands (threads.c, render.c). The workers are made once and sleep on an event
 * each between runs. A run is published as a generation: its band function, context, band
 * count and floating-point state in one of two job slots, then a 64-bit claim word, the
 * generation in its high half and the next band in its low half. Every thread takes bands
 * by compare-and-swap on that word, so a worker that wakes late, after its run has finished,
 * finds another generation there and takes nothing; and a slot is written again only two
 * generations later, when no band of its old run can still be taken. The thread that
 * finishes the last band of a run wakes the caller, unless that's the caller itself. */
#include <windows.h>
#include <stdint.h>
#include "patchnt.h"

#define EXPORT __declspec(dllexport)
#define WORKER_STACK (256 * 1024)

struct job {
    patchnt_band_fn fn;
    void *ctx;
    int bands;
    int remaining;          /* bands not finished yet */
    unsigned short fpu_cw;  /* the caller's x87 control word */
    unsigned int mxcsr;     /* and its SSE control and status */
};

static struct job jobs[2];                              /* generation g in jobs[g & 1] */
static uint64_t claim __attribute__((aligned(8)));      /* generation << 32 | the next band */
static uint32_t generation;
static HANDLE wake[PATCHNT_MAX_THREADS], finished;
static int workers, started;

static unsigned short x87_control(void)
{
    unsigned short cw;
    __asm__ volatile ("fnstcw %0" : "=m"(cw));
    return cw;
}

static void x87_set_control(unsigned short cw)
{
    __asm__ volatile ("fldcw %0" : : "m"(cw));
}

/* Take and do bands of generation gen until none is left; 1 if this thread finished the run's last band */
static int take_bands(uint32_t gen, patchnt_band_fn fn, void *ctx, int bands, int *remaining)
{
    uint64_t seen = __atomic_load_n(&claim, __ATOMIC_ACQUIRE);
    int last = 0;
    for (;;) {
        uint32_t band = (uint32_t)seen;
        if ((uint32_t)(seen >> 32) != gen || band >= (uint32_t)bands)
            return last;
        if (!__atomic_compare_exchange_n(&claim, &seen, seen + 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            continue;  /* seen now holds the word as it is */
        fn(ctx, (int)band, bands);
        if (__atomic_sub_fetch(remaining, 1, __ATOMIC_ACQ_REL) == 0)
            last = 1;
        seen = __atomic_load_n(&claim, __ATOMIC_ACQUIRE);
    }
}

static DWORD WINAPI worker_main(LPVOID event)
{
    unsigned short cw = x87_control();
    unsigned int csr = __builtin_ia32_stmxcsr();
    for (;;) {
        uint64_t seen;
        uint32_t gen;
        struct job *job;
        WaitForSingleObject((HANDLE)event, INFINITE);
        seen = __atomic_load_n(&claim, __ATOMIC_ACQUIRE);
        gen = (uint32_t)(seen >> 32);
        job = &jobs[gen & 1];
        if ((uint32_t)seen >= (uint32_t)job->bands)
            continue;  /* nothing left to take (or a run since finished) */
        /* the caller's rounding and precision, so the bands' results are the caller's own
         * (harmless if the run has finished meanwhile: the next one sets them again) */
        if (job->fpu_cw != cw)
            x87_set_control(cw = job->fpu_cw);
        if (job->mxcsr != csr)
            __builtin_ia32_ldmxcsr(csr = job->mxcsr);
        if (take_bands(gen, job->fn, job->ctx, job->bands, &job->remaining))
            SetEvent(finished);
    }
    return 0;
}

/* The logical processors this process may run on */
static int processor_count(void)
{
    SYSTEM_INFO info;
    DWORD_PTR process = 0, system = 0;
    int count = 0;
    GetSystemInfo(&info);
    if (GetProcessAffinityMask(GetCurrentProcess(), &process, &system))
        for (; process; process &= process - 1)
            count++;
    if (count <= 0 || count > (int)info.dwNumberOfProcessors)
        count = (int)info.dwNumberOfProcessors;
    return count > 0 ? count : 1;
}

EXPORT int __cdecl patchnt_version(void)
{
    return PATCHNT_INTERFACE;
}

EXPORT int __cdecl patchnt_processors(void)
{
    return processor_count();
}

EXPORT int __cdecl patchnt_start(int threads)
{
    int wanted, i, priority;
    if (started)
        return workers + 1;
    started = 1;
    if (threads <= 0) {
        wanted = processor_count() - 1;
        if (wanted > PATCHNT_AUTO_WORKERS)
            wanted = PATCHNT_AUTO_WORKERS;
    } else
        wanted = (threads > PATCHNT_MAX_THREADS ? PATCHNT_MAX_THREADS : threads) - 1;
    if (wanted <= 0)
        return 1;
    finished = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (!finished)
        return 1;
    priority = GetThreadPriority(GetCurrentThread());
    for (i = 0; i < wanted; i++) {
        HANDLE thread;
        DWORD id;
        wake[workers] = CreateEventA(NULL, FALSE, FALSE, NULL);
        if (!wake[workers])
            break;
        thread = CreateThread(NULL, WORKER_STACK, worker_main, wake[workers], STACK_SIZE_PARAM_IS_A_RESERVATION, &id);
        if (!thread) {
            CloseHandle(wake[workers]);
            wake[workers] = NULL;
            break;
        }
        if (priority != THREAD_PRIORITY_ERROR_RETURN)
            SetThreadPriority(thread, priority);
        CloseHandle(thread);
        workers++;
    }
    return workers + 1;
}

EXPORT int __cdecl patchnt_run(int bands, patchnt_band_fn fn, void *ctx)
{
    struct job *job;
    uint32_t gen;
    int i, wakes;
    if (!started || !fn)
        return 0;
    if (bands <= 0)
        return 1;
    if (!workers || bands == 1) {
        for (i = 0; i < bands; i++)
            fn(ctx, i, bands);
        return 1;
    }
    gen = ++generation;
    job = &jobs[gen & 1];
    job->fn = fn;
    job->ctx = ctx;
    job->bands = bands;
    job->remaining = bands;
    job->fpu_cw = x87_control();
    job->mxcsr = __builtin_ia32_stmxcsr();
    __atomic_store_n(&claim, (uint64_t)gen << 32, __ATOMIC_RELEASE);
    wakes = bands - 1 < workers ? bands - 1 : workers;
    for (i = 0; i < wakes; i++)
        SetEvent(wake[i]);
    if (!take_bands(gen, fn, ctx, bands, &job->remaining))
        WaitForSingleObject(finished, INFINITE);  /* a worker finished the last band, or will */
    return 1;
}

BOOL WINAPI patchnt_entry(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(instance);
    return TRUE;
}
