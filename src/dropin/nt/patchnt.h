/* PATCHNT.DLL's interface: shared by PATCH.DLL (Open Watcom, threads.c) and PATCHNT.DLL
 * (MinGW-w64 GCC, patchnt.c).
 *
 * PATCHNT.DLL is the Modern renderer's companion for the Windows NT family (Windows 2000
 * onwards, Wine and Proton): built with a modern compiler (SSE2, threads), it is never
 * imported, only loaded with LoadLibrary by PATCH.DLL, which itself still loads on Windows 95.
 * Without it, or if anything here fails, PATCH.DLL does the same work on the game's thread.
 *
 * Every export is a plain __cdecl C function taking and returning ints and pointers only (no
 * structures, no floating point), so the two compilers agree on the calls: arguments on the
 * stack right to left, removed by the caller, the result in EAX, and EBX, ESI, EDI and EBP
 * kept. The export names have no decoration. */
#ifndef PATCHNT_H
#define PATCHNT_H

#define PATCHNT_DLL          "PATCHNT.DLL"
#define PATCHNT_INTERFACE    2    /* patchnt_version()'s answer; changes when the calls do */
#define PATCHNT_MAX_THREADS  16   /* the game's thread and up to 15 workers */
#define PATCHNT_AUTO_WORKERS 8    /* threads=0 (automatic): the processors less one, at most this */

/* A piece of work split into bands: band runs from 0 to bands - 1, each exactly once, on any of
 * the pool's threads (the caller's included), in any order and at the same time as the others.
 * ctx is the caller's. A band function must only write what its own band owns. */
typedef void (__cdecl *patchnt_band_fn)(void *ctx, int band, int bands);

/* The exports, by name */
typedef int (__cdecl *patchnt_version_fn)(void);       /* "patchnt_version": PATCHNT_INTERFACE */
typedef int (__cdecl *patchnt_processors_fn)(void);    /* "patchnt_processors": the logical processors */
/* "patchnt_start": starts the pool, once: threads is how many threads take part in each run,
 * the caller's included (0: automatic, the processors, with at most PATCHNT_AUTO_WORKERS
 * workers; at most PATCHNT_MAX_THREADS). Returns the threads there are (1: no workers). */
typedef int (__cdecl *patchnt_start_fn)(int threads);
/* "patchnt_run": calls fn(ctx, band, bands) for every band, on the pool's workers and the
 * calling thread, and returns once all are done: 1. Each worker runs the bands with the
 * caller's floating-point state (the x87 control word and MXCSR), so results are the same as
 * on the caller's thread. One caller at a time; never from inside a band. 0 if the pool isn't
 * started (nothing was run). */
typedef int (__cdecl *patchnt_run_fn)(int bands, patchnt_band_fn fn, void *ctx);
/* "patchnt_begin" (interface 2): starts such a run on the workers alone and returns at once,
 * so the caller can get on with other work meanwhile; "patchnt_join" takes what bands are
 * left and returns once all are done (at once if no run was begun). A run begun is joined
 * before any other starts (patchnt_run and patchnt_begin join it first). Without workers,
 * patchnt_begin runs every band before it returns. */
typedef int (__cdecl *patchnt_begin_fn)(int bands, patchnt_band_fn fn, void *ctx);
typedef int (__cdecl *patchnt_join_fn)(void);

#endif
