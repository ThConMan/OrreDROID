/* XD test aid: step mode, for playing the story by scripted input (COLO_STEP=DIR, deterministic runs).
 *
 * The game stops at a pad read and waits for a command line on the FIFO DIR/in; DIR/status says where it is (pad
 * reads, retrace, floor, the player's place and facing, the camera's turn, the last window and message). Commands:
 *   add ENTRIES          COLO_INPUT entries (absolute reads), for this read on
 *   run N [STOP]         go on N reads; STOP = letters: w a window opens, m a new message, f the floor changes,
 *                        c the field runs again (30 reads) after a message
 *   walk X Z N [TOL]     steer the main stick to field place X Z (within TOL, default 1.5), at most N reads
 *   mash N PERIOD BTN [STOP]  press BTN (hex) every PERIOD reads, N reads
 *   threads              log the GS threads' stacks
 *   quit                 end the run
 * Every input the step mode itself gives (walk, mash) is appended to DIR/route.txt as COLO_INPUT entries, as are
 * the add lines, so a session replays as a plain COLO_INPUT. Each message window opened (a talk, a script's or a
 * menu's message) is logged as "msg ID @READ: text", with or without step mode (COLO_MSG_LOG=1). */
#include "../colo.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

extern u32 colo_test_reads;
extern void (*colo_test_step_before)(void);
extern int (*colo_test_step_input)(u16* buttons, s8* x, s8* y);
extern void colo_test_add_input(const char* script);
extern u32 colo_test_window(u32* opened_at);
extern u32 VIGetRetraceCount(void);
extern s32 GSfloorGetCurrent(void);
extern void heroMoveGetHeroPos(void* v);
extern void heroMoveGetHeroRot(void* v);
extern f32 cameraGetRotY(void);
extern gptr colo_low_alloc(u32 size);
extern void* GScolsys2GetCCDFileHead(void);
extern u32 GSflagGet(u32 id);
extern s32 peopleBiosGetMaxNum(void);
extern void* peopleBiosGetWorkPtr(s32 index);
extern void* peopleBiosGetPosPtr(void* work);

static const char* dir;
static struct { u32 frames, read; f32 x, y, z, rot, cam; } hero;

/* heroMoveMain (warp.c's wrap): the player's place, once a field frame */
void colo_xd_story_frame(void)
{
    static int pos_log = -1;   /* test aid: COLO_XD_POS_LOG=1, the player's place once a retrace (walking speed at any frame rate) */
    if (pos_log < 0) pos_log = getenv("COLO_XD_POS_LOG") != NULL;
    if (pos_log) {
        static u32 last;
        static gptr pbuf;
        if (!pbuf) pbuf = colo_low_alloc(16);
        if (pbuf && VIGetRetraceCount() != last) {
            last = VIGetRetraceCount();
            heroMoveGetHeroPos(G(pbuf));
            colo_log("pos %u %.4f %.4f %.4f\n", last, rdf32(pbuf), rdf32(pbuf + 4), rdf32(pbuf + 8));
        }
    }
    if (!dir) return;
    static gptr buf;
    if (!buf) buf = colo_low_alloc(32);
    if (!buf) return;
    heroMoveGetHeroPos(G(buf)); heroMoveGetHeroRot(G(buf + 16));
    hero.x = rdf32(buf); hero.y = rdf32(buf + 4); hero.z = rdf32(buf + 8);
    hero.rot = rdf32(buf + 20); hero.cam = cameraGetRotY();
    hero.frames++; hero.read = colo_test_reads;
}

/* messages */
static u32 last_msg, msg_count, msg_read;
static char last_text[160];
static void msg_text(gptr p, char* out, size_t n)
{
    size_t o = 0;
    for (int i = 0; p && i < 400 && o + 2 < n; i++) {
        u16 c = rd16(p); p += 2;
        if (!c) break;
        if (c == 0xFFFF) {
            u8 k = rd8(p); p++;
            if (k == 0x07 || k == 0x09 || k == 0x38 || k == 0x52 || k == 0x53 || k == 0x5B || k == 0x5C) p++;
            out[o++] = k == 0x00 ? ' ' : '|';
            continue;
        }
        out[o++] = c >= 0x20 && c < 0x7F ? (char)c : c == 0xE9 ? 'e' : '?';
    }
    out[o] = 0;
}
/* the message windows' openings from other units (a talk, a script's message, a menu's): the id and its text */
extern void* GSmsgGetGSchar(u32 id);
static void msg_opened(u32 id)
{
    static int on = -1;
    if (on < 0) on = getenv("COLO_STEP") || getenv("COLO_MSG_LOG");
    if (!on) return;
    void* t = id < 0x100000 ? GSmsgGetGSchar(id) : 0;
    if (t) msg_text(GA(t), last_text, sizeof last_text); else snprintf(last_text, sizeof last_text, "(text at %x)", id);
    last_msg = id; msg_count++; msg_read = colo_test_reads;
    colo_log("msg %x @%u: %s\n", id, colo_test_reads, last_text);
}
extern s32 __real_winMsgOpenField(u32 msg, int a, int b);
s32 __wrap_winMsgOpenField(u32 msg, int a, int b) { msg_opened(msg); return __real_winMsgOpenField(msg, a, b); }
extern s32 __real_winMsgOpenFieldWithSE(u32 msg, int a, int b, int se);
s32 __wrap_winMsgOpenFieldWithSE(u32 msg, int a, int b, int se) { msg_opened(msg); return __real_winMsgOpenFieldWithSE(msg, a, b, se); }
extern s32 __real_winMsgOpen(int type, u32 msg, int a, int b);
s32 __wrap_winMsgOpen(int type, u32 msg, int a, int b) { msg_opened(msg); return __real_winMsgOpen(type, msg, a, b); }
extern s32 __real_winMsgOpenWithSE(int type, u32 msg, int a, int b, int se);
s32 __wrap_winMsgOpenWithSE(int type, u32 msg, int a, int b, int se) { msg_opened(msg); return __real_winMsgOpenWithSE(type, msg, a, b, se); }

/* the step mode's state */
static u32 stop_at = 1, seq;
static char stop_on[8];
static u32 stop_msgs, stop_floor, stop_win, stop_winread;
static char reason[64] = "start";
static enum { NONE, WALK, MASH } drive;
static f32 tx, tz, tol; static u32 drive_end, mash_period, mash_btn, drive_start;
static f32 stuck_x, stuck_z; static u32 stuck_read;
static FILE* route;
/* a run of equal stick input being given, to log as one range entry */
static u32 run_from, run_to; static s8 run_x, run_y; static int run_open;

static void flush_run(void)
{
    if (run_open && route) { fprintf(route, "%u-%u:0000:%d:%d\n", run_from, run_to, run_x, run_y); fflush(route); }
    run_open = 0;
}
static void write_status(void)
{
    char tmp[1024], path[1024];
    snprintf(tmp, sizeof tmp, "%s/status.tmp", dir); snprintf(path, sizeof path, "%s/status", dir);
    FILE* f = fopen(tmp, "w");
    if (!f) return;
    u32 wread, win = colo_test_window(&wread);
    fprintf(f, "seq %u\nreason %s\nreads %u\nretrace %u\nfloor 0x%x\npos %.2f %.2f %.2f\nrot %.3f\ncam %.3f\nfield_frames %u\nfield_age %u\n"
               "window %x %u\nmsg %x %u %s\n", ++seq, reason, colo_test_reads, VIGetRetraceCount(), (u32)GSfloorGetCurrent(), hero.x, hero.y,
            hero.z, hero.rot, hero.cam, hero.frames, colo_test_reads - hero.read, win, colo_test_reads - wread, last_msg, msg_count, last_text);
    /* the story's progress (flag 0x3C4, which floor scripts compare with: method 0:0x85) */
    if (hero.frames && colo_test_reads - hero.read < 8) fprintf(f, "story 0x%x\n", GSflagGet(0x3C4));
    /* the floor's collision file, as a signature that tools can match to its archive: the record count and the
     * triangle counts of each record's six groups */
    if (hero.frames && colo_test_reads - hero.read < 8 && GScolsys2GetCCDFileHead()) {
        gptr h = GA(GScolsys2GetCCDFileHead()), r = rd32(h);
        u32 n = rd32(h + 4);
        fprintf(f, "ccd %u", n);
        for (u32 i = 0; i < n && i < 512; i++, r += 0x40)
            for (u32 g = 0; g < 6; g++) { gptr b = rd32(r + 0x24 + g * 4); fprintf(f, "%c%u", g ? ',' : ' ', b ? rd32(b + 4) : 0); }
        fprintf(f, "\n");
    }
    /* the people on the floor (only while the field runs: their table is the floor's) */
    if (hero.frames && colo_test_reads - hero.read < 8) {
        s32 n = peopleBiosGetMaxNum();
        for (s32 i = 0; i < n && i < 256; i++) {
            void* w = peopleBiosGetWorkPtr(i);
            if (!w) continue;
            gptr g = GA(w);
            if (!rd8(g) || !rd32(g + 8)) continue;
            gptr pp = GA(peopleBiosGetPosPtr(w));
            f32 px = rdf32(pp), py = rdf32(pp + 4), pz = rdf32(pp + 8);
            fprintf(f, "person %u %u obj %x at %.1f %.1f %.1f dist %.1f%s\n", rd32(g + 0x14), rd32(g + 0x18), rd32(g + 0x1C), px, py, pz,
                    sqrtf((px - hero.x) * (px - hero.x) + (pz - hero.z) * (pz - hero.z)), rd8(g + 0xD) ? "" : " hidden");
        }
    }
    fclose(f);
    rename(tmp, path);
}
static void command(char* line)
{
    char* nl = strchr(line, '\n'); if (nl) *nl = 0;
    char op[16] = ""; sscanf(line, "%15s", op);
    const char* rest = line + strlen(op); while (*rest == ' ') rest++;
    unsigned n = 0, p = 0, b = 0; float x = 0, z = 0, t = 1.5f; char st[8] = "";
    drive = NONE; stop_on[0] = 0;
    snprintf(reason, sizeof reason, "running");
    if (!strcmp(op, "add")) {
        colo_test_add_input(rest);
        if (route) { fprintf(route, "%s\n", rest); fflush(route); }
        stop_at = colo_test_reads;   /* stay */
        snprintf(reason, sizeof reason, "added");
    } else if (!strcmp(op, "run") && sscanf(rest, "%u %7s", &n, st) >= 1) {
        stop_at = colo_test_reads + n; snprintf(stop_on, sizeof stop_on, "%s", st);
    } else if (!strcmp(op, "walk") && sscanf(rest, "%f %f %u %f", &x, &z, &n, &t) >= 3) {
        drive = WALK; tx = x; tz = z; tol = t; drive_start = colo_test_reads; drive_end = stop_at = colo_test_reads + n;
        stuck_x = hero.x; stuck_z = hero.z; stuck_read = colo_test_reads;
        snprintf(stop_on, sizeof stop_on, "fw");
    } else if (!strcmp(op, "mash") && sscanf(rest, "%u %u %x %7s", &n, &p, &b, st) >= 3) {
        drive = MASH; mash_period = p ? p : 30; mash_btn = b; drive_start = colo_test_reads; drive_end = stop_at = colo_test_reads + n;
        snprintf(stop_on, sizeof stop_on, "%s", st);
    } else if (!strcmp(op, "threads")) {   /* the GS threads' stacks, into the log */
        extern void colo_xd_dump_threads(void);
        colo_xd_dump_threads(); fflush(NULL);
        stop_at = colo_test_reads; snprintf(reason, sizeof reason, "threads");
    } else if (!strcmp(op, "quit")) {
        if (route) fclose(route);
        colo_log("step: quit at read %u\n", colo_test_reads); fflush(NULL); _exit(0);
    } else {
        stop_at = colo_test_reads; snprintf(reason, sizeof reason, "bad command");
    }
    stop_msgs = msg_count; stop_floor = (u32)GSfloorGetCurrent(); stop_win = colo_test_window(&stop_winread);
}
static void wait_command(void)
{
    flush_run();
    while (colo_test_reads >= stop_at) {
        write_status();
        fflush(NULL);
        char path[1024]; snprintf(path, sizeof path, "%s/in", dir);
        FILE* f = fopen(path, "r");   /* (a FIFO: waits for the writer) */
        if (!f) { colo_log("step: can't open %s\n", path); _exit(1); }
        char line[65536];
        if (fgets(line, sizeof line, f)) command(line);
        fclose(f);
    }
}
static void stop(const char* why) { snprintf(reason, sizeof reason, "%s", why); stop_at = colo_test_reads; drive = NONE; }
static void before(void)
{
    if (!dir) return;
    if (colo_test_reads > stop_at) stop_at = colo_test_reads;
    if (colo_test_reads < stop_at) {
        /* events since the command */
        u32 wr, w = colo_test_window(&wr);
        if (strchr(stop_on, 'm') && msg_count != stop_msgs) stop("message");
        else if (strchr(stop_on, 'f') && (u32)GSfloorGetCurrent() != stop_floor) stop("floor");
        else if (strchr(stop_on, 'w') && (w != stop_win || wr != stop_winread)) stop("window");
        else if (strchr(stop_on, 'c') && msg_count != stop_msgs && hero.read > msg_read + 30) stop("control");
    } else if (!strcmp(reason, "running")) {
        snprintf(reason, sizeof reason, drive == WALK ? "walk time" : "done");
        drive = NONE;
    }
    if (drive == WALK) {
        f32 dx = tx - hero.x, dz = tz - hero.z;
        if (sqrtf(dx * dx + dz * dz) < tol) stop("arrived");
        else if (colo_test_reads - stuck_read >= 90) {
            f32 mx = hero.x - stuck_x, mz = hero.z - stuck_z;
            if (mx * mx + mz * mz < 1.0f) stop("stuck");
            stuck_x = hero.x; stuck_z = hero.z; stuck_read = colo_test_reads;
        }
    }
    if (colo_test_reads >= stop_at) wait_command();
}
static int input(u16* buttons, s8* x, s8* y)
{
    if (!dir) return 0;
    if (drive == WALK) {
        f32 dx = tx - hero.x, dz = tz - hero.z;
        f32 a = atan2f(dx, dz) - hero.cam;
        f32 s = sinf(a), c = cosf(a), m = fmaxf(fabsf(s), fabsf(c));
        /* (the stick's heading is atan2(x, -y) as COLO_INPUT gives it, plus the camera's turn) */
        s8 sx = (s8)lrintf(56.0f * s / m), sy = (s8)lrintf(-56.0f * c / m);
        if (run_open && run_x == sx && run_y == sy && run_to == colo_test_reads) run_to++;
        else { flush_run(); run_open = 1; run_from = colo_test_reads; run_to = colo_test_reads + 1; run_x = sx; run_y = sy; }
        *x = sx; *y = sy;
        return 1;
    }
    flush_run();
    if (drive == MASH && (colo_test_reads - drive_start) % mash_period == 0) {
        char e[32]; snprintf(e, sizeof e, "%u:%x", colo_test_reads, mash_btn);
        colo_test_add_input(e);
        if (route) { fprintf(route, "%s\n", e); fflush(route); }
        *buttons = (u16)mash_btn;
        return 1;
    }
    return 0;
}

__attribute__((constructor)) static void story_init(void)
{
    dir = getenv("COLO_STEP");
    if (!dir) return;
    char path[1024]; snprintf(path, sizeof path, "%s/route.txt", dir);
    route = fopen(path, "a");
    colo_test_step_before = before;
    colo_test_step_input = input;
}
