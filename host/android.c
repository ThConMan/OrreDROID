#include "colo.h"
#if COLO_ANDROID
#include <SDL.h>
#include <android/choreographer.h>
#include <android/log.h>
#include <android/looper.h>
#include <dlfcn.h>
#include <elf.h>
#include <errno.h>
#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#include "aarch64_context.inc"
#include "android_log.h"

#if COLO_XD
void colo_android_xd_halt_init(void) __asm__("_Z13GSgfxHaltInitv");
void colo_android_xd_halt_init(void) { }
#endif

/* The native library contains code compiled ahead of time. Only guest data
 * is copied to its original address in the game's virtual memory window. */
__asm__(".section .rodata.colo_data,\"a\",%progbits\n.p2align 4\n"
        "colo_data:\n.incbin \"data.elf\"\ncolo_data_end:\n.text\n");
extern const u8 colo_data[], colo_data_end[];

void colo_android_load_data(void)
{
    const size_t size = (uintptr_t)colo_data_end - (uintptr_t)colo_data;
    const Elf64_Ehdr* header = (const Elf64_Ehdr*)colo_data;
    if (size < sizeof *header || memcmp(header->e_ident, ELFMAG, SELFMAG)
        || header->e_ident[EI_CLASS] != ELFCLASS64 || header->e_machine != EM_AARCH64
        || header->e_phentsize != sizeof(Elf64_Phdr) || header->e_phoff > size
        || header->e_phnum > (size - header->e_phoff) / sizeof(Elf64_Phdr))
        colo_fatal("the game's Android data is damaged");

    const Elf64_Phdr* ph = (const Elf64_Phdr*)(colo_data + header->e_phoff);
    u64 lo = UINT64_MAX, hi = 0;
    const u64 limit = COLO_BASE + COLO_IOS_FN_BASE;
    for (unsigned i = 0; i < header->e_phnum; ++i) {
        const Elf64_Phdr* seg = &ph[i];
        if (seg->p_type != PT_LOAD || !seg->p_memsz) continue;
        if (seg->p_vaddr < COLO_BASE || seg->p_vaddr >= limit || seg->p_memsz > limit - seg->p_vaddr
            || seg->p_offset > size || seg->p_filesz > size - seg->p_offset || seg->p_filesz > seg->p_memsz)
            colo_fatal("the game's Android data segment is damaged");
        if (seg->p_vaddr < lo) lo = seg->p_vaddr;
        if (seg->p_vaddr + seg->p_memsz > hi) hi = seg->p_vaddr + seg->p_memsz;
    }
    if (lo >= hi) colo_fatal("the game's Android data has no loadable segment");

    const u64 page = (u64)sysconf(_SC_PAGESIZE);
    lo &= ~(page - 1);
    hi = (hi + page - 1) & ~(page - 1);
    void* at = (void*)(uintptr_t)lo;
    void* mapped = mmap(at, hi - lo, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (mapped != at) {
        if (mapped != MAP_FAILED) munmap(mapped, hi - lo);
        colo_fatal("cannot map game data at %p", at);
    }
    for (unsigned i = 0; i < header->e_phnum; ++i)
        if (ph[i].p_type == PT_LOAD && ph[i].p_filesz)
            memcpy((void*)(uintptr_t)ph[i].p_vaddr, colo_data + ph[i].p_offset, ph[i].p_filesz);
}

void colo_android_menu(int over)
{
    int choice = 0;
    if (!over) {
        const SDL_MessageBoxButtonData buttons[] = {
            {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Resume"},
            {0, 1, "Close game"},
        };
        const SDL_MessageBoxData menu = {
            .title = "Paused", .message = GAME_NAME,
            .numbuttons = 2, .buttons = buttons,
        };
        if (SDL_ShowMessageBox(&menu, &choice) < 0) return;
    }
    if (over || choice == 1) {
        extern void colo_quitmenu_close_game(void);
        colo_quitmenu_close_game();
    }
}

/* The camera's room at the top and bottom of the screen, in pixels (GameActivity tells it on every change) */
static int safe[2];
JNIEXPORT void JNICALL Java_app_orredroid_GameActivity_cutout(JNIEnv* env, jclass type, jint top, jint bottom)
{
    (void)env; (void)type;
    __atomic_store_n(&safe[0], top, __ATOMIC_RELAXED);
    __atomic_store_n(&safe[1], bottom, __ATOMIC_RELAXED);
}
/* The game is off the screen, where SDL holds it still: not a hang (host/os.c) */
JNIEXPORT void JNICALL Java_app_orredroid_GameActivity_background(JNIEnv* env, jclass type, jboolean on)
{
    (void)env; (void)type;
    extern volatile int colo_background;
    colo_background = on;
}
void colo_android_safe(int* top, int* bottom)
{
    *top = __atomic_load_n(&safe[0], __ATOMIC_RELAXED);
    *bottom = __atomic_load_n(&safe[1], __ATOMIC_RELAXED);
}

void colo_android_tap(void)
{
    JNIEnv* env = SDL_AndroidGetJNIEnv();
    if (!env) return;
    jobject activity = SDL_AndroidGetActivity();
    if (!activity) return;
    jclass type = (*env)->GetObjectClass(env, activity);
    if (type) {
        jmethodID tap = (*env)->GetMethodID(env, type, "touchHaptic", "()V");
        if (tap) (*env)->CallVoidMethod(env, activity, tap);
        (*env)->DeleteLocalRef(env, type);
    }
    (*env)->DeleteLocalRef(env, activity);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
}

static int end_code;

static void record_game_exit(void)
{
    extern void sms_gx_driver_settled(void);
    sms_gx_driver_settled();   /* closed in its first seconds, and not by a crash */
    if (end_code) return;
    FILE* state = fopen(COLO_XD ? ".xd-exit" : ".colosseum-exit", "w");
    if (state) fclose(state);
}

/* The game ends by exit, from more than one place. Registered before any of the game's own, this runs after them all (the
 * saves, the shaders kept): what would come next is the end of the system's own graphics threads' locks, under those
 * threads, which stopped the app with an abort (AYN Thor) */
static void last(void)
{
    fflush(NULL);
    _exit(end_code);
}

/* The screen's refreshes, for the clock that follows them (host/displayclock.h). Android 13 and later say when a frame
 * must be ready to be shown at the next one, which is what matters; before that, the refresh itself. */
extern void colo_display_refresh(int64_t t);
static void (*post_vsync)(AChoreographer*, void (*)(const AChoreographerFrameCallbackData*, void*), void*);
static int64_t (*vsync_deadline)(const AChoreographerFrameCallbackData*, size_t);
static void (*post_frame)(AChoreographer*, void (*)(int64_t, void*), void*);
static void on_vsync(const AChoreographerFrameCallbackData* d, void* c)
{
    colo_display_refresh(vsync_deadline(d, 0));
    post_vsync(c, on_vsync, c);
}
static void on_frame(int64_t t, void* c)
{
    colo_display_refresh(t);
    post_frame(c, on_frame, c);
}
static void* screen_clock(void* p)
{
    (void)p;
    ALooper_prepare(0);
    AChoreographer* c = AChoreographer_getInstance();
    if (!c) return NULL;
    void* lib = dlopen("libandroid.so", RTLD_NOW);
    if (!lib) return NULL;
    post_vsync = (void (*)(AChoreographer*, void (*)(const AChoreographerFrameCallbackData*, void*), void*))dlsym(lib, "AChoreographer_postVsyncCallback");
    vsync_deadline = (int64_t (*)(const AChoreographerFrameCallbackData*, size_t))dlsym(lib, "AChoreographerFrameCallbackData_getFrameTimelineDeadlineNanos");
    post_frame = (void (*)(AChoreographer*, void (*)(int64_t, void*), void*))dlsym(lib, "AChoreographer_postFrameCallback64");
    if (post_vsync && vsync_deadline) post_vsync(c, on_vsync, c);
    else if (post_frame) post_frame(c, on_frame, c);
    else return NULL;   /* (before Android 10: the clock runs by itself) */
    for (;;) ALooper_pollOnce(-1, NULL, NULL, NULL);
}

int SDL_main(int argc, char** argv)
{
    atexit(last);
    extern int colo_main(int argc, char** argv);
    if (argc < 5 || chdir(argv[2]) != 0) {
        __android_log_print(ANDROID_LOG_ERROR, "OrreDROID", "Cannot open game data folder: %s", strerror(errno));
        return 1;
    }
    char logfile[1024];
    snprintf(logfile, sizeof logfile, "%s/game.log", argv[4]);
    orre_log_to(logfile, 0);
    for (int i = 5; i + 1 < argc; i += 2)
        if (!strncmp(argv[i], "COLO_", 5) || !strncmp(argv[i], "SMS_", 4)) setenv(argv[i], argv[i + 1], 1);
    setenv("XDG_DATA_HOME", argv[2], 1);
    setenv("XDG_STATE_HOME", argv[2], 1);
    setenv("XDG_CACHE_HOME", argv[3], 1);
    setenv("SMS_GX_BACKEND", "vulkan", 1);
    setenv("SMS_FULLSCREEN", "1", 1);   /* no status bar over the picture, nor a strip kept for the camera */
    setenv("SMS_FULLSCREEN_TYPE", "desktop", 1);
    setenv("SMS_GX_SHADER_WARMUP", "1", 1);   /* (gx_shader.cpp shaderWarmupAvailable) */
    char shaders[1024];
    snprintf(shaders, sizeof shaders, "%s/new-shaders.txt", argv[4]);
    setenv("SMS_GX_NEW_SHADERS", shaders, 0);
    setenv("COLO_AUTOSAVE", "1", 0);
    setenv("SMS_GX_SCALE", "2", 0);
    setenv("COLO_WIDESCREEN", "auto", 0);
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "0");
    atexit(record_game_exit);
    pthread_t clock;
    if (pthread_create(&clock, NULL, screen_clock, NULL) == 0) pthread_detach(clock);
    end_code = colo_main(2, argv);
    record_game_exit();
    return end_code;
}
#endif
