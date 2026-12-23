/* Generation 4's battle rules, exactly: the port's own part of the Battle rules setting (host/mechanics.c loads which
 * generation's rules are on). Colosseum's engine is Ruby and Sapphire's, so under Generation 4's rules what changed
 * since then is done here, in place of the game's own:
 *
 *   - damage: Diamond, Pearl and Platinum's formula, step for step, rounding where those games round
 *     (colo_gen4_calc_damage, from Pokemon Showdown's damage calculator, @smogon/calc's mechanics/gen4.ts, MIT);
 *   - move effects past the game's 214 (colo_effect_script) and the script commands they use, opcode 0xFF
 *     (colo_ws_extended), which the game's dispatch table, 255 long, never reaches.
 *
 * The game asks these through patches/series/62-gen4-engine.patch. Without Generation 4's rules nothing here changes
 * what the game does: colo_gen4_rules() is 0, and the effect table and dispatch are the game's.
 *
 * XD (COLO_XD) has all of it, from this one copy: the game asks through patches/series-xd/20-xd-gen4-rules.patch and
 * 180-xd-gen4-effects.patch, and what differs between the two games' battle script engines (their scripts', tables' and
 * battle RAM's addresses, the script commands' opcodes, message ids, condition ids, the names of their functions) is
 * host/gen4_game.h's. XD numbers the port's effects on from its own 218 (host/xd/packs.c) and its Diamond and Pearl
 * items past its key items (GAME_NEW_ITEM). XD's Shadow moves keep XD's own damage, critical hits and hit rate.
 *
 * Numbers here are the game's: types (TYPE_*), abilities (1 to 77 as in Ruby and Sapphire, Air Lock 77; 78 to 123 as
 * Generation 4 numbers them, and its Tangled Feet, 77 there, at 124), hold effects (Ruby and Sapphire's, then the port's for Generation 4's items, HOLD_* from 100), moves
 * (MOVE_*: 1 to 354 as in Ruby and Sapphire, Generation 4's at their number + 3) and species (the game's rows: 1 to 251
 * by National Pokedex number, Ruby and Sapphire's after 276 in their own order, Generation 4's at their number + 26). */
#include "colo.h"
#include "tmbag.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gen4_hold.h"
/* each item a Pokemon can hold, as Platinum has it (gen4_items.h, from its item data) */
typedef struct { u16 item; s16 new_index; u8 hold, param, fling, fling_effect, gift_power, gift_type, pluck; u16 price, coupons; } G4Item;   /* coupons: XD's exchange price, 0 for none */
#include "gen4_items.h"
#include "gen6_items.h"
#include "gen6_moves_data.h"   /* generations 5 and 6's moves, as Showdown's data has them (host/gen6_moves.inc) */
#include "gen6_abilities_text.h"   /* and their abilities' numbers and battle text (host/gen6_abilities.inc) */
#include "gen6_moves.h"   /* the moves' script commands and battle text (host/gen6_moves.inc, at the end) */
#include "gen7_moves.h"   /* generation 7's (host/gen7_moves.inc, at the end) */
#include "gen6_mega_text.h"   /* Mega Evolution's battle text (host/gen6_mega.inc, at the end) */
#include "mechanics.h"
extern u16 fightOutPokemonGetSoubiItemDataId(gptr pokemon);
extern u8 fightOutPokemonIsUseHensinBuff(gptr pokemon);
extern void fightOutPokemonSetHensinPokemonStatusId(gptr pokemon, u32 a, u32 b, u32 c);
int colo_gen4_item_suppressed(gptr out);
#if COLO_XD   /* (XD's return a bool or a u8: their upper bits are no one's) */
extern u8 fightWazaIsHit(gptr waza);
#else
extern u32 fightWazaIsHit(gptr waza);
#endif
extern void pokemonSetStatus(gptr object, u32 a, u32 field, u32 index, u32 value);
#if COLO_XD
extern u16 fightTargetGetTragetPtrToRelativeHostSideFightTargetId(gptr pokemon, u32 target);
#else
extern u32 fightTargetGetTragetPtrToRelativeHostSideFightTargetId(gptr pokemon, u32 target);
#endif

/* ---- the game's ---- */
extern u32 colo_mechanics_generation(void);
extern u32 colo_move_category(u32 move, u32 type);
#if COLO_XD
/* XD: the battle draws from colo_fight_HSD_Rand (host/xd/fightrand.c), as the game's own battle units do */
extern u32 colo_fight_HSD_Rand(void);
#define GSrand() ((u16)colo_fight_HSD_Rand())
#else
extern u16 GSrand(void);
#endif
extern gptr fightTargetGetPtrAsNowFightType(u32 kind, u32 index);
extern u16 fightOutPokemonGetUseWazaDataId(gptr pokemon);
extern u32 pokemonGetStatus(gptr object, u32 id, u32 field, u32 index);
extern u32 wazaGetStatus(gptr waza, u32 move, u32 field, u32 index);
extern void wazaSetStatus(gptr waza, u32 move, u32 field, u32 index, u32 value);
extern u16 fightOutPokemonGetZokuseiDataId(gptr pokemon, u8 slot);
extern u16 fightOutPokemonGetTokuseiDataId(gptr pokemon);
#if COLO_XD
extern u16 fightOutPokemonGetSoubiItemSoubiDataId(gptr pokemon);
#else
extern u32 fightOutPokemonGetSoubiItemSoubiDataId(gptr pokemon);
#endif
extern u16 figthOutPokemonGetSoubiItemBuff(gptr pokemon);
extern u16 figthOutPokemonGetPokemonDataId(gptr pokemon);
extern u8 figthOutPokemonGetLevel(gptr pokemon);
extern gptr fightOutPokemonGetPokemonPtr(gptr pokemon);
#if COLO_XD
extern u8 fightOutPokemonIsJoutaiDataId(gptr pokemon, u32 joutai);
#define fightOutPokemonIsPokemonJoutaiDataId(pokemon, joutai) ((s16)fightOutPokemonIsJoutaiDataId((pokemon), (joutai)))
extern u8 fightOutPokemonIsJoutaiNormal(gptr pokemon);
#else
extern s16 fightOutPokemonIsPokemonJoutaiDataId(gptr pokemon, u32 joutai);
extern u32 fightOutPokemonIsJoutaiNormal(gptr pokemon);
#endif
extern s32 fightFloorGetNowTenkouDataId(gptr floor, u32 abilities);
#if COLO_XD
extern u8 tenkouDataBiosGetSolarFlag(u32 weather);
extern u8 fightSideIsJoutaiDataId(gptr side, u32 joutai);
#else
extern u32 tenkouDataBiosGetSolarFlag(u16 weather);
extern u32 fightSideIsJoutaiDataId(gptr side, u32 joutai);
#endif
extern u32 fightAbicntDoKakeWaru(u16 stage, u32 value);
extern u16 zokuseiGetWazaJoutai(u16 attack, u16 defend);
extern u16 fightFloorCheckFightOutPokemonPtrAryJoutaiDataId(gptr floor, u16 joutai);
extern u16 fightFloorCheckFightOutPokemonPtrAryPokemonTokuseiDataId(gptr floor, u32 ability, u32 a, u32 b);
extern s32 fightFloorGetStatus(gptr floor, u32 a, u32 field, u32 index);
extern u16 fightFloorGetValidFightOutPokemonCount(u32 floor, u8 alive, gptr pokemon, u8 side);
#if COLO_XD
extern u8 fightOutPokemonCheckFightOut(gptr pokemon);
extern u8 fightOutPokemonCheckFightActionSelect(gptr pokemon, u8 create);
#else
extern u32 fightOutPokemonCheckFightOut(gptr pokemon);
extern u32 fightOutPokemonCheckFightActionSelect(gptr pokemon, u32 create);
#endif
extern u16 fightOutPokemonIsJoutaiKie(gptr pokemon);   /* (Instruct and Dancer: host/gen7_moves.inc, gen7_abilities.inc) */
extern const u8 colo_gen4_move_flags[];
extern const u32 colo_gen4_move_count;

#include "gen4_game.h"   /* what differs between the two games: the battle script engine's addresses, names, ids */
/* A later generation's move is the game's move at its own number + NEW_MOVE: past Colosseum's 355-357 (its unnamed
 * move, Shadow Rush and "????"), and in XD past its Shadow moves (355-374). The rules (host/mechanics.c) and
 * colo_gen4_move_flags count them Colosseum's way; colo_rules_move turns the game's number into theirs. */
#if COLO_XD
#define NEW_MOVE 20
#define NEW_SPECIES 28   /* (a later generation's Pokemon: + 26 in Colosseum, + 28 in XD, past its rows 413 and 414) */
#else
#define NEW_MOVE 3
#define NEW_SPECIES 26
#endif

enum { TYPE_NORMAL, TYPE_FIGHTING, TYPE_FLYING, TYPE_POISON, TYPE_GROUND, TYPE_ROCK, TYPE_BUG, TYPE_GHOST, TYPE_STEEL,
       TYPE_MYSTERY, TYPE_FIRE, TYPE_WATER, TYPE_GRASS, TYPE_ELECTRIC, TYPE_PSYCHIC, TYPE_ICE, TYPE_DRAGON, TYPE_DARK,
       TYPE_NONE = 0xFF };
enum { WEATHER_SUN = 1, WEATHER_RAIN = 2, WEATHER_SANDSTORM = 3, WEATHER_HAIL = 4 };
enum { PHYSICAL = 1, SPECIAL = 2 };
/* abilities */
enum { AB_BATTLE_ARMOR = 4, AB_FLASH_FIRE = 18, AB_WONDER_GUARD = 25, AB_LEVITATE = 26, AB_HUGE_POWER = 37, AB_THICK_FAT = 47, AB_HUSTLE = 55, AB_PLUS = 57,
       AB_MINUS = 58, AB_GUTS = 62, AB_MARVEL_SCALE = 63, AB_OVERGROW = 65, AB_BLAZE, AB_TORRENT, AB_SWARM,
       AB_PURE_POWER = 74, AB_SHELL_ARMOR = 75,
       AB_RIVALRY = 79, AB_HEATPROOF = 85, AB_SIMPLE = 86, AB_DRY_SKIN = 87, AB_IRON_FIST = 89, AB_ADAPTABILITY = 91,
       AB_SOLAR_POWER = 94, AB_SNIPER = 97, AB_TECHNICIAN = 101, AB_UNAWARE = 109, AB_TINTED_LENS = 110,
       AB_FILTER = 111, AB_SLOW_START = 112, AB_SOLID_ROCK = 116, AB_RECKLESS = 120, AB_FLOWER_GIFT = 122,
       AB_NORMALIZE = 96, AB_NO_GUARD = 99, AB_MOLD_BREAKER = 104, AB_SUPER_LUCK = 105, AB_SCRAPPY = 113 };
/* species, the game's rows */
enum { SP_PIKACHU = 25, SP_CUBONE = 104, SP_MAROWAK = 105, SP_DITTO = 132, SP_CLAMPERL = 373, SP_LATIAS = 407,
       SP_LATIOS = 408, SP_DIALGA = 483 + NEW_SPECIES, SP_PALKIA = 484 + NEW_SPECIES, SP_GIRATINA = 487 + NEW_SPECIES,
       SP_MAROWAK_ALOLA = 765 + NEW_SPECIES /* (a form's own row: the launcher's generation 6 file, 722 on) */ };
enum { MOVE_LAST_RESORT_ = 387 + NEW_MOVE };
enum { MOVE_GYRO_BALL = 360 + NEW_MOVE, MOVE_BRINE = 362 + NEW_MOVE, MOVE_PAYBACK = 371 + NEW_MOVE, MOVE_ASSURANCE = 372 + NEW_MOVE,
       MOVE_TRUMP_CARD = 376 + NEW_MOVE, MOVE_WRING_OUT = 378 + NEW_MOVE, MOVE_PUNISHMENT = 386 + NEW_MOVE, MOVE_LAST_RESORT = 387 + NEW_MOVE,
       MOVE_JUDGMENT = 449 + NEW_MOVE, MOVE_CRUSH_GRIP = 462 + NEW_MOVE };
enum { MOVE_EXPLOSION_EFFECT = 7, MOVE_BRICK_BREAK_EFFECT = 186, MOVE_SOLAR_BEAM = 76, MOVE_STRUGGLE = 165, MOVE_SHADOW_RUSH = 356, MOVE_FACADE = 263 };
enum { FLAG_PUNCH = 1, FLAG_RECOIL = 2, FLAG_SOUND = 4, FLAG_CONTACT = 8 };
/* the game's conditions ("joutai") used here */
enum { J_BURN = 6, J_FORESIGHT = 0x19, J_INGRAIN = 0x25, J_CHARGE = 0x24, J_HELPING_HAND = 0x32, J_MUD_SPORT = 0x38, J_WATER_SPORT = 0x39, J_FLASH_FIRE = 0x3A,
       J_REFLECT = 0x48, J_LIGHT_SCREEN = 0x49 };
enum { AISYOU_SUPER = 0x41, AISYOU_NOT_VERY = 0x42, AISYOU_NONE = 0x43 };

int colo_gen4_rules(void) { return colo_mechanics_generation() >= 4; }

/* One past the last item number the game has: its own items, then Diamond and Pearl's (GAME_NEW_ITEM on) and
 * generation 6's right after them (gen6_items.h), which have rows only under their rules (colo_gen4_item_row). `all`:
 * past every item the port can add, whatever the rules. For lookups that go through every item (host/tmnames.c's,
 * host/itemsprites.c's), so they reach the last one in both games without a number of their own. */
_Static_assert(G6_FIRST_ITEM == FIRST_NEW_ITEM + NEW_ITEMS, "generation 6's items follow Diamond and Pearl's");
_Static_assert(G6_MINT_ROW <= G6_LOW_ROWS && BALL_DOC - BALL_NAME == 0x100,
               "the rows before the mints' have text keys 0x400 and 0x500 past them, short of the Game Corner balls' (host/tmbag.h)");
u32 colo_item_end(int all)
{
    return all || colo_gen4_rules() ? GAME_NEW_ITEM + NEW_ITEMS + G6_NEW_ITEMS : GAME_NEW_ITEM;
}

/* The end of a turn in generation 5 and 6's order (with their moves, M_MOVES): each effect for every Pokemon before the
 * next effect, where Platinum's and the game's go Pokemon by Pokemon (Pokemon Showdown's residual order, gen 6). Both
 * games' turn ends (fightSeqTurnEnd, XD's fightSeqTurnCheck) then run one pass of a piece of their own for each part in
 * order (colo_turn_end_kind: the field's, each Pokemon's, Future Sight's or Perish Song's), and each block of those runs
 * only in its part's pass (colo_turn_end_part). Outside the passes, and under other rules, every block runs where it is.
 * Within a part the Pokemon go by Speed, and in TP_RESIDUAL and TP_LATE each does its few effects in turn, as Showdown
 * sorts by Speed before an effect's sub-order (Sea of Fire, Grassy Terrain, Shed Skin, Leftovers: 5; Uproar, Speed
 * Boost, Bad Dreams, Harvest, Moody, Pickup, the Orbs: 28). The game's numbers: series 87 and XD 420. */
enum {
    TP_ALL, TP_WEATHER, TP_FUTURE, TP_WISH, TP_RESIDUAL, TP_AQUA_RING, TP_INGRAIN, TP_LEECH_SEED, TP_POISON, TP_BURN,
    TP_NIGHTMARE, TP_CURSE, TP_BIND, TP_TAUNT, TP_ENCORE, TP_DISABLE, TP_MAGNET_RISE, TP_TELEKINESIS, TP_HEAL_BLOCK,
    TP_EMBARGO, TP_YAWN, TP_PERISH, TP_SIDES, TP_FIELD, TP_LATE, TP_COUNT
};
enum { TK_FIELD, TK_BATTLERS, TK_FUTURE, TK_PERISH };
static int s_turn_part;
int colo_turn_end_by_effect(void) { return colo_mechanic(M_MOVES); }
int colo_turn_end_part(int part) { return !colo_turn_end_by_effect() || s_turn_part == part; }
void colo_turn_end_set(int part) { s_turn_part = part > TP_ALL && part < TP_COUNT ? part : TP_ALL; }
int colo_turn_end_parts(void) { return TP_COUNT; }
int colo_turn_end_kind(int part)
{
    switch (part) {
    case TP_WEATHER: case TP_WISH: case TP_TELEKINESIS: case TP_SIDES: case TP_FIELD: return TK_FIELD;
    case TP_FUTURE: return TK_FUTURE;
    case TP_PERISH: return TK_PERISH;
    default: return TK_BATTLERS;
    }
}

int colo_gen6_item(const void* battler, u32 which);   /* (generation 6's held items, below) */
enum { G6_ASSAULT_VEST_4 = 1, G6_EVIOLITE_4 = 2 };
static int can_evolve(u32 species);
#define can_evolve_4 can_evolve
static int log_on = -1;
static int logging(void)
{
    if (log_on < 0) log_on = getenv("COLO_MECHANICS_LOG") && !strcmp(getenv("COLO_MECHANICS_LOG"), "1");
    return log_on;
}

#if COLO_XD
extern u32 colo_rules_move(u32 move);
extern u32 wazaCheckDarkWaza(u32 move);
static u32 g6_move_flag_bits(u32 move);   /* (host/gen6_moves.inc: generations 5 and 6's moves' punch, recoil, sound and contact) */
static int g6z_no_contact(u32 move);
static u32 move_flags(u32 move) { u32 own = g6_move_flag_bits(move), z = g6z_no_contact(move); move = colo_rules_move(move); return (own | (move < colo_gen4_move_count ? colo_gen4_move_flags[move] : 0)) & ~(z ? FLAG_CONTACT : 0u); }
/* XD's Shadow moves keep XD's own damage, critical hits and hit rate: no generation has them */
static int shadow_move(u32 move) { return (wazaCheckDarkWaza(move & 0xFFFF) & 0xFF) == 1; }
static int shadow_move_used(void) { return shadow_move(fightOutPokemonGetUseWazaDataId(fightTargetGetPtrAsNowFightType(0x11, 0))); }
#else
static u32 g6_move_flag_bits(u32 move);   /* (host/gen6_moves.inc: generations 5 and 6's moves' punch, recoil, sound and contact) */
static int g6z_no_contact(u32 move);
static u32 move_flags(u32 move) { return (g6_move_flag_bits(move) | (move < colo_gen4_move_count ? colo_gen4_move_flags[move] : 0)) & ~(g6z_no_contact(move) ? FLAG_CONTACT : 0u); }
#endif


/* ---- Generation 4's battle state that the game has no room for ----
 * The field's (Trick Room, Gravity), each side's (Tailwind, Lucky Chant, Stealth Rock, Toxic Spikes) and each Pokemon
 * out's (Roost this turn, Magnet Rise, Miracle Eye, Embargo, Heal Block and the rest), kept here for the battle, with
 * its Pokemon by the game's FightOutPokemon. colo_gen4_battle_start clears it all; a Pokemon's goes when another
 * comes out in its place. */
enum { SLOTS = 4 };
typedef struct {
    gptr out;
    u8 roosting, miracle_eye, magnet_rise, embargo, heal_block, aqua_ring, gastro_acid, power_trick;
    u8 shadow_force;   /* vanished with Shadow Force (MOVE_EFFECT_SHADOW_FORCE) */
    u16 announced;     /* the switch-in abilities it has had since it came out (ANN_*: Platinum's BattleMon *Announced) */
    u8 slow_start_over;
    u8 life_orb_paid;   /* this move's Life Orb cost is paid (U-turn's, before its switch) */
    u8 sash_spent;      /* its Focus Sash held on this move */
    u8 truant;   /* Platinum's moveEffectsData.truant: it loafs while the turns over differ from this in their lowest bit */
    u32 slow_start_turn;   /* Platinum's slowStartTurnNumber: the turns over when it came out, and one */
    u8 metronome_turns, me_first, hurt, moved, crit_boost, micle, unburden, wake_target, last_resort_count;
    u8 quick_claw_used, custap, wish, in_love;
    u8 z_heal;   /* Z-Memento's, Z-Parting Shot's: the next Pokemon in this place gets its HP back (host/gen6_zmove.inc) */
    u8 faint_seen;   /* its faint's script (the EXP) has run, while its trainer's next one waits for the turn's end */
    u32 entered_turn;   /* the turn it came out in, counted from 1 (0: it started the battle) */
    u8 stock_def, stock_spd, stock_seen[2];
    u8 sunshine;  /* Cherrim in its Sunshine Form (Platinum's formNum): colo_gen4_cherrim_form */
    u8 taunted;   /* taunted before the game's end-of-turn Taunt step */   /* Stockpile's Defense and Sp. Def boosts that took (STOCKPILE_DEF_BOOSTS) */   /* in_love: infatuated as its move began (Destiny Knot) */   /* Quick Claw or a Custap Berry put it first this turn (moveEffectsData) */
    u32 last_damage;
    gptr last_attacker;
    u16 chosen_move;
    u16 last_resort_moves[4];
    u16 metronome_move, speed_rand;
    u32 rand_turn;   /* the turn speed_rand was drawn for, + 1 */
    u32 speed;
} Volatile;
static struct {
    u32 total_turns;   /* the turns over (Platinum's totalTurns) */
    u8 trick_room, gravity;
    u8 hail_lasts;   /* the hail is Snow Warning's, for as long as it isn't replaced (FIELD_CONDITION_HAILING_PERM) */
    u8 hit_counted, hit_type, hit_e;   /* the hit's type and effectiveness (in quarters) from the port's damage, this move */
    u8 screen_extra[2][2], weather_extra, weather;   /* Light Clay's and the weather rocks' turns still to add */
    u8 pivoted;   /* U-turn's user has switched out this move: its after-hit items are done (SYSCTL_UTURN_ACTIVE) */
    u8 feeding;   /* a Berry is being eaten by Pluck or Fling: whatever the HP (colo_gen4_pinch) */
    u16 move_power, move_type, flung;
    u8 max_roll;   /* the damage's highest roll (CalcMaxDamage: Spit Up) */   /* Natural Gift's and Fling's, this move (0, 0xFFFF: the move's own); Fling's item */
    u8 tailwind[2], lucky_chant[2], stealth_rock[2], toxic_spikes[2];
    u16 last_move;   /* Copycat's: the move last used, once its user said so (movePrev) */
    gptr spread_hit[SLOTS];   /* the Pokemon a move that hits everyone around has been at, this move */
    u8 spread_hits;
    u16 announced_move;   /* the move being used, once its user has said so */
    u8 proceeded;         /* this move got past what can stop its user from moving (BattleControllerPlayer_BeforeMove) */
    u8 no_target_check;   /* X_CAN_MOVE's check, for a move with no target: it doesn't count as one that went ahead */
    u8 landed;            /* this move has reached a target */
    gptr mover;           /* whose move this is */
    u8 ended;             /* its end has been seen to (colo_gen4_move_ends) */
    u32 dealt;            /* the HP this move has taken from others so far (Platinum's shellBellDamageDealt) */
    u32 berry_cut;        /* what a resist Berry took off the hit being dealt, and whose */
    gptr berry_target;
    u8 fling_held;        /* Fling's damage is being worked out: its user still holds the item (colo_gen4_cmd05) */
    u32 hp_flags;         /* the battle flags as the damage command began (it has cleared some by colo_gen4_hp_set) */
    gptr sturdy_multi;    /* Sturdy held on a hit of a multi-hit move: show "endured the hit!" once its HP drops */
    Volatile b[SLOTS];
} g4;

static void g6_battle_start(void);
static void g6_switched_in(gptr out);
static void g6_turn_over(void);
static void g6_move_used(u32 move);
static void g6_move_starts(gptr attacker, u32 move);
static void g6_move_ends(gptr attacker);
static int g7_mind_blown_taken(gptr attacker);   /* (Mind Blown: host/gen7_moves.inc) */
static void g7_mind_blown_recoil(gptr attacker);
static void g6_turn_end_field(void);
static void g6_turn_end_battler(gptr out);
static void g6a_turn_end(gptr out);
static void g6a_alchemy(void);
static void g6a_turn_end_residual(gptr out);
static void g6a_turn_end_late(gptr out);
static void g6_zen_mode(gptr out);
static gptr g6_cant_use(gptr out, u32 move);
static int g6_trapped(gptr out);
static u32 g6_type_used(gptr attacker, u32 move, u32 type);
static int g6_sure_hit(gptr defender, u32 move);
static u32 g6_terrain_power(gptr attacker, gptr defender, u32 move, u32 type);
static u32 g6_status_ability(gptr target, u32 effect, u32 ability);
static void g6_hp_set(gptr target, s32 to);
static int g6_thaws(u32 move);
static void g6_ate_berry(gptr out, u32 item);
static void g6_used_not_eaten(gptr out);
static int g6_origin(gptr out);   /* Giratina in its Origin Forme by its Griseous Orb (host/gen6_abilities.inc) */
static u32 g6_form_model_change(gptr out);           /* a battle form's model to make again (Castform's check) */
static u32 g6_form_model(gptr out, u32 species, u32 model);   /* and which model it is */
static int g6_later_item(u32 item);   /* one of generation 6's items (host/gen6_items.h), by the game's number */
/* whether one of generation 6's items is in the game: its held items with M_ITEMS, the Mega Stones and orbs with either
 * M_ITEMS or M_MEGA, the Z-Crystals with M_ZMOVES, generation 7's with M_GEN7_ITEMS, the Ability Capsule with M_ITEMS,
 * the Ability Patch with M_ITEMS and M_HIDDEN_ABILITIES, and the mints always, whatever the rules and the launcher's
 * Mints switch, which is for selling and using them (host/mints.c): two players' games have the same items online, and
 * a bag keeps the ones it has (Colosseum's numbers) */
static int g6_mint(u32 item) { return item >= G6_FIRST_MINT && item < G6_FIRST_MINT + G6_MINTS; }
static int g6_item_on(u32 item)
{
    if (g6_mint(item)) return 1;
    if (item == G6_ABILITY_PATCH) return colo_mechanic(M_ITEMS) && colo_mechanic(M_HIDDEN_ABILITIES);
    if (item >= G6_FIRST_MEGA_ITEM && item < G6_FIRST_MEGA_ITEM + G6_MEGA_ITEMS) return colo_mechanic(M_ITEMS) || colo_mechanic(M_MEGA);
    if (item >= G6_FIRST_Z_ITEM && item < G6_FIRST_Z_ITEM + G6_Z_ITEMS) return colo_mechanic(M_ZMOVES);
    if (item >= G7_FIRST_ITEM && item < G7_FIRST_ITEM + G7_HELD_ITEMS) return colo_mechanic(M_GEN7_ITEMS);   /* (host/gen7_items.inc) */
    return colo_mechanic(M_ITEMS);
}
static int g6_can_pass_item(gptr from, u32 item);   /* an item its holder can lose (not a Mail, nor Genesect's Drive...) */
static int g6_item_fixed(gptr from, u32 item);      /* one it can't lose to anything (Genesect's Drive, Arceus's Plate) */
/* Mega Evolution and Primal Reversion (host/gen6_mega.inc, included at the end) */
static void g6m_move_starts(void);
static void g6m_appear(gptr* order, int n);
static int g6m_weather_blocked(gptr out, int say);
static void g6m_extreme_check(void);
static int g6m_parental_bond(gptr attacker);
static gptr g6_illusion(gptr out);   /* (host/gen6_abilities.inc) */
static u8 g6m_bond_now;   /* Parental Bond's second hit is being had (host/gen6_mega.inc) */
/* Z-Moves (host/gen6_zmove.inc, included at the end) */
static u32 g6z_power(gptr attacker, u32 power);
static int g6z_active(gptr attacker);
static u32 g6z_damage(gptr attacker, gptr defender, u32 damage);
static int g6z_guardian(gptr attacker);   /* Guardian of Alola: its damage its own, neither super effective nor not very */
static void g6z_move_ends(gptr attacker);
static void g6z_announced(gptr attacker, u32 move);
static gptr g6z_follow(gptr attacker, gptr target);
static int g6z_no_contact(u32 move);
static int g6_new_move(u32 move);     /* one of generations 5 and 6's moves (468 on), by the game's number */
static u32 g6_national(u32 move);
static int g6_hits_floating(u32 move);   /* Thousand Arrows */
static int g6_drains_three_quarters(u32 move);
static int g6_feint_breaks(gptr defender);
static int g6_eaten_raise(gptr eater, u32 hold, u32 item);   /* a Kee or Maranga Berry eaten by Pluck or Fling */
static int g6_rage_powder_skips(gptr follow, gptr attacker);
static int g6_powder_immune(gptr out);
static int g6_hits_defense(u32 move);
static int g6_sport(int water);
static int g6_sheer_forced(gptr attacker);       /* its Sheer Force took the move's added effects (and the items after them) */
static int g6_change_stage(gptr out, u32 stat, int by);   /* a stat stage changed as an ability's is (Contrary, Simple) */
static int g6_side_has(gptr out, u32 ability);   /* it or its partner has the ability */                  /* generation 6's Mud Sport (0) or Water Sport (1) on the field */            /* a special move that hits Defense (Psyshock: overrideDefensiveStat) */
static int g6_plus_minus_partner(gptr out);      /* its partner has Plus or Minus */
static int g6_clear_web(int side);     /* Sticky Web gone from the side: whether it was there */
static void g6_stat_source(gptr out);   /* who lowers the stats the game's command changes now (Intimidate's user); 0 the attacker */
static u32 g6_sticky_web_move(void);   /* Oblivion Wing, Draining Kiss (Showdown's drain [3, 4]) */
static int g6_effect_thaws(u32 effect);   /* the effect of one of theirs that thaws its user (Showdown's defrost) */
static void g6_illusion_hit(gptr target);   /* a move's damage to one with Illusion */
void colo_gen4_battle_start(void) { memset(&g4, 0, sizeof g4); g6_battle_start(); }
/* the battle's Pokemon go back to the party (fightTrainerBackFightPokemonToTemotiPokemon, wrapped: tools/link.py):
 * what generation 7's battle forms changed of them first (host/gen7_abilities.inc) */
void colo_gen7_battle_over(void);
extern void __real_fightTrainerBackFightPokemonToTemotiPokemon(gptr trainer, u32 restore_item);
void __wrap_fightTrainerBackFightPokemonToTemotiPokemon(gptr trainer, u32 restore_item)
{
    colo_gen7_battle_over();
    __real_fightTrainerBackFightPokemonToTemotiPokemon(trainer, restore_item);
}
static void held_item_check(gptr out);
static void held_items_all(gptr first, gptr second);

static Volatile* vol(gptr out)
{
    if (!out) return NULL;
    for (int i = 0; i < SLOTS; i++) if (g4.b[i].out == out) return &g4.b[i];
    for (int i = 0; i < SLOTS; i++) if (!g4.b[i].out) { memset(&g4.b[i], 0, sizeof g4.b[i]); g4.b[i].out = out; return &g4.b[i]; }   /* one that starts the battle: slowStartTurnNumber 0 */
    return NULL;
}
/* another Pokemon has come out in this one's place (wsCmd4D; its mode 1 is Baton Pass's). Baton Pass hands on Power
 * Trick, Aqua Ring, Gastro Acid, Embargo, Heal Block and Magnet Rise, with their turns (BattleSystem_UpdateAfterSwitch:
 * MOVE_EFFECT_BATON_PASSED, and the turn counts it copies) */
void colo_gen4_switched_in(gptr out, u32 mode)
{
    Volatile* v = vol(out);
    if (!v) return;
    Volatile was = *v;
    memset(v, 0, sizeof *v);
    v->out = out;
    g6_switched_in(out);
    v->slow_start_turn = g4.total_turns + 1;
    v->truant = (g4.total_turns + 1) & 1;   /* BattleSystem_UpdateAfterSwitch: it doesn't loaf first */
    v->wish = was.wish;   /* Healing Wish's and Lunar Dance's, for this one now */
    v->z_heal = was.z_heal;
    v->entered_turn = g4.total_turns + 1;
    if (colo_gen4_rules() && (mode & 0xFF) == 1) {
        v->power_trick = was.power_trick; v->aqua_ring = was.aqua_ring; v->gastro_acid = was.gastro_acid;
        v->embargo = was.embargo; v->heal_block = was.heal_block; v->magnet_rise = was.magnet_rise;
    }
}

static u32 g6_result_said;   /* (a target a spread move passes over, said in place of Levitate's: g6_skip_target) */
/* a move's script starts (fightSeqRunWaza): what Last Resort counts, the moves used since coming out
 * (BattleSystem_UpdateLastResort), and the turns in a row the Metronome item counts (UpdateMetronomeCount) */
static void quick_claw_check(gptr attacker, Volatile* v);
static int locked_into_move(gptr out);
/* The move before is over (BattleControllerPlayer_UpdateMoveBuffers, BattleSystem_VerifyMetronomeCount): it is the
 * battle's last used (movePrev) if its user said it, else there is none; and a Metronome's count that it raised goes
 * back down when it reached no target */
static void move_over(void)
{
    if (!g4.mover) return;   /* seen to already (the turn's end, then the next move's start) */
    g4.last_move = g4.announced_move;
    g4.announced_move = 0;
    Volatile* v = g4.mover && g4.proceeded ? vol(g4.mover) : NULL;
    if (v && colo_gen4_rules() && !g4.landed && v->metronome_turns && v->metronome_move == v->chosen_move &&
        fightOutPokemonCheckFightOut(g4.mover) == 1 && !locked_into_move(g4.mover)) v->metronome_turns--;
    g4.mover = 0; g4.proceeded = 0; g4.landed = 0; g4.ended = 0; g4.dealt = 0; g4.berry_cut = 0;
}
void colo_gen4_move_starts(gptr unused, u32 move)
{
    (void)unused;   /* the game's local there is something else by then: the attacker is the script's */
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    move_over();
    g4.mover = attacker;
    g4.hit_counted = 0;
    g4.pivoted = 0;
    g4.move_power = 0; g4.move_type = 0xFFFF; g4.flung = 0; g4.max_roll = 0;
    g4.spread_hits = 0;
    g4.sturdy_multi = 0;
    g6_result_said = 0;
    Volatile* v = vol(attacker);
    move &= 0xFFFF;
    if (v) { v->chosen_move = (u16)move; v->life_orb_paid = 0; }
    if (v && colo_gen4_rules()) quick_claw_check(attacker, v);
    if (colo_gen4_rules()) g6m_move_starts();   /* (the turn's Mega Evolutions, before its first move) */
    if (colo_gen4_rules()) g6_move_starts(attacker, fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF);
    for (int i = 0; i < SLOTS; i++) if (g4.b[i].out) g4.b[i].in_love = fightOutPokemonIsPokemonJoutaiDataId(g4.b[i].out, 0xA) == 1;
    if (logging()) colo_log("gen4: %08x starts move %u (%u counted)\n", attacker, move, v ? v->last_resort_count : 99);
#if !COLO_XD
    { extern void colo_lab_tour_moved(gptr out); colo_lab_tour_moved(attacker); }   /* (the battle lab's model tour) */
#endif
}
/* Nothing has stopped the user from moving (_wsHitCheckJoutaiSub done; BattleControllerPlayer_BeforeMove's end), once
 * for the move: what Last Resort counts, the moves used since coming out (BattleSystem_UpdateLastResort), and the uses
 * in a row a Metronome counts (BattleSystem_UpdateMetronomeCount) */
static u32 hold_effect_of(gptr out);
static void g6z_move_proceeds(gptr attacker);
void colo_gen4_move_proceeds(gptr attacker)
{
    if (g4.no_target_check) return;   /* (Platinum's BeforeMove returns at HasNoTarget, before either count) */
    if (colo_gen4_rules() && attacker == g4.mover) g6z_move_proceeds(attacker);   /* (a Z-Move's Z-Power: host/gen6_zmove.inc) */
    if (!colo_gen4_rules() || g4.proceeded || attacker != g4.mover) return;
    g4.proceeded = 1;
    Volatile* v = vol(attacker);
    if (!v) return;
    u32 move = v->chosen_move;
    if (move != MOVE_LAST_RESORT_ && v->last_resort_count < 4) {
        int seen = 0;
        for (u32 i = 0; i < v->last_resort_count; i++) seen |= v->last_resort_moves[i] == move;
        if (!seen) v->last_resort_moves[v->last_resort_count++] = (u16)move;
    }
    if (hold_effect_of(attacker) != G4_BOOST_REPEATED) v->metronome_turns = 0;
    else if (!locked_into_move(attacker)) {
        if (v->metronome_move == move) { if (v->metronome_turns < 10) v->metronome_turns++; }
        else { v->metronome_turns = 0; v->metronome_move = (u16)move; }
    }
}
/* "X used Y!" (announce_move): the move it chose is the battle's last used once it is over (Platinum's movePrev, its
 * moveTemp, kept only when the attack message showed) */
static int g6z_announcing(void);
void colo_gen4_announced(void)
{
    if (colo_gen4_rules() && g6z_announcing()) return;   /* (a status Z-Move's own announcement, inside its move's) */
    Volatile* v = vol(fightTargetGetPtrAsNowFightType(0x11, 0));
    if (v && v->chosen_move) g4.announced_move = v->chosen_move;
    if (v && v->chosen_move && colo_gen4_rules()) g6_move_used(fightOutPokemonGetUseWazaDataId(fightTargetGetPtrAsNowFightType(0x11, 0)) & 0xFFFF);
    if (colo_gen4_rules()) g6z_announced(fightTargetGetPtrAsNowFightType(0x11, 0), fightOutPokemonGetUseWazaDataId(fightTargetGetPtrAsNowFightType(0x11, 0)) & 0xFFFF);
}
/* the turn is over: what lasts a turn goes (Platinum's turnFlags, cleared as the next turn starts) */
static void slow_start_ends(void);
static void extended_conditions(void);
void colo_gen4_turn_over(void)
{
    move_over();
    g4.total_turns++;
    g6_turn_over();
    slow_start_ends();
    extended_conditions();
    for (int i = 0; i < SLOTS; i++) {
        g4.b[i].hurt = 0; g4.b[i].roosting = 0; g4.b[i].me_first = 0; g4.b[i].quick_claw_used = 0; g4.b[i].custap = 0;
        g4.b[i].last_damage = 0; g4.b[i].last_attacker = 0;
    }
}
/* HP set by the damage command (wsCmd0B): a Pokemon whose HP went down was hurt this turn (Assurance) */
static void g7a_hp_set(gptr target, s32 hp, s32 to);   /* (Berserk, Emergency Exit: host/gen7_abilities.inc) */
void colo_gen4_hp_set(gptr target, s32 hp, s32 to, gptr dealer, u32 flags)
{
    Volatile* v = vol(target);
    if (colo_gen4_rules()) g6_hp_set(target, to);
    if (colo_gen4_rules() && to < hp && !(g4.hp_flags & 0x20) && !(g4.hp_flags & 0x100000) && dealer && dealer != target) g7a_hp_set(target, hp, to);
    flags = g4.hp_flags;   /* as the command began: 0x20 the end of a turn's, 0x100000 not a hit's (recoil, a hazard) */
    if (colo_gen4_rules() && to < hp && !(flags & 0x20) && !(flags & 0x100000) && dealer && dealer != target) g6_illusion_hit(target);
    if (!v || to >= hp) return;
    v->hurt = 1;
    /* what a resist Berry took off this hit: Platinum halves the HP's change once the damage is on record for Counter,
     * Mirror Coat, Metal Burst and Shell Bell (subscript_type_resist_berry, in the HP's update), so they go by the
     * whole of it. The game's records (its 0x102 and 0x11C physical, 0x104 and 0x11E special) have the half. */
    u32 cut = g4.berry_cut && g4.berry_target == target ? g4.berry_cut : 0;
    g4.berry_cut = 0;
    if (cut) {
        static const u16 records[] = { 0x102, 0x11C, 0x104, 0x11E };
        for (u32 i = 0; i < 4; i++) {
            u32 taken = pokemonGetStatus(target, 0, records[i], 0) & 0xFFFF;
            if (taken) pokemonSetStatus(target, 0, records[i], 0, taken + cut);
        }
    }
    /* a move's damage, as the game counts it for Counter (not at the end of a turn, nor marked not to count) */
    if (!(flags & 0x20) && !(flags & 0x100000) && dealer && dealer != target) {
        v->last_damage = (u32)(hp - to) + cut; v->last_attacker = dealer;
        if (dealer == g4.mover) g4.dealt += (u32)(hp - to) + cut;
    }
}

/* a move's hit on a substitute (wsCmd0B): what it took from the substitute counts for the user's Shell Bell too
 * (BattleControllerPlayer_UpdateHP adds it to shellBellDamageDealt) */
void colo_gen4_substitute_hit(gptr target, u32 dealt)
{
    if (g4.mover && target != g4.mover && fightTargetGetPtrAsNowFightType(0x11, 0) == g4.mover) g4.dealt += dealt;
}

int colo_gen4_gravity(void) { return g4.gravity != 0; }
static int colo_gen4_power_trick(gptr out) { Volatile* v = vol(out); return v && v->power_trick; }
int colo_gen4_magnet_rise(gptr out) { Volatile* v = vol(out); return v && v->magnet_rise; }
/* Truant (Battler_CheckTruant), under Generation 4's rules; the game's own (its 0xF9) otherwise */
int colo_gen4_loafs(gptr out, int game) { Volatile* v = colo_gen4_rules() ? vol(out) : 0; return v ? v->truant != (g4.total_turns & 1) : game; }
/* Slow Start still holds: fewer than five turns over since the one after it came out */
static int slow_started(gptr out) { Volatile* v = vol(out); return v && (s32)(g4.total_turns - v->slow_start_turn) < 5; }
int colo_gen4_roosting(gptr out) { Volatile* v = vol(out); return v && v->roosting; }
/* fightOutPokemonIsJoutaiKie: a Shadow Force user is gone as one that dug is (not 0x1F, Fly's, so it's hidden) */
static u32 g6_sky_drop_vanished(gptr out);
u32 colo_gen4_vanished(gptr out)
{
    if (!colo_gen4_rules()) return 0;
    Volatile* v = vol(out);
    if (v && v->shadow_force) return 0xFFFF;
    return g6_sky_drop_vanished(out);
}
int colo_gen4_miracle_eye(gptr out) { Volatile* v = vol(out); return v && v->miracle_eye; }
u32 colo_gen4_metronome_turns(gptr out) { Volatile* v = vol(out); return v ? v->metronome_turns : 0; }
int colo_gen4_me_first(gptr out) { Volatile* v = vol(out); return v && v->me_first; }
u32 colo_gen4_crit_boost(gptr out) { Volatile* v = vol(out); return v ? v->crit_boost : 0; }
/* Battler_MovedThisTurn: its turn is over, by a move or by coming out this turn (BattleSystem_UpdateAfterSwitch) */
#if COLO_XD
extern u8 fightOutPokemonBiosGetFightActionFlag(gptr out);   /* (Colosseum's FightOutPokemon 0x696) */
int colo_gen4_moved(gptr out) { Volatile* v = vol(out); return fightOutPokemonBiosGetFightActionFlag(out) != 0 || (v && v->entered_turn == g4.total_turns + 1); }
#else
int colo_gen4_moved(gptr out) { Volatile* v = vol(out); return rd8(out + 0x696) != 0 || (v && v->entered_turn == g4.total_turns + 1); }
#endif
/* held to the move it is using: thrashing about, in an uproar, or on a later turn of a move of several (the game's
 * conditions 0xD, 0xB and 0x22) */
static int locked_into_move(gptr out)
{
    return fightOutPokemonIsPokemonJoutaiDataId(out, 0xD) == 1 || fightOutPokemonIsPokemonJoutaiDataId(out, 0xB) == 1 ||
           fightOutPokemonIsPokemonJoutaiDataId(out, 0x22) == 1;
}
int colo_gen4_take_micle(gptr out) { Volatile* v = vol(out); if (!v || !v->micle) return 0; v->micle = 0; return 1; }
/* this turn's speedRand for a Pokemon: each turn, one draw for each slot, in slot order */
u32 colo_gen4_speed_rand(gptr out)
{
    u32 turn = (fightFloorGetStatus(0, 0, 0xC, 0) & 0xFFFF) + 1;
    Volatile* v = vol(out);
    if (!v) return 1;
    if (v->rand_turn != turn) { v->rand_turn = turn; v->speed_rand = GSrand(); }
    return v->speed_rand;
}

/* 0 male, 1 female, 2 none, as the game's pokemonGetSex has it (the species' ratio against the personality) */
u32 colo_gen4_gender(gptr out)
{
    gptr p = fightOutPokemonGetPokemonPtr(out);
    u32 ratio = pokemonGetStatus(0, pokemonGetStatus(p, 0, 0x6E, 0) & 0xFFFF, 0x13, 0) & 0xFF;
    if (ratio == 0) return 0;
    if (ratio == 254) return 1;
    if (ratio == 255) return 2;
    return ratio > (pokemonGetStatus(p, 0, 0x6F, 0) & 0xFF) ? 1 : 0;
}

/* the Pokemon on a Pokemon's side (BattleSystem_CountAbility's COUNT_ALIVE_BATTLERS_OUR_SIDE) */
extern gptr fightFloorGetValidFightSidePtr(u32, u32);
extern gptr fightSideGetValidFightTrainerPtr(gptr, u32);
extern gptr fightTrainerGetValidFightOutPokemonPtr(gptr, u32);
static int side_of_out(gptr out)
{
    for (u32 side = 0; side < 2; side++) {
        gptr s = fightFloorGetValidFightSidePtr(0, side);
        for (u32 t = 0; s && t < 2; t++) {
            gptr trainer = fightSideGetValidFightTrainerPtr(s, t);
            for (u32 k = 0; trainer && k < 2; k++) if (fightTrainerGetValidFightOutPokemonPtr(trainer, k) == out) return (int)side;
        }
    }
    return -1;
}
static int alive(gptr out) { gptr p = fightOutPokemonGetPokemonPtr(out); return p && (pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF); }
int colo_gen4_side_has_ability(gptr out, u32 ability)
{
    int side = side_of_out(out);
    gptr s = side >= 0 ? fightFloorGetValidFightSidePtr(0, (u32)side) : 0;
    for (u32 t = 0; s && t < 2; t++) {
        gptr trainer = fightSideGetValidFightTrainerPtr(s, t);
        for (u32 k = 0; trainer && k < 2; k++) {
            gptr o = fightTrainerGetValidFightOutPokemonPtr(trainer, k);
            if (o && alive(o) && fightOutPokemonGetTokuseiDataId(o) == ability) return 1;
        }
    }
    return 0;
}
/* the other Pokemon out, alive, on both sides */
int colo_gen4_others_alive(gptr out)
{
    int n = 0;
    for (u32 side = 0; side < 2; side++) {
        gptr s = fightFloorGetValidFightSidePtr(0, side);
        for (u32 t = 0; s && t < 2; t++) {
            gptr trainer = fightSideGetValidFightTrainerPtr(s, t);
            for (u32 k = 0; trainer && k < 2; k++) {
                gptr o = fightTrainerGetValidFightOutPokemonPtr(trainer, k);
                if (o && o != out && alive(o)) n++;
            }
        }
    }
    return n;
}

/* An item as Platinum has it (gen4_items.h), by the game's number (Diamond and Pearl's own past GAME_NEW_ITEM); 0 for
 * one it hasn't (Colosseum's own) */
static const G4Item* g4_item(u32 item)
{
    static const G4Item* by_number[FIRST_NEW_ITEM + NEW_ITEMS + G6_NEW_ITEMS];
    static int made;
    if (!made) {
        made = 1;
        for (u32 i = 0; i < sizeof g4_items / sizeof g4_items[0]; i++) if (g4_items[i].item < FIRST_NEW_ITEM + NEW_ITEMS) by_number[g4_items[i].item] = &g4_items[i];
        for (u32 i = 0; i < G6_NEW_ITEMS; i++) by_number[g6_items[i].item] = &g6_items[i];
    }
#if COLO_XD   /* XD's key items are where Colosseum numbers Diamond and Pearl's, which are past them (GAME_NEW_ITEM) */
    if (item >= FIRST_NEW_ITEM) { if (item < GAME_NEW_ITEM) return 0; item -= GAME_NEW_ITEM - FIRST_NEW_ITEM; }
#endif
    /* generation 6's only with its items mechanic */
    if (item >= G6_FIRST_ITEM && item < G6_FIRST_ITEM + G6_NEW_ITEMS && !g6_item_on(item)) return 0;
    return item && item < FIRST_NEW_ITEM + NEW_ITEMS + G6_NEW_ITEMS ? by_number[item] : 0;
}
/* The type an item makes Arceus (its Plate's; the Pixie Plate's Fairy with the Fairy type), TYPE_NONE for another item:
 * for its look (host/pokemonlook.c). item: the game's number */
static u32 boosted_type(u32 hold);
u32 colo_gen4_plate_type(u32 item)
{
    extern int colo_types_on(void);
    const G4Item* it = item ? g4_item(item & 0xFFFF) : 0;
    if (it && it->hold >= G4_ARCEUS_FIRE && it->hold <= G4_ARCEUS_STEEL) return boosted_type(it->hold);
    if (it && it->hold == G6_HOLD_PIXIE_PLATE && colo_types_on()) return 18;   /* (TYPE_FAIRY) */
    return TYPE_NONE;
}
/* What an item does under Generation 4's rules: Platinum's hold effect (gen4_hold.h) and its parameter. The items
 * Ruby and Sapphire have keep their rows, so their hold effects (1 to 66) are given Platinum's here, with its
 * parameters; an item row the port adds has 100 + Platinum's hold effect, and its parameter. */
static void gen4_hold(u32 hold, u32 param, u32* effect, u32* power)
{
    static const u8 from_gen3[67][2] = {
        { G4_NONE, 0 }, { G4_HP_RESTORE, 0 }, { G4_PRZ_RESTORE, 0 }, { G4_SLP_RESTORE, 0 }, { G4_PSN_RESTORE, 0 },
        { G4_BRN_RESTORE, 0 }, { G4_FRZ_RESTORE, 0 }, { G4_PP_RESTORE, 10 }, { G4_CONFUSE_RESTORE, 0 },
        { G4_STATUS_RESTORE, 0 }, { G4_HP_RESTORE_SPICY, 8 }, { G4_HP_RESTORE_DRY, 8 }, { G4_HP_RESTORE_SWEET, 8 },
        { G4_HP_RESTORE_BITTER, 8 }, { G4_HP_RESTORE_SOUR, 8 }, { G4_PINCH_ATK_UP, 4 }, { G4_PINCH_DEF_UP, 4 },
        { G4_PINCH_SPEED_UP, 4 }, { G4_PINCH_SPATK_UP, 4 }, { G4_PINCH_SPDEF_UP, 4 }, { G4_PINCH_CRITRATE_UP, 4 },
        { G4_PINCH_RANDOM_UP, 4 }, { G4_ACC_REDUCE, 10 }, { G4_STATDOWN_RESTORE, 0 }, { G4_EVS_UP_SPEED_DOWN, 0 },
        { G4_EXP_SHARE, 0 }, { G4_SOMETIMES_PRIORITY, 20 }, { G4_FRIENDSHIP_UP, 0 }, { G4_HEAL_INFATUATION, 0 },
        { G4_CHOICE_ATK, 0 }, { G4_SOMETIMES_FLINCH, 10 }, { G4_STRENGTHEN_BUG, 20 }, { G4_MONEY_UP, 0 },
        { G4_ENCOUNTERS_DOWN, 0 }, { G4_LATI_SPECIAL, 0 }, { G4_CLAMPERL_SPATK, 0 }, { G4_CLAMPERL_SPDEF, 0 },
        { G4_FLEE, 0 }, { G4_NO_EVOLVE, 0 }, { G4_MAYBE_ENDURE, 10 }, { G4_EXP_UP, 0 }, { G4_CRITRATE_UP, 0 },
        { G4_STRENGTHEN_STEEL, 20 }, { G4_HP_RESTORE_GRADUAL, 10 }, { G4_EVOLVE_SEADRA, 0 }, { G4_PIKA_SPATK_UP, 0 },
        { G4_STRENGTHEN_GROUND, 20 }, { G4_STRENGTHEN_ROCK, 20 }, { G4_STRENGTHEN_GRASS, 20 }, { G4_STRENGTHEN_DARK, 20 },
        { G4_STRENGTHEN_FIGHT, 20 }, { G4_STRENGTHEN_ELECTRIC, 20 }, { G4_STRENGTHEN_WATER, 20 },
        { G4_STRENGTHEN_FLYING, 20 }, { G4_STRENGTHEN_POISON, 20 }, { G4_STRENGTHEN_ICE, 20 }, { G4_STRENGTHEN_GHOST, 20 },
        { G4_STRENGTHEN_PSYCHIC, 20 }, { G4_STRENGTHEN_FIRE, 20 }, { G4_STRENGTHEN_DRAGON, 20 },
        { G4_STRENGTHEN_NORMAL, 20 }, { G4_EVOLVE_PORYGON, 0 }, { G4_HP_RESTORE_ON_DMG, 8 },
        { G4_CHANSEY_CRITRATE_UP, 0 }, { G4_DITTO_DEF_UP, 0 }, { G4_CUBONE_ATK_UP, 0 }, { G4_FARFETCHD_CRITRATE_UP, 0 },
    };
    if (hold >= 100 && hold - 100 < G4_HOLD_COUNT) { *effect = hold - 100; *power = param; return; }
    if (hold > 66) { *effect = G4_NONE; *power = 0; return; }
    *effect = from_gen3[hold][0];
    *power = from_gen3[hold][1];
    /* the restoring berries: Sitrus Berry restores a quarter (Ruby and Sapphire: 30 HP), Oran and Berry Juice as many HP */
    if (hold == 1) { if (param == 30) { *effect = G4_HP_PCT_RESTORE; *power = 25; } else *power = param; }
}

/* A Pokemon in the battle, as Platinum's damage reads it (BattleSystem_CalcMoveDamage's DamageCalcParams) */
typedef struct {
    gptr out, pokemon;
    u32 species, level, ability, hold, power, types[2], hp, max_hp, status, gender;
    u32 type3;   /* a type added to its two (Trick-or-Treat's Ghost, Forest's Curse's Grass: host/gen6_moves.inc), else TYPE_NONE */
    u32 atk, def, spa, spd;
    int stage_atk, stage_def, stage_spa, stage_spd;   /* -6 to 6 */
} Battler;
/* generations 5 and 6's moves (host/gen6_moves.inc, included below) */
static u32 g6_crit_stage(u32 move);
static int g6_will_crit(u32 move);
static int g7_will_crit(gptr attacker, gptr defender);   /* (Laser Focus, Merciless: host/gen7_moves.inc) */
static u32 g7_category(gptr attacker, u32 move, u32 category);
static u32 g7_veil(const Battler* a, gptr defender_side, int side, int physical, u32 crit, u32 effect, int doubles);
static u32 g7_speed_stat(gptr out, u32 speed);
/* generation 7's abilities (host/gen7_abilities.inc) */
static int g7a_on(void);
static u32 g7a_power(const Battler* a, const Battler* d, u32 move, u32 type, int physical);
static u32 g7a_attack(const Battler* a, const Battler* d, u32 type);
static u32 g7a_final(const Battler* a, const Battler* d, u32 move, u32 type, u32 e);
static u32 g7a_disguise(const Battler* a, const Battler* d, u32 damage);
static int g7a_no_contact(gptr attacker);
static int g7a_corrodes(gptr attacker);   /* Corrosion (host/gen7_abilities.inc) */
static int g7a_poisons(u32 move);
/* generation 7's items (host/gen7_items.inc) */
static int g7i_pads(gptr out);
static int g7i_terrain_extender(gptr out);
static u32 g7i_rks_type(gptr out);
static int g7a_corroded(gptr out, u32 type);
static u32 g7i_power(const Battler* a, u32 type);
static void g7i_seeds(void);
static void g7i_intimidated(gptr from, const u8* before, gptr* foes, int n);
static void g7a_hp_set(gptr target, s32 hp, s32 to);
static void g6_stats(const Battler* a, const Battler* d, u32 move, int physical, u32* attack, u32* defense, int* astage, int* dstage);
static u32 g6_power(gptr attacker, gptr defender, u32 move, u32 power);
static u32 speed_of(gptr out, Battler* b);
static u32 g6_effectiveness(const Battler* a, const Battler* d, u32 move, u32 type, u32 e, int* handled);
static u32 g6_accuracy(u32 move);
static u32 g6_flags(u32 move);
static void g6_battler(gptr out, Battler* b);   /* what generations 5 and 6's moves change in a battler (splits, Wonder Room, added type) */
static int g6_holds(const Battler* b, u32 hold);   /* a generation 5 or 6 item's hold effect, with their items mechanic */
static u32 g6_weight(const Battler* b, gptr looker);   /* its weight in hectograms, as the battle has it (looker's Mold Breaker) */
static int g6_grounded(gptr out);               /* grounded by Smack Down or Thousand Arrows */
static int g6_floating(gptr out);               /* lifted by Telekinesis */
static int g6_items_off(void);                  /* Magic Room */
static void g6_entry_hazards(gptr out, int s, const Battler* b);   /* Sticky Web */
static u32 g6_ability_power(const Battler* a, const Battler* d, u32 move, u32 type);
static u32 g6_ability_attack(const Battler* a, const Battler* d, int physical);
static u32 g6_ability_defense(const Battler* a, const Battler* d, int physical);
static u32 g6_ability_final(const Battler* a, const Battler* d);
static int g6_infiltrates(const Battler* a);
static u32 g6_any_flags(u32 move);
static int g6_priority_bonus(gptr out, u32 move);
static u32 g6_speed(const Battler* b, u32 speed);
static u32 g6_ability_accuracy(const Battler* a, const Battler* d, u32 move, u32 rate);
static int g6_weather_proof(const Battler* b, u32 weather);
static gptr g6_absorb(gptr attacker, gptr defender, u32 move, u32 type, u32 power, int pp_used);
#define G6_SKIPPED ((gptr)1)   /* (g6_absorb: the target passed over, the script already where the game's miss goes) */
static int g6_after_damage(gptr attacker, gptr defender, int hit, int contact);
static void g6_appear(gptr* order, int n);
static int g6_unnerved(gptr out);
static int g6_immune_said;   /* (an Air Balloon's or Telekinesis' immunity, said as a type's: colo_gen4_result_message) */
static int g6i_balloon(const Battler* d);
static int g6i_ring_target(const Battler* d);
static u32 g6_item_power(const Battler* a, u32 move, u32 type);
static void g6i_on_hit(gptr attacker, gptr defender, const Battler* a, const Battler* d, int took);
static int g6_band_bound(gptr out);
static int g6_punishes_minimize(u32 move, int stomp_too);
static int g6_belch_banned(gptr out, u32 move);
static u32 g6_form_speed(gptr out, u32 speed);
static int g6_force_stab(void);
static u32 g6_rainbow_chance(gptr attacker, u32 move, u32 chance);
static u32 g6_swamp_speed(gptr out, u32 speed);
static int g6_sky_drop_accuracy(gptr attacker, gptr defender, u32 move);
static void g6_sky_drop_free(gptr out, int say);
static void g6_future_set(gptr attacker, gptr defender, u32 move);
static int g6_beat_up_is_done(void);
static void g6_pivot_items(gptr attacker, gptr defender);   /* U-turn's hit's items, generation 5 on's (host/gen6_items.inc) */
static int g6_pivot_stays(void);                            /* and whether they kept its user in (once) */

extern u32 colo_gen4_gender(gptr out);

static int colo_gen4_power_trick(gptr out);
static void read_battler(gptr out, Battler* b)
{
    memset(b, 0, sizeof *b);
    b->out = out;
    b->pokemon = fightOutPokemonGetPokemonPtr(out);
    b->species = figthOutPokemonGetPokemonDataId(out);
    b->level = figthOutPokemonGetLevel(out);
    b->ability = fightOutPokemonGetTokuseiDataId(out);
    /* the held item's Platinum hold effect, by the item (gen4_items.h); one Platinum hasn't, by its row's (gen4_hold);
     * none under Embargo or Klutz */
    /* Fling's user as its damage is worked out: holding what it throws still (Platinum removes the item after) */
    u32 held = g4.fling_held && out == g4.mover ? g4.flung : fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF;
    const G4Item* item = colo_gen4_item_suppressed(out) ? 0 : g4_item(held);
    /* (from generation 5, none at all: Iron Ball, Macho Brace and the Power items don't slow it either, Showdown's
     * ignoringItem) */
    if (colo_mechanic(M_ITEMS) && colo_gen4_item_suppressed(out)) b->hold = 0;
    else if (item) { b->hold = item->hold; b->power = item->param; }
    else gen4_hold(fightOutPokemonGetSoubiItemSoubiDataId(out) & 0xFFFF, figthOutPokemonGetSoubiItemBuff(out), &b->hold, &b->power);
    b->types[0] = fightOutPokemonGetZokuseiDataId(out, 0);
    b->types[1] = fightOutPokemonGetZokuseiDataId(out, 1);
    b->hp = pokemonGetStatus(b->pokemon, 0, 0x83, 0) & 0xFFFF;
    b->max_hp = pokemonGetStatus(b->pokemon, 0, 0x87, 0) & 0xFFFF;
    b->status = fightOutPokemonIsJoutaiNormal(out) ? 0 : 1;
    b->gender = colo_gen4_gender(out);
    b->atk = pokemonGetStatus(b->pokemon, 0, 0x88, 0) & 0xFFFF;
    b->def = pokemonGetStatus(b->pokemon, 0, 0x89, 0) & 0xFFFF;
    if (colo_gen4_power_trick(out)) { u32 t = b->atk; b->atk = b->def; b->def = t; }   /* Power Trick */
    b->spa = pokemonGetStatus(b->pokemon, 0, 0x8A, 0) & 0xFFFF;
    b->spd = pokemonGetStatus(b->pokemon, 0, 0x8B, 0) & 0xFFFF;
    b->stage_atk = (int)(pokemonGetStatus(out, 0, 0xE6, 0) & 0xFF) - 6;
    b->stage_def = (int)(pokemonGetStatus(out, 0, 0xE7, 0) & 0xFF) - 6;
    b->stage_spa = (int)(pokemonGetStatus(out, 0, 0xE8, 0) & 0xFF) - 6;
    b->stage_spd = (int)(pokemonGetStatus(out, 0, 0xE9, 0) & 0xFF) - 6;
    b->type3 = TYPE_NONE;
    g6_battler(out, b);
}

static u32 hold_effect_of(gptr out) { Battler b; read_battler(out, &b); return b.hold; }
static int has_type(const Battler* b, u32 type) { return b->types[0] == type || b->types[1] == type || (type != TYPE_NONE && b->type3 == type); }
static s32 divided(s32 value, s32 by) { s32 q = value / by; return value && !q ? (value < 0 ? -1 : 1) : q; }   /* BattleSystem_Divide */
static int has_joutai(gptr out, u32 joutai) { return out && fightOutPokemonIsPokemonJoutaiDataId(out, joutai) == 1; }
/* Battler_IgnorableAbility: the defender's ability, unless the attacker has Mold Breaker */
/* Mold Breaker, and generation 5's Teravolt and Turboblaze, which are it under another name (125 on: generations 5 and 6's) */
/* (and generation 7's moves that ignore abilities, while one is used: host/gen7_moves.inc g7_ignores_abilities) */
static u8 g7_ignoring_abilities;
static int breaks_mold(u32 ability) { return g7_ignoring_abilities || ability == AB_MOLD_BREAKER || ability == 164 || ability == 165; }
static int ignorable(const Battler* a, const Battler* d, u32 ability) { return d->ability == ability && !breaks_mold(a->ability); }
static int clamp_stage(int s) { return s < -6 ? -6 : s > 6 ? 6 : s; }
/* A stat at a stage (sStatStageBoosts, the same table the game has) */
static u32 staged(int stage, u32 value) { return fightAbicntDoKakeWaru((u16)(stage + 6), value); }

/* Platinum's sTypeBoostingItems: the hold effects that raise a type's moves by their parameter (the plates are ARCEUS_*) */
static u32 boosted_type(u32 hold)
{
    static const u8 types[][2] = {
        { G4_STRENGTHEN_BUG, TYPE_BUG }, { G4_STRENGTHEN_STEEL, TYPE_STEEL }, { G4_STRENGTHEN_GROUND, TYPE_GROUND },
        { G4_STRENGTHEN_ROCK, TYPE_ROCK }, { G4_STRENGTHEN_GRASS, TYPE_GRASS }, { G4_STRENGTHEN_DARK, TYPE_DARK },
        { G4_STRENGTHEN_FIGHT, TYPE_FIGHTING }, { G4_STRENGTHEN_ELECTRIC, TYPE_ELECTRIC }, { G4_STRENGTHEN_WATER, TYPE_WATER },
        { G4_STRENGTHEN_FLYING, TYPE_FLYING }, { G4_STRENGTHEN_POISON, TYPE_POISON }, { G4_STRENGTHEN_ICE, TYPE_ICE },
        { G4_STRENGTHEN_GHOST, TYPE_GHOST }, { G4_STRENGTHEN_PSYCHIC, TYPE_PSYCHIC }, { G4_STRENGTHEN_FIRE, TYPE_FIRE },
        { G4_STRENGTHEN_DRAGON, TYPE_DRAGON }, { G4_STRENGTHEN_NORMAL, TYPE_NORMAL },
        { G4_ARCEUS_FIRE, TYPE_FIRE }, { G4_ARCEUS_WATER, TYPE_WATER }, { G4_ARCEUS_ELECTRIC, TYPE_ELECTRIC },
        { G4_ARCEUS_GRASS, TYPE_GRASS }, { G4_ARCEUS_ICE, TYPE_ICE }, { G4_ARCEUS_FIGHTING, TYPE_FIGHTING },
        { G4_ARCEUS_POISON, TYPE_POISON }, { G4_ARCEUS_GROUND, TYPE_GROUND }, { G4_ARCEUS_FLYING, TYPE_FLYING },
        { G4_ARCEUS_PSYCHIC, TYPE_PSYCHIC }, { G4_ARCEUS_BUG, TYPE_BUG }, { G4_ARCEUS_ROCK, TYPE_ROCK },
        { G4_ARCEUS_GHOST, TYPE_GHOST }, { G4_ARCEUS_DRAGON, TYPE_DRAGON }, { G4_ARCEUS_DARK, TYPE_DARK },
        { G4_ARCEUS_STEEL, TYPE_STEEL },
    };
    for (u32 i = 0; i < sizeof types / sizeof types[0]; i++) if (types[i][0] == hold) return types[i][1];
    return TYPE_NONE;
}

/* Platinum's type chart (sTypeMatchupMultipliers), in its order: each matching row multiplies the damage by 20 or 5
 * tenths, or 0, so the order of a defender's two types is the chart's. After 0xFE come the immunities Foresight and
 * Scrappy lift. */
static const u8 chart[][3] = {
    { 0, 5, 5 },
    { 0, 8, 5 },
    { 10, 10, 5 },
    { 10, 11, 5 },
    { 10, 12, 20 },
    { 10, 15, 20 },
    { 10, 6, 20 },
    { 10, 5, 5 },
    { 10, 16, 5 },
    { 10, 8, 20 },
    { 11, 10, 20 },
    { 11, 11, 5 },
    { 11, 12, 5 },
    { 11, 4, 20 },
    { 11, 5, 20 },
    { 11, 16, 5 },
    { 13, 11, 20 },
    { 13, 13, 5 },
    { 13, 12, 5 },
    { 13, 4, 0 },
    { 13, 2, 20 },
    { 13, 16, 5 },
    { 12, 10, 5 },
    { 12, 11, 20 },
    { 12, 12, 5 },
    { 12, 3, 5 },
    { 12, 4, 20 },
    { 12, 2, 5 },
    { 12, 6, 5 },
    { 12, 5, 20 },
    { 12, 16, 5 },
    { 12, 8, 5 },
    { 15, 11, 5 },
    { 15, 12, 20 },
    { 15, 15, 5 },
    { 15, 4, 20 },
    { 15, 2, 20 },
    { 15, 16, 20 },
    { 15, 8, 5 },
    { 15, 10, 5 },
    { 1, 0, 20 },
    { 1, 15, 20 },
    { 1, 3, 5 },
    { 1, 2, 5 },
    { 1, 14, 5 },
    { 1, 6, 5 },
    { 1, 5, 20 },
    { 1, 17, 20 },
    { 1, 8, 20 },
    { 3, 12, 20 },
    { 3, 3, 5 },
    { 3, 4, 5 },
    { 3, 5, 5 },
    { 3, 7, 5 },
    { 3, 8, 0 },
    { 4, 10, 20 },
    { 4, 13, 20 },
    { 4, 12, 5 },
    { 4, 3, 20 },
    { 4, 2, 0 },
    { 4, 6, 5 },
    { 4, 5, 20 },
    { 4, 8, 20 },
    { 2, 13, 5 },
    { 2, 12, 20 },
    { 2, 1, 20 },
    { 2, 6, 20 },
    { 2, 5, 5 },
    { 2, 8, 5 },
    { 14, 1, 20 },
    { 14, 3, 20 },
    { 14, 14, 5 },
    { 14, 17, 0 },
    { 14, 8, 5 },
    { 6, 10, 5 },
    { 6, 12, 20 },
    { 6, 1, 5 },
    { 6, 3, 5 },
    { 6, 2, 5 },
    { 6, 14, 20 },
    { 6, 7, 5 },
    { 6, 17, 20 },
    { 6, 8, 5 },
    { 5, 10, 20 },
    { 5, 15, 20 },
    { 5, 1, 5 },
    { 5, 4, 5 },
    { 5, 2, 20 },
    { 5, 6, 20 },
    { 5, 8, 5 },
    { 7, 0, 0 },
    { 7, 14, 20 },
    { 7, 17, 5 },
    { 7, 8, 5 },
    { 7, 7, 20 },
    { 16, 16, 20 },
    { 16, 8, 5 },
    { 17, 1, 5 },
    { 17, 14, 20 },
    { 17, 7, 20 },
    { 17, 17, 5 },
    { 17, 8, 5 },
    { 8, 10, 5 },
    { 8, 11, 5 },
    { 8, 13, 5 },
    { 8, 15, 20 },
    { 8, 5, 20 },
    { 8, 8, 5 },
    { 254, 254, 0 },
    { 0, 7, 0 },
    { 1, 7, 0 },
    { 255, 255, 0 },
};

/* The chart as it is with the Fairy type (host/types.c): Platinum's without Steel's resistance to Ghost and Dark, with
 * generation 6's matchups of the Fairy type, each attacking type's after its own (the Fairy type's last), so where a
 * defender has two types the damage is multiplied in the same order as before */
enum { TYPE_FAIRY = 18 };
static u8 fairy_chart[sizeof chart / sizeof chart[0] + 16][3];
static const u8 (*active_chart(void))[3]
{
    extern int colo_types_on(void);
    static int built;
    if (!colo_types_on()) return chart;
    if (!built) {
        built = 1;
        /* against a Fairy type: Fighting, Bug and Dark not very effective, Poison and Steel super effective, Dragon none */
        static const u8 against[][3] = { { 1, 18, 5 }, { 6, 18, 5 }, { 17, 18, 5 }, { 3, 18, 20 }, { 8, 18, 20 }, { 16, 18, 0 } };
        static const u8 fairy[][3] = { { 18, 1, 20 }, { 18, 16, 20 }, { 18, 17, 20 }, { 18, 10, 5 }, { 18, 3, 5 }, { 18, 8, 5 } };
        u32 n = 0, done = 0;
        int foresight = 0;
        for (u32 i = 0; chart[i][0] != 0xFF; i++) {
            if (chart[i][0] == 0xFE) {
                for (u32 k = 0; k < sizeof fairy / sizeof fairy[0]; k++) memcpy(fairy_chart[n++], fairy[k], 3);
                foresight = 1;
            }
            /* (Steel no longer resists Ghost or Dark: the row is left out, but its type's Fairy rows still follow it) */
            if (!(chart[i][1] == TYPE_STEEL && (chart[i][0] == TYPE_GHOST || chart[i][0] == TYPE_DARK))) memcpy(fairy_chart[n++], chart[i], 3);
            /* after an attacking type's last row before the Foresight rows (once a type) */
            u32 type = chart[i][0], next = chart[i + 1][0];
            if (!foresight && next != type && type < 32 && !(done >> type & 1)) {
                done |= 1u << type;
                for (u32 k = 0; k < sizeof against / sizeof against[0]; k++) if (against[k][0] == type) memcpy(fairy_chart[n++], against[k], 3);
            }
        }
        fairy_chart[n][0] = fairy_chart[n][1] = 0xFF; fairy_chart[n][2] = 0;
    }
    return (const u8 (*)[3])fairy_chart;
}

/* BattleSystem_TypeMatchupMultiplier: a type against two, by the chart alone, in quarters (4 is neutral) */
static u32 matchup(u32 attack, u32 type1, u32 type2)
{
    u32 e = 4;
    const u8 (*chart)[3] = active_chart();
    for (u32 i = 0; chart[i][0] != 0xFF; i++) {
        if (chart[i][0] != attack) continue;
        if (chart[i][1] == type1) e = e * chart[i][2] / 10;
        if (chart[i][1] == type2 && type1 != type2) e = e * chart[i][2] / 10;
    }
    return e;
}

/* the field's conditions the damage reads */
static u32 weather_now(void) { return (u32)fightFloorGetNowTenkouDataId(0, 1) & 0xFF; }

/* BattleSystem_CalcMoveDamage: the base damage, + 2 */
/* an alive Pokemon on this one's side (itself too) with the ability (BattleSystem_CountAbility's OUR_SIDE) */
static gptr side_ptr(int side);
static int own_side_has(gptr out, u32 ability)
{
    int side = side_of_out(out);
    for (u32 t = 0; t < 2 && side >= 0; t++) {
        gptr trainer = side_ptr(side) ? fightSideGetValidFightTrainerPtr(side_ptr(side), t) : 0;
        for (u32 k = 0; trainer && k < 2; k++) {
            gptr o = fightTrainerGetValidFightOutPokemonPtr(trainer, k);
            if (!o) continue;
            Battler x; read_battler(o, &x);
            if (x.hp && x.ability == ability) return 1;
        }
    }
    return 0;
}
static u32 base_damage(const Battler* a, const Battler* d, gptr defender_side, u32 move, u32 power, u32 type, u32 crit, u32 weather)
{
    u32 category = colo_move_category(move, type) & 0xFF;
    u32 attack = a->atk, defense = d->def, sp_attack = a->spa, sp_defense = d->spd;
    int attack_stage = a->stage_atk, defense_stage = d->stage_def, sp_attack_stage = a->stage_spa, sp_defense_stage = d->stage_spd;
    if (has_joutai(a->out, J_CHARGE) && type == TYPE_ELECTRIC) power *= 2;
    if (has_joutai(a->out, J_HELPING_HAND)) power = power * 15 / 10;
    if (a->ability == AB_TECHNICIAN && move != MOVE_STRUGGLE && power <= 60) power = power * 15 / 10;
    if (a->ability == AB_HUGE_POWER || a->ability == AB_PURE_POWER) attack *= 2;
    if (a->ability == AB_SLOW_START && slow_started(a->out)) attack /= 2;
    u32 boost = boosted_type(a->hold);
    if (boost != TYPE_NONE && boost == type) power = power * (100 + a->power) / 100;
    if (a->hold == G4_CHOICE_ATK) attack = attack * 150 / 100;
    if (a->hold == G4_CHOICE_SPATK) sp_attack = sp_attack * 150 / 100;
    if (a->hold == G4_LATI_SPECIAL && (a->species == SP_LATIOS || a->species == SP_LATIAS)) sp_attack = sp_attack * 150 / 100;
    if (d->hold == G4_LATI_SPECIAL && (d->species == SP_LATIOS || d->species == SP_LATIAS)) sp_defense = sp_defense * 150 / 100;
    if (a->hold == G4_CLAMPERL_SPATK && a->species == SP_CLAMPERL) sp_attack *= 2;
    if (d->hold == G4_CLAMPERL_SPDEF && d->species == SP_CLAMPERL) sp_defense *= 2;
    if (a->hold == G4_PIKA_SPATK_UP && a->species == SP_PIKACHU) power *= 2;
    if (d->hold == G4_DITTO_DEF_UP && d->species == SP_DITTO) defense *= 2;
    /* generation 6's Eviolite and Assault Vest (M_ITEMS) with Platinum's damage too: half again */
    if (colo_gen6_item(d, G6_EVIOLITE_4) && can_evolve_4(d->species)) { defense = defense * 150 / 100; sp_defense = sp_defense * 150 / 100; }
    if (colo_gen6_item(d, G6_ASSAULT_VEST_4)) sp_defense = sp_defense * 150 / 100;
    if (a->hold == G4_CUBONE_ATK_UP && (a->species == SP_CUBONE || a->species == SP_MAROWAK || a->species == SP_MAROWAK_ALOLA)) attack *= 2;
    if (a->hold == G4_DIALGA_BOOST && (type == TYPE_DRAGON || type == TYPE_STEEL) && a->species == SP_DIALGA) power = power * (100 + a->power) / 100;
    if (a->hold == G4_PALKIA_BOOST && (type == TYPE_DRAGON || type == TYPE_WATER) && a->species == SP_PALKIA) power = power * (100 + a->power) / 100;
    if (a->hold == G4_GIRATINA_BOOST && (type == TYPE_DRAGON || type == TYPE_GHOST) && a->species == SP_GIRATINA) power = power * (100 + a->power) / 100;
    if (a->hold == G4_POWER_UP_PHYS && category == PHYSICAL) power = power * (100 + a->power) / 100;
    if (a->hold == G4_POWER_UP_SPEC && category == SPECIAL) power = power * (100 + a->power) / 100;
    if (ignorable(a, d, AB_THICK_FAT) && (type == TYPE_FIRE || type == TYPE_ICE)) power /= 2;
    if (a->ability == AB_HUSTLE) attack = attack * 150 / 100;
    if (a->ability == AB_GUTS && a->status) attack = attack * 150 / 100;
    if (ignorable(a, d, AB_MARVEL_SCALE) && d->status) defense = defense * 150 / 100;
    /* Plus and Minus: the other on the attacker's own side (COUNT_ALIVE_BATTLERS_OUR_SIDE), where Ruby's looks anywhere */
    if (a->ability == AB_PLUS && own_side_has(a->out, AB_MINUS)) sp_attack = sp_attack * 150 / 100;
    if (a->ability == AB_MINUS && own_side_has(a->out, AB_PLUS)) sp_attack = sp_attack * 150 / 100;
    if (type == TYPE_ELECTRIC && fightFloorCheckFightOutPokemonPtrAryJoutaiDataId(0, J_MUD_SPORT)) power /= 2;
    if (type == TYPE_FIRE && fightFloorCheckFightOutPokemonPtrAryJoutaiDataId(0, J_WATER_SPORT)) power /= 2;
    if (a->hp <= a->max_hp / 3) {
        if ((type == TYPE_GRASS && a->ability == AB_OVERGROW) || (type == TYPE_FIRE && a->ability == AB_BLAZE) ||
            (type == TYPE_WATER && a->ability == AB_TORRENT) || (type == TYPE_BUG && a->ability == AB_SWARM))
            power = power * 150 / 100;
    }
    if (type == TYPE_FIRE && ignorable(a, d, AB_HEATPROOF)) power /= 2;
    if (type == TYPE_FIRE && ignorable(a, d, AB_DRY_SKIN)) power = power * 125 / 100;
    if (a->ability == AB_SIMPLE) { attack_stage = clamp_stage(attack_stage * 2); sp_attack_stage = clamp_stage(sp_attack_stage * 2); }
    if (ignorable(a, d, AB_SIMPLE)) { defense_stage = clamp_stage(defense_stage * 2); sp_defense_stage = clamp_stage(sp_defense_stage * 2); }
    if (ignorable(a, d, AB_UNAWARE)) attack_stage = sp_attack_stage = 0;
    if (a->ability == AB_UNAWARE) defense_stage = sp_defense_stage = 0;
    if (a->ability == AB_RIVALRY && a->gender != 2 && d->gender != 2) power = a->gender == d->gender ? power * 125 / 100 : power * 75 / 100;
    if (a->ability == AB_IRON_FIST && (move_flags(move) & FLAG_PUNCH)) power = power * 12 / 10;
    if (weather) {   /* fightFloorGetNowTenkouDataId(.., 1) is none under Cloud Nine and Air Lock */
        if (weather == WEATHER_SUN && a->ability == AB_SOLAR_POWER) sp_attack = sp_attack * 15 / 10;
        if (weather == WEATHER_SANDSTORM && (d->types[0] == TYPE_ROCK || d->types[1] == TYPE_ROCK)) sp_defense = sp_defense * 15 / 10;
        if (weather == WEATHER_SUN && fightFloorCheckFightOutPokemonPtrAryPokemonTokuseiDataId(0, AB_FLOWER_GIFT, 0, 0) && colo_gen4_side_has_ability(a->out, AB_FLOWER_GIFT))
            attack = attack * 15 / 10;
        if (weather == WEATHER_SUN && !breaks_mold(a->ability) && colo_gen4_side_has_ability(d->out, AB_FLOWER_GIFT))
            sp_defense = sp_defense * 15 / 10;
    }
    if ((wazaGetStatus(0, move, 9, 0) & 0xFFFF) == MOVE_EXPLOSION_EFFECT) defense /= 2;

    int doubles = (fightFloorGetStatus(0, 0, 0x19, 0) & 0xFFFF) >= 2;
    int defenders = fightFloorGetValidFightOutPokemonCount(0, 1, d->out, 0);
    u32 damage = 0, divisor;
    if (category == PHYSICAL) {
        damage = crit > 1 ? (attack_stage > 0 ? staged(attack_stage, attack) : attack) : staged(attack_stage, attack);
        damage *= power;
        damage *= a->level * 2 / 5 + 2;
        divisor = crit > 1 ? (defense_stage < 0 ? staged(defense_stage, defense) : defense) : staged(defense_stage, defense);
        damage /= divisor ? divisor : 1;
        damage /= 50;
        if (has_joutai(a->out, J_BURN) && a->ability != AB_GUTS) damage /= 2;
        if (fightSideIsJoutaiDataId(defender_side, J_REFLECT) == 1 && crit == 1 && (wazaGetStatus(0, move, 9, 0) & 0xFFFF) != MOVE_BRICK_BREAK_EFFECT)
            damage = doubles && defenders == 2 ? damage * 2 / 3 : damage / 2;
    } else if (category == SPECIAL) {
        damage = crit > 1 ? (sp_attack_stage > 0 ? staged(sp_attack_stage, sp_attack) : sp_attack) : staged(sp_attack_stage, sp_attack);
        damage *= power;
        damage *= a->level * 2 / 5 + 2;
        divisor = crit > 1 ? (sp_defense_stage < 0 ? staged(sp_defense_stage, sp_defense) : sp_defense) : staged(sp_defense_stage, sp_defense);
        damage /= divisor ? divisor : 1;
        damage /= 50;
        if (fightSideIsJoutaiDataId(defender_side, J_LIGHT_SCREEN) == 1 && crit == 1 && (wazaGetStatus(0, move, 9, 0) & 0xFFFF) != MOVE_BRICK_BREAK_EFFECT)
            damage = doubles && defenders == 2 ? damage * 2 / 3 : damage / 2;
    }
    /* both foes (the game's target 4) and everyone around (6) lose a quarter in a double battle: with two foes up, and
     * with two Pokemon up besides the one hit (BattleSystem_CountAliveBattlers) */
    u32 range = wazaGetStatus(0, move, 5, 0) & 0xFF;
    if (doubles && range == 4 && defenders == 2) damage = damage * 3 / 4;
    if (doubles && range == 6 && colo_gen4_others_alive(d->out) >= 2) damage = damage * 3 / 4;
    if (weather) {
        if (weather == WEATHER_RAIN) { if (type == TYPE_FIRE) damage /= 2; else if (type == TYPE_WATER) damage = damage * 15 / 10; }
        if (weather != WEATHER_SUN && !tenkouDataBiosGetSolarFlag((u16)weather) && move == MOVE_SOLAR_BEAM) damage /= 2;
        if (weather == WEATHER_SUN) { if (type == TYPE_FIRE) damage = damage * 15 / 10; else if (type == TYPE_WATER) damage /= 2; }
    }
    if (has_joutai(a->out, J_FLASH_FIRE) && type == TYPE_FIRE) damage = damage * 15 / 10;
    return damage + 2;
}

/* Fire Fang hits through Wonder Guard in Platinum: MoveIsOnDamagingTurn takes its effect for a charging move's */
enum { MOVE_FIRE_FANG = 424 + NEW_MOVE };
int colo_gen4_skips_wonder_guard(u32 move) { return colo_gen4_rules() && !colo_mechanic(M_MOVES) && (move & 0xFFFF) == MOVE_FIRE_FANG; }   /* (Platinum's quirk, gone from generation 5) */
/* the moves that thaw their user as they're used: Flame Wheel and Sacred Fire (the game's effect 0x7D), Flare Blitz */
int colo_gen4_thaws(u32 effect)
{
    return (effect & 0xFFFF) == 0x7D || (colo_gen4_rules() && (effect & 0xFFFF) == GAME_EFFECTS + 5 /* Flare Blitz's */) ||
           (colo_gen4_rules() && colo_mechanic(M_MOVES) && g6_effect_thaws(effect & 0xFFFF));   /* (Scald, Steam Eruption, Fusion Flare) */
}
/* a frozen target thawed by the hit (the game's: a special hit of a Fire move by its row), under Generation 4's rules
 * (AFTER_MOVE_EFFECT_THAW_DEFENDER): any damaging hit whose type as used is Fire (CalcCurrentMoveType: Hidden Power,
 * Weather Ball, Natural Gift; Normal with Normalize) */
int colo_gen4_thaws_target(gptr defender, gptr attacker, u32 move, int game)
{
    if (!colo_gen4_rules()) return game;
    u32 took = (pokemonGetStatus(defender, 0, 0x11C, 0) & 0xFFFF) || (pokemonGetStatus(defender, 0, 0x11E, 0) & 0xFFFF);
    u32 type = fightOutPokemonGetTokuseiDataId(attacker) == AB_NORMALIZE ? TYPE_NORMAL : wazaGetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x30, 0) & 0xFFFF;
    return took && (type == TYPE_FIRE || g6_thaws(fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF));
    (void)move;
}

/* BattleSystem_ApplyTypeChart: STAB, the chart, Wonder Guard and the last modifiers; *e is the effectiveness in
 * quarters (0, 1, 2, 4 neutral, 8, 16) for the caller */
static u32 type_chart(const Battler* a, const Battler* d, u32 move, u32 type, u32 power, u32 damage, u32* e)
{
    *e = 4;
    /* Struggle, and Colosseum's Shadow Rush: its row says Normal, but the game's own type check passes it by
     * (fightSeqWazaTypeCalc), so it has no STAB and hits every type, Ghosts too, as it does without these rules */
    if (move == MOVE_STRUGGLE || move == MOVE_SHADOW_RUSH) return damage;
    if (has_type(a, type)) damage = a->ability == AB_ADAPTABILITY ? damage * 2 : damage * 15 / 10;
    u32 stab_damage = damage;
    int super = 0, not_very = 0, immune = 0;
    const u8 (*chart)[3] = active_chart();
    /* (Thousand Arrows hits what floats too: Showdown's ignoreImmunity Ground) */
    int down = d->hold == G4_SPEED_DOWN_GROUNDED || colo_gen4_gravity() || g6_grounded(d->out) || g6_hits_floating(move);
    if ((ignorable(a, d, AB_LEVITATE) || g6i_balloon(d)) && type == TYPE_GROUND && !down) immune = 1;
    else if ((colo_gen4_magnet_rise(d->out) || g6_floating(d->out)) && type == TYPE_GROUND && !down) immune = 1;
    else {
        for (u32 i = 0; chart[i][0] != 0xFF; i++) {
            if (chart[i][0] == 0xFE) {
                if (has_joutai(d->out, J_FORESIGHT) || a->ability == AB_SCRAPPY) break;
                continue;
            }
            if (chart[i][0] != type) continue;
            for (int slot = 0; slot < 3; slot++) {
                u32 dt = slot < 2 ? d->types[slot] : d->type3;
                if (slot == 2 && (dt == TYPE_NONE || dt == d->types[0] || dt == d->types[1])) continue;
                if (chart[i][1] != dt || (slot == 1 && d->types[0] == d->types[1])) continue;
                /* BasicTypeMulApplies: Iron Ball, Ingrain, Roost and Gravity ground a Flying type; Miracle Eye lifts
                 * the Dark type's immunity */
                int flying_immunity = chart[i][1] == TYPE_FLYING && chart[i][2] == 0;
                if (flying_immunity && (d->hold == G4_SPEED_DOWN_GROUNDED || has_joutai(d->out, J_INGRAIN) || colo_gen4_gravity() || g6_grounded(d->out))) continue;
                if (chart[i][1] == TYPE_FLYING && colo_gen4_roosting(d->out)) continue;
                if (chart[i][1] == TYPE_DARK && chart[i][2] == 0 && colo_gen4_miracle_eye(d->out)) continue;
                u32 mul = chart[i][2];
                if (mul == 0 && g6i_ring_target(d)) continue;   /* (a Ring Target's holder: no type immunity) */
                if (damage) { damage = damage * mul / 10; if (!damage && mul) damage = 1; }
                if (mul == 0) { immune = 1; super = not_very = 0; }
                else if (!power) {}   /* a move of no power is neither super effective nor not very (ApplyTypeMultiplier) */
                else if (mul == 5) { if (super) super--; else not_very++; }
                else if (mul == 20) { if (not_very) not_very--; else super++; }
            }
        }
    }
    *e = immune ? 0 : super ? 4u << super : not_very ? 4u >> not_very : 4;
    {   /* generations 5 and 6's moves that meet types otherwise (Freeze-Dry, Flying Press, Thousand Arrows) */
        int handled = 0;
        u32 was = *e, now = g6_effectiveness(a, d, move, type, was, &handled);
        if (now != was || handled) {
            if (now > 64) now = 64;
            damage = stab_damage * now / 4;
            if (now && stab_damage && !damage) damage = 1;
            *e = now; immune = !now; super = 0; not_very = 0;
            for (u32 q = now; q > 4; q /= 2) super++;
            for (u32 q = now; q && q < 4; q *= 2) not_very++;
        }
    }
    if (immune) return 0;
    if (ignorable(a, d, AB_WONDER_GUARD) && !super && power && !colo_gen4_skips_wonder_guard(move)) { *e = 0; return 0; }
    if (super && power) {
        if (ignorable(a, d, AB_FILTER) || ignorable(a, d, AB_SOLID_ROCK)) { damage = damage * 3 / 4; if (!damage) damage = 1; }
        if (a->hold == G4_POWER_UP_SE) damage = damage * (100 + a->power) / 100;
    }
    if (not_very && power && a->ability == AB_TINTED_LENS) damage *= 2;
    return damage;
}


/* The power of a move whose power isn't its own row's (Platinum's BtlCmd_Calc*Power and the scripts that set it) */
enum { MOVE_HIDDEN_POWER_ = 237, MOVE_KNOCK_OFF_ = 282 };
static u32 colo_gen4_move_power(gptr attacker, gptr defender, u32 move, u32 power)
{
    Battler d;
    { u32 own = g6_power(attacker, defender, move, power); if (own) return own; }
    /* generation 6's move effects (M_MOVES), as Showdown's: Hidden Power is always 60 (only its type is the user's
     * IVs'); Knock Off does half again (its 65 to 97, Showdown's chainModify(1.5)) when the target holds an item;
     * Wring Out and Crush Grip by generation 5's formula, the target's HP in 4096ths */
    if (colo_mechanic(M_MOVES)) {
        if (move == MOVE_HIDDEN_POWER_) return 60;
        if (move == MOVE_KNOCK_OFF_) {   /* (not an item the target can't lose: Showdown's TakeItem check) */
            u32 item = fightOutPokemonGetSoubiItemDataId(defender) & 0xFFFF;
            return item && !g6_item_fixed(defender, item) ? (power * 6144 + 2047) / 4096 : power;
        }
        if (move == MOVE_WRING_OUT || move == MOVE_CRUSH_GRIP) {
            read_battler(defender, &d);
            u32 part = d.max_hp ? (u32)((u64)d.hp * 4096 / d.max_hp) : 0;
            power = (120 * (100 * part) + 2047) / 4096 / 100;
            return power ? power : 1;
        }
    }
    switch (move) {
    case 175: case 179: {   /* Flail, Reversal (BtlCmd_CalcFlailPower): by the HP bar's 64 pixels */
        static const u8 table[6][2] = { { 1, 200 }, { 5, 150 }, { 12, 100 }, { 21, 80 }, { 42, 40 }, { 64, 20 } };
        Battler a; read_battler(attacker, &a);
        if (colo_mechanic(M_MOVES)) {   /* generation 5 on's (Showdown's): the HP in 48ths, at least 1 */
            u32 ratio = a.max_hp ? a.hp * 48 / a.max_hp : 0;
            if (ratio < 1) ratio = 1;
            return ratio < 2 ? 200 : ratio < 5 ? 150 : ratio < 10 ? 100 : ratio < 17 ? 80 : ratio < 33 ? 40 : 20;
        }
        u32 pixels = a.max_hp ? (u8)(a.hp * 64 / a.max_hp) : 0, i;
        if (!pixels && a.hp) pixels = 1;
        for (i = 0; i < 5 && pixels > table[i][0]; i++) {}
        return table[i][1];
    }
    case MOVE_GYRO_BALL: {   /* the speeds the turn's order was worked out with (monSpeedValues) */
        Volatile *va = vol(attacker), *vd = vol(defender);
        u32 sa = va && va->speed ? va->speed : 1, sd = vd ? vd->speed : 0;
        if (!colo_gen4_rules()) {   /* (the game's own order keeps no speeds: theirs now) */
            Battler a; read_battler(attacker, &a); read_battler(defender, &d);
            sa = speed_of(attacker, &a); sd = speed_of(defender, &d);
            if (!sa) sa = 1;
        }
        power = 1 + 25 * sd / sa;
        return power > 150 ? 150 : power;
    }
    case MOVE_BRINE:
        read_battler(defender, &d);
        return d.hp > d.max_hp / 2 ? power : power * 2;
    case MOVE_PUNISHMENT: {
        u32 sum = 0;
        for (u32 field = 0xE6; field <= 0xEC; field++) { u32 stage = pokemonGetStatus(defender, 0, field, 0) & 0xFF; if (stage > 6) sum += stage - 6; }
        power = 60 + 20 * sum;
        return power > 200 ? 200 : power;
    }
    case MOVE_WRING_OUT:
    case MOVE_CRUSH_GRIP:
        read_battler(defender, &d);
        return 1 + 120 * d.hp / (d.max_hp ? d.max_hp : 1);
    case MOVE_PAYBACK: {   /* the target has had its turn (BtlCmd_CalcPaybackPower): it moved, or came out; with
                            * generation 5 and 6's moves, one that came out this turn hasn't (Showdown's newlySwitched) */
        Volatile* vd = vol(defender);
        if (colo_mechanic(M_MOVES) && vd && vd->entered_turn == g4.total_turns + 1) return power;
        return colo_gen4_moved(defender) ? power * 2 : power;
    }
    case MOVE_ASSURANCE: {   /* the target was hurt this turn */
        Volatile* vd = vol(defender);
        return vd && vd->hurt ? power * 2 : power;
    }
    case MOVE_TRUMP_CARD: {   /* by the PP left, after this use's, of the move its user chose (ATTACKER_MOVE_SLOT:
                               * the move that called it, when one did) */
        static const u8 by_pp[] = { 200, 80, 60, 50, 40 };
        gptr p = fightOutPokemonGetPokemonPtr(attacker);
        Volatile* va = vol(attacker);
        u32 pp = 4, chosen = va && va->chosen_move ? va->chosen_move : move;
        for (u32 slot = 0; slot < 4; slot++)
            if ((pokemonGetStatus(p, 0, 0x7F, slot) & 0xFFFF) == chosen) { pp = pokemonGetStatus(p, 0, 0x80, slot) & 0xFF; break; }
        return by_pp[pp > 4 ? 4 : pp];
    }
    }
    return power;
}

/* A later generation's move under the game's own rules, whose damage (wsCmd05, XD's WS_DAMAGE_CALC) is by the power in
 * the move's row or the one its script set (power, 0 for none): the moves whose power is worked out (Heat Crash, Gyro
 * Ball, Fling) have 1 there, or their least, and hit for next to nothing (GitHub issue 623). The game's own moves, and
 * every move under a later generation's rules (colo_gen4_cmd05), keep what they have. */
u32 colo_later_move_power(gptr attacker, gptr defender, u32 move, u32 power)
{
    move &= 0xFFFF; power &= 0xFFFF;
    if (colo_gen4_rules() || move < 355 + NEW_MOVE || !attacker || !defender) return power;
    u32 own = power ? power : wazaGetStatus(0, move, 7, 0) & 0xFFFF;
    if (!own) return power;
    if (g4.move_power) own = g4.move_power;   /* Natural Gift's Berry, Fling's item */
    own = colo_gen4_move_power(attacker, defender, move, own);
    if (logging()) colo_log("gen4: move %u's power %u (the game's rules)\n", move, own);
    return own;
}

/* Judgment's type: its holder's plate's (Platinum's BATTLE_EFFECT_JUDGEMENT) */
static u32 judgment_type(gptr attacker, u32 type)
{
    Battler a;
    read_battler(attacker, &a);
    if (a.hold >= G4_ARCEUS_FIRE && a.hold <= G4_ARCEUS_STEEL) return boosted_type(a.hold);
    if (colo_mechanic(M_ITEMS) && a.hold == G6_HOLD_PIXIE_PLATE) return 18;   /* (generation 6's Pixie Plate: Fairy) */
    return type;
}

/* the damage the move being used does, worked out in full, and what of it there is before the type chart (for the
 * game's own type check to multiply, for its messages) */
static u32 final_damage, before_type;
static int pending;

/* ---- generation 5 and 6's damage (M_DAMAGE), as Pokemon Showdown works it out (sim/battle-actions.ts getDamage and
 * modifyDamage, its generation 6 mod's): the move's power, then the attacker's attacking stat and the defender's
 * defending one, each with their boosts as a chain of modifiers in 4096ths (chain), the base damage, then in order the
 * spread, the weather, the critical hit (1.5 times), the random roll, STAB, the type chart, a burn, and the final
 * modifiers (screens, Life Orb, Expert Belt, Tinted Lens, Filter, Metronome, Sniper). Each modifier rounds as Showdown's
 * do (modify: half rounds down). The abilities and items are those Platinum's base damage has (base_damage above), as
 * generation 6 has them, and generation 6's own (Eviolite, Assault Vest: host/gen6items) */
static u32 modify(u32 value, u32 m) { return (u32)(((u64)value * m + 2047) / 4096); }
static u32 chain(u32 prev, u32 next) { return (u32)(((u64)prev * next + 2048) >> 12); }
int colo_gen6_item(const void* battler, u32 which);   /* (below: generation 6's held items) */
enum { G6_ASSAULT_VEST = 1, G6_EVIOLITE, G6_ROCKY_HELMET, G6_WEAKNESS_POLICY };   /* (gen6_items.h's order) */
static int can_evolve(u32 species);
/* Generation 6's held items (gen6_items.h), with M_ITEMS: whether the battler holds `which` (and may use it: not under
 * Embargo or Klutz, as read_battler's hold has it) */
int colo_gen6_item(const void* battler, u32 which)
{
    const Battler* b = battler;
    return b && colo_mechanic(M_ITEMS) && b->hold == G6_HOLD_ASSAULT_VEST + which - G6_ASSAULT_VEST;
}
/* Eviolite: a species that evolves (its row has an evolution) */
#if COLO_XD
enum { SP_EVOLUTIONS = 0xA6 };
#else
enum { SP_EVOLUTIONS = 0x9C };
#endif
extern gptr pokemonDataBiosGetPtr(u16 species);
static int can_evolve(u32 species)
{
    gptr row = pokemonDataBiosGetPtr((u16)species);
    return row && rd8(row + SP_EVOLUTIONS) != 0;
}
static u32 calc6(const Battler* a, const Battler* d, gptr defender_side, u32 move, u32 power, u32 type, u32 crit, u32 power_mul)
{
    u32 category = g7_category(a->out, move, colo_move_category(move, type) & 0xFF);   /* (Photon Geyser's: host/gen7_moves.inc) */
    u32 weather = weather_now();
    int physical = category == PHYSICAL;
    /* the move's power */
    u32 bp = power * (power_mul == 12 ? 10 : power_mul) / 10, m = 4096;
    if (power_mul == 12) m = chain(m, 4915);   /* Reckless (colo_gen4_cmd05's 12) */
    if (has_joutai(a->out, J_CHARGE) && type == TYPE_ELECTRIC) m = chain(m, 8192);
    if (has_joutai(a->out, J_HELPING_HAND)) m = chain(m, 6144);
    if (a->ability == AB_TECHNICIAN && move != MOVE_STRUGGLE && bp <= 60) m = chain(m, 6144);
    u32 boost = boosted_type(a->hold);
    if (boost != TYPE_NONE && boost == type) m = chain(m, 4915);
    if (a->hold == G4_DIALGA_BOOST && (type == TYPE_DRAGON || type == TYPE_STEEL) && a->species == SP_DIALGA) m = chain(m, 4915);
    if (a->hold == G4_PALKIA_BOOST && (type == TYPE_DRAGON || type == TYPE_WATER) && a->species == SP_PALKIA) m = chain(m, 4915);
    if (a->hold == G4_GIRATINA_BOOST && (type == TYPE_DRAGON || type == TYPE_GHOST) && a->species == SP_GIRATINA) m = chain(m, 4915);
    if (a->hold == G4_POWER_UP_PHYS && physical) m = chain(m, 4505);
    if (a->hold == G4_POWER_UP_SPEC && !physical) m = chain(m, 4505);
    if (a->ability == AB_RIVALRY && a->gender != 2 && d->gender != 2) m = chain(m, a->gender == d->gender ? 5120 : 3072);
    if (a->ability == AB_IRON_FIST && (move_flags(move) & FLAG_PUNCH)) m = chain(m, 4915);
    if (type == TYPE_FIRE && ignorable(a, d, AB_HEATPROOF)) m = chain(m, 2048);
    if (type == TYPE_FIRE && ignorable(a, d, AB_DRY_SKIN)) m = chain(m, 5120);
    /* (generation 6's Sports are the field's, 5 turns; else the user's while it's out) */
    int mud = colo_mechanic(M_MOVES) ? g6_sport(0) : fightFloorCheckFightOutPokemonPtrAryJoutaiDataId(0, J_MUD_SPORT) != 0;
    int water = colo_mechanic(M_MOVES) ? g6_sport(1) : fightFloorCheckFightOutPokemonPtrAryJoutaiDataId(0, J_WATER_SPORT) != 0;
    if (type == TYPE_ELECTRIC && mud) m = chain(m, 1352);
    if (type == TYPE_FIRE && water) m = chain(m, 1352);
    if (weather && weather != WEATHER_SUN && !tenkouDataBiosGetSolarFlag((u16)weather) && (move == MOVE_SOLAR_BEAM || g6_national(move) == 669 /* Solar Blade */)) m = chain(m, 2048);
    if (colo_gen4_me_first(a->out)) m = chain(m, 6144);
    { u32 t = g6_terrain_power(a->out, d->out, move, type); if (t != 4096) m = chain(m, t); }
    { u32 t = g6_ability_power(a, d, move, type); if (t != 4096) m = chain(m, t); }
    { u32 t = g6_item_power(a, move, type); if (t != 4096) m = chain(m, t); }
    { u32 t = g7i_power(a, type); if (t != 4096) m = chain(m, t); }   /* (generation 7's Soul Dew) */
    { u32 t = g7a_power(a, d, move, type, physical); if (t != 4096) m = chain(m, t); }   /* (Battery, Normalize: host/gen7_abilities.inc) */
    bp = modify(bp, m);
    if (!bp) bp = 1;
    /* the attacker's attacking stat, the defender's defending one */
    u32 attack = physical ? a->atk : a->spa, defense = physical ? d->def : d->spd;
    int astage = physical ? a->stage_atk : a->stage_spa, dstage = physical ? d->stage_def : d->stage_spd;
    if (a->ability == AB_SIMPLE && !colo_mechanic(M_ABILITIES)) astage = clamp_stage(astage * 2);   /* (generation 5's Simple doubles the change itself) */
    if (ignorable(a, d, AB_SIMPLE) && !colo_mechanic(M_ABILITIES)) dstage = clamp_stage(dstage * 2);
    if (ignorable(a, d, AB_UNAWARE)) astage = 0;
    if (a->ability == AB_UNAWARE) dstage = 0;
    g6_stats(a, d, move, physical, &attack, &defense, &astage, &dstage);
    if (crit > 1) { if (astage < 0) astage = 0; if (dstage > 0) dstage = 0; }
    attack = staged(astage, attack);
    defense = staged(dstage, defense);
    u32 am = 4096, dm = 4096;
    if (physical) {
        if (a->ability == AB_HUGE_POWER || a->ability == AB_PURE_POWER) am = chain(am, 8192);
        if (a->ability == AB_HUSTLE) am = chain(am, 6144);
        if (a->ability == AB_GUTS && a->status) am = chain(am, 6144);
        if (a->hold == G4_CHOICE_ATK) am = chain(am, 6144);
        if (a->hold == G4_CUBONE_ATK_UP && (a->species == SP_CUBONE || a->species == SP_MAROWAK || a->species == SP_MAROWAK_ALOLA)) am = chain(am, 8192);
        if (weather == WEATHER_SUN && fightFloorCheckFightOutPokemonPtrAryPokemonTokuseiDataId(0, AB_FLOWER_GIFT, 0, 0) && colo_gen4_side_has_ability(a->out, AB_FLOWER_GIFT))
            am = chain(am, 6144);
        if (a->ability == AB_SLOW_START && slow_started(a->out)) am = chain(am, 2048);
    } else {
        if (a->hold == G4_CHOICE_SPATK) am = chain(am, 6144);
        if (a->hold == G4_LATI_SPECIAL && (a->species == SP_LATIOS || a->species == SP_LATIAS) && !colo_mechanic(M_GEN7_ITEMS)) am = chain(am, 6144);
        if (a->hold == G4_CLAMPERL_SPATK && a->species == SP_CLAMPERL) am = chain(am, 8192);
        if (weather == WEATHER_SUN && a->ability == AB_SOLAR_POWER) am = chain(am, 6144);
        if (colo_mechanic(M_ABILITIES)) {   /* (generation 5 on: a partner with either, Showdown's allies()) */
            if ((a->ability == AB_PLUS || a->ability == AB_MINUS) && g6_plus_minus_partner(a->out)) am = chain(am, 6144);
        } else {
            if (a->ability == AB_PLUS && own_side_has(a->out, AB_MINUS)) am = chain(am, 6144);
            if (a->ability == AB_MINUS && own_side_has(a->out, AB_PLUS)) am = chain(am, 6144);
        }
    }
    /* the defending stat's modifiers by the stat the move hits (Psyshock, Psystrike and Secret Sword hit Defense:
     * Showdown's ModifyDef) */
    int hits_def = physical || g6_hits_defense(move);
    if (hits_def) {
        if (ignorable(a, d, AB_MARVEL_SCALE) && d->status) dm = chain(dm, 6144);
        if (d->hold == G4_DITTO_DEF_UP && d->species == SP_DITTO) dm = chain(dm, 8192);
    } else {
        if (d->hold == G4_LATI_SPECIAL && (d->species == SP_LATIOS || d->species == SP_LATIAS) && !colo_mechanic(M_GEN7_ITEMS)) dm = chain(dm, 6144);
        if (d->hold == G4_CLAMPERL_SPDEF && d->species == SP_CLAMPERL) dm = chain(dm, 8192);
        if (weather == WEATHER_SUN && !breaks_mold(a->ability) && colo_gen4_side_has_ability(d->out, AB_FLOWER_GIFT)) dm = chain(dm, 6144);
        if (colo_gen6_item(d, G6_ASSAULT_VEST)) dm = chain(dm, 6144);
    }
    if (a->hold == G4_PIKA_SPATK_UP && a->species == SP_PIKACHU) am = chain(am, 8192);   /* (Light Ball: both, from generation 4's Fling on) */
    if (has_joutai(a->out, J_FLASH_FIRE) && type == TYPE_FIRE) am = chain(am, 6144);
    if (a->hp <= a->max_hp / 3 && ((type == TYPE_GRASS && a->ability == AB_OVERGROW) || (type == TYPE_FIRE && a->ability == AB_BLAZE) ||
        (type == TYPE_WATER && a->ability == AB_TORRENT) || (type == TYPE_BUG && a->ability == AB_SWARM)))
        am = chain(am, 6144);
    if (ignorable(a, d, AB_THICK_FAT) && (type == TYPE_FIRE || type == TYPE_ICE)) am = chain(am, 2048);
    if (colo_gen6_item(d, G6_EVIOLITE) && can_evolve(d->species)) dm = chain(dm, 6144);
    { u32 t = g6_ability_attack(a, d, physical); if (t != 4096) am = chain(am, t); }
    { u32 t = g7a_attack(a, d, type); if (t != 4096) am = chain(am, t); }   /* (Steelworker, Water Bubble, Stakeout) */
    { u32 t = g6_ability_defense(a, d, hits_def); if (t != 4096) dm = chain(dm, t); }
    attack = modify(attack, am);
    defense = modify(defense, dm);
    if (!hits_def && weather == WEATHER_SANDSTORM && (d->types[0] == TYPE_ROCK || d->types[1] == TYPE_ROCK)) defense = modify(defense, 6144);
    if (!defense) defense = 1;
    u32 damage = (u32)(((u64)(a->level * 2 / 5 + 2) * bp * attack) / defense) / 50 + 2;
    /* modifyDamage */
    int doubles = (fightFloorGetStatus(0, 0, 0x19, 0) & 0xFFFF) >= 2;
    int defenders = fightFloorGetValidFightOutPokemonCount(0, 1, d->out, 0);
    u32 range = wazaGetStatus(0, move, 5, 0) & 0xFF;
    if (doubles && ((range == 4 && defenders == 2) || (range == 6 && colo_gen4_others_alive(d->out) >= 2))) damage = modify(damage, 3072);
    else if (g6m_bond_now) damage = modify(damage, g7a_on() ? 1024 : 2048);   /* (Parental Bond's second hit: host/gen6_mega.inc; a quarter, generation 7) */
    if (weather == WEATHER_RAIN) { if (type == TYPE_WATER) damage = modify(damage, 6144); else if (type == TYPE_FIRE) damage = modify(damage, 2048); }
    if (weather == WEATHER_SUN) { if (type == TYPE_FIRE) damage = modify(damage, 6144); else if (type == TYPE_WATER) damage = modify(damage, 2048); }
    if (crit > 1) damage = damage * 3 / 2;
    u32 roll = g4.max_roll ? 100 : 100 - GSrand() % 16;
    damage = damage * roll / 100;
    if (has_type(a, type) || g6_force_stab()) damage = modify(damage, a->ability == AB_ADAPTABILITY ? 8192 : 6144);
    before_type = damage ? damage : 1;
    u32 e;
    type_chart(a, d, move, type, wazaGetStatus(0, move, 7, 0) & 0xFFFF, 0, &e);   /* (its effectiveness, and immunities) */
    g4.hit_type = type; g4.hit_e = e; g4.hit_counted = 1;
    if (!e) return 0;
    for (u32 q = e; q > 4; q /= 2) damage *= 2;
    for (u32 q = e; q < 4; q *= 2) damage /= 2;
    if (physical && has_joutai(a->out, J_BURN) && a->ability != AB_GUTS && !(colo_mechanic(M_MOVES) && move == MOVE_FACADE)) damage = modify(damage, 2048);
    /* the final modifiers */
    u32 fm = 4096;
    u32 effect = wazaGetStatus(0, move, 9, 0) & 0xFFFF;
    if (crit == 1 && effect != MOVE_BRICK_BREAK_EFFECT && !g6_infiltrates(a) && fightSideIsJoutaiDataId(defender_side, physical ? J_REFLECT : J_LIGHT_SCREEN) == 1)
        fm = chain(fm, doubles ? 2732 : 2048);   /* (generation 5 on: in any double battle, Showdown's activePerHalf) */
    { u32 t = g7_veil(a, defender_side, side_of_out(d->out), physical, crit, effect, doubles); if (t != 4096) fm = chain(fm, t); }   /* (Aurora Veil) */
    if (e < 4 && a->ability == AB_TINTED_LENS) fm = chain(fm, 8192);
    if (e > 4 && (ignorable(a, d, AB_FILTER) || ignorable(a, d, AB_SOLID_ROCK))) fm = chain(fm, 3072);
    if (crit > 1 && a->ability == AB_SNIPER) fm = chain(fm, 6144);
    if (a->hold == G4_BOOST_REPEATED) {   /* (Showdown's dmgMod: 4096, 4915, 5734, 6553, 7372, 8192) */
        static const u16 by_turns[6] = { 4096, 4915, 5734, 6553, 7372, 8192 };
        u32 n = colo_gen4_metronome_turns(a->out);
        fm = chain(fm, by_turns[n > 5 ? 5 : n]);
    }
    if (e > 4 && a->hold == G4_POWER_UP_SE) fm = chain(fm, 4915);
    if (a->hold == G4_HP_DRAIN_ON_ATK) fm = chain(fm, 5324);
    { u32 t = g6_ability_final(a, d); if (t != 4096) fm = chain(fm, t); }
    { u32 t = g7a_final(a, d, move, type, e); if (t != 4096) fm = chain(fm, t); }   /* (Shadow Shield, Prism Armor, Fluffy, Neuroforce) */
    if (g6_punishes_minimize(move, 0) && has_joutai(d->out, 0x23)) fm = chain(fm, 8192);   /* (generation 6's: a Minimized target) */
    damage = modify(damage, fm);
    if (!damage) damage = 1;
    if (logging())
        colo_log("gen6: move %u type %u %s power %u, atk %u def %u, crit %u, roll %u, effect %u/4: %u\n", move, type,
                 physical ? "physical" : "special", bp, attack, defense, crit, roll, e, damage);
    damage = g6z_damage(a->out, d->out, damage);   /* (a Z-Move through protection: a quarter) */
    damage = g7a_disguise(a, d, damage);           /* (Disguise's decoy: host/gen7_abilities.inc) */
    return damage;
}

static u32 calc(gptr attacker_out, gptr defender_out, gptr defender_side, u32 move, u32 power, u32 type, u32 crit, u32 power_mul)
{
    Battler a, d;
    read_battler(attacker_out, &a);
    read_battler(defender_out, &d);
    u32 category = g7_category(attacker_out, move, colo_move_category(move, type) & 0xFF);
    if (category != PHYSICAL && category != SPECIAL) return 0;
    if (a.ability == AB_NORMALIZE) type = TYPE_NORMAL;
    if (colo_mechanic(M_DAMAGE)) return calc6(&a, &d, defender_side, move, power, type, crit, power_mul);
    u32 movepower = power * power_mul / 10;
    if (crit == 2 && a.ability == AB_SNIPER) crit = 3;
    /* BattleScript_CalcMoveDamage: the base, times the critical hit, Life Orb, Metronome and Me First */
    u32 damage = base_damage(&a, &d, defender_side, move, movepower, type, crit, weather_now());
    /* (generation 6's critical hit, with M_CRITICAL: 1.5 times, and Sniper's 1.5 on top) */
    if (colo_mechanic(M_CRITICAL) && crit > 1) damage = crit == 3 ? damage * 9 / 4 : damage * 3 / 2;
    else damage *= crit;
    if (a.hold == G4_HP_DRAIN_ON_ATK) damage = damage * (100 + a.power) / 100;
    if (a.hold == G4_BOOST_REPEATED) damage = damage * (10 + colo_gen4_metronome_turns(attacker_out)) / 10;
    if (colo_gen4_me_first(attacker_out)) damage = damage * 15 / 10;
    /* BattleSystem_CalcDamageVariance */
    u32 roll = g4.max_roll ? 100 : 100 - GSrand() % 16;
    if (damage) { damage = damage * roll / 100; if (!damage) damage = 1; }
    before_type = damage;
    u32 e;
    damage = type_chart(&a, &d, move, type, wazaGetStatus(0, move, 7, 0) & 0xFFFF, damage, &e);
    g4.hit_type = type; g4.hit_e = e; g4.hit_counted = 1;   /* for a resist Berry as the HP drops */
    if (logging())
        colo_log("gen4: move %u type %u %s power %u x%u/10, crit %u, roll %u, effect %u/4: %u\n", move, type,
                 category == PHYSICAL ? "physical" : "special", power, power_mul, crit, roll, e, damage);
    return damage;
}

/* Future Sight's and Doom Desire's damage as they're used, under Generation 4's rules (BtlCmd_TryFutureSight):
 * Platinum's base damage with its roll, no critical hit, no type chart nor STAB (the game's Helping Hand then) */
int colo_gen4_future_damage(gptr attacker, gptr defender, gptr side, u32 move, u32 power, u32 type)
{
    Battler a, d;
    read_battler(attacker, &a);
    read_battler(defender, &d);
    move &= 0xFFFF;
    if (colo_mechanic(M_MOVES)) g6_future_set(attacker, defender, move);
    if (!(power & 0xFFFF)) power = wazaGetStatus(0, move, 7, 0) & 0xFFFF;
    u32 damage = base_damage(&a, &d, side, move, power & 0xFFFF, type & 0xFFFF, 1, weather_now());
    if (damage) { damage = damage * (100 - GSrand() % 16) / 100; if (!damage) damage = 1; }
    if (logging()) colo_log("gen4: future attack %u power %u type %u: %u\n", move, power & 0xFFFF, type & 0xFFFF, damage);
    return (int)damage;
}
/* Beat Up's hit, as the game's damage adjusting has it (its own damage is Platinum's: base stats, typeless), under
 * Generation 4's rules (BtlCmd_BeatUp): Helping Hand after the critical hit, then the roll */
s32 colo_gen4_beat_up(gptr attacker, gptr waza, s32 damage, u32 roll)
{
    if (!colo_gen4_rules() || roll != 1 || (fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF) != 251) return damage;
    if (g6_beat_up_is_done()) return damage;
    if (has_joutai(attacker, 0x32)) damage = damage * 15 / 10;
    if (damage) { damage = damage * (s32)(100 - GSrand() % 16) / 100; if (!damage) damage = 1; }
    wazaSetStatus(waza, 0, 0x2D, 0, (u32)damage);
    return damage;
}
/* The script command calculate_damage (wsCmd05) under Generation 4's rules. 1 when it's been done here. */
int colo_gen4_cmd05(void)
{
    if (!colo_gen4_rules()) return 0;
#if COLO_XD
    if (shadow_move_used()) return 0;
#endif
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    gptr side = fightTargetGetPtrAsNowFightType(2, defender);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker);
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    u32 power = wazaGetStatus(waza, 0, 0x2F, 0) & 0xFFFF, type = wazaGetStatus(waza, 0, 0x30, 0) & 0xFFFF;
    if (!power) power = wazaGetStatus(0, move, 7, 0) & 0xFFFF;
    /* Pursuit runs inside the switch script, outside its own move start. It must
     * not inherit the previous move's power or type (initially zero, Normal). */
    if (attacker == g4.mover) {
        if (g4.move_power) power = g4.move_power;   /* Natural Gift's Berry, Fling's item */
        if (g4.move_type != 0xFFFF) type = g4.move_type;
    }
    {   /* generations 5 and 6's: Pixilate and Refrigerate, Ion Deluge, Electrify, Techno Blast (host/gen6_moves.inc) */
        u32 own = g6_type_used(attacker, move & 0xFFFF, type);
        if (own != type) { type = own; wazaSetStatus(waza, 0, 0x30, 0, type); }
    }
    power = colo_gen4_move_power(attacker, defender, move, power);
    power = g6z_power(attacker, power);   /* (a Z-Move's: host/gen6_zmove.inc) */
    if (colo_mechanic(M_MOVES) && move == 210 && power > 160) power = 160;   /* (generation 5 and 6's Fury Cutter: 160 at most) */
    if (move == MOVE_JUDGMENT) { type = judgment_type(attacker, type); wazaSetStatus(waza, 0, 0x30, 0, type); }
    /* what scripts raise a move's power by (Facade, Revenge, SmellingSalt and the like double it): Platinum's powerMul */
    u32 times = wazaGetStatus(waza, 0, 0x2C, 0) & 0xFF;
    u32 power_mul = times > 1 ? times * 10 : 10;
    if (fightOutPokemonGetTokuseiDataId(attacker) == AB_RECKLESS && (move_flags(move) & FLAG_RECOIL)) power_mul = 12;
    u32 crit = wazaGetStatus(waza, 0, 0x2B, 0) & 0xFF;
    g4.fling_held = g4.flung != 0;
    final_damage = calc(attacker, defender, side, move, power, type, crit ? crit : 1, power_mul);
    g4.fling_held = 0;
    pending = 1;
    wazaSetStatus(waza, 0, 0x2D, 0, before_type);
    pc_set(pc_get() + 1);
    return 1;
}

/* After the game's type check (fightSeqWazaTypeCalc, for its STAB, type and immunity work): the damage is what
 * colo_gen4_cmd05 worked out, unless the check found the move has no effect. STAB is applied by then: 1 to skip the
 * game's. */
#if COLO_XD
int colo_gen4_skip_stab(void) { return colo_gen4_rules() && !shadow_move_used(); }
#else
int colo_gen4_skip_stab(void) { return colo_gen4_rules(); }
#endif
void colo_gen4_after_type(gptr waza)
{
    if (!colo_gen4_rules() || !pending || !waza) return;
    pending = 0;
    if (wazaGetStatus(waza, 0, 0x2D, 0)) wazaSetStatus(waza, 0, 0x2D, 0, final_damage);
}
/* The random roll is in the damage already */
#if COLO_XD
int colo_gen4_skip_roll(void) { return colo_gen4_rules() && !shadow_move_used(); }
#else
int colo_gen4_skip_roll(void) { return colo_gen4_rules(); }
#endif

/* ---- the critical hit, accuracy, a move's added effect and who moves first, as Platinum does them ---- */
enum { J_FOCUS_ENERGY = 0xF, J_CONFUSION = 9, J_HYPER_MODE = 0x3E, AB_COMPOUND_EYES = 14, AB_SAND_VEIL = 8, AB_HUSTLE_ = 55,
       AB_SNOW_CLOAK = 81, AB_TANGLED_FEET = 124 /* Generation 4's 77, which is Air Lock here */, AB_SWIFT_SWIM = 33, AB_CHLOROPHYLL = 34, AB_QUICK_FEET = 95,
       AB_UNBURDEN = 84, AB_STALL = 100, AB_GLUTTONY = 82, AB_SERENE_GRACE = 32,
       SP_CHANSEY = 113, SP_FARFETCHD = 83, J_PARALYSIS = 5 };
extern u16 fightOutPokemonGetSoubiItemDataId(gptr pokemon);
#if COLO_XD
extern u16 fightOutPokemonGetCmpNimblenessWazaDataId(gptr pokemon);
#else
extern u32 fightOutPokemonGetCmpNimblenessWazaDataId(gptr pokemon);
#endif

/* BattleSystem_CalcCriticalMulti: 1, or 2 for a critical hit (Sniper's 3 is the damage's) */
static u32 critical(gptr attacker, gptr defender, u32 move)
{
    static const u8 rates[] = { 16, 8, 4, 3, 2 };
    static const u8 rates6[] = { 16, 8, 2, 1, 1 };   /* generation 6's (Showdown's critMult), with M_CRITICAL */
    Battler a, d;
    read_battler(attacker, &a);
    read_battler(defender, &d);
    u32 effect = wazaGetStatus(0, move, 9, 0) & 0xFFFF;
    /* the moves with a high critical-hit ratio (Platinum's criticalBoosts from their scripts) */
    u32 stage = (has_joutai(attacker, J_FOCUS_ENERGY) * 2) + (a.hold == G4_CRITRATE_UP)
                + (effect == 0x27 || effect == 0x2B || effect == 0x4B || effect == 200 || effect == 0xD1) + (a.ability == AB_SUPER_LUCK)
                + 2 * (a.hold == G4_CHANSEY_CRITRATE_UP && a.species == SP_CHANSEY)
                + 2 * (a.hold == G4_FARFETCHD_CRITRATE_UP && a.species == SP_FARFETCHD)
                + colo_gen4_crit_boost(attacker) + g6_crit_stage(move);
    if (stage > 4) stage = 4;
    int side = side_of_out(defender);
    /* Colosseum's own, as WS_CRITICAL_CHECK has it: Shadow Rush in Hyper Mode is a critical hit 9 times in 10 when
     * the ratio's roll misses (Platinum has neither) */
    int hit = g6_will_crit(move) || g7_will_crit(attacker, defender) || GSrand() % (colo_mechanic(M_CRITICAL) ? rates6[stage] : rates[stage]) == 0 ||
              (move == MOVE_SHADOW_RUSH && has_joutai(attacker, J_HYPER_MODE) && GSrand() % 100 < 90);
    if (hit && !ignorable(&a, &d, AB_BATTLE_ARMOR) && !ignorable(&a, &d, AB_SHELL_ARMOR) &&
        !(side >= 0 && g4.lucky_chant[side]))
        return 2;
    return 1;
}

/* WS_CRITICAL_CHECK under Generation 4's rules; 1 when done here */
int colo_gen4_crit_check(void)
{
    if (!colo_gen4_rules()) return 0;
#if COLO_XD
    if (shadow_move_used()) return 0;
#endif
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker);
    /* every battle has critical hits in Platinum; the game's own check asks the battle kind's flag (floor 0x29), which
     * the online battles' kind (0xC) has off */
    g4.fling_held = g4.flung != 0;
    u32 crit = critical(attacker, defender, move);
    g4.fling_held = 0;
    wazaSetStatus(waza, 0, 0x2B, 0, crit);
    pc_set(pc_get() + 1);
    return 1;
}

enum { AB_KEEN_EYE_ = 51, MOVE_TOXIC_ = 92 };
/* BattleControllerPlayer_CheckMoveHitAccuracy's hit rate, for the game's roll (rand % 100 + 1 > rate misses) */
u32 colo_gen4_accuracy(gptr attacker, gptr defender, u32 move, u32 type)
{
    static const u8 by_stage[13][2] = { { 33, 100 }, { 36, 100 }, { 43, 100 }, { 50, 100 }, { 60, 100 }, { 75, 100 },
                                        { 1, 1 }, { 133, 100 }, { 166, 100 }, { 2, 1 }, { 233, 100 }, { 133, 50 }, { 3, 1 } };
    Battler a, d;
    read_battler(attacker, &a);
    read_battler(defender, &d);
    int acc = (int)(pokemonGetStatus(attacker, 0, 0xEB, 0) & 0xFF) - 6, eva = 6 - (int)(pokemonGetStatus(defender, 0, 0xEC, 0) & 0xFF);
    if (a.ability == AB_SIMPLE && !colo_mechanic(M_ABILITIES)) acc *= 2;
    if (ignorable(&a, &d, AB_SIMPLE) && !colo_mechanic(M_ABILITIES)) eva *= 2;
    if (ignorable(&a, &d, AB_UNAWARE)) acc = 0;
    if (a.ability == AB_UNAWARE) eva = 0;
    if ((has_joutai(defender, J_FORESIGHT) || colo_gen4_miracle_eye(defender)) && eva < 0) eva = 0;
    /* generation 6's Keen Eye (M_ABILITIES) ignores the target's raised evasion */
    if (colo_mechanic(M_ABILITIES) && a.ability == AB_KEEN_EYE_ && eva < 0) eva = 0;
    /* generation 6's Toxic (M_MOVES) never misses when a Poison type uses it */
    if (colo_mechanic(M_MOVES) && move == MOVE_TOXIC_ && has_type(&a, TYPE_POISON)) return 0xFFFF;
    /* generations 5 and 6's: the moves that ignore the target's evasion (Chip Away, Sacred Sword), Hurricane in rain
     * (sure) and sun (50) */
    if (g6_flags(move) & G6F_IGNORE_EVASION) eva = 0;   /* (raised or lowered: Showdown's ignoreEvasion) */
    u32 own_rate = g6_accuracy(move);
    if (own_rate == 0xFF || g6_sure_hit(defender, move) || g6z_active(attacker) || (g6_punishes_minimize(move, 1) && has_joutai(defender, 0x23))) return 0xFFFF;
    int sum = 6 + eva + acc;
    if (sum < 0) sum = 0;
    if (sum > 12) sum = 12;
    u32 rate = wazaGetStatus(0, move, 6, 0) & 0xFF;
    if (!rate) return 0xFFFF;   /* never misses */
    u32 weather = weather_now();
    if (weather == WEATHER_SUN && (wazaGetStatus(0, move, 9, 0) & 0xFFFF) == 0x98) rate = 50;   /* Thunder */
    if (own_rate) rate = own_rate;
    if (colo_mechanic(M_DAMAGE)) {
        /* generation 5 on (Showdown's getAccuracy): Wonder Skin's 50 first, the stages in thirds, then one chain of the
         * modifiers (ModifyAccuracy), rounded as the damage's are */
        if (ignorable(&a, &d, AB6_WONDER_SKIN) && !(wazaGetStatus(0, move, 7, 0) & 0xFFFF) && rate > 50) rate = 50;
        int boost = sum - 6;
        rate = boost > 0 ? rate * (u32)(3 + boost) / 3 : rate * 3 / (u32)(3 - boost);
        u32 m = 4096;
        if (a.ability == AB_COMPOUND_EYES) m = chain(m, 5325);
        if (weather == WEATHER_SANDSTORM && ignorable(&a, &d, AB_SAND_VEIL)) m = chain(m, 3277);
        if (weather == WEATHER_HAIL && ignorable(&a, &d, AB_SNOW_CLOAK)) m = chain(m, 3277);
        if (a.ability == AB_HUSTLE_ && (colo_move_category(move, type) & 0xFF) == PHYSICAL) m = chain(m, 3277);
        if (ignorable(&a, &d, AB_TANGLED_FEET) && has_joutai(defender, J_CONFUSION)) m = chain(m, 2048);
        if (d.hold == G4_ACC_REDUCE) m = chain(m, 3686);   /* BrightPowder, Lax Incense */
        if (a.hold == G4_ACCURACY_UP) m = chain(m, 4505);   /* Wide Lens */
        if (a.hold == G4_ACCURACY_UP_SLOWER && colo_gen4_moved(defender)) m = chain(m, 4915);   /* Zoom Lens */
        if (colo_gen4_take_micle(attacker)) m = chain(m, 4915);
        if (g4.gravity) m = chain(m, 6840);
        if (g6_side_has(attacker, AB6_VICTORY_STAR)) m = chain(m, 4506);
        return modify(rate, m);
    }
    rate = rate * by_stage[sum][0] / by_stage[sum][1];
    if (a.ability == AB_COMPOUND_EYES) rate = rate * 130 / 100;
    if (weather == WEATHER_SANDSTORM && ignorable(&a, &d, AB_SAND_VEIL)) rate = rate * 80 / 100;
    if (weather == WEATHER_HAIL && ignorable(&a, &d, AB_SNOW_CLOAK)) rate = rate * 80 / 100;
    if (a.ability == AB_HUSTLE_ && (colo_move_category(move, type) & 0xFF) == PHYSICAL) rate = rate * 80 / 100;
    if (ignorable(&a, &d, AB_TANGLED_FEET) && has_joutai(defender, J_CONFUSION)) rate = rate * 50 / 100;
    if (d.hold == G4_ACC_REDUCE) rate = rate * (100 - d.power) / 100;
    if (a.hold == G4_ACCURACY_UP) rate = rate * (100 + a.power) / 100;
    if (a.hold == G4_ACCURACY_UP_SLOWER && colo_gen4_moved(defender)) rate = rate * (100 + a.power) / 100;   /* Zoom Lens */
    if (colo_gen4_take_micle(attacker)) rate = rate * 120 / 100;
    if (g4.gravity) rate = rate * 10 / 6;
    return g6_ability_accuracy(&a, &d, move, rate);   /* Victory Star, Wonder Skin */
}

/* _fightCheckAccuracySpecial, under Generation 4's rules (BattleControllerPlayer_CheckMoveHitOverrides, after Lock-On,
 * which the game sees to first): 1 when No Guard, on either side, makes the move hit; 2 when the target has vanished
 * with Shadow Force, which only Future Sight, Memento and Helping Hand reach (their scripts set
 * SYSCTL_HIT_DURING_SHADOW_FORCE); else 0, for the game's own checks (Fly, Dig, Dive) */
int colo_gen4_special_accuracy(gptr attacker, gptr defender, u32 move)
{
    if (!colo_gen4_rules()) return 0;
    Battler a, d;
    read_battler(attacker, &a);
    read_battler(defender, &d);
    if (a.ability == AB_NO_GUARD || d.ability == AB_NO_GUARD) return 1;
    u32 effect = wazaGetStatus(0, move & 0xFFFF, 9, 0) & 0xFFFF;
    Volatile* v = vol(defender);
    if (v && v->shadow_force && effect != 148 && effect != 168 && effect != 176) return 2;
    return g6_sky_drop_accuracy(attacker, defender, move);
}

/* An added effect's chance (wsCmd15): Platinum's roll is rand % 100 < chance, where the game's is <= */
int colo_gen4_chance(u32 roll, u32 chance)
{
    if (!colo_gen4_rules()) return roll <= chance;
    /* generation 5's Sheer Force: a move's added effects don't happen (Showdown deletes its secondaries) */
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    u32 move = attacker ? fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF : 0;
    if (attacker && fightOutPokemonGetTokuseiDataId(attacker) == AB6_SHEER_FORCE &&
        (g6_any_flags(move) & G6O_SECONDARY)) return 0;
    if (attacker) chance = g6_rainbow_chance(attacker, move, chance);
    return roll < chance;
}

/* BattleSystem_CompareBattlerSpeed: 1 when p1 goes first. Each Pokemon's speed is kept for Gyro Ball, as Platinum keeps
 * monSpeedValues; Quick Claw's roll is one each turn for each (speedRand, PRE_MOVE_ACTION_STATE_SPEED_RNG). */
static u32 effective_speed(gptr out, const Battler* b, int remember_item)
{
    static const u8 halving[] = { G4_EVS_UP_SPEED_DOWN, G4_SPEED_DOWN_GROUNDED, G4_LVLUP_HP_EV_UP, G4_LVLUP_ATK_EV_UP,
                                  G4_LVLUP_DEF_EV_UP, G4_LVLUP_SPEED_EV_UP, G4_LVLUP_SPATK_EV_UP, G4_LVLUP_SPDEF_EV_UP };
    int stage = (int)(pokemonGetStatus(out, 0, 0xEA, 0) & 0xFF) - 6;
    if (b->ability == AB_SIMPLE && !colo_mechanic(M_ABILITIES)) stage = clamp_stage(stage * 2);
    u32 speed = staged(stage, g7_speed_stat(out, g6_form_speed(out, pokemonGetStatus(b->pokemon, 0, 0x8C, 0) & 0xFFFF)));   /* (a battle form's own: host/gen6_abilities.inc; Speed Swap's) */
    u32 weather = weather_now();
    if ((b->ability == AB_SWIFT_SWIM && weather == WEATHER_RAIN) || (b->ability == AB_CHLOROPHYLL && weather == WEATHER_SUN)) speed *= 2;
    speed = g6_speed(b, speed);   /* Sand Rush */
    /* the halving items' halve it even under Klutz or Embargo (sSpeedHalvingItemEffects, by the held item) */
    const G4Item* held = g4_item(fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF);
    for (u32 i = 0; i < sizeof halving; i++) if (held && held->hold == halving[i]) { speed /= 2; break; }
    if (b->hold == G4_CHOICE_SPEED) speed = speed * 15 / 10;
    if (b->hold == G4_DITTO_SPEED_UP && b->species == SP_DITTO) speed *= 2;
    if (b->ability == AB_QUICK_FEET && b->status) speed = speed * 15 / 10;
    else if (has_joutai(out, J_PARALYSIS)) speed /= colo_mechanic(M_PARALYSIS) ? 2 : 4;   /* (generation 7: half) */
    if (b->ability == AB_SLOW_START && slow_started(out)) speed /= 2;
    /* Unburden (Platinum's canUnburden): it held an item when it came out or since it has had the ability, and holds none */
    if (b->ability == AB_UNBURDEN) {
        Volatile* v = vol(out);
        if (fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF) { if (remember_item && v) v->unburden = 1; }
        else if (v && v->unburden) speed *= 2;
    }
    int side = side_of_out(out);
    if (side >= 0 && g4.tailwind[side]) speed *= 2;
    speed = g6_swamp_speed(out, speed);
    return speed;
}

static u32 speed_of(gptr out, Battler* b) { return effective_speed(out, b, 1); }

s32 colo_gen4_compare_speed(gptr p1, gptr p2, u32 use_priority)
{
    if (!colo_gen4_rules()) return -1;
    if (!p1 || !p2) return 1;
    Battler a, b;
    read_battler(p1, &a);
    read_battler(p2, &b);
    if (!a.hp && b.hp) return 0;
    if (a.hp && !b.hp) return 1;
    u32 s1 = speed_of(p1, &a), s2 = speed_of(p2, &b);
    Volatile *v1 = vol(p1), *v2 = vol(p2);
    if (v1) v1->speed = s1;
    if (v2) v2->speed = s2;
    if (logging()) colo_log("gen4: speed #%u %u (HP %u/%u) vs #%u %u (HP %u/%u)\n", a.species, s1, a.hp, a.max_hp, b.species, s2, b.hp, b.max_hp);
    int quick1 = 0, quick2 = 0, lag1 = a.hold == G4_PRIORITY_DOWN, lag2 = b.hold == G4_PRIORITY_DOWN;
    s32 pri1 = 0, pri2 = 0;
    /* Quick Claw and a Custap Berry count either way: ignoreQuickClaw only leaves out the moves' priority (and the
     * flags that later say so) */
    if (a.hold == G4_SOMETIMES_PRIORITY && a.power && colo_gen4_speed_rand(p1) % (100 / a.power) == 0) quick1 = 1;
    if (b.hold == G4_SOMETIMES_PRIORITY && b.power && colo_gen4_speed_rand(p2) % (100 / b.power) == 0) quick2 = 1;
    if (a.hold == G4_PINCH_PRIORITY && a.power && a.hp <= a.max_hp / (a.ability == AB_GLUTTONY ? a.power / 2 : a.power)) quick1 = 2;
    if (b.hold == G4_PINCH_PRIORITY && b.power && b.hp <= b.max_hp / (b.ability == AB_GLUTTONY ? b.power / 2 : b.power)) quick2 = 2;
    /* the turn's order (not ignoreQuickClaw): which put it first is kept, for its check as it moves */
    if (use_priority) {
        if (v1 && quick1) { if (quick1 == 2) v1->custap = 1; else v1->quick_claw_used = 1; }
        if (v2 && quick2) { if (quick2 == 2) v2->custap = 1; else v2->quick_claw_used = 1; }
    }
    if (use_priority) {
        pri1 = (s8)(wazaGetStatus(0, fightOutPokemonGetCmpNimblenessWazaDataId(p1), 4, 0) & 0xFF);
        pri2 = (s8)(wazaGetStatus(0, fightOutPokemonGetCmpNimblenessWazaDataId(p2), 4, 0) & 0xFF);
        pri1 += g6_priority_bonus(p1, fightOutPokemonGetCmpNimblenessWazaDataId(p1) & 0xFFFF);   /* Prankster, Gale Wings */
        pri2 += g6_priority_bonus(p2, fightOutPokemonGetCmpNimblenessWazaDataId(p2) & 0xFFFF);
    }
    if (pri1 != pri2) return pri1 > pri2;
    int faster = 1;   /* COMPARE_SPEED_FASTER, unless */
    if (quick1 && quick2) { if (s1 < s2) faster = 0; else if (s1 == s2 && (GSrand() & 1)) faster = 0; }
    else if (!quick1 && quick2) faster = 0;
    else if (quick1 && !quick2) faster = 1;
    else if (lag1 && lag2) { if (s1 > s2) faster = 0; else if (s1 == s2 && (GSrand() & 1)) faster = 0; }
    else if (lag1 && !lag2) faster = 0;
    else if (!lag1 && lag2) faster = 1;
    else if (a.ability == AB_STALL && b.ability == AB_STALL) { if (s1 > s2) faster = 0; else if (s1 == s2 && (GSrand() & 1)) faster = 0; }
    else if (a.ability == AB_STALL && b.ability != AB_STALL) faster = 0;
    else if (a.ability != AB_STALL && b.ability == AB_STALL) faster = 1;
    else if (g4.trick_room) { if (s1 > s2) faster = 0; if (s1 == s2 && (GSrand() & 1)) faster = 0; }
    else { if (s1 < s2) faster = 0; if (s1 == s2 && (GSrand() & 1)) faster = 0; }
    return faster;
}

/* ---- move effects and script commands past the game's ----
 * The port's scripts are written into the game's memory once (ws_* below, with host/gen4_ws.h's commands), at
 * EFFECT_FIRST and up for the effects a move's row names, and where its other scripts need them. A script command of
 * the port's is 0xFF, its number, then its operands (colo_ws_extended). */
enum { SCRIPT_AREA = 0x18000, LABELS = 64, FIXES = 256 };   /* (GAME_EFFECTS, the game's count: host/gen4_game.h) */
static gptr ws_area;
static u32 ws_used, ws_labels[LABELS];
static struct { u32 at; u32 label; } ws_fixes[FIXES];
static int ws_nfix;
static void ws_b(u32 v) { if (ws_used < SCRIPT_AREA) wr8(ws_area + ws_used, (u8)v); ws_used++; }
static void ws_h(u32 v) { ws_b(v >> 8); ws_b(v); }
static void ws_w(u32 v) { ws_h(v >> 16); ws_h(v); }
#define L(n) ((u32)(n))
/* a branch: to a label of the script being written (L(n)), or to an address */
static void ws_to(u32 target)
{
    if (target > 0 && target < LABELS && ws_nfix < FIXES) { ws_fixes[ws_nfix].at = ws_used; ws_fixes[ws_nfix++].label = target; ws_w(0); }
    else ws_w(target);
}
static void ws_label(u32 n) { if (n < LABELS) ws_labels[n] = ws_area + ws_used; }
static gptr ws_begin(void) { ws_nfix = 0; memset(ws_labels, 0, sizeof ws_labels); return ws_area + ws_used; }
static gptr ws_end(gptr start)
{
    for (int i = 0; i < ws_nfix; i++) {
        u32 to = ws_labels[ws_fixes[i].label], at = ws_fixes[i].at;
        if (!to) colo_log("gen4: script %08x: label %u never placed\n", start, ws_fixes[i].label);
        wr8(ws_area + at, (u8)(to >> 24)); wr8(ws_area + at + 1, (u8)(to >> 16));
        wr8(ws_area + at + 2, (u8)(to >> 8)); wr8(ws_area + at + 3, (u8)to);
    }
    if (ws_used > SCRIPT_AREA) colo_fatal("gen4: the scripts outgrew their room\n");
    return start;
}
/* the port's own command: 0xFF and its number (its operands follow) */
static void ws_ext(u32 command) { ws_b(0xFF); ws_b(command); }
#include GEN4_WS_H   /* the commands, in the game's encoding (host/gen4_game.h) */

/* the port's battle text, a message group of its own (below) */
enum { MSG_GROUP = TM_GROUP, ITEM_GROUP = ITEM_TEXT_GROUP };   /* the port's text; its added items' names and descriptions (their own font) */
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))
#define ITEM_MSG(key) ((u32)ITEM_GROUP << 20 | (u32)(key))

/* the battle script's battlers (fightTargetGetPtr) */
enum { B_ATTACKER = 17, B_DEFENDER = 18, B_SCRIPT = 21 };
/* the game's scripts the port's go on to */

/* the effects the port adds, by number (a move row's 0x1A): the launcher's src/generations/gen4-colosseum.json gives
 * the new moves these numbers, so they stay as they are */
enum {
    EFFECT_FIRST = GAME_EFFECTS,
    EFFECT_WAKE_UP_SLAP = EFFECT_FIRST,   /* 214 */
    EFFECT_LAST_RESORT,                   /* 215 */
    EFFECT_FIRE_FANG,                     /* 216: burn, then flinch, each by its own chance */
    EFFECT_THUNDER_FANG,                  /* 217: paralysis, then flinch */
    EFFECT_ICE_FANG,                      /* 218: freeze, then flinch */
    EFFECT_FLARE_BLITZ,                   /* 219: a third of the damage back, a chance to burn, thaws its user */
    EFFECT_HEAD_SMASH,                    /* 220: half of the damage back */
    EFFECT_CLOSE_COMBAT,                  /* 221: the user's Defense and Sp. Def down one each */
    EFFECT_HAMMER_ARM,                    /* 222: the user's Speed down one */
    EFFECT_CHARGE_BEAM,                   /* 223: a chance to raise the user's Sp. Atk one */
    EFFECT_SEED_FLARE,                    /* 224: a chance to lower the target's Sp. Def two */
    EFFECT_TRICK_ROOM,                    /* 225 */
    EFFECT_TAILWIND,                      /* 226 */
    EFFECT_GRAVITY,                       /* 227 */
    EFFECT_LUCKY_CHANT,                   /* 228 */
    EFFECT_STEALTH_ROCK,                  /* 229 */
    EFFECT_TOXIC_SPIKES,                  /* 230 */
    EFFECT_DEFOG,                         /* 231 */
    EFFECT_ROOST,                         /* 232 */
    EFFECT_MIRACLE_EYE,                   /* 233 */
    EFFECT_AQUA_RING,                     /* 234 */
    EFFECT_MAGNET_RISE,                   /* 235 */
    EFFECT_EMBARGO,                       /* 236 */
    EFFECT_HEAL_BLOCK,                    /* 237 */
    EFFECT_GASTRO_ACID,                   /* 238 */
    EFFECT_WORRY_SEED,                    /* 239 */
    EFFECT_POWER_TRICK,                   /* 240 */
    EFFECT_POWER_SWAP,                    /* 241 */
    EFFECT_GUARD_SWAP,                    /* 242 */
    EFFECT_HEART_SWAP,                    /* 243 */
    EFFECT_ACUPRESSURE,                   /* 244 */
    EFFECT_PSYCHO_SHIFT,                  /* 245 */
    EFFECT_CAPTIVATE,                     /* 246 */
    EFFECT_SUCKER_PUNCH,                  /* 247 */
    EFFECT_FEINT,                         /* 248 */
    EFFECT_METAL_BURST,                   /* 249 */
    EFFECT_COPYCAT,                       /* 250 */
    EFFECT_ME_FIRST,                      /* 251 */
    EFFECT_U_TURN,                        /* 252 */
    EFFECT_HEALING_WISH,                  /* 253 */
    EFFECT_LUNAR_DANCE,                   /* 254 */
    EFFECT_SHADOW_FORCE,                  /* 255 */
    EFFECT_VOLT_TACKLE,                   /* 256: Volt Tackle as Generation 4 has it, a chance to paralyze too */
    EFFECT_CHATTER,                       /* 257 */
    EFFECT_NATURAL_GIFT,                  /* 258 */
    EFFECT_FLING,                         /* 259 */
    EFFECT_EAT_BERRY,                     /* 260: Pluck, Bug Bite */
    EFFECT_DRAINING_KISS,                 /* 261: a drain of three quarters (the Fairy type's Draining Kiss, host/types.c) */
    EFFECT_G6_TAIL_GLOW,                  /* 262: generation 5 and 6's Tail Glow, Sp. Atk up three (host/gen6_moves.inc) */
    EFFECT_G6_GROWTH,                     /* 263: their Growth: Attack and Sp. Atk up one, two in the sun */
    EFFECT_G6_MINIMIZE,                   /* 264: their Minimize: evasion up two */
    EFFECT_COUNT
};
static gptr effect_scripts[EFFECT_COUNT - EFFECT_FIRST + 1];
/* the game's own effects, as Generation 4 plays them, where it plays them otherwise */
static gptr game_scripts[GAME_EFFECTS];
enum { GAME_EFFECT_DRAIN = 3, GAME_EFFECT_DREAM_EATER = 8, GAME_EFFECT_RAZOR_WIND = 39, GAME_EFFECT_SKY_ATTACK = 75,
       GAME_EFFECT_SKULL_BASH = 145, GAME_EFFECT_SOLAR_BEAM = 151, GAME_EFFECT_FLY = 155, GAME_EFFECT_CONVERSION = 30,
       GAME_EFFECT_CONVERSION_2 = 93, GAME_EFFECT_ROLE_PLAY = 178, GAME_EFFECT_SKILL_SWAP = 191, GAME_EFFECT_CAMOUFLAGE = 213,
       GAME_EFFECT_CHARGE = 174, GAME_EFFECT_STOCKPILE = 160, GAME_EFFECT_SPIT_UP = 161, GAME_EFFECT_SWALLOW = 162,
       GAME_EFFECT_STRUGGLE = 48, GAME_EFFECT_HAZE = 25, GAME_EFFECT_JUMP_KICK = 45, GAME_EFFECT_WILL_O_WISP = 167 };

/* the port's script commands (colo_ws_extended): 0xFF, one of these, then its operands */
enum { X_WAKE_UP_SLAP = 1, X_WAKE_TARGET, X_LAST_RESORT, X_HALF_RECOIL, X_TRICK_ROOM, X_TAILWIND, X_GRAVITY,
       X_LUCKY_CHANT, X_STEALTH_ROCK, X_TOXIC_SPIKES, X_DEFOG, X_GRAVITY_FALL, X_ROOST, X_MIRACLE_EYE, X_AQUA_RING,
       X_MAGNET_RISE, X_EMBARGO, X_HEAL_BLOCK, X_GASTRO_ACID, X_WORRY_SEED, X_POWER_TRICK, X_POWER_SWAP, X_GUARD_SWAP,
       X_HEART_SWAP, X_ACUPRESSURE, X_PSYCHO_SHIFT, X_PSYCHO_SHIFT_CURE, X_CAPTIVATE, X_SUCKER_PUNCH, X_FEINT,
       X_FEINT_DONE, X_METAL_BURST, X_COPYCAT, X_ME_FIRST, X_U_TURN, X_WISH_FAINT, X_VANISH, X_VANISH_OFF,
       X_BROKE_THROUGH, X_DRAIN, X_DREAM, X_LEECH, X_GUARDED, X_CHATTER, X_WEATHER, X_POWER_HERB, X_PIVOT,
       X_NATURAL_GIFT, X_FLING, X_FLUNG, X_FLING_EFFECT, X_PLUCK, X_MULTITYPE_KEEPS,
       X_STOCK_MARK, X_STOCK_SEEN, X_SPIT_UP, X_STOCK_LOSE, X_STRUGGLE,
       X_PURSUIT_BEGIN, X_PURSUIT_END, X_HAZE, X_NOT_STRUGGLE, X_USER_GUARDED, X_WISP, X_CAN_MOVE, X_NO_TARGET_ENDS,
       X_PIVOT_STAYS, X_DRAIN_ANIMATION, X_KEEP_BATTLERS, X_KEPT_BATTLERS };
/* the game's added effects (lbl_80478D78[3], Ruby and Sapphire's MOVE_EFFECT_*): 0x40 is the user, 0x80 certain */
enum { ME_BURN = 3, ME_FREEZE = 4, ME_PARALYSIS = 5, ME_FLINCH = 8, ME_SP_ATK_PLUS_1 = 0x12, ME_SPD_MINUS_1 = 0x18,
       ME_DEF_MINUS_1 = 0x17, ME_SP_DEF_MINUS_1 = 0x1A, ME_RECOIL_33 = 0x26, ME_SP_DEF_MINUS_2 = 0x32,
       ME_USER = 0x40, ME_CERTAIN = 0x80 };
#define EFFECT_BYTE A_EFFECT   /* the added effect (Colosseum's lbl_80478D78[3]) */
enum { M_FELL_FOR_FEINT = 25, M_WENT_BACK, M_HEALING_WISH, M_LUNAR_DANCE, M_MAGNET_RISE_EVADES = 29, M_POISONED = 30, M_BADLY_POISONED, M_AQUA_RING, M_AQUA_RING_HEALS, M_MAGNET_RISE, M_MAGNET_RISE_ENDS, M_EMBARGO,
       M_EMBARGO_ENDS, M_HEAL_BLOCK, M_HEAL_BLOCK_ENDS, M_HEAL_BLOCKED, M_FAILED_TO_AFFECT, M_ABILITY_SUPPRESSED,
       M_ACQUIRED, M_POWER_TRICK, M_POWER_SWAP, M_GUARD_SWAP, M_HEART_SWAP, M_MADE_INEFFECTIVE,
       M_CANT_GRAVITY, M_CANT_HEAL_BLOCK, M_VANISHED, M_BROKE_THROUGH, M_HEAL_BLOCKED_TARGET, M_OOZE_SUPPRESSED, M_MAGMA_TRAPPED,
       M_SNOW_WARNING, M_MOLD_BREAKER, M_PRESSURE, M_SLOW_START, M_SLOW_START_END, M_FRISK, M_ANTICIPATION, M_FOREWARN,
       M_DOWNLOAD_ATK, M_DOWNLOAD_SPA, M_RESTORED_BY_ABILITY, M_HURT_BY_ABILITY, M_LOST_HP_BY_ABILITY, M_RAISED_SPEED, M_BAD_DREAMS, M_MAXED_ATTACK, M_STEADFAST, M_LIFE_ORB,
       M_ITEM_HEALS, M_ITEM_HURTS, M_TOXIC_ORB, M_FLAME_ORB, M_WEAKENED, M_POWER_HERB,
       M_HURT_BY_ITEM, M_RESTORED_USING, M_CUSTAP, M_MICLE, M_FLUNG, M_STOLE_AND_ATE, M_KNOT, M_KNOT_OBLIVIOUS, M_WORE_OFF, M_TAUNT_ENDS, M_RECOIL,
       M_PHYSICAL, M_SPECIAL, M_STATUS, M_NO_TARGET,
       M_CANT_ASSAULT_VEST, M_WEAKNESS_POLICY,   /* (generation 6's items) */
       M_RAISED_SP_ATK,   /* (generation 6's abilities) */
       M_COND_TAUNT, M_COND_ENCORE, M_COND_TORMENT, M_COND_DISABLE,   /* (generation 6's Mental Herb: what it cured) */
       M_QUICK_CLAW,
       M_COUNT /* keep last: arrays by message are this long */ };
static void build_ability_say(u32 message, int raised);
static gptr s_ability_say[M_DOWNLOAD_SPA + 1];
enum { M_WOKE_UP = 1, M_TRICK_ROOM, M_TRICK_ROOM_RESTORED, M_TRICK_ROOM_ENDS, M_TAILWIND, M_TAILWIND_ENDS, M_GRAVITY,
       M_GRAVITY_ENDS, M_AIRBORNE, M_LUCKY_CHANT, M_LUCKY_CHANT_ENDS, M_STEALTH_ROCK, M_STEALTH_ROCK_HURTS,
       M_TOXIC_SPIKES, M_TOXIC_SPIKES_GONE, M_BLEW_AWAY, M_PREVENTS_POISONING };

/* the game's plain hit (effect 0, 0x80375F40) as the port writes it, with `after` run once the damage is done */
static void ws_hit_body(void (*after)(void));
static void ws_hit_damage(void (*after)(void));
static void ws_hit(void (*after)(void))
{
    enum { CHECK = 60 };
    ws_get_status_halfword(7, 0, 0, 0x37, 0, A_HALF);
    ws_jump_if_halfword(1, A_HALF, 0x39, L(CHECK));
    ws_jump_if_condition_matches(B_DEFENDER, 0x21, 0, L(CHECK));
    ws_set_word_bits(A_FLAGS, 0x40000);
    ws_set_byte(A_BYTE, 2);
    ws_set_status_byte(7, 0, 0, 0x39, 0, A_BYTE);
    ws_label(CHECK);
    ws_check_attack_allowed();
    ws_hit_body(after);
}
/* the hit from its accuracy check on, the game's effect 0 */
static void ws_hit_body(void (*after)(void))
{
    enum { MISS = 61, DONE };
    ws_check_accuracy(L(MISS), 0);
    ws_announce_move();
    ws_consume_pp();
    ws_hit_damage(after);
    ws_label(MISS);
    ws_announce_move();
    ws_consume_pp();
    ws_wait_frames(0x20);
    ws_play_animation(B_DEFENDER, 0x17, 0);
    ws_compat_effectiveness_sound();
    ws_print_result_message();
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_jump(L(DONE));
}
/* the hit from its critical hit on (the game's effect 0 past consume_pp), to the move's end */
static void ws_hit_damage(void (*after)(void))
{
    enum { DONE = 62 };
    ws_calculate_critical();
    ws_calculate_damage();
    ws_calculate_type_effectiveness();
    ws_adjust_damage();
    ws_set_byte(A_PURSUIT_FLAG, 0);
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_compat_effectiveness_sound();
    ws_animate_damage(B_DEFENDER);
    ws_compat_wait_state();
    ws_apply_damage_and_update_hp(B_DEFENDER);
    ws_print_critical_message();
    ws_wait_message(0x40);
    ws_print_result_message();
    ws_wait_message(0x40);
    ws_wait_hp_animation(B_DEFENDER);
    ws_wait_animation(6);
    ws_apply_effect_with_chance();
    if (after) after();
    ws_handle_fainted_battler(B_DEFENDER, 0, 0);
    ws_label(DONE);
    ws_jump(S_MOVE_END);   /* (the game's move end: A_WKC cleared, the move's effects finished, the move ended; Dancer's
                            * step after them, where it's spliced: host/gen7_abilities.inc) */
}

/* "But it failed!" after the move is announced, as the game's own failing moves have it */
static void ws_fail(void)
{
    ws_announce_move();
    ws_consume_pp();
    ws_wait_frames(0x20);
    ws_print_message(GM_BUT_IT_FAILED);
    ws_wait_message(0x40);
    ws_set_byte(A_WKC, 0);
    ws_finish_move_effects(0, 0);
    ws_end_move();
}

/* Wake-Up Slap (Platinum's BATTLE_EFFECT_DOUBLE_POWER_HEAL_SLEEP): twice the power against a Pokemon asleep and not
 * behind a substitute, which it then wakes ("{0} woke up!") if it's still standing */
static void after_wake_up_slap(void)
{
    enum { NOT = 50 };
    ws_ext(X_WAKE_TARGET); ws_to(L(NOT));
    ws_print_message(MSG(M_WOKE_UP));
    ws_wait_message(0x40);
    ws_refresh_status_icon(B_DEFENDER);
    ws_label(NOT);
}
static void build_wake_up_slap(void) { ws_ext(X_WAKE_UP_SLAP); ws_hit(after_wake_up_slap); }

/* Last Resort (BATTLE_EFFECT_FAIL_IF_NOT_USED_ALL_OTHER_MOVES): fails unless the user knows another move and has used
 * every other move it knows since it came out */
static void build_last_resort(void)
{
    enum { FAIL = 40, HIT };
    ws_ext(X_LAST_RESORT); ws_to(L(FAIL));
    ws_jump(L(HIT));
    ws_label(FAIL);
    ws_fail();
    ws_label(HIT);
    ws_hit(NULL);
}

/* an added effect after the hit, rolled (or certain) as the game rolls them (apply_effect_with_chance) */
static void ws_added(u32 effect) { ws_set_byte(EFFECT_BYTE, effect); ws_apply_effect_with_chance(); }

/* the Fangs (BATTLE_EFFECT_FLINCH_BURN_HIT and the like): each effect has the move's chance, rolled separately */
static void after_fire_fang(void) { ws_added(ME_BURN); ws_added(ME_FLINCH); }
static void after_thunder_fang(void) { ws_added(ME_PARALYSIS); ws_added(ME_FLINCH); }
static void after_ice_fang(void) { ws_added(ME_FREEZE); ws_added(ME_FLINCH); }
static void build_fire_fang(void) { ws_hit(after_fire_fang); }
static void build_thunder_fang(void) { ws_hit(after_thunder_fang); }
static void build_ice_fang(void) { ws_hit(after_ice_fang); }

/* Flare Blitz (BATTLE_EFFECT_RECOIL_BURN_HIT): recoil of a third (the game's own), then the chance to burn */
static void after_flare_blitz(void) { ws_added(ME_RECOIL_33 | ME_USER | ME_CERTAIN); ws_added(ME_BURN); }
static void build_flare_blitz(void) { ws_hit(after_flare_blitz); }
/* Volt Tackle (BATTLE_EFFECT_RECOIL_PARALYZE_HIT): recoil of a third, then the chance to paralyze */
static void after_volt_tackle(void) { ws_added(ME_RECOIL_33 | ME_USER | ME_CERTAIN); ws_added(ME_PARALYSIS); }
static void build_volt_tackle(void) { ws_hit(after_volt_tackle); }
/* Chatter (BATTLE_EFFECT_CHATTER, CheckChatterActivation): only Chatot's, not transformed, confuses, by a chance its
 * recorded cry sets; with none recorded, as here, that's 0, and Platinum's roll (rand % 100 > chance misses) still
 * confuses one time in a hundred */
static void after_chatter(void)
{
    enum { NONE = 52 };
    ws_ext(X_CHATTER); ws_to(L(NONE));
    ws_added(7 | ME_CERTAIN);   /* confusion */
    ws_label(NONE);
}
static void build_chatter(void) { ws_hit(after_chatter); }

/* Head Smash (BATTLE_EFFECT_RECOIL_HALF): half the damage done back to the user, unless Rock Head or Magic Guard */
static void after_head_smash(void)
{
    enum { NONE = 51 };
    ws_ext(X_HALF_RECOIL); ws_to(L(NONE));
    ws_set_word_bits(A_FLAGS, 0x100100);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_wait_hp_animation(B_ATTACKER);
    ws_print_message(GM_HIT_WITH_RECOIL);   /* {0f} is hit with recoil! */
    ws_wait_message(0x40);
    ws_handle_fainted_battler(B_ATTACKER, 0, 0);
    ws_label(NONE);
}
static void build_head_smash(void) { ws_hit(after_head_smash); }

/* Close Combat, Hammer Arm: certain drops to the user's own stats; Charge Beam and Seed Flare: a chance, as the row has it */
static void after_close_combat(void) { ws_added(ME_DEF_MINUS_1 | ME_USER | ME_CERTAIN); ws_added(ME_SP_DEF_MINUS_1 | ME_USER | ME_CERTAIN); }
static void build_close_combat(void) { ws_hit(after_close_combat); }
static void build_hammer_arm(void) { ws_set_byte(EFFECT_BYTE, ME_SPD_MINUS_1 | ME_USER | ME_CERTAIN); ws_jump(S_HIT); }
static void build_charge_beam(void) { ws_set_byte(EFFECT_BYTE, ME_SP_ATK_PLUS_1 | ME_USER); ws_jump(S_HIT); }
static void build_seed_flare(void) { ws_set_byte(EFFECT_BYTE, ME_SP_DEF_MINUS_2); ws_jump(S_HIT); }

/* A move with no damage, as the game writes Spikes': its command checks and does the work (to `fail` when it
 * can't), then the move's announcement, animation and `message`; or "But it failed!" */
static void ws_status_move_x(u32 command, u32 message, u32 alternate_message, u32 after, int aimed);
static void ws_status_move_then(u32 command, u32 message, u32 alternate_message, u32 after) { ws_status_move_x(command, message, alternate_message, after, 0); }
static void ws_status_move(u32 command, u32 message, u32 alternate_message) { ws_status_move_x(command, message, alternate_message, 0, 0); }
/* at a target: to hit it first (check_accuracy, where the game's Protect stops it too); the alternate message is said
 * then without the move's animation, as a move that fails to affect its target */
static void ws_aimed_move(u32 command, u32 message, u32 alternate_message) { ws_status_move_x(command, message, alternate_message, 0, 1); }
static void ws_status_move_x(u32 command, u32 message, u32 alternate_message, u32 after, int aimed)
{
    enum { FAIL = 40, ALTERNATE, SAY, MISS };
    ws_check_attack_allowed();
    if (aimed) ws_check_accuracy(L(MISS), 0);
    ws_ext(command); ws_to(L(FAIL)); ws_to(alternate_message ? L(ALTERNATE) : L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_print_message(message);
    ws_label(SAY);
    ws_wait_message(0x40);
    if (after) ws_ext(after);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
    if (alternate_message) {
        ws_label(ALTERNATE);
        ws_announce_move();
        ws_consume_pp();
        if (aimed) ws_wait_frames(0x20);
        else { ws_play_move_animation(); ws_wait_animation(5); }
        ws_print_message(alternate_message);
        ws_jump(L(SAY));
    }
    if (aimed) {
        ws_label(MISS);
        ws_announce_move();
        ws_consume_pp();
        ws_wait_frames(0x20);
        ws_play_animation(B_DEFENDER, 0x17, 0);
        ws_print_result_message();
        ws_wait_message(0x40);
        ws_wait_animation(6);
        ws_jump(S_MOVE_END);
    }
    ws_label(FAIL);
    ws_announce_move();
    ws_consume_pp();
    ws_play_animation(B_DEFENDER, 0x17, 0);
    ws_set_status_halfword(7, 0, 0, 0x3B, 0, A_SHORT_80);
    ws_print_result_message();
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
}
static void build_trick_room(void) { ws_status_move(X_TRICK_ROOM, MSG(M_TRICK_ROOM), MSG(M_TRICK_ROOM_RESTORED)); }
static void build_tailwind(void) { ws_status_move(X_TAILWIND, MSG(M_TAILWIND), 0); }
static void build_gravity(void) { ws_status_move_then(X_GRAVITY, MSG(M_GRAVITY), 0, X_GRAVITY_FALL); }
static void build_lucky_chant(void) { ws_status_move(X_LUCKY_CHANT, MSG(M_LUCKY_CHANT), 0); }
static void build_stealth_rock(void) { ws_status_move(X_STEALTH_ROCK, MSG(M_STEALTH_ROCK), 0); }
static void build_toxic_spikes(void) { ws_status_move(X_TOXIC_SPIKES, MSG(M_TOXIC_SPIKES), 0); }

/* Defog (BATTLE_EFFECT_REMOVE_HAZARDS_SCREENS_EVA_DOWN): the target's evasion down one, as the game lowers a stat,
 * and its side's screens, Mist, Safeguard, Spikes, Toxic Spikes and Stealth Rock blown away, each said */
static void build_defog(void)
{
    enum { MISS = 40 };
    ws_check_attack_allowed();
    ws_check_accuracy(L(MISS), 0);
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_set_byte(EFFECT_BYTE, 0x1C | ME_CERTAIN);   /* evasion down 1 (MOVE_EFFECT_EVS_MINUS_1) */
    ws_apply_effect_with_chance();
    ws_ext(X_DEFOG);   /* each thing blown away, said by a script of its own */
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
    ws_label(MISS);
    ws_announce_move();
    ws_consume_pp();
    ws_wait_frames(0x20);
    ws_play_animation(B_DEFENDER, 0x17, 0);
    ws_compat_effectiveness_sound();
    ws_print_result_message();
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
}

/* scripts the port's C code runs (wsRunScript, as the game's end of turn does): a message about a battler, or the
 * field; and the hazards' */
/* a move Gravity or Heal Block stops (subscript_move_fail_gravity, subscript_move_is_heal_blocked), as the game's Taunt
 * stops one */

static void build_cant_use(u32 message)
{
    ws_play_animation(B_ATTACKER, 0x17, 0);
    ws_wait_animation(0);
    ws_print_message(message);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
}
static gptr s_say[32], s_hurt_by_stealth_rock[3], s_side_ends[8], s_poisoned[2], s_wish_heals[2][3];
static gptr s_cant_use[4], s_sturdy_endured;
/* the wish come true: the HP back (the attacker's 0x2D, negative) to the one coming out, as the hazards hurt it */
static void build_wish_heals(u32 message, u32 battler)
{
    ws_set_word_bits(A_FLAGS, 0x100100);
    ws_play_animation(battler, 0x15, 0);
    ws_wait_animation(0);
    ws_print_message(message);
    ws_wait_message(0x40);
    ws_apply_damage_and_update_hp(battler);
    ws_wait_hp_animation(battler);
    ws_refresh_status_icon(battler);
    ws_wait_animation(6);
    ws_return_sequence();
}
/* a status the port gives battler 21 (Toxic Spikes): its animation, message and icon */
static void build_status_shown(u32 message)
{
    ws_animate_primary_condition(B_SCRIPT);
    ws_wait_animation(0);
    ws_print_message(message);
    ws_wait_message(0x40);
    ws_refresh_status_icon(B_SCRIPT);
    ws_wait_animation(6);
    ws_end_sequence();
}
static void build_say(u32 message) { ws_print_message(message); ws_wait_message(0x40); ws_end_sequence(); }
/* as the game's screens wear off (lbl_80378B30): the side's first Pokemon is the attacker */
static void build_side_ends(u32 message)
{
    ws_play_animation(B_ATTACKER, 0x1F, 0);
    ws_wait_animation(0);
    ws_print_message(message);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_end_sequence();
}
/* as the game's Spikes hurt (lbl_80378DAF, lbl_80378D7C, lbl_80378DE2): the damage is the attacker's 0x2D, to the
 * Pokemon coming out, as the switch-in command names it (the defender, the attacker, or battler 21: the floor's 0x4B) */
static void build_hazard_hurts(u32 message, u32 battler)
{
    enum { REPLACED = 40 };
    ws_set_word_bits(A_FLAGS, 0x100100);
    ws_play_animation(battler, 0x18, 0);
    ws_wait_animation(0);
    ws_apply_damage_and_update_hp(battler);
    ws_wait_hp_animation(battler);
    ws_print_message(message);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_handle_fainted_battler(battler, 0, 0);
    ws_handle_fainted_battler(battler, 1, L(REPLACED));
    ws_return_sequence();
    ws_label(REPLACED);
    ws_award_experience(battler);
    ws_jump(S_FAINT_SWITCH);   /* the game's faint and switch */
}

/* Roost (BATTLE_EFFECT_HEAL_HALF_REMOVE_FLYING_TYPE): the game's Recover (0x803765B9), and no Flying type this turn
 * once it heals */
static void build_roost(void) { ws_ext(X_ROOST); ws_jump(S_RECOVER); }
/* the moves that only say what they've done: as the game's status moves, with the port's command doing it */
static void build_miracle_eye(void) { ws_aimed_move(X_MIRACLE_EYE, GM_IDENTIFIED, 0); }   /* {0f} identified {10}! */
static void build_aqua_ring(void) { ws_status_move(X_AQUA_RING, MSG(M_AQUA_RING), 0); }
static void build_magnet_rise(void) { ws_status_move(X_MAGNET_RISE, MSG(M_MAGNET_RISE), 0); }
static void build_embargo(void) { ws_aimed_move(X_EMBARGO, MSG(M_EMBARGO), 0); }
/* Heal Block fails as "It failed to affect {10}!" (heal_block_start) */
static void build_heal_block(void) { ws_aimed_move(X_HEAL_BLOCK, MSG(M_HEAL_BLOCK), MSG(M_FAILED_TO_AFFECT)); }
static void build_gastro_acid(void) { ws_aimed_move(X_GASTRO_ACID, MSG(M_ABILITY_SUPPRESSED), 0); }
static void build_worry_seed(void) { ws_aimed_move(X_WORRY_SEED, MSG(M_ACQUIRED), 0); }
static void build_power_trick(void) { ws_status_move(X_POWER_TRICK, MSG(M_POWER_TRICK), 0); }
static void build_power_swap(void) { ws_aimed_move(X_POWER_SWAP, MSG(M_POWER_SWAP), 0); }
static void build_guard_swap(void) { ws_aimed_move(X_GUARD_SWAP, MSG(M_GUARD_SWAP), 0); }
static void build_heart_swap(void) { ws_aimed_move(X_HEART_SWAP, MSG(M_HEART_SWAP), 0); }
/* the game's stat-change byte (lbl_8038FF76: the amount in its high nibble, 0x80 for down, the stat in its low one) and
 * its scripts that change it: the user's up (Swords Dance's, after its check_attack_allowed) and the target's down
 * (Growl's, from its announcement, past its substitute check and its accuracy) */
/* Acupressure (BATTLE_EFFECT_RANDOM_STAT_UP_2): a stat not at +6, at random, up two; the user's own, or its partner's
 * when it's aimed there (RANGE_USER_OR_ALLY), raised as the game's Swagger raises its target's */
static void build_acupressure(void)
{
    enum { PARTNER = 40, DONE };
    ws_check_attack_allowed();
    ws_ext(X_ACUPRESSURE); ws_to(S_FAILED); ws_to(L(PARTNER));
    ws_jump(S_RAISE_USER);
    ws_label(PARTNER);
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(6);
    ws_change_stat_stage(1, L(DONE));
    ws_jump_if_byte(0, A_RESULT, 2, L(DONE));
    ws_prepare_stat_change_animation();
    ws_play_animation(B_DEFENDER, 1, A_STAT_ANIM);
    ws_wait_animation(7);
    ws_print_message_from_table(T_STAT_MESSAGES);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_label(DONE);
    ws_jump(S_MOVE_END);
}
/* Psycho Shift (BATTLE_EFFECT_TRANSFER_STATUS): as the game's Toxic gives a status, then the user cured if it took */
static void build_psycho_shift(void)
{
    enum { IMMUNE = 40 };
    ws_check_attack_allowed();
    ws_announce_move();
    ws_consume_pp();
    ws_ext(X_PSYCHO_SHIFT); ws_to(S_FAILED_AFTER_ANNOUNCING); ws_to(L(IMMUNE));
    ws_check_accuracy(S_FAILED_AFTER_ANNOUNCING, 0);
    ws_play_move_animation();
    ws_wait_animation(6);
    ws_apply_primary_effect();
    ws_print_result_message();
    ws_wait_message(0x40);
    ws_ext(X_PSYCHO_SHIFT_CURE);
    ws_refresh_status_icon(B_ATTACKER);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
    ws_label(IMMUNE);
    ws_wait_frames(0x20);
    ws_print_message(GM_DOESNT_AFFECT);   /* It doesn't affect {10}... */
    ws_wait_message(0x40);
    ws_jump(S_MOVE_END);
}
/* Captivate (BATTLE_EFFECT_SP_ATK_DOWN_2_OPPOSITE_GENDER): once it hits, Oblivious makes it ineffective and the same
 * gender (or none) fails to affect the target; else the game's Sp. Atk down by two, substitute and all */
static void build_captivate(void)
{
    enum { NOT = 40, OBLIVIOUS, SAY };
    ws_check_attack_allowed();
    ws_check_accuracy(S_HIT_MISS, 0);   /* the plain hit's miss */
    ws_ext(X_CAPTIVATE); ws_to(L(NOT)); ws_to(L(OBLIVIOUS));
    ws_jump_if_condition_alternate(B_DEFENDER, 0x14, S_FAILED);
    ws_set_byte(A_STAT_CHANGE, 0xA4);
    ws_jump(S_LOWER_TARGET);
    ws_label(NOT);
    ws_announce_move();
    ws_consume_pp();
    ws_wait_frames(0x20);
    ws_print_message(MSG(M_FAILED_TO_AFFECT));
    ws_label(SAY);
    ws_wait_message(0x40);
    ws_jump(S_MOVE_END);
    ws_label(OBLIVIOUS);
    ws_announce_move();
    ws_consume_pp();
    ws_wait_frames(0x20);
    ws_print_message(MSG(M_MADE_INEFFECTIVE));
    ws_jump(L(SAY));
}
/* Sucker Punch (BATTLE_EFFECT_HIT_FIRST_IF_TARGET_ATTACKING): fails unless the target is about to use a damaging move */
static void build_sucker_punch(void)
{
    ws_check_attack_allowed();
    ws_ext(X_SUCKER_PUNCH); ws_to(S_FAILED); ws_to(S_FAILED);
    ws_hit(NULL);
}
/* Feint (BATTLE_EFFECT_REMOVE_PROTECT): fails unless the target protects itself this turn; then it hits through (its
 * row hasn't the Protect flag) and the target "fell for the feint", its protection gone */
static void after_feint(void)
{
    enum { MISSED = 50 };
    ws_ext(X_FEINT_DONE); ws_to(L(MISSED));
    ws_print_message(MSG(M_FELL_FOR_FEINT));
    ws_wait_message(0x40);
    ws_label(MISSED);
}
static void build_feint(void)
{
    ws_check_attack_allowed();
    ws_ext(X_FEINT); ws_to(S_FAILED); ws_to(S_FAILED);
    ws_hit(after_feint);
}

/* Metal Burst (BATTLE_EFFECT_METAL_BURST): half again the last damage a foe did the user this turn, back at it, as
 * the game's Counter does its damage */
static void build_metal_burst(void)
{
    ws_check_attack_allowed();
    ws_ext(X_METAL_BURST); ws_to(S_FAILED); ws_to(S_FAILED);
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_announce_move();
    ws_consume_pp();
    ws_calculate_type_without_messages();
    ws_adjust_fixed_damage();
    ws_jump(S_HIT_DAMAGE);
}
/* Copycat, Me First (BATTLE_EFFECT_USE_LAST_USED_MOVE, _USE_MOVE_FIRST): announced and animated as Metronome is,
 * then the move they take, as Metronome goes on to its (wsCmd9E) */
static void build_calls(u32 command)
{
    ws_check_attack_allowed();
    ws_announce_move();
    ws_wait_frames(0x20);
    ws_ext(command); ws_to(S_FAILED_AFTER_ANNOUNCING); ws_to(S_FAILED_AFTER_ANNOUNCING);
}
static void build_copycat(void) { build_calls(X_COPYCAT); }
static void build_me_first(void) { build_calls(X_ME_FIRST); }
/* the switch-in effects (wsCmd52) of one that came out in the middle of a move (U-turn's user's next one, an Eject
 * Button's, a Red Card's), with the move's attacker and defender kept for what of the move is left (X_KEEP_BATTLERS) */
static void ws_switch_in_effects_in_move(u32 battler)
{
    ws_ext(X_KEEP_BATTLERS);
    ws_apply_switch_in_effects(battler);
    ws_ext(X_KEPT_BATTLERS);
}
/* U-turn (BATTLE_EFFECT_SWITCH_HIT): the hit, then the user back and another out, as Baton Pass switches (mode 0:
 * nothing passed), unless it fainted, has none to come out, or the foes have none left */
static void after_u_turn(void)
{
    enum { STAY = 52 };
    ws_ext(X_U_TURN); ws_to(L(STAY)); ws_to(L(STAY));
    ws_jump_if_cannot_switch(B_ATTACKER, L(STAY), 0);
    ws_ext(X_PIVOT);   /* what the hit sets off before the user goes (subscript_attack_then_switch_out) */
    ws_ext(X_PIVOT_STAYS); ws_to(L(STAY));   /* (generation 5 on: a Red Card, an Eject Button or a Rocky Helmet's faint keeps it) */
    ws_print_message(MSG(M_WENT_BACK));
    ws_wait_message(0x40);
    /* a foe's Pursuit strikes it as it goes (BATTLE_SUBSCRIPT_PURSUIT), as the game's switching out has it (0x803788A7) */
    enum { PURSUIT = 53, PURSUIT_NEXT };
    ws_ext(X_PURSUIT_BEGIN);
    ws_set_byte(A_LOOP, 0);
    ws_set_byte(A_LOOP_END, 8);
    ws_label(PURSUIT);
    ws_check_pursuit_switch(L(PURSUIT_NEXT));
    ws_swap_attacker_and_defender();
    ws_check_destiny_bond();
    ws_call_sequence(S_PURSUIT_HIT);
    ws_swap_attacker_and_defender();
    ws_label(PURSUIT_NEXT);
    ws_add_byte(A_LOOP, 1);
    ws_jump_if_byte(3, A_LOOP, 8, L(PURSUIT));
    ws_ext(X_PURSUIT_END); ws_to(L(STAY));   /* one that fainted to it stays */
    ws_select_replacement_battler(B_ATTACKER, L(STAY));
    ws_apply_switch_out_ability(B_ATTACKER);
    ws_compat_wait_state();
    ws_buffer_switch_name(B_ATTACKER, 2);
    ws_return_battler_to_ball(B_ATTACKER);
    ws_load_switched_battler(B_ATTACKER);
    ws_initialize_switched_battler(B_ATTACKER, 0);
    ws_buffer_low_hp_message(B_ATTACKER);
    ws_print_message_from_table(T_SWITCH_IN_MESSAGES);
    ws_animate_switch_in(B_ATTACKER, 0);
    ws_wait_message(0);
    ws_compat_wait_state();
    ws_switch_in_effects_in_move(B_ATTACKER);
    ws_label(STAY);
}
static void build_u_turn(void) { ws_hit(after_u_turn); }
/* Healing Wish, Lunar Dance (BATTLE_EFFECT_FAINT_AND_FULL_HEAL_NEXT_MON, _AND_RESTORE_PP): fails unless another can
 * come out; the user faints, and the one that comes out in its place is healed as it does */
static void build_wish(u32 command)
{
    ws_check_attack_allowed();
    ws_announce_move();
    ws_consume_pp();
    ws_jump_if_cannot_switch(B_ATTACKER, S_FAILED_AFTER_ANNOUNCING, 0);
    ws_play_move_animation();
    ws_wait_animation(6);
    ws_ext(command);   /* the user's HP is the damage it takes, and the coming one's healing is set */
    ws_set_word_bits(A_FLAGS, 0x100100);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_wait_hp_animation(B_ATTACKER);
    ws_handle_fainted_battler(B_ATTACKER, 0, 0);
    ws_jump(S_MOVE_END);
}
/* Natural Gift (BATTLE_EFFECT_NATURAL_GIFT): the held Berry's power and type (none under Klutz or Embargo: it fails),
 * the Berry used up before the hit, so whether or not it lands */
static void build_natural_gift(void)
{
    enum { FAIL = 1 };
    ws_check_attack_allowed();
    ws_ext(X_NATURAL_GIFT); ws_to(L(FAIL));
    ws_hit_body(0);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
/* Fling (BATTLE_EFFECT_FLING): fails with Multitype, a Griseous Orb or under Embargo (Klutz doesn't stop it), or an
 * item of no Fling power; it says it flung the item, which is gone then, hit or miss; a hit gives the target the item's
 * Fling effect (subscript_fling: not through a substitute, not to one that fainted) */
static void after_fling(void)
{
    enum { NONE = 50, STATUS };
    ws_ext(X_FLING_EFFECT); ws_to(L(NONE)); ws_to(L(STATUS));
    ws_label(STATUS);
    ws_apply_primary_effect();
    ws_label(NONE);
}
static void build_fling(void)
{
    enum { FAIL = 1 };
    ws_check_attack_allowed();
    ws_ext(X_FLING); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_ext(X_FLUNG);
    ws_check_accuracy(S_HIT_MISS_ANNOUNCED, 0);   /* a miss: the game's, from past its announcing */
    ws_hit_damage(after_fling);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
/* Pluck and Bug Bite (BATTLE_EFFECT_EAT_BERRY, subscript_pluck): the hit, then the target's Berry eaten by the user,
 * its effect the user's (none under Klutz or Embargo), even if the target fainted; Sticky Hold keeps it */
static void after_pluck(void)
{
    enum { NONE = 50 };
    ws_ext(X_PLUCK); ws_to(L(NONE)); ws_to(S_STICKY_HOLD);   /* the game's Sticky Hold message, then the move's end */
    ws_label(NONE);
}
static void build_eat_berry(void) { ws_hit(after_pluck); }
/* Conversion, Conversion 2 and Camouflage fail for a user with Multitype (BtlCmd_TryConversion and the like), Role
 * Play and Skill Swap with Multitype or a Griseous Orb (subscript_copy_ability, _exchange_abilities); then the game's */
static void build_multitype_keeps(u32 game_script, int aimed)
{
    ws_check_attack_allowed();
    ws_announce_move();
    ws_consume_pp();
    if (aimed) ws_check_accuracy(S_FAILED_AFTER_ANNOUNCING, 0xFFFF);
    ws_ext(X_MULTITYPE_KEEPS); ws_to(S_FAILED_AFTER_ANNOUNCING);
    ws_jump(game_script);
}
/* the user's stat up one (0x8038FF76: stat 1 to 7), as the game's Skull Bash raises it, said either way */
static void ws_raise_user(u32 stat, u32 label)
{
    ws_set_byte(A_STAT_CHANGE, 0x10 | stat);
    ws_change_stat_stage(0x41, label);
    ws_jump_if_byte(0, A_RESULT, 2, label);
    ws_prepare_stat_change_animation();
    ws_play_animation(B_ATTACKER, 1, A_STAT_ANIM);
    ws_wait_animation(7);
    ws_print_message_from_table(T_STAT_MESSAGES);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_label(label);
}
/* Charge (BATTLE_EFFECT_SP_DEF_UP_DOUBLE_ELECTRIC_POWER, subscript_charge): the game's, then Sp. Def up one */
static void build_charge(void)
{
    enum { RAISED = 1 };
    ws_check_attack_allowed();
    ws_announce_move();
    ws_consume_pp();
    ws_set_charge();
    ws_play_move_animation();
    ws_wait_animation(0);
    ws_print_message(GM_CHARGE);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_raise_user(5, L(RAISED));
    ws_jump(S_MOVE_END);
}
/* Stockpile (subscript_stockpile): the game's count, then Defense and Sp. Def up one each, the ones that took counted */
static void build_stockpile(void)
{
    enum { DEF = 1, SPD };
    ws_check_attack_allowed();
    ws_announce_move();
    ws_consume_pp();
    ws_b(WS_OP_STOCKPILE);   /* wsCmd85: one more, or "can't stockpile any more" (0x80478D7D 1) */
    ws_play_move_animation();
    ws_wait_animation(0);
    ws_print_message_from_table(T_STOCKPILE_MESSAGES);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_jump_if_byte(0, A_RESULT, 1, S_MOVE_END);
    ws_ext(X_STOCK_MARK);
    ws_raise_user(2, L(DEF));
    ws_raise_user(5, L(SPD));
    ws_ext(X_STOCK_SEEN);
    ws_jump(S_MOVE_END);
}
/* Spit Up (BATTLE_EFFECT_SPIT_UP): 100 power a stockpile, the highest roll, the stockpile and its boosts gone before
 * it's aimed; its hit says they wore off. None stockpiled: the game's failure */
static void after_spit_up(void) { ws_print_message(MSG(M_WORE_OFF)); ws_wait_message(0x40); }
static void build_spit_up(void)
{
    ws_check_attack_allowed();
    ws_ext(X_SPIT_UP); ws_to(S_SPIT_UP_FAILED);
    ws_announce_move();
    ws_consume_pp();
    ws_check_accuracy(S_HIT_MISS_ANNOUNCED, 0);
    ws_hit_damage(after_spit_up);
}
/* Swallow (BATTLE_EFFECT_SWALLOW, subscript_swallow): the boosts gone, the game's heal, then that they wore off */
static void build_swallow(void)
{
    ws_check_attack_allowed();
    ws_announce_move();
    ws_consume_pp();
    ws_ext(X_STOCK_LOSE);
    ws_b(WS_OP_SWALLOW); ws_to(rd32(A_SWALLOW_TARGET));   /* wsCmd87: the heal, or its failure */
    ws_play_move_animation();
    ws_wait_animation(7);
    ws_wait_animation(4);
    ws_set_word_bits(A_FLAGS, 0x100);
    ws_apply_damage_and_update_hp(B_DEFENDER);
    ws_print_message(GM_SWALLOW_HEALED);
    ws_wait_message(0x40);
    ws_wait_hp_animation(B_DEFENDER);
    ws_wait_animation(6);
    ws_print_message(MSG(M_WORE_OFF));
    ws_wait_message(0x40);
    ws_jump(S_MOVE_END);
}
/* Struggle (BATTLE_EFFECT_STRUGGLE, subscript_struggle): typeless as the game's, its user hit with a quarter of its own
 * HP when it lands (Magic Guard or not), where the game's is a quarter of the damage */
static void after_struggle(void) { ws_ext(X_STRUGGLE); }
/* the game's effect 48 is Take Down's and Submission's too (BATTLE_EFFECT_RECOIL_QUARTER): theirs stays the game's, a
 * quarter of the damage done back (its added effect 0x0E, on the user, certain) */
static void build_struggle(void)
{
    enum { RECOIL_MOVE = 1 };
    ws_ext(X_NOT_STRUGGLE); ws_to(L(RECOIL_MOVE));
    ws_hit(after_struggle);
    ws_label(RECOIL_MOVE);
    ws_set_byte(EFFECT_BYTE, 0x0E | ME_USER | ME_CERTAIN);
    ws_jump(S_HIT);
}
/* Jump Kick and Hi Jump Kick (the game's effect 45; subscript_crash_on_miss): a user with Magic Guard doesn't crash */
static void build_jump_kick(void)
{
    enum { MISS = 1, IMMUNE };
    ws_check_attack_allowed();
    ws_check_accuracy(L(MISS), 0);
    ws_ext(X6_IMMUNE_CRASH); ws_to(L(IMMUNE));   /* (generation 5 and 6's: it crashes into a target it can't affect too) */
    ws_jump(S_HIT_ANNOUNCE);   /* the plain hit, from its announcement */
    ws_label(IMMUNE);
    ws_announce_move();
    ws_consume_pp();
    ws_wait_frames(0x20);
    ws_print_message(GM_DOESNT_AFFECT);
    ws_wait_message(0x40);
    ws_ext(X6_CRASH); ws_to(S_MOVE_END);
    ws_label(MISS);
    ws_announce_move();
    ws_consume_pp();
    ws_wait_frames(0x40);
    ws_play_animation(B_ATTACKER, 0x17, 0);
    ws_print_result_message();
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_ext(X_USER_GUARDED); ws_to(S_MOVE_END);
    ws_ext(X6_CRASH); ws_to(S_JUMP_KICK_CRASH);   /* generation 5 and 6's crash (host/gen6_moves.inc), else the game's */
}
/* Will-O-Wisp (the game's effect 167) at a Pokemon with Flash Fire: the ability takes it once it hits
 * (BattleSystem_TriggerImmunityAbility comes before the move's own script, where the game's turns a Fire type away
 * first); check_accuracy is where the game asks the absorbing abilities */
static void build_will_o_wisp(void)
{
    enum { GAME = 1, MISS };
    ws_check_attack_allowed();
    ws_ext(X_WISP); ws_to(L(GAME));
    ws_check_accuracy(L(MISS), 0);
    ws_label(GAME);
    ws_jump(S_WILL_O_WISP_ANNOUNCE);   /* the game's, from its announcement */
    ws_label(MISS);
    ws_announce_move();
    ws_consume_pp();
    ws_jump(S_FAILED_AFTER_ANNOUNCING);
}
/* Haze (BtlCmd_ResetAllStatChanges): the game's, and Focus Energy gone from every Pokemon too */
static void build_haze(void)
{
    ws_check_attack_allowed();
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(0);
    ws_reset_all_stat_stages();
    ws_ext(X_HAZE);
    ws_print_message(GM_HAZE);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
}
/* Power Herb (HOLD_EFFECT_CHARGE_SKIP, subscript_item_skip_charge_turn): once a two-turn move has charged, the user's
 * herb is used up and the move strikes this turn, from its second turn's script at strike; without one the move ends */
static void ws_power_herb(u32 strike)
{
    ws_ext(X_POWER_HERB); ws_to(S_MOVE_END);
    ws_play_animation(B_ATTACKER, 0x17, 0);
    ws_wait_animation(0);
    ws_print_message(MSG(M_POWER_HERB));
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_jump(strike);
}
/* the game's two-turn moves (its effects 39, 75, 145, 151, 155) with Power Herb: their first turn as the game's, the
 * charge (0x803767D1) with its message (sTWOTURN_STRINGID), then the herb on to their second turn's script */
enum { CHARGE = S_TWO_TURN_CHARGE, SECOND_TURN = S_TWO_TURN_SECOND, STRIKE_NOW = S_TWO_TURN_STRIKE, FLY_SECOND_TURN = S_FLY_SECOND,
       FLY_STRIKE_NOW = S_FLY_STRIKE };
static void build_two_turn(u32 string)
{
    ws_jump_if_condition_alternate(B_ATTACKER, 0x22, SECOND_TURN);
    ws_jump_if_word(4, A_FLAGS, 0x200, SECOND_TURN);
    ws_set_byte(A_TWO_TURN_STRING, string);
    ws_check_attack_allowed();
    ws_call_sequence(CHARGE);
    if (string == 2) {   /* Skull Bash raises the user's Defense first */
        enum { RAISED = 1 };
        ws_set_byte(A_STAT_CHANGE, 0x12);
        ws_change_stat_stage(0x41, L(RAISED));
        ws_jump_if_byte(0, A_RESULT, 2, L(RAISED));
        ws_prepare_stat_change_animation();
        ws_play_animation(B_ATTACKER, 1, A_STAT_ANIM);
        ws_wait_animation(7);
        ws_print_message_from_table(T_STAT_MESSAGES);
        ws_wait_message(0x40);
        ws_wait_animation(6);
        ws_label(RAISED);
    }
    ws_power_herb(STRIKE_NOW);
}
static void build_razor_wind(void) { build_two_turn(0); }
static void build_sky_attack(void) { build_two_turn(3); }
static void build_skull_bash(void) { build_two_turn(2); }
/* Solar Beam: no charge in the sun (0x8037790E) */
static void build_solar_beam(void)
{
    ws_set_byte(A_BYTE, 1);
    ws_get_status_halfword(7, 0, 0, 0x13, A_BYTE, A_HALF);
    ws_jump_if_halfword(0, A_HALF, 1, S_SOLAR_BEAM_NOW);
    build_two_turn(1);
}
/* Fly, Dig, Dive and Bounce: each its own message, and the user out of reach (as the game's), then the herb */
static void build_fly(void)
{
    enum { DIG = 1, FLY, DIVE, BOUNCE, CHARGE_NOW };
    ws_jump_if_condition_alternate(B_ATTACKER, 0x22, FLY_SECOND_TURN);
    ws_jump_if_word(4, A_FLAGS, 0x200, FLY_SECOND_TURN);
    ws_get_status_halfword(7, 0, 0, 0x37, 0, A_HALF);
    ws_jump_if_halfword(0, A_HALF, 0x13, L(FLY));
    ws_jump_if_halfword(0, A_HALF, 0x123, L(DIVE));
    ws_jump_if_halfword(0, A_HALF, 0x154, L(BOUNCE));
    ws_set_byte(A_TWO_TURN_STRING, 5); ws_jump(L(CHARGE_NOW));
    ws_label(BOUNCE); ws_set_byte(A_TWO_TURN_STRING, 7); ws_jump(L(CHARGE_NOW));
    ws_label(DIVE); ws_set_byte(A_TWO_TURN_STRING, 6); ws_jump(L(CHARGE_NOW));
    ws_label(FLY); ws_set_byte(A_TWO_TURN_STRING, 4);
    ws_label(CHARGE_NOW);
    ws_check_attack_allowed();
    ws_call_sequence(CHARGE);
    ws_set_semi_invulnerable();
    ws_power_herb(FLY_STRIKE_NOW);
}
/* Shadow Force (BATTLE_EFFECT_SHADOW_FORCE): the first turn the user vanishes, where no move reaches it (as Fly's
 * first turn, the game's effect 155, with the move kept for the next); the second it strikes, and a target that
 * protects itself is struck anyway (no Protect flag in its row) and loses its protection (subscript_feint) */
static void after_shadow_force(void)
{
    enum { UNPROTECTED = 50 };
    ws_ext(X_BROKE_THROUGH); ws_to(L(UNPROTECTED));
    ws_print_message(MSG(M_BROKE_THROUGH));
    ws_wait_message(0x40);
    ws_label(UNPROTECTED);
}
static void build_shadow_force(void)
{
    enum { STRIKE = 1 };
    ws_jump_if_condition_alternate(B_ATTACKER, 0x22, L(STRIKE));
    ws_jump_if_word(4, A_FLAGS, 0x200, L(STRIKE));
    ws_check_attack_allowed();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(7);
    ws_set_word_bits(A_FLAGS, 0x8000000);
    ws_set_byte(EFFECT_BYTE, 0x4C);   /* charging (MOVE_EFFECT_CHARGING, on the user) */
    ws_apply_primary_effect();
    ws_print_message(MSG(M_VANISHED));
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_ext(X_VANISH);
    ws_power_herb(L(STRIKE + 1));
    ws_label(STRIKE);
    ws_check_attack_allowed();
    ws_label(STRIKE + 1);
    ws_set_byte(EFFECT_BYTE, 0x0C);
    ws_set_byte(A_ANIM_SECOND_TURN, 1);       /* the animation's second turn */
    ws_clear_effect_condition(B_ATTACKER);
    ws_set_word_bits(A_FLAGS, 0x800);   /* no PP used */
    ws_set_byte(EFFECT_BYTE, 0);
    ws_ext(X_VANISH_OFF);
    ws_hit_body(after_shadow_force);
}
/* the drains (subscript_drain_half_damage_dealt), the game's effect 3 with Platinum's heal: X_DRAIN works out half the
 * HP the hit took, and whether Liquid Ooze turns it to damage (message 1 of the game's table) or Heal Block stops it */
static void build_drain(void)
{
    enum { MISS = 1, NONE, BLOCKED, SAY, HEAL };
    ws_check_attack_allowed();
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_announce_move();
    ws_consume_pp();
    ws_calculate_critical();
    ws_calculate_damage();
    ws_calculate_type_effectiveness();
    ws_adjust_damage();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_compat_effectiveness_sound();
    ws_animate_damage(B_DEFENDER);
    ws_compat_wait_state();
    ws_apply_damage_and_update_hp(B_DEFENDER);
    ws_print_critical_message();
    ws_wait_message(0x40);
    ws_print_result_message();
    ws_wait_message(0x40);
    ws_wait_hp_animation(B_DEFENDER);
    ws_wait_animation(6);
    ws_ext(X_DRAIN); ws_to(L(BLOCKED)); ws_to(L(NONE));
    ws_set_word_bits(A_FLAGS, 0x100);
    ws_ext(X_DRAIN_ANIMATION); ws_to(L(HEAL));
    ws_play_move_animation();
    ws_wait_animation(0);
    ws_label(HEAL);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_get_status_byte(7, 0, 0, 0x3D, 0, A_BYTE);
    ws_jump_if_byte(0, A_BYTE, 0, L(SAY));
    ws_print_message_from_table(T_DRAIN_MESSAGES);
    ws_wait_message(0x40);
    ws_label(SAY);
    ws_wait_hp_animation(B_ATTACKER);
    ws_wait_animation(6);
    ws_label(NONE);
    ws_handle_fainted_battler(B_ATTACKER, 0, 0);
    ws_handle_fainted_battler(B_DEFENDER, 0, 0);
    ws_jump(S_MOVE_END);
    ws_label(BLOCKED);
    ws_print_message(MSG(M_HEAL_BLOCKED));
    ws_wait_message(0x40);
    ws_jump(L(NONE));
}
/* Dream Eater (subscript_dream_eater), the game's effect 8 with Platinum's heal: none under Heal Block, and no Liquid
 * Ooze (with generation 5 and 6's abilities, Liquid Ooze: X_DREAM's second branch, or its third under Magic Guard) */
static void build_dream_eater(void)
{
    enum { ASLEEP = 1, AWAKE, BLOCKED, SAID, DONE, OOZE };
    ws_check_attack_allowed();
    ws_jump_if_condition_alternate(B_DEFENDER, 0x14, L(AWAKE));
    ws_jump_if_condition(B_DEFENDER, 8, L(ASLEEP));
    ws_label(AWAKE);
    ws_announce_move();
    ws_consume_pp();
    ws_wait_message(0x40);
    ws_jump(S_DREAM_EATER_AWAKE);
    ws_label(ASLEEP);
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_announce_move();
    ws_consume_pp();
    ws_calculate_critical();
    ws_calculate_damage();
    ws_calculate_type_effectiveness();
    ws_adjust_damage();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_compat_effectiveness_sound();
    ws_animate_damage(B_DEFENDER);
    ws_compat_wait_state();
    ws_apply_damage_and_update_hp(B_DEFENDER);
    ws_print_critical_message();
    ws_wait_message(0x40);
    ws_print_result_message();
    ws_wait_message(0x40);
    ws_wait_hp_animation(B_DEFENDER);
    ws_wait_animation(6);
    ws_ext(X_DREAM); ws_to(L(BLOCKED)); ws_to(L(OOZE)); ws_to(L(DONE));
    ws_play_move_animation();
    ws_wait_animation(7);
    ws_set_word_bits(A_FLAGS, 0x100);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_get_status_byte(7, 0, 0, 0x3D, 0, A_BYTE);
    ws_jump_if_byte(0, A_BYTE, 0, L(DONE));
    ws_print_message(GM_DREAM_EATEN);
    ws_wait_message(0x40);
    ws_wait_hp_animation(B_ATTACKER);
    ws_wait_animation(6);
    ws_jump(L(DONE));
    ws_label(BLOCKED);
    ws_print_message(MSG(M_HEAL_BLOCKED));
    ws_wait_message(0x40);
    ws_label(DONE);
    ws_handle_fainted_battler(B_DEFENDER, 0, 0);
    ws_jump(S_MOVE_END);
    /* generation 5 and 6's Liquid Ooze: the HP it would take back hurts it (the drains' message 1) */
    ws_label(OOZE);
    ws_set_word_bits(A_FLAGS, 0x100);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_print_message_from_table(T_DRAIN_MESSAGES);
    ws_wait_message(0x40);
    ws_wait_hp_animation(B_ATTACKER);
    ws_wait_animation(6);
    ws_handle_fainted_battler(B_ATTACKER, 0, 0);
    ws_jump(L(DONE));
}
/* the end of the turn's heals, under Heal Block (subscript_cannot_heal): the one healing (the script's attacker) can't */
static gptr s_cant_heal, s_leech_seed, s_wish_blocked, s_present_blocked;
static void build_cant_heal(void)
{
    ws_print_message(MSG(M_HEAL_BLOCKED));
    ws_wait_message(0x40);
    ws_end_sequence();
}
/* Leech Seed at the end of the turn (subscript_leech_seed_effect), the game's (0x80378B72) with Platinum's heal: the
 * seeded one (the attacker) loses its HP, then the one it feeds (the defender) has it, more with a Big Root, unless
 * Heal Block stops that; the seeded one's Liquid Ooze makes it damage, unless the other has Magic Guard */
static void build_leech_seed(void)
{
    enum { BLOCKED = 1, OOZE, DONE };
    ws_play_animation(B_ATTACKER, 0xE, A_STAT_ANIM);
    ws_wait_animation(7);
    ws_set_word_bits(A_FLAGS, 0x100100);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_wait_hp_animation(B_ATTACKER);
    ws_get_status_word(7, 0, 0, 0x41, 0, A_WORD);
    ws_set_status_word(7, 0, 0, 0x3E, 0, A_WORD);
    ws_ext(X_LEECH); ws_to(L(BLOCKED)); ws_to(L(OOZE));
    ws_jump(S_LEECH_HEAL);                 /* the game's heal, message 3 */
    ws_label(OOZE);
    ws_ext(X_GUARDED); ws_to(S_LEECH_OOZE);   /* the game's Liquid Ooze, message 4 */
    ws_print_message_from_table(T_LEECH_MESSAGES);
    ws_wait_message(0x40);
    ws_print_message(MSG(M_OOZE_SUPPRESSED));
    ws_wait_message(0x40);
    ws_jump(L(DONE));
    ws_label(BLOCKED);
    ws_print_message(MSG(M_HEAL_BLOCKED_TARGET));
    ws_wait_message(0x40);
    ws_label(DONE);
    ws_handle_fainted_battler(B_ATTACKER, 0, 0);
    ws_handle_fainted_battler(B_DEFENDER, 0, 0);
    ws_end_sequence();
}
/* Wish come true for one under Heal Block (subscript_wish_heal): told so, after "wish came true", as the game's
 * 0x80379052 says it (its defender is the one healed) */
static void build_wish_blocked(void)
{
    enum { SAY = 1 };
    ws_apply_wish(1, L(SAY));   /* the wisher's name, for the message (the HP it works out goes unused) */
    ws_label(SAY);
    ws_play_animation(B_DEFENDER, 0x17, 0);
    ws_wait_animation(0);
    ws_print_message(GM_WISH_CAME_TRUE);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_print_message(MSG(M_HEAL_BLOCKED_TARGET));
    ws_wait_message(0x40);
    ws_end_sequence();
}
/* Present's heal for a target under Heal Block (subscript_present_heal) */
static void build_present_blocked(void)
{
    ws_print_message(MSG(M_HEAL_BLOCKED_TARGET));
    ws_wait_message(0x40);
    ws_jump(S_MOVE_END);
}
/* the weather at the end of the turn (subscript_weather_continues): the game's sandstorm and hail (0x80378968), rain
 * (0x80378A5F) and sun (0x80378A7C) say so as they do, then X_WEATHER does each Pokemon's, as Platinum's
 * EndOfTurnWeatherEffect works them out */
static gptr s_weakness_policy;
static gptr s_move_immune[2];   /* generation 6's Oblivious against Taunt: "It doesn't affect {10}..." */
static gptr s_weather[3], s_weather_hurts[4], s_weather_heals, s_motor_drive[4], s_bad_dreams, s_anger_point, s_steadfast, s_life_orb,
            s_item_heals, s_item_hurts, s_orb[2], s_weakened;
static void build_weather(int kind)
{
    enum { STOPPED = 1 };
    ws_play_animation(B_ATTACKER, 0x1E, 0);
    if (kind == 0) ws_print_message_from_table(T_SANDSTORM_HAIL_MESSAGES);
    else if (kind == 1) ws_print_message_from_table(T_RAIN_MESSAGES);
    else ws_print_message(GM_SUN_GOES_ON);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    if (kind == 1) ws_jump_if_byte(0, A_RESULT, 2, L(STOPPED));
    ws_ext(X_WEATHER);
    ws_label(STOPPED);
    ws_end_sequence();
}
/* a Pokemon (the attacker) hurt by the weather: as the game's loop in 0x80378968 does it */
static void build_weather_hurts(u32 message)
{
    ws_set_word_bits(A_FLAGS, 0x1100120);
    ws_play_animation(B_ATTACKER, 0x18, 0);
    ws_wait_animation(5);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_print_message(message);
    ws_wait_message(0x40);
    ws_animate_damage(B_ATTACKER);
    ws_wait_hp_animation(B_ATTACKER);
    ws_wait_animation(6);
    ws_handle_fainted_battler(B_ATTACKER, 0, 0);
    ws_check_battle_result_and_switch(0);
    ws_clear_word_bits(A_FLAGS, 0x1100120);
    ws_end_sequence();
}
/* Motor Drive (subscript_absorb_and_speed_up_1_stage): the move is taken, and the defender's Speed goes up one, as the
 * game's Volt Absorb takes one (0x80379714; from 1, the PP used already) */
static void build_motor_drive(int pp_used, u32 message)
{
    if (!pp_used) ws_consume_pp();
    ws_announce_move();
    ws_wait_frames(0x20);
    ws_prepare_stat_change_animation();
    ws_play_animation(B_DEFENDER, 1, A_STAT_ANIM);
    ws_wait_animation(7);
    ws_print_message(message);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_set_status_halfword(7, 0, 0, 0x3B, 0, A_SHORT_82);
    ws_jump(S_MOVE_END);
}
/* A move its target's ability makes it immune to, said as the game says a type's ("It doesn't affect {10}..."): the
 * move is announced and used up as Motor Drive's is, and ends (generation 6's Oblivious against Taunt) */
static void build_move_immune(int pp_used)
{
    if (!pp_used) ws_consume_pp();
    ws_announce_move();
    ws_wait_frames(0x20);
    ws_print_message(GM_DOESNT_AFFECT);
    ws_wait_message(0x40);
    ws_set_status_halfword(7, 0, 0, 0x3B, 0, A_SHORT_82);
    ws_jump(S_MOVE_END);
}
/* Anger Point (subscript_critical_hit): after "A critical hit!", the defender's Attack to the most */
static void build_anger_point(void)
{
    ws_wait_message(0x40);
    ws_prepare_stat_change_animation();
    ws_play_animation(B_DEFENDER, 1, A_STAT_ANIM);
    ws_wait_animation(7);
    ws_print_message(MSG(M_MAXED_ATTACK));
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_end_sequence();
}
/* generation 6's Weakness Policy: the holder's Attack and Sp. Atk up two (the animation's, Attack's), then the words */
static void build_weakness_policy(void)
{
    ws_wait_message(0x40);
    ws_prepare_stat_change_animation();
    ws_play_animation(B_DEFENDER, 1, A_STAT_ANIM);
    ws_wait_animation(7);
    ws_print_message(MSG(M_WEAKNESS_POLICY));
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_end_sequence();
}
/* Steadfast (subscript_flinched): the game's flinch (0x803792F2), then the Speed up */
static void build_steadfast(void)
{
    ws_play_animation(B_ATTACKER, 0x17, 0);
    ws_wait_animation(0);
    ws_print_message(GM_FLINCHED);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_prepare_stat_change_animation();
    ws_play_animation(B_ATTACKER, 1, A_STAT_ANIM);
    ws_wait_animation(7);
    ws_print_message(MSG(M_STEADFAST));
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
}
/* A move with no one to aim at, under Generation 4's rules (subscript_no_target): what can stop its user from moving
 * first (Platinum's BeforeMove does that before the target is looked for), its PP spent, "X used Y!", "But there was no
 * target...", and a move it was held to is let go (UnlockMoveChoice) */
static gptr s_no_target;
static void build_no_target(void)
{
    ws_ext(X_CAN_MOVE);
    ws_announce_move();
    ws_consume_pp();
    ws_wait_frames(0x20);
    ws_print_message(MSG(M_NO_TARGET));
    ws_wait_message(0x40);
    ws_ext(X_NO_TARGET_ENDS);
    ws_jump(S_MOVE_END);
}
static void build_healing_wish(void) { build_wish(X_WISH_FAINT); }
static void build_lunar_dance(void) { build_wish(X_WISH_FAINT); }

/* the end-of-turn ones: about the attacker (the game's per-Pokemon end of turn makes each Pokemon that) */
static gptr s_aqua_ring_heals, s_turn_end_say[M_COUNT];
static void build_end_heal(u32 message)
{
    ws_set_word_bits(A_FLAGS, 0x100);
    ws_play_animation(B_ATTACKER, 0x15, 0);
    ws_wait_animation(0);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_print_message(message);
    ws_wait_message(0x40);
    ws_wait_hp_animation(B_ATTACKER);
    ws_wait_animation(6);
    ws_end_sequence();
}

static gptr s_item_recoil[2], s_item_restores, s_item_shown[3], s_micle, s_flung, s_stole_and_ate, s_knot[2], s_struggle;   /* held items' (below) */
static void build_item_recoil(int shown);
static void build_item_restores(void);
u32 colo_effect_script(u32 effect);
static void build_scripts(void);
#include "gen6_abilities.h"
static void g6_build_scripts(void);
static gptr g6_effect_script(u32 effect);
static void g6_command(u32 pc, u32 n);

static void build_g6_tail_glow(void);
static void build_g6_growth(void);
static void build_g6_minimize(void);
static void build_scripts(void)
{
    extern gptr colo_low_alloc(u32 size);
    static void (*const builders[EFFECT_COUNT - EFFECT_FIRST])(void) = {
        [EFFECT_WAKE_UP_SLAP - EFFECT_FIRST] = build_wake_up_slap,
        [EFFECT_LAST_RESORT - EFFECT_FIRST] = build_last_resort,
        [EFFECT_FIRE_FANG - EFFECT_FIRST] = build_fire_fang,
        [EFFECT_THUNDER_FANG - EFFECT_FIRST] = build_thunder_fang,
        [EFFECT_ICE_FANG - EFFECT_FIRST] = build_ice_fang,
        [EFFECT_FLARE_BLITZ - EFFECT_FIRST] = build_flare_blitz,
        [EFFECT_HEAD_SMASH - EFFECT_FIRST] = build_head_smash,
        [EFFECT_CLOSE_COMBAT - EFFECT_FIRST] = build_close_combat,
        [EFFECT_HAMMER_ARM - EFFECT_FIRST] = build_hammer_arm,
        [EFFECT_CHARGE_BEAM - EFFECT_FIRST] = build_charge_beam,
        [EFFECT_SEED_FLARE - EFFECT_FIRST] = build_seed_flare,
        [EFFECT_TRICK_ROOM - EFFECT_FIRST] = build_trick_room,
        [EFFECT_TAILWIND - EFFECT_FIRST] = build_tailwind,
        [EFFECT_GRAVITY - EFFECT_FIRST] = build_gravity,
        [EFFECT_LUCKY_CHANT - EFFECT_FIRST] = build_lucky_chant,
        [EFFECT_STEALTH_ROCK - EFFECT_FIRST] = build_stealth_rock,
        [EFFECT_TOXIC_SPIKES - EFFECT_FIRST] = build_toxic_spikes,
        [EFFECT_DEFOG - EFFECT_FIRST] = build_defog,
        [EFFECT_ROOST - EFFECT_FIRST] = build_roost,
        [EFFECT_MIRACLE_EYE - EFFECT_FIRST] = build_miracle_eye,
        [EFFECT_AQUA_RING - EFFECT_FIRST] = build_aqua_ring,
        [EFFECT_MAGNET_RISE - EFFECT_FIRST] = build_magnet_rise,
        [EFFECT_EMBARGO - EFFECT_FIRST] = build_embargo,
        [EFFECT_HEAL_BLOCK - EFFECT_FIRST] = build_heal_block,
        [EFFECT_GASTRO_ACID - EFFECT_FIRST] = build_gastro_acid,
        [EFFECT_WORRY_SEED - EFFECT_FIRST] = build_worry_seed,
        [EFFECT_POWER_TRICK - EFFECT_FIRST] = build_power_trick,
        [EFFECT_POWER_SWAP - EFFECT_FIRST] = build_power_swap,
        [EFFECT_GUARD_SWAP - EFFECT_FIRST] = build_guard_swap,
        [EFFECT_HEART_SWAP - EFFECT_FIRST] = build_heart_swap,
        [EFFECT_ACUPRESSURE - EFFECT_FIRST] = build_acupressure,
        [EFFECT_PSYCHO_SHIFT - EFFECT_FIRST] = build_psycho_shift,
        [EFFECT_CAPTIVATE - EFFECT_FIRST] = build_captivate,
        [EFFECT_SUCKER_PUNCH - EFFECT_FIRST] = build_sucker_punch,
        [EFFECT_FEINT - EFFECT_FIRST] = build_feint,
        [EFFECT_METAL_BURST - EFFECT_FIRST] = build_metal_burst,
        [EFFECT_COPYCAT - EFFECT_FIRST] = build_copycat,
        [EFFECT_ME_FIRST - EFFECT_FIRST] = build_me_first,
        [EFFECT_U_TURN - EFFECT_FIRST] = build_u_turn,
        [EFFECT_HEALING_WISH - EFFECT_FIRST] = build_healing_wish,
        [EFFECT_LUNAR_DANCE - EFFECT_FIRST] = build_lunar_dance,
        [EFFECT_SHADOW_FORCE - EFFECT_FIRST] = build_shadow_force,
        [EFFECT_VOLT_TACKLE - EFFECT_FIRST] = build_volt_tackle,
        [EFFECT_CHATTER - EFFECT_FIRST] = build_chatter,
        [EFFECT_NATURAL_GIFT - EFFECT_FIRST] = build_natural_gift,
        [EFFECT_FLING - EFFECT_FIRST] = build_fling,
        [EFFECT_EAT_BERRY - EFFECT_FIRST] = build_eat_berry,
        [EFFECT_DRAINING_KISS - EFFECT_FIRST] = build_drain,
        [EFFECT_G6_TAIL_GLOW - EFFECT_FIRST] = build_g6_tail_glow,
        [EFFECT_G6_GROWTH - EFFECT_FIRST] = build_g6_growth,
        [EFFECT_G6_MINIMIZE - EFFECT_FIRST] = build_g6_minimize,
    };
    if (ws_area) return;
    ws_area = colo_low_alloc(SCRIPT_AREA);
    ws_used = 0;
    { gptr start = ws_begin(); build_drain(); game_scripts[GAME_EFFECT_DRAIN] = ws_end(start); }
    { gptr start = ws_begin(); build_dream_eater(); game_scripts[GAME_EFFECT_DREAM_EATER] = ws_end(start); }
    { gptr start = ws_begin(); build_razor_wind(); game_scripts[GAME_EFFECT_RAZOR_WIND] = ws_end(start); }
    { gptr start = ws_begin(); build_sky_attack(); game_scripts[GAME_EFFECT_SKY_ATTACK] = ws_end(start); }
    { gptr start = ws_begin(); build_skull_bash(); game_scripts[GAME_EFFECT_SKULL_BASH] = ws_end(start); }
    { gptr start = ws_begin(); build_solar_beam(); game_scripts[GAME_EFFECT_SOLAR_BEAM] = ws_end(start); }
    { gptr start = ws_begin(); build_fly(); game_scripts[GAME_EFFECT_FLY] = ws_end(start); }
    { gptr start = ws_begin(); build_charge(); game_scripts[GAME_EFFECT_CHARGE] = ws_end(start); }
    { gptr start = ws_begin(); build_stockpile(); game_scripts[GAME_EFFECT_STOCKPILE] = ws_end(start); }
    { gptr start = ws_begin(); build_spit_up(); game_scripts[GAME_EFFECT_SPIT_UP] = ws_end(start); }
    { gptr start = ws_begin(); build_swallow(); game_scripts[GAME_EFFECT_SWALLOW] = ws_end(start); }
    { gptr start = ws_begin(); build_struggle(); game_scripts[GAME_EFFECT_STRUGGLE] = ws_end(start); }
    { gptr start = ws_begin(); build_jump_kick(); game_scripts[GAME_EFFECT_JUMP_KICK] = ws_end(start); }
    { gptr start = ws_begin(); build_will_o_wisp(); game_scripts[GAME_EFFECT_WILL_O_WISP] = ws_end(start); }
    { gptr start = ws_begin(); build_haze(); game_scripts[GAME_EFFECT_HAZE] = ws_end(start); }
    { static const u32 game[5][3] = { { GAME_EFFECT_CONVERSION, S_CONVERSION, 0 }, { GAME_EFFECT_CONVERSION_2, S_CONVERSION_2, 0 },
                                      { GAME_EFFECT_CAMOUFLAGE, S_CAMOUFLAGE, 0 }, { GAME_EFFECT_ROLE_PLAY, S_ROLE_PLAY, 1 },
                                      { GAME_EFFECT_SKILL_SWAP, S_SKILL_SWAP, 1 } };
      for (int k = 0; k < 5; k++) { gptr start = ws_begin(); build_multitype_keeps(game[k][1], (int)game[k][2]); game_scripts[game[k][0]] = ws_end(start); } }
    { gptr start = ws_begin(); build_cant_heal(); s_cant_heal = ws_end(start); }
    { gptr start = ws_begin(); build_no_target(); s_no_target = ws_end(start); }
    { gptr start = ws_begin(); build_leech_seed(); s_leech_seed = ws_end(start); }
    { gptr start = ws_begin(); build_wish_blocked(); s_wish_blocked = ws_end(start); }
    { gptr start = ws_begin(); build_present_blocked(); s_present_blocked = ws_end(start); }
    for (int k = 0; k < 3; k++) { gptr start = ws_begin(); build_weather(k); s_weather[k] = ws_end(start); }
    { static const u32 hurt[4] = { GM_SANDSTORM_HURTS, GM_HAIL_HURTS, MSG(M_HURT_BY_ABILITY), MSG(M_LOST_HP_BY_ABILITY) };
      for (int k = 0; k < 4; k++) { gptr start = ws_begin(); build_weather_hurts(hurt[k]); s_weather_hurts[k] = ws_end(start); } }
    { gptr start = ws_begin(); build_end_heal(MSG(M_RESTORED_BY_ABILITY)); s_weather_heals = ws_end(start); }
    for (int k = 0; k < 4; k++) { gptr start = ws_begin(); build_motor_drive(k & 1, MSG(k < 2 ? M_RAISED_SPEED : M_RAISED_SP_ATK)); s_motor_drive[k] = ws_end(start); }
    for (int k = 0; k < 2; k++) { gptr start = ws_begin(); build_move_immune(k); s_move_immune[k] = ws_end(start); }
    { gptr start = ws_begin(); build_weather_hurts(MSG(M_BAD_DREAMS)); s_bad_dreams = ws_end(start); }
    { gptr start = ws_begin(); build_anger_point(); s_anger_point = ws_end(start); }
    { gptr start = ws_begin(); build_weather_hurts(MSG(M_LIFE_ORB)); s_life_orb = ws_end(start); }
    { gptr start = ws_begin(); build_end_heal(MSG(M_ITEM_HEALS)); s_item_heals = ws_end(start); }
    { gptr start = ws_begin(); ws_play_animation(B_DEFENDER, 0x17, 0); ws_wait_animation(0); ws_print_message(MSG(M_WEAKENED)); ws_wait_message(0x40); ws_wait_animation(6); ws_end_sequence(); s_weakened = ws_end(start); }
    { gptr start = ws_begin(); build_weather_hurts(MSG(M_ITEM_HURTS)); s_item_hurts = ws_end(start); }
    for (int k = 0; k < 2; k++) {
        gptr start = ws_begin();
        ws_play_animation(B_ATTACKER, 0x17, 0); ws_wait_animation(0);
        ws_print_message(MSG(k ? M_FLAME_ORB : M_TOXIC_ORB)); ws_wait_message(0x40); ws_wait_animation(6); ws_end_sequence();
        s_orb[k] = ws_end(start);
    }
    { gptr start = ws_begin(); build_steadfast(); s_steadfast = ws_end(start); }
    for (int k = 0; k < 2; k++) { gptr start = ws_begin(); build_item_recoil(k); s_item_recoil[k] = ws_end(start); }
    { gptr start = ws_begin(); build_item_restores(); s_item_restores = ws_end(start); }
    for (int k = 0; k < 3; k++) {   /* the attacker's held item shown, with (1) its Custap Berry's or (2) its Quick Claw's message */
        gptr start = ws_begin();
        ws_play_animation(B_ATTACKER, 0x17, 0); ws_wait_animation(0);
        if (k) { ws_print_message(MSG(k == 1 ? M_CUSTAP : M_QUICK_CLAW)); ws_wait_message(0x40); }
        ws_wait_animation(6); ws_end_sequence();
        s_item_shown[k] = ws_end(start);
    }
    { gptr start = ws_begin(); ws_play_animation(B_SCRIPT, 0x17, 0); ws_wait_animation(0); ws_print_message(MSG(M_MICLE)); ws_wait_message(0x40); ws_wait_animation(6); ws_end_sequence(); s_micle = ws_end(start); }
    { gptr start = ws_begin(); build_say(MSG(M_FLUNG)); s_flung = ws_end(start); }
    { gptr start = ws_begin(); build_say(MSG(M_STOLE_AND_ATE)); s_stole_and_ate = ws_end(start); }
    { gptr start = ws_begin(); build_weather_hurts(MSG(M_RECOIL)); s_struggle = ws_end(start); }
    { gptr start = ws_begin(); ws_play_animation(B_SCRIPT, 0x17, 0); ws_wait_animation(0); ws_print_message(MSG(M_KNOT)); ws_wait_message(0x40); ws_wait_animation(6); ws_end_sequence(); s_knot[0] = ws_end(start); }
    { gptr start = ws_begin(); build_say(MSG(M_KNOT_OBLIVIOUS)); s_knot[1] = ws_end(start); }
    for (u32 m = M_SNOW_WARNING; m <= M_DOWNLOAD_SPA; m++) { gptr start = ws_begin(); build_ability_say(MSG(m), m >= M_DOWNLOAD_ATK); s_ability_say[m] = ws_end(start); }
    for (u32 i = 0; i < EFFECT_COUNT - EFFECT_FIRST; i++) {
        if (!builders[i]) continue;
        gptr start = ws_begin();
        builders[i]();
        effect_scripts[i] = ws_end(start);
    }
    static const u32 says[] = { M_TRICK_ROOM_ENDS, M_GRAVITY_ENDS, M_AIRBORNE, M_TOXIC_SPIKES_GONE, M_BLEW_AWAY,
                                M_PREVENTS_POISONING };
    for (u32 i = 0; i < sizeof says / sizeof says[0]; i++) { gptr start = ws_begin(); build_say(MSG(says[i])); s_say[says[i]] = ws_end(start); }
    static const u32 side_ends[] = { M_TAILWIND_ENDS, M_LUCKY_CHANT_ENDS };
    for (u32 i = 0; i < 2; i++) { gptr start = ws_begin(); build_side_ends(MSG(side_ends[i])); s_side_ends[i] = ws_end(start); }
    static const u8 hurt_battlers[3] = { B_DEFENDER, B_ATTACKER, B_SCRIPT };
    for (u32 i = 0; i < 3; i++) { gptr start = ws_begin(); build_hazard_hurts(MSG(M_STEALTH_ROCK_HURTS), hurt_battlers[i]); s_hurt_by_stealth_rock[i] = ws_end(start); }
    for (u32 w = 0; w < 2; w++)
        for (u32 i = 0; i < 3; i++) { gptr start = ws_begin(); build_wish_heals(MSG(w ? M_LUNAR_DANCE : M_HEALING_WISH), hurt_battlers[i]); s_wish_heals[w][i] = ws_end(start); }
    for (u32 i = 0; i < 2; i++) { gptr start = ws_begin(); build_status_shown(MSG(i ? M_BADLY_POISONED : M_POISONED)); s_poisoned[i] = ws_end(start); }
    { gptr start = ws_begin(); build_end_heal(MSG(M_AQUA_RING_HEALS)); s_aqua_ring_heals = ws_end(start); }
    for (u32 i = 0; i < 4; i++) { gptr start = ws_begin(); build_cant_use(MSG(i == 3 ? M6_BELCH_CANT : i == 2 ? M_CANT_ASSAULT_VEST : i ? M_CANT_HEAL_BLOCK : M_CANT_GRAVITY)); s_cant_use[i] = ws_end(start); }
    { gptr start = ws_begin(); build_weakness_policy(); s_weakness_policy = ws_end(start); }
    { gptr start = ws_begin(); build_say(COLO_XD ? 0x4EB4 : 0x75C9); s_sturdy_endured = ws_end(start); }
    static const u32 end_says[] = { M_MAGNET_RISE_ENDS, M_EMBARGO_ENDS, M_HEAL_BLOCK_ENDS, M_HEAL_BLOCKED, M_HEALING_WISH, M_LUNAR_DANCE, M_TAUNT_ENDS };
    for (u32 i = 0; i < sizeof end_says / sizeof end_says[0]; i++) { gptr start = ws_begin(); build_say(MSG(end_says[i])); s_turn_end_say[end_says[i]] = ws_end(start); }
    g6_build_scripts();
    colo_log("gen4: %u bytes of scripts\n", ws_used);
}

static gptr g6_old_effect(u32 effect);
static gptr g6z_effect_override(void);
u32 colo_effect_script(u32 effect)
{
    effect &= 0xFFFF;
    { gptr z = colo_gen4_rules() ? g6z_effect_override() : 0; if (z) return z; }   /* (a Z-Move's own script: host/gen6_zmove.inc) */
    if (effect < GAME_EFFECTS) {
        if (colo_gen4_rules()) {   /* the game's effects Generation 4 plays otherwise */
            build_scripts();
            { gptr own = g6_old_effect(effect); if (own) return own; }   /* (and generations 5 and 6) */
            if (game_scripts[effect]) return game_scripts[effect];
        }
        return rd32(A_EFFECT_TABLE + effect * 4);
    }
    build_scripts();
    if (effect < EFFECT_COUNT && effect_scripts[effect - EFFECT_FIRST]) return effect_scripts[effect - EFFECT_FIRST];
    { gptr own = g6_effect_script(effect); if (own) return own; }
    colo_log("gen4: no script for effect %u: a plain hit\n", effect);
    return S_HIT;
}

/* ---- the port's script commands ---- */
typedef void (*Command)(u32 pc);
static void cmd_none(u32 pc) { colo_log("gen4: unknown script command %02x at %08x\n", rd8(pc + 1), pc); pc_set(pc + 2); }
static void next(u32 pc, u32 size) { pc_set(pc + size); }
static void branch(u32 pc, u32 size, int taken) { pc_set(taken ? rd32(pc + 2) : pc + size); }
extern void fightFloorSetStatus(gptr floor, u32 a, u32 field, u32 index, u32 value);
enum { J_SLEEP = 8 };

/* X_WAKE_UP_SLAP: twice the power (the game's power multiplier, as SmellingSalt sets it) against a sleeping target
 * without a substitute, which the hit then wakes */
static void cmd_wake_up_slap(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Volatile* v = vol(attacker);
    if (v) v->wake_target = 0;
    if (!fightOutPokemonGetJoutaiMigawariHp(defender) && has_joutai(defender, J_SLEEP)) {
        fightFloorSetStatus(0, 0, 0x39, 0, 2);
        if (v) v->wake_target = 1;
    }
    next(pc, 2);
}
/* X_WAKE_TARGET label: wakes the target and goes on, or goes to label */
static void cmd_wake_target(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Volatile* v = vol(attacker);
    int wake = v && v->wake_target && alive(defender) && has_joutai(defender, J_SLEEP);
    if (v) v->wake_target = 0;
    if (wake) end_joutai(defender, J_SLEEP);
    branch(pc, 6, !wake);
}
/* BtlCmd_TryLastResort. Share the actual move history with the planner,
 * including the switch-in reset and moves stopped before they proceeded. */
static int last_resort_ready(gptr attacker)
{
    gptr p = fightOutPokemonGetPokemonPtr(attacker);
    const Volatile* v = vol(attacker);
    u32 known = 0;
    for (u32 slot = 0; slot < 4; slot++) if (pokemonGetStatus(p, 0, 0x7F, slot) & 0xFFFF) known++;
    return known >= 2 && v && v->last_resort_count + 1 >= known;
}
static void cmd_last_resort(u32 pc)
{
    branch(pc, 6, !last_resort_ready(fightTargetGetPtrAsNowFightType(0x11, 0)));
}
/* X_HALF_RECOIL label: half the damage the hit did (to the target or its substitute, the game's 0x2E) is the
 * attacker's to take, at least 1; to label when there's none to take (no damage, Rock Head, Magic Guard) */
enum { AB_ROCK_HEAD = 69, AB_MAGIC_GUARD = 98, MOVE_KNOCK_OFF = 282, AB_STICKY_HOLD = 60 };
static void cmd_half_recoil(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    u32 ability = fightOutPokemonGetTokuseiDataId(attacker), dealt = wazaGetStatus(waza, 0, 0x2E, 0);
    if (!dealt || ability == AB_ROCK_HEAD || ability == AB_MAGIC_GUARD || !alive(attacker)) { branch(pc, 6, 1); return; }
    u32 recoil = colo_mechanic(M_MOVES) ? (dealt + 1) / 2 : dealt / 2;   /* (generation 5 and 6's: rounded) */
    wazaSetStatus(waza, 0, 0x2D, 0, recoil ? recoil : 1);
    branch(pc, 6, 0);
}
/* ---- the field's and the sides' conditions (Trick Room and the rest), and hazards ---- */
extern s32 fightSideGetStatus(gptr side, u32 a, u32 field, u32 index);
extern void fightSideSetStatus(gptr side, u32 a, u32 field, u32 index, u32 value);
extern u32 fightSideGetCountAsJoutaiDataId(gptr side, u32 joutai);
extern void fightSideInitJoutaiDataId(gptr side, u32 joutai);
extern void msgctrlSetValue(u32 slot, u32 value);
extern gptr GSmsgGetGSchar(u32 key);
extern u32 pokemonTokuseiDataBiosGetName(gptr data);
extern gptr pokemonTokuseiDataBiosGetPtr(u32 ability);
enum { J_SPIKES = 0x4A, J_REFLECT_ = 0x48, J_LIGHT_SCREEN_ = 0x49, J_SAFEGUARD = 0x4B, J_MIST = 0x4C,
       J_POISON = 3, J_TOXIC = 4, AB_IMMUNITY = 17, AB_LEAF_GUARD = 102, AB_LEVITATE_ = 26,
       MOVE_REFLECT = 115, MOVE_LIGHT_SCREEN = 113, MOVE_MIST = 54, MOVE_SAFEGUARD = 219, MOVE_SPIKES = 191,
       MOVE_TOXIC_SPIKES = 390 + NEW_MOVE, MOVE_STEALTH_ROCK = 446 + NEW_MOVE };
static gptr side_ptr(int side) { return fightFloorGetValidFightSidePtr(0, (u32)side); }
static void run(gptr script) { RUN_SCRIPT(script); }
/* a command of two branches: on (pc + 10), to its first label (failed) or to its second */
static void outcome(u32 pc, int result)
{
    if (result == 1) wr8(wsa(A_RESULT_MESSAGE), 0);   /* the result message's index (lbl_80478D78[6]): none, so it's "But it failed!" */
    pc_set(result == 1 ? rd32(pc + 2) : result == 2 ? rd32(pc + 6) : pc + 10);
}
static int user_side(void) { return side_of_out(fightTargetGetPtrAsNowFightType(0x11, 0)); }
static void name_move(u32 slot, u32 move) { msgctrlSetValue(slot, GSmsgGetGSchar(wazaGetStatus(0, move, 1, 0))); }
/* the side's first Pokemon out, as the game's end of turn has it (fightTargetGetPtr 0xC, else 0xD) */
static gptr side_first(int side)
{
    gptr s = side_ptr(side);
    if (!s) return 0;
    gptr target = fightTargetGetPtrAsNowFightType(0xC, s);
    if (!fightOutPokemonCheckFightOut(target)) target = fightTargetGetPtrAsNowFightType(0xD, s);
    return target;
}

/* X_TRICK_ROOM: 5 turns of it, or it ends (BATTLE_EFFECT_TRICK_ROOM) */
static void cmd_trick_room(u32 pc)
{
    if (g4.trick_room) { g4.trick_room = 0; outcome(pc, 2); }
    else { g4.trick_room = 5; outcome(pc, 0); }
}
/* X_TAILWIND: 3 turns for the user's side, unless it blows already */
static void cmd_tailwind(u32 pc)
{
    int side = user_side();
    if (side < 0 || g4.tailwind[side]) { outcome(pc, 1); return; }
    g4.tailwind[side] = colo_mechanic(M_MOVES) ? 4 : 3;   /* (generation 5's: 4 turns) */
    outcome(pc, 0);
}
/* X_GRAVITY: 5 turns, unless it's on */
static void cmd_gravity(u32 pc)
{
    if (g4.gravity) { outcome(pc, 1); return; }
    g4.gravity = 5;
    outcome(pc, 0);
}
/* X_GRAVITY_FALL: gravity_start's loop. Each Pokemon, in the order Platinum keeps for the turn (monSpeedOrder:
 * BattleSystem_SortMonSpeedOrder, by speed without the moves' priority), comes down: Magnet Rise ends; one up in the
 * air with Fly or Bounce loses its move (UnlockMoveChoice) and shows again; one with Levitate (its own ability, as the
 * script reads it) or of the Flying type is told. One whose ability Gastro Acid suppressed, or that has rooted itself
 * with Ingrain, isn't told, after Magnet Rise and Fly have been seen to. */
extern void fightOutPokemonInitJoutaiKeep(gptr pokemon);
extern void fightOutPokemonInitJoutaiKie(gptr pokemon);
extern void fightOutPokemonSetVisibility(gptr pokemon, u32 visible);
enum { J_IN_THE_AIR = 0x1F };
/* down from the air, as the game brings the attacker back at the end of a move (finish_move_effects, its step 11):
 * Fly's vanishing ends, the model shows, and the path that keeps it up is let go; then the move it was charging
 * ends with the other kept states (UnlockMoveChoice) */
static void bring_down(gptr out)
{
    fightOutPokemonInitJoutaiKie(out);
    pokemonSetStatus(out, 0, 0x115, 0, 1);
    fightOutPokemonSetVisibility(out, 1);
    gptr effect = pokemonGetStatus(out, 0, 0xEE, 0);
    if (effect) reset_sequence(effect, 3);
    fightOutPokemonInitJoutaiKeep(out);
}
static void cmd_gravity_fall(u32 pc)
{
    gptr order[SLOTS]; int n = 0;
    for (int side = 0; side < 2; side++)
        for (u32 t = 0; t < 2; t++) {
            gptr trainer = side_ptr(side) ? fightSideGetValidFightTrainerPtr(side_ptr(side), t) : 0;
            for (u32 k = 0; trainer && k < 2 && n < SLOTS; k++) {
                gptr o = fightTrainerGetValidFightOutPokemonPtr(trainer, k);
                if (o) order[n++] = o;
            }
        }
    for (int j = 0; j < n - 1; j++)
        for (int k = j + 1; k < n; k++)
            if (!colo_gen4_compare_speed(order[j], order[k], 0)) { gptr t = order[j]; order[j] = order[k]; order[k] = t; }
    for (int i = 0; i < n; i++) {
        gptr o = order[i];
        Volatile* v = vol(o);
        Battler b; read_battler(o, &b);
        if (!b.hp) continue;
        if (v && v->magnet_rise) v->magnet_rise = 0;
        else if (has_joutai(o, J_IN_THE_AIR)) bring_down(o);
        else if (g6_sky_drop_vanished(o)) { g6_sky_drop_free(o, 1); continue; }
        else if ((v && v->gastro_acid) || has_joutai(o, J_INGRAIN)) continue;
        else if ((pokemonGetStatus(o, 0, 0x100, 0) & 0xFFFF) != AB_LEVITATE_ && !has_type(&b, TYPE_FLYING)) continue;
        fightFloorSetStatus(0, 0, 0x4B, 0, o);
        run(s_say[M_AIRBORNE]);
    }
    next(pc, 2);
}
/* X_LUCKY_CHANT: 5 turns for the user's side, unless it's on */
static void cmd_lucky_chant(u32 pc)
{
    int side = user_side();
    if (side < 0 || g4.lucky_chant[side]) { outcome(pc, 1); return; }
    g4.lucky_chant[side] = 5;
    outcome(pc, 0);
}
/* X_STEALTH_ROCK, X_TOXIC_SPIKES: on the foes' side; Stealth Rock once, Toxic Spikes twice */
static void cmd_stealth_rock(u32 pc)
{
    int side = user_side();
    if (side < 0 || g4.stealth_rock[1 - side]) { outcome(pc, 1); return; }
    g4.stealth_rock[1 - side] = 1;
    outcome(pc, 0);
}
static void cmd_toxic_spikes(u32 pc)
{
    int side = user_side();
    if (side < 0 || g4.toxic_spikes[1 - side] >= 2) { outcome(pc, 1); return; }
    g4.toxic_spikes[1 - side]++;
    outcome(pc, 0);
}
/* X_DEFOG: what the target's side has blown away, each told ("{0f} blew away {0d}!"), in Platinum's order */
static void cmd_defog(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    int side = side_of_out(defender);
    gptr s = side >= 0 ? side_ptr(side) : 0;
    if (s) {
        static const u16 screens[][2] = { { J_REFLECT_, MOVE_REFLECT }, { J_LIGHT_SCREEN_, MOVE_LIGHT_SCREEN },
                                          { J_MIST, MOVE_MIST }, { J_SAFEGUARD, MOVE_SAFEGUARD }, { J_SPIKES, MOVE_SPIKES } };
        for (u32 i = 0; i < 5; i++)
            if (fightSideIsJoutaiDataId(s, screens[i][0]) == 1) {
                fightSideInitJoutaiDataId(s, screens[i][0]);
                name_move(0xD, screens[i][1]);
                run(s_say[M_BLEW_AWAY]);
            }
        if (g4.toxic_spikes[side]) { g4.toxic_spikes[side] = 0; name_move(0xD, MOVE_TOXIC_SPIKES); run(s_say[M_BLEW_AWAY]); }
        if (g4.stealth_rock[side]) { g4.stealth_rock[side] = 0; name_move(0xD, MOVE_STEALTH_ROCK); run(s_say[M_BLEW_AWAY]); }
        if (g6_clear_web(side)) { name_move(0xD, g6_sticky_web_move()); run(s_say[M_BLEW_AWAY]); }   /* (generation 6's Sticky Web) */
    }
    /* generation 6's (M_MOVES): the user's side's hazards go too (Showdown's: its Spikes, Toxic Spikes, Stealth Rock,
     * Sticky Web) */
    int own = user_side();
    gptr u = own >= 0 && own != side ? side_ptr(own) : 0;
    if (u && colo_mechanic(M_MOVES)) {
        if (fightSideIsJoutaiDataId(u, J_SPIKES) == 1) { fightSideInitJoutaiDataId(u, J_SPIKES); name_move(0xD, MOVE_SPIKES); run(s_say[M_BLEW_AWAY]); }
        if (g4.toxic_spikes[own]) { g4.toxic_spikes[own] = 0; name_move(0xD, MOVE_TOXIC_SPIKES); run(s_say[M_BLEW_AWAY]); }
        if (g4.stealth_rock[own]) { g4.stealth_rock[own] = 0; name_move(0xD, MOVE_STEALTH_ROCK); run(s_say[M_BLEW_AWAY]); }
        if (g6_clear_web(own)) { name_move(0xD, g6_sticky_web_move()); run(s_say[M_BLEW_AWAY]); }
    }
    next(pc, 2);
}

/* As a Pokemon comes out (the game's wsCmd52, in place of its Spikes): Platinum's subscript_hazards_check, Toxic
 * Spikes, Spikes, then Stealth Rock. -1 when it's the game's to do (not Generation 4's rules), 1 when the Pokemon
 * fainted and another has come out in its place (the game's switch-in work stops there), else 0. */
static int g6_airborne(gptr out, const Battler* b);
static int grounded(gptr out, const Battler* b)
{
    Volatile* v = vol(out);
    if (colo_mechanic(M_ITEMS) || colo_mechanic(M_MOVES)) return !g6_airborne(out, b);   /* (generation 6's: an Air Balloon too) */
    if (g4.gravity || b->hold == G4_SPEED_DOWN_GROUNDED || g6_grounded(out)) return 1;
    if (b->ability == AB_LEVITATE_ || has_type(b, TYPE_FLYING) || (v && v->magnet_rise) || g6_floating(out)) return 0;
    return 1;
}
extern void fightWazaBiosCopy(gptr to, gptr from);
extern void fightWazaInitJoutai(gptr waza);
static int hurt_by(gptr out, gptr side, u32 damage, gptr script)
{
    extern gptr colo_low_alloc(u32 size);
    static gptr saved;
    if (!saved) saved = colo_low_alloc(0xC0);
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    /* as the game does around its Spikes: the attacker's move kept, its damage the hazard's, its state fresh */
    fightWazaBiosCopy(saved, waza);
#if COLO_XD   /* as XD's own Spikes (WS_POKE_RESHUFFLE_END): the miss mark and the one coming out's 0x15 go first */
    wr32(wsa(A_FLAGS), rd32(wsa(A_FLAGS)) & ~0x40u);
    end_joutai(out, 0x15);
#endif
    wazaSetStatus(waza, 0, 0x2D, 0, damage);
    fightWazaInitJoutai(waza);
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    if (logging()) colo_log("gen4: hazard %u to %08x (HP %u), attacker %08x waza %08x 2D=%u\n", damage, out,
                            pokemonGetStatus(fightOutPokemonGetPokemonPtr(out), 0, 0x83, 0) & 0xFFFF, attacker, waza, wazaGetStatus(waza, 0, 0x2D, 0));
    run(script);
    if (logging()) colo_log("gen4: hazard done, HP %u\n", pokemonGetStatus(fightOutPokemonGetPokemonPtr(out), 0, 0x83, 0) & 0xFFFF);
    fightWazaBiosCopy(waza, saved);
    return fightSideGetStatus(side, 0, 8, 0) == 0;   /* the faint brought another out, which did all this itself */
}
/* which of the three hazard scripts: by the battler the switch-in command names, as wsCmd52 picks its Spikes' */
static int hurt_variant(u32 operand) { return operand == B_DEFENDER ? 0 : (operand == B_ATTACKER || operand == 20) ? 1 : 2; }
int colo_gen4_move_banned(gptr out, u32 move);
/* the hazards themselves; 1 when the Pokemon fainted to them and another has come out in its place */
static int entry_hazards(gptr out, gptr side, int variant)
{
    static const u32 spikes[3] = { S_SPIKES_DEFENDER, S_SPIKES_ATTACKER, S_SPIKES_SCRIPT };
    int s = side_of_out(out);
    Battler b; read_battler(out, &b);
    /* Magic Guard: no hazard hurts it; from generation 5, Toxic Spikes still poison it and Sticky Web still slows it */
    int guarded = b.ability == AB_MAGIC_GUARD;
    if (s < 0 || !b.hp || (guarded && !colo_mechanic(M_ABILITIES))) return 0;
    fightSideSetStatus(side, 0, 8, 0, 1);
    if (grounded(out, &b)) {
        if (g4.toxic_spikes[s]) {
            if (has_type(&b, TYPE_POISON)) {
                g4.toxic_spikes[s] = 0;
                fightFloorSetStatus(0, 0, 0x4B, 0, out);
                fightFloorSetStatus(0, 0, 0x36, 0, out);
                run(s_say[M_TOXIC_SPIKES_GONE]);
            } else if (b.ability == AB_IMMUNITY || (b.ability == AB_LEAF_GUARD && weather_now() == WEATHER_SUN)) {
                fightFloorSetStatus(0, 0, 0x4B, 0, out);
                msgctrlSetValue(0x1C, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(b.ability))));
                run(s_say[M_PREVENTS_POISONING]);
            } else if (!b.status && !has_type(&b, TYPE_STEEL) && !fightOutPokemonGetJoutaiMigawariHp(out) &&
                       fightSideIsJoutaiDataId(side, J_SAFEGUARD) != 1) {
                int bad = g4.toxic_spikes[s] >= 2;
                start_joutai(out, bad ? J_TOXIC : J_POISON, 0);
                fightFloorSetStatus(0, 0, 0x4B, 0, out);
                run(s_poisoned[bad]);
            }
        }
        u32 layers = fightSideIsJoutaiDataId(side, J_SPIKES) == 1 && !guarded ? fightSideGetCountAsJoutaiDataId(side, J_SPIKES) : 0;
        if (layers && b.hp) {
            u32 damage = b.max_hp / ((5 - layers) * 2);
            if (hurt_by(out, side, damage ? damage : 1, spikes[variant])) return 1;
        }
    }
    read_battler(out, &b);
    if (g4.stealth_rock[s] && b.hp && !guarded) {
        u32 e = matchup(TYPE_ROCK, b.types[0], b.types[1]);   /* 4 neutral; 0, 1, 2, 8 or 16 */
        if (b.type3 != TYPE_NONE && b.type3 != b.types[0] && b.type3 != b.types[1]) e = e * matchup(TYPE_ROCK, b.type3, b.type3) / 4;
        if (e) {
            u32 divisor = e == 16 ? 2 : e == 8 ? 4 : e == 4 ? 8 : e == 2 ? 16 : 32;
            u32 damage = b.max_hp / divisor;
            if (hurt_by(out, side, damage ? damage : 1, s_hurt_by_stealth_rock[variant])) return 1;
        }
    }
    read_battler(out, &b);
    if (b.hp) g6_entry_hazards(out, s, &b);   /* Sticky Web */
    return 0;
}
int colo_gen4_entry_hazards(gptr out, gptr side, u32 operand)
{
    int variant = hurt_variant(operand & 0xFF);
    if (!colo_gen4_rules()) return -1;
    if (fightSideGetStatus(side, 0, 8, 0) != 0) return 0;   /* being done already, for the Pokemon this one replaced */
    /* one that faints to the hazards leaves the wish to the next (subscript_healing_wish: the hazards first, then the
     * cure and the HP) */
    if (entry_hazards(out, side, variant)) return 1;
    Battler b; read_battler(out, &b);
    Volatile* v = vol(out);
    if (v && v->z_heal && b.hp && !v->wish) {   /* a Z-Power's healing for the one in its place: its HP only (Showdown's healreplacement) */
        v->z_heal = 0;
        if (b.hp < b.max_hp) hurt_by(out, side, (u32)-(s32)(b.max_hp - b.hp), s_wish_heals[0][variant]);
    }
    if (v && v->wish && b.hp) {   /* Healing Wish, Lunar Dance: full HP, no status (and full PP) */
        int lunar = v->wish == 2;
        v->wish = 0;
        static const u8 statuses[] = { J_SLEEP, J_POISON, J_TOXIC, J_BURN, 7, J_PARALYSIS };
        for (u32 i = 0; i < sizeof statuses; i++) if (has_joutai(out, statuses[i])) end_joutai(out, statuses[i]);
        if (lunar)
            for (u32 slot = 0; slot < 4; slot++) pokemonSetStatus(b.pokemon, 0, 0x80, slot, 0xFF);   /* full, as far as the PP Ups go */
        hurt_by(out, side, (u32)-(s32)(b.max_hp - b.hp), s_wish_heals[lunar][variant]);
    }
    return 0;
}

/* The end of a turn: the sides' Tailwind and Lucky Chant after the game's Safeguard (Platinum's
 * FIELD_COND_CHECK_STATE_TAILWIND, _LUCKY_CHANT), Gravity after the weather, and Trick Room once each Pokemon's own
 * are done (SIDE_COND_CHECK_STATE_TRICK_ROOM). Each says so when it runs out. */
void colo_gen4_turn_end_sides(void)
{
    if (!colo_gen4_rules() || !colo_turn_end_part(TP_SIDES)) return;
    for (int side = 0; side < 2; side++)
        if (g4.tailwind[side] && !--g4.tailwind[side]) { fightFloorSetStatus(0, 0, 0x36, 0, side_first(side)); run(s_side_ends[0]); }
    for (int side = 0; side < 2; side++)
        if (g4.lucky_chant[side] && !--g4.lucky_chant[side]) { fightFloorSetStatus(0, 0, 0x36, 0, side_first(side)); run(s_side_ends[1]); }
}
static void turn_end_trick_room(void)
{
    if (g4.trick_room && !--g4.trick_room) run(s_say[M_TRICK_ROOM_ENDS]);
}
void colo_gen4_turn_end_field(void)
{
    if (!colo_gen4_rules()) return;
    if (colo_turn_end_by_effect() && s_turn_part == TP_FIELD) turn_end_trick_room();   /* (generation 5's: first of the field's) */
    if (colo_turn_end_part(TP_FIELD) && g4.gravity && !--g4.gravity) run(s_say[M_GRAVITY_ENDS]);
    g6_turn_end_field();
}
void colo_gen4_turn_end_trick_room(void)
{
    if (!colo_gen4_rules() || colo_turn_end_by_effect()) return;   /* (generation 5's is the field's: above) */
    turn_end_trick_room();
}

/* ---- what a Pokemon carries (Roost, Miracle Eye, Aqua Ring, Magnet Rise, Embargo, Heal Block, Gastro Acid, Power
 * Trick), and the moves that swap or give ---- */
enum { AB_TRUANT = 54, AB_MULTITYPE = 121, AB_OBLIVIOUS = 12, AB_INSOMNIA = 15, AB_KLUTZ = 103 };
/* the target's substitute */
static int substitute(gptr out) { return fightOutPokemonGetJoutaiMigawariHp(out) != 0; }
/* holding the Griseous Orb (its hold effect, whatever the item row) */
enum { ITEM_GRISEOUS_ORB = GAME_NEW_ITEM + 0x1F };   /* (Colosseum 0x243) */
/* it holds a Griseous Orb (BATTLEMON_HELD_ITEM: even under Klutz or Embargo) */
static int griseous(gptr out) { return (fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF) == ITEM_GRISEOUS_ORB; }
static void cmd_roost(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    Battler a; read_battler(attacker, &a);
    Volatile* v = vol(attacker);
    if (v && a.hp < a.max_hp) v->roosting = 1;   /* once it heals (Recover's HP-full check stops it otherwise) */
    next(pc, 2);
}
static void cmd_miracle_eye(u32 pc)
{
    Volatile* v = vol(fightTargetGetPtrAsNowFightType(0x12, 0));
    if (v) v->miracle_eye = 1;
    outcome(pc, 0);
}
static void cmd_aqua_ring(u32 pc)
{
    Volatile* v = vol(fightTargetGetPtrAsNowFightType(0x11, 0));
    if (!v || v->aqua_ring) { outcome(pc, 1); return; }
    v->aqua_ring = 1;
    outcome(pc, 0);
}
static void cmd_magnet_rise(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    Volatile* v = vol(attacker);
    if (!v || v->magnet_rise || fightOutPokemonGetTokuseiDataId(attacker) == AB_LEVITATE_ || has_joutai(attacker, J_INGRAIN)) { outcome(pc, 1); return; }
    v->magnet_rise = 5;
    outcome(pc, 0);
}
static void cmd_embargo(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Volatile* v = vol(defender);
    if (!v || substitute(defender) || fightOutPokemonGetTokuseiDataId(defender) == AB_MULTITYPE || v->embargo ||
        griseous(defender) || v->quick_claw_used || v->custap) { outcome(pc, 1); return; }
    v->embargo = 5;
    outcome(pc, 0);
}
static void cmd_heal_block(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Volatile* v = vol(defender);
    if (!v || substitute(defender) || v->heal_block) { outcome(pc, 2); return; }   /* "It failed to affect {10}!" */
    v->heal_block = 5;
    outcome(pc, 0);
}
/* generation 6's abilities that the moves and abilities that copy, swap or suppress one can't take (Showdown's ability
 * flags in its gen6 data): an ability's game number, and which */
enum { G6AF_NO_TRACE = 1, G6AF_NO_ROLE_PLAY = 2, G6AF_NO_ENTRAIN = 4, G6AF_NO_SKILL_SWAP = 8, G6AF_NO_SUPPRESS = 0x10 };
static int g6_ability_flag(u32 ability, u32 flag)
{
    static const struct { u16 ability; u8 flags; } table[] = {
        { 36 /* Trace */, 7 }, { 59 /* Forecast */, 7 }, { 122 /* Flower Gift */, 7 }, { 25 /* Wonder Guard */, 2 | 8 },
        { 121 /* Multitype */, 0x1F }, { AB6_ILLUSION, 0xF }, { AB6_IMPOSTER, 7 }, { AB6_ZEN_MODE, 7 },
        { AB6_STANCE_CHANGE, 0x1F } };
    if (!colo_mechanic(M_ABILITIES)) return 0;
    for (u32 i = 0; i < sizeof table / sizeof table[0]; i++) if (table[i].ability == (ability & 0xFFFF)) return (table[i].flags & flag) != 0;
    return 0;
}
static void cmd_gastro_acid(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Volatile* v = vol(defender);
    if (!v || substitute(defender) || v->gastro_acid || fightOutPokemonGetTokuseiDataId(defender) == AB_MULTITYPE ||
        g6_ability_flag(fightOutPokemonGetTokuseiDataId(defender), G6AF_NO_SUPPRESS)) { outcome(pc, 1); return; }   /* (and Stance Change) */
    v->gastro_acid = 1;
    outcome(pc, 0);
}
static void cmd_worry_seed(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 ability = pokemonGetStatus(defender, 0, 0x100, 0) & 0xFFFF;   /* its own, even suppressed (BATTLEMON_ABILITY) */
    if (substitute(defender) || ability == AB_TRUANT || ability == AB_MULTITYPE || griseous(defender) ||
        g6_ability_flag(ability, G6AF_NO_SUPPRESS) || (colo_mechanic(M_ABILITIES) && ability == AB_INSOMNIA)) { outcome(pc, 1); return; }
    pokemonSetStatus(defender, 0, 0x100, 0, AB_INSOMNIA);
    outcome(pc, 0);
}
static void cmd_power_trick(u32 pc)
{
    Volatile* v = vol(fightTargetGetPtrAsNowFightType(0x11, 0));
    if (v) v->power_trick ^= 1;
    outcome(pc, 0);
}
/* the stage fields swapped between the user and the target (attack, defense, speed, sp. atk, sp. def, accuracy,
 * evasion at 0xE6, 0xE7, 0xEA, 0xE8, 0xE9, 0xEB, 0xEC) */
static void swap_stages(const u8* fields, u32 n)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    for (u32 i = 0; i < n; i++) {
        u32 a = pokemonGetStatus(attacker, 0, fields[i], 0) & 0xFF, d = pokemonGetStatus(defender, 0, fields[i], 0) & 0xFF;
        pokemonSetStatus(attacker, 0, fields[i], 0, d);
        pokemonSetStatus(defender, 0, fields[i], 0, a);
    }
}
static void cmd_power_swap(u32 pc) { static const u8 f[] = { 0xE6, 0xE8 }; swap_stages(f, 2); outcome(pc, 0); }
static void cmd_guard_swap(u32 pc) { static const u8 f[] = { 0xE7, 0xE9 }; swap_stages(f, 2); outcome(pc, 0); }
static void cmd_heart_swap(u32 pc)
{
    static const u8 f[] = { 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xEB, 0xEC };
    swap_stages(f, 7);
    /* and Focus Energy, which Platinum keeps with the stages (exchange_all_stat_stages) */
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    int fa = has_joutai(attacker, J_FOCUS_ENERGY), fd = has_joutai(defender, J_FOCUS_ENERGY);
    if (fa != fd) {
        if (fa) { end_joutai(attacker, J_FOCUS_ENERGY); start_joutai(defender, J_FOCUS_ENERGY, 0); }
        else { end_joutai(defender, J_FOCUS_ENERGY); start_joutai(attacker, J_FOCUS_ENERGY, 0); }
    }
    outcome(pc, 0);
}
/* X_ACUPRESSURE: one of the target's stats not at +6, by rand % how many there are, in Platinum's order (attack,
 * defense, speed, sp. atk, sp. def, accuracy, evasion), up two as the game's MOVE_EFFECT_*_PLUS_2 on the user does */
static void cmd_acupressure(u32 pc)
{
    static const u8 fields[] = { 0xE6, 0xE7, 0xEA, 0xE8, 0xE9, 0xEB, 0xEC };
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    /* its own or its partner's: the game has no such aim, so the launcher's row is the user's (as Focus Energy's), and a
     * GC hero in a double battle chooses between the two in its own menu (colo_gen4_aim_user_or_ally); aimed at a foe
     * (a launcher before that made the row one aimed at a foe or the partner) it is the user's own */
    if (!defender || side_of_out(defender) != side_of_out(attacker)) {
        defender = attacker;
        fightFloorSetStatus(0, 0, 0x43, 0, attacker);
    }
    u32 valid[7], n = 0;
    for (u32 i = 0; i < 7; i++) if ((pokemonGetStatus(defender, 0, fields[i], 0) & 0xFF) < 12) valid[n++] = i;
    if (substitute(defender) || !n) { outcome(pc, 1); return; }
    static const u8 stat_ids[] = { 1, 2, 3, 4, 5, 6, 7 };   /* the game's stat numbers, in the same order */
    u32 stat = valid[GSrand() % n];
    wr8(wsa(A_STAT_CHANGE), (u8)(0x20 | stat_ids[stat]));
    outcome(pc, defender == attacker ? 0 : 2);
}
/* A move aimed at its user or the user's partner (Platinum's RANGE_USER_OR_ALLY: Acupressure), which the game has no
 * aim for: its row is aimed at the user, so the trainer AI uses it on itself, and in a double battle the GC hero's move
 * menu offers the user and its partner (series 601, series-xd 601) where the game's would choose the user */
int colo_gen4_aim_user_or_ally(u32 move) { return (wazaGetStatus(0, move & 0xFFFF, 9, 0) & 0xFFFF) == EFFECT_ACUPRESSURE; }
#if !COLO_XD
/* series 601: the GC hero's choice of target for such a move, in the game's target menu as fightMenu opens it for the
 * foes and the partner (_fightMenuFightTrainerGcHeroOpenMenuSubWazaSelectDefensePokemon: a status window's menu id for
 * each of four places, 0 for none, their count, and whether it's the link battle's hidden menu), here the user's and
 * its partner's. 1 for any other move or a single battle (the game chooses), 0 when the player backs out, else the one
 * chosen */
extern s32 menuFightOpenTarget(gptr arg, s32 cursor, s32 wait);
extern u32 menuFightCloseTarget(u32 wait);
extern gptr fightTargetGetPtr(u32 kind, gptr pokemon, u32 side);
extern u32 fightMenuGetFightOutPokemonPtrToStatusMenuId(gptr pokemon, u32 side);
extern u8 fn_801F18DC(u32 floor);   /* (a versus battle, two players at one TV: the hidden menus) */
gptr colo_gen4_select_user_or_ally(gptr user, u32 move, u32 side, u32 out_count)
{
    extern gptr colo_low_alloc(u32 size);
    static gptr arg;
    if ((out_count & 0xFF) < 2 || !colo_gen4_aim_user_or_ally(move)) return 1;
    if (!arg) arg = colo_low_alloc(0x24);
    for (;;) {
        gptr partner = fightTargetGetPtr(0xE, user, side);
        int there = partner && (fightOutPokemonCheckFightOut(partner) & 0xFF) == 1;
        memset(G(arg), 0, 0x24);
        wr32(arg + 4, fightMenuGetFightOutPokemonPtrToStatusMenuId(user, side));
        wr32(arg + 0xC, there ? fightMenuGetFightOutPokemonPtrToStatusMenuId(partner, side) : 0);
        wr8(arg + 0x20, 2);
        wr8(arg + 0x21, fn_801F18DC(0));
        s32 chosen = menuFightOpenTarget(arg, 0, 1);
        if (chosen < 0) { menuFightCloseTarget(1); return 0; }
        if (chosen == 0) { menuFightCloseTarget(1); return user; }
        if (chosen == 1 && there) { menuFightCloseTarget(1); return partner; }
    }
}
#endif
/* X_PSYCHO_SHIFT: the user's status, to be given (CheckCanShareStatus: the target has none, nor a substitute; the
 * user has one) */
static u32 status_of(gptr out)
{
    static const u8 by[][2] = { { J_SLEEP, 1 }, { J_POISON, 2 }, { J_BURN, 3 }, { J_PARALYSIS, 5 }, { J_TOXIC, 6 } };
    for (u32 i = 0; i < 5; i++) if (has_joutai(out, by[i][0])) return by[i][1];
    return 0;
}
enum { AB_LIMBER = 7, AB_WATER_VEIL = 41, AB_VITAL_SPIRIT = 72 };
static void cmd_psycho_shift(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    u32 effect = status_of(attacker);
    if (d.status || substitute(defender) || !effect) { outcome(pc, 1); return; }
    /* what each status's subscript stops it with (Platinum's subscript_poison and the like) */
    int sun = weather_now() == WEATHER_SUN, immune = ignorable(&a, &d, AB_LEAF_GUARD) && sun;
    int side = side_of_out(defender);
    if (side >= 0 && fightSideIsJoutaiDataId(side_ptr(side), J_SAFEGUARD) == 1) immune = 1;
    switch (effect) {
    case 1: immune |= ignorable(&a, &d, AB_INSOMNIA) || ignorable(&a, &d, AB_VITAL_SPIRIT); break;
    case 2: case 6: immune |= ignorable(&a, &d, AB_IMMUNITY) || ((has_type(&d, TYPE_POISON) || has_type(&d, TYPE_STEEL)) && !g7a_corrodes(attacker)); break;
    case 3: immune |= ignorable(&a, &d, AB_WATER_VEIL) || has_type(&d, TYPE_FIRE); break;
    case 5: immune |= ignorable(&a, &d, AB_LIMBER); break;
    }
    if (immune) { outcome(pc, 2); return; }
    wr8(wsa(EFFECT_BYTE), (u8)effect);
    outcome(pc, 0);
}
/* X_PSYCHO_SHIFT_CURE: the target took it, so the user is rid of it */
static void cmd_psycho_shift_cure(u32 pc)
{
    static const u8 joutai[] = { 0, J_SLEEP, J_POISON, J_BURN, 0, J_PARALYSIS, J_TOXIC };
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Battler d; read_battler(defender, &d);
    u32 effect = status_of(attacker);
    if (d.status && effect && effect < sizeof joutai && joutai[effect]) end_joutai(attacker, joutai[effect]);
    next(pc, 2);
}
/* X_CAPTIVATE: Oblivious (to the second label, its name in {1c}); no gender or the same one (to the first) */
static void cmd_captivate(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    if (ignorable(&a, &d, AB_OBLIVIOUS)) {
        msgctrlSetValue(0x1C, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(AB_OBLIVIOUS))));
        outcome(pc, 2);
        return;
    }
    if (a.gender == 2 || d.gender == 2 || a.gender == d.gender) { outcome(pc, 1); return; }
    outcome(pc, 0);
}

/* A Pokemon's ability as the game asks it (fightOutPokemonGetTokuseiDataId), as Platinum's Battler_Ability has it:
 * none when Gastro Acid suppressed it (but Multitype), and Levitate none under Gravity or once rooted by Ingrain */
u32 colo_gen4_ability(gptr out, u32 ability)
{
    if (!colo_gen4_rules()) return ability;
    Volatile* v = vol(out);
    if (v && v->gastro_acid && ability != AB_MULTITYPE && !g6_ability_flag(ability, G6AF_NO_SUPPRESS)) return 0;
    if (g6_origin(out)) ability = AB_LEVITATE_;   /* (Giratina's Origin Forme: generation 6's items mechanic) */
    if (ability == AB_LEVITATE_ && (g4.gravity || has_joutai(out, J_INGRAIN))) return 0;
    return ability;
}
/* The game's type check (fightSeqWazaTypeCalc: whether a move has any effect, and what it says of it) under Generation
 * 4's rules, as BattleSystem_ApplyTypeChart reads the two Pokemon:
 * - the move's type is Normal for a user with Normalize;
 * - a type of the target's that the chart passes over is none (the game's ??? type, neutral to all): Flying while it
 *   roosts, and against a Ground move when an Iron Ball, Ingrain or Gravity holds it down; Dark against a Psychic move
 *   under Miracle Eye; Ghost against a Normal or Fighting move under Foresight or from a user with Scrappy;
 * - the target's Levitate and Wonder Guard are none against a user with Mold Breaker. */
u32 colo_gen4_type_used(gptr attacker, u32 type)
{
    if (!colo_gen4_rules() || !attacker) return type;
    type = g6_type_used(attacker, fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF, type);
    return fightOutPokemonGetTokuseiDataId(attacker) == AB_NORMALIZE ? TYPE_NORMAL : type;
}
u32 colo_gen4_type_hit(gptr attacker, gptr defender, u32 move_type, u32 type)
{
    if (!colo_gen4_rules() || !attacker || !defender) return type;
    type &= 0xFFFF; move_type &= 0xFFFF;
    Battler d; read_battler(defender, &d);
    if (g6z_guardian(attacker)) return TYPE_MYSTERY;   /* (fixed damage: no effectiveness said, Showdown's damageCallback) */
    if (type == TYPE_FLYING) {
        if (colo_gen4_roosting(defender)) return TYPE_MYSTERY;
        if (move_type == TYPE_GROUND && (d.hold == G4_SPEED_DOWN_GROUNDED || has_joutai(defender, J_INGRAIN) || g4.gravity || g6_grounded(defender))) return TYPE_MYSTERY;
    }
    if (type == TYPE_DARK && move_type == TYPE_PSYCHIC && colo_gen4_miracle_eye(defender)) return TYPE_MYSTERY;
    /* a Ring Target's holder: none of its types is immune (host/gen6_items.inc) */
    if (g6i_ring_target(&d) && matchup(move_type, type, type) == 0) return TYPE_MYSTERY;
    if (type == TYPE_GHOST && (move_type == TYPE_NORMAL || move_type == TYPE_FIGHTING) &&
        (has_joutai(defender, J_FORESIGHT) || fightOutPokemonGetTokuseiDataId(attacker) == AB_SCRAPPY)) return TYPE_MYSTERY;
    return type;
}
u32 colo_gen4_type_ability(gptr attacker, u32 ability)
{
    if (!colo_gen4_rules() || !attacker) return ability;
    return breaks_mold(fightOutPokemonGetTokuseiDataId(attacker)) ? 0 : ability;
}
/* The game's type check takes a Ground move against Levitate (as Levitate's, its message and all) for Magnet Rise
 * too, and not against a Levitate Pokemon holding an Iron Ball (Platinum's ApplyTypeChart). 1 when it's immune. */
static int magnet_rise_said;
int colo_gen4_levitates(gptr out, u32 ability)
{
    if (!colo_gen4_rules()) return ability == AB_LEVITATE_;
    Battler b; read_battler(out, &b);
    if (b.hold == G4_SPEED_DOWN_GROUNDED || g6_grounded(out)) return 0;
    {   /* Thousand Arrows hits what floats (Showdown's ignoreImmunity Ground) */
        gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
        if (attacker && g6_hits_floating(fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF)) return 0;
    }
    if (ability == AB_LEVITATE_) return 1;
    Volatile* v = vol(out);
    if (v && v->magnet_rise && !has_joutai(out, J_INGRAIN)) { magnet_rise_said = 1; return 1; }
    /* generations 5 and 6's: an Air Balloon, Telekinesis (said as a type's immunity is) */
    if (g6i_balloon(&b) || g6_floating(out)) { g6_immune_said = 1; return 1; }
    return 0;
}
/* the message that says so (wsCmd0F's lbl_80279D18[4] is Levitate's): Platinum's for Magnet Rise */
/* A battle message as it opens (host/battlelog.c's winMsgOpenFight wrap): the trapping moves' table goes to Sand Tomb's
 * line for a move it hasn't, so Magma Storm has its own (subscript_bind_start's buffered message) */
enum { MOVE_MAGMA_STORM = 463 + NEW_MOVE };
u32 colo_gen4_message(u32 message)
{
    if (message != GM_SAND_TOMB_TRAPPED || !colo_gen4_rules()) return message;
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    if (attacker && (fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF) == MOVE_MAGMA_STORM) return MSG(M_MAGMA_TRAPPED);
    return message;
}
/* pokemonTokuseiDataBiosGetPtr past the game's 78 (Ruby and Sapphire's, to Cacophony 76 and Air Lock 77): Generation 4's abilities' rows (PokemonTokuseiData: 4 bytes, then the
 * name's and the description's message), their text in the port's group (gen4_abilities.h) */
enum { ABILITY_ROW = 12, FIRST_NEW_ABILITY = 78, ABILITY_END = 235 };   /* 78 to 123 as Generation 4 numbers them, 124 Tangled Feet, generations 5 to 7's 125 to 234 (their own + 1: host/gen6_abilities_text.h AB6_, AB7_) */
gptr colo_gen4_ability_row(u16 ability)
{
    static gptr rows;
    if (ability < FIRST_NEW_ABILITY || ability >= ABILITY_END || !colo_gen4_rules()) return 0;
    if (!rows) {
        extern gptr colo_low_alloc(u32 size);
        rows = colo_low_alloc((ABILITY_END - FIRST_NEW_ABILITY) * ABILITY_ROW);
        for (u32 a = FIRST_NEW_ABILITY; a < ABILITY_END; a++) {
            gptr row = rows + (a - FIRST_NEW_ABILITY) * ABILITY_ROW;
            wr32(row, 0);
            if (a >= 125) { wr32(row + 4, MSG(0x700 + a)); wr32(row + 8, MSG(0x800 + a)); }   /* (host/gen6_abilities.h) */
            else { wr32(row + 4, MSG(0x100 + a)); wr32(row + 8, MSG(0x180 + a)); }
        }
    }
    return rows + (ability - FIRST_NEW_ABILITY) * ABILITY_ROW;
}
/* ---- the abilities a Pokemon has as it comes out (BattleSystem_TriggerEffectOnSwitch) ----
 * Under Generation 4's rules the game's fightOutPokemonTokuseiCheckAppear, for any Pokemon coming out, runs this
 * instead: each step of Platinum's (Trace, the weather abilities, Intimidate, Download, Anticipation, Forewarn, Frisk,
 * Slow Start, Mold Breaker, Pressure, form changes) for every Pokemon out in speed order, each once while it stays out.
 * The game's own code does the work it has (the weather abilities, Intimidate, Forecast), called back with
 * game_appear set. */
enum { ANN_TRACE = 1, ANN_WEATHER = 2, ANN_INTIMIDATE = 4, ANN_DOWNLOAD = 8, ANN_ANTICIPATION = 0x10, ANN_FOREWARN = 0x20,
       ANN_FRISK = 0x40, ANN_SLOW_START = 0x80, ANN_MOLD_BREAKER = 0x100, ANN_PRESSURE = 0x200, ANN_ITEM = 0x400 };
enum { AB_DRIZZLE = 2, AB_CLOUD_NINE = 13, AB_INTIMIDATE = 22, AB_TRACE = 36, AB_SAND_STREAM = 45, AB_PRESSURE = 46,
       AB_FORECAST = 59, AB_DROUGHT = 70, AB_AIR_LOCK = 77, AB_DOWNLOAD = 88, AB_ANTICIPATION = 107, AB_FOREWARN = 108,
       AB_SNOW_WARNING = 117, AB_FRISK = 119 };
static int game_appear;
extern void fightOutPokemonSetTokuseiDataId(gptr pokemon, u32 ability);
extern gptr fightOutPokemonGetNicknamePtr(gptr pokemon);
extern void fightFloorWriteJoutaiDataId(gptr floor, u32 joutai, u32 value);
extern void fightFloorInitJoutaiDataId(gptr floor, u32 joutai);
/* Light Clay and the weather rocks (Platinum's HOLD_EFFECT_EXTEND_SCREENS, _RAIN, _SUN, _SANDSTORM, _HAIL): Reflect or
 * Light Screen (side 0x48, 0x49) or a weather move (floor J_HAIL_MOVE, hail, to J_HAIL_MOVE + 3, sandstorm) whose user holds one lasts five
 * turns and the item's parameter more, as Platinum adds it to the turns (battle_script.c's BtlCmd_SetReflect, the
 * weather scripts). The game counts a condition's turns up from 0 at each turn's end, and ends it at five: the count is
 * held back a turn for each turn added (extended_conditions). The game's command calls this once it has started one. */
extern void fightSideSetNowKaisuuJoutaiDataId(gptr side, u32 joutai, u32 turns);
extern void fightFloorSetNowKaisuuJoutaiDataId(gptr floor, u32 joutai, u32 turns);
void colo_gen4_condition_started(gptr side, u32 joutai)
{
    if (!colo_gen4_rules()) return;
    Battler x; read_battler(fightTargetGetPtrAsNowFightType(0x11, 0), &x);
    static const u8 rock[4] = { G4_EXTEND_HAIL, G4_EXTEND_SUN, G4_EXTEND_RAIN, G4_EXTEND_SANDSTORM };
    if (joutai == 0x48 || joutai == 0x49) {
        for (int s = 0; s < 2; s++)
            if (side && side == side_ptr(s)) g4.screen_extra[s][joutai - 0x48] = x.hold == G4_EXTEND_SCREENS ? (u8)x.power : 0;
    } else if (joutai >= J_HAIL_MOVE && joutai <= J_HAIL_MOVE + 3) {
        g4.weather = (u8)joutai;
        g4.weather_extra = x.hold == rock[joutai - J_HAIL_MOVE] ? (u8)x.power : 0;
    }
}
static void extended_conditions(void)
{
    for (int s = 0; s < 2; s++)
        for (u32 k = 0; k < 2; k++) {
            u8* extra = &g4.screen_extra[s][k];
            if (!*extra) continue;
            if (!side_ptr(s) || fightSideCheckWriteJoutaiDataId(side_ptr(s), 0x48 + k) == 2) { *extra = 0; continue; }
            u32 now = fightSideGetNowKaisuuJoutaiDataId(side_ptr(s), 0x48 + k);
            if (now && now != 0xFFFFFFFFu) fightSideSetNowKaisuuJoutaiDataId(side_ptr(s), 0x48 + k, now - 1);
            (*extra)--;
        }
    if (g4.weather_extra) {
        if (fightFloorCheckWriteJoutaiDataId(0, g4.weather) == 2) g4.weather_extra = 0;
        else {
            u32 now = fightFloorGetNowKaisuuJoutaiDataId(0, g4.weather);
            if (now && now != 0xFFFFFFFFu) fightFloorSetNowKaisuuJoutaiDataId(0, g4.weather, now - 1);
            g4.weather_extra--;
        }
    }
}
/* generation 6's weather from an ability (M_WEATHER_TURNS): a weather move's, five turns, and three more with the
 * ability holder's rock (Showdown's: an ability's weather with its durationCallback), in place of the game's lasting one */
enum { AB_SNOW_WARNING_ = 117, AB_DROUGHT_ = 70, AB_DRIZZLE_ = 2 };
static void gen6_weather_turns(const Battler* x)
{
    static const u8 rock[4] = { G4_EXTEND_HAIL, G4_EXTEND_SUN, G4_EXTEND_RAIN, G4_EXTEND_SANDSTORM };
    u32 kind = x->ability == AB_SNOW_WARNING_ ? 0 : x->ability == AB_DROUGHT_ ? 1 : x->ability == AB_DRIZZLE_ ? 2 : 3;
    for (u32 w = 0x4F; w <= J_HAIL_MOVE + 3; w++) if (fightFloorCheckWriteJoutaiDataId(0, w) != 2) fightFloorInitJoutaiDataId(0, w);
    fightFloorWriteJoutaiDataId(0, J_HAIL_MOVE + kind, 0);
    g4.weather = (u8)(J_HAIL_MOVE + kind);
    g4.weather_extra = x->hold == rock[kind] ? 3 : 0;
    g4.hail_lasts = 0;
    if (logging()) colo_log("gen6: weather %u from an ability, %u turns\n", kind, 5 + g4.weather_extra);
}
/* the hail at the end of the turn: Snow Warning's doesn't wear off */
int colo_gen4_hail_lasts(void)
{
    if (g4.hail_lasts && fightFloorCheckWriteJoutaiDataId(0, J_HAIL_MOVE) == 2) g4.hail_lasts = 0;
    return colo_gen4_rules() && g4.hail_lasts;
}
/* an ability's message about the Pokemon (floor 0x4B, {1e}) and its ability ({1c}), as the game's own (0x80379667) */
static void build_ability_say(u32 message, int raised)
{
    ws_wait_frames(0x20);
    if (raised) { ws_prepare_stat_change_animation(); ws_play_animation(25, 1, A_STAT_ANIM); ws_wait_animation(7); }
    else { ws_play_animation(25, 0x17, 0); ws_wait_animation(0); }
    ws_print_message(message);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_return_ability();
}
static void ability_say(gptr out, u32 message)
{
    build_scripts();
    Battler b; read_battler(out, &b);
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    msgctrlSetValue(0x1C, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(b.ability))));
    run(s_ability_say[message]);
}
/* every Pokemon out, in the order Platinum keeps for the turn (BattleSystem_SortMonSpeedOrder: by speed, without the
 * moves' priority) */
static int speed_order(gptr* order)
{
    int n = 0;
    for (int side = 0; side < 2; side++)
        for (u32 t = 0; t < 2; t++) {
            gptr trainer = side_ptr(side) ? fightSideGetValidFightTrainerPtr(side_ptr(side), t) : 0;
            for (u32 k = 0; trainer && k < 2 && n < SLOTS; k++) {
                gptr o = fightTrainerGetValidFightOutPokemonPtr(trainer, k);
                if (o) order[n++] = o;
            }
        }
    for (int j = 0; j < n - 1; j++)
        for (int k = j + 1; k < n; k++)
            if (!colo_gen4_compare_speed(order[j], order[k], 0)) { gptr t = order[j]; order[j] = order[k]; order[k] = t; }
    return n;
}
/* the Pokemon out on the other side (Platinum's enemy in slot right, then left; one twice in a single battle) */
static int enemies_of(gptr out, gptr* enemy)
{
    int side = side_of_out(out), n = 0;
    for (u32 t = 0; t < 2 && side >= 0; t++) {
        gptr trainer = side_ptr(!side) ? fightSideGetValidFightTrainerPtr(side_ptr(!side), t) : 0;
        for (u32 k = 0; trainer && k < 2 && n < 2; k++) {
            gptr o = fightTrainerGetValidFightOutPokemonPtr(trainer, k);
            if (o) enemy[n++] = o;
        }
    }
    if (n == 1) enemy[1] = enemy[0];
    return n;
}
static u32 raw_ability(gptr out) { return pokemonGetStatus(out, 0, 0x100, 0) & 0xFFFF; }
/* a Pokemon's type as the game reads it (fightOutPokemonGetZokuseiDataId, _IsZokuseiDataId), under Generation 4's rules:
 * Arceus with Multitype is its plate's type, both its types, by the item it holds even under Klutz or Embargo
 * (BattleMon_Get's BATTLEMON_TYPE_1 and _2); without a plate, its own */
enum { SP_ARCEUS = 493 + NEW_SPECIES };
extern int colo_types_on(void);
u32 colo_gen4_type(gptr out, u32 type)
{
    { u32 rks = g7i_rks_type(out); if (rks != TYPE_NONE) return rks; }   /* (Silvally's RKS System: host/gen7_items.inc) */
    if (g7a_corroded(out, type)) return TYPE_NONE;   /* (a Corrosion user's poison: host/gen7_abilities.inc) */
    if (!out || !colo_gen4_rules() || (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) != SP_ARCEUS || raw_ability(out) != AB_MULTITYPE) return type;
    const G4Item* it = g4_item(fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF);
    if (it && it->hold == G6_HOLD_PIXIE_PLATE && colo_mechanic(M_ITEMS) && colo_types_on()) return TYPE_FAIRY;   /* (generation 6's, with the Fairy type) */
    return it && it->hold >= G4_ARCEUS_FIRE && it->hold <= G4_ARCEUS_STEEL ? boosted_type(it->hold) : type;
}
static int traceable(gptr out) { u32 a = raw_ability(out); return alive(out) && a != AB_FORECAST && a != AB_TRACE && a != AB_MULTITYPE && !g6_ability_flag(a, G6AF_NO_TRACE); }
/* ChooseTraceTarget */
static gptr trace_target(gptr out)
{
    gptr e[2];
    if (!enemies_of(out, e)) return 0;
    if (traceable(e[0]) && traceable(e[1])) return (GSrand() & 1) ? e[1] : e[0];
    if (traceable(e[0])) return e[0];
    if (traceable(e[1])) return e[1];
    return 0;
}
static void with_game_appear(gptr out) { game_appear = 1; game_appear_abilities(out); game_appear = 0; }
/* ---- Cherrim's forms (BattleSystem_TriggerFormChange) ----
 * Cherrim is in its Overcast Form, and in its Sunshine Form while the sun is strong: by its species, while it has HP,
 * with no Cloud Nine or Air Lock out (Platinum checks no ability for it). The game checks Castform's form after each
 * move and end-of-turn script and as a Pokemon comes out, through fightGetForecastForm, which asks here first
 * (patches/series/210-cherrim-form.patch): 0 for any other Pokemon, else 0x100 and the change for the game to make,
 * as Castform's, with Castform's change script ("... transformed!"): 2 into Sunshine Form, 1 back, 0 none. Its
 * animation makes the model again, and fightOutPokemonCreateSequence asks colo_gen4_form_model which. Only a Cherrim
 * that has the Sunshine Form's model (the launcher's Battle Revolution models: colo_pack_form_model) changes, so one
 * that looks like a stand-in Pokemon isn't said to transform into what it already looks like. It comes out in its
 * Overcast Form again (colo_gen4_switched_in clears its state). */
enum { SP_CHERRIM = 421 + NEW_SPECIES };
extern u32 colo_pack_form_model(u32 species, u32 form);   /* host/pokemonpacks.c, host/xd/packs.c */
static void g6m_refresh_hud(gptr out);
u32 colo_gen4_cherrim_form(gptr out)
{
    { u32 own = colo_gen4_rules() ? g6_form_model_change(out) : 0; if (own) return own; }   /* (generations 5 and 6's battle forms) */
    if (!out || (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) != SP_CHERRIM || !colo_pack_form_model(SP_CHERRIM, 1)) return 0;
    Volatile* v = vol(out);
    u32 hp = pokemonGetStatus(fightOutPokemonGetPokemonPtr(out), 0, 0x83, 0) & 0xFFFF;
    if (!v || !hp) return 0x100;
    u8 sun = weather_now() == WEATHER_SUN;
    if (sun == v->sunshine) return 0x100;
    v->sunshine = sun;
    g6m_refresh_hud(out);
    if (logging()) colo_log("gen4: Cherrim %08x changes into its %s Form\n", out, sun ? "Sunshine" : "Overcast");
    return 0x100 | (sun ? 2u : 1u);
}
/* the model fightOutPokemonCreateSequence makes for a Pokemon: its form's (Cherrim's Sunshine Form), else the game's */
u32 colo_gen4_form_model(gptr out, u32 species, u32 model)
{
    extern u32 colo_pokemon_look_in(gptr pokemon, u32 species, u32 model, int in_battle);
#if !COLO_XD
    { extern u32 colo_lab_tour_model(gptr out); u32 tour = colo_lab_tour_model(out); if (tour) return tour; }   /* (the battle lab's model tour) */
#endif
    if (colo_gen4_rules() && out) { u32 own = g6_form_model(out, species, model); if (own != model) return own; }
    if ((species & 0xFFFF) == SP_CHERRIM && out) {
        Volatile* v = vol(out);
        u32 form = v && v->sunshine ? colo_pack_form_model(SP_CHERRIM, 1) : 0;
        if (form) return form;
    }
    /* its variant (host/pokemonlook.c): not for one in disguise, whose copy is the disguise's */
    if (!out || (colo_gen4_rules() && g6_illusion(out))) return model;
    return colo_pokemon_look_in(fightOutPokemonGetPokemonPtr(out), species, model, 1);
}
/* a Pokemon comes out: a Cherrim changes at once if the sun is strong, through the game's own check (its form-change
 * step: the switch-in pass's under Generation 4's rules, fightOutPokemonTokuseiCheckAppear's otherwise) */
void colo_gen4_cherrim_appear(gptr out)
{
#if COLO_XD
    extern void colo_xd_cherrim_check(gptr pokemon);   /* patches/series-xd/310-xd-cherrim-form.patch */
    if (out && (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) == SP_CHERRIM) colo_xd_cherrim_check(out);
#else
    extern u32 _fightCheckForecastSub(gptr pokemon, u32 unused, gptr changed);
    if (out && (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) == SP_CHERRIM) _fightCheckForecastSub(out, 0, 0);
#endif
}
static int anticipated(gptr out)
{
    static const u16 not_these[] = { 41, 87, 88, 89, 144, 249 };   /* Dragon Rage, level damage, Psywave, Counter, Mirror Coat, Metal Burst */
    Battler self; read_battler(out, &self);
    gptr e[2]; int n = enemies_of(out, e);
    for (int j = 0; j < n && j < 2; j++) {
        if (j == 1 && e[1] == e[0]) break;
        if (!alive(e[j])) continue;
        Battler foe; read_battler(e[j], &foe);
        for (u32 slot = 0; slot < 4; slot++) {
            u32 move = pokemonGetStatus(foe.pokemon, 0, 0x7F, slot) & 0xFFFF, effect = wazaGetStatus(0, move, 9, 0) & 0xFFFF, i, e4;
            if (!move) continue;
            type_chart(&foe, &self, move, foe.ability == AB_NORMALIZE ? TYPE_NORMAL : wazaGetStatus(0, move, 3, 0) & 0xFF,
                       wazaGetStatus(0, move, 7, 0) & 0xFFFF, 0, &e4);
            for (i = 0; i < sizeof not_these / sizeof not_these[0]; i++) if (not_these[i] == effect) break;
            if (e4 && i == sizeof not_these / sizeof not_these[0] && (e4 > 4 || (effect == 38 && self.level <= foe.level))) return 1;
        }
    }
    return 0;
}
/* Forewarn: the foes' strongest move (OHKO moves 150, Counter and the like 120, other moves of no fixed power 80), a
 * tie by a coin; else a foe's at random. 0 when the foes have no HP left */
static u32 forewarned(gptr out)
{
    gptr e[2]; int n = enemies_of(out, e);
    u32 best = 0, move_said = 0, hp = 0;
    for (int j = 0; j < n && j < 2; j++) {
        if (j == 1 && e[1] == e[0]) break;
        if (!alive(e[j])) continue;
        Battler foe; read_battler(e[j], &foe);
        hp += foe.hp;
        for (u32 slot = 0; slot < 4; slot++) {
            u32 move = pokemonGetStatus(foe.pokemon, 0, 0x7F, slot) & 0xFFFF, power = wazaGetStatus(0, move, 7, 0) & 0xFFFF;
            u32 effect = wazaGetStatus(0, move, 9, 0) & 0xFFFF;
            if (effect == GAME_EFFECT_SPIT_UP) power = 1;   /* worked out as it's used: 1 in Platinum's data, where the game's row has 100 */
            if (power == 1) power = effect == 38 ? 150 : (effect == 89 || effect == 144 || effect == 249) ? 120 : 80;
            if (best < power || (best == power && power && (GSrand() & 1))) { best = power; move_said = move; }
        }
    }
    if (best) return move_said;
    if (!hp) return 0;
    gptr foe = e[0];
    if (n > 1 && e[1] != e[0]) foe = (GSrand() & 1) ? e[1] : e[0];   /* BattleSystem_RandomOpponent */
    Battler f; read_battler(foe, &f);
    u32 count = 0;
    for (u32 slot = 0; slot < 4; slot++) if (pokemonGetStatus(f.pokemon, 0, 0x7F, slot) & 0xFFFF) count++;
    return count ? pokemonGetStatus(f.pokemon, 0, 0x7F, GSrand() % count) & 0xFFFF : 0;
}
int colo_gen4_switch_in(u32 pokemon)
{
    (void)pokemon;
    if (game_appear || !colo_gen4_rules()) return 0;
    build_scripts();
    gptr order[SLOTS]; int n = speed_order(order);
    g6m_appear(order, n);   /* (Mega Evolved ones in their forms again, Primal Reversion: before any ability) */
    /* one that came out holding an item can have Unburden's speed once it is gone (BattleSystem_InitBattleMon) */
    for (int i = 0; i < n; i++) {
        Volatile* v = vol(order[i]);
        if (!v || (v->announced & ANN_ITEM)) continue;
        v->announced |= ANN_ITEM;
        if (fightOutPokemonGetSoubiItemDataId(order[i]) & 0xFFFF) v->unburden = 1;
    }
    /* Trace: the ability of a foe that has one to give, as soon as there's one */
    for (int i = 0; i < n; i++) {
        gptr b = order[i]; Volatile* v = vol(b); Battler x; read_battler(b, &x);
        if (!v || (v->announced & ANN_TRACE) || !x.hp || x.ability != AB_TRACE || griseous(b)) continue;
        gptr from = trace_target(b);
        if (!from) continue;
        v->announced |= ANN_TRACE;
        u32 ability = raw_ability(from);
        fightOutPokemonSetTokuseiDataId(b, ability);
        fightFloorSetStatus(0, 0, 0x4B, 0, b);
        msgctrlSetValue(0xD, fightOutPokemonGetNicknamePtr(from));
        msgctrlSetValue(0xE, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(ability))));
        run(S_TRACE);
    }
    /* the weather abilities (Snow Warning's hail is the port's own) */
    for (int i = 0; i < n; i++) {
        gptr b = order[i]; Volatile* v = vol(b); Battler x; read_battler(b, &x);
        if (!v || (v->announced & ANN_WEATHER) || !x.hp) continue;
        if ((x.ability == AB_DRIZZLE || x.ability == AB_SAND_STREAM || x.ability == AB_DROUGHT || x.ability == AB_SNOW_WARNING) &&
            g6m_weather_blocked(b, 0)) {   /* (under one of generation 6's extreme weathers: it can't) */
            v->announced |= ANN_WEATHER;
            g6m_weather_blocked(b, 1);
            continue;
        }
        if (x.ability == AB_DRIZZLE || x.ability == AB_SAND_STREAM || x.ability == AB_DROUGHT) {
            v->announced |= ANN_WEATHER;
            with_game_appear(b);
            if (colo_mechanic(M_WEATHER_TURNS)) gen6_weather_turns(&x);
        }
        else if (x.ability == AB_SNOW_WARNING) {
            v->announced |= ANN_WEATHER;
            if (!colo_gen4_hail_lasts()) {
                for (u32 w = 0x4F; w <= J_HAIL_MOVE + 3; w++) if (fightFloorCheckWriteJoutaiDataId(0, w) != 2) fightFloorInitJoutaiDataId(0, w);
                fightFloorWriteJoutaiDataId(0, J_HAIL_MOVE, 0);
                g4.hail_lasts = 1;
                ability_say(b, M_SNOW_WARNING);
                if (colo_mechanic(M_WEATHER_TURNS)) gen6_weather_turns(&x);
            }
        }
    }
    /* Intimidate, the game's */
    for (int i = 0; i < n; i++) {
        gptr b = order[i]; Volatile* v = vol(b); Battler x; read_battler(b, &x);
        if (!v || (v->announced & ANN_INTIMIDATE) || !x.hp || x.ability != AB_INTIMIDATE) continue;
        v->announced |= ANN_INTIMIDATE;
        with_game_appear(b);
        gptr foes[2]; u8 before[2] = { 0, 0 }; int nf = enemies_of(b, foes);
        for (int f = 0; f < nf && f < 2; f++) before[f] = (u8)(pokemonGetStatus(foes[f], 0, 0xE6, 0) & 0xFF);
        g6_stat_source(b);   /* (the foes' Defiant and Competitive answer it at once: Showdown's onAfterEachBoost) */
        game_intimidate(b);
        g6_stat_source(0);
        g7i_intimidated(b, before, foes, nf);   /* (Adrenaline Orb) */
    }
    /* Download: Sp. Atk up when the foes' Defense (at its stage) is the more, else Attack */
    for (int i = 0; i < n; i++) {
        gptr b = order[i]; Volatile* v = vol(b); Battler x; read_battler(b, &x);
        if (!v || (v->announced & ANN_DOWNLOAD) || !x.hp || x.ability != AB_DOWNLOAD) continue;
        v->announced |= ANN_DOWNLOAD;
        gptr e[2]; int m = enemies_of(b, e); u32 def = 0, spdef = 0;
        for (int j = 0; j < m && j < 2; j++) {
            if (j == 1 && e[1] == e[0]) break;
            if (!alive(e[j]) || (substitute(e[j]) && !colo_mechanic(M_ABILITIES))) continue;   /* (from generation 5, one behind a substitute counts too) */
            Battler f; read_battler(e[j], &f);
            def += staged(f.stage_def, f.def);   /* the battle's own (a Power Trick's swap too) */
            spdef += staged(f.stage_spd, f.spd);
        }
        if (!def && !spdef) continue;
        u32 field = def >= spdef ? 0xE8 : 0xE6, stage = pokemonGetStatus(b, 0, field, 0) & 0xFF;
        if (stage >= 12) continue;
        pokemonSetStatus(b, 0, field, 0, stage + 1);
        wr8(wsa(A_STAT_CHANGE), 0x10 | (field == 0xE8 ? 4 : 1));
        ability_say(b, def >= spdef ? M_DOWNLOAD_SPA : M_DOWNLOAD_ATK);
    }
    /* Anticipation, Forewarn, Frisk */
    for (int i = 0; i < n; i++) {
        gptr b = order[i]; Volatile* v = vol(b); Battler x; read_battler(b, &x);
        if (!v || (v->announced & ANN_ANTICIPATION) || !x.hp || x.ability != AB_ANTICIPATION) continue;
        v->announced |= ANN_ANTICIPATION;
        if (anticipated(b)) ability_say(b, M_ANTICIPATION);
    }
    for (int i = 0; i < n; i++) {
        gptr b = order[i]; Volatile* v = vol(b); Battler x; read_battler(b, &x);
        if (!v || (v->announced & ANN_FOREWARN) || !x.hp || x.ability != AB_FOREWARN) continue;
        v->announced |= ANN_FOREWARN;
        u32 move = forewarned(b);
        if (move) { name_move(0xD, move); ability_say(b, M_FOREWARN); }
    }
    for (int i = 0; i < n; i++) {
        gptr b = order[i]; Volatile* v = vol(b); Battler x; read_battler(b, &x);
        if (!v || (v->announced & ANN_FRISK) || !x.hp || x.ability != AB_FRISK) continue;
        v->announced |= ANN_FRISK;
        gptr e[2]; int m = enemies_of(b, e); u32 item = 0;
        if (m && colo_mechanic(M_ABILITIES)) {   /* generation 6's: every foe's item, each said */
            for (int k = 0; k < m && k < 2; k++) {
                if (k && e[k] == e[0]) break;
                u32 held = alive(e[k]) ? fightOutPokemonGetSoubiItemDataId(e[k]) & 0xFFFF : 0;
                if (held) { fightFloorSetStatus(0, 0, 0x56, 0, held); ability_say(b, M_FRISK); }
            }
            m = 0;
        }
        if (m) {
            u32 i0 = alive(e[0]) ? fightOutPokemonGetSoubiItemDataId(e[0]) & 0xFFFF : 0, i1 = alive(e[1]) ? fightOutPokemonGetSoubiItemDataId(e[1]) & 0xFFFF : 0;
            if (e[1] != e[0] && i0 && i1) item = (GSrand() & 1) ? i1 : i0;
            else item = i0 ? i0 : i1;
        }
        if (item) { fightFloorSetStatus(0, 0, 0x56, 0, item); ability_say(b, M_FRISK); }
    }
    /* Slow Start, Mold Breaker, Pressure: said */
    static const struct { u32 ability, flag, message; } said[] = {
        { AB_SLOW_START, ANN_SLOW_START, M_SLOW_START }, { AB_MOLD_BREAKER, ANN_MOLD_BREAKER, M_MOLD_BREAKER },
        { AB_PRESSURE, ANN_PRESSURE, M_PRESSURE } };
    for (u32 k = 0; k < 3; k++)
        for (int i = 0; i < n; i++) {
            gptr b = order[i]; Volatile* v = vol(b); Battler x; read_battler(b, &x);
            if (!v || (v->announced & said[k].flag) || !x.hp || x.ability != said[k].ability) continue;
            if (said[k].ability == AB_SLOW_START && g4.total_turns > v->slow_start_turn) continue;
            v->announced |= said[k].flag;
            ability_say(b, said[k].message);
        }
    g6_appear(order, n);   /* generations 5 and 6's */
    /* form changes: Forecast, and Cloud Nine and Air Lock's look at it, the game's */
    for (int i = 0; i < n; i++) {
        Battler x; read_battler(order[i], &x);
        if (x.hp && (x.ability == AB_FORECAST || x.ability == AB_CLOUD_NINE || x.ability == AB_AIR_LOCK)) with_game_appear(order[i]);
        else if (x.hp) colo_gen4_cherrim_appear(order[i]);   /* and Cherrim's */
    }
    /* every Pokemon's held item, by speed (SWITCH_IN_CHECK_STATE_HELD_ITEM_STATUS): a Berry for what the entry hazards did */
    for (int i = 0; i < n; i++) held_item_check(order[i]);
    return 1;
}
/* the turn over: Slow Start's end is said when five turns are over since (the switch-in pass's SLOW_START step) */
static void slow_start_ends(void)
{
    if (!colo_gen4_rules()) return;
    gptr order[SLOTS]; int n = speed_order(order);
    for (int i = 0; i < n; i++) {
        Volatile* v = vol(order[i]); Battler x; read_battler(order[i], &x);
        if (!v || v->slow_start_over || !x.hp || x.ability != AB_SLOW_START || g4.total_turns - v->slow_start_turn != 5) continue;
        v->slow_start_over = 1;
        ability_say(order[i], M_SLOW_START_END);
    }
}
/* itemDataBiosGetPtr past the game's items, under Generation 4's rules: Diamond and Pearl's (ItemDataBios rows, 0x28
 * bytes), each as a Leftovers' row is (a Berry's, for one), with its own price, hold effect (100 and Platinum's, which
 * the game's own item code doesn't know), parameter, name and description (the port's text); and the Enigma Berry,
 * whose row Colosseum leaves blank (an e-Reader berry there; it asks this first for its own items) */
gptr colo_gen4_item_row(u16 number)
{
    extern gptr itemDataBiosGetPtr(u16 index);
    extern void colo_gen4_item_join(void);
    colo_gen4_item_join();   /* (the added TMs' and Game Corner balls' text is in the items' group too) */
    if (colo_tm_item(number)) return colo_tm_row(number);
    if (extra_ball(number)) return colo_ball_row(number);
    static gptr rows;
#if COLO_XD   /* the table's number for one of XD's (g4_item) */
    if (number >= FIRST_NEW_ITEM) { if (number < GAME_NEW_ITEM) return 0; number = (u16)(number - (GAME_NEW_ITEM - FIRST_NEW_ITEM)); }
#endif
    const G4Item* rowless = number < FIRST_NEW_ITEM ? g4_item(number) : 0;
    if (rowless && rowless->new_index < NEW_ITEMS) rowless = 0;
    int gen6 = number >= G6_FIRST_ITEM && number < G6_FIRST_ITEM + G6_NEW_ITEMS;   /* (generation 6's, with M_ITEMS) */
    if (gen6 && !g6_item_on(number)) return 0;
    const int rules = colo_gen4_rules() || g6_mint(number);   /* (the mints are in the game under any rules: host/mints.c) */
    if (!rules || (!rowless && !gen6 && (number < FIRST_NEW_ITEM || number >= FIRST_NEW_ITEM + NEW_ITEMS))) { if (logging() && number >= FIRST_NEW_ITEM) colo_log("gen4: item %u: none (rules %d)\n", number, rules); return 0; }
    if (!rows) {
        extern gptr colo_low_alloc(u32 size);
        gptr leftovers = itemDataBiosGetPtr(200), oran = itemDataBiosGetPtr(139);
        if (!leftovers || !oran) { if (logging()) colo_log("gen4: item rows: no Leftovers row yet\n"); return 0; }
        rows = colo_low_alloc((NEW_ITEMS + G6_NEW_ITEMS + ROWLESS_ITEMS) * 0x28);
        for (u32 i = 0; i < sizeof g4_items / sizeof g4_items[0] + G6_NEW_ITEMS; i++) {
            const G4Item* it = i < sizeof g4_items / sizeof g4_items[0] ? &g4_items[i] : &g6_items[i - sizeof g4_items / sizeof g4_items[0]];
            if (it->new_index < 0) continue;
            gptr row = rows + (u32)it->new_index * 0x28, like = it->pluck || it->gift_power ? oran : leftovers;
            memcpy(G(row), G(like), 0x28);
            wr8(row + 4, it->param);
            wr16(row + 6, it->price);
            wr16(row + 0xA, 100 + it->hold);
            wr16(row + 0xC, 0);
            wr32(row + 0x10, ITEM_MSG(G6_ITEM_NAME((u32)it->new_index)));
            wr32(row + 0x14, ITEM_MSG(G6_ITEM_DOC((u32)it->new_index)));
            wr32(row + 0x1C, 0); wr32(row + 0x20, 0);
            if (it->coupons) wr16(row + 8, it->coupons);   /* its price in Poke Coupons, for one an exchange sells (host/abilityitems.c) */
        }
    }
    if (gen6) return rows + (u32)g6_items[number - G6_FIRST_ITEM].new_index * 0x28;
    return rows + (rowless ? (u32)rowless->new_index : number - FIRST_NEW_ITEM) * 0x28;
}
u32 colo_gen4_result_message(u32 message, u32 index)
{
    if (index == 4 && magnet_rise_said) { magnet_rise_said = 0; return MSG(M_MAGNET_RISE_EVADES); }
    if (index == 4 && g6_immune_said) { g6_immune_said = 0; return GM_DOESNT_AFFECT; }
    if (index == 4 && g6_result_said) { u32 m = g6_result_said; g6_result_said = 0; return m; }   /* (g6_skip_target's) */
    return message;
}
int colo_gen4_item_suppressed(gptr out)
{
    if (!colo_gen4_rules()) return 0;
    Volatile* v = vol(out);
    return (v && v->embargo) || fightOutPokemonGetTokuseiDataId(out) == AB_KLUTZ || g6_items_off();
}

/* The end of a Pokemon's turn, at the points of Platinum's MON_COND_CHECK order the game lacks (the game's own
 * _fightSeqTurnEndJoutaiSub calls this): 0 after Ingrain (Aqua Ring), 1 after binding (Bad Dreams), 2 after Taunt
 * (Magnet Rise, Heal Block, Embargo), 3 after Yawn (the Orbs, Sticky Barb), 4 after the game's held items (Black
 * Sludge, at Platinum's Leftovers) */
static int enemies_of(gptr out, gptr* enemy);
static int micle(gptr out);
enum { AB_BAD_DREAMS = 123, AB_HYDRATION_ = 93 };
static void hydration_cures(gptr out, const Battler* x);
void colo_gen4_turn_end_battler(gptr out, u32 stage)
{
    if (!colo_gen4_rules()) return;
    Volatile* v = vol(out);
    Battler b; read_battler(out, &b);
    if (!v || !b.hp) return;
    gptr waza = pokemonGetStatus(out, 0, 0xD9, 0);
    /* Taunt ends with a word (subscript_taunt_end), where the game's ends without one: taunted before its Taunt step
     * (after this stage 1), not after it (stage 2, before Magnet Rise as Platinum's) */
    if (stage == 1 && colo_turn_end_part(TP_TAUNT)) v->taunted = has_joutai(out, 0x30);
    if (stage == 2 && colo_turn_end_part(TP_TAUNT) && v->taunted && !has_joutai(out, 0x30)) {
        v->taunted = 0; build_scripts(); run(s_turn_end_say[M_TAUNT_ENDS]);
    }
    /* generation 5's order: Sea of Fire and Grassy Terrain come first of a Pokemon's TP_RESIDUAL (stage 0 is before the
     * game's Shed Skin and Leftovers), Harvest, Moody and Pickup in TP_LATE */
    if (colo_turn_end_by_effect() && stage == 0 && s_turn_part == TP_RESIDUAL) {
        g6_turn_end_battler(out);
        /* its ability of order 5 (Showdown's sub-order 1, before Leftovers' 2): Hydration, which cures only while the
         * rain still falls (the weather's own part is over), and Healer; Shed Skin is the game's, next */
        read_battler(out, &b);
        if (b.hp && b.status && b.ability == AB_HYDRATION_ && weather_now() == WEATHER_RAIN) hydration_cures(out, &b);
        g6a_turn_end_residual(out);
        return;
    }
    if (colo_turn_end_by_effect() && stage == 4 && s_turn_part == TP_LATE) { g6a_turn_end_late(out); return; }
    switch (stage) {
    case 0:
        if (!colo_turn_end_part(TP_AQUA_RING)) break;
        if (v->aqua_ring && b.hp != b.max_hp) {
            if (v->heal_block) { run(s_turn_end_say[M_HEAL_BLOCKED]); break; }
            u32 heal = b.max_hp / 16;
            if (!heal) heal = 1;
            if (b.hold == G4_LEECH_BOOST) heal = heal * (100 + b.power) / 100;   /* Big Root */
            wazaSetStatus(waza, 0, 0x2D, 0, (u32)-(s32)heal);
            run(s_aqua_ring_heals);
        }
        break;
    case 1:   /* Bad Dreams: an eighth for each foe that has it, while asleep, unless Magic Guard */
        if (colo_turn_end_part(TP_LATE) && has_joutai(out, J_SLEEP) && b.ability != AB_MAGIC_GUARD) {
            build_scripts();
            gptr e[2]; int n = enemies_of(out, e);
            for (int i = 0; i < n && i < 2; i++) {
                if (i == 1 && e[1] == e[0]) break;
                Battler h; read_battler(e[i], &h);
                if (!h.hp || h.ability != AB_BAD_DREAMS) continue;
                read_battler(out, &b);
                if (!b.hp) break;
                fightFloorSetStatus(0, 0, 0x4B, 0, e[i]);
                msgctrlSetValue(0x1C, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(h.ability))));
                wazaSetStatus(waza, 0, 0x2D, 0, (u32)-divided(-(s32)b.max_hp, 8));
                run(s_bad_dreams);
            }
        }
        break;
    case 3:   /* its Berry for what the turn's end did to it (MON_COND_CHECK_STATE_ITEM_CONDITION), then
               * BattleSystem_TriggerDetrimentalHeldItem: a Toxic Orb or Flame Orb gives its holder that status
               * (unless it can't have it: subscript_badly_poison and _burn for a held item), a Sticky Barb hurts */
        if (!colo_turn_end_part(TP_LATE)) break;
        held_item_check(out);
        read_battler(out, &b);
        if (!b.hp) break;
        if (b.hold == G4_PSN_USER || b.hold == G4_BRN_USER) {
            int toxic = b.hold == G4_PSN_USER;
            Battler x; read_battler(out, &x);
            int side = side_of_out(out);
            if (x.status || (side >= 0 && fightSideIsJoutaiDataId(side_ptr(side), 0x4B) == 1)) break;
            if (toxic ? (x.ability == AB_IMMUNITY || has_type(&x, TYPE_POISON) || has_type(&x, TYPE_STEEL))
                      : (x.ability == AB_WATER_VEIL || has_type(&x, TYPE_FIRE))) break;
            if (x.ability == AB_LEAF_GUARD && weather_now() == WEATHER_SUN) break;
            build_scripts();
            start_joutai(out, toxic ? J_TOXIC : J_BURN, 0);
            if (fightOutPokemonIsUseHensinBuff(out) == 1) fightOutPokemonSetHensinPokemonStatusId(out, 0x7C, 0, 0);
            fightFloorSetStatus(0, 0, 0x56, 0, fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF);
            run(s_orb[!toxic]);
        } else if (b.hold == G4_DMG_USER_CONTACT_XFR && b.ability != AB_MAGIC_GUARD) {
            build_scripts();
            fightFloorSetStatus(0, 0, 0x56, 0, fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF);
            wazaSetStatus(waza, 0, 0x2D, 0, (u32)-divided(-(s32)b.max_hp, b.power ? (s32)b.power : 8));
            run(s_item_hurts);
        }
        break;
    case 4:   /* BattleSystem_TriggerLeftovers: Black Sludge heals a Poison type a sixteenth, hurts another an eighth */
        if (!colo_turn_end_part(TP_RESIDUAL)) break;
        if (!colo_turn_end_by_effect()) g6_turn_end_battler(out);   /* (Grassy Terrain's heal; by effect, at stage 0) */
        read_battler(out, &b);
        if (micle(out)) break;   /* the Micle Berry, at Platinum's MON_COND_CHECK_STATE_USE_ITEM */
        if (b.hold == G4_HP_RESTORE_PSN_TYPE) {
            build_scripts();
            fightFloorSetStatus(0, 0, 0x56, 0, fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF);
            if (has_type(&b, TYPE_POISON)) {
                if (b.hp < b.max_hp) { wazaSetStatus(waza, 0, 0x2D, 0, (u32)-divided((s32)b.max_hp, 16)); run(s_item_heals); }
            } else if (b.ability != AB_MAGIC_GUARD) {
                wazaSetStatus(waza, 0, 0x2D, 0, (u32)-divided(-(s32)b.max_hp, 8));
                run(s_item_hurts);
            }
        }
        break;
    case 2:
        if (colo_turn_end_part(TP_MAGNET_RISE) && v->magnet_rise && !--v->magnet_rise) run(s_turn_end_say[M_MAGNET_RISE_ENDS]);
        if (colo_turn_end_part(TP_HEAL_BLOCK) && v->heal_block && !--v->heal_block) run(s_turn_end_say[M_HEAL_BLOCK_ENDS]);
        if (colo_turn_end_part(TP_EMBARGO) && v->embargo && !--v->embargo) run(s_turn_end_say[M_EMBARGO_ENDS]);
        break;
    }
    /* generation 5's Zen Mode: last of a Pokemon's turn end (Showdown's 29), after the Orbs */
    if (colo_turn_end_by_effect() && stage == 3 && s_turn_part == TP_LATE && alive(out)) { build_scripts(); g6_zen_mode(out); }
}

/* The moves Gravity and Heal Block stop a Pokemon from using (Platinum's sMovesAffectedByGravity, by Heal Block):
 * 1 Gravity's, 2 Heal Block's, 0 neither */
enum { MOVE_ME_FIRST_6 = 382 + NEW_MOVE };
int colo_gen4_move_banned(gptr out, u32 move)
{
    static const u16 gravity[] = { 340 /* Bounce */, 19 /* Fly */, 136 /* Hi Jump Kick */, 26 /* Jump Kick */,
                                   393 + NEW_MOVE /* Magnet Rise */, 150 /* Splash */, 507 + NEW_MOVE /* Sky Drop */ };
    static const u16 heal_block[] = { 105 /* Recover */, 135 /* Softboiled */, 156 /* Rest */, 208 /* Milk Drink */,
                                      234 /* Morning Sun */, 235 /* Synthesis */, 236 /* Moonlight */, 256 /* Swallow */,
                                      456 + NEW_MOVE /* Heal Order */, 303 /* Slack Off */, 355 + NEW_MOVE /* Roost */,
                                      461 + NEW_MOVE /* Lunar Dance */, 361 + NEW_MOVE /* Healing Wish */, 273 /* Wish */ };
    if (!colo_gen4_rules()) return 0;
    move &= 0xFFFF;
    Volatile* v = vol(out);
    if (colo_mechanic(M_MOVES)) {
        /* generation 6's (Showdown's gravity and heal flags: Flying Press and Telekinesis too, and the moves that drain) */
        if (g4.gravity && (g6_any_flags(move) & G6O_GRAVITY)) return 1;
        if (v && v->heal_block && (g6_any_flags(move) & G6O_HEAL)) return 2;
    } else {
        if (g4.gravity) for (u32 i = 0; i < sizeof gravity / sizeof gravity[0]; i++) if (gravity[i] == move) return 1;
        if (v && v->heal_block) for (u32 i = 0; i < sizeof heal_block / sizeof heal_block[0]; i++) if (heal_block[i] == move) return 2;
    }
    /* generation 6's Assault Vest: no status moves */
    Battler b; read_battler(out, &b);
    if (colo_gen6_item(&b, G6_ASSAULT_VEST) && move && !(wazaGetStatus(0, move, 7, 0) & 0xFFFF) && move != MOVE_ME_FIRST_6) return 3;   /* (but Me First) */
    if (g6_belch_banned(out, move)) return 4;   /* (generation 6's Belch: not until it has eaten a Berry) */
    return 0;
}

/* fightOutPokemonCheckCanOutOkWazaBanme's answer under Generation 4's rules: which of the reasons a move can't be
 * chosen (`mask`: 1 << the game's number for each that applies) gives the message, in BattleSystem_CanUseMove's
 * order, with Gravity's (7) and Heal Block's (8) after Imprison's. Under the game's rules, the game's own answer. */
u32 colo_gen4_move_unusable(gptr out, u16 move, u32 game, u32 mask)
{
    if (!colo_gen4_rules()) return game;
    for (u32 reason = 1; reason <= 4; reason++) if (mask & 1u << reason) return reason;
    int banned = colo_gen4_move_banned(out, move);
    if (banned) return 6 + (u32)banned;
    if (mask & 1u << 5) return 5;
    if (mask & 1u << 6) return 6;
    return 0;
}
/* the move menu's message for it */
u32 colo_gen4_unusable_message(u32 check) { return MSG(check == 7 ? M_CANT_GRAVITY : check == 9 ? M_CANT_ASSAULT_VEST : check == 10 ? M6_BELCH_CANT : M_CANT_HEAL_BLOCK); }
/* before a move (_wsHitCheckJoutaiSub, after Imprison): the script that stops it, if Gravity or Heal Block does */
gptr colo_gen4_cant_use(gptr out, u32 move)
{
    if (colo_gen4_rules()) { gptr own = g6_cant_use(out, move); if (own) return own; }
    int banned = colo_gen4_move_banned(out, move);
    return banned ? s_cant_use[banned - 1] : 0;
}

/* ---- the moves that look at what the target does, or call another, or switch, or faint the user ---- */
extern void fightWazaSetUseWazaStatus(gptr waza, u32 move);
enum { MOVE_STRUGGLE_ = 165, MOVE_METRONOME = 118, MOVE_SLEEP_TALK = 214, MOVE_ASSIST = 274, MOVE_MIRROR_MOVE = 119,
       MOVE_COPYCAT = 383 + NEW_MOVE, MOVE_ME_FIRST = 382 + NEW_MOVE, MOVE_LUNAR_DANCE = 461 + NEW_MOVE };
/* the move a Pokemon is about to use this turn, as the game's turn order reads it */
static u32 selected_move(gptr out) { return fightOutPokemonGetCmpNimblenessWazaDataId(out) & 0xFFFF; }
static int has_moved(gptr out) { return MOVED_FLAG(out) != 0; }
/* X_SUCKER_PUNCH (TrySuckerPunch): the target has moved, or isn't using a damaging move */
static void cmd_sucker_punch(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 move = selected_move(defender);
    outcome(pc, has_moved(defender) || !move || !(wazaGetStatus(0, move, 7, 0) & 0xFFFF));
}
/* X_FEINT (TryFeint): the target isn't protecting itself (the game's Protect, condition 0x2B) */
enum { J_PROTECT = 0x2B };
/* (generation 5 and 6's, M_MOVES: it hits whether or not the target protects itself, and ends what protection it breaks) */
static void cmd_feint(u32 pc) { outcome(pc, !colo_mechanic(M_MOVES) && !has_joutai(fightTargetGetPtrAsNowFightType(0x12, 0), J_PROTECT)); }
/* the HP a drain gives back (subscript_drain_half_damage_dealt, _dream_eater): half what the hit took, at least 1,
 * none when it took none; a Big Root's more. Draining Kiss (EFFECT_DRAINING_KISS) gives back three quarters, rounded
 * (generation 6's Draining Kiss, as Pokemon Showdown has it) */
enum { AB_LIQUID_OOZE = 64 };
static s32 drained(gptr attacker, gptr waza)
{
    s32 dealt = (s32)wazaGetStatus(waza, 0, 0x2E, 0);
    s32 heal = dealt <= 0 ? 0 : dealt / 2 ? dealt / 2 : 1;
    if (dealt > 0 && colo_mechanic(M_MOVES)) heal = (dealt + 1) / 2;   /* (generation 5 and 6's: rounded, Showdown's Math.round) */
    u32 used = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    if (dealt > 0 && ((wazaGetStatus(0, used, 9, 0) & 0xFFFF) == EFFECT_DRAINING_KISS || g6_drains_three_quarters(used))) {   /* (and Oblivion Wing) */
        heal = (dealt * 3 + 2) / 4;
        if (!heal) heal = 1;
    }
    Battler a; read_battler(attacker, &a);
    if (heal && a.hold == G4_LEECH_BOOST) heal = heal * (100 + (s32)a.power) / 100;
    return heal;
}
/* X_DRAIN: the user's HP back (the attacker's 0x2D, negative; message 0), unless the target's Liquid Ooze turns it to
 * damage (message 1; nothing at all with Magic Guard: the alternate branch) or Heal Block stops it (the fail branch) */
static void cmd_drain(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    s32 heal = drained(attacker, waza);
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    Volatile* v = vol(attacker);
    if (d.ability == AB_LIQUID_OOZE) {
        if (a.ability == AB_MAGIC_GUARD) { pc_set(rd32(pc + 6)); return; }
        wazaSetStatus(waza, 0, 0x2D, 0, (u32)heal);
        wr8(wsa(A_RESULT), 1);
        next(pc, 10);
        return;
    }
    if (v && v->heal_block) { pc_set(rd32(pc + 2)); return; }
    wazaSetStatus(waza, 0, 0x2D, 0, (u32)-heal);
    wr8(wsa(A_RESULT), 0);
    next(pc, 10);
}
/* Ingrain at the end of the turn: under Heal Block the Pokemon can't heal; a Big Root heals it more */
gptr colo_gen4_ingrain(gptr out, gptr script)
{
    if (!colo_gen4_rules()) return script;
    build_scripts();
    Volatile* v = vol(out);
    if (v && v->heal_block) return s_cant_heal;
    Battler b; read_battler(out, &b);
    if (b.hold == G4_LEECH_BOOST) {
        gptr waza = pokemonGetStatus(out, 0, 0xD9, 0);
        wazaSetStatus(waza, 0, 0x2D, 0, (u32)((s32)wazaGetStatus(waza, 0, 0x2D, 0) * (100 + (s32)b.power) / 100));
    }
    return script;
}
/* Wish come true (the game's 0x80379052) for one under Heal Block */
gptr colo_gen4_wish(gptr out, gptr script)
{
    if (!colo_gen4_rules()) return script;
    build_scripts();
    Volatile* v = vol(out);
    return v && v->heal_block ? s_wish_blocked : script;
}
/* Present (wsCmdB7) chose to heal (0x80377AB8, or 0x80377AD9 at full HP) a target under Heal Block: Heal Block comes
 * first */
gptr colo_gen4_present(gptr target, gptr script)
{
    if (!colo_gen4_rules() || (script != S_PRESENT_HEAL && script != S_PRESENT_FULL)) return script;
    build_scripts();
    Volatile* v = vol(target);
    return v && v->heal_block ? s_present_blocked : script;
}
/* Leech Seed at the end of the turn: none for a seeded Pokemon with Magic Guard; else Platinum's (build_leech_seed) */
gptr colo_gen4_leech_seed(gptr out, gptr script)
{
    if (!colo_gen4_rules()) return script;
    build_scripts();
    Battler b; read_battler(out, &b);
    return b.ability == AB_MAGIC_GUARD ? 0 : s_leech_seed;
}
/* X_LEECH: what the seeded one lost (the attacker's 0x2D, put there from what it took), with a Big Root's more, to the
 * defender: back as HP (message 3, on), as damage through Liquid Ooze (message 4: the alternate branch), or stopped by
 * Heal Block (the fail branch) */
static void cmd_leech(u32 pc)
{
    gptr seeded = fightTargetGetPtrAsNowFightType(0x11, 0), feeder = fightTargetGetPtrAsNowFightType(0x12, 0);
    gptr waza = pokemonGetStatus(seeded, 0, 0xD9, 0);
    s32 amount = (s32)wazaGetStatus(waza, 0, 0x2D, 0);
    Battler f, s; read_battler(feeder, &f); read_battler(seeded, &s);
    if (f.hold == G4_LEECH_BOOST) amount = amount * (100 + (s32)f.power) / 100;
    if (s.ability == AB_LIQUID_OOZE) {
        wazaSetStatus(waza, 0, 0x2D, 0, (u32)amount);
        wr8(wsa(A_RESULT), 4);
        pc_set(rd32(pc + 6));
        return;
    }
    Volatile* v = vol(feeder);
    if (v && v->heal_block) { pc_set(rd32(pc + 2)); return; }
    wazaSetStatus(waza, 0, 0x2D, 0, (u32)-amount);
    wr8(wsa(A_RESULT), 3);
    next(pc, 10);
}
/* X_GUARDED: Liquid Ooze's damage, unless the one fed has Magic Guard (on, to say so) */
static void cmd_guarded(u32 pc)
{
    Battler f; read_battler(fightTargetGetPtrAsNowFightType(0x12, 0), &f);
    if (f.ability == AB_MAGIC_GUARD) wr8(wsa(A_RESULT), 4);
    branch(pc, 6, f.ability != AB_MAGIC_GUARD);
}
static int landed(void);
/* X_CHATTER: on to confuse, else past */
enum { SP_CHATOT = 441 + NEW_SPECIES };
static void cmd_chatter(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    int confuses = 0;
    if (colo_mechanic(M_MOVES)) confuses = landed() && d.hp;   /* (generation 6's: always, whoever uses it; Shield Dust and the rest as the added effect has them) */
    else if (landed() && a.species == SP_CHATOT && d.hp && !fightOutPokemonIsUseHensinBuff(attacker)) confuses = GSrand() % 100 <= 0;
    branch(pc, 6, !confuses);
}
/* the game's weather scripts for the end of the turn, Generation 4's where it goes on (build_weather) */
gptr colo_gen4_weather_script(gptr script)
{
    if (!colo_gen4_rules()) return script;
    build_scripts();
    if (script == S_SANDSTORM_HAIL) return s_weather[0];
    if (script == S_RAIN_GOES_ON) return s_weather[1];
    if (script == S_SUN_GOES_ON) return s_weather[2];
    return script;
}
/* the game's turn-end abilities (fn_8022DF08): under Generation 4's rules Rain Dish is the weather's (X_WEATHER) */
int colo_gen4_rain_dish_later(void) { return colo_gen4_rules(); }
static int speed_order(gptr* order);
extern u32 pokemonGetJoutaiMsgId(gptr pokemon);
extern void pokemonInitJoutai(gptr pokemon);
extern void fightOutPokemonResetSeqStatus(gptr pokemon, u32 value);
extern void fightOutPokemonSetHensinPokemonStatusId(gptr pokemon, u32 a, u32 b, u32 c);
enum { AB_RAIN_DISH = 44, AB_ICE_BODY = 115, AB_HYDRATION = 93, J_UNDERGROUND = 0x20, J_UNDERWATER = 0x21 };
/* Hydration cures its status: as the game's Shed Skin cures (fn_8022DF08), and its message (0x8037969F) */
static void hydration_cures(gptr out, const Battler* x)
{
    gptr attacker = fightFloorGetStatus(0, 0, 0x36, 0);
    build_scripts();
    fightFloorSetStatus(0, 0, 0x36, 0, out);
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    msgctrlSetValue(0x1C, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(x->ability))));
    msgctrlSetValue(0xD, GSmsgGetGSchar(pokemonGetJoutaiMsgId(x->pokemon)));
    pokemonInitJoutai(x->pokemon);
    end_joutai(out, 0x17);
    fightOutPokemonResetSeqStatus(out, 0);
    if (fightOutPokemonIsUseHensinBuff(out) == 1) fightOutPokemonSetHensinPokemonStatusId(out, 0x7C, 0, 0);
    run(S_SHED_SKIN);
    fightFloorSetStatus(0, 0, 0x36, 0, attacker);
}
/* X_WEATHER (BtlCmd_EndOfTurnWeatherEffect, for each Pokemon by speed): sandstorm and hail hurt, sun hurts Dry Skin and
 * Solar Power; Rain Dish, Dry Skin and Ice Body heal; Hydration cures in the rain (in generation 5's order with the
 * Pokemon's other effects of order 5, not here: colo_gen4_turn_end_battler); Magic Guard takes no hurt */
static void cmd_weather(u32 pc)
{
    u32 weather = weather_now();
    gptr order[SLOTS]; int n = speed_order(order);
    gptr attacker = fightFloorGetStatus(0, 0, 0x36, 0);
    for (int i = 0; i < n; i++) {
        gptr b = order[i]; Battler x; read_battler(b, &x);
        if (!x.hp) continue;
        int sheltered = has_joutai(b, J_UNDERGROUND) || has_joutai(b, J_UNDERWATER), hydration = 0, said = -1;
        s32 hp = 0;
        if (weather == WEATHER_SANDSTORM && !has_type(&x, TYPE_ROCK) && !has_type(&x, TYPE_STEEL) && !has_type(&x, TYPE_GROUND) &&
            x.ability != AB_SAND_VEIL && !sheltered && !g6_weather_proof(&x, weather)) { hp = divided(-(s32)x.max_hp, 16); said = 0; }
        if (weather == WEATHER_SUN && !sheltered && (x.ability == AB_DRY_SKIN || x.ability == AB_SOLAR_POWER)) {
            hp = divided(-(s32)x.max_hp, 8); said = x.ability == AB_SOLAR_POWER ? 3 : 2;
        }
        if (weather == WEATHER_HAIL && !sheltered) {
            if (x.ability == AB_ICE_BODY) { if (x.hp < x.max_hp) hp = divided((s32)x.max_hp, 16); }
            else if (!has_type(&x, TYPE_ICE) && x.ability != AB_SNOW_CLOAK && !g6_weather_proof(&x, weather)) { hp = divided(-(s32)x.max_hp, 16); said = 1; }
        }
        if (weather == WEATHER_RAIN) {
            if (x.hp < x.max_hp && x.ability == AB_RAIN_DISH) hp = divided((s32)x.max_hp, 16);
            if (x.hp < x.max_hp && x.ability == AB_DRY_SKIN) hp = divided((s32)x.max_hp, 8);
            if (x.status && x.ability == AB_HYDRATION && !colo_turn_end_by_effect()) hydration = 1;
        }
        gptr waza = pokemonGetStatus(b, 0, 0xD9, 0);
        fightFloorSetStatus(0, 0, 0x36, 0, b);
        fightFloorSetStatus(0, 0, 0x4B, 0, b);
        msgctrlSetValue(0x1C, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(x.ability))));
        if (hydration) hydration_cures(b, &x);
        else if (hp > 0) {
            wazaSetStatus(waza, 0, 0x2D, 0, (u32)-hp);
            run(s_weather_heals);
        } else if (hp < 0 && x.ability != AB_MAGIC_GUARD) {
            wazaSetStatus(waza, 0, 0x2D, 0, (u32)-hp);
            run(s_weather_hurts[said]);
        }
    }
    fightFloorSetStatus(0, 0, 0x36, 0, attacker);
    next(pc, 2);
}
/* fightCheckTokuseiWazaKyuushuu under Generation 4's rules (BattleSystem_TriggerImmunityAbility; -1 under the game's):
 * Volt Absorb and Motor Drive take any Electric move but the user's own, Water Absorb and Dry Skin a damaging Water
 * one, Flash Fire a damaging Fire one or Will-O-Wisp, while not frozen; Mold Breaker gets through. 1 with the script
 * set when one is taken (the HP back, or full already, or Speed up), 2 for Flash Fire, as the game's */
enum { AB_VOLT_ABSORB = 10, AB_WATER_ABSORB = 11, AB_MOTOR_DRIVE = 78, MOVE_WILL_O_WISP = 261, AB_LIGHTNING_ROD_ = 31, AB_STORM_DRAIN_ = 114,
       MOVE_TAUNT_ = 269 };
int colo_gen4_absorb(gptr attacker, gptr defender, u32 move)
{
    if (!colo_gen4_rules()) return -1;
    move &= 0xFFFF;
    if (!fightOutPokemonCheckFightOut(defender) || !move || move == 354 + NEW_MOVE) return 0;   /* (the game's last own row: Colosseum's 0x165, XD's 0x176) */
    build_scripts();
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    u32 type = a.ability == AB_NORMALIZE ? TYPE_NORMAL : fightOutPokemonGetWazaZokuseiDataId(attacker) & 0xFF;
    u32 power = wazaGetStatus(0, move, 7, 0) & 0xFFFF;
    int pp_used = (pokemonGetStatus(attacker, 0, 0x111, 0) & 0xFF) != 0, heal = 0, speed = 0;
    { gptr own = g6_absorb(attacker, defender, move, type, power, pp_used); if (own) { if (own != G6_SKIPPED) pc_set(own); return 1; } }   /* Sap Sipper and the rest */
    /* generation 6's Oblivious (M_ABILITIES, Showdown's onTryHit): Taunt doesn't affect its holder */
    if (colo_mechanic(M_ABILITIES) && move == MOVE_TAUNT_ && attacker != defender && ignorable(&a, &d, AB_OBLIVIOUS)) {
        if (logging()) colo_log("gen6: Oblivious blocks Taunt\n");
        pc_set(s_move_immune[pp_used]);
        return 1;
    }
    if (ignorable(&a, &d, AB_VOLT_ABSORB) && type == TYPE_ELECTRIC && attacker != defender) heal = 1;
    if (ignorable(&a, &d, AB_WATER_ABSORB) && type == TYPE_WATER && power) heal = 1;
    if (ignorable(&a, &d, AB_FLASH_FIRE) && type == TYPE_FIRE && (!has_joutai(defender, 7) || colo_mechanic(M_ABILITIES)) && (power || move == MOVE_WILL_O_WISP)) {   /* (frozen too from generation 5) */
        if (fightOutPokemonIsPokemonJoutaiDataId(defender, 0x3A) != 1) { start_joutai(defender, 0x3A, 0); wr8(wsa(A_RESULT), 0); }
        else wr8(wsa(A_RESULT), 1);
        pc_set(pp_used ? S_FLASH_FIRE_PP : S_FLASH_FIRE);
        return 2;
    }
    if (ignorable(&a, &d, AB_MOTOR_DRIVE) && type == TYPE_ELECTRIC && attacker != defender) speed = 1;
    if (ignorable(&a, &d, AB_DRY_SKIN) && type == TYPE_WATER && power) heal = 1;
    /* generation 5 and 6's Lightning Rod and Storm Drain (M_ABILITIES, Showdown's onTryHit): their type's moves, but the
     * user's own, are taken and raise Sp. Atk one */
    if (colo_mechanic(M_ABILITIES) && attacker != defender &&
        ((ignorable(&a, &d, AB_LIGHTNING_ROD_) && type == TYPE_ELECTRIC) || (ignorable(&a, &d, AB_STORM_DRAIN_) && type == TYPE_WATER))) speed = 2;
    if (speed) {
        u32 field = speed == 2 ? 0xE8 : 0xEA, stage = pokemonGetStatus(defender, 0, field, 0) & 0xFF;
        if (stage >= 12) { pc_set(pp_used ? S_ABSORB_USELESS_PP : S_ABSORB_USELESS); return 1; }   /* made it useless */
        pokemonSetStatus(defender, 0, field, 0, stage + 1);
        wr8(wsa(A_STAT_CHANGE), speed == 2 ? 0x14 : 0x13);
        pc_set(s_motor_drive[pp_used + (speed == 2 ? 2 : 0)]);
        return 1;
    }
    if (!heal) return 0;
    if (d.hp >= d.max_hp) { pc_set(pp_used ? S_ABSORB_USELESS_PP : S_ABSORB_USELESS); return 1; }
    wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, (u32)-divided((s32)d.max_hp, 4));
    pc_set(pp_used ? S_ABSORB_HEAL_PP : S_ABSORB_HEAL);
    return 1;
}
/* fightSeqSelectTarget's redirection under Generation 4's rules (BattleSystem_CheckRedirectionAbilities; 0 under the
 * game's): Follow Me first; then an Electric move goes to the first Pokemon by speed with Lightning Rod, a Water move
 * to one with Storm Drain (neither its user), unless the user has Normalize or Mold Breaker. The one that takes it is
 * told so, as the game does (its 0x114: "took the attack!"). The target, which is never 0 here */
enum { AB_LIGHTNING_ROD = 31, AB_STORM_DRAIN = 114 };
/* CalcMoveType: the type a move is used as when that isn't its row's (Hidden Power by its user's IVs, Weather Ball by
 * the weather, Natural Gift by the Berry, Judgment by the plate); Normal there means the row's */
enum { MOVE_HIDDEN_POWER = 237, MOVE_WEATHER_BALL = 311, MOVE_NATURAL_GIFT = 363 + NEW_MOVE };
static u32 used_type(gptr attacker, u32 move)
{
    extern void pokemonGetMezamerupower(gptr pokemon, gptr power, gptr type);
    extern gptr colo_low_alloc(u32 size);
    u32 row = wazaGetStatus(0, move, 3, 0) & 0xFF, type = TYPE_NORMAL;
    switch (move) {
    case MOVE_HIDDEN_POWER: {
        static gptr out;   /* the game's own working out, into the game's memory */
        if (!out) out = colo_low_alloc(4);
        wr16(out, 0);
        pokemonGetMezamerupower(fightOutPokemonGetPokemonPtr(attacker), 0, out);
        type = rd16(out);
        break;
    }
    case MOVE_WEATHER_BALL: {
        u32 weather = weather_now();
        type = weather == WEATHER_RAIN ? TYPE_WATER : weather == WEATHER_SANDSTORM ? TYPE_ROCK : weather == WEATHER_SUN ? TYPE_FIRE :
               weather == WEATHER_HAIL ? TYPE_ICE : TYPE_NORMAL;
        break;
    }
    case MOVE_NATURAL_GIFT: {
        const G4Item* it = colo_gen4_item_suppressed(attacker) ? 0 : g4_item(fightOutPokemonGetSoubiItemDataId(attacker) & 0xFFFF);
        if (it && it->gift_power) type = it->gift_type;
        break;
    }
    case MOVE_JUDGMENT: type = judgment_type(attacker, TYPE_NORMAL); break;
    }
    return type == TYPE_NORMAL ? row : type;
}
u32 colo_gen4_redirect(gptr attacker, u32 move, gptr follow, gptr target)
{
    if (!colo_gen4_rules()) return 0;
    if (follow && !g6_rage_powder_skips(follow, attacker)) return follow;
    { gptr zf = colo_gen4_rules() ? g6z_follow(attacker, target) : 0; if (zf) return zf; }   /* (a Z-Power's center of attention) */
    Battler a; read_battler(attacker, &a);
    if (a.ability == AB_NORMALIZE || breaks_mold(a.ability)) return target;
    u32 id = move & 0xFFFF;
    /* Platinum doesn't redirect Hidden Power (checked as Normal); Gen 5/6 (M_ABILITIES) redirects Hidden Power and
     * applies Gen 5-6 move-type overrides (Electrify, Ion Deluge, Techno Blast drives, Pledge combos). */
    u32 type = (!colo_mechanic(M_ABILITIES) && id == MOVE_HIDDEN_POWER) ? TYPE_NORMAL : used_type(attacker, id);
    type = g6_type_used(attacker, id, type);
    u32 ability = type == TYPE_ELECTRIC ? AB_LIGHTNING_ROD : type == TYPE_WATER ? AB_STORM_DRAIN : 0;
    if (!ability) return target;
    gptr order[SLOTS]; int n = speed_order(order);
    for (int i = 0; i < n; i++) {
        Battler x; read_battler(order[i], &x);
        if (x.ability != ability || !x.hp || order[i] == attacker) continue;
        if (order[i] != target) { pokemonSetStatus(order[i], 0, 0x114, 0, 1); target = order[i]; }
        break;
    }
    return target;
}
/* the game's end-of-turn hurts for a Pokemon (the attacker), under Generation 4's rules: none with Magic Guard
 * (poison, burn, Nightmare, Curse, a binding move); Poison Heal heals an eighth instead of poison's hurt
 * (subscript_poison_damage); Heatproof halves a burn's (subscript_burn_damage). 0: nothing to run */
enum { AB_POISON_HEAL = 90 };
gptr colo_gen4_turn_hurt(gptr out, gptr script)
{
    if (!colo_gen4_rules()) return script;
    build_scripts();
    Battler b; read_battler(out, &b);
    gptr waza = pokemonGetStatus(out, 0, 0xD9, 0);
    int poison = script == S_POISON_HURTS, burn = script == S_BURN_HURTS;
    if (b.ability == AB_MAGIC_GUARD && (poison || burn || script == S_NIGHTMARE_HURTS || script == S_CURSE_HURTS || script == S_BIND_HURTS)) return 0;
    if (poison && b.ability == AB_POISON_HEAL) {
        if (b.hp >= b.max_hp) return 0;
        wazaSetStatus(waza, 0, 0x2D, 0, (u32)-divided((s32)b.max_hp, 8));
        msgctrlSetValue(0x1C, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(b.ability))));
        return s_weather_heals;
    }
    /* generation 7's burn (M_BURN): a sixteenth (Heatproof's half of it) */
    if (burn && colo_mechanic(M_BURN)) wazaSetStatus(waza, 0, 0x2D, 0, (u32)divided(divided((s32)b.max_hp, 16), b.ability == AB_HEATPROOF ? 2 : 1));
    else if (burn && b.ability == AB_HEATPROOF) wazaSetStatus(waza, 0, 0x2D, 0, (u32)divided(divided((s32)b.max_hp, 8), 2));
    /* generation 6's binding moves (M_MOVES) hurt an eighth, not a sixteenth */
    if (script == S_BIND_HURTS && colo_mechanic(M_MOVES)) wazaSetStatus(waza, 0, 0x2D, 0, (u32)divided((s32)b.max_hp, g6_band_bound(out) ? 6 : 8));
    return script;
}
/* a critical hit has been said (wsCmd0D): Anger Point, if the defender has it and some HP, maxes its Attack (a hit on
 * its substitute too, as Platinum's subscript_critical_hit looks only at those) */
enum { AB_ANGER_POINT = 83, AB_STEADFAST = 80 };
void colo_gen4_critical_hit(void)
{
    if (!colo_gen4_rules()) return;
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Battler d; read_battler(defender, &d);
    if (d.ability != AB_ANGER_POINT || !d.hp || (pokemonGetStatus(defender, 0, 0xE6, 0) & 0xFF) >= 12) return;
    build_scripts();
    pokemonSetStatus(defender, 0, 0xE6, 0, 12);
    wr8(wsa(A_STAT_CHANGE), 0x61);   /* the animation's: Attack up (by six) */
    run(s_anger_point);
}
/* a Pokemon flinched (_wsHitCheckJoutaiSub): Steadfast raises its Speed, up to the most */
gptr colo_gen4_flinched(gptr out, gptr script)
{
    if (!colo_gen4_rules()) return script;
    Battler b; read_battler(out, &b);
    u32 stage = pokemonGetStatus(out, 0, 0xEA, 0) & 0xFF;
    if (b.ability != AB_STEADFAST || stage >= 12) return script;
    build_scripts();
    pokemonSetStatus(out, 0, 0xEA, 0, stage + 1);
    wr8(wsa(A_STAT_CHANGE), 0x13);
    return s_steadfast;
}
/* a move that hits two to five times (wsCmd8D, BtlCmd_SetMultiHit): Skill Link's hits it five */
enum { AB_SKILL_LINK = 92 };
int colo_gen4_skill_link(gptr out) { if (!colo_gen4_rules()) return 0; Battler b; read_battler(out, &b); return b.ability == AB_SKILL_LINK; }
/* the target's ability as fightSeqSetTsuikaKouka checks it for an added effect, under Generation 4's rules: none when a
 * foe with Mold Breaker caused it (every immunity it checks is ignorable, but Soundproof's in an uproar); in the sun,
 * Leaf Guard blocks a major status as the ability that blocks that one does (Insomnia, Immunity, Water Veil, Magma
 * Armor, Limber), the message naming Leaf Guard */
enum { AB_LEAF_GUARD_ = 102, AB_SOUNDPROOF = 43, AB_INSOMNIA_ = 15, AB_IMMUNITY_ = 17, AB_MAGMA_ARMOR = 40 };
u32 colo_gen4_effect_ability(gptr target, gptr user, u32 effect, u32 self)
{
    u32 ability = fightOutPokemonGetTokuseiDataId(target) & 0xFFFF;
    if (!colo_gen4_rules()) return ability;
    if (!self && target != user && ability != AB_SOUNDPROOF) {
        Battler u; read_battler(user, &u);
        if (breaks_mold(u.ability)) return 0;
    }
    { u32 own = g6_status_ability(target, effect, ability); if (own != ability) return own; }
    if (ability == AB_LEAF_GUARD_ && weather_now() == WEATHER_SUN) {
        switch (effect & 0x3F) {
        case 1: return AB_INSOMNIA_;
        case 2: case 6: return AB_IMMUNITY_;
        case 3: return AB_WATER_VEIL;
        case 4: return AB_MAGMA_ARMOR;
        case 5: return AB_LIMBER;
        }
    }
    return ability;
}
/* a script's jump_if_ability (wsCmd1E) under Generation 4's rules: the defender's ability doesn't count against an
 * attacker with Mold Breaker (CheckIgnorableAbility), but for Liquid Ooze, which Platinum's drains check as it is */
enum { EFFECT_YAWN = 187 };
u32 colo_gen4_script_ability(gptr out, u32 battler, u32 ability)
{
    if (!colo_gen4_rules()) return ability;
    u32 asked = rd8(pc_get() + 2);   /* the ability the script asks about */
    /* the game's recoil script lets a user with Rock Head off: Magic Guard too (subscript_recoil_1_4 and the like) */
    if (battler == B_ATTACKER && asked == AB_ROCK_HEAD && ability == AB_MAGIC_GUARD) return AB_ROCK_HEAD;
    if (battler != B_DEFENDER || ability == AB_LIQUID_OOZE) return ability;
    /* Yawn's script lets one with Insomnia off: Leaf Guard too, in the sun (subscript_yawn) */
    if (asked == AB_INSOMNIA_ && ability == AB_LEAF_GUARD_ && weather_now() == WEATHER_SUN) {
        gptr user = fightTargetGetPtrAsNowFightType(0x11, 0);
        Battler u; read_battler(user, &u);
        if ((wazaGetStatus(0, fightOutPokemonGetUseWazaDataId(user) & 0xFFFF, 9, 0) & 0xFFFF) == EFFECT_YAWN && !breaks_mold(u.ability))
            return AB_INSOMNIA_;
    }
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    if (attacker == out) return ability;
    Battler a; read_battler(attacker, &a);
    return breaks_mold(a.ability) ? 0 : ability;
}
/* fightCheckOneHitKO under Generation 4's rules (BtlCmd_TryOHKOMove; -1 under the game's): 2 when Sturdy stops it
 * (Mold Breaker gets through), else 1 to hit: always, by Lock-On or No Guard, when the user's level isn't the lower;
 * else when rand % 100 < its accuracy and the levels' difference, and the user's level isn't the lower; 0 to miss */
enum { AB_STURDY = 5 };
int colo_gen4_ohko(gptr attacker, gptr defender, u32 move, u32 locked_on)
{
    if (!colo_gen4_rules()) return -1;
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    if (ignorable(&a, &d, AB_STURDY)) return 2;
    s32 la = (s32)(figthOutPokemonGetLevel(attacker) & 0xFF), ld = (s32)(figthOutPokemonGetLevel(defender) & 0xFF);
    if ((locked_on || a.ability == AB_NO_GUARD || d.ability == AB_NO_GUARD) && la >= ld) return 1;
    s32 hit = (s32)(wazaGetStatus(0, move & 0xFFFF, 6, 0) & 0xFF) + (la - ld);
    return (s32)(GSrand() % 100) < hit && la >= ld;
}
/* the attacker has Mold Breaker (Generation 4's rules), for the game's checks of the field's abilities (Damp) */
int colo_gen4_mold_breaker(gptr attacker) { if (!colo_gen4_rules()) return 0; Battler a; read_battler(attacker, &a); return breaks_mold(a.ability); }
/* _wsTokuseiAfterDamage under Generation 4's rules (BattleSystem_TriggerAbilityOnHit; -1 under the game's, and for
 * Color Change, the game's own): after a contact hit that did damage, the defender's Static, Poison Point and Flame
 * Body, 3 in 10; Effect Spore 3 in 10, then poison, paralysis or sleep alike; Cute Charm 3 in 10; Rough Skin an eighth
 * of the attacker's HP (not with Magic Guard); Aftermath, when the hit made it faint, a quarter, unless Magic Guard or
 * Damp anywhere. 1 when one did, as the game's */
enum { AB_STATIC = 9, AB_COLOR_CHANGE = 16, AB_ROUGH_SKIN = 24, AB_EFFECT_SPORE = 27, AB_POISON_POINT = 38,
       AB_FLAME_BODY = 49, AB_CUTE_CHARM = 56, AB_DAMP = 6, AB_AFTERMATH = 106, AB_OBLIVIOUS_ = 12 };
extern u8 fightOutPokemonGetSex(gptr pokemon);
static int gen4_after_damage(gptr attacker, gptr defender);
int colo_gen4_after_damage(gptr attacker, gptr defender)
{
    if (!colo_gen4_rules()) return -1;
    int r = gen4_after_damage(attacker, defender);
    /* then generations 5 and 6's abilities (host/gen6_abilities.inc) */
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    int hit = fightWazaIsHit(pokemonGetStatus(attacker, 0, 0xD9, 0)) == 1, contact = (wazaGetStatus(0, move, 0xD, 0) & 0xFF) != 0 && !g7a_no_contact(attacker);
    int own = g6_after_damage(attacker, defender, hit, contact);
    return r == -1 ? -1 : r || own;
}
static int gen4_after_damage(gptr attacker, gptr defender)
{
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    if (d.ability == AB_COLOR_CHANGE) return -1;
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    int hit = fightWazaIsHit(waza) == 1, contact = (wazaGetStatus(0, move, 0xD, 0) & 0xFF) != 0 && !g7a_no_contact(attacker);
    int took = (pokemonGetStatus(defender, 0, 0x11C, 0) & 0xFFFF) || (pokemonGetStatus(defender, 0, 0x11E, 0) & 0xFFFF);
    int attacker_up = fightOutPokemonCheckFightOut(attacker) == 1 && a.hp;
    if (!hit || !contact || !attacker_up || substitute(defender) || (pokemonGetStatus(attacker, 0, 0x107, 0) & 0xFF)) return 0;
    if (d.ability == AB_AFTERMATH) {
        if (d.hp || a.ability == AB_MAGIC_GUARD) return 0;
        gptr order[SLOTS]; int n = speed_order(order);
        for (int i = 0; i < n; i++) { Battler x; read_battler(order[i], &x); if (x.hp && x.ability == AB_DAMP) return 0; }
        wazaSetStatus(waza, 0, 0x2D, 0, (u32)-divided(-(s32)a.max_hp, 4));
        run(S_ROUGH_SKIN);
        return 1;
    }
    if (!took) return 0;
    u32 effect = 0;
    switch (d.ability) {
    case AB_STATIC: if (!a.status && GSrand() % 10 < 3) effect = 5; break;
    case AB_POISON_POINT: if (!a.status && GSrand() % 10 < 3) effect = 2; break;
    case AB_FLAME_BODY: if (!a.status && GSrand() % 10 < 3) effect = 3; break;
    case AB_EFFECT_SPORE:
        /* generation 5 and 6's (M_ABILITIES, Showdown's): not on a Grass type; of 100, under 11 sleep, under 21
         * paralysis, under 30 poison */
        if (colo_mechanic(M_ABILITIES)) {
            if (a.status || g6_powder_immune(attacker)) break;   /* (a Grass type, Overcoat, Safety Goggles) */
            u32 r = GSrand() % 100;
            effect = r < 11 ? 1 : r < 21 ? 5 : r < 30 ? 2 : 0;
            break;
        }
        if (!a.status && GSrand() % 10 < 3) { static const u8 spore[3] = { 2, 5, 1 }; effect = spore[GSrand() % 3]; }
        break;
    case AB_ROUGH_SKIN:
        if (a.ability == AB_MAGIC_GUARD) return 0;
        wazaSetStatus(waza, 0, 0x2D, 0, (u32)-divided(-(s32)a.max_hp, 8));
        run(S_ROUGH_SKIN);
        return 1;
    case AB_CUTE_CHARM: {
        u8 sa = fightOutPokemonGetSex(attacker), sd = fightOutPokemonGetSex(defender);
        if (d.hp && GSrand() % 10 < 3 && a.ability != AB_OBLIVIOUS_ && sa != sd && sa != 2 && sd != 2 && !has_joutai(attacker, 0xA) &&
            !(colo_mechanic(M_ABILITIES) && g6_side_has(attacker, AB6_AROMA_VEIL))) {   /* (generation 6's Aroma Veil keeps it off) */
            start_joutai(attacker, 0xA, fightTargetGetTragetPtrToRelativeHostSideFightTargetId(defender, fightFloorGetStatus(0, 0, 0x14, 0)));
            run(S_CUTE_CHARM);
            return 1;
        }
        return 0;
    }
    default: return 0;
    }
    if (!effect) return 0;
    wr8(wsa(EFFECT_BYTE), effect | 0x40);
    wr32(wsa(A_FLAGS), rd32(wsa(A_FLAGS)) | 0x2000);
    run(S_CONTACT_STATUS);
    return 1;
}
enum { J_SLEEP_ = 8 };
/* a condition the game has just put on a Pokemon (fightOutPokemonWritePokemonJoutaiDataId), under Generation 4's rules:
 * Disable (0x29), Encore (0x2A) and Taunt (0x30) last Platinum's turns. The game counts a condition up from 0 at each
 * turn's end and ends it at its limit; Platinum counts Disable's 3 to 6 and Encore's 3 to 7 down and ends them the turn
 * after they reach 0 (4 to 7, 4 to 8), Taunt's 3 to 5 and Uproar's (0xB) 3 to 6 the turn they do */
void colo_gen4_joutai_written(gptr out, u32 joutai)
{
    /* generation 5 and 6's sleep (M_SLEEP): its count 2 to 4 (Showdown's random(2, 5)), one off each turn it tries to
     * move, waking at 0 to move that turn (1 to 3 turns asleep), where generation 4's is 2 to 5 */
    if (joutai == J_SLEEP_ && colo_gen4_rules() && colo_mechanic(M_SLEEP)) {
        u32 turns = GSrand() % 3 + 2;
        if (getenv("COLO_SLEEP_TEST")) turns = (u32)atoi(getenv("COLO_SLEEP_TEST"));
        set_joutai_turns(out, J_SLEEP_, turns);
        if (logging()) colo_log("gen6: sleep for %u\n", turns);
        return;
    }
    if (joutai != 0x29 && joutai != 0x2A && joutai != 0x30 && joutai != 0xB) return;
    if (!colo_gen4_rules()) return;
    u32 turns = joutai == 0x29 ? GSrand() % 4 + 4 : joutai == 0x2A ? GSrand() % 5 + 4 : joutai == 0xB ? GSrand() % 4 + 3 : GSrand() % 3 + 3;
    /* generation 6's (M_MOVES), Showdown's: Disable 5 turns' ends, 4 when its target is still to move this turn;
     * Encore 3, and Taunt 3, each one more when the target has already moved (Taunt: and it's been out a turn before);
     * Uproar's 3 */
    if (colo_mechanic(M_MOVES)) {
        int moved = MOVED_FLAG(out) != 0;
        turns = joutai == 0x29 ? (moved ? 5 : 4) : joutai == 0xB ? 3 : 3 + moved;
        if (logging()) colo_log("gen6: condition 0x%X for %u turns\n", joutai, turns);
    }
    set_joutai_turns(out, joutai, turns);
}
/* a held item's hold effect (its row's) for the game's own code where that does what Platinum's does: Razor Fang
 * flinches as King's Rock (HOLD_EFFECT_SOMETIMES_FLINCH, _wsSoubiItemAfterDamage), by the moves' Platinum King's Rock
 * flag (the launcher writes it into every move's row under Generation 4's rules) */
u32 colo_gen4_game_hold(u32 hold)
{
    if (!colo_gen4_rules()) return hold;
    if (hold == 62) return 0;   /* Shell Bell: the port's, once the move is over (colo_gen4_move_ends) */
    return hold == 100 + G4_SOMETIMES_FLINCH ? 30 : hold;
}
/* a binding move has bound the target (fightSeqSetTsuikaKouka's MOVE_EFFECT_WRAP): under Generation 4's rules, the
 * user's Grip Claw (HOLD_EFFECT_EXTEND_TRAPPING) makes it last its longest (subscript_bind_start: 6, so five turns of
 * damage), where it would be 2 to 5 turns of damage at random (the game's condition 0xE has those turns too) */
static void g6_bound_by(gptr target, const Battler* binder);
void colo_gen4_bound(gptr target)
{
    if (!colo_gen4_rules()) return;
    Battler a; read_battler(fightTargetGetPtrAsNowFightType(0x11, 0), &a);
    g6_bound_by(target, &a);
    /* generation 6's (M_MOVES): Showdown's random(5, 7) turns' ends, the last without damage (4 or 5 of damage), 7 with
     * Grip Claw (its 8) */
    if (colo_mechanic(M_MOVES)) {
        u32 turns = a.hold == G4_EXTEND_TRAPPING ? 7 : GSrand() % 2 + 4;
        set_joutai_turns(target, 0xE, turns);
        if (logging()) colo_log("gen6: bound for %u turns\n", turns);
        return;
    }
    if (a.hold == G4_EXTEND_TRAPPING) set_joutai_turns(target, 0xE, 5);
}
/* Rapid Spin (wsCmdBE, after the game's own binding, Leech Seed and Spikes; BtlCmd_RapidSpin): Toxic Spikes and
 * Stealth Rock go from the user's side too, each said */
void colo_gen4_rapid_spin(gptr attacker)
{
    if (!colo_gen4_rules()) return;
    int side = side_of_out(attacker);
    if (side < 0) return;
    build_scripts();
    if (g4.toxic_spikes[side]) { g4.toxic_spikes[side] = 0; name_move(0xD, MOVE_TOXIC_SPIKES); run(s_say[M_BLEW_AWAY]); }
    if (g4.stealth_rock[side]) { g4.stealth_rock[side] = 0; name_move(0xD, MOVE_STEALTH_ROCK); run(s_say[M_BLEW_AWAY]); }
    if (g6_clear_web(side)) { name_move(0xD, g6_sticky_web_move()); run(s_say[M_BLEW_AWAY]); }   /* (generation 6's Sticky Web) */
}
/* Psych Up (WS_JIKOANJI; BtlCmd_CopyStatStages): the target's Focus Energy is the user's too */
void colo_gen4_psych_up(gptr attacker, gptr defender)
{
    if (!colo_gen4_rules() || !attacker || !defender) return;
    if (has_joutai(defender, J_FOCUS_ENERGY) && !has_joutai(attacker, J_FOCUS_ENERGY)) start_joutai(attacker, J_FOCUS_ENERGY, 0);
}
/* Low Kick's and Grass Knot's power (wsCmdDD) under Generation 4's rules (BtlCmd_CalcWeightBasedPower): by the
 * target's weight in hectograms as Platinum has it (gen4_weights.h; the game's species rows hold the US Pokedex's
 * pounds, which its own command compares with these same steps), the first step it doesn't exceed. -1 under the
 * game's rules, or for a Pokemon Platinum hasn't (a pack's own) */
#include "gen4_weights.h"
s32 colo_gen4_weight_power(gptr defender)
{
    static const u16 steps[][2] = { { 100, 20 }, { 250, 40 }, { 500, 60 }, { 1000, 80 }, { 2000, 100 } };
    if (!colo_gen4_rules() || !defender) return -1;
    if (colo_mechanic(M_MOVES)) {
        /* generation 5 on (Showdown's lowkick): the weight as the battle has it (Autotomize, Float Stone, Heavy Metal and
         * Light Metal: g6_weight, every Pokemon's), the first step it reaches */
        Battler d; read_battler(defender, &d);
        u32 w = g6_weight(&d, fightTargetGetPtrAsNowFightType(0x11, 0));
        return w >= 2000 ? 120 : w >= 1000 ? 100 : w >= 500 ? 80 : w >= 250 ? 60 : w >= 100 ? 40 : 20;
    }
    u32 species = figthOutPokemonGetPokemonDataId(defender) & 0xFFFF;
    u32 national = pokemonGetStatus(0, species, 0x65, 0) & 0xFFFF;   /* its row's National Pokedex number */
    if (!national || national >= sizeof g4_weights / sizeof g4_weights[0]) return -1;
    u32 weight = g4_weights[national];
    if (logging()) colo_log("gen4: weight of #%u (National %u): %u hg\n", species, national, weight);
    for (u32 i = 0; i < sizeof steps / sizeof steps[0]; i++) if (steps[i][0] >= weight) return steps[i][1];
    return 120;
}
/* it has Magic Guard, under Generation 4's rules: never fully paralyzed (BattleControllerPlayer_CheckStatusDisruption) */
int colo_gen4_magic_guard(gptr out)
{
    /* (from generation 5 it doesn't: Showdown's gen4 mod has it, the later ones not) */
    return colo_gen4_rules() && out && fightOutPokemonGetTokuseiDataId(out) == AB_MAGIC_GUARD && !colo_mechanic(M_ABILITIES);
}
/* the damage a confused Pokemon does itself (the game's, which has no roll), under Generation 4's rules:
 * BattleSystem_CalcDamageVariance on it, 85 to 100 in 100 */
s32 colo_gen4_self_hit(s32 damage)
{
    if (!colo_gen4_rules() || damage <= 0) return damage;
    damage = damage * (s32)(100 - GSrand() % 16) / 100;
    return damage ? damage : 1;
}
/* the ability that keeps a drowsy Pokemon awake when Yawn's sleep is due (the game asks for Insomnia and Vital
 * Spirit): Leaf Guard too, in the sun (subscript_fall_asleep) */
u32 colo_gen4_yawn_ability(gptr out, u32 ability)
{
    (void)out;
    return colo_gen4_rules() && (ability & 0xFFFF) == AB_LEAF_GUARD_ && weather_now() == WEATHER_SUN ? AB_INSOMNIA_ : ability;
}
/* A move's range as consume_pp counts Pressure for it (BattleControllerPlayer_DecrementPP): the game's rows have a
 * move of the whole field (RANGE_FIELD: the weather moves, Haze, Perish Song, Mud Sport, Water Sport, Gravity, Trick
 * Room) as its user's, which costs no more; in Platinum each other Pokemon with Pressure makes it cost one more, as
 * for a move that hits everyone around (the game's 6). Imprison's counts the foes' (the game's 4) */
u32 colo_gen4_pp_range(u32 move, u32 range)
{
    static const u16 field[] = { 114, 195, 201, 240, 241, 258, 300, 346, 356 + NEW_MOVE, 433 + NEW_MOVE };
    if (!colo_gen4_rules()) return range;
    move &= 0xFFFF;
    if (move == 286) return 4;
    for (u32 i = 0; i < sizeof field / sizeof field[0]; i++) if (field[i] == move) return 6;
    return range;
}
/* fightFloorCheckFightActionFightOutPokemonIrekaeSelect (may it switch out) under Generation 4's rules (Platinum's
 * Battler_IsTrapped; -1 under the game's): a Shed Shell frees it from all; Mean Look and the like, a binding move or
 * Ingrain hold it (1); a foe's Shadow Tag (not against its own), a foe's Magnet Pull against a Steel type, a foe's
 * Arena Trap against one on the ground (Gravity and an Iron Ball ground it, Magnet Rise lifts it) do (2, the foe
 * saying so: `by`, a guest address or 0, gets the foe as a big-endian word, as the game's own code stores it; the
 * party screen names the foe's ability from it) */
enum { AB_SHADOW_TAG = 23, AB_MAGNET_PULL = 42, AB_ARENA_TRAP = 71 };
int colo_gen4_trapped(gptr out, gptr by)
{
    if (!colo_gen4_rules()) return -1;
    Battler b; read_battler(out, &b);
    if (b.hold == G4_SWITCH) return 0;
    /* generation 6's Ghost types are never trapped (M_GHOST_TRAPPING: Showdown's 'trapped' immunity) */
    if (colo_mechanic(M_GHOST_TRAPPING) && has_type(&b, TYPE_GHOST)) return 0;
    if (g6_trapped(out)) return 1;   /* Fairy Lock, Thousand Waves */
    if (has_joutai(out, 0x16) || has_joutai(out, 0xE) || has_joutai(out, J_INGRAIN)) return 1;
    gptr e[2]; int n = enemies_of(out, e);
    Volatile* v = vol(out);
    int grounded = g4.gravity || b.hold == G4_SPEED_DOWN_GROUNDED ||
                   (b.ability != AB_LEVITATE_ && !(v && v->magnet_rise) && !has_type(&b, TYPE_FLYING));
    if (colo_mechanic(M_ITEMS) || colo_mechanic(M_MOVES)) grounded = !g6_airborne(out, &b);   /* (an Air Balloon, Telekinesis) */
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i < n && i < 2; i++) {
            if (i == 1 && e[1] == e[0]) break;
            Battler f; read_battler(e[i], &f);
            if (!f.hp) continue;
            int traps = pass == 0 ? f.ability == AB_SHADOW_TAG && b.ability != AB_SHADOW_TAG
                      : pass == 1 ? f.ability == AB_ARENA_TRAP && grounded
                      : f.ability == AB_MAGNET_PULL && has_type(&b, TYPE_STEEL);
            if (traps) { if (by) wr32(by, e[i]); return 2; }
        }
    return 0;
}
/* the move done (finish_move_effects, after the game's held items; BattleControllerPlayer_TriggerAfterMoveHitEffects):
 * a Life Orb costs a tenth of the user's HP once a damaging move of its has hit, unless Magic Guard. Once for the move:
 * U-turn's comes before its switch (life_orb_paid) */
/* a status move (Platinum's CLASS_STATUS: exactly the moves of no power; the game's category table has none for them) */
static int status_move(u32 move) { return (wazaGetStatus(0, move & 0xFFFF, 7, 0) & 0xFFFF) == 0; }
static void life_orb(gptr attacker)
{
    Volatile* v = vol(attacker);
    Battler a; read_battler(attacker, &a);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    if (!v || v->life_orb_paid || a.hold != G4_HP_DRAIN_ON_ATK || a.ability == AB_MAGIC_GUARD || !a.hp || !(landed() || g4.landed) ||
        status_move(move)) return;
    if (a.ability == AB6_SHEER_FORCE && (g6_any_flags(move) & G6O_SECONDARY)) return;   /* (Sheer Force's moves: no recoil) */
    v->life_orb_paid = 1;
    build_scripts();
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    gptr saved36 = fightFloorGetStatus(0, 0, 0x36, 0);
    wazaSetStatus(waza, 0, 0x2D, 0, (u32)-divided(-(s32)a.max_hp, 10));
    run(s_life_orb);
    fightFloorSetStatus(0, 0, 0x36, 0, saved36);
}
static void sash_gone(void);
void colo_gen4_after_move_items(gptr attacker)
{
    if (!colo_gen4_rules() || !attacker) return;
    if (landed()) g4.landed = 1;
    sash_gone();
}
/* The move is over (end_move; BattleControllerPlayer_TriggerAfterMoveHitEffects, once every hit and target is done):
 * its user's Shell Bell gives back an eighth of the HP the move took from others, then its Life Orb costs it a tenth
 * of its own; neither for a user that has gone (U-turn's are seen to before it goes: X_PIVOT) or fainted */
void colo_gen4_move_ends(void)
{
    if (!colo_gen4_rules() || !g4.mover || g4.ended) return;
    g4.ended = 1;
    gptr attacker = g4.mover;
    int mind_blown = g7_mind_blown_taken(attacker);   /* (its cost: after Life Orb's, as Showdown's onAfterMove) */
    g6_move_ends(attacker);
    g6a_alchemy();   /* (Power of Alchemy: a partner that fainted to the move, or as it moved) */
    g6m_parental_bond(attacker);   /* (Parental Bond's second hit) */
    g6z_move_ends(attacker);   /* (a Z-Move's move row back; Genesis Supernova's terrain) */
    g6m_extreme_check();   /* (an extreme weather whose holder fainted or lost its ability ends) */
    if (g4.pivoted || fightTargetGetPtrAsNowFightType(0x11, 0) != attacker || fightOutPokemonCheckFightOut(attacker) != 1) return;
    Battler a; read_battler(attacker, &a);
    if (!a.hp) return;
    build_scripts();
    if (a.hold == G4_HP_RESTORE_ON_DMG && g4.landed && g4.dealt && a.hp < a.max_hp && !(colo_mechanic(M_ITEMS) && g6_sheer_forced(attacker))) {
        static const u8 kept[] = { 0x36, 0x49, 0x4B, 0x56 };
        gptr saved[sizeof kept];
        for (u32 i = 0; i < sizeof kept; i++) saved[i] = fightFloorGetStatus(0, 0, kept[i], 0);
        fightFloorSetStatus(0, 0, 0x56, 0, fightOutPokemonGetSoubiItemDataId(attacker) & 0xFFFF);
        fightFloorSetStatus(0, 0, 0x49, 0, attacker);
        fightFloorSetStatus(0, 0, 0x4B, 0, attacker);
        wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, (u32)-divided((s32)g4.dealt, a.power ? (s32)a.power : 8));
        run(S_SHELL_BELL);   /* the game's Shell Bell */
        for (u32 i = 0; i < sizeof kept; i++) fightFloorSetStatus(0, 0, kept[i], 0, saved[i]);
    }
    life_orb(attacker);
    if (mind_blown) g7_mind_blown_recoil(attacker);
}
/* fightApplyDamageVariance under Generation 4's rules: a Focus Sash keeps its holder at 1 HP from full (as the game's
 * Focus Band does, its "hung on" message naming it), and is used up then */
extern void fightOutPokemonDoItemSoubi(gptr pokemon, u32 item, u32 a, u32 b);
int colo_gen4_focus_sash(gptr defender)
{
    if (!colo_gen4_rules()) return 0;
    Battler d; read_battler(defender, &d);
    return d.hold == G4_ENDURE && d.hp && d.hp == d.max_hp;
}
void colo_gen4_focus_sash_used(gptr defender)
{
    if (!colo_gen4_rules()) return;
    Battler d; read_battler(defender, &d);
    Volatile* v = vol(defender);
    if (d.hold == G4_ENDURE && v) v->sash_spent = 1;   /* gone once the move is done: its message names it first */
}
/* a held item used up (Platinum's RemoveItem): gone, and from a transformed Pokemon's copy too; updateFlag = 1 notifies
 * Symbiosis and Pickup */
static void item_gone(gptr out)
{
    fightOutPokemonDoItemSoubi(out, 0, 0, 1);
    if (fightOutPokemonIsUseHensinBuff(out) == 1) fightOutPokemonSetHensinPokemonStatusId(out, 0x82, 0, 0);
}
/* a held item stolen or destroyed (not consumed by its holder): updateFlag = 0 */
static void item_removed(gptr out)
{
    fightOutPokemonDoItemSoubi(out, 0, 0, 0);
    if (fightOutPokemonIsUseHensinBuff(out) == 1) fightOutPokemonSetHensinPokemonStatusId(out, 0x82, 0, 0);
}
static void sash_gone(void)
{
    for (int i = 0; i < SLOTS; i++) {
        if (!g4.b[i].sash_spent || !g4.b[i].out) continue;
        g4.b[i].sash_spent = 0;
        item_gone(g4.b[i].out);
    }
}
/* an HP Berry's HP (fightOutPokemonDoSoubiItemCheck's hold effect 1), under Generation 4's rules: Sitrus Berry's is a
 * quarter of the holder's HP (HOLD_EFFECT_HP_PCT_RESTORE), where Ruby's is 30 */
static s32 g6_berry_hp(gptr out, s32 amount);
s32 colo_gen4_berry_hp(gptr out, s32 amount)
{
    if (!colo_gen4_rules()) return amount;
    const G4Item* it = g4_item(fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF);
    if (!it || it->hold != G4_HP_PCT_RESTORE) return g6_berry_hp(out, amount);
    Battler b; read_battler(out, &b);
    return g6_berry_hp(out, divided((s32)b.max_hp * it->param, 100));
}
/* the HP a move's hit takes (wsCmd0B, not its substitute's), under Generation 4's rules (subscript_type_resist_berry):
 * a Berry that weakens a super-effective hit of its type (Chilan Berry any Normal one) halves it, says so, and is
 * eaten; not for a hit the port's damage didn't work out (fixed damage, a one-hit KO) */
extern void fightOutPokemonDoItemSoubi(gptr pokemon, u32 item, u32 a, u32 b);
static s32 resist_berry_hit(gptr target, u32 battler, s32 damage, u32 flags)
{
    static const u8 types[17] = { TYPE_FIRE, TYPE_WATER, TYPE_ELECTRIC, TYPE_GRASS, TYPE_ICE, TYPE_FIGHTING, TYPE_POISON,
                                  TYPE_GROUND, TYPE_FLYING, TYPE_PSYCHIC, TYPE_BUG, TYPE_ROCK, TYPE_GHOST, TYPE_DRAGON,
                                  TYPE_DARK, TYPE_STEEL, TYPE_NORMAL };   /* G4_WEAKEN_SE_FIRE on, then G4_WEAKEN_NORMAL */
    g4.hp_flags = flags;
    if (!colo_gen4_rules() || damage <= 0 || battler != B_DEFENDER || (flags & 0x100) || !g4.hit_counted) return damage;
    Battler d; read_battler(target, &d);
    int roseli = colo_mechanic(M_ITEMS) && d.hold == G6_HOLD_ROSELI_BERRY;   /* (generation 6's: a Fairy hit) */
    if (!roseli && (d.hold < G4_WEAKEN_SE_FIRE || d.hold > G4_WEAKEN_NORMAL)) return damage;
    if (g6_unnerved(target)) return damage;
    u32 type = roseli ? TYPE_FAIRY : types[d.hold - G4_WEAKEN_SE_FIRE];
    if (g4.hit_type != type || (d.hold != G4_WEAKEN_NORMAL && g4.hit_e <= 4)) return damage;
    build_scripts();
    fightFloorSetStatus(0, 0, 0x56, 0, fightOutPokemonGetSoubiItemDataId(target) & 0xFFFF);
    run(s_weakened);
    item_gone(target);
    g4.hit_counted = 0;
    g4.berry_cut = (u32)(damage - divided(damage, 2)); g4.berry_target = target;
    return divided(damage, 2);
}
/* every HP change of a battle without a Substitute in the way (wsCmd0B; XD's WS_HP_DEC): the resist Berries, then
 * the Infinite HP and One-Hit KO cheats (host/cheats.c) */
s32 colo_gen4_resist_berry_hit(gptr target, u32 battler, s32 damage, u32 flags)
{
    extern s32 colo_cheat_battle_damage(gptr target, u32 battler, s32 damage, u32 flags);
    return colo_cheat_battle_damage(target, battler, resist_berry_hit(target, battler, damage, flags), flags);
}
/* a Choice item locks its holder's move (Generation 4's rules: Choice Scarf and Specs as Choice Band, none under Klutz
 * or Embargo) */
int colo_gen4_choice(gptr out)
{
    if (!colo_gen4_rules() || !out) return 0;
    Battler b; read_battler(out, &b);
    return b.hold == G4_CHOICE_ATK || b.hold == G4_CHOICE_SPEED || b.hold == G4_CHOICE_SPATK;
}
/* X_DREAM: Dream Eater's heal, unless Heal Block stops it (the fail branch) */
static void cmd_dream(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    Volatile* v = vol(attacker);
    if (colo_mechanic(M_ABILITIES)) {
        Battler a, d; read_battler(attacker, &a); read_battler(fightTargetGetPtrAsNowFightType(0x12, 0), &d);
        if (d.ability == AB_LIQUID_OOZE) {
            if (a.ability == AB_MAGIC_GUARD) { pc_set(rd32(pc + 10)); return; }
            wazaSetStatus(waza, 0, 0x2D, 0, (u32)drained(attacker, waza));
            wr8(wsa(A_RESULT), 1);
            pc_set(rd32(pc + 6));
            return;
        }
    }
    if (v && v->heal_block) { pc_set(rd32(pc + 2)); return; }
    wazaSetStatus(waza, 0, 0x2D, 0, (u32)-drained(attacker, waza));
    next(pc, 14);
}
/* X_VANISH, X_VANISH_OFF: Shadow Force's vanishing, on and off */
static void cmd_vanish(u32 pc, int on)
{
    Volatile* v = vol(fightTargetGetPtrAsNowFightType(0x11, 0));
    if (v) v->shadow_force = (u8)on;
    next(pc, 2);
}
static void cmd_vanish_on(u32 pc) { cmd_vanish(pc, 1); }
static void cmd_vanish_off(u32 pc) { cmd_vanish(pc, 0); }
/* the move reached its target (MOVE_SIDE_EFFECT_ON_HIT): not missed, nor without effect */
static int landed(void) { return fightWazaIsHit(pokemonGetStatus(fightTargetGetPtrAsNowFightType(0x11, 0), 0, 0xD9, 0)) != 0; }
/* ---- held items set off by a hit (Platinum's BattleSystem_TriggerHeldItemOnHit, and _OnPivotMove for U-turn) ---- */
/* subscript_held_item_recoil_when_hit: the holder's item shown (unless it fainted), the attacker hurt, the item gone */
static void build_item_recoil(int shown)
{
    if (shown) { ws_play_animation(B_DEFENDER, 0x17, 0); ws_wait_animation(0); }
    build_weather_hurts(MSG(M_HURT_BY_ITEM));
}
/* subscript_held_item_hp_restore: the defender's own HP restored */
static void build_item_restores(void)
{
    ws_set_word_bits(A_FLAGS, 0x100);
    ws_play_animation(B_DEFENDER, 0x15, 0);
    ws_wait_animation(0);
    ws_apply_damage_and_update_hp(B_DEFENDER);
    ws_print_message(MSG(M_RESTORED_USING));
    ws_wait_message(0x40);
    ws_wait_hp_animation(B_DEFENDER);
    ws_wait_animation(6);
    ws_end_sequence();
}
static int physical_taken(gptr out) { return (pokemonGetStatus(out, 0, 0x11C, 0) & 0xFFFF) != 0; }
static int special_taken(gptr out) { return (pokemonGetStatus(out, 0, 0x11E, 0) & 0xFFFF) != 0; }
static int knocked_off(gptr out) { return has_joutai(out, 0x3D); }
static u32 held_item(gptr out) { return fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF; }
/* HP into the current move's damage (its waza's 0x2D, negative to heal), and a script run on it, as Life Orb's */
static void run_hp_script(gptr attacker, gptr script, s32 change)
{
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    gptr saved36 = fightFloorGetStatus(0, 0, 0x36, 0);
    wazaSetStatus(waza, 0, 0x2D, 0, (u32)change);
    run(script);
    fightFloorSetStatus(0, 0, 0x36, 0, saved36);
}
/* Jaboca and Rowap Berries: the attacker loses its HP / the berry's parameter (an eighth) */
static void item_recoil(gptr attacker, gptr defender, const Battler* a, const Battler* d)
{
    fightFloorSetStatus(0, 0, 0x56, 0, held_item(defender));
    run_hp_script(attacker, s_item_recoil[d->hp != 0], -divided(-(s32)a->max_hp, (s32)d->power));
    item_gone(defender);
}
/* Sticky Barb (subscript_transfer_sticky_barb): it moves to the attacker, without a word */
static void sticky_barb_moves(gptr attacker, gptr defender)
{
    u32 barb = held_item(defender);
    fightOutPokemonDoItemSoubi(defender, 0, 0, 0);
    fightOutPokemonDoItemSoubi(attacker, barb, 1, 0);
    if (fightOutPokemonIsUseHensinBuff(defender) == 1) fightOutPokemonSetHensinPokemonStatusId(defender, 0x82, 0, 0);
    if (fightOutPokemonIsUseHensinBuff(attacker) == 1) fightOutPokemonSetHensinPokemonStatusId(attacker, 0x82, 0, 0);
}
static int contact_move(gptr attacker) { return (wazaGetStatus(0, fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF, 0xD, 0) & 0xFF) != 0 && !g7a_no_contact(attacker); }
/* After a move (the game's move end, before King's Rock and Shell Bell): the defender's Jaboca, Rowap or Enigma Berry or
 * Sticky Barb (Platinum's AFTER_MOVE_EFFECT_TRIGGER_ITEMS_ON_HIT), not for a hit on a substitute (that takes no damage
 * in the game's 0x11C and 0x11E, physical and special) */
void colo_gen4_items_on_hit(gptr attacker, gptr defender)
{
    if (!colo_gen4_rules() || !attacker || !defender || g4.pivoted) return;
    build_scripts();
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    int took = physical_taken(defender) || special_taken(defender);
    switch (d.hold) {
    case G4_DMG_USER_CONTACT_XFR:
        if (a.hp && !held_item(attacker) && !knocked_off(attacker) && move != MOVE_KNOCK_OFF && took && contact_move(attacker))
            sticky_barb_moves(attacker, defender);
        break;
    case G4_RECOIL_PHYSICAL:
    case G4_RECOIL_SPECIAL:
        if (a.hp && a.ability != AB_MAGIC_GUARD && (d.hold == G4_RECOIL_PHYSICAL ? physical_taken(defender) : special_taken(defender)))
            item_recoil(attacker, defender, &a, &d);
        break;
    case G6_HOLD_WEAKNESS_POLICY:   /* a super-effective hit raises the holder's Attack and Sp. Atk two, used up */
        if (d.hp && took && g4.hit_counted && g4.hit_e > 4) {
            u32 atk = pokemonGetStatus(defender, 0, 0xE6, 0) & 0xFF, spa = pokemonGetStatus(defender, 0, 0xE8, 0) & 0xFF;
            int contrary = fightOutPokemonGetTokuseiDataId(defender) == AB6_CONTRARY;
            if (contrary ? atk == 0 && spa == 0 : atk >= 12 && spa >= 12) break;
            /* (as a stat change is: Contrary turns it about, Simple doubles it) */
            g6_change_stage(defender, 1, 2);
            g6_change_stage(defender, 4, 2);
            fightFloorSetStatus(0, 0, 0x56, 0, held_item(defender));
            wr8(wsa(A_STAT_CHANGE), 0x21);   /* the animation's: Attack up (by two) */
            run(s_weakness_policy);
            item_gone(defender);
        }
        break;
    case G4_HP_RESTORE_SE:   /* Enigma Berry: a quarter of the holder's HP back after a super-effective hit */
        if (d.hp && g4.hit_counted && g4.hit_e > 4) {
            fightFloorSetStatus(0, 0, 0x56, 0, held_item(defender));
            run_hp_script(attacker, s_item_restores, -divided((s32)d.max_hp, (s32)d.power));
            item_gone(defender);
        }
        break;
    }
    read_battler(defender, &d);
    g6i_on_hit(attacker, defender, &a, &d, took);   /* generations 5 and 6's (host/gen6_items.inc) */
}
/* X_PIVOT: U-turn's user is going: first the defender's abilities a hit sets off (the game's, as its move end has them),
 * then one held item (BattleSystem_TriggerHeldItemOnPivotMove: of the user's Shell Bell, its Life Orb, the defender's
 * Jaboca Berry and its Sticky Barb, the last that applies), and none of those once it is gone */
extern gptr fightFloorGetFightOutPokemonPtrToFightTrainerPtr(gptr floor, gptr out);
extern gptr fightTrainerGetNamePtr(gptr trainer);
#if COLO_XD
extern gptr fightTrainerGetPrefixNamePtr(gptr trainer);   /* (XD's name for it) */
#define fightTrainerGetKindPrefixName fightTrainerGetPrefixNamePtr
#else
extern gptr fightTrainerGetKindPrefixName(gptr trainer);
#endif
/* "went back to {23}" names the Pokemon's own trainer, as Platinum's does (TAG_NICKNAME_TRNAME of the switched
 * Pokemon): a foe's with its class, "MIROR B. PEON FOLLY", as the game's own foe text puts {22} and {23} together. The
 * game sets {23} only in its own send-out and recall text, so it held whoever came out last: in a story battle the
 * player, whichever side's Pokemon went back. Set before U-turn's, an Eject Button's and Emergency Exit's */
static void went_back_trainer(gptr out)
{
    extern gptr colo_low_alloc(u32 size);
    enum { ROOM = 64 };   /* characters, the 0 at the end among them */
    static gptr text;
    gptr trainer = out ? fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, out) : 0;
    if (!trainer) return;
    if (!text) text = colo_low_alloc(2 * ROOM);
    gptr parts[2] = { fightTrainerGetKindPrefixName(trainer), fightTrainerGetNamePtr(trainer) };
    u32 n = 0;
    for (int p = 0; p < 2; p++) {
        if (!parts[p]) continue;
        u32 start = n;
        if (n && n < ROOM - 1) wr16(text + 2 * n++, ' ');
        for (u32 i = 0; n < ROOM - 1; i++) {
            u16 c = rd16(parts[p] + 2 * i);
            if (!c || c == 0xFFFF) break;   /* (a control code: names have none) */
            wr16(text + 2 * n++, c);
        }
        if (n == start + 1 && start) n = start;   /* (no name after the space) */
    }
    wr16(text + 2 * n, 0);
    msgctrlSetValue(0x23, text);
}
static void cmd_pivot(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    next(pc, 2);
    went_back_trainer(attacker);
    if (!colo_gen4_rules() || !attacker || !defender) return;
    abilities_after_hit(attacker, defender);
    if (colo_mechanic(M_ITEMS)) { g6_pivot_items(attacker, defender); return; }   /* (generation 5 on's: host/gen6_items.inc) */
    g4.pivoted = 1;
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    int hit = landed(), took = physical_taken(defender) || special_taken(defender);
    s32 dealt = (s16)pokemonGetStatus(defender, 0, 0x11B, 0);
    enum { NONE, SHELL_BELL, LIFE_ORB, JABOCA, BARB } which = NONE;
    if (a.hold == G4_HP_RESTORE_ON_DMG && hit && dealt > 0 && attacker != defender && a.hp < a.max_hp && a.hp) which = SHELL_BELL;
    if (a.hold == G4_HP_DRAIN_ON_ATK && a.ability != AB_MAGIC_GUARD && hit &&
        !status_move(move) && a.hp) which = LIFE_ORB;
    if (d.hold == G4_RECOIL_PHYSICAL && a.hp && a.ability != AB_MAGIC_GUARD && physical_taken(defender)) which = JABOCA;
    if (d.hold == G4_DMG_USER_CONTACT_XFR && a.hp && !held_item(attacker) && !knocked_off(attacker) && took && contact_move(attacker)) which = BARB;
    build_scripts();
    switch (which) {
    case SHELL_BELL:   /* as the game's (_wsSoubiItemAfterDamage) */
        fightFloorSetStatus(0, 0, 0x56, 0, held_item(attacker));
        fightFloorSetStatus(0, 0, 0x49, 0, attacker);
        fightFloorSetStatus(0, 0, 0x4B, 0, attacker);
        wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, (u32)-divided(dealt, (s32)a.power));
        pokemonSetStatus(defender, 0, 0x11B, 0, 0);
        run(S_SHELL_BELL);
        break;
    case LIFE_ORB: life_orb(attacker); break;
    case JABOCA: item_recoil(attacker, defender, &a, &d); break;
    case BARB: sticky_barb_moves(attacker, defender); break;
    case NONE: break;
    }
}
/* X_PIVOT_STAYS label: to label when U-turn's user stays after all (generation 5 on's items: a Red Card took it out, an
 * Eject Button its target, or it fainted) */
static void cmd_pivot_stays(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    int stopped = g6_pivot_stays();
    branch(pc, 6, colo_gen4_rules() && colo_mechanic(M_ITEMS) && (stopped || !alive(attacker)));
}
/* subscript_check_quick_claw, as a Pokemon begins its move: Quick Claw shown with its message, a Custap Berry shown with its message and
 * used up, when either put it first this turn; neither said for the last one to move (only the Berry's shown) */
static void quick_claw_check(gptr attacker, Volatile* v)
{
    if (!v->custap && !v->quick_claw_used) return;
    int last = 1;
    for (int i = 0; i < SLOTS; i++) {
        gptr o = g4.b[i].out;
        if (o && o != attacker && fightOutPokemonCheckFightOut(o) == 1 && alive(o) && !has_moved(o)) last = 0;
    }
    build_scripts();
    fightFloorSetStatus(0, 0, 0x56, 0, held_item(attacker));
    if (v->custap) { run(s_item_shown[!last]); item_gone(attacker); }
    else if (!last) run(s_item_shown[2]);
    v->custap = v->quick_claw_used = 0;
}
/* Platinum's BattleSystem_TriggerHeldItem, after a move for its attacker then its defender (AFTER_MOVE_EFFECT_ATTACKER_
 * ITEM, _DEFENDER_ITEM; the game's own Berries are checked only at the end of a turn, as Ruby's): the game's held item
 * check (fightOutPokemonDoSoubiItemCheck, its own items), and the Micle Berry */
static int micle(gptr out)
{
    Battler b; read_battler(out, &b);
    Volatile* v = vol(out);
    u32 power = b.ability == AB_GLUTTONY ? b.power / 2 : b.power;
    if (!v || b.hold != G4_PINCH_ACC_UP || !b.hp || !power || b.hp > b.max_hp / power) return 0;
    build_scripts();
    fightFloorSetStatus(0, 0, 0x56, 0, held_item(out));
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    run(s_micle);
    v->micle = 1;
    item_gone(out);
    return 1;
}
/* The game's check is its end of a turn's, Leftovers and all, and its scripts make the holder the battle script's
 * attacker (floor 0x36, 0x49, 0x4B) with the HP in its move's damage (0x2D): Leftovers is the end of the turn's alone
 * (BattleSystem_TriggerLeftovers), and the move in progress keeps its user, for its next hit or target. */
static void held_item_check(gptr out)
{
    if (!out || fightOutPokemonCheckFightOut(out) != 1 || !alive(out)) return;
    static const u8 kept[] = { 0x36, 0x49, 0x4B, 0x56 };
    gptr saved[sizeof kept], waza = pokemonGetStatus(out, 0, 0xD9, 0);
    for (u32 i = 0; i < sizeof kept; i++) saved[i] = fightFloorGetStatus(0, 0, kept[i], 0);
    u32 damage = waza ? wazaGetStatus(waza, 0, 0x2D, 0) : 0;
    Battler b; read_battler(out, &b);
    if (!micle(out) && b.hold != G4_HP_RESTORE_GRADUAL) {
        u32 flags = rd32(wsa(A_FLAGS));
        wr32(wsa(A_FLAGS), flags | 0x1000020u);   /* as the game's end of turn calls it */
        game_held_item_check(out, 0);
        wr32(wsa(A_FLAGS), (rd32(wsa(A_FLAGS)) & ~0x1000020u) | (flags & 0x1000020u));
    }
    if (waza) wazaSetStatus(waza, 0, 0x2D, 0, damage);
    for (u32 i = 0; i < sizeof kept; i++) fightFloorSetStatus(0, 0, kept[i], 0, saved[i]);
}
/* after a move: its user's, its target's (AFTER_MOVE_EFFECT_ATTACKER_ITEM, _DEFENDER_ITEM), then every Pokemon's by
 * speed (AFTER_MOVE_EFFECT_HELD_ITEM_STATUS) */
static void held_items_all(gptr first, gptr second)
{
    held_item_check(first);
    if (second && second != first) held_item_check(second);
    int others = 0;
    for (int i = 0; i < SLOTS; i++)
        if (g4.b[i].out && g4.b[i].out != first && g4.b[i].out != second && fightOutPokemonCheckFightOut(g4.b[i].out) == 1) others++;
    if (!others) return;   /* a single battle: no order to work out (nor a roll for a tie) */
    gptr order[SLOTS]; int n = speed_order(order);
    for (int i = 0; i < n; i++) if (order[i] != first && order[i] != second) held_item_check(order[i]);
}
void colo_gen4_after_move_held_items(gptr attacker, gptr defender)
{
    if (!colo_gen4_rules()) return;
    held_items_all(attacker, defender);
}
/* A move that hits everyone around (the game's target 6) whose script is one target's, as Surf's is under Generation
 * 4's rules and Discharge's and Lava Plume's are under any: at the end of the move for one target, the next it goes on
 * to (the game's own loop does this for both foes, its target 4), each once: the foes, then the partner. 0 when there
 * is none, or the script walks its targets itself (Earthquake's 147, Magnitude's 126, Explosion's 7, Teeter Dance's
 * 199). Without these rules only a later generation's move is walked: the game's own moves stay as they are. */
u32 colo_gen4_spread_next(gptr attacker, gptr defender, u32 range, u32 effect)
{
    if ((range & 0xFF) != 6 || !attacker) return 0;
    if (!colo_gen4_rules() && (fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF) < 355 + NEW_MOVE) return 0;
    effect &= 0xFFFF;
    if (effect == 7 || effect == 126 || effect == 147 || effect == 199) return 0;
    if (defender && g4.spread_hits < SLOTS) g4.spread_hit[g4.spread_hits++] = defender;
    gptr e[2], candidates[3]; int n = enemies_of(attacker, e), m = 0;
    for (int i = 0; i < n && i < 2; i++) if (!(i == 1 && e[1] == e[0])) candidates[m++] = e[i];
    gptr partner = fightTargetGetPtrAsNowFightType(0xE, attacker);
    if (partner && partner != attacker) candidates[m++] = partner;
    for (int i = 0; i < m; i++) {
        int done = 0;
        for (u32 k = 0; k < g4.spread_hits; k++) done |= g4.spread_hit[k] == candidates[i];
        if (done || fightOutPokemonCheckFightOut(candidates[i]) != 1 || !alive(candidates[i])) continue;
        return candidates[i];
    }
    return 0;
}
/* the taste Berries (Figy, Wiki, Mago, Aguav, Iapapa: the game's hold effects 10 to 14) under generation 7's items
 * (M_GEN7_ITEMS): half their holder's HP, at a quarter of it (half with Gluttony), not an eighth at half. Its holder,
 * for the game's HP check that comes next (fightOutPokemonIsNokoriHpFollowing(..., 2), wrapped: tools/link.py) */
static gptr g7_taste_berry;
extern u32 __real_fightOutPokemonIsNokoriHpFollowing(gptr out, u32 part);
u32 __wrap_fightOutPokemonIsNokoriHpFollowing(gptr out, u32 part)
{
    if (g7_taste_berry && out == g7_taste_berry && (part & 0xFF) == 2) part = fightOutPokemonGetTokuseiDataId(out) == AB_GLUTTONY ? 2 : 4;
    g7_taste_berry = 0;
    return __real_fightOutPokemonIsNokoriHpFollowing(out, part);
}
/* the pinch Berries (the game's hold effects 15 to 21) under Gluttony: at half HP, where they'd be at a quarter */
s32 colo_gen4_pinch(gptr out, u32 hold, s32 param)
{
    g7_taste_berry = 0;
    if (hold >= 10 && hold <= 14 && colo_gen4_rules() && colo_mechanic(M_GEN7_ITEMS)) {
        if (!g4.feeding && !g6_unnerved(out)) g7_taste_berry = out;
        return 2;   /* (the heal: its max HP over this) */
    }
    if (!colo_gen4_rules() || hold < 15 || hold > 21) return param;
    if (g4.feeding) return 1;   /* Pluck's and Fling's: at any HP */
    if (g6_unnerved(out)) return 0;   /* (Unnerve: no Berry eaten) */
    return fightOutPokemonGetTokuseiDataId(out) == AB_GLUTTONY ? param / 2 : param;
}
/* Thief and Covet (BtlCmd_TryThief, swap 0), Trick (subscript_exchange_items, swap 1), Knock Off (subscript_knock_off,
 * swap 2) under Generation 4's rules, where the game's own checks let them: they fail when the user's item was knocked
 * off (Trick: either's; the game checks this only in its story battles), when either has Multitype (Knock Off: the
 * target), with a Griseous Orb (Thief and Knock Off: the target's; Trick: either's), or against a target whose Quick
 * Claw or Custap Berry put it first this turn */
int colo_gen4_item_move_blocked(gptr attacker, gptr defender, int swap)
{
    if (!colo_gen4_rules() || !attacker || !defender) return 0;
    Volatile* v = vol(defender);
    if (swap != 2 && (knocked_off(attacker) || (swap == 1 && knocked_off(defender)))) return 1;
    if (fightOutPokemonGetTokuseiDataId(defender) == AB_MULTITYPE) return 1;
    if (swap != 2 && fightOutPokemonGetTokuseiDataId(attacker) == AB_MULTITYPE) return 1;
    if (griseous(defender) || (swap == 1 && griseous(attacker))) return 1;
    /* generation 5 on: nor an item its holder can't lose (Genesect's Drive) */
    if ((colo_mechanic(M_ITEMS) || colo_mechanic(M_MEGA)) && (g6_item_fixed(defender, held_item(defender)) || (swap == 1 && g6_item_fixed(attacker, held_item(attacker))))) return 1;
    return v && (v->quick_claw_used || v->custap);
}
/* ---- Natural Gift, Fling, Pluck and Bug Bite's commands ---- */
static void fail_to(u32 pc) { wr8(wsa(A_RESULT_MESSAGE), 0); pc_set(rd32(pc + 2)); }   /* "But it failed!" */
static void cmd_natural_gift(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    const G4Item* it = colo_gen4_item_suppressed(attacker) ? 0 : g4_item(held_item(attacker));
    if (!it || !it->gift_power) { fail_to(pc); return; }
    g4.move_power = it->gift_power;
    /* generation 5 on: each of the earlier Berries' power 20 more (80, 90, 100); generation 6's own have theirs */
    if (colo_mechanic(M_MOVES) && !g6_later_item(held_item(attacker))) g4.move_power += 20;
    g4.move_type = it->gift_type;
    wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x30, 0, it->gift_type);   /* for the game's type check */
    g6_used_not_eaten(attacker);
    next(pc, 6);
}
static void cmd_fling(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    Volatile* v = vol(attacker);
    const G4Item* it = g4_item(held_item(attacker));
    if (fightOutPokemonGetTokuseiDataId(attacker) == AB_MULTITYPE || griseous(attacker) || (v && v->embargo) || !it || !it->fling) {
        fail_to(pc); return;
    }
    /* generation 5 on: not under Klutz or Magic Room either, nor an item its holder can't lose (Genesect's Drive) */
    if (colo_mechanic(M_ITEMS) && colo_gen4_item_suppressed(attacker)) { fail_to(pc); return; }
    if ((colo_mechanic(M_ITEMS) || colo_mechanic(M_MEGA)) && !g6_can_pass_item(attacker, held_item(attacker))) { fail_to(pc); return; }
    g4.move_power = it->fling;
    g4.flung = (u16)(it->item >= FIRST_NEW_ITEM ? it->item + GAME_NEW_ITEM - FIRST_NEW_ITEM : it->item);   /* the game's number */
    next(pc, 6);
}
/* X_FLUNG: "flung its item!", and it's gone */
static void cmd_flung(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    next(pc, 2);
    build_scripts();
    fightFloorSetStatus(0, 0, 0x56, 0, g4.flung);
    run(s_flung);
    g6_used_not_eaten(attacker);
}
/* A Berry (or herb) eaten by Pluck or thrown by Fling, its effect on eater (BattleSystem_PluckBerry, _FlingItem): the
 * Micle Berry's and the Leppa Berry's as Platinum's (PP to the move short the most), the others by the game's own held
 * item check, the eater holding it for that (mode 2: whatever its HP; its own item and what it last used put back) */
enum { EAT_TEMP_ACC_UP = 23 };   /* PLUCK_EFFECT_ and FLING_EFFECT_ (1 to 25 the same) */
static void eat(gptr eater, u32 item, u32 effect)
{
    const G4Item* it = g4_item(item);
    if (eater && it && it->gift_power) g6_ate_berry(eater, item);
    if (eater && it && g6_eaten_raise(eater, it->hold, item)) return;   /* (generation 6's Kee and Maranga Berries) */
    if (!it || !eater || !effect) return;   /* a Berry of no effect to eat (a resist Berry's, Custap's) */
    build_scripts();
    fightFloorSetStatus(0, 0, 0x56, 0, item);
    fightFloorSetStatus(0, 0, 0x4B, 0, eater);
    if (effect == EAT_TEMP_ACC_UP) { Volatile* v = vol(eater); run(s_micle); if (v) v->micle = 1; return; }
    if (it->hold == G4_PP_RESTORE) {
        extern gptr fightPokemonGetPokemonPtr(gptr);
        gptr mon = fightPokemonGetPokemonPtr(pokemonGetStatus(eater, 0, 0xD5, 0));
        int slot = -1; u32 most = 0;
        for (u32 i = 0; i < 4; i++) {
            u32 move = pokemonGetStatus(mon, 0, 0x7F, i) & 0xFFFF;
            if (!move) continue;
            u32 short_by = (pokemonWazaGetMaxPP(mon, i) & 0xFF) - (pokemonGetStatus(mon, 0, 0x80, i) & 0xFF);
            if (short_by > most) { most = short_by; slot = (int)i; }
        }
        if (slot < 0) return;
        u32 pp = (pokemonGetStatus(mon, 0, 0x80, (u32)slot) & 0xFF) + it->param, max = pokemonWazaGetMaxPP(mon, (u32)slot) & 0xFF;
        pokemonSetStatus(mon, 0, 0x80, (u32)slot, pp > max ? max : pp);
        if (fightOutPokemonIsUseHensinBuff(eater) == 1) fightOutPokemonSetHensinPokemonStatusId(eater, 0x80, (u32)slot, 1);
        msgctrlSetValue(0xD, GSmsgGetGSchar(wazaGetStatus(0, pokemonGetStatus(mon, 0, 0x7F, (u32)slot) & 0xFFFF, 1, 0)));
        fightFloorSetStatus(0, 0, 0x36, 0, eater);
        fightFloorSetStatus(0, 0, 0x49, 0, eater);
        run(S_LEPPA);   /* the game's Leppa Berry message */
        return;
    }
    u32 own = held_item(eater), last_used = pokemonGetStatus(eater, 0, 0xFA, 0);
    fightOutPokemonDoItemSoubi(eater, 0, 0, 0);
    fightOutPokemonDoItemSoubi(eater, item, 1, 0);
    g4.feeding = 1;
    gptr saved36 = fightFloorGetStatus(0, 0, 0x36, 0);
    game_held_item_check(eater, 2);
    fightFloorSetStatus(0, 0, 0x36, 0, saved36);
    g4.feeding = 0;
    fightOutPokemonDoItemSoubi(eater, 0, 0, 0);
    if (own) fightOutPokemonDoItemSoubi(eater, own, 1, 0);
    pokemonSetStatus(eater, 0, 0xFA, 0, last_used);
    if (fightOutPokemonIsUseHensinBuff(eater) == 1) fightOutPokemonSetHensinPokemonStatusId(eater, 0x82, 0, 0);
}
/* X_FLING_EFFECT: the flung item's effect on the target: a status or a flinch (EFFECT_BYTE set, to the second label,
 * where the script applies it), a Berry's or herb's here (to the first) */
static void cmd_fling_effect(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    const G4Item* it = g4_item(g4.flung);
    pc_set(rd32(pc + 2));
    Volatile* vd = vol(defender);
    if (!it || !landed() || !alive(defender) || substitute(defender) || (vd && vd->embargo)) return;   /* BattleSystem_FlingItem: none under Embargo */
    /* FLING_EFFECT_FLINCH, _PARALYZE, _POISON, _BADLY_POISON, _BURN: the game's added effects 8, 5, 2, 6, 3; indirect
     * ones (SIDE_EFFECT_TYPE_INDIRECT), which Shield Dust stops unless the user has Mold Breaker */
    static const u8 added[5] = { 8, 5, 2, 6, 3 };
    if (it->fling_effect >= 26 && it->fling_effect <= 30) {
        if ((colo_gen4_effect_ability(defender, fightTargetGetPtrAsNowFightType(0x11, 0), 0, 0) & 0xFFFF) == 19 /* Shield Dust */) return;
        wr8(wsa(EFFECT_BYTE), added[it->fling_effect - 26]); pc_set(rd32(pc + 6)); return;
    }
    if (it->fling_effect) eat(defender, g4.flung, it->fling_effect);
}
static void cmd_pluck(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Volatile* d = vol(defender);
    u32 item = held_item(defender);
    const G4Item* it = g4_item(item);
    pc_set(rd32(pc + 2));
    /* not when the hit struck a substitute, broken or not (Battler_SubstituteWasHit): the game records a hit's
     * physical or special damage only when the Pokemon itself took it */
    if (!landed() || !item || substitute(defender) || !(physical_taken(defender) || special_taken(defender))) return;
    if ((colo_gen4_effect_ability(defender, attacker, 0, 0) & 0xFFFF) == AB_STICKY_HOLD) { pc_set(rd32(pc + 6)); return; }
    if ((d && d->custap) || !it || !it->gift_power) return;   /* a Berry (they all have a Natural Gift power) */
    build_scripts();
    fightFloorSetStatus(0, 0, 0x56, 0, item);
    run(s_stole_and_ate);
    item_removed(defender);
    if (!colo_gen4_item_suppressed(attacker)) eat(attacker, item, it->pluck);
}
/* X_MULTITYPE_KEEPS: the move fails (to its label) against Multitype, as above */
static void cmd_multitype_keeps(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    int fails = raw_ability(attacker) == AB_MULTITYPE;
    if (move == 272 /* Role Play */) fails |= raw_ability(defender) == AB_MULTITYPE || griseous(attacker);
    if (move == 285 /* Skill Swap */) fails |= raw_ability(defender) == AB_MULTITYPE || griseous(attacker) || griseous(defender);
    /* generation 6's: Role Play takes no Stance Change, Zen Mode, Illusion, Imposter... nor gives up one that can't be
     * suppressed; Skill Swap neither side's Stance Change, Illusion or Wonder Guard */
    if (move == 272) fails |= g6_ability_flag(raw_ability(defender), G6AF_NO_ROLE_PLAY) || g6_ability_flag(raw_ability(attacker), G6AF_NO_SUPPRESS);
    if (move == 285) fails |= g6_ability_flag(raw_ability(defender), G6AF_NO_SKILL_SWAP) || g6_ability_flag(raw_ability(attacker), G6AF_NO_SKILL_SWAP);
    if (fails) fail_to(pc); else next(pc, 6);
}
/* Destiny Knot (HOLD_EFFECT_RECIPROCATE_INFAT, after a move as Platinum's BattleSystem_SynchronizeStatus): its holder,
 * fallen in love in this move (Attract, or Cute Charm the attacker's), makes the other fall in love with it
 * (subscript_infatuate, by item: not one of its own gender or none, nor already in love; Oblivious says so) */
extern u8 fightOutPokemonGetSex(gptr pokemon);
void colo_gen4_destiny_knot(gptr attacker, gptr defender)
{
    if (!colo_gen4_rules() || !attacker || !defender || attacker == defender) return;
    gptr holder = 0, other = 0;
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    Volatile *va = vol(attacker), *vd = vol(defender);
    if (d.hold == G4_RECIPROCATE_INFAT && vd && !vd->in_love && has_joutai(defender, 0xA)) { holder = defender; other = attacker; }
    else if (a.hold == G4_RECIPROCATE_INFAT && va && !va->in_love && has_joutai(attacker, 0xA)) { holder = attacker; other = defender; }
    if (!holder || fightOutPokemonCheckFightOut(other) != 1) return;
    vol(holder)->in_love = 1;
    build_scripts();
    fightFloorSetStatus(0, 0, 0x56, 0, held_item(holder));
    fightFloorSetStatus(0, 0, 0x4B, 0, holder);
    msgctrlSetValue(0xD, fightOutPokemonGetNicknamePtr(other));
    u32 ability = colo_gen4_effect_ability(other, attacker, 0, other == attacker);   /* Mold Breaker's attacker gets past Oblivious */
    if (ability == AB_OBLIVIOUS_) {
        msgctrlSetValue(0xE, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(ability))));
        run(s_knot[1]);
        return;
    }
    u8 sh = fightOutPokemonGetSex(holder), so = fightOutPokemonGetSex(other);
    if (sh == so || sh == 2 || so == 2 || has_joutai(other, 0xA)) return;
    start_joutai(other, 0xA, fightTargetGetTragetPtrToRelativeHostSideFightTargetId(holder, fightFloorGetStatus(0, 0, 0x14, 0)));
    run(s_knot[0]);
}
/* ---- Stockpile's boosts (BATTLEMON_STOCKPILE_DEF_BOOSTS, _SPDEF_BOOSTS) ---- */
enum { J_STOCKPILE = 0x2D, STAGE_DEF = 0xE7, STAGE_SPD = 0xE9 };
static void cmd_stock_mark(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    Volatile* v = vol(attacker);
    if (v) { v->stock_seen[0] = (u8)pokemonGetStatus(attacker, 0, STAGE_DEF, 0); v->stock_seen[1] = (u8)pokemonGetStatus(attacker, 0, STAGE_SPD, 0); }
    next(pc, 2);
}
static void cmd_stock_seen(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    Volatile* v = vol(attacker);
    if (v) {
        if ((u8)pokemonGetStatus(attacker, 0, STAGE_DEF, 0) > v->stock_seen[0]) v->stock_def++;
        if ((u8)pokemonGetStatus(attacker, 0, STAGE_SPD, 0) > v->stock_seen[1]) v->stock_spd++;
    }
    next(pc, 2);
}
/* the boosts taken back (OPCODE_SUB_TO_ZERO on the stages), without a word yet */
static void stock_lose(gptr attacker)
{
    Volatile* v = vol(attacker);
    if (!v) return;
    s32 def = (s32)(pokemonGetStatus(attacker, 0, STAGE_DEF, 0) & 0xFF) - v->stock_def, spd = (s32)(pokemonGetStatus(attacker, 0, STAGE_SPD, 0) & 0xFF) - v->stock_spd;
    pokemonSetStatus(attacker, 0, STAGE_DEF, 0, (u32)(def < 0 ? 0 : def));
    pokemonSetStatus(attacker, 0, STAGE_SPD, 0, (u32)(spd < 0 ? 0 : spd));
    v->stock_def = v->stock_spd = 0;
}
static void cmd_stock_lose(u32 pc) { stock_lose(fightTargetGetPtrAsNowFightType(0x11, 0)); next(pc, 2); }
static void cmd_spit_up(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    s32 count = has_joutai(attacker, J_STOCKPILE) ? joutai_count(attacker, J_STOCKPILE) : 0;
    if (count <= 0) { pc_set(rd32(pc + 2)); return; }
    g4.move_power = (u16)(100 * count);
    g4.max_roll = 1;
    end_joutai(attacker, J_STOCKPILE);
    stock_lose(attacker);
    next(pc, 6);
}
/* X_STRUGGLE: a quarter of the user's max HP (DivideVarByValue: rounded down, but at least 1, so Shedinja's 1 HP too) */
static void cmd_struggle(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    next(pc, 2);
    Battler a; read_battler(attacker, &a);
    if (!a.hp) return;
    build_scripts();
    /* (generation 5 on: a quarter rounded, Showdown's Math.round) */
    s32 recoil = colo_mechanic(M_MOVES) ? ((s32)a.max_hp + 2) / 4 : divided((s32)a.max_hp, 4);
    run_hp_script(attacker, s_struggle, recoil ? recoil : 1);
}
/* X_NOT_STRUGGLE label: to label when the move isn't Struggle */
static void cmd_not_struggle(u32 pc)
{
    branch(pc, 6, (fightOutPokemonGetUseWazaDataId(fightTargetGetPtrAsNowFightType(0x11, 0)) & 0xFFFF) != MOVE_STRUGGLE);
}
/* X_USER_GUARDED label: to label when the user has Magic Guard */
static void cmd_user_guarded(u32 pc)
{
    branch(pc, 6, fightOutPokemonGetTokuseiDataId(fightTargetGetPtrAsNowFightType(0x11, 0)) == AB_MAGIC_GUARD);
}
/* X_WISP label: on when the target's Flash Fire would take a Fire move (not frozen; Mold Breaker gets through), else
 * to label */
static void cmd_wisp(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    branch(pc, 6, !(ignorable(&a, &d, AB_FLASH_FIRE) && a.ability != AB_NORMALIZE && (!has_joutai(defender, 7) || colo_mechanic(M_ABILITIES))));
}
/* the type chart for a status move, under Generation 4's rules: none, but for Thunder Wave
 * (BattleControllerPlayer_CheckTypeChart: a move of power, or Thunder Wave): Glare paralyzes a Ghost type */
int colo_gen4_status_ignores_types(u32 move, u32 power) { return colo_gen4_rules() && !(power & 0xFFFF) && (move & 0xFFFF) != 86; }
/* X_KEEP_BATTLERS, X_KEPT_BATTLERS: around the switch-in effects of one that comes out in the middle of a move. Its
 * abilities' scripts take the attacker's and the defender's places (floor 0x36, 0x42) for themselves and leave them
 * on whoever they acted on last: Intimidate, in a double battle, on the partner of a target U-turn had just knocked
 * out. What of the move came after read them: U-turn's faint check (wsCmd19 on the defender) saw the partner standing,
 * so the target never fainted and stayed on the field while its trainer's next one came out with no place on it (in
 * the middle, out of the battle grid), and the next return from a nested floor (the party screen) crashed writing
 * through its missing grid place (fightGSfloorPopData). An Eject Button's swap back gave the move a wrong attacker
 * (its Life Orb lost). So they're put back, as the move had them */
static gptr kept_battlers[2];
static void cmd_keep_battlers(u32 pc)
{
    kept_battlers[0] = fightFloorGetStatus(0, 0, 0x36, 0);
    kept_battlers[1] = fightFloorGetStatus(0, 0, 0x42, 0);
    next(pc, 2);
}
static void cmd_kept_battlers(u32 pc)
{
    fightFloorSetStatus(0, 0, 0x36, 0, kept_battlers[0]);
    fightFloorSetStatus(0, 0, 0x42, 0, kept_battlers[1]);
    next(pc, 2);
}
/* X_PURSUIT_BEGIN: U-turn's user is the one switching out (floor 0x45) for the game's Pursuit check, which takes the
 * defender's place (0x42) for the one using it; X_PURSUIT_END puts that back, and stays when the user fainted */
static gptr pursuit_saved[2];
static void cmd_pursuit_begin(u32 pc)
{
    pursuit_saved[0] = fightFloorGetStatus(0, 0, 0x42, 0);
    pursuit_saved[1] = fightFloorGetStatus(0, 0, 0x45, 0);
    fightFloorSetStatus(0, 0, 0x45, 0, fightTargetGetPtrAsNowFightType(0x11, 0));
    next(pc, 2);
}
static void cmd_pursuit_end(u32 pc)
{
    fightFloorSetStatus(0, 0, 0x42, 0, pursuit_saved[0]);
    fightFloorSetStatus(0, 0, 0x45, 0, pursuit_saved[1]);
    branch(pc, 6, !alive(fightTargetGetPtrAsNowFightType(0x11, 0)));
}
static void cmd_haze(u32 pc)
{
    /* (Platinum's Haze ends Focus Energy too; from generation 5 only the stat stages go) */
    for (int i = 0; i < SLOTS && !colo_mechanic(M_MOVES); i++)
        if (g4.b[i].out && fightOutPokemonCheckFightOut(g4.b[i].out) == 1 && has_joutai(g4.b[i].out, J_FOCUS_ENERGY))
            end_joutai(g4.b[i].out, J_FOCUS_ENERGY);
    next(pc, 2);
}
/* X_POWER_HERB: the user holds a Power Herb: it is used up (named in {29}), the move no longer charging (the game's
 * HITMARKER_CHARGING off), on; else to the target */
static void item_gone(gptr out);
static void cmd_power_herb(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    Battler a; read_battler(attacker, &a);
    int herb = a.hold == G4_CHARGE_SKIP;
    if (herb) {
        fightFloorSetStatus(0, 0, 0x56, 0, fightOutPokemonGetSoubiItemDataId(attacker) & 0xFFFF);
        item_gone(attacker);
        wr32(wsa(A_FLAGS), rd32(wsa(A_FLAGS)) & ~0x8000000u);
    }
    branch(pc, 6, !herb);
}
/* X_DRAIN_ANIMATION label: on to the move's animation a second time, for the HP going back to the user, when it is a
 * drain's (Giga Drain's kind: fightWazaWzxTypeFuncVampire, whose second turn draws that), else past it to the label.
 * Another kind plays its whole move again on its second turn (fightWazaWzxTypeFuncNormal), so Drain Punch, which
 * looks like DynamicPunch, punched twice; and Parabolic Charge, Oblivion Wing and Draining Kiss did their moves twice */
enum { MOVE_GIGA_DRAIN = 202 };
static void cmd_drain_animation(u32 pc)
{
    u32 used = fightOutPokemonGetUseWazaDataId(fightTargetGetPtrAsNowFightType(0x11, 0)) & 0xFFFF;
    branch(pc, 6, wazaGetStatus(0, used, 0x20, 0) != wazaGetStatus(0, MOVE_GIGA_DRAIN, 0x20, 0));
}
/* X_BROKE_THROUGH: once the move has landed, the target loses the protection it has (on to the message), else past */
static void cmd_broke_through(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    int protecting = landed() && has_joutai(defender, J_PROTECT);
    if (protecting) end_joutai(defender, J_PROTECT);
    /* generation 6: the side's guards go too (Showdown's breaksProtect: Wide Guard, Quick Guard, Mat Block, Crafty
     * Shield) */
    if (landed() && colo_mechanic(M_MOVES) && g6_feint_breaks(defender)) protecting = 1;
    branch(pc, 6, !protecting);
}
/* X_FEINT_DONE: once Feint has landed, the target's protection goes (on to the message), else past it */
static int g6_feint_breaks(gptr defender);
static void cmd_feint_done(u32 pc)
{
    int hit = landed();
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    int broke = has_joutai(defender, J_PROTECT) || g6_feint_breaks(defender);
    if (hit) end_joutai(defender, J_PROTECT);
    branch(pc, 6, !hit || (colo_mechanic(M_MOVES) && !broke));
}
/* X_METAL_BURST (TryMetalBurst): the last damage a foe did the user this turn, times 1.5, at that foe */
static void cmd_metal_burst(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    Volatile* v = vol(attacker);
    gptr hitter = v ? v->last_attacker : 0;
    if (!v || !v->last_damage || !hitter || side_of_out(hitter) == side_of_out(attacker) || !alive(hitter)) {
        pokemonSetStatus(attacker, 0, 0x118, 0, 1);   /* as Counter's failure */
        outcome(pc, 1);
        return;
    }
    wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, v->last_damage * 15 / 10);
    fightFloorSetStatus(0, 0, 0x43, 0, hitter);
    outcome(pc, 0);
}
/* the moves Metronome can't call in Platinum (sCannotMetronomeMoves), so neither Copycat */
static int metronome_forbidden(u32 move)
{
    static const u16 no[] = { MOVE_METRONOME, MOVE_STRUGGLE_, 166 /* Sketch */, 102 /* Mimic */, 448 + NEW_MOVE /* Chatter */,
                              MOVE_SLEEP_TALK, MOVE_ASSIST, MOVE_MIRROR_MOVE, 68 /* Counter */, 243 /* Mirror Coat */,
                              182 /* Protect */, 197 /* Detect */, 203 /* Endure */, 194 /* Destiny Bond */, 168 /* Thief */,
                              266 /* Follow Me */, 289 /* Snatch */, 270 /* Helping Hand */, 343 /* Covet */, 271 /* Trick */,
                              264 /* Focus Punch */, 364 + NEW_MOVE /* Feint */, MOVE_COPYCAT, MOVE_ME_FIRST, 415 + NEW_MOVE /* Switcheroo */ };
    for (u32 i = 0; i < sizeof no / sizeof no[0]; i++) if (no[i] == move) return 1;
    return 0;
}
/* a move the game has a row for (a later generation's past the Shadow moves, from the launcher; one it left out has no
 * PP) */
static int move_exists(u32 move)
{
    gptr table = rd32(A_MOVE_TABLE_PTR), count = rd32(A_MOVE_COUNT_PTR);
    if (!move || (move > 354 && move < 355 + NEW_MOVE)) return 0;   /* the Shadow moves' rows */
    if (move > 354 && (!count || move >= rd32(count))) return 0;
    return table && rd8(table + move * 0x38 + 1) != 0;
}
/* BtlCmd_Metronome, under Generation 4's rules (wsCmd9E; 0 under the game's): one of Platinum's 467 moves at random
 * (here at their port numbers), drawn again while it's one the user knows, one Metronome can't call, or one Gravity or
 * Heal Block stops */
u32 colo_gen4_metronome(gptr attacker)
{
    if (!colo_gen4_rules()) return 0;
    if (colo_mechanic(M_MOVES)) {
        /* generation 5 on (Showdown's): one of every move Metronome can call (its metronome flag: generations 5 to 7's
         * too, generation 7's only under its rules), the user's own as well, drawn once */
        static u16 pool[760];
        u32 n = 0, last = colo_mechanic(M_GEN7_MOVES) ? G6_LAST_MOVE : 621;
        for (u32 num = 1; num <= last && n < sizeof pool / sizeof pool[0]; num++) {
            u32 move = num <= 354 ? num : num + NEW_MOVE;
            if ((g6_any_flags(move) & G6O_METRONOME) && move_exists(move)) pool[n++] = (u16)move;
        }
        return n ? pool[(GSrand() & 0xFFFF) % n] : 0;
    }
    Battler b; read_battler(attacker, &b);
    for (u32 tries = 0; tries < 100000; tries++) {
        u32 n = (GSrand() & 0xFFFF) % 467 + 1, move = n <= 354 ? n : n + NEW_MOVE, slot;
        for (slot = 0; slot < 4; slot++) if ((pokemonGetStatus(b.pokemon, 0, 0x7F, slot) & 0xFFFF) == move) break;
        if (slot < 4 || metronome_forbidden(move) || colo_gen4_move_banned(attacker, move)) continue;
        if (!move_exists(move)) { if (logging()) colo_log("gen4: Metronome drew %u, which the game hasn't\n", move); continue; }
        return move;
    }
    return 0;
}
u32 colo_gen4_called_script(u32 effect);
static int invoker(u32 move)
{
    return !move || move == MOVE_SLEEP_TALK || move == MOVE_COPYCAT || move == MOVE_ASSIST || move == MOVE_ME_FIRST ||
           move == MOVE_MIRROR_MOVE || move == MOVE_METRONOME;
}
/* go on to another move, as Metronome does (wsCmd9E): it's the attacker's now, at the target it picks */
static void use_move(u32 move)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    u32 floor = fightFloorGetStatus(0, 0, 0x14, 0) & 0xFFFF;
    wr32(wsa(A_FLAGS), rd32(wsa(A_FLAGS)) & 0xFFFFFBFFu);
    fightWazaSetUseWazaStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), move);
    fightFloorSetStatus(0, 0, 0x43, 0, select_target(attacker, move, floor, 0, 1, 1, -1));
    pc_set(colo_gen4_called_script(wazaGetStatus(0, move, 9, 0) & 0xFFFF));
}
/* X_COPYCAT (TryCopycat): the last move the battle saw used, if Copycat may call it */
static void cmd_copycat(u32 pc)
{
    u32 move = g4.last_move;
    /* generation 5 on: any last move but those Copycat can't copy (Showdown's failcopycat) */
    if (colo_mechanic(M_MOVES) && move && g6_national(move)) {
        if (g6_any_flags(move) & G6O_NO_COPYCAT) { outcome(pc, 1); return; }
        use_move(move);
        return;
    }
    if (invoker(move) || metronome_forbidden(move) || colo_gen4_move_banned(fightTargetGetPtrAsNowFightType(0x11, 0), move)) { outcome(pc, 1); return; }
    use_move(move);
}
/* X_ME_FIRST (TryMeFirst): the target's move, a damaging one it's yet to use, at half again its power */
static void cmd_me_first(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 move = selected_move(defender);
    static const u16 no[] = { 68, 243, 168, 343, 264, 448 + NEW_MOVE };   /* sCannotMeFirstMoves, by their effects */
    int copyable = move && move != MOVE_STRUGGLE_;
    if (colo_mechanic(M_MOVES)) copyable = copyable && !(g6_any_flags(move) & G6O_NO_ME_FIRST);   /* (Showdown's failmefirst) */
    else
        for (u32 i = 0; copyable && i < sizeof no / sizeof no[0]; i++)
            if ((wazaGetStatus(0, no[i], 9, 0) & 0xFFFF) == (wazaGetStatus(0, move, 9, 0) & 0xFFFF)) copyable = 0;
    if (has_moved(defender) || !copyable || !(wazaGetStatus(0, move, 7, 0) & 0xFFFF)) { outcome(pc, 1); return; }
    Volatile* v = vol(attacker);
    if (v) v->me_first = 1;
    use_move(move);
}
/* X_U_TURN: to stay in when the user fainted or the foes have none left (CheckBlackOut), or when the hit didn't reach
 * its target: one immune to it (Volt Switch on a Ground type, Wonder Guard) or the move failed, as Platinum's switch is
 * a side effect on hit (MOVE_SIDE_EFFECT_ON_HIT) and Showdown's selfSwitch needs the move to have done something. A hit
 * on a substitute still sends it back. (Parting Shot, a status move, comes here after its stat drops: its own check) */
static void cmd_u_turn(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    int side = side_of_out(defender);
    gptr trainer = side >= 0 && side_ptr(side) ? fightSideGetValidFightTrainerPtr(side_ptr(side), 0) : 0;
    int missed = !status_move(fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF) && !landed();
    outcome(pc, !alive(attacker) || (trainer && !fightTrainerCheckDoFight(trainer)) || missed);
}
/* X_WISH_FAINT: the user's HP is what it takes, and the slot it leaves has the wish for whoever comes out */
static void cmd_wish_faint(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    Battler a; read_battler(attacker, &a);
    Volatile* v = vol(attacker);
    wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, a.hp);
    if (v) v->wish = fightOutPokemonGetUseWazaDataId(attacker) == MOVE_LUNAR_DANCE ? 2 : 1;
    next(pc, 2);
}

/* ---- Generation 4's replacements: at the turn's end ----
 * Colosseum's and XD's engine (Ruby and Sapphire's) sends a fainted Pokemon's replacement out as soon as the move that
 * made it faint is over: the faint script (check_battle_result_and_switch: Colosseum's wsCmd24, XD's WS_ZENMETSU_CHECK)
 * runs after each move and in the end of the turn. From Generation 4 on it waits for the turn to end: the turn's other
 * moves and its end go on with the slot empty, a move left with no one to aim at says "But there was no target...",
 * and once everything of the turn's end is over (BattleControllerPlayer_TurnEnd: ReplaceFainted) the trainers send
 * their next ones out, in the game's own way and order, the hazards and abilities of their coming out with them. Under
 * Generation 4's rules the game's faint script keeps its win and loss check but passes over a slot whose trainer has
 * one to send out (colo_gen4_slot_waits); colo_gen4_turn_end_replacements runs it for them at the end of the turn
 * (Colosseum's fightSeqTurnEnd, XD's fightSeqTurnCheck). Healing Wish's and Lunar Dance's next one comes out at once,
 * as Platinum's subscript_healing_wish sends it. A snagged Pokemon's next one waits as a fainted one's does
 * (fainted_waiting). The game's side: Colosseum's patches/series/190, XD's patches/series-xd/659. */
#if COLO_XD
/* XD's names for what Colosseum's code below calls: its faint check (fightSeqGetExpCheck, as Colosseum's
 * wsRunEndOfTurnScript: each faint's EXP script, then the faint script, WAZA_Zenmetsu, and the abilities and items of
 * those coming out), the battle's result, a condition's counts, a move's script run from C (fightSeqWazaExec's
 * fightSeq_CallWazaSeqCustom), the script's state (ActionSeqNo), what can stop a Pokemon from moving (WS_BADGECHECK's:
 * fightSeqAttackPokemonJoutaiCheck, then fightSeqBadgeCheck) and the vanishing conditions (fightOutPokemonIsJoutaiKie's) */
extern void fightSeqGetExpCheck(void);
#define run_faint_script() fightSeqGetExpCheck()
extern u16 fightGetFightResultId(void);
#define battle_result() fightGetFightResultId()
extern s32 fightOutPokemonGetNowKaisuuJoutaiDataId(gptr pokemon, u16 joutai);
extern s32 fightOutPokemonGetKaisuuJoutaiDataId(gptr pokemon, u16 joutai);
extern void fightOutPokemonSetNowKaisuuJoutaiDataId(gptr pokemon, u16 joutai, u8 count);
#define joutai_now(p, j) ((s8)fightOutPokemonGetNowKaisuuJoutaiDataId((p), (u16)(j)))
#define joutai_turns(p, j) ((s8)fightOutPokemonGetKaisuuJoutaiDataId((p), (u16)(j)))
#define set_joutai_now(p, j, n) fightOutPokemonSetNowKaisuuJoutaiDataId((p), (u16)(j), (u8)(n))
extern void fightSeq_CallWazaSeqCustom(gptr floor, gptr script, u32 sca);
#define run_move_script(context, script) fightSeq_CallWazaSeqCustom((gptr)(context), (script), 1)
#define A_SCRIPT_STATE 0x804EB934u
extern u8 fightSeqAttackPokemonJoutaiCheck(void);
#define status_check() fightSeqAttackPokemonJoutaiCheck()
extern u8 fightSeqBadgeCheck(gptr attacker);
#define obedience_check(a) fightSeqBadgeCheck(a)
static u32 vanished_at(u32 i) { static const u16 ids[3] = { 0x1F, 0x20, 0x21 }; return ids[i]; }
#else
extern u32 wsRunEndOfTurnScript(void);
#define run_faint_script() wsRunEndOfTurnScript()
extern u16 std103_battleGetResult(void);
#define battle_result() std103_battleGetResult()
extern s16 fn_80202108(gptr pokemon, u32 joutai);   /* the condition's count so far */
extern s16 fn_80202234(gptr pokemon, u32 joutai);   /* its turns */
extern u16 fn_80201FDC(gptr pokemon, u32 joutai, u32 count);
#define joutai_now(p, j) ((s8)fn_80202108((p), (j)))
#define joutai_turns(p, j) ((s8)fn_80202234((p), (j)))
#define set_joutai_now(p, j, n) fn_80201FDC((p), (j), (u32)(s8)(n))
#define run_move_script(context, script) wsRunScript((gptr)(context), (script), 1)
#define A_SCRIPT_STATE 0x8047B614u   /* lbl_8047B614 */
extern u32 _wsHitCheckJoutaiSub(void);
#define status_check() _wsHitCheckJoutaiSub()
extern u32 _wsHitCheckSub(gptr attacker);
#define obedience_check(a) _wsHitCheckSub(a)
#define vanished_at(i) rd16(0x8047E510u + (i) * 2)
#endif
static u8 s_replacing;   /* the turn's end: the replacements come out now */
/* Generation 4's timing is on: its rules, and not in a room for both games (crossplay). The two games' ends of turn go
 * their own ways around it (XD's Future Sight and Perish Song see to faints at once, Colosseum's after the turn's other
 * effects), and only a Colosseum battle against Colosseum's and an XD battle against XD's are proven alike: in a room
 * for both games both keep the engine's timing, sending a replacement out at once, so the two battles can't part */
extern int colo_online_crossplay(void);
static int turn_end_switching(void) { return colo_gen4_rules() && !colo_online_crossplay(); }
extern u32 fightOutPokemonCheckValid(gptr out);
extern gptr fightFloorGetFightOutPokemonPtrToFightTrainerPtr(gptr floor, gptr out);
extern gptr fightTrainerGetStatus(gptr trainer, u32 slot, u32 field, u32 index);
extern u32 fightPokemonCheckFightOut(gptr pokemon);
extern gptr fightTrainerCheckFightPokemonFightOut(gptr trainer, gptr pokemon);
/* the battle's FightOutPokemon, each slot of each side (fightFloorGetStatus 0x59, as the game's loops take them) */
static gptr out_slot(u32 i) { return i < 8 ? (gptr)fightFloorGetStatus(0, 0, 0x59, i) : 0; }
/* its faint (KizetuFlag) is seen, or it was snagged, and nothing has come out in its place. A snag (wsCmdF0) leaves
 * the trainer's Pokemon at 0 HP with its caught flag (FightPokemon 0xD2) set, and the faint script sends the next one
 * out, as for a faint: Platinum has no snagging, and takes a Pokemon gone from the field by anything but a switch the
 * way it takes a faint, so under its rules the next one waits for the turn's end too (GitHub issue 209) */
static int fainted_waiting(gptr out)
{
    if (!out || !(fightOutPokemonCheckValid(out) & 0xFF)) return 0;
    if ((pokemonGetStatus(out, 0, 0x120, 0) & 0xFF) == 1) return 1;
    gptr fp = pokemonGetStatus(out, 0, 0xD6, 0);
    return fp && (pokemonGetStatus(fp, 0, 0xD2, 0) & 0xFF) == 1;
}
/* its trainer has a Pokemon to send out in its place: one that can fight and isn't out already */
static int has_next(gptr out)
{
    gptr trainer = fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, out);
    if (!trainer) return 0;
    for (u32 m = 0; m < 6; m++) {
        gptr p = fightTrainerGetStatus(trainer, 0, 0x45, m);
        if (p && (fightPokemonCheckFightOut(p) & 0xFF) && !fightTrainerCheckFightPokemonFightOut(trainer, p)) return 1;
    }
    return 0;
}
/* the faint script passes over this slot: under Generation 4's rules, before the turn's end, one fainted whose trainer
 * has another to send out (not Healing Wish's or Lunar Dance's, whose next one comes out at once). Not once the game has
 * chosen the next one for it (FightOutPokemon 0x121, the chosen Pokemon's entry, -1 for none): the faint script's
 * choosing (_wsCmd24SelectIrekaeSub) runs for a slot that didn't wait then, and for one left empty (no Pokemon fighting
 * in it, as after a faint with none to follow) it puts the chosen one in and marks it fainted (0x120), so this would
 * have it wait between the choosing and the sending out. Held back, the choice stays on the slot and reserves that
 * Pokemon, so no slot could send it out again and the battle went on with an empty side: a snag that gave a player
 * whose Pokemon had all fainted a new one played turn after turn with nothing out */
int colo_gen4_slot_waits(u32 slot)
{
    gptr out = (gptr)slot;
    if (!turn_end_switching() || s_replacing || !fainted_waiting(out)) return 0;
    Volatile* v = vol(out);
    if (v && v->wish) return 0;
    if ((s16)pokemonGetStatus(out, 0, 0x121, 0) >= 0) {
        if (logging()) colo_log("gen4: %08x's next one is chosen: it comes out now\n", out);
        return 0;
    }
    return has_next(out);
}
/* the faint script's choosing (the party screens, the trainer AI's pick) is passed over: every slot that wants one waits */
int colo_gen4_switch_waits(void)
{
    if (!turn_end_switching() || s_replacing) return 0;
    int waiting = 0;
    for (u32 i = 0; i < 8; i++) {
        gptr out = out_slot(i);
        if (!out || !(fightOutPokemonCheckValid(out) & 0xFF) || (fightOutPokemonCheckFightOut(out) & 0xFF) || !has_next(out)) continue;
        if (!colo_gen4_slot_waits((u32)out)) return 0;
        waiting = 1;
    }
    return waiting;
}
/* the faint's own script (_fightDoKizetuScriptSub: the EXP for it) runs after each move while the slot waits: once */
int colo_gen4_faint_once(gptr slot)
{
    if (!turn_end_switching()) return 1;
    Volatile* v = vol(slot);
    if (!v) return 1;
    if (v->faint_seen) { if (logging()) colo_log("gen4: %08x's faint was seen to already\n", slot); return 0; }
    v->faint_seen = 1;
    return 1;
}
/* the turn's end is over (Trick Room's too): the trainers send out their next ones; again for one that a hazard makes
 * faint as it comes out (BattleControllerPlayer_TurnEnd goes back to ReplaceFainted until none is left) */
void colo_gen4_turn_end_replacements(void)
{
    if (!turn_end_switching()) return;
    for (int round = 0; round < 8; round++) {
        int any = 0;
        for (u32 i = 0; i < 8; i++) any |= fainted_waiting(out_slot(i));
        if (!any || battle_result()) break;
        if (logging()) colo_log("gen4: the turn's replacements come out\n");
        s_replacing = 1;
        run_faint_script();
        s_replacing = 0;
    }
    for (int i = 0; i < SLOTS; i++) if (g4.b[i].out && !fainted_waiting(g4.b[i].out)) g4.b[i].faint_seen = 0;
}
/* The turn's end at a slot whose Pokemon has fainted and waits for the next one (the game's Wish and Future Sight pass
 * over a slot with no Pokemon fighting in it: Colosseum's fn_80232024 and fn_80230318, XD's
 * _fightSeqFloorJoutaiCheckSubNegaigoto and _SideConditionCheck2SubMiraiyoti): Platinum counts a Wish's and a Future
 * Sight's turns down for the slot all the same, and one that falls due then is lost, with no one there to heal or hit
 * (FIELD_COND_CHECK_STATE_WISH, SIDE_COND_CHECK_STATE_FUTURE_SIGHT: curHP 0). kind 1 counts as Wish's does (due once
 * the next count reaches its turns), 0 as Future Sight's (due once the count has) */
void colo_gen4_empty_slot_turn(u32 slot, u32 joutai, u32 kind)
{
    gptr out = (gptr)slot;
    if (!turn_end_switching() || !fainted_waiting(out) || !has_joutai(out, joutai)) return;
    s32 turns = joutai_turns(out, joutai), count = joutai_now(out, joutai);
    s32 due = kind ? count + 1 >= turns : count >= turns;
    if (logging()) colo_log("gen4: condition %x at the empty slot %08x: %d of %d%s\n", joutai, out, count, turns, due ? ", lost" : "");
    if (due) end_joutai(out, joutai);
    else set_joutai_now(out, joutai, count + 1);
}
/* fightSeqRunWaza found no one to aim the move at: Platinum's BattleSystem_Defender for its range. A move of the foes'
 * side (Spikes) goes on at the foe's slot; one of the user, its side, the field or its partner, or the "special" ones
 * (Counter, Metronome and the moves that call others: they look for their own), at the target chosen; a two-turn move's
 * charging turn too (BattleControllerPlayer_HasNoTarget lets it charge); one that hits everyone around at the partner,
 * if it's there. Else the move fails (subscript_no_target): 1. The game's own rules stop the move there: 0. */
static int two_turn_charging(gptr attacker, u32 move, u32 effect);
extern void wsRunScript(gptr ctx, gptr script, u8 preserve);
u32 colo_gen4_no_target(u32 attacker_, u32 target_, u32 move, u32 context)
{
    if (!turn_end_switching()) return 0;
    gptr attacker = (gptr)attacker_, target = (gptr)target_;
    move &= 0xFFFF;
    u32 range = wazaGetStatus(0, move, 5, 0) & 0xFF, effect = wazaGetStatus(0, move, 9, 0) & 0xFFFF;
    int needs_one = range == 0 || range == 3 || range == 4 || range == 6;
    if (!needs_one || two_turn_charging(attacker, move, effect)) return (u32)(target ? target : attacker);
    if (range == 6)   /* everyone around: the partner is left */
        for (u32 i = 0; i < 8; i++) {
            gptr out = out_slot(i);
            if (out && out != attacker && (fightOutPokemonCheckFightOut(out) & 0xFF)) return (u32)out;
        }
    if (logging()) colo_log("gen4: %08x's move %u has no target\n", attacker, move);
    build_scripts();
    fightFloorSetStatus(0, 0, 0x43, 0, (u32)attacker);   /* no defender: none for Pressure to count (DecrementPP) */
    name_move(0x28, move);
    colo_gen4_move_starts(attacker, move);
    wr8(A_SCRIPT_STATE, 0);
    gptr p = fightOutPokemonGetPokemonPtr(attacker);
    s32 slot = (s8)wazaGetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x26, 0);
    u32 pp = slot >= 0 ? pokemonGetStatus(p, 0, 0x80, (u32)slot) & 0xFF : 0;
    run_move_script(context, s_no_target);
    if (logging()) colo_log("gen4: no target: PP %u -> %u\n", pp, slot >= 0 ? pokemonGetStatus(p, 0, 0x80, (u32)slot) & 0xFF : 0);
    return 1;
}
/* A move another calls (Metronome, Mirror Move, Sleep Talk, Assist, Copycat, Me First, Nature Power), whose target the
 * caller has picked: under Generation 4's rules, one that has fainted gives way to another foe (or for a move that hits
 * everyone around, another Pokemon) still there, else the called move has no target (Platinum's BtlCmd_Metronome and the
 * like jump to subscript_no_target): its script, else the game's */
u32 colo_gen4_called_script(u32 effect)
{
    u32 script = colo_effect_script(effect);
    if (!turn_end_switching()) return script;
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    u32 range = wazaGetStatus(0, move, 5, 0) & 0xFF;
    int needs_one = range == 0 || range == 3 || range == 4 || range == 6;
    if (!needs_one || (defender && (fightOutPokemonCheckFightOut(defender) & 0xFF)) || two_turn_charging(attacker, move, effect & 0xFFFF))
        return script;
    int my_side = side_of_out(attacker);
    for (u32 i = 0; i < 8; i++) {
        gptr out = out_slot(i);
        if (!out || out == attacker || !(fightOutPokemonCheckFightOut(out) & 0xFF) || (range != 6 && side_of_out(out) == my_side)) continue;
        fightFloorSetStatus(0, 0, 0x43, 0, (u32)out);
        return script;
    }
    if (logging()) colo_log("gen4: %08x's called move %u has no target\n", attacker, move);
    build_scripts();
    fightFloorSetStatus(0, 0, 0x43, 0, (u32)attacker);
    name_move(0x28, move);
    return (u32)s_no_target;
}
/* a two-turn move on the turn it charges: not held to it yet, and not let off charging (Solar Beam in the sun, a Power
 * Herb) */
static int two_turn_charging(gptr attacker, u32 move, u32 effect)
{
    (void)move;
    int two_turn = effect == GAME_EFFECT_RAZOR_WIND || effect == GAME_EFFECT_SKY_ATTACK || effect == GAME_EFFECT_SKULL_BASH ||
                   effect == GAME_EFFECT_SOLAR_BEAM || effect == GAME_EFFECT_FLY || effect == EFFECT_SHADOW_FORCE;
    if (!two_turn || has_joutai(attacker, 0x22)) return 0;
    if (effect == GAME_EFFECT_SOLAR_BEAM && weather_now() == WEATHER_SUN) return 0;
    return hold_effect_of(attacker) != G4_CHARGE_SKIP;
}
/* X_CAN_MOVE: what can stop the user from moving, as the move's own first command (WS_HITCHECK: Colosseum's wsCmd00, XD's
 * WS_BADGECHECK) checks it: its status (asleep, frozen, flinching, paralysed, confused, in love, Bide...: the game's
 * _wsHitCheckJoutaiSub, XD's fightSeqAttackPokemonJoutaiCheck, which runs that condition's script and stops the move,
 * or after a script that lets it go on, such as waking up, is run again from where it stopped), then whether it obeys
 * (Colosseum's Reverse Mode, _wsHitCheckSub; XD's fightSeqBadgeCheck), not for a move it's held to. Platinum's
 * BeforeMove checks all of that before it looks for a target (BEFORE_MOVE_STATE_STATUS_DISRUPTION, CHECK_OBEDIENCE) */
static void cmd_can_move(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    g4.no_target_check = 1;
    u32 stopped = status_check() & 0xFF;
    g4.no_target_check = 0;
    if (stopped) return;
    if (!(rd32(A_FLAGS) & 0x2000000) && !has_joutai(attacker, 0x22)) {
        u32 r = obedience_check(attacker) & 0xFF;
        if (r == 2) { wr32(A_FLAGS, rd32(A_FLAGS) | 0x2000000); return; }   /* again, past the check */
        if (r) {   /* it can't move: the check has its script running */
            gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
            if ((fightWazaCheckWriteJoutaiDataId(waza, 0x40) & 0xFF) == 2) fightWazaWriteJoutaiDataId(waza, 0x40, 0);
            return;
        }
    }
    wr32(A_FLAGS, rd32(A_FLAGS) | 0x2000000);
    next(pc, 2);
}
/* X_NO_TARGET_ENDS: the move it was held to is let go (Battler_UnlockMoveChoice: a charged move, Bide, Rollout's and Fury
 * Cutter's counts, Fly's and Dig's vanishing; the game's conditions 0x22, 0xC, 0x2F and 0x2E, and the vanishing ones of
 * fightOutPokemonIsJoutaiKie's table). And the move ends there: the move's end (wsCmd49 case 16) would take a move for
 * both foes on to the partner of its defender, which with no target is its user, so it hit the user's own partner.
 * Flag 0x200 says the second foe has been seen to (the game's own sets it once it has); wsRunScript clears it after */
static void cmd_no_target_ends(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    static const u8 held[] = { 0x22, 0xC, 0x2F, 0x2E };
    for (u32 i = 0; i < sizeof held; i++) if (has_joutai(attacker, held[i])) end_joutai(attacker, held[i]);
    for (u32 i = 0; i < 3; i++) { u32 j = vanished_at(i); if (j && has_joutai(attacker, j)) end_joutai(attacker, j); }
    Volatile* v = vol(attacker);
    if (v) v->shadow_force = 0;
    wr32(A_FLAGS, rd32(A_FLAGS) | 0x200u);
    next(pc, 2);
}

static const Command commands[256] = {
    [X_SUCKER_PUNCH] = cmd_sucker_punch,
    [X_FEINT] = cmd_feint,
    [X_FEINT_DONE] = cmd_feint_done,
    [X_METAL_BURST] = cmd_metal_burst,
    [X_COPYCAT] = cmd_copycat,
    [X_ME_FIRST] = cmd_me_first,
    [X_U_TURN] = cmd_u_turn,
    [X_WISH_FAINT] = cmd_wish_faint,
    [X_VANISH] = cmd_vanish_on,
    [X_VANISH_OFF] = cmd_vanish_off,
    [X_BROKE_THROUGH] = cmd_broke_through,
    [X_POWER_HERB] = cmd_power_herb,
    [X_CAN_MOVE] = cmd_can_move,
    [X_NO_TARGET_ENDS] = cmd_no_target_ends,
    [X_PIVOT] = cmd_pivot, [X_PIVOT_STAYS] = cmd_pivot_stays, [X_DRAIN_ANIMATION] = cmd_drain_animation,
    [X_KEEP_BATTLERS] = cmd_keep_battlers, [X_KEPT_BATTLERS] = cmd_kept_battlers,
    [X_NATURAL_GIFT] = cmd_natural_gift,
    [X_FLING] = cmd_fling,
    [X_FLUNG] = cmd_flung,
    [X_FLING_EFFECT] = cmd_fling_effect,
    [X_PLUCK] = cmd_pluck,
    [X_MULTITYPE_KEEPS] = cmd_multitype_keeps,
    [X_STOCK_MARK] = cmd_stock_mark,
    [X_STOCK_SEEN] = cmd_stock_seen,
    [X_SPIT_UP] = cmd_spit_up,
    [X_STOCK_LOSE] = cmd_stock_lose,
    [X_STRUGGLE] = cmd_struggle,
    [X_PURSUIT_BEGIN] = cmd_pursuit_begin,
    [X_PURSUIT_END] = cmd_pursuit_end,
    [X_HAZE] = cmd_haze,
    [X_NOT_STRUGGLE] = cmd_not_struggle,
    [X_USER_GUARDED] = cmd_user_guarded,
    [X_WISP] = cmd_wisp,
    [X_DRAIN] = cmd_drain,
    [X_DREAM] = cmd_dream,
    [X_LEECH] = cmd_leech,
    [X_GUARDED] = cmd_guarded,
    [X_CHATTER] = cmd_chatter,
    [X_WEATHER] = cmd_weather,
    [X_ROOST] = cmd_roost,
    [X_MIRACLE_EYE] = cmd_miracle_eye,
    [X_AQUA_RING] = cmd_aqua_ring,
    [X_MAGNET_RISE] = cmd_magnet_rise,
    [X_EMBARGO] = cmd_embargo,
    [X_HEAL_BLOCK] = cmd_heal_block,
    [X_GASTRO_ACID] = cmd_gastro_acid,
    [X_WORRY_SEED] = cmd_worry_seed,
    [X_POWER_TRICK] = cmd_power_trick,
    [X_POWER_SWAP] = cmd_power_swap,
    [X_GUARD_SWAP] = cmd_guard_swap,
    [X_HEART_SWAP] = cmd_heart_swap,
    [X_ACUPRESSURE] = cmd_acupressure,
    [X_PSYCHO_SHIFT] = cmd_psycho_shift,
    [X_PSYCHO_SHIFT_CURE] = cmd_psycho_shift_cure,
    [X_CAPTIVATE] = cmd_captivate,
    [X_TRICK_ROOM] = cmd_trick_room,
    [X_TAILWIND] = cmd_tailwind,
    [X_GRAVITY] = cmd_gravity,
    [X_GRAVITY_FALL] = cmd_gravity_fall,
    [X_LUCKY_CHANT] = cmd_lucky_chant,
    [X_STEALTH_ROCK] = cmd_stealth_rock,
    [X_TOXIC_SPIKES] = cmd_toxic_spikes,
    [X_DEFOG] = cmd_defog,
    [X_HALF_RECOIL] = cmd_half_recoil,
    [X_WAKE_UP_SLAP] = cmd_wake_up_slap,
    [X_WAKE_TARGET] = cmd_wake_target,
    [X_LAST_RESORT] = cmd_last_resort,
};

void colo_ws_extended(void)
{
    u32 pc = pc_get(), n = rd8(pc + 1);
    if (n >= X6_FIRST) { g6_command(pc, n); return; }   /* generations 5 and 6's moves' (host/gen6_moves.inc) */
    (commands[n] ? commands[n] : cmd_none)(pc);
}

/* ---- the port's battle text ----
 * A message group of its own (MSG_GROUP), as host/pokemonpacks.c adds the packs' names: the 0x10-byte header,
 * {key, offset} by key, then each text in UTF-16 with the game's controls ({0F} is FFFF 0F: the Pokemon acting's name,
 * and so on). A script prints one by its id, MSG(key). */
/* Platinum's text (its scripts' comments name each), as Colosseum words a side: Ally or Foe ({20} the user's side,
 * {43} the target's, {1E} the Pokemon a script is about) */
static const struct { u32 key; const char* text; } texts[] = {
    { BALL_NAME + 0, "DUSK BALL" }, { BALL_NAME + 1, "HEAL BALL" }, { BALL_NAME + 2, "QUICK BALL" }, { BALL_NAME + 3, "CHERISH BALL" },
    { BALL_DOC + 0, "Works better at night{00}or in caves." },
    { BALL_DOC + 1, "Restores HP and PP{00}and cures status{00}problems on capture." },
    { BALL_DOC + 2, "Works best on the{00}first turn of a battle." },
    { BALL_DOC + 3, "A special red BALL{00}for a treasured{00}catch." },
    { TM_UNAVAILABLE, "Enable this move's{00}generation to use it." },
#define TM(number, move, label) { TM_NAME + number - 51, "TM" #number }, { TM_DOC + number - 51, "Teaches{00}" label "." },
#include "tm_items.inc"
#undef TM
    { M_WOKE_UP, "{10} woke up!" },
    { M_TRICK_ROOM, "{0f} twisted{00}the dimensions!" },
    { M_TRICK_ROOM_RESTORED, "{0f} restored the{00}twisted dimensions!" },
    { M_TRICK_ROOM_ENDS, "The twisted dimensions{00}returned to normal!" },
    { M_TAILWIND, "The tailwind blew from{00}behind the {20} team!" },
    { M_TAILWIND_ENDS, "The {20} team's tailwind{00}petered out!" },
    { M_GRAVITY, "Gravity intensified!" },
    { M_GRAVITY_ENDS, "Gravity returned to normal!" },
    { M_AIRBORNE, "{1e} couldn't stay{00}airborne because of gravity!" },
    { M_LUCKY_CHANT, "The LUCKY CHANT shielded the {20}{00}team from critical hits!" },
    { M_LUCKY_CHANT_ENDS, "The {20} team's{00}LUCKY CHANT wore off!" },
    { M_STEALTH_ROCK, "Pointed stones float in the air{00}around the {43} team!" },
    { M_STEALTH_ROCK_HURTS, "Pointed stones dug into {1e}!" },
    { M_TOXIC_SPIKES, "Poison spikes were scattered all{00}around the {43} team's feet!" },
    { M_TOXIC_SPIKES_GONE, "The poison spikes disappeared from{00}around the {20} team's feet!" },
    { M_BLEW_AWAY, "{0f} blew away {0d}!" },
    { M_PREVENTS_POISONING, "{1e}'s {1c}{00}prevents poisoning!" },
    { M_MAGNET_RISE_EVADES, "{10} evades GROUND{00}moves with MAGNET RISE!" },
    { M_FELL_FOR_FEINT, "{10} fell for{00}the FEINT!" },
    { M_HEALING_WISH, "The healing wish{00}came true!" },
    { M_WENT_BACK, "{0f} went back{00}to {23}!" },
    { M_LUNAR_DANCE, "{1e} became cloaked{00}in mystical moonlight!" },
    { M_POISONED, "{1e} was poisoned!" },
    { M_BADLY_POISONED, "{1e} was badly poisoned!" },
    { M_AQUA_RING, "{0f} surrounded itself{00}with a veil of water!" },
    { M_AQUA_RING_HEALS, "AQUA RING restored{00}{0f}'s HP!" },
    { M_MAGNET_RISE, "{0f} levitated on{00}electromagnetism!" },
    { M_MAGNET_RISE_ENDS, "{0f}'s electromagnetism{00}wore off!" },
    { M_EMBARGO, "{10} can't use{00}items anymore!" },
    { M_EMBARGO_ENDS, "{0f} can use{00}items again!" },
    { M_HEAL_BLOCK, "{10} was prevented{00}from healing!" },
    { M_HEAL_BLOCK_ENDS, "{0f}'s HEAL BLOCK{00}wore off!" },
    { M_HEAL_BLOCKED, "{0f} was prevented from{00}healing due to HEAL BLOCK!" },
    { M_FAILED_TO_AFFECT, "It failed to affect{00}{10}!" },
    { M_ABILITY_SUPPRESSED, "{10}'s ability{00}was suppressed!" },
    { M_ACQUIRED, "{10} acquired{00}INSOMNIA!" },
    { M_POWER_TRICK, "{0f} switched its{00}ATTACK and DEFENSE!" },
    { M_POWER_SWAP, "{0f} switched all changes{00}to its ATTACK and SP. ATK{00}with the target!" },
    { M_GUARD_SWAP, "{0f} switched all changes{00}to its DEFENSE and SP. DEF{00}with the target!" },
    { M_HEART_SWAP, "{0f} switched stat changes{00}with the target!" },
    { M_MADE_INEFFECTIVE, "{10}'s {1c}{00}made {28} ineffective!" },
    { M_CANT_GRAVITY, "{11} can't use {28}{00}because of gravity!" },
    { M_CANT_HEAL_BLOCK, "{11} can't use {28}{00}because of HEAL BLOCK!" },
    { M_VANISHED, "{0f} vanished instantly!" },
    { M_BROKE_THROUGH, "It broke through {10}'s{00}protection!" },
    { M_HEAL_BLOCKED_TARGET, "{10} was prevented from{00}healing due to HEAL BLOCK!" },
    { M_MAGMA_TRAPPED, "{10} became trapped{00}by swirling magma!" },
    { M_SNOW_WARNING, "{1e}'s {1c}{00}whipped up a hailstorm!" },
    { M_MOLD_BREAKER, "{1e} has{00}{1c}!" },
    { M_PRESSURE, "{1e} is exerting{00}its {1c}!" },
    { M_SLOW_START, "{1e} can't get it{00}going because of its {1c}!" },
    { M_SLOW_START_END, "{1e} finally got{00}its act together!" },
    { M_FRISK, "{1e} frisked its{00}foe and found one {29}!" },
    { M_ANTICIPATION, "{1e}'s {1c} made{00}it shudder!" },
    { M_FOREWARN, "{1e}'s {1c}{00}alerted it to {0d}!" },
    { M_DOWNLOAD_ATK, "{1e}'s {1c}{00}raised its ATTACK!" },
    { M_DOWNLOAD_SPA, "{1e}'s {1c}{00}raised its SP. ATK!" },
    { M_RESTORED_BY_ABILITY, "{0f} restored HP{00}using its {1c}!" },
    { M_HURT_BY_ABILITY, "{0f} is hurt{00}by its {1c}!" },
    { M_LOST_HP_BY_ABILITY, "{0f} lost some HP{00}because of its {1c}!" },
    { M_RAISED_SPEED, "{10}'s {1b}{00}raised its SPEED!" },
    { M_BAD_DREAMS, "{0f} is tormented{00}by {1e}'s {1c}!" },
    { M_MAXED_ATTACK, "{10} maxed its{00}ATTACK with {1b}!" },
    { M_STEADFAST, "{0f}'s {1a}{00}raised its SPEED!" },
    { M_LIFE_ORB, "{0f} lost some{00}of its HP!" },
    { M_ITEM_HEALS, "{0f} restored a little{00}HP using its {29}!" },
    { M_ITEM_HURTS, "{0f} is hurt{00}by its {29}!" },
    { M_TOXIC_ORB, "{0f} was badly poisoned{00}by the {29}!" },
    { M_FLAME_ORB, "{0f} got a burn{00}from the {29}!" },
    { M_WEAKENED, "The {29} weakened{00}{28}'s power!" },
    { M_POWER_HERB, "{0f} became fully charged{00}due to its {29}!" },
    { M_HURT_BY_ITEM, "{0f} is hurt by{00}{10}'s {29}!" },
    { M_RESTORED_USING, "{10} restored its health{00}using its {29}!" },
    { M_CUSTAP, "{0f}'s {29}{00}let it move first!" },
    { M_MICLE, "{1e} boosted the accuracy of its{00}next move using its {29}!" },
    { M_FLUNG, "{0f} flung its {29}!" },
    { M_STOLE_AND_ATE, "{0f} stole and ate{00}its foe's {29}!" },
    { M_KNOT, "{1e}'s {29}{00}infatuated {0d}!" },
    { M_KNOT_OBLIVIOUS, "{0d}'s {0e} made{00}the {29} ineffective!" },
    { M_WORE_OFF, "{0f}'s stockpiled{00}effect wore off!" },
    { M_TAUNT_ENDS, "{0f}'s TAUNT wore off!" },
    { M_RECOIL, "{0f} is hit with recoil!" },
    /* the move window's category tag (host/movecategory.c), as Platinum's summary names them (in XD in its small font,
     * the size of the type pictures' words, so the tag is as wide as the type picture under it) */
#if COLO_XD
    { M_PHYSICAL, "{07:04}PHYSICAL" },
    { M_SPECIAL, "{07:04}SPECIAL" },
    { M_STATUS, "{07:04}STATUS" },
#else
    { M_PHYSICAL, "{07:03}PHYSICAL" },
    { M_SPECIAL, "{07:03}SPECIAL" },
    { M_STATUS, "{07:03}STATUS" },
#endif
    { M_NO_TARGET, "But there was no target..." },
    { M_CANT_ASSAULT_VEST, "{11} can't use {28}{00}because of the ASSAULT VEST!" },
    { M_WEAKNESS_POLICY, "The WEAKNESS POLICY sharply raised{00}{10}'s ATTACK and SP. ATK!" },
    { M_RAISED_SP_ATK, "{10}'s {1b}{00}raised its SP. ATK!" },
    { M_COND_TAUNT, "taunt" }, { M_COND_ENCORE, "encore" }, { M_COND_TORMENT, "torment" }, { M_COND_DISABLE, "disable" },
    { M_QUICK_CLAW, "{0f} can act faster than normal,{00}thanks to its {29}!" },
#include "gen4_abilities.h"
    G4_ITEM_TEXTS
    G6_ITEM_TEXTS
    G6_MEGA_ITEM_TEXTS
    G6_MEGA_MESSAGES
    G6_MEGA_NAME_TEXTS
    G6_Z_ITEM_TEXTS
    G7_ITEM_TEXTS
    G6_CAPSULE_TEXTS
    ABILITY_ITEM_MESSAGES
    G6_MINT_TEXTS
    MINT_MESSAGES
    G6_Z_MESSAGES
    G6_Z_NAME_TEXTS
    G6_MOVE_TEXTS
    G7_MOVE_TEXTS
    G6_ABILITY_TEXTS
    G6_ABILITY_MESSAGES
    G6_ITEM_MESSAGES
    { M_OOZE_SUPPRESSED, "{10}'s MAGIC GUARD suppressed{00}{0f}'s LIQUID OOZE!" },
};
static gptr msg_group, item_group;   /* the port's text, and its items' names and descriptions (their own font) */

/* The added abilities' descriptions, one line each (host/ability_docs.h): the summary's ability box in both games
 * holds the name and one line of the disc's widths, and the generated two-line ones ran past it */
#include "ability_docs.h"
#include "tm_docs.h"
static const struct { u32 key; const char* text; } short_docs[] = { SHORT_ABILITY_DOCS TM_DOCS };
static const char* text_of(u32 i)
{
    for (u32 k = 0; k < sizeof short_docs / sizeof short_docs[0]; k++)
        if (short_docs[k].key == texts[i].key) return short_docs[k].text;
    return texts[i].text;
}

/* the added items' names and descriptions (gen6_items.h G6_ITEM_NAME, G6_ITEM_DOC: 0x400 and 0x500 past their rows, or
 * 0x40000 and 0x50000 past a row from G6_LOW_ROWS on), and the Game Corner balls' and added TMs' (host/tmbag.h) */
static int item_text(u32 key)
{
    return (key >= 0x400 && key < 0x600) || (key >= TM_UNAVAILABLE && key < TM_DOC + TM_EXTRA) || key >> 16 == 4 || key >> 16 == 5;
}

/* one of the port's two groups: the items' texts (ITEM_GROUP), or the rest (MSG_GROUP) */
static gptr make_group(int items)
{
    extern gptr colo_low_alloc(u32 size);
    u32 all = sizeof texts / sizeof texts[0], n = 0, size = 0x10;
    /* by key, as the game looks a key up (a binary search) */
    u32 order[sizeof texts / sizeof texts[0]];
    for (u32 i = 0; i < all; i++) {
        if (item_text(texts[i].key) != items) continue;
        size += 8 + (u32)strlen(text_of(i)) * 2 + 2;
        u32 j = n++;
        for (; j > 0 && texts[order[j - 1]].key > texts[i].key; j--) order[j] = order[j - 1];
        order[j] = i;
    }
    gptr g = colo_low_alloc(size);
    wr16(g, items ? ITEM_GROUP : MSG_GROUP); wr16(g + 4, (u16)n);
    u32 at = 0x10 + n * 8;
    for (u32 k = 0; k < n; k++) {
        u32 i = order[k];
        wr32(g + 0x10 + k * 8, texts[i].key); wr32(g + 0x14 + k * 8, at);
        for (const char* c = text_of(i); *c; c++) {
            if (c[0] == '{' && c[1] && c[2] && (c[3] == '}' || c[3] == ':')) {   /* {XX}: a control; {XX:YY}, with its byte */
                char hex[3] = { c[1], c[2], 0 };
                wr8(g + at, 0xFF); wr8(g + at + 1, 0xFF); wr8(g + at + 2, (u8)strtoul(hex, NULL, 16));
                at += 3; c += 3;
                if (*c == ':' && c[1] && c[2] && c[3] == '}') {
                    char arg[3] = { c[1], c[2], 0 };
                    wr8(g + at, (u8)strtoul(arg, NULL, 16));
                    at += 1; c += 3;
                }
            } else {
                u32 u = (u8)*c;
                if ((u & 0xE0) == 0xC0 && c[1]) { u = (u & 0x1F) << 6 | ((u8)c[1] & 0x3F); c++; }   /* é, as UTF-8 */
                /* Smart quotes/apostrophes (3-byte UTF-8) as plain ASCII, which both games' fonts have */
                else if ((u & 0xF0) == 0xE0 && c[1] && c[2]) { u = (u & 0xF) << 12 | ((u8)c[1] & 0x3F) << 6 | ((u8)c[2] & 0x3F); c += 2; }
                if (u == 0x2018 || u == 0x2019) u = '\'';
                else if (u == 0x201C || u == 0x201D) u = '"';
                wr8(g + at, (u8)(u >> 8)); wr8(g + at + 1, (u8)u); at += 2;
            }
        }
        wr8(g + at, 0); wr8(g + at + 1, 0); at += 2;
    }
    return g;
}

/* the Ability Capsule (patch 0) or Ability Patch (1) (gen6_items.h, host/abilityitems.c): its number in this game, 0
 * while it is off (g6_item_on); and their messages (M_ABILITY_*) */
u32 colo_gen4_ability_item(int patch)
{
    const u32 item = patch ? G6_ABILITY_PATCH : G6_ABILITY_CAPSULE;
    return colo_gen4_rules() && g6_item_on(item) ? item + (GAME_NEW_ITEM - FIRST_NEW_ITEM) : 0;
}
u32 colo_gen4_ability_message(u32 which) { return MSG(M_ABILITY_ASK + which); }

/* The mints (gen6_items.h, host/mints.c), under any rules: the nature an item gives, -1 for one that isn't a mint; and
 * what using one says (M_MINT_CHANGED) */
s32 colo_gen4_mint_nature(u32 item)
{
    const u32 i = item - (G6_FIRST_MINT + (GAME_NEW_ITEM - FIRST_NEW_ITEM));
    return i < G6_MINTS ? g6_mint_natures[i] : -1;
}
/* whether an item is a mint: the bag's and the item code's checks of an item number let these past the game's count under
 * any rules (patches/series/943-mint-items.patch, series-xd/943-xd-mint-items.patch), and a chest's (host/storyedits.c) */
int colo_mint_item(u32 item) { return colo_gen4_mint_nature(item) >= 0; }
u32 colo_gen4_mint_message(void) { return MSG(M_MINT_CHANGED); }
/* the mints' numbers in this game, in their table's order, into out (room for `room`): how many */
u32 colo_gen4_mint_items(u16* out, u32 room)
{
    u32 n = 0;
    for (; n < G6_MINTS && n < room; n++) out[n] = (u16)(G6_FIRST_MINT + n + (GAME_NEW_ITEM - FIRST_NEW_ITEM));
    return n;
}

/* the text of category tag c (1 physical, 2 special, 3 status), 0 for none */
u32 colo_gen4_category_message(u32 c)
{
    return c == 1 ? MSG(M_PHYSICAL) : c == 2 ? MSG(M_SPECIAL) : c == 3 ? MSG(M_STATUS) : 0;
}

/* the items' texts join the game's groups in the font of the game's own item names (XD's is smaller than its battle
 * text's: an added item's name stood taller and lower than the others in a list), from the first time the game asks for
 * an item's row: its item table is there then (colo_gen4_item_row), and the names are read from rows */
void colo_gen4_item_join(void)
{
    extern gptr itemDataBiosGetPtr(u16 index);
    extern u32 itemDataBiosGetName(gptr data);
    static int joined, busy;
    if (joined || busy || !item_group) return;
    gptr system = rd32(A_MESSAGE_SYSTEM);
    if (!system) return;
    busy = 1;   /* (the Master Ball's row asks again) */
    const u32 name = itemDataBiosGetName(itemDataBiosGetPtr(1));   /* the Master Ball's */
    joined = colo_msg_group_join(rd32(system + MESSAGE_GROUPS), item_group, name, 1);
    busy = 0;
}

/* each pad read (colo_mechanics_sync): the port's text joins the game's message groups once there are some, in the
 * battle text's font */
void colo_gen4_ability_docs_check(void);
void colo_gen4_sync(void)
{
    extern gptr GSmsgOpen(gptr group);
    /* Expanded TM names also need this group under retail rules. */
    gptr system = rd32(A_MESSAGE_SYSTEM);
    if (!system || !rd32(system + MESSAGE_GROUPS)) return;
    if (!msg_group) { msg_group = make_group(0); item_group = make_group(1); }
    for (gptr g = rd32(system + MESSAGE_GROUPS); g; g = rd32(g + 8)) {
        if (g == msg_group || rd16(g) == MSG_GROUP) { colo_gen4_ability_docs_check(); return; }
        if (rd16(g) == 0) wr8(msg_group + 3, rd8(g + 3));
    }
    GSmsgOpen(msg_group);
}

/* The new abilities' descriptions measured against the room the game's own take (a test aid and a check): one line
 * no wider than the widest of the disc's 77 (GSmsgGetRect: the font's own glyph widths), as the summary's ability box
 * was made for them in both games. (A line's height isn't compared: XD's port text has a taller font than its own.)
 * Each new one that is wider or has a line break is logged; COLO_ABILITY_DOCS_LOG=1 logs every one. Once, as soon as
 * the game's font is there to measure with (each pad read, after colo_gen4_sync). */
static void ability_doc_text(u32 key, char* o, size_t n)
{
    extern gptr GSmsgGetGSchar(u32 key);
    gptr t = GSmsgGetGSchar(key);
    size_t k = 0;
    for (u32 i = 0; t && k + 2 < n; i += 2) {
        u16 c = rd16(t + i);
        if (!c) break;
        if (c == 0xFFFF) { o[k++] = '|'; i++; continue; }
        o[k++] = c < 0x80 ? (char)c : '?';
    }
    o[k] = 0;
}
void colo_gen4_ability_docs_check(void)
{
    extern s32 GSmsgGetRect(u32 key);
    extern u32 pokemonTokuseiDataBiosGetDoc(gptr data);
    static int done;
    if (done || !colo_gen4_rules() || !msg_group) return;
    int room_w = 0, room_h = 0, widest = 0;
    for (u32 a = 1; a < FIRST_NEW_ABILITY; a++) {
        gptr row = pokemonTokuseiDataBiosGetPtr(a);
        u32 key = row ? pokemonTokuseiDataBiosGetDoc(row) : 0;
        if (!key || !GSmsgGetGSchar(key)) continue;
        s32 rect = GSmsgGetRect(key);
        int w = (s16)((u32)rect >> 16) + 1, h = (s16)(rect & 0xFFFF);
        if (w > room_w) { room_w = w; widest = (int)a; }
        if (h > room_h) room_h = h;
    }
    if (room_w <= 32 || room_h <= 8) return;   /* (no font yet: everything measures 0) */
    int each = getenv("COLO_ABILITY_DOCS_LOG") && !strcmp(getenv("COLO_ABILITY_DOCS_LOG"), "1"), fit = 0, n = 0;
    for (u32 a = FIRST_NEW_ABILITY; a < ABILITY_END; a++) {
        gptr row = colo_gen4_ability_row((u16)a);
        u32 key = row ? rd32(row + 8) : 0;
        if (!key || !GSmsgGetGSchar(key)) continue;
        s32 rect = GSmsgGetRect(key);
        int w = (s16)((u32)rect >> 16) + 1, h = (s16)(rect & 0xFFFF);
        char text[256];
        ability_doc_text(key, text, sizeof text);
        int fits = w <= room_w && !strchr(text, '|');
        n++; fit += fits;
        if (each || !fits) {
            colo_log("ability descriptions: ability %u %s %dx%d (room %dx%d): %s\n", a, fits ? "fits" : "DOES NOT FIT", w, h, room_w, room_h, text);
        }
    }
    if (!n) return;   /* (the port's text isn't among the game's messages yet) */
    done = 1;
    colo_log("ability descriptions: %d of %d new ones fit the game's own room, %dx%d (ability %d's)\n", fit, n, room_w, room_h, widest);
}

/* An ability whose description message the game's text hasn't (GSmsgGetGSchar 0: "_msgGetSize() failed"), as a disc
 * whose ability table was changed has (player reports f6441132 and 63916297, Dec 9-10: XD's EEVEE item picker in
 * Gateon Port read the text at address 0). XD's boxes that show one (series-xd/860: the picker, the summary, the
 * Strategy Memo) leave it blank and say so here, once for each ability. */
void colo_ability_text_missing(u32 ability, u32 key)
{
    static u8 said[256 / 8];
    ability &= 0xFF;
    if (said[ability / 8] >> (ability % 8) & 1) return;
    said[ability / 8] |= (u8)(1u << (ability % 8));
    colo_log("ability descriptions: ability %u's description, message %x, isn't in the game's text: its box is left blank\n", ability, key);
}

#if COLO_XD
/* Test aid (COLO_MECHANICS_LOG=1): each hit's damage as it stands after the random roll (fightSeqDamageLoss, with the
 * game's rules or Generation 4's), with what it was worked out from, one "damage:" line each, for checking against the
 * formulas by hand or with a script */
void colo_xd_damage_log(u32 randomize)
{
    if (!logging() || randomize != 1) return;
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    if (!attacker || !defender) return;
    gptr side = fightTargetGetPtrAsNowFightType(2, defender);
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker);
    Battler a, d;
    read_battler(attacker, &a);
    read_battler(defender, &d);
    u32 type = wazaGetStatus(waza, 0, 0x30, 0) & 0xFFFF, power = wazaGetStatus(waza, 0, 0x2F, 0) & 0xFFFF;
    colo_log("damage: rules %u move %u type %u power %u row %u cat %u crit %u mul %u dmg %u weather %u screens %u%u doubles %u range %u defenders %u"
             " | a %u L%u ab %u item %u/%u hold %u types %u/%u hp %u/%u burn %u normal %u atk %u spa %u st %d/%d"
             " | d %u ab %u item %u/%u hold %u types %u/%u hp %u/%u def %u spd %u st %d/%d\n",
             colo_mechanics_generation(), move, type, power, wazaGetStatus(0, move, 7, 0) & 0xFFFF,
             colo_move_category(move, type) & 0xFF, wazaGetStatus(waza, 0, 0x2B, 0) & 0xFF, wazaGetStatus(waza, 0, 0x2C, 0) & 0xFF,
             wazaGetStatus(waza, 0, 0x2D, 0), weather_now(), fightSideIsJoutaiDataId(side, J_REFLECT) == 1,
             fightSideIsJoutaiDataId(side, J_LIGHT_SCREEN) == 1, (fightFloorGetStatus(0, 0, 0x19, 0) & 0xFFFF) >= 2,
             wazaGetStatus(0, move, 5, 0) & 0xFF, fightFloorGetValidFightOutPokemonCount(0, 1, defender, 0),
             a.species, a.level, a.ability, fightOutPokemonGetSoubiItemSoubiDataId(attacker) & 0xFFFF, figthOutPokemonGetSoubiItemBuff(attacker),
             a.hold, a.types[0], a.types[1], a.hp, a.max_hp, has_joutai(attacker, J_BURN), !a.status, a.atk, a.spa, a.stage_atk, a.stage_spa,
             d.species, d.ability, fightOutPokemonGetSoubiItemSoubiDataId(defender) & 0xFFFF, figthOutPokemonGetSoubiItemBuff(defender),
             d.hold, d.types[0], d.types[1], d.hp, d.max_hp, d.def, d.spd, d.stage_def, d.stage_spd);
}
#endif

/* ---- generation 6's mechanics the game's own code asks about (patches/series/76-gen6-rules.patch) ---- */
/* Electric types can't be paralyzed (M_ELECTRIC_PARALYSIS) */
int colo_gen6_electric_paralysis(void) { return colo_gen4_rules() && colo_mechanic(M_ELECTRIC_PARALYSIS); }
/* the script that says a status move doesn't affect its target (the game's words) */
gptr colo_gen6_doesnt_affect(void)
{
    static gptr script;
    build_scripts();
    if (!script) { gptr start = ws_begin(); build_say(GM_DOESNT_AFFECT); script = ws_end(start); }
    return script;
}
/* Protect, Detect and Endure in a row (wsCmd77): generation 6's chance is a third each time (Showdown's stall counter,
 * 3 to 729), where the game's (and generation 4's) halves, from its table; `uses` is how many in a row worked */
u32 colo_gen6_protect_rate(u32 uses, u32 rate)
{
    static const u16 thirds[7] = { 0xFFFF, 21845, 7282, 2427, 809, 270, 90 };
    if (!colo_gen4_rules() || !colo_mechanic(M_PROTECT)) return rate;
    return thirds[uses > 6 ? 6 : uses];
}
u32 colo_gen6_protect_most(void) { return colo_gen4_rules() && colo_mechanic(M_PROTECT) ? 6 : 3; }
/* a move that hits two to five times (wsCmd8D): generation 5 and 6's count (M_MULTI_HIT), Showdown's sample of
 * [2 x7, 3 x7, 4 x3, 5 x3]; 0 for the game's own */
u32 colo_gen6_multi_hit(void)
{
    if (!colo_gen4_rules() || !colo_mechanic(M_MULTI_HIT)) return 0;
    u32 r = GSrand() % 20;
    return r < 7 ? 2 : r < 14 ? 3 : r < 17 ? 4 : 5;
}
/* Whether the move being used gets past `side`'s Safeguard or Mist: generation 6's Infiltrator (M_ABILITIES), the foe's
 * (Showdown's infiltrates). The game asks where those stop a status or a stat drop (series 270, XD 421) */
int colo_gen6_infiltrated(gptr side)
{
    if (!colo_gen4_rules() || !colo_mechanic(M_ABILITIES) || !g4.mover || g4.ended || !side) return 0;
    if (fightOutPokemonGetTokuseiDataId(g4.mover) != AB6_INFILTRATOR) return 0;
    int own = side_of_out(g4.mover);
    return own >= 0 && side_ptr(own) != side;
}
/* A substitute while a sound move is used (M_SOUND_SUBSTITUTE: generation 6's sound moves hit through it, Showdown's
 * bypasssub): the game's damage to a substitute and its block of an added effect pass by it for the move's targets
 * (patches/series/76-gen6-rules.patch) */
int colo_gen6_sound_passes(gptr target)
{
    if (!colo_gen4_rules() || !g4.mover || g4.ended || target == g4.mover) return 0;
    if (fightOutPokemonGetTokuseiDataId(g4.mover) == AB6_INFILTRATOR) return 1;   /* (generation 6's Infiltrator) */
    u32 move = fightOutPokemonGetUseWazaDataId(g4.mover) & 0xFFFF;
    /* generations 5 and 6's own that hit through it (Hyperspace Hole, Hyperspace Fury: Showdown's bypasssub) */
    if (colo_mechanic(M_MOVES) && g6_new_move(move) && (g6_any_flags(move) & G6O_BYPASSSUB)) return 1;
    if (!colo_mechanic(M_SOUND_SUBSTITUTE)) return 0;
    return (move_flags(move) & FLAG_SOUND) != 0;
}
/* A powder or spore move's status on a Grass type (M_POWDER: Showdown's powder flag, its moves the game has: Poison
 * Powder, Stun Spore, Sleep Powder, Spore, Cotton Spore): generation 6's doesn't affect it */
int colo_gen6_powder_blocks(gptr target, gptr user)
{
    static const u16 powder[] = { 77, 78, 79, 147, 178 };
    if (!colo_gen4_rules() || !colo_mechanic(M_POWDER) || !target || !user) return 0;
    u32 move = fightOutPokemonGetUseWazaDataId(user) & 0xFFFF;
    int is_powder = 0;
    for (u32 i = 0; i < sizeof powder / sizeof powder[0]; i++) is_powder |= powder[i] == move;
    is_powder |= (g6_any_flags(move) & G6O_POWDER) != 0;   /* (Showdown's powder flag, every move's) */
    if (!is_powder) return 0;
    Battler b; read_battler(target, &b);
    return has_type(&b, TYPE_GRASS);
}
/* Sturdy (M_ABILITIES: generation 5 and 6's, Showdown's onDamage): at full HP, a move's hit that would make its holder
 * faint leaves it 1 HP, said as the game's Endure says it ("endured the hit!": the move's condition 0x46); Mold
 * Breaker gets through, and a substitute takes the hit as ever. 1 when it held (fightApplyDamageVariance,
 * patches/series/76-gen6-rules.patch) */
int colo_gen6_sturdy(gptr waza, gptr defender, s32 damage)
{
    if (!colo_gen4_rules() || !colo_mechanic(M_ABILITIES) || !waza || !defender || damage <= 0 || substitute(defender)) return 0;
    Battler a, d; read_battler(fightTargetGetPtrAsNowFightType(0x11, 0), &a); read_battler(defender, &d);
    if (!ignorable(&a, &d, AB_STURDY) || !d.hp || d.hp != d.max_hp || (u32)damage < d.hp) return 0;
    wazaSetStatus(waza, 0, 0x2D, 0, d.hp - 1);
    /* Multi-hit moves (Effect 29 DoubleSlap/Double Kick/Twineedle/Water Shuriken and Effect 104 Triple Kick) break out
     * of their hit loop when waza condition 0x46 is set. Sturdy only holds from full HP, so when more hits remain
     * (kaisuu > 1), leave 0x46 unset and show "endured the hit!" once this hit's HP bar finishes dropping
     * (colo_gen6_sturdy_after_hp in WS_HP_DEC_WAIT), allowing subsequent hits to continue and KO. */
    u32 hits_left = wazaGetStatus(waza, 0, 0x31, 0) & 0xFF;
    if (hits_left > 1) {
        g4.sturdy_multi = defender;
    } else if ((fightWazaCheckWriteJoutaiDataId(waza, 0x46) & 0xFF) == 2) {
        fightWazaWriteJoutaiDataId(waza, 0x46, 0);
    }
    if (logging()) colo_log("gen6: Sturdy holds at 1 HP%s\n", hits_left > 1 ? " (multi-hit)" : "");
    return 1;
}
void colo_gen6_sturdy_after_hp(gptr target)
{
    if (!g4.sturdy_multi || g4.sturdy_multi != target) return;
    g4.sturdy_multi = 0;
    build_scripts();
    run(s_sturdy_endured);
}
/* Stench (M_ABILITIES: generation 5 and 6's, Showdown's onModifyMove): a damaging move without a flinch chance of its
 * own (the moves' King's Rock flag, as the launcher writes it) may make its target flinch, one time in ten, as King's
 * Rock does, and not on top of King's Rock or Razor Fang. The hold effect the game's _wsSoubiItemAfterDamage takes:
 * King's Rock's (0x1E), its chance then 10, else the holder's own (patches/series/77-gen6-stench-mental-herb.patch).
 * (A value, not through a pointer: the game's locals are in its own memory, big-endian.) */
enum { AB_STENCH = 1, HOLD_KINGS_ROCK = 0x1E };
u32 colo_gen6_stench(gptr attacker, u32 hold)
{
    if (!colo_gen4_rules() || !colo_mechanic(M_ABILITIES) || !attacker || hold == HOLD_KINGS_ROCK) return hold;
    Battler a; read_battler(attacker, &a);
    if (a.ability != AB_STENCH || a.hold == G4_SOMETIMES_FLINCH) return hold;
    return HOLD_KINGS_ROCK;
}
/* Mental Herb (M_ITEMS: generation 5 and 6's, Showdown's): besides infatuation, which the game's own item check cures,
 * it cures Taunt (0x30), Encore (0x2A), Torment (0x1B) and Disable (0x29), all it finds at once (Heal Block, the port's
 * own, has no condition name for the game's message, so it stays). The first of those it cured, for the game's
 * message to name (its condition's name), else 0 (the game's item checks) */
u32 colo_gen6_mental_herb(gptr out)
{
    static const u8 cures[] = { 0x30, 0x2A, 0x1B, 0x29 };
    if (!colo_gen4_rules() || !colo_mechanic(M_ITEMS) || !out) return 0;
    u32 first = 0;
    for (u32 i = 0; i < sizeof cures; i++) if (has_joutai(out, cures[i])) { end_joutai(out, cures[i]); if (!first) first = cures[i]; }
    if (first && logging()) colo_log("gen6: Mental Herb cures 0x%X\n", first);
    return first;
}
/* The name of a condition generation 6's Mental Herb cured, for its message ("cured its taunt problem!"), as the game
 * names infatuation ("love"): the game's conditions 0x30, 0x2A, 0x1B and 0x29 have none of their own. 0 for another */
gptr colo_gen6_condition_name(u32 joutai)
{
    build_scripts();
    u32 m = joutai == 0x30 ? M_COND_TAUNT : joutai == 0x2A ? M_COND_ENCORE : joutai == 0x1B ? M_COND_TORMENT : joutai == 0x29 ? M_COND_DISABLE : 0;
    return m ? GSmsgGetGSchar(MSG(m)) : 0;
}

#include "gen6_moves.inc"   /* generations 5 and 6's moves */
#include "gen6_abilities.inc"   /* and abilities */
#include "gen6_items.inc"   /* and held items */
#include "gen6_mega.inc"   /* and Mega Evolution, Primal Reversion */
#include "gen6_zmove.inc"   /* and Z-Moves */
#include "gen7_moves.inc"   /* generation 7's moves */
#include "gen7_abilities.inc"   /* and abilities */
#include "gen7_items.inc"   /* and held items */

#include "trainer_ai.inc"
