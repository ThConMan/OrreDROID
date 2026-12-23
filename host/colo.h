/* Host side of the port: shared definitions.
 *
 * Game code runs natively but sees GameCube memory: the DOL's sections at their
 * retail addresses (MEM1 mapped at 0x80000000), every value big-endian, pointers
 * 32 bits. Host code reads and writes that memory with the accessors below. A guest
 * address is also a valid host address (it is below 4 GiB), except on native Apple
 * silicon, where an arm64 process can map nothing there: guest address x lives at
 * COLO_BASE + x, so go through G and GA there (tools/befix.py's arm64 pass). */
#ifndef COLO_H
#define COLO_H
#ifndef COLO_XD
#define COLO_XD 0   /* tools/link.py defines it 1 for XD's host code; host code tests it in C as well as in #if */
#endif
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <signal.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef unsigned long long u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef long long s64;
typedef float f32; typedef double f64;
typedef u32 gptr;   /* a guest address */
#if defined(__linux__)
/* what a C library older than the kernel lacks: the launcher's toolchain links against glibc 2.17, so
 * the game runs on every distribution the launcher does */
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
#define memfd_create(name, flags) ((int)syscall(SYS_memfd_create, (name), (flags)))
#endif

/* an iPhone: macOS's code where the two are the same (__APPLE__), and host/ios.c */
#if defined(__APPLE__) && defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__)
#define COLO_IOS 1
#else
#define COLO_IOS 0
#endif

#if defined(__ANDROID__) && defined(__aarch64__)
#define COLO_ANDROID 1
#else
#define COLO_ANDROID 0
#endif
#define COLO_AOT (COLO_IOS || COLO_ANDROID)

#include "game.h"
#ifdef _WIN32
#include "win32.h"
#endif
#ifdef __APPLE__
#include "macos.h"
#elif COLO_ANDROID
typedef struct { void* sp; } ColoCtx;
void colo_ctx_make(ColoCtx* c, gptr stack, u32 size, void (*fn)(void*), void* arg);
void colo_ctx_swap(ColoCtx* from, ColoCtx* to);
#endif

#define MEM1_BASE 0x80000000u
#define MEM1_SIZE 0x01800000u
#define ARAM_SIZE 0x01000000u
/* How much memory the port maps from 0x80000000, of which the console has 24 MiB: 32 MiB for Colosseum, 48 for XD
 * (main.c). The same memory is also mapped at its uncached and physical addresses. XD's floor heap, which models,
 * HSD's objects and particles share, gets the 16 MiB more. A double battle with four 3DS models had 264 KiB of that
 * heap left as a Snag Ball was thrown, and the throw's effect ran out of it and crashed (player report, Dec 4:
 * Dawn Wings Necrozma). Where the system has no room for the 16 MiB more, the port maps 32 as before, and
 * colo_mem_window says which. */
#define COLO_MEM_WINDOW_MIN 0x02000000u
#define COLO_MEM_WINDOW_WANT (COLO_XD ? 0x03000000u : COLO_MEM_WINDOW_MIN)
#define COLO_MEM_END (MEM1_BASE + colo_mem_window)   /* the first address past it */
/* Where Colosseum's REL modules have their homes (tools/rels.py), inside the 32 MiB the port maps. All 169 of the
 * disc's modules take under 2 MiB, so they start 12 MiB above MEM1's end, and the arena below them, the game's heaps,
 * gets the 5 MiB between: Battle Revolution and pack models are larger than the disc's, and a battle that ran out
 * of heap crashed (main.c, colo_gsmem_extra). XD links its modules into its own heap, and its arena reaches the
 * window's last 4 MiB (main.c), which hold the port's own pictures (host/xd/menutex.c). */
#define COLO_REL_BASE 0x81C00000u
#define COLO_XD_PICTURES 0x00400000u
#define COLO_XD_ARENA_HI (COLO_MEM_END - COLO_XD_PICTURES)

#if (defined(__APPLE__) && defined(__aarch64__)) || COLO_ANDROID
#define COLO_BASE 0x800000000ull   /* an address an iPhone app can have: iOS 26 refuses 0x7000000000 and up (tools/befix.py has the same) */
#else
#define COLO_BASE 0ull
#endif
/* the guest address a host address is, or the address itself outside the window */
#define COLO_GUEST_OF(a) (COLO_BASE && ((u64)(a) >> 32) == (COLO_BASE >> 32) ? (u64)(u32)(a) : (u64)(a))
static inline void* G(gptr a) { return a ? (void*)(uintptr_t)(COLO_BASE | a) : NULL; }
#if COLO_BASE
#ifdef __cplusplus
extern "C"
#endif
void colo_ga_outside(const void* p);   /* main.c: an address the game could not reach */
static inline gptr GA(const void* p)
{
    if (((uintptr_t)p >> 32) != (COLO_BASE >> 32) && p) colo_ga_outside(p);
    return (gptr)(uintptr_t)p;
}
#else
static inline gptr GA(const void* p) { return (gptr)(uintptr_t)p; }
#endif
static inline u8 rd8(gptr a) { return *(volatile u8*)G(a); }
static inline u16 rd16(gptr a) { return __builtin_bswap16(*(u16*)G(a)); }
static inline u32 rd32(gptr a) { return __builtin_bswap32(*(u32*)G(a)); }
static inline f32 rdf32(gptr a) { u32 v = rd32(a); f32 f; memcpy(&f, &v, 4); return f; }
static inline void wr8(gptr a, u8 v) { *(u8*)G(a) = v; }
static inline void wr16(gptr a, u16 v) { *(u16*)G(a) = __builtin_bswap16(v); }
static inline void wr32(gptr a, u32 v) { *(u32*)G(a) = __builtin_bswap32(v); }
static inline void wrf32(gptr a, f32 f) { u32 v; memcpy(&v, &f, 4); wr32(a, v); }

#ifdef __cplusplus
extern "C" {
#endif
void colo_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
extern u32 colo_mem_window;   /* main.c: the bytes mapped from 0x80000000 (COLO_MEM_WINDOW_MIN or _WANT) */
/* battlespeed.c: what a battle hook says is animating */
#define COLO_ANIM_SEQUENCE 1   /* a move or other sequence: skipped when skipping */
#define COLO_ANIM_BAR 2        /* an HP or EXP bar: always shown */
void colo_fatal(const char* fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
void* colo_fn_host(gptr addr);            /* retail code address -> host function */
gptr colo_low_alloc(u32 size);            /* host memory below 4 GiB, outside MEM1 */
#define COLO_LOW_BASE 0x70000000u         /* its region (Linux and macOS; win32.c has its own) */
#define COLO_LOW_END  0x80000000u
/* os.c: the game threads made so far (OSCreateThread), and the stacks made for them in that region (a thread that has
 * ended hands its stack on to the next), for low_alloc's message when the region is full */
extern unsigned colo_threads_made, colo_thread_stacks_made;
/* The largest file of Pokemon the launcher can hand the game (COLO_POKEMON_PACKS: host/pokemonpacks.c, host/xd/packs.c),
 * in MiB. The file is held in memory as long as the game runs (its models point into it). The launcher reads this
 * line (src/port.js packsFileLimit) and leaves out Replace all models' models, or doesn't start the game, rather than
 * hand over more. */
#define COLO_PACKS_FILE_MIB 2047
/* (iPhone) the numbers that stand for functions with no retail address: above the game's own data (tools/ios_objects.py) */
#define COLO_IOS_FN_BASE 0x2F000000u
const char* colo_fn_name(gptr addr);
const char* colo_fn_sig(gptr addr);       /* its parameter classes when it takes floats */

/* new moves' descriptions broken into lines that fit the game's windows (movedocs.c) */
u32 colo_move_doc_bytes(u32 units);
/* one of the port's message groups joins the game's list, in the font of the group message font_key is in */
int colo_msg_group_join(gptr first, gptr group, u32 font_key, int need_font);
int colo_move_docs_fit(gptr table, u32 rows, u32 row, u32 doc_at, u32 group, u32 first, u32 count,
                       const u8* const* docs, const u16* doc_n, const u16* moves);

/* crash reports (crash.c) */
void colo_ring_add(const char* text);     /* keep log text for a crash report */
void colo_hang_write(const char* text);   /* host/crash.c: a note for the hang file (crash-<time>-hang.log), which Send logs takes */
void colo_gsmem_summary(char* out, size_t n);   /* the game's heap in a line (sdk.c) */
void colo_crash_message(const char* what) __attribute__((noreturn));   /* report and exit */
void colo_crash_mark(u64 addr, u64 size); /* the range a report's memory map should point out */
#ifdef _WIN32
void colo_crash_install(void);            /* the exception handler */
#else
void colo_crash_signal(int sig, siginfo_t* si, void* uc) __attribute__((noreturn));
#endif

/* OS emulation (os.c) */
void colo_os_init(void);
void colo_os_start(void (*entry)(void));
void colo_poll(void);                     /* deliver pending interrupts if enabled */
void colo_defer(void (*fn)(void*), void* arg);   /* run fn(arg) as an interrupt */
void colo_defer_async(void (*fn)(void*), void* arg);   /* a completion callback: may run beside a spinning thread */
void colo_defer_async_first(void (*fn)(void*), void* arg);   /* the same, ahead of those queued (an ARAM transfer's) */
int colo_run_held_interrupt(void (*fn)(void*), void* arg);   /* fn(arg) as an interrupt now, if this thread could take one (os.c) */
void colo_wake_vi(void);
u64 colo_time_ticks(void);
extern int colo_det;   /* COLO_DETERMINISTIC=1: no wall clock (os.c) */
void colo_det_poll(void);   /* a turn of a loop waiting for time to pass */
extern volatile int colo_quit;

/* disc (dvd.c) */
int colo_disc_open(const char* path);
/* 120 fps (vi.c): whether this frame began on a retrace (0 between retraces), and its share of a 60 fps frame (0.5);
 * 1 and 1 at 30 and 60 fps. For host code that counts frames, so it keeps 60 fps's speed. */
int colo_vi_whole_frame(void);
float colo_vi_frame_share(void);
int colo_fps(void);
enum { COLO_FPS_UNLIMITED = 480 };   /* (host/vi.c: eight ticks a retrace, so no more than this) */
void colo_set_fps(int fps);
s64 colo_disc_read(void* dst, u64 off, u64 len);
int colo_fst_find(const char* path, u32* off, u32* len);   /* returns entry number or -1 */
int colo_disc_overlay(int entry, const u8* head, u32 head_n, const u8* tail, u32 tail_n);
int colo_disc_rebuild(int entry, const u8* head, u32 head_n, u32 from, const u8* tail, u32 tail_n);
int colo_disc_add_file(const char* name, const u8* data, u32 n);   /* returns entry number or -1 */
int colo_disc_add_space(const char* name, u32 reserve);             /* a file whose bytes change as the game runs: entry or -1 */
int colo_disc_fill(int entry, const u8* data, u32 n);               /* that file's bytes now (the caller's to keep), 1 or 0 */
u8* colo_lzss_write(const u8* data, u32 n, u32* out_n);            /* the game's LZSS, as an fsys entry holds it (hdmodels.c) */
u8* colo_lzss_read(const u8* stored, u32 n, u32* out_n);            /* and back (NULL if it isn't whole) */
u8* colo_pack_with_size_class(const u8* pkx, u32 n);   /* a converted model with the size class of its size, or NULL (packlooks.c) */
u8* colo_pack_model_hold_tracks(const u8* pkx, u32 n, u32* out_n);   /* a pack model with one-key material tracks held and empty slots 11-15 stood in for (packanims.c), or NULL */
/* the game's own Pokemon with models of their own (packlooks.c): the LOOK chunk, read; each model's archive, made when the
 * game first opens it (handle, its number among the archives, the species, the model) */
typedef u8* (*PackLookArchive)(u16 handle, u32 k, u32 species, const u8* pkx, u32 pkx_n, u32* out_n);
int colo_pack_looks_read(const u8* d, u32 n, int (*taken)(u32 species));
int colo_pack_looks_count(void);
u32 colo_pack_looks_add(u32 first, u16 handles_from, PackLookArchive make);
u16 colo_pack_looks_handle(u32 i);
int colo_pack_looks_open(int entry);
u8* colo_packs_file(void* file, size_t n);   /* the launcher's file of Pokemon, for the game's life, or NULL */
u16 colo_pack_looks_model(u32 id, int shiny, u32 (*model_of)(u32 species), int* own_shiny);
/* the game's own model of a species (Colosseum's numbers), as its disc has it (the running game's pkx layout), the
 * caller's to free, or NULL: for each model's size class and fit (packlooks.c own_fit) */
typedef u8* (*PackLookOwnModel)(u32 species, u32* out_n);
void colo_pack_looks_own_reader(PackLookOwnModel read);
int colo_pack_looks_fit(u32 species, f32* own_m, f32* own_floor, f32* look_m, f32* look_floor);
int colo_pack_forms_read(const u8* d, u32 n);
u32 colo_pack_looks_form(u32 species, u32 form);
u16 colo_pack_looks_form_handle(u32 k, int shiny, int* own_shiny);
/* A form's own CRYS voice in this game's sound table, or 0 to use the species' voice. */
u16 colo_pack_form_voice(u32 species, u32 form);
enum { MEGA_REVEAL_SLOT = 17 };   /* after the 17 standard PKX animation sections */
int colo_pack_form_faces_read(const u8* d, u32 n);
int colo_pack_form_faces_count(void);
const u8* colo_pack_form_face_data(int i, u32* size, u16* species, u16* form);
void colo_pack_form_face_set_id(int i, u32 face_id);
u32 colo_pack_form_face_get_id(int i);
void colo_pack_form_face_set_row(int i, u16 row);
u16 colo_pack_form_face_find(u32 species, u32 form, int shiny);
gptr colo_pack_form_name_find(u32 species, u32 form);
gptr colo_pack_form_name_for_face(u16 face_row);
int colo_pack_form_boxes_read(const u8* d, u32 n);   /* FBOX: forms' PC box pictures (packlooks.c) */
int colo_pack_form_boxes_count(void);
const u8* colo_pack_form_box_body(int i, int s, u32* size, u16* species, u16* form);
const u8* colo_pack_form_box_icon(int i, int s, u8* w, u8* h, u16* species, u16* form);
void colo_pack_form_box_set_id(int i, int s, u32 id);
u32 colo_pack_form_box_get_id(int i, int s);
u32 colo_pack_form_box_find(u32 species, u32 form, int shiny);
enum { FORM_FEMALE = 0x8000 };   /* a female model, in a form's number (host/packlooks.c) */
void colo_hd_models_open(int entry);   /* hdmodels.c */
int colo_fst_entry(int entry, u32* off, u32* len, int* isdir);
const char* colo_fst_name(int entry);
u32 colo_fst_count(void);

/* files carried by a standalone executable (bundle.c, tools/bundle.py) */
int colo_bundle_find(const char* name, u64* off, u64* size);
int colo_bundle_pread(void* dst, u64 off, u64 len);
void* colo_bundle_load(const char* name, size_t* size);
int colo_bundle_list(const char* prefix, void (*cb)(const char* name, void* ctx), void* ctx);

/* printf for game code's x32 va_list (sdk.c) */
int colo_vsnprintf(char* buf, u32 n, const char* fmt, void* va);
/* A host function standing in for a function the game defines with `...` (GSlogWrite, the
 * game's panic): game code calls those with the System V convention on Windows too
 * (tools/befix.py --win64). COLO_GAME_VA_FORMAT(buf, n, fmt) formats its arguments. */
#ifdef _WIN32
int colo_vsnprintf_sysv(char* buf, u32 n, const char* fmt, const void* sysv_va);
#define COLO_GAME_VA __attribute__((sysv_abi))
#define COLO_GAME_VA_FORMAT(buf, n, fmt) do { __builtin_sysv_va_list ap_; __builtin_sysv_va_start(ap_, fmt);     colo_vsnprintf_sysv((buf), (n), (fmt), ap_); __builtin_sysv_va_end(ap_); } while (0)
#else
#define COLO_GAME_VA
#define COLO_GAME_VA_FORMAT(buf, n, fmt) do { va_list ap_; va_start(ap_, fmt); vsnprintf((buf), (n), (fmt), ap_); va_end(ap_); } while (0)
#endif

/* calling a game function by retail address with up to 8 word arguments */
typedef u32 (*colo_fn8)(u32, u32, u32, u32, u32, u32, u32, u32);
static inline u32 colo_call(gptr fn, u32 a, u32 b, u32 c, u32 d)
{
    colo_fn8 f = (colo_fn8)colo_fn_host(fn);
    return f(a, b, c, d, 0, 0, 0, 0);
}
#ifdef __cplusplus
}
#endif
#endif
