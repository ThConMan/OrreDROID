/* Colosseum's split-screen co-op (COLO_COOP=1, the launcher's "Split-screen co-op", on unless turned off): a second player walks the
 * field beside the hero, on their own controller, with their own camera, in their own half of the screen.
 *
 * Joining: in the field, the second controller (PAD channel 2: the game's input id 2) presses START. Holding START for a
 * second and a half leaves again; Z brings player 2 back behind the hero (out of a corner, or after a long way apart);
 * X changes their hero. COLO_COOP_PADS=keyboard (host/pad.cpp) keeps the keyboard player 1 and numbers the controllers
 * from player 2, for one controller beside the keyboard. Test aids: COLO_COOP_TEST_JOIN=N joins at pad read N (no
 * second controller needed), COLO_COOP_TEST_STICK=x,y holds player 2's stick there (up positive), COLO_COOP_TEST_SWITCH=N
 * presses their X once, COLO_COOP_TEST_TALK=N their A once, COLO_COOP_TEST_LINK=N:floor[:entry] takes the hero through a
 * door once (floorLink); COLO_INPUT2 (host/testpad.c) scripts the second controller itself.
 *
 * Player 2 is a person of their own: people group 0, index 102, beside the party's 100 (the hero) and 101 (the partner,
 * hero_move's ids), with the field model of one of the heroes the game has (COLO_COOP_HERO: wes, brendan, may, red or
 * leaf, host/player.c's ids; unset, Red, or Wes when the save's hero is someone else). The model's file is read from the
 * disc's people archive (its HD version with HD models on), parsed and registered under its id once, so the people
 * system opens it as one a floor loaded (model_ready). The person's flags are a moving person's: walls (0x100), the
 * floor's height (0x200) and the other people (0x400), plus 8. Their clips are the hero's way (p2_animate): the people
 * system picks idle, walk or run by how far a person went in its own pass, which player 2's steps (taken here) never
 * are, so it would play them standing. Not 0x800, the floor's events: the people system hands those to the hero's list only, and each step
 * it takes writes the whole list, so a step of player 2's would wipe out one of the hero's. They move as heroReadStick
 * moves the hero: a turn toward the stick's direction from their camera, then a step at the stick's amount
 * (peopleSetSpeedFromAmount: walls, people and the floor's height). The hero and the partner pass through them
 * (host/partner.c), and they stand still while the hero can't walk (talking, menus, scenes).
 *
 * Player 2 plays the story as the hero does. A talks to the person in front of them, opens a treasure, or checks what's
 * there (updateChat, for player 2: p2_talk), and the floor's events their steps go through (doors, story triggers:
 * peopleMoveCommit's two tests, for player 2's last step: p2_events) go on the hero's list when the hero's is empty,
 * which heroMoveMain runs as the hero's own. While a talk or an event player 2 began runs, their controller's buttons
 * and stick count as the first controller's too (host/pad.cpp colo_coop_shared_pad), so they read it on and pick the
 * answers. An event that took a while (a scene) and left them on the same floor puts them back where they stood before
 * that step, as such a scene walks the hero back out of a place they can't go yet. The talk search (peopleFindTalkTarget,
 * wrapped) leaves the other players out: the hero can't talk to player 2, nor player 2 to the party.
 *
 * Rooms: every floor opens the party in heroMoveInit (wrapped); a joined player 2 is opened with them and placed behind
 * the hero (past the partner), as initFloor places the partner, so a door the hero takes brings player 2 along, and so
 * does a battle's return. A scene that ends with the hero far from them brings them back behind the hero.
 *
 * Their camera is the field camera at player 2 (p2_camera): the floor's camera list asked about their place.
 *
 * The screen: GSgfxDrawScene (wrapped) draws the frame's scene. While player 2 is in the field and the field camera
 * follows the hero, it draws each view into its part of the frame through the renderer's split view (GXPC_SetSplitView:
 * viewports, scissors, copies), the hero's left (or on top) and player 2's right (or below; COLO_COOP_SPLIT=stacked),
 * each camera as wide as its part, then the frame's 2D (windows, text, menus) once across the whole frame. A scene that
 * takes the camera, a battle or another floor kind shows the whole frame as the hero's.
 *
 * The views go through the renderer: GXPC_SetSplitView, and GXPC_SetViewFix for the 3D the frame recorded through the
 * hero's camera. XD's co-op is host/xd/coop.c. */
#include "colo.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define HERO_MOVE 0x80426BD0u   /* lbl_80426BD0, HeroMoveWork: +0 the leader (0 or 1), member[i].flags & 1 in the party */
#define P2_GROUP 0
#define P2_INDEX 102
#define COOP_GROUP 0x434F4F50u   /* 'COOP': the resource group player 2's model is registered in */
#define WES_FIELD 0x00F70400u   /* field_common, always loaded */
#define P2_FLAGS 0x00000708u
#define PAD2 2                  /* GSinput's id: PAD channel + 1 */
#define BTN_START 0x1000
#define BTN_Z 0x0010
#define BTN_X 0x0400

extern gptr peopleOpen(u32 group, u32 index, s32 object);
extern void peopleCloseByID(u32 group, u32 index);
extern gptr peopleIsInGroup(u32 group, u32 index);
extern void peopleRegisterHumanCollision(u32 group, u32 index);
extern void fn_8018C8F4(u32 group, u32 index, u32 flags);   /* a person's flag word */
extern void peopleSetPositionByIndex(u32 group, u32 index, gptr position);
extern void peopleSetRotation(u32 group, u32 index, gptr rotation);
extern void peopleStartTurn(u32 group, u32 index, f32 yaw, f32 speed);
extern u8 peopleSetSpeedFromAmount(u32 group, u32 index, f32 speed);
extern void peopleStopTurn(u32 group, u32 index);
extern void peopleSetVisible(u32 group, u32 index, u8 visible);
extern gptr GSresGetResource(u32 group, u32 id);
extern gptr GSresFindById(u32 id);
extern void GSmodelGetPosition(gptr model, gptr out);
extern void GSmodelGetRotation(gptr model, gptr out);
extern s8 __real_GSinputGetLeftStickXData(s32 id, s32 filtered);
extern s8 GSinputGetLeftStickYData(s32 id, s32 filtered);
extern u16 __real_fn_800F7BC4(s32 id);
extern s32 fn_8010E138(gptr position, gptr hits);   /* the floor's heights under a point: count, 12-byte hits */
extern gptr GScameraGetActiveCamera(void);
extern void HSD_CObjGetEyePosition(gptr cobj, gptr out);
extern void HSD_CObjSetEyePosition(gptr cobj, gptr in);
extern void HSD_CObjGetInterest(gptr cobj, gptr out);
extern void HSD_CObjSetInterest(gptr cobj, gptr in);
extern void HSD_CObjSetAspect(gptr cobj, f32 aspect);
extern gptr floorDataBiosGetCurrentPtr(void);
extern s32 floorDataBiosGetFloorKind(gptr floor);
extern u32 fightIsBattleActive(void);
extern u32 VIGetRetraceCount(void);
extern void GXPC_SetSplitView(int on, float x, float y, float w, float h);
extern void GXPC_ExtOverlaySet(int panel, const char* text);
extern u32 colo_test_reads;

typedef struct { const char* name; u32 field; } CoopHero;
static const CoopHero HEROES[] = {
    {"wes", WES_FIELD}, {"brendan", 0x0D220400u}, {"may", 0x031E0400u}, {"red", 0x0D270400u}, {"leaf", 0x0D260400u},
};

static int wanted = -1;       /* COLO_COOP */
static int stacked;           /* COLO_COOP_SPLIT=stacked */
static int hero = -1;         /* index into HEROES */
static int joined;            /* player 2 is playing */
static int model_state;       /* -1: player 2's model couldn't be read */
static int start_held, notice_at;
static gptr scratch;          /* game memory for vectors handed to game code */

static void p2_camera_tick(void);
static void p2_events_reset(void);
static f32 p2_push;               /* how far player 2's stick asked them to step last frame (0: it didn't) */
static f32 cam2[3];               /* player 2's camera: height, distance, angle */
static int cam2_eased;            /* 0: take the next answer as it is */

static int logging(void) { static int l = -1; if (l < 0) l = getenv("COLO_COOP_DEBUG") != NULL; return l; }

extern int colo_netcoop_on(void);
int colo_coop_enabled(void);
/* player 2 plays here (host/coopbattle.c asks; online co-op's battles are host/netcoop.c's) */
int colo_coop_joined(void) { return colo_coop_enabled() && joined && !colo_netcoop_on(); }
/* the other player's hero, an index into HEROES (wes, brendan, may, red, leaf): player 2's, or online the other
 * player's as their states last said (host/coopbattle.c stands them beside this player in battle) */
int colo_coop_partner_hero(void) { colo_coop_enabled(); return hero; }

int colo_coop_enabled(void)
{
    if (wanted < 0) {
        const char* e = getenv("COLO_COOP");
        wanted = e && *e && strcmp(e, "0") != 0;
        const char* s = getenv("COLO_COOP_SPLIT");
        stacked = s && (!strcasecmp(s, "stacked") || !strcasecmp(s, "horizontal"));
        const char* h = getenv("COLO_COOP_HERO");
        for (int i = 0; h && i < (int)(sizeof HEROES / sizeof HEROES[0]); i++)
            if (!strcasecmp(h, HEROES[i].name) || (h[0] >= '0' && h[0] <= '4' && !h[1] && atoi(h) == i)) hero = i;
        if (hero < 0) {   /* unnamed: Red, or Wes when the hero is someone else (host/player.c) */
            extern u32 colo_player_hero(u32 id);
            hero = colo_player_hero(WES_FIELD) == WES_FIELD ? 3 : 0;
        }
        if (wanted) colo_log("coop: on, player 2 as %s, %s\n", HEROES[hero].name, stacked ? "stacked" : "side by side");
    }
    return wanted;
}

extern int colo_netcoop_on(void);   /* host/netcoop.c: online co-op */
extern void colo_netcoop_field(int free, const f32* pos, f32 rot, int hero, int battle, f32 speed);
extern int colo_netcoop_remote_speed(f32* speed);

/* peopleSetSpeedFromAmount, wrapped: the amount the hero walks at this frame (heroReadStick's: 0 to 2, the stick's), for
 * online co-op's other game to walk its figure of this player at, so it plays the same clip (idle, walk, run) */
extern u8 __real_peopleSetSpeedFromAmount(u32 group, u32 index, f32 speed);
static f32 hero_amount;
static u32 hero_amount_at;
u8 __wrap_peopleSetSpeedFromAmount(u32 group, u32 index, f32 speed)
{
    if (group == 0 && index == 100) { hero_amount = speed; hero_amount_at = VIGetRetraceCount(); }
    return __real_peopleSetSpeedFromAmount(group, index, speed);
}
/* the hero's amount now: 0 unless it walked this frame or the one before */
static f32 hero_walk_amount(void) { return VIGetRetraceCount() - hero_amount_at <= 2 ? hero_amount : 0.0f; }
extern int colo_netcoop_remote(u32* floor, f32* pos, f32* rot, int* hero, int* flags);

/* the hero and the partner pass through player 2 (host/partner.c asks) */
int colo_coop_person(s32 group, s32 index) { return group == P2_GROUP && index == P2_INDEX; }

static void notice(const char* text)
{
    GXPC_ExtOverlaySet(0, text);
    notice_at = text && *text ? (int)VIGetRetraceCount() : 0;
}

static gptr vec(int i) { if (!scratch) scratch = colo_low_alloc(0x200); return scratch + (u32)i * 16; }
static void getv(gptr v, f32* o) { o[0] = rdf32(v); o[1] = rdf32(v + 4); o[2] = rdf32(v + 8); }
static void setv(gptr v, const f32* o) { wrf32(v, o[0]); wrf32(v + 4, o[1]); wrf32(v + 8, o[2]); }

static gptr p2_person(void) { return peopleIsInGroup(P2_GROUP, P2_INDEX); }
static gptr hero_model(void)
{
    s32 leader = (s32)rd32(HERO_MOVE);
    if (leader < 0 || leader > 1) leader = 0;
    return GSresGetResource(0, 100 + (u32)leader);
}

/* player 2's model, ready to open: the field model's file read from the disc (colo_people_model, its HD version when
 * HD models are on), parsed as the loader would (HSD_ArchiveParse) and registered under its id in a group of our own,
 * which floorOpenObject finds as it finds a loaded one (GSresFindById). Done once per hero: the file stays. */
extern u8* colo_people_model(u32 id, u32* n);   /* host/hdmodels.c */
extern s32 HSD_ArchiveParse(gptr archive, gptr src, u32 size);
extern void GSresRegisterResource(gptr data, u32 group, u32 id, gptr release);
static int model_ready(void)
{
    static gptr archives[sizeof HEROES / sizeof HEROES[0]];
    const u32 id = HEROES[hero].field;
    if (GSresFindById(id)) return 1;
    if (model_state < 0) return 0;
    if (!archives[hero]) {
        u32 n = 0;
        u8* raw = colo_people_model(id, &n);
        if (!raw) { model_state = -1; colo_log("coop: no field model %08X on the disc\n", id); return 0; }
        const gptr data = colo_low_alloc(n + 32), archive = colo_low_alloc(0x100);
        memcpy(G(data), raw, n);
        free(raw);
        memset(G(archive), 0, 0x100);
        if (HSD_ArchiveParse(archive, data, n) < 0) { model_state = -1; colo_log("coop: field model %08X isn't a model file\n", id); return 0; }
        archives[hero] = archive;
        if (logging()) colo_log("coop: field model %08X read, %u bytes\n", id, n);
    }
    GSresRegisterResource(archives[hero], COOP_GROUP, id, 0);
    return GSresFindById(id) != 0;
}

/* whether a wall stands between two points, for a person of `radius` (GScolsys2HitNpcCollision: peopleCanSee's test) */
extern s32 GScolsys2HitNpcCollision(gptr start, gptr end, f32 radius, gptr result);
static int wall_between(const f32* a, const f32* b)
{
    setv(vec(12), a); setv(vec(13), b);
    return GScolsys2HitNpcCollision(vec(12), vec(13), 2.0f, vec(14)) != 0;
}

/* player 2 beside the hero: `back` behind them (in front first for a floor just entered) (initFloor's place for the partner), or else to either side, in front,
 * or on the hero, the first with floor near the hero's height under it (fn_8010E138) and no wall between it and the hero.
 * A floor goes on past its walls (under Outskirt Stand's booths, behind its counter): a place there would leave player 2
 * outside the walls, free to walk off the floor. */
static void place_near(f32 back, int ahead_first)
{
    gptr model = hero_model();
    if (!model) return;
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
        const s32 n = fn_8010E138(vec(2), vec(4));   /* up to 8 hits of 12 bytes */
        f32 best = -1e6f; int found = 0;
        for (s32 i = 0; i < n && i < 8; i++) {
            const f32 h = rdf32(vec(4) + (u32)i * 12);
            if (fabsf(h - p[1]) < 10.0f && (!found || fabsf(h - p[1]) < fabsf(best - p[1]))) { best = h; found = 1; }
        }
        if (t < 4 && found && wall_between(p, c)) found = 0;
        if (found || t == 4) { q[0] = c[0]; q[1] = found ? best : p[1]; q[2] = c[2]; break; }
    }
    setv(vec(2), q);
    peopleSetPositionByIndex(P2_GROUP, P2_INDEX, vec(2));
    setv(vec(3), r);
    peopleSetRotation(P2_GROUP, P2_INDEX, vec(3));
    p2_events_reset();
}

static int in_field(void)
{
    gptr floor = floorDataBiosGetCurrentPtr();
    return floor && floorDataBiosGetFloorKind(floor) == 1 && !fightIsBattleActive();
}

/* Player 2's clip for walking at `amount` (0 standing, 1 walking, 2 running): the hero's own choice
 * (updateAnimation__Ff15HEROMOVE_MEMBER, from heroMoveMain), its motions 1 (stand), 2 (walk) and 3 (run) blended by the
 * amount, from player 2's model's people record. */
extern gptr peopleInfoBiosGetPtr(u32 id);
extern void fn_8018F4C8(gptr info, s32 motion, gptr anim, gptr loop);
extern void GSmodelGetAnimIndex(gptr model, gptr current, gptr blend);
extern f32 GSmodelGetAnimFrame(gptr model);
extern void GSmodelGetFrameCount(gptr model, gptr a, gptr b);
extern void GSmodelSetAnimIndex(gptr model, s32 anim);
extern void GSmodelSetAnimFrame(gptr model, f32 frame);
extern void GSmodelSetAnimRate(gptr model, f32 rate);
extern void GSmodelSetAnimBlend(gptr model, s32 a, s32 b);
extern void GSmodelSetBlendFactor(gptr model, f32 f);
extern void GSmodelEnableAnimBlend(gptr model);
static void p2_animate(f32 amount)
{
    if (hero < 0 || !p2_person()) return;
    const gptr model = GSresGetResource(P2_GROUP, P2_INDEX), info = peopleInfoBiosGetPtr(HEROES[hero].field);
    if (!model || !info) return;
    /* blending on (heroMoveInit turns it on for the party's; a person has none), or a blended clip asserts ("jobj",
     * jobj.h:1148). Each time: it does nothing once on, and the model is often a new one at the old one's address (a
     * hero switch, the field coming back from the POKéMON screen or a battle) */
    GSmodelEnableAnimBlend(model);
    const gptr w = vec(16);   /* anims 1-3, the loop byte, then the model's current and blend anims, two frame counts */
    fn_8018F4C8(info, 1, w, w + 12); fn_8018F4C8(info, 2, w + 4, w + 12); fn_8018F4C8(info, 3, w + 8, w + 12);
    const s32 stand = (s32)rd32(w), walk = (s32)rd32(w + 4), run = (s32)rd32(w + 8);
    if (stand < 0 || walk < 0 || run < 0) return;
    if (amount > 2.0f) amount = 2.0f;
    if (amount < 0.0f) amount = 0.0f;
    GSmodelGetAnimIndex(model, w + 16, w + 20);
    const s32 cur = (s32)rd32(w + 16), blend = (s32)rd32(w + 20);
    if (amount < 0.4f) {   /* standing into walking */
        if (cur != walk || blend != stand) {
            const f32 frame = blend == -1 ? GSmodelGetAnimFrame(model) : 0.0f;
            GSmodelSetAnimBlend(model, walk, stand);
            GSmodelGetFrameCount(model, w + 24, w + 28);
            const f32 a = rdf32(w + 24), b = rdf32(w + 28);
            GSmodelSetAnimFrame(model, a != 0.0f ? frame * (b / a) : 0.0f);
        }
        GSmodelSetBlendFactor(model, 1.0f - 2.5f * amount);
        GSmodelSetAnimRate(model, 0.5f);
    } else if (amount < 1.0f) {   /* walking */
        if (cur != walk || blend != -1) {
            f32 frame = 0.0f;
            if (blend != -1) {
                GSmodelGetFrameCount(model, w + 24, w + 28);
                const f32 a = rdf32(w + 24), b = rdf32(w + 28);
                frame = b != 0.0f ? (a / b) * GSmodelGetAnimFrame(model) : 0.0f;
            }
            GSmodelSetAnimIndex(model, walk);
            GSmodelSetAnimFrame(model, frame);
        }
        GSmodelSetAnimRate(model, 0.5f);
    } else {   /* walking into running */
        if (cur != walk || blend != run) {
            const f32 frame = blend == -1 ? GSmodelGetAnimFrame(model) : 0.0f;
            GSmodelSetAnimBlend(model, walk, run);
            GSmodelGetFrameCount(model, w + 24, w + 28);
            const f32 a = rdf32(w + 24), b = rdf32(w + 28);
            GSmodelSetAnimFrame(model, a != 0.0f ? frame * (b / a) : 0.0f);
        }
        GSmodelSetBlendFactor(model, amount - 1.0f);
        GSmodelSetAnimRate(model, 0.5f);
    }
}

/* open player 2 on this floor (placed behind the hero), if they play and aren't open */
static void open_p2(void)
{
    if (!joined || p2_person() || !in_field() || !hero_model()) return;
    if (!model_ready()) return;
    if (!peopleOpen(P2_GROUP, P2_INDEX, (s32)HEROES[hero].field)) { colo_log("coop: opening player 2 failed\n"); return; }
    fn_8018C8F4(P2_GROUP, P2_INDEX, colo_netcoop_on() ? 0x208u : P2_FLAGS);   /* online: where the other game has them, through walls */
    peopleRegisterHumanCollision(P2_GROUP, P2_INDEX);
    const int partner = (rd16(HERO_MOVE + 4 + 0x20 * (1 - (rd32(HERO_MOVE) & 1))) & 1) != 0;   /* the other member's flags */
    place_near(partner ? 18.0f : 9.0f, 1);
    peopleSetVisible(P2_GROUP, P2_INDEX, 1);
    cam2_eased = 0;
    p2_camera_tick();
    if (logging()) colo_log("coop: player 2 opened @%u\n", VIGetRetraceCount());
}

/* every floor opens the party: player 2 comes along */
extern s32 __real_heroMoveInit(gptr position, gptr rotation);
s32 __wrap_heroMoveInit(gptr position, gptr rotation)
{
    extern void colo_netcoop_arrive(gptr pos, gptr rot);
    colo_netcoop_arrive(position, rotation);   /* online co-op (host/netcoop.c): beside the other player */
    const s32 r = __real_heroMoveInit(position, rotation);
    if (colo_coop_enabled() && !colo_netcoop_on()) open_p2();
    return r;
}

static void join(int on)
{
    if (joined == on) return;
    joined = on;
    colo_log("coop: player 2 %s @%u\n", on ? "joined" : "left", VIGetRetraceCount());
    if (on) { notice("Player 2 joined"); open_p2(); }
    else {
        if (p2_person()) peopleCloseByID(P2_GROUP, P2_INDEX);
        notice("Player 2 left");
    }
}

/* X: player 2 becomes the next hero, where they stand */
static void switch_hero(void)
{
    const int was = hero, n = (int)(sizeof HEROES / sizeof HEROES[0]);
    f32 p[3], r[3];
    gptr model = GSresGetResource(P2_GROUP, P2_INDEX);
    if (!model) return;
    GSmodelGetPosition(model, vec(10)); getv(vec(10), p);
    GSmodelGetRotation(model, vec(11)); getv(vec(11), r);
    hero = (hero + 1) % n;
    model_state = 0;
    if (!model_ready()) { hero = was; return; }
    peopleCloseByID(P2_GROUP, P2_INDEX);
    if (!peopleOpen(P2_GROUP, P2_INDEX, (s32)HEROES[hero].field)) {
        hero = was;
        if (!peopleOpen(P2_GROUP, P2_INDEX, (s32)HEROES[hero].field)) { join(0); return; }
    }
    fn_8018C8F4(P2_GROUP, P2_INDEX, P2_FLAGS);
    peopleRegisterHumanCollision(P2_GROUP, P2_INDEX);
    setv(vec(10), p); peopleSetPositionByIndex(P2_GROUP, P2_INDEX, vec(10));
    setv(vec(11), r); peopleSetRotation(P2_GROUP, P2_INDEX, vec(11));
    peopleSetVisible(P2_GROUP, P2_INDEX, 1);
    static const char* const names[] = {"Wes", "Brendan", "May", "Red", "Leaf"};
    char text[48];
    snprintf(text, sizeof text, "Player 2 is %s", names[hero]);
    notice(text);
    colo_log("coop: player 2 is now %s\n", HEROES[hero].name);
}

/* the test aid's stick, or the second controller's. COLO_COOP_TEST_STICK=x,y holds it there, or =from-to:x:y,... (pad
 * reads) for a while each; up positive, as a stick (GSinput's Y is down positive) */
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
    *x = __real_GSinputGetLeftStickXData(PAD2, 1);
    *y = GSinputGetLeftStickYData(PAD2, 1);
    for (int i = 0; i < n && joined && !*x && !*y; i++)
        if (colo_test_reads >= (u32)at[i][0] && colo_test_reads < (u32)at[i][1]) { *x = (s8)at[i][2]; *y = (s8)-at[i][3]; }
}

/* ---- player 2 in the story ---- */
#define EV_LIST(k) (HERO_MOVE + 0x1A0 + 0xD0u * (k))   /* eventList[k]: 0 checked (kind 3), 1 passed (1), 2 crossed (2) */
#define EV_COUNT(k) (HERO_MOVE + 0x410 + 4u * (k))     /* eventValue[k] */
extern s32 GScolsys2ThruGetEventID(gptr start, gptr end, f32 radius, gptr out);
extern s32 colsysPassGetEventID(gptr start, gptr end, gptr out);
extern s32 GScolsys2CheckGetEventID(gptr origin, gptr end, gptr out);
extern void heroMoveSetEventList(u8 type, gptr src, u32 count);
extern void heroMoveInitEvent(void);
extern void heroMoveTermEvent(void);
extern u8 peopleTestFlagsByID(u32 group, u32 index, u32 mask);
extern void peopleSetFlagsByIndex(u32 group, u32 index, u32 mask);
extern void peopleClearFlagsByIndex(u32 group, u32 index, u32 mask);
extern void peopleGetHeadGroundPos(u32 group, u32 index, gptr out);
extern void peopleTurnToPoint(u32 group, u32 index, f32 x, f32 y, f32 z, f32 speed);
extern u8 peopleIsTreasure(u32 group, u32 index);
extern s32 floorEventCtrlTresure(u32 group, u32 index, u8 mode);
extern s32 fn_80183730(gptr self);   /* the person talked to: its own script held */
extern s32 fn_80183688(gptr self);   /* and let go */
extern u32 peopleGetTalkScript(u32 group, u32 index);
extern s32 peopleTalkPause(u32 group, u32 index, u8 on);
extern void std055_characterEndSpeech(u32 group, u32 index);
extern void GSinputResetLeftSmoothing(s32 id, s8 x, s8 y);
extern void GSinputResetRightSmoothing(s32 id, s8 x, s8 y);
extern COLO_GAME_VA u32 cmsRunSync(u32 script, u32 argc, ...);
extern int colo_coop_shared_pad;   /* host/pad.cpp: player 2's controller counts as the first one too */

static gptr evbuf;                 /* game memory for an event list (0xD0 bytes) */
static f32 ev_last[3];             /* player 2's place the last field frame */
static int ev_last_ok;
static int drive_at;               /* the retrace player 2 began a talk or an event; 0: none */
static f32 drive_back[3];          /* where they stood before the step that began it */
static gptr drive_floor;
static int drive_walked;           /* it began with a step (not A) */
static int drive_busy;             /* the hero has been held by it (a scene, a door's fade) */

static void p2_events_reset(void) { ev_last_ok = 0; }
static gptr events(void) { if (!evbuf) evbuf = colo_low_alloc(0xE0); return evbuf; }

static void drive(int walked)
{
    drive_at = (int)VIGetRetraceCount();
    if (!drive_at) drive_at = 1;
    drive_walked = walked;
    drive_busy = 0;
    drive_floor = floorDataBiosGetCurrentPtr();
    colo_coop_shared_pad = 1;
}

/* the floor's events player 2's last step went through, as peopleMoveCommit tests the hero's (from where they were to
 * where they are, 8.5 up): onto the hero's list, when the hero's own step left it empty */
static void p2_events(void)
{
    f32 now[3];
    GSmodelGetPosition(GSresGetResource(P2_GROUP, P2_INDEX), vec(12)); getv(vec(12), now);
    const f32 was[3] = { ev_last[0], ev_last[1], ev_last[2] };
    const int had = ev_last_ok;
    memcpy(ev_last, now, sizeof now);
    ev_last_ok = 1;
    if (!had) return;
    const f32 dx = now[0] - was[0], dy = now[1] - was[1], dz = now[2] - was[2], d2 = dx * dx + dy * dy + dz * dz;
    if ((d2 < 1e-6f && p2_push <= 0.0f) || d2 > 30.0f * 30.0f) return;
    /* the crossing test takes the step they asked for, as the hero's does: one into a closed door goes nowhere, but
     * goes through the door's event */
    f32 asked[3] = { now[0], now[1], now[2] };
    const f32 went = sqrtf(dx * dx + dz * dz);
    if (p2_push > went) {
        GSmodelGetRotation(GSresGetResource(P2_GROUP, P2_INDEX), vec(11)); 
        const f32 ry = rdf32(vec(11) + 4);
        asked[0] = was[0] + sinf(ry) * p2_push; asked[2] = was[2] + cosf(ry) * p2_push;
    }   /* standing, or placed */
    const f32 from[3] = { was[0], was[1] + 8.5f, was[2] }, to[3] = { asked[0], asked[1] + 8.5f, asked[2] }, at[3] = { now[0], now[1] + 8.5f, now[2] };
    setv(vec(13), from); setv(vec(14), to);
    int hit = 0;
    if (!rd32(EV_COUNT(2))) {
        const s32 n = GScolsys2ThruGetEventID(vec(13), vec(14), 3.0f, events());
        if (n > 0) { heroMoveSetEventList(2, events(), (u32)n); hit = 1; }
    }
    setv(vec(14), at);
    if (!rd32(EV_COUNT(1)) && d2 >= 1e-6f) {
        const s32 n = colsysPassGetEventID(vec(13), vec(14), events());
        if (n > 0) { heroMoveSetEventList(1, events(), (u32)n); hit = 1; }
    }
    if (hit) {
        if (!drive_at || !drive_walked) memcpy(drive_back, was, sizeof was);   /* before the first of the zone's steps */
        drive(1);
        if (logging()) colo_log("coop: player 2 walked into an event at %.1f,%.1f,%.1f @%u\n", now[0], now[1], now[2], VIGetRetraceCount());
    }
}

/* A: updateChat, for player 2. The person in front of them (peopleFindTalkTarget, 12 units and 40 degrees) is talked
 * to, or their treasure opened; with nobody there, what's in front of them (GScolsys2CheckGetEventID, 10 units ahead,
 * 5 up) goes on the hero's list as a check. 1 when something began. */
static int p2_talk(void)
{
    extern gptr __wrap_peopleFindTalkTarget(u32 group, u32 index, f32 range, f32 fov);
    const gptr target = __wrap_peopleFindTalkTarget(P2_GROUP, P2_INDEX, 1.2f, 40.0f);
    if (!target) {
        if (rd32(EV_COUNT(0))) return 0;
        f32 p[3], r[3];
        const gptr model = GSresGetResource(P2_GROUP, P2_INDEX);
        GSmodelGetPosition(model, vec(13)); getv(vec(13), p);
        GSmodelGetRotation(model, vec(14)); getv(vec(14), r);
        const f32 o[3] = { p[0], p[1] + 5.0f, p[2] }, e[3] = { o[0] + 10.0f * sinf(r[1]), o[1], o[2] + 10.0f * cosf(r[1]) };
        setv(vec(13), o); setv(vec(14), e);
        const s32 n = GScolsys2CheckGetEventID(vec(13), vec(14), events());
        if (n <= 0) return 0;
        heroMoveSetEventList(3, events(), (u32)n);
        peopleStopTurn(P2_GROUP, P2_INDEX);
        drive(0);
        if (logging()) colo_log("coop: player 2 checked an event @%u\n", VIGetRetraceCount());
        return 1;
    }
    const u32 tg = rd32(target + 0x28), ti = rd32(target + 0x2C);
    if (logging()) colo_log("coop: player 2 talks to people(%u,%u) @%u\n", tg, ti, VIGetRetraceCount());
    drive(0);
    GSinputResetLeftSmoothing(1, 0, 0);
    GSinputResetRightSmoothing(1, 0, 0);
    heroMoveInitEvent();   /* the party's event pose */
    peopleStopTurn(P2_GROUP, P2_INDEX);
    peopleSetSpeedFromAmount(P2_GROUP, P2_INDEX, 0.0f);
    peopleSetFlagsByIndex(P2_GROUP, P2_INDEX, 0x80000008u);   /* and player 2's */
    peopleClearFlagsByIndex(P2_GROUP, P2_INDEX, 0x500);
    peopleGetHeadGroundPos(tg, ti, vec(13));
    peopleTurnToPoint(P2_GROUP, P2_INDEX, rdf32(vec(13)), rdf32(vec(13) + 4), rdf32(vec(13) + 8), 1.0f);
    if (peopleIsTreasure(tg, ti)) floorEventCtrlTresure(tg, ti, 2);
    else {
        fn_80183730(peopleIsInGroup(tg, ti));
        const u32 script = peopleGetTalkScript(tg, ti);
        if (script) {
            peopleTalkPause(tg, ti, 1);
            cmsRunSync(script, 4, tg, ti, 0, 0);
            peopleTalkPause(tg, ti, 0);
            std055_characterEndSpeech(tg, ti);
        }
        fn_80183688(peopleIsInGroup(tg, ti));
    }
    heroMoveTermEvent();
    if (p2_person()) fn_8018C8F4(P2_GROUP, P2_INDEX, P2_FLAGS);
    GSinputResetLeftSmoothing(1, 0, 0);
    GSinputResetRightSmoothing(1, 0, 0);
    colo_coop_shared_pad = 0;
    drive_at = 0;
    p2_events_reset();
    return 1;
}

/* the talk search leaves the other players out: the hero's leaves out player 2, player 2's the party (flag 1, which
 * the search passes over, for the search's length) */
extern gptr __real_peopleFindTalkTarget(u32 group, u32 index, f32 range, f32 fov);
gptr __wrap_peopleFindTalkTarget(u32 group, u32 index, f32 range, f32 fov)
{
    if ((!colo_coop_enabled() && !colo_netcoop_on()) || !p2_person()) return __real_peopleFindTalkTarget(group, index, range, fov);
    const int by_p2 = group == P2_GROUP && index == P2_INDEX;
    const u32 others[2] = { by_p2 ? 100u : P2_INDEX, by_p2 ? 101u : 0u };
    int set[2] = { 0, 0 };
    for (int i = 0; i < 2; i++)
        if (others[i] && peopleIsInGroup(P2_GROUP, others[i]) && !peopleTestFlagsByID(P2_GROUP, others[i], 1)) {
            peopleSetFlagsByIndex(P2_GROUP, others[i], 1);
            set[i] = 1;
        }
    const gptr r = __real_peopleFindTalkTarget(group, index, range, fov);
    for (int i = 0; i < 2; i++) if (set[i]) peopleClearFlagsByIndex(P2_GROUP, others[i], 1);
    return r;
}

/* a talk or an event player 2 began: 1 while they stand still for it. An event their steps began lets them walk on (a
 * zone's event runs at each step in it, as the hero's do) until it holds the hero or half a second passes with nothing.
 * Once it's over their controller is their own again, and a scene that kept them on this floor puts them back before
 * the zone. */
static int drive_end(int free)
{
    if (!drive_at) return 0;
    if (!free) { drive_busy = 1; return 1; }
    const int took = (int)VIGetRetraceCount() - drive_at;
    if (!drive_busy && took < (drive_walked ? 30 : 2)) return !drive_walked;
    colo_coop_shared_pad = 0;
    if (drive_walked && drive_busy && drive_floor == floorDataBiosGetCurrentPtr() && p2_person()) {
        setv(vec(13), drive_back);
        peopleSetPositionByIndex(P2_GROUP, P2_INDEX, vec(13));
        if (logging()) colo_log("coop: player 2 back before the event's step\n");
    }
    drive_at = 0;
    p2_events_reset();
    return 0;
}

/* each field frame, before the hero moves (host/cheathooks.c's heroMoveMain wrap) */
static void online_field(int free);
void colo_coop_field(int free)
{
    static int was_online, saved_hero = -1;
    if (colo_netcoop_on()) {
        if (!was_online) { was_online = 1; saved_hero = hero; }
        online_field(free);
        return;
    }
    if (was_online) {
        was_online = 0;
        if (p2_person()) peopleCloseByID(P2_GROUP, P2_INDEX);
        joined = 0;
        if (saved_hero >= 0) hero = saved_hero;
    }
    if (!colo_coop_enabled()) return;
    if (notice_at && (int)VIGetRetraceCount() - notice_at > 150) notice("");
    const u16 b = __real_fn_800F7BC4(PAD2);
    static u16 last;
    const u16 pressed = b & (u16)~last;
    if (logging() && b != last) colo_log("coop: pad 2 buttons %04x (free %d) @%u\n", b, free, VIGetRetraceCount());
    last = b;

    static int test_join = -2;
    if (test_join == -2) test_join = getenv("COLO_COOP_TEST_JOIN") ? atoi(getenv("COLO_COOP_TEST_JOIN")) : -1;
    if (test_join >= 0 && colo_test_reads > (u32)test_join && free) { test_join = -1; join(1); }

    /* test aid: COLO_COOP_TEST_LINK=read:floor[:entry] takes the hero to that floor once, as a door does (floorLink) */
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

    if (!joined) {
        if (free && (pressed & BTN_START)) join(1);
        return;
    }
    if (b & BTN_START) { if (++start_held == 90) { join(0); return; } }
    else start_held = 0;
    open_p2();   /* joined on a floor where the model was still loading */
    if (!p2_person()) return;

    if (drive_end(free) && free) { peopleStopTurn(P2_GROUP, P2_INDEX); peopleSetSpeedFromAmount(P2_GROUP, P2_INDEX, 0.0f); p2_camera_tick(); return; }
    static int was_free;
    if (!free) { peopleStopTurn(P2_GROUP, P2_INDEX); p2_camera_tick(); was_free = 0; p2_events_reset(); return; }
    if (!was_free) {   /* a scene has ended: one that took the hero far away leaves player 2 behind no longer */
        was_free = 1;
        f32 a[3], c[3];
        GSmodelGetPosition(hero_model(), vec(8)); getv(vec(8), a);
        GSmodelGetPosition(GSresGetResource(P2_GROUP, P2_INDEX), vec(9)); getv(vec(9), c);
        if ((a[0] - c[0]) * (a[0] - c[0]) + (a[2] - c[2]) * (a[2] - c[2]) > 250.0f * 250.0f) { place_near(9.0f, 0); cam2_eased = 0; }
    }
    if (pressed & BTN_Z) { place_near(9.0f, 0); cam2_eased = 0; return; }
    static int test_switch = -2;   /* test aid: COLO_COOP_TEST_SWITCH=N presses player 2's X at pad read N */
    if (test_switch == -2) test_switch = getenv("COLO_COOP_TEST_SWITCH") ? atoi(getenv("COLO_COOP_TEST_SWITCH")) : -1;
    if (test_switch >= 0 && colo_test_reads > (u32)test_switch) { test_switch = -1; switch_hero(); return; }
    if (pressed & BTN_X) { switch_hero(); return; }
    p2_events();
    static int test_talk = -2;   /* test aid: COLO_COOP_TEST_TALK=N presses player 2's A at pad read N */
    if (test_talk == -2) test_talk = getenv("COLO_COOP_TEST_TALK") ? atoi(getenv("COLO_COOP_TEST_TALK")) : -1;
    const int a = (pressed & 0x100) || (test_talk >= 0 && colo_test_reads > (u32)test_talk);
    if (a && test_talk >= 0 && colo_test_reads > (u32)test_talk) test_talk = -1;
    if (a && !drive_at && p2_talk()) { p2_camera_tick(); return; }

    s8 x, y;
    p2_stick(&x, &y);
    if (!x && !y) {   /* the Control Pad, as heroReadStick reads it (GSinput's Y is down positive) */
        if (b & 8) y = -56;
        if (b & 4) y = 56;
        if (b & 1) x = -56;
        if (b & 2) x = 56;
    }
    if (x > 56) x = 56; if (x < -56) x = -56; if (y > 56) y = 56; if (y < -56) y = -56;
    if (x || y) {
        const f32 fx = fabsf((f32)x) / 28.0f, fy = fabsf((f32)y) / 28.0f;
        f32 speed = sqrtf(fx * fx + fy * fy);
        if (speed > 2.0f) speed = 2.0f;
        const f32 yaw = cam2[2] + atan2f((f32)x, (f32)y);   /* from player 2's own camera */
        peopleStartTurn(P2_GROUP, P2_INDEX, yaw, speed);
        peopleSetSpeedFromAmount(P2_GROUP, P2_INDEX, speed);
        p2_push = 0.75f * speed;   /* about a frame's step at that speed */
        p2_animate(speed);
    } else {
        peopleStopTurn(P2_GROUP, P2_INDEX);
        p2_push = 0.0f;
        p2_animate(0.0f);
    }
    p2_camera_tick();
}

/* ---- online co-op (host/netcoop.c): player 2 is the other player, where their game has them ---- */
#define FLOOR_CONTEXT 0x8047ACC8u
extern u32 std092_getCurrentRoomID(void);
static void online_field(int free)
{
    const gptr hm = hero_model();
    f32 me[3] = { 0, 0, 0 }, myrot[3] = { 0, 0, 0 };
    if (hm) { GSmodelGetPosition(hm, vec(0)); getv(vec(0), me); GSmodelGetRotation(hm, vec(1)); getv(vec(1), myrot); }
    extern u32 colo_player_hero(u32 id);
    const u32 field = colo_player_hero(WES_FIELD);
    const int n = (int)(sizeof HEROES / sizeof HEROES[0]);
    int mine = 0;
    for (int i = 0; i < n; i++) if (HEROES[i].field == field) mine = i;
    colo_netcoop_field(free && hm, me, myrot[1], mine, (int)fightIsBattleActive(), hero_walk_amount());
    u32 floor; f32 p[3], r; int h, fl;
    const u32 here_floor = rd32(FLOOR_CONTEXT) ? std092_getCurrentRoomID() : 0;
    const int have = colo_netcoop_remote(&floor, p, &r, &h, &fl);
    static int nlog;
    if (logging() && nlog++ % 120 == 0) colo_log("coop: online: other player %s floor 0x%x at %.1f,%.1f,%.1f (here 0x%x at %.1f,%.1f,%.1f) @%u\n", have ? "on" : "not known,", have ? floor : 0, have ? p[0] : 0, have ? p[1] : 0, have ? p[2] : 0, here_floor, me[0], me[1], me[2], VIGetRetraceCount());
    if (!have || !in_field() || !hm || floor != here_floor) {
        if (p2_person()) peopleCloseByID(P2_GROUP, P2_INDEX);
        joined = 0;
        return;
    }
    if (h < 0 || h >= n) h = 0;
    if (h != hero || !p2_person()) {
        if (p2_person()) peopleCloseByID(P2_GROUP, P2_INDEX);
        hero = h; model_state = 0; joined = 1;
        open_p2();
        if (!p2_person()) return;
        setv(vec(2), p); peopleSetPositionByIndex(P2_GROUP, P2_INDEX, vec(2));
        if (logging()) colo_log("coop: the other player is here, as %s\n", HEROES[hero].name);
    }
    f32 c[3];
    GSmodelGetPosition(GSresGetResource(P2_GROUP, P2_INDEX), vec(3)); getv(vec(3), c);
    if (logging() && nlog % 120 == 1) colo_log("coop: online: player 2's person at %.1f,%.1f,%.1f (model %08x)\n", c[0], c[1], c[2], GSresGetResource(P2_GROUP, P2_INDEX));
    /* They walk at the other player's own amount (so the clip is theirs: idle, walk or run), toward where that game has
     * them, a little faster when behind (their place comes some frames late) and slower when on top of it; standing,
     * a short walk onto their place, then their facing. Far off (a door, a scene's move): put there. */
    const f32 dx = p[0] - c[0], dz = p[2] - c[2], dist = sqrtf(dx * dx + dz * dz);
    f32 amount = 0.0f;
    colo_netcoop_remote_speed(&amount);
    if (dist > 50.0f || fabsf(p[1] - c[1]) > 30.0f) {
        setv(vec(2), p); peopleSetPositionByIndex(P2_GROUP, P2_INDEX, vec(2));
        peopleStopTurn(P2_GROUP, P2_INDEX);
        p2_animate(0.0f);
    } else if (amount > 0.05f && dist > 0.3f) {
        const f32 lead = 2.5f * amount;   /* about where they are, the moment late their place comes */
        f32 k = 1.0f + (dist - lead) / 12.0f;
        if (k < 0.6f) k = 0.6f;
        if (k > 1.3f) k = 1.3f;
        f32 s = amount * k;
        if (s > 2.4f) s = 2.4f;
        peopleStartTurn(P2_GROUP, P2_INDEX, atan2f(dx, dz), s);
        peopleSetSpeedFromAmount(P2_GROUP, P2_INDEX, s);
        p2_animate(amount);   /* their own clip, whatever the catching up */
    } else if (dist > 1.0f) {
        f32 s = dist / 4.0f;
        if (s < 0.6f) s = 0.6f;
        if (s > 2.0f) s = 2.0f;
        peopleStartTurn(P2_GROUP, P2_INDEX, atan2f(dx, dz), s);
        peopleSetSpeedFromAmount(P2_GROUP, P2_INDEX, s);
        p2_animate(s);
    } else {
        peopleStopTurn(P2_GROUP, P2_INDEX);
        peopleSetSpeedFromAmount(P2_GROUP, P2_INDEX, 0.0f);
        p2_animate(0.0f);
        const f32 rr[3] = { 0.0f, r, 0.0f };
        setv(vec(4), rr); peopleSetRotation(P2_GROUP, P2_INDEX, vec(4));
    }
}

/* online co-op (host/netcoop.c): the hero put at `pos`, facing `rot` (a scene that left both players on one spot) */
void colo_coop_move_hero(const f32* pos, f32 rot)
{
    setv(vec(10), pos); peopleSetPositionByIndex(0, 100, vec(10));
    const f32 rr[3] = { 0.0f, rot, 0.0f };
    setv(vec(11), rr); peopleSetRotation(0, 100, vec(11));
}

/* a battle this game starts goes to the other's too (host/netcoop.c); the other's is started here as the floor's script
 * starts one: fightStartEncount in a GS thread of the floor */
extern u32 __real_fightStartEncount(u32 id);
extern u32 std082_flagGetValue(s32 flag);
extern void std079_flagSetTrue(s32 flag);
extern void std078_flagSetFalse(s32 flag);
#define FLAG_NO_FADE_IN 0xE05   /* on: fightStartEncount doesn't show the field again after its battle, the script does */
u32 __wrap_fightStartEncount(u32 id)
{
    extern s32 colo_netcoop_battle_starts(u32 id);
    extern int colo_netcoop_battle_induced(void);
    const s32 again = colo_netcoop_battle_starts(id);
    { extern void colo_save_anywhere_battle(void); colo_save_anywhere_battle(); }   /* (host/saveanywhere.c: a trainer's flag) */
    if (again >= 0) {   /* (online co-op: a battle together met again before the other game's script's changes came) */
        extern void battleSetResult(u16 id);
        battleSetResult((u16)again);
        return (u32)again;
    }
    /* A battle this game went into because the other's began (online co-op) has no script here to show the field again
     * after it. Between battles FLAG_NO_FADE_IN is on (fieldStartEncount, the scripts' battle start, turns it on as it
     * ends, and off only for a battle it's told to fade in from), and a script shows the field again itself after its
     * battle: fightStartEncount left this game's screen black, and the player walked about in the dark until the next
     * floor showed it. Here it's off for the battle, so fightStartEncount shows the field, and on again after (the save
     * as the other game has it). */
    const u32 no_fade = colo_netcoop_battle_induced() ? std082_flagGetValue(FLAG_NO_FADE_IN) : 0;
    if (no_fade) std078_flagSetFalse(FLAG_NO_FADE_IN);
    const u32 r = __real_fightStartEncount(id);
    if (no_fade) std079_flagSetTrue(FLAG_NO_FADE_IN);
    extern u32 colo_netcoop_battle_ends(u32 result);
    const u32 result = colo_netcoop_battle_ends(r);   /* the guest's: the host's result */
    extern void colo_heal_after_battle(u32 id, u32 result);
    colo_heal_after_battle(id, result);   /* (host/healafter.c) */
    return result;
}

/* whether the player's side won: in an online co-op battle, the guest's game goes by the host's result
 * (host/netcoop.c), so a battle the host won takes nobody back to a Pokemon Center */
extern u32 __real_fightFloorIsGcHeroWin(gptr floor, u16 result);
u32 __wrap_fightFloorIsGcHeroWin(gptr floor, u16 result)
{
    extern u32 colo_netcoop_follow_result(u32 result);
    return __real_fightFloorIsGcHeroWin(floor, (u16)colo_netcoop_follow_result(result));
}
void colo_netcoop_start_battle(u32 id)
{
    extern gptr GSthreadCreate(u32, gptr, u32, u32, u32, gptr);
    extern COLO_GAME_VA void GSthreadSetArgs(gptr, u32, ...);
    extern gptr floorGetCurrentContext(void);
    gptr t = GSthreadCreate(1, floorGetCurrentContext(), 0x4000, 1, 1, 0x8020DAD0u);
    if (t) GSthreadSetArgs(t, 1, id);
}

/* floorEventCtrlDoor, wrapped: sync opened/closed doors (model + collision) across online co-op */
extern s32 __real_floorEventCtrlDoor(u32 floor, u32 index, u8 mode);
s32 __wrap_floorEventCtrlDoor(u32 floor, u32 index, u8 mode)
{
    const s32 r = __real_floorEventCtrlDoor(floor, index, mode);
    if (r == 0) {
        extern void colo_netcoop_door(u32 floor, u32 index, u32 mode);
        colo_netcoop_door(floor, index, mode);
    }
    return r;
}
void colo_netcoop_apply_door(u32 floor, u32 index, int open)
{
    __real_floorEventCtrlDoor(floor, index, open ? 1 : 3);
}

/* ---- player 2's camera ----
 * The field's camera (camera.c, mode 0: _cameraFollowUpdate) stands at the hero's position plus (0, height, distance)
 * turned by its angle, and looks at the hero's position plus its view offset. Each floor's camera list (fieldCameraLoadList:
 * entries of a place and a distance, height and angle) gives those three by where the hero stands (fn_801171C8 through
 * floorUpdateFieldCamera, eased frame by frame), or one entry gives them for the whole floor. Player 2's camera is the
 * same camera at player 2: the list asked about their place, eased the same way, and the hero's view offset. */
#define CAM_STATE 0x80478C40u     /* lbl_80478C40: the camera state (CameraPadState) */
#define CAM_LIST_N 0x8047AD68u
#define CAM_LIST 0x8047AD6Cu
extern u8 floorUpdateFieldCamera(gptr position, gptr height, gptr distance, gptr angle);
static void p2_camera_tick(void)
{
    const gptr st = rd32(CAM_STATE), model = GSresGetResource(P2_GROUP, P2_INDEX);
    if (!st || !model) return;
    const u32 n = rd32(CAM_LIST_N);
    const gptr list = rd32(CAM_LIST);
    if (!n || !list) { cam2[0] = rdf32(st + 0x40); cam2[1] = rdf32(st + 0x44); cam2[2] = rdf32(st + 0x14); cam2_eased = 0; return; }
    if (n == 1) { cam2[0] = rdf32(list + 16); cam2[1] = rdf32(list + 12); cam2[2] = rdf32(list + 20); return; }
    if (!cam2_eased) { cam2[0] = rdf32(st + 0x40); cam2[1] = rdf32(st + 0x44); cam2[2] = rdf32(st + 0x14); }
    GSmodelGetPosition(model, vec(5));
    const f32 was[3] = { cam2[0], cam2[1], cam2[2] };
    setv(vec(6), was);
    if (!floorUpdateFieldCamera(vec(5), vec(6), vec(6) + 4, vec(6) + 8)) return;
    f32 now[3];
    getv(vec(6), now);
    const f32 k_new = rdf32(0x8047CFD8u), k_old = rdf32(0x8047CFD4u);   /* fn_801171C8's easing */
    for (int i = 0; i < 3; i++) cam2[i] = cam2_eased ? k_new * now[i] + k_old * was[i] : now[i];
    cam2_eased = 1;
}

/* player 2's eye and interest */
static void p2_camera(f32* eye, f32* at)
{
    const gptr st = rd32(CAM_STATE);
    f32 p[3], view[3];
    GSmodelGetPosition(GSresGetResource(P2_GROUP, P2_INDEX), vec(7)); getv(vec(7), p);
    getv(st + 0x28, view);
    const f32 h = cam2[0], d = cam2[1], r = cam2[2];
    eye[0] = p[0] + d * sinf(r); eye[1] = p[1] + h; eye[2] = p[2] + d * cosf(r);
    for (int i = 0; i < 3; i++) at[i] = p[i] + view[i];
}

/* ---- the two views ---- */

/* Split while the field's own camera follows the hero: a script that takes the camera for a scene clears its flag
 * (lbl_8047AD71, std136_fieldClearFlag_8047ad71; fn_801171C8 follows the hero only while it is set and the scene's mode
 * is 0), and that scene is shown whole, as the hero's. */
extern u32 GSscene_GetMode(void);
static int splitting(void)
{
    if (colo_netcoop_on()) return 0;   /* online co-op: each player has their own screen */
    const gptr st = rd32(CAM_STATE);
    return colo_coop_enabled() && joined && p2_person() && in_field() && hero_model() && rd8(0x8047AD71u) != 0 &&
           GSscene_GetMode() == 0 && st && rd8(st) == 0 && !rd8(st + 1);   /* following (mode 0), no scripted move */
}

/* The model bound test (fn_80191118, from GSmodelApplyAll before the frame is drawn) looks through the hero's camera
 * only: a model only player 2 sees would be left undrawn, and unanimated. While the screen is split, every model counts
 * as on screen (a field floor is small). */
static int split_on;
extern s32 __real_fn_80191118(gptr bound);
s32 __wrap_fn_80191118(gptr bound)
{
    const s32 r = __real_fn_80191118(bound);
    return r == 0 && split_on ? 1 : r;
}

/* the views' parts of the frame, player 1 left or on top, with a thin gap between them (the frame's clear colour) */
#define GAP 0.004f
static void view_rect(int view, float* r)
{
    if (stacked) { r[0] = 0.0f; r[1] = view ? 0.5f + GAP : 0.0f; r[2] = 1.0f; r[3] = 0.5f - GAP; }
    else { r[0] = view ? 0.5f + GAP / 2 : 0.0f; r[1] = 0.0f; r[2] = 0.5f - GAP / 2; r[3] = 1.0f; }
}

/* the active camera's view matrix made (when marked dirty) and handed to the HSD camera and the GS matrix stack, as the
 * frame does before drawing: the HSD camera draws with the matrix it is handed (its flag 2), not its eye and interest */
extern void _cameraLoadCameraMatrix__FP9_GScamera12GSgfxLayerID(void);
static void load_camera(void) { _cameraLoadCameraMatrix__FP9_GScamera12GSgfxLayerID(); }

/* the recorded drawing placed for player 2's view (the renderer's GXPC_SetViewFix): off while the models and particles
 * draw themselves through player 2's camera */
extern void GXPC_SetViewFix(const float* m);
static float view_fix[12];
static int colo_view_fix_on;
static void apply_fix(int on) { colo_view_fix_on = on; GXPC_SetViewFix(on ? view_fix : NULL); }

static void set_view(const float* r) { GXPC_SetSplitView(r[2] < 1.0f || r[3] < 1.0f, r[0], r[1], r[2], r[3]); }

/* A view draws without layer 0x2000, whose recorded drawing is the frame's 2D (windows, text, menus): that layer's
 * models and particles (3D drawn see-through, as Outskirt Stand's boiler shine) are drawn here instead, after layer
 * 0x1000's in each pass, through the view's camera, as gfxSetupLayerCamera would draw them. */
static int in_view;
extern void __real_GSmodelDrawAll(s32 flags, u8 slot);
void __wrap_GSmodelDrawAll(s32 flags, u8 slot)
{
    const int was = colo_view_fix_on;
    if (was) apply_fix(0);
    __real_GSmodelDrawAll(flags, slot);
    if (was) apply_fix(1);
}
extern void __real_gsParticleDraw(u32 layer, u32 pass);
void __wrap_gsParticleDraw(u32 layer, u32 pass)
{
    const int was = colo_view_fix_on;
    if (was) apply_fix(0);
    __real_gsParticleDraw(layer, pass);
    if (in_view && layer == 0x1000) {
        const gptr state = rd32(0x8047AA80u);
        const u32 layer_was = rd32(state + 4);
        wr32(state + 4, 0x2000);
        __real_GSmodelDrawAll(0x2000, (u8)pass);
        __real_gsParticleDraw(0x2000, pass);
        wr32(state + 4, layer_was);
    }
    if (was) apply_fix(1);
}
static void rd34(gptr a, f32* m) { for (int i = 0; i < 12; i++) m[i] = rdf32(a + 4 * (u32)i); }
static void inv34(const f32* m, f32* o)   /* a rigid view matrix's inverse: the turn transposed, the move undone */
{
    for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) o[r * 4 + c] = m[c * 4 + r];
    for (int r = 0; r < 3; r++) o[r * 4 + 3] = -(o[r * 4] * m[3] + o[r * 4 + 1] * m[7] + o[r * 4 + 2] * m[11]);
}
static void mul34h(const f32* a, const f32* b, f32* o)
{
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++)
            o[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + (c == 3 ? a[r * 4 + 3] : 0.0f);
}

extern void __real_GSgfxDrawScene(u32 flags, u8 setup_camera, u8 reset_queue);
void __wrap_GSgfxDrawScene(u32 flags, u8 setup_camera, u8 reset_queue)
{
    const gptr state = rd32(0x8047AA80u);   /* GSgfx state: +0xC the render target, 0 for the frame */
    const gptr camera = splitting() && state && !rd32(state + 0xC) ? GScameraGetActiveCamera() : 0;
    const gptr cobj = camera ? rd32(camera + 0x0C) : 0;
    if (state && !rd32(state + 0xC)) split_on = cobj && rd8(cobj + 0x50) == 1;
    if (!cobj || rd8(cobj + 0x50) != 1) { __real_GSgfxDrawScene(flags, setup_camera, reset_queue); return; }

    const f32 aspect = rdf32(cobj + 0x44);
    f32 eye[3], at[3], p1[3], p2[3];
    HSD_CObjGetEyePosition(cobj, vec(12)); getv(vec(12), eye);
    HSD_CObjGetInterest(cobj, vec(13)); getv(vec(13), at);
    GSmodelGetPosition(hero_model(), vec(14)); getv(vec(14), p1);
    GSmodelGetPosition(GSresGetResource(P2_GROUP, P2_INDEX), vec(15)); getv(vec(15), p2);

    float r[4];
    {
        extern void GXPC_SetSplitFrameHeight(float h);
        GXPC_SetSplitFrameHeight(480.0f);
        float v[4];
        view_rect(0, v);
        HSD_CObjSetAspect(cobj, aspect * v[2] / v[3]);   /* each view's camera as wide as its part */
    }
    load_camera();
    /* each view: every layer's models and particles through its camera (gfxSetupLayerCamera, __wrap_gsParticleDraw)
     * and the 3D the frame recorded in layer 0x10; then layer 0x2000's recorded drawing, the 2D, across the frame */
    in_view = 1;
    view_rect(0, r);
    set_view(r);
    __real_GSgfxDrawScene(flags & ~0x2001u, setup_camera, 0);

    /* player 2's camera (p2_camera). The GS camera keeps its eye and interest and makes its view matrix from them when
     * marked dirty, handing it to the HSD camera (load_camera); both are put back as they were after */
    u8 saved[0x128];
    memcpy(saved, G(camera), sizeof saved);
    f32 e2[3], a2[3];
    p2_camera(e2, a2);
    setv(vec(12), e2); HSD_CObjSetEyePosition(cobj, vec(12));
    setv(vec(13), a2); HSD_CObjSetInterest(cobj, vec(13));
    setv(camera + 0x70, e2); setv(camera + 0x100, a2);
    wr8(camera + 2, 1);
    load_camera();
    {   /* C = player 2's view times the inverse of the hero's: the recorded 3D's matrices for player 2 */
        f32 v1[12], v2[12], i1[12];
        for (int i = 0; i < 12; i++) { u32 w; memcpy(&w, saved + 0x94 + 4 * i, 4); w = __builtin_bswap32(w); memcpy(&v1[i], &w, 4); }
        rd34(camera + 0x94, v2);
        inv34(v1, i1);
        mul34h(v2, i1, view_fix);
    }
    view_rect(1, r);
    set_view(r);
    apply_fix(1);
    __real_GSgfxDrawScene(flags & ~0x2001u, setup_camera, 0);
    apply_fix(0);
    in_view = 0;

    memcpy(G(camera), saved, sizeof saved);
    setv(vec(12), eye); HSD_CObjSetEyePosition(cobj, vec(12));
    setv(vec(13), at); HSD_CObjSetInterest(cobj, vec(13));
    HSD_CObjSetAspect(cobj, aspect);
    load_camera();
    static const float whole[4] = { 0, 0, 1, 1 };
    set_view(whole);
    __real_GSgfxDrawScene(flags & 0x2001u, 0, reset_queue);   /* layer 0x2000's recorded drawing (no camera: no models) */
    GXPC_SetSplitView(0, 0, 0, 1, 1);
    static int n;
    if (logging() && n++ < 3) colo_log("coop: split frame flags %x, aspect %.3f, p1 %.1f,%.1f p2 %.1f,%.1f\n", flags, aspect, p1[0], p1[2], p2[0], p2[2]);
}
