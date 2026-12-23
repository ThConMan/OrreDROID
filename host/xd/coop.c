/* XD: split-screen co-op (COLO_COOP=1), as host/coop.c has it for Colosseum: in the field, START on the second
 * controller brings in player 2, who walks beside the hero on their own controller, with their own camera, drawn into
 * their own half of the frame, and comes along through every door. Held START leaves, Z brings them back behind the
 * hero, X changes their hero. The settings are Colosseum's: COLO_COOP_HERO (michael, wes, brendan, may, red or leaf;
 * unset, Wes when the hero is Michael and the launcher made the heroes' field models, else Michael), COLO_COOP_SPLIT,
 * COLO_COOP_PADS (host/pad.cpp), and the test aids COLO_COOP_TEST_JOIN/_STICK/_SWITCH/_TALK/_LINK, and _PLACE=N:x:y:z (player 2
 * put there at read N).
 *
 * Player 2 is person 0x6A of the hero's group 0 (the party is 0x64, 0x65, 0x68 and 0x69: heroMove.cpp getResID),
 * opened from Michael's field model or a hero's (host/xd/player.c colo_xd_coop_object), with the moving person's
 * flags (walls, the floor's height and the other people: 0x700; not the floor's events, 0x800: the people system only
 * tests those for the hero, 0x64).
 * They move as updateLeaderMovement moves the hero: a turn toward the stick from the camera (peopleRotateToAngle), a
 * step at the people record's walk or run speed by the stick's amount (peopleMoveForward), and the walk and run clips
 * at the speed they made (updateMotion: the person's animation rate, peopleUpdateAnimation). Every floor opens the
 * party in heroMoveInit (host/xd/saveanywhere.c's wrap calls colo_xd_coop_floor): a joined player 2 is opened with it,
 * behind the hero.
 *
 * Their camera is the hero's moved to them: the floor's angle and distance, following player 2.
 *
 * The screen: XD records each layer's drawing into a GPU FIFO and has the GPU run them a stretch at a time
 * (host/xd/gxfifo.c run_gp calls gp_stretch around each). While the screen is split, a stretch of a 3D layer of the
 * field ("background", "main", "secondary") runs into the hero's part of the frame and is kept; before the first other
 * stretch after them (the 2D "menu" layer, or the frame's copy out), the kept ones run again into player 2's part, from
 * the GX state they began in, with the renderer turning their matrices from the hero's view to player 2's
 * (GXPC_SetViewFix: here a move along the view's own axes) and their draw-sync tokens silent (GXPC_SetReplay). Each
 * part's perspective projections are narrowed to its shape (GXPC_SetSplitProj). The models' bound test
 * (GSboundIsInViewFast) counts everything as in view while split, as the layers are recorded through the hero's
 * camera. Scenes that take the camera (cameraGetType not 0), battles and menus show the whole frame as the hero's.
 *
 * Player 2 plays the story as the hero does, as host/coop.c has it: A talks, opens a treasure or checks what's in front
 * of them (updateChat, for player 2: p2_talk), and the floor's events their steps go through (_peopleAdjustPositionSub's
 * two tests, for player 2's last step: p2_events) go on the hero's list when it's empty, for heroMoveMain to run. Their
 * controller counts as the first one too while it runs (host/pad.cpp colo_coop_shared_pad), and the talk search
 * (peopleTalkCheck, wrapped) leaves the other players out. */
#include "../colo.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define P2_GROUP 0
#define P2_ID 0x6A
#define HERO_ID 0x64
#define P2_FLAGS 0x00000700u
#define PAD2 2
#define BTN_START 0x1000
#define BTN_Z 0x0010
#define BTN_X 0x0400
enum { MICHAEL = 5, NHEROES = 6 };
static const char* const NAMES[NHEROES] = {"wes", "brendan", "may", "red", "leaf", "michael"};
static const char* const LABELS[NHEROES] = {"Wes", "Brendan", "May", "Red", "Leaf", "Michael"};

extern s32 peopleOpen(u32 group, u32 id, u32 object);
extern void peopleClose(u32 group, u32 id, u8 free_res);
extern u32 peopleGetHumanID(u32 group, u32 id);
extern gptr peopleSearchID(u32 search);
extern void peopleSetFlags(u32 group, u32 id, u32 flags);
extern void peopleSetPos(u32 group, u32 id, gptr pos);
extern void peopleSetRot(u32 group, u32 id, gptr rot);
extern void peopleSetDisp(u32 group, u32 id, u8 disp);
extern void peopleRotateToAngle(u32 group, u32 id, f32 angle, f32 rate);
extern void peopleRotateStop(u32 group, u32 id);
extern u8 peopleMoveForward(u32 group, u32 id, f32 dist);
extern void peopleUpdateAnimation(gptr work, u8 by_hero);
extern gptr GSresGetResource(u32 group, u32 id);
extern void GSmodelGetPosition(gptr model, gptr out);
extern void GSmodelGetRotation(gptr model, gptr out);
extern s32 GScolsys2WalkGetHeight(gptr pos, gptr hits);
extern f32 cameraGetRotY(void);
extern u8 cameraGetType(void);
extern gptr cameraGetActive(void);
extern gptr GScameraGetMatrixPtr(gptr camera);
extern u32 GSinputButtonsPressed(s32 pad);
extern s8 GSinputGetLeftStickXData(s32 pad, s32 filtered);
extern s8 GSinputGetLeftStickYData(s32 pad, s32 filtered);
extern u32 timeGetLastFrameTime(void);
extern u8 GSgfxVideoGetVsyncRate(void);
extern u32 GSfloorGetCurrent(void);
extern u32 fightIsFight(void);
extern u32 VIGetRetraceCount(void);
extern u32 colo_test_reads;
extern void GXPC_SetSplitView(int on, float x, float y, float w, float h);
extern void GXPC_SetSplitFrameHeight(float h);
extern void GXPC_SetViewFix(const float* m);
extern void GXPC_SetSplitProj(float scale);
extern void* GXPC_SaveState(void* keep);
extern void GXPC_RestoreState(const void* kept);
extern void GXPC_SetReplay(int on);
extern unsigned int GXPC_FifoRun(const void* data, unsigned int size);
extern void GXPC_ExtOverlaySet(int panel, const char* text);
extern int colo_xd_free_to_walk(void);                 /* host/xd/cheathooks.c */
extern int colo_xd_player_hero(void);                  /* host/xd/player.c */
extern int colo_xd_coop_has_hero(int hero);
extern u32 colo_xd_coop_object(int hero);
extern void colo_xd_coop_opening(int on);

static int wanted = -1, stacked, hero = -1, joined, start_held, notice_at;
static gptr scratch;
static volatile u32 field_stamp;   /* the retrace of the last field frame that wanted the screen split */

static void p2_events_reset(void);
static f32 p2_push;   /* how far player 2's stick asked them to step last frame (0: it didn't) */
static int logging(void) { static int l = -1; if (l < 0) l = getenv("COLO_COOP_DEBUG") != NULL; return l; }
static gptr vec(int i) { if (!scratch) scratch = colo_low_alloc(0x200); return scratch + (u32)i * 16; }
static void getv(gptr v, f32* o) { o[0] = rdf32(v); o[1] = rdf32(v + 4); o[2] = rdf32(v + 8); }
static void setv(gptr v, const f32* o) { wrf32(v, o[0]); wrf32(v + 4, o[1]); wrf32(v + 8, o[2]); }

/* player 2 plays (host/coopbattle.c asks) */
extern int colo_netcoop_on(void);   /* host/netcoop.c: online co-op */
extern void colo_netcoop_field(int free, const f32* pos, f32 rot, int hero, int battle, f32 speed);
extern int colo_netcoop_remote_speed(f32* speed);
extern int colo_netcoop_remote(u32* floor, f32* pos, f32* rot, int* hero, int* flags);
int colo_coop_enabled(void);
int colo_coop_joined(void) { return colo_coop_enabled() && joined && !colo_netcoop_on(); }

int colo_coop_enabled(void)
{
    if (wanted < 0) {
        const char* e = getenv("COLO_COOP");
        wanted = e && *e && strcmp(e, "0") != 0;
        const char* s = getenv("COLO_COOP_SPLIT");
        stacked = s && (!strcasecmp(s, "stacked") || !strcasecmp(s, "horizontal"));
        if (wanted) colo_log("coop: on (XD), %s\n", stacked ? "stacked" : "side by side");
    }
    return wanted;
}

static int pick_hero(void)
{
    if (hero >= 0) return hero;
    const char* h = getenv("COLO_COOP_HERO");
    for (int i = 0; h && i < NHEROES; i++) if (!strcasecmp(h, NAMES[i])) hero = i;
    if (hero >= 0 && !colo_xd_coop_has_hero(hero)) hero = -1;
    if (hero < 0) hero = colo_xd_player_hero() == MICHAEL && colo_xd_coop_has_hero(0) ? 0 : MICHAEL;
    colo_log("coop: player 2 as %s\n", NAMES[hero]);
    return hero;
}

/* the other player's hero (NAMES' index): player 2's, or online the other player's as their states last said
 * (host/coopbattle.c stands them beside this player in battle, host/xd/online.c gives their model) */
int colo_coop_partner_hero(void) { return hero >= 0 ? hero : pick_hero(); }

static void notice(const char* text) { GXPC_ExtOverlaySet(0, text); notice_at = text && *text ? (int)VIGetRetraceCount() : 0; }
static int p2_open(void) { return peopleGetHumanID(P2_GROUP, P2_ID) != 0; }
static gptr p2_work(void) { return peopleSearchID(peopleGetHumanID(P2_GROUP, P2_ID)); }
static gptr hero_model(void) { return GSresGetResource(0, HERO_ID); }
static gptr p2_model(void) { return GSresGetResource(P2_GROUP, P2_ID); }

#define FLOORDATA_PTR 0x804E8A34u
#define FLOORDATA_NUM_PTR 0x804E8A30u
static int field_floor(void)
{
    const gptr t = rd32(FLOORDATA_PTR), np = rd32(FLOORDATA_NUM_PTR);
    const u32 id = GSfloorGetCurrent(), count = np ? rd32(np) : 0;
    for (u32 i = 0; t && i < count && i < 1024; i++)
        if (rd16(t + i * 64 + 2) == id) return rd8(t + i * 64 + 1) == 1;
    return 0;
}

/* player 2 beside the hero: `back` behind them (in front first for a floor just entered) (initFloor's place for the party), or else to either side, in front, or
 * on the hero, the first with walkable floor near the hero's height (behind a hero who has just come through a door is
 * often outside the room) */
/* whether a wall stands between two points, for a person of `radius` (GScolsys2HitNpcCollision: peopleCanSee's test).
 * A floor goes on past its walls: a place there would leave player 2 outside them, free to walk off the floor. */
extern s32 GScolsys2HitNpcCollision(gptr start, gptr end, f32 radius, gptr hit);
static int wall_between(const f32* a, const f32* b)
{
    setv(vec(12), a); setv(vec(13), b);
    return GScolsys2HitNpcCollision(vec(12), vec(13), 2.0f, vec(14)) != 0;
}

static void place_near(f32 back, int ahead_first)
{
    const gptr model = hero_model();
    if (!model || !p2_open()) return;
    f32 p[3], r[3];
    GSmodelGetPosition(model, vec(0)); getv(vec(0), p);
    GSmodelGetRotation(model, vec(1)); getv(vec(1), r);
    const f32 fx = sinf(r[1]), fz = cosf(r[1]);
    f32 tries[5][2] = { { -back, 0 }, { 0, back }, { 0, -back }, { back, 0 }, { 0, 0 } };   /* along facing, across */
    if (ahead_first) { tries[0][0] = back; tries[3][0] = -back; }   /* a hero who came through a door faces into the room */
    f32 q[3] = { p[0], p[1], p[2] };
    for (int t = 0; t < 5; t++) {
        const f32 c[3] = { p[0] + fx * tries[t][0] + fz * tries[t][1], p[1], p[2] + fz * tries[t][0] - fx * tries[t][1] };
        setv(vec(2), c);
        const s32 n = GScolsys2WalkGetHeight(vec(2), vec(4));   /* 12-byte hits */
        f32 best = -1e6f; int found = 0;
        for (s32 i = 0; i < n && i < 8; i++) {
            const f32 h = rdf32(vec(4) + (u32)i * 12);
            if (fabsf(h - p[1]) < 30.0f && (!found || fabsf(h - p[1]) < fabsf(best - p[1]))) { best = h; found = 1; }
        }
        if (t < 4 && found && wall_between(p, c)) found = 0;   /* not past a wall from the hero */
        if (found || t == 4) { q[0] = c[0]; q[1] = found ? best : p[1]; q[2] = c[2]; break; }
    }
    setv(vec(2), q);
    peopleSetPos(P2_GROUP, P2_ID, vec(2));
    setv(vec(3), r);
    peopleSetRot(P2_GROUP, P2_ID, vec(3));
    p2_events_reset();
}

static int open_as(int h)
{
    const u32 object = colo_xd_coop_object(h);
    if (!object) return 0;
    colo_xd_coop_opening(1);
    const s32 r = peopleOpen(P2_GROUP, P2_ID, object);
    colo_xd_coop_opening(0);
    if (!r) { colo_log("coop: opening player 2 as %s (%08X) failed\n", NAMES[h], object); return 0; }
    peopleSetFlags(P2_GROUP, P2_ID, colo_netcoop_on() ? 0x200u : P2_FLAGS);   /* online: where the other game has them, through walls */
    peopleSetDisp(P2_GROUP, P2_ID, 1);
    return 1;
}

/* Player 2 away. A hero's field model (FIELD_ID) is one resource, which player 1's hero draws from too when it is the
 * same hero: their person is under Michael's id (floorOpenObject gives the hero's model in its place,
 * colo_player_object), so the people code counted player 2 alone as using it and freed it with them, from under player
 * 1, who then drew freed textures (report 05924730, Dec 16, Beta: player 2 went through the heroes to player 1's, then
 * on, and HSD_TObjSetup panicked at tobj.c:1790 a few seconds later). That one stays loaded for player 1. */
static void close_p2(void)
{
    const int shared = hero >= 0 && hero != MICHAEL && hero == colo_xd_player_hero();
    peopleClose(P2_GROUP, P2_ID, shared ? 0 : 1);
    if (shared && logging()) colo_log("coop: player 2 closed, leaving %s's model to player 1\n", NAMES[hero]);
}

static void open_p2(void)
{
    if (!joined || p2_open() || !field_floor() || fightIsFight() || !hero_model()) return;
    if (!open_as(pick_hero())) return;
    place_near(20.0f, 1);
    if (logging()) colo_log("coop: player 2 opened on floor 0x%x @%u\n", GSfloorGetCurrent(), VIGetRetraceCount());
}

/* host/xd/saveanywhere.c's heroMoveInit wrap: a floor has opened the party */
void colo_xd_coop_floor(void) { if (colo_coop_enabled() && !colo_netcoop_on()) open_p2(); }

static void join(int on)
{
    if (joined == on) return;
    joined = on;
    colo_log("coop: player 2 %s @%u\n", on ? "joined" : "left", VIGetRetraceCount());
    if (on) { notice("Player 2 joined"); open_p2(); }
    else { if (p2_open()) close_p2(); notice("Player 2 left"); }
}

static void switch_hero(void)
{
    const gptr model = p2_model();
    if (!model) return;
    f32 p[3], r[3];
    GSmodelGetPosition(model, vec(10)); getv(vec(10), p);
    GSmodelGetRotation(model, vec(11)); getv(vec(11), r);
    int next = pick_hero();
    do next = (next + 1) % NHEROES; while (!colo_xd_coop_has_hero(next) && next != hero);
    if (next == hero) return;
    close_p2();
    if (!open_as(next)) { open_as(hero); next = hero; }
    hero = next;
    setv(vec(10), p); peopleSetPos(P2_GROUP, P2_ID, vec(10));
    setv(vec(11), r); peopleSetRot(P2_GROUP, P2_ID, vec(11));
    char text[48];
    snprintf(text, sizeof text, "Player 2 is %s", LABELS[hero]);
    notice(text);
    colo_log("coop: player 2 is now %s\n", NAMES[hero]);
}

static void p2_stick(s8* x, s8* y)
{
    static int n = -1; static int at[32][4];
    if (n < 0) {
        n = 0;
        const char* s = getenv("COLO_COOP_TEST_STICK");
        int a, b, c, d;
        if (s && strchr(s, ':')) {
            for (const char* p = s; p && n < 32; p = strchr(p, ',') ? strchr(p, ',') + 1 : NULL)
                if (sscanf(p, "%d-%d:%d:%d", &a, &b, &c, &d) == 4) { at[n][0] = a; at[n][1] = b; at[n][2] = c; at[n][3] = d; n++; }
        } else if (s && sscanf(s, "%d,%d", &c, &d) == 2) { at[0][0] = 0; at[0][1] = 0x7FFFFFFF; at[0][2] = c; at[0][3] = d; n = 1; }
    }
    *x = GSinputGetLeftStickXData(PAD2, 1);
    *y = GSinputGetLeftStickYData(PAD2, 1);
    for (int i = 0; i < n && !*x && !*y; i++)
        if (colo_test_reads >= (u32)at[i][0] && colo_test_reads < (u32)at[i][1]) { *x = (s8)at[i][2]; *y = (s8)-at[i][3]; }
}

static f32 blend(f32 v, f32 lo, f32 hi) { const f32 t = (v - lo) / (hi - lo); return t > 1.0f ? 1.0f : t < 0.0f ? 0.0f : t; }

static void p2_stand(void);

/* updateLeaderMovement and updateMotion, for player 2 */
static void p2_move(u32 b)
{
    const gptr work = p2_work();
    if (!work) return;
    s8 x, y;
    p2_stick(&x, &y);
    if (!x && !y) {
        if (b & 8) y = -56;
        if (b & 4) y = 56;
        if (b & 1) x = -56;
        if (b & 2) x = 56;
    }
    f32 moved = 0.0f;
    if (x || y) {
        if (x > 56) x = 56; if (x < -56) x = -56; if (y > 56) y = 56; if (y < -56) y = -56;
        const f32 fx = fabsf((f32)x) / 28.0f, fy = fabsf((f32)y) / 28.0f;
        f32 speed = sqrtf(fx * fx + fy * fy);
        if (speed > 2.0f) speed = 2.0f;
        peopleRotateToAngle(P2_GROUP, P2_ID, cameraGetRotY() + atan2f((f32)x, (f32)y), speed);
        const f32 walk = rdf32(work + 0x20), run = rdf32(work + 0x24);
        f32 dist;
        if (speed < 1.0f) dist = walk * blend(speed, 0.0f, 1.0f);
        else { const f32 k = blend(speed, 1.0f, 2.0f); dist = (1.0f - k) * walk + k * run; }
        f32 a[3], c[3];
        GSmodelGetPosition(p2_model(), vec(12)); getv(vec(12), a);
        /* a person who isn't the hero walks toward their destination and stops on it (peopleMoveAlongAngle): it is kept
         * far ahead while player 2 walks */
        const f32 far[3] = { a[0] + 1000.0f, a[1], a[2] + 1000.0f };
        setv(work + 0x68, far);
        peopleMoveForward(P2_GROUP, P2_ID, dist);
        p2_push = dist;
        GSmodelGetPosition(p2_model(), vec(12)); getv(vec(12), c);
        moved = sqrtf((c[0] - a[0]) * (c[0] - a[0]) + (c[1] - a[1]) * (c[1] - a[1]) + (c[2] - a[2]) * (c[2] - a[2]));
        static int n; if (logging() && n++ % 60 == 0) colo_log("coop: p2 stick %d,%d speed %.2f walk %.3f run %.3f dist %.3f moved %.3f at %.1f,%.1f,%.1f\n", x, y, speed, walk, run, dist, moved, c[0], c[1], c[2]);
    } else {
        p2_stand();
        return;
    }
    const u8 rate = GSgfxVideoGetVsyncRate();
    const f32 dt = rate ? 30.0f * (f32)timeGetLastFrameTime() / (f32)rate : 0.0f;
    wrf32(work + 0x28, dt == 0.0f ? 0.0f : moved / dt);
    peopleUpdateAnimation(work, 0);
}

/* player 2 standing: their destination on them, their walk distance back to 0 and the idle clip */
static void p2_stand(void)
{
    const gptr work = p2_work();
    p2_push = 0.0f;
    if (!work) return;
    peopleRotateStop(P2_GROUP, P2_ID);
    f32 a[3];
    GSmodelGetPosition(p2_model(), vec(12)); getv(vec(12), a);
    setv(work + 0x68, a);
    peopleMoveForward(P2_GROUP, P2_ID, 0.0f);
    wrf32(work + 0x28, 0.0f);
    peopleUpdateAnimation(work, 0);
}

/* ---- player 2 in the story ---- */
#define HEROMOVE 0x804479F0u   /* heroMove.cpp HeroMove: the event lists and their counts */
static u32 ev_count(int kind) { return rd32(HEROMOVE + (kind == 1 ? 0x63Cu : kind == 2 ? 0x640u : 0x638u)); }
extern s32 GScolsys2ThruGetEventID(gptr start, gptr end, f32 radius, gptr out);
extern s32 GScolsys2ThruPassEventID(gptr start, gptr end, gptr out);
extern s32 GScolsys2CheckGetEventID(gptr start, gptr end, gptr out);
extern void heroMoveSetEventList(u8 kind, gptr src, s32 count);
extern void heroMoveInitEvent(void);
extern void heroMoveTermEvent(void);
extern u8 peopleCheckFlag(u32 group, u32 id, u32 flag);
extern void peopleSetFlagOn(s32 group, s32 id, s32 flag);
extern void peopleSetFlagOff(s32 group, s32 id, s32 flag);
extern gptr peopleGet(u32 group, u32 id);
extern void peopleGetNeckPos(u32 group, u32 id, gptr out);
extern void peopleRotateToXYZ(u32 group, u32 id, f32 x, f32 y, f32 z, f32 rate);
extern u8 peopleCheckTresure(u32 group, u32 id);
extern void floorEventCtrlTresure(u32 group, u32 id, s32 mode);
extern void peopleBlockMoveScript(u32 human);
extern void peopleUnblockMoveScript(u32 human);
extern void peopleWalkPause(u32 group, u32 id, u8 on);
extern void peopleWalkPauseTalkMode(u32 group, u32 id, u8 on);
extern s32 peopleGetTalkSctID(u32 group, u32 id);
extern void floorExecScriptRes(s32 script, u32 group, u32 id);
extern void peopleTalkMsgEnd(u32 group, u32 id);
extern u8 peopleBiosCheckFlag(gptr work, u32 flag);
extern void GSinputResetLeftSmoothing(s32 pad, s32 x, s32 y);
extern void GSinputResetRightSmoothing(s32 pad, s32 x, s32 y);
extern int colo_coop_shared_pad;   /* host/pad.cpp */

static gptr evbuf;
static f32 ev_last[3];
static int ev_last_ok, drive_at, drive_walked, drive_busy;
static f32 drive_back[3];
static u32 drive_floor;

static void p2_events_reset(void) { ev_last_ok = 0; }
static gptr events(void) { if (!evbuf) evbuf = colo_low_alloc(0xE0); return evbuf; }
static void drive(int walked)
{
    drive_at = (int)VIGetRetraceCount();
    if (!drive_at) drive_at = 1;
    drive_walked = walked;
    drive_busy = 0;
    drive_floor = GSfloorGetCurrent();
    colo_coop_shared_pad = 1;
}

/* the floor's events player 2's last step went through (6 up, as for the hero), onto the hero's empty lists */
static void p2_events(void)
{
    f32 now[3];
    GSmodelGetPosition(p2_model(), vec(13)); getv(vec(13), now);
    const f32 was[3] = { ev_last[0], ev_last[1], ev_last[2] };
    const int had = ev_last_ok;
    memcpy(ev_last, now, sizeof now);
    ev_last_ok = 1;
    if (!had) return;
    const f32 dx = now[0] - was[0], dy = now[1] - was[1], dz = now[2] - was[2], d2 = dx * dx + dy * dy + dz * dz;
    if ((d2 < 1e-6f && p2_push <= 0.0f) || d2 > 40.0f * 40.0f) return;
    /* the crossing test takes the step they asked for, as the hero's does: one into a closed door goes nowhere, but
     * goes through the door's event */
    f32 asked[3] = { now[0], now[1], now[2] };
    const f32 went = sqrtf(dx * dx + dz * dz);
    if (p2_push > went) {
        GSmodelGetRotation(p2_model(), vec(11)); 
        const f32 ry = rdf32(vec(11) + 4);
        asked[0] = was[0] + sinf(ry) * p2_push; asked[2] = was[2] + cosf(ry) * p2_push;
    }
    const f32 from[3] = { was[0], was[1] + 6.0f, was[2] }, to[3] = { asked[0], asked[1] + 6.0f, asked[2] }, at[3] = { now[0], now[1] + 6.0f, now[2] };
    setv(vec(14), from); setv(vec(15), to);
    int hit = 0;
    if (!ev_count(2)) {
        const s32 n = GScolsys2ThruGetEventID(vec(14), vec(15), 3.0f, events());
        if (n > 0) { heroMoveSetEventList(2, events(), n); hit = 1; }
    }
    setv(vec(15), at);
    if (!ev_count(1) && d2 >= 1e-6f) {
        const s32 n = GScolsys2ThruPassEventID(vec(14), vec(15), events());
        if (n > 0) { heroMoveSetEventList(1, events(), n); hit = 1; }
    }
    if (hit) {
        if (!drive_at || !drive_walked) memcpy(drive_back, was, sizeof was);
        drive(1);
        if (logging()) colo_log("coop: player 2 walked into an event at %.1f,%.1f,%.1f @%u\n", now[0], now[1], now[2], VIGetRetraceCount());
    }
}

/* A: updateChat, for player 2 */
static int p2_talk(void)
{
    extern gptr __wrap_peopleTalkCheck(u32 group, u32 id, f32 unused, f32 range);
    const gptr target = __wrap_peopleTalkCheck(P2_GROUP, P2_ID, 0.3f, 40.0f);
    if (logging() && !target) {
        f32 p[3]; GSmodelGetPosition(p2_model(), vec(13)); getv(vec(13), p);
        colo_log("coop: player 2's A at %.1f,%.1f,%.1f: nobody to talk to @%u\n", p[0], p[1], p[2], VIGetRetraceCount());
    }
    if (!target) {
        if (ev_count(3)) return 0;
        f32 p[3], r[3];
        GSmodelGetPosition(p2_model(), vec(13)); getv(vec(13), p);
        GSmodelGetRotation(p2_model(), vec(14)); getv(vec(14), r);
        const f32 o[3] = { p[0], p[1] + 5.0f, p[2] }, e[3] = { o[0] + 10.0f * sinf(r[1]), o[1], o[2] + 10.0f * cosf(r[1]) };
        setv(vec(13), o); setv(vec(14), e);
        const s32 n = GScolsys2CheckGetEventID(vec(13), vec(14), events());
        if (n <= 0) return 0;
        heroMoveSetEventList(3, events(), n);
        p2_stand();
        drive(0);
        if (logging()) colo_log("coop: player 2 checked an event @%u\n", VIGetRetraceCount());
        return 1;
    }
    const u32 tg = rd32(target + 0x14), ti = rd32(target + 0x18);
    if (logging()) colo_log("coop: player 2 talks to people(%u,0x%x) @%u\n", tg, ti, VIGetRetraceCount());
    drive(0);
    GSinputResetLeftSmoothing(1, 0, 0);
    GSinputResetRightSmoothing(1, 0, 0);
    heroMoveInitEvent();
    p2_stand();
    peopleGetNeckPos(tg, ti, vec(13));
    peopleRotateToXYZ(P2_GROUP, P2_ID, rdf32(vec(13)), rdf32(vec(13) + 4), rdf32(vec(13) + 8), 1.0f);
    if (peopleCheckTresure(tg, ti)) floorEventCtrlTresure(tg, ti, 2);
    else {
        const u8 move = rd8(target + 0x54);   /* tagPeopleWork::getMoveType */
        const int walking = move == 2 || move == 3;
        peopleBlockMoveScript(peopleGetHumanID(tg, ti));
        if (walking) peopleWalkPause(tg, ti, 1);
        const s32 script = peopleGetTalkSctID(tg, ti);
        if (script) {
            peopleWalkPauseTalkMode(tg, ti, 1);
            floorExecScriptRes(script, tg, ti);
            peopleWalkPauseTalkMode(tg, ti, 0);
            peopleTalkMsgEnd(tg, ti);
        }
        if (walking && !peopleBiosCheckFlag(target, 0x80000)) peopleWalkPause(tg, ti, 0);
        peopleUnblockMoveScript(peopleGetHumanID(tg, ti));
    }
    heroMoveTermEvent();
    GSinputResetLeftSmoothing(1, 0, 0);
    GSinputResetRightSmoothing(1, 0, 0);
    colo_coop_shared_pad = 0;
    drive_at = 0;
    p2_events_reset();
    return 1;
}

/* the talk search leaves the other players out (flag 1, which it passes over): the hero's leaves out player 2, player
 * 2's the party */
extern gptr __real_peopleTalkCheck(u32 group, u32 id, f32 unused, f32 range);
gptr __wrap_peopleTalkCheck(u32 group, u32 id, f32 unused, f32 range)
{
    if ((!colo_coop_enabled() && !colo_netcoop_on()) || !p2_open()) return __real_peopleTalkCheck(group, id, unused, range);
    const int by_p2 = group == P2_GROUP && id == P2_ID;
    static const u32 party[] = { 0x64, 0x65, 0x68, 0x69 };
    u32 others[4]; int n = 0, set[4] = { 0, 0, 0, 0 };
    if (by_p2) for (int i = 0; i < 4; i++) others[n++] = party[i];
    else others[n++] = P2_ID;
    for (int i = 0; i < n; i++)
        if (peopleGet(P2_GROUP, others[i]) && !peopleCheckFlag(P2_GROUP, others[i], 1)) { peopleSetFlagOn(P2_GROUP, (s32)others[i], 1); set[i] = 1; }
    const gptr r = __real_peopleTalkCheck(group, id, unused, range);
    for (int i = 0; i < n; i++) if (set[i]) peopleSetFlagOff(P2_GROUP, (s32)others[i], 1);
    return r;
}

/* as host/coop.c's drive_end */
static int drive_end(int free)
{
    if (!drive_at) return 0;
    if (!free) { drive_busy = 1; return 1; }
    const int took = (int)VIGetRetraceCount() - drive_at;
    if (!drive_busy && took < (drive_walked ? 30 : 2)) return !drive_walked;
    colo_coop_shared_pad = 0;
    if (drive_walked && drive_busy && drive_floor == GSfloorGetCurrent() && p2_open()) {
        setv(vec(13), drive_back);
        peopleSetPos(P2_GROUP, P2_ID, vec(13));
        if (logging()) colo_log("coop: player 2 back before the event's step\n");
    }
    drive_at = 0;
    p2_events_reset();
    return 0;
}

/* host/xd/warp.c's heroMoveMain wrap, before the hero moves */
static void online_field(void);
void colo_xd_coop_field(void)
{
    static int was_online, saved_hero = -1;
    if (colo_netcoop_on()) {
        if (!was_online) { was_online = 1; saved_hero = hero; }
        online_field();
        return;
    }
    if (was_online) {
        was_online = 0;
        if (p2_open()) close_p2();
        joined = 0;
        hero = saved_hero;
    }
    if (!colo_coop_enabled()) return;
    const int free = colo_xd_free_to_walk() && field_floor();
    if (notice_at && (int)VIGetRetraceCount() - notice_at > 150) notice("");
    const u32 b = GSinputButtonsPressed(PAD2) & 0xFFFF;
    static u32 last;
    const u32 pressed = b & ~last;
    last = b;

    static int test_join = -2;
    if (test_join == -2) test_join = getenv("COLO_COOP_TEST_JOIN") ? atoi(getenv("COLO_COOP_TEST_JOIN")) : -1;
    if (test_join >= 0 && colo_test_reads > (u32)test_join && free) { test_join = -1; join(1); }
    static int linked;
    const char* tl = getenv("COLO_COOP_TEST_LINK");
    if (tl && !linked && free && colo_test_reads > (u32)atoi(tl) && strchr(tl, ':')) {
        extern void floorLink(u32 floor, u32 entry);
        const char* c = strchr(tl, ':');
        const char* c2 = strchr(c + 1, ':');
        linked = 1;
        floorLink((u32)strtoul(c + 1, NULL, 0), c2 ? (u32)strtoul(c2 + 1, NULL, 0) : 0);
        return;
    }

    if (!joined) { if (free && (pressed & BTN_START)) join(1); return; }
    if (b & BTN_START) { if (++start_held == 90) { join(0); return; } }
    else start_held = 0;
    open_p2();
    if (!p2_open()) return;
    if (free && cameraGetType() == 0) field_stamp = VIGetRetraceCount();

    if (drive_end(free) && free) { p2_stand(); return; }
    static int was_free;
    if (!free) { peopleRotateStop(P2_GROUP, P2_ID); was_free = 0; p2_events_reset(); return; }
    if (!was_free) {
        was_free = 1;
        f32 a[3], c[3];
        GSmodelGetPosition(hero_model(), vec(8)); getv(vec(8), a);
        GSmodelGetPosition(p2_model(), vec(9)); getv(vec(9), c);
        if ((a[0] - c[0]) * (a[0] - c[0]) + (a[2] - c[2]) * (a[2] - c[2]) > 300.0f * 300.0f) place_near(20.0f, 0);
    }
    if (pressed & BTN_Z) { place_near(20.0f, 0); return; }
    static int test_place = -2; static f32 place_at[3];   /* test aid: COLO_COOP_TEST_PLACE=N:x:y:z puts player 2 there at read N */
    if (test_place == -2) {
        const char* t = getenv("COLO_COOP_TEST_PLACE");
        test_place = t && sscanf(t, "%d:%f:%f:%f", &test_place, &place_at[0], &place_at[1], &place_at[2]) == 4 ? test_place : -1;
    }
    if (test_place >= 0 && colo_test_reads > (u32)test_place) { test_place = -1; setv(vec(13), place_at); peopleSetPos(P2_GROUP, P2_ID, vec(13)); p2_events_reset(); return; }
    static int test_switch = -2;
    if (test_switch == -2) test_switch = getenv("COLO_COOP_TEST_SWITCH") ? atoi(getenv("COLO_COOP_TEST_SWITCH")) : -1;
    if (test_switch >= 0 && colo_test_reads > (u32)test_switch) { test_switch = -1; switch_hero(); return; }
    if (pressed & BTN_X) { switch_hero(); return; }
    p2_events();
    static int test_talk = -2;   /* test aid: COLO_COOP_TEST_TALK=N presses player 2's A at pad read N */
    if (test_talk == -2) test_talk = getenv("COLO_COOP_TEST_TALK") ? atoi(getenv("COLO_COOP_TEST_TALK")) : -1;
    const int a = (pressed & 0x100) || (test_talk >= 0 && colo_test_reads > (u32)test_talk);
    if (a && test_talk >= 0 && colo_test_reads > (u32)test_talk) test_talk = -1;
    if (a && !drive_at && p2_talk()) return;
    p2_move(b);
}

/* ---- online co-op (host/netcoop.c): player 2 is the other player, where their game has them ---- */
extern u32 fightIsFight(void);
static void online_field(void)
{
    const int free = colo_xd_free_to_walk() && field_floor();
    const gptr hm = hero_model();
    f32 me[3] = { 0, 0, 0 }, myrot[3] = { 0, 0, 0 };
    if (hm) { GSmodelGetPosition(hm, vec(0)); getv(vec(0), me); GSmodelGetRotation(hm, vec(1)); getv(vec(1), myrot); }
    const gptr hero_work = peopleSearchID(peopleGetHumanID(0, HERO_ID));   /* +0x28: how far it walks a frame, per frame time */
    colo_netcoop_field(free && hm, me, myrot[1], colo_xd_player_hero(), (int)fightIsFight(), hero_work ? rdf32(hero_work + 0x28) : 0.0f);
    u32 floor; f32 p[3], r; int h, fl;
    if (!colo_netcoop_remote(&floor, p, &r, &h, &fl) || !field_floor() || fightIsFight() || !hm || floor != GSfloorGetCurrent()) {
        if (p2_open()) close_p2();
        joined = 0;
        return;
    }
    if (h < 0 || h >= NHEROES || !colo_xd_coop_has_hero(h)) h = MICHAEL;
    if (h != hero || !p2_open()) {
        if (p2_open()) close_p2();
        hero = h; joined = 1;
        if (!open_as(h)) return;
        setv(vec(2), p); peopleSetPos(P2_GROUP, P2_ID, vec(2));
        if (logging()) colo_log("coop: the other player is here, as %s\n", NAMES[h]);
    }
    const gptr work = p2_work();
    if (!work) return;
    f32 c[3];
    GSmodelGetPosition(p2_model(), vec(12)); getv(vec(12), c);
    const f32 dx = p[0] - c[0], dz = p[2] - c[2], dist = sqrtf(dx * dx + dz * dz);
    if (dist > 60.0f || fabsf(p[1] - c[1]) > 30.0f) {
        setv(vec(2), p); peopleSetPos(P2_GROUP, P2_ID, vec(2));
        p2_stand();
        return;
    }
    /* They walk at the other player's own speed (their hero's walk measure, so the clip is theirs: idle, walk or run),
     * toward where that game has them, a little faster when behind (their place comes some frames late) and slower
     * when on top of it; standing, a short walk onto their place, then their facing. */
    f32 speed = 0.0f;
    colo_netcoop_remote_speed(&speed);
    const u8 rate0 = GSgfxVideoGetVsyncRate();
    const f32 dt0 = rate0 ? 30.0f * (f32)timeGetLastFrameTime() / (f32)rate0 : 0.0f;
    const f32 walk = rdf32(work + 0x20), run = rdf32(work + 0x24);
    f32 step;
    if (speed > 0.01f && dist > 0.3f) {
        const f32 lead = 5.0f * speed;   /* about where they are, the moment late their place comes */
        f32 k = 1.0f + (dist - lead) / 12.0f;
        if (k < 0.6f) k = 0.6f;
        if (k > 1.3f) k = 1.3f;
        step = speed * dt0 * k;
        if (step > run * 1.2f) step = run * 1.2f;
    } else if (dist > 1.0f) {
        step = dist * 0.25f;
        if (step < walk * 0.5f) step = walk * 0.5f;
        if (step > run) step = run;
    } else {
        p2_stand();
        const f32 rr[3] = { 0.0f, r, 0.0f };
        setv(vec(3), rr); peopleSetRot(P2_GROUP, P2_ID, vec(3));
        return;
    }
    if (step > dist) step = dist;
    peopleRotateToAngle(P2_GROUP, P2_ID, atan2f(dx, dz), 1.0f);
    setv(work + 0x68, p);   /* a person who isn't the hero walks to their destination and stops on it */
    peopleMoveForward(P2_GROUP, P2_ID, step);
    f32 a[3];
    GSmodelGetPosition(p2_model(), vec(12)); getv(vec(12), a);
    const f32 moved = sqrtf((a[0] - c[0]) * (a[0] - c[0]) + (a[2] - c[2]) * (a[2] - c[2]));
    const u8 rate = GSgfxVideoGetVsyncRate();
    const f32 dt = rate ? 30.0f * (f32)timeGetLastFrameTime() / (f32)rate : 0.0f;
    wrf32(work + 0x28, dt == 0.0f ? 0.0f : moved / dt);
    peopleUpdateAnimation(work, 0);
}

/* online co-op (host/netcoop.c): the hero put at `pos`, facing `rot` (a scene that left both players on one spot) */
void colo_coop_move_hero(const f32* pos, f32 rot)
{
    setv(vec(10), pos); peopleSetPos(0, HERO_ID, vec(10));
    const f32 rr[3] = { 0.0f, rot, 0.0f };
    setv(vec(11), rr); peopleSetRot(0, HERO_ID, vec(11));
}

/* each floor change (floorChangePos's GSfloorChange, floorLink's floorChange, menus'): online co-op's other game comes
 * too */
extern u8 __real_GSfloorChange(u32 id);
u8 __wrap_GSfloorChange(u32 id)
{
    extern void colo_netcoop_floor_request(u32 id);
    colo_netcoop_floor_request(id);
    return __real_GSfloorChange(id);
}
extern u8 __real_floorChange(u32 id);
u8 __wrap_floorChange(u32 id)
{
    extern void colo_netcoop_floor_request(u32 id);
    colo_netcoop_floor_request(id);
    return __real_floorChange(id);
}

/* a battle this game starts goes to the other's too (host/netcoop.c); the other's is started here, from the hero's
 * script (warp.c's heroMoveMain wrap), as the debug menu starts one */
extern u32 __real_fightEncount(u32 id);
extern u32 GSflagGet(u32 id);
extern void GSflagSet(u32 id, u32 value);
#define FLAG_NO_FADE_IN 0x323   /* scriptEncount's: its script shows the field again itself (fightEncount doesn't) */
int colo_xd_test_script_fade;   /* (warp.c's test battle :scriptfade: this battle as scriptEncount(id, 1, 0) starts it) */
extern void fadeSet(s32 type, f32 time);
u32 __wrap_fightEncount(u32 id)
{
    extern s32 colo_netcoop_battle_starts(u32 id);
    extern int colo_netcoop_battle_induced(void);
    const int test_script = colo_xd_test_script_fade;
    colo_xd_test_script_fade = 0;
    if (test_script) GSflagSet(FLAG_NO_FADE_IN, 1);
    const s32 again = colo_netcoop_battle_starts(id & 0xFFFF);
    if (again >= 0) {   /* (online co-op: a battle together met again before the other game's script's changes came) */
        extern void fightSetFightResultId(u16 id);
        fightSetFightResultId((u16)again);
        if (test_script) GSflagSet(FLAG_NO_FADE_IN, 0);
        return (u32)again;
    }
    /* A battle this game went into because the other's began (online co-op) has no script here to show the field again
     * after it. A script that does that itself sets FLAG_NO_FADE_IN before its battle (scriptEncount, for a battle a
     * scene goes on from), and the flag came here with the rest of the other game's save: fightEncount left the screen
     * black, and the player walked about in the dark until the next floor showed it. Here it's off for the battle, so
     * fightEncount shows the field, as for a battle started without a script, and back on after (the save as the other
     * game has it). */
    const u32 no_fade = colo_netcoop_battle_induced() ? GSflagGet(FLAG_NO_FADE_IN) : 0;
    if (no_fade) GSflagSet(FLAG_NO_FADE_IN, 0);
    { extern void colo_autosave_changed(int big); colo_autosave_changed(1); }   /* (host/autosave.c: save when it is over) */
    const u32 r = __real_fightEncount(id);
    if (no_fade) GSflagSet(FLAG_NO_FADE_IN, no_fade);
    extern u32 colo_netcoop_battle_ends(u32 result);
    const u32 result = colo_netcoop_battle_ends(r);   /* the guest's: the host's result */
    extern void colo_heal_after_battle(u32 id, u32 result);
    colo_heal_after_battle(id, result);   /* (host/healafter.c) */
    if (test_script) { fadeSet(2, 0.5f); GSflagSet(FLAG_NO_FADE_IN, 0); }
    return result;
}

/* A together battle's trainers' Pokemon, the same in both games: their teams are made here (every trainer battle's,
 * the story's, Poke Spot's, Miror B.'s), and pokemonCreate and pokemonCreateRndFit (pokemon.cpp, not one of the
 * battle's units, so on HSD_Rand's own seed, which each game's frames move their own way) roll a Pokemon's IVs and
 * personality. A trainer's ordinary Pokemon then take the deck's, but a Shadow Pokemon met for the first time keeps
 * its roll (and its record keeps it from then on), so the two games made it with other stats and the battle parted
 * before its first turn. While a together battle's teams are made, HSD_Rand draws from the battle's stream
 * (host/netcoop.c colo_netcoop_team_rand, through host/xd/online.c colo_online_team_rand), as an online battle's teams
 * are made. COLO_COOP_DEBUG logs each team's hash, which should be the same in both games. */
extern void __real_fightTrainerCreateFightTrainerDataIdToHero(u16 id, s32 allowNoAi, gptr hero, u16 encountId);
void __wrap_fightTrainerCreateFightTrainerDataIdToHero(u16 id, s32 allowNoAi, gptr hero, u16 encountId)
{
    extern int colo_netcoop_making_team(int on);
    const int together = colo_netcoop_making_team(1);
    __real_fightTrainerCreateFightTrainerDataIdToHero(id, allowNoAi, hero, encountId);
    colo_netcoop_making_team(0);
    if (together && getenv("COLO_COOP_DEBUG")) {
        extern gptr heroBiosGetPokemonPtr(gptr hero, u16 index);
        enum { POKEMON_SIZE = 0xC4, RIBBON = 0x7C };   /* (the ribbons' spare bits keep what the place had before) */
        u32 hash = 2166136261u;
        for (u16 i = 0; i < 6; i++) {
            const gptr p = heroBiosGetPokemonPtr(hero, i);
            if (!p || !rd16(p)) continue;   /* (an empty place keeps what was there before) */
            for (u32 k = 0; k < POKEMON_SIZE; k++)
                if (k < RIBBON || k >= RIBBON + 4) { hash ^= rd8(p + k); hash *= 16777619u; }
        }
        colo_log("multiplayer: trainer %u's team made: %08x\n", id, hash);
    }
}

/* whether the player's side won: in an online co-op battle, the guest's game goes by the host's result
 * (host/netcoop.c), so a battle the host won takes nobody back to a Pokemon Center */
extern u8 __real_fightFloorIsGcHeroWin(gptr floor, u16 result);
u8 __wrap_fightFloorIsGcHeroWin(gptr floor, u16 result)
{
    extern u32 colo_netcoop_follow_result(u32 result);
    return __real_fightFloorIsGcHeroWin(floor, (u16)colo_netcoop_follow_result(result));
}
void colo_netcoop_start_battle(u32 id)
{
    extern s32 dbgMenuFightEncount(u16 id);
    dbgMenuFightEncount((u16)id);
}

/* floorEventCtrlDoor, wrapped: sync opened/closed doors (model + collision) across online co-op */
extern s32 __real_floorEventCtrlDoor(s32 floor, u32 index, u8 mode);
s32 __wrap_floorEventCtrlDoor(s32 floor, u32 index, u8 mode)
{
    const s32 r = __real_floorEventCtrlDoor(floor, index, mode);
    if (r == 0) {
        extern void colo_netcoop_door(u32 floor, u32 index, u32 mode);
        colo_netcoop_door((u32)floor, index, mode);
    }
    return r;
}
void colo_netcoop_apply_door(u32 floor, u32 index, int open)
{
    __real_floorEventCtrlDoor((s32)floor, index, open ? 1 : 3);
}

/* ---- the screen ---- */

static int splitting(void)
{
    if (colo_netcoop_on()) return 0;   /* online co-op: each player has their own screen */
    return colo_coop_enabled() && joined && VIGetRetraceCount() - field_stamp <= 2 && p2_model() && hero_model();
}

extern s32 __real_GSboundIsInViewFast(gptr bound);
s32 __wrap_GSboundIsInViewFast(gptr bound)
{
    const s32 r = __real_GSboundIsInViewFast(bound);
    return r == 0 && splitting() ? 1 : r;
}

#define GAP 0.004f
static void view_rect(int view, float* r)
{
    if (stacked) { r[0] = 0.0f; r[1] = view ? 0.5f + GAP : 0.0f; r[2] = 1.0f; r[3] = 0.5f - GAP; }
    else { r[0] = view ? 0.5f + GAP / 2 : 0.0f; r[1] = 0.0f; r[2] = 0.5f - GAP / 2; r[3] = 1.0f; }
}

#define LAYER_TABLE 0x804E1B10u   /* _layerIDTable: 16 GSgfxLayer pointers */
#define LAYER_NAME 0x08
#define LAYER_PASSES 0x1818       /* PassFifo[2], 0xBC each: its buffer +0, size +4 */

/* the field's 3D layer whose FIFO buffer holds `at` (1), another layer (0), or none (-1) */
static int scene_layer(gptr at)
{
    for (int i = 0; i < 16; i++) {
        const gptr l = rd32(LAYER_TABLE + 4 * (u32)i);
        if (!l) continue;
        for (int p = 0; p < 2; p++) {
            const gptr pf = l + LAYER_PASSES + (u32)p * 0xBC, data = rd32(pf), size = rd32(pf + 4);
            if (!data || at < data || at >= data + size) continue;
            char name[16];
            for (int k = 0; k < 15; k++) { name[k] = (char)rd8(l + LAYER_NAME + (u32)k); if (!name[k]) break; }
            name[15] = 0;
            return !strcmp(name, "background") || !strcmp(name, "main") || !strcmp(name, "secondary");
        }
    }
    return -1;
}

typedef struct { u8* data; u32 n, cap; } Kept;
static Kept kept[32];
static int nkept, in_scene;
static void* state_at_scene;
static void* state_after;

static void keep(gptr fifo, gptr from, gptr to)
{
    if (nkept >= 32) return;
    Kept* k = &kept[nkept];
    u32 n;
    if (to >= from) n = to - from;
    else n = rd32(fifo + 4) + 4 - from + (to - rd32(fifo));   /* wrapped: top + 4 - from, then base to `to` */
    if (n > k->cap) { k->cap = n * 2; k->data = realloc(k->data, k->cap); if (!k->data) { k->cap = 0; return; } }
    if (to >= from) memcpy(k->data, G(from), n);
    else {
        const u32 a = rd32(fifo + 4) + 4 - from;
        memcpy(k->data, G(from), a);
        memcpy(k->data + a, G(rd32(fifo)), n - a);
    }
    k->n = n;
    nkept++;
}

/* C: from the hero's view space to player 2's, their camera being the hero's moved by d (world) */
static void view_fix(f32* c)
{
    f32 p1[3], p2[3];
    GSmodelGetPosition(hero_model(), vec(14)); getv(vec(14), p1);
    GSmodelGetPosition(p2_model(), vec(15)); getv(vec(15), p2);
    const f32 d[3] = { p2[0] - p1[0], p2[1] - p1[1], p2[2] - p1[2] };
    const gptr camera = cameraGetActive();
    const gptr m = camera ? GScameraGetMatrixPtr(camera) : 0;
    memset(c, 0, 12 * sizeof(f32));
    c[0] = c[5] = c[10] = 1.0f;
    for (int r = 0; r < 3; r++) c[r * 4 + 3] = m ? -(rdf32(m + (u32)(r * 16)) * d[0] + rdf32(m + (u32)(r * 16 + 4)) * d[1] + rdf32(m + (u32)(r * 16 + 8)) * d[2]) : 0.0f;
}

static void replay_view2(void)
{
    float r[4], c[12];
    state_after = GXPC_SaveState(state_after);
    GXPC_RestoreState(state_at_scene);
    view_rect(1, r);
    GXPC_SetSplitView(1, r[0], r[1], r[2], r[3]);
    GXPC_SetSplitProj(r[3] / r[2]);
    view_fix(c);
    GXPC_SetViewFix(c);
    GXPC_SetReplay(1);
    for (int i = 0; i < nkept; i++) GXPC_FifoRun(kept[i].data, kept[i].n);
    GXPC_SetReplay(0);
    GXPC_SetViewFix(NULL);
    GXPC_SetSplitProj(1.0f);
    GXPC_RestoreState(state_after);
    GXPC_SetSplitView(0, 0, 0, 1, 1);
    nkept = 0;
    in_scene = 0;
}

static void gp_stretch(gptr fifo, gptr from, gptr to, int after)
{
    if (after) return;
    if (!splitting()) {
        if (in_scene) { in_scene = 0; nkept = 0; GXPC_SetSplitView(0, 0, 0, 1, 1); GXPC_SetSplitProj(1.0f); }
        return;
    }
    if (scene_layer(from) == 1) {
        if (!in_scene) {
            in_scene = 1;
            nkept = 0;
            state_at_scene = GXPC_SaveState(state_at_scene);
        }
        float r[4];
        GXPC_SetSplitFrameHeight(480.0f);
        view_rect(0, r);
        GXPC_SetSplitView(1, r[0], r[1], r[2], r[3]);
        GXPC_SetSplitProj(r[3] / r[2]);
        keep(fifo, from, to);
        return;
    }
    if (in_scene) replay_view2();
    GXPC_SetSplitView(0, 0, 0, 1, 1);
    GXPC_SetSplitProj(1.0f);
}

extern void (*colo_xd_gp_hook)(gptr fifo, gptr from, gptr to, int after);
void (*colo_xd_gp_hook)(gptr fifo, gptr from, gptr to, int after) = gp_stretch;
