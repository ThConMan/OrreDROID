/* Online battles: two players' games run one battle, with the launcher passing what each player chose.
 *
 * The game's own versus battle does the work (the team screen's menuCBBattleSetupFight, then Battle Mode's own floor:
 * the screen with both trainers, the one where each player picks their Pokemon when the room has that, the battle,
 * played as a Battle Now so that the menus aren't hidden, and the results), started from the title's floor with none
 * of the title shown. Both games play the same battle: the same two
 * trainers on the same sides, the same teams and the same random numbers, so only the players' choices
 * need to cross the network. The host is side 0 and the joiner side 1 in both games.
 *
 * The launcher set the game going with COLO_ONLINE=port and talks to it over one local TCP connection,
 * in lines of text (the launcher's src/online.js is the other end):
 *
 *   launcher -> game  rules KEY=VALUE...                  the room's rules and timers, before its config (below)
 *                     config SIDE LEVEL SIZE STAGE [ROOM]   what to set up, as soon as it connects (SIDE 2: a
 *                                                           spectator's game, below)
 *                     start SEED NAME0 NAME1 12xSPECIES     both players are here, whenever that is
 *                     act ... / irekae ... / pick ...       the other player's choice, as sent below
 *                     lost / back / left                    the other player dropped, returned, or has gone
 *                     close                                 a waiting game's challenger has come: go, and the
 *                                                           launcher starts it again for the battle
 *                     from SIDE LINE                        to a spectator's game: a line of either player's game
 *                                                           (act, irekae, pick), and which side sent it
 *                     look SIDE HERO [FILE]                 who a player battles as (below), before the start
 *                     replay TURNS, seek, speed, pause, quit   a spectator's game playing a saved battle (host/replay.c,
 *                                                           which also says turn, goto, speed and paused back)
 *   game -> launcher  hello PROTOCOL                        connected
 *                     waiting                               in the stadium, for a challenger
 *                     restart                               one has come: start this game again for the battle
 *                     act SEQ CHECK COUNT [ACTION...] CLOCK d=DIGEST [m=MASK] [z=MASK]   a turn's choice, and the
 *                                                           battle's clock as it was made; which of the two Pokemon
 *                                                           out Mega Evolve (m=) or use a Z-Move (z=) with their moves
 *                                                           (bit 0 the first: host/gen6_mega.inc, gen6_zmove.inc)
 *                     irekae SEQ CHECK RESULT d=DIGEST      which Pokemon comes in after a faint
 *                     pick COUNT SLOT...                    the Pokemon this player brings, slots of their party in
 *                                                           order (rules pick=1: the room has team preview)
 *                     desync                                the two games no longer agree
 *                     stalled                               the other player made no choice in time (then end)
 *                     timeup                                the battle's time ran out (then end)
 *                     end WINNER                            how it ended
 *
 * CHECK is the battle's random state at the moment of choosing: the other game has to be at the same point,
 * so a difference means the battles have parted. DIGEST (8 hex digits) is the battle's state then, as
 * host/onlinedigest.c hashes it (HP, status, items, stat stages, conditions, weather...), which CHECK can't see: the
 * other game's has to be the same as this one's at the same choice. A line without one (an older build) isn't
 * compared.
 *
 * Random numbers: the battle's logic draws through GSrand, and effects through HSD_Rand directly, so while
 * online GSrand has a stream of its own that frames can't move. A local menu draws from the game's usual
 * one: the other game isn't showing it.
 *
 * An online battle is a link battle: critical hits, and Soul Dew working, as in the game's own versus battles
 * (fight kind 0x10, whose other flags would hide the moves from the player beside you). A room's rules are the
 * game's own Battle Mode rules (rule_record), which the battle checks as it does in a link battle: SIZE Pokemon each,
 * in single or double battles, and the clauses the rules line turns on. What can be checked before a battle (which
 * Pokemon, items and moves a party may have) is the launcher's and the room's to check: the game takes the parties
 * it's given.
 *
 * The two games don't have to keep time. Animation speed, fast-forward and how long a player takes all differ
 * between them: they meet only where a battle asks for a choice. tools/online_relay.py stands in for the launcher
 * and the room, for trying two games on one machine.
 *
 * Timers, the game's own Battle Mode ones (fight_timer.c, with its Choice Time and Time Left on screen), when the
 * rules line has them: turn=SECONDS for each choice, battle=MINUTES for the whole battle. Each game keeps its own
 * player's choice time, in real time (the choice clock, below), and when it runs out the game chooses for them (the
 * first move it can use, the first Pokemon that can come in): a choice like any other, which goes to the other game. The battle's time can't be each game's own, as the games
 * keep different time, so the battle's clock is shared: each act carries its game's clock (seconds of real time
 * since the battle's timer began, in tenths), and the battle's time is the later of the two games' last ones. Both
 * games have both by the time the next turn asks whether time is up, so both ask it of the same clock and agree.
 * With a turn timer, a game that has waited a turn's time and STALL_SECONDS more for the other player's choice
 * takes it that the other game has stopped, and wins (stalled). With team preview (pick=1), picktime=SECONDS is how long
 * each player has on the choosing screen, shown at the right, before the first of their party go (0: no limit;
 * PICK_SECONDS when the line doesn't say).
 *
 * Spectators: a third game can play the same battle from the same lines, with nobody at its controls. Its config's
 * SIDE is 2, and the launcher passes it both players' lines as `from SIDE LINE`, all of them from the battle's start
 * however late it comes in. Both trainers' choices are then the other game's, as one player's are in a player's game,
 * taken in the order the host's game takes them; while the players choose, its battle text says so. It checks both
 * players' lines as a player's game checks the other's, says nothing back but how the battle ended, and with turns
 * waiting (one that came in late) it plays them fast-forward until it has caught up. The screens around the battle
 * show the host first, and the host's picks appear as the joiner's do.
 *
 * Each player's hero: who they battle as, made on the launcher's Customize page, is a look line for each side. HERO is
 * 0 to 4 (Wes, Brendan, May, Red, Leaf) and FILE, the rest of the line when there is one, a battle model of that hero
 * the launcher repainted in the player's colours (its src/hero-bake.js): a pkx file as the disc has them. A trainer's
 * battle model is an index into a table of them (lbl_80370840), which fightTrainerCreateSequence reads from the
 * trainer's record. A hero in their own colours gets their own index; a repainted one goes in place of a model an
 * online battle never shows, another for each side so that two players with the same hero each keep their colours:
 * the second models of two Cipher Peons, whose archives the game is then given as the players' files (host/hdmodels.c
 * asks colo_online_look). A side without a look line (from a launcher before them) stays as it was: Wes for the host
 * and a Game Boy Advance hero for the joiner. */
#ifdef _WIN32
#include <winsock2.h>   /* before anything brings in windows.h */
#endif
#include "colo.h"
#include "mechanics.h"
#include "crossplay.h"
#include "onlinedigest.h"
#include "battleversion.h"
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
enum { MSG_LINK_STANDBY = 0x76C3, MSG_SPARE = 0x3C4E };   /* the game's own "Link standby..." in battle */
enum { TRAINER_OTHER_HERO = 2, TRAINER_SPARE = 0x333 };
/* a trainer record's battle model, fightTrainerGetStatus's field 9; the heroes' own, Wes first (lbl_80370840) */
enum { TRAINER_MODEL = 0x10, LOOK_HEROES = 5 };
static const u16 HERO_MODEL[LOOK_HEROES] = {1, 2, 3, 11, 10};
/* the models a player's own file stands in for, the host's then the joiner's, and their archives */
static const struct { u16 model; const char* archive; } LOOK_MODEL[2] = {{0x4A, "pkx_thief_m_a2.fsys"}, {0x4B, "pkx_thief_f_a2.fsys"}};
/* game functions run as threads, by their retail addresses */
enum { FN_FIGHT_START_ENCOUNT = 0x8020DAD0u, FN_WIN_MSG_OPEN = 0x80106D3Cu };
enum { STADIUM_SETTLES = 150, FADE_IN_SCRIPT = 0x05960008 };
enum { ENCOUNTER_SINGLE = 0x20A, ENCOUNTER_DOUBLE = 0x20B, VERSUS = 2, HERO_SIZE = 0xB18, POKEMON_SIZE = 0x138 };
/* fightFloorGetStatus's fields that read the battle's kind: online battles have a link battle's (fight kind 0x10) */
enum { FLOOR_CRITICAL = 0x29, FLOOR_SOUL_DEW = 0x2C, FLOOR_RULES = 0x34 };
enum { RULE_SIZE = 0x54 };
/* the timers' most (the rule screen's two digits), and how long past a turn's time a game waits for the other's
 * choice before it takes the other game to have stopped: what the other's slower animations can add, and more */
enum { MOST_SECONDS = 99, MOST_MINUTES = 99, STALL_SECONDS = 120 };
#define TICKS_PER_SECOND (162000000u / 4u)   /* colo_time_ticks: os.c's TIMER_CLOCK */
/* std103_battleGetResult, as the battle script's wsCmd24 sets it: the other side or the host's side has nothing left, or both */
enum { RESULT_WON = 2, RESULT_LOST = 3, RESULT_DRAW = 7 };
/* the fight floor of each stadium (the game's staColosseum order, menuCBBattleSetupFight) */
enum { STAGES = 6 };

extern u32 savedataGetStatus(u32 idx, u32 type);
extern void heroCreate(gptr hero, gptr name, u8 sex);
extern s32 heroCatchPokemon(gptr hero, gptr pokemon, u32 a, u16 ball, u8 b);
extern void pokemonCreate(gptr pokemon, u32 species, u32 level, gptr attest);
extern u32 pokemonCreateRndFit(gptr pokemon, s32 sex, s32 nature, s32 rare, u32 id);
extern void pokemonSetStatus(gptr pokemon, u32 slot, u32 field, u32 index, u32 value);
extern void pokemonResetBasisStatus(gptr pokemon);
extern void menuCBBiosInitHero(gptr dst, gptr src);
extern s32 menuCBBattleSetupFight(gptr p);
extern gptr GSthreadCreate(u32, gptr, u32, u32, u32, gptr);
/* defined by the game with `...`: on Windows its callers use System V (COLO_GAME_VA), or the thread and its
 * arguments arrive in the wrong registers and the battle is never started */
extern COLO_GAME_VA void GSthreadSetArgs(gptr, u32, ...);
extern gptr floorGetCurrentContext(void);
extern void fn_8006A81C(gptr p, u32 device);
extern gptr colo_low_alloc(u32 size);
extern gptr GSmsgGetGSchar(u32 key);
extern void std104_soundSetBackgroundMusic(u32 id, u32 fade, u32 volume);
extern void std098_mapWarpToMenuRoom(u32 floor);
extern void floorSetFadeScript(u32 out, u32 in);
extern u32 fightEncountDataBiosGetFightFloorDataId(gptr encounter);
extern s32 fightFloorGetStatus(gptr, u32, u32, u32);
extern gptr fightTrainerDataBiosGetPtr(u32 id);
extern void fightTrainerDataBiosSetKindDataId(gptr trainer, u32 kind);
extern void fightEncountDataBiosSetFightTrainerDataId(gptr encounter, u32 slot, u32 trainer);
extern u16 std103_battleGetResult(void);
extern u32 fightFloorSetTuusinErrorFightResult(gptr);
extern u32 fightTrainerCheckDoFight(gptr);
extern void winMsgOpenFight(u32 id, u32 a, u32 b);
extern void winMsgCloseFight(u32 a);
extern gptr fightEncountDataBiosGetPtr(u32 id);
extern void fightEncountDataBiosSetFightKind(gptr encounter, u32 kind);
extern void _threadSwitch(void);
extern gptr fightFloorGetValidFightSidePtr(u32, u32);
extern gptr fightSideGetValidFightTrainerPtr(gptr, u32);
extern gptr fightTrainerGetValidFightOutPokemonPtr(gptr, u32);
extern gptr fightOutPokemonCreateFightActionAttackWaza(gptr, gptr, u32, u32, gptr, u32, u32, u32, u32);
extern gptr fightOutPokemonCreateFightAction(gptr, gptr, u32, u32, gptr, u32);
extern u32 fightOutPokemonCheckFightActionSelect(gptr, u32);
extern u32 heroAddPokemon(gptr hero, gptr pokemon);
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern void pokemonWazaCreate(gptr pokemon, u32 slot, u32 waza);
extern void pokemonWazaInit(gptr pokemon, u32 slot);
extern gptr itemDataBiosGetPtr(u16 item);

/* A Pokemon from a player's own save, the launcher's Story party: what makes it theirs rather than its species. The
 * game makes it as any other, at the battle's level, then gives it these. Both games get the same lines and check
 * them alike, so a value either refuses is refused by both. With XD's game on the other side (crossplay=1), whose
 * tables have more items and other Shadow moves, both go by host/crossplay.c's one set instead of their own tables. */
enum { MEMBER_NUMBERS = 27, NICKNAME = 10, LAST_MOVE = 0x162 /* the game's Shadow moves come after */ };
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

typedef struct { u8 waza, slot; u32 p2, p3, p4, p5, p6, p7, p8, p9; } Choice;

/* A room's rules, from its rules line: 1 for each clause on. sleep: no Pokemon may be put to sleep while another on
 * its side is asleep, 1 as Pokemon Stadium and Colosseum count it (Rest's sleep too), 2 as Smogon's Sleep Clause Mod
 * does (not a sleep a Pokemon gave itself with Rest); freeze likewise; selfko: whoever uses Selfdestruct
 * or Explosion with both sides' last Pokemon going down loses; lastmon: a last Pokemon can't use Perish Song or
 * Destiny Bond; hp: the other player's Pokemon show their HP as a bar only; turn: seconds for each choice, battle:
 * minutes for the battle (0 for no timer); crossplay: the other game may be XD (a room for both games), and both make
 * their Pokemon by host/crossplay.c's one set. */
typedef struct { int given, doubles, sleep, freeze, selfko, lastmon, hp, turn, battle, pick, crossplay, picktime; } Rules;
/* picktime: seconds each player has on the choosing screen (rules pick=1), then the first of their party go; 0 for no
 * limit; PICK_SECONDS when the line doesn't say (a launcher from before it) */
enum { PICK_SECONDS = 90, MOST_PICK_SECONDS = 600 };
void GXPC_ExtOverlaySet(int panel, const char* text);

static struct {
    int enabled;              /* COLO_ONLINE set */
    int sock;
    int configured, side, level, size, stage;
    int started;              /* the battle thread is going */
    int ready;                /* start arrived */
    int built;                /* and the teams are made */
    u32 seed;
    char names[2][16];
    u16 party[2][TEAM];       /* 0 where a party is short */
    Member members[2][TEAM];  /* a Story party's Pokemon */
    u32 rng, draws;           /* the battle's stream */
    int stream;               /* and it has begun */
    int quiet;                /* > 0: in a local menu, drawing from the usual stream */
    int local_done;           /* this turn's choice is made */
    int gone;                 /* the other player has left for good */
    int aborted;              /* and the battle was ended for it */
    int at_stadium, standby, stadium_frames;   /* a host waiting for its challenger */
    char room[16];            /* its room code */
    u32 over_at;              /* the retrace the battle had a result */
    int winner;
    int gave_in;              /* the side that gave in, or -1 */
    int lost;                 /* its connection dropped: it may come back */
    u32 out_seq, in_seq;
    Choice records[MAX_RECORDS];
    int nrecords;
    int recording;
    char queue[MAX_QUEUE][LINE];
    int queue_side[MAX_QUEUE];   /* which player's game each line is from */
    int queue_head, queue_len;
    char partial[LINE];
    int partial_len;
    gptr hero, pokemon, name, attest, nickname;
    Rules rules;
    gptr rule;                /* the rules as the game's Battle Mode keeps them, while a clause or a timer is on */
    u32 rested[2 * TEAM];     /* with the sleep rule as Smogon's: Pokemon asleep from their own Rest (sleeper) */
    u64 clock_from;           /* when the battle's timer began here (colo_time_ticks), 0 before */
    u32 clock;                /* the battle's clock as the two games last said it, in tenths of a second */
    int time_up;              /* and it has run out */
    int choosing;             /* this player's choice menus are open */
    u64 choice_from;          /* since then (colo_time_ticks) */
    s32 choice_left;          /* the seconds that were left when this player chose, -1 before */
    int entered;              /* the game has gone to Battle Mode's floor, for the screens around the battle and it */
    int fighting;             /* the battle itself is on */
    int swapped;              /* the joiner's screens before and after the battle have its side first */
    int pick_sent;            /* this player's picks have gone to the other game */
    int their_pick[TEAM], their_picks, their_shown;   /* the other player's, and how many of them the screen has */
    u32 pick_tick;
    u64 pick_from;            /* when the choosing screen came up (colo_time_ticks) */
    int said_up;              /* and the log has said its time is up */
    ColoDigest turn_digest;   /* the battle's state as this turn's choices began (each game's act carries its own) */
    int turn_digest_made;
    ColoDigest irekae_digest; /* and as this player's replacement was asked for */
    ColoDigest their_irekae_digest;   /* and the other player's */
    int watching;             /* a spectator's game (config SIDE 2): both trainers' choices come from the players */
    int host_pick[TEAM], host_picks;   /* there, the host's picks (the other player's are their_pick) */
    int watch_acted;          /* this turn's host choice has gone in, and the joiner's can follow */
    int watch_text;           /* a spectator's battle text is open */
    int on_picks;             /* the choosing screen is up */
    int caught_up;            /* a spectator's game has played every turn it had waiting */
    ColoDigest watch_irekae_digest[2];
    struct { int given, hero; char file[LINE]; } look[2];   /* each player's hero (look lines) */
} o;

int colo_online_enabled(void) { return o.enabled; }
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
    if (o.sock < 0) return;   /* the battle lab: nobody to tell */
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

/* a line to the launcher, for replay.c */
static void say_line(const char* line) { put("%s", line); }
static void pump(void);

static void take_start(const char* line)
{
    unsigned seed; int v[2 * TEAM];
    int used = 0;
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

/* member SIDE SLOT SPECIES PERSONALITY TRAINER-ID BALL ABILITY ITEM FRIENDSHIP (MOVE PP-UPS)x4 IVx6 EVx6 NICKNAME:
 * stats in the game's order (HP, Attack, Defense, Sp. Atk, Sp. Def, Speed); the nickname is its UTF-16 code units in
 * hex, or "-", then optionally look=N (a forced look, host/pokemonlook.c) and size=N (its size in hundredths,
 * host/pokemonsize.c). Only read here: build_team decides what of it to use. */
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

/* rules KEY=VALUE...: what isn't given is off, and a key this game doesn't know is passed over */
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
        /* the timers, in seconds and minutes */
        if (!strcmp(key, "turn")) r.turn = value < 0 ? 0 : value > MOST_SECONDS ? MOST_SECONDS : value;
        if (!strcmp(key, "battle")) r.battle = value < 0 ? 0 : value > MOST_MINUTES ? MOST_MINUTES : value;
        if (!strcmp(key, "picktime")) r.picktime = value < 0 ? 0 : value > MOST_PICK_SECONDS ? MOST_PICK_SECONDS : value;
    }
    o.rules = r;
}

/* pick COUNT SLOT...: the other player's Pokemon for the battle, slots of their party in the order they chose (in a
 * spectator's game, side 0's are the host's) */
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

/* a line from a player's game, for the battle to take in turn: the other player's, or in a spectator's game either */
static void queue_line(const char* line, int side)
{
    if (o.queue_len >= MAX_QUEUE) { colo_log("online: too many lines waiting: one left out\n"); return; }
    int at = (o.queue_head + o.queue_len) % MAX_QUEUE;
    snprintf(o.queue[at], LINE, "%s", line);
    o.queue_side[at] = side;
    o.queue_len++;
}

/* look SIDE HERO [FILE]: who a player battles as. Taken before the battle's models are loaded, and only then. */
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

/* each side's trainer as its player looks, as the battle is set up */
static void dress_trainers(gptr encounter)
{
    extern u16 fightEncountDataBiosGetFightTrainerDataId(gptr encounter, u32 slot);
    for (int side = 0; side < 2; side++) {
        if (!o.look[side].given) continue;
        gptr trainer = fightTrainerDataBiosGetPtr(fightEncountDataBiosGetFightTrainerDataId(encounter, (u32)side));
        if (!trainer) continue;
        u16 model = o.look[side].file[0] ? LOOK_MODEL[side].model : HERO_MODEL[o.look[side].hero];
        wr32(trainer + TRAINER_MODEL, model);
        colo_log("online: side %d battles as hero %d%s (model %#x)\n", side, o.look[side].hero, o.look[side].file[0] ? " in their colours" : "", model);
    }
}

/* host/hdmodels.c, as an archive opens: whether it's a model a player's file stands in for */
int colo_online_look_archive(const char* archive)
{
    if (!o.enabled || !archive) return 0;
    for (int side = 0; side < 2; side++)
        if (o.look[side].given && o.look[side].file[0] && !strcmp(archive, LOOK_MODEL[side].archive)) return 1;
    return 0;
}

/* and that player's file (the caller's to free), or NULL: a pkx, checked as sequence.c reads one */
u8* colo_online_look(const char* archive, u32* n)
{
    for (int side = 0; side < 2; side++) {
        if (!colo_online_look_archive(archive) || strcmp(archive, LOOK_MODEL[side].archive) || !o.look[side].file[0]) continue;
        FILE* f = fopen(o.look[side].file, "rb");
        if (!f) { colo_log("online: side %d's hero: can't read %s\n", side, o.look[side].file); return NULL; }
        u8* data = NULL;
        long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
        if (size >= 0x60 && size < (16 << 20) && !fseek(f, 0, SEEK_SET) && (data = malloc((size_t)size)) && fread(data, 1, (size_t)size, f) != (size_t)size) {
            free(data);
            data = NULL;
        }
        fclose(f);
        /* the model's size, then the load mode battle models have, and room for both */
        u32 dat = data ? (u32)data[0] << 24 | (u32)data[1] << 16 | (u32)data[2] << 8 | data[3] : 0;
        u32 mode = data ? (u32)data[0x10] << 24 | (u32)data[0x11] << 16 | (u32)data[0x12] << 8 | data[0x13] : 0;
        if (!data || mode != 5 || dat > (u32)size - 0x40) {
            colo_log("online: side %d's hero: %s isn't a battle model\n", side, o.look[side].file);
            free(data);
            return NULL;
        }
        *n = (u32)size;
        return data;
    }
    return NULL;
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

static void take_line(const char* line)
{
    colo_log("online: < %s\n", line);
    if (colo_replay_line(line)) return;   /* a saved battle's (replay.c) */
    if (!strncmp(line, "rules", 5) && (line[5] == ' ' || !line[5])) take_rules(line);
    else if (!strcmp(line, "close")) {
        /* the challenger is here, and the launcher has the players choose their Pokemon before the battle */
        if (!o.ready) {
            colo_log("online: closed to start again\n");
            fflush(NULL);
            _exit(0);
        }
    } else if (!strncmp(line, "config ", 7)) {
        if (sscanf(line, "config %d %d %d %d %15s", &o.side, &o.level, &o.size, &o.stage, o.room) >= 4) {
            o.configured = 1;
            o.watching = o.side == WATCHING;
            o.caught_up = 1;
            if (o.watching) colo_log("online: spectating\n");
        }
    } else if (!strncmp(line, "start ", 6)) take_start(line);
    else if (!strncmp(line, "member ", 7)) take_member(line);
    else if (!strncmp(line, "look ", 5)) take_look(line);
    else if (!strncmp(line, "from ", 5)) take_from(line);
    else if (!strcmp(line, "left")) o.gone = 1;
    else if (!strcmp(line, "lost")) o.lost = 1;
    else if (!strcmp(line, "back")) o.lost = 0;
    else if (o.watching) return;   /* a spectator's game takes its players' lines only as from lines */
    else if (!strncmp(line, "pick ", 5)) take_pick(line, 1 - o.side);
    else queue_line(line, 1 - o.side);
}

/* what the launcher has sent, without waiting */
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

static void make_buffers(void);
static void lab_load(const char* file);

static void connect_launcher(void)
{
    const char* lab_file = getenv("COLO_BATTLE_LAB");
    if (lab_file) { lab_load(lab_file); return; }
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
    o.enabled = 1;
    colo_replay_hooks(say_line, pump);
    make_buffers();
    put("hello %d", PROTOCOL);
}

static void make_buffers(void)
{
    o.gave_in = -1;
    o.choice_left = -1;
    o.hero = colo_low_alloc(HERO_SIZE + 8);
    o.pokemon = colo_low_alloc(POKEMON_SIZE + 8);
    o.name = colo_low_alloc(64);
    o.nickname = colo_low_alloc(2 * (NICKNAME + 1));
    o.attest = colo_low_alloc(64);
    for (int i = 0; i < 16; i++) wr8(o.attest + (u32)i, (u8)(0x31 + i));   /* a trainer ID, which a Pokemon must have */
}

static gptr trainer_of(int side);

/* the link is gone: the battle ends as the game ends one over a lost link */
static void abort_battle(void)
{
    if (o.aborted) return;
    o.aborted = 1;
    fightFloorSetTuusinErrorFightResult(0);
}

/* the battle's stream: the C library's LCG, as HSD_Rand's own */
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

/* GSrand: a number from the battle's stream, or -1 for the usual one */
s32 colo_online_rand(void)
{
    { extern s32 colo_netcoop_rand(void); const s32 c = colo_netcoop_rand(); if (c >= 0) return c; }   /* online co-op's battles (host/netcoop.c) */
    if (!o.enabled || !o.stream || o.quiet) return -1;
    u16 r = next_random();
    static int logging = -1;
    if (logging < 0) logging = getenv("COLO_ONLINE_DRAWS") != NULL;
    if (logging && o.fighting) log_draw(o.draws, r);
    return r;
}

/* A letter the game's text can show as a Pokemon's name, and that its messages can't take for a command. */
static int nickname_letter(u16 c)
{
    return (c >= 0x20 && c <= 0x7E) || (c >= 0xA0 && c <= 0x17F) || c == 0x2640 || c == 0x2642 || (c >= 0x3041 && c <= 0x30FE);
}

/* a later generation's move the game has now (its row is past the Shadow moves, 358 on, host/pokemonpacks.c) */
static int colo_later_move(u32 id)
{
    gptr count = rd32(0x80478DF8u);
    return id >= 358 && count && id < rd32(count);
}

/* The made Pokemon becomes the player's own: each value the game could have given it, or the made one's. */
/* the look its save forces on it (the launcher's Pokemon editor's Variant, a member line's look=N): host/pokemonlook.c's
 * 'F' 'V' then the form, in the Pokemon's last bytes, which both games' made Pokemon keep */
static void put_look(gptr pokemon, const Member* m)
{
    colo_pokemon_set_size(pokemon, m->size);   /* (and its size=N) */
    if (!m->look) return;
    wr8(pokemon + 0x135, 'F'); wr8(pokemon + 0x135 + 1, 'V'); wr8(pokemon + 0x135 + 2, (u8)(m->look - 1));
}

static void make_theirs(gptr pokemon, const Member* m)
{
    put_look(pokemon, m);
    pokemonSetStatus(pokemon, 0, 0x6F, 0, m->rnd);          /* personality: nature, gender, shininess */
    pokemonSetStatus(pokemon, 0, 0x75, 0, m->trainer);      /* original trainer, which shininess is against */
    if (m->ball >= 1 && m->ball <= 16) pokemonSetStatus(pokemon, 0, 0x73, 0, m->ball);
    /* the second ability only where the species has one, as pokemonCreate gives it */
    pokemonSetStatus(pokemon, 0, 0xB7, 0, m->ability == 1 && pokemonGetStatus(0, m->species, 0x17, 1) ? 1 : 0);
    /* slot 2: its hidden ability, where the species has one and the rules' mechanics have them (host/species.c) */
    colo_pokemon_set_hidden(pokemon, m->ability == 2 && colo_species_hidden_of(m->species));
    if (m->item <= 0xFFFF && (m->item == 0 || itemDataBiosGetPtr((u16)m->item))) pokemonSetStatus(pokemon, 0, 0x82, 0, m->item);
    if (m->friendship <= 255) pokemonSetStatus(pokemon, 0, 0x99, 0, m->friendship);
    for (int k = 0; k < 6; k++)
        if (m->ivs[k] <= 31) pokemonSetStatus(pokemon, 0, 0x93 + (u32)k, 0, m->ivs[k]);
    u32 effort = 0;
    for (int k = 0; k < 6; k++) effort += m->evs[k] <= 255 ? m->evs[k] : 1000;
    if (effort <= 510)
        for (int k = 0; k < 6; k++) pokemonSetStatus(pokemon, 0, 0x8D + (u32)k, 0, m->evs[k]);
    /* its moves, in order and each once, when it has one the game knows; else those it learned on the way up */
    u32 moves[4], ups[4], count = 0;
    for (int k = 0; k < 4; k++) {
        u32 id = m->moves[k];
        if (id == 0 || (id > LAST_MOVE && !colo_later_move(id))) continue;
        int again = 0;
        for (u32 i = 0; i < count; i++) again |= moves[i] == id;
        if (again) continue;
        moves[count] = id; ups[count++] = m->ups[k] <= 3 ? m->ups[k] : 0;
    }
    if (count) {
        for (u32 k = 0; k < 4; k++) {
            if (k >= count) { pokemonWazaInit(pokemon, k); continue; }
            pokemonWazaCreate(pokemon, k, moves[k]);
            pokemonSetStatus(pokemon, 0, 0x81, k, ups[k]);
            pokemonSetStatus(pokemon, 0, 0x80, k, 0xFF);    /* full: the game keeps it to the most the PP Ups allow */
        }
    }
    int length = 0, good = m->nickname[0] != 0;
    for (; length < NICKNAME && m->nickname[length]; length++) good &= nickname_letter(m->nickname[length]);
    if (good) {
        for (int k = 0; k < length; k++) wr16(o.nickname + (u32)k * 2, m->nickname[k]);
        wr16(o.nickname + (u32)length * 2, 0);
        pokemonSetStatus(pokemon, 0, 0x77, 0, o.nickname);
    }
}

/* a made Pokemon, for the log: the same line as host/xd/online.c's, so two games' teams can be compared */
static void log_pokemon(int side, int slot, gptr p)
{
    colo_log("online: team %d.%d species %u level %u personality %08x ability %u item %u moves %u %u %u %u ivs %u %u %u %u %u %u"
             " evs %u %u %u %u %u %u\n", side, slot,
             pokemonGetStatus(p, 0, 0x6E, 0) & 0xFFFF, pokemonGetStatus(p, 0, 0x7A, 0) & 0xFF, pokemonGetStatus(p, 0, 0x6F, 0),
             pokemonGetStatus(p, 0, 0xB7, 0) & 0xFF, pokemonGetStatus(p, 0, 0x82, 0) & 0xFFFF,
             pokemonGetStatus(p, 0, 0x7F, 0) & 0xFFFF, pokemonGetStatus(p, 0, 0x7F, 1) & 0xFFFF,
             pokemonGetStatus(p, 0, 0x7F, 2) & 0xFFFF, pokemonGetStatus(p, 0, 0x7F, 3) & 0xFFFF,
             pokemonGetStatus(p, 0, 0x93, 0) & 0xFF, pokemonGetStatus(p, 0, 0x94, 0) & 0xFF, pokemonGetStatus(p, 0, 0x95, 0) & 0xFF,
             pokemonGetStatus(p, 0, 0x96, 0) & 0xFF, pokemonGetStatus(p, 0, 0x97, 0) & 0xFF, pokemonGetStatus(p, 0, 0x98, 0) & 0xFF,
             pokemonGetStatus(p, 0, 0x8D, 0) & 0xFF, pokemonGetStatus(p, 0, 0x8E, 0) & 0xFF, pokemonGetStatus(p, 0, 0x8F, 0) & 0xFF,
             pokemonGetStatus(p, 0, 0x90, 0) & 0xFF, pokemonGetStatus(p, 0, 0x91, 0) & 0xFF, pokemonGetStatus(p, 0, 0x92, 0) & 0xFF);
}

/* a member line as host/crossplay.c takes it */
static void cross_line(const Member* m, ColoCrossMember* c)
{
    c->species = m->species; c->rnd = m->rnd; c->trainer = m->trainer; c->ball = m->ball; c->ability = m->ability;
    c->item = m->item; c->friendship = m->friendship;
    memcpy(c->moves, m->moves, sizeof c->moves); memcpy(c->ups, m->ups, sizeof c->ups);
    memcpy(c->ivs, m->ivs, sizeof c->ivs); memcpy(c->evs, m->evs, sizeof c->evs);
    memcpy(c->nickname, m->nickname, sizeof c->nickname);
}

static void build_team_at(int side, gptr at)
{
    const char* name = o.names[side];
    /* a space has to travel as _ on a line */
    for (int i = 0; i < 16; i++) { wr16(o.name + (u32)i * 2, name[i] == '_' ? ' ' : (u8)name[i]); if (!name[i]) break; }
    memset(G(o.hero), 0, HERO_SIZE);
    heroCreate(o.hero, o.name, 0);
    for (int j = 0; j < TEAM; j++) {
        if (!o.party[side][j]) continue;   /* a Story party can be short of six */
        const Member* m = &o.members[side][j];
        /* a room for both games: XD's game makes the same Pokemon from the same lines by the same rule */
        if (o.rules.crossplay) {
            ColoCrossMember line, made;
            if (m->set) cross_line(m, &line);
            if (!colo_cross_member(side, j, o.party[side][j], m->set ? &line : NULL, &made)) continue;
            memset(G(o.pokemon), 0, POKEMON_SIZE);
            pokemonCreate(o.pokemon, made.species, (u32)o.level, o.attest);
            colo_cross_make(o.pokemon, &made, o.nickname);
            if (m->set) put_look(o.pokemon, m);   /* (a look is the same in both games: the 3DS's form) */
            pokemonResetBasisStatus(o.pokemon);
            heroAddPokemon(o.hero, o.pokemon);
            log_pokemon(side, j, o.pokemon);
            continue;
        }
        memset(G(o.pokemon), 0, POKEMON_SIZE);
        pokemonCreate(o.pokemon, o.party[side][j], (u32)o.level, o.attest);
        if (m->set && m->species == o.party[side][j]) {
            make_theirs(o.pokemon, m);
            pokemonResetBasisStatus(o.pokemon);
            /* as it is: catching it here would make the hero its trainer, and change whether it's shiny */
            heroAddPokemon(o.hero, o.pokemon);
            colo_log("online: story member %d.%d, species %u\n", side, j, m->species);
            log_pokemon(side, j, o.pokemon);
            continue;
        }
        /* every Pokemon at its best and neutral: a party is its species */
        for (u32 stat = 0x93; stat <= 0x98; stat++) pokemonSetStatus(o.pokemon, 0, stat, 0, 31);
        pokemonSetStatus(o.pokemon, 0, 0x6F, 0, pokemonCreateRndFit(o.pokemon, -1, 0, 0, 0));
        pokemonResetBasisStatus(o.pokemon);
        heroCatchPokemon(o.hero, o.pokemon, 0, 4, 0);
        log_pokemon(side, j, o.pokemon);
    }
    menuCBBiosInitHero(at, o.hero);
}

/* The battle's encounter: Battle Mode's single or double battle */
static u32 encounter_id(void) { return o.rules.doubles ? ENCOUNTER_DOUBLE : ENCOUNTER_SINGLE; }

/* whether the battle plays by a rule record: a clause or a timer is on */
static int has_rule(void)
{
    const Rules* r = &o.rules;
    return r->sleep || r->freeze || r->selfko || r->lastmon || r->turn || r->battle;
}

/* The rules as Battle Mode's rule screens keep them (menuCB_Rule.c's presets: levels 1 to 100, no time limits), with
 * the clauses and timers as the room has them. Only the battle reads this: what it checks of a party, the room has
 * already. */
static void make_rule(void)
{
    const Rules* r = &o.rules;
    if (!has_rule()) return;
    if (!o.rule) o.rule = colo_low_alloc(RULE_SIZE);
    for (u32 i = 0; i < RULE_SIZE; i++) wr8(o.rule + i, 0);
    wr16(o.rule + 0x0, 1); wr16(o.rule + 0x2, 100); wr16(o.rule + 0x4, 600); wr16(o.rule + 0x6, 1);
    wr8(o.rule + 0xC, 1); wr8(o.rule + 0xD, 1);   /* the same species or item twice: the room's to say */
    wr8(o.rule + 0xE, r->sleep ? 0 : 1);           /* "two or more can sleep" */
    wr8(o.rule + 0xF, r->freeze ? 0 : 1);          /* "two or more can be frozen" */
    wr8(o.rule + 0x10, 1);                         /* Skill Swap */
    wr8(o.rule + 0x11, r->selfko ? 1 : 0);         /* Selfdestruct or Explosion: the user loses a tie */
    wr8(o.rule + 0x12, r->lastmon ? 0 : 1);        /* Perish Song and Destiny Bond on a last Pokemon */
    wr8(o.rule + 0x13, 1);                         /* SonicBoom and Dragon Rage */
    /* the battle's minutes and each choice's seconds (menuCBRule_GetBattleTimeLimit, GetCommandTimeLimit), or none
     * as the presets have it: less than 0 */
    wr16(o.rule + 0x14, r->battle ? (u16)r->battle : 0xFFC4);
    wr16(o.rule + 0x16, r->turn ? (u16)r->turn : 0xFFEC);
}

/* savedataBattleGetRulePtr: the rules a battle checks, in place of the save's, while a clause or a timer is on */
gptr colo_online_rule(void)
{
    return o.enabled && o.started && o.rule && has_rule() ? o.rule : 0;
}

/* fightFloorGetStatus: the field as an online battle has it, a link battle's, or -1 for the game's own. (A result, not
 * through a pointer: game code keeps its memory big-endian.) */
s32 colo_online_floor_status(u32 field)
{
    if (!o.enabled || !o.started) return -1;
    switch (field) {
    case FLOOR_CRITICAL: return 1;
    case FLOOR_SOUL_DEW: return 1;
    case FLOOR_RULES: return colo_online_rule() ? 1 : 0;
    }
    return -1;
}

static int side_of(gptr trainer);

/* fightOutPokemonToMenuPokemonStatus: with the HP rule, a Pokemon's HP shows in numbers on its own player's game only
 * (1), and as a bar on the other's (0); -1 to leave it as the game has it */
s32 colo_online_hp_numbers(gptr trainer)
{
    if (!o.enabled || !o.rules.hp || !trainer) return -1;
    return side_of(trainer) == o.side;
}

/* fightOutPokemonWritePokemonJoutaiDataId: a status given. Under Smogon's sleep rule, a sleep that is a Pokemon's own
 * (Rest: the Pokemon using it is the one falling asleep) is noted, and any other sleep given it clears that. */
enum { STATUS_SLEEP = 8, MOVE_REST = 156, FLOOR_ATTACKER = 0x36 };
/* Which Pokemon, from a trainer's fight Pokemon: those are slots, and a switch moves the Pokemon's data between them, so
 * it goes by what is the Pokemon's own: its personality and species (with the side, should both sides share them) */
static u32 sleeper(gptr slot)
{
    gptr pokemon = slot ? pokemonGetStatus(slot, 0, 0xCC, 0) : 0;
    if (!pokemon) return 0;
    return (pokemonGetStatus(pokemon, 0, 0x6F, 0) * 2654435761u) ^ (pokemonGetStatus(pokemon, 0, 0x6E, 0) << 1) ^ (pokemonGetStatus(pokemon, 0, 0x75, 0) * 40503u) | 1;
}
extern u32 fightOutPokemonGetUseWazaDataId(gptr fight_out);
void colo_online_status_given(gptr fight_out, u32 status)
{
    if (!o.enabled || o.rules.sleep != 2 || status != STATUS_SLEEP || !fight_out) return;
    u32 pokemon = sleeper(pokemonGetStatus(fight_out, 0, 0xD6, 0));
    if (!pokemon) return;
    int own = (gptr)fightFloorGetStatus(0, 0, FLOOR_ATTACKER, 0) == fight_out && fightOutPokemonGetUseWazaDataId(fight_out) == MOVE_REST;
    int free = -1;
    for (int i = 0; i < 2 * TEAM; i++) {
        if (o.rested[i] == pokemon) { if (!own) o.rested[i] = 0; return; }
        if (!o.rested[i] && free < 0) free = i;
    }
    if (own && free >= 0) o.rested[free] = pokemon;
}

/* the sleep and freeze rules' count of a side's Pokemon with a status: 0 to leave this one out */
s32 colo_online_counts_status(gptr slot, u32 status)
{
    if (!o.enabled || o.rules.sleep != 2 || status != STATUS_SLEEP || !slot) return 1;
    u32 pokemon = sleeper(slot);
    for (int i = 0; i < 2 * TEAM; i++) if (pokemon && o.rested[i] == pokemon) return 0;
    return 1;
}

/* the HUD's own check of the same */
int colo_online_hides_hp(void) { return o.enabled && o.rules.hp; }
/* a room for both games (crossplay=1): the other game may be XD's */
int colo_online_crossplay(void) { return o.enabled && o.rules.crossplay; }

/* The battle, set up as the team screen's last step leaves it, with both trainers yet to come */
static void start_battle(void)
{
    gptr p = savedataGetStatus(0, 0xE);
    /* Battle Mode's rule 0 is the one with all six each; any other has three in a single battle, four in a double
     * (savedataBattleGetEntryCount). Which rule it is decides nothing else here: colo_online_rule stands in for it */
    wr32(p + 0, VERSUS); wr32(p + 4, o.rules.doubles ? 1 : 0); wr32(p + 8, o.size == 6 ? 0 : 1);
    wr32(p + 0xC, (u32)o.stage); wr32(p + 0x10, 0); wr32(p + 0x14, 0);
    for (int i = 0; i < 2; i++) {
        gptr player = p + 0x59A8 + (u32)i * 0x1660;
        if (o.built) build_team_at(i, player);   /* the battle's: the screens before it show them */
        else {
            /* a host with nobody to fight yet: anyone, for the stadium it waits in */
            memset(G(o.hero), 0, HERO_SIZE);
            wr16(o.name, 'A'); wr16(o.name + 2, 0);
            heroCreate(o.hero, o.name, 0);
            menuCBBiosInitHero(player, o.hero);
        }
        fn_8006A81C(player, (u32)i + 1);
        wr16(player + 2, (u16)i);   /* 1P and 2P on the screens around the battle */
    }
    menuCBBattleSetupFight(p);
    gptr encounter = fightEncountDataBiosGetPtr(encounter_id());
    /* a versus battle hides the menus from the player beside you: here, nobody is */
    fightEncountDataBiosSetFightKind(encounter, 0xC);
    /* The two trainers shouldn't look alike. Other heroes are Game Boy Advance players to the game, so the second
     * trainer is one of them in the slot Colosseum Battle uses for such a hero on the controller. */
    gptr other = fightTrainerDataBiosGetPtr(TRAINER_SPARE);
    memcpy(G(other), G(fightTrainerDataBiosGetPtr(TRAINER_OTHER_HERO)), 0x34);
    fightTrainerDataBiosSetKindDataId(other, 1);
    fightEncountDataBiosSetFightTrainerDataId(encounter, 1, TRAINER_SPARE);
    dress_trainers(encounter);
    wr8(p + 0x1C, 1);
    make_rule();
    colo_log("online: set up, side %d, level %d, %d each, %s battle, rules: %s%s%s%s%s\n", o.side, o.level, o.size,
             o.rules.doubles ? "double" : "single", o.rules.sleep ? "sleep " : "", o.rules.freeze ? "freeze " : "",
             o.rules.selfko ? "selfko " : "", o.rules.lastmon ? "lastmon " : "", o.rules.hp ? "hp" : "");
    /* the launcher looks for these words to know that this game has timers */
    colo_log("online: turn timer %d s, battle timer %d min\n", o.rules.turn, o.rules.battle);
    /* and this, to know that the room says how long the choosing screen gives (picktime=) */
    colo_log("online: time to choose %d s\n", o.rules.picktime);
    /* and for this, to know that a room for both games makes its Pokemon by one set (host/crossplay.c) */
    colo_log("online: crossplay set %s\n", o.rules.crossplay ? "on: the Pokemon both games have" : "off");
    /* and for these, to know that the players can pick their Pokemon on the game's screen */
    colo_log("online: picks, %s\n", o.rules.pick && o.size < TEAM ? "on the game's screen" : "none");
    /* and for this, to know which games this one battles alike (host/battleversion.h) */
    colo_log("%s", COLO_BATTLE_VERSION_LINE);
}

/* A game function on a thread of the floor, as the game's scripts run things. */
static void run_on_floor(gptr function, u32 arg0, u32 arg1, u32 arg2, u32 arg3)
{
    gptr thread = GSthreadCreate(1, floorGetCurrentContext(), 0x4000, 1, 1, function);
    if (thread) GSthreadSetArgs(thread, 4, arg0, arg1, arg2, arg3);
}

/* The game has no words for this, and a message box needs a message: this one is about Game Boy Advance systems,
 * which an online battle has no use for, so its text in memory says what's going on instead. */
static void show_waiting(void)
{
    char text[64];
    snprintf(text, sizeof text, o.room[0] ? "Waiting in room %s" : "Waiting for a challenger", o.room);
    gptr message = GSmsgGetGSchar(MSG_SPARE);
    if (!message) return;
    u32 room = 0;
    while (rd16(message + room * 2)) room++;
    u32 length = 0;
    for (; text[length] && length + 1 < room; length++) wr16(message + length * 2, (u8)text[length]);
    wr16(message + length * 2, 0);
    run_on_floor(FN_WIN_MSG_OPEN, 2, MSG_SPARE, 1, 0);
}

/* A host with nobody to fight yet waits in the stadium itself, as its floor is with no battle on it */
static void go_to_stadium(void)
{
    gptr encounter = fightEncountDataBiosGetPtr(encounter_id());
    u32 floor = (u32)fightFloorGetStatus(0, fightEncountDataBiosGetFightFloorDataId(encounter), 2, 0);
    std104_soundSetBackgroundMusic(1, 1000, 0xFF);
    std098_mapWarpToMenuRoom(floor);
    /* from a black screen: its fade out would show the empty title floor first */
    floorSetFadeScript(0, FADE_IN_SCRIPT);
    o.at_stadium = 1;
}

/* --- The screens around the battle, Battle Mode's own (menuToolBattleRun, the script of its floor): both trainers
 * and their Pokemon, each player choosing which of theirs to bring where the room has that, the battle, and how it
 * ended. The game has them for a player at the console against its own trainers: its first entry chooses with the
 * controller and its second is the console's. So each game shows its own player first on these screens, a joiner's
 * with the two entries changed over while they're up (the battle itself has the host first in both games), and the
 * second entry's choices are the other player's, from their game. */
enum { FLOOR_BATTLE_MODE = 0x397, ENTRY = 0x1660, ENTRY_WORK = 0x803A9F08u, ENTRY_READY = 4, ENTRY_TRACK = 0xCD8C };
enum { MENU_VS = 0xDF, MENU_CMD_FIGHT = 0xB8, SOUND_PICK = 0x3C3, PICK_EVERY = 12, RESULTS_WAIT = 60 * 60 };
enum { BUTTON_A = 0x100, BUTTON_START = 0x1000 };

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

extern u32 toolentryTaisenSetEtnryPokemonOrder(u32 player, s32 slot);
extern void toolentryTaisenEntryPokemon(u32 player);
extern void menuCloseCustom(u32 menu, u32 a, u32 b);
extern void soundStartRaw(u32 id, u32 a, u32 b);
extern u32 fn_800F7BC4(u32 device);

static gptr entry_of(int player) { return savedataGetStatus(0, 0xE) + 0x24 + (u32)player * ENTRY; }

/* the joiner's two entries change places; each place keeps its controller */
static void swap_entries(void)
{
    static u8 held[ENTRY];
    void *a = G(entry_of(0)), *b = G(entry_of(1));
    memcpy(held, a, ENTRY); memcpy(a, b, ENTRY); memcpy(b, held, ENTRY);
    fn_8006A81C(entry_of(0), 1); fn_8006A81C(entry_of(1), 2);
    wr16(entry_of(0) + 2, 0); wr16(entry_of(1) + 2, 1);   /* and its number: 1P is the first */
    o.swapped = !o.swapped;
}

/* menuToolBattleRun: before its first screen (0), after the Pokemon are chosen (1), and after the battle (2) */
void colo_online_screens(s32 stage)
{
    if (!o.enabled) return;
    if (stage == 1) { o.on_picks = 0; show_pick_time(-1); }
    if (stage == 2) o.fighting = 0;
    if (o.side == 1 && o.swapped != (stage != 1)) swap_entries();
}

/* fn_8005DFC8, each frame the screen with both trainers and their Pokemon counts down its time (series 705): 1 while a
 * replay played a turn at a time waits there to be told to go on, the screen as it is meanwhile */
int colo_online_vs_waits(void)
{
    if (!o.enabled || !o.watching) return 0;
    pump();
    return colo_replay_wait_teams();
}

/* The battle's result as these screens read it, the first entry's: this player's, or -1 for the game's own. */
s32 colo_online_result(s32 result)
{
    if (!o.enabled || !o.over_at) return result;
    return o.winner < 0 ? RESULT_DRAW : o.winner == (o.swapped ? 1 : 0) ? RESULT_WON : RESULT_LOST;
}

/* Whether the players choose their Pokemon on the game's screen: the room's to say, and there has to be a choice */
static int picks(void) { return o.rules.pick && o.size < TEAM; }

/* (The stick counts as the Control Pad on the choosing screen: host/quickmoves.c, colo_pick_stick.) */

/* In place of the choosing screen where the room has none: every Pokemon as the party has it. 0xB8 is the screen's
 * own answer when it's done; -1 has the game show it. */
s32 colo_online_pick(void)
{
    if (!o.enabled || picks()) return -1;
    menuCloseCustom(MENU_VS, 0, 1);
    return MENU_CMD_FIGHT;
}

/* The choosing screen's second entry, each frame, in place of the console's own choices: the other player's. They
 * show once this player's are made, one at a time as the console's do, and this player's go to the other game. Says
 * 0 when the game isn't online. */
s32 colo_online_pick_input(void)
{
    if (!o.enabled) return 0;
    pump();
    if (o.gone) {
        colo_log("online: the other player left before the battle\n");
        fflush(NULL);
        _exit(0);
    }
    o.on_picks = 1;
    /* a spectator's game: the host's picks are the first entry's, all at once when they come (its controller has no
     * say: colo_online_blocks_pad), and the joiner's appear after them as a player sees the other's */
    if (o.watching) {
        /* (a replay a turn at a time shows the picks once it's told to go on) */
        if (colo_replay_wait_picks()) return 1;
        if (!rd8(ENTRY_WORK + ENTRY_READY) && rd32(ENTRY_WORK) == 0 && o.host_picks) {
            for (int i = 0; i < o.host_picks; i++) toolentryTaisenSetEtnryPokemonOrder(0, o.host_pick[i]);
            wr8(ENTRY_WORK + ENTRY_READY, 1);
            colo_log("online: spectating, the host's %d picks\n", o.host_picks);
        }
        o.pick_sent = 1;
    }
    if (!o.pick_from) o.pick_from = colo_time_ticks();
    /* out of time, with the screen still asking (not while it shows a Pokemon, or asks whether that's all): what's
     * chosen so far, then the party in its order */
    if (!o.watching && o.rules.picktime && !rd8(ENTRY_WORK + ENTRY_READY) && rd32(ENTRY_WORK) == 0
        && colo_time_ticks() - o.pick_from > (u64)o.rules.picktime * TICKS_PER_SECOND) {
        for (s32 slot = 0; slot < TEAM; slot++) toolentryTaisenSetEtnryPokemonOrder(0, slot);   /* refused once full, or twice */
        wr8(ENTRY_WORK + ENTRY_READY, 1);
        colo_log("online: no picks in %d s: the first of the party\n", o.rules.picktime);
    }
    /* how long is left, while this player chooses (none with no limit, nor once they've chosen) */
    if (!o.watching && o.rules.picktime && !rd8(ENTRY_WORK + ENTRY_READY)) {
        s64 left = (s64)o.rules.picktime - (s64)((colo_time_ticks() - o.pick_from) / TICKS_PER_SECOND);
        show_pick_time(left < 0 ? 0 : (int)left);
    } else show_pick_time(-1);
    if (!rd8(ENTRY_WORK + ENTRY_READY)) return 1;
    if (!o.pick_sent) {
        char line[64]; int at = 0;
        gptr mine = entry_of(0);
        u32 count = rd32(mine + 0x20);
        at += snprintf(line + at, sizeof line - (size_t)at, "pick %u", count);
        for (u32 i = 0; i < count && i < TEAM; i++) at += snprintf(line + at, sizeof line - (size_t)at, " %u", rd32(mine + 8 + i * 4));
        put("%s", line);
        o.pick_sent = 1;
    }
    if (o.their_shown < o.their_picks && ++o.pick_tick % PICK_EVERY == 0) {
        s32 slot = (s32)toolentryTaisenSetEtnryPokemonOrder(1, o.their_pick[o.their_shown++]);
        if (slot >= 0 && slot < TEAM) {
            gptr track = ENTRY_WORK + ENTRY_TRACK + 0x30;
            soundStartRaw(SOUND_PICK, 0, 0);
            wrf32(track + (u32)slot * 4, (f32)((5 - slot) * 0x18));
            wrf32(track + (u32)(slot + 6) * 4, 0.0f);
        }
    }
    return 1;
}

/* The results screen, once it has shown how the battle ended: it stays until the player has seen it, and the game
 * goes back to the launcher where Battle Mode would ask about another battle. */
void colo_online_results(void)
{
    if (!o.enabled) return;
    u32 held = fn_800F7BC4(1);
    for (u32 n = 0; n < RESULTS_WAIT; n++) {
        u32 now = fn_800F7BC4(1);
        if (now & ~held & (BUTTON_A | BUTTON_START)) break;
        held = now;
        _threadSwitch();
    }
    colo_log("online: battle over, winner %d\n", o.winner);
    fflush(NULL);
    _exit(0);
}

static void connect_once(void)
{
    static int init;
    if (!init) { init = 1; connect_launcher(); }
}

/* The title floor's script, before it does anything. An online game shows no title: it has nothing to do here, and it
 * mustn't run alongside a battle. Its menu's tick takes the music stopping for the end of the title, which a battle
 * starting does, and goes to the attract demo instead (from state 0x1E on, which pressing A gets to). With that menu
 * never open, the buttons have nothing to skip either. Doesn't come back while online: the floor ends under it. */
int colo_online_title(void)
{
    /* online co-op's joining game shows no title either: it takes the host's game (host/netcoop.c) */
    { extern int colo_netcoop_title(void); if (colo_netcoop_title()) return 1; }
    connect_once();
    if (!o.enabled) return 0;
    while (!o.configured) _threadSwitch();
    _threadSwitch();   /* a joiner's start comes right behind its config */
    o.started = 1;
    start_battle();
    if (!o.ready) go_to_stadium();
    for (;;) {
        /* The battle is here (a joiner's, or a host's started again for it): to Battle Mode's floor, whose script
         * shows both trainers, has the players pick, runs the battle and shows how it went (menuToolBattleRun).
         * The teams are made first, from the battle's stream so that both games make the same Pokemon; the screens
         * draw from the game's usual one, and the battle begins its own stream again (colo_online_build_teams). */
        if (o.ready && !o.entered && !o.at_stadium) {
            o.entered = 1; o.started = 2;
            /* the battle lab plays the battle alone, with nobody to look at the screens around it */
            if (o.sock < 0) {
                run_on_floor(FN_FIGHT_START_ENCOUNT, encounter_id(), 0, 0, 0);
                for (;;) _threadSwitch();
            }
            o.rng = o.seed; o.stream = 1; o.built = 1;
            start_battle();
            o.stream = 0;
            colo_log("online: to the battle's floor\n");
            std098_mapWarpToMenuRoom(FLOOR_BATTLE_MODE);
        }
        _threadSwitch();
    }
}

/* the pad read hook: whenever a menu is open */
void colo_online_frame(void)
{
    connect_once();
    if (!o.enabled) return;
    pump();
    /* the other player went while this one was choosing: the game closes its menus for a lost link (a spectator's game
     * plays what it has first, and ends the battle where the lines do) */
    if (o.fighting && o.gone && !o.watching) abort_battle();
}

/* each retrace: the battle's end */
void colo_online_retrace(u32 n)
{
    if (!o.enabled) return;
    pump();
    /* the launcher went with nobody here yet: there's nothing to wait for */
    if (o.gone && (!o.ready || (o.entered && !o.fighting && !o.over_at))) {
        colo_log("online: the launcher has gone\n");
        fflush(NULL);
        _exit(0);
    }
    /* the stadium has loaded: say why nothing is happening */
    if (o.at_stadium && !o.standby && !o.ready && ++o.stadium_frames > STADIUM_SETTLES) {
        o.standby = 1;
        put("waiting");
        show_waiting();
    }
    /* The waiting stadium is its floor with no battle on it, which nothing can start one from: the launcher
     * starts this game again, and it comes up in the battle as a joiner's does. */
    if (o.started == 1 && o.ready && o.at_stadium) {
        o.started = 2;
        put("restart");
        colo_log("online: a challenger: to the battle\n");
        fflush(NULL);
        _exit(0);
    }
    if (!o.fighting) return;
    if (!o.over_at && std103_battleGetResult()) {
        o.over_at = n;
        int alive[2];
        for (int side = 0; side < 2; side++) alive[side] = (int)fightTrainerCheckDoFight(trainer_of(side));
        /* whoever gave in has lost, with Pokemon left or not. Otherwise the game's own result says, as the rules
         * may (the side that used Selfdestruct or Explosion loses a tie): the host's side is side 0 in both games */
        u16 result = std103_battleGetResult();
        o.winner = o.gave_in >= 0 ? 1 - o.gave_in : result == RESULT_WON ? 0 : result == RESULT_LOST ? 1 : result == RESULT_DRAW ? -1
                 : alive[0] == alive[1] ? -1 : alive[0] ? 0 : 1;
        put("end %d", o.winner);
        colo_replay_over();
    }
    /* the game's closing message and its results screen come next: colo_online_results ends the game. The battle
     * lab's ends here, after that message */
    if (o.sock < 0 && o.over_at && n > o.over_at + 420) {
        colo_log("online: battle over, winner %d\n", o.winner);
        fflush(NULL);
        _exit(0);
    }
}

/* as the battle begins, before its trainers are made */
void colo_online_build_teams(void)
{
    { extern void colo_netcoop_battle_begin(void); colo_netcoop_battle_begin(); }
    { extern void colo_gen4_battle_start(void); colo_gen4_battle_start(); }   /* every battle: Generation 4's state */
    static int done;
    if (!o.enabled || done) return;
    done = 1;
    o.fighting = 1;
    /* the battle lab's teams are made here, as its battle has always begun */
    if (o.sock < 0) {
        o.rng = o.seed;
        o.stream = 1;
        for (int side = 0; side < 2; side++) build_team_at(side, entry_of(side));
        o.built = 1;
        return;
    }
    /* The battle's stream, from here on: the screens before it drew from the game's usual one, as often as each
     * game's frames happened to fall. Not the seed itself again, which made the teams. */
    o.rng = o.seed ^ 0x5bd1e995u;
    o.stream = 1;
    colo_log("online: the battle starts\n");
    {   /* the fight kind's flags as this battle has them, and the two teams, for comparing with another game's */
        extern gptr fightKindDataBiosGetPtr(u32 kind);
        gptr kind = fightKindDataBiosGetPtr(0xC);
        char text[3 * 0x20 + 1];
        for (u32 i = 0; kind && i < 0x20; i++) snprintf(text + i * 3, 4, "%02x ", rd8(kind + i));
        if (kind) colo_log("online: versus fight kind 0xc: %s\n", text);
        extern u8 fightEncountDataBiosGetFightKind(gptr encounter);
        u32 now = fightEncountDataBiosGetFightKind(fightEncountDataBiosGetPtr(encounter_id()));
        kind = fightKindDataBiosGetPtr(now);
        for (u32 i = 0; kind && i < 0x20; i++) snprintf(text + i * 3, 4, "%02x ", rd8(kind + i));
        if (kind) colo_log("online: the battle's fight kind %#x: %s; floor fields 0x29 %d, 0x2c %d, 0x33 %d, 0x34 %d\n", now, text,
                           fightFloorGetStatus(0, 0, 0x29, 0), fightFloorGetStatus(0, 0, 0x2C, 0),
                           fightFloorGetStatus(0, 0, 0x33, 0), fightFloorGetStatus(0, 0, 0x34, 0));
    }
}

static int side_of(gptr trainer)
{
    return trainer == fightSideGetValidFightTrainerPtr(fightFloorGetValidFightSidePtr(0, 0), 0) ? 0 : 1;
}

static gptr trainer_of(int side) { return fightSideGetValidFightTrainerPtr(fightFloorGetValidFightSidePtr(0, (u32)side), 0); }

/* Where in the queue side's next line is, when it is a line of this kind: -1 while it hasn't come. Each side's lines
 * are taken in the order they came. */
static int queued(const char* kind, int side)
{
    for (int k = 0; k < o.queue_len; k++) {
        int at = (o.queue_head + k) % MAX_QUEUE;
        if (o.queue_side[at] != side) continue;
        return strncmp(o.queue[at], kind, strlen(kind)) ? -1 : k;
    }
    return -1;
}

/* how many lines of side's are waiting */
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
 * game has stopped, and this player wins. A spectator's game waits as long as the players do. */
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
            o.gone = 1;
            return 0;
        }
        _threadSwitch();
    }
}

/* --- the battle's clock, shared (the timers, at the top) */

/* this game's: tenths of a second since the battle's timer began here */
static u32 clock_here(void)
{
    if (!o.clock_from) return 0;
    return (u32)((colo_time_ticks() - o.clock_from) * 10 / TICKS_PER_SECOND);
}

/* a game's clock, from an act: the battle's is the later */
static void clock_heard(u32 tenths) { if (tenths > o.clock) o.clock = tenths; }

/* fightTimerAllStart: the battle's timer begins */
void colo_online_battle_timer_start(void)
{
    if (o.enabled && !o.clock_from) o.clock_from = colo_time_ticks();
}

/* fightTimerAllIsOver, at the top of each turn: whether the battle's time is up by the shared clock, or -1 for the
 * game's own timer */
s32 colo_online_battle_time_up(void)
{
    if (!o.enabled || !o.started || !o.rules.battle) return -1;
    int up = o.clock >= (u32)o.rules.battle * 600u;
    if (up && !o.time_up) {
        o.time_up = 1;
        colo_log("online: the battle's time is up (%u.%u s)\n", o.clock / 10, o.clock % 10);
        put("timeup");
    }
    return up;
}

/* fightTimerAllGetNokoriTime: the seconds left to show, by the later of this game's clock and the shared one, or -1
 * for the game's own */
s32 colo_online_battle_time_left(void)
{
    if (!o.enabled || !o.started || !o.rules.battle) return -1;
    u32 now = clock_here();
    if (o.clock > now) now = o.clock;
    s32 left = o.rules.battle * 60 - (s32)(now / 10);
    return left < 0 ? 0 : left;
}

/* --- this player's choice time. The game keeps it in a thread of the battle's floor, which stops while the party
 * screen or the bag is open, and it closes a menu when time is up only in its versus battles (fight kind 0x10,
 * fn_801F18DC), whose menus online battles don't use. So online it is kept here, in real time from when this
 * player's choice begins: fightTimerCommandIsOver and fightTimerCommandGetNokoriTime ask it, and when it's up
 * colo_online_pad presses B, which backs out of whatever menu of the choice is open, and the game's menu loop
 * chooses for them as it does when its countdown ends (fightTrainerTimeOutSelectFightAction, the first Pokemon that
 * can come in after a faint). The other game only ever sees the choice. */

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

static int choice_timed(void) { return o.enabled && o.started && o.rules.turn; }

/* fightTimerCommandInit, as a turn's choices or a faint's begin: a new countdown */
void colo_online_choice_timer_init(void) { o.choice_left = -1; }

/* fightTimerCommandIsOver: 1 when this player's time is up, -1 for the game's own timer */
s32 colo_online_choice_over(void)
{
    if (!choice_timed()) return -1;
    return o.choosing && choice_tenths() >= (u32)o.rules.turn * 10u;
}

/* fightTimerCommandGetNokoriTime: the seconds left to show, the whole turn's before the choice begins and what was
 * left once it's made; -1 for the game's own */
s32 colo_online_choice_left(void)
{
    if (!choice_timed()) return -1;
    if (!o.choosing) return o.choice_left >= 0 ? o.choice_left : o.rules.turn;
    s32 left = o.rules.turn * 10 - (s32)choice_tenths();
    return left <= 0 ? 0 : (left + 9) / 10;
}

/* The pad (pad.cpp), each read: B for this player, pressed and let go, while their time is up. The party screen
 * after a faint takes no B, so it is closed as cancelled, as its own loop closes it after a summary (menuPokemonSub:
 * a window's close and back bytes) */
enum { PAD_B = 0x0200, WIN_PARTY = 0x63, WIN_CLOSE = 0x98, WIN_BACK = 0x99 };
extern gptr windowSearchID(u32 id);
u16 colo_online_pad(void)
{
    static u32 reads;
    if (colo_online_choice_over() != 1 || o.gone) return 0;
    if (!o.said_up) { o.said_up = 1; colo_log("online: this player's time is up\n"); }
    gptr party = windowSearchID(WIN_PARTY);
    if (party) { wr8(party + WIN_CLOSE, 1); wr8(party + WIN_BACK, 1); }
    reads++;
    return reads % 4 < 2 ? PAD_B : 0;
}

/* fightFloorSetTimeOutAllFightResult: with the battle's time up, the side with more Pokemon left wins, then the one
 * with more of its HP left. When both are the same the game gives it to the joiner's side: online, it's a draw (1) */
s32 colo_online_time_out_draw(void) { return o.enabled && o.started; }

/* --- a spectator's battle text, in a message group of the port's own (as host/gen4.c's): what the players are doing
 * while the battle waits for them, as a player's game says "Link standby..." */
enum { MSG_GROUP = 0x7C9, M_CHOOSING = 1, M_REPLACING, TEXT_ROOM = 160 };
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))
#define MESSAGE_SYSTEM 0x80478B08u   /* the message system; its groups listed from +8 */
enum { MESSAGE_GROUPS = 8 };
extern gptr GSmsgOpen(gptr group);
static gptr msg_group;

/* key's text, written in its room: ASCII, _ for a space as names travel, and é */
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

/* the group, made once, joins the game's with the font of its first */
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

/* what a spectator's battle text says while it waits for kind from side (-1: both players' choices) */
static u32 watch_message(const char* kind, int side)
{
    attach_text();
    if (!strcmp(kind, "act ")) { set_text(M_CHOOSING, "Players are selecting moves..."); return MSG(M_CHOOSING); }
    char text[64];
    snprintf(text, sizeof text, "%s is choosing a POK\xC3\xA9MON...", o.names[side & 1]);
    set_text(M_REPLACING, text);
    return MSG(M_REPLACING);
}

/* wait_for, saying so when it takes a moment: "Link standby...", or in a spectator's game what the players are
 * doing (one text at a time: the two players' replacements can be waited for at once) */
static int take(const char* kind, int side, char* line)
{
    pump();
    int shown = queued(kind, side) < 0 && !o.gone && !(o.watching && o.watch_text);
    if (shown) {
        if (o.watching) { o.watch_text = 1; winMsgOpenFight(watch_message(kind, side), 1, 1); }
        else winMsgOpenFight(MSG_LINK_STANDBY, 1, 1);
    }
    int got = wait_for(kind, side, line);
    if (shown) { winMsgCloseFight(1); o.watch_text = 0; }
    return got;
}

/* A spectator's game: until both players' choices for this turn are here, the battle text says they're choosing */
static void watch_wait_acts(void)
{
    pump();
    if ((queued("act ", 0) >= 0 && queued("act ", 1) >= 0) || o.gone) return;
    o.watch_text = 1;
    winMsgOpenFight(watch_message("act ", -1), 1, 1);
    while (!(queued("act ", 0) >= 0 && queued("act ", 1) >= 0) && !o.gone) { pump(); _threadSwitch(); }
    winMsgCloseFight(1);
    o.watch_text = 0;
}

/* pad.cpp, each read: a spectator's game plays the turns it has waiting fast-forward (one that came in late, or slower
 * than the players' games): from two or more of a player's choices waiting, where a game that has kept up has one at
 * most, until none are */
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
        colo_log("online: spectating, %s\n", behind ? "catching up" : "caught up");
    }
    return behind;
}

/* pad.cpp: a spectator has no say on the choosing screen, whose first entry is the host's there */
int colo_online_blocks_pad(void) { return o.enabled && o.watching && o.on_picks; }

/* quickmoves.c: the choosing screen has a cursor, as this player's screen is their own (not a spectator's, whose screen
 * has the host's picks) */
int colo_online_pick_cursor(void) { return o.enabled && !o.watching && o.on_picks; }

/* GIVE IN: a trainer's way out, the actions fightMenu makes for the menu's last choice */
static int is_give_in(u32 kind) { return kind == 8 || kind == 0xA; }

static void check(u32 seen, u32 draws)
{
    if (seen != o.rng || draws != o.draws) {
        colo_log("online: the battles have parted (rng %08x/%08x, draws %u/%u)\n", seen, o.rng, draws, o.draws);
        put("desync");
        o.gone = 1;
    } else colo_log("online: CHECK agrees (rng %08x, draws %u)\n", seen, draws);
}

/* the other game's digest of the battle's state (its line's d=) against this one's at the same choice: one that
 * differs ends the battle as a CHECK that differs does. Both games' logs have their state (colo_digest_log) */
static void check_digest(const char* what, const char* line, const ColoDigest* ours)
{
    u32 theirs;
    if (!colo_digest_parse(line, &theirs)) return;   /* an older build's line */
    if (theirs != ours->hash) {
        colo_log("online: the battles have parted at %s: their state %08x, this game's %08x\n", what, theirs, ours->hash);
        colo_digest_log(ours, "here");
        if (!o.gone) put("desync");
        o.gone = 1;
    } else colo_log("online: state agrees at %s (%08x)\n", what, theirs);
}

/* the battle's state as this turn's choices begin: made once, by whichever trainer's choice the game asks first,
 * before either is made */
static void turn_digest(void)
{
    if (o.turn_digest_made) return;
    colo_digest_make(&o.turn_digest);
    colo_digest_log(&o.turn_digest, "act");
    o.turn_digest_made = 1;
}

/* the HP of every Pokemon out, for the log at each of this player's choices (the same line as host/xd/online.c's, for
 * comparing the two games' battles) */
extern gptr fightOutPokemonGetPokemonPtr(gptr pokemon);
static void log_hp(void)
{
    char text[160]; int at = 0;
    for (int side = 0; side < 2; side++)
        for (u32 slot = 0; slot < 2; slot++) {
            gptr fop = fightTrainerGetValidFightOutPokemonPtr(trainer_of(side), slot);
            gptr p = fop ? fightOutPokemonGetPokemonPtr(fop) : 0;
            if (p) at += snprintf(text + at, sizeof text - (size_t)at, " %d.%u:%u/%u/%u", side, slot,
                                  pokemonGetStatus(p, 0, 0x6E, 0) & 0xFFFF, pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF,
                                  pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF);
        }
    colo_log("online: out (side.slot:species/hp/max)%s\n", text);
}

/* in place of a GC hero's menu: 1 when the trainer is the other player's and the choice was applied, 0 to open
 * the menu here, 2 when the other player has gone */
static u32 lab_action(gptr trainer, gptr side);
static int lab_menu(int side);
static s32 lab_replace(gptr trainer);
static int script_on(void);
static s32 script_replace(gptr trainer);
void colo_online_action_local(gptr trainer);
void colo_online_irekae_local(gptr trainer, s32 result);

static u32 take_act(gptr trainer, int side);

u32 colo_online_action_remote(gptr trainer, gptr param)
{
    if (!o.enabled) return 0;
    if (o.sock < 0 && lab_menu(side_of(trainer))) {   /* (the lab's `menu S`: this trainer chooses in the game's own menu) */
        o.nrecords = 0; o.recording = 1; o.quiet++; choice_begins();
        return 0;
    }
    if (o.sock < 0) return lab_action(trainer, param);
    turn_digest();
    if (o.watching) {
        /* A spectator's game: both are the players' choices, taken in the order the host's game takes them, the host's
         * then the joiner's, once both have come (the game asks both trainers at once, each in a thread of its own) */
        int side = side_of(trainer);
        if (side == 0) {
            /* a replay a turn at a time: the turn plays once it's told to go on, the battle as it is meanwhile */
            while (colo_replay_wait_turn()) { pump(); _threadSwitch(); }
            /* under quiet, as the host's own choice is made in its menu: whatever making it draws, the battle's
             * stream doesn't see, in this game as in the host's */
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
        while (!o.watch_acted && !o.aborted) { pump(); _threadSwitch(); }
        o.watch_acted = 0;
        return take_act(trainer, 1);
    }
    if (side_of(trainer) == o.side) {
        log_hp(); o.nrecords = 0; o.recording = 1; o.quiet++; choice_begins();
        if (!script_on()) return 0;
        lab_action(trainer, param);
        colo_online_action_local(trainer);
        return 1;
    }
    /* the game asks both trainers at once, each in a thread of its own: the other player's choice goes in once
     * this one's is made, so that nothing here draws from the stream a menu has put aside */
    while (!o.local_done && !o.gone) { pump(); _threadSwitch(); }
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
static int lab_cpu(int side);
static int lab_menu(int side);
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
    check(rng, draws);
    check_digest("act", line, &o.turn_digest);
    if (!o.watching || side == 1) o.turn_digest_made = 0;   /* both choices are in: the next turn's state is the next */
    /* a Pokemon held to a move (Rollout, the second turn of Fly) has no menu: this is where the game gives it that
     * move, as it looks for who is to choose. The local menu does the same, under quiet, so this does too */
    o.quiet++;
    for (u32 slot = 0; slot < 2; slot++) {
        gptr pokemon = fightTrainerGetValidFightOutPokemonPtr(trainer, slot);
        if (pokemon) fightOutPokemonCheckFightActionSelect(pokemon, 1);
    }
    o.quiet--;
    const char* at = line + used;
    for (int i = 0; i < count; i++) {
        unsigned waza, slot, p2, p3, p4, p5, p6, p7, p8, p9; int n = 0;
        if (sscanf(at, "%u %u %u %u %u %u %u %u %u %u%n", &waza, &slot, &p2, &p3, &p4, &p5, &p6, &p7, &p8, &p9, &n) != 10) return 2;
        at += n;
        gptr pokemon = fightTrainerGetValidFightOutPokemonPtr(trainer, slot);
        if (!pokemon) continue;
        if (waza) fightOutPokemonCreateFightActionAttackWaza(pokemon, p2, p3, p4, p5, p6, p7, p8, p9);
        else fightOutPokemonCreateFightAction(pokemon, p2, p3, p4, p5, p6);
        if (!waza && is_give_in(p3)) o.gave_in = side;
        pokemonSetStatus(pokemon, 0, 0x120, 0, 0);
    }
    if (sscanf(at, "%u", &clock) == 1) clock_heard(clock);
    mega_heard(trainer, line);
    return 1;
}

/* after a local menu: what was chosen goes to the other game */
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

/* whether the game's own trainer chose (a story or Battle Mode foe's: Mega Evolution whenever it can), not a player
 * (the battle lab's cpu side is the trainer AI's: it does too) */
static int mega_auto(gptr out)
{
    gptr trainer = out ? fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, out) : 0;
    if (!trainer) return 0;
    if (o.enabled) return o.sock < 0 && lab_cpu(side_of(trainer));
    return fightTrainerIsGcHero(trainer) == 0;
}

static void note(gptr pokemon, const Choice* choice)
{
    if (!o.recording) return;
    Choice c = *choice;
    gptr trainer = trainer_of(o.side);
    c.slot = fightTrainerGetValidFightOutPokemonPtr(trainer, 0) == pokemon ? 0 : 1;
    /* a later choice for the same Pokemon replaces one it backed out of */
    for (int i = 0; i < o.nrecords; i++) if (o.records[i].slot == c.slot) { o.records[i] = c; return; }
    if (o.nrecords < MAX_RECORDS) o.records[o.nrecords++] = c;
}

void colo_online_note_waza(gptr pokemon, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6, u32 p7, u32 p8, u32 p9)
{
    { extern void colo_netcoop_note(gptr pokemon, int waza, const u32* a, int n); const u32 a_[] = { (u32)p2, (u32)p3, (u32)p4, (u32)p5, (u32)p6, (u32)p7, (u32)p8, (u32)p9 }; colo_netcoop_note(pokemon, 1, a_, 8); }
    Choice c = {1, 0, p2, p3, p4, p5, p6, p7, p8, p9};
    if (o.enabled && o.sock < 0 && getenv("COLO_TRAINER_LOG")) {
        gptr t = fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, pokemon);
        if (t && side_of(t) == 1) colo_log("battle lab: CPU slot %d move %u target %u\n",
            fightTrainerGetValidFightOutPokemonPtr(t, 0) == pokemon ? 0 : 1, p6, p7);
    }
    colo_gen6_mega_chosen(pokemon, 1, mega_auto(pokemon));
    colo_gen6_z_chosen(pokemon, 1, p6, mega_auto(pokemon));
    note(pokemon, &c);
}

void colo_online_note_action(gptr pokemon, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6)
{
    { extern void colo_netcoop_note(gptr pokemon, int waza, const u32* a, int n); const u32 a_[] = { (u32)p2, (u32)p3, (u32)p4, (u32)p5, (u32)p6 }; colo_netcoop_note(pokemon, 0, a_, 5); }
    Choice c = {0, 0, p2, p3, p4, p5, p6, 0, 0, 0};
    colo_gen6_mega_chosen(pokemon, 0, 0);
    colo_gen6_z_chosen(pokemon, 0, 0, 0);
    if (o.recording && is_give_in(p3)) o.gave_in = o.side;
    note(pokemon, &c);
}

/* fightTrainerSelectIrekaeFightPokemon: which Pokemon comes in. -2 when the trainer is this game's own, to choose
 * in its menu; otherwise the other player's choice */
s32 colo_online_irekae_remote(gptr trainer)
{
    { extern s32 colo_netcoop_irekae(gptr trainer); const s32 c = colo_netcoop_irekae(trainer); if (c != -2) return c; }
    if (!o.enabled) return -2;
    if (o.sock < 0) return lab_replace(trainer);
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
        check(rng, draws);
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
    check(rng, draws);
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

/* The battle lab, a test aid: COLO_BATTLE_LAB=FILE plays one battle as an online one is played, with both trainers'
 * choices read from FILE instead of from a menu and a launcher, and logs what happens in it (COLO_BATTLE_LOG's lines,
 * battlelog.c). It is how the later generations' moves, abilities and items are checked against Pokemon Showdown
 * (tools/battlelab). FILE has the launcher's config, start and member lines, then:
 *
 *   turn A B     what each trainer does in a turn: m1..m4 a move by its slot, s1..s6 a switch to that member of the
 *                trainer's party as it stands, - nothing (a Pokemon held to a move, which the game chooses for it);
 *                in a double battle one for each Pokemon out, by a comma (m1,m3), and a move's target after @: a
 *                foe by its slot (m1@1) or the partner (m1@a), else the one the game picks
 *   double       a double battle (the game's own, its battle type 1)
 *   cpu S        trainer S's choices are the game's trainer AI's (fightTrainerAiSelectFightAction), not turn lines
 *   menu S       trainer S chooses in the game's own menu (COLO_INPUT's presses, or whoever plays), not turn lines
 *   replace S N  who trainer S sends in after a faint, as s does
 *
 * Each trainer's turns and replacements are taken in order. */
enum { LAB_TURNS = 128, LAB_REPLACES = 16, LAB_CHOICE = 24 };
static struct {
    char turns[2][LAB_TURNS][LAB_CHOICE];
    int nturns[2], next_turn[2];
    int replaces[2][LAB_REPLACES];
    int nreplaces[2], next_replace[2];
    int cpu[2];   /* the trainer's choices are the game's own trainer AI's */
    int menu[2];  /* the trainer chooses in the game's own menu (COLO_INPUT's presses, or a player): a test aid for its screens */
} lab;
static int lab_cpu(int side) { return side >= 0 && side <= 1 && lab.cpu[side]; }
static int lab_menu(int side) { return side >= 0 && side <= 1 && lab.menu[side]; }

static void lab_load(const char* file)
{
    FILE* f = fopen(file, "r");
    if (!f) colo_fatal("battle lab: can't read %s\n", file);
    o.enabled = 1;
    o.sock = -1;
    make_buffers();
    char line[LINE];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0] || line[0] == '#') continue;
        char a[LAB_CHOICE], b[LAB_CHOICE];
        int side, member;
        if (!strcmp(line, "double")) o.rules.doubles = 1;
        else if (sscanf(line, "cpu %d", &side) == 1 && side >= 0 && side <= 1) lab.cpu[side] = 1;
        else if (sscanf(line, "menu %d", &side) == 1 && side >= 0 && side <= 1) lab.menu[side] = 1;
        else if (sscanf(line, "turn %23s %23s", a, b) == 2) {
            for (int s = 0; s < 2; s++)
                if (lab.nturns[s] < LAB_TURNS) snprintf(lab.turns[s][lab.nturns[s]++], LAB_CHOICE, "%s", s ? b : a);
        } else if (sscanf(line, "replace %d %d", &side, &member) == 2 && side >= 0 && side <= 1) {
            if (lab.nreplaces[side] < LAB_REPLACES) lab.replaces[side][lab.nreplaces[side]++] = member;
        } else take_line(line);
    }
    fclose(f);
    colo_log("battle lab: %s, %d and %d turns\n", file, lab.nturns[0], lab.nturns[1]);
}

/* COLO_ONLINE_SCRIPT=FILE, a test aid: in an online battle, this player's choices come from FILE's turn and replace
 * lines (the battle lab's, this player's side of them) instead of from the menus, and go to the other game as a
 * player's would. For proving that two games (two Colosseums, or Colosseum and XD) play one battle alike, choice by
 * chosen choice. */
static int scripted = -1;
static int script_on(void)
{
    if (scripted >= 0) return scripted;
    const char* file = getenv("COLO_ONLINE_SCRIPT");
    scripted = 0;
    if (!file) return 0;
    FILE* f = fopen(file, "r");
    if (!f) return 0;
    char line[LINE];
    while (fgets(line, sizeof line, f)) {
        char a[LAB_CHOICE], b[LAB_CHOICE];
        int side, member;
        if (sscanf(line, "turn %23s %23s", a, b) == 2) {
            for (int k = 0; k < 2; k++)
                if (lab.nturns[k] < LAB_TURNS) snprintf(lab.turns[k][lab.nturns[k]++], LAB_CHOICE, "%s", k ? b : a);
        } else if (sscanf(line, "replace %d %d", &side, &member) == 2 && side >= 0 && side <= 1) {
            if (lab.nreplaces[side] < LAB_REPLACES) lab.replaces[side][lab.nreplaces[side]++] = member;
        }
    }
    fclose(f);
    colo_log("online: this player's choices from %s, %d turns\n", file, lab.nturns[o.side]);
    return scripted = 1;
}

extern gptr fightTrainerGetStatus(gptr trainer, u32 slot, u32 field, u32 index);
extern gptr fightOutPokemonGetPokemonPtr(gptr pokemon);
extern u32 fightSeqSelectTarget(gptr pokemon, u32 move, gptr side, u32 a, u32 b, u32 c, s32 d);
extern u32 fightTargetGetTragetPtrToRelativeHostSideFightTargetId(u32 target, gptr side);
extern void fightOutPokemonInitFightActionBuff(gptr pokemon);

/* the party member a choice names (1 to 6), as fightMenu passes it */
static s32 lab_member(gptr trainer, int member)
{
    gptr pokemon = member >= 1 && member <= TEAM ? fightTrainerGetStatus(trainer, 0, 0x45, (u32)member - 1) : 0;
    return pokemon ? (s32)pokemonGetStatus(pokemon, 0, 0xCE, 0) : -1;
}

extern void fightTrainerAiSelectFightAction(gptr trainer, gptr param);
/* COLO_MODEL_TOUR=FILE (with COLO_BATTLE_LAB, Colosseum): a test aid that shows one model after another on side 0's
 * first Pokemon, a turn each, made again in place as a Mega Evolution's is (colo_gen6_remake_model), and writes each to
 * COLO_MODEL_TOUR_DIR/NNN-NAME.ppm as the next turn starts. FILE's lines: SPECIES FORM NAME (Colosseum's numbers; FORM
 * 0 its row's own model, else the 3DS games' form number of a form's model: colo_pack_form_model). */
extern u32 colo_pack_species_model(u32 species);
extern u32 colo_pack_form_model(u32 species, u32 form);
extern void colo_gen6_remake_model(gptr out);
extern void GXPC_CaptureNext(const char* path);
extern void GXPC_CaptureAfter(const char* path, int frames);
static struct { int on, n, at; u32 species[512], form[512]; char name[512][48]; gptr out; u32 model; } tour = { .on = -1 };
u32 colo_lab_tour_model(gptr out) { return tour.on > 0 && out && out == tour.out ? tour.model : 0; }
/* the toured Pokemon starts its move (Splash: the camera close on it), COLO_MODEL_TOUR_AFTER frames on (default 40) the
 * shot of the model it shows now (host/gen4.c) */
void colo_lab_tour_moved(gptr out)
{
    if (tour.on <= 0 || !out || out != tour.out || tour.at < 1 || tour.at > tour.n) return;
    const char* dir = getenv("COLO_MODEL_TOUR_DIR") ? getenv("COLO_MODEL_TOUR_DIR") : ".";
    int after = getenv("COLO_MODEL_TOUR_AFTER") ? atoi(getenv("COLO_MODEL_TOUR_AFTER")) : 40;
    char path[700];
    snprintf(path, sizeof path, "%s/%03d-%s.ppm", dir, tour.at, tour.name[tour.at - 1]);
    GXPC_CaptureAfter(path, after);
}
static void tour_turn(gptr trainer)
{
    if (tour.on < 0) {
        tour.on = 0;
        const char* file = getenv("COLO_MODEL_TOUR");
        FILE* f = file ? fopen(file, "r") : NULL;
        char line[160];
        while (f && tour.n < 512 && fgets(line, sizeof line, f)) {
            unsigned sp, fo; char nm[48];
            if (sscanf(line, "%u %u %47s", &sp, &fo, nm) == 3) { tour.species[tour.n] = sp; tour.form[tour.n] = fo; snprintf(tour.name[tour.n], 48, "%s", nm); tour.n++; }
        }
        if (f) fclose(f);
        tour.on = tour.n > 0;
        if (tour.on) colo_log("model tour: %d models\n", tour.n);
    }
    if (!tour.on) return;
    if (tour.at >= tour.n) { if (tour.at == tour.n) { colo_log("model tour: done\n"); tour.at++; } return; }
    gptr out = fightTrainerGetValidFightOutPokemonPtr(trainer, 0);
    u32 sp = tour.species[tour.at], fo = tour.form[tour.at];
    tour.out = out;
    tour.model = fo ? colo_pack_form_model(sp, fo) : colo_pack_species_model(sp);
    colo_log("model tour: %d %s (species %u form %u, model %u)\n", tour.at + 1, tour.name[tour.at], sp, fo, tour.model);
    if (tour.model && out) colo_gen6_remake_model(out);
    tour.at++;
}
static u32 lab_action(gptr trainer, gptr side)
{
    int s = side_of(trainer);
#if !COLO_XD
    if (s == 0) tour_turn(trainer);
#endif
    if (lab.cpu[s]) { fightTrainerAiSelectFightAction(trainer, side); colo_log("battle lab: side %d chose by the trainer AI\n", s); return 1; }
    const char* turn = lab.next_turn[s] < lab.nturns[s] ? lab.turns[s][lab.next_turn[s]++] : "m1";
    for (u32 slot = 0; slot < 2; slot++) {
        gptr pokemon = fightTrainerGetValidFightOutPokemonPtr(trainer, slot);
        if (!pokemon) continue;
        /* this Pokemon's choice: the slot-th of the turn's, by commas (the last for one past them) */
        char choice[LAB_CHOICE];
        const char* at = turn;
        for (u32 k = 0; k < slot && strchr(at, ','); k++) at = strchr(at, ',') + 1;
        snprintf(choice, sizeof choice, "%.*s", (int)strcspn(at, ","), at);
        if (!fightOutPokemonCheckFightActionSelect(pokemon, 1)) { colo_log("battle lab: side %d is held to its move\n", s); continue; }
        fightOutPokemonInitFightActionBuff(pokemon);
        if (choice[0] == 's') {
            s32 entry = lab_member(trainer, choice[1] - '0');
            colo_log("battle lab: side %d switches to member %c (entry %d)\n", s, choice[1], entry);
            fightOutPokemonCreateFightAction(pokemon, 0, 9, 0, 0x80375D30u, (u32)entry);
        } else {
            u32 k = choice[0] == 'm' && choice[1] >= '1' && choice[1] <= '4' ? (u32)(choice[1] - '1') : 0;
            u32 move = pokemonGetStatus(fightOutPokemonGetPokemonPtr(pokemon), 0, 0x7F, k) & 0xFFFF;
            gptr aim = fightSeqSelectTarget(pokemon, move, side, 0, 1, 0, -1);
            const char* named = strchr(choice, '@');
            if (named && named[1] == 'a') aim = fightTrainerGetValidFightOutPokemonPtr(trainer, 1 - slot);
            else if (named) aim = fightTrainerGetValidFightOutPokemonPtr(trainer_of(1 - s), (u32)(named[1] - '0') & 1);
            u32 target = fightTargetGetTragetPtrToRelativeHostSideFightTargetId(aim, side);
            if (strchr(choice, '!')) colo_gen6_mega_armed(pokemon, 1);   /* (m1!: and Mega Evolves) */
            if (strchr(choice, '*')) colo_gen6_z_armed(pokemon, 1);      /* (m1*: as a Z-Move) */
            colo_log("battle lab: side %d slot %u uses move %u (slot %u) at %s%s\n", s, slot, move, k + 1, named ? named + 1 : "the game's pick",
                     strchr(choice, '!') ? ", Mega Evolving" : "");
            fightOutPokemonCreateFightActionAttackWaza(pokemon, 0, 0x13, 0, 0x80375CA8u, move, target, k, 0);
        }
        pokemonSetStatus(pokemon, 0, 0x120, 0, 0);
    }
    return 1;
}

/* COLO_ONLINE_SCRIPT's replace lines, or with none left (or 0) the first member of the party that can fight */
extern u32 fightPokemonCheckFightOut(gptr pokemon);
extern gptr fightTrainerCheckFightPokemonFightOut(gptr trainer, gptr pokemon);
static s32 script_replace(gptr trainer)
{
    int s = side_of(trainer);
    int member = lab.next_replace[s] < lab.nreplaces[s] ? lab.replaces[s][lab.next_replace[s]++] : 0;
    for (int m = member ? member : 1; m <= TEAM; m++) {
        gptr pokemon = fightTrainerGetStatus(trainer, 0, 0x45, (u32)m - 1);
        /* (one that can fight, and isn't out already: a double battle's other Pokemon) */
        if (!member && (!pokemon || (u8)fightPokemonCheckFightOut(pokemon) == 0 || fightTrainerCheckFightPokemonFightOut(trainer, pokemon))) continue;
        s32 entry = lab_member(trainer, m);
        colo_log("online: script: send in member %d (entry %d)\n", m, entry);
        return entry;
    }
    return -1;
}

static s32 lab_replace(gptr trainer)
{
    int s = side_of(trainer);
    int member = lab.next_replace[s] < lab.nreplaces[s] ? lab.replaces[s][lab.next_replace[s]++] : 0;
    for (int m = member ? member : 1; m <= TEAM; m++) {
        s32 entry = lab_member(trainer, m);
        if (entry >= 0 || member) { colo_log("battle lab: side %d sends in member %d (entry %d)\n", s, m, entry); return entry; }
    }
    return -1;
}
