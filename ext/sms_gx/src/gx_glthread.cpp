// The GL thread and its command queue (see gx_glthread.h).
#include "gx_glthread.h"
#include "gx_internal.h"

#include <stdlib.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif
#ifndef _WIN32
#include <pthread.h>
#endif
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace gx {
namespace glt {

namespace {

// The queue is a ring of commands: a 16-byte header, then the payload. The
// producer and the consumer count bytes from the start (positions are the
// counts modulo the ring's size); a header with no function skips to the
// ring's start.
struct Header {
    Thunk fn;
    uint32_t size;  // header and payload, a multiple of 16
};
static_assert(sizeof(Header) <= 16, "command headers take 16 bytes");

const size_t kRing = size_t(16) << 20;  // a frame queues ~150 KiB; uploads up to kMaxInline
uint8_t* s_ring = nullptr;
uint64_t s_head = 0;                  // producer: bytes written
uint64_t s_reserved = 0;              // producer: end of the command being written
std::atomic<uint64_t> s_published{0};  // the commands before this are complete
std::atomic<uint64_t> s_tail{0};       // consumer: bytes done (the space before is free)
std::atomic<bool> s_running{false};
std::atomic<bool> s_quit{false};
thread_local bool t_onGl = false;
std::thread* s_thread = nullptr;
// The GL thread, for the host's stuck check to say where it is (sms_gx_gl_thread): on Windows a handle that can
// suspend it and read its registers, elsewhere its pthread_t; 0 before it runs
std::atomic<uintptr_t> s_glNative{0};

// Sleeping: the GL thread sleeps as soon as it runs out of commands, and the
// game's thread wakes it once commands worth kWakeBytes have collected, or at
// once when it needs an answer, so a frame wakes it a few times rather than
// keeping it spinning. The game's thread spins for a moment before it blocks.
const uint64_t kWakeBytes = 32u << 10;
uint64_t s_wokenAt = 0;  // producer: s_head when the GL thread was last woken
std::mutex s_mtx;
std::condition_variable s_glCv, s_mainCv;
std::atomic<bool> s_glSleeping{false}, s_mainSleeping{false};

inline void relax() {
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#elif defined(__aarch64__)
    __asm__ __volatile__("yield");
#endif
}

void wakeGl() {
    s_wokenAt = s_head;
    if (s_glSleeping.load()) {
        std::lock_guard<std::mutex> l(s_mtx);
        s_glCv.notify_one();
    }
}

void wakeMain() {
    if (s_mainSleeping.load()) {
        std::lock_guard<std::mutex> l(s_mtx);
        s_mainCv.notify_all();
    }
}

// The driver call the GL thread is in, when it is one that may not come back
// soon (busy, Busy), for a long wait to name.
std::atomic<const char*> s_busy{nullptr};

#ifdef _WIN32
// Windows hands a message one thread sends another's window (SendMessage)
// only when the window's thread takes its messages, and the sender waits until
// it has. The driver's swapchain calls on the GL thread can send some: NVIDIA's
// Vulkan presents a window through DXGI, which sends its window messages as a
// swapchain is made or resized, and the swapchain is made again when the
// window changes (another window comes in front, focus goes elsewhere,
// fullscreen gives way). The window's thread is the game's, and here it waits
// for the GL thread: each would wait for the other for ever, the picture held
// while the sound plays on, and Windows takes the window as Not Responding
// (closed from there, the game exits with 0xCFFFFFFF). So a wait takes the
// messages sent to its thread's windows as it goes, as macOS's runs the main
// run loop. Only those: what is in the queue is the next pump's.
//
// It takes them without looking at the queue: a thread that waits in SendMessageTimeout for another thread's window
// takes the messages sent to its own thread meanwhile (SMTO_NORMAL), and a message-only window on a thread of its
// own answers at once. From Dec 4 to Dec 13 this was a PeekMessage filtered to sent messages, every millisecond of a
// wait. Windows takes the window of a thread that keeps looking at its queue with a filter as Not Responding, though
// its pumps take every message each frame (see leftPressProc, gx_platform.cpp: the ghost window, player reports
// 33249854, 73195553 and 89636190).
static std::atomic<HWND> s_answerer{nullptr};   // the message-only window that answers (nullptr: none made)
static DWORD WINAPI answererMain(void* ready) {
    const HWND w = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    s_answerer.store(w);
    SetEvent(static_cast<HANDLE>(ready));
    MSG m;
    while (w && GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
    return 0;
}
void takeSentMessages() {
    static bool tried = false;   // (only the game's thread waits here)
    if (!tried) {
        tried = true;
        if (HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr)) {
            if (HANDLE t = CreateThread(nullptr, 64 * 1024, answererMain, ready, 0, nullptr)) {
                WaitForSingleObject(ready, 2000);
                CloseHandle(t);
            }
            CloseHandle(ready);
        }
        if (!s_answerer.load()) logmsg("window: no window to wait on for the messages sent to the game's window");
    }
    DWORD_PTR r;
    if (const HWND w = s_answerer.load()) SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_NORMAL, 100, &r);
}
#endif

// sms_gx_set_wait_callback: the host's, for a long wait. The game's thread
// stands still while it waits here, and with it the interrupts the host
// delivers on it: the sound's, every 5 ms, and the sound stopped until a
// shader compiled at a draw was done (the swap waits for it too). The host
// takes them in cb (host/audio.c), as the console's sound would go on beside
// a busy game. Not on the GL thread, which never waits here, nor inside cb.
void (*s_waitCb)(int) = nullptr;
thread_local bool t_inWaitCb = false;
struct LongWait {
    double t0, next = 0;
    bool called = false;
    void poll() {
        void (*cb)(int) = s_waitCb;
        if (!cb || t_inWaitCb) return;
        const double now = monoSeconds();
        if (now - t0 < 0.005 || now < next) return;
        next = now + 0.002;
        called = true;
        t_inWaitCb = true;
        cb(0);
        t_inWaitCb = false;
    }
    ~LongWait() {
        if (!called) return;
        t_inWaitCb = true;
        s_waitCb(1);
        t_inWaitCb = false;
    }
};

// Waits until cond() holds. On macOS's main thread the wait also runs the
// main run loop: SDL makes the GL thread's swap call into the main thread
// (dispatch_sync) after the window changed size. On Windows it takes the
// messages sent to the thread's windows (takeSentMessages). A wait of 5 s, 10,
// 20... is logged, with the driver call the GL thread is in. A wait of 5 ms
// runs the host's wait callback (LongWait). A wait of a second takes the
// window's messages from then on (pumpWhileWaiting, gx_platform.cpp).
double s_waited = 0;  // seconds the game's threads waited for the GL thread
std::atomic<double> s_waitingSince{0};  // when the wait under way began (0: none), for the host's stuck check

// Report 3dae8da9 (Dec 10, Colosseum, OpenGL on Intel HD Graphics 610): the
// game's thread waited for the GL thread's swap 6 to 50 s at a time, five times
// over, taking only the messages sent to its window, and Windows took the
// window as Not Responding each time (a window's thread must take its posted
// messages, the mouse's and the keyboard's, within 5 s); the player closed it
// from there (0xCFFFFFFF). The game's thread is the window's, so a wait that
// has gone on a second takes all its messages, every 10 ms, as a pump does: the
// window moves, closes (the quit prompt comes once the wait is over) and
// answers, and a driver that waits for the window's thread to take them gets
// them. Not inside the wait callback, which may not take the window's messages.
const double kPumpAfter = 1.0, kPumpEvery = 0.010;

template <class C> void mainWait(const C& cond) {
    if (cond()) return;
    const double t0 = monoSeconds();
    struct Timed {
        double t0;
        bool outer;
        ~Timed() {
            s_waited += monoSeconds() - t0;
            if (outer) s_waitingSince.store(0);
        }
    } timed{t0, s_waitingSince.load() == 0};
    if (timed.outer) s_waitingSince.store(t0);
    wakeGl();  // what is queued must run
    for (int i = 0; i < 4000; i++) {  // ~0.1 ms
        if (cond()) return;
        relax();
    }
    LongWait longWait{t0};
#ifdef __APPLE__
    if (pthread_main_np()) {
        while (!cond()) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.0002, true);
            longWait.poll();
        }
        return;
    }
#endif
    double tell = 5;  // seconds waited when the wait is logged next
    double pumpAt = t0 + kPumpAfter;
    std::unique_lock<std::mutex> l(s_mtx);
    s_mainSleeping.store(true);
    while (!cond()) {
        s_mainCv.wait_for(l, std::chrono::milliseconds(1));
        l.unlock();  // (what the window does with a message may queue GL work)
#ifdef _WIN32
        takeSentMessages();
#endif
        longWait.poll();
        if (!t_inWaitCb && monoSeconds() >= pumpAt) {
            pumpWhileWaiting();
            pumpAt = monoSeconds() + kPumpEvery;
        }
        l.lock();
        if (monoSeconds() - t0 >= tell) {
            const char* in = s_busy.load();
            l.unlock();
            logmsg("GL thread: the game has waited %.0f s for it, %s%s", tell, in ? "in " : "not in a driver call that waits",
                   in ? in : "");
            l.lock();
            tell *= 2;
        }
    }
    s_mainSleeping.store(false);
}

void threadMain(void (*bind)(void*), void* arg, std::atomic<int>* ready) {
    t_onGl = true;
#ifdef _WIN32
    s_glNative.store(reinterpret_cast<uintptr_t>(
        OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, GetCurrentThreadId())));
#else
    s_glNative.store(uintptr_t(pthread_self()));
#endif
    bind(arg);
    signalFlag(*ready);
    uint64_t tail = s_tail.load();
    for (;;) {
        uint64_t pub = s_published.load(std::memory_order_acquire);
        if (tail == pub) {
            if (s_quit.load()) break;
            bool more = false;
            for (int i = 0; i < 64 && !more; i++) {
                relax();
                more = s_published.load(std::memory_order_acquire) != tail;
            }
            if (!more) {
                std::unique_lock<std::mutex> l(s_mtx);
                s_glSleeping.store(true);
                while (s_published.load(std::memory_order_acquire) == tail && !s_quit.load())
                    s_glCv.wait_for(l, std::chrono::milliseconds(2));
                s_glSleeping.store(false);
            }
            continue;
        }
        while (tail != pub) {
            Header* h = reinterpret_cast<Header*>(s_ring + tail % kRing);
            if (h->fn) h->fn(reinterpret_cast<uint8_t*>(h) + 16);
            tail += h->size;
            s_tail.store(tail, std::memory_order_release);
        }
        wakeMain();  // a producer may wait for space
    }
}

bool enabled() {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("SMS_GX_GL_THREAD");
        on = !(e && e[0] == '0');
#if defined(_WIN32) && !defined(_WIN64)
        on = 0;  // the proxies do not follow 32-bit Windows' __stdcall GL entry points
#endif
    }
    return on != 0;
}

void stopAtExit() { stop(); }

}  // namespace

bool active() { return s_running.load(std::memory_order_relaxed); }
double waitedSeconds() { return s_waited; }
const char* busy(const char* what) { return s_busy.exchange(what); }
const char* busyNow() { return s_busy.load(); }
static std::atomic<long long> s_spent[SPENT_KINDS];
Spent::Spent(int k) : kind(k), t0(gx::monoSeconds()) {}
Spent::~Spent() { s_spent[kind].fetch_add((long long)((gx::monoSeconds() - t0) * 1e9), std::memory_order_relaxed); }
bool onGlThread() { return t_onGl || !s_running.load(std::memory_order_relaxed); }

void* reserve(Thunk fn, size_t bytes) {
    const size_t total = 16 + align16(bytes);
    if (total > kRing / 2) fatal("GL thread: a %zu-byte command does not fit its queue", bytes);
    size_t at = size_t(s_head % kRing);
    const size_t pad = at + total > kRing ? kRing - at : 0;  // the command does not fit before the end: wrap
    mainWait([&] { return s_head + pad + total - s_tail.load(std::memory_order_acquire) <= kRing; });
    if (pad) {
        Header* w = reinterpret_cast<Header*>(s_ring + at);
        w->fn = nullptr;
        w->size = uint32_t(pad);
        s_head += pad;
        at = 0;
    }
    Header* h = reinterpret_cast<Header*>(s_ring + at);
    h->fn = fn;
    h->size = uint32_t(total);
    s_reserved = s_head + total;
    return s_ring + at + 16;
}

void publish() {
    s_head = s_reserved;
    s_published.store(s_head, std::memory_order_release);
    if (s_head - s_wokenAt >= kWakeBytes) wakeGl();
}

void waitFlag(const std::atomic<int>& done) {
    mainWait([&] { return done.load(std::memory_order_acquire) != 0; });
}

void signalFlag(std::atomic<int>& done) {
    done.store(1, std::memory_order_release);
    wakeMain();
}

void finish() {
    if (!s_running.load() || t_onGl) return;
    const uint64_t upto = s_head;
    mainWait([&] { return s_tail.load(std::memory_order_acquire) >= upto; });
}

bool start(void (*bind)(void*), void* arg) {
    if (s_running.load() || !enabled()) return false;
    if (!s_ring) {
        s_ring = static_cast<uint8_t*>(malloc(kRing));
        if (!s_ring) return false;
    }
    s_quit.store(false);
    std::atomic<int> ready(0);
    s_thread = new std::thread(threadMain, bind, arg, &ready);
    // until the GL thread runs, this thread still counts as the GL thread (the
    // wait runs macOS's main run loop: SDL may make the GL thread's
    // MakeCurrent call into it)
    waitFlag(ready);
    s_running.store(true);
    static bool atExit = false;
    if (!atExit) {
        atExit = true;
        atexit(stopAtExit);
    }
    logmsg("GL thread running");
    return true;
}

void stop() {
    // exit() can come on the GL thread too (a driver giving up): it cannot
    // wait for itself, and the process ends anyway
    if (!s_running.load() || t_onGl) return;
    finish();
    s_quit.store(true);
    wakeGl();
    s_thread->join();
    delete s_thread;
    s_thread = nullptr;
    const uintptr_t native = s_glNative.exchange(0);
#ifdef _WIN32
    if (native) CloseHandle(reinterpret_cast<HANDLE>(native));
#else
    (void)native;
#endif
    s_running.store(false);
}

}  // namespace glt
}  // namespace gx

extern "C" void sms_gx_set_wait_callback(void (*cb)(int ended)) { gx::glt::s_waitCb = cb; }

// For the host's stuck check (host/os.c): how long the game's thread has been waiting for the GL thread now (0: it
// isn't), and the GL thread (on Windows a HANDLE that can suspend it and read its registers, elsewhere its pthread_t;
// 0: none), so a report says where the GL thread is too. Report 3dae8da9 showed only the game's thread, waiting.
extern "C" double sms_gx_gl_wait_now(void) {
    const double since = gx::glt::s_waitingSince.load();
    return since > 0 ? gx::monoSeconds() - since : 0;
}
extern "C" long long sms_gx_spent(int kind) { return gx::glt::s_spent[kind].load(std::memory_order_relaxed); }
extern "C" void sms_gx_spend(int kind, double seconds) { gx::glt::s_spent[kind].fetch_add((long long)(seconds * 1e9), std::memory_order_relaxed); }
extern "C" const char* sms_gx_gl_busy(void) { return gx::glt::busyNow(); }
extern "C" uintptr_t sms_gx_gl_thread(void) { return gx::glt::s_running.load() ? gx::glt::s_glNative.load() : 0; }
