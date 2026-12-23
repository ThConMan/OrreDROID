/* Online co-op, both games (COLO_MULTIPLAYER=host or join): two players' games play one story together over the
 * network, each on its own screen, as Sunshine's multiplayer does (host/mp_net.cpp is its network: UDP straight to the
 * host, a reliable channel, each player's state about 30 times a second). The host's game is the game: its save, its
 * story. Split-screen co-op's player 2 (host/coop.c, host/xd/coop.c) is here the other player, drawn where their game
 * has them.
 *
 * Joining: the joining game shows no title (colo_netcoop_title, from each game's title hook beside online battles'):
 * once connected it asks the host for the game, and the host, as soon as its player is free in the field, sends the save
 * in use (the save body: Colosseum's 0x1DFD0 bytes at savedataGetWorkPtr, XD's 0x27FD0 at savedataGetStatus(0, 0)) and
 * where its player is. The joining game takes that save as its own (keeping its own player's stamps: the hero they play
 * as, Colosseum's save-anywhere place) and goes to the host's floor, beside the host.
 *
 * The save, shared: each game looks for what changed in its save body since the two last agreed (shadow) and sends the
 * changed runs; the other game writes them into its own. So the story's flags, the bag, money, the party and the boxes
 * are the same in both, whoever's game changed them: a talk, a treasure, a battle's prize. What comes in waits while its
 * game is busy (a battle, a talk, a scene, a menu) and goes in once its player is free in the field. Some of the body
 * changes by itself (the play time) or is each game's own (LOCAL): not sent. Each run carries what its bytes were before
 * (the shadow), so only the bytes its game changed go in, and a byte both games changed is the host's: the host keeps
 * its own and sends it again. Without that, a game that ran an event a step behind (both players purifying at once at
 * Agate, each game's script moving the story on from where it had it) sent its older step, which undid the host's.
 *
 * Rooms: a floor either player's game goes to on its own (a door, a scene's end) is sent the moment it asks for it
 * (colo_netcoop_floor_request, from each game's floor change: K_GOTO with the floor change's record, which entry or
 * place it arrives at, after what the way there changed), and the other's game asks for the same, with the same
 * record, as soon as its player is free: both arrive together, at the same door. A game that went there because the
 * other did doesn't send it back; two at once go to the host's. (heroMoveInit's colo_netcoop_arrive sends one a floor
 * change didn't.)
 *
 * Scenes: the other game arrives without what the scene there has changed so far (the runs wait), so the floor's
 * script plays the same scene in both games, each player reading it on their own screen. A battle the scene starts is
 * the same battle in both (the encounter one game asked for is the one the other starts as well: one seed). While the
 * second game replays it (replaying: until its player is free a while) it sends nothing of what it changes, which is
 * the first game's story a step behind (sent, it would undo the first game's later steps and play them again there);
 * then it keeps its own, taking only the first game's runs it sent once free a while (not mid-scene: K_DIFF_SCENE, which
 * the replay has made too, and which, a step behind, would undo it). Only when the first game's player is already done there (free
 * a while: SETTLED) does the other arrive with all of it, the scene not to be played again.
 *
 * Battles, together: a battle either game starts (fightStartEncount, XD's fightEncount, wrapped: a trainer's, a story
 * event's) is started in the other's too, once that player is free (K_BATTLE: the encounter and a seed). Both games
 * play the same battle, as online battles do (host/online.c's hooks: the battle's random numbers from a stream of their
 * own from the battle's start, the same seed in both, so only the players' choices cross): the host's player chooses
 * for the first Pokemon and the joining player for the second. Each game's menus ask only for its player's Pokemon
 * (the other's is passed over: fightOutPokemonCheckFightActionSelect, wrapped), what they chose goes to the other game
 * (K_ACT, each turn) and the other's choice is given to their Pokemon there, as online battles give the other player's.
 * Draws made in a menu (its thread's) come from the game's usual stream, as only one game opens it. A Pokemon to send in
 * after a faint is the choice of the player whose place is empty (K_IREKAE). What the battle changes in the save is the
 * same in both games.
 *
 * Through the room server (the launcher's src/coop-relay.js): the host's game listens on this computer only
 * (COLO_MULTIPLAYER_LOCAL) and shows the room's code (COLO_MULTIPLAYER_CODE) until someone joins; the joining game joins
 * its own launcher, which passes the packets on.
 *
 * Test aids: COLO_MULTIPLAYER_TEST_DIFFS=1 logs every run sent and taken; COLO_COOP_DEBUG logs the rest; COLO_COOP_TEST_LATE=N
 * has this game go into the other's battle N field frames after it could; COLO_COOP_TEST_BUSY=A:B has this player busy
 * (as in a menu: not free) from retrace A to B; COLO_COOP_TEST_SWAP=N puts the party's first two Pokemon the other way
 * round at retrace N, as the party menu does; COLO_COOP_TEST_HURT=N:HP gives the party's first Pokemon HP hit points at retrace N
 * (XD); COLO_COOP_TEST_AGAIN=N starts, N free field frames after a battle this game went into (the other's) is over, the
 * same encounter as this game's own, as its script meeting that trainer again does. */
#include "colo.h"
#include "launcherlink.h"
#include "mp_net.h"
#include "onlinedigest.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if COLO_XD
#define FLOOR_CHANGE_INFO 0x80446F2Cu   /* _floorChangeInfo: from, to, by entry (1) or place (0), entry, place, turn */
extern u8 __real_floorChange(u32 id);
static void request_floor(u32 id) { __real_floorChange(id); }   /* as floorLink and floorChangePos end */
#define BODY_SIZE 0x27FD0u
extern gptr savedataGetStatus(u32 index, u32 type);
extern gptr savedataCreate(u32 a, u32 b);
extern u32 GSfloorGetCurrent(void);
static gptr body(void) { return savedataGetStatus(0, 0); }
static u32 current_floor(void) { return GSfloorGetCurrent(); }
static const u32 LOCAL[][2] = { { 0xD0, 0xD8 }, { 0x1F960, 0x1F970 } };   /* play time (f64) and the hero they play as (host/xd/player.c) */
/* Bit-packed story/event flag buffers (Level 0: 0x20, Level 1: 0x80, Level 2: 0x600, Battle Disk flags: 0x10) */
#define FLAG_START 0x10790u
#define FLAG_END   0x10E40u
#define ITEMS_BLOCK_AT 0x1FD50u   /* host/itemspocket.c in reserve 2 */
#define ITEMS_RETAIL   30u
#define ITEMS_SLOTS    100u
typedef struct { u32 off; u16 slots, max_qty; u8 unique, is_items; } Pocket;
static const Pocket POCKETS[] = {
    { 0x608u,    30, 999, 0, 1 },   /* Hero.itemNormal[30] */
    { 0x680u,    43, 999, 1, 0 },   /* Hero.extraItem[43] (Key Items) */
    { 0x72Cu,    16, 999, 0, 0 },   /* Hero.itemBall[16] */
    { 0x76Cu,    64, 999, 0, 0 },   /* Hero.itemSkill[64] */
    { 0x86Cu,    46, 999, 0, 0 },   /* Hero.itemSeed[46] */
    { 0x924u,     3, 999, 0, 0 },   /* Hero.itemKoron[3] */
    { 0x1FD60u, 100, 999, 0, 2 },   /* host/itemspocket.c expanded Items pocket */
    { 0x1F9C8u, 192, 999, 0, 0 },   /* host/tmbag.h expanded TM case */
};
#else
#define BODY_SIZE 0x1DFD0u
#define FLOOR_CHANGE_INFO 0x80408378u   /* lbl_80408378: from, to, by entry (1) or place (0), entry, place, turn */
extern void __real_floorRequestChange(u32 id);
/* (past host/test.c's wrapper, which would send it back: so SAVE takes the story's flags as this floor's here too,
 * host/saveanywhere.c; a co-op player who followed the other through a door was refused SAVE all over the place) */
extern void colo_save_anywhere_floor(u32 floor);
static void request_floor(u32 id) { colo_save_anywhere_floor(id); __real_floorRequestChange(id); }
#define CURRENT_SAVE 0x8047ADB8u   /* the save in use */
#define FLOOR_CONTEXT 0x8047ACC8u  /* the floor manager's context, 0 until it starts */
extern u32 std092_getCurrentRoomID(void);
static gptr body(void) { return rd32(CURRENT_SAVE); }
static u32 current_floor(void) { return rd32(FLOOR_CONTEXT) ? std092_getCurrentRoomID() : 0; }
static const u32 LOCAL[][2] = { { 0x20, 0x24 }, { 0x1DFA0, 0x1DFD0 } };   /* play time (f32), save anywhere's place and the hero they play as */
/* Bit-packed story/event flag buffers (Level 0: 0x20, Level 1: 0x80, Level 2: 0x600) */
#define FLAG_START 0x1BDBCu
#define FLAG_END   0x1C45Cu
#define ITEMS_BLOCK_AT 0x1DA00u   /* host/itemspocket.c in save body */
#define ITEMS_RETAIL   20u
#define ITEMS_SLOTS    100u
typedef struct { u32 off; u16 slots, max_qty; u8 unique, is_items; } Pocket;
static const Pocket POCKETS[] = {
    { 0x7F0u,    20,  99, 0, 1 },   /* HeroSaveData.normalItems[20] */
    { 0x840u,    43,  99, 1, 0 },   /* HeroSaveData.extraItems[43] (Key Items) */
    { 0x8ECu,    16,  99, 0, 0 },   /* HeroSaveData.ballItems[16] */
    { 0x92Cu,    64,  99, 0, 0 },   /* HeroSaveData.skillItems[64] */
    { 0xA2Cu,    46, 999, 0, 0 },   /* HeroSaveData.seedItems[46] */
    { 0xAE4u,     3,  99, 0, 0 },   /* HeroSaveData.koronItems[3] */
    { 0x1DA10u, 100,  99, 0, 2 },   /* host/itemspocket.c expanded Items pocket */
    { 0x1DC08u, 192,  99, 0, 0 },   /* host/tmbag.h expanded TM case */
};
#endif
extern void floorLink(u32 floor, u32 entry);
extern u32 VIGetRetraceCount(void);
extern void GXPC_ExtOverlaySet(int panel, const char* text);
#if COLO_XD
extern void GSthreadSwitch(void);
static void yield(void) { GSthreadSwitch(); }
#else
extern void _threadSwitch(void);
static void yield(void) { _threadSwitch(); }
#endif
/* the battle's result as the game keeps it (0 while it goes on, 1 a lost link, 2 won, 3 lost, 4 and 5 ran, 7 a draw) */
#if COLO_XD
extern u16 fightGetFightResultId(void);
extern void fightSetFightResultId(u16 id);
static u32 battle_result(void) { return fightGetFightResultId(); }
static void set_battle_result(u32 r) { fightSetFightResultId((u16)r); }
#else
extern u16 std103_battleGetResult(void);
extern void battleSetResult(u16 id);
static u32 battle_result(void) { return std103_battleGetResult(); }
static void set_battle_result(u32 r) { battleSetResult((u16)r); }
#endif

enum { K_ASK = 1, K_SAVE = 2, K_START = 3, K_GOTO = 4, K_DIFF = 5, K_BATTLE = 6, K_ACT = 7, K_IREKAE = 8, K_DIFF_SCENE = 9,   /* K_DIFF_SCENE: runs sent while not settled */
       K_DONE = 10,          /* a game's together battle has its result, or the guest's has left it: no more of its choices come */
       K_END = 11,           /* the host's battle is over: its result, after its changes (K_DIFF_BATTLE) */
       K_DIFF_BATTLE = 12,   /* a run the host's battle changed, which the guest takes in place of its own battle's */
       K_RULES = 13,         /* the host's settings a battle's teams and outcome turn on, before its save */
       K_DOOR = 14,          /* a floor door opened or closed: floor, index, open (model + collision on the other game) */
       K_ANSWER = 15,        /* the host's answer to one of the battle's questions (learn the move? which to forget?) */
       K_FREE = 16 };        /* a game's player is free in the field again after a together battle (its seed): what its
                              * script did after the battle has been sent (colo_netcoop_field) */
#define NO_RESULT 0xFFFFFFFFu   /* K_DONE's result when the guest's battle left the host's */
#define CHUNK 960u
#define RUN ((MP_MAX_MESSAGE - 6u) / 2u)   /* the longest run a K_DIFF carries: its bytes and what they were */

typedef struct {   /* a player's state, sent about 30 times a second (unreliable) */
    u8 version, hero, flags, ff;    /* flags: 1 free in the field, 2 in a battle, 4 free a while (SETTLED); ff: fast-forward's
                                     * speed in tenths while it's on, else 0 (the host's is the joining game's too) */
    u32 floor;
    f32 pos[3], rot;
    f32 speed;                      /* how fast they walk, in their game's own measure (each coop module's) */
} Pose;
#define POSE_VERSION 2
#define SETTLED 4
#define SETTLE_FRAMES 30            /* free this many field frames in a row: settled (a floor's scene has begun by then) */

static int mode = -1;            /* 0 off, 1 host, 2 guest */
static int started;
static u8* shadow;               /* the body as both games last had it */
static int shared;               /* the save is shared (the guest has it) */
static u8 pending_goto_set; static u32 pending_goto;
static int induced;              /* this game went to its floor because the other did */
static u32 last_floor;
static int asked;                /* host: the guest asked for the game */
static u8* incoming;             /* guest: the save as it arrives */
static u32 incoming_got;
static int welcomed;             /* guest: the game has come */
static Pose welcome;             /* guest: where the host was */
static Pose local_pose;
typedef struct { u32 off; u16 len; u8 scene, during, based; u8 data[CHUNK], base[CHUNK]; } Diff;   /* scene: sent mid-scene; during: came while replaying; based: base is what the bytes were */
static Diff* queue; static int nqueue, capqueue;   /* runs waiting for this game to be free */
static Diff* bqueue; static int nbqueue, capbqueue;   /* guest: the host's battle's runs (K_DIFF_BATTLE), until it ends */
typedef struct { u32 floor, index; u8 open; } DoorOp;
static DoorOp doors[32]; static int ndoors;        /* remote door opens/closes waiting for a field frame */
static int door_replaying;                         /* inside colo_netcoop_apply_door: don't send back */
static int in_poll;                                /* re-entrancy guard for poll() */
static int notice_at;
static char code_text[48];        /* host: the room's code (COLO_MULTIPLAYER_CODE), shown while nobody has joined */
static int live_opening;          /* waiting for the launcher to open a live co-op room */
static int live_managed;          /* 1: this room was opened live over launcherlink */
static u32 live_link_num;         /* colo_launcher_link_number() that owns this live room */
static char live_code[16];        /* host's formatted room code (e.g. KQ7-M2D) */
static char live_error[128];      /* last live-hosting error, shown on the Co-op tab */
static int live_public = -1;      /* 1: show this co-op room in the launcher's public lobby */
static int link_wired;            /* launcherlink handlers registered */

/* ---- battles together: state ---- */
typedef struct { u8 waza, slot, pad[2]; u32 a[9]; } Choice;   /* waza: 0 an action, 1 a move, ITEM_CHOICE an item from the bag; pad[0] 1: and it Mega Evolves, 2: as a Z-Move */
#define ITEM_CHOICE 2
#define ITEM_USED 0x80000000u   /* an ITEM_CHOICE's a[8]: the bag used the item on party places (bits 0-5) already, a move's (bits 8-15) */
#define MAX_CHOICES 4
static int battle_wanted;        /* a battle the other game started waits for this player to be free */
static u32 battle_id, battle_seed;
static int battle_here;          /* this game's battle is a together one (seeded), until it ends */
static int battle_started_here;  /* this game started its own (sent it) */
static int battle_induced;       /* the next battle this game starts is the other's */
static int seed_known;           /* the battle's seed has come (the guest's own battle waits for the host's) */
static u32 goto_sent_at;         /* when this game last sent a floor of its own (mp_clock_ms) */
static u32 goto_sent_floor;
#define INFO_SIZE 0x28u
static u8 goto_info[INFO_SIZE]; static int goto_info_set;   /* the other game's floor change's record */
static int following;            /* this game's floor change is the other's (not sent back) */
static int free_frames;          /* field frames this player has been free in a row */
static int replaying;            /* this game plays a floor's scene the other's has played: its changes aren't sent */
static int goto_mark;            /* the runs that came before the other player's floor */
static u8* replay_base;          /* the save as the replay began: what differs from it at the end, the replay made */
static u8* replay_touched;       /* bytes (or flag bitmasks) changed by the other game's mid-scene runs during replay */
static int stream_on;
static int battle_seen;          /* this game's together battle has been seen going */
static int result_cleared;       /* this battle's result has been 0 (XD's fightEncount clears the last battle's only after
                                  * it reads the deck, which can wait on the disc: until then it's the last one's) */
static u32 rng, draws;
static u32 stream_seed;          /* the seed this game's together battle began with: its choices' mark */
static gptr quiet_thread;        /* its draws come from the usual stream: a menu only this game shows */
static gptr my_trainer;
static int recording, hide_slot = -1;
static Choice mine[MAX_CHOICES]; static int nmine;
static u32 turn_out, turn_in, irekae_n;
typedef struct { u32 turn; int n; u32 rng, draws, digest, seed; Choice c[MAX_CHOICES]; } Act;
#define ACT_HEAD 24u   /* turn, n, rng, draws, digest (host/onlinedigest.c: the battle's state as the turn began), seed */
/* The other game's choices (K_ACT) and Pokemon sent in (K_IREKAE), each with its battle's seed, which is that battle's
 * alone. Kept from whenever they come: the second game into a battle (its player was in a menu, a talk or a scene when
 * the first's began, and goes in once free) can have the first's turn 1 choice before its own battle begins. They
 * used to be cleared as a battle began, so that choice was lost: the second game waited for it after its own turn 1,
 * with no menu, and the first waited at turn 2 for the second's. A choice of another battle (one sent as this game's
 * battle ended) is dropped once this game's seed is known (drop_stale). */
static Act acts[8]; static int nacts;
static s32 irekae_got[8]; static u32 irekae_seq[8], irekae_seed[8]; static int nirekae;
static s32 answer_got[8]; static u32 answer_seq[8], answer_seed[8]; static int nanswers;   /* the host's answers (K_ANSWER) */
static u32 asked_n;              /* the battle's questions so far: both games ask the same ones in the same order */
static int asking;               /* host: its player is answering one (colo_netcoop_answered sends it) */
static gptr asking_quiet;        /* the quiet thread as the question began */
static int other_done;           /* the other game's battle is over, or (the guest's) has left it: none of its choices come */
static u32 host_result = NO_RESULT;   /* guest: the host's battle's result (its K_DONE, then its K_END) */
static int host_final;           /* guest: the host's battle is over and what it changed has come (K_END) */
static int done_sent;            /* this game has said its battle has its result (K_DONE) */
static int left_battle;          /* guest: this game's battle parted from the host's and was ended for it */
static int in_encounter;         /* inside a wrapped battle start (fightStartEncount, fightEncount), until it returns */
static u8* battle_base;          /* the save as the battle began: what differs from it at the end, the battle made */
static ColoDigest turn_state;    /* the battle's state as this turn's choices begin (the other game's must be the same) */
static int induced_here;         /* this game's together battle is one it went into because the other's began (no script of
                                  * its own started it: colo_netcoop_start_battle) */
static u32 hold_seed;            /* the battle (its seed) whose other game's player this one waits for, free again, after it */
static u32 free_got_seed;        /* the other game's player is free again after this battle (K_FREE) */
static u32 free_owed_seed;       /* this game's player, once free again, says so (K_FREE) after this battle */
/* A together battle no script of this game's played (it went into the other's, or the other's was over before this
 * player was free): its encounter, seed and result (won), until what the other game's script did after it has come
 * and this player has been free a while (colo_netcoop_battle_starts) */
static u32 done_id, done_seed, done_result; static int done_live, done_frames;
static int again_left = -1; static u32 again_id;   /* (test aid: COLO_COOP_TEST_AGAIN) */

static int debug(void) { static int d = -1; if (d < 0) d = getenv("COLO_COOP_DEBUG") != NULL; return d; }

/* Fast-forward, together: the host's is both games'. The joining game's runs as fast as the host's, whatever its own
 * player presses (host/pad.cpp asks colo_netcoop_fast_forward). With each player's own, one game ran up to ten times
 * as fast as the other, and what co-op leaves to the two games' timing (which door both took, whether a scene is over
 * in the other game before this one arrives, the other player free again after a battle) went the faster game's way
 * far more often than in step: the two games parted. */
extern volatile int colo_fast_forward, colo_fast_forward_tenths;   /* host/pad.cpp */
static u8 fast_forward_now(void) { return colo_fast_forward ? (u8)(colo_fast_forward_tenths > 255 ? 255 : colo_fast_forward_tenths) : 0; }
static int diff_log(void) { static int d = -1; if (d < 0) d = getenv("COLO_MULTIPLAYER_TEST_DIFFS") != NULL; return d; }

static void notice(const char* text)
{
    GXPC_ExtOverlaySet(0, text);
    notice_at = text && *text ? (int)VIGetRetraceCount() : 0;
}

void colo_netcoop_say(const char* text) { notice(text); }   /* (host/pad.cpp) */

static int is_local(u32 off) { for (u32 i = 0; i < sizeof LOCAL / sizeof LOCAL[0]; i++) if (off >= LOCAL[i][0] && off < LOCAL[i][1]) return 1; return 0; }

/* ---- the host's rules ----
 * What a battle's teams and its outcome turn on beside the save (whose randomizer stamp both games have): Difficulty
 * (trainers' levels, evolved and bigger teams, more Shadow Pokemon), the shiny odds, Exp All, Heal after battle (one game
 * healing the party and the other not, the next battle parted on its HP) and Skip move prompt (the battle's questions
 * are the host's to answer: both games must ask the same ones, colo_netcoop_ask). Each player's launcher
 * gives its own game its own, so the host's go to the joining game with the save (K_RULES) and are its own from then on:
 * both games then make the same teams. The Pokemon a game has (packs, later generations) can't be sent: a joining game
 * that has another number of them says so, and its battles follow the host's (below). */
static const char* const RULES[] = { "COLO_DIFFICULTY", "COLO_SMART_TRAINERS", "COLO_SHINY_ODDS", "COLO_EXP_ALL", "COLO_HEAL_AFTER_BATTLE", "COLO_SKIP_MOVE_PROMPT" };
extern u32 colo_randomizer_species(void);           /* host/randomizer.c: the species the game has */
extern void colo_randomizer_rules_changed(void);
extern void colo_shiny_rules_changed(void);         /* host/shiny.c */
extern void colo_exp_all_rules_changed(void);       /* host/gameplay.c */
extern void colo_heal_after_battle_rules_changed(void);   /* host/healafter.c */
extern void colo_skip_move_prompt_rules_changed(void);    /* host/levelmoves.c */

static void set_rule(const char* name, const char* value)
{
#ifdef _WIN32
    char b[160]; snprintf(b, sizeof b, "%s=%s", name, value ? value : ""); _putenv(b);
#else
    if (value && *value) setenv(name, value, 1); else unsetenv(name);
#endif
}

static void send_rules(void)
{
    char text[512]; int n = 0;
    for (u32 i = 0; i < sizeof RULES / sizeof RULES[0]; i++) {
        const char* v = getenv(RULES[i]);
        n += snprintf(text + n, sizeof text - (size_t)n, "%s=%s\n", RULES[i], v ? v : "");
    }
    n += snprintf(text + n, sizeof text - (size_t)n, "species=%u\n", colo_randomizer_species());
    mp_send(-1, K_RULES, text, (size_t)n);
}

static void take_rules(const u8* data, int size)
{
    char text[512];
    const int n = size < (int)sizeof text - 1 ? size : (int)sizeof text - 1;
    memcpy(text, data, (size_t)n); text[n] = 0;
    for (char* line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        const char* value = eq + 1;
        if (!strcmp(line, "species")) {
            const u32 theirs = (u32)strtoul(value, NULL, 10), mine = colo_randomizer_species();
            if (theirs && mine && theirs != mine) {
                colo_log("multiplayer: the host's game has %u Pokemon and this one %u (other packs or generations): battles follow the host's\n", theirs, mine);
                notice("Your Pokemon packs differ from the host's");
            }
            continue;
        }
        for (u32 i = 0; i < sizeof RULES / sizeof RULES[0]; i++) if (!strcmp(line, RULES[i])) {
            const char* was = getenv(RULES[i]);
            if (strcmp(was ? was : "", value)) colo_log("multiplayer: the host's %s (%s), not this game's (%s)\n", RULES[i], *value ? value : "off", was && *was ? was : "off");
            set_rule(RULES[i], value);
        }
    }
    colo_randomizer_rules_changed();
    colo_shiny_rules_changed();
    colo_exp_all_rules_changed();
    colo_heal_after_battle_rules_changed();
    colo_skip_move_prompt_rules_changed();
}

static void start(void)
{
    if (started) return;
    started = 1;
    MpConfig cfg;
    char build[64];
    snprintf(build, sizeof build, "%s-%s", COLO_XD ? "xd" : "colosseum", getenv("COLO_GAME_VERSION") ? getenv("COLO_GAME_VERSION") : "dev");
    const int r = mp_config_from_env(&cfg, build);
    if (r <= 0) {
        if (r < 0) colo_log("multiplayer: %s\n", cfg.address);
        mode = 0;
        return;
    }
    cfg.maxPlayers = 2;
    if (mp_start(&cfg) < 0) {
        char why[256]; mp_link_message(why, sizeof why);
        colo_log("multiplayer: %s\n", why);
        notice(why);
        mode = 0;
        return;
    }
    mode = cfg.role == MP_ROLE_HOST ? 1 : 2;
    const char* code = getenv("COLO_MULTIPLAYER_CODE");   /* the launcher's co-op room (src/coop-relay.js) */
    if (mode == 1 && code && *code) {
        snprintf(live_code, sizeof live_code, "%.15s", code);
        snprintf(code_text, sizeof code_text, "Co-op code: %.12s", live_code);
        notice(code_text);
    }
    if (!shadow) shadow = malloc(BODY_SIZE);
    colo_log("multiplayer: %s (%s)\n", mode == 1 ? "hosting" : "joining", build);
}

/* ---- live hosting from an active singleplayer save (START -> Settings -> Co-op) ---- */
extern int colo_online_enabled(void);
extern int colo_coop_joined(void);
extern int colo_settings_is_open(void);
int colo_netcoop_together(void);

static void stop_session(int notify_launcher)
{
    if (notify_launcher && colo_launcher_linked())
        colo_launcher_send("coop-stop", NULL, 0);
    if (started && mode == 1) mp_stop();
    mode = 0; started = 0; shared = 0; asked = 0;
    pending_goto_set = 0; pending_goto = 0; induced = 0; replaying = 0; following = 0;
    nqueue = 0; battle_wanted = 0; battle_here = 0; battle_started_here = 0; battle_induced = 0;
    seed_known = 0; stream_on = 0; battle_seen = 0; goto_sent_floor = 0; goto_info_set = 0;
    live_opening = 0; live_managed = 0; live_link_num = 0;
    live_code[0] = 0; code_text[0] = 0;
    notice("");
}

static void on_coop_hosted(const char* line, const u8* data, u32 size)
{
    char code_str[16] = {0}, port_str[16] = {0}, build_str[64] = {0}, listed_str[8] = {0};
    colo_launcher_word(line, "code", code_str, sizeof code_str);
    colo_launcher_word(line, "port", port_str, sizeof port_str);
    colo_launcher_word(line, "build", build_str, sizeof build_str);
    if (colo_launcher_word(line, "listed", listed_str, sizeof listed_str))
        live_public = strcmp(listed_str, "0") != 0 ? 1 : 0;
    const long p = strtol(port_str, NULL, 10);
    if (!code_str[0] || p < 1 || p > 65535) {
        live_opening = 0;
        snprintf(live_error, sizeof live_error, "The launcher sent an invalid co-op room.");
        colo_launcher_send("coop-stop", NULL, 0);
        return;
    }
    if (mode == 2 || colo_online_enabled() || colo_coop_joined()) {
        live_opening = 0;
        snprintf(live_error, sizeof live_error, colo_coop_joined()
            ? "Have player 2 leave split-screen first (hold START)."
            : "Online co-op can't be opened right now.");
        colo_launcher_send("coop-stop", NULL, 0);
        return;
    }
    if (mode == 1) stop_session(0);
    MpConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.role = MP_ROLE_HOST;
    cfg.port = (uint16_t)p;
    cfg.timeout = 10.0f;
    cfg.loopback = 1;
    cfg.maxPlayers = 2;
    if (data && size > 0) {
        size_t n = size < sizeof cfg.name - 1 ? size : sizeof cfg.name - 1;
        memcpy(cfg.name, data, n);
        cfg.name[n] = 0;
    } else {
        snprintf(cfg.name, sizeof cfg.name, "Host");
    }
    /* match start()'s build format so a guest launched by the launcher agrees */
    const char* ver = build_str[0] ? build_str : (getenv("COLO_GAME_VERSION") ? getenv("COLO_GAME_VERSION") : "dev");
    snprintf(cfg.build, sizeof cfg.build, "%s-%s", COLO_XD ? "xd" : "colosseum", ver);
    snprintf(cfg.version, sizeof cfg.version, "%s", ver);
    { const char* l = getenv("COLO_LAUNCHER_VERSION"); if (l) snprintf(cfg.launcher, sizeof cfg.launcher, "%s", l); }
    if (mp_start(&cfg) < 0) {
        mp_link_message(live_error, sizeof live_error);
        colo_log("multiplayer: live host failed: %s\n", live_error);
        live_opening = 0;
        colo_launcher_send("coop-stop", NULL, 0);
        return;
    }
    started = 1; mode = 1;
    live_opening = 0; live_managed = 1; live_link_num = colo_launcher_link_number();
    live_error[0] = 0;
    shared = 0; asked = 0; nqueue = 0;
    pending_goto_set = 0; induced = 0; replaying = 0; following = 0;
    last_floor = current_floor();
    if (!shadow) shadow = malloc(BODY_SIZE);
    snprintf(live_code, sizeof live_code, "%.15s", code_str);
    snprintf(code_text, sizeof code_text, "Co-op code: %.12s", live_code);
    if (!colo_settings_is_open()) notice(code_text);
    colo_log("multiplayer: hosting live (%s, code %s, port %u)\n", cfg.build, live_code, cfg.port);
}

static void on_coop_error(const char* line, const u8* data, u32 size)
{
    (void)line;
    live_opening = 0;
    if (data && size > 0) {
        size_t n = size < sizeof live_error - 1 ? size : sizeof live_error - 1;
        memcpy(live_error, data, n);
        live_error[n] = 0;
    } else {
        snprintf(live_error, sizeof live_error, "Could not open a co-op room.");
    }
    colo_log("multiplayer: live host failed: %s\n", live_error);
}

static void on_coop_closed(const char* line, const u8* data, u32 size)
{
    (void)line; (void)data; (void)size;
    if (mode == 1 || live_opening) {
        colo_log("multiplayer: co-op room closed by launcher\n");
        stop_session(0);
    }
}

static void on_coop_listed(const char* line, const u8* data, u32 size)
{
    (void)data; (void)size;
    char listed_str[8] = {0};
    if (colo_launcher_word(line, "listed", listed_str, sizeof listed_str))
        live_public = strcmp(listed_str, "0") != 0 ? 1 : 0;
}

void colo_netcoop_link_frame(void)
{
    if (!link_wired) {
        link_wired = 1;
        colo_launcher_handle("coop-hosted", on_coop_hosted);
        colo_launcher_handle("coop-error", on_coop_error);
        colo_launcher_handle("coop-closed", on_coop_closed);
        colo_launcher_handle("coop-listed", on_coop_listed);
    }
    if ((live_opening || live_managed) && colo_launcher_link_number() != live_link_num) {
        if (live_opening) snprintf(live_error, sizeof live_error, "Lost connection to the launcher.");
        colo_log("multiplayer: launcher link closed, ending live co-op room\n");
        stop_session(0);
    }
    if (mode == 1 && !shared && code_text[0]) {
        if (colo_settings_is_open()) {
            if (notice_at) notice("");
        } else if (!notice_at) {
            notice(code_text);
        }
    }
}

int colo_netcoop_live_state(void)
{
    if (live_opening) return 1;
    if (mode == 2) return 4;
    if (mode == 1) return colo_netcoop_together() ? 3 : 2;
    return 0;
}

int colo_netcoop_public(void)
{
    if (live_public < 0) {
        const char* v = getenv("COLO_MULTIPLAYER_LISTED");
        live_public = v && *v && strcmp(v, "0") ? 1 : 0;
    }
    return live_public;
}

int colo_netcoop_set_public(int on)
{
    live_public = on ? 1 : 0;
    if ((mode == 1 || live_opening) && colo_launcher_linked()) {
        char msg[32];
        snprintf(msg, sizeof msg, "coop-listed listed=%d", live_public);
        if (!colo_launcher_send(msg, NULL, 0)) {
            snprintf(live_error, sizeof live_error, "Could not reach the launcher.");
            return 0;
        }
        colo_log("multiplayer: public lobby %s\n", live_public ? "on" : "off");
    }
    return 1;
}

const char* colo_netcoop_code(void) { return live_code; }
const char* colo_netcoop_error(void) { return live_error; }
void colo_netcoop_peer(char* out, size_t n)
{
    if (!out || !n) return;
    out[0] = 0;
    if (!colo_netcoop_together()) return;
    mp_player_name(mode == 1 ? 1 : 0, out, n);
}

int colo_netcoop_can_host(const char** why)
{
    if (mode == 2) { if (why) *why = "You joined another player's story."; return 0; }
    if (colo_online_enabled()) { if (why) *why = "Online battle is running."; return 0; }
    if (colo_coop_joined()) { if (why) *why = "Have player 2 leave split-screen first (hold START on player 2's controller)."; return 0; }
    if (!colo_launcher_linked()) { if (why) *why = "Start the game from the launcher to host online co-op."; return 0; }
    if (why) *why = NULL;
    return 1;
}

int colo_netcoop_request_host(void)
{
    if (live_opening || mode == 1) return 1;
    const char* why = NULL;
    if (!colo_netcoop_can_host(&why)) {
        if (why) snprintf(live_error, sizeof live_error, "%s", why);
        return 0;
    }
    live_error[0] = 0;
    live_opening = 1;
    live_link_num = colo_launcher_link_number();
    char msg[32];
    snprintf(msg, sizeof msg, "coop-host listed=%d", colo_netcoop_public());
    if (!colo_launcher_send(msg, NULL, 0)) {
        live_opening = 0;
        snprintf(live_error, sizeof live_error, "Could not reach the launcher.");
        return 0;
    }
    colo_log("multiplayer: asked launcher to open a co-op room (listed=%d)\n", colo_netcoop_public());
    return 1;
}

void colo_netcoop_stop_host(void)
{
    if (mode == 1 || live_opening) {
        colo_log("multiplayer: closing co-op room\n");
        live_error[0] = 0;
        stop_session(1);
    }
}

int colo_netcoop_copy_code(void)
{
    if (!live_code[0] || !colo_launcher_linked()) return 0;
    char msg[64];
    snprintf(msg, sizeof msg, "coop-copy code=%s", live_code);
    return colo_launcher_send(msg, NULL, 0);
}

int colo_netcoop_on(void)
{
    if (mode < 0) {
        const char* m = getenv("COLO_MULTIPLAYER");
        mode = m && *m && strcmp(m, "0") ? 3 : 0;   /* 3: wanted, not started yet */
    }
    if (mode == 3) start();
    return mode > 0;
}
int colo_netcoop_guest(void) { return colo_netcoop_on() && mode == 2; }
/* the other player is here (and, for the guest, the game has come) */
int colo_netcoop_together(void) { return colo_netcoop_on() && (mp_players() & 3) == 3 && (mode == 1 ? shared : welcomed); }

/* ---- the save ---- */

static void reset_transient(void)
{
    pending_goto_set = 0; pending_goto = 0; goto_info_set = 0; goto_sent_floor = 0; goto_mark = 0;
    induced = 0; following = 0; replaying = 0; nqueue = 0; nbqueue = 0; ndoors = 0;
    battle_wanted = 0;
    hold_seed = 0; free_owed_seed = 0; done_live = 0;
    if (!battle_here) {
        nacts = 0; nirekae = 0; nanswers = 0;
        battle_id = 0; battle_seed = 0; battle_started_here = 0; battle_induced = 0;
        seed_known = 0; other_done = 0; host_final = 0; host_result = NO_RESULT;
        done_sent = 0; left_battle = 0;
    }
}

static void send_body(void)
{
    const gptr b = body();
    if (!b) return;
    reset_transient();
    send_rules();   /* first: the joining game makes its teams as this one does */
    u8 msg[4 + CHUNK];
    for (u32 off = 0; off < BODY_SIZE; off += CHUNK) {
        const u32 n = BODY_SIZE - off < CHUNK ? BODY_SIZE - off : CHUNK;
        memcpy(msg, &off, 4);
        memcpy(msg + 4, G(b + off), n);
        mp_send(-1, K_SAVE, msg, 4 + n);
    }
    memcpy(shadow, G(b), BODY_SIZE);
    Pose p = local_pose;
    mp_send(-1, K_START, &p, sizeof p);
    shared = 1;
    nqueue = 0;
    colo_log("multiplayer: the game sent to player 2 (floor 0x%x)\n", p.floor);
    notice("Player 2 joined");
}

/* this game's changes since the two last agreed, as runs */
static void send_changes(void)
{
    const gptr b = body();
    if (!b || !shared) return;
    const u8* now = (const u8*)G(b);
    u8 msg[6 + 2 * RUN];
    for (u32 i = 0; i < BODY_SIZE;) {
        if (now[i] == shadow[i] || is_local(i)) { i++; continue; }
        u32 end = i + 1, last = i;
        while (end < BODY_SIZE && end - i < RUN && end - last <= 8) {
            if (now[end] != shadow[end] && !is_local(end)) last = end;
            end++;
        }
        const u32 len = last + 1 - i;
        const u16 l16 = (u16)len;
        memcpy(msg, &i, 4); memcpy(msg + 4, &l16, 2);
        for (u32 k = 0; k < len; k++) msg[6 + k] = is_local(i + k) ? shadow[i + k] : now[i + k];
        memcpy(msg + 6 + len, shadow + i, len);   /* what they were: the bytes that differ are the changes */
        mp_send(-1, free_frames >= SETTLE_FRAMES ? K_DIFF : K_DIFF_SCENE, msg, 6 + 2 * len);
        for (u32 k = 0; k < len; k++) if (!is_local(i + k)) shadow[i + k] = now[i + k];
        if (diff_log()) colo_log("multiplayer: sent %u bytes at 0x%05x @%u\n", len, i, VIGetRetraceCount());
        i = last + 1;
    }
}

static int is_flag(u32 off) { return off >= FLAG_START && off < FLAG_END; }
static u16 be16(const u8* p) { return (u16)((u16)p[0] << 8 | p[1]); }
static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void put_be16(u8* p, u16 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static void put_be32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u32 fnv1a(const u8* p, size_t n) { u32 h = 0x811C9DC5u; for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x01000193u; return h; }

/* Merge one bag pocket's slots overlapped by a based diff D. When both players concurrently pick up two different items
 * (e.g. Key Items like Shadow Lab DNA samples or chests) into the same empty slot, keep the host's item in that slot
 * and rescue the guest's item into the first free slot so neither item is lost while both pickup flags stay set.
 * Returns nonzero if a conflict/merge modified the pocket. */
static int merge_pocket(const Pocket* p, const Diff* d, u32 len, u8* now, u8* sh, u32* kept)
{
    const u32 p_end = p->off + (u32)p->slots * 4u;
    const u32 d_end = d->off + len;
    if (d->off >= p_end || d_end <= p->off) return 0;
    const u32 s_first = d->off > p->off ? (d->off - p->off) / 4u : 0u;
    const u32 s_last = d_end < p_end ? (d_end - p->off + 3u) / 4u : (u32)p->slots;
    u16 rescued_id[64], rescued_qty[64];
    int nrescued = 0;
    int merged_any = 0;
    for (u32 s = s_first; s < s_last && s < p->slots; s++) {
        const u32 at = p->off + s * 4u;
        u8 base_b[4], loc_b[4], rem_b[4];
        for (u32 j = 0; j < 4; j++) {
            loc_b[j] = now[at + j];
            if (at + j >= d->off && at + j < d_end && !is_local(at + j)) {
                base_b[j] = d->base[at + j - d->off];
                rem_b[j] = d->data[at + j - d->off];
            } else {
                base_b[j] = loc_b[j];
                rem_b[j] = loc_b[j];
            }
        }
        const u16 base_id = be16(base_b), base_qty = be16(base_b + 2);
        const u16 loc_id = be16(loc_b), loc_qty = be16(loc_b + 2);
        const u16 rem_id = be16(rem_b), rem_qty = be16(rem_b + 2);
        if (rem_id == base_id && rem_qty == base_qty) continue;
        if (loc_id == base_id && loc_qty == base_qty) {
            memcpy(now + at, rem_b, 4);
            memcpy(sh + at, rem_b, 4);
            continue;
        }
        if (loc_id == rem_id && loc_qty == rem_qty) {
            memcpy(sh + at, rem_b, 4);
            continue;
        }
        /* Both games modified this bag slot concurrently */
        merged_any = 1;
        if (loc_id != 0 && loc_id == rem_id) {
            u16 qty;
            if (p->unique) qty = 1;
            else {
                const s32 bq = base_id == loc_id ? (s32)base_qty : 0;
                s32 q = bq + ((s32)loc_qty - bq) + ((s32)rem_qty - bq);
                if (q < 0) q = 0;
                if (q > (s32)p->max_qty) q = (s32)p->max_qty;
                qty = (u16)q;
            }
            put_be16(now + at, qty ? loc_id : 0);
            put_be16(now + at + 2, qty);
            memcpy(sh + at, rem_b, 4);
            if (be16(now + at) != rem_id || be16(now + at + 2) != rem_qty) (*kept) += 4;
        } else if (loc_id != 0 && rem_id != 0) {
            /* Different items placed in the same slot: host's stays in slot s, guest's is rescued in pass 2 */
            const u16 host_id = mode == 1 ? loc_id : rem_id, host_qty = mode == 1 ? loc_qty : rem_qty;
            const u16 guest_id = mode == 1 ? rem_id : loc_id, guest_qty = mode == 1 ? rem_qty : loc_qty;
            put_be16(now + at, host_id);
            put_be16(now + at + 2, host_qty);
            memcpy(sh + at, rem_b, 4);
            if (mode == 1) (*kept) += 4;
            if (nrescued < 64) { rescued_id[nrescued] = guest_id; rescued_qty[nrescued] = guest_qty; nrescued++; }
        } else if (mode == 1) {
            memcpy(sh + at, rem_b, 4);
            (*kept) += 4;
        } else {
            memcpy(now + at, rem_b, 4);
            memcpy(sh + at, rem_b, 4);
        }
    }
    /* Pass 2: place rescued items into an existing stack or the first empty slot (leaving shadow untouched so it syncs) */
    for (int r = 0; r < nrescued; r++) {
        const u16 id = rescued_id[r], qty = rescued_qty[r];
        if (!id || !qty) continue;
        int placed = 0;
        for (u32 s = 0; s < p->slots; s++) {
            const u32 at = p->off + s * 4u;
            if (be16(now + at) == id) {
                if (!p->unique) {
                    u32 q = (u32)be16(now + at + 2) + qty;
                    if (q > p->max_qty) q = p->max_qty;
                    put_be16(now + at + 2, (u16)q);
                }
                placed = 1;
                break;
            }
        }
        if (placed) continue;
        for (u32 s = 0; s < p->slots; s++) {
            const u32 at = p->off + s * 4u;
            if (be16(now + at) == 0) {
                put_be16(now + at, id);
                put_be16(now + at + 2, qty);
                if (debug()) colo_log("multiplayer: rescued colliding bag item %u (x%u) into slot %u at 0x%05x\n", id, qty, s, at);
                break;
            }
        }
    }
    return merged_any;
}

static void sync_items_block_after_merge(u8* now)
{
    u8* blk = now + ITEMS_BLOCK_AT;
    if (be32(blk) != 0x4349544Du || be32(blk + 4) != ((1u << 16) | ITEMS_SLOTS)) return;
    const u8* retail = now + POCKETS[0].off;
    put_be32(blk + 8, fnv1a(retail, ITEMS_RETAIL * 4u));
    put_be32(blk + 12, fnv1a(blk, 12u));
}

static int in_any_pocket(u32 off)
{
    for (u32 i = 0; i < sizeof POCKETS / sizeof POCKETS[0]; i++)
        if (off >= POCKETS[i].off && off < POCKETS[i].off + (u32)POCKETS[i].slots * 4u) return 1;
    return 0;
}

static void take(const Diff* d)
{
    const gptr b = body();
    if (!b || d->off >= BODY_SIZE) return;
    const u32 len = d->off + d->len > BODY_SIZE ? BODY_SIZE - d->off : d->len;
    u8* now = (u8*)G(b);
    u32 kept = 0;
    int items_merged = 0;
    if (d->based) {
        for (u32 i = 0; i < sizeof POCKETS / sizeof POCKETS[0]; i++)
            if (merge_pocket(&POCKETS[i], d, len, now, shadow, &kept)) items_merged |= POCKETS[i].is_items;
    }
    for (u32 k = 0; k < len; k++) {
        const u32 at = d->off + k;
        if (is_local(at)) continue;
        if (d->based && in_any_pocket(at)) continue;
        if (d->based && d->data[k] == d->base[k]) continue;   /* not a change of theirs: a gap in the run */
        if (d->based && is_flag(at)) {
            /* Story/event flags are bit-packed 8 per byte: 3-way bitwise merge preserves disjoint flag edits made by
             * both players in the same byte (e.g. Windmill Gear quest flags 0x403/0x404/0x407 or nearby pickup flags). */
            const u8 base = d->base[k];
            const u8 local_diff = (u8)(now[at] ^ base);
            const u8 remote_diff = (u8)(d->data[k] ^ base);
            const u8 merged = (u8)(base ^ (local_diff | remote_diff));
            now[at] = merged;
            shadow[at] = d->data[k];
            if (merged != d->data[k]) kept++;
            continue;
        }
        if (mode == 1 && d->based && now[at] != d->base[k] && now[at] != d->data[k]) {
            /* both games changed it: the host's stands, and goes to the other game again (its shadow as theirs) */
            shadow[at] = d->data[k];
            kept++;
            continue;
        }
        now[at] = d->data[k];
        shadow[at] = d->data[k];
    }
    if (items_merged || (d->off < ITEMS_BLOCK_AT + 0x10u && d->off + len > ITEMS_BLOCK_AT)) sync_items_block_after_merge(now);
    if (diff_log()) colo_log("multiplayer: took %u bytes at 0x%05x @%u\n", len, d->off, VIGetRetraceCount());
    if (kept && debug()) colo_log("multiplayer: %u bytes at 0x%05x the other game changed from what this one has: this one's stand\n", kept, d->off);
}

static Diff* push(Diff** q, int* n, int* cap)
{
    if (*n == *cap) {
        *cap = *cap ? *cap * 2 : 64;
        *q = realloc(*q, (size_t)*cap * sizeof **q);
    }
    return &(*q)[(*n)++];
}

static void enqueue(const u8* data, u16 size, int scene)
{
    if (size < 6) return;
    Diff* d = push(&queue, &nqueue, &capqueue);
    d->scene = (u8)scene; d->during = 0;
    memcpy(&d->off, data, 4); memcpy(&d->len, data + 4, 2);
    if (d->len > CHUNK) d->len = CHUNK;
    d->based = size >= 6 + 2 * (u32)d->len;
    if (d->len > size - 6) d->len = size - 6;
    memcpy(d->data, data + 6, d->len);
    if (d->based) memcpy(d->base, data + 6 + d->len, d->len);
}

/* ---- events ---- */

static void poll(void)
{
    if (in_poll) return;
    in_poll = 1;
    static MpEvent ev;
    while (mp_poll_event(&ev)) {
        switch (ev.type) {
        case MP_EV_CONNECTED: colo_log("multiplayer: joined as player 2\n"); break;
        case MP_EV_FAILED: {
            char why[256]; mp_link_message(why, sizeof why);
            colo_log("multiplayer: %s\n", why);
            notice(why);
            break;
        }
        case MP_EV_PLAYER_JOINED: colo_log("multiplayer: %s joined\n", ev.name[0] ? ev.name : "player 2"); break;
        case MP_EV_PLAYER_LEFT:
            colo_log("multiplayer: player %d left\n", ev.slot + 1);
            notice(mode == 1 ? "Player 2 left" : "The host left");
            shared = 0; asked = 0;
            reset_transient();
            break;
        case MP_EV_MESSAGE:
            if (ev.kind == K_ASK && mode == 1) { asked = 1; colo_log("multiplayer: player 2 asks for the game\n"); }
            else if (ev.kind == K_SAVE && mode == 2 && ev.size > 4) {
                u32 off; memcpy(&off, ev.data, 4);
                if (!incoming) incoming = calloc(1, BODY_SIZE);
                if (off < BODY_SIZE) {
                    const u32 n = (u32)ev.size - 4 > BODY_SIZE - off ? BODY_SIZE - off : (u32)ev.size - 4;
                    memcpy(incoming + off, ev.data + 4, n);
                    incoming_got += n;
                }
            } else if (ev.kind == K_START && mode == 2 && ev.size >= sizeof(Pose)) {
                memcpy(&welcome, ev.data, sizeof welcome);
                welcomed = 1;
            } else if (ev.kind == K_GOTO && (shared || welcomed) && ev.size >= 4) {
                u32 f; memcpy(&f, ev.data, 4);
                if (mode == 1 && goto_sent_floor && f != goto_sent_floor && mp_clock_ms() - goto_sent_at < 3000) {
                    /* both went somewhere at once: the guest comes to the host's floor (sent already) */
                    if (debug()) colo_log("multiplayer: the other player went to floor 0x%x as this game went to 0x%x: theirs follows\n", f, goto_sent_floor);
                } else {
                    pending_goto = f;
                    pending_goto_set = 1;
                    goto_mark = nqueue;
                    goto_info_set = ev.size >= 4 + (int)INFO_SIZE;
                    if (goto_info_set) memcpy(goto_info, ev.data + 4, INFO_SIZE);
                    if (debug()) colo_log("multiplayer: the other player went to floor 0x%x\n", pending_goto);
                }
            } else if ((ev.kind == K_DIFF || ev.kind == K_DIFF_SCENE) && (shared || welcomed)) {
                enqueue(ev.data, ev.size, ev.kind == K_DIFF_SCENE);
                if (replaying && nqueue) queue[nqueue - 1].during = 1;
            } else if (ev.kind == K_DOOR && (shared || welcomed) && ev.size >= 9) {
                u32 fl, idx; u8 open = ev.data[8];
                memcpy(&fl, ev.data, 4); memcpy(&idx, ev.data + 4, 4);
                int slot = -1;
                for (int i = 0; i < ndoors; i++) if (doors[i].floor == fl && doors[i].index == idx) { slot = i; break; }
                if (slot < 0 && ndoors < 32) slot = ndoors++;
                if (slot >= 0) { doors[slot].floor = fl; doors[slot].index = idx; doors[slot].open = open; }
                if (debug()) colo_log("multiplayer: the other player %s door %u on floor 0x%x\n", open ? "opened" : "closed", idx, fl);
            }
            else if (ev.kind == K_BATTLE && (shared || welcomed) && ev.size >= 8) {
                u32 id, seed; memcpy(&id, ev.data, 4); memcpy(&seed, ev.data + 4, 4);
                if (mode == 1) {
                    /* the guest's battle: the host's seed for it, and the host goes into it unless it's in it already */
                    if (!(battle_here && battle_id == id)) {
                        battle_id = id;
                        battle_seed = mp_clock_ms() * 2654435761u ^ (id << 16) ^ 0x9E3779B9u;
                        battle_wanted = !battle_here;
                    }
                    u8 msg[8]; memcpy(msg, &battle_id, 4); memcpy(msg + 4, &battle_seed, 4);
                    mp_send(-1, K_BATTLE, msg, 8);
                    colo_log("multiplayer: the other player's battle (encounter %u), seed %08x%s\n", id, battle_seed, battle_wanted ? "" : " (in it already)");
                } else if (battle_here && battle_id == id && !seed_known) {
                    battle_seed = seed; seed_known = 1;   /* the guest's own battle: its seed from the host */
                    colo_log("multiplayer: battle %u's seed from the host, %08x\n", id, seed);
                } else if (!battle_here) {
                    battle_id = id; battle_seed = seed; battle_wanted = 1;
                    colo_log("multiplayer: the other player's battle (encounter %u) @%u\n", battle_id, VIGetRetraceCount());
                }
            } else if (ev.kind == K_ACT && ev.size >= (int)ACT_HEAD && nacts < 8) {
                Act* a = &acts[nacts++];
                memcpy(&a->turn, ev.data, 4); memcpy(&a->n, ev.data + 4, 4);
                memcpy(&a->rng, ev.data + 8, 4); memcpy(&a->draws, ev.data + 12, 4); memcpy(&a->digest, ev.data + 16, 4);
                memcpy(&a->seed, ev.data + 20, 4);
                if (a->n < 0 || a->n > MAX_CHOICES) a->n = 0;
                if ((u32)ev.size < ACT_HEAD + a->n * sizeof(Choice)) a->n = 0;
                memcpy(a->c, ev.data + ACT_HEAD, (size_t)a->n * sizeof(Choice));
            } else if (ev.kind == K_IREKAE && ev.size >= 12 && nirekae < 8) {
                memcpy(&irekae_seq[nirekae], ev.data, 4); memcpy(&irekae_got[nirekae], ev.data + 4, 4);
                memcpy(&irekae_seed[nirekae], ev.data + 8, 4);
                nirekae++;
            } else if (ev.kind == K_ANSWER && mode == 2 && ev.size >= 12 && nanswers < 8) {
                memcpy(&answer_seq[nanswers], ev.data, 4); memcpy(&answer_got[nanswers], ev.data + 4, 4);
                memcpy(&answer_seed[nanswers], ev.data + 8, 4);
                nanswers++;
            } else if (ev.kind == K_DONE && ev.size >= 8) {
                u32 id, result; memcpy(&id, ev.data, 4); memcpy(&result, ev.data + 4, 4);
                if (battle_here && id == battle_id && !other_done) {
                    other_done = 1;
                    if (mode == 2 && host_result == NO_RESULT) host_result = result;
                    colo_log("multiplayer: the other player's battle %u %s\n", id, result == NO_RESULT ? "has left this one's: this player chooses for both" : "has its result");
                }
            } else if (ev.kind == K_DIFF_BATTLE && mode == 2 && ev.size >= 6) {
                Diff* d = push(&bqueue, &nbqueue, &capbqueue);
                d->scene = 0; d->during = 0; d->based = 0;
                memcpy(&d->off, ev.data, 4); memcpy(&d->len, ev.data + 4, 2);
                if (d->len > CHUNK) d->len = CHUNK;
                if (d->len > ev.size - 6) d->len = (u16)(ev.size - 6);
                memcpy(d->data, ev.data + 6, d->len);
            } else if (ev.kind == K_END && mode == 2 && ev.size >= 8) {
                u32 id, result; memcpy(&id, ev.data, 4); memcpy(&result, ev.data + 4, 4);
                if (battle_here && id == battle_id) {
                    host_result = result; host_final = 1; other_done = 1;
                    colo_log("multiplayer: the host's battle %u is over (result %u, %d runs)\n", id, result, nbqueue);
                } else {
                    /* a battle this game isn't in: what it changed goes in as the rest does */
                    if (battle_wanted && id == battle_id) {
                        battle_wanted = 0;
                        if (result == 2) { done_id = id; done_seed = battle_seed; done_result = result; done_live = 1; done_frames = 0; }
                    }
                    for (int i = 0; i < nbqueue; i++) *push(&queue, &nqueue, &capqueue) = bqueue[i];
                    nbqueue = 0;
                    colo_log("multiplayer: the host's battle %u, which this game wasn't in, is over\n", id);
                }
            } else if (ev.kind == K_RULES && mode == 2) {
                take_rules(ev.data, ev.size);
            } else if (ev.kind == K_FREE && ev.size >= 4) {
                memcpy(&free_got_seed, ev.data, 4);
                if (debug()) colo_log("multiplayer: the other player is free again after battle %08x @%u\n", free_got_seed, VIGetRetraceCount());
            }
            break;
        default: break;
        }
    }
    in_poll = 0;
}

/* ---- the joining game's title ---- */

/* from each game's title hook: 1 when this game joins (it then never shows the title) */
int colo_netcoop_title(void)
{
    if (!colo_netcoop_guest()) return 0;
    notice("Joining...");
    colo_log("multiplayer: the title waits for the host's game\n");
    int asked_for = 0;
    while (!welcomed || incoming_got < BODY_SIZE) {
        poll();
        if (mp_link() == MP_LINK_FAILED) { char why[256]; mp_link_message(why, sizeof why); notice(why); }
        if (!asked_for && mp_link() == MP_LINK_CONNECTED && mp_local_slot() > 0) {
            asked_for = 1;
            mp_send(-1, K_ASK, "", 0);
            colo_log("multiplayer: asked the host for the game\n");
            notice("Waiting for the host's game...");
        }
        static u32 told;
        if (incoming_got / 16384 != told) { told = incoming_got / 16384; if (debug()) colo_log("multiplayer: %u of %u bytes of the host's game @%u\n", incoming_got, BODY_SIZE, VIGetRetraceCount()); }
        yield();
    }
#if COLO_XD
    if (!body()) savedataCreate(0, 0);   /* what a title with no memory card makes */
#endif
    const gptr b = body();
    if (!b) { colo_log("multiplayer: no save in use to take the host's game\n"); notice("Couldn't take the host's game"); for (;;) yield(); }
    u8* now = (u8*)G(b);
    for (u32 i = 0; i < BODY_SIZE; i++) if (!is_local(i)) now[i] = incoming[i];
    memcpy(shadow, now, BODY_SIZE);
    free(incoming); incoming = NULL;
    shared = 1;
    induced = 1;
    pending_goto_set = 0;
    colo_log("multiplayer: the host's game taken, to floor 0x%x\n", welcome.floor);
    notice("");
    following = 1;
    floorLink(welcome.floor, 0);
    following = 0;
    for (;;) {
        yield();
    }
}

/* ---- each field frame ---- */

static int with_other(void);
static void take(const Diff* d);

/* what this game's save has now, taken as agreed: not sent */
static void absorb(void)
{
    if (!body() || !shared) return;
    const u8* now = (const u8*)G(body());
    for (u32 i = 0; i < BODY_SIZE; i++) if (!is_local(i)) shadow[i] = now[i];
}

/* host: what its battle changed in the save (against the save as it began), as runs the guest takes at its battle's end */
static u32 send_battle_changes(void)
{
    const gptr b = body();
    if (!b || !battle_base) return 0;
    const u8* now = (const u8*)G(b);
    u8 msg[6 + CHUNK];
    u32 sent = 0;
    for (u32 i = 0; i < BODY_SIZE;) {
        if (now[i] == battle_base[i] || is_local(i)) { i++; continue; }
        u32 end = i + 1, last = i;
        while (end < BODY_SIZE && end - i < CHUNK && end - last <= 8) {
            if (now[end] != battle_base[end] && !is_local(end)) last = end;
            end++;
        }
        const u32 len = last + 1 - i;
        const u16 l16 = (u16)len;
        memcpy(msg, &i, 4); memcpy(msg + 4, &l16, 2);
        for (u32 k = 0; k < len; k++) msg[6 + k] = is_local(i + k) ? battle_base[i + k] : now[i + k];
        mp_send(-1, K_DIFF_BATTLE, msg, 6 + len);
        for (u32 k = 0; k < len; k++) if (!is_local(i + k)) shadow[i + k] = now[i + k];
        sent += len;
        i = last + 1;
    }
    return sent;
}

/* A together battle is over: right as the battle's start returns (each game's fightStartEncount or fightEncount wrap),
 * before the scene after it. The host's battle is the battle: what it changed in the save (the party, a Pokemon
 * snagged or caught, items, money, a loss's way back) goes to the guest (K_DIFF_BATTLE) with its result (K_END), and
 * the guest's game, once it has them, puts back what its own battle changed and takes the host's in its place, with
 * the host's result for what comes after (the battle's start returns it, and the story's script goes on from it). In
 * step, the two battles changed the same; parted (below), the host's is what happened. What the scene after it
 * changes is sent as usual. RESULT is the battle start's own; the one to return comes back. */
static int ending;   /* inside colo_netcoop_battle_ends' wait */
static u32 body_hash(void)   /* (for the log: both games' saves after a battle, which should agree) */
{
    if (!body()) return 0;
    const u8* now = (const u8*)G(body());
    u32 h = 2166136261u;
    for (u32 i = 0; i < BODY_SIZE; i++) if (!is_local(i)) h = (h ^ now[i]) * 16777619u;
    return h;
}
u32 colo_netcoop_battle_ends(u32 result)
{
    in_encounter = 0;
    if (!battle_here || ending) return result;
    battle_seen = 0;
    if (mode == 1 && shared && with_other()) {
        const u32 sent = send_battle_changes();
        u8 msg[8]; const u32 r = battle_result();
        memcpy(msg, &battle_id, 4); memcpy(msg + 4, &r, 4);
        mp_send(-1, K_END, msg, 8);
        colo_log("multiplayer: battle %u is over here (result %u): %u bytes it changed go to the other player\n", battle_id, r, sent);
    } else if (mode == 2 && shared && body() && battle_base) {
        ending = 1;
        const u32 since = mp_clock_ms();
        if (!host_final && with_other()) {
            notice("Waiting for the host's battle...");
            colo_log("multiplayer: battle %u is over here: waiting for the host's\n", battle_id);
        }
        /* (a host whose battle has its result but sends no end in two minutes has gone wrong: this game's own stands) */
        while (!host_final && with_other() && !(other_done && mp_clock_ms() - since > 120000)) { poll(); yield(); }
        notice("");
        ending = 0;
        if (host_final) {
            u8* now = (u8*)G(body());
            u32 undone = 0;
            for (u32 i = 0; i < BODY_SIZE; i++) if (!is_local(i) && now[i] != battle_base[i]) { now[i] = battle_base[i]; undone++; }
            for (int i = 0; i < nbqueue; i++) take(&bqueue[i]);
            colo_log("multiplayer: battle %u follows the host's: result %u (here %u), %u bytes of this game's battle put back, %d runs of the host's taken\n",
                     battle_id, host_result, result, undone, nbqueue);
            nbqueue = 0;
            if (host_result != NO_RESULT) { set_battle_result(host_result); result = host_result; }
        } else {
            colo_log("multiplayer: battle %u: the host's outcome didn't come: this game's own stands\n", battle_id);
            absorb();
        }
    } else absorb();
    if (debug() && shared) colo_log("multiplayer: the save after battle %u: %08x\n", battle_id, body_hash());
    /* What the other game's script does after the battle (a trainer's flag that says they're beaten, their words, a
     * scene) is sent once its player is free again (K_FREE after it). A game that went into the other's battle has no
     * script of its own for it, and its player would be free at once, with none of that: walking on, they met the
     * trainer again (who hadn't been beaten here, so the battle began a second time, for both), or went on with the
     * story a step behind. That player waits for the other (colo_netcoop_field). */
    if (shared && with_other()) {
        free_owed_seed = stream_seed;
        hold_seed = induced_here ? stream_seed : 0;
    }
    /* That player's game still has the trainer as they were before the battle until the other game's changes come (the
     * flag that says they're beaten comes after their words), and its own script can meet them again in the meantime:
     * the trainer who sees the player, the place they step on, a talk. The battle isn't played again then
     * (colo_netcoop_battle_starts). */
    if (induced_here && shared && with_other() && result == 2) { done_id = battle_id; done_seed = stream_seed; done_result = result; done_live = 1; done_frames = 0; }
    if (induced_here && getenv("COLO_COOP_TEST_AGAIN")) { again_left = atoi(getenv("COLO_COOP_TEST_AGAIN")); again_id = battle_id; }
    induced_here = 0;
    battle_here = 0; stream_on = 0; quiet_thread = 0; my_trainer = 0; hide_slot = -1; seed_known = 0; battle_started_here = 0;
    left_battle = 0; other_done = 0; host_final = 0; host_result = NO_RESULT; done_sent = 0; nbqueue = 0;
    if (debug()) colo_log("multiplayer: the battle together is over (%u draws)\n", draws);
    return result;
}

/* fightFloorIsGcHeroWin (wrapped, each game's): whether the player's side won RESULT. The guest's battle, once it has
 * a result of its own, has the host's instead (waiting for it if the host's battle goes on): a loss the host didn't
 * have takes nobody back to a Pokemon Center, and one the host had takes both. */
u32 colo_netcoop_follow_result(u32 result)
{
    if (mode != 2 || !battle_here || !result || !shared) return result;
    if (host_result == NO_RESULT && with_other() && !ending) {
        ending = 1;
        notice("Waiting for the host's battle...");
        colo_log("multiplayer: battle %u has a result here (%u): waiting for the host's\n", battle_id, result);
        while (host_result == NO_RESULT && !host_final && with_other()) { poll(); yield(); }
        notice("");
        ending = 0;
    }
    return host_result != NO_RESULT ? host_result : result;
}

/* guest: this game's battle has parted from the host's (or the host's is over while this one goes on). The host
 * chooses for both from now on (K_DONE); this game's battle waits where it is for the host's result and then ends with
 * it, as a battle ends that has one (won, lost, ran), and what the host's battle did comes at its end
 * (colo_netcoop_battle_ends). 1 once it has the host's result; 0 when the host has gone, and this battle goes on alone. */
static int follow_host_battle(const char* why)
{
    if (!left_battle) {
        left_battle = 1;
        u8 msg[8]; const u32 none = NO_RESULT;
        memcpy(msg, &battle_id, 4); memcpy(msg + 4, &none, 4);
        mp_send(-1, K_DONE, msg, 8);
        done_sent = 1;
        colo_log("multiplayer: battle %u leaves the host's (%s): it waits for the host's result\n", battle_id, why);
    }
    if (host_result == NO_RESULT && with_other()) {
        notice("Following the host's battle...");
        while (host_result == NO_RESULT && !host_final && with_other()) { poll(); yield(); }
        notice("");
    }
    if (host_result == NO_RESULT) { colo_log("multiplayer: the host has gone: battle %u goes on here\n", battle_id); return 0; }
    if (battle_result() == 0) set_battle_result(host_result);
    colo_log("multiplayer: battle %u ends here with the host's result (%u)\n", battle_id, host_result);
    return 1;
}


/* the coop modules' field hooks, before the hero moves: this player's pose, and whether they're free in the field */
int colo_netcoop_remote(u32* floor, f32* pos, f32* rot, int* hero, int* flags);
static u32 field_at;              /* the retrace of this game's last field frame */
static int test_busy(int free)   /* (test aids: COLO_COOP_TEST_BUSY, COLO_COOP_TEST_SWAP) */
{
    static const char* busy = (const char*)1; if (busy == (const char*)1) busy = getenv("COLO_COOP_TEST_BUSY");
    static long swap_at = -2; if (swap_at == -2) swap_at = getenv("COLO_COOP_TEST_SWAP") ? atol(getenv("COLO_COOP_TEST_SWAP")) : -1;
    const u32 now = VIGetRetraceCount();
    if (swap_at >= 0 && now >= (u32)swap_at && shared) {
        swap_at = -1;
#if COLO_XD
        extern gptr heroBiosGetPokemonPtr(gptr hero, u16 index);
        const gptr hero = savedataGetStatus(0, 2), a = hero ? heroBiosGetPokemonPtr(hero, 0) : 0, b = hero ? heroBiosGetPokemonPtr(hero, 1) : 0;
        enum { SIZE = 0xC4 };
#else
        const gptr a = 0, b = 0; enum { SIZE = 1 };
#endif
        if (a && b) { u8 t[SIZE]; memcpy(t, G(a), SIZE); memcpy(G(a), G(b), SIZE); memcpy(G(b), t, SIZE); }
        colo_log("multiplayer: test: the party's first two Pokemon swapped @%u%s\n", now, a && b ? "" : " (not in this game)");
    }
    static long hurt_at = -2; if (hurt_at == -2) hurt_at = getenv("COLO_COOP_TEST_HURT") ? atol(getenv("COLO_COOP_TEST_HURT")) : -1;
    if (hurt_at >= 0 && now >= (u32)hurt_at && shared) {
        hurt_at = -1;
#if COLO_XD
        extern gptr heroBiosGetPokemonPtr(gptr hero, u16 index);
        extern void pokemon_SetHp(gptr pokemon, u32 hp);
        const gptr hero = savedataGetStatus(0, 2), p = hero ? heroBiosGetPokemonPtr(hero, 0) : 0;
        const char* c = strchr(getenv("COLO_COOP_TEST_HURT"), ':');
        if (p && c) pokemon_SetHp(p, atoi(c + 1));
        colo_log("multiplayer: test: the party's first Pokemon has %s HP @%u\n", c ? c + 1 : "?", now);
#endif
    }
    if (busy && strchr(busy, ':') && now >= (u32)atol(busy) && now < (u32)atol(strchr(busy, ':') + 1)) return 0;
    return free;
}
void colo_netcoop_field(int free, const f32* pos, f32 rot, int hero, int battle, f32 speed)
{
    if (!colo_netcoop_on()) return;
    free = test_busy(free);
    field_at = VIGetRetraceCount();
    poll();
    const int alone = mode == 1 && !shared && code_text[0] && !colo_settings_is_open();
    if (notice_at && (int)VIGetRetraceCount() - notice_at > 180 && !alone) notice("");
    if (alone && !notice_at) notice(code_text);
    local_pose.version = POSE_VERSION;
    local_pose.hero = (u8)hero;
    free_frames = free && !battle ? free_frames + 1 : 0;
    local_pose.flags = (u8)((free ? 1 : 0) | (battle ? 2 : 0) | (free_frames >= SETTLE_FRAMES ? SETTLED : 0));
    local_pose.floor = current_floor();
    memcpy(local_pose.pos, pos, sizeof local_pose.pos);
    local_pose.rot = rot;
    local_pose.speed = free ? speed : 0.0f;
    local_pose.ff = fast_forward_now();
    { static u32 n; if (debug() && speed != 0.0f && n++ % 60 == 0) colo_log("multiplayer: walking at %.3f @%u\n", speed, VIGetRetraceCount()); }
    mp_set_local_state(&local_pose, sizeof local_pose);
    if (mode == 1 && asked && !shared && free) send_body();
    if (battle && battle_here) battle_seen = 1;
    if (!battle && battle_here && battle_seen && !in_encounter) colo_netcoop_battle_ends(0);   /* (the start's wrap does it as it returns) */
    if (free && !battle && shared && (ending || (hold_seed && free_got_seed != hold_seed))) {
        /* A battle this game went into because the other's began was started in a thread of its own (no script of this
         * game's holds the player), so the player is free as the field comes back: they stand where they are while
         * this game's battle start waits for the host's outcome (ending), and, the battle over, until the other player is
         * free again (K_FREE): their script's flags and the rest have come by then (below, as the queue is taken). */
        notice(mode == 1 ? "Waiting for player 2..." : "Waiting for the host...");
        colo_log("multiplayer: this player waits for the other's after battle %08x @%u\n", hold_seed ? hold_seed : stream_seed, VIGetRetraceCount());
        while (ending && with_other()) { poll(); yield(); }
        if (hold_seed && free_got_seed != hold_seed) notice(mode == 1 ? "Waiting for player 2..." : "Waiting for the host...");
        const u32 since = mp_clock_ms();
        while (hold_seed && free_got_seed != hold_seed && with_other() && !battle_wanted && mp_clock_ms() - since < 60000) { poll(); yield(); }
        colo_log("multiplayer: this player goes on (%s) @%u\n", !hold_seed || free_got_seed == hold_seed ? "the other is free" :
                 battle_wanted ? "the other's next battle" : !with_other() ? "the other has gone" : "a minute has passed", VIGetRetraceCount());
        hold_seed = 0;
        notice("");
        free_frames = 0;
        /* (on, in this field frame: what came meanwhile goes in below, before the hero moves. Left to the next one, the
         * hero moved a frame with the trainer not beaten here: a talk then was the battle again) */
    }
    if (again_left >= 0 && free && !battle && shared && again_left-- == 0) {
        extern void colo_netcoop_start_battle(u32 id);
        colo_log("multiplayer: test: battle %u again, as this game's own @%u\n", again_id, VIGetRetraceCount());
        colo_netcoop_start_battle(again_id);
    }
    if (!free || battle || !shared) return;
    if (pending_goto_set) {   /* first: the other player's floor, before what came after it */
        pending_goto_set = 0;
        if (pending_goto && pending_goto != local_pose.floor) {
            u32 f; f32 p[3], r; int h, fl;
            const int done_there = colo_netcoop_remote(&f, p, &r, &h, &fl) && f == pending_goto && (fl & SETTLED);
            if (done_there) {   /* they're done there: arrive with all of it, its scene not to be played again */
                for (int i = 0; i < nqueue; i++) take(&queue[i]);
                nqueue = 0;
            } else {   /* what came before the floor (the way there's changes) goes in; what came after waits */
                int keep = 0;
                for (int i = 0; i < nqueue; i++) {
                    if (i < goto_mark) take(&queue[i]);
                    else { queue[keep] = queue[i]; queue[keep].during = 1; keep++; }
                }
                nqueue = keep;
            }
            /* What this player did while the other went (a menu's: the party put in another order, an item used) goes
             * to the other game before this one follows. Not yet sent (it changed while the player wasn't free), it would
             * be taken at the replay's end as the replay's own, kept here and never sent: the party in another order in
             * each game, and the next battle parted at once (one game sent out a Pokemon the other didn't). */
            if (!replaying) send_changes();
            colo_log("multiplayer: to floor 0x%x, where the other player is%s @%u\n", pending_goto, done_there ? "" : " (its scene plays here too)", VIGetRetraceCount());
            induced = 1;
            replaying = !done_there;
            if (replaying && body()) {
                if (!replay_base) replay_base = malloc(BODY_SIZE);
                if (!replay_touched) replay_touched = malloc(BODY_SIZE);
                memcpy(replay_base, G(body()), BODY_SIZE);
                memset(replay_touched, 0, BODY_SIZE);
            }
            following = 1;
            const u32 to = (u32)goto_info[4] << 24 | (u32)goto_info[5] << 16 | (u32)goto_info[6] << 8 | goto_info[7];
            if (goto_info_set && to == pending_goto) {   /* the same entry or place as theirs */
                memcpy(G(FLOOR_CHANGE_INFO), goto_info, INFO_SIZE);
                wr32(FLOOR_CHANGE_INFO, local_pose.floor);   /* from here (big-endian, as the game keeps it) */
                request_floor(pending_goto);
            } else floorLink(pending_goto, 0);
            following = 0;
            return;
        }
    }
    /* (test aid: COLO_COOP_TEST_LATE=N goes in N field frames later, as a player busy in a menu or a talk does) */
    static int late = -1; if (late < 0) late = getenv("COLO_COOP_TEST_LATE") ? atoi(getenv("COLO_COOP_TEST_LATE")) : 0;
    if (battle_wanted && free_frames >= SETTLE_FRAMES + late) {   /* (not before a floor's own scene has had its chance) */
        battle_wanted = 0;
        seed_known = 1;
        for (int i = 0; i < nqueue; i++) take(&queue[i]);   /* the party as the other game had it */
        nqueue = 0;
        battle_induced = 1;
        colo_log("multiplayer: into the other player's battle (encounter %u)\n", battle_id);
        extern void colo_netcoop_start_battle(u32 id);   /* each game's coop module */
        colo_netcoop_start_battle(battle_id);
        return;
    }
    if (battle_wanted) return;
    if (replaying) {
        if (free_frames < SETTLE_FRAMES) return;
        replaying = 0;   /* the scene is over here too: absorb only what the other's scene touched, send the rest */
        u32 kept = 0;
        u8* now = (u8*)G(body());
        if (replay_touched) memset(replay_touched, 0, BODY_SIZE);
        for (int i = 0; i < nqueue; i++) {
            const Diff* d = &queue[i];
            if (!(d->during && d->scene) || !replay_base) { take(d); continue; }
            const u32 len = d->off >= BODY_SIZE ? 0 : (d->off + d->len > BODY_SIZE ? BODY_SIZE - d->off : d->len);
            int items_merged = 0;
            if (d->based) {
                for (u32 p = 0; p < sizeof POCKETS / sizeof POCKETS[0]; p++)
                    if (merge_pocket(&POCKETS[p], d, len, now, shadow, &kept)) items_merged |= POCKETS[p].is_items;
            }
            for (u32 k = 0; k < len; k++) {
                const u32 at = d->off + k;
                if (is_local(at)) continue;
                if (d->based && in_any_pocket(at)) continue;
                if (d->based && d->data[k] == d->base[k]) continue;   /* a gap in the run, not a change */
                if (is_flag(at)) {
                    const u8 base = d->based ? d->base[k] : replay_base[at];
                    const u8 local_diff = (u8)(now[at] ^ replay_base[at]);
                    const u8 remote_diff = (u8)(d->data[k] ^ base);
                    const u8 take_bits = (u8)(remote_diff & ~local_diff);
                    if (take_bits) now[at] = (u8)((now[at] & ~take_bits) | (d->data[k] & take_bits));
                    if (replay_touched) replay_touched[at] |= remote_diff;
                    if (remote_diff & local_diff) kept++;
                    continue;
                }
                if (replay_touched) replay_touched[at] = 0xFF;
                if (now[at] != replay_base[at]) { kept++; continue; }
                now[at] = d->data[k]; shadow[at] = d->data[k];
            }
            if (items_merged || (d->off < ITEMS_BLOCK_AT + 0x10u && d->off + len > ITEMS_BLOCK_AT)) sync_items_block_after_merge(now);
        }
        nqueue = 0;
        /* Only absorb bytes/bits that the other game's mid-scene runs actually touched: if this player followed the
         * other through an ordinary door and picked up an item or set a flag within the 30-frame settle window, leave
         * those changes unsynced in shadow so send_changes() sends them instead of swallowing them. */
        if (replay_touched) {
            for (u32 i = 0; i < BODY_SIZE; i++) {
                if (is_local(i) || !replay_touched[i]) continue;
                if (is_flag(i)) {
                    const u8 t = replay_touched[i];
                    shadow[i] = (u8)((shadow[i] & ~t) | (now[i] & t));
                } else {
                    shadow[i] = now[i];
                }
            }
        } else {
            absorb();
        }
        send_changes();
        if (debug()) colo_log("multiplayer: %u bytes of the other game's mid-scene runs kept as the replay made them\n", kept);
        u32 f; f32 p[3], r; int h, fl;
        if (colo_netcoop_remote(&f, p, &r, &h, &fl) && f == local_pose.floor &&
            (p[0] - local_pose.pos[0]) * (p[0] - local_pose.pos[0]) + (p[2] - local_pose.pos[2]) * (p[2] - local_pose.pos[2]) < 16.0f) {
            /* the scene left both on its one spot: this player steps behind the other */
            extern void colo_coop_move_hero(const f32* pos, f32 rot);
            const f32 at[3] = { p[0] - sinf(r) * 14.0f, p[1], p[2] - cosf(r) * 14.0f };
            colo_coop_move_hero(at, r);
        }
        colo_log("multiplayer: the scene the other player saw is over here too\n");
        return;
    }
    for (int i = 0; i < nqueue; i++) take(&queue[i]);
    nqueue = 0;
    if (done_live && (free_got_seed == done_seed || !with_other()) && ++done_frames >= SETTLE_FRAMES) {
        done_live = 0;   /* (what the other game's script did after it has come, and this player has been free a while since) */
        if (debug()) colo_log("multiplayer: battle %u is behind this player\n", done_id);
    }
    if (ndoors > 0) {
        send_changes();   /* (first: what this game changed itself goes, before the doors' changes are taken as agreed) */
        extern void colo_netcoop_apply_door(u32 floor, u32 index, int open);
        int applied_any = 0;
        door_replaying = 1;
        for (int i = 0; i < ndoors; i++) {
            if (doors[i].floor == local_pose.floor) {
                colo_netcoop_apply_door(doors[i].floor, doors[i].index, doors[i].open);
                applied_any = 1;
                if (debug()) colo_log("multiplayer: synced door %u (%s) on floor 0x%x\n", doors[i].index, doors[i].open ? "open" : "close", doors[i].floor);
            }
        }
        door_replaying = 0;
        ndoors = 0;
        if (applied_any) absorb();
    }
    send_changes();
    if (free_owed_seed) {   /* (after what this game changed: the other game has it as it reads this) */
        mp_send(-1, K_FREE, &free_owed_seed, 4);
        if (debug()) colo_log("multiplayer: free again after battle %08x @%u\n", free_owed_seed, VIGetRetraceCount());
        free_owed_seed = 0;
    }
}

/* floorEventCtrlDoor (wrapped in host/coop.c and host/xd/coop.c): sync interactive doors across peers */
void colo_netcoop_door(u32 floor, u32 index, u32 dmode)
{
    if (!colo_netcoop_on() || !shared || !with_other() || door_replaying || !floor) return;
    /* mode 0/2 are animated open/close; mode 1/3 are also used during floorInitDoors (when free_frames == 0) */
    if ((dmode == 1 || dmode == 3) && (free_frames == 0 || floor != local_pose.floor)) return;
    if (dmode > 3) return;
    u8 msg[9];
    memcpy(msg, &floor, 4);
    memcpy(msg + 4, &index, 4);
    msg[8] = (u8)(dmode == 0 || dmode == 1 ? 1 : 0);
    mp_send(-1, K_DOOR, msg, sizeof msg);
    if (debug()) colo_log("multiplayer: sent door %u (%s) on floor 0x%x\n", index, msg[8] ? "open" : "close", floor);
}

/* each retrace (host/testpad.c): while this game runs no field frames (a talk's script holds the hero, a scene, a
 * menu), its player's last pose goes again, standing and not free, so the other game keeps showing them where they are
 * (a pose 3 seconds old means they've gone), and incoming events keep draining so long cutscenes never fill the ring */
void colo_netcoop_retrace(u32 n)
{
    /* a together battle with its result: the other game stops waiting for this one's choices (K_DONE). Not the last
     * battle's result, which XD keeps until its fightEncount has read the new one's deck: sent, the other game took this
     * battle as over (the guest's won at once, and the host chose for both) */
    if (mode > 0 && stream_on && battle_here && !result_cleared && battle_result() == 0) result_cleared = 1;
    if (mode > 0 && stream_on && battle_here && result_cleared && !done_sent && battle_result() != 0) {
        done_sent = 1;
        u8 msg[8]; const u32 r = battle_result();
        memcpy(msg, &battle_id, 4); memcpy(msg + 4, &r, 4);
        mp_send(-1, K_DONE, msg, 8);
        if (debug()) colo_log("multiplayer: battle %u has its result here (%u)\n", battle_id, r);
    }
    if (mode <= 0 || local_pose.version != POSE_VERSION || n - field_at < 3) return;
    if (!battle_here && !ending) poll();
    Pose p = local_pose;
    p.flags &= (u8)~(1 | SETTLED);
    p.speed = 0.0f;
    p.ff = fast_forward_now();
    mp_set_local_state(&p, sizeof p);
}

/* host/pad.cpp, each read of the controller: the joining game's fast-forward while the two play together, the host's
 * speed in tenths (0: off), or -1 when it's this player's own (not joined, or no recent word from the host) */
int colo_netcoop_fast_forward(void)
{
    if (mode != 2 || !welcomed || (mp_players() & 3) != 3) return -1;
    Pose p; float age = 0;
    if (mp_remote_state(0, &p, sizeof p, &age) < sizeof p || p.version != POSE_VERSION || age > 3.0f) return -1;
    return p.ff;
}

/* the other player's newest state: 1 when there is one (and it's recent) */
int colo_netcoop_remote_speed(f32* speed);
int colo_netcoop_remote(u32* floor, f32* pos, f32* rot, int* hero, int* flags)
{
    if (!colo_netcoop_together()) return 0;
    Pose p; float age = 0;
    const int other = mode == 1 ? 1 : 0;
    if (mp_remote_state(other, &p, sizeof p, &age) < sizeof p || p.version != POSE_VERSION || age > 3.0f) return 0;
    *floor = p.floor; memcpy(pos, p.pos, sizeof p.pos); *rot = p.rot; *hero = p.hero; *flags = p.flags;
    return 1;
}
/* how fast the other player walks (their Pose's speed): 1 when known */
int colo_netcoop_remote_speed(f32* speed)
{
    if (!colo_netcoop_together()) return 0;
    Pose p; float age = 0;
    if (mp_remote_state(mode == 1 ? 1 : 0, &p, sizeof p, &age) < sizeof p || p.version != POSE_VERSION || age > 3.0f) return 0;
    *speed = p.speed;
    return 1;
}

/* A floor this game goes to on its own (a door, the end of a scene) while the other game's floor waits to be followed
 * (pending_goto: it went on while this player wasn't free): two at once go to the host's. The host's goes, and the
 * guest's floor is forgotten; the guest's doesn't, and the guest follows the host's once free. A game playing the other's
 * scene again (replaying) sends none of the floors that scene takes it to once the other has gone on: the other took
 * them already, and has left. Sent, a late one took the other game back (the scene's floor, where the other had been
 * minutes before, at the scene's entry), as did one the replay went to on its own (an elevator whose script reads this
 * game's flags, a step behind or parted from the other's): both players then stood somewhere the story wasn't, its
 * events and trainers there passed by. 1: this game's floor goes to the other. */
static int own_floor_goes(u32 id, u32 here)
{
    if (!pending_goto_set || !pending_goto || pending_goto == here) return 1;
    if (mode == 2 || replaying) {
        colo_log("multiplayer: to floor 0x%x, not sent: the other player has gone on to 0x%x, where this one follows\n", id, pending_goto);
        return 0;
    }
    colo_log("multiplayer: to floor 0x%x as the other player went to 0x%x: they follow this one\n", id, pending_goto);
    pending_goto_set = 0;
    return 1;
}

/* heroMoveInit (a floor opens the party): a floor this player's game went to on its own is where the other's follows;
 * one it went to after the other's is begun beside them, when the other is there (pos, rot: heroMoveInit's) */
void colo_netcoop_arrive(gptr pos, gptr rot)
{
    if (!colo_netcoop_on()) return;
    const u32 floor = current_floor();
    if (!floor) return;
    if (!shared) { last_floor = floor; return; }
    if (!induced && floor != last_floor && last_floor && colo_netcoop_together() &&
        !(goto_sent_floor == floor && mp_clock_ms() - goto_sent_at < 60000) && own_floor_goes(floor, floor)) {   /* not sent as it was asked for */
        if (!replaying) send_changes();   /* what the way here changed (a door's flags): the other game arrives with it */
        mp_send(-1, K_GOTO, &floor, 4);
        goto_sent_floor = floor; goto_sent_at = mp_clock_ms();
        colo_log("multiplayer: on floor 0x%x: the other player follows\n", floor);
    }
    free_frames = 0;
    if (induced) {
        u32 f; f32 p[3], r; int h, fl;
        if (pos && colo_netcoop_remote(&f, p, &r, &h, &fl) && f == floor) {
            const f32 back = 14.0f;
            wrf32(pos, p[0] - sinf(r) * back); wrf32(pos + 4, p[1]); wrf32(pos + 8, p[2] - cosf(r) * back);
            if (rot) wrf32(rot + 4, r);
            colo_log("multiplayer: begun beside the other player on floor 0x%x\n", floor);
        } else if (welcomed && pos && mode == 2 && welcome.floor == floor && last_floor == 0) {
            wrf32(pos, welcome.pos[0] - sinf(welcome.rot) * 14.0f); wrf32(pos + 4, welcome.pos[1]);
            wrf32(pos + 8, welcome.pos[2] - cosf(welcome.rot) * 14.0f);
            if (rot) wrf32(rot + 4, welcome.rot);
            colo_log("multiplayer: begun beside the host on floor 0x%x\n", floor);
        }
    }
    induced = 0;
    last_floor = floor;
}

/* each game's floor change (Colosseum's floorRequestChange, XD's GSfloorChange), as it's asked for: one this game
 * asks for on its own goes to the other's at once, with its record (which entry or place), so both arrive together */
void colo_netcoop_floor_request(u32 id)
{
    if (!colo_netcoop_on() || following || !id || !colo_netcoop_together() || battle_here) return;
    const u32 here = current_floor();
    if (!here || id == here) return;
    if (goto_sent_floor == id && mp_clock_ms() - goto_sent_at < 1000) return;   /* the same change, through a second hook */
    if (!own_floor_goes(id, here)) return;
    if (!replaying) send_changes();   /* what the way there changed (a door's flags): the other game arrives with it */
    u8 msg[4 + INFO_SIZE];
    memcpy(msg, &id, 4);
    int n = 4;
    if (rd32(FLOOR_CHANGE_INFO + 4) == id) {   /* the record this change made (floorLink, floorChangePos and the rest) */
        memcpy(msg + 4, G(FLOOR_CHANGE_INFO), INFO_SIZE);
        n += INFO_SIZE;
    }
    mp_send(-1, K_GOTO, msg, (size_t)n);
    goto_sent_floor = id; goto_sent_at = mp_clock_ms();
    colo_log("multiplayer: to floor 0x%x: the other player comes too%s @%u\n", id, n > 4 ? " (same entry)" : "", VIGetRetraceCount());
}

/* ---- battles together ---- */

static int with_other(void) { return colo_netcoop_together(); }

void colo_netcoop_battle_begin(void);

/* the wrapped battle start (fightStartEncount, fightEncount), as this game's battle begins. -1: it's played (a battle
 * together, or this game's own); else this game's script has met again the trainer of a battle together it had no
 * script for, before what the other game's did after it came: not played again, its result (won) is returned as the
 * battle start's, and the script goes on from it (the trainer's words once beaten, the flag that says so). Played,
 * that was the same battle a second time in both games (the other's player went into it too), and the trainer the
 * other's script had sent on their way was fought again. */
s32 colo_netcoop_battle_starts(u32 id)
{
    if (!colo_netcoop_on()) return -1;
    in_encounter = 1;
    induced_here = 0;
    if (battle_induced) {
        battle_induced = 0;
        battle_here = 1; battle_started_here = 0; induced_here = 1;
        colo_log("multiplayer: battle %u, the other player's, seed %08x\n", id, battle_seed);
        colo_netcoop_battle_begin();
        return -1;
    }
    if (!with_other()) return -1;
    if (battle_here && battle_id == id) { battle_started_here = 1; colo_netcoop_battle_begin(); return -1; }   /* the other's, started here too */
    if (battle_wanted && battle_id == id) {   /* the other game's, which this game's own scene starts too: one battle */
        battle_wanted = 0;
        battle_here = 1; battle_started_here = 0; seed_known = 1;
        colo_log("multiplayer: battle %u, the other player's too, seed %08x\n", id, battle_seed);
        colo_netcoop_battle_begin();
        return -1;
    }
    if (done_live && done_id == id && !battle_here) {
        done_live = 0; in_encounter = 0;
        colo_log("multiplayer: battle %u again, which this game went into (or missed) with no script of its own: not played again, its result (%u) @%u\n",
                 id, done_result, VIGetRetraceCount());
        return (s32)done_result;
    }
    if (!replaying) send_changes();   /* the party and the rest as this game has them now */
    battle_id = id;
    /* the host chooses every battle's seed: a guest's own battle asks it, and waits for it as the battle begins */
    battle_seed = mode == 1 ? mp_clock_ms() * 2654435761u ^ (id << 16) ^ 0x9E3779B9u : 0;
    seed_known = mode == 1;
    u8 msg[8]; memcpy(msg, &battle_id, 4); memcpy(msg + 4, &battle_seed, 4);
    mp_send(-1, K_BATTLE, msg, 8);
    battle_here = 1; battle_started_here = 1;
    colo_log("multiplayer: battle %u, sent to the other player%s\n", id, mode == 1 ? "" : " (its seed from the host)");
    colo_netcoop_battle_begin();
    return -1;
}

/* each game's battle start wrap: 1 while this game's battle is one it went into because the other's began (no script of
 * its own started it) */
int colo_netcoop_battle_induced(void) { return battle_here && induced_here; }

/* the other game's choices and Pokemon sent in that aren't this battle's (by its seed): gone */
static void drop_stale(void)
{
    int k = 0;
    for (int i = 0; i < nacts; i++) if (acts[i].seed == stream_seed) acts[k++] = acts[i];
    if (debug() && nacts) colo_log("multiplayer: %d of the other player's choices for this battle came before it began here%s\n", k, nacts > k ? " (others dropped)" : "");
    nacts = k;
    k = 0;
    for (int i = 0; i < nirekae; i++)
        if (irekae_seed[i] == stream_seed) { irekae_seq[k] = irekae_seq[i]; irekae_got[k] = irekae_got[i]; irekae_seed[k] = irekae_seed[i]; k++; }
    nirekae = k;
    k = 0;
    for (int i = 0; i < nanswers; i++)
        if (answer_seed[i] == stream_seed) { answer_seq[k] = answer_seq[i]; answer_got[k] = answer_got[i]; answer_seed[k] = answer_seed[i]; k++; }
    nanswers = k;
}

/* Start the battle's seeded RNG stream (from colo_netcoop_battle_starts so enemy/Shadow Pokemon created during
 * fightEncount/fightStartEncount match across both games; idempotent when colo_online_build_teams calls it later) */
void colo_netcoop_battle_begin(void)
{
    if (!colo_netcoop_on() || !battle_here || stream_on) return;
    for (int n = 0; !seed_known && with_other(); n++) { poll(); yield(); }
    if (!seed_known) { battle_here = 0; return; }   /* the other player went: this game's battle is its own */
    rng = stream_seed = battle_seed; draws = 0; stream_on = 1; battle_seen = 1; result_cleared = 0;
    done_live = 0;
    left_battle = 0; other_done = 0; host_final = 0; host_result = NO_RESULT; done_sent = 0; nbqueue = 0;
    if (body()) { if (!battle_base) battle_base = malloc(BODY_SIZE); if (battle_base) memcpy(battle_base, G(body()), BODY_SIZE); }
    turn_out = turn_in = irekae_n = asked_n = 0; asking = 0;
    drop_stale();    /* (not the other game's choices for this battle, which can have come already) */
    my_trainer = 0; hide_slot = -1;
    if (debug()) colo_log("multiplayer: the battle's stream begins\n");
}

extern gptr GSthreadGetCurrentThread(void);
/* host/online.c's colo_online_rand: -1 for the usual stream */
s32 colo_netcoop_rand(void)
{
    if (!stream_on) return -1;
    if (quiet_thread && GSthreadGetCurrentThread() == quiet_thread) return -1;
    rng = rng * 1103515245u + 12345u;
    draws++;
    return (u16)(rng >> 16);
}
int colo_netcoop_battle(void) { return stream_on && with_other(); }

/* XD: while a together battle's trainers' teams are made (host/xd/coop.c's fightTrainerCreateFightTrainerDataIdToHero
 * wrap), HSD_Rand's draws on that thread come from the battle's stream too (host/xd/online.c colo_online_team_rand):
 * the Pokemon's IVs and personality, a Shadow Pokemon's first of all, are then the same in both games. 1 when they
 * do. (Colosseum's teams draw from GSrand, which the stream already answers.) */
static gptr team_thread;
int colo_netcoop_making_team(int on)
{
    team_thread = on && colo_netcoop_battle() ? GSthreadGetCurrentThread() : 0;
    return team_thread != 0;
}
s32 colo_netcoop_team_rand(void)
{
    if (!team_thread || GSthreadGetCurrentThread() != team_thread) return -1;
    return colo_netcoop_rand();
}

extern gptr fightTrainerGetValidFightOutPokemonPtr(gptr trainer, u32 slot);
static int my_slot(void) { return mode == 1 ? 0 : 1; }
/* which of the two Pokémon is this player's in a battle together: the host's the first, the guest's the second */
int colo_netcoop_slot(void) { return my_slot(); }

/* host/online.c's note hooks: what this player's menu chose, for their Pokemon */
void colo_netcoop_note(gptr pokemon, int waza, const u32* a, int n)
{
    if (!recording || !my_trainer || !pokemon) return;
    if (fightTrainerGetValidFightOutPokemonPtr(my_trainer, 0) != pokemon && fightTrainerGetValidFightOutPokemonPtr(my_trainer, 1) != pokemon) return;
    Choice c; memset(&c, 0, sizeof c);
    c.waza = (u8)waza;
    c.slot = fightTrainerGetValidFightOutPokemonPtr(my_trainer, 0) == pokemon ? 0 : 1;
    for (int i = 0; i < n && i < 9; i++) c.a[i] = a[i];
    for (int i = 0; i < nmine; i++) if (mine[i].slot == c.slot) { mine[i] = c; return; }
    if (nmine < MAX_CHOICES) mine[nmine++] = c;
}

/* fightOutPokemonCheckFightActionSelect, wrapped: the other player's Pokemon isn't this game's menu's to ask */
extern u32 __real_fightOutPokemonCheckFightActionSelect(gptr pokemon, u32 create);
u32 __wrap_fightOutPokemonCheckFightActionSelect(gptr pokemon, u32 create)
{
    if (hide_slot >= 0 && my_trainer && pokemon && fightTrainerGetValidFightOutPokemonPtr(my_trainer, (u32)hide_slot) == pokemon) return 0;
    return __real_fightOutPokemonCheckFightActionSelect(pokemon, create);
}

#if COLO_XD
extern gptr fightOutPokemonCreateFightActionAttackWaza(gptr fop, s32 a, s32 kind, s32 c, gptr data, s32 waza, u16 target, s8 banme, u8 autoMake);
extern gptr fightOutPokemonCreateFightAction(gptr fop, s32 a, s32 kind, s32 c, gptr data, s32 buff);
#else
extern gptr fightOutPokemonCreateFightActionAttackWaza(gptr, gptr, u32, u32, gptr, u32, u32, u32, u32);
extern gptr fightOutPokemonCreateFightAction(gptr, gptr, u32, u32, gptr, u32);
#endif
extern void pokemonSetStatus(gptr pokemon, u32 a, u32 field, u32 index, u32 value);

/* An item used from the bag on a Pokemon (a Potion, an Antidote, a Revive, an Ether): the bag applies it there and then,
 * in the menu (XD's menuUseItemRecovery and the rest call itemUse2Pokemon, Colosseum's fn_80144574, on the party place
 * the player picks), and the battle's action that follows only says so ("used a POTION"). Only the game whose player
 * opened the bag ran it, so the other game's Pokemon wasn't healed: the battles parted at the next turn (the host's
 * Makuhita 32 HP, the guest's 12) and the guest's fainted. The places the item went on (and a move's, an Ether's) go
 * with the choice (ITEM_USED in a[8]), and the other game applies it to the same places before the action (give), as
 * the menu did, with what the menu does after it (a cured condition's effect stopped; a Pokemon brought back on the
 * field waits this turn; Colosseum's entry abilities). Only uses on this player's side's party while its menu is open
 * count (recording): not the trainers' AI's, on their own Pokemon, which play in both games alike. */
extern void pokemonSetStatus(gptr pokemon, u32 a, u32 field, u32 index, u32 value);
static u32 bag_item, bag_mask, bag_move;
static u32 bag_used(u32 item)   /* the ITEM_CHOICE's a[8] for ITEM, and forget it */
{
    const u32 r = bag_mask && bag_item == (item & 0xFFFF) ? ITEM_USED | bag_move << 8 | bag_mask : 0;
    bag_item = bag_mask = bag_move = 0;
    return r;
}
extern gptr fightTrainerGetStatus(gptr trainer, u32 slot, u32 field, u32 index);
extern gptr fightPokemonGetPokemonPtr(gptr fp);
#if COLO_XD
#define ITEM_USE itemUse2Pokemon
extern s32 __real_itemUse2Pokemon(gptr log, gptr pokemon, gptr fp, u32 item, u32 move);
extern u8 fightOutPokemonCheckFightOut(gptr pokemon);
extern u8 fightOutPokemonIsJoutaiDataId(gptr fop, u32 id);
extern void Sequence_ResetStatus(gptr sequence, u8 flags);
static void reset_effect(gptr seq, u32 kind) { Sequence_ResetStatus(seq, (u8)kind); }
static int out_has(gptr op, u32 id) { return fightOutPokemonIsJoutaiDataId(op, id) == 1; }
#else
#define ITEM_USE fn_80144574
extern s32 __real_fn_80144574(gptr log, gptr pokemon, gptr fp, u32 item, u32 move);
extern u32 fightOutPokemonCheckFightOut(gptr pokemon);
extern s16 fightOutPokemonIsPokemonJoutaiDataId(gptr fop, u32 id);
extern void fn_801DA36C(gptr effect, s32 kind);
extern void wsRunEndOfTurnScript2(void);
static void reset_effect(gptr seq, u32 kind) { fn_801DA36C(seq, (s32)kind); }
static int out_has(gptr op, u32 id) { return fightOutPokemonIsPokemonJoutaiDataId(op, id) == 1; }
#endif
#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)
extern u32 itemGetStatus(u32 a, u32 item, u32 what, u32 b);
extern u32 pokemonGetStatus(gptr pokemon, u32 a, u32 what, u32 b);
s32 CAT(__wrap_, ITEM_USE)(gptr log, gptr pokemon, gptr fp, u32 item, u32 move)
{
    const s32 r = CAT(__real_, ITEM_USE)(log, pokemon, fp, item, move);
    if ((s16)r > 0 && recording && my_trainer && fp) {   /* (the bag runs in a thread of its own; the AI's tries are on its own Pokemon) */
        for (u32 i = 0; i < 6; i++) if (fightTrainerGetStatus(my_trainer, 0, 0x45, i) == fp) {
            if (bag_item != (item & 0xFFFF)) bag_mask = 0;
            bag_item = item & 0xFFFF; bag_move = move & 0xFF; bag_mask |= 1u << i;
            if (debug()) colo_log("multiplayer: the bag used item %u on party place %u (move %u)\n", bag_item, i, bag_move);
        }
    }
    return r;
}
static void use_as_the_bag_did(gptr trainer, const u32* a)
{
    const u32 item = a[4] & 0xFFFF, mask = a[8] & 0x3F, move = (a[8] >> 8) & 0xFF;
    static u8 log[33 * 8];   /* (its messages: not shown) */
    u8 was_out[2] = { 0, 0 }, had8[2] = { 0, 0 }, had7[2] = { 0, 0 };
    for (u32 i = 0; i < 2; i++) {
        const gptr op = fightTrainerGetStatus(trainer, 0, 0x46, i);
        if (!op) continue;
        was_out[i] = fightOutPokemonCheckFightOut(op) == 1;
        had8[i] = (u8)out_has(op, 8); had7[i] = (u8)out_has(op, 7);
    }
    for (u32 i = 0; i < 6; i++) if (mask & 1u << i) {
        const gptr fp = fightTrainerGetStatus(trainer, 0, 0x45, i);
        if (!fp) continue;
        const s32 r = CAT(__real_, ITEM_USE)((gptr)(uintptr_t)log, fightPokemonGetPokemonPtr(fp), fp, item, move);
        if (debug()) colo_log("multiplayer: the other player's item %u used on party place %u, as their bag did (%d)\n", item, i, (int)(s16)r);
    }
    if ((u8)itemGetStatus(0, item, 2, 0) != 2) return;
    for (u32 i = 0; i < 2; i++) {
        const gptr op = fightTrainerGetStatus(trainer, 0, 0x46, i);
        const gptr seq = op ? pokemonGetStatus(op, 0, 0xEE, 0) : 0;
        if (!seq) continue;
        if (had8[i] && !out_has(op, 8)) reset_effect(seq, 1);
        if (had7[i] && !out_has(op, 7)) reset_effect(seq, 2);
    }
#if !COLO_XD
    wsRunEndOfTurnScript2();
#endif
    for (u32 i = 0; i < 2; i++) {
        const gptr op = fightTrainerGetStatus(trainer, 0, 0x46, i);
        if (op && !was_out[i] && fightOutPokemonCheckFightOut(op) == 1) pokemonSetStatus(op, 0, 0x120, 0, 1);
    }
}

/* An item from the bag (a Poke Ball, a Snag Ball, a Potion): the menu makes its action here, which neither note hook
 * sees (Colosseum's makes the action itself; XD's goes through fightOutPokemonCreateFightAction, noted as a bare
 * action without its item), so it's noted here, over that, and the other game makes the same (give). Online battles have
 * no bag, so only co-op's battles need it. */
#if COLO_XD
extern gptr __real_fightOutPokemonCreateFightActionUseItem(gptr fop, s32 a, s32 kind, s32 c, gptr data, s32 item, u16 target, u8 banme, u8 buff);
gptr __wrap_fightOutPokemonCreateFightActionUseItem(gptr fop, s32 a, s32 kind, s32 c, gptr data, s32 item, u16 target, u8 banme, u8 buff)
{
    const gptr r = __real_fightOutPokemonCreateFightActionUseItem(fop, a, kind, c, data, item, target, banme, buff);
    const u32 n[] = { (u32)a, (u32)kind, (u32)c, (u32)data, (u32)item, (u32)target, (u32)banme, (u32)buff, bag_used((u32)item) };
    colo_netcoop_note(fop, ITEM_CHOICE, n, 9);
    return r;
}
#else
extern gptr __real_fightOutPokemonCreateFightActionUseItem(gptr ctx, gptr p2, u32 p3, u32 p4, gptr p5, u32 p6, u32 p7, u32 p8, u32 p9);
gptr __wrap_fightOutPokemonCreateFightActionUseItem(gptr ctx, gptr p2, u32 p3, u32 p4, gptr p5, u32 p6, u32 p7, u32 p8, u32 p9)
{
    const gptr r = __real_fightOutPokemonCreateFightActionUseItem(ctx, p2, p3, p4, p5, p6, p7, p8, p9 & 0xFF);
    const u32 n[] = { (u32)p2, p3, p4, (u32)p5, p6, p7, p8, p9 & 0xFF, bag_used(p6 & 0xFFFF) };
    colo_netcoop_note(ctx, ITEM_CHOICE, n, 9);
    return r;
}
#endif

extern int colo_gen6_mega_wanted(gptr out);
extern void colo_gen6_mega_want(gptr out);
extern int colo_gen6_z_wanted(gptr out);
extern void colo_gen6_z_want(gptr out);
static void give(gptr trainer, const Choice* c)
{
    gptr pokemon = fightTrainerGetValidFightOutPokemonPtr(trainer, c->slot);
    if (!pokemon) return;
    const u32* a = c->a;
    if (c->waza == ITEM_CHOICE) {
        if (a[8] & ITEM_USED) use_as_the_bag_did(trainer, a);   /* (first, as the bag did it before the action) */
#if COLO_XD
        __real_fightOutPokemonCreateFightActionUseItem(pokemon, (s32)a[0], (s32)a[1], (s32)a[2], a[3], (s32)a[4], (u16)a[5], (u8)a[6], (u8)a[7]);
#else
        __real_fightOutPokemonCreateFightActionUseItem(pokemon, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7] & 0xFF);
#endif
        pokemonSetStatus(pokemon, 0, 0x120, 0, 0);
        return;
    }
#if COLO_XD
    if (c->waza) fightOutPokemonCreateFightActionAttackWaza(pokemon, (s32)a[0], (s32)a[1], (s32)a[2], a[3], (s32)a[4], (u16)a[5], (s8)a[6], (u8)a[7]);
    else fightOutPokemonCreateFightAction(pokemon, (s32)a[0], (s32)a[1], (s32)a[2], a[3], (s32)a[4]);
#else
    if (c->waza) fightOutPokemonCreateFightActionAttackWaza(pokemon, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
    else fightOutPokemonCreateFightAction(pokemon, a[0], a[1], a[2], a[3], a[4]);
#endif
    if (c->waza == 1 && (c->pad[0] & 1)) colo_gen6_mega_want(pokemon);   /* (its Mega Evolution: host/gen6_mega.inc) */
    if (c->waza == 1 && (c->pad[0] & 2)) colo_gen6_z_want(pokemon);      /* (its Z-Move: host/gen6_zmove.inc) */
    pokemonSetStatus(pokemon, 0, 0x120, 0, 0);
}

/* the player's side's menus, for a together battle (host/coopbattle.c's fightMenuFightTrainerGcHeroOpenMenu wrap):
 * this player's Pokemon from the menu, the other's from the other game */
u32 colo_netcoop_menu(gptr trainer, u32 side, u32 cancel, u32 (*real)(gptr, u32, u32))
{
    my_trainer = trainer;
    poll();
    if (mode == 2 && (left_battle || other_done) && follow_host_battle("the host's battle is over")) return 1;
    if (other_done || left_battle) return real(trainer, side, cancel);   /* the other's battle has left (or the host has gone): both are this player's */
    const int other = 1 - my_slot();
    const gptr thread = GSthreadGetCurrentThread();
    colo_digest_make(&turn_state);   /* (before the menu: it draws nothing, and the other game's is taken at the same point) */
    quiet_thread = thread;
    nmine = 0; recording = 1; hide_slot = other; bag_item = bag_mask = bag_move = 0;
    const u32 r = real(trainer, side, cancel);
    recording = 0; hide_slot = -1;
    for (int i = 0; i < nmine; i++)   /* (each move's Mega Evolution, its player's switch, once the menu has made it) */
        mine[i].pad[0] = mine[i].waza != 1 ? 0 : (colo_gen6_mega_wanted(fightTrainerGetValidFightOutPokemonPtr(trainer, mine[i].slot)) ? 1 : 0) |
                         (colo_gen6_z_wanted(fightTrainerGetValidFightOutPokemonPtr(trainer, mine[i].slot)) ? 2 : 0);
    /* Not enough Pokemon for both (a party of one, or a single battle): this player has none out, so there was nothing
     * to choose. The turn still goes through the other game as any other does; it's said, so the wait isn't a mystery. */
    const int none_out = !fightTrainerGetValidFightOutPokemonPtr(trainer, (u32)my_slot());
    if (none_out) {
        notice(mode == 1 ? "No Pokemon of yours out: player 2 chooses" : "No Pokemon of yours out: the host chooses");
        if (debug()) colo_log("multiplayer: turn %u: no Pokemon of this player's is out: the other player chooses\n", turn_out);
    }
    u8 msg[ACT_HEAD + MAX_CHOICES * sizeof(Choice)];
    const u32 t = turn_out++;
    const u32 at_rng = rng, at_draws = draws;   /* the battle's state as this turn asks: the other's must be the same */
    memcpy(msg, &t, 4); memcpy(msg + 4, &nmine, 4); memcpy(msg + 8, &at_rng, 4); memcpy(msg + 12, &at_draws, 4);
    memcpy(msg + 16, &turn_state.hash, 4); memcpy(msg + 20, &stream_seed, 4);
    memcpy(msg + ACT_HEAD, mine, (size_t)nmine * sizeof(Choice));
    mp_send(-1, K_ACT, msg, ACT_HEAD + (size_t)nmine * sizeof(Choice));
    if (debug()) colo_log("multiplayer: turn %u: chose for %d Pokemon, waiting for the other player\n", t, nmine);
    /* their choice for the same turn */
    for (;;) {
        poll();
        int found = -1;
        for (int i = 0; i < nacts; i++) if (acts[i].seed == stream_seed && acts[i].turn == turn_in) found = i;
        if (found >= 0) {
            Act a = acts[found];
            acts[found] = acts[--nacts];
            turn_in++;
            const int parted = a.rng != at_rng || a.draws != at_draws || a.digest != turn_state.hash;
            if (parted) {
                colo_log("multiplayer: turn %u: the battles have parted (draws %u here, %u there; state %08x here, %08x there)\n",
                         a.turn, at_draws, a.draws, turn_state.hash, a.digest);
                colo_digest_log(&turn_state, "here");
            } else if (debug()) colo_log("multiplayer: turn %u: the other player chose for %d Pokemon (draws %u, alike)\n", a.turn, a.n, at_draws);
            /* parted, the host's battle is the one: the guest's ends, and the host's takes this choice and then chooses
             * for both */
            if (parted && mode == 2) {
                if (follow_host_battle("parted")) break;
                hide_slot = my_slot();   /* the host has gone: this player chooses for theirs too */
                real(trainer, side, cancel);
                hide_slot = -1;
                break;
            }
            gptr pokemon = fightTrainerGetValidFightOutPokemonPtr(trainer, (u32)other);
            if (pokemon) __real_fightOutPokemonCheckFightActionSelect(pokemon, 1);   /* a held move, given as the menu would */
            for (int i = 0; i < a.n; i++) if (a.c[i].slot == (u8)other) give(trainer, &a.c[i]);
            break;
        }
        if (mode == 2 && other_done && follow_host_battle("the host's battle is over")) break;
        if (!with_other() || other_done) {   /* the other player has gone, or their battle has: this player chooses for both */
            colo_log("multiplayer: the other player is gone: their Pokemon is yours to choose for\n");
            hide_slot = my_slot();
            real(trainer, side, cancel);
            hide_slot = -1;
            break;
        }
        yield();
    }
    if (none_out) notice("");
    quiet_thread = 0;
    return r;
}

/* host/online.c's irekae hooks: a Pokemon sent in after a faint. -2: this game's menu chooses; else the other's choice.
 * Both games number them alike (irekae_n), as both play the same battle. */
static int irekae_mine;
s32 colo_netcoop_irekae(gptr trainer)
{
    if (!colo_netcoop_battle() || !my_trainer || trainer != my_trainer) return -2;
    if (mode == 2 && (left_battle || other_done) && follow_host_battle("the host's battle is over")) return -1;
    if (other_done || left_battle) return -2;   /* the other's battle has left (or the host has gone): this player's menu chooses */
    const int owner = fightTrainerGetValidFightOutPokemonPtr(trainer, 0) && !fightTrainerGetValidFightOutPokemonPtr(trainer, 1) ? 1 : 0;
    if (owner == my_slot()) { quiet_thread = GSthreadGetCurrentThread(); irekae_mine = 1; return -2; }
    for (;;) {
        poll();
        for (int i = 0; i < nirekae; i++) if (irekae_seed[i] == stream_seed && irekae_seq[i] == irekae_n) {
            const s32 r = irekae_got[i];
            irekae_seq[i] = irekae_seq[nirekae - 1]; irekae_got[i] = irekae_got[nirekae - 1]; irekae_seed[i] = irekae_seed[nirekae - 1]; nirekae--;
            irekae_n++;
            if (debug()) colo_log("multiplayer: the other player sends in %d\n", r);
            return r;
        }
        if (mode == 2 && other_done && follow_host_battle("the host's battle is over")) return -1;
        if (!with_other() || other_done) return -2;
        yield();
    }
}
void colo_netcoop_irekae_local(gptr trainer, s32 result)
{
    if (!irekae_mine || trainer != my_trainer) return;
    irekae_mine = 0;
    quiet_thread = 0;
    u8 msg[12]; const u32 seq = irekae_n++;
    memcpy(msg, &seq, 4); memcpy(msg + 4, &result, 4); memcpy(msg + 8, &stream_seed, 4);
    mp_send(-1, K_IREKAE, msg, 12);
}

/* The battle's questions to the player (each game's fightMenuYesNo and fightMenuWazaWasure, wrapped): after a level-up,
 * whether the Pokemon should forget a move for its new one and which, or stop learning it. Both games play the same
 * battle, so both asked, each its own player, and two different answers (one game's Pokemon learned the move, the
 * other's didn't) parted the battles: from the next turn the guest's followed the host's, and the host chose for both.
 * In a battle together the host's player answers, for both games, as the host's game is the game: the joining game
 * shows no question and waits for the host's answer (K_ANSWER), which it takes as its player's. The questions come in
 * the same order in both games, numbered from the battle's start (asked_n). The menu draws nothing from the battle's
 * stream (quiet, as the turn's menus are): only the host's shows it.
 * 1: this game asks its player (the host then sends the answer: colo_netcoop_answered); 0: *answer is the host's. */
int colo_netcoop_ask(s32* answer)
{
    if (!colo_netcoop_battle() || !battle_here) return 1;
    if (mode == 1) {
        asking = 1; asking_quiet = quiet_thread;
        quiet_thread = GSthreadGetCurrentThread();
        return 1;
    }
    if (mode != 2 || left_battle || other_done) return 1;   /* (the host's battle has left this one, or is over: this player's own) */
    const gptr was = quiet_thread;
    quiet_thread = GSthreadGetCurrentThread();
    notice("The host is choosing...");
    if (debug()) colo_log("multiplayer: question %u of battle %u: waiting for the host's answer\n", asked_n, battle_id);
    int got = 0;
    for (;;) {
        poll();
        for (int i = 0; i < nanswers; i++) if (answer_seed[i] == stream_seed && answer_seq[i] == asked_n) {
            *answer = answer_got[i];
            answer_seq[i] = answer_seq[nanswers - 1]; answer_got[i] = answer_got[nanswers - 1]; answer_seed[i] = answer_seed[nanswers - 1]; nanswers--;
            got = 1;
            break;
        }
        if (got || !with_other() || other_done) break;
        int ahead = 0;   /* (the host's choice for the next turn has come: it went on without this question) */
        for (int i = 0; i < nacts; i++) if (acts[i].seed == stream_seed && acts[i].turn == turn_in) ahead = 1;
        if (ahead) break;
        yield();
    }
    notice("");
    quiet_thread = was;
    if (!got) { colo_log("multiplayer: the host's answer didn't come: this player answers\n"); return 1; }
    asked_n++;
    if (debug()) colo_log("multiplayer: the host answered %d\n", (int)*answer);
    return 0;
}
void colo_netcoop_answered(s32 answer)
{
    if (!asking) return;
    asking = 0;
    quiet_thread = asking_quiet;
    u8 msg[12]; const u32 seq = asked_n++;
    memcpy(msg, &seq, 4); memcpy(msg + 4, &answer, 4); memcpy(msg + 8, &stream_seed, 4);
    mp_send(-1, K_ANSWER, msg, 12);
    if (debug()) colo_log("multiplayer: question %u of battle %u: this player answered %d\n", seq, battle_id, (int)answer);
}
#if COLO_XD
extern u8 __real_fightMenuYesNo(void);
u8 __wrap_fightMenuYesNo(void)
#else
extern u32 __real_fightMenuYesNo(void);
u32 __wrap_fightMenuYesNo(void)   /* (also wsCmd5A's block-scope alias of it: tools/link.py WRAPPED_ALIASES) */
#endif
{
    s32 answer;
    if (!colo_netcoop_ask(&answer)) return answer == 1;
    const s32 r = __real_fightMenuYesNo() == 1;
    colo_netcoop_answered(r);
    return r;
}
extern s32 __real_fightMenuWazaWasure(gptr pokemon, u32 waza);
s32 __wrap_fightMenuWazaWasure(gptr pokemon, u32 waza)
{
    s32 answer;
    if (!colo_netcoop_ask(&answer)) return answer;
    const s32 r = __real_fightMenuWazaWasure(pokemon, waza);
    colo_netcoop_answered(r);
    return r;
}
