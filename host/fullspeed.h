/* Android's processors run as fast as they seem to need to. The game's thread and the renderer's wait on each other many
 * times a frame, so each looks half idle, and a handheld can leave them slow while the game misses its frame rate. So
 * Android is told which two threads make the frames, how long a frame may take and how long it took
 * (APerformanceHint, Android 13; not every device listens), and the two are kept off its slowest kind of core, where
 * three or more others are left. And the log says where each frame's time went, and how fast the cores they were on ran.
 *
 * All of it on the thread that watches for freezes (os.c), which sees every frame: nothing for the game's own to do. */
#include <android/performance_hint.h>
#include <dlfcn.h>
#include <sched.h>
#include <time.h>

enum { FS_THREADS = 6 };
static struct {
    struct { int32_t t; double cpu, used; } game[FS_THREADS];   /* those of the game's threads that ran, one at a time */
    int games;
    uintptr_t gl_thread; int32_t gl; double gl_cpu, gl_used;
    double gpu, waited;
    int frames;
    APerformanceHintManager* (*manager)(void);
    APerformanceHintSession* (*create)(APerformanceHintManager*, const int32_t*, size_t, int64_t);
    int (*target)(APerformanceHintSession*, int64_t);
    int (*actual)(APerformanceHintSession*, int64_t);
    void (*close)(APerformanceHintSession*);
    APerformanceHintSession* session;
    int32_t tids[2];
    int64_t goal;
    int off, told, tries;
    int32_t placed[2];
    double looked, mhz, most; int looks;   /* the cores' speeds, once a second */
} fs;

/* the processor time a thread has had, by its number: one that has ended has none, where asking by its pthread_t would
 * stop the app */
static double fs_cpu(int32_t t)
{
    struct timespec s;
    if (t <= 0 || clock_gettime((clockid_t)(~(unsigned)t << 3 | 6), &s)) return -1;
    return (double)s.tv_sec + s.tv_nsec / 1e9;
}

static long fs_number(const char* path)
{
    FILE* f = fopen(path, "r"); long v = -1;
    if (f) { if (fscanf(f, "%ld", &v) != 1) v = -1; fclose(f); }
    return v;
}

static long fs_core(int cpu, const char* what)
{
    char path[96];
    snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/%s", cpu, what);
    return fs_number(path);
}

/* every core but the slowest kind, for these two threads; nothing where the cores are alike, or few are faster */
static void fs_place(const int32_t* tids)
{
    if (tids[0] == fs.placed[0] && tids[1] == fs.placed[1]) return;
    fs.placed[0] = tids[0]; fs.placed[1] = tids[1];
    const char* e = getenv("COLO_FAST_CORES");   /* testing: 0 anywhere, n as if the first n were slow */
    const int slow = e ? atoi(e) : 0;
    long most[32], low = 0;
    int n = 0, fast = 0;
    for (; n < 32 && (most[n] = fs_core(n, "cpuinfo_max_freq")) > 0; n++) if (!low || most[n] < low) low = most[n];
    cpu_set_t set; CPU_ZERO(&set);
    for (int i = 0; i < n; i++) if (slow ? i >= slow : most[i] > low) { CPU_SET(i, &set); fast++; }
    if ((e && !strcmp(e, "0")) || fast < 3) return;
    const int ok = !sched_setaffinity(tids[0], sizeof set, &set) & !sched_setaffinity(tids[1], sizeof set, &set);
    static int told;
    if (!told++) colo_log("speed: the game keeps to the %d faster of %d cores%s\n", fast, n, ok ? "" : ": refused");
}

/* how fast the cores these two are on run now */
static void fs_look(const int32_t* tids)
{
    const double now = stuck_now();
    if (now - fs.looked < 1) return;
    fs.looked = now;
    for (int i = 0; i < 2; i++) {
        char path[64], line[512]; int cpu = -1;
        snprintf(path, sizeof path, "/proc/self/task/%d/stat", tids[i]);
        FILE* f = fopen(path, "r");
        if (!f) continue;
        const char* at = fgets(line, sizeof line, f) ? strrchr(line, ')') : NULL;
        fclose(f);
        for (int k = 0; at && k < 37; k++) at = strchr(at + 1, ' ');   /* the 39th: the core it last ran on */
        if (at) cpu = atoi(at + 1);
        const long mhz = cpu >= 0 ? fs_core(cpu, "scaling_cur_freq") : -1, most = cpu >= 0 ? fs_core(cpu, "cpuinfo_max_freq") : -1;
        if (mhz > 0 && most > 0) { fs.mhz += mhz / 1000.0; fs.most += most / 1000.0; fs.looks++; }
    }
}

static void fs_hint(double held, double busy)
{
    int top = 0;
    for (int i = 1; i < fs.games; i++) if (fs.game[i].used > fs.game[top].used) top = i;
    const int32_t tids[2] = {fs.game[top].t, fs.gl};
    if (tids[0] <= 0 || tids[1] <= 0) return;
    if (fs.frames == 240) fs_place(tids);
    fs_look(tids);
    if (fs.off) return;
    if (!fs.manager) {
        const char* e = getenv("COLO_SPEED_HINT");   /* 0: without (testing) */
        void* lib = e && !strcmp(e, "0") ? NULL : dlopen("libandroid.so", RTLD_NOW);
        if (lib) {
            fs.manager = (APerformanceHintManager* (*)(void))dlsym(lib, "APerformanceHint_getManager");
            fs.create = (APerformanceHintSession* (*)(APerformanceHintManager*, const int32_t*, size_t, int64_t))dlsym(lib, "APerformanceHint_createSession");
            fs.target = (int (*)(APerformanceHintSession*, int64_t))dlsym(lib, "APerformanceHint_updateTargetWorkDuration");
            fs.actual = (int (*)(APerformanceHintSession*, int64_t))dlsym(lib, "APerformanceHint_reportActualWorkDuration");
            fs.close = (void (*)(APerformanceHintSession*))dlsym(lib, "APerformanceHint_closeSession");
        }
        if (!fs.manager || !fs.create || !fs.target || !fs.actual || !fs.close) { fs.off = 1; return; }
    }
    const int fps = colo_fps();
    const int64_t goal = 1000000000ll / (fps > 120 ? 120 : fps < 30 ? 30 : fps);
    if (!fs.session || (fs.frames == 240 && (tids[0] != fs.tids[0] || tids[1] != fs.tids[1]))) {
        if (fs.frames < 240 && !fs.session) return;   /* (until it is clear which they are) */
        if (fs.session) fs.close(fs.session);
        APerformanceHintManager* m = fs.manager();
        fs.session = m ? fs.create(m, tids, 2, goal) : NULL;
        if (!fs.told++) colo_log("speed: this device %s\n", fs.session ? "takes the game's word on the speed it needs" : "sets its speed by itself");
        if (!fs.session) { if (++fs.tries >= 3) fs.off = 1; fs.frames = 0; return; }
        fs.tids[0] = tids[0]; fs.tids[1] = tids[1]; fs.goal = goal;
    }
    if (goal != fs.goal) { fs.goal = goal; fs.target(fs.session, goal); }
    /* late: all of the frame's time. In time: what the busier of the two needed */
    const double spent = held * 1e9 > (double)goal * 1.15 ? held : busy;
    if (spent > 0 && spent < 1) fs.actual(fs.session, (int64_t)(spent * 1e9));
}

/* a frame was shown, `held` seconds after the one before; `cur`: the game's thread that runs now */
static void fs_frame(int32_t now, double held)
{
    extern uintptr_t sms_gx_gl_thread(void);
    const uintptr_t gl = sms_gx_gl_thread();
    if (!gl) return;
    const int same = gl == fs.gl_thread;
    if (!same) { fs.gl_thread = gl; fs.gl = pthread_gettid_np((pthread_t)gl); }
    int k = 0;
    while (k < fs.games && fs.game[k].t != now) k++;
    if (k == fs.games && now > 0 && fs.games < FS_THREADS) { fs.game[k].t = now; fs.game[k].cpu = fs_cpu(now); fs.game[k].used = 0; fs.games++; }
    double game = 0;
    for (int i = 0; i < fs.games; i++) {
        const double c = fs_cpu(fs.game[i].t);
        if (c >= 0 && fs.game[i].cpu >= 0 && c > fs.game[i].cpu) { game += c - fs.game[i].cpu; fs.game[i].used += c - fs.game[i].cpu; }
        fs.game[i].cpu = c;
    }
    const double c = fs_cpu(fs.gl);
    double drawn = 0;
    if (same && fs.gl_cpu > 0 && c > fs.gl_cpu) drawn = c - fs.gl_cpu;
    fs.gl_cpu = c; fs.gl_used += drawn;
    fs.frames++;
    if (fs.games) fs_hint(held, game > drawn ? game : drawn);
}

/* the "speed" line's end, and the next one's start */
static void fs_tell(char* out, size_t n)
{
    extern double sms_gx_gpu_busy(void);   /* seconds, since the start */
    out[0] = 0;
    double game = 0;
    for (int i = 0; i < fs.games; i++) game += fs.game[i].used;
    const double gpu = sms_gx_gpu_busy();
    if (fs.frames > 30)
        snprintf(out, n, "; a frame: game %.1f ms, drawing %.1f, graphics chip %.1f", game * 1000 / fs.frames, fs.gl_used * 1000 / fs.frames,
                 (gpu - fs.gpu) * 1000 / fs.frames);
    if (out[0] && fs.looks) { const size_t at = strlen(out); snprintf(out + at, n - at, ", cores at %.0f of %.0f MHz", fs.mhz / fs.looks, fs.most / fs.looks); }
    fs.mhz = fs.most = 0; fs.looks = 0;
    int left = 0;   /* (threads that ended are not asked again) */
    for (int i = 0; i < fs.games; i++) if (fs.game[i].cpu >= 0) { fs.game[left] = fs.game[i]; fs.game[left++].used = 0; }
    fs.games = left; fs.gl_used = 0; fs.gpu = gpu; fs.frames = 0;
}
