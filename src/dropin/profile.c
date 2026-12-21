/* [debug] profile=N (the performance study, 2026-12-21): a sampling profiler that needs nothing
 * installed, on Windows as under Wine. With [debug] bench_ticks (clock.c), from the bench's start
 * to its end, a thread of its own at the highest priority wakes every N milliseconds and, for each
 * of the process's other threads (Toolhelp's list, taken again every second), suspends it, reads
 * where it is (its EIP) and resumes it. The samples go to PROFILE.BIN in the game's folder, with
 * the modules loaded (name, base, size) and the game's thread's id; python3 brr.py profile-report
 * names the places from PATCH.map, PATCHNT.map and symbols/WINRACE.EXE.csv.
 *
 * Every function it needs beyond Windows 95's is looked up at run time (OpenThread is Windows 2000
 * and ME onwards), so PATCH.DLL still loads everywhere; without them it logs so and does nothing.
 * A sample costs the sampled thread a suspension of some microseconds (more under Wine, which
 * suspends by a signal): at 1 ms and ten threads, a few per cent of the run. */
#include "brrfix.h"
#include <tlhelp32.h>
#include <string.h>

#define MAX_THREADS  64
#define STACK_WORDS  8                   /* the top of the sampled thread's stack, for the callers of helpers */
#define SAMPLE_WORDS (2 + STACK_WORDS)   /* thread id, EIP, the stack's words */
#define MAX_SAMPLES  (1024 * 1024)       /* 40 MB */
#define PROFILE_FILE "PROFILE.BIN"

typedef HANDLE (WINAPI *snapshot_fn)(DWORD, DWORD);
typedef BOOL (WINAPI *thread_walk_fn)(HANDLE, LPTHREADENTRY32);
typedef BOOL (WINAPI *module_walk_fn)(HANDLE, LPMODULEENTRY32);
typedef HANDLE (WINAPI *open_thread_fn)(DWORD, BOOL, DWORD);
typedef DWORD (WINAPI *suspend_fn)(HANDLE);
typedef BOOL (WINAPI *context_fn)(HANDLE, LPCONTEXT);
typedef DWORD (WINAPI *process_id_fn)(void);

static snapshot_fn snapshot;
static thread_walk_fn thread_first, thread_next;
static module_walk_fn module_first, module_next;
static open_thread_fn open_thread;
static suspend_fn suspend_thread;
static context_fn get_context;
static DWORD self_id;            /* this process */

static volatile LONG sampling;   /* between the bench's start and end */
static volatile LONG stopped;    /* the bench has ended: the thread writes the file and stops */
static HANDLE sampler, done;
static DWORD game_thread_id, sampler_id;
static uint32_t *samples;        /* thread id, EIP, STACK_WORDS words from ESP */
static volatile LONG count;
static uint32_t lost;
static struct { DWORD id; HANDLE h; } threads[MAX_THREADS];
static int thread_count;

static void list_threads(void)
{
    HANDLE snap = snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te;
    DWORD self = self_id;
    int i, keep[MAX_THREADS];
    if (snap == INVALID_HANDLE_VALUE)
        return;
    memset(keep, 0, sizeof keep);
    te.dwSize = sizeof te;
    if (thread_first(snap, &te))
        do {
            if (te.th32OwnerProcessID != self || te.th32ThreadID == sampler_id)
                continue;
            for (i = 0; i < thread_count && threads[i].id != te.th32ThreadID; i++)
                ;
            if (i == thread_count) {
                HANDLE h;
                if (thread_count == MAX_THREADS)
                    continue;
                h = open_thread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE,
                                te.th32ThreadID);
                if (!h)
                    continue;
                threads[thread_count].id = te.th32ThreadID;
                threads[thread_count].h = h;
                thread_count++;
            }
            keep[i] = 1;
            te.dwSize = sizeof te;
        } while (thread_next(snap, &te));
    CloseHandle(snap);
    for (i = 0; i < thread_count; i++)  /* the threads that have ended */
        if (!keep[i]) {
            CloseHandle(threads[i].h);
            threads[i] = threads[thread_count - 1];
            keep[i] = keep[thread_count - 1];
            thread_count--;
            i--;
        }
}

static void put(HANDLE file, const void *data, DWORD size)
{
    DWORD written;
    WriteFile(file, data, size, &written, NULL);
}

static void write_file(void)
{
    HANDLE file = CreateFileA(PROFILE_FILE, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    HANDLE snap;
    MODULEENTRY32 me;
    uint32_t header[4], n = (uint32_t)count, modules = 0;
    if (file == INVALID_HANDLE_VALUE) {
        brr_log("profile: %s couldn't be written", PROFILE_FILE);
        return;
    }
    memcpy(header, "BRRPROF1", 8);
    header[2] = (uint32_t)(cfg.debug_profile > 0 ? cfg.debug_profile : 1);
    header[3] = game_thread_id;
    put(file, header, sizeof header);
    snap = snapshot(TH32CS_SNAPMODULE, 0);
    if (snap != INVALID_HANDLE_VALUE) {  /* MODS: base, size, name (64 bytes) each */
        me.dwSize = sizeof me;
        if (module_first(snap, &me))
            do {
                uint32_t record[2];
                char name[64];
                record[0] = (uint32_t)(uintptr_t)me.modBaseAddr;
                record[1] = me.modBaseSize;
                memset(name, 0, sizeof name);
                strncpy(name, me.szModule, sizeof name - 1);
                put(file, "MODS", 4);
                put(file, record, sizeof record);
                put(file, name, sizeof name);
                modules++;
                me.dwSize = sizeof me;
            } while (module_next(snap, &me));
        CloseHandle(snap);
    }
    put(file, "SAM2", 4);
    put(file, &n, 4);
    put(file, samples, n * SAMPLE_WORDS * 4);
    CloseHandle(file);
    brr_log("profile: %lu samples (%lu lost: the buffer full) of %d threads, every %d ms; %lu modules; written to %s",
            (unsigned long)n, (unsigned long)lost, thread_count, cfg.debug_profile, (unsigned long)modules, PROFILE_FILE);
}

static DWORD WINAPI sample_thread(LPVOID unused)
{
    DWORD listed = 0;
    (void)unused;
    while (!stopped) {
        int i;
        Sleep((DWORD)cfg.debug_profile);
        if (!sampling)
            continue;
        if (GetTickCount() - listed >= 1000) {
            list_threads();
            listed = GetTickCount();
        }
        for (i = 0; i < thread_count; i++) {
            CONTEXT ctx;
            LONG at;
            if (suspend_thread(threads[i].h) == (DWORD)-1)
                continue;
            ctx.ContextFlags = CONTEXT_CONTROL;
            if (get_context(threads[i].h, &ctx)) {
                at = count;
                if (at < MAX_SAMPLES) {
                    uint32_t *out = samples + (size_t)at * SAMPLE_WORDS;
                    const uint32_t *stack = (const uint32_t *)(uintptr_t)ctx.Esp;
                    int k;
                    out[0] = threads[i].id;
                    out[1] = ctx.Eip;
                    for (k = 0; k < STACK_WORDS; k++)  /* above ESP: the thread's own frames, committed */
                        out[2 + k] = ctx.Esp && (ctx.Esp & 3) == 0 ? stack[k] : 0;
                    count = at + 1;
                } else {
                    lost++;
                }
            }
            ResumeThread(threads[i].h);
        }
    }
    write_file();
    SetEvent(done);
    return 0;
}

/* clock.c: the bench has begun */
void brr_profile_begin(void)
{
    HMODULE kernel32 = GetModuleHandleA("kernel32.dll");
    if (cfg.debug_profile <= 0 || sampler)
        return;
    snapshot = (snapshot_fn)GetProcAddress(kernel32, "CreateToolhelp32Snapshot");
    thread_first = (thread_walk_fn)GetProcAddress(kernel32, "Thread32First");
    thread_next = (thread_walk_fn)GetProcAddress(kernel32, "Thread32Next");
    module_first = (module_walk_fn)GetProcAddress(kernel32, "Module32First");
    module_next = (module_walk_fn)GetProcAddress(kernel32, "Module32Next");
    open_thread = (open_thread_fn)GetProcAddress(kernel32, "OpenThread");
    suspend_thread = (suspend_fn)GetProcAddress(kernel32, "SuspendThread");
    get_context = (context_fn)GetProcAddress(kernel32, "GetThreadContext");
    {
        process_id_fn process_id = (process_id_fn)GetProcAddress(kernel32, "GetCurrentProcessId");
        self_id = process_id ? process_id() : 0;
    }
    if (!self_id || !snapshot || !thread_first || !thread_next || !module_first || !module_next || !open_thread
        || !suspend_thread || !get_context) {
        brr_log("profile: this Windows lacks what the profiler needs (OpenThread, Toolhelp): none taken");
        return;
    }
    samples = (uint32_t *)VirtualAlloc(NULL, (SIZE_T)MAX_SAMPLES * SAMPLE_WORDS * 4, MEM_COMMIT | MEM_RESERVE,
                                       PAGE_READWRITE);
    done = CreateEventA(NULL, TRUE, FALSE, NULL);
    if (!samples || !done) {
        brr_log("profile: no memory for the samples: none taken");
        return;
    }
    game_thread_id = GetCurrentThreadId();
    sampler = CreateThread(NULL, 64 * 1024, sample_thread, NULL, 0, &sampler_id);
    if (!sampler) {
        brr_log("profile: the sampling thread couldn't start: none taken");
        return;
    }
    SetThreadPriority(sampler, THREAD_PRIORITY_TIME_CRITICAL);
    InterlockedExchange(&sampling, 1);
    brr_log("profile: sampling every %d ms (the game's thread %lu)", cfg.debug_profile, (unsigned long)game_thread_id);
}

/* clock.c: the bench has ended (the game closes next): the samples written */
void brr_profile_end(void)
{
    if (!sampler)
        return;
    InterlockedExchange(&sampling, 0);
    InterlockedExchange(&stopped, 1);
    WaitForSingleObject(done, 10000);
}
