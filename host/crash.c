/* Crash reports. A fatal signal (on Windows, a fatal exception), colo_fatal, OSPanic or a game
 * panic writes one report to stderr and to $XDG_STATE_HOME/colo-port/crashes/crash-<time>.log
 * (default ~/.local/state/colo-port/crashes; on Windows %LOCALAPPDATA%\colo-port\crashes),
 * with what a debugger session would otherwise collect: the fault explained (NULL, game
 * memory, a byte-swapped game pointer...), the registers annotated the same way, the code
 * bytes at the crash, the stack's code addresses with the retail address of each game
 * function, the game's state (floor, frame, GS thread), the last lines logged (the game's
 * GSlog and OSReport included, captured even when not printed) and the settings the game ran
 * with.
 *
 * Memory is read through process_vm_readv (ReadProcessMemory), so a garbage pointer cannot
 * fault the report. */
#define _GNU_SOURCE
#include "colo.h"
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <string.h>
#ifndef _WIN32
#include <dirent.h>
#endif
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#define mkdir(p, m) mkdir(p)
#define fsync(fd) _commit(fd)
#define O_CLOEXEC 0
#define environ _environ
#elif defined(__APPLE__)
#include <sys/uio.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
#include <mach/mach.h>
#if !COLO_IOS   /* (not in its SDK) */
#include <mach/mach_vm.h>
#include <libproc.h>
#endif
extern char** environ;
#else
#include <sys/uio.h>
#include <ucontext.h>
#include <dlfcn.h>
#if !COLO_ANDROID
extern char __executable_start[], etext[];
#endif
extern char** environ;
#endif

extern const struct { u32 addr; void (*fn)(void); const char* name; } colo_fntab[];
extern const u32 colo_fntab_n;
extern u32 VIGetRetraceCount(void);
extern u32 colo_pad_reads(void);
extern gptr colo_gsthread_running_entry(void);
extern int colo_gsthread_stacks(void);

/* ---------------------------------------------------------------- recent log lines */
#define RING_N 200
#define RING_W 240
static char ring[RING_N][RING_W];
static atomic_uint ring_pos;
static __thread char partial[RING_W];
static __thread size_t partial_n;

static void ring_commit(void)
{
    unsigned i = atomic_fetch_add(&ring_pos, 1) % RING_N;
    snprintf(ring[i], RING_W, "@%u %.*s", VIGetRetraceCount(), (int)partial_n, partial);
    partial_n = 0;
}
/* add text to the recent-log ring; lines are committed at '\n' (a call may hold several,
 * or part of one) */
void colo_ring_add(const char* s)
{
    for (; *s; s++) {
        if (*s == '\n') { ring_commit(); continue; }
        if (partial_n < RING_W - 16) partial[partial_n++] = *s;
    }
}
void colo_ring_addf(const char* fmt, ...)
{
    char b[1024]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    colo_ring_add(b);
}

/* ---------------------------------------------------------------- output */
static int out_fd = -1;
static char out_path[512];
static void emit(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void emit(const char* fmt, ...)
{
    char b[2048]; va_list ap; va_start(ap, fmt); int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof b - 1) n = sizeof b - 1;
    ssize_t r = write(2, b, n); (void)r;
    if (out_fd >= 0) { r = write(out_fd, b, n); (void)r; }
}
static void mkdirs(char* p)
{
    for (char* s = p + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(p, 0755); *s = '/'; }
    mkdir(p, 0755);
}
static void report_dir(char dir[400])
{
#ifdef _WIN32
    const char* la = getenv("LOCALAPPDATA");
    snprintf(dir, 400, "%s/colo-port/crashes", la && *la ? la : ".");
    for (char* s = dir; *s; s++) if (*s == '\\') *s = '/';
#else
    const char* st = getenv("XDG_STATE_HOME"), *home = getenv("HOME");
    if (st && *st) snprintf(dir, 400, "%s/colo-port/crashes", st);
    else snprintf(dir, 400, "%s/.local/state/colo-port/crashes", home ? home : "/tmp");
#endif
    mkdirs(dir);
}
static void open_report(void)
{
    char dir[400];
    report_dir(dir);
    time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
    char stamp[32]; strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
    snprintf(out_path, sizeof out_path, "%s/crash-%s.log", dir, stamp);
#ifdef _WIN32
    out_fd = open(out_path, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0644);
#else
    out_fd = open(out_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
#endif
}

/* The hang file: what the stuck, window and log checks find (host/os.c), beside the crash reports as
 * crash-<time>-hang.log. The launcher takes the newest report written while the game ran into Send logs, so a game
 * Windows closed as Not Responding (exit 0xCFFFFFFF) still says where it stood, also when what waits is the log
 * itself. Opened at the first note. */
static int hang_fd = -1;
static pthread_mutex_t hang_lock = PTHREAD_MUTEX_INITIALIZER;

/* The hang file, opened ahead (colo_hang_open, as the stuck check starts) as hang-<pid>.pending, and named
 * crash-<time>-hang.log at its first note (colo_hang_raw). A note then needs nothing any other thread can hold: no
 * C library lock (stdio's, the environment's, the time zone's, the heap's) and no path to resolve, only a write to an
 * open file and, once, a rename of it by its handle. Three XD reports (fd616db4 Dec 6, 69b7a2d6 Dec 9, 28f45785
 * Dec 11) closed as Not Responding with no hang file and nothing in the log from any check, the last on a build whose
 * checks speak at 3 s: whatever the game was stuck in, a note that went through those locks may have been waiting with
 * it. A game that never notes leaves the .pending file, empty; the next start removes it (its process is gone). */
static atomic_int hang_named;   /* 1: renamed to crash-*.log (the first note did it) */
static int hang_raw_ok;
#ifdef _WIN32
static HANDLE hang_h = INVALID_HANDLE_VALUE;
static char hang_pending_path[512], hang_final_path[512];
static WCHAR hang_final_name[64];
typedef LONG (NTAPI* NtSetInformationFileFn)(HANDLE, void* iosb, void* info, ULONG len, int cls);
static NtSetInformationFileFn nt_set_information_file;
#else
static int hang_raw_fd = -1;
static char hang_pending_path[512], hang_final_path[512];
#endif

/* A note's text, formatted with nothing of the C library's (its printf takes the locale's lock for %f): %s, %d, %u,
 * %x and %lu, a width (and 0) before d/u/x, and %.1f. Returns the length. */
size_t colo_rawfmt(char* o, size_t n, const char* fmt, ...)
{
    if (!n) return 0;
    size_t at = 0;
    va_list ap; va_start(ap, fmt);
#define PUT(c) do { if (at + 1 < n) o[at++] = (c); } while (0)
    for (const char* f = fmt; *f; f++) {
        if (*f != '%') { PUT(*f); continue; }
        f++;
        if (*f == '%') { PUT('%'); continue; }
        if (f[0] == '.' && f[1] == '1' && f[2] == 'f') {
            f += 2;
            double v = va_arg(ap, double);
            if (v != v) { PUT('?'); continue; }
            if (v < 0) { PUT('-'); v = -v; }
            if (v > 4e9) v = 4e9;
            unsigned long long t = (unsigned long long)(v * 10 + 0.5);
            char d[24]; int k = 0;
            unsigned long long w = t / 10;
            do { d[k++] = (char)('0' + w % 10); w /= 10; } while (w);
            while (k) PUT(d[--k]);
            PUT('.'); PUT((char)('0' + t % 10));
            continue;
        }
        int zero = 0, width = 0, lng = 0;
        if (*f == '0') { zero = 1; f++; }
        while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        if (*f == 'l') { lng = 1; f++; }
        if (*f == 's') {
            const char* v = va_arg(ap, const char*);
            for (v = v ? v : "(null)"; *v; v++) PUT(*v);
            continue;
        }
        unsigned long long u; int neg = 0, base = 10;
        if (*f == 'd') { long long v = lng ? va_arg(ap, long) : va_arg(ap, int); neg = v < 0; u = neg ? 0ull - (unsigned long long)v : (unsigned long long)v; }
        else if (*f == 'u') u = lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned);
        else if (*f == 'x') { u = lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned); base = 16; }
        else { PUT('%'); if (*f) PUT(*f); else break; continue; }
        char d[24]; int k = 0;
        do { d[k++] = "0123456789abcdef"[u % (unsigned)base]; u /= (unsigned)base; } while (u);
        if (neg) PUT('-');
        for (int pad = width - k - neg; pad > 0; pad--) PUT(zero ? '0' : ' ');
        while (k) PUT(d[--k]);
    }
#undef PUT
    va_end(ap);
    o[at] = 0;
    return at;
}

/* the hang files of games that are gone, left .pending (they never noted anything) */
static void hang_sweep(const char* dir)
{
#ifdef _WIN32
    char pat[512], path[600];
    snprintf(pat, sizeof pat, "%s/hang-*.pending", dir);
    WIN32_FIND_DATAA fd;
    HANDLE f = FindFirstFileA(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do {   /* (one whose game still runs is that game's) */
        unsigned long pid = strtoul(fd.cFileName + 5, NULL, 10);
        HANDLE p = pid ? OpenProcess(SYNCHRONIZE, FALSE, (DWORD)pid) : NULL;
        const int alive = p && WaitForSingleObject(p, 0) == WAIT_TIMEOUT;
        if (p) CloseHandle(p);
        if (alive) continue;
        snprintf(path, sizeof path, "%s/%s", dir, fd.cFileName);
        DeleteFileA(path);
    } while (FindNextFileA(f, &fd));
    FindClose(f);
#else
    DIR* d = opendir(dir);
    if (!d) return;
    char path[600];
    for (struct dirent* e; (e = readdir(d));) {
        if (strncmp(e->d_name, "hang-", 5) || !strstr(e->d_name, ".pending")) continue;
        const long pid = strtol(e->d_name + 5, NULL, 10);
        if (pid > 0 && (kill((pid_t)pid, 0) == 0 || errno == EPERM)) continue;   /* its game still runs */
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        unlink(path);
    }
    closedir(d);
#endif
}

void colo_hang_open(void)
{
    if (hang_raw_ok) return;
    char dir[400], stamp[32];
    report_dir(dir);
    hang_sweep(dir);
    time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
#ifdef _WIN32
    const unsigned long pid = GetCurrentProcessId();
#else
    const unsigned long pid = (unsigned long)getpid();
#endif
    snprintf(hang_pending_path, sizeof hang_pending_path, "%s/hang-%lu.pending", dir, pid);
    snprintf(hang_final_path, sizeof hang_final_path, "%s/crash-%s-hang.log", dir, stamp);
#ifdef _WIN32
    char name[64]; snprintf(name, sizeof name, "crash-%s-hang.log", stamp);
    for (int i = 0; i < 63 && (hang_final_name[i] = (WCHAR)(unsigned char)name[i]); i++) {}
    nt_set_information_file = (NtSetInformationFileFn)(void (*)(void))GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtSetInformationFile");
    hang_h = CreateFileA(hang_pending_path, FILE_APPEND_DATA | DELETE | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    hang_raw_ok = hang_h != INVALID_HANDLE_VALUE;
#else
    hang_raw_fd = open(hang_pending_path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0644);
    hang_raw_ok = hang_raw_fd >= 0;
#endif
}

static int hang_raw_put(const char* s, size_t n)
{
#ifdef _WIN32
    DWORD w = 0;
    return WriteFile(hang_h, s, (DWORD)n, &w, NULL) != 0;
#else
    return write(hang_raw_fd, s, n) == (ssize_t)n;
#endif
}

/* its new name, by its handle: a simple name renames it in its own folder */
static void hang_rename(void)
{
#ifdef _WIN32
    struct { BOOLEAN replace; HANDLE root; ULONG length; WCHAR name[64]; } ri;
    memset(&ri, 0, sizeof ri);
    ri.replace = TRUE;
    ULONG len = 0;
    while (len < 63 && hang_final_name[len]) { ri.name[len] = hang_final_name[len]; len++; }
    ri.length = len * sizeof(WCHAR);
    unsigned char iosb[16];
    if (nt_set_information_file && nt_set_information_file(hang_h, iosb, &ri, (ULONG)sizeof ri, 10 /* FileRenameInformation */) >= 0) return;
    MoveFileExA(hang_pending_path, hang_final_path, MOVEFILE_REPLACE_EXISTING);   /* (a path to resolve: only if that failed) */
#else
    rename(hang_pending_path, hang_final_path);
#endif
}

/* A note to the hang file with no lock of anyone's (see colo_hang_open). 0 when there is none to write to. */
int colo_hang_raw(const char* s)
{
    if (!hang_raw_ok) return 0;
    if (!atomic_exchange(&hang_named, 1)) {
        static const char head[] = "================ " GAME_NAME " (colo-port): the game stopped answering ================\n";
        hang_raw_put(head, sizeof head - 1);
        hang_rename();
    }
    size_t n = 0; while (s[n]) n++;
    return hang_raw_put(s, n);
}

/* test aid (host/sdk.c COLO_TEST_START_HANG=ms:locks): a thread that takes stderr's lock and the hang file's and keeps them */
static void* hold_log_locks(void* p)
{
    (void)p;
    pthread_mutex_lock(&hang_lock);
#ifdef _WIN32
    _lock_file(stderr);
#else
    flockfile(stderr);
#endif
    for (;;) sleep(1000);
    return NULL;
}
void colo_test_hold_log_locks(void)
{
    pthread_t t;
    pthread_create(&t, NULL, hold_log_locks, NULL);
    struct timespec w = {0, 100000000}; nanosleep(&w, NULL);   /* (so they're held from here) */
}

void colo_hang_write(const char* s)
{
    pthread_mutex_lock(&hang_lock);
    if (colo_hang_raw(s)) { pthread_mutex_unlock(&hang_lock); return; }
    if (hang_fd < 0) {
        char dir[400], path[512], stamp[32];
        report_dir(dir);
        time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
        strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
        snprintf(path, sizeof path, "%s/crash-%s-hang.log", dir, stamp);
#ifdef _WIN32
        hang_fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_BINARY, 0644);
#else
        hang_fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
#endif
        if (hang_fd >= 0) {
            char head[200];
            int n = snprintf(head, sizeof head, "================ " GAME_NAME " (colo-port): the game stopped answering ================\n");
            ssize_t r = write(hang_fd, head, (size_t)n); (void)r;
        }
    }
    if (hang_fd >= 0) { ssize_t r = write(hang_fd, s, strlen(s)); (void)r; fsync(hang_fd); }
    pthread_mutex_unlock(&hang_lock);
}
/* the last `lines` lines logged, to the hang file (for the log check: the session's log has stopped short of them) */
void colo_hang_recent(unsigned lines)
{
    char b[RING_W + 8];
    unsigned end = atomic_load(&ring_pos), start = end > lines ? end - lines : 0;
    if (end - start > RING_N) start = end - RING_N;
    colo_hang_write("  the last lines logged (oldest first):\n");
    for (unsigned i = start; i < end; i++) { snprintf(b, sizeof b, "    %s\n", ring[i % RING_N]); colo_hang_write(b); }
}

/* ---------------------------------------------------------------- reading memory safely */
static int peek(const void* addr, void* out, size_t n)
{
#ifdef _WIN32
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), addr, out, n, &got) && got == n;
#elif COLO_IOS
    vm_size_t got = 0;
    return vm_read_overwrite(mach_task_self(), (vm_address_t)(uintptr_t)addr, n, (vm_address_t)(uintptr_t)out, &got) == KERN_SUCCESS && got == n;
#elif defined(__APPLE__)
    mach_vm_size_t got = 0;
    return mach_vm_read_overwrite(mach_task_self(), (mach_vm_address_t)(uintptr_t)addr, n, (mach_vm_address_t)(uintptr_t)out, &got) == KERN_SUCCESS && got == n;
#else
    struct iovec l = {out, n}, r = {(void*)addr, n};
    return process_vm_readv(getpid(), &l, 1, &r, 1, 0) == (ssize_t)n;
#endif
}
static int peek32(gptr a, u32* v) { u32 x; if (!peek(G(a), &x, 4)) return 0; *v = __builtin_bswap32(x); return 1; }

/* ---------------------------------------------------------------- describing addresses */
static int in_mem1(u64 a) { a = COLO_GUEST_OF(a); return a >= MEM1_BASE && a < COLO_MEM_END; }
#ifdef _WIN32
/* the executable's code: its .text section */
static u64 text_lo, text_hi;
static void find_text(void)
{
    if (text_hi) return;
    u8* base = (u8*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (sh[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) {
            u64 lo = (u64)(uintptr_t)base + sh[i].VirtualAddress, hi = lo + sh[i].Misc.VirtualSize;
            if (!text_lo || lo < text_lo) text_lo = lo;
            if (hi > text_hi) text_hi = hi;
        }
}
static int is_code(u64 a) { find_text(); return a >= text_lo && a < text_hi; }

/* The executable's own symbol table (the COFF one the link keeps), read from the file when a
 * report is made: the exact name of every function, host ones included. Kept off the heap,
 * which may be what broke. */
typedef struct { u64 addr; const char* name; } Sym;
static Sym* syms; static u32 nsyms;
/* of the names at one address, the plainest is used (sorted last): not fixconf.py's
 * block-scope aliases (name__c123), not a --wrap name */
static int sym_rank(const char* n)
{
    size_t l = strlen(n), k = l;
    while (k && n[k - 1] >= '0' && n[k - 1] <= '9') k--;
    int alias = k < l && k >= 3 && !strncmp(n + k - 3, "__c", 3);
    return alias ? 0 : !strncmp(n, "__wrap_", 7) ? 1 : 2;
}
static int sym_cmp(const void* a, const void* b)
{
    const Sym* x = a; const Sym* y = b;
    if (x->addr != y->addr) return x->addr < y->addr ? -1 : 1;
    return sym_rank(x->name) - sym_rank(y->name);
}
static void load_syms(void)
{
    static int tried; if (tried) return; tried = 1;
    char exe[MAX_PATH]; if (!GetModuleFileNameA(NULL, exe, sizeof exe)) return;
    HANDLE h = CreateFileA(exe, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    u8* base = (u8*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
    DWORD off = nt->FileHeader.PointerToSymbolTable, n = nt->FileHeader.NumberOfSymbols, got;
    LARGE_INTEGER li; DWORD strsz = 0;
    li.QuadPart = (LONGLONG)off + (LONGLONG)n * 18;
    if (!off || !n || !SetFilePointerEx(h, li, NULL, FILE_BEGIN) || !ReadFile(h, &strsz, 4, &got, NULL) || got != 4 || strsz > (64u << 20)) { CloseHandle(h); return; }
    size_t so = ((size_t)n * 18 + strsz + 7) & ~(size_t)7;   /* the sorted table, after the file's */
    size_t need = so + (size_t)n * sizeof(Sym) + (size_t)n * 9;
    u8* mem = VirtualAlloc(NULL, need, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    li.QuadPart = off;
    if (!mem || !SetFilePointerEx(h, li, NULL, FILE_BEGIN) || !ReadFile(h, mem, (DWORD)(n * 18 + strsz), &got, NULL) || got != n * 18 + strsz) { CloseHandle(h); return; }
    CloseHandle(h);
    char* strtab = (char*)mem + (size_t)n * 18;
    syms = (Sym*)(mem + so);
    char* shortn = (char*)(syms + n);
    for (DWORD i = 0; i < n; i++) {
        IMAGE_SYMBOL* s = (IMAGE_SYMBOL*)(mem + (size_t)i * 18);
        DWORD aux = s->NumberOfAuxSymbols;
        if (s->SectionNumber > 0 && s->SectionNumber <= nt->FileHeader.NumberOfSections &&
            (sh[s->SectionNumber - 1].Characteristics & IMAGE_SCN_MEM_EXECUTE) &&
            (s->StorageClass == IMAGE_SYM_CLASS_EXTERNAL || s->StorageClass == IMAGE_SYM_CLASS_STATIC)) {
            const char* nm;
            if (s->N.Name.Short) {   /* an 8-byte name, not always terminated: a copy that is */
                char* t = shortn + (size_t)i * 9; memcpy(t, s->N.ShortName, 8); t[8] = 0; nm = t;
            } else nm = strtab + s->N.Name.Long;
            if (nm[0] != '.') { syms[nsyms].addr = (u64)(uintptr_t)base + sh[s->SectionNumber - 1].VirtualAddress + s->Value; syms[nsyms].name = nm; nsyms++; }
        }
        i += aux;
    }
    qsort(syms, nsyms, sizeof *syms, sym_cmp);
}
/* the symbol at or below a: its name and start, or NULL */
static const char* sym_of(u64 a, u64* start)
{
    load_syms();
    u32 lo = 0, hi = nsyms;
    while (lo < hi) { u32 m = (lo + hi) / 2; if (syms[m].addr <= a) lo = m + 1; else hi = m; }
    if (!lo) return NULL;
    *start = syms[lo - 1].addr;
    return syms[lo - 1].name;
}
#elif COLO_IOS
static int is_code(u64 a)
{
    static u64 lo, hi;
    if (!hi) {
        unsigned long n = 0;
        lo = (u64)(uintptr_t)getsectiondata(&_mh_dylib_header, "__TEXT", "__text", &n)   /* (the game is a framework: ios.c) */;
        hi = lo + n;
    }
    return a >= lo && a < hi;
}
#elif defined(__APPLE__)
/* the executable's code, or the game image's (macos.c) */
static int is_code(u64 a)
{
    return (a >= (u64)(uintptr_t)&_mh_execute_header && a < (u64)get_etext()) || (a >= colo_game_lo && a < colo_game_hi);
}
#else
#if COLO_ANDROID
static int is_code(u64 a)
{
    Dl_info game, address;
    return dladdr((const void*)is_code, &game) && dladdr((const void*)(uintptr_t)a, &address)
        && game.dli_fbase == address.dli_fbase;
}
#else
static int is_code(u64 a) { return a >= (u64)(uintptr_t)__executable_start && a < (u64)(uintptr_t)etext; }
#endif
#endif

/* the game function (retail address and name) whose host code holds a, or 0 */
static u32 retail_of(void* fnstart, const char** name)
{
    for (u32 i = 0; i < colo_fntab_n; i++)
        if ((void*)colo_fntab[i].fn == fnstart) { if (name) *name = colo_fntab[i].name; return colo_fntab[i].addr; }
    return 0;
}
static void describe_code(u64 a, char* o, size_t n)
{
#ifdef _WIN32
    if (!is_code(a)) {   /* a system library */
        HMODULE m; char path[MAX_PATH] = "?";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)a, &m)) {
            GetModuleFileNameA(m, path, sizeof path);
            const char* lib = strrchr(path, '\\'); lib = lib ? lib + 1 : path;
            snprintf(o, n, "%s+0x%llx", lib, (unsigned long long)(a - (u64)(uintptr_t)m));
        } else snprintf(o, n, "code %#llx", (unsigned long long)a);
        return;
    }
    u64 start;
    const char* sn = sym_of(a, &start);
    if (sn && a - start < 0x100000) {   /* the exact function, from the symbol table */
        u32 r = retail_of((void*)(uintptr_t)start, NULL);
        if (r) snprintf(o, n, "%s+0x%llx  [game fn 0x%08X]", sn, (unsigned long long)(a - start), r);
        else snprintf(o, n, "%s+0x%llx  [host]", sn, (unsigned long long)(a - start));
        return;
    }
    /* no symbol table (a stripped build): the nearest function start below a that the
     * function table knows (every game function) */
    const char* name = NULL; u64 best = 0; u32 r = 0;
    for (u32 i = 0; i < colo_fntab_n; i++) {
        u64 f = (u64)(uintptr_t)colo_fntab[i].fn;
        if (f <= a && f > best) { best = f; name = colo_fntab[i].name; r = colo_fntab[i].addr; }
    }
    if (name && a - best < 0x10000)
        snprintf(o, n, "%s+0x%llx  [game fn 0x%08X] (or a host function after it: addr2line -f -e colosseum.exe %#llx)",
                 name, (unsigned long long)(a - best), r, (unsigned long long)a);
    else snprintf(o, n, "code %#llx  [host: addr2line -f -e colosseum.exe %#llx]", (unsigned long long)a, (unsigned long long)a);
#else
#ifdef __APPLE__
    if (a >= colo_game_lo && a < colo_game_hi) {   /* the game image: dladdr does not know it */
        const char* name = NULL; u64 best = 0; u32 r = 0;
        for (u32 i = 0; i < colo_fntab_n; i++) {
            u64 f = (u64)(uintptr_t)colo_fntab[i].fn;
            if (f <= a && f > best) { best = f; name = colo_fntab[i].name; r = colo_fntab[i].addr; }
        }
        if (name && a - best < 0x10000)
            snprintf(o, n, "%s+0x%llx  [game fn 0x%08X] (or a function after it: build/link/game.map)", name, (unsigned long long)(a - best), r);
        else snprintf(o, n, "game code %#llx  [build/link/game.map]", (unsigned long long)a);
        return;
    }
#endif
    Dl_info di;
    if (!dladdr((void*)(uintptr_t)a, &di)) { snprintf(o, n, "code %#llx", (unsigned long long)a); return; }
#if COLO_ANDROID
    if (is_code(a) && !di.dli_sname) {
        snprintf(o, n, "liborre_%s.so+0x%llx", COLO_XD ? "xd" : "colosseum",
                 (unsigned long long)(a - (u64)(uintptr_t)di.dli_fbase));
        return;
    }
#endif
    if (!is_code(a)) {   /* a system library */
        const char* lib = di.dli_fname ? strrchr(di.dli_fname, '/') : NULL; lib = lib ? lib + 1 : di.dli_fname ? di.dli_fname : "?";
        if (di.dli_sname) snprintf(o, n, "%s+0x%lx  [%s]", di.dli_sname, (long)((char*)(uintptr_t)a - (char*)di.dli_saddr), lib);
        else snprintf(o, n, "%s+0x%lx", lib, (long)((char*)(uintptr_t)a - (char*)di.dli_fbase));
        return;
    }
    if (!di.dli_sname) { snprintf(o, n, "code %#llx (a static host function: addr2line -f -e build/" GAME_EXE " %#llx)", (unsigned long long)a, (unsigned long long)a); return; }
    long off = (long)((char*)(uintptr_t)a - (char*)di.dli_saddr);
    u32 r = retail_of(di.dli_saddr, NULL);
    if (r) snprintf(o, n, "%s+0x%lx  [game fn 0x%08X]", di.dli_sname, off, r);
    else snprintf(o, n, "%s+0x%lx  [host]", di.dli_sname, off);
#endif
}
static void describe(u64 a, char* o, size_t n)
{
    if (a >= 0x10000 && is_code(a)) { describe_code(a, o, n); return; }
    a = COLO_GUEST_OF(a);   /* (where the game's memory is not at its own addresses) */
    u32 lo = (u32)a, sw = __builtin_bswap32(lo);
    if (a == 0) snprintf(o, n, "zero / NULL");
    else if (a < 0x10000) snprintf(o, n, "small value (as an address: NULL + 0x%llx)", (unsigned long long)a);
    else if (a >= MEM1_BASE && a < GAME_DOL_END) snprintf(o, n, "game static data (DOL)");
    else if (a >= GAME_DOL_END && a < (COLO_XD ? COLO_XD_ARENA_HI : COLO_REL_BASE)) snprintf(o, n, "game heap (MEM1)");
    else if (a >= (COLO_XD ? COLO_XD_ARENA_HI : COLO_REL_BASE) && a < COLO_MEM_END) snprintf(o, n, COLO_XD ? "the port's menu pictures" : "game REL module area");
    else if (a >= 0xC0000000u && a - 0xC0000000u < colo_mem_window) snprintf(o, n, "game memory, uncached mirror");
    else if (a >= 0xCC000000u && a < 0xCE000000u) snprintf(o, n, "hardware registers");
    else if (a >= 0xE0000000u && a < 0xE0010000u) snprintf(o, n, "locked cache (GSgfx's state, scratch blocks)");
    else if (a <= 0xFFFFFFFFull && in_mem1(sw)) snprintf(o, n, "NOT MAPPED - looks like a byte-swapped game pointer (0x%08X)", sw);
    else if (a > 0xFFFFFFFFull && in_mem1(lo) && (a >> 32) != 0) snprintf(o, n, "game pointer 0x%08X with garbage in the high 32 bits?", lo);
    else if (a <= 0xFFFFFFFFull && a >= COLO_MEM_END) snprintf(o, n, "outside game memory: as a pointer, garbage or stale (freed/overwritten object)");
    else snprintf(o, n, "-");
}

/* ---------------------------------------------------------------- the report */
/* the machine state at the crash, from either system */
typedef struct {
    u64 pc, sp, fp; int nregs; struct { const char* n; u64 v; } r[16];
#ifdef _WIN32
    const CONTEXT* ctx;
#endif
} Machine;

static void section(const char* t) { emit("\n== %s ==\n", t); }

/* The call stack, by unwinding: the game's code keeps a frame pointer (push rbp; mov ebp, esp)
 * but has no unwind tables (coffasm.py drops the .cfi directives), the host's code (the C
 * library, sms_gx) has them (on Windows, .pdata) and may not keep one. Each frame is unwound
 * by its function's table when it has one, else through the frame-pointer chain; a chain that
 * stops making sense (not going up the stack, a return address outside any code) ends it. */
static int is_code(u64 a);
static void describe_code(u64 a, char* o, size_t n);
/* for debugging aids elsewhere (host/xd/gsthread.c's thread dump) */
int colo_is_code(u64 a) { return is_code(a); }
void colo_describe_code(u64 a, char* o, size_t n) { describe_code(a, o, n); }
/* A live thread's stack as the code addresses on it, innermost first (some are stale), read safely: the stuck check's
 * look at a game thread that has stopped (host/os.c), which nothing unwinds */
void colo_log_stack_scan(u64 pc, u64 sp, int max)
{
    char d[300];
    if (pc) { describe_code(pc, d, sizeof d); colo_log("    at %s\n", d); }
    int shown = 0;
    for (u64 p = sp & ~7ull, end = (sp & ~7ull) + (1u << 20); p < end && shown < max; p += 8) {
        u64 v;
        if (!peek((void*)(uintptr_t)p, &v, 8)) break;
        if (!is_code(v)) continue;
        describe_code(v, d, sizeof d);
        colo_log("    %s\n", d);
        shown++;
    }
}
static int known_code(u64 a)
{
    if (is_code(a)) return 1;
#ifdef _WIN32
    HMODULE m;
    return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)a, &m);
#else
    Dl_info di; return dladdr((void*)(uintptr_t)a, &di) != 0;
#endif
}
static void call_stack(const Machine* mc)
{
    char d[256];
    u64 pc = mc->pc, sp = mc->sp, fp = mc->fp;
#ifdef _WIN32
    CONTEXT c; int have_ctx = mc->ctx != NULL;
    if (have_ctx) c = *mc->ctx;
#endif
    for (int i = 0; i < 64; i++) {
        describe_code(pc, d, sizeof d);
        emit("  #%-2d %016llx  %s\n", i, (unsigned long long)pc, d);
        u64 npc = 0, nsp = 0, nfp = 0;
#ifdef _WIN32
        DWORD64 base = 0; PRUNTIME_FUNCTION f = have_ctx ? RtlLookupFunctionEntry(pc, &base, NULL) : NULL;
        u64 probe;
        if (f && peek((void*)(uintptr_t)sp, &probe, 8)) {
            void* hd = NULL; DWORD64 est = 0;
            c.Rip = pc; c.Rsp = sp; c.Rbp = fp;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, pc, f, &c, &hd, &est, NULL);
            npc = c.Rip; nsp = c.Rsp; nfp = c.Rbp;
        } else
#endif
        {
            u64 saved, ret;
            if (fp < sp || fp - sp > 0x1000000 || !peek((void*)(uintptr_t)fp, &saved, 8) || !peek((void*)(uintptr_t)(fp + 8), &ret, 8)) {
                emit("  (no frame pointer to follow from here: see the stack scan below)\n");
                return;
            }
            npc = ret; nsp = fp + 16; nfp = saved;
        }
        if (!npc) return;   /* the thread's first frame */
        if (!known_code(npc) || nsp <= sp) {
            emit("  (the next frame is not believable (return address %#llx): see the stack scan below)\n", (unsigned long long)npc);
            return;
        }
        pc = npc; sp = nsp; fp = nfp;
    }
    emit("  (more frames not shown)\n");
}

static u64 crash_mark, crash_mark_end;
void colo_crash_mark(u64 addr, u64 size) { crash_mark = addr; crash_mark_end = addr + size; }

#ifdef __APPLE__
/* The address space below 4 GiB, which game code shares with everything the system maps: on
 * macOS the system allocates from the bottom up, into the gaps of the game's fixed ranges. */
static int next_region(u64* addr, u64* size, unsigned* tag)
{
#if COLO_IOS
    vm_address_t a = *addr; vm_size_t s = 0; natural_t depth = 0;
#define mach_vm_region_recurse vm_region_recurse_64
#else
    mach_vm_address_t a = *addr; mach_vm_size_t s = 0; natural_t depth = 0;
#endif
    vm_region_submap_info_data_64_t info; mach_msg_type_number_t n = VM_REGION_SUBMAP_INFO_COUNT_64;
    if (mach_vm_region_recurse(mach_task_self(), &a, &s, &depth, (vm_region_recurse_info_t)&info, &n) != KERN_SUCCESS) return 0;
    *addr = a; *size = s; *tag = info.user_tag;
    return 1;
}
static void region_kind(u64 a, unsigned tag, char* o, size_t n)
{
    char path[512];
    if (a >= colo_game_lo && a < colo_game_hi) { snprintf(o, n, "game image"); return; }
    if (in_mem1(a)) { snprintf(o, n, "MEM1"); return; }
    if (COLO_GUEST_OF(a) >= COLO_LOW_BASE && COLO_GUEST_OF(a) < COLO_LOW_END) { snprintf(o, n, "the game's stacks (reserved)"); return; }
    switch (tag) {
    case VM_MEMORY_IOACCELERATOR: snprintf(o, n, "IOAccelerator (graphics)"); return;
    case VM_MEMORY_IOSURFACE: snprintf(o, n, "IOSurface"); return;
    case VM_MEMORY_IOKIT: snprintf(o, n, "IOKit"); return;
    case VM_MEMORY_LAYERKIT: snprintf(o, n, "CoreAnimation"); return;
    case VM_MEMORY_COREGRAPHICS: snprintf(o, n, "CoreGraphics"); return;
    case VM_MEMORY_ROSETTA: snprintf(o, n, "Rosetta"); return;
    case VM_MEMORY_STACK: snprintf(o, n, "thread stack"); return;
    case VM_MEMORY_MALLOC: case VM_MEMORY_MALLOC_SMALL: case VM_MEMORY_MALLOC_LARGE: case VM_MEMORY_MALLOC_HUGE:
    case VM_MEMORY_MALLOC_TINY: case VM_MEMORY_MALLOC_NANO: snprintf(o, n, "malloc"); return;
    default: break;
    }
#if !COLO_IOS
    if (proc_regionfilename(getpid(), a, path, sizeof path) > 0) {
        const char* f = strrchr(path, '/');
        snprintf(o, n, "file %s", f ? f + 1 : path);
        return;
    }
#endif
    if (tag) snprintf(o, n, "tag %u", tag);
    else snprintf(o, n, "anonymous");
}
static void address_space(void)
{
    const u64 top = COLO_BASE + 0x100000000ull;
    char k[300], rk[300] = "";
    section(COLO_BASE ? "the game's 4 GiB of address space (neighbours of one kind merged)" : "address space below 4 GiB (neighbours of one kind merged)");
    if (crash_mark >= COLO_BASE + 0x10000 && crash_mark < top) {
        /* everything in the range, not only its first byte */
        u64 a = crash_mark, s = 0; unsigned tag = 0; int n = 0;
        for (; n < 8 && next_region(&a, &s, &tag) && a < crash_mark_end; a += s, n++) {
            region_kind(a, tag, k, sizeof k);
            emit("%llx-%llx holds %llx-%llx (%llu KiB, %s)\n", (unsigned long long)crash_mark, (unsigned long long)crash_mark_end,
                 (unsigned long long)a, (unsigned long long)(a + s), (unsigned long long)(s >> 10), k);
        }
        if (!n) emit("%llx-%llx: nothing is mapped there now\n", (unsigned long long)crash_mark, (unsigned long long)crash_mark_end);
    }
    u64 addr = COLO_BASE, mapped = 0, last_end = COLO_BASE, gap = 0, gap_at = 0, lo = 0, hi = 0;
    for (;;) {
        u64 a = addr, s = 0; unsigned tag = 0;
        int more = next_region(&a, &s, &tag) && a < top;
        if (more) region_kind(a, tag, k, sizeof k);
        /* 64 KiB: the guard between two low_alloc stacks */
        if (hi && (!more || strcmp(k, rk) || a - hi > 0x10000)) {
            emit("  %08llx-%08llx %9.2f MiB %s%s\n", (unsigned long long)lo, (unsigned long long)hi, (double)(hi - lo) / 1048576.0, rk,
                 crash_mark < hi && crash_mark_end > lo ? "  <-- here" : "");
            hi = 0;
        }
        u64 end = more ? a : top;
        if (end > last_end && end - last_end > gap) { gap = end - last_end; gap_at = last_end; }
        if (!more) break;
        if (a + s > top) s = top - a;
        if (!hi) { lo = a; snprintf(rk, sizeof rk, "%s", k); }
        hi = a + s; mapped += s; last_end = hi;
        addr = a + s;
    }
    emit("%.0f MiB mapped; the largest free range is %.0f MiB at %08llx\n", (double)mapped / 1048576.0, (double)gap / 1048576.0, (unsigned long long)gap_at);
}
#endif

static void report(const char* reason, const char* fault, const Machine* mc)
{
    char d[256];
    open_report();
    emit("\n================ " GAME_NAME " (colo-port) crash report ================\n");
    emit("%s\n", reason);
    if (fault) emit("%s\n", fault);
#ifndef _WIN32
    char tname[32] = ""; pthread_getname_np(pthread_self(), tname, sizeof tname);
#ifdef __APPLE__
    if (!tname[0] && pthread_main_np()) snprintf(tname, sizeof tname, "main");
#endif
    emit("host thread: %s\n", tname[0] ? tname : "(unnamed)");
#else
    emit("host thread: %lu\n", (unsigned long)GetCurrentThreadId());
#endif

    section("where");
    u64 pc = mc->pc;
    describe_code(pc, d, sizeof d);
    emit("pc  %016llx  %s\n", (unsigned long long)pc, d);
    gptr thr = colo_gsthread_running_entry();
    if (thr) emit("GS thread: %s (0x%08X)\n", colo_fn_name(thr), thr);
    else emit("GS thread: none (the main game loop or a host thread)\n");

    section("registers");
    if (!mc->nregs) emit("(none: this report was asked for, not caused by a fault; see the call stack)\n");
    for (int i = 0; i < mc->nregs; i++) {
        describe(mc->r[i].v, d, sizeof d);
        emit("%-4s %016llx  %s\n", mc->r[i].n, (unsigned long long)mc->r[i].v, d);
    }
#ifdef _WIN32
    emit("(game code passes arguments in rcx, rdx, r8, r9 and xmm0-3, then on the stack; game memory is big-endian)\n");
#else
#if COLO_BASE
    emit("(game code passes arguments in x0-x7 and v0-v7; a game address x is at %#llx + x, and game memory is big-endian)\n", COLO_BASE);
#else
    emit("(game code passes arguments in rdi, rsi, rdx, rcx, r8, r9 and xmm0-7; game memory is big-endian)\n");
#endif
#endif

    section("code at pc");
    u8 code[48];
    if (peek((void*)(uintptr_t)(pc - 16), code, sizeof code)) {
        emit("%016llx:", (unsigned long long)(pc - 16));
        for (int i = 0; i < 48; i++) emit(i == 16 ? " [%02x" : i == 17 ? "] %02x" : " %02x", code[i]);
        emit("\n(disassemble: objdump -d --start-address=0x%llx --stop-address=0x%llx build/" GAME_EXE ")\n",
             (unsigned long long)(pc - 32), (unsigned long long)(pc + 32));
    } else emit("(unreadable)\n");

    section("call stack (innermost first)");
    call_stack(mc);

    section("stack scan (every code address found on the stack, innermost first; some are stale)");
    u64* sp = (u64*)(uintptr_t)mc->sp;
    for (int i = 0, n = 0; i < 4096 && n < 32; i++) {
        u64 v; if (!peek(sp + i, &v, 8)) break;
        if (is_code(v)) { describe_code(v, d, sizeof d); emit("  %s\n", d); n++; }
    }

    section("game state");
    emit("frame (retrace) %u, pad reads %u\n", VIGetRetraceCount(), colo_pad_reads());
    static const char* fstate[] = {"idle", "loading", "running", "unloading", "entering a nested floor (menu)", "returning from a nested floor"};
    u32 ctx, state, depth, next, fid = 0;
    if (!COLO_XD && peek32(0x8047ACC8, &ctx) && peek32(0x8047ACD8, &state) && peek32(0x8047ACC4, &depth) && peek32(0x80478B18, &next)) {
        if (in_mem1(ctx)) peek32(ctx + 4, &fid);
        char nx[16] = "none"; if (next != 0xFFFFFFFFu) snprintf(nx, sizeof nx, "0x%x", next);
        emit("floor 0x%x (context %08x), floor manager: %s, nesting depth %u, requested floor %s\n",
             fid, ctx, state < 6 ? fstate[state] : "?", depth, nx);
    }
    emit("GS thread stacks: %d of 256\n", colo_gsthread_stacks());
    emit("game threads: %u made, on %u stacks (1 MiB each, reused as threads end)\n", colo_threads_made, colo_thread_stacks_made);
    { char h[512]; colo_gsmem_summary(h, sizeof h); emit("%s", h); }

#ifdef __APPLE__
    address_space();
#endif

    section("recent log (oldest first; [game] = GSlog, [OSReport] = the SDK's report)");
    unsigned end = atomic_load(&ring_pos), start = end > RING_N ? end - RING_N : 0;
    for (unsigned i = start; i < end; i++) emit("%s\n", ring[i % RING_N]);
    if (partial_n) emit("(this thread, unfinished) %.*s\n", (int)partial_n, partial);

    section("settings");
    char exe[400] = "?";
#ifdef _WIN32
    GetModuleFileNameA(NULL, exe, sizeof exe);
#elif defined(__APPLE__)
    uint32_t exen = sizeof exe; if (_NSGetExecutablePath(exe, &exen) != 0) strcpy(exe, "?");
#else
    ssize_t k = readlink("/proc/self/exe", exe, sizeof exe - 1); if (k > 0) exe[k] = 0;
#endif
    struct stat stt; char built[32] = "?";
    if (stat(exe, &stt) == 0) { struct tm tm; time_t mt = stt.st_mtime; localtime_r(&mt, &tm); strftime(built, sizeof built, "%Y-%m-%d %H:%M:%S", &tm); }
    emit("binary %s (built %s)\n", exe, built);
    for (char** e = environ; e && *e; e++)
        if (!strncmp(*e, "COLO_", 5) || !strncmp(*e, "SMS_", 4)) emit("%s\n", *e);

    emit("\n============================================================================\n");
    if (out_fd >= 0) { fsync(out_fd); close(out_fd); fprintf(stderr, "crash report saved: %s\n", out_path); }
    else fprintf(stderr, "(could not save the crash report: %s)\n", strerror(errno));
}

/* one report per process: a second thread that crashes meanwhile waits for the exit */
static atomic_int reporting;
#ifdef _WIN32
static unsigned long this_thread(void) { return GetCurrentThreadId(); }
static void sleep_forever(void) { for (;;) Sleep(INFINITE); }
static void end_now(int code) { TerminateProcess(GetCurrentProcess(), (UINT)code); }
#else
static unsigned long this_thread(void) { return (unsigned long)pthread_self(); }
static void sleep_forever(void) { for (;;) pause(); }
static void end_now(int code) { _exit(code); }
#endif
/* One report at a time: another thread that crashes meanwhile waits for it (the report ends the game). The thread
 * writing it crashing again inside its own report used to wait for itself, forever: the game hung, Windows called it
 * Not Responding, and there was no report and no hang file. Now that is noted in the hang file (colo_hang_raw: no lock
 * of anyone's) and the game ends. */
static volatile unsigned long reporter;
static volatile u64 reporting_since_ms;
static u64 crash_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000 + (u64)t.tv_nsec / 1000000; }
static void claim(void)
{
    if (atomic_exchange(&reporting, 1)) {
        if (reporter == this_thread()) {
            char b[300];
            colo_rawfmt(b, sizeof b, "crash report: the thread writing a crash report (%lu) crashed again inside it, %u ms in; "
                        "the game ends here\n", reporter, (unsigned)(crash_ms() - reporting_since_ms));
            colo_hang_raw(b);
            end_now(3);
        }
        sleep_forever();
    }
    reporter = this_thread();
    reporting_since_ms = crash_ms();
}
/* A crash report under way (for the stuck check: one that doesn't end leaves the game hung): how long, and its thread */
int colo_crash_reporting(unsigned long* thread, unsigned* ms)
{
    if (!atomic_load(&reporting)) return 0;
    *thread = reporter; *ms = (unsigned)(crash_ms() - reporting_since_ms);
    return 1;
}

#ifdef _WIN32
static void machine_of(const CONTEXT* c, Machine* m)
{
    static const char* names[16] = {"rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "rsp", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"};
    u64 v[16] = {c->Rax, c->Rbx, c->Rcx, c->Rdx, c->Rsi, c->Rdi, c->Rbp, c->Rsp, c->R8, c->R9, c->R10, c->R11, c->R12, c->R13, c->R14, c->R15};
    m->pc = c->Rip; m->sp = c->Rsp; m->fp = c->Rbp; m->ctx = c; m->nregs = 16;
    for (int i = 0; i < 16; i++) { m->r[i].n = names[i]; m->r[i].v = v[i]; }
}
static const char* exc_name(DWORD c)
{
    switch (c) {
    case EXCEPTION_ACCESS_VIOLATION: return "access violation (bad memory access)";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
    case EXCEPTION_PRIV_INSTRUCTION: return "privileged instruction";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "integer divide by zero";
    case EXCEPTION_INT_OVERFLOW: return "integer overflow";
    case EXCEPTION_STACK_OVERFLOW: return "stack overflow";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "misaligned access";
    case EXCEPTION_IN_PAGE_ERROR: return "in-page error";
    case EXCEPTION_BREAKPOINT: return "breakpoint";
    default: return NULL;
    }
}
/* game threads run on stacks below 4 GiB (os.c, gsthread.c): a fault in the C library there
 * comes from game code */
static int on_low_stack(const CONTEXT* c) { return c->Rsp < 0x80000000ull; }
static LONG CALLBACK on_exception(EXCEPTION_POINTERS* ep)
{
    EXCEPTION_RECORD* er = ep->ExceptionRecord;
    const char* what = exc_name(er->ExceptionCode);
    u64 pc = (u64)(uintptr_t)er->ExceptionAddress;
    if (!what || er->ExceptionCode == EXCEPTION_BREAKPOINT) return EXCEPTION_CONTINUE_SEARCH;
    /* faults elsewhere (drivers, the system) may be handled where they happen */
    if (!is_code(pc) && !(on_low_stack(ep->ContextRecord) && er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION))
        return EXCEPTION_CONTINUE_SEARCH;
    claim();
    char fault[400], d[256];
    if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2) {
        u64 fa = er->ExceptionInformation[1];
        describe(fa, d, sizeof d);
        const char* kind = er->ExceptionInformation[0] == 0 ? "reading" : er->ExceptionInformation[0] == 1 ? "writing" : "executing";
        snprintf(fault, sizeof fault, "%s: %s address 0x%llx  (%s)", what, kind, (unsigned long long)fa, d);
    } else snprintf(fault, sizeof fault, "%s (exception 0x%08lX)", what, (unsigned long)er->ExceptionCode);
    Machine m; machine_of(ep->ContextRecord, &m);
    report("The game crashed.", fault, &m);
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_CONTINUE_SEARCH;
}
void colo_crash_install(void) { AddVectoredExceptionHandler(1, on_exception); }

void colo_crash_message(const char* what)
{
    claim();
    CONTEXT c; RtlCaptureContext(&c);
    Machine m; machine_of(&c, &m);
    report(what, NULL, &m);
    TerminateProcess(GetCurrentProcess(), 134);
    for (;;) {}
}
#else
static const char* sig_name(int s)
{
    switch (s) { case SIGSEGV: return "SIGSEGV (bad memory access)"; case SIGBUS: return "SIGBUS"; case SIGILL: return "SIGILL (illegal instruction)";
    case SIGFPE: return "SIGFPE (arithmetic)"; case SIGABRT: return "SIGABRT (abort)"; default: return "signal"; }
}
static const char* code_name(int sig, int code)
{
    if (sig == SIGSEGV) return code == SEGV_MAPERR ? "nothing is mapped at that address" : code == SEGV_ACCERR ? "no permission for that access" : "";
    if (sig == SIGFPE) return code == FPE_INTDIV ? "integer divide by zero" : code == FPE_INTOVF ? "integer overflow" : "";
    return "";
}
#if defined(__APPLE__) && defined(__aarch64__)
static void machine_of(ucontext_t* uc, Machine* m)
{
    static const char* names[32] = {"x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15",
        "x16", "x17", "x18", "x19", "x20", "x21", "x22", "x23", "x24", "x25", "x26", "x27", "x28", "fp", "lr", "sp"};
    const _STRUCT_ARM_THREAD_STATE64* s = &uc->uc_mcontext->__ss;
    u64 fp = __darwin_arm_thread_state64_get_fp(*s), lr = (u64)__darwin_arm_thread_state64_get_lr_fptr(*s), sp = __darwin_arm_thread_state64_get_sp(*s);
    m->pc = (u64)__darwin_arm_thread_state64_get_pc_fptr(*s); m->sp = sp; m->fp = fp; m->nregs = 32;
    for (int i = 0; i < 29; i++) { m->r[i].n = names[i]; m->r[i].v = s->__x[i]; }
    m->r[29].n = names[29]; m->r[29].v = fp; m->r[30].n = names[30]; m->r[30].v = lr; m->r[31].n = names[31]; m->r[31].v = sp;
}
#elif defined(__APPLE__)
static void machine_of(ucontext_t* uc, Machine* m)
{
    static const char* names[16] = {"rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "rsp", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"};
    const _STRUCT_X86_THREAD_STATE64* s = &uc->uc_mcontext->__ss;
    u64 v[16] = {s->__rax, s->__rbx, s->__rcx, s->__rdx, s->__rsi, s->__rdi, s->__rbp, s->__rsp, s->__r8, s->__r9, s->__r10, s->__r11, s->__r12, s->__r13, s->__r14, s->__r15};
    m->pc = s->__rip; m->sp = s->__rsp; m->fp = s->__rbp; m->nregs = 16;
    for (int i = 0; i < 16; i++) { m->r[i].n = names[i]; m->r[i].v = v[i]; }
}
#elif COLO_ANDROID
static void machine_of(ucontext_t* uc, Machine* m)
{
    m->pc = uc->uc_mcontext.pc;
    m->sp = uc->uc_mcontext.sp;
    m->fp = uc->uc_mcontext.regs[29];
    m->nregs = 0;
}
#else
static void machine_of(ucontext_t* uc, Machine* m)
{
    static const struct { const char* n; int r; } regs[] = {
        {"rax", REG_RAX}, {"rbx", REG_RBX}, {"rcx", REG_RCX}, {"rdx", REG_RDX}, {"rsi", REG_RSI}, {"rdi", REG_RDI},
        {"rbp", REG_RBP}, {"rsp", REG_RSP}, {"r8", REG_R8}, {"r9", REG_R9}, {"r10", REG_R10}, {"r11", REG_R11},
        {"r12", REG_R12}, {"r13", REG_R13}, {"r14", REG_R14}, {"r15", REG_R15}};
    greg_t* g = uc->uc_mcontext.gregs;
    m->pc = (u64)g[REG_RIP]; m->sp = (u64)g[REG_RSP]; m->fp = (u64)g[REG_RBP]; m->nregs = 16;
    for (int i = 0; i < 16; i++) { m->r[i].n = regs[i].n; m->r[i].v = (u64)g[regs[i].r]; }
}
#endif
static void report_signal(const char* reason, int sig, siginfo_t* si, ucontext_t* uc)
{
    char fault[400], d[256];
    const char* f = NULL;
    if (si && si->si_code <= 0) {
        snprintf(fault, sizeof fault, "%s sent by another process (pid %d), not a fault in the game", sig_name(sig), (int)si->si_pid); f = fault;
    } else if (si) {
        u64 fa = (u64)(uintptr_t)si->si_addr;
        colo_crash_mark(fa, 1);
        describe(fa, d, sizeof d);
        snprintf(fault, sizeof fault, "%s: fault address 0x%llx  (%s)  %s", sig_name(sig), (unsigned long long)fa, d, code_name(sig, si->si_code)); f = fault;
    }
    Machine m;
#if defined(__APPLE__) || COLO_ANDROID
    if (!uc) {   /* no fault: where the report was asked for */
        memset(&m, 0, sizeof m);
        m.pc = (u64)(uintptr_t)__builtin_return_address(0); m.fp = (u64)(uintptr_t)__builtin_frame_address(0); m.sp = m.fp;
    } else machine_of(uc, &m);
#else
    ucontext_t own;
    if (!uc) { getcontext(&own); uc = &own; }
    machine_of(uc, &m);
#endif
    report(reason, f, &m);
}

void colo_crash_signal(int sig, siginfo_t* si, void* uc)
{
    claim();
    report_signal("The game crashed.", sig, si, uc);
    _exit(128 + sig);
}
void colo_crash_message(const char* what)
{
    claim();
    report_signal(what, 0, NULL, NULL);
    _exit(134);
}
#endif

/* The game's own panic (fn_800060F0: message, then file and line). Retail shows it and
 * halts; it would recurse here until the stack overflows. The game defines it with `...`,
 * so its callers use the System V convention (colo.h). */
COLO_GAME_VA void __wrap_fn_800060F0(const char* file, s32 line, const char* fmt, ...)
{
    char b[1024]; b[0] = 0;
    if (fmt) COLO_GAME_VA_FORMAT(b, sizeof b, fmt);
    char m[1400]; snprintf(m, sizeof m, "The game stopped with an error (game panic): %s  [%s:%d]", b, file ? file : "?", line);
    colo_crash_message(m);
}
