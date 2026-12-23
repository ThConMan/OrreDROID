/* The disc for the port: reads files straight from the user's GC6E01 image (ISO/GCM)
 * through its file system table, and the DVD SDK calls the game makes.
 * Reads complete immediately; asynchronous reads call back as an interrupt. */
#define _GNU_SOURCE
#include "colo.h"
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <pthread.h>
#include <errno.h>
#include <string.h>

static FILE* disc;
static u8* fst;
static u32 fst_n, fst_strs;
static pthread_mutex_t disc_lock = PTHREAD_MUTEX_INITIALIZER;
static int cwd_entry = 0;

static u32 be32p(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }

static int embedded;    /* the disc image a standalone executable carries */
static u64 embedded_off, embedded_size;

/* Files the port has changed (host/hdmodels.c, host/pokemonpacks.c), each with an offset past any real disc in the file table:
 * its first bytes replaced, then the disc's bytes from `from` on, then more after its end. A file the port adds has no disc
 * bytes at all. A GameCube miniDVD is at most 0x57058000 bytes (1.36 GiB), so starting at 0x60000000 gives 2.5 GiB of
 * virtual disc space (enough for Gen 4, Gen 5-6, Replace-All, HD models, cries and custom packs together). */
#define OVERLAY_BASE 0x60000000u
#define MAX_OVERLAYS 4096   /* each model of the game's own Pokemon the player replaces is one or two (host/packlooks.c) */
typedef struct { u64 off, disc, disc_n, size; const u8* head; u32 head_n, from; const u8* tail; } Overlay;
static Overlay overlays[MAX_OVERLAYS];
static int noverlays;
static u64 overlay_base = OVERLAY_BASE;

s64 colo_disc_read(void* dst, u64 off, u64 len)
{
    if (noverlays && off >= overlay_base) {
        for (int i = 0; i < noverlays; i++) {
            const Overlay* v = &overlays[i];
            if (off < v->off || off >= v->off + v->size) continue;
            u64 at = off - v->off, left = len < v->size - at ? len : v->size - at, n = left;
            u64 disc_end = v->head_n + (v->disc_n - v->from);   /* where the disc's bytes end in the file */
            u8* d = dst;
            if (at < v->head_n) { u64 k = v->head_n - at < left ? v->head_n - at : left; memcpy(d, v->head + at, k); d += k; at += k; left -= k; }
            if (left && at < disc_end) {
                u64 k = disc_end - at < left ? disc_end - at : left;
                if (colo_disc_read(d, v->disc + v->from + (at - v->head_n), k) != (s64)k) return 0;
                d += k; at += k; left -= k;
            }
            if (left) {   /* (a file with room to spare, colo_disc_add_space, has nothing after its bytes) */
                if (v->tail) memcpy(d, v->tail + (at - disc_end), left);
                else memset(d, 0, left);
            }
            return (s64)n;
        }
        return 0;
    }
    if (embedded) {
        if (off >= embedded_size) return 0;
        if (len > embedded_size - off) len = embedded_size - off;
        return colo_bundle_pread(dst, embedded_off + off, len) ? (s64)len : 0;
    }
    /* A failed seek leaves the stream at an unrelated offset. Never read there.
     * Retry one timeout from the original offset, splitting large reads so a slow
     * drive need not supply an entire archive in one request. A trimmed image can
     * legitimately end in padding, so keep returning short reads at EOF. */
    size_t n;
    int failed, err;
#ifdef _WIN32
    unsigned long oserr;
#endif
    pthread_mutex_lock(&disc_lock);
    for (int attempt = 0; ; attempt++) {
#ifdef _WIN32
        failed = _fseeki64(disc, (long long)off, SEEK_SET) != 0;
#else
        failed = fseeko(disc, (off_t)off, SEEK_SET) != 0;
#endif
        n = 0;
        while (!failed && n < len) {
            size_t want = len - n;
            if (attempt && want > 0x100000) want = 0x100000;
            size_t got = fread((u8*)dst + n, 1, want, disc);
            n += got;
            if (got < want) { failed = ferror(disc); break; }
        }
        if (!failed) break;
        err = errno;
#ifdef _WIN32
        oserr = (unsigned long)_doserrno;
        int timed_out = oserr == 121 /* ERROR_SEM_TIMEOUT */ || err == ETIMEDOUT;
#else
        int timed_out = err == ETIMEDOUT;
#endif
        clearerr(disc);
        if (attempt || !timed_out) break;
    }
    pthread_mutex_unlock(&disc_lock);
    if (failed) {
        char why[96];
#ifdef _WIN32
        snprintf(why, sizeof why, "%s, Windows error %lu", oserr == 121 ? "drive timed out" : strerror(err), oserr);
#else
        snprintf(why, sizeof why, "%s", strerror(err));
#endif
        colo_fatal("The game couldn't read its disc file (%llu bytes at %llu: %s). If the file is in OneDrive or another "
                   "cloud folder, keep it on this device, or move it to a folder on this computer and choose it again.",
                   (unsigned long long)len, (unsigned long long)off, why);
    }
    return (s64)n;
}

/* Colosseum's archive loader (series 937). The release game's allocation
 * assertion is a no-op, followed by a copy through the null pointer. */
void colo_fsys_init_failed(u32 bytes)
{
    colo_fatal("The game ran out of memory setting up its archive buffers (%u bytes).", bytes);
}

void colo_fsys_error(gptr name, u32 magic, u32 size, u32 length, int alloc)
{
    const char* path = G(name);
    if (alloc)
        colo_fatal("The game ran out of memory loading %.127s (%u bytes for its file table). "
                   "Try turning off replacement models.", path, size);
    colo_fatal("The game couldn't read the archive %.127s (header %08x, table %u bytes, file %u bytes). "
               "Try a clean copy of your disc on a local drive.", path, magic, size, length);
}

int colo_disc_open(const char* path)
{
    u8 h[0x440];
    u64 disc_size = 0;
    if (!strncmp(path, "bundle:", 7)) {
        if (!colo_bundle_find(path + 7, &embedded_off, &embedded_size)) return 0;
        embedded = 1;
        disc_size = embedded_size;
        if (colo_disc_read(h, 0, sizeof h) != sizeof h) return 0;
    } else {
        disc = fopen(path, "rb");
        if (!disc) return 0;
        if (fread(h, 1, sizeof h, disc) != sizeof h) return 0;
#ifdef _WIN32
        if (_fseeki64(disc, 0, SEEK_END) == 0) { long long s = _ftelli64(disc); if (s > 0) disc_size = (u64)s; _fseeki64(disc, 0, SEEK_SET); }
#else
        if (fseeko(disc, 0, SEEK_END) == 0) { off_t s = ftello(disc); if (s > 0) disc_size = (u64)s; fseeko(disc, 0, SEEK_SET); }
#endif
    }
    if (memcmp(h, GAME_ID, 6)) { colo_log("disc: %s is not " GAME_ID " (%.6s)\n", path, h); return 0; }
    u32 fo = be32p(h + 0x424), fs = be32p(h + 0x428);
    fst = malloc(fs);
    colo_disc_read(fst, fo, fs);
    fst_n = be32p(fst + 8);
    fst_strs = fst_n * 12;
    /* The overlays start past the disc's own files, not past the image file: an image padded to a DVD's 4.7 GB (player
     * report, Nov 30) put them past 4 GiB, which the file table's 32-bit offsets can't reach, so no file the port changes
     * was changed (no Pokemon packs' faces, cries or models) while the game's tables named them. */
    u64 data_end = (u64)fo + fs;
    for (u32 i = 1; i < fst_n; i++)
        if (!fst[i * 12]) { u64 end = (u64)be32p(fst + i * 12 + 4) + be32p(fst + i * 12 + 8); if (end > data_end) data_end = end; }
    overlay_base = data_end > OVERLAY_BASE ? ((data_end + 0xFFFFFFull) & ~0xFFFFFFull) : OVERLAY_BASE;
    if (disc_size > overlay_base)
        colo_log("disc: the image is %llu MiB, its files end at %llu MiB: the rest is padding\n",
                 (unsigned long long)(disc_size >> 20), (unsigned long long)(data_end >> 20));
    { extern void colo_pokemon_packs_init(void); colo_pokemon_packs_init(); }
    return 1;
}

u32 colo_fst_count(void) { return fst_n; }
const char* colo_fst_name(int e) { return (const char*)fst + fst_strs + (be32p(fst + e * 12) & 0xFFFFFF); }
int colo_fst_entry(int e, u32* off, u32* len, int* isdir)
{
    if (e < 0 || (u32)e >= fst_n) return 0;
    const u8* p = fst + e * 12;
    *isdir = p[0] != 0; *off = be32p(p + 4); *len = be32p(p + 8);
    return 1;
}

static int find_in(int dir, const char* name, int namelen)
{
    const u8* p = fst + dir * 12;
    u32 end = dir == 0 ? fst_n : be32p(p + 8);
    for (u32 i = dir + 1; i < end;) {
        const char* n = colo_fst_name(i);
        if ((int)strlen(n) == namelen && !strncasecmp(n, name, namelen)) return i;
        i = fst[i * 12] ? be32p(fst + i * 12 + 8) : i + 1;
    }
    return -1;
}
static int parent_of(int e)
{
    for (int i = e - 1; i >= 0; i--)
        if (fst[i * 12] && be32p(fst + i * 12 + 8) > (u32)e) return i;
    return 0;
}

int colo_fst_resolve(const char* path)
{
    int e = path[0] == '/' ? 0 : cwd_entry;
    while (*path) {
        while (*path == '/') path++;
        if (!*path) break;
        const char* s = strchr(path, '/');
        int len = s ? (int)(s - path) : (int)strlen(path);
        if (len == 1 && path[0] == '.') {}
        else if (len == 2 && path[0] == '.' && path[1] == '.') e = parent_of(e);
        else { e = find_in(e, path, len); if (e < 0) return -1; }
        path += len;
    }
    return e;
}

int colo_fst_find(const char* path, u32* off, u32* len)
{
    int e = colo_fst_resolve(path), d;
    if (e < 0 || !colo_fst_entry(e, off, len, &d) || d) return -1;
    return e;
}

/* The file table's entry now reads as `head`, then its bytes on the disc from `from` to its end, then `tail`; the buffers stay
 * the caller's to keep */
int colo_disc_rebuild(int e, const u8* head, u32 head_n, u32 from, const u8* tail, u32 tail_n)
{
    u32 disc, disc_n; int dir;
    if (!colo_fst_entry(e, &disc, &disc_n, &dir) || dir || from > disc_n) return 0;
    if (noverlays == MAX_OVERLAYS) {
        colo_log("disc: overlay table full (%d overlays) while rebuilding %s\n", MAX_OVERLAYS, colo_fst_name(e));
        return 0;
    }
    u64 size = (u64)head_n + (disc_n - from) + tail_n;
    u64 off = noverlays ? (overlays[noverlays - 1].off + overlays[noverlays - 1].size + 31) & ~31ull : overlay_base;
    if (off + size > 0xFFFFFFFFull) {
        colo_log("disc: virtual overlay space full (%llu + %llu bytes) while rebuilding %s\n",
                 (unsigned long long)off, (unsigned long long)size, colo_fst_name(e));
        return 0;
    }
    u8* p = fst + e * 12 + 4;
    for (int i = 0; i < 4; i++) { p[i] = (u8)(off >> (24 - 8 * i)); p[4 + i] = (u8)(size >> (24 - 8 * i)); }
    overlays[noverlays++] = (Overlay){off, disc, disc_n, size, head, head_n, from, tail};
    return 1;
}

/* Its first bytes replaced and more after its end: the file keeps its size and layout up to there */
int colo_disc_overlay(int e, const u8* head, u32 head_n, const u8* tail, u32 tail_n)
{
    return colo_disc_rebuild(e, head, head_n, head_n, tail, tail_n);
}

/* A file that isn't on the disc, at its root, made of `data` (the caller's to keep). Its entry number, or -1. The file table
 * gets one more entry at its end: the root directory's, whose end is the table's. */
int colo_disc_add_file(const char* name, const u8* data, u32 n)
{
    if (!fst || colo_fst_resolve(name) >= 0 || noverlays == MAX_OVERLAYS) return -1;
    u32 strs_n = 0;
    for (u32 i = 1; i < fst_n; i++) { u32 end = (be32p(fst + i * 12) & 0xFFFFFF) + (u32)strlen(colo_fst_name(i)) + 1; if (end > strs_n) strs_n = end; }
    size_t name_n = strlen(name) + 1;
    u8* grown = malloc((size_t)(fst_n + 1) * 12 + strs_n + name_n);
    if (!grown) return -1;
    memcpy(grown, fst, (size_t)fst_n * 12);
    memset(grown + fst_n * 12, 0, 12);
    memcpy(grown + (fst_n + 1) * 12, fst + fst_strs, strs_n);
    memcpy(grown + (fst_n + 1) * 12 + strs_n, name, name_n);
    u8* p = grown + fst_n * 12;
    p[1] = (u8)(strs_n >> 16); p[2] = (u8)(strs_n >> 8); p[3] = (u8)strs_n;
    int e = (int)fst_n;
    free(fst);
    fst = grown; fst_n++; fst_strs = fst_n * 12;
    for (int i = 0; i < 4; i++) fst[8 + i] = (u8)(fst_n >> (24 - 8 * i));   /* the root's end */
    /* its bytes: an overlay of a file with nothing on the disc */
    p = fst + e * 12 + 4;
    for (int i = 0; i < 8; i++) p[i] = 0;
    if (!colo_disc_rebuild(e, data, n, 0, NULL, 0)) return -1;
    return e;
}

/* A file of the port's at the disc's root whose bytes change as the game runs (host/xd/pokespot.c): empty, with room for
 * `reserve` bytes in the overlays' addresses. Its entry number, or -1. */
int colo_disc_add_space(const char* name, u32 reserve)
{
    static const u8 none[1];
    int e = colo_disc_add_file(name, none, 0);
    if (e < 0) return -1;
    Overlay* v = &overlays[noverlays - 1];   /* (its own, the last made) */
    if (v->off + reserve > 0xFFFFFFFFull) return -1;
    v->size = reserve;
    return e;
}

/* That file's bytes now: `data` (the caller's to keep until the next fill), no more than its room. 1, or 0. */
int colo_disc_fill(int e, const u8* data, u32 n)
{
    u32 off, len; int dir;
    if (!colo_fst_entry(e, &off, &len, &dir) || dir) return 0;
    for (int i = 0; i < noverlays; i++) {
        Overlay* v = &overlays[i];
        if (v->off != off || v->disc_n || v->tail) continue;
        if (n > v->size) return 0;
        v->head = data; v->head_n = n; v->from = 0;
        u8* p = fst + e * 12 + 8;
        for (int k = 0; k < 4; k++) p[k] = (u8)(n >> (24 - 8 * k));
        return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------- DVD API */
/* DVDCommandBlock: 0x00 next, 0x04 prev, 0x08 command, 0x0C state, 0x10 offset, 0x14 length,
 * 0x18 addr, 0x1C currTransferSize, 0x20 transferredSize, 0x24 id, 0x28 callback, 0x2C userData.
 * DVDFileInfo: the command block, then 0x30 startAddr, 0x34 length, 0x38 callback. */
void colo_gx_invalidate(gptr addr, u32 len);

void DVDInit(void) {}
s32 DVDConvertPathToEntrynum(gptr path) { return colo_fst_resolve((const char*)G(path)); }
int DVDFastOpen(s32 entry, gptr fi)
{
    u32 off, len; int d;
    { extern void colo_pokemon_packs_open(int entry); colo_pokemon_packs_open(entry); }
    colo_hd_models_open(entry);
    if (!colo_fst_entry(entry, &off, &len, &d) || d) return 0;
    memset(G(fi), 0, 0x3C);
    wr32(fi + 0x30, off); wr32(fi + 0x34, len);
    return 1;
}
int DVDOpen(gptr path, gptr fi)
{
    s32 e = colo_fst_resolve((const char*)G(path));
    if (e < 0) { colo_log("DVDOpen: no %s\n", (const char*)G(path)); return 0; }
    return DVDFastOpen(e, fi);
}
int DVDClose(gptr fi) { (void)fi; return 1; }
int DVDChangeDir(gptr path) { int e = colo_fst_resolve((const char*)G(path)); if (e < 0) return 0; cwd_entry = e; return 1; }
int DVDGetCurrentDir(gptr buf, u32 maxlen) { (void)maxlen; strcpy((char*)G(buf), "/"); return 1; }

static s32 do_read(gptr fi, gptr addr, s32 len, s32 offset)
{
    u32 start = rd32(fi + 0x30), flen = rd32(fi + 0x34);
    if (len < 0 || (u32)offset + (u32)len > flen) {   /* a short read is an error to the caller */
        static int n; if (n++ < 20) colo_log("DVDRead: %d bytes at %d past the end of a file of %u bytes (disc offset %u)\n", len, offset, flen, start);
    }
    if ((u32)offset >= flen) len = 0;
    else if ((u32)(offset + len) > flen) len = (s32)(flen - offset);
    if (len > 0) {
        extern void sms_gx_spend(int kind, double seconds);
        struct timespec a, b;
        clock_gettime(CLOCK_MONOTONIC, &a);
        colo_disc_read(G(addr), (u64)start + (u32)offset, (u64)len);
        clock_gettime(CLOCK_MONOTONIC, &b);
        sms_gx_spend(4, (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) / 1e9);   /* (SPENT_DISC) */
    }
    colo_gx_invalidate(addr, (u32)len);
    wr32(fi + 0x0C, 0); wr32(fi + 0x10, (u32)offset); wr32(fi + 0x14, (u32)len);
    wr32(fi + 0x18, addr); wr32(fi + 0x20, (u32)len);
    return len;
}

s32 DVDReadPrio(gptr fi, gptr addr, s32 len, s32 offset, s32 prio) { (void)prio; return do_read(fi, addr, len, offset); }
s32 DVDRead(gptr fi, gptr addr, s32 len, s32 offset) { return do_read(fi, addr, len, offset); }

typedef struct { gptr cb, block; s32 result; } DvdDone;
static void dvd_done(void* p)
{
    DvdDone* d = p;
    colo_call(d->cb, (u32)d->result, d->block, 0, 0);
    free(d);
}
static void post_cb(gptr cb, s32 result, gptr block)
{
    if (!cb) return;
    DvdDone* d = malloc(sizeof *d); d->cb = cb; d->block = block; d->result = result;
    colo_defer_async(dvd_done, d);
}
void colo_dvd_post_cb(gptr cb, s32 result, gptr block) { post_cb(cb, result, block); }
int DVDReadAsyncPrio(gptr fi, gptr addr, s32 len, s32 offset, gptr cb, s32 prio)
{
    (void)prio;
    wr32(fi + 0x38, cb); wr32(fi + 0x28, cb);
    s32 n = do_read(fi, addr, len, offset);
    post_cb(cb, n, fi);
    return 1;
}
int DVDReadAsync(gptr fi, gptr addr, s32 len, s32 offset, gptr cb) { return DVDReadAsyncPrio(fi, addr, len, offset, cb, 2); }
int DVDReadAbsAsyncPrio(gptr block, gptr addr, s32 len, s32 offset, gptr cb, s32 prio)
{
    (void)prio;
    colo_disc_read(G(addr), (u32)offset, (u32)len);
    colo_gx_invalidate(addr, (u32)len);
    wr32(block + 0x0C, 0); wr32(block + 0x20, (u32)len);
    post_cb(cb, len, block);
    return 1;
}
s32 DVDGetCommandBlockStatus(gptr block) { (void)block; colo_poll(); return 0; }
s32 DVDGetFileInfoStatus(gptr fi) { (void)fi; colo_poll(); return 0; }
s32 DVDGetDriveStatus(void) { colo_poll(); return 0; }
int DVDCancel(gptr block) { (void)block; return 0; }
int DVDCancelAsync(gptr block, gptr cb) { post_cb(cb, 0, block); return 1; }
s32 DVDCancelAll(void) { return 0; }
int DVDCancelAllAsync(gptr cb) { post_cb(cb, 0, 0); return 1; }
gptr DVDGetCurrentDiskID(void) { return 0x80000000; }
void DVDReset(void) {}
int DVDCheckDisk(void) { return 1; }
int DVDResetRequired(void) { return 0; }
void DVDPause(void) {}
void DVDResume(void) {}
s32 DVDGetTransferredSize(gptr fi) { return (s32)rd32(fi + 0x20); }
void __DVDPrepareResetAsync(gptr cb) { post_cb(cb, 0, 0); }
int DVDSetAutoInvalidation(int v) { (void)v; return 1; }

/* directories: DVDDir = entryNum, location, next */
int DVDOpenDir(gptr path, gptr dir)
{
    int e = colo_fst_resolve((const char*)G(path)); if (e < 0) return 0;
    wr32(dir, (u32)e); wr32(dir + 4, (u32)e + 1); wr32(dir + 8, be32p(fst + e * 12 + 8));
    return 1;
}
int DVDReadDir(gptr dir, gptr ent)
{
    u32 loc = rd32(dir + 4), next = rd32(dir + 8);
    if (loc >= next || loc >= fst_n) return 0;
    wr32(ent, loc); wr32(ent + 4, fst[loc * 12] ? 1 : 0); wr32(ent + 8, 0);
    wr32(dir + 4, fst[loc * 12] ? be32p(fst + loc * 12 + 8) : loc + 1);
    return 1;
}
int DVDCloseDir(gptr dir) { (void)dir; return 1; }
