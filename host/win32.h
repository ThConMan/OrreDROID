/* Windows host pieces (win32.c). */
#ifndef COLO_WIN32_H
#define COLO_WIN32_H
#ifdef _WIN32
#include <pthread.h>
#ifdef __cplusplus
extern "C" {
#endif

/* a pthread running fn(arg) on [stack, stack + size) (below 4 GiB, from colo_low_alloc) */
int colo_thread_create(pthread_t* t, void* (*fn)(void*), void* arg, gptr stack, u32 size);
/* run fn(arg) on another stack and return its result */
void* colo_run_on_stack(gptr stack, u32 size, void* (*fn)(void*), void* arg);
/* end the calling thread from a stack of colo_thread_create's (instead of pthread_exit) */
void colo_thread_exit(void) __attribute__((noreturn));

/* a coroutine context: rsp and the stack's bounds (for the TEB) */
typedef struct { void* sp; void* base; void* limit; } ColoCtx;
void colo_ctx_make(ColoCtx* c, gptr stack, u32 size, void (*fn)(void*), void* arg);
void colo_ctx_swap(ColoCtx* from, ColoCtx* to);

void colo_win32_init(void);
/* MEM1's addresses are held from the start (win32.c); let go of the hold at `at` just before mapping there */
void colo_win32_unhold_mem1(gptr at);
/* the hardware registers' and the locked cache's pages (0xCC000000, 0xE0000000), committed from the start: 1 if `at`'s is the game's */
int colo_win32_fixed_page(gptr at);
struct timespec;
void colo_sleep_until(const struct timespec* t);   /* CLOCK_MONOTONIC */
#ifdef __cplusplus
}
#endif
#endif
#endif
