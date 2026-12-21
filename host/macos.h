/* macOS host pieces (macos.c). */
#ifndef COLO_MACOS_H
#define COLO_MACOS_H
#ifdef __APPLE__
#include <pthread.h>
#ifdef __cplusplus
extern "C" {
#endif

/* map the game image (the ELF tools/link.py builds into the executable) at its address */
void colo_macos_load_game(void);
extern u64 colo_game_lo, colo_game_hi;

/* (iPhone, ios.c) MEM1 and its views */
void colo_ios_map_memory(void);

/* run fn(arg) on another stack (below 4 GiB, from colo_low_alloc) and return its result */
void* colo_run_on_stack(gptr stack, u32 size, void* (*fn)(void*), void* arg);
/* leave the stack of colo_run_on_stack's (instead of pthread_exit) */
void colo_thread_exit(void) __attribute__((noreturn));

/* a coroutine context: its saved stack pointer */
typedef struct { void* sp; } ColoCtx;
void colo_ctx_make(ColoCtx* c, gptr stack, u32 size, void (*fn)(void*), void* arg);
void colo_ctx_swap(ColoCtx* from, ColoCtx* to);

/* (x86_64) MEM1's physical view starts here rather than at 64 KiB: the system wants the first MiBs
 * above __PAGEZERO (the executable reserves the rest, tools/link_macos.py's __COLOLOW) */
#define COLO_MEM1_PHYS_LO 0x00400000u
#define COLO_MEM1_PHYS_RESERVE "0x1C00000"   /* 0x02000000 - COLO_MEM1_PHYS_LO */

/* mmap at exactly addr, but only where nothing is mapped yet (Linux's MAP_FIXED_NOREPLACE):
 * MAP_FAILED otherwise */
void* colo_mmap_noreplace(void* addr, size_t len, int prot, int flags, int fd, long long off);

struct timespec;
void colo_sleep_until(const struct timespec* t);   /* CLOCK_MONOTONIC */
#ifdef __cplusplus
}
#endif
#endif
#endif
