/* Auto saves, both games': the game saves by itself while the player walks around, beside the player's own save and never
 * over it. What differs between the games, their saves' format, is in host/autosavegame.h, .c and host/xd/autosavegame.c.
 *
 * Each memory card folder (host/card.c, one for each save slot) has a folder auto, and in it a folder for each auto save,
 * named by a number that only grows: the card file, the PC boxes beside it and info.txt, all that Continue needs. One is
 * written under another name, put on the disk, and renamed into place, so there is never half of one, whatever stops the
 * app. The newest is kept, and three more about ten minutes of play apart.
 *
 * When: the player is in control on a field floor (free_to_walk in the games' cheathooks.c) where SAVE would save
 * (colo_autosave_can), something happened since the last save, and it is a new room, the end of a battle, the
 * field menu opening, a minute since the last one, or the app going away.
 *
 * What: the save in use as it would be saved now, copied in one go, then put back byte for byte, so the game goes on as if
 * nothing had happened. Making the card file of it and writing it is another thread's work.
 *
 * COLO_AUTOSAVE=0 turns it off. COLO_AUTOSAVE_EVERY=seconds is a test aid, for the minute. */
#include "colo.h"
#include "autosavegame.h"
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(path, mode) _mkdir(path)
#else
#include <fcntl.h>
#endif

#define TASK_COUNT 0x2C             /* the memory card task's count of the save last read or written */
#define NAME AUTOSAVE_NAME
enum { KEEP = 3, APART = 600, MOST = 64 };

extern u32 VIGetRetraceCount(void);
extern u32 gamedatasaveGetStatus(gptr data, s32 kind);
extern gptr savedataGetStatus(gptr save, u32 kind);
extern int colo_file_sync(FILE* f);

static int enabled(void)
{
    extern int colo_netcoop_guest(void), colo_online_enabled(void);
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_AUTOSAVE"); on = !(e && !strcmp(e, "0")) && !getenv("COLO_NOCARD"); }
    return on && !colo_netcoop_guest() && !colo_online_enabled();
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static double every(void) { static double s; if (!s) { const char* e = getenv("COLO_AUTOSAVE_EVERY"); s = e && atof(e) > 0 ? atof(e) : 60; } return s; }

/* what goes with the card file, all that a save names in it, and then what a save is in: the .dat last, with it it is one */
static const char* const beside_exts[BESIDE] = AUTOSAVE_BESIDE;
static const char* const parts[] = {"boxes", "boxes2", "shadows", "stat", "dat"};
enum { PARTS = sizeof parts / sizeof *parts };

/* ---- folders ---- */

static void folder_of(const char* card, const char* name, char* out, size_t n) { snprintf(out, n, name ? "%s/auto/%s" : "%s/auto", card, name); }
void colo_autosave_folder(const char* card, const char* id, char* out, size_t n) { folder_of(card, id, out, n); }

static int number(const char* name) { return strlen(name) == 8 && strspn(name, "0123456789") == 8 ? atoi(name) : 0; }
static int older(const void* a, const void* b) { return *(const int*)a - *(const int*)b; }
static int list(const char* card, int* out)
{
    char p[600];
    folder_of(card, NULL, p, sizeof p);
    DIR* d = opendir(p);
    if (!d) return 0;
    int n = 0;
    for (struct dirent* e; n < MOST && (e = readdir(d));) if (number(e->d_name)) out[n++] = number(e->d_name);
    closedir(d);
    qsort(out, (size_t)n, sizeof *out, older);
    return n;
}

static void remove_folder(const char* p)
{
    DIR* d = opendir(p);
    if (!d) return;
    for (struct dirent* e; (e = readdir(d));) {
        char f[900];
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(f, sizeof f, "%s/%s", p, e->d_name);
        remove(f);
    }
    closedir(d);
    rmdir(p);
}

static void sync_folder(const char* p)
{
#ifndef _WIN32
    const int fd = open(p, O_RDONLY);
    if (fd >= 0) { if (fsync(fd)) {} close(fd); }
#else
    (void)p;
#endif
}

static int write_file(const char* folder, const char* name, const void* bytes, size_t size)
{
    char p[700];
    snprintf(p, sizeof p, "%s/%s", folder, name);
    FILE* f = fopen(p, "wb");
    if (!f) return -1;
    int ok = fwrite(bytes, 1, size, f) == size;
    if (colo_file_sync(f)) ok = 0;
    if (fclose(f)) ok = 0;
    return ok ? 0 : -1;
}

static int read_info(const char* card, int id, ColoAutoSave* s)
{
    char p[700], line[160];
    struct stat st;
    memset(s, 0, sizeof *s);
    snprintf(s->id, sizeof s->id, "%08d", id);
    folder_of(card, s->id, p, sizeof p);
    const size_t n = strlen(p);
    snprintf(p + n, sizeof p - n, "/" NAME ".dat");
    if (stat(p, &st) || st.st_size != FILE_SIZE) return 0;
    s->saved = (long long)st.st_mtime;
    snprintf(p + n, sizeof p - n, "/info.txt");
    FILE* f = fopen(p, "rb");
    if (!f) return 1;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "trainer=", 8)) snprintf(s->trainer, sizeof s->trainer, "%s", line + 8);
        else if (!strncmp(line, "place=", 6)) snprintf(s->place, sizeof s->place, "%s", line + 6);
        else if (!strncmp(line, "played=", 7)) s->played = (unsigned)strtoul(line + 7, NULL, 10);
        else if (!strncmp(line, "saved=", 6)) s->saved = strtoll(line + 6, NULL, 10);
    }
    fclose(f);
    return 1;
}

/* ---- the writing, on a thread of its own ---- */

typedef ColoAutoJob Job;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static Job* waiting;          /* the next to write */
static int writing;
static int outcome;           /* 1 written, -1 not: the game's thread takes it and says so */
static void done(int ok) { __atomic_store_n(&outcome, ok ? 1 : -1, __ATOMIC_RELEASE); }

/* the stand-in for a card's .stat: what the game sets of it (task state 23) */
static void make_stat(u8 s[0x6C])
{
    memset(s, 0, 0x6C);
    memcpy(s, NAME, sizeof NAME - 1);
    put32(s + 0x20, FILE_SIZE);
    memcpy(s + 0x28, AUTOSAVE_GAME, 6);
    s[0x2E] = 2;
    put32(s + 0x30, 0x40);
    put32(s + 0x34, AUTOSAVE_ICONS);
}

/* one goes whole: first its name, then what is in it */
static void drop(const char* card, int n)
{
    char from[600], to[600], id[16];
    snprintf(id, sizeof id, "%08d", n);
    folder_of(card, id, from, sizeof from);
    folder_of(card, "old", to, sizeof to);
    remove_folder(to);
    if (rename(from, to)) return;
    folder_of(card, NULL, from, sizeof from);
    sync_folder(from);
    remove_folder(to);
}

/* the newest, and KEEP more at least APART seconds of play from each other. One with more play in it than the one made
 * after it stays as well: the player went back to an older save there, and that is as far as the other way got */
static void tidy(const char* card, int* ids, int n)
{
    ColoAutoSave a, b, after;
    for (int i = n - 2; i > 0; i--) {   /* (the newest but one is new enough to have no distance yet: so each is held to the one before it) */
        if (!read_info(card, ids[i], &a) || !read_info(card, ids[i - 1], &b)) continue;
        if (read_info(card, ids[i + 1], &after) && after.played < a.played) continue;
        if (a.played >= b.played && a.played - b.played < APART) {
            drop(card, ids[i]);
            memmove(ids + i, ids + i + 1, (size_t)(n - i - 1) * sizeof *ids);
            n--;
        }
    }
    for (int i = 0; i < n - 1 - KEEP; i++) drop(card, ids[i]);
}

static int write_job(const Job* j)
{
    char making[600], place[600], id[16];
    int ids[MOST + 1];
    folder_of(j->card, NULL, making, sizeof making);
    mkdir(making, 0755);
    folder_of(j->card, "old", making, sizeof making);   /* (what a killed app left) */
    remove_folder(making);
    folder_of(j->card, "new", making, sizeof making);
    remove_folder(making);
    if (mkdir(making, 0755)) return -1;
    u8* file = calloc(1, FILE_SIZE);
    int ok = file != NULL;
    if (ok) {
        memcpy(file, AUTOSAVE_TITLE, sizeof AUTOSAVE_TITLE - 1);
        colo_autosave_make(j, file);
        u32 sum = 0;
        for (u32 i = 0; i < 0xE90; i++) sum += get32(file + i * 4);
        put32(file + 0x3A40, sum);
        u8 stat[0x6C];
        make_stat(stat);
        for (int i = 0; i < BESIDE && ok; i++) {
            char name[64];
            snprintf(name, sizeof name, NAME ".%s", beside_exts[i]);
            if (j->beside[i].bytes) ok = !write_file(making, name, j->beside[i].bytes, j->beside[i].size);
        }
        ok = ok && !write_file(making, NAME ".dat", file, FILE_SIZE) && !write_file(making, NAME ".stat", stat, sizeof stat) &&
             !write_file(making, "info.txt", j->info, strlen(j->info));
    }
    free(file);
    if (ok) {
        int n = list(j->card, ids);
        snprintf(id, sizeof id, "%08d", n ? ids[n - 1] + 1 : 1);
        folder_of(j->card, id, place, sizeof place);
        sync_folder(making);
        ok = !rename(making, place);
        if (ok) {
            folder_of(j->card, NULL, making, sizeof making);
            sync_folder(making);
            ids[n] = atoi(id);
            tidy(j->card, ids, n + 1);
            colo_log("auto save: %s written\n", place);
            return 0;
        }
    }
    colo_log("auto save: could not write %s: %s\n", making, strerror(errno));
    remove_folder(making);
    return -1;
}

static void free_job(Job* j) { if (j) for (int i = 0; i < BESIDE; i++) free(j->beside[i].bytes); free(j); }
static void* writer(void* unused)
{
    (void)unused;
    pthread_mutex_lock(&lock);
    for (;;) {
        while (!waiting) pthread_cond_wait(&changed, &lock);
        Job* j = waiting;
        waiting = NULL;
        writing = 1;
        pthread_mutex_unlock(&lock);
        const int r = write_job(j);
        free_job(j);
        pthread_mutex_lock(&lock);
        writing = 0;
        done(!r);
        pthread_cond_broadcast(&changed);
    }
    return NULL;
}
static void finish(void)
{
    pthread_mutex_lock(&lock);
    while (waiting || writing) pthread_cond_wait(&changed, &lock);
    pthread_mutex_unlock(&lock);
}
static void give(Job* j)
{
    static int started;
    if (!started) {
        pthread_t t;
        if (pthread_create(&t, NULL, writer, NULL)) { done(!write_job(j)); free_job(j); return; }
        pthread_detach(t);
        started = 1;
    }
    pthread_mutex_lock(&lock);
    free_job(waiting);   /* (never reached: one a minute) */
    waiting = j;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}

/* ---- the save in use, as it would be saved now ---- */

static void utf8(char* out, size_t size, gptr text)
{
    size_t n = 0;
    for (int i = 0; text && i < 40; i++) {
        const u16 c = rd16(text + 2 * (u32)i);
        if (!c || c == 0xFFFF) break;
        if (n + 4 > size) break;
        if (c < 0x20) continue;
        if (c < 0x80) out[n++] = (char)c;
        else if (c < 0x800) { out[n++] = (char)(0xC0 | c >> 6); out[n++] = (char)(0x80 | (c & 0x3F)); }
        else { out[n++] = (char)(0xE0 | c >> 12); out[n++] = (char)(0x80 | (c >> 6 & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    }
    out[n] = 0;
}

static int save_now(const char* why)
{
    extern u8* colo_pc_boxes_extra(u32* size);
    extern void colo_card_folder(char* out, size_t n);
    extern u32 colo_card_saved_count(void);
    extern gptr heroBiosGetNamePtr(gptr hero), GSmsgGetGSchar(u32 key);
    const gptr save = rd32(AUTOSAVE_SAVE), task = rd32(AUTOSAVE_TASK);
    if (!save || !task || rd32(task) || !colo_autosave_can()) {
        if (getenv("COLO_DEBUG_CARD")) colo_log("auto save: not now: save %x, card task %x (%d), can save %d\n", save, task, task ? (int)rd32(task) : -1, colo_autosave_can());
        return 0;
    }
    static u8 before[BODY];
    static u8* extra_before;
    u32 extra_size;
    u8* const extra = colo_pc_boxes_extra(&extra_size);   /* (the forms in them are turned as well, and not all turn back the same) */
    if (extra && !extra_before) extra_before = malloc(extra_size);
    Job* j = calloc(1, sizeof *j);
    if (!j || (extra && !extra_before)) { free(j); return 0; }
    colo_card_folder(j->card, sizeof j->card);
    const u32 own = colo_card_saved_count(), last = rd32(task + TASK_COUNT);
    j->count = ((s32)last > (s32)own ? last : own) + 1;
    memcpy(before, G(save), BODY);
    if (extra) memcpy(extra_before, extra, extra_size);
    const int ok = colo_autosave_take(j);
    memcpy(G(save), before, BODY);
    if (extra) memcpy(extra, extra_before, extra_size);
    if (!ok) { if (getenv("COLO_DEBUG_CARD")) colo_log("auto save: not now: no place to come back to, or no memory\n"); free_job(j); return 0; }
    char trainer[48], place[64];
    const u32 name = colo_autosave_place();
    utf8(trainer, sizeof trainer, heroBiosGetNamePtr(savedataGetStatus(0, 2)));
    utf8(place, sizeof place, name ? GSmsgGetGSchar(name) : 0);
    snprintf(j->info, sizeof j->info, "trainer=%s\nplace=%s\nplayed=%u\nsaved=%lld\n", trainer, place, gamedatasaveGetStatus(0, 6), (long long)time(NULL));
    colo_log("auto save: %s, at \"%s\"\n", why, place);
    give(j);
    return 1;
}

/* ---- when ---- */

enum { SETTLE = 45 };          /* the player has been in control this long (retraces) after a new room or a battle */
static int dirty, big;         /* since the last save: something happened; a new room or a battle */
static double saved_at;        /* the last save, the player's or an auto save */
static double asked_at;        /* the last time it couldn't be done: asked again two seconds on */
static f32 stood[3];           /* where the hero was at the last save, */
static int placed;             /* once there is a hero on a field to ask */
static u32 free_since, free_at;
static int was_free, windows, windows_then;

void colo_autosave_changed(int is_big) { dirty = 1; if (is_big) { big = 1; was_free = 0; } else windows++; }

static const f32* stands(void)
{
    extern void heroMoveGetHeroPos(gptr out);
    static gptr vec;
    static f32 at[3];
    if (!vec) vec = colo_low_alloc(16);
    if (vec) { heroMoveGetHeroPos(vec); for (u32 i = 0; i < 3; i++) at[i] = rdf32(vec + i * 4); }
    return at;
}
static int moved(void)
{
    const f32* at = stands();
    return fabsf(at[0] - stood[0]) + fabsf(at[2] - stood[2]) > 5;
}
static void saved(void) { dirty = big = 0; saved_at = now(); placed = 0; }
static void try_save(const char* why)
{
    extern void sms_gx_spend(int kind, double seconds);
    const double from = now();
    const int ok = save_now(why);
    sms_gx_spend(5, now() - from);   /* (SPENT_SAVE) */
    if (ok) saved();
    else asked_at = now();
}

static void say(void)
{
    extern void colo_touch_note(const char* text);
    extern void colo_touch_saved(void);
    static int told;
    const int o = __atomic_exchange_n(&outcome, 0, __ATOMIC_ACQ_REL);
    if (!o) return;
    if (o < 0) { dirty = 1; saved_at = now(); }   /* what it held is not saved: again in a minute, or on leaving */
    if (o > 0) { colo_touch_saved(); told = 0; }
    else if (!told++) colo_touch_note("Auto save didn't work. Is your phone full?");
}

void colo_autosave_field(int free)
{
    if (!enabled()) return;
    say();
    const u32 at = VIGetRetraceCount();
    if (!free) { was_free = 0; return; }
    if (!was_free) { was_free = 1; free_since = at; if (!saved_at) saved_at = now(); }
    free_at = at;
    if (!placed) { memcpy(stood, stands(), sizeof stood); placed = 1; }
    windows_then = windows;
    const double since = now() - saved_at;
    if (at - free_since < SETTLE || now() - asked_at < 2) return;
    if (big && since >= (every() < 15 ? every() : 15)) try_save("a new room or a battle");
    else if (since >= every() && (dirty || moved())) try_save("time");
}

void colo_autosave_soon(void)
{
    if (enabled() && was_free && dirty && now() - saved_at >= (every() < 15 ? every() : 15)) try_save("the menu");
}

void colo_autosave_leave(void)
{
    if (!enabled()) return;
    if (was_free && VIGetRetraceCount() - free_at <= 8 && windows == windows_then && (dirty || moved())) try_save("leaving");
    finish();
}

void colo_autosave_card(unsigned task, int after, int result)
{
    if (!after) { finish(); return; }   /* (both read the PC boxes' files, and a load may read an auto save) */
    if ((task == 4 && result == 4) || task == 1 || task == 2) saved();
}

/* ---- for the list of saves ---- */

int colo_autosave_newest(const char* card, ColoAutoSave* out)
{
    int ids[MOST + 1];
    finish();
    for (int i = list(card, ids) - 1; i >= 0; i--) if (read_info(card, ids[i], out)) return 1;
    return 0;
}

/* the card file's copies that hold a game: the highest count (0: none, as the file the game makes before a first save) */
static u32 saved_count(const char* path)
{
    FILE* f = fopen(path, "rb");
    u32 most = 0;
    for (int i = 0; f && i < COPIES; i++) {
        u8 h[0x20];
        if (fseek(f, HEAD + (long)i * COPY, SEEK_SET) || fread(h, 1, sizeof h, f) != sizeof h) break;
        const u32 count = colo_autosave_copy_count(h);
        if ((s32)count > (s32)most) most = count;
    }
    if (f) fclose(f);
    return most;
}
u32 colo_autosave_count(const char* path) { return saved_count(path); }

/* nothing of the player's is in the card file: there is none, or it is the one the game makes before a first save, to the
 * byte. A damaged save, or a file that can't be read, is not that, and
 * is never written over */
static int never_saved(const char* path)
{
    struct stat st;
    if (stat(path, &st)) return errno == ENOENT;
    if (st.st_size != FILE_SIZE) return 0;
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    int blank = 1;
    static u8 c[COPY];
    for (int i = 0; blank && i < COPIES; i++)
        if (fseek(f, HEAD + (long)i * COPY, SEEK_SET) || fread(c, 1, COPY, f) != COPY || !colo_autosave_copy_blank(c)) blank = 0;
    fclose(f);
    return blank;
}

static int copy_file(const char* from, const char* to)
{
    char making[760];
    snprintf(making, sizeof making, "%s.new", to);
    FILE* in = fopen(from, "rb");
    if (!in) return -1;
    FILE* out = fopen(making, "wb");
    int ok = out != NULL;
    static u8 part[65536];
    for (size_t n; ok && (n = fread(part, 1, sizeof part, in)) > 0;) ok = fwrite(part, 1, n, out) == n;
    if (ferror(in)) ok = 0;
    fclose(in);
    if (out) { if (colo_file_sync(out)) ok = 0; if (fclose(out)) ok = 0; }
#ifdef _WIN32
    if (ok) remove(to);
#endif
    if (!ok || rename(making, to)) { remove(making); return -1; }
    return 0;
}

/* 1: there is a card file, it can be read, the player's game was in it, and no copy in it is whole: the game can't load it */
int colo_autosave_damaged(const char* path)
{
    struct stat st;
    if (stat(path, &st) || never_saved(path)) return 0;
    if (st.st_size != FILE_SIZE) return 1;
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    static u8 c[COPY];
    int bad = 1, unread = 0;
    for (int i = 0; !unread && i < COPIES; i++) {
        if (fseek(f, HEAD + (long)i * COPY, SEEK_SET) || fread(c, 1, COPY, f) != COPY) unread = 1;
        else if (!colo_autosave_copy_head(c)) { fclose(f); return 1; }
        else if (bad && colo_autosave_copy_whole(c)) bad = 0;
    }
    fclose(f);
    return bad && !unread;
}

static int same_file(const char* a, const char* b)
{
    static u8 x[65536], y[65536];
    FILE* f = fopen(a, "rb");
    FILE* g = f ? fopen(b, "rb") : NULL;
    int same = g != NULL;
    for (size_t n = 1; same && n;) {
        n = fread(x, 1, sizeof x, f);
        same = fread(y, 1, sizeof y, g) == n && !memcmp(x, y, n) && !ferror(f) && !ferror(g);
    }
    if (g) fclose(g);
    if (f) fclose(f);
    return same;
}

/* a damaged save is kept, in damaged/ and the time it was made, before an auto save takes its place. It is put together
 * beside that and named last: a folder there is whole, and never written to again. If the auto save then gets only half
 * way in, the card has its boxes beside the damaged save: the next try must not keep those over the player's */
static int set_aside(const char* card)
{
    char from[700], making[640], folder[640], to[760];
    struct stat st;
    snprintf(from, sizeof from, "%s/" NAME ".dat", card);
    if (stat(from, &st)) return 0;
    const long long made = (long long)st.st_mtime;
    snprintf(folder, sizeof folder, "%s/damaged", card);
    mkdir(folder, 0755);
    for (int k = 1;; k++) {
        if (k > 99) return 0;
        if (k == 1) snprintf(folder, sizeof folder, "%s/damaged/%lld", card, made);
        else snprintf(folder, sizeof folder, "%s/damaged/%lld-%d", card, made, k);
        if (stat(folder, &st)) { if (errno == ENOENT) break; return 0; }
        snprintf(to, sizeof to, "%s/" NAME ".dat", folder);
        if (same_file(from, to)) return 1;
    }
    snprintf(making, sizeof making, "%s/damaged/new", card);
    remove_folder(making);
    if (mkdir(making, 0755)) return 0;
    for (int i = 0; i < PARTS; i++) {
        snprintf(from, sizeof from, "%s/" NAME ".%s", card, parts[i]);
        snprintf(to, sizeof to, "%s/" NAME ".%s", making, parts[i]);
        if (stat(from, &st) && errno == ENOENT) continue;
        if (copy_file(from, to)) { colo_log("auto save: could not keep the damaged %s: %s\n", from, strerror(errno)); remove_folder(making); return 0; }
    }
    sync_folder(making);
    if (rename(making, folder)) { colo_log("auto save: could not keep the damaged save in %s: %s\n", folder, strerror(errno)); remove_folder(making); return 0; }
    snprintf(making, sizeof making, "%s/damaged", card);
    sync_folder(making);
    colo_log("auto save: the save in %s is damaged: kept in %s\n", card, folder);
    return 1;
}

int colo_autosave_promote(const char* card)
{
    char own[700], from[700], to[700], folder[600];
    ColoAutoSave a;
    snprintf(own, sizeof own, "%s/" NAME ".dat", card);
    if (!colo_autosave_newest(card, &a)) return 0;
    if (!never_saved(own) && !(colo_autosave_damaged(own) && set_aside(card))) return 0;
    folder_of(card, a.id, folder, sizeof folder);
    for (int i = 0; i < PARTS; i++) {
        snprintf(from, sizeof from, "%s/" NAME ".%s", folder, parts[i]);
        snprintf(to, sizeof to, "%s/" NAME ".%s", card, parts[i]);
        struct stat st;
        if (i < PARTS - 2 && stat(from, &st) && errno == ENOENT) continue;   /* (a save that names no such file) */
        if (copy_file(from, to)) { colo_log("auto save: could not copy %s: %s\n", from, strerror(errno)); return 0; }
    }
    sync_folder(card);
    colo_log("auto save: %s has no save of its own that loads: its newest auto save is it now\n", card);
    return 1;
}
