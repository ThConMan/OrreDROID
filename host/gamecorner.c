/* The Game Corner, in Colosseum and XD alike: the slot machines in Realgam Tower that never did anything, the
 * capsule machines at the casino counter and in Phenac City's and Agate Village's POKé MARTs, and the Realgam Tower counter that sells COINS
 * and trades them for POKé COUPONS and prizes.
 *
 * Everything follows the Game Corners of the Game Boy Advance games, which share Colosseum's and XD's generation:
 * - The slots are FireRed and LeafGreen's (pret/pokefirered src/slot_machine.c), ported rule for rule: three reels of
 *   21 icons each (7, Miror B., PIKACHU, PSYDUCK, cherries, MAGNEMITE, SHELLDER) that turn one icon in three frames; a bet of
 *   1 coin plays the middle line, 2 the top and bottom lines too, 3 the two diagonals too (Down bets one, R bets all
 *   three, as on the GBA, and the third coin starts the reels); A starts the reels and stops each in turn. Each
 *   sitting has one of the six odds tables, and at the lever the machine picks what it is "trying" for (the bias):
 *   when a reel stops it may slip up to 4 icons to land that line or keep a line from winning, as the GBA's reels
 *   do. Payouts: a cherry on the left reel 2, two cherries 6, three MAGNEMITE or SHELLDER 8, three PIKACHU or PSYDUCK
 *   15, three Miror B. symbols 100, three 7 300, for each lit line; coins are counted out one by one (START pays them at once). The
 *   odds table is drawn when the player sits down, so no machine is luckier than another (as Bulbapedia has it).
 * - The counter clerk sells COINS (50 for 1,000, 100 for 2,000, 500 for 10,000; a COIN CASE holds 9,999) and gives
 *   the original prizes, 15 kinds of BALLS and all active TMs. A random TM costs 100 COINS here or P$3,000 at a Mart.
 *   All TMs go in the Bag, including the new numbers from TM51 onwards.
 *   XD's clerk offers Battle Bingo in the same menu and runs her normal script when selected.
 *
 * Where the machines are: each room's model draws them as instances of one joint (HSD's JOBJ_INSTANCE). Their places
 * and turns below are read from those joints and checked in the game: Realgam Tower's casino floor (D4_tower_1F_2) has
 * 27 slot machines in Colosseum and 17 in XD (no middle island), and Phenac's (M1_shop_1F) and Agate's (M3_shop_1F)
 * POKé MARTs have three capsule machines each, the same rooms in both games. Facing a machine up close and pressing A
 * plays it; a prompt shows when the player faces one. The tabletop machine takes priority over the clerk at the right end of the counter.
 *
 * The coins are in the save: Colosseum's save body at 0x1DF20 (in the part no section owns, before the PC boxes'
 * stamp; cleared for a new save in host/randomizer.c's savedataCreate wrap), XD's reserve 1 at +0x390 (after the
 * expanded TM case; XD clears it for a new save, and series-xd/70 carries reserve 1's
 * room to and from the card, colo_gamecorner_xd_pack/_unpack). So they go wherever the save goes, and a save made
 * without them plays as the original game.
 *
 * The screens are the port's own (host/panelkit.h over the game, as the Settings and Quit screens), held from PADRead
 * while the field waits (heroMoveInitEvent), as host/quitmenu.c's are. Off online, in replays and for a co-op guest.
 * COLO_GAME_CORNER=0 leaves it all out.
 *
 * Test aids: COLO_GAMECORNER_TEST_FLOOR=hex warps there once the player can walk; COLO_GAMECORNER_TEST=frames:kind:n
 * (kind slots, capsule or counter) puts the player in front of machine n after that many field frames, then
 * COLO_GAMECORNER_TEST_KEYS=frame:buttons,... presses buttons (hex) that many frames after; start-end:x:y walks with the stick.
 * COLO_GAMECORNER_TEST_COINS
 * and _MONEY set the coins and money then; COLO_GAMECORNER_SEED fixes the random numbers; COLO_GAMECORNER_LOG=1 logs
 * the reels, payouts and trades; COLO_GAMECORNER_DUMP_UI=dir writes the screens as .ppm. */
#include "colo.h"
#include "panelkit.h"
#include "gametex.h"
#include "settings.h"
#include "quitmenu.h"
#include "arrival.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern u32 VIGetRetraceCount(void);
extern int colo_clock_tenths(void);   /* os.c: the retrace clock's speed, tenths (fast-forward's 40 at 4x) */
extern void GXPC_GamePanel(const u8* rgba, int width, int height, u32 dim);
extern void GXPC_GamePanelSize(int* w, int* h);
extern void GXPC_GamePanelTop(int y);
extern void GXPC_GamePanelLeft(int x);
extern int colo_online_enabled(void);
extern int colo_replay_on(void);
extern int colo_netcoop_guest(void);
extern void heroMoveGetHeroPos(gptr out);
extern void heroMoveGetHeroRot(gptr out);
extern void heroMoveInitEvent(void);
extern void heroMoveTermEvent(void);
extern gptr savedataGetStatus(u32 index, u32 type);
extern u32 heroGetStatus(gptr hero, u32 field, u32 index);
extern void heroDecPokedoru(gptr hero, u32 amount);
extern void heroAddPokecoupon(gptr hero, s32 amount);
extern s32 heroItemCheckAddItemDataId(gptr hero, u32 item);
extern s32 heroItemAddItemDataId(gptr hero, u32 item, u32 count, s32 slot);
extern gptr itemDataBiosGetPtr(u32 item);
extern u32 itemDataBiosGetName(gptr data);
extern u32 itemDataBiosGetWazaMachineNo(gptr data);
extern u32 itemDataBiosGetWazaIDByWazaMachineNo(u32 machine);
extern gptr wazaDataBiosGetPtr(u32 move);
extern u32 wazaDataBiosGetName(gptr move);
extern gptr GSmsgGetGSchar(u32 key);

#if COLO_XD
extern s32 GSfloorGetCurrent(void);
extern u32 GSinputButtonsPressed(u32 pad);
extern u32 GSinputButtonsChanged(u32 pad);
extern void GSthreadSwitch(void);
extern gptr peopleTalkCheck(u32 group, u32 id, f32 angle, f32 dist);
extern void GSsndPlayNow(u16 sound);
extern int colo_xd_free_to_walk(void);
#define yield_thread GSthreadSwitch
#define SPECIES_TABLE 0x804EA638u
#define SPECIES_COUNT 0x804EA634u
enum { SPECIES_SIZE = 0x124, SP_NATIONAL = 0x12, SP_FACE = 0x114 };
#define RESERVE1 0x11u              /* savedataGetStatus's reserve 1 (body 0x1F940, 0x400 bytes) */
#else
extern u32 std092_getCurrentRoomID(void);
extern void _threadSwitch(void);
extern gptr peopleFindTalkTarget(u32 group, u32 id, f32 angle, f32 dist);
extern void soundStartSE(u32 id);
#define yield_thread _threadSwitch
#define SPECIES_TABLE 0x80478F94u
#define SPECIES_COUNT 0x80478F90u
enum { SPECIES_SIZE = 0x11C, SP_NATIONAL = 0x12, SP_FACE = 0x10C };
#define CURRENT_SAVE 0x8047ADB8u    /* the save in use */
#endif

#define MAX_MONEY 9999999u
#define MAX_COUPONS 9999999u

#include "gamecorner_input.h"

/* ---- settings and logging ---- */

static int enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_GAME_CORNER"); on = !(e && !strcmp(e, "0")); }
    return on;
}

static int log_on(void)
{
    static int on = -1;
    if (on < 0) on = getenv("COLO_GAMECORNER_LOG") != NULL;
    return on;
}

static u32 rng_state;
static u16 rnd16(void)
{
    if (!rng_state) {
        const char* s = getenv("COLO_GAMECORNER_SEED");
        rng_state = s && *s ? (u32)strtoul(s, NULL, 0) : (u32)time(NULL) ^ (VIGetRetraceCount() * 0x9E3779B1u);
        if (!rng_state) rng_state = 0x1234567u;
    }
    rng_state ^= rng_state << 13; rng_state ^= rng_state >> 17; rng_state ^= rng_state << 5;
    return (u16)(rng_state >> 16);
}

/* 0 the cursor moves, 1 chosen, 2 back */
static void sound(int which)
{
#if COLO_XD
    static const u16 ids[3] = {0x10, 0x11, 0x12};
    GSsndPlayNow(ids[which]);
#else
    static const u32 ids[3] = {0x23, 0x24, 0x25};
    soundStartSE(ids[which]);
#endif
}

/* ---- the coins, in the save ---- */

static gptr coins_at(void);
#include "gamecorner_save.h"

static gptr coins_at(void)
{
#if COLO_XD
    const gptr r = savedataGetStatus(0, RESERVE1);
    return r ? r + COINS_AT : 0;
#else
    const gptr s = rd32(CURRENT_SAVE);
    return s ? s + COINS_AT : 0;
#endif
}

static gptr hero_ptr(void) { return savedataGetStatus(0, 2); }
static u32 get_money(void) { const gptr h = hero_ptr(); return h ? heroGetStatus(h, 0xC, 0) : 0; }
static u32 get_coupons(void) { const gptr h = hero_ptr(); return h ? heroGetStatus(h, 0xD, 0) : 0; }

/* ---- where the machines are ---- */

enum { K_NONE = 0, K_SLOTS, K_CAPSULE, K_COUNTER };
typedef struct { f32 x, z, rot; } Spot;   /* a machine's place and turn: it faces (sin rot, cos rot) */

/* Realgam Tower's casino floor (D4_tower_1F_2): the 17 slot machines both games have, then Colosseum's middle island */
static const Spot SLOT_SPOTS[] = {
    {-136.7f, -18.9f, 0.648f}, {-134.8f, -29.5f, 0.570f}, {-132.1f, -40.0f, 0.491f}, {-128.5f, -50.2f, 0.413f},
    {-124.2f, -60.2f, 0.334f}, {-119.1f, -69.7f, 0.256f}, {-113.2f, -78.9f, 0.177f}, {-106.7f, -87.5f, 0.099f},
    {-99.5f, -95.6f, 0.020f},  {-91.7f, -103.1f, -0.059f},
    {-44.0f, -7.8f, 3.752f},   {-41.1f, -17.5f, 3.526f},  {-36.2f, -26.3f, 3.299f},  {-29.3f, -33.7f, 3.072f},
    {-27.0f, -76.0f, -2.356f}, {-27.0f, -66.0f, -2.356f}, {-27.0f, -56.0f, -2.356f},
    /* Colosseum only: two rows back to back in the middle */
    {-89.7f, -34.1f, 3.564f},  {-85.3f, -44.0f, 3.451f},  {-79.8f, -53.4f, 3.337f},  {-73.2f, -62.1f, 3.224f},
    {-65.7f, -70.0f, 3.110f},  {-83.2f, -31.6f, 0.423f},  {-79.1f, -40.8f, 0.309f},  {-74.0f, -49.5f, 0.196f},
    {-67.9f, -57.6f, 0.082f},  {-60.9f, -64.9f, -0.031f},
};
#if COLO_XD
#define SLOT_COUNT 17
#else
#define SLOT_COUNT 27
#endif


/* the capsule machines, three in each POKé MART: Phenac's along its east wall facing west, Agate's against its north
 * wall facing south */
static const Spot PHENAC_CAPSULES[] = { {44.5f, -19.7f, -1.5708f}, {44.5f, -12.7f, -1.5708f}, {44.5f, -5.7f, -1.5708f} };
static const Spot AGATE_CAPSULES[] = { {-43.5f, -41.0f, 0.0f}, {-36.5f, -41.0f, 0.0f}, {-29.5f, -41.0f, 0.0f} };

/* the Realgam Tower counter: its clerk behind the counter (the floor's character, as both games place her) */
static const Spot COUNTER_SPOTS[] = { {-44.7f, -105.6f, 0.0f} };

typedef struct { u32 floor; u8 kind; u8 count; const Spot* spots; f32 near, far, side; } Room;
#include "gamecorner_model.h"

static const Room ROOMS[] = {
    { CASINO_FLOOR, K_SLOTS, SLOT_COUNT, SLOT_SPOTS, 3.0f, 20.0f, 5.5f },
    { CASINO_FLOOR, K_COUNTER, 1, COUNTER_SPOTS, 0.0f, 40.0f, 30.0f },
    { CASINO_FLOOR, K_CAPSULE, 1, CASINO_CAPSULE, 7.0f, 20.0f, 6.0f },
#if COLO_XD
    { 0x67, K_CAPSULE, 3, PHENAC_CAPSULES, 2.0f, 18.0f, 4.0f },
    { 0x86, K_CAPSULE, 3, AGATE_CAPSULES, 2.0f, 18.0f, 4.0f },
#else
    { 0x09, K_CAPSULE, 3, PHENAC_CAPSULES, 2.0f, 18.0f, 4.0f },
    { 0x2B, K_CAPSULE, 3, AGATE_CAPSULES, 2.0f, 18.0f, 4.0f },
#endif
};

static u32 current_floor(void)
{
#if COLO_XD
    return (u32)GSfloorGetCurrent();
#else
    return std092_getCurrentRoomID();
#endif
}

static gptr probe_buf;

/* the machine the player faces up close (its kind; *which its number), K_NONE for none */
static int facing_machine(u32 floor, int* which)
{
    if (!probe_buf) probe_buf = colo_low_alloc(0x40);
    if (!probe_buf) return K_NONE;
    heroMoveGetHeroPos(probe_buf);
    const f32 px = rdf32(probe_buf), pz = rdf32(probe_buf + 8);
    heroMoveGetHeroRot(probe_buf);
    const f32 ry = rdf32(probe_buf + 4), fx = sinf(ry), fz = cosf(ry);
#if COLO_XD
    const int npc = peopleTalkCheck(0, 0x64, 0.3f, 40.0f) != 0;
#else
    const int npc = peopleFindTalkTarget(0, 100, 1.2f, 40.0f) != 0;
#endif
    int best = K_NONE;
    f32 best_d = 1e9f;
    for (size_t r = 0; r < sizeof ROOMS / sizeof *ROOMS; r++) {
        const Room* room = &ROOMS[r];
        if (room->floor != floor) continue;
        /* XD's only talkable NPC here is the Battle Bingo attendant.
         * Follow her actual talk range along the angled desk. */
        if (COLO_XD && room->kind == K_COUNTER) {
            if (npc) { *which = 0; return K_COUNTER; }
            continue;
        }
        const int counter_machine = room->spots == CASINO_CAPSULE;
        if (counter_machine && !casino_installed) continue;
        /* The clerk is behind the tabletop machine, inside the talk cone.
         * Only override her at the machine end, facing across the counter. */
        if (counter_machine && (fz > -0.80f || fx < -0.32f)) continue;
        if (npc && !counter_machine && room->kind != K_COUNTER) continue;
        for (int i = 0; i < room->count; i++) {
            const Spot* s = &room->spots[i];
            const f32 dx = px - s->x, dz = pz - s->z, d = sqrtf(dx * dx + dz * dz);
            if (d < 0.01f) continue;
            if (room->kind == K_COUNTER) {
                /* across the counter from the clerk, facing her */
                if (d > room->far || (fx * -dx + fz * -dz) / d < 0.6f) continue;
            } else {
                /* in front of the machine (along its facing), not off to its side, and turned towards it */
                const f32 mx = sinf(s->rot), mz = cosf(s->rot);
                const f32 along = dx * mx + dz * mz, side = fabsf(dx * mz - dz * mx);
                if (along < room->near || along > room->far || side > room->side) continue;
                if ((fx * -dx + fz * -dz) / d < 0.55f) continue;
            }
            if (d < best_d) { best_d = d; best = room->kind; *which = i; }
        }
    }
    return best;
}

/* ---- the slots: FireRed's, rule for rule ---- */

#define NUM_REELS 3
#define REEL_LENGTH 21
#define NUM_MATCH_LINES 5
enum { ICON_7, ICON_MIROR, ICON_PIKACHU, ICON_PSYDUCK, ICON_CHERRIES, ICON_MAGNEMITE, ICON_SHELLDER, ICON_COUNT };
enum { PAYOUT_NONE, PAYOUT_CHERRIES2, PAYOUT_CHERRIES3, PAYOUT_MAGSHELL, PAYOUT_PIKAPSY, PAYOUT_MIROR, PAYOUT_7, NUM_PAYOUT_TYPES };
enum { ROWATTR_COL1POS, ROWATTR_COL2POS, ROWATTR_COL3POS, ROWATTR_MINBET };

static const u8 sSecondReelBiasCheckIndices[][2] = {
    {0x00, 0x03}, {0x00, 0x06}, {0x03, 0x06}, {0x01, 0x04}, {0x01, 0x07}, {0x04, 0x07}, {0x02, 0x05}, {0x02, 0x08},
    {0x05, 0x08}, {0x00, 0x04}, {0x00, 0x08}, {0x04, 0x08}, {0x02, 0x04}, {0x02, 0x06}, {0x04, 0x06},
};
static const u8 sThirdReelBiasCheckIndices[NUM_MATCH_LINES][3] = {
    {0x00, 0x03, 0x06}, {0x01, 0x04, 0x07}, {0x02, 0x05, 0x08}, {0x00, 0x04, 0x08}, {0x02, 0x04, 0x06},
};
/* the lines: tl-br, top, middle, bottom, bl-tr, with the bet each needs */
static const u8 sRowAttributes[NUM_MATCH_LINES][4] = {
    {0x00, 0x04, 0x08, 0x03}, {0x00, 0x03, 0x06, 0x02}, {0x01, 0x04, 0x07, 0x01}, {0x02, 0x05, 0x08, 0x02}, {0x02, 0x04, 0x06, 0x03},
};
static const u16 sReelBiasChances[][NUM_PAYOUT_TYPES] = {
    {0x1fa1, 0x2eab, 0x3630, 0x39f3, 0x3bd4, 0x3bfc, 0x0049},
    {0x1f97, 0x2ea2, 0x3627, 0x39e9, 0x3bca, 0x3bf8, 0x0049},
    {0x1f91, 0x2e9b, 0x3620, 0x39e3, 0x3bc4, 0x3bf4, 0x0049},
    {0x1f87, 0x2e92, 0x3617, 0x39d9, 0x3bba, 0x3bef, 0x0050},
    {0x1f7f, 0x2e89, 0x360e, 0x39d1, 0x3bb2, 0x3bea, 0x0050},
    {0x1fc9, 0x2efc, 0x3696, 0x3a63, 0x3c49, 0x3c8b, 0x0073},
};
static const u8 sReelIcons[NUM_REELS][REEL_LENGTH] = {
    {ICON_7, ICON_PSYDUCK, ICON_CHERRIES, ICON_MIROR, ICON_PIKACHU, ICON_SHELLDER, ICON_PIKACHU, ICON_MAGNEMITE, ICON_7,
     ICON_SHELLDER, ICON_PSYDUCK, ICON_MIROR, ICON_CHERRIES, ICON_PIKACHU, ICON_SHELLDER, ICON_7, ICON_MAGNEMITE,
     ICON_PIKACHU, ICON_MIROR, ICON_SHELLDER, ICON_PIKACHU},
    {ICON_7, ICON_MAGNEMITE, ICON_CHERRIES, ICON_PSYDUCK, ICON_MIROR, ICON_MAGNEMITE, ICON_CHERRIES, ICON_PSYDUCK,
     ICON_PIKACHU, ICON_MAGNEMITE, ICON_CHERRIES, ICON_PSYDUCK, ICON_7, ICON_MAGNEMITE, ICON_CHERRIES, ICON_MIROR,
     ICON_PSYDUCK, ICON_SHELLDER, ICON_MAGNEMITE, ICON_PSYDUCK, ICON_CHERRIES},
    {ICON_7, ICON_PSYDUCK, ICON_SHELLDER, ICON_MAGNEMITE, ICON_PIKACHU, ICON_PSYDUCK, ICON_SHELLDER, ICON_MAGNEMITE,
     ICON_PIKACHU, ICON_PSYDUCK, ICON_MAGNEMITE, ICON_SHELLDER, ICON_PIKACHU, ICON_PSYDUCK, ICON_MAGNEMITE,
     ICON_SHELLDER, ICON_PIKACHU, ICON_PSYDUCK, ICON_MAGNEMITE, ICON_SHELLDER, ICON_MIROR},
};
static const u16 sPayoutTable[NUM_PAYOUT_TYPES] = {0, 2, 6, 8, 15, 100, 300};

typedef struct {
    u16 machineIdx, currentReel, machineBias, slotRewardClass, biasCooldown, bet;
    int reelIsSpinning[NUM_REELS];
    s16 reelPositions[NUM_REELS], reelSubpixel[NUM_REELS], destReelPos[NUM_REELS], reelStopOrder[NUM_REELS];
    u32 reel2BiasInPlay;
    int winFlags[NUM_MATCH_LINES];
    u16 payout;
} SlotState;
static SlotState S;

static int TestReelIconAttribute(int attr, int icon)
{
    switch (attr) {
    case PAYOUT_NONE: return (icon ^ 4) ? 1 : 0;
    case PAYOUT_CHERRIES2: case PAYOUT_CHERRIES3: return icon == ICON_CHERRIES;
    case PAYOUT_MAGSHELL: return icon == ICON_MAGNEMITE || icon == ICON_SHELLDER;
    case PAYOUT_PIKAPSY: return icon == ICON_PIKACHU || icon == ICON_PSYDUCK;
    case PAYOUT_MIROR: return icon == ICON_MIROR;
    case PAYOUT_7: return icon == ICON_7;
    default: return 0;
    }
}

static int ReelIconToPayoutRank(int icon)
{
    switch (icon) {
    default: case ICON_CHERRIES: return PAYOUT_CHERRIES2;
    case ICON_MAGNEMITE: case ICON_SHELLDER: return PAYOUT_MAGSHELL;
    case ICON_PIKACHU: case ICON_PSYDUCK: return PAYOUT_PIKAPSY;
    case ICON_MIROR: return PAYOUT_MIROR;
    case ICON_7: return PAYOUT_7;
    }
}

static void InitSlotMachineState(u16 machine)
{
    memset(&S, 0, sizeof S);
    S.machineIdx = machine < 6 ? machine : 0;
    for (int i = 0; i < NUM_REELS; i++) {
        /* (the GBA starts each reel at 0; a turn of its own here, so the machines don't all show 7s) */
        S.reelPositions[i] = (s16)(rnd16() % REEL_LENGTH);
        S.destReelPos[i] = REEL_LENGTH;
    }
}

static void Task_SpinReels(void)
{
    for (int i = 0; i < NUM_REELS; i++) {
        if (S.reelIsSpinning[i] || S.reelSubpixel[i] != 0) {
            if (S.reelSubpixel[i] != 0 || S.reelPositions[i] != S.destReelPos[i]) {
                S.reelSubpixel[i]++;
                if (S.reelSubpixel[i] > 2) {
                    S.reelSubpixel[i] = 0;
                    S.reelPositions[i]--;
                    if (S.reelPositions[i] < 0) S.reelPositions[i] = REEL_LENGTH - 1;
                }
                if (S.reelPositions[i] != S.destReelPos[i]) continue;
            }
            S.destReelPos[i] = REEL_LENGTH;
            S.reelIsSpinning[i] = 0;
        }
    }
}

static s16 GetNextReelPosition(int reel)
{
    s16 position = S.reelPositions[reel];
    if (S.reelSubpixel[reel] != 0) { position--; if (position < 0) position = REEL_LENGTH - 1; }
    return position;
}

static void StopReel1(int whichReel)
{
    s32 i, j, numPosToSample = 0;
    s16 destPos;
    u8 posToSample[5];
    const s16 nextPos = GetNextReelPosition(whichReel);
    if (S.machineBias == 0 && whichReel == 0) {
        for (i = 0; i < 5; i++) {
            for (j = 0, destPos = nextPos - i + 1; j < 3; j++, destPos++) {
                if (destPos >= REEL_LENGTH) destPos = 0;
                if (TestReelIconAttribute(1, sReelIcons[whichReel][destPos])) break;
            }
            if (j == 3) posToSample[numPosToSample++] = (u8)i;
        }
    } else if (S.machineBias != 1 || whichReel == 0) {
        for (i = 0, destPos = nextPos + 1; i < 3; i++, destPos++) {
            if (destPos >= REEL_LENGTH) destPos = 0;
            if (TestReelIconAttribute(S.machineBias, sReelIcons[whichReel][destPos])) { posToSample[0] = 0; numPosToSample = 1; break; }
        }
        for (i = 0, destPos = nextPos; i < 4; i++, destPos--) {
            if (destPos < 0) destPos = REEL_LENGTH - 1;
            if (TestReelIconAttribute(S.machineBias, sReelIcons[whichReel][destPos])) posToSample[numPosToSample++] = (u8)(i + 1);
        }
    }
    destPos = numPosToSample == 0 ? (s16)(rnd16() % 5) : posToSample[rnd16() % numPosToSample];
    destPos = nextPos - destPos;
    if (destPos < 0) destPos += REEL_LENGTH;
    S.reelStopOrder[0] = (s16)whichReel;
    S.destReelPos[whichReel] = destPos;
}

static int TwoReelBiasCheck(s32 reel0id, s32 reel0pos, s32 reel1id, s32 reel1pos, s32 icon)
{
    s32 i;
    u8 icons[9];
    for (i = 0; i < 9; i++) icons[i] = 7;
    for (i = 0; i < 3; i++) {
        icons[3 * reel0id + i] = sReelIcons[reel0id][reel0pos];
        icons[3 * reel1id + i] = sReelIcons[reel1id][reel1pos];
        if (++reel0pos >= REEL_LENGTH) reel0pos = 0;
        if (++reel1pos >= REEL_LENGTH) reel1pos = 0;
    }
    switch (icon) {
    case 0:
        for (i = 0; i < 3; i++) if (TestReelIconAttribute(1, icons[i])) return 0;
        for (i = 0; i < 15; i++) if (icons[sSecondReelBiasCheckIndices[i][0]] == icons[sSecondReelBiasCheckIndices[i][1]]) return 1;
        return 0;
    case 1:
        if (reel0id == 0 || reel1id == 0) {
            if (reel0id == 1 || reel1id == 1)
                for (i = 0; i < 15; i += 3) if (icons[sSecondReelBiasCheckIndices[i][0]] == icons[sSecondReelBiasCheckIndices[i][1]]) return 0;
            for (i = 0; i < 3; i++) if (TestReelIconAttribute(icon, icons[i])) return 1;
            return 0;
        }
        return 1;
    case 2:
        if (reel0id == 2 || reel1id == 2) {
            for (i = 0; i < 9; i++) if (TestReelIconAttribute(icon, icons[i])) return 1;
            return 0;
        }
    }
    for (i = 0; i < 15; i++)
        if (icons[sSecondReelBiasCheckIndices[i][0]] == icons[sSecondReelBiasCheckIndices[i][1]] && TestReelIconAttribute(icon, icons[sSecondReelBiasCheckIndices[i][0]]))
            return 1;
    return 0;
}

static void StopReel2(int whichReel)
{
    s16 pos;
    s32 i, numPossiblePositions = 0;
    u8 possiblePositions[5];
    const s16 firstStoppedReelId = S.reelStopOrder[0];
    s16 firstStoppedReelPos = S.reelPositions[firstStoppedReelId] + 1;
    if (firstStoppedReelPos >= REEL_LENGTH) firstStoppedReelPos = 0;
    const s16 nextPos = GetNextReelPosition(whichReel);
    pos = nextPos + 1;
    if (pos >= REEL_LENGTH) pos = 0;
    for (i = 0; i < 5; i++) {
        if (TwoReelBiasCheck(firstStoppedReelId, firstStoppedReelPos, whichReel, pos, S.machineBias)) possiblePositions[numPossiblePositions++] = (u8)i;
        if (--pos < 0) pos = REEL_LENGTH - 1;
    }
    if (numPossiblePositions == 0) {
        S.reel2BiasInPlay = 0;
        pos = (S.machineBias == PAYOUT_MIROR || S.machineBias == PAYOUT_7) ? 4 : 0;
    } else {
        S.reel2BiasInPlay = 1;
        pos = possiblePositions[0];
    }
    pos = nextPos - pos;
    if (pos < 0) pos += REEL_LENGTH;
    S.reelStopOrder[1] = (s16)whichReel;
    S.destReelPos[whichReel] = pos;
}

static int OneReelBiasCheck(s32 reelId, s32 reelPos, s32 biasIcon)
{
    u8 icons[9];
    s32 i;
    s32 firstStoppedPos = S.reelPositions[S.reelStopOrder[0]] + 1, secondStoppedPos = S.reelPositions[S.reelStopOrder[1]] + 1;
    reelPos++;
    if (firstStoppedPos >= REEL_LENGTH) firstStoppedPos = 0;
    if (secondStoppedPos >= REEL_LENGTH) secondStoppedPos = 0;
    if (reelPos >= REEL_LENGTH) reelPos = 0;
    for (i = 0; i < 3; i++) {
        icons[S.reelStopOrder[0] * 3 + i] = sReelIcons[S.reelStopOrder[0]][firstStoppedPos];
        icons[S.reelStopOrder[1] * 3 + i] = sReelIcons[S.reelStopOrder[1]][secondStoppedPos];
        icons[reelId * 3 + i] = sReelIcons[reelId][reelPos];
        if (++firstStoppedPos >= REEL_LENGTH) firstStoppedPos = 0;
        if (++secondStoppedPos >= REEL_LENGTH) secondStoppedPos = 0;
        if (++reelPos >= REEL_LENGTH) reelPos = 0;
    }
    switch (biasIcon) {
    case PAYOUT_NONE:
        for (i = 0; i < 3; i++) if (TestReelIconAttribute(1, icons[i])) return 0;
        for (i = 0; i < NUM_MATCH_LINES; i++)
            if (icons[sThirdReelBiasCheckIndices[i][0]] == icons[sThirdReelBiasCheckIndices[i][1]] && icons[sThirdReelBiasCheckIndices[i][0]] == icons[sThirdReelBiasCheckIndices[i][2]])
                return 0;
        return 1;
    case PAYOUT_CHERRIES2:
        for (i = 0; i < NUM_MATCH_LINES; i++)
            if (icons[sThirdReelBiasCheckIndices[i][0]] == icons[sThirdReelBiasCheckIndices[i][1]] && TestReelIconAttribute(biasIcon, icons[sThirdReelBiasCheckIndices[i][0]]))
                return 0;
        for (i = 0; i < 3; i++) if (TestReelIconAttribute(biasIcon, icons[i])) return 1;
        return 0;
    case PAYOUT_CHERRIES3:
        for (i = 0; i < NUM_MATCH_LINES; i++)
            if (icons[sThirdReelBiasCheckIndices[i][0]] == icons[sThirdReelBiasCheckIndices[i][1]] && TestReelIconAttribute(biasIcon, icons[sThirdReelBiasCheckIndices[i][0]]))
                return 1;
        return 0;
    }
    for (i = 0; i < NUM_MATCH_LINES; i++)
        if (icons[sThirdReelBiasCheckIndices[i][0]] == icons[sThirdReelBiasCheckIndices[i][1]] && icons[sThirdReelBiasCheckIndices[i][0]] == icons[sThirdReelBiasCheckIndices[i][2]]
            && TestReelIconAttribute(biasIcon, icons[sThirdReelBiasCheckIndices[i][0]]))
            return 1;
    return 0;
}

static void StopReel3(int whichReel)
{
    s32 i, numPossiblePositions = 0, pos;
    u8 possiblePositions[5];
    const s32 nextPos = GetNextReelPosition(whichReel);
    s32 testPos = nextPos;
    for (i = 0; i < 5; i++) {
        if (OneReelBiasCheck(whichReel, testPos, S.machineBias)) possiblePositions[numPossiblePositions++] = (u8)i;
        if (--testPos < 0) testPos = 20;
    }
    if (numPossiblePositions == 0) pos = (S.machineBias == PAYOUT_MIROR || S.machineBias == PAYOUT_7) ? 4 : 0;
    else pos = possiblePositions[0];
    pos = nextPos - pos;
    if (pos < 0) pos += REEL_LENGTH;
    S.destReelPos[whichReel] = (s16)pos;
}

static void StopCurrentReel(int reel)
{
    switch (reel) {
    case 0: StopReel1(reel); break;
    case 1: StopReel2(reel); break;
    case 2: StopReel3(reel); break;
    }
}

static void CalcSlotBias(void)
{
    const u16 rval = rnd16() / 4;
    s32 i;
    const u16* biasChances = sReelBiasChances[S.machineIdx];
    for (i = 0; i < NUM_PAYOUT_TYPES - 1; i++) if (rval < biasChances[i]) break;
    if (S.machineBias < PAYOUT_MIROR) {
        if (S.biasCooldown == 0) {
            if ((rnd16() & 0x3FFF) < biasChances[PAYOUT_7]) S.biasCooldown = (rnd16() & 1) ? 5 : 60;
        }
        if (S.biasCooldown != 0) {
            if (i == 0 && (rnd16() & 0x3FFF) < (int)(0.7 * 0x3FFF)) S.biasCooldown = (rnd16() & 1) ? 5 : 60;
            S.biasCooldown--;
        }
        S.machineBias = (u16)i;
    }
}

static int visible_icon(int reel, int row)
{
    int p = S.reelPositions[reel] + 1 + row;
    while (p >= REEL_LENGTH) p -= REEL_LENGTH;
    return sReelIcons[reel][p];
}

static u16 CalcPayout(void)
{
    u8 v[9];
    s32 bestMatch = 0;
    for (int i = 0; i < NUM_MATCH_LINES; i++) S.winFlags[i] = 0;
    for (int i = 0; i < 3; i++) for (int r = 0; r < NUM_REELS; r++) v[r * 3 + i] = (u8)visible_icon(r, i);
    S.payout = 0;
    for (int i = 0; i < NUM_MATCH_LINES; i++) {
        if (S.bet < sRowAttributes[i][ROWATTR_MINBET]) continue;
        int curMatch;
        const u8 a = v[sRowAttributes[i][ROWATTR_COL1POS]], b = v[sRowAttributes[i][ROWATTR_COL2POS]], c = v[sRowAttributes[i][ROWATTR_COL3POS]];
        if (TestReelIconAttribute(1, a)) curMatch = TestReelIconAttribute(2, b) ? 2 : 1;
        else if (a == b && a == c) curMatch = ReelIconToPayoutRank(a);
        else curMatch = 0;
        if (curMatch != 0) { S.winFlags[i] = 1; S.payout += sPayoutTable[curMatch]; }
        if (curMatch > bestMatch) bestMatch = curMatch;
    }
    return (u16)bestMatch;
}

#include "gamecorner_prizes.h"

/* ---- text ---- */

/* the game's text (16-bit, big-endian) as UTF-8 */
static void text_from_game(char* out, size_t size, gptr text)
{
    size_t n = 0;
    out[0] = 0;
    if (!text) return;
    for (int i = 0; i < 64; i++) {
        const u16 c = rd16(text + 2 * i);
        if (!c || c == 0xFFFF) break;
        char u8s[4]; int len = 0;
        if (c < 0x20) continue;
        else if (c < 0x80) u8s[len++] = (char)c;
        else if (c < 0x800) { u8s[len++] = (char)(0xC0 | c >> 6); u8s[len++] = (char)(0x80 | (c & 0x3F)); }
        else if (c >= 0xD800 && c < 0xE000) continue;
        else { u8s[len++] = (char)(0xE0 | c >> 12); u8s[len++] = (char)(0x80 | (c >> 6 & 0x3F)); u8s[len++] = (char)(0x80 | (c & 0x3F)); }
        if (n + (size_t)len + 1 > size) break;
        memcpy(out + n, u8s, (size_t)len);
        n += (size_t)len;
    }
    out[n] = 0;
}

static const char* move_name(u32 move)
{
    static char names[8][48];
    static unsigned next;
    char* name = names[next++ & 7];
    const gptr data = move ? wazaDataBiosGetPtr(move) : 0;
    text_from_game(name, 48, data ? GSmsgGetGSchar(wazaDataBiosGetName(data)) : 0);
    /* Older packs truncate these English names to the battle list's 12 characters. */
    if (!strcmp(name, "DAZZLING GLE")) return "DAZZLING GLEAM";
    if (!strcmp(name, "POWER-UP PUN")) return "POWER-UP PUNCH";
    return name[0] ? name : "----";
}

static const char* prize_name(const Prize* p)
{
    static char names[8][80];
    static unsigned next;
    char* name = names[next++ & 7];
    if (p->tm) {
        const Machine* tm = p->tm;
        const char* move = move_name(game_move(tm->move));
        const unsigned number = colo_tm_item(p->item) ? 51 + p->item - TM_FIRST_ITEM : p->item - 288;
        snprintf(name, 80, "TM%02u %s", number, move);
    } else {
        gptr data = itemDataBiosGetPtr(p->item);
        text_from_game(name, 80, data ? GSmsgGetGSchar(itemDataBiosGetName(data)) : 0);
        if (!name[0]) snprintf(name, 80, "ITEM %u", p->item);
    }
    return name;
}

static void commas(char* out, size_t size, u32 v)
{
    char d[16];
    snprintf(d, sizeof d, "%u", v);
    const int n = (int)strlen(d);
    size_t o = 0;
    for (int i = 0; i < n && o + 2 < size; i++) {
        out[o++] = d[i];
        if ((n - 1 - i) % 3 == 0 && i != n - 1) out[o++] = ',';
    }
    out[o] = 0;
}

static const char* money_text(u32 v)
{
    static char bufs[4][24];
    static int next;
    char* out = bufs[next++ & 3];
    char c[16];
    commas(c, sizeof c, v);
    snprintf(out, 24, "P$%s", c);
    return out;
}

static const char* num_text(u32 v)
{
    static char bufs[6][16];
    static int next;
    char* out = bufs[next++ % 6];
    commas(out, 16, v);
    return out;
}

/* ---- the screens' states ---- */

enum { SCR_NONE, SCR_SLOTS, SCR_CAPSULE, SCR_COUNTER };
enum { SP_BET, SP_BET_WAIT, SP_START, SP_SPIN, SP_STOP_WAIT, SP_LOSE, SP_WIN, SP_WIN_DONE, SP_HELP, SP_QUIT_ASK, SP_NO_COINS };
enum { CP_ASK, CP_TURN, CP_OPEN, CP_RESULT, CP_MSG };
enum { CT_MAIN, CT_COUPONS, CT_PRIZES, CT_CONFIRM, CT_MSG, CT_BINGO, CT_BALLS, CT_QUANTITY };

static volatile int open_;          /* a screen has the controller (the field waits) */
static volatile int start_kind_;    /* the field should open this kind (from the pad) */
static int start_which_;
static int screen_, machine_;
static int phase_, phase_t_;        /* the screen's phase and frames in it */
static int draining_;               /* after closing: until A and B are let go, the game sees nothing */
static u16 last_held_;
static u32 last_retrace_;
static int facing_kind_ = K_NONE, facing_which_;
static int prompt_shown_;
static int yes_sel_;                /* a yes/no's choice: 1 yes */
static int win_tick_;
static const char* msg_;            /* a message line */
static char msg_buf_[160];
static int cursor_, top_, menu_, prev_menu_;
static const Prize* capsule_prize_;
static int capsule_coins_;
static int confirm_index_, quantity_;

static void set_phase(int p) { phase_ = p; phase_t_ = 0; }
static int menu_rows(int m);

static const char* capsule_cost(int coins);
#include "gamecornerui.h"

static void hide_panel(void)
{
    GXPC_GamePanel(NULL, 0, 0, 0);
    GXPC_GamePanelLeft(-1);
    GXPC_GamePanelTop(-1);
    prompt_shown_ = 0;
}

static void close_screen(void)
{
    if (log_on()) colo_log("game corner: closed (coins %d, money %u, coupons %u)\n", get_coins(), get_money(), get_coupons());
    screen_ = SCR_NONE;
    hide_panel();
    draining_ = 1;
    open_ = 0;
}

static void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg_buf_, sizeof msg_buf_, fmt, ap);
    va_end(ap);
    msg_ = msg_buf_;
}

/* ---- the slots' screen ---- */

static void slots_open(int which)
{
    screen_ = SCR_SLOTS;
    machine_ = which;
    /* one of FireRed's six odds tables, drawn as the player sits down (no machine is luckier than another) */
    InitSlotMachineState((u16)(rnd16() % 6));
    if (get_coins() == 0) { set_phase(SP_NO_COINS); msg_ = "You don't have any COINS. The counter clerk sells them."; }
    else { set_phase(SP_BET); msg_ = NULL; }
    if (log_on()) colo_log("game corner: slot machine %d (odds %u), %d coins\n", which, S.machineIdx, get_coins());
}

static void slots_step(u16 pressed, u16 held)
{
    Task_SpinReels();
    phase_t_++;
    switch (phase_) {
    case SP_BET:
        msg_ = NULL;
        if (get_coins() == 0 && S.bet == 0) { set_phase(SP_NO_COINS); msg_ = "You've run out of COINS."; sound(2); }
        else if (pressed & B_DOWN) { S.bet++; add_coins(-1); sound(0); set_phase(SP_BET_WAIT); }
        else if (pressed & B_R) {
            const int to_add = 3 - S.bet, have = get_coins();
            if (have >= to_add) { S.bet = 3; add_coins(-to_add); }
            else { S.bet = (u16)(S.bet + have); set_coins(0); }
            sound(0);
            set_phase(SP_BET_WAIT);
        }
        else if ((pressed & B_A) && S.bet != 0) set_phase(SP_START);
        else if (pressed & B_B) { yes_sel_ = 0; set_phase(SP_QUIT_ASK); sound(2); }
        else if (pressed & (B_RIGHT | B_Y)) { set_phase(SP_HELP); sound(1); }
        break;
    case SP_BET_WAIT:
        if (phase_t_ >= 8) set_phase(S.bet == 3 || get_coins() == 0 ? SP_START : SP_BET);
        break;
    case SP_START:
        if (phase_t_ == 1) {
            CalcSlotBias();
            for (int i = 0; i < NUM_REELS; i++) S.reelIsSpinning[i] = 1;
            S.currentReel = 0;
            sound(1);
            if (log_on()) colo_log("game corner: spin, bet %u, bias %u, coins %d\n", S.bet, S.machineBias, get_coins());
        }
        if (phase_t_ >= 24) set_phase(SP_SPIN);
        break;
    case SP_SPIN:
        if (pressed & B_A) { sound(0); StopCurrentReel(S.currentReel); set_phase(SP_STOP_WAIT); }
        break;
    case SP_STOP_WAIT:
        if (!S.reelIsSpinning[S.currentReel]) {
            S.currentReel++;
            if (S.currentReel >= NUM_REELS) {
                const u16 bet = S.bet;
                S.slotRewardClass = CalcPayout();
                S.bet = 0;
                S.currentReel = 0;
                if (log_on())
                    colo_log("game corner: reels %d%d%d/%d%d%d/%d%d%d bet %u -> class %u payout %u\n", visible_icon(0, 0), visible_icon(1, 0),
                             visible_icon(2, 0), visible_icon(0, 1), visible_icon(1, 1), visible_icon(2, 1), visible_icon(0, 2),
                             visible_icon(1, 2), visible_icon(2, 2), bet, S.slotRewardClass, S.payout);
                if (S.slotRewardClass == PAYOUT_NONE) { set_phase(SP_LOSE); msg_ = "Darn..."; }
                else {
                    S.machineBias = 0;   /* ResetMachineBias */
                    set_phase(SP_WIN);
                    win_tick_ = 8;
                    say(S.slotRewardClass >= PAYOUT_MIROR ? "JACKPOT! %u COINS!" : "You won %u COINS!", S.payout);
                    sound(1);
                }
            } else set_phase(SP_SPIN);
        }
        break;
    case SP_LOSE:
        if (phase_t_ > 60) set_phase(SP_BET);
        break;
    case SP_WIN:
        if (phase_t_ < (S.slotRewardClass >= PAYOUT_MIROR ? 120 : 60)) break;
        if (pressed & B_START) { add_coins(S.payout); S.payout = 0; }
        else if (--win_tick_ <= 0) {
            if (S.payout) { add_coins(1); S.payout--; if (!(S.payout & 1)) sound(0); }
            win_tick_ = (held & B_A) ? 2 : 8;
        }
        if (!S.payout) set_phase(SP_WIN_DONE);
        break;
    case SP_WIN_DONE:
        if (phase_t_ > 30) set_phase(SP_BET);
        break;
    case SP_HELP:
        if (pressed & (B_LEFT | B_B | B_A | B_RIGHT | B_Y)) { set_phase(SP_BET); sound(2); }
        break;
    case SP_QUIT_ASK:
        if (pressed & (B_LEFT | B_RIGHT | B_UP | B_DOWN)) { yes_sel_ ^= 1; sound(0); }
        else if (pressed & B_B) { set_phase(SP_BET); sound(2); }
        else if (pressed & B_A) {
            sound(1);
            if (yes_sel_) { add_coins(S.bet); S.bet = 0; close_screen(); }
            else set_phase(SP_BET);
        }
        break;
    case SP_NO_COINS:
        if (phase_t_ > 10 && (pressed & (B_A | B_B))) { add_coins(S.bet); S.bet = 0; sound(2); close_screen(); }
        break;
    }
}

/* ---- the capsule machine's screen ---- */

static const char* capsule_cost(int coins)
{
    static char price[40];
    if (!coins) return money_text(MART_CAPSULE_PRICE);
    snprintf(price, sizeof price, "%d COINS", CASINO_CAPSULE_PRICE);
    return price;
}

static void capsule_open(int which)
{
    build_prizes();
    screen_ = SCR_CAPSULE;
    capsule_coins_ = current_floor() == CASINO_FLOOR;
    machine_ = which;
    yes_sel_ = 1;
    set_phase(CP_ASK);
    if (capsule_coins_) say("Each capsule holds a random TM. Turn the handle for %s?", capsule_cost(1));
    else say("Try a random TM for %s? At REALGAM TOWER, a turn costs %s.", capsule_cost(0), capsule_cost(1));
}

static void capsule_step(u16 pressed)
{
    phase_t_++;
    switch (phase_) {
    case CP_ASK:
        if (pressed & (B_LEFT | B_RIGHT | B_UP | B_DOWN)) { yes_sel_ ^= 1; sound(0); }
        else if (pressed & B_B) { sound(2); close_screen(); }
        else if (pressed & B_A) {
            if (!yes_sel_) { sound(2); close_screen(); break; }
            const char* error = buy_capsule(capsule_coins_, &capsule_prize_);
            if (error) { sound(2); set_phase(CP_MSG); msg_ = error; break; }
            sound(1);
            set_phase(CP_TURN);
            msg_ = "Clank... clank... A capsule tumbled out!";
        }
        break;
    case CP_TURN:
        if (phase_t_ >= 75) {
            if (log_on()) colo_log("game corner: capsule machine %d gave %s, coins %d, money %u\n",
                                   machine_, prize_name(capsule_prize_), get_coins(), get_money());
            set_phase(CP_OPEN);
        }
        break;
    case CP_OPEN:
        if (phase_t_ >= 40) {
            set_phase(CP_RESULT);
            msg_ = "The TM went into your BAG.";
            sound(1);
        }
        break;
    case CP_RESULT:
        if (phase_t_ > 20 && (pressed & (B_A | B_B))) {
            sound(1);
            yes_sel_ = 1;
            set_phase(CP_ASK);
            say("Turn the handle again? It's %s.", capsule_cost(capsule_coins_));
        }
        break;
    case CP_MSG:
        if (phase_t_ > 10 && (pressed & (B_A | B_B))) { sound(2); close_screen(); }
        break;
    }
}

/* ---- the counter's screen ---- */

static int menu_rows(int m)
{
    switch (m) {
    case CT_MAIN: return COUNTER_CANCEL + 1;
    case CT_COUPONS: return (int)(sizeof COUPON_LOTS / sizeof *COUPON_LOTS) + 1;
    case CT_PRIZES: return prize_count + 1;
    case CT_BALLS: return COUNT_OF(BALLS) + 1;
    default: return 0;
    }
}

static const char* ball_tip(void)
{
    return cursor_ < COUNT_OF(BALLS) ? BALL_TIPS[cursor_] : "Return to the GAME CORNER counter.";
}

static void counter_menu(int m, int cur)
{
    menu_ = m; cursor_ = cur < menu_rows(m) ? cur : menu_rows(m) - 1; top_ = 0;
    set_phase(m);
    msg_ = m == CT_MAIN ? (COLO_XD ? "Welcome to the GAME CORNER! What would you like to do?"
                                  : "Welcome to the GAME CORNER! Were you looking for COINS?")
         : m == CT_COUPONS ? "You can trade your COINS for POKé COUPONS here."
         : m == CT_BALLS ? ball_tip()
         : "Choose a prize. Press Left or Right to skip a page.";
}

static void counter_open(void)
{
    build_prizes();
    screen_ = SCR_COUNTER;
    last_held_ &= ~B_DIRS;   /* corner_buttons filters the approach separately for each control */
    counter_menu(CT_MAIN, 0);
}

static void counter_message(const char* m)
{
    prev_menu_ = menu_;
    msg_ = m;
    set_phase(CT_MSG);
}

static void counter_do(void)
{
    const int coins = get_coins();
    if (menu_ == CT_MAIN) {
        const int n = COIN_LOTS[confirm_index_];
        const u32 price = n * COIN_PRICE;
        if (coins + n > MAX_COINS) { counter_message("Your COIN CASE is full."); return; }
        if (get_money() < price) { counter_message("Um... You don't appear to have enough money..."); return; }
        heroDecPokedoru(hero_ptr(), price);
        add_coins(n);
        if (log_on()) colo_log("game corner: bought %d coins for %u (coins %d, money %u)\n", n, price, get_coins(), get_money());
        counter_message("Thank you very much! Here are your COINS!");
    } else if (menu_ == CT_COUPONS) {
        const int n = COUPON_LOTS[confirm_index_];
        if (coins < n) { counter_message("You don't have enough COINS."); return; }
        if (get_coupons() + (u32)n > MAX_COUPONS) { counter_message("You can't carry any more POKé COUPONS."); return; }
        add_coins(-n);
        heroAddPokecoupon(hero_ptr(), n);
        if (log_on()) colo_log("game corner: traded %d coins for coupons (coins %d, coupons %u)\n", n, get_coins(), get_coupons());
        counter_message("Here you go! Your POKé COUPONS!");
    } else if (menu_ == CT_BALLS) {
        const Prize* p = &BALLS[confirm_index_];
        const char* error = buy_balls(p, quantity_);
        if (error) { counter_message(error); return; }
        if (log_on()) colo_log("game corner: bought %d x %s (item %u, coins %d)\n", quantity_, prize_name(p), p->item, get_coins());
        say("You put %s x%d in the BALLS pocket.", prize_name(p), quantity_);
        counter_message(msg_);
    } else if (menu_ == CT_PRIZES) {
        const Prize* p = &prizes[confirm_index_];
        if (coins < p->coins) { counter_message("You don't have enough COINS."); return; }
        if (!give_prize(p)) { counter_message("Oh, you can't carry any more than that."); return; }
        add_coins(-(int)p->coins);
        if (log_on()) colo_log("game corner: prize %s for %u coins (coins %d)\n", prize_name(p), p->coins, get_coins());
        counter_message(p->tm ? "The TM went into your BAG." : "Here you go!");
    }
}

static void counter_back(void)
{
    switch (menu_) {
    case CT_MAIN: close_screen(); break;
    case CT_BALLS: counter_menu(CT_MAIN, BUY_BALLS); break;
    default: counter_menu(CT_MAIN, menu_ == CT_COUPONS ? BUY_COUPONS : BUY_PRIZES); break;
    }
}

static void counter_step(u16 pressed, u16 repeat)
{
    phase_t_++;
    if (phase_ == CT_MSG) {
        if (phase_t_ > 10 && (pressed & (B_A | B_B))) { sound(1); counter_menu(prev_menu_, prev_menu_ == menu_ ? cursor_ : 0); }
        return;
    }
    if (phase_ == CT_QUANTITY) {
        const Prize* p = &BALLS[confirm_index_];
        if (pressed & B_B) { sound(2); counter_menu(menu_, cursor_); return; }
        if (pressed & B_A) {
            sound(1); yes_sel_ = 1; set_phase(CT_CONFIRM);
            say("%s x%d for %s COINS. Is that OK?", prize_name(p), quantity_, num_text(quantity_ * p->coins));
            return;
        }
        int delta = (repeat & B_UP) ? 1 : (repeat & B_DOWN) ? -1 : (repeat & B_RIGHT) ? 10 : (repeat & B_LEFT) ? -10 : 0;
        if (delta) {
            int limit = heroItemCheckAddItemDataId(0, p->item);
            if (limit > get_coins() / p->coins) limit = get_coins() / p->coins;
            if (limit > 99) limit = 99;
            quantity_ += delta;
            if (quantity_ > limit) quantity_ = limit;
            if (quantity_ < 1) quantity_ = 1;
            sound(0);
        }
        return;
    }
    if (phase_ == CT_CONFIRM) {
        if (pressed & (B_LEFT | B_RIGHT | B_UP | B_DOWN)) { yes_sel_ ^= 1; sound(0); }
        else if (pressed & B_B) { sound(2); const int c = cursor_; counter_menu(menu_, c); }
        else if (pressed & B_A) {
            sound(1);
            if (yes_sel_) counter_do();
            else counter_menu(menu_, cursor_);
        }
        return;
    }
    const int rows = menu_rows(menu_);
    if (repeat & B_UP) { cursor_ = (cursor_ + rows - 1) % rows; sound(0); }
    if (repeat & B_DOWN) { cursor_ = (cursor_ + 1) % rows; sound(0); }
    if (menu_ != CT_MAIN && rows > 7 && (pressed & (B_LEFT | B_RIGHT))) {
        cursor_ += (pressed & B_LEFT) ? -7 : 7;
        if (cursor_ < 0) cursor_ = 0;
        if (cursor_ >= rows) cursor_ = rows - 1;
        sound(0);
    }
    if (menu_ == CT_BALLS) msg_ = ball_tip();
    if (pressed & B_B) { sound(2); counter_back(); return; }
    if (!(pressed & B_A)) return;
    sound(1);
    const int back = cursor_ == rows - 1;
    if (menu_ == CT_MAIN) {
        if (COLO_XD && cursor_ == PLAY_BINGO) {
            set_phase(CT_BINGO);
            close_screen();
        } else if (cursor_ < BUY_COUPONS) {
            confirm_index_ = cursor_ - FIRST_COIN_LOT; yes_sel_ = 1; set_phase(CT_CONFIRM);
            const u16 lot = COIN_LOTS[confirm_index_];
            say("It's %s for %s COINS. Would you like some?", money_text(lot * COIN_PRICE), num_text(lot));
        } else if (cursor_ == BUY_COUPONS) counter_menu(CT_COUPONS, 0);
        else if (cursor_ == BUY_BALLS) counter_menu(CT_BALLS, 0);
        else if (cursor_ == BUY_PRIZES) counter_menu(CT_PRIZES, 0);
        else close_screen();
    } else if (back) counter_back();
    else if (menu_ == CT_BALLS) {
        const Prize* p = &BALLS[cursor_];
        if (get_coins() < p->coins) { counter_message("You don't have enough COINS."); return; }
        if (!can_receive(p)) { counter_message("There isn't enough room in your BAG."); return; }
        confirm_index_ = cursor_; quantity_ = 1;
        set_phase(CT_QUANTITY);
        msg_ = "How many? Up and Down change by one. Left and Right change by ten.";
    }
    else if (menu_ == CT_COUPONS) {
        confirm_index_ = cursor_; yes_sel_ = 1; set_phase(CT_CONFIRM);
        say("Trade %s COINS for %s POKé COUPONS?", num_text(COUPON_LOTS[cursor_]), num_text(COUPON_LOTS[cursor_]));
    } else {
        confirm_index_ = cursor_; yes_sel_ = 1; set_phase(CT_CONFIRM);
        say("So your choice is %s? That's %s COINS.", prize_name(&prizes[cursor_]), num_text(prizes[cursor_].coins));
    }
}

/* ---- the controller (PADRead) ---- */

static void draw_screen(void)
{
    int pw = 0, ph = 0;
    GXPC_GamePanelSize(&pw, &ph);
    if ((pw <= 0 || ph <= 0) && getenv("COLO_GAMECORNER_DUMP_UI")) { pw = 1280; ph = 720; }
    if (pw <= 0 || ph <= 0) return;
    const Canvas* c = NULL;
    switch (screen_) {
    case SCR_SLOTS: c = gc_draw_slots(pw, ph); break;
    case SCR_CAPSULE: c = gc_draw_capsule(pw, ph); break;
    case SCR_COUNTER: c = gc_draw_counter(pw, ph); break;
    }
    if (!c || !c->px) return;
    GXPC_GamePanelLeft(-1);
    GXPC_GamePanelTop(-1);
    GXPC_GamePanel(c->px, c->w, c->h, screen_ == SCR_SLOTS ? 0x050A12A0u : 0x00000076u);
    gc_dump(c, screen_, phase_);
}

/* from the controller read: drawn again only when corner_draw_due (gamecorner_input.h says why) */
static u64 draw_start_ns_, draw_cost_ns_;
static u64 mono_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000000000ull + (u64)t.tv_nsec + 1;
}
static void draw_screen_paced(void)
{
    const u64 start = mono_ns();
    /* a deterministic run (tests) draws on every read, as wall time has no part in it */
    if (!colo_det && !corner_draw_due(start, draw_start_ns_, draw_cost_ns_)) return;
    draw_screen();
    draw_start_ns_ = start;
    draw_cost_ns_ = mono_ns() - start;
}

static void run_screen(void)
{
    open_ = 1;
    draw_start_ns_ = draw_cost_ns_ = 0;
    draw_screen_paced();
    while (open_ && !colo_quit) yield_thread();
}

#if COLO_XD
/* Called by XD's updateChat with the hero already facing the clerk and
 * movement paused. Continue the native conversation only for Battle Bingo.
 * Its own script handles the fee, card selection, rewards and cancellation. */
int colo_gamecorner_allow_talk(void)
{
    if (facing_kind_ != K_COUNTER || current_floor() != CASINO_FLOOR) return 1;
    facing_kind_ = K_NONE;
    if (prompt_shown_) hide_panel();
    last_retrace_ = 0;
    counter_open();
    run_screen();
    if (colo_quit || phase_ != CT_BINGO) return 0;
    if (log_on()) colo_log("game corner: starting Battle Bingo with the clerk\n");
    return 1;
}
#endif

int colo_gamecorner_is_open(void) { return open_; }

int colo_gamecorner_pad(u16 buttons, int sx, int sy, int cx, int cy)
{
    if (!enabled()) return 0;
    const u16 b = corner_buttons(open_ && screen_ == SCR_COUNTER, buttons, sx, sy, cx, cy);
    if (open_ && screen_ != SCR_NONE) {
        const u16 pressed = (u16)(b & ~last_held_);
        static u32 repeat_at;
        u16 repeat = pressed;
        const u32 now = VIGetRetraceCount();
        const int tenths = colo_clock_tenths();
        if (pressed & (B_UP | B_DOWN)) repeat_at = now + corner_repeat_retraces(1, tenths);
        else if ((b & (B_UP | B_DOWN)) && now >= repeat_at) { repeat = b & (B_UP | B_DOWN); repeat_at = now + corner_repeat_retraces(0, tenths); }
        u32 frames = last_retrace_ ? now - last_retrace_ : 1;
        if (frames > 4) frames = 4;
        if (frames < 1) frames = 1;   /* (a read twice in one retrace still steps: a test's presses each count) */
        last_retrace_ = now;
        if (pressed && log_on()) colo_log("game corner: pressed %04x in screen %d phase %d (t %d) @%u\n", pressed, screen_, phase_, phase_t_, now);
        for (u32 f = 0; f < frames && open_; f++) {
            const u16 p = f ? 0 : pressed;
            switch (screen_) {
            case SCR_SLOTS: slots_step(p, b); break;
            case SCR_CAPSULE: capsule_step(p); break;
            case SCR_COUNTER: counter_step(p, f ? 0 : repeat); break;
            }
        }
        last_held_ = b;
        if (open_) draw_screen_paced();
        return 1;
    }
    if (draining_) {
        if (!(b & (B_A | B_B))) draining_ = 0;
        last_held_ = b;
        return 1;
    }
    /* At the shared desk XD starts the conversation itself, including on
     * the first press. Slots, capsules and Colosseum use the field hook. */
    if (facing_kind_ != K_NONE && !(COLO_XD && facing_kind_ == K_COUNTER) &&
        (b & B_A) && !(last_held_ & B_A) && !start_kind_ &&
        !colo_settings_is_open() && !colo_quitmenu_is_open() && !colo_arrival_showing()) {
        start_kind_ = facing_kind_;
        start_which_ = facing_which_;
        last_held_ = b;
        return 1;
    }
    last_held_ = b;
    return 0;
}

/* ---- test aids ---- */

static int test_frames_ = -1;   /* the test placed the player: then, test_base_ is the retrace it did */
static u32 test_base_;
static int test_input(u16* buttons, s8* x, s8* y)
{
    if (test_frames_ < 0) return 0;
    const int t = (int)(VIGetRetraceCount() - test_base_);
    const char* keys = getenv("COLO_GAMECORNER_TEST_KEYS");
    *buttons = 0;
    for (const char* k = keys; k && *k;) {
        int at = 0, end, sx, sy; unsigned b = 0;
        if (sscanf(k, "%d-%d:%d:%d", &at, &end, &sx, &sy) == 4 && t >= at && t < end) {
            *x = (s8)sx; *y = (s8)sy;
            return 1;
        }
        if (sscanf(k, "%d:%x", &at, &b) == 2 && t >= at && t < at + 6) *buttons |= (u16)b;
        const char* comma = strchr(k, ',');
        if (!comma) break;
        k = comma + 1;
    }
    return *buttons != 0;
}

static void place_hero(f32 x, f32 z, f32 yaw)
{
    if (!probe_buf) probe_buf = colo_low_alloc(0x40);
    if (!probe_buf) return;
    heroMoveGetHeroPos(probe_buf);
    const f32 y = rdf32(probe_buf + 4);
    wrf32(probe_buf, x); wrf32(probe_buf + 4, y); wrf32(probe_buf + 8, z);
#if COLO_XD
    extern void peopleSetPos(u32 group, u32 id, gptr pos);
    extern void peopleSetRot(u32 group, u32 id, gptr rot);
    peopleSetPos(0, 0x64, probe_buf);
    wrf32(probe_buf, 0.0f); wrf32(probe_buf + 4, yaw); wrf32(probe_buf + 8, 0.0f);
    peopleSetRot(0, 0x64, probe_buf);
#else
    extern void peopleSetPositionByIndex(u32 group, u32 id, gptr pos);
    extern void peopleSetRotation(u32 group, u32 id, gptr rot);
    peopleSetPositionByIndex(0, 100, probe_buf);
    wrf32(probe_buf, 0.0f); wrf32(probe_buf + 4, yaw); wrf32(probe_buf + 8, 0.0f);
    peopleSetRotation(0, 100, probe_buf);
#endif
}

static void test_tick(u32 floor)
{
    static int warped, placed, frames;
    const char* wf = getenv("COLO_GAMECORNER_TEST_FLOOR");
    if (wf && *wf && !warped) {
        const u32 want = (u32)strtoul(wf, NULL, 16);
        warped = 1;
        if (want && want != floor) {
            extern void floorLink(u32 floor, s32 pos);
            colo_log("game corner: test warping from floor 0x%x to 0x%x\n", floor, want);
            floorLink(want, 0);
            return;
        }
    }
    /* COLO_GAMECORNER_TEST_SAVE=frames: saves the game that many field frames after the placement (the coins' test) */
    static int save_frames, saved;
    const char* ts = getenv("COLO_GAMECORNER_TEST_SAVE");
    if (ts && placed && !saved && ++save_frames >= atoi(ts)) {
        saved = 1;
#if COLO_XD
        extern u32 floorGetNextFloorID(void);
        extern void gamedatasaveSetStatus(gptr save, u32 kind, u32 value);
        extern s32 memcardTaskCall(s32 kind, s32 type, s32 arg);
        extern void heroMoveSetColision(s32 on);
        heroMoveInitEvent();
        heroMoveSetColision(1);
        GSthreadSwitch();
        gamedatasaveSetStatus(0, 5, floorGetNextFloorID());
        const s32 r = memcardTaskCall(4, 2, 0);
        heroMoveTermEvent();
        colo_log("game corner: test save with %d coins: memory card task gave %d\n", get_coins(), (int)r);
#else
        extern int colo_save_anywhere_save_now(void);
        colo_log("game corner: test save with %d coins: %d\n", get_coins(), colo_save_anywhere_save_now());
#endif
    }
    const char* env = getenv("COLO_GAMECORNER_TEST");
    if (!env || !*env || placed) return;
    int here = 0;
    for (size_t r = 0; r < sizeof ROOMS / sizeof *ROOMS; r++) here |= ROOMS[r].floor == floor;
    if (!here) { frames = 0; return; }
    if (++frames < atoi(env)) return;
    placed = 1;
    char kind[16] = "";
    int n = 0;
    const char* c = strchr(env, ':');
    if (c) sscanf(c + 1, "%15[a-z]:%d", kind, &n);
    const int k = !strcmp(kind, "capsule") ? K_CAPSULE : !strcmp(kind, "counter") ? K_COUNTER : K_SLOTS;
    for (size_t r = 0; r < sizeof ROOMS / sizeof *ROOMS; r++) {
        const Room* room = &ROOMS[r];
        if (room->floor != floor || room->kind != k || n < 0 || n >= room->count) continue;
        const Spot* s = &room->spots[n];
        f32 x, z, yaw;
        if (k == K_COUNTER) {
            if (COLO_XD) { x = -56.0f; z = -91.3f; }   /* the angled side, within Bingo talk range */
            else { x = s->x + 22.0f; z = s->z + 22.0f; }
            yaw = atan2f(s->x - x, s->z - z);
        } else {
            const f32 d = 11.0f;
            x = s->x + sinf(s->rot) * d; z = s->z + cosf(s->rot) * d;
            yaw = s->rot + 3.14159265f;
        }
        const char* spot = getenv("COLO_GAMECORNER_TEST_SPOT");
        if (spot && *spot && sscanf(spot, "%f,%f,%f", &x, &z, &yaw) != 3) return;
        place_hero(x, z, yaw);
        colo_log("game corner: test placed the player on floor 0x%x at (%.1f, %.1f) facing %.2f, %s %d\n", floor, x, z, yaw, kind, n);
        const char* tc = getenv("COLO_GAMECORNER_TEST_COINS");
        if (tc) set_coins(atoi(tc));
        const char* tm = getenv("COLO_GAMECORNER_TEST_MONEY");
        if (tm) {
            const gptr h = hero_ptr();
            const u32 have = get_money(), want = (u32)strtoul(tm, NULL, 10);
            if (h && want < have) heroDecPokedoru(h, have - want);
            else if (h && want > have) { extern void heroAddPokedoru(gptr hero, u32 amount); heroAddPokedoru(h, want - have); }
        }
        test_frames_ = 0;
        test_base_ = VIGetRetraceCount();
        extern int (*colo_test_step_input)(u16* buttons, s8* x, s8* y);
        colo_test_step_input = test_input;
        return;
    }
    colo_log("game corner: test found no %s %d on floor 0x%x\n", kind, n, floor);
}

/* ---- the field (heroMoveMain, every field frame) ---- */

void colo_gamecorner_field(int free_to_walk)
{
    mirror_tms();
    if (!enabled()) return;
    if (colo_online_enabled() || colo_replay_on() || colo_netcoop_guest()) {
        if (prompt_shown_) hide_panel();
        facing_kind_ = K_NONE;
        return;
    }
    const u32 floor = current_floor();
    if (!free_to_walk || colo_settings_is_open() || colo_quitmenu_is_open() || colo_arrival_showing()) {
        if (prompt_shown_) hide_panel();
        facing_kind_ = K_NONE;
        start_kind_ = 0;
        return;
    }
    test_tick(floor);
    int which = 0;
    const int kind = facing_machine(floor, &which);
#if COLO_XD
    /* Hide the prompt while XD's field menu has control. */
    if (kind == K_COUNTER && (GSinputButtonsPressed(1) & GSinputButtonsChanged(1) & (B_X | B_Y | B_START))) {
        if (prompt_shown_) hide_panel();
        facing_kind_ = start_kind_ = K_NONE;
        return;
    }
#endif
    if (kind != facing_kind_ || which != facing_which_) {
        if (log_on() && kind) colo_log("game corner: facing %s %d on floor 0x%x\n", kind == K_SLOTS ? "slot machine" : kind == K_CAPSULE ? "capsule machine" : "counter", which, floor);
        facing_kind_ = kind;
        facing_which_ = which;
        if (prompt_shown_) hide_panel();
    }
    if (kind != K_NONE && !prompt_shown_) {
        int pw = 0, ph = 0;
        GXPC_GamePanelSize(&pw, &ph);
        const Canvas* c = pw > 0 && ph > 0 ? gc_draw_prompt(pw, ph, kind) : NULL;
        if (c && c->px) {
            const float u = ph / 720.0f;
            GXPC_GamePanelLeft(pw - c->w - (int)(24 * u));
            GXPC_GamePanelTop(ph - c->h - (int)(24 * u));
            GXPC_GamePanel(c->px, c->w, c->h, 0);
            prompt_shown_ = 1;
        }
    } else if (kind == K_NONE && prompt_shown_) hide_panel();

    if (start_kind_) {
        const int k = start_kind_;
        start_kind_ = 0;
        if (k != kind) return;   /* turned away in between */
        if (prompt_shown_) hide_panel();
        last_retrace_ = 0;
        if (k == K_SLOTS) slots_open(start_which_);
        else if (k == K_CAPSULE) capsule_open(start_which_);
        else counter_open();
        heroMoveInitEvent();
        run_screen();
        heroMoveTermEvent();
        facing_kind_ = K_NONE;   /* the prompt shows again on the next frame */
    }
}
