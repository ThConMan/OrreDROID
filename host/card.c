/* Memory card in slot A, kept as files in $XDG_DATA_HOME/colo-port/card-a (default
 * ~/.local/share/colo-port/card-a; on Windows %APPDATA%\colo-port\card-a): each card file is NAME.dat (its contents) and NAME.stat
 * (its CARDStat as the game set it). Slot B is empty. A 59-block card (Memory Card 59).
 * XD has a card of its own, colo-port/xd/card-a: its save (43 blocks) and Colosseum's (48) don't fit on one 59-block card.
 * An XD save left on the shared card by an earlier build moves to XD's card the first time XD opens it (move_shared_save).
 * Asynchronous calls complete at once and call back as an interrupt.
 * Every write reaches the disk before the call completes (colo_file_sync), and a file is made, and written to, whole: the
 * new file is written beside it, then renamed over it (write_whole, write_range). A system that went down soon after a
 * new game's first save (a Steam Deck held off, a power cut) had left the save and its PC boxes at 0 bytes, as the
 * system hadn't written them to the disk yet, and the game then could never save again. A .dat that is empty, cut short
 * or all zeros anyway is set aside when the card is read (unusable, set_aside), so the game makes a new save.
 * The joining game of online co-op (COLO_MULTIPLAYER=join) has card-a-multiplayer-guest instead.
 * Save slots (host/saveslots.c): a game can have more than one save, each on a card of its own. Slot 1 is card-a, as
 * always; slot N is card-a-N beside it. card-slot beside them names the slot in use (a number; without it, slot 1),
 * and the launcher reads and writes it too (its src/saves.js). The title's New Game and Continue choose one.
 * Set COLO_NOCARD=1 to report no card. */
#define _GNU_SOURCE
#include "colo.h"
#include "autosavegame.h"
#include "saveslots.h"
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <sys/stat.h>
#include <errno.h>
#include <time.h>
#ifdef _WIN32
#include <io.h>
#define mkdir(p, m) mkdir(p)
#define fsync(fd) _commit(fd)
/* kernel32's, declared here: windows.h would bring macros this file's names could meet */
__declspec(dllimport) int __stdcall MoveFileExA(const char* from, const char* to, unsigned long flags);
#else
#include <fcntl.h>
#include <unistd.h>
#endif

enum { READY = 0, BUSY = -1, NOCARD = -3, NOFILE = -4, IOERROR = -5, EXIST = -7, INSSPACE = -9, NAMETOOLONG = -12 };
#define SECTOR 8192
#define BLOCKS 59
#define MAXFILES 127

typedef struct { int used; char name[33]; u32 size; u8 stat[0x6C]; } CFile;
static CFile files[MAXFILES];
static char dir[512];
static int mounted, loaded, last_result;

void colo_gx_invalidate(gptr addr, u32 len);
static int nocard(s32 chan) { return chan != 0 || getenv("COLO_NOCARD"); }
#define TRACE(...) do { static int t_ = -1; if (t_ < 0) t_ = getenv("COLO_DEBUG_CARD") != NULL; if (t_) colo_log(__VA_ARGS__); } while (0)

static void path_of(const char* name, const char* ext, char* out, size_t n) { snprintf(out, n, "%s/%s.%s", dir, name, ext); }

/* What was written to f is on the disk, not only in the system's cache, when this returns (also host/pcboxes.c's). A
 * flush that fails is a write that failed (-1); a disk that can't be synced (some network or FUSE folders) is only logged. */
int colo_file_sync(FILE* f)
{
    if (fflush(f)) return -1;
    if (fsync(fileno(f))) {
        static int told;
        if (!told++) colo_log("card: the disk could not be synced (%s); saves are written but may not survive a power cut\n", strerror(errno));
    }
    return 0;
}
/* the card folder's list of files too, after a file in it is made, renamed or removed */
static void sync_dir(void)
{
#ifndef _WIN32
    int fd = open(dir, O_RDONLY);
    if (fd >= 0) { if (fsync(fd)) {} close(fd); }
#endif
}
/* from takes the place of to, whole: a crash leaves one or the other (on Windows rename doesn't replace a file) */
static int replace_file(const char* from, const char* to)
{
#ifdef _WIN32
    return MoveFileExA(from, to, 0x1 | 0x8) ? 0 : -1;   /* MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH */
#else
    return rename(from, to);
#endif
}
/* path, made or replaced with these bytes (then n zero bytes more): written beside it as path.new first. The .new name is
 * no card file's, so one a crash leaves is never read as a save. */
static int write_whole(const char* path, const void* bytes, size_t len, size_t zeros)
{
    char tmp[620]; snprintf(tmp, sizeof tmp, "%s.new", path);
    FILE* f = fopen(tmp, "wb");
    if (!f) return -1;
    int ok = !len || fwrite(bytes, 1, len, f) == len;
    static const u8 z[4096];
    for (size_t left = zeros; ok && left; ) { size_t n = left < sizeof z ? left : sizeof z; ok = fwrite(z, 1, n, f) == n; left -= n; }
    if (colo_file_sync(f)) ok = 0;
    if (fclose(f)) ok = 0;
    if (!ok || replace_file(tmp, path)) { remove(tmp); return -1; }
    sync_dir();
    return 0;
}

/* A card file is whole blocks, and a save the game wrote is never all zeros, so a .dat that is empty, ends partway into a
 * block or holds only zeros was never written to the end (the system went down before it wrote the file: reports found
 * .dat and .boxes at 0 bytes). The game reads such a file as a save from another card ("This is not the same Memory
 * Card...", then "The game data can't be saved") and has no way to delete it, so no save could be made at all. */
static int unusable(const char* p, u32 size)
{
    if (size == 0 || size % SECTOR) return 1;
    FILE* f = fopen(p, "rb");
    if (!f) return 0;
    static u8 buf[SECTOR];
    size_t n; int zero = 1;
    while (zero && (n = fread(buf, 1, sizeof buf, f)) > 0)
        for (size_t k = 0; k < n; k++) if (buf[k]) { zero = 0; break; }
    fclose(f);
    return zero;
}
/* Such a file, its .stat and what is beside it (host/pcboxes.c's .boxes and .boxes2 and host/shadowtrade_io.c's .shadows, which
 * only its save names) are renamed, the .dat last: while it is there the others are known to be its own, and an auto save
 * (host/autosave.c) that takes its place never goes over them. Renamed
 * NAME.dat.damaged-DATE-TIME and so on (kept, and no card file's name), so the card has no NAME and the game offers to
 * make it anew, as for an empty card. 1 if the .dat moved. */
static int set_aside(const char* name, u32 size)
{
    char stamp[32], from[600], to[640];
    time_t now = time(NULL);
    struct tm* tm = localtime(&now);
    if (!tm || !strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", tm)) snprintf(stamp, sizeof stamp, "%ld", (long)now);
    static const char* const exts[] = { "boxes", "boxes2", "shadows", "stat", "dat" };
    for (int e = 0; e < 5; e++) {
        path_of(name, exts[e], from, sizeof from);
        struct stat st;
        if (stat(from, &st)) continue;
        snprintf(to, sizeof to, "%s.damaged-%s", from, stamp);
        for (int k = 2; !stat(to, &st) && k < 100; k++) snprintf(to, sizeof to, "%s.damaged-%s-%d", from, stamp, k);
        if (rename(from, to)) {
            colo_log("card: could not move aside %s (%s)\n", from, strerror(errno));
            return 0;
        }
    }
    sync_dir();
    colo_log("card: %s.dat was %s (%u bytes), not a save: written only partly when the system went down? Moved aside as "
             "%s.dat.damaged-%s, so a new save can be made\n", name, size ? "all zeros or cut short" : "empty", size, name, stamp);
    return 1;
}
static void load_dir(void);
static char reading[600];   /* the folder the game's save is read from now, when that is an auto save's (host/autosave.c) */
/* a file in the card's folder that is not a card file (host/pcboxes.c's) */
void colo_card_path(const char* name, const char* ext, char* out, size_t n)
{
    load_dir();
    if (reading[0]) snprintf(out, n, "%s/%s.%s", reading, name, ext); else path_of(name, ext, out, n);
}
static int find(const char* name);
/* 1 if the game's save file is present on the virtual memory card in Slot A (host/quitmenu.c). */
int colo_card_has_save(void)
{
    if (nocard(0)) return 0;
    load_dir();
    return find(COLO_XD ? "PokemonXD" : "pokemon_colosseum") >= 0;
}

#if COLO_XD
/* XD's save on the shared card (colo-port/card-a, where builds before XD had a card of its own kept it) moves to XD's
 * card, unless XD's card already has one: the .stat first and the .dat last, as the game finds a save by its .dat. The
 * Pokémon packs' rows (pokemon-packs.json, the launcher's) are copied, as Colosseum's save may use them too. */
static void move_shared_save(const char* base)
{
    char from[600], to[600];
    snprintf(to, sizeof to, "%s/PokemonXD.dat", dir);
    snprintf(from, sizeof from, "%s/card-a/PokemonXD.dat", base);
    struct stat st;
    if (!stat(to, &st) || stat(from, &st)) return;
    static const char* const names[] = { "pokemon-packs.json", "PokemonXD.stat", "PokemonXD.dat" };
    for (int i = 0; i < 3; i++) {
        snprintf(from, sizeof from, "%s/card-a/%s", base, names[i]);
        snprintf(to, sizeof to, "%s/%s", dir, names[i]);
        if (stat(from, &st)) continue;
        if (i == 0) {   /* copied */
            FILE* in = fopen(from, "rb"); FILE* out = in ? fopen(to, "wb") : NULL;
            char buf[4096]; size_t n;
            while (out && (n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
            if (out) fclose(out);
            if (in) fclose(in);
            continue;
        }
        remove(to);   /* a .stat without its .dat; on Windows rename doesn't replace a file */
        if (rename(from, to)) {
            colo_log("card: could not move %s to XD's card (%s): %s\n", from, to, strerror(errno));
            return;
        }
    }
    colo_log("card: moved XD's save from the shared card to XD's own card, %s\n", dir);
}
#endif

/* colo-port, where the cards are (this game's: XD's in colo-port/xd) */
static void card_base(char* base, size_t n)
{
#ifdef _WIN32
    const char* ad = getenv("APPDATA");
    snprintf(base, n, "%s/colo-port", ad && *ad ? ad : ".");
    for (char* p = base; *p; p++) if (*p == '\\') *p = '/';
#else
    const char* x = getenv("XDG_DATA_HOME"); const char* h = getenv("HOME");
    if (x && *x) snprintf(base, n, "%s/colo-port", x); else snprintf(base, n, "%s/.local/share/colo-port", h ? h : ".");
#endif
}

/* ---- save slots ---- */
enum { MAX_SLOT = 99 };
static int slot;   /* the slot in use (0: not read yet) */
static int guest(void) { extern int colo_netcoop_guest(void); return colo_netcoop_guest(); }
static void games_dir(char* out, size_t n) { char base[400]; card_base(base, sizeof base); snprintf(out, n, "%s%s", base, COLO_XD ? "/xd" : ""); }
static void slot_dir(int n, char* out, size_t len)
{
    char g[420]; games_dir(g, sizeof g);
    if (n > 1) snprintf(out, len, "%s/card-a-%d", g, n); else snprintf(out, len, "%s/card-a", g);
}
static void slot_file(char* out, size_t n) { char g[420]; games_dir(g, sizeof g); snprintf(out, n, "%s/card-slot", g); }
static int read_slot(void)
{
    char p[460]; slot_file(p, sizeof p);
    FILE* f = fopen(p, "rb");
    int n = 1;
    if (f) { if (fscanf(f, "%d", &n) != 1) n = 1; fclose(f); }
    return n >= 1 && n <= MAX_SLOT ? n : 1;
}
static void make_dirs(const char* path)
{
    char tmp[512]; snprintf(tmp, sizeof tmp, "%s", path);
    for (char* p = tmp + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(tmp, 0755); *p = '/'; }
    mkdir(tmp, 0755);
}

static void load_dir(void)
{
    if (loaded) return;
    loaded = 1;
    char base[400];
    card_base(base, sizeof base);
    /* online co-op's joining game plays the host's save (host/netcoop.c): what it saves goes on a card of its own,
     * multiplayer-guest, never over the player's own saves */
    if (guest()) snprintf(dir, sizeof dir, "%s/%scard-a-multiplayer-guest", base, COLO_XD ? "xd/" : "");
    else {
        if (!slot) slot = read_slot();
        slot_dir(slot, dir, sizeof dir);
    }
    make_dirs(dir);
#if COLO_XD
    if (!guest() && slot == 1) move_shared_save(base);
#endif
    DIR* d = opendir(dir); if (!d) return;
    struct dirent* e;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (l < 5 || strcmp(e->d_name + l - 4, ".dat")) continue;
        for (int i = 0; i < MAXFILES; i++) if (!files[i].used) {
            CFile* f = &files[i]; memset(f, 0, sizeof *f); f->used = 1;
            snprintf(f->name, sizeof f->name, "%.*s", (int)(l - 4), e->d_name);
            char p[600]; path_of(f->name, "dat", p, sizeof p);
            struct stat st; if (!stat(p, &st)) f->size = (u32)st.st_size;
            if (unusable(p, f->size) && set_aside(f->name, f->size)) { f->used = 0; break; }
            path_of(f->name, "stat", p, sizeof p);
            FILE* s = fopen(p, "rb"); if (s) { if (fread(f->stat, 1, sizeof f->stat, s)) {} fclose(s); }
            break;
        }
    }
    closedir(d);
}
static int find(const char* name) { for (int i = 0; i < MAXFILES; i++) if (files[i].used && !strcmp(files[i].name, name)) return i; return -1; }
static u32 used_blocks(void) { u32 b = 0; for (int i = 0; i < MAXFILES; i++) if (files[i].used) b += (files[i].size + SECTOR - 1) / SECTOR; return b; }
static void save_stat(int i)
{
    char p[600]; path_of(files[i].name, "stat", p, sizeof p);
    if (write_whole(p, files[i].stat, 0x6C, 0)) colo_log("card: could not write %s\n", p);
}

typedef struct { gptr cb; s32 chan, res; } CardCb;
static void card_cb(void* p) { CardCb* c = p; colo_call(c->cb, (u32)c->chan, (u32)c->res, 0, 0); free(c); }
static s32 done(s32 chan, gptr cb, s32 res)
{
    last_result = res;
    if (cb) { CardCb* c = malloc(sizeof *c); c->cb = cb; c->chan = chan; c->res = res; colo_defer(card_cb, c); }
    return res;
}
/* CARDFileInfo: chan, fileNo, offset, length, iBlock(u16) */
static void fill_info(gptr fi, s32 chan, int i) { wr32(fi, (u32)chan); wr32(fi + 4, (u32)i); wr32(fi + 8, 0); wr32(fi + 12, files[i].size); wr16(fi + 16, (u16)(5 + i)); }

void CARDInit(void) { load_dir(); }
s32 CARDProbeEx(s32 chan, gptr memSize, gptr sectorSize)
{
    TRACE("%s\n", "CARDProbeEx");
    if (nocard(chan)) return NOCARD;
    load_dir();
    if (memSize) wr32(memSize, 4);           /* Mbit: 59 blocks */
    if (sectorSize) wr32(sectorSize, SECTOR);
    return READY;
}
s32 CARDProbe(s32 chan) { return !nocard(chan); }
s32 CARDMountAsync(s32 chan, gptr work, gptr detach, gptr cb) {
    TRACE("%s\n", "CARDMountAsync"); (void)work; (void)detach; if (nocard(chan)) return done(chan, cb, NOCARD); load_dir(); mounted = 1; return done(chan, cb, READY); }
s32 CARDMount(s32 chan, gptr work, gptr detach) { return CARDMountAsync(chan, work, detach, 0); }
s32 CARDUnmount(s32 chan) {
    TRACE("%s\n", "CARDUnmount"); if (nocard(chan)) return NOCARD; mounted = 0; return READY; }
s32 CARDCheckAsync(s32 chan, gptr cb) {
    TRACE("%s\n", "CARDCheckAsync"); return done(chan, cb, nocard(chan) ? NOCARD : READY); }
s32 CARDCheck(s32 chan) { return CARDCheckAsync(chan, 0); }
s32 CARDCheckEx(s32 chan, gptr xferred) { if (xferred) wr32(xferred, 0); return CARDCheckAsync(chan, 0); }
s32 CARDFormatAsync(s32 chan, gptr cb)
{
    TRACE("%s\n", "CARDFormatAsync");
    if (nocard(chan)) return done(chan, cb, NOCARD);
    for (int i = 0; i < MAXFILES; i++) if (files[i].used) {
        char p[600]; path_of(files[i].name, "dat", p, sizeof p); remove(p); path_of(files[i].name, "stat", p, sizeof p); remove(p);
        files[i].used = 0;
    }
    return done(chan, cb, READY);
}
s32 CARDFreeBlocks(s32 chan, gptr bytes, gptr nfiles)
{
    TRACE("%s\n", "CARDFreeBlocks");
    if (nocard(chan)) return NOCARD;
    int n = 0; for (int i = 0; i < MAXFILES; i++) n += files[i].used;
    if (bytes) wr32(bytes, (BLOCKS - used_blocks()) * SECTOR);
    if (nfiles) wr32(nfiles, (u32)(MAXFILES - n));
    return READY;
}
/* The game's CARDOpen (0x800B4488) is the SDK's CARDFastOpen: it opens by file number. */
s32 CARDOpen(s32 chan, s32 n, gptr fi)
{
    TRACE("%s\n", "CARDOpen");
    if (nocard(chan)) return NOCARD;
    load_dir();
    if (n < 0 || n >= MAXFILES || !files[n].used) return last_result = NOFILE;
    fill_info(fi, chan, n);
    return last_result = READY;
}
s32 CARDFastOpen(s32 chan, s32 n, gptr fi) { if (nocard(chan)) return NOCARD; if (n < 0 || n >= MAXFILES || !files[n].used) return NOFILE; fill_info(fi, chan, n); return READY; }
s32 CARDClose(gptr fi) { wr32(fi, (u32)-1); return READY; }
s32 CARDCreateAsync(s32 chan, gptr name, u32 size, gptr fi, gptr cb)
{
    TRACE("%s\n", "CARDCreateAsync");
    if (nocard(chan)) return done(chan, cb, NOCARD);
    const char* nm = (const char*)G(name);
    if (strlen(nm) > 32) return done(chan, cb, NAMETOOLONG);
    if (find(nm) >= 0) return done(chan, cb, EXIST);
    if (used_blocks() + (size + SECTOR - 1) / SECTOR > BLOCKS) return done(chan, cb, INSSPACE);
    for (int i = 0; i < MAXFILES; i++) if (!files[i].used) {
        CFile* f = &files[i]; memset(f, 0, sizeof *f); f->used = 1; snprintf(f->name, sizeof f->name, "%s", nm); f->size = size;
        memcpy(f->stat, nm, strlen(nm) < 32 ? strlen(nm) : 32);
        char p[600]; path_of(nm, "dat", p, sizeof p);
        if (write_whole(p, NULL, 0, size)) { f->used = 0; return done(chan, cb, IOERROR); }
        save_stat(i);
        fill_info(fi, chan, i);
        return done(chan, cb, READY);
    }
    return done(chan, cb, INSSPACE);
}
s32 CARDCreate(s32 chan, gptr name, u32 size, gptr fi) { return CARDCreateAsync(chan, name, size, fi, 0); }
/* A write, as a whole new file (the card file's bytes with these in place) put in the file's place: a system that goes
 * down mid-save leaves the save before or after it, never a copy of the save torn in two, which the game refuses ("The
 * game data can't be saved"). -1 if that couldn't be done (a file held open elsewhere, on Windows): then it's written in
 * place, as before. */
static int write_range(const char* p, u32 size, const void* bytes, u32 len, u32 off)
{
    u32 end = off + len > size ? off + len : size;
    u8* data = calloc(1, end ? end : 1);
    if (!data) return -1;
    FILE* f = fopen(p, "rb");
    if (!f) { free(data); return -1; }
    size_t got = fread(data, 1, size, f);
    fclose(f);
    if (got != size) { free(data); return -1; }
    memcpy(data + off, bytes, len);
    int r = write_whole(p, data, end, 0);
    free(data);
    return r;
}
static s32 rw(gptr fi, gptr buf, s32 len, s32 off, gptr cb, int write)
{
    TRACE("CARD%s file %u len %d off %d\n", write ? "Write" : "Read", rd32(fi + 4), len, off);
    s32 chan = (s32)rd32(fi), i = (s32)rd32(fi + 4);
    if (nocard(chan)) return done(chan, cb, NOCARD);
    if (i < 0 || i >= MAXFILES || !files[i].used) return done(chan, cb, NOFILE);
    char p[600]; path_of(files[i].name, "dat", p, sizeof p);
    if (!write && reading[0]) snprintf(p, sizeof p, "%s/%s.dat", reading, files[i].name);
    if (write) { extern void colo_pc_boxes_write(const char* name, s32 off, s32 len); colo_pc_boxes_write(files[i].name, off, len); }
    if (write && !write_range(p, files[i].size, G(buf), (u32)len, (u32)off)) return done(chan, cb, READY);
    FILE* f = fopen(p, write ? "r+b" : "rb"); if (!f) return done(chan, cb, IOERROR);
    fseek(f, off, SEEK_SET);
    size_t n = write ? fwrite(G(buf), 1, (size_t)len, f) : fread(G(buf), 1, (size_t)len, f);
    int failed = write && (n != (size_t)len || colo_file_sync(f));
    if (fclose(f)) failed = write;
    /* past the end of a file cut short: zeros, as an erased card reads, not what the buffer held before */
    if (!write && n < (size_t)len) memset((u8*)G(buf) + n, 0, (size_t)len - n);
    if (!write) colo_gx_invalidate(buf, (u32)len);
    if (failed) { colo_log("card: writing %s failed: %s\n", p, strerror(errno)); return done(chan, cb, IOERROR); }
    return done(chan, cb, READY);
}
s32 CARDReadAsync(gptr fi, gptr buf, s32 len, s32 off, gptr cb) { return rw(fi, buf, len, off, cb, 0); }
/* the decomp leaves CARDReadAsync (0x800B4C7C) unnamed */
s32 fn_800B4C7C(gptr fi, gptr buf, s32 len, s32 off, gptr cb) { return rw(fi, buf, len, off, cb, 0); }
s32 CARDRead(gptr fi, gptr buf, s32 len, s32 off) { return rw(fi, buf, len, off, 0, 0); }
s32 CARDWriteAsync(gptr fi, gptr buf, s32 len, s32 off, gptr cb) { return rw(fi, buf, len, off, cb, 1); }
s32 CARDWrite(gptr fi, gptr buf, s32 len, s32 off) { return rw(fi, buf, len, off, 0, 1); }
s32 CARDDeleteAsync(s32 chan, gptr name, gptr cb)
{
    TRACE("%s\n", "CARDDeleteAsync");
    if (nocard(chan)) return done(chan, cb, NOCARD);
    int i = find((const char*)G(name)); if (i < 0) return done(chan, cb, NOFILE);
    char p[600]; path_of(files[i].name, "dat", p, sizeof p); remove(p); path_of(files[i].name, "stat", p, sizeof p); remove(p);
    files[i].used = 0;
    return done(chan, cb, READY);
}
s32 CARDDelete(s32 chan, gptr name) { return CARDDeleteAsync(chan, name, 0); }
s32 CARDFastDeleteAsync(s32 chan, s32 n, gptr cb) { if (n < 0 || n >= MAXFILES || !files[n].used) return done(chan, cb, NOFILE); char p[600]; path_of(files[n].name, "dat", p, sizeof p); remove(p); path_of(files[n].name, "stat", p, sizeof p); remove(p); files[n].used = 0; return done(chan, cb, READY); }
/* CARDStat: fileName[32], length, time, gameName[4], company[2], bannerFormat, pad, iconAddr,
 * iconFormat(u16), iconSpeed(u16), commentAddr, then offsets the SDK computes. */
s32 CARDGetStatus(s32 chan, s32 n, gptr st)
{
    TRACE("%s\n", "CARDGetStatus");
    if (nocard(chan)) return NOCARD;
    if (n < 0 || n >= MAXFILES || !files[n].used) return NOFILE;
    memcpy(G(st), files[n].stat, 0x6C);
    memset(G(st), 0, 32); memcpy(G(st), files[n].name, strlen(files[n].name));
    wr32(st + 0x20, files[n].size);
    memcpy(G(st + 0x28), G(0x80000000), 4); memcpy(G(st + 0x2C), G(0x80000004), 2);
    return READY;
}
s32 CARDSetStatusAsync(s32 chan, s32 n, gptr st, gptr cb)
{
    TRACE("%s\n", "CARDSetStatusAsync");
    if (nocard(chan)) return done(chan, cb, NOCARD);
    if (n < 0 || n >= MAXFILES || !files[n].used) return done(chan, cb, NOFILE);
    memcpy(files[n].stat, G(st), 0x6C); save_stat(n);
    return done(chan, cb, READY);
}
s32 CARDSetStatus(s32 chan, s32 n, gptr st) { return CARDSetStatusAsync(chan, n, st, 0); }
s32 CARDGetResultCode(s32 chan) { return nocard(chan) ? NOCARD : last_result; }
s32 CARDGetSerialNo(s32 chan, gptr serial) { if (nocard(chan)) return NOCARD; if (serial) { wr32(serial, 0x434F4C4F); wr32(serial + 4, 0x504F5254); } return READY; }
s32 CARDGetAttributes(s32 chan, s32 n, gptr attr) { if (nocard(chan)) return NOCARD; if (attr) wr8(attr, 0); (void)n; return READY; }
s32 CARDSetAttributes(s32 chan, s32 n, u8 attr) { (void)chan; (void)n; (void)attr; return READY; }
/* CARDSetAttributesAsync (0x800B5BE4, unnamed in the decomp) */
s32 fn_800B5BE4(s32 chan, s32 n, u8 attr, gptr cb) { (void)n; (void)attr; return done(chan, cb, nocard(chan) ? NOCARD : READY); }
s32 CARDCancel(gptr fi) { (void)fi; return READY; }
s32 CARDGetSectorSize(s32 chan, gptr size) { if (nocard(chan)) return NOCARD; if (size) wr32(size, SECTOR); return READY; }
s32 CARDGetMemSize(s32 chan, gptr size) { if (nocard(chan)) return NOCARD; if (size) wr16(size, 4); return READY; }
s32 CARDRenameAsync(s32 chan, gptr oldn, gptr newn, gptr cb)
{
    int i = find((const char*)G(oldn)); if (i < 0) return done(chan, cb, NOFILE);
    char a[600], b[600]; path_of(files[i].name, "dat", a, sizeof a);
    snprintf(files[i].name, sizeof files[i].name, "%s", (const char*)G(newn));
    path_of(files[i].name, "dat", b, sizeof b); rename(a, b); save_stat(i);
    return done(chan, cb, READY);
}

/* ---- save slots (host/saveslots.h) ---- */
static const char* save_name(void) { return COLO_XD ? "PokemonXD" : "pokemon_colosseum"; }
int colo_card_slot(void) { load_dir(); return slot ? slot : 1; }

/* A file a new game made and nobody saved in: every copy of the save in it is whole and has been saved 0 times (the count
 * after its first word, which the game's own Continue goes by too). Anything else, a damaged file too, is a save. */
static int never_saved(const char* path)
{
    enum { COPIES = COLO_XD ? 2 : 3, COPY = COLO_XD ? 0x28000 : 0x1E000 };
    static const u8 none[8] = {1, 1, COLO_XD ? 1 : 0, 0, 0, 0, 0, 0};
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    int n = 0;
    for (u8 b[8]; n < COPIES && !fseek(f, 0x6000 + n * COPY, SEEK_SET) && fread(b, 1, 8, f) == 8 && !memcmp(b, none, 8); ) n++;
    fclose(f);
    return n == COPIES;
}

/* slot n's save and the launcher's summary of it, save-info.txt beside it: "trainer=..." and "detail=..." (UTF-8; the
 * launcher writes it again whenever it starts the game, and after) */
static void read_slot_info(ColoCardSlot* s)
{
    char d[520], p[600];
    slot_dir(s->n, d, sizeof d);
    snprintf(p, sizeof p, "%s/%s.dat", d, save_name());
    struct stat st;
    s->has_auto = colo_autosave_newest(d, &s->autosave);
    if (s->has_auto && colo_autosave_promote(d) && s->n == slot) { memset(files, 0, sizeof files); loaded = 0; load_dir(); }
    if (!stat(p, &st) && st.st_size > 0 && st.st_size % SECTOR == 0) { s->has_save = 1; s->saved = (long long)st.st_mtime; s->never_saved = never_saved(p); }
    snprintf(p, sizeof p, "%s/save-info.txt", d);
    FILE* f = fopen(p, "rb");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "trainer=", 8)) snprintf(s->trainer, sizeof s->trainer, "%s", line + 8);
        else if (!strncmp(line, "detail=", 7)) snprintf(s->detail, sizeof s->detail, "%s", line + 7);
    }
    fclose(f);
    if (!s->has_save) s->trainer[0] = s->detail[0] = 0;
}

static int slot_of_name(const char* name)
{
    if (!strcmp(name, "card-a")) return 1;
    if (strncmp(name, "card-a-", 7)) return 0;
    int n = 0;
    for (const char* c = name + 7; *c; c++) { if (*c < '0' || *c > '9' || n > MAX_SLOT) return 0; n = n * 10 + (*c - '0'); }
    return n >= 2 && n <= MAX_SLOT && name[7] != '0' ? n : 0;
}

int colo_card_slots(ColoCardSlot* out, int max)
{
    load_dir();
    u8 seen[MAX_SLOT + 1] = {0};
    char g[420]; games_dir(g, sizeof g);
    DIR* d = opendir(g);
    if (d) {
        struct dirent* e;
        while ((e = readdir(d))) { const int n = slot_of_name(e->d_name); if (n) seen[n] = 1; }
        closedir(d);
    }
    seen[colo_card_slot()] = 1;
    int count = 0;
    for (int n = 1; n <= MAX_SLOT && count < max; n++) {
        if (!seen[n]) continue;
        ColoCardSlot* s = &out[count];
        memset(s, 0, sizeof *s);
        s->n = n;
        read_slot_info(s);
        if (s->has_save || s->has_auto || n == colo_card_slot()) count++;   /* (a folder without any save is no slot, unless it's in use) */
    }
    return count;
}

int colo_card_free_slot(void)
{
    for (int n = 2; n <= MAX_SLOT; n++) {
        char d[520]; struct stat st;
        slot_dir(n, d, sizeof d);
        if (stat(d, &st)) return n;
    }
    return 0;
}

int colo_card_use_slot(int n)
{
    if (guest() || n < 1 || n > MAX_SLOT) return -1;
    load_dir();
    const int was = slot;
    char p[460]; slot_file(p, sizeof p);
    char text[16]; snprintf(text, sizeof text, "%d\n", n);
    if (write_whole(p, text, strlen(text), 0)) { colo_log("card: could not write %s\n", p); return -1; }
    /* a slot left without a save goes (its folder, if empty: rmdir leaves anything in it) */
    if (was > 1 && was != n) {
        char old[520], dat[600]; struct stat st;
        slot_dir(was, old, sizeof old);
        snprintf(dat, sizeof dat, "%s/%s.dat", old, save_name());
        if (stat(dat, &st)) rmdir(old);
    }
    slot = n;
    memset(files, 0, sizeof files);
    loaded = 0;
    load_dir();
    colo_log("card: save slot %d (%s)\n", n, dir);
    return 0;
}

/* ---- auto saves (host/autosave.c) ----
 * One is loaded as the save of the slot it is in, by the same memory card task, which reads it from its own folder. The
 * player's save stays on the card: what is saved next goes over it, as after loading that one. */
static char wanted[600];
static int playing_auto;   /* the save in use came from an auto save */
static int lent;           /* the card's entry for the save is the auto save's own file */

void colo_card_folder(char* out, size_t n) { load_dir(); snprintf(out, n, "%s", dir); }
u32 colo_card_saved_count(void)
{
    char p[600];
    load_dir();
    path_of(save_name(), "dat", p, sizeof p);
    return colo_autosave_count(p);
}
void colo_card_want_auto(const char* id) { load_dir(); colo_autosave_folder(dir, id, wanted, sizeof wanted); }
int colo_card_damaged(void)
{
    char p[600];
    load_dir();
    path_of(save_name(), "dat", p, sizeof p);
    return colo_autosave_damaged(p);
}
int colo_card_playing_auto(void) { return playing_auto; }

void colo_card_load_begin(void)
{
    if (nocard(0) || guest()) return;
    load_dir();
    const int promoted = colo_autosave_promote(dir);
    if (promoted || !colo_card_saved_count()) {   /* (a card the game found empty, or one whose only saves are auto saves) */
        memset(files, 0, sizeof files);
        loaded = 0;
        load_dir();
    }
    snprintf(reading, sizeof reading, "%s", wanted);
    playing_auto = reading[0] != 0;
    wanted[0] = 0;
    if (!reading[0] || find(save_name()) >= 0) return;
    /* no file of the player's yet, and none could be made (a full disk): the auto save's is on the card while it is read */
    char p[700];
    struct stat st;
    snprintf(p, sizeof p, "%s/%s.dat", reading, save_name());
    for (int i = 0; i < MAXFILES && !stat(p, &st); i++) if (!files[i].used) {
        CFile* f = &files[i]; memset(f, 0, sizeof *f);
        f->used = 1; f->size = (u32)st.st_size;
        snprintf(f->name, sizeof f->name, "%s", save_name());
        snprintf(p, sizeof p, "%s/%s.stat", reading, save_name());
        FILE* s = fopen(p, "rb"); if (s) { if (fread(f->stat, 1, sizeof f->stat, s)) {} fclose(s); }
        lent = 1;
        break;
    }
}
void colo_card_load_end(void)
{
    if (!reading[0]) return;
    colo_log("card: played on from the auto save %s\n", reading);
    reading[0] = 0;
    if (lent) { lent = 0; memset(files, 0, sizeof files); loaded = 0; load_dir(); }
    /* the game only saves over a card whose save is no newer than the one it loaded, by their counts (memcard.c fn_801CF9C8; XD: _memcardExamineHeader) */
    const gptr task = rd32(AUTOSAVE_TASK);
    const u32 own = colo_card_saved_count();
    if (task && (s32)rd32(task + 0x2C) < (s32)own) wr32(task + 0x2C, own);
}
