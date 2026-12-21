/* PATCHNT.DLL: the Modern renderer's companion for the Windows NT family (Windows 2000 onwards,
 * Wine and Proton), built with MinGW-w64 GCC (python3 brr.py dropin-build): -O2, SSE2, no C
 * runtime (it imports only KERNEL32.DLL). PATCH.DLL loads it with LoadLibrary when the Modern
 * renderer runs; see patchnt.h for the interface.
 *
 * So far it holds a pool of worker threads that PATCH.DLL's composing of the final picture
 * shares out in bands (threads.c, render.c). The workers are made once and sleep on a shared
 * semaphore between runs. A run is published as a generation: its band function, context, band
 * count and floating-point state in one of two job slots, then a 64-bit claim word, the
 * generation in its high half and the next band in its low half. Every thread takes bands
 * by compare-and-swap on that word, so a worker that wakes late, after its run has finished,
 * finds another generation there and takes nothing; and a slot is written again only two
 * generations later, when no band of its old run can still be taken. The thread that
 * finishes the last band of a run wakes the caller, unless that's the caller itself.
 *
 * Waking costs: a run wakes the sleeping workers it needs with one call on the semaphore (a
 * call each, on an event each, was a fifth of the waiting the game's thread did), and the
 * caller, its own bands done, watches the run's count for a short while before it sleeps, as
 * most runs end within one band's time. A wake that comes late, or one too many, finds
 * nothing to do and sleeps again. (Workers watching for the next run before sleeping gained
 * about 1% more, within the noise, for CPU time on every worker: left out.) */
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

#define CALLER_SPIN_US 100   /* the caller watches its run's end this long before sleeping */

static struct job jobs[2];                              /* generation g in jobs[g & 1] */
static uint64_t claim __attribute__((aligned(8)));      /* generation << 32 | the next band */
static uint32_t generation;
static HANDLE wake, finished;                           /* the workers' semaphore; the caller's event */
static int workers, started;
static int sleepers;  /* workers asleep on the semaphore, or about to be: a run wakes no more than these */
static uint64_t ticks_per_us;                           /* the time stamp counter's rate (0: don't spin) */

static uint64_t ticks(void)
{
    return __builtin_ia32_rdtsc();
}

/* The time stamp counter's rate, against the performance counter over a few milliseconds */
static void calibrate(void)
{
    LARGE_INTEGER f, q0, q1;
    uint64_t t0, t1;
    double us;
    if (!QueryPerformanceFrequency(&f) || f.QuadPart <= 0 || !QueryPerformanceCounter(&q0))
        return;
    t0 = ticks();
    Sleep(5);
    t1 = ticks();
    if (!QueryPerformanceCounter(&q1))
        return;
    us = (double)(q1.QuadPart - q0.QuadPart) * 1e6 / (double)f.QuadPart;
    if (us >= 1000 && t1 > t0 && (t1 - t0) / us >= 100 && (t1 - t0) / us <= 100000)
        ticks_per_us = (uint64_t)((t1 - t0) / us);
}

/* Whether *word becomes 0 within us microseconds (watched with pause between looks) */
static int watch_zero(int *word, uint64_t us)
{
    uint64_t end;
    if (!ticks_per_us)
        return __atomic_load_n(word, __ATOMIC_ACQUIRE) == 0;
    end = ticks() + us * ticks_per_us;
    do {
        int k;
        for (k = 0; k < 16; k++) {
            if (__atomic_load_n(word, __ATOMIC_ACQUIRE) == 0)
                return 1;
            __builtin_ia32_pause();
        }
    } while (ticks() < end);
    return __atomic_load_n(word, __ATOMIC_ACQUIRE) == 0;
}

/* Whether there's a run after generation gen with a band left to take */
static int run_waiting(uint32_t gen)
{
    uint64_t seen = __atomic_load_n(&claim, __ATOMIC_SEQ_CST);
    return (uint32_t)(seen >> 32) != gen && (uint32_t)seen < (uint32_t)jobs[(seen >> 32) & 1].bands;
}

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

static DWORD WINAPI worker_main(LPVOID unused)
{
    unsigned short cw = x87_control();
    unsigned int csr = __builtin_ia32_stmxcsr();
    uint32_t last = 0;  /* the generation this worker last took part in */
    (void)unused;
    for (;;) {
        uint64_t seen;
        uint32_t gen;
        struct job *job;
        if (!run_waiting(last)) {
            /* counted, then a last look: a run published meanwhile either sees this one counted
             * (and wakes it) or is seen here */
            __atomic_add_fetch(&sleepers, 1, __ATOMIC_SEQ_CST);
            if (!run_waiting(last))
                WaitForSingleObject(wake, INFINITE);
            __atomic_sub_fetch(&sleepers, 1, __ATOMIC_SEQ_CST);
        }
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
        last = gen;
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
    wake = CreateSemaphoreA(NULL, 0, 0x7FFFFFFF, NULL);
    if (!finished || !wake)
        return 1;
    calibrate();
    priority = GetThreadPriority(GetCurrentThread());
    for (i = 0; i < wanted; i++) {
        HANDLE thread;
        DWORD id;
        thread = CreateThread(NULL, WORKER_STACK, worker_main, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, &id);
        if (!thread)
            break;
        if (priority != THREAD_PRIORITY_ERROR_RETURN)
            SetThreadPriority(thread, priority);
        CloseHandle(thread);
        workers++;
    }
    return workers + 1;
}

/* Publishes a run of generation gen and wakes the sleeping workers it needs (the caller's own
 * share aside when it takes bands too) */
static struct job *publish(int bands, patchnt_band_fn fn, void *ctx, int caller_takes)
{
    uint32_t gen = ++generation;
    struct job *job = &jobs[gen & 1];
    int wakes, asleep;
    job->fn = fn;
    job->ctx = ctx;
    job->bands = bands;
    job->remaining = bands;
    job->fpu_cw = x87_control();
    job->mxcsr = __builtin_ia32_stmxcsr();
    __atomic_store_n(&claim, (uint64_t)gen << 32, __ATOMIC_SEQ_CST);
    wakes = bands - caller_takes < workers ? bands - caller_takes : workers;
    asleep = __atomic_load_n(&sleepers, __ATOMIC_SEQ_CST);  /* the rest are awake */
    if (asleep < wakes)
        wakes = asleep;
    if (wakes > 0)
        ReleaseSemaphore(wake, wakes, NULL);
    return job;
}

/* The caller takes what bands are left of its run, then waits for the rest */
static void finish(struct job *job, uint32_t gen)
{
    if (!take_bands(gen, job->fn, job->ctx, job->bands, &job->remaining) && !watch_zero(&job->remaining, CALLER_SPIN_US))
        while (__atomic_load_n(&job->remaining, __ATOMIC_ACQUIRE) != 0)
            WaitForSingleObject(finished, INFINITE);  /* a worker finished the last band, or will (or an
                                                        * earlier run's last worker, late: look again) */
}

static struct job *begun;  /* a run patchnt_begin started and nobody has joined yet */
static uint32_t begun_gen;

EXPORT int __cdecl patchnt_join(void)
{
    struct job *job = begun;
    if (!job)
        return 1;
    begun = NULL;
    finish(job, begun_gen);
    return 1;
}

EXPORT int __cdecl patchnt_run(int bands, patchnt_band_fn fn, void *ctx)
{
    struct job *job;
    int i;
    if (!started || !fn)
        return 0;
    patchnt_join();
    if (bands <= 0)
        return 1;
    if (!workers || bands == 1) {
        for (i = 0; i < bands; i++)
            fn(ctx, i, bands);
        return 1;
    }
    job = publish(bands, fn, ctx, 1);
    finish(job, generation);
    return 1;
}

EXPORT int __cdecl patchnt_begin(int bands, patchnt_band_fn fn, void *ctx)
{
    int i;
    if (!started || !fn)
        return 0;
    patchnt_join();
    if (bands <= 0)
        return 1;
    if (!workers) {
        for (i = 0; i < bands; i++)
            fn(ctx, i, bands);
        return 1;
    }
    begun = publish(bands, fn, ctx, 0);
    begun_gen = generation;
    return 1;
}

BOOL WINAPI patchnt_entry(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(instance);
    return TRUE;
}
