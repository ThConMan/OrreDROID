/* iPhone host pieces: what differs from macOS (macos.c, whose stacks and coroutines the iPhone uses as they are).
 *
 * iOS runs no code an app loads, so the game's functions are part of the app (tools/ios_objects.py) and only their
 * own data is placed in the game's window here. A function the game takes the address of, with no retail address to
 * give, gets a number in the window in place of it (COLO_IOS_FN_BASE, host/fn.c).
 *
 * The game is a framework in the app, with everything it needs, SDL too. The app opens the one to play and calls
 * colo_ios_run on the main thread; the launcher has set the variables by then.
 *
 * MEM1's views are made with vm_remap: an app's sandbox may refuse shm_open, and a shared file would be written to
 * the phone's storage as the game plays. */
#include "colo.h"
#if COLO_IOS
#include <dirent.h>
#include <mach/mach.h>
#define SDL_MAIN_HANDLED   /* main is the app's (ios/app/OrreiOS.m) */
#include <SDL.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* ---------------------------------------------------------------- the game's data */
typedef struct { u8 ident[16]; u16 type, machine; u32 version; u64 entry, phoff, shoff; u32 flags; u16 ehsize, phentsize, phnum, shentsize, shnum, shstrndx; } Elf64Ehdr;
typedef struct { u32 type, flags; u64 offset, vaddr, paddr, filesz, memsz, align; } Elf64Phdr;

/* build/ios/data.elf, linked at its place in the window */
__asm__(".section __TEXT,__const\n.p2align 4\n.globl _colo_ios_data\n_colo_ios_data:\n.incbin \"data.elf\"\n"
        ".globl _colo_ios_data_end\n_colo_ios_data_end:\n.byte 0\n.text\n");
extern const u8 colo_ios_data[], colo_ios_data_end[];

u64 colo_game_lo, colo_game_hi;   /* no separate image: the game's code is the app's */

static void reserve(u64 at, u64 size, int prot, const char* what)
{
    if (colo_mmap_noreplace((void*)(uintptr_t)at, size, prot, MAP_PRIVATE | MAP_ANON, -1, 0) != (void*)(uintptr_t)at)
        colo_fatal("cannot map %s at %llx: %s", what, at, strerror(errno));
}

void colo_macos_load_game(void)
{
    reserve(COLO_BASE + COLO_LOW_BASE, COLO_LOW_END - COLO_LOW_BASE, PROT_NONE, "the game's stacks");
    const u64 size = (u64)(colo_ios_data_end - colo_ios_data);
    const Elf64Ehdr* eh = (const Elf64Ehdr*)colo_ios_data;
    if (size < sizeof *eh || memcmp(eh->ident, "\x7f" "ELF", 4) || eh->phoff + (u64)eh->phnum * eh->phentsize > size)
        colo_fatal("the game's data is damaged");
    const Elf64Phdr* ph = (const Elf64Phdr*)(colo_ios_data + eh->phoff);
    u64 lo = ~0ull, hi = 0;
    for (int i = 0; i < eh->phnum; i++) {
        if (ph[i].type != 1 || !ph[i].memsz) continue;   /* PT_LOAD */
        if (ph[i].vaddr < lo) lo = ph[i].vaddr;
        if (ph[i].vaddr + ph[i].memsz > hi) hi = ph[i].vaddr + ph[i].memsz;
    }
    lo &= ~0x3FFFull; hi = (hi + 0x3FFF) & ~0x3FFFull;
    if (lo < COLO_BASE || lo >= hi || hi > COLO_BASE + COLO_IOS_FN_BASE) colo_fatal("the game's data is at %llx-%llx", lo, hi);
    reserve(lo, hi - lo, PROT_READ | PROT_WRITE, "the game's data");
    for (int i = 0; i < eh->phnum; i++) {
        if (ph[i].type != 1 || !ph[i].memsz) continue;
        if (ph[i].offset + ph[i].filesz > size) colo_fatal("the game's data is cut short");
        memcpy((void*)(uintptr_t)ph[i].vaddr, colo_ios_data + ph[i].offset, ph[i].filesz);
    }
}

/* ---------------------------------------------------------------- MEM1 */
static int view(vm_address_t memory, u64 at, u32 from, u32 size)
{
    vm_address_t where = (vm_address_t)at;
    vm_prot_t current, maximum;
    /* VM_FLAGS_FIXED without VM_FLAGS_OVERWRITE: refused where something is mapped */
    return vm_remap(mach_task_self(), &where, size, 0, VM_FLAGS_FIXED, mach_task_self(), memory + from, FALSE,
                    &current, &maximum, VM_INHERIT_NONE) == KERN_SUCCESS;
}

void colo_ios_map_memory(void)
{
    const u32 size = COLO_MEM_WINDOW_WANT;
    vm_address_t memory = 0;
    if (vm_allocate(mach_task_self(), &memory, size, VM_FLAGS_ANYWHERE) != KERN_SUCCESS) colo_fatal("cannot create MEM1");
    if (!view(memory, COLO_BASE + MEM1_BASE, 0, size)) colo_fatal("cannot map MEM1 at 0x80000000");
    colo_mem_window = size;
    if (!view(memory, COLO_BASE + 0xC0000000u, 0, size)) colo_log("warning: no uncached view of MEM1\n");
    if (!view(memory, COLO_BASE + 0x10000, 0x10000, size - 0x10000)) colo_log("warning: no physical view of MEM1\n");
    /* where the game's 64-bit address arithmetic lands outside the window (main.c) */
    static const u64 mirrors[] = { COLO_BASE - 0x80000000ull, COLO_BASE - 0x40000000ull, COLO_BASE + 0x100000000ull };
    for (size_t i = 0; i < sizeof mirrors / sizeof mirrors[0]; i++)
        if (!view(memory, mirrors[i], 0, size)) colo_log("warning: no mirror of MEM1 at %llx\n", mirrors[i]);
}

/* ---------------------------------------------------------------- the app's files */
/* Everything the player can reach is in the app's folder in Files: the disc image, settings.txt, saves and logs */
static void read_settings(void)
{
    FILE* f = fopen("settings.txt", "r");
    if (!f) return;
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char* value = strchr(line, '=');
        if (!value || (strncmp(line, "COLO_", 5) && strncmp(line, "SMS_", 4))) continue;
        *value++ = 0;
        setenv(line, value, 0);   /* (what the launcher sets is the launcher's) */
    }
    fclose(f);
}

static void find_disc(void)
{
    if (getenv("COLO_DISC") && access(getenv("COLO_DISC"), R_OK) == 0) return;
    DIR* d = opendir(".");
    if (!d) return;
    for (struct dirent* e; (e = readdir(d)) != NULL;) {
        const char* dot = strrchr(e->d_name, '.');
        if (e->d_name[0] == '.' || !dot || (strcasecmp(dot, ".iso") && strcasecmp(dot, ".gcm"))) continue;
        char id[6] = "";
        FILE* f = fopen(e->d_name, "rb");
        if (!f) continue;
        const int ours = fread(id, 1, sizeof id, f) == sizeof id && !memcmp(id, GAME_ID, sizeof id);
        fclose(f);
        if (ours) { setenv("COLO_DISC", e->d_name, 1); break; }
    }
    closedir(d);
}

static void prepare(void)
{
    char documents[1024], cache[1100];
    const char* home = getenv("HOME");
    snprintf(documents, sizeof documents, "%s/Documents", home ? home : ".");
    snprintf(cache, sizeof cache, "%s/Library/Caches/gx-programs.bin", home ? home : ".");
    mkdir(documents, 0755);
    if (chdir(documents) == 0) {
        rename("log.txt", "log-previous.txt");
        if (freopen("log.txt", "w", stderr)) setvbuf(stderr, NULL, _IONBF, 0);
    }
    setenv("XDG_DATA_HOME", documents, 1);    /* saves (card.c) */
    setenv("XDG_STATE_HOME", documents, 1);   /* crash reports (crash.c) */
    setenv("SMS_GX_SHADER_CACHE", cache, 0);
    read_settings();
    static const char* const defaults[][2] = {
        {"SMS_GX_SCALE", "2"}, {"SMS_ANISO", "4"}, {"COLO_FPS", "30"}, {"COLO_WIDESCREEN", "auto"},
    };
    for (size_t i = 0; i < sizeof defaults / sizeof defaults[0]; i++) setenv(defaults[i][0], defaults[i][1], 0);
    const char* overlay = getenv("SMS_OVERLAY");   /* the launcher's switch: here it is the live stats, not the keyboard's page */
    if (overlay && !strcmp(overlay, "1")) setenv("COLO_STATS", "1", 0);
    unsetenv("SMS_OVERLAY");
    setenv("SMS_GX_BACKEND", "metal", 1);   /* the only one built for iOS */
    find_disc();
}

/* the app's (ios/app/OrreiOS.m) */
typedef struct { void (*tap)(void); void (*ended)(int code); void (*phone)(int* battery, int* heat);
                 int (*launcher)(void); void (*over)(void); int (*away)(void); void (*rest)(void); void (*safe)(int* top, int* bottom); } OrreShell;
static OrreShell shell;

/* a touch control was pressed (touch.c): the phone taps the thumb */
void colo_ios_tap(void) { if (shell.tap) shell.tap(); }

/* The launcher over the game (touch.c), which stands still inside this: the player goes back to it, or ends it. An ended one
 * stays as it is, never to run again: there is no taking a game's threads and memory apart, and the launcher needs little */
void colo_ios_launcher(int over)
{
    if (!shell.launcher || !shell.over) { if (over) exit(0); return; }
    if (!over && !shell.launcher()) return;
    colo_quit = 1;   /* (its clock and checks stop) */
    { extern void colo_gba_shutdown(void); colo_gba_shutdown(); }   /* (writes the GBA's saves, as at exit) */
    fflush(NULL);
    shell.over();
    exit(0);
}

/* A call, Control Center, the app switcher, another app: the game stands still from when the app is no longer in front
 * until it is again. iOS stops the whole app only some seconds after it has gone, and the game would play on meanwhile */
int colo_ios_asleep(void) { return shell.away && shell.away(); }
void colo_ios_sleep(void) { if (colo_ios_asleep()) shell.rest(); }

/* the room the phone's camera and home bar need when it is held upright, in pixels (touch.c) */
void colo_ios_safe(int* top, int* bottom) { if (shell.safe) shell.safe(top, bottom); }

/* for the live stats (touch.c): the processor's use since the last call as percent of one core, the app's memory in MB, the
 * battery's percent, and how hot the phone is (0 to 3); below 0 what is not known */
void colo_ios_phone(int out[4])
{
    static double used_then, then;
    struct rusage r;
    struct timespec t;
    if (!getrusage(RUSAGE_SELF, &r) && !clock_gettime(CLOCK_MONOTONIC, &t)) {
        const double used = (double)(r.ru_utime.tv_sec + r.ru_stime.tv_sec) + (double)(r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1e6;
        const double now = (double)t.tv_sec + (double)t.tv_nsec / 1e9;
        if (then > 0 && now > then) out[0] = (int)((used - used_then) * 100 / (now - then) + 0.5);
        used_then = used; then = now;
    }
    task_vm_info_data_t m;
    mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&m, &n) == KERN_SUCCESS) out[1] = (int)(m.phys_footprint >> 20);
    if (shell.phone) shell.phone(&out[2], &out[3]);
}

/* The game ends by exit, from more than one place. Registered before any of the game's own, this runs after them all,
 * and the app ends here: what would come next is the end of Node's library, under its running threads */
static void last(void)
{
    fflush(NULL);
    if (shell.ended) shell.ended(0);
    _exit(0);
}

#ifdef COLO_SIM
/* tools/ios_sim.sh: no disc may go where the simulator runs, so this stands for the game: its window, over the launcher's,
 * drawn and fed events for a few seconds, then the end of a game */
static void shell_test(void)
{
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER)) colo_fatal("SDL: %s", SDL_GetError());
    SDL_Window* w = SDL_CreateWindow("test", 0, 0, 0, 0, SDL_WINDOW_FULLSCREEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_METAL);
    SDL_Renderer* r = w ? SDL_CreateRenderer(w, -1, SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!r) colo_fatal("no window: %s", SDL_GetError());
    int wide, high, events = 0, frames = 0;
    SDL_GetRendererOutputSize(r, &wide, &high);
    colo_log("shell test: a window of %dx%d\n", wide, high);
    { int phone[4]; colo_ios_phone(phone); }   /* (the first only asks) */
    for (; frames < 1500; frames++) {
        for (SDL_Event e; SDL_PollEvent(&e); events++) if (events < 60) colo_log("event %#x\n", e.type);
        int w_now, h_now;
        SDL_GetRendererOutputSize(r, &w_now, &h_now);
        if (w_now != wide || h_now != high) {
            int top = 0, bottom = 0;
            wide = w_now; high = h_now;
            colo_ios_safe(&top, &bottom);
            colo_log("shell test: turned, %dx%d, %d at the top and %d at the bottom are the phone's\n", wide, high, top, bottom);
        }
        SDL_SetRenderDrawColor(r, 20, 90, 60, 255);
        SDL_RenderClear(r);
        const SDL_Rect box = { wide / 4 + frames % 200, high / 4, wide / 2, high / 2 };
        SDL_SetRenderDrawColor(r, 255, 200, 90, 255);
        SDL_RenderFillRect(r, &box);
        SDL_RenderPresent(r);
        colo_ios_tap();
        if (colo_ios_asleep()) { colo_log("shell test: not in front\n"); colo_ios_sleep(); colo_log("shell test: in front\n"); }
        if (frames == 120) { colo_log("shell test: to the launcher\n"); colo_ios_launcher(0); colo_log("shell test: back\n"); }
    }
    int phone[4] = {-1, -1, -1, -1};
    colo_ios_phone(phone);
    colo_log("shell test: %d frames, %d events; processor %d%%, memory %d MB, battery %d, heat %d\n", frames, events, phone[0], phone[1], phone[2], phone[3]);
    colo_ios_launcher(1);
}
#endif

__attribute__((visibility("default"))) int colo_ios_run(const OrreShell* s)
{
    extern int colo_main(int argc, char** argv);   /* main.c's main */
    static char name[] = "OrreiOS";
    char* args[] = { name, NULL };
    shell = *s;
    atexit(last);
    SDL_SetMainReady();
    SDL_iPhoneSetEventPump(SDL_TRUE);                      /* (what SDL_UIKitRunApp would do) */
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");         /* fingers are the touch controls' (touch.c), not a mouse */
    SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");   /* a swipe from the edge has to be made twice */
    prepare();
#ifdef COLO_SIM
    if (getenv("COLO_SHELL_TEST")) shell_test();
#endif
    if (!getenv("COLO_DISC")) {
        colo_log("no " GAME_ID " disc image in the app's folder\n");
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, GAME_NAME,
                                 "Put your " GAME_NAME " (" GAME_ID ") .iso in OrreiOS's folder in Files, then open OrreiOS again.", NULL);
        exit(1);
    }
    exit(colo_main(1, args));
}
#endif
