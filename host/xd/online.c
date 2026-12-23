/* XD: online battles, the same as Colosseum's (host/online.c, whose long comment at the top says how they work): two
 * players' games run one battle in lockstep, with only the players' choices crossing the network, in the same lines
 * of text and the same protocol, so an XD game can play another XD game or a Colosseum game through the launcher or
 * tools/online_relay.py.
 *
 * The game's own versus battle does the work, as it does in Colosseum: the title hands over at once
 * (colo_online_title), VS MODE's menu floor (0x395) sets up its battle with the two players' teams in place of the
 * menus (colo_online_versus), and its battle floor (0x397, menuToolBattleMain) shows both trainers, runs the battle
 * and shows the result (colo_online_results, which then ends the game). The host is side 0 and the joiner side 1
 * in both games.
 *
 * What is the same in both games, so that the two battles stay one:
 * - The battle's random numbers: XD's battle units draw from HSD_Rand directly, and tools/link.py points their calls
 *   at host/xd/fightrand.c, which takes them from online.c's own stream while online (the C library's LCG,
 *   1103515245/12345, as Colosseum's online GSrand does), from colo_online_build_teams on, seeded as Colosseum
 *   seeds it. A local menu draws from the game's usual stream (quiet), as the other game isn't showing it.
 * - CHECK, on each act and irekae line, is that stream's state and its count of draws, as in Colosseum; and d=, the
 *   battle's state (host/onlinedigest.c: HP, status, items, stat stages, conditions, weather), taken at the same
 *   point by the same reading in both games, which CHECK can't see.
 * - A choice travels as Colosseum's lines have it: the arguments of fightOutPokemonCreateFightActionAttackWaza or
 *   fightOutPokemonCreateFightAction. Their one game-specific value is the address of the action's data (move, turn,
 *   item...), which goes on the wire as Colosseum's and is turned into XD's here.
 * - The teams: made from the start line's seed with the battle's stream (XD's pokemonCreate draws through HSD_Rand,
 *   which online.c answers while it makes them, colo_online_team_rand), or as the member lines give them. Between
 *   the two games only the member lines make the same Pokemon (a Pokemon's creation draws differ), so a room with
 *   both games sends full Pokemon data.
 *
 * Spectators, as Colosseum's (host/online.c): config SIDE 2 is a spectator's game, which plays the battle from both
 * players' lines (`from SIDE LINE`), the host's choice under quiet as the host's game makes it, says what the players
 * are doing while it waits for them, and plays fast-forward while it has turns waiting. */
#ifdef _WIN32
#include <winsock2.h>
#endif
#include "../colo.h"
#include "../crossplay.h"
#include "../mechanics.h"
#include "../onlinedigest.h"
#include "../battleversion.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <errno.h>
#endif

/* (a spectator's queue can hold a whole battle's lines at once) */
enum { PROTOCOL = 1, MAX_QUEUE = 1024, LINE = 512, TEAM = 6, MAX_RECORDS = 4, WATCHING = 2 };
enum { HERO_SIZE = 0x978, POKEMON_SIZE = 0xC4 };
/* VS MODE's work (_CB, menuCBWork.h, at its retail address and layout) */
enum { CB = 0x804299F8u, CB_MODE = 0x4, CB_STATE = 0x8, CB_RULE_TYPE = 0xC, CB_SELECTION = 0x10, CB_VERSUS = 0x14,
       CB_TRAINER = 0x18, CB_TRAINER_ORG = 0x4C98, TRAINER_SIZE = 0x1320, CB_RULE = 0x9918, RULE_SIZE = 0x90,
       CB_FLOOR_SELECT = 0xAFFC, CB_NAME_INDEX = 0xB4A1 };
enum { T_PLAYER = 0x2, T_ORDER = 0x8, T_ORDER_NUM = 0x20, T_CONTROLLER = 0x24, T_VERSUS = 0x28 };
/* the rule record's Pokemon each (menuCBRule_ParticipationPokemonMax2: a1A, when a1C is 0) */
enum { RULE_COUNT = 0x1A, RULE_COUNT_OFF = 0x1C };
/* VS MODE's battle floor, and its fade in (menuColosseumBattleMain) */
enum { FLOOR_VERSUS = 0x397, FADE_IN_SCRIPT = 0x05960008 };
/* both trainers are XD's own hero: VS MODE's other heroes (Colosseum's, Ruby's...) come from a Game Boy Advance or
 * another game's save, and the battle floor looks for the GBA they'd be played on */
enum { TRAINER_XD_HERO = 0x1388 };
/* the encounters menuCB_Battle uses for VS MODE (mode 0): a single battle (state 0) and a double (state 1) */
enum { ENCOUNTER_SINGLE = 5, ENCOUNTER_DOUBLE = 7, VERSUS_KIND = 0xB, KIND_SIZE = 0x20, VERSUS_PLAYERS = 4 };
/* fightGetFightResultId, as WS_ZENMETSU_CHECK sets it: side 1 or side 0 has nothing left, or both */
enum { RESULT_WON = 2, RESULT_LOST = 3, RESULT_DRAW = 7 };
/* the timers' most (the rule screen's two digits), and how long past a turn's time a game waits for the other's choice
 * before it takes the other game to have stopped (host/online.c's STALL_SECONDS) */
enum { STAGES = 6, RESULTS_WAIT = 60 * 60, STADIUM_SETTLES = 150, MOST_SECONDS = 99, MOST_MINUTES = 99, STALL_SECONDS = 120 };
#define TICKS_PER_SECOND (162000000u / 4u)

/* An action's data, by address: Colosseum's (on the wire) and XD's (fight_action_data_*) */
static const struct { u32 colo, xd; } ACTION_DATA[] = {
    {0x80375CA8u, 0x80413B98u},   /* waza: a move */
    {0x80375D30u, 0x80413C20u},   /* turn: a switch, running, giving in */
    {0x80375D70u, 0x80413C60u},   /* item */
    {0x80375CC8u, 0x80413BB8u},   /* kaisi: the battle's start */
    {0x80375D80u, 0x80413C70u},   /* syuuryou: its end */
};
static u32 action_data_to_wire(u32 xd)
{
    for (size_t i = 0; i < sizeof ACTION_DATA / sizeof ACTION_DATA[0]; i++) if (ACTION_DATA[i].xd == xd) return ACTION_DATA[i].colo;
    return xd;
}
static u32 action_data_from_wire(u32 colo)
{
    for (size_t i = 0; i < sizeof ACTION_DATA / sizeof ACTION_DATA[0]; i++) if (ACTION_DATA[i].colo == colo) return ACTION_DATA[i].xd;
    return colo;
}

extern void GSthreadSwitch(void);
extern void savedataCreate(u32 a, u32 b);
extern u32 gamedataGetStatus(u32 a, u32 kind);
extern void heroCreate(gptr hero, gptr name, u32 sex);
extern void heroInit(gptr hero);
extern s32 heroCatchPokemon(gptr hero, gptr pokemon, u32 a, u32 ball, u32 b);
extern u8 heroAddPokemon(gptr hero, gptr pokemon);
extern void pokemonCreate(gptr pokemon, u32 species, u32 level, gptr attest);
extern u32 pokemonCreateRndFit(gptr pokemon, s32 sex, s32 nature, s32 rare, u32 id);
extern void pokemonSetStatus(gptr pokemon, u32 species, u32 field, u32 index, u32 value);
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern void pokemonResetBasisStatus(gptr pokemon);
extern void pokemonWazaCreate(gptr pokemon, u32 slot, u32 waza);
extern void pokemonWazaInit(gptr pokemon, u32 slot);
extern void pokemonInit(gptr pokemon);
extern gptr itemDataBiosGetPtr(u32 item);
extern void menuCBBios_InitTrainerFromHero(gptr trainer, gptr hero, u32 id);
extern s32 menuCB_InitBattle(gptr cb);
extern void menuCBBios_LockContext(void);
extern void menuColosseumBattle(s32 mode);
extern void menuColosseumBattleExit(void);
extern void menuTitleBattlePreReadCheck(void);
extern void GSfloorPush(u32 floor);
extern void floorSetFadeScript(u32 out, u32 in);
extern void floorWaitForChange(void);
extern void toolentryTaisenInitPokemonOrder(s32 player);
extern s32 toolentryTaisenSetEtnryPokemonOrder(s32 player, s32 slot);
extern void toolentryTaisenEntryPokemon(s32 player);
extern gptr fightEncountDataBiosGetPtr(u32 id);
extern u8 fightEncountDataBiosGetFightKind(gptr encounter);
extern gptr fightKindDataBiosGetPtr(u32 kind);
extern u8 fightTrainerDB_GetKindDataId(u32 id);
extern gptr fightFloorGetValidFightSidePtr(u32 floor, u32 side);
extern gptr fightSideGetValidFightTrainerPtr(gptr side, u32 index);
extern gptr fightTrainerGetValidFightOutPokemonPtr(gptr trainer, u32 slot);
extern gptr fightOutPokemonCreateFightActionAttackWaza(gptr fop, s32 a, s32 kind, s32 c, gptr data, s32 waza, u16 target, s8 banme, u8 autoMake);
extern gptr fightOutPokemonCreateFightAction(gptr fop, s32 a, s32 kind, s32 c, gptr data, s32 buff);
extern u8 fightOutPokemonCheckFightActionSelect(gptr fop, u8 create);
extern u8 fightTrainerCheckDoFight(gptr trainer);
extern u16 fightGetFightResultId(void);
extern void fightFloorSetTuusinErrorFightResult(gptr floor);

typedef struct { u32 waza, slot, p2, p3, p4, p5, p6, p7, p8, p9; } Choice;
enum { WHY_LEFT, WHY_STALLED, WHY_PARTED, WHY_WATCHED_LEFT };

enum { MEMBER_NUMBERS = 27, NICKNAME = 10, LAST_MOVE = 354 /* Gen 3's: XD's Shadow moves come after */ };

/* The lines carry Colosseum's numbers (the launcher's, the rules file's) for species, moves and items, which are XD's
 * own up to the third generation's: a later generation's Pokemon, moves and Diamond and Pearl's items are numbered on
 * past XD's own rows (host/mechanics.c). Both games' battles then meet in the same numbers: the act lines' moves, the
 * digest (host/onlinedigest.c) and the log. */
extern u32 colo_xd_species(u32 species);
extern u32 colo_rules_species(u32 species);
extern u32 colo_xd_move(u32 move);
extern u32 colo_rules_move(u32 move);
extern u32 colo_xd_item(u32 item);
extern u32 colo_rules_item(u32 item);
_Static_assert(NICKNAME == CROSS_NICKNAME, "host/crossplay.h's nickname length");
extern void colo_pokemon_set_size(gptr pokemon, u32 hundredths);
typedef struct {
    int set;
    u32 species, rnd, trainer, ball, ability, item, friendship;
    u32 moves[4], ups[4], ivs[6], evs[6];
    u16 nickname[NICKNAME + 1];
    u16 look;                 /* a look forced on it (the launcher's Pokemon editor's Variant), + 1; 0 none */
    u32 size;                 /* the size kept with it, in hundredths (host/pokemonsize.c); 0 none: its personality's */
} Member;

/* crossplay=1: the other game may be Colosseum, and this battle plays by its rules where the two games' battles differ
 * (colo_online_effect_roll_le, colo_online_weight), and both games make their Pokemon by host/crossplay.c's one set */
typedef struct { int given, doubles, sleep, freeze, selfko, lastmon, hp, turn, battle, pick, crossplay, picktime; } Rules;
/* picktime: seconds each player has on the choosing screen (rules pick=1), then the first of their party go; 0 for no
 * limit; PICK_SECONDS when the line doesn't say (a launcher from before it) */
enum { PICK_SECONDS = 90, MOST_PICK_SECONDS = 600 };
void GXPC_ExtOverlaySet(int panel, const char* text);

static struct {
    int enabled, sock;
    int configured, side, level, size, stage;
    int ready, built, entered;
    u32 seed;
    char names[2][16];
    u16 party[2][TEAM];
    Member members[2][TEAM];
    u32 rng, draws;
    int stream, building, quiet;
    int local_done, gone, aborted, lost;
    int waiting;              /* a host with nobody to fight yet */
    int why;                  /* why the battle ended early (WHY_*): the other player went, or as below */
    char room[16];
    u32 over_at;
    int winner, gave_in, fighting;
    u32 out_seq;
    Choice records[MAX_RECORDS];
    int nrecords, recording;
    char queue[MAX_QUEUE][LINE];
    int queue_side[MAX_QUEUE];   /* which player's game each line is from */
    int queue_head, queue_len;
    char partial[LINE];
    int partial_len;
    gptr hero[2], pokemon, name, nickname;
    Rules rules;
    int pick_sent, their_pick[TEAM], their_picks;
    gptr rule;                /* the room's rules as VS MODE keeps a rule (MenuCBRule), while a clause or a timer is on */
    u64 clock_from;           /* when the battle's timer began here (colo_time_ticks), 0 before */
    u32 clock;                /* the battle's clock as the two games last said it, in tenths of a second */
    int time_up;              /* and it has run out */
    int choosing;             /* this player's choice is being made */
    u64 choice_from;          /* since then (colo_time_ticks) */
    s32 choice_left;          /* the seconds that were left when this player chose, -1 before */
    int said_up;              /* and the log has said this player's time is up */
    int swapped;              /* the joiner's screens before and after the battle have its side first */
    int their_shown, their_entered;   /* how many of the other player's picks the screen has, and all of them */
    u32 pick_tick;
    u64 pick_from;            /* when the choosing screen came up (colo_time_ticks) */
    u32 rested[2 * TEAM];     /* with the sleep rule as Smogon's: Pokemon asleep from their own Rest (sleeper) */
    ColoDigest turn_digest;   /* the battle's state as this turn's choices began (each game's act carries its own) */
    int turn_digest_made;
    ColoDigest irekae_digest, their_irekae_digest;   /* and as this player's, or the other's, replacement was asked for */
    int watching;             /* a spectator's game (config SIDE 2): both trainers' choices come from the players */
    struct { int given, hero; char file[LINE]; } look[2];   /* each player's hero (look lines) */
    int host_pick[TEAM], host_picks;   /* there, the host's picks (the other player's are their_pick) */
    int watch_acted;          /* this turn's host choice has gone in, and the joiner's can follow */
    int watch_text;           /* a spectator's battle text is open */
    int on_picks;             /* the choosing screen is up */
    int caught_up;            /* a spectator's game has played every turn it had waiting */
    ColoDigest watch_irekae_digest[2];
} o = { .sock = -1, .gave_in = -1, .choice_left = -1 };

int colo_online_enabled(void) { return o.enabled; }

/* menuNintendoWarningButton: an online game goes past XD's health warning by itself (as Colosseum's shows no title
 * online, series 51-online-no-title): it can come before the game connects, so it asks whether it will */
int colo_online_wanted(void) { extern int colo_netcoop_guest(void); return getenv("COLO_ONLINE") != NULL || getenv("COLO_BATTLE_LAB") != NULL || colo_netcoop_guest(); }
int colo_online_side(void) { return o.enabled && !o.watching ? o.side : 0; }

/* replay.c: a spectator's game that plays a saved battle */
extern int colo_replay_on(void);
extern int colo_replay_line(const char* line);
extern void colo_replay_hooks(void (*say)(const char*), void (*pump)(void));
extern void colo_replay_turn(void);
extern void colo_replay_over(void);
extern int colo_replay_seeking(void);
extern int colo_replay_wait_teams(void);
extern int colo_replay_wait_picks(void);
extern int colo_replay_wait_turn(void);

static void put(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void put(const char* fmt, ...)
{
    char line[LINE];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(line, sizeof line - 1, fmt, args);
    va_end(args);
    if (n < 0 || n >= (int)sizeof line - 1) return;
    colo_log("online: > %s\n", line);
    if (o.sock < 0) return;
    line[n++] = '\n';
    for (int at = 0; at < n;) {
        int sent = (int)send(o.sock, line + at, (size_t)(n - at), 0);
        if (sent <= 0) {
#ifdef _WIN32
            if (WSAGetLastError() == WSAEWOULDBLOCK) continue;
#else
            if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) continue;
#endif
            o.gone = 1;
            return;
        }
        at += sent;
    }
}

/* --- the lines from the launcher: as host/online.c reads them */

/* a line to the launcher, for replay.c */
static void say_line(const char* line) { put("%s", line); }
static void pump(void);

static void take_start(const char* line)
{
    unsigned seed; int v[2 * TEAM], used = 0;
    if (sscanf(line, "start %u %15s %15s%n", &seed, o.names[0], o.names[1], &used) != 3) return;
    line += used;
    for (int i = 0; i < 2 * TEAM; i++) {
        int n = 0;
        if (sscanf(line, "%d%n", &v[i], &n) != 1) return;
        line += n;
        o.party[i / TEAM][i % TEAM] = (u16)v[i];
    }
    o.seed = seed;
    o.ready = 1;
}

static int hex_digit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

/* member SIDE SLOT SPECIES PERSONALITY TRAINER-ID BALL ABILITY ITEM FRIENDSHIP (MOVE PP-UPS)x4 IVx6 EVx6 NICKNAME */
static void take_member(const char* line)
{
    int side, slot, used = 0;
    if (sscanf(line, "member %d %d%n", &side, &slot, &used) != 2 || side < 0 || side > 1 || slot < 0 || slot >= TEAM) return;
    line += used;
    u32 v[MEMBER_NUMBERS];
    for (int i = 0; i < MEMBER_NUMBERS; i++) {
        unsigned long value; int n = 0;
        if (sscanf(line, "%lu%n", &value, &n) != 1 || value > 0xFFFFFFFFul) return;
        v[i] = (u32)value;
        line += n;
    }
    Member* m = &o.members[side][slot];
    memset(m, 0, sizeof *m);
    m->species = v[0]; m->rnd = v[1]; m->trainer = v[2]; m->ball = v[3]; m->ability = v[4]; m->item = v[5]; m->friendship = v[6];
    for (int k = 0; k < 4; k++) { m->moves[k] = v[7 + k * 2]; m->ups[k] = v[8 + k * 2]; }
    for (int k = 0; k < 6; k++) { m->ivs[k] = v[15 + k]; m->evs[k] = v[21 + k]; }
    while (*line == ' ') line++;
    for (int k = 0; k < NICKNAME && hex_digit(line[0]) >= 0; k++, line += 4) {
        int d[4];
        for (int i = 0; i < 4; i++) if ((d[i] = hex_digit(line[i])) < 0) { m->nickname[0] = 0; goto done; }
        m->nickname[k] = (u16)(d[0] << 12 | d[1] << 8 | d[2] << 4 | d[3]);
    }
done:
    /* then, optionally, look=N: the look its save forces on it (host/pokemonlook.c's variant, 0-255), and size=N: the
     * size its save keeps with it (host/pokemonsize.c, which takes 30-200) */
    while ((line = strchr(line, ' ')) != NULL) {
        int value;
        line++;
        if (sscanf(line, "look=%d", &value) == 1 && value >= 0 && value <= 0xFF) m->look = (u16)(value + 1);
        else if (sscanf(line, "size=%d", &value) == 1 && value > 0) m->size = (u32)value;
    }
    m->set = 1;
}

static void take_rules(const char* line)
{
    static const struct { const char* key; size_t at; } keys[] = {
        {"double", offsetof(Rules, doubles)}, {"sleep", offsetof(Rules, sleep)}, {"freeze", offsetof(Rules, freeze)},
        {"selfko", offsetof(Rules, selfko)}, {"lastmon", offsetof(Rules, lastmon)}, {"hp", offsetof(Rules, hp)},
        {"pick", offsetof(Rules, pick)}, {"crossplay", offsetof(Rules, crossplay)},
    };
    Rules r = {1};
    r.picktime = PICK_SECONDS;
    for (line += 5; *line;) {
        char key[16]; int value, used = 0;
        while (*line == ' ') line++;
        if (sscanf(line, "%15[a-z]=%d%n", key, &value, &used) != 2) break;
        line += used;
        for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
            if (!strcmp(key, keys[i].key)) *(int*)((char*)&r + keys[i].at) = value < 0 ? 0 : value > 2 ? 2 : value;
        if (!strcmp(key, "turn")) r.turn = value < 0 ? 0 : value > MOST_SECONDS ? MOST_SECONDS : value;
        if (!strcmp(key, "battle")) r.battle = value < 0 ? 0 : value > MOST_MINUTES ? MOST_MINUTES : value;
        if (!strcmp(key, "picktime")) r.picktime = value < 0 ? 0 : value > MOST_PICK_SECONDS ? MOST_PICK_SECONDS : value;
    }
    o.rules = r;
}

/* pick COUNT SLOT...: the other player's picks (in a spectator's game, side 0's are the host's) */
static void take_pick(const char* line, int side)
{
    int count, used = 0, v[TEAM];
    int* picks = o.watching && side == 0 ? o.host_pick : o.their_pick;
    int* have = o.watching && side == 0 ? &o.host_picks : &o.their_picks;
    if (*have || sscanf(line, "pick %d%n", &count, &used) != 1 || count < 1 || count > TEAM) return;
    line += used;
    for (int i = 0; i < count; i++) {
        int n = 0;
        if (sscanf(line, "%d%n", &v[i], &n) != 1 || v[i] < 0 || v[i] >= TEAM) return;
        for (int k = 0; k < i; k++) if (v[k] == v[i]) return;
        line += n;
    }
    memcpy(picks, v, sizeof v);
    *have = count;
}

static void queue_line(const char* line, int side)
{
    if (o.queue_len >= MAX_QUEUE) { colo_log("online: too many lines waiting: one left out\n"); return; }
    int at = (o.queue_head + o.queue_len) % MAX_QUEUE;
    snprintf(o.queue[at], LINE, "%s", line);
    o.queue_side[at] = side;
    o.queue_len++;
}

/* from SIDE LINE: to a spectator's game, either player's line */
static void take_from(const char* line)
{
    int side, used = 0;
    if (!o.watching || sscanf(line, "from %d %n", &side, &used) != 1 || !used || side < 0 || side > 1) return;
    line += used;
    if (!strncmp(line, "pick ", 5)) take_pick(line, side);
    else if (!strncmp(line, "act ", 4) || !strncmp(line, "irekae ", 7)) queue_line(line, side);
}

/* --- Each player's hero, as host/online.c has them in Colosseum: look SIDE HERO [FILE], HERO 0 to 5 (Wes, Brendan, May,
 * Red, Leaf, Michael) and FILE a battle model of that hero the launcher repainted in the player's colours, laid out as
 * XD's pkx are. XD's disc carries Colosseum's battle models of the first five, which XD itself never uses, and Michael's
 * own (trainer_pkx_data row 1). The battle makes each trainer's model knowing its encounter slot
 * (patches/series-xd/280-xd-online-heroes.patch): colo_trainer_sequence gives an online side the model id LOOK_MODEL
 * plus its side, past the trainer model table, and colo_trainer_model names that hero's archive, or for a repainted
 * hero one of two archives of the story an online battle never loads, which colo_hd_models_open serves as the player's
 * file. A menu over the battle remakes the models from those ids. Without look lines (a launcher before them) both
 * trainers are Michael, as they always were. */
enum { LOOK_HEROES = 6, LOOK_MICHAEL = 5, LOOK_MODEL = 0x100, PKX_ENTRY_TYPE = 0xF };
#define TRAINER_PKX_DATA 0x8040CE88u   /* trainer_pkx_data: {group, resource} for each trainer model id */
static const struct { u32 group, resource; } HERO_PKX[LOOK_HEROES - 1] = {
    {0x9D, 0x02901E00u}, {0x37F, 0x06591E00u}, {0x37E, 0x06581E00u}, {0x502, 0x0B351E00u}, {0x501, 0x0B341E00u}};
static const char* const LOOK_ARCHIVE[2] = {"pkx_thief_m_1101.fsys", "pkx_sailor2_1101.fsys"};
static const struct { u32 group, resource; } LOOK_SPARE[2] = {{0x8B6, 0x18CD1E00u}, {0x88B, 0x186D1E00u}};

static void take_look(const char* line)
{
    int side, hero, used = 0;
    if (o.fighting || sscanf(line, "look %d %d%n", &side, &hero, &used) != 2 || side < 0 || side > 1 || hero < 0 || hero >= LOOK_HEROES) return;
    line += used;
    while (*line == ' ') line++;
    o.look[side].given = 1;
    o.look[side].hero = hero;
    snprintf(o.look[side].file, sizeof o.look[side].file, "%s", line);
}

/* the battle's trainer for an encounter slot: an online side's own hero, or 0 for the game's own */
u32 colo_trainer_sequence(s32 slot, u32 id)
{
    extern gptr Sequence_LoadTrainer(u32 id);
    extern void Sequence_SetVisibility(gptr seq, u32 visible);
    (void)id;
    int side = slot ? 1 : 0;
    if (!o.enabled || slot < 0 || slot > 1 || !o.look[side].given) return 0;
    gptr seq = Sequence_LoadTrainer(LOOK_MODEL + (u32)side);
    colo_log("online: XD side %d battles as hero %d%s: %s\n", side, o.look[side].hero, o.look[side].file[0] ? " in their colours" : "",
             seq ? "made" : "not made, the game's own instead");
    if (seq) Sequence_SetVisibility(seq, 0);
    return seq;
}

/* the archive and resource of a model id past the trainer model table: an online side's hero */
u32 colo_trainer_model(u32 index, gptr group, gptr resource)
{
    extern u32 colo_xd_player_model(u32 index, gptr group, gptr resource);   /* host/xd/player.c: the story's hero */
    if ((index & 0xFFFF) == 0x102) {   /* a co-op battle's other player (host/coopbattle.c COOP_MODEL) */
        extern int colo_coop_partner_hero(void);
        const int hero = colo_coop_partner_hero();
        u32 g, r;
        if (hero < 0 || hero >= LOOK_MICHAEL) { g = rd32(TRAINER_PKX_DATA + 8); r = rd32(TRAINER_PKX_DATA + 12); }
        else { g = HERO_PKX[hero].group; r = HERO_PKX[hero].resource; }
        wr32(group, g);
        wr32(resource, r);
        return 1;
    }
    if (!o.enabled) return colo_xd_player_model(index, group, resource);
    u32 side = (index & 0xFFFF) - LOOK_MODEL;
    if (side > 1 || !o.look[side].given) return 0;
    int hero = o.look[side].hero;
    u32 g, r;
    if (o.look[side].file[0]) { g = LOOK_SPARE[side].group; r = LOOK_SPARE[side].resource; }
    else if (hero == LOOK_MICHAEL) { g = rd32(TRAINER_PKX_DATA + 8); r = rd32(TRAINER_PKX_DATA + 12); }
    else { g = HERO_PKX[hero].group; r = HERO_PKX[hero].resource; }
    wr32(group, g);
    wr32(resource, r);
    return 1;
}

static u32 be32p_(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void put32_(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }

/* a player's file (the caller's to free): an XD pkx as ModelSequence::Load takes one, or NULL */
static u8* look_file(int side, u32* n)
{
    FILE* f = fopen(o.look[side].file, "rb");
    if (!f) { colo_log("online: side %d's hero: can't read %s\n", side, o.look[side].file); return NULL; }
    u8* data = NULL;
    long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (size >= 0x100 && size < (16 << 20) && !fseek(f, 0, SEEK_SET) && (data = malloc((size_t)size)) && fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        data = NULL;
    }
    fclose(f);
    /* the model's size, and type 0xC at 0x1A */
    if (!data || !be32p_(data) || be32p_(data) > (u32)size || (data[0x1A] << 8 | data[0x1B]) != 0xC) {
        colo_log("online: side %d's hero: %s isn't an XD battle model\n", side, o.look[side].file);
        free(data);
        return NULL;
    }
    *n = (u32)size;
    return data;
}

/* `entry`, an archive on the disc, served from now on as an archive of a single entry: `pkx` (an XD pkx, the caller's to
 * keep, as is what's returned) stored uncompressed, with the archive's own number and `resource` as the entry's id, as
 * host/xd/packs.c makes a pack's model archive. The archive's bytes, or NULL. */
u8* colo_xd_serve_pkx(int entry, u32 resource, const u8* pkx, u32 pkx_n, const char* label)
{
    u32 off, len; int dir;
    u8 head[0x20];
    if (!colo_fst_entry(entry, &off, &len, &dir) || dir || len < 0x40 || colo_disc_read(head, off, sizeof head) != (s64)sizeof head) return NULL;
    u32 toc = 0x100, end = (toc + pkx_n + 31) & ~31u, n = end + 0x20;
    u8* f = calloc(1, n);
    if (!f) return NULL;
    memcpy(f, "FSYS", 4); put32_(f + 4, 0x201); put32_(f + 8, be32p_(head + 8)); put32_(f + 0xC, 1);
    put32_(f + 0x10, 0x80000000u); put32_(f + 0x14, 3); put32_(f + 0x18, 0x40); put32_(f + 0x1C, toc); put32_(f + 0x20, n);
    put32_(f + 0x40, 0x60); put32_(f + 0x44, 0x70); put32_(f + 0x48, toc);
    put32_(f + 0x60, 0x80);
    snprintf((char*)f + 0x70, 0x10, "%s", label);
    u8* r = f + 0x80;
    put32_(r, resource); put32_(r + 4, toc); put32_(r + 8, pkx_n); put32_(r + 0x14, pkx_n);
    put32_(r + 0x20, PKX_ENTRY_TYPE); put32_(r + 0x24, 0x70);
    memcpy(f + toc, pkx, pkx_n);
    memcpy(f + n - 4, "FSYS", 4);
    if (colo_disc_rebuild(entry, f, n, len, NULL, 0)) return f;
    free(f);
    return NULL;
}

/* The game is opening a file (host/dvd.c): an archive a player's hero stands in for is served as one of a single entry,
 * the player's file (colo_xd_serve_pkx). */
void colo_hd_models_open(int entry)
{
    extern void colo_xd_player_open(int entry, const char* name);   /* host/xd/player.c: the heroes' models */
    extern void colo_language_open(int entry);                      /* host/language.c: a language pack's members */
    static u8* served[2];
    if (entry < 0 || (u32)entry >= colo_fst_count()) return;
    const char* name = colo_fst_name(entry);
    colo_language_open(entry);
    colo_xd_player_open(entry, name);
    if (!o.enabled) return;
    for (int side = 0; side < 2; side++) {
        if (served[side] || !o.look[side].given || !o.look[side].file[0] || strcmp(name, LOOK_ARCHIVE[side])) continue;
        u32 pkx_n = 0;
        u8* pkx = look_file(side, &pkx_n);
        if (!pkx) return;
        char label[16];
        snprintf(label, sizeof label, "hero_%d", side);
        if ((served[side] = colo_xd_serve_pkx(entry, LOOK_SPARE[side].resource, pkx, pkx_n, label))) colo_log("online: %s is a player's hero\n", name);
        free(pkx);
    }
}

static void take_line(const char* line)
{
    colo_log("online: < %s\n", line);
    if (colo_replay_line(line)) return;   /* a saved battle's (replay.c) */
    if (!strncmp(line, "rules", 5) && (line[5] == ' ' || !line[5])) take_rules(line);
    else if (!strcmp(line, "close")) {
        if (!o.ready) { colo_log("online: closed to start again\n"); fflush(NULL); _exit(0); }
    } else if (!strncmp(line, "config ", 7)) {
        if (sscanf(line, "config %d %d %d %d %15s", &o.side, &o.level, &o.size, &o.stage, o.room) >= 4) {
            o.configured = 1;
            o.watching = o.side == WATCHING;
            o.caught_up = 1;
            if (o.watching) colo_log("online: XD spectating\n");
        }
    } else if (!strncmp(line, "start ", 6)) take_start(line);
    else if (!strncmp(line, "member ", 7)) take_member(line);
    else if (!strncmp(line, "look ", 5)) take_look(line);
    else if (!strncmp(line, "from ", 5)) take_from(line);
    else if (!strcmp(line, "left")) { o.gone = 1; if (o.watching) o.why = WHY_WATCHED_LEFT; }
    else if (!strcmp(line, "lost")) o.lost = 1;
    else if (!strcmp(line, "back")) o.lost = 0;
    else if (o.watching) return;   /* a spectator's game takes its players' lines only as from lines */
    else if (!strncmp(line, "pick ", 5)) take_pick(line, 1 - o.side);
    else queue_line(line, 1 - o.side);
}

static void pump(void)
{
    if (!o.enabled || o.gone || o.sock < 0) return;
    char data[1024];
    for (;;) {
        int got = (int)recv(o.sock, data, sizeof data, 0);
        if (got == 0) { o.gone = 1; return; }
        if (got < 0) {
#ifdef _WIN32
            if (WSAGetLastError() != WSAEWOULDBLOCK) o.gone = 1;
#else
            if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) o.gone = 1;
#endif
            return;
        }
        for (int i = 0; i < got; i++) {
            if (data[i] == '\n') {
                o.partial[o.partial_len] = 0;
                take_line(o.partial);
                o.partial_len = 0;
            } else if (o.partial_len < LINE - 1) o.partial[o.partial_len++] = data[i];
        }
    }
}

static void setup_players(void)
{
    o.enabled = 1;
    colo_replay_hooks(say_line, pump);
    for (int i = 0; i < 2; i++) o.hero[i] = colo_low_alloc(HERO_SIZE + 8);
    o.pokemon = colo_low_alloc(0x100);
    o.name = colo_low_alloc(64);
    o.nickname = colo_low_alloc(2 * (NICKNAME + 1));
}

/* Run the same trainer fixtures as Colosseum, offline. The local player's
 * turn lines use the existing script reader and side 1 uses XD's trainer AI. */
static void lab_load(const char* file)
{
    FILE* f = fopen(file, "r");
    if (!f) colo_fatal("battle lab: can't read %s\n", file);
    setup_players();
    char line[LINE];
    int cpu = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, "cpu 1")) cpu = 1;
        else if (!strcmp(line, "double")) o.rules.doubles = 1;
        else if (!strncmp(line, "config ", 7) || !strncmp(line, "start ", 6) ||
                 !strncmp(line, "member ", 7) || !strncmp(line, "rules ", 6)) take_line(line);
    }
    fclose(f);
    if (!o.configured || !o.ready || o.side || !cpu) colo_fatal("battle lab: expected config 0, start and cpu 1\n");
}

static void connect_launcher(void)
{
    const char* lab = getenv("COLO_BATTLE_LAB");
    if (lab) { lab_load(lab); return; }
    const char* port = getenv("COLO_ONLINE");
    if (!port) return;
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa)) colo_fatal("online: no sockets\n");
#endif
    o.sock = (int)socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in to;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_port = htons((u16)atoi(port));
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(o.sock, (struct sockaddr*)&to, sizeof to)) colo_fatal("online: can't reach the launcher on port %s\n", port);
    int on = 1;
    setsockopt(o.sock, IPPROTO_TCP, TCP_NODELAY, (const char*)&on, sizeof on);
#ifdef _WIN32
    u_long nonblocking = 1;
    ioctlsocket(o.sock, FIONBIO, &nonblocking);
#else
    ioctl(o.sock, FIONBIO, &on);
#endif
    setup_players();
    put("hello %d", PROTOCOL);
    colo_log("online: Pokemon XD\n");
}

/* --- the battle's random numbers */

static u16 next_random(void)
{
    o.rng = o.rng * 1103515245u + 12345u;
    o.draws++;
    return (u16)(o.rng >> 16);
}

/* COLO_ONLINE_DRAWS=1, a test aid: each draw from the battle's stream is logged with the game functions it came from,
 * for finding where two games' battles part */
extern int colo_is_code(u64 a);
extern void colo_describe_code(u64 a, char* o, size_t n);
static void log_draw(u32 n, u16 r)
{
    /* the frame-pointer chain (game code keeps one), checked at each step: a GS thread's stack is small */
    char text[512]; int at = 0, found = 0;
    const u64* fp = (const u64*)__builtin_frame_address(0);
    for (int i = 0; i < 12 && fp && found < 4; i++) {
        u64 ret = fp[1];
        const u64* next = (const u64*)(uintptr_t)fp[0];
        if (colo_is_code(ret)) {
            char d[160];
            colo_describe_code(ret, d, sizeof d);
            char* cut = strstr(d, "  [");
            if (cut) *cut = 0;
            if (!strstr(d, "colo_online") && !strstr(d, "log_draw")) {
                at += snprintf(text + at, sizeof text - (size_t)at, " %s", d);
                found++;
            }
        }
        if (next <= fp || (uintptr_t)next - (uintptr_t)fp > 0x10000 || ((uintptr_t)next & 7)) break;
        fp = next;
    }
    colo_log("online: draw %u = %u from%s\n", n, r, text);
}

/* host/xd/fightrand.c: a number from the battle's stream for the battle's units, or -1 for HSD_Rand's */
s32 colo_online_rand(void)
{
    { extern s32 colo_netcoop_rand(void); const s32 c = colo_netcoop_rand(); if (c >= 0) return c; }   /* online co-op's battles (host/netcoop.c) */
    if (!o.enabled || !o.stream || o.quiet) return -1;
    u16 r = next_random();
    static int logging = -1;
    if (logging < 0) logging = getenv("COLO_ONLINE_DRAWS") != NULL;
    if (logging) log_draw(o.draws, r);
    return r;
}

/* HSD_Rand (random.cpp): while the teams are made, from the battle's stream, as Colosseum's GSrand (an online co-op
 * battle's trainers' teams too: host/netcoop.c colo_netcoop_team_rand) */
s32 colo_online_team_rand(void)
{
    if (!o.building) { extern s32 colo_netcoop_team_rand(void); return colo_netcoop_team_rand(); }
    return next_random();
}

/* WS_TSUIKA_CHECK: 1 when a move's added effect comes on a roll up to its chance (roll <= chance), as Colosseum's
 * wsCmd15 has it, where XD's own takes a roll below it (roll < chance): with a Colosseum game, the same rolls have to
 * give the same effects. CROSSPLAY.md, section 5. */
int colo_online_effect_roll_le(void)
{
    extern int colo_gen4_rules(void);   /* (Generation 4's roll is Platinum's <, in both games: host/gen4.c) */
    return o.enabled && o.rules.crossplay && !colo_gen4_rules() ? 1 : 0;
}

/* a room for both games (crossplay=1): host/gen4.c keeps the engine's timing for a fainted Pokemon's replacement there,
 * as Colosseum's game does in such a room (host/online.c's colo_online_crossplay) */
int colo_online_crossplay(void) { return o.enabled && o.rules.crossplay; }

/* fightSeqFloorJoutaiCheck: 1 when the turn's end sorts the Pokemon by speed alone, as Colosseum's fightSeqTurnEndAll
 * does, not by their actions first as XD's own does. With a Colosseum game the two have to have the same order (and
 * make the same rolls for a speed tie, which under Generation 4's rules is a roll each time two are compared), or the
 * games part at the next turn's choice. Under Generation 4's rules too, online or not: Platinum's end of turn goes by
 * its speed order, which leaves the moves' priority out (BattleSystem_SortMonSpeedOrder, host/gen4.c speed_order). */
int colo_online_colosseum_turn_end(void)
{
    extern int colo_gen4_rules(void);
    return (o.enabled && o.rules.crossplay) || colo_gen4_rules() ? 1 : 0;
}

/* WS_KETAGURI (Low Kick): a weight as the battle reads it. XD keeps a species' weight in tenths of a kilogram,
 * Colosseum in tenths of a pound, and both read it against the same table: with a Colosseum game, the pounds.
 * Colosseum's values are XD's converted as the Game Boy Advance games convert for their Pokedex (hectograms * 10000
 * / 4536, then rounded to a tenth of a pound): the same for all 411 species, compared from both games' own tables. */
u32 colo_online_weight(u32 weight)
{
    weight &= 0xFFFF;
    if (!o.enabled || !o.rules.crossplay) return weight;
    return (weight * 100000u / 4536u + 5u) / 10u;
}

/* --- the teams */

static int nickname_letter(u16 c)
{
    return (c >= 0x20 && c <= 0x7E) || (c >= 0xA0 && c <= 0x17F) || c == 0x2640 || c == 0x2642 || (c >= 0x3041 && c <= 0x30FE);
}

/* a later generation's move (host/xd/packs.c's rows, past the Shadow moves 355 to 374), as host/online.c takes one */
static int later_move(u32 id)
{
    gptr count = rd32(0x804E87F0u);   /* waza_data_number */
    return id >= 375 && count && id < rd32(count);
}

/* A Story party's Pokemon, from its member line: as host/online.c's make_theirs */
/* the look its save forces on it (the launcher's Pokemon editor's Variant, a member line's look=N): host/pokemonlook.c's
 * 'F' 'V' then the form, in the Pokemon's last bytes, which both games' made Pokemon keep */
static void put_look(gptr pokemon, const Member* m)
{
    colo_pokemon_set_size(pokemon, m->size);   /* (and its size=N) */
    if (!m->look) return;
    wr8(pokemon + 0xC1, 'F'); wr8(pokemon + 0xC1 + 1, 'V'); wr8(pokemon + 0xC1 + 2, (u8)(m->look - 1));
}

static void make_theirs(gptr pokemon, const Member* m)
{
    put_look(pokemon, m);
    pokemonSetStatus(pokemon, 0, 0x6F, 0, m->rnd);
    pokemonSetStatus(pokemon, 0, 0x75, 0, m->trainer);
    if (m->ball >= 1 && m->ball <= 16) pokemonSetStatus(pokemon, 0, 0x73, 0, m->ball);
    pokemonSetStatus(pokemon, 0, 0xB7, 0, m->ability == 1 && pokemonGetStatus(0, colo_xd_species(m->species), 0x17, 1) ? 1 : 0);
    /* slot 2: its hidden ability, where the species has one and the rules' mechanics have them (host/species.c) */
    colo_pokemon_set_hidden(pokemon, m->ability == 2 && colo_species_hidden_of(m->species));
    if (m->item <= 0xFFFF && (m->item == 0 || itemDataBiosGetPtr(colo_xd_item(m->item))))
        pokemonSetStatus(pokemon, 0, 0x82, 0, colo_xd_item(m->item));
    if (m->friendship <= 255) pokemonSetStatus(pokemon, 0, 0x99, 0, m->friendship);
    for (int k = 0; k < 6; k++) if (m->ivs[k] <= 31) pokemonSetStatus(pokemon, 0, 0x93 + (u32)k, 0, m->ivs[k]);
    u32 effort = 0;
    for (int k = 0; k < 6; k++) effort += m->evs[k] <= 255 ? m->evs[k] : 1000;
    if (effort <= 510) for (int k = 0; k < 6; k++) pokemonSetStatus(pokemon, 0, 0x8D + (u32)k, 0, m->evs[k]);
    u32 moves[4], ups[4], count = 0;
    for (int k = 0; k < 4; k++) {
        u32 id = m->moves[k] <= 0xFFFF ? colo_xd_move(m->moves[k]) : 0;
        if (id == 0 || (id > LAST_MOVE && !later_move(id))) continue;
        int again = 0;
        for (u32 i = 0; i < count; i++) again |= moves[i] == id;
        if (again) continue;
        moves[count] = id; ups[count++] = m->ups[k] <= 3 ? m->ups[k] : 0;
    }
    if (count)
        for (u32 k = 0; k < 4; k++) {
            if (k >= count) { pokemonWazaInit(pokemon, k); continue; }
            pokemonWazaCreate(pokemon, k, moves[k]);
            pokemonSetStatus(pokemon, 0, 0x81, k, ups[k]);
            pokemonSetStatus(pokemon, 0, 0x80, k, 0xFF);
        }
    int length = 0, good = m->nickname[0] != 0;
    for (; length < NICKNAME && m->nickname[length]; length++) good &= nickname_letter(m->nickname[length]);
    if (good) {
        for (int k = 0; k < length; k++) wr16(o.nickname + (u32)k * 2, m->nickname[k]);
        wr16(o.nickname + (u32)length * 2, 0);
        pokemonSetStatus(pokemon, 0, 0x77, 0, o.nickname);
    }
}

/* a Pokemon, for the log: what the two games must agree on */
static void log_pokemon(int side, int slot, gptr p)
{
    colo_log("online: team %d.%d species %u level %u personality %08x ability %u item %u moves %u %u %u %u ivs %u %u %u %u %u %u"
             " evs %u %u %u %u %u %u\n", side, slot,
             colo_rules_species(pokemonGetStatus(p, 0, 0x6E, 0)), pokemonGetStatus(p, 0, 0x7A, 0) & 0xFF, pokemonGetStatus(p, 0, 0x6F, 0),
             pokemonGetStatus(p, 0, 0xB7, 0) & 0xFF, colo_rules_item(pokemonGetStatus(p, 0, 0x82, 0)),
             colo_rules_move(pokemonGetStatus(p, 0, 0x7F, 0)), colo_rules_move(pokemonGetStatus(p, 0, 0x7F, 1)),
             colo_rules_move(pokemonGetStatus(p, 0, 0x7F, 2)), colo_rules_move(pokemonGetStatus(p, 0, 0x7F, 3)),
             pokemonGetStatus(p, 0, 0x93, 0) & 0xFF, pokemonGetStatus(p, 0, 0x94, 0) & 0xFF, pokemonGetStatus(p, 0, 0x95, 0) & 0xFF,
             pokemonGetStatus(p, 0, 0x96, 0) & 0xFF, pokemonGetStatus(p, 0, 0x97, 0) & 0xFF, pokemonGetStatus(p, 0, 0x98, 0) & 0xFF,
             pokemonGetStatus(p, 0, 0x8D, 0) & 0xFF, pokemonGetStatus(p, 0, 0x8E, 0) & 0xFF, pokemonGetStatus(p, 0, 0x8F, 0) & 0xFF,
             pokemonGetStatus(p, 0, 0x90, 0) & 0xFF, pokemonGetStatus(p, 0, 0x91, 0) & 0xFF, pokemonGetStatus(p, 0, 0x92, 0) & 0xFF);
}

/* a member line as host/crossplay.c takes it (in the lines' numbers, as Colosseum's game takes it) */
static void cross_line(const Member* m, ColoCrossMember* c)
{
    c->species = m->species; c->rnd = m->rnd; c->trainer = m->trainer; c->ball = m->ball; c->ability = m->ability;
    c->item = m->item; c->friendship = m->friendship;
    memcpy(c->moves, m->moves, sizeof c->moves); memcpy(c->ups, m->ups, sizeof c->ups);
    memcpy(c->ivs, m->ivs, sizeof c->ivs); memcpy(c->evs, m->evs, sizeof c->evs);
    memcpy(c->nickname, m->nickname, sizeof c->nickname);
}

static void build_team(int side)
{
    gptr hero = o.hero[side];
    const char* name = o.names[side];
    for (int i = 0; i < 16; i++) { wr16(o.name + (u32)i * 2, name[i] == '_' ? ' ' : (u8)name[i]); if (!name[i]) break; }
    wr16(o.name + 30, 0);
    memset(G(hero), 0, HERO_SIZE);
    heroCreate(hero, o.name, 0);
    gptr attest = gamedataGetStatus(0, 1);
    for (int j = 0; j < TEAM; j++) {
        if (!o.party[side][j]) continue;
        const Member* m = &o.members[side][j];
        /* a room for both games: Colosseum's game makes the same Pokemon from the same lines by the same rule */
        if (o.rules.crossplay) {
            ColoCrossMember line, made;
            if (m->set) cross_line(m, &line);
            if (!colo_cross_member(side, j, o.party[side][j], m->set ? &line : NULL, &made)) continue;
            /* (then in XD's numbers) */
            made.species = colo_xd_species(made.species);
            made.item = colo_xd_item(made.item);
            for (int k = 0; k < 4; k++) made.moves[k] = made.moves[k] ? colo_xd_move(made.moves[k]) : 0;
            memset(G(o.pokemon), 0, POKEMON_SIZE);
            pokemonCreate(o.pokemon, made.species, (u32)o.level, attest);
            colo_cross_make(o.pokemon, &made, o.nickname);
            if (m->set) put_look(o.pokemon, m);   /* (a look is the same in both games: the 3DS's form) */
            pokemonResetBasisStatus(o.pokemon);
            heroAddPokemon(hero, o.pokemon);
            log_pokemon(side, j, o.pokemon);
            continue;
        }
        memset(G(o.pokemon), 0, POKEMON_SIZE);
        pokemonCreate(o.pokemon, colo_xd_species(o.party[side][j]), (u32)o.level, attest);
        if (m->set && m->species == o.party[side][j]) {
            make_theirs(o.pokemon, m);
            pokemonResetBasisStatus(o.pokemon);
            heroAddPokemon(hero, o.pokemon);
            log_pokemon(side, j, o.pokemon);
            continue;
        }
        for (u32 stat = 0x93; stat <= 0x98; stat++) pokemonSetStatus(o.pokemon, 0, stat, 0, 31);
        pokemonSetStatus(o.pokemon, 0, 0x6F, 0, pokemonCreateRndFit(o.pokemon, -1, 0, 0, 0));
        pokemonResetBasisStatus(o.pokemon);
        heroCatchPokemon(hero, o.pokemon, 0, 4, 0);
        log_pokemon(side, j, o.pokemon);
    }
}

/* --- the title: an online game shows none, and goes to VS MODE */

static void connect_once(void)
{
    static int init;
    if (!init) { init = 1; connect_launcher(); }
}

int colo_online_title(void)
{
    /* online co-op's joining game shows no title either: it takes the host's game (host/netcoop.c) */
    { extern int colo_netcoop_title(void); if (colo_netcoop_title()) return 1; }
    connect_once();
    if (!o.enabled) return 0;
    while (!o.configured) { pump(); GSthreadSwitch(); }
    /* a joiner's start comes right behind its config, and the relay's for both games once both are in */
    for (int n = 0; n < 120 && !o.ready && !o.gone; n++) { pump(); GSthreadSwitch(); }
    /* a host with nobody to fight yet waits in VS MODE (colo_online_versus), and the launcher starts it again for the
     * battle */
    if (!o.ready) o.waiting = 1;
    if (o.side < 0 || o.side > WATCHING) o.side = 0;
    if (o.level < 1 || o.level > 100) o.level = 50;
    if (o.size < 1 || o.size > TEAM) o.size = TEAM;
    if (o.stage < 0 || o.stage >= STAGES) o.stage = 0;
    /* what a title with no memory card makes, and what it waits for before VS MODE */
    savedataCreate(0, 0);
    menuTitleBattlePreReadCheck();   /* as the top menu does before VS MODE */
    colo_log(o.waiting ? "online: to VS MODE, to wait\n" : "online: to VS MODE\n");
    menuColosseumBattle(0);
    for (;;) GSthreadSwitch();
}

/* the versus battle's fight kind, logged (the flags the two games' battles must have alike) */
static void log_kind(const char* what, u32 kind)
{
    gptr k = fightKindDataBiosGetPtr(kind);
    if (!k) return;
    char text[3 * KIND_SIZE + 1];
    for (u32 i = 0; i < KIND_SIZE; i++) snprintf(text + i * 3, 4, "%02x ", rd8(k + i));
    colo_log("online: %s fight kind %#x: %s\n", what, kind, text);
}

/* whether the battle plays by a rule record: a clause or a timer is on, as host/online.c's has_rule */
static int has_rule(void)
{
    const Rules* r = &o.rules;
    return r->sleep || r->freeze || r->selfko || r->lastmon || r->turn || r->battle;
}

/* The room's clauses and timers as a rule record (MenuCBRule, the same layout as Colosseum's rule_record, which
 * host/online.c's make_rule fills the same way): levels 1 to 100. menuCBBios_CurrentRule gives it to the battle
 * (colo_online_rule). Smogon's sleep clause (sleep=2) is the game's own count with a Pokemon's own Rest left out
 * (colo_online_counts_status). */
static void make_rule(void)
{
    const Rules* r = &o.rules;
    if (!has_rule()) return;
    if (!o.rule) o.rule = colo_low_alloc(RULE_SIZE);
    for (u32 i = 0; i < RULE_SIZE; i++) wr8(o.rule + i, 0);
    wr16(o.rule + 0x0, 1); wr16(o.rule + 0x2, 100); wr16(o.rule + 0x4, 600); wr16(o.rule + 0x6, 1);
    wr8(o.rule + 0xC, 1); wr8(o.rule + 0xD, 1);
    wr8(o.rule + 0xE, r->sleep ? 0 : 1);           /* "two or more can sleep" */
    wr8(o.rule + 0xF, r->freeze ? 0 : 1);          /* "two or more can be frozen" */
    wr8(o.rule + 0x10, 1);                         /* Skill Swap */
    wr8(o.rule + 0x11, r->selfko ? 1 : 0);         /* Selfdestruct or Explosion: the user loses a tie */
    wr8(o.rule + 0x12, r->lastmon ? 0 : 1);        /* Perish Song and Destiny Bond on a last Pokemon */
    wr8(o.rule + 0x13, 1);                         /* SonicBoom and Dragon Rage */
    /* the battle's minutes and each choice's seconds (menuCBRule_GetBattleTimeLimit, GetCommandTimeLimit: the battle's
     * timer and the choice countdown are on when more than 0, fightFloorIsUseFightTimerAll/Command), or none as the
     * presets have it: less than 0 */
    wr16(o.rule + 0x14, r->battle ? (u16)r->battle : 0xFFC4);
    /* (not the presets' -20 here: the battle's callers take menuCBRule_GetCommandTimeLimit's s16 as an s32 and read
     * 65516, which turned the choice countdown on, showing "Command 65512", in any room with a clause and no turn
     * timer; 0 is no countdown as well) */
    wr16(o.rule + 0x16, r->turn ? (u16)r->turn : 0);
    wr16(o.rule + RULE_COUNT, (u16)o.size);
}

/* menuCBBios_CurrentRule: the room's rules in place of VS MODE's, while a clause or a timer is on */
gptr colo_online_rule(void) { return o.enabled && o.built && o.rule && has_rule() ? o.rule : 0; }

/* The versus battle's fight kind (VS MODE's, 0xB) as Colosseum's online battles have theirs (kind 0xC, with
 * colo_online_floor_status): critical hits and Soul Dew on, no badge boosts, no Shadow Pokemon's Hyper Mode, the
 * trainers' intro on (floor field 0x33 there: its animation draws a number from the battle's stream before the first
 * turn, fightActionFlowKaisiPreSubLoad in both games), and the rule record's clauses checked when the room has one
 * (Colosseum's floor field 0x34). Written in the game's copy of the table (common_rel's):
 * the game ends with the battle. */
enum { KIND_BADGE = 1, KIND_CRITICAL = 14, KIND_SOUL_DEW = 17, KIND_HYPER_MODE = 22, KIND_INTRO = 24, KIND_RULES = 25 };
static void set_kind(u32 kind)
{
    gptr k = fightKindDataBiosGetPtr(kind);
    if (!k) return;
    wr8(k + KIND_BADGE, 0); wr8(k + KIND_CRITICAL, 1); wr8(k + KIND_SOUL_DEW, 1);
    wr8(k + KIND_HYPER_MODE, 0); wr8(k + KIND_INTRO, 1); wr8(k + KIND_RULES, has_rule() ? 1 : 0);
}

/* A host with nobody to fight yet waits in VS MODE's menu floor, with its backdrop and music and a message that says
 * why nothing is happening, as Colosseum's waits in its stadium (host/online.c's go_to_stadium and show_waiting). XD
 * has words of its own for this ("Awaiting connection..."); with a room code, the message is Colosseum's, put in the
 * text of one about controllers, which an online game never shows. The launcher starts this game again for the
 * battle (restart), or closes it (close). */
enum { MSG_AWAITING = 0x442F, MSG_SPARE = 0x4436, SOUND_VS_MENU = 0x568, WIN_MSG_SYSTEM = 2 };
extern gptr GSmsgGetGSchar(u32 key);
extern s32 winMsgOpen(s32 type, gptr msg, s32 a, s32 b);
extern s32 soundOpenPlay(u32 id, s32 vol, s32 pri);
extern void menuTopOpenFlashBack(void);
extern void menuCB_FlashStart(u32 start);
static u32 waiting_message(void)
{
    char text[64];
    if (!o.room[0]) return MSG_AWAITING;
    snprintf(text, sizeof text, "Waiting in room %s", o.room);
    gptr message = GSmsgGetGSchar(MSG_SPARE);
    if (!message) return MSG_AWAITING;
    u32 room = 0;
    while (rd16(message + room * 2)) room++;
    if (strlen(text) + 1 > room) return MSG_AWAITING;
    u32 length = 0;
    for (; text[length]; length++) wr16(message + length * 2, (u8)text[length]);
    wr16(message + length * 2, 0);
    return MSG_SPARE;
}

static void wait_for_challenger(void)
{
    /* VS MODE's backdrop: the top menu's animation (window 0x119, which the top menu opens before VS MODE), played
     * into VS MODE's part as the menu does as it begins (menuColosseumBattleMain) */
    menuTopOpenFlashBack();
    menuCB_FlashStart(1);
    soundOpenPlay(SOUND_VS_MENU, 0, 0xFF);
    for (u32 n = 0; !o.ready && !o.gone; n++) {
        pump();
        if (n == STADIUM_SETTLES) {
            put("waiting");
            winMsgOpen(WIN_MSG_SYSTEM, waiting_message(), 0, 0);
            colo_log("online: waiting in VS MODE%s%s\n", o.room[0] ? " for room " : "", o.room);
        }
        GSthreadSwitch();
    }
    if (o.ready) { put("restart"); colo_log("online: a challenger: to the battle\n"); }
    fflush(NULL);
    _exit(0);
}

/* VS MODE's menu floor (menuColosseumBattleMain): the battle as its menus would set it up, with both players' teams */
int colo_online_versus(void)
{
    if (!o.enabled) return 0;
    if (o.waiting) wait_for_challenger();
    /* the teams, from the battle's stream so that both games make the same Pokemon */
    o.rng = o.seed; o.building = 1;
    for (int side = 0; side < 2; side++) build_team(side);
    o.building = 0; o.built = 1;
    colo_log("online: teams made, %u draws\n", o.draws);   /* (CHECK counts them too, as Colosseum's does) */
    wr32(CB + CB_MODE, 0);
    wr32(CB + CB_STATE, o.rules.doubles ? 1 : 0);
    wr32(CB + CB_RULE_TYPE, 0);
    wr32(CB + CB_SELECTION, (u32)o.stage);
    wr32(CB + CB_FLOOR_SELECT, (u32)o.stage);
    wr8(CB + CB_NAME_INDEX, 0);
    /* VS MODE's players each with a controller (Quick Battle's "VS friend"): the choosing screen reads the first
     * player's from its Control Pad only then (menuCBPokemonEntryButtonTask) */
    wr32(CB + CB_VERSUS, VERSUS_PLAYERS);
    for (int i = 0; i < 2; i++) {
        gptr t = CB + CB_TRAINER_ORG + (u32)i * TRAINER_SIZE;
        u32 id = TRAINER_XD_HERO;
        menuCBBios_InitTrainerFromHero(t, o.hero[i], id);
        wr16(t + T_PLAYER, (u16)i);
        wr32(t + T_CONTROLLER, (u32)i + 1);
        wr32(t + T_VERSUS, (u32)i);
        colo_log("online: trainer %d is %#x, kind %u\n", i, id, fightTrainerDB_GetKindDataId(id));
    }
    /* VS MODE's third and fourth players (a four-player battle's) aren't here: no controller, and no GBA to look for
     * (menuCB_GetDisconnectedGBA) */
    for (int i = 2; i < 4; i++) wr32(CB + CB_TRAINER_ORG + (u32)i * TRAINER_SIZE + T_CONTROLLER, 0);
    gptr rule = CB + CB_RULE;
    wr16(rule + RULE_COUNT, (u16)o.size);
    wr16(rule + RULE_COUNT_OFF, 0);
    make_rule();
    menuCB_InitBattle(CB);
    for (int i = 0; i < 2; i++) {
        toolentryTaisenInitPokemonOrder(i);
        for (int k = 0; k < o.size; k++) toolentryTaisenSetEtnryPokemonOrder(i, k);
        toolentryTaisenEntryPokemon(i);
    }
    u32 encounter = o.rules.doubles ? ENCOUNTER_DOUBLE : ENCOUNTER_SINGLE;
    u32 kind = fightEncountDataBiosGetFightKind(fightEncountDataBiosGetPtr(encounter));
    log_kind("versus", kind);
    set_kind(kind);
    log_kind("online", kind);
    colo_log("online: set up, side %d, level %d, %d each, %s battle, stage %d, rules: %s%s%s%s%s\n", o.side, o.level, o.size,
             o.rules.doubles ? "double" : "single", o.stage, o.rules.sleep == 2 ? "sleep (Smogon's) " : o.rules.sleep ? "sleep " : "",
             o.rules.freeze ? "freeze " : "", o.rules.selfko ? "selfko " : "", o.rules.lastmon ? "lastmon " : "", o.rules.hp ? "hp" : "");
    /* the launcher looks for these words to know that this game has timers (Colosseum's says "online: turn timer"; an XD
     * before these had that line without the timers, so the launcher can't go by it for XD) */
    colo_log("online: XD turn timer %d s, battle timer %d min\n", o.rules.turn, o.rules.battle);
    colo_log("online: time to choose %d s\n", o.rules.picktime);   /* (the launcher's sign of picktime=) */
    /* and for these, to know that the players pick their Pokemon on the game's screen (Colosseum's: "online: picks, ") */
    colo_log("online: XD picks, %s\n", o.rules.pick && o.size < TEAM ? "on the game's screen" : "none");
    colo_log("online: crossplay %s\n", o.rules.crossplay ? "on: Colosseum's rules where the battles differ" : "off");
    colo_log("online: crossplay set %s\n", o.rules.crossplay ? "on: the Pokemon both games have" : "off");
    /* and for this, to know which games this one battles alike (host/battleversion.h; the same number as Colosseum's) */
    colo_log("%s", COLO_BATTLE_VERSION_LINE);
    /* and for these, to know that this game plays a room with Pokemon Platinum's battle rules: the room's rules file
     * (COLO_POKEMON_PACKS, host/xd/packs.c) has them, and the lines' later generation's Pokemon, moves and items are
     * turned into XD's numbers */
    { extern int colo_gen4_rules(void); colo_log("online: XD Platinum rules %s\n", colo_gen4_rules() ? "on" : "off"); }
    /* as the menu leaves for its battle floor (menuColosseumBattleMain, menu 0xB1) */
    menuCBBios_LockContext();
    menuColosseumBattleExit();
    o.entered = 1;
    GSfloorPush(FLOOR_VERSUS);
    floorSetFadeScript(0, FADE_IN_SCRIPT);
    floorWaitForChange();
    for (;;) GSthreadSwitch();
}

/* --- The screens around the battle, VS MODE's own (menuToolBattleMain, the script of its battle floor): both trainers
 * and their Pokemon, each player choosing which of theirs to bring where the room has that (menuCB_PokemonEntry), the
 * battle, and how it ended, as host/online.c has Colosseum's Battle Mode screens. The game has them for players at one
 * console: the choosing screen reads its first player's Control Pad and takes the others' choices from their Game Boy
 * Advance. So each game shows its own player first on these screens, a joiner's with the two players changed over
 * while they're up (the battle itself has the host first in both games), and the second player's choices are the
 * other player's, from their game. */
enum { PICK_WORK = 0x804351E0u, PICK_TRACK = 0x160, PICK_TRACK_SIZE = 12 * 4, CB_PICK_STATE = 0xB108, CB_PICK_LOOK = 0xB104 };
enum { SOUND_PICK = 0x19, PICK_EVERY = 12 };
/* The time this player has left on the choosing screen, at the right of the window (sms_gx's status panel), red in
 * its last ten seconds: -1 hides it */
enum { OVERLAY_STATUS = 1, PICK_TIME_RED = 10 };
static void show_pick_time(int left)
{
    static int shown = -1;
    if (left == shown) return;
    shown = left;
    char text[48] = "";
    if (left >= 0) snprintf(text, sizeof text, left <= PICK_TIME_RED ? "#ff6a6a Time to choose: %d s" : "Time to choose: %d s", left);
    GXPC_ExtOverlaySet(OVERLAY_STATUS, text);
}

extern s32 toolentryTaisengetEtnryPokemonOrderNum(s32 player);
extern s32 toolentryTaisenGetEtnryPokemonOrder(s32 player, s32 index);
extern u8 GSsndPlay(u32 id, s32 a, u32 b);

static int picks(void) { return o.rules.pick && o.size < TEAM; }

/* the joiner's two players change places; each place keeps its controller, number and side on these screens */
static void swap_entries(void)
{
    static u8 held[TRAINER_SIZE];
    void *a = G(CB + CB_TRAINER), *b = G(CB + CB_TRAINER + TRAINER_SIZE);
    memcpy(held, a, TRAINER_SIZE); memcpy(a, b, TRAINER_SIZE); memcpy(b, held, TRAINER_SIZE);
    for (u32 i = 0; i < 2; i++) {
        gptr t = CB + CB_TRAINER + i * TRAINER_SIZE;
        wr16(t + T_PLAYER, (u16)i); wr32(t + T_CONTROLLER, i + 1); wr32(t + T_VERSUS, i);
    }
    o.swapped = !o.swapped;
}

/* menuToolBattleMain: before its first screen (0), after the Pokemon are chosen (1), and after the battle (2) */
void colo_online_screens(s32 stage)
{
    if (!o.enabled) return;
    if (stage == 1) { o.on_picks = 0; show_pick_time(-1); }
    if (stage == 2) o.fighting = 0;
    if (o.side == 1 && o.swapped != (stage != 1)) swap_entries();
}

/* The battle's result as these screens show it (the results' WIN and LOSE, _menuCB_FlashStart_WINLOSE), the first
 * player's: this player's */
s32 colo_online_result(s32 result)
{
    if (!o.enabled || !o.over_at) return result;
    s32 mine = o.winner < 0 ? RESULT_DRAW : o.winner == (o.swapped ? 1 : 0) ? RESULT_WON : RESULT_LOST;
    colo_log("online: results screen: battle's result %d, winner %d, shown as %d\n", result, o.winner, mine);
    return mine;
}

/* _menuCB_FlashEnd_VS, with both trainers and their Pokemon on the VS screen before it ends (series-xd 705): a replay
 * played a turn at a time waits there until it's told to go on, the screen as it is meanwhile */
void colo_online_vs_hold(void)
{
    if (o.enabled && o.watching) while (colo_replay_wait_teams()) { pump(); GSthreadSwitch(); }
}

/* menuCB_PokemonEntry: -1 to show the choosing screen (the room has picks), else 0xB1, the screen's own answer when
 * it's done, with every Pokemon as the party has it (colo_online_versus set the order) */
s32 colo_online_pick(void)
{
    if (!o.enabled) return -1;
    return picks() ? -1 : 0xB1;
}

/* The choosing screen, each frame (menuCB_PokemonEntry's loop; READY: this player has chosen): the second player's
 * choices are the other player's. They show once this player's are made, one at a time as a player's do, and this
 * player's go to the other game. Says what the screen is to take as done: 1 the second player, 2 this one (out of
 * time: what's chosen so far, then the party in its order). */
s32 colo_online_pick_frame(s32 ready)
{
    if (!o.enabled) return 0;
    pump();
    if (o.gone) {
        colo_log("online: the other player left before the battle\n");
        fflush(NULL);
        _exit(0);
    }
    s32 done = 0;
    o.on_picks = 1;
    /* a spectator's game: the host's picks are the first player's, all at once when they come (its controller has no
     * say: colo_online_blocks_pad), and the joiner's appear after them as a player sees the other's */
    if (o.watching) {
        /* (a replay a turn at a time shows the picks once it's told to go on) */
        if (colo_replay_wait_picks()) return done;
        if (!ready && o.host_picks && (s32)rd32(CB + CB_PICK_STATE) < 1 && (s32)rd32(CB + CB_PICK_LOOK) < 0) {
            for (int i = 0; i < o.host_picks; i++) toolentryTaisenSetEtnryPokemonOrder(0, o.host_pick[i]);
            wr32(CB + CB_PICK_STATE, 2);
            ready = 1;
            done |= 2;
            colo_log("online: XD spectating, the host's %d picks\n", o.host_picks);
        }
        o.pick_sent = 1;
    }
    if (!o.pick_from) o.pick_from = colo_time_ticks();
    /* out of time, with the screen still asking (not while it asks whether that's all, or shows a Pokemon) */
    if (!o.watching && o.rules.picktime && !ready && (s32)rd32(CB + CB_PICK_STATE) < 1 && (s32)rd32(CB + CB_PICK_LOOK) < 0
        && colo_time_ticks() - o.pick_from > (u64)o.rules.picktime * TICKS_PER_SECOND) {
        for (s32 slot = 0; slot < TEAM; slot++) toolentryTaisenSetEtnryPokemonOrder(0, slot);   /* refused once full, or twice */
        wr32(CB + CB_PICK_STATE, 2);
        ready = 1;
        done |= 2;
        colo_log("online: no picks in %d s: the first of the party\n", o.rules.picktime);
    }
    /* how long is left, while this player chooses (none with no limit, nor once they've chosen) */
    if (!o.watching && o.rules.picktime && !ready) {
        s64 left = (s64)o.rules.picktime - (s64)((colo_time_ticks() - o.pick_from) / TICKS_PER_SECOND);
        show_pick_time(left < 0 ? 0 : (int)left);
    } else show_pick_time(-1);
    if (!ready) return done;
    if (!o.pick_sent) {
        char line[64]; int count = 0, at = 0;
        char slots[48]; slots[0] = 0;
        for (s32 i = 0; i < toolentryTaisengetEtnryPokemonOrderNum(0) && i < TEAM; i++) {
            s32 slot = toolentryTaisenGetEtnryPokemonOrder(0, i);
            if (slot < 0 || slot >= TEAM) continue;   /* 0xF: no more (A with enough chosen) */
            at += snprintf(slots + at, sizeof slots - (size_t)at, " %d", slot);
            count++;
        }
        snprintf(line, sizeof line, "pick %d%s", count, slots);
        put("%s", line);
        o.pick_sent = 1;
    }
    if (o.their_shown < o.their_picks && ++o.pick_tick % PICK_EVERY == 0) {
        s32 slot = toolentryTaisenSetEtnryPokemonOrder(1, o.their_pick[o.their_shown++]);
        if (slot >= 0 && slot < TEAM) {
            gptr track = PICK_WORK + PICK_TRACK + PICK_TRACK_SIZE;
            GSsndPlay(SOUND_PICK, 0, 0);
            wrf32(track + (u32)slot * 4, (f32)((5 - slot) * 0x18));
            wrf32(track + (u32)(slot + 6) * 4, 0.0f);
        }
    }
    if (o.their_picks && o.their_shown >= o.their_picks && !o.their_entered && ++o.pick_tick % PICK_EVERY == 0) {
        o.their_entered = 1;
        done |= 1;
        colo_log("online: picks: this player's sent, the other player's %d shown\n", o.their_picks);
    }
    return done;
}

/* menuCB_BattleResult: the result as VS MODE shows it, until the player has seen it (A or Start, from 10 s on, as
 * Colosseum's results screen takes them once its animation is over, which gives a slower game time to reach its own
 * result before this one goes; or a minute); then the game ends */
extern u32 GSinputButtonsPressed(u32 device);
extern u32 GSinputButtonsChanged(u32 device);
enum { RESULTS_SETTLE = 600, BUTTON_A = 0x100, BUTTON_START = 0x1000 };
void colo_online_results(void)
{
    if (!o.enabled) return;
    for (u32 n = 0; n < RESULTS_WAIT; n++) {
        if (n >= RESULTS_SETTLE && (GSinputButtonsPressed(1) & GSinputButtonsChanged(1) & (BUTTON_A | BUTTON_START))) break;
        GSthreadSwitch();
    }
    colo_log("online: battle over, winner %d\n", o.winner);
    fflush(NULL);
    _exit(0);
}

/* --- the battle */

static gptr trainer_of(int side) { return fightSideGetValidFightTrainerPtr(fightFloorGetValidFightSidePtr(0, (u32)side), 0); }
static int side_of(gptr trainer) { return trainer == trainer_of(0) ? 0 : 1; }

/* The battle's end over a lost link says "Connection to the Game Boy Advance system has failed. Ending the battle."
 * (fightMain, message 0x5011): online, its text says what happened instead. The game's text keeps a new line as
 * 0xFFFF and a byte 0 (the letters after it fall on odd addresses), so it's written a byte at a time. */
enum { MSG_LINK_FAILED = 0x5011 };
extern gptr GSmsgGetGSchar(u32 key);
static void say_why(void)
{
    static const char* const lines[][2] = {
        [WHY_LEFT] = { "The other player left.", "Ending the battle." },
        [WHY_STALLED] = { "The other player's game stopped.", "Ending the battle." },
        [WHY_PARTED] = { "The two games no longer agree.", "Ending the battle." },
        [WHY_WATCHED_LEFT] = { "A player left.", "Ending the battle." },
    };
    gptr message = GSmsgGetGSchar(MSG_LINK_FAILED);
    if (!message || o.why < 0 || o.why > WHY_WATCHED_LEFT) return;
    u32 room = 0;   /* the bytes the game's own text has, to its end (a 0 on an even byte) */
    for (; room < 400; room += 2) {
        u32 c = (u32)rd8(message + room) << 8 | rd8(message + room + 1);
        if (c == 0xFFFF) room += 1;   /* (and its byte after) */
        else if (c == 0) break;
    }
    const char* const* text = lines[o.why];
    u32 need = (u32)(strlen(text[0]) + strlen(text[1])) * 2 + 3 + 2;
    if (need > room) return;
    u32 at = 0;
    for (int l = 0; l < 2; l++) {
        if (l) { wr8(message + at++, 0xFF); wr8(message + at++, 0xFF); wr8(message + at++, 0); }
        for (const char* c = text[l]; *c; c++) { wr8(message + at++, 0); wr8(message + at++, (u8)*c); }
    }
    wr8(message + at++, 0); wr8(message + at, 0);
}

static void abort_battle(void)
{
    if (o.aborted) return;
    o.aborted = 1;
    say_why();
    fightFloorSetTuusinErrorFightResult(0);
}

/* --- the rules a battle checks as it goes, as host/online.c has them */

/* fightOutPokemonToMenuPokemonStatus: with the HP rule, a Pokemon's HP shows in numbers on its own player's game only
 * (1), and as a bar on the other's (0); -1 to leave it as the game has it */
extern gptr fightFloorGetFightOutPokemonPtrToFightTrainerPtr(gptr floor, gptr fop);
s32 colo_online_hp_numbers(gptr fop)
{
    if (!o.enabled || !o.rules.hp || !fop || !o.fighting) return -1;
    gptr trainer = fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, fop);
    if (!trainer) return -1;
    return side_of(trainer) == o.side;
}

/* menuFightDrawParam, the HP box: with the HP rule, the other player's Pokemon show no numbers */
int colo_online_hides_hp(void) { return o.enabled && o.rules.hp; }

/* Which Pokemon, under Smogon's sleep rule: a trainer's fight Pokemon are slots that a switch moves Pokemon between,
 * so it goes by what is the Pokemon's own, its personality, species and trainer (host/online.c's sleeper) */
enum { STATUS_SLEEP = 8, MOVE_REST = 156 };
extern gptr fightPokemonGetPokemonPtr(gptr fp);
extern gptr fightOutPokemonGetPokemonPtr(gptr fop);
extern gptr fightTargetGetPtrAsNowFightType(u32 kind, u32 arg);
extern u16 fightOutPokemonGetUseWazaDataId(gptr fop);
static u32 sleeper(gptr pokemon)
{
    if (!pokemon) return 0;
    return ((pokemonGetStatus(pokemon, 0, 0x6F, 0) * 2654435761u) ^ (pokemonGetStatus(pokemon, 0, 0x6E, 0) << 1)
            ^ (pokemonGetStatus(pokemon, 0, 0x75, 0) * 40503u)) | 1;
}

/* fightOutPokemonWriteJoutaiDataId: a status given. Under Smogon's sleep rule, a sleep that is a Pokemon's own (Rest:
 * the Pokemon using it is the one falling asleep) is noted, and any other sleep given it clears that. */
void colo_online_status_given(gptr fop, u32 status)
{
    if (!o.enabled || o.rules.sleep != 2 || (status & 0xFFFF) != STATUS_SLEEP || !fop) return;
    u32 pokemon = sleeper(fightOutPokemonGetPokemonPtr(fop));
    if (!pokemon) return;
    int own = fightTargetGetPtrAsNowFightType(0x11, 0) == fop && fightOutPokemonGetUseWazaDataId(fop) == MOVE_REST;
    int free = -1;
    for (int i = 0; i < 2 * TEAM; i++) {
        if (o.rested[i] == pokemon) { if (!own) o.rested[i] = 0; return; }
        if (!o.rested[i] && free < 0) free = i;
    }
    if (own && free >= 0) {
        o.rested[free] = pokemon;
        colo_log("online: sleep rule: a Pokemon's own Rest, not counted\n");
    }
}

/* fightSeqRegulationGetJoutaiCount, the sleep and freeze rules' count of a side's Pokemon with a status: 0 to leave
 * this one (a fight Pokemon) out */
s32 colo_online_counts_status(gptr fp, u32 status)
{
    if (!o.enabled || o.rules.sleep != 2 || (status & 0xFFFF) != STATUS_SLEEP || !fp) return 1;
    u32 pokemon = sleeper(fightPokemonGetPokemonPtr(fp));
    for (int i = 0; i < 2 * TEAM; i++) if (pokemon && o.rested[i] == pokemon) return 0;
    return 1;
}

/* fightActionFlowKaisiNyuujouTrainer: as the battle begins, its stream, seeded as Colosseum's */
void colo_online_build_teams(void)
{
    { extern void colo_netcoop_battle_begin(void); colo_netcoop_battle_begin(); }
    /* every battle: Generation 4's state, before the Pokemon are sent out (fightActionFlowKaisiNyuujouPokemon makes
     * their models), as Colosseum's online.c clears it. fightActionFlowKaisiPost clears it again after (patches/series-xd/
     * 20), too late for those models: one that had Mega Evolved last battle came out in its Mega form's model. */
    { extern void colo_gen4_battle_start(void); colo_gen4_battle_start(); }
    static int done;
    if (!o.enabled || done) return;
    done = 1;
    o.fighting = 1;
    o.rng = o.seed ^ 0x5bd1e995u;
    o.stream = 1;
    colo_log("online: the battle starts\n");
}

/* each retrace (testpad.c): the link, and the battle's end */
void colo_online_retrace(u32 n)
{
    if (!o.enabled) return;
    pump();
    if (o.gone && !o.fighting && !o.over_at && o.ready) {
        colo_log("online: the launcher has gone\n");
        fflush(NULL);
        _exit(0);
    }
    if (!o.fighting) return;
    /* the other player went (or their game stopped) while this one was choosing: the battle ends as for a lost link,
     * which closes the menu this player has open (colo_online_closes_menu; the link battle's own hidden menus: menuFight's
     * _menuFightCheckTimeOut, result 1), as Colosseum's game closes its own (host/online.c's colo_online_frame).
     * Without it the menu stayed up until this player chose. */
    if (o.gone && !o.over_at && !o.aborted && !o.watching) {
        colo_log("online: the other player has gone: the battle ends\n");
        abort_battle();
    }
    u16 result = fightGetFightResultId();
    if (!o.over_at && result) {
        o.over_at = n;
        int alive[2];
        for (int side = 0; side < 2; side++) alive[side] = fightTrainerCheckDoFight(trainer_of(side));
        o.winner = o.gave_in >= 0 ? 1 - o.gave_in : result == RESULT_WON ? 0 : result == RESULT_LOST ? 1 : result == RESULT_DRAW ? -1
                 : alive[0] == alive[1] ? -1 : alive[0] ? 0 : 1;
        colo_log("online: result %u at retrace %u, %u draws\n", result, n, o.draws);
        put("end %d", o.winner);
        colo_replay_over();
    }
}

/* where in the queue side's next line is, when it is a line of this kind: -1 while it hasn't come (each side's lines
 * are taken in the order they came) */
static int queued(const char* kind, int side)
{
    for (int k = 0; k < o.queue_len; k++) {
        int at = (o.queue_head + k) % MAX_QUEUE;
        if (o.queue_side[at] != side) continue;
        return strncmp(o.queue[at], kind, strlen(kind)) ? -1 : k;
    }
    return -1;
}

static int waiting_from(int side)
{
    int n = 0;
    for (int k = 0; k < o.queue_len; k++) n += o.queue_side[(o.queue_head + k) % MAX_QUEUE] == side;
    return n;
}

static void unqueue(int k, char* line)
{
    snprintf(line, LINE, "%s", o.queue[(o.queue_head + k) % MAX_QUEUE]);
    for (; k + 1 < o.queue_len; k++) {
        int at = (o.queue_head + k) % MAX_QUEUE, next = (at + 1) % MAX_QUEUE;
        memcpy(o.queue[at], o.queue[next], LINE);
        o.queue_side[at] = o.queue_side[next];
    }
    o.queue_len--;
}

/* A player's next choice: the other player's, or in a spectator's game either's. With a turn timer, one that hasn't
 * come a turn's time and STALL_SECONDS after this game began to wait (while their connection is up) won't come: their
 * game has stopped, and this player wins (host/online.c's wait_for). A spectator's game waits as long as the players
 * do. */
static int wait_for(const char* kind, int side, char* line)
{
    u64 since = colo_time_ticks();
    for (;;) {
        pump();
        int k = queued(kind, side);
        if (k >= 0) { unqueue(k, line); return 1; }
        if (o.gone) return 0;
        if (o.lost) since = colo_time_ticks();   /* its time starts again once it's back */
        if (!o.watching && o.rules.turn && colo_time_ticks() - since > (u64)(o.rules.turn + STALL_SECONDS) * TICKS_PER_SECOND) {
            colo_log("online: no choice from the other player in %d s: their game has stopped\n", o.rules.turn + STALL_SECONDS);
            put("stalled");
            o.gave_in = 1 - o.side;
            o.gone = 1; o.why = WHY_STALLED;
            return 0;
        }
        GSthreadSwitch();
    }
}

/* --- the battle's clock, shared, as host/online.c keeps it (its comment at the top says why): each act carries its
 * game's clock, and the battle's time is the later of the two games' last ones, which both games have by the time the
 * next turn asks whether time is up */

/* this game's: tenths of a second since the battle's timer began here */
static u32 clock_here(void)
{
    if (!o.clock_from) return 0;
    return (u32)((colo_time_ticks() - o.clock_from) * 10 / TICKS_PER_SECOND);
}

/* a game's clock, from an act: the battle's is the later */
static void clock_heard(u32 tenths) { if (tenths > o.clock) o.clock = tenths; }

static int timed(void) { return o.enabled && o.built; }

/* fightTimerAllStart: the battle's timer begins */
void colo_online_battle_timer_start(void)
{
    if (o.enabled && !o.clock_from) o.clock_from = colo_time_ticks();
}

/* fightTimerAllIsOver, at the top of each turn (fightMain): whether the battle's time is up by the shared clock, or -1
 * for the game's own timer */
s32 colo_online_battle_time_up(void)
{
    if (!timed() || !o.rules.battle) return -1;
    int up = o.clock >= (u32)o.rules.battle * 600u;
    if (up && !o.time_up) {
        o.time_up = 1;
        colo_log("online: the battle's time is up (%u.%u s)\n", o.clock / 10, o.clock % 10);
        put("timeup");
    }
    return up;
}

/* fightTimerAllGetNokoriTime: the seconds left to show (menu 0x9C), by the later of this game's clock and the shared
 * one, or -1 for the game's own */
s32 colo_online_battle_time_left(void)
{
    if (!timed() || !o.rules.battle) return -1;
    u32 now = clock_here();
    if (o.clock > now) now = o.clock;
    s32 left = o.rules.battle * 60 - (s32)(now / 10);
    return left < 0 ? 0 : left;
}

/* --- this player's choice time, in real time from when this player's choice begins, as host/online.c keeps it (the
 * game's own countdown thread stops while a floor's threads wait, and both games have to choose alike). VS MODE's
 * fight kind is XD's link battle (fightFloorIsNowEncountTuusinTaisen: kind 0xB), whose menus close themselves when
 * fightTimerCommandIsOver says so (menuFightButtonTimeOutCheck), and the menu loop then chooses for the player
 * (fightTrainerTimeOutSelectFightAction, the first Pokemon that can come in after a faint). The other game only ever
 * sees the choice. */

static u32 choice_tenths(void) { return (u32)((colo_time_ticks() - o.choice_from) * 10 / TICKS_PER_SECOND); }

static void choice_begins(void)
{
    o.choosing = 1;
    o.said_up = 0;
    o.choice_from = colo_time_ticks();
}

static void choice_ends(void)
{
    if (!o.choosing) return;
    o.choosing = 0;
    s32 left = o.rules.turn - (s32)(choice_tenths() / 10);
    o.choice_left = left < 0 ? 0 : left;
}

static int choice_timed(void) { return timed() && o.rules.turn; }

/* fightTimerCommandInit, as a turn's choices or a faint's begin: a new countdown */
void colo_online_choice_timer_init(void) { o.choice_left = -1; }

/* fightTimerCommandIsOver: 1 when this player's time is up, -1 for the game's own timer */
s32 colo_online_choice_over(void)
{
    if (!choice_timed()) return -1;
    int up = o.choosing && choice_tenths() >= (u32)o.rules.turn * 10u;
    if (up && !o.said_up) { o.said_up = 1; colo_log("online: this player's time is up\n"); }
    return up;
}

/* fightTimerCommandGetNokoriTime: the seconds left to show (menu 0x9D), the whole turn's before the choice begins and
 * what was left once it's made; -1 for the game's own */
s32 colo_online_choice_left(void)
{
    if (!choice_timed()) return -1;
    if (!o.choosing) return o.choice_left >= 0 ? o.choice_left : o.rules.turn;
    s32 left = o.rules.turn * 10 - (s32)choice_tenths();
    return left <= 0 ? 0 : (left + 9) / 10;
}

/* pad.cpp, each read: nothing to press here, as the menus close themselves when the time is up (colo_online_closes_menu;
 * host/online.c presses B) */
u16 colo_online_pad(void) { return 0; }

/* pad.cpp, each read: a spectator's game plays the turns it has waiting fast-forward (host/online.c's) */
int colo_online_catching_up(void)
{
    /* a replay has every line from the start: it plays fast only to a turn it was sent to, screens before the battle
     * and all (replay.c) */
    if (o.enabled && o.watching && colo_replay_on()) return colo_replay_seeking();
    if (!o.enabled || !o.watching || !o.fighting || o.over_at) return 0;
    /* once behind, until nothing is waiting or the battle waits for the players (its text says so): not on and off
     * with each turn the players are ahead by */
    int most = waiting_from(0) > waiting_from(1) ? waiting_from(0) : waiting_from(1);
    int behind = o.caught_up ? most >= 2 : most >= 1 && !o.watch_text;
    if (behind == o.caught_up) {
        o.caught_up = !behind;
        colo_log("online: XD spectating, %s\n", behind ? "catching up" : "caught up");
    }
    return behind;
}

/* pad.cpp: a spectator has no say on the choosing screen, whose first player is the host's there */
int colo_online_blocks_pad(void) { return o.enabled && o.watching && o.on_picks; }

/* quickmoves.c: the choosing screen has a cursor, as this player's screen is their own (not a spectator's, whose screen
 * has the host's picks) */
int colo_online_pick_cursor(void) { return o.enabled && !o.watching && o.on_picks; }

/* fightMenu.cpp: the battle's menus are the ordinary ones, as nobody beside this player is to be kept from seeing them:
 * VS MODE's link battle hides each player's choices (the C-stick and keys that show nothing), for two players at one TV */
int colo_online_own_menus(void) { return o.enabled; }

/* menu.cpp, each frame a menu has the controller: 1 to close it as backed out of, while this player chooses and their
 * time is up or the battle has ended under them (the other player gone), as the link battle's own menus close
 * themselves (menuFightButtonTimeOutCheck). The menu loop then chooses for them, or ends the battle. */
int colo_online_closes_menu(void)
{
    if (!o.enabled || o.watching || !o.fighting || !o.choosing) return 0;
    return o.aborted || colo_online_choice_over() == 1;
}

/* fightFloorSetTimeOutAllFightResult: with the battle's time up and both sides the same (as many Pokemon, the same share
 * of HP left), the game gives it to the second side: online, it's a draw (1), as in Colosseum */
s32 colo_online_time_out_draw(void) { return o.enabled && o.built; }

/* --- a spectator's battle text, in a message group of the port's own (as host/online.c's): what the players are doing
 * while the battle waits for them */
enum { MSG_GROUP = 0x7C9, M_CHOOSING = 1, M_REPLACING, TEXT_ROOM = 160 };
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))
#define MESSAGE_SYSTEM 0x804E8348u   /* _pMw, the message system; its groups listed from +4 */
enum { MESSAGE_GROUPS = 4 };
extern gptr GSmsgOpen(gptr group);
static gptr msg_group;

static void set_text(u32 key, const char* text)
{
    gptr at = msg_group + 0x10 + 2 * 8 + (key - 1) * TEXT_ROOM;
    u32 n = 0;
    for (const u8* c = (const u8*)text; *c && n + 4 <= TEXT_ROOM; c++) {
        u32 u = *c == '_' ? ' ' : *c;
        if (*c == 0xC3 && c[1]) u = 0xC0 | (*++c & 0x3F);   /* é and the like, as UTF-8 */
        wr16(at + n, (u16)u); n += 2;
    }
    wr16(at + n, 0);
}

static void attach_text(void)
{
    if (!msg_group) {
        u32 size = 0x10 + 2 * 8 + 2 * TEXT_ROOM;
        msg_group = colo_low_alloc(size);
        memset(G(msg_group), 0, size);
        wr16(msg_group, MSG_GROUP); wr16(msg_group + 4, 2);
        for (u32 k = 0; k < 2; k++) { wr32(msg_group + 0x10 + k * 8, k + 1); wr32(msg_group + 0x14 + k * 8, 0x10 + 2 * 8 + k * TEXT_ROOM); }
    }
    gptr system = rd32(MESSAGE_SYSTEM);
    if (!system || !rd32(system + MESSAGE_GROUPS)) return;
    for (gptr g = rd32(system + MESSAGE_GROUPS); g; g = rd32(g + 8)) {
        if (g == msg_group || rd16(g) == MSG_GROUP) return;
        if (rd16(g) == 0) wr8(msg_group + 3, rd8(g + 3));
    }
    GSmsgOpen(msg_group);
}

static u32 watch_message(const char* kind, int side)
{
    attach_text();
    if (!strcmp(kind, "act ")) { set_text(M_CHOOSING, "Players are selecting moves..."); return MSG(M_CHOOSING); }
    char text[64];
    snprintf(text, sizeof text, "%s is choosing a POK\xC3\xA9MON...", o.names[side & 1]);
    set_text(M_REPLACING, text);
    return MSG(M_REPLACING);
}

/* wait_for, saying so when it takes a moment: XD's own "Connection standby..." (Colosseum's says "Link standby..."), or
 * in a spectator's game what the players are doing */
enum { MSG_LINK_STANDBY = 0x442E };
extern void winMsgOpenFightNoWait(u32 msg, s32 a, s32 b);
extern void winMsgCloseFight(s32 a);
static int take(const char* kind, int side, char* line)
{
    pump();
    int shown = queued(kind, side) < 0 && !o.gone && !(o.watching && o.watch_text);
    if (shown) {
        if (o.watching) { o.watch_text = 1; winMsgOpenFightNoWait(watch_message(kind, side), 1, 1); }
        else winMsgOpenFightNoWait(MSG_LINK_STANDBY, 1, 1);
    }
    int got = wait_for(kind, side, line);
    if (shown) { winMsgCloseFight(1); o.watch_text = 0; }
    return got;
}

/* a spectator's game: until both players' choices for this turn are here, the battle text says they're choosing */
static void watch_wait_acts(void)
{
    pump();
    if ((queued("act ", 0) >= 0 && queued("act ", 1) >= 0) || o.gone) return;
    o.watch_text = 1;
    winMsgOpenFightNoWait(watch_message("act ", -1), 1, 1);
    while (!(queued("act ", 0) >= 0 && queued("act ", 1) >= 0) && !o.gone) { pump(); GSthreadSwitch(); }
    winMsgCloseFight(1);
    o.watch_text = 0;
}

static int is_give_in(u32 kind) { return kind == 8 || kind == 0xA; }

/* CHECK: where the two battles are compared */
static void check(const char* what, u32 seen, u32 draws)
{
    if (seen != o.rng || draws != o.draws) {
        colo_log("online: the battles have parted at %s (rng %08x/%08x, draws %u/%u)\n", what, seen, o.rng, draws, o.draws);
        put("desync");
        o.gone = 1; o.why = WHY_PARTED;
    } else colo_log("online: CHECK %s agrees (rng %08x, draws %u)\n", what, seen, draws);
}

/* the other game's digest of the battle's state (its line's d=) against this one's at the same choice, as
 * host/online.c's: one that differs ends the battle as CHECK does */
static void check_digest(const char* what, const char* line, const ColoDigest* ours)
{
    u32 theirs;
    if (!colo_digest_parse(line, &theirs)) return;   /* an older build's line */
    if (theirs != ours->hash) {
        colo_log("online: the battles have parted at %s: their state %08x, this game's %08x\n", what, theirs, ours->hash);
        colo_digest_log(ours, "here");
        if (!o.gone) put("desync");
        o.gone = 1; o.why = WHY_PARTED;
    } else colo_log("online: state agrees at %s (%08x)\n", what, theirs);
}

/* the battle's state as this turn's choices begin: once, by whichever trainer's choice is asked first */
static void turn_digest(void)
{
    if (o.turn_digest_made) return;
    colo_digest_make(&o.turn_digest);
    colo_digest_log(&o.turn_digest, "act");
    o.turn_digest_made = 1;
}

/* the HP of every Pokemon out, for the log at each choice: what the two games' battles show */
extern gptr fightOutPokemonGetPokemonPtr(gptr fop);
static void log_hp(void)
{
    char text[160]; int at = 0;
    for (int side = 0; side < 2; side++)
        for (u32 slot = 0; slot < 2; slot++) {
            gptr fop = fightTrainerGetValidFightOutPokemonPtr(trainer_of(side), slot);
            gptr p = fop ? fightOutPokemonGetPokemonPtr(fop) : 0;
            if (p) at += snprintf(text + at, sizeof text - (size_t)at, " %d.%u:%u/%u/%u", side, slot,
                                  colo_rules_species(pokemonGetStatus(p, 0, 0x6E, 0)), pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF,
                                  pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF);
        }
    colo_log("online: out (side.slot:species/hp/max)%s\n", text);
}

/* COLO_ONLINE_SCRIPT=FILE, a test aid, as host/online.c's: this player's choices from FILE's turn and replace lines
 * (Colosseum's battle lab's: m1..m4 a move by its slot, @1 / @a its target in a double battle, s1..s6 a switch to that
 * member of the party as it stands, by commas for each Pokemon out; replace SIDE N), not from the menus. */
enum { SCRIPT_TURNS = 128, SCRIPT_REPLACES = 16, SCRIPT_CHOICE = 24 };
static struct {
    int on;
    char turns[SCRIPT_TURNS][SCRIPT_CHOICE];
    int nturns, next_turn, replaces[SCRIPT_REPLACES], nreplaces, next_replace;
} script = { .on = -1 };

static int script_on(void)
{
    if (script.on >= 0) return script.on;
    script.on = 0;
    const char* file = getenv(o.sock < 0 ? "COLO_BATTLE_LAB" : "COLO_ONLINE_SCRIPT");
    FILE* f = file ? fopen(file, "r") : NULL;
    if (!f) return 0;
    char line[LINE];
    while (fgets(line, sizeof line, f)) {
        char a[SCRIPT_CHOICE], b[SCRIPT_CHOICE];
        int side, member;
        if (sscanf(line, "turn %23s %23s", a, b) == 2) {
            if (script.nturns < SCRIPT_TURNS) snprintf(script.turns[script.nturns++], SCRIPT_CHOICE, "%s", o.side ? b : a);
        } else if (sscanf(line, "replace %d %d", &side, &member) == 2 && side == o.side) {
            if (script.nreplaces < SCRIPT_REPLACES) script.replaces[script.nreplaces++] = member;
        }
    }
    fclose(f);
    colo_log("online: this player's choices from %s, %d turns\n", file, script.nturns);
    return script.on = 1;
}

extern gptr fightTrainer_GetFightPokemonPtr(gptr trainer, u32 index);
extern s16 fightPokemon_GetEntryId(gptr fp);
extern gptr fightSeqSelectDefensePokemonPtr(gptr fop, u32 waza, u32 side, gptr func, s32 a, s32 b, s32 c);
extern u16 fightTargetGetTragetPtrToRelativeHostSideFightTargetId(gptr target, u32 side);
extern void fightOutPokemonInitFightActionBuff(gptr fop);

static s32 script_member(gptr trainer, int member)
{
    gptr fp = member >= 1 && member <= TEAM ? fightTrainer_GetFightPokemonPtr(trainer, (u32)member - 1) : 0;
    return fp ? fightPokemon_GetEntryId(fp) : -1;
}

extern int colo_gen6_mega_armed(gptr out, int on);
extern int colo_gen6_z_armed(gptr out, int on);
static void script_action(gptr trainer, u32 side)
{
    const char* turn = script.next_turn < script.nturns ? script.turns[script.next_turn++] : "m1";
    for (u32 slot = 0; slot < 2; slot++) {
        gptr fop = fightTrainerGetValidFightOutPokemonPtr(trainer, slot);
        if (!fop) continue;
        char choice[SCRIPT_CHOICE];
        const char* at = turn;
        for (u32 k = 0; k < slot && strchr(at, ','); k++) at = strchr(at, ',') + 1;
        snprintf(choice, sizeof choice, "%.*s", (int)strcspn(at, ","), at);
        if (!fightOutPokemonCheckFightActionSelect(fop, 1)) { colo_log("online: script: slot %u is held to its move\n", slot); continue; }
        fightOutPokemonInitFightActionBuff(fop);
        if (choice[0] == 's') {
            s32 entry = script_member(trainer, choice[1] - '0');
            colo_log("online: script: switch to member %c (entry %d)\n", choice[1], entry);
            fightOutPokemonCreateFightAction(fop, 0, 9, 0, action_data_from_wire(0x80375D30u), entry);
        } else {
            u32 k = choice[0] == 'm' && choice[1] >= '1' && choice[1] <= '4' ? (u32)(choice[1] - '1') : 0;
            u32 move = pokemonGetStatus(fightOutPokemonGetPokemonPtr(fop), 0, 0x7F, k) & 0xFFFF;
            gptr aim = fightSeqSelectDefensePokemonPtr(fop, move, side, 0, 1, 0, -1);
            const char* named = strchr(choice, '@');
            if (named && named[1] == 'a') aim = fightTrainerGetValidFightOutPokemonPtr(trainer, 1 - slot);
            else if (named) aim = fightTrainerGetValidFightOutPokemonPtr(trainer_of(1 - o.side), (u32)(named[1] - '0') & 1);
            u16 target = fightTargetGetTragetPtrToRelativeHostSideFightTargetId(aim, side);
            if (strchr(choice, '!')) colo_gen6_mega_armed(fop, 1);   /* (m1!: and Mega Evolves) */
            if (strchr(choice, '*')) colo_gen6_z_armed(fop, 1);      /* (m1*: as a Z-Move) */
            colo_log("online: script: slot %u uses move %u (slot %u)%s\n", slot, colo_rules_move(move), k + 1, strchr(choice, '!') ? ", Mega Evolving" : "");
            fightOutPokemonCreateFightActionAttackWaza(fop, 0, 0x13, 0, action_data_from_wire(0x80375CA8u), (s32)move, target, (s8)k, 0);
        }
        pokemonSetStatus(fop, 0, 0x120, 0, 0);
    }
}

/* the replace lines, or with none left (or 0) the first member of the party that can fight */
extern u8 fightPokemonCheckFightOut(gptr fp);
extern gptr fightTrainerCheckFightPokemonFightOut(gptr trainer, gptr fp);
static s32 script_replace(gptr trainer)
{
    int member = side_of(trainer) == o.side && script.next_replace < script.nreplaces ? script.replaces[script.next_replace++] : 0;
    for (int m = member ? member : 1; m <= TEAM; m++) {
        gptr fp = fightTrainer_GetFightPokemonPtr(trainer, (u32)m - 1);
        /* (one that can fight, and isn't out already: a double battle's other Pokemon) */
        if (!member && (!fp || fightPokemonCheckFightOut(fp) == 0 || fightTrainerCheckFightPokemonFightOut(trainer, fp))) continue;
        s32 entry = script_member(trainer, m);
        colo_log("online: script: send in member %d (entry %d)\n", m, entry);
        return entry;
    }
    return -1;
}

/* fightTrainerSelectFightAction: 1 when the trainer is the other player's and their choice was applied, 0 to open the
 * menu here, 2 when the other player has gone */
void colo_online_action_local(gptr trainer);
void colo_online_irekae_local(gptr trainer, s32 result);

static u32 take_act(gptr trainer, int side);

u32 colo_online_action_remote(gptr trainer, u32 side)
{
    if (!o.enabled) return 0;
    if (o.sock < 0) {
        if (side_of(trainer) == 1) {
            extern void fightTrainerAiSelectFightAction(gptr trainer, u32 side);
            fightTrainerAiSelectFightAction(trainer, side);
            colo_log("battle lab: side 1 chose by the trainer AI\n");
        } else if (script_on()) script_action(trainer, side);
        return 1;
    }
    turn_digest();
    if (o.watching) {
        /* a spectator's game: both are the players' choices, the host's then the joiner's once both have come, the
         * host's under quiet as its own game makes it in its menu (host/online.c's) */
        if (side_of(trainer) == 0) {
            /* a replay a turn at a time: the turn plays once it's told to go on, the battle as it is meanwhile */
            while (colo_replay_wait_turn()) { pump(); GSthreadSwitch(); }
            log_hp();
            o.quiet++;
            watch_wait_acts();
            colo_replay_turn();
            u32 done = take_act(trainer, 0);
            o.quiet--;
            o.watch_acted = 1;
            return done;
        }
        /* (with a player gone too: the lines there are still go in in order, until the battle is ended where they do) */
        while (!o.watch_acted && !o.aborted) { pump(); GSthreadSwitch(); }
        o.watch_acted = 0;
        return take_act(trainer, 1);
    }
    if (side_of(trainer) == o.side) {
        log_hp(); o.nrecords = 0; o.recording = 1; o.quiet++; choice_begins();
        if (!script_on()) return 0;
        script_action(trainer, side);
        colo_online_action_local(trainer);
        return 1;
    }
    while (!o.local_done && !o.gone) { pump(); GSthreadSwitch(); }
    o.local_done = 0;
    return take_act(trainer, 1 - o.side);
}


/* Mega Evolution (host/gen6_mega.inc): a turn's choice says which of a trainer's two Pokemon out Mega Evolve with their
 * moves, after the digest (" m=MASK", bit 0 the first slot): a build without it reads the line as before */
extern void colo_gen6_mega_chosen(gptr out, int move, int auto_mega);
extern int colo_gen6_mega_wanted(gptr out);
extern void colo_gen6_mega_want(gptr out);
extern int colo_gen6_mega_armed(gptr out, int on);
/* and Z-Moves (host/gen6_zmove.inc): " z=MASK" the same way */
extern void colo_gen6_z_chosen(gptr out, int is_move, u32 move, int auto_z);
extern int colo_gen6_z_wanted(gptr out);
extern void colo_gen6_z_want(gptr out);
extern int colo_gen6_z_armed(gptr out, int on);
extern u8 fightTrainerIsGcHero(gptr trainer);
extern gptr fightFloorGetFightOutPokemonPtrToFightTrainerPtr(gptr floor, gptr out);
static int mega_auto(gptr out);
static void mega_heard(gptr trainer, const char* line)
{
    const char* m = strstr(line, " m=");
    unsigned mask = 0;
    if (m && sscanf(m + 3, "%u", &mask) == 1)
        for (u32 slot = 0; slot < 2; slot++)
            if (mask >> slot & 1) colo_gen6_mega_want(fightTrainerGetValidFightOutPokemonPtr(trainer, slot));
    const char* z = strstr(line, " z=");
    mask = 0;
    if (z && sscanf(z + 3, "%u", &mask) == 1)
        for (u32 slot = 0; slot < 2; slot++)
            if (mask >> slot & 1) colo_gen6_z_want(fightTrainerGetValidFightOutPokemonPtr(trainer, slot));
}
static unsigned mega_mask(gptr trainer, int z)
{
    unsigned mask = 0;
    for (u32 slot = 0; slot < 2; slot++) {
        gptr out = fightTrainerGetValidFightOutPokemonPtr(trainer, slot);
        if (z ? colo_gen6_z_wanted(out) : colo_gen6_mega_wanted(out)) mask |= 1u << slot;
    }
    return mask;
}
/* side's choice for this turn, from its game: checked against this game's battle, and given to its trainer */
static u32 take_act(gptr trainer, int side)
{
    char line[LINE];
    if (!take("act ", side, line)) {
        if (o.watching) abort_battle();
        return 2;
    }
    unsigned seq, rng, draws, clock; int count, used = 0;
    if (sscanf(line, "act %u %u %u %d%n", &seq, &rng, &draws, &count, &used) != 4) return 2;
    check("act", rng, draws);
    check_digest("act", line, &o.turn_digest);
    if (!o.watching || side == 1) o.turn_digest_made = 0;   /* both choices are in: the next turn's state is the next */
    o.quiet++;
    for (u32 slot = 0; slot < 2; slot++) {
        gptr fop = fightTrainerGetValidFightOutPokemonPtr(trainer, slot);
        if (fop) fightOutPokemonCheckFightActionSelect(fop, 1);
    }
    o.quiet--;
    const char* at = line + used;
    for (int i = 0; i < count; i++) {
        unsigned waza, slot, p2, p3, p4, p5, p6, p7, p8, p9; int n = 0;
        if (sscanf(at, "%u %u %u %u %u %u %u %u %u %u%n", &waza, &slot, &p2, &p3, &p4, &p5, &p6, &p7, &p8, &p9, &n) != 10) return 2;
        at += n;
        gptr fop = fightTrainerGetValidFightOutPokemonPtr(trainer, slot);
        if (!fop) continue;
        gptr data = action_data_from_wire(p5);
        if (waza) fightOutPokemonCreateFightActionAttackWaza(fop, (s32)p2, (s32)p3, (s32)p4, data, (s32)colo_xd_move(p6), (u16)p7, (s8)p8, (u8)p9);
        else fightOutPokemonCreateFightAction(fop, (s32)p2, (s32)p3, (s32)p4, data, (s32)p6);
        if (!waza && is_give_in(p3)) o.gave_in = side;
        pokemonSetStatus(fop, 0, 0x120, 0, 0);
    }
    if (sscanf(at, "%u", &clock) == 1) clock_heard(clock);
    mega_heard(trainer, line);
    return 1;
}

void colo_online_action_local(gptr trainer)
{
    (void)trainer;
    if (!o.enabled) return;
    o.quiet--;
    o.recording = 0;
    choice_ends();
    char line[LINE];
    int n = snprintf(line, sizeof line, "act %u %u %u %d", o.out_seq++, o.rng, o.draws, o.nrecords);
    for (int i = 0; i < o.nrecords; i++) {
        const Choice* c = &o.records[i];
        n += snprintf(line + n, sizeof line - (size_t)n, " %u %u %u %u %u %u %u %u %u %u", c->waza, c->slot,
                      c->p2, c->p3, c->p4, c->p5, c->p6, c->p7, c->p8, c->p9);
    }
    u32 clock = clock_here();
    clock_heard(clock);
    n += snprintf(line + n, sizeof line - (size_t)n, " %u d=%08x", clock, o.turn_digest.hash);
    unsigned mega = mega_mask(trainer_of(o.side), 0), zmove = mega_mask(trainer_of(o.side), 1);
    if (mega) n += snprintf(line + n, sizeof line - (size_t)n, " m=%u", mega);
    if (zmove) snprintf(line + n, sizeof line - (size_t)n, " z=%u", zmove);
    put("%s", line);
    o.local_done = 1;
}

static void note(gptr fop, const Choice* choice)
{
    if (!o.recording) return;
    Choice c = *choice;
    c.slot = fightTrainerGetValidFightOutPokemonPtr(trainer_of(o.side), 0) == fop ? 0 : 1;
    c.p5 = action_data_to_wire(c.p5);
    for (int i = 0; i < o.nrecords; i++) if (o.records[i].slot == c.slot) { o.records[i] = c; return; }
    if (o.nrecords < MAX_RECORDS) o.records[o.nrecords++] = c;
}

/* whether the game's own trainer chose (a story or Battle Mode foe's: Mega Evolution whenever it can), not a player */
static int mega_auto(gptr out)
{
    gptr trainer = out ? fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, out) : 0;
    if (!trainer) return 0;
    if (o.enabled) return o.sock < 0 && side_of(trainer) == 1;
    return fightTrainerIsGcHero(trainer) == 0;
}

/* the values as Colosseum's lines carry them: u8 move slots and targets, as its function takes them */
void colo_online_note_waza(gptr fop, s32 a, s32 kind, s32 c, gptr data, s32 waza, u32 target, u32 banme, u32 autoMake)
{
    { extern void colo_netcoop_note(gptr pokemon, int waza, const u32* a, int n); const u32 a_[] = { (u32)a, (u32)kind, (u32)c, (u32)data, (u32)waza, (u32)target, (u32)banme, (u32)autoMake }; colo_netcoop_note(fop, 1, a_, 8); }
    Choice ch = {1, 0, (u32)a, (u32)kind, (u32)c, data, colo_rules_move((u32)waza), target & 0xFFFF, banme & 0xFF, autoMake & 0xFF};
    if (o.enabled && o.sock < 0 && getenv("COLO_TRAINER_LOG")) {
        gptr t = fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, fop);
        if (t && side_of(t) == 1) colo_log("battle lab: CPU slot %d move %u target %u\n",
            fightTrainerGetValidFightOutPokemonPtr(t, 0) == fop ? 0 : 1, ch.p6, ch.p7);
    }
    colo_gen6_mega_chosen(fop, 1, mega_auto(fop));
    colo_gen6_z_chosen(fop, 1, (u32)waza, mega_auto(fop));
    note(fop, &ch);
}

void colo_online_note_action(gptr fop, s32 a, s32 kind, s32 c, gptr data, s32 buff)
{
    { extern void colo_netcoop_note(gptr pokemon, int waza, const u32* a, int n); const u32 a_[] = { (u32)a, (u32)kind, (u32)c, (u32)data, (u32)buff }; colo_netcoop_note(fop, 0, a_, 5); }
    Choice ch = {0, 0, (u32)a, (u32)kind, (u32)c, data, (u32)buff, 0, 0, 0};
    colo_gen6_mega_chosen(fop, 0, 0);
    colo_gen6_z_chosen(fop, 0, 0, 0);
    if (o.recording && is_give_in((u32)kind)) o.gave_in = o.side;
    note(fop, &ch);
}

/* fightTrainerSelectIrekaeFightPokemon: -2 to choose in this game's menu, else the other player's choice */
s32 colo_online_irekae_remote(gptr trainer)
{
    { extern s32 colo_netcoop_irekae(gptr trainer); const s32 c = colo_netcoop_irekae(trainer); if (c != -2) return c; }
    if (!o.enabled) return -2;
    if (o.sock < 0) return script_replace(trainer);
    if (o.watching) {
        /* a spectator's game: whichever player it is, their choice from their game */
        int side = side_of(trainer);
        ColoDigest* digest = &o.watch_irekae_digest[side];
        colo_digest_make(digest);
        colo_digest_log(digest, "irekae");
        char line[LINE];
        if (!take("irekae ", side, line)) { abort_battle(); return -1; }
        unsigned seq, rng, draws; int result;
        if (sscanf(line, "irekae %u %u %u %d", &seq, &rng, &draws, &result) != 4) return -1;
        check("irekae", rng, draws);
        check_digest("irekae", line, digest);
        return result;
    }
    if (side_of(trainer) == o.side) {
        colo_digest_make(&o.irekae_digest);
        colo_digest_log(&o.irekae_digest, "irekae");
        o.quiet++; choice_begins();
        if (!script_on()) return -2;
        s32 result = script_replace(trainer);
        colo_online_irekae_local(trainer, result);
        return result;
    }
    colo_digest_make(&o.their_irekae_digest);
    colo_digest_log(&o.their_irekae_digest, "irekae");
    char line[LINE];
    if (!take("irekae ", 1 - o.side, line)) { abort_battle(); return -1; }
    unsigned seq, rng, draws; int result;
    if (sscanf(line, "irekae %u %u %u %d", &seq, &rng, &draws, &result) != 4) return -1;
    check("irekae", rng, draws);
    check_digest("irekae", line, &o.their_irekae_digest);
    return result;
}

void colo_online_irekae_local(gptr trainer, s32 result)
{
    { extern void colo_netcoop_irekae_local(gptr trainer, s32 result); colo_netcoop_irekae_local(trainer, result); }
    if (!o.enabled || side_of(trainer) != o.side) return;
    o.quiet--;
    choice_ends();
    put("irekae %u %u %u %d d=%08x", o.out_seq++, o.rng, o.draws, result, o.irekae_digest.hash);
}
