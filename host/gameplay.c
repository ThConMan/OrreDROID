/* Gameplay options from the launcher's Gameplay and Controls settings, each an environment variable and each off unless
 * set: without them the game plays as it always has. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

static int env_on(const char* name)
{
    const char* e = getenv(name);
    return e && *e && strcmp(e, "0") != 0;
}

/* Infinite TMs (COLO_INFINITE_TMS=1), both games: teaching a TM doesn't use it up, as in later games. Once a Pokemon
 * has learned a TM's move, the game's use of it says how many to take from the bag: one for a TM, none for an HM
 * (Colosseum's itemFieldUseTM, the item table's use function for every TM and HM; XD's menuUseItemSkill).
 * patches/series/270-infinite-tms.patch and series-xd/400-xd-infinite-tms.patch ask colo_infinite_tms() there, so a
 * TM is kept as an HM is. A TM is still sold, tossed and given as before. In XD it also makes Agate Village's Move
 * Tutor teach each of her moves any number of times, without her question that a move is taught only once: which
 * moves she offers is still the story's (series-xd/403-xd-tutor-repeat.patch). */
int colo_infinite_tms(void)
{
    static int on = -1;
    if (on < 0) { on = env_on("COLO_INFINITE_TMS"); if (on) colo_log("gameplay: infinite TMs\n"); }
    return on;
}

/* Exp All (COLO_EXP_ALL), both games: the Pokemon that battled get their EXP just as in the original game, and the rest
 * of the party a share of it too, while the held EXP. SHARE keeps doing what it does in the original game, and the EXP
 * shows as Pokemon Scarlet and Violet show it, in one panel for the party (host/exppanel.c). COLO_EXP_ALL says how big
 * that share is, as a fraction: "0.50" is half, "1.00" all of it (1 is half); 0 or unset, off.
 *
 * Off, the game's own: E = the knocked-out Pokemon's base EXP x its level / 7, split among the Pokemon that battled it,
 * or half of it among them and half among those holding an EXP. SHARE (item 0x19) when any do (Colosseum's wsCmd23,
 * XD's WS_GET_EXP), each with its message, its bar, and "grew to Lv. N!" with the stat boxes at each level.
 *
 * On, each Pokemon that battled the one knocked out gets the game's own amount, unchanged (E split among them, and a
 * holder's share on top). Every other Pokemon in the party gets the share of what one of them gets with no EXP. SHARE
 * held (E split among those that battled, or the whole E when none of them is left to get it), rounded down, at least
 * 1; and a holder of an EXP. SHARE among them its holder's share from the game on top. So in a double battle with both
 * of them battling, half gives the rest a quarter of E each. (X and Y's Exp. Share is not this: there each Pokemon that
 * battled gets the whole of E, not split, so in Colosseum's double battles they would get twice the game's own.) What
 * the game does with it stays its own: a fainted Pokemon or one at level 100 gets nothing (the game skips it first);
 * the trainer battle's, a traded Pokemon's and the Lucky Egg's 1.5x each still count; every Pokemon given EXP also gets
 * the knocked-out one's effort values, as in X and Y; and a Shadow Pokemon stores its EXP for when it is purified, as
 * it would in battle (four fifths of it in both games: patches/series/923-shadow-exp-as-xd.patch gives Colosseum XD's
 * rule), shown nowhere, as before.
 *
 * patches/series/271-exp-all.patch and series-xd/401-xd-exp-all.patch go through the party four times: the Pokemon that
 * battled, then the rest, noting each one's EXP (colo_exp_all_note: nothing given yet); then, the panel shown, the same
 * two again, giving it as the game does, its levels one at a time, without its messages, bars, "grew to" lines or stat
 * boxes: the level-up's script is run from its move check on (colo_exp_all_levelup), so a move to learn is still
 * offered. A battle that gives no EXP (Battle mode's, online ones) never gets here. COLO_EXP_LOG=1 logs each award, with
 * the option off too. */
extern void colo_exp_panel_begin(void);
extern void colo_exp_panel_note(gptr fp, u32 gain);
extern void colo_exp_panel_show(u32 fanfare, int show_stats);
extern void colo_exp_panel_levelup(gptr fp);

/* the rest of the party's share, in percent of what a Pokemon that battled gets: 0 (off) or 1 to 100. COLO_EXP_ALL is
 * that share as a fraction (the launcher's slider: "0.05" to "1.00"), or 1 for half (a launcher from before the
 * slider), "half", "quarter" or "full". */
static int share = -1;
void colo_exp_all_rules_changed(void) { share = -1; }   /* online co-op's host's came (host/netcoop.c): read again */
static int exp_all_share(void)
{
    if (share < 0) {
        const char* e = getenv("COLO_EXP_ALL");
        share = 0;
        if (env_on("COLO_EXP_ALL")) {
            if (!strcmp(e, "full")) share = 100;
            else if (!strcmp(e, "quarter")) share = 25;
            else if (strchr(e, '.')) {
                /* by hand, not strtod, which reads "0,50" in a locale with a decimal comma */
                const char* d = e;
                int whole = 0, hundredths = 0, places = 0;
                while (*d >= '0' && *d <= '9') whole = whole * 10 + (*d++ - '0');
                if (*d == '.') for (d++; *d >= '0' && *d <= '9' && places < 2; d++, places++) hundredths = hundredths * 10 + (*d - '0');
                if (places == 1) hundredths *= 10;
                share = whole > 1 ? 100 : whole * 100 + hundredths;
            }
            else share = 50;   /* 1, "half", or anything else */
            if (share > 100) share = 100;
            if (share < 0) share = 0;
        }
        if (share) colo_log("gameplay: Exp All, the rest of the party gets %d%%\n", share);
    }
    return share;
}
static int exp_all_on(void) { return exp_all_share() != 0; }

static int exp_log(void)
{
    static int log = -1;
    if (log < 0) log = env_on("COLO_EXP_LOG");
    return log;
}

enum { NOTED = 12 };
static gptr noted[NOTED];    /* this knockout's Pokemon given EXP (their battle Pokemon), from the noting passes */
static int n_noted, shown, levelup_ok;
static gptr current_fp;      /* the battle Pokemon currently being given EXP in pass 2/3 */
static u32 levelup_fanfare;  /* the level-up script's fanfare (the panel plays it) */

static int was_noted(gptr fp) { for (int i = 0; i < n_noted; i++) if (noted[i] == fp) return 1; return 0; }

/* the level-up's script: as the game has it, or with Exp All from its move check on (its fanfare, "grew to Lv. N!", the
 * wait and the old two-page stat boxes left out: the panel shows the level and its stat gains), as how far into it to
 * start: play_fanfare (1 + a 16-bit ID), print_message (1 + a 32-bit ID), wait_message (1 + 16 bits),
 * show_level_up_stats (1), then check_learn_move. In both games: 55 04 CA, 10 00 00 75 35, 12 00 00, ... (Colosseum);
 * 56 03 C7, 11 00 00 4E 26, 13 00 00, ... (XD). */
#if COLO_XD
enum { MSG_GREW = 0x4E26 };
#else
enum { MSG_GREW = 0x7535 };
#endif
static int levelup_script_ok(const u8* script)
{
    if (!script) return 0;
    static int checked = -1;
    if (checked < 0) {
        checked = ((u32)script[4] << 24 | (u32)script[5] << 16 | (u32)script[6] << 8 | script[7]) == MSG_GREW;
        colo_log("gameplay: the level-up script %s: %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x\n",
                 checked ? "starts as expected" : "is not as expected, so it runs whole", script[0], script[1], script[2],
                 script[3], script[4], script[5], script[6], script[7], script[8], script[9], script[10]);
    }
    return checked;
}

/* the award's passes over the party: 1, the game's own, or 4 with Exp All (noting those that battled and the rest,
 * then giving it to each, in that order); and a knockout's award beginning, with the game's level-up script */
int colo_exp_all_passes(void) { return exp_all_on() ? 4 : 1; }
void colo_exp_all_begin(const u8* levelup)
{
    n_noted = 0; shown = 0; current_fp = 0;
    colo_exp_panel_begin();
    levelup_fanfare = levelup ? (u32)levelup[1] << 8 | levelup[2] : 0;   /* its play_fanfare's music */
    levelup_ok = exp_all_on() && levelup_script_ok(levelup);
}

u32 colo_exp_all_levelup_skip(const u8* script)
{
    if (!exp_all_on() || !levelup_script_ok(script)) return 0;
    colo_exp_panel_levelup(current_fp);
    return 12;
}

/* a party Pokemon's EXP from a knockout before the game's multipliers, in pass `pass`: game the game's own amount,
 * each what each Pokemon that battled gets with no EXP. SHARE held (E split among them; the whole E when none is left
 * to get it), battled whether this one battled it, held what the game gives it for holding an EXP. SHARE (0 when it
 * holds none), fp its battle Pokemon. 0 leaves it out of this pass. */
u32 colo_exp_all_gain(u32 game, u32 each, s32 battled, u32 held, s32 pass, s32 slot, gptr fp)
{
    u32 gain = game;
    if (exp_all_on()) {
        gain = 0;
        if (((pass & 1) == 0) == (battled != 0)) {
            if (battled) {
                gain = game;   /* the game's own, unchanged */
            } else {
                gain = each * (u32)exp_all_share() / 100;
                if (gain == 0) gain = 1;
                gain += held;
            }
        }
        if (pass >= 2) {
            /* giving it: the panel first, once; then only to those noted (not a Shadow Pokemon's, stored already) */
            if (!shown) {
                shown = 1;
                colo_exp_panel_show(levelup_fanfare, levelup_ok);
            }
            if (!was_noted(fp)) gain = 0;
            if (gain) current_fp = fp;
            return gain;
        }
    }
    if (exp_log() && (gain || !exp_all_on()))
        colo_log("exp all %d%%: party %d %s%s: game's %u, gets %u (each that battled %u)\n", exp_all_share(), (int)slot,
                 battled ? "battled" : "bench", held ? " holding EXP. SHARE" : "", game, gain, each);
    return gain;
}

/* with Exp All, while noting: this Pokemon's EXP (after the game's multipliers) goes in the panel, and the award goes on
 * to the next (1); 0: the game gives it now */
s32 colo_exp_all_note(gptr fp, u32 gain, s32 pass)
{
    if (!exp_all_on() || pass >= 2) return 0;
    if (n_noted < NOTED) noted[n_noted++] = fp;
    colo_exp_panel_note(fp, gain);
    return 1;
}

/* the game's own message for a Pokemon's EXP (1), or none (0, Exp All: the panel showed it) */
s32 colo_exp_all_says(void) { return !exp_all_on(); }
/* the battle boxes' EXP bars filling (1), or not (0, Exp All: the panel showed them; the boxes are only brought up to date) */
s32 colo_exp_all_bars(void) { return !exp_all_on(); }

#if !COLO_XD
/* C-Stick as the Control Stick (COLO_CSTICK_MOVE=1): in Pokemon XD the C-Stick walks and moves menu cursors as the
 * Control Stick does, so the game can be played with one hand; this makes Colosseum do the same. Colosseum reads the
 * C-Stick in a few places of its own: the PDA, where it spins what is shown (pda_80042658_Spin, pdaModelViewerControl),
 * and debug screens (the debug camera, the move viewer, the battle's "secret" menus). There it stays the C-Stick.
 *
 * The pad (host/pad.cpp's PADRead) gives the game the C-Stick's position as the Control Stick's while the Control
 * Stick is inside the game's dead zone and colo_cstick_as_stick() says so: the option is on and the game hasn't read
 * the C-Stick (GSinputGetRightStickXData or YData, wrapped here) in the last half second or so of pad reads. So the
 * field, the menus, the bag, the PC, shops and battles take it as the stick, and a screen that spins with the C-Stick
 * still spins. A screen reads the C-Stick on each of its frames, so it is known by its first. */
extern u32 colo_pad_reads(void);   /* host/testpad.c: how many times the game has read the pad */
enum { CSTICK_QUIET_READS = 30 };
static u32 cstick_read_at;
static int cstick_ever_read;

static int cstick_on(void)
{
    static int on = -1;
    if (on < 0) { on = env_on("COLO_CSTICK_MOVE"); if (on) colo_log("gameplay: C-Stick as the Control Stick\n"); }
    return on;
}

static void cstick_read(void* from)
{
    if (!cstick_on()) return;
    static int logs;
    if ((!cstick_ever_read || colo_pad_reads() - cstick_read_at > CSTICK_QUIET_READS) && logs < 40) {
        extern void colo_print_addr(void* a);
        logs++;
        colo_log("gameplay: the game reads the C-Stick (pad read %u), so it stays the C-Stick: from ", colo_pad_reads());
        colo_print_addr(from);
    }
    cstick_read_at = colo_pad_reads();
    cstick_ever_read = 1;
}

s8 __real_GSinputGetRightStickXData(s32 id, s32 filtered);
s8 __wrap_GSinputGetRightStickXData(s32 id, s32 filtered)
{
    cstick_read(__builtin_return_address(0));
    return __real_GSinputGetRightStickXData(id, filtered);
}
s8 __real_GSinputGetRightStickYData(s32 id, s32 filtered);
s8 __wrap_GSinputGetRightStickYData(s32 id, s32 filtered)
{
    cstick_read(__builtin_return_address(0));
    return __real_GSinputGetRightStickYData(id, filtered);
}

int colo_cstick_as_stick(void)
{
    return cstick_on() && (!cstick_ever_read || colo_pad_reads() - cstick_read_at > CSTICK_QUIET_READS);
}
#endif
