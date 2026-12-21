/* The standalone executable (tools/bundle.py): files appended to the executable itself, the
 * game's disc image (trimmed), the HD text and texture packs, read in place as the game needs
 * them. Layout, after the executable: each file's bytes (32-byte aligned), an index of
 * {u64 offset, u64 size, u32 name length, name} entries, then a 32-byte trailer
 * {"COLOPAK1", u64 index offset, u64 index size, u64 count}, all little-endian, offsets from the
 * start of the file. Nothing is extracted: a file is read from the executable when asked for. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

typedef struct { u64 off, size; char* name; } Entry;
static Entry* entries;
static u32 nentries;
static int state = -1;   /* -1 not looked yet, 0 none, 1 open */
#ifdef _WIN32
static HANDLE file = INVALID_HANDLE_VALUE;
#else
static int fd = -1;
#endif

int colo_bundle_pread(void* dst, u64 off, u64 len)
{
    u8* d = dst;
    while (len) {
#ifdef _WIN32
        DWORD want = len > 0x40000000u ? 0x40000000u : (DWORD)len, got = 0;
        OVERLAPPED o = {0};
        o.Offset = (DWORD)off; o.OffsetHigh = (DWORD)(off >> 32);
        if (!ReadFile(file, d, want, &got, &o) || !got) return 0;
#else
        ssize_t got = pread(fd, d, len > 0x40000000u ? 0x40000000u : len, (off_t)off);
        if (got <= 0) return 0;
#endif
        d += got; off += (u64)got; len -= (u64)got;
    }
    return 1;
}

static int cmp(const void* a, const void* b) { return strcmp(((const Entry*)a)->name, ((const Entry*)b)->name); }

static void open_bundle(void)
{
    state = 0;
    u64 len;
#ifdef _WIN32
    wchar_t self[MAX_PATH * 2];
    if (!GetModuleFileNameW(NULL, self, MAX_PATH * 2)) return;
    file = CreateFileW(self, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, NULL);
    if (file == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER sz; if (!GetFileSizeEx(file, &sz)) return;
    len = (u64)sz.QuadPart;
#else
#ifdef __APPLE__
    char self[4096]; uint32_t selfn = sizeof self;
    if (_NSGetExecutablePath(self, &selfn) != 0) return;
    fd = open(self, O_RDONLY | O_CLOEXEC);
#else
    fd = open("/proc/self/exe", O_RDONLY | O_CLOEXEC);
#endif
    if (fd < 0) return;
    off_t e = lseek(fd, 0, SEEK_END);
    if (e < 0) return;
    len = (u64)e;
#endif
    u8 t[32];
    if (len < 32 || !colo_bundle_pread(t, len - 32, 32) || memcmp(t, "COLOPAK1", 8)) return;
    u64 ioff, isize, count;
    memcpy(&ioff, t + 8, 8); memcpy(&isize, t + 16, 8); memcpy(&count, t + 24, 8);
    if (ioff + isize > len - 32 || count > 1000000) { colo_log("bundle: bad index\n"); return; }
    u8* idx = malloc(isize);
    if (!idx || !colo_bundle_pread(idx, ioff, isize)) { free(idx); return; }
    entries = calloc(count, sizeof *entries);
    u8* p = idx, *end = idx + isize;
    for (u64 i = 0; i < count && p + 20 <= end; i++) {
        Entry* en = &entries[nentries];
        u32 n;
        memcpy(&en->off, p, 8); memcpy(&en->size, p + 8, 8); memcpy(&n, p + 16, 4); p += 20;
        if (p + n > end) break;
        en->name = malloc(n + 1); memcpy(en->name, p, n); en->name[n] = 0; p += n;
        nentries++;
    }
    free(idx);
    qsort(entries, nentries, sizeof *entries, cmp);
    state = 1;
    colo_log("bundle: %u files in this executable\n", nentries);
}

int colo_bundle_find(const char* name, u64* off, u64* size)
{
    if (state < 0) open_bundle();
    if (state != 1) return 0;
    Entry key = {0, 0, (char*)name};
    Entry* e = bsearch(&key, entries, nentries, sizeof *entries, cmp);
    if (!e) return 0;
    if (off) *off = e->off;
    if (size) *size = e->size;
    return 1;
}

/* a whole file, malloc'd (the caller frees it) */
void* colo_bundle_load(const char* name, size_t* size)
{
    u64 off, n;
    if (!colo_bundle_find(name, &off, &n)) return NULL;
    void* d = malloc(n ? (size_t)n : 1);
    if (!d || !colo_bundle_pread(d, off, n)) { free(d); return NULL; }
    if (size) *size = (size_t)n;
    return d;
}

/* every file whose name starts with prefix, in name order */
int colo_bundle_list(const char* prefix, void (*cb)(const char* name, void* ctx), void* ctx)
{
    if (state < 0) open_bundle();
    if (state != 1) return 0;
    size_t n = strlen(prefix);
    int k = 0;
    for (u32 i = 0; i < nentries; i++)
        if (!strncmp(entries[i].name, prefix, n)) { cb(entries[i].name, ctx); k++; }
    return k;
}
