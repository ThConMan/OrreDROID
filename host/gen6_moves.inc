/* ---- generations 5 and 6's moves (468 to 621 by their own numbers), for both games ----
 * Included by host/gen4.c, whose scripts, commands and damage these use. Pokemon Showdown is the reference: what each
 * move does is its generation 6 data (host/gen6_moves_data.h, tools/gen6/make_moves.js: its added effects, stat
 * changes, drain, recoil, hits, critical hits and the stats it goes by) and, for what that data can't say, its code
 * (data/moves.ts's callbacks, written here by move). The launcher gives each its own effect, 300 + its number past 468
 * in Colosseum's numbers (src/generations/gen6-colosseum.json; XD's are 4 past: host/xd/packs.c), and a row copied from
 * an older move for its animation.
 *
 * A move of Showdown's data alone gets a script made from it (g6_build): a hit with its added effects after, or a
 * status move that changes stats. One whose code does more gets a builder of its own (g6_builders[]), and the damage,
 * power, critical hit, accuracy and type chart ask g6_* here for what a move changes there. */

#include "gen6_weights.h"

enum { EFFECT_G6_FIRST = GAME_EFFECTS + 86, EFFECT_G6_COUNT = G6_LAST_MOVE - G6_FIRST_MOVE + 1 };   /* (300 in Colosseum's numbers) */
#define G6MOVE(n) ((u32)(n) + NEW_MOVE)   /* a move's number in the game, by its own */

/* a move's own number (the National one) from the game's */
static u32 g6_national(u32 move)
{
    move &= 0xFFFF;
#if COLO_XD
    move = colo_rules_move(move);
#endif
    return move >= 358 ? move - 3 : move;
}
static const G6Move* g6_data(u32 move)
{
    u32 n = g6_national(move);
    return n >= G6_FIRST_MOVE && n <= G6_LAST_MOVE ? &g6_moves[n - G6_FIRST_MOVE] : 0;
}
static u32 g6_flags(u32 move) { const G6Move* m = g6_data(move); return m ? m->flags : 0; }
static int g6_new_move(u32 move) { return g6_data(move) != 0; }
static int g6_hits_defense(u32 move) { return (g6_flags(move) & G6F_DEF_STAT) != 0; }
static int g6_drains_three_quarters(u32 move) { const G6Move* m = g6_data(move); return m && m->drain_n && m->drain_n * 4 == m->drain_d * 3; }
static int g6_effect_thaws(u32 effect)
{
    return effect >= EFFECT_G6_FIRST && effect < EFFECT_G6_FIRST + EFFECT_G6_COUNT && (g6_moves[effect - EFFECT_G6_FIRST].flags & G6F_DEFROST);
}

/* the moves by their own numbers that code here names */
enum { N_WIDE_GUARD = 469, N_GUARD_SPLIT, N_POWER_SPLIT, N_WONDER_ROOM, N_PSYSHOCK, N_VENOSHOCK, N_AUTOTOMIZE, N_RAGE_POWDER,
       N_TELEKINESIS, N_MAGIC_ROOM, N_SMACK_DOWN, N_STORM_THROW, N_FLAME_BURST, N_SLUDGE_WAVE, N_QUIVER_DANCE, N_HEAVY_SLAM,
       N_SYNCHRONOISE, N_ELECTRO_BALL, N_SOAK, N_FLAME_CHARGE, N_COIL, N_LOW_SWEEP, N_ACID_SPRAY, N_FOUL_PLAY, N_SIMPLE_BEAM,
       N_ENTRAINMENT, N_AFTER_YOU, N_ROUND, N_ECHOED_VOICE, N_CHIP_AWAY, N_CLEAR_SMOG, N_STORED_POWER, N_QUICK_GUARD,
       N_ALLY_SWITCH, N_SCALD, N_SHELL_SMASH, N_HEAL_PULSE, N_HEX, N_SKY_DROP, N_SHIFT_GEAR, N_CIRCLE_THROW, N_INCINERATE,
       N_QUASH, N_ACROBATICS, N_REFLECT_TYPE, N_RETALIATE, N_FINAL_GAMBIT, N_BESTOW, N_INFERNO, N_WATER_PLEDGE, N_FIRE_PLEDGE,
       N_GRASS_PLEDGE, N_VOLT_SWITCH, N_STRUGGLE_BUG, N_BULLDOZE, N_FROST_BREATH, N_DRAGON_TAIL, N_WORK_UP, N_ELECTROWEB,
       N_WILD_CHARGE, N_DRILL_RUN, N_DUAL_CHOP, N_HEART_STAMP, N_HORN_LEECH, N_SACRED_SWORD, N_RAZOR_SHELL, N_HEAT_CRASH,
       N_LEAF_TORNADO, N_STEAMROLLER, N_COTTON_GUARD, N_NIGHT_DAZE, N_PSYSTRIKE, N_TAIL_SLAP, N_HURRICANE, N_HEAD_CHARGE,
       N_GEAR_GRIND, N_SEARING_SHOT, N_TECHNO_BLAST, N_RELIC_SONG, N_SECRET_SWORD, N_GLACIATE, N_BOLT_STRIKE, N_BLUE_FLARE,
       N_FIERY_DANCE, N_FREEZE_SHOCK, N_ICE_BURN, N_SNARL, N_ICICLE_CRASH, N_V_CREATE, N_FUSION_FLARE, N_FUSION_BOLT,
       N_FLYING_PRESS, N_MAT_BLOCK, N_BELCH, N_ROTOTILLER, N_STICKY_WEB, N_FELL_STINGER, N_PHANTOM_FORCE, N_TRICK_OR_TREAT,
       N_NOBLE_ROAR, N_ION_DELUGE, N_PARABOLIC_CHARGE, N_FORESTS_CURSE, N_PETAL_BLIZZARD, N_FREEZE_DRY, N_DISARMING_VOICE,
       N_PARTING_SHOT, N_TOPSY_TURVY, N_DRAINING_KISS, N_CRAFTY_SHIELD, N_FLOWER_SHIELD, N_GRASSY_TERRAIN, N_MISTY_TERRAIN,
       N_ELECTRIFY, N_PLAY_ROUGH, N_FAIRY_WIND, N_MOONBLAST, N_BOOMBURST, N_FAIRY_LOCK, N_KINGS_SHIELD, N_PLAY_NICE, N_CONFIDE,
       N_DIAMOND_STORM, N_STEAM_ERUPTION, N_HYPERSPACE_HOLE, N_WATER_SHURIKEN, N_MYSTICAL_FIRE, N_SPIKY_SHIELD,
       N_AROMATIC_MIST, N_EERIE_IMPULSE, N_VENOM_DRENCH, N_POWDER, N_GEOMANCY, N_MAGNETIC_FLUX, N_HAPPY_HOUR,
       N_ELECTRIC_TERRAIN, N_DAZZLING_GLEAM, N_CELEBRATE, N_HOLD_HANDS, N_BABY_DOLL_EYES, N_NUZZLE, N_HOLD_BACK,
       N_INFESTATION, N_POWER_UP_PUNCH, N_OBLIVION_WING, N_THOUSAND_ARROWS, N_THOUSAND_WAVES, N_LANDS_WRATH,
       N_LIGHT_OF_RUIN, N_ORIGIN_PULSE, N_PRECIPICE_BLADES, N_DRAGON_ASCENT, N_HYPERSPACE_FURY };
enum { N_HONE_CLAWS = 468 };
static int g6_hits_floating(u32 move) { return colo_mechanic(M_MOVES) && g6_national(move) == N_THOUSAND_ARROWS; }
static void ws_sub_blocked(u32 label);
static u32 g6_ability_of(gptr out);
/* Mega Evolution's (host/gen6_mega.inc) */
static void g6m_battler(gptr out, Battler* b);
static u32 g6m_weight(gptr out, u32 weight);
static gptr g6m_cant_use(gptr out, u32 move);
static u32 g6m_effectiveness(const Battler* d, u32 move, u32 type, u32 e);
static void g6m_turn_over(void);
static void g6m_build_scripts(void);
static void g6z_build_scripts(void);
static gptr g6z_script(gptr out, u32 move);
static void g6z_move_starts(gptr attacker, u32 move);
static void g6z_after_hit(gptr attacker, gptr defender);
static void x6_branch(u32 pc, int taken);
/* generation 7's (host/gen7_moves.inc) */
static void g7_install_builders(void);
static gptr g7_say(u32 key);
static void g7_build_scripts(void);
static void g7_command(u32 pc);
static u32 g7_power(gptr attacker, gptr defender, u32 n, u32 power);
static u32 g7_type(gptr attacker, u32 move, u32 type);
static gptr g7_cant_use(gptr out, u32 move);
static void g7_move_starts(gptr attacker, u32 move);
static void g7_move_ends(gptr attacker, gptr defender, int stopped_by_shield, u32 move);
static void g7_turn_over(void);
static void g7_turn_end_field(void);
static void g7_turn_end_battler(gptr out);
static void g7_battle_start(void);
static void g7a_battle_start(void);
static u32 g7a_type(gptr attacker, u32 move, u32 type);
static int g7a_status_immune(gptr target, u32 status);
static void g7a_hp_set(gptr target, s32 hp, s32 to);

/* the battle state of generations 5 and 6 the game has no room for (cleared as a battle starts, with g4's) */
typedef struct {
    u8 active, helping_hand;
    u16 move;
    gptr user_out, user_pokemon;
    Battler user_snap;
} G6Future;
typedef struct {
    gptr out;
    u8 smacked_down;   /* Smack Down, Thousand Arrows: grounded until it leaves */
    u8 telekinesis;    /* turns of Telekinesis left */
    u8 third_type;     /* Trick-or-Treat's Ghost, Forest's Curse's Grass (+1: 0 is none) */
    u8 lost_weight;    /* Autotomize's 100 kg, in uses */
    u8 powder, electrify, quashed, after_you;   /* this turn */
    u8 rage_powder;    /* this turn: its Follow Me is Rage Powder's (powder: not for Grass types, Overcoat, Goggles) */
    u8 echoed;         /* (unused per Pokemon) */
    u8 thousand_waves; /* it can't switch out (Thousand Waves) */
    u8 protect_kind;   /* this turn: King's Shield 1, Spiky Shield 2 */
    u16 split_atk, split_spa, split_def, split_spd;   /* Power Split's and Guard Split's (0: none) */
    u8 band;           /* bound by a Binding Band's holder (a sixth a turn) */
    u8 form;           /* in its battle form: Aegislash's Blade, Darmanitan's Zen Mode, Meloetta's Pirouette */
    u8 form_shown;     /* the form its model shows (the game's Castform check makes it again: g6_form_model_change) */
    gptr sky_drop_target, sky_dropped_by;   /* Sky Drop: the one lifted, or who lifted this one */
    u16 consumed_item; u8 consumed_this_turn;   /* Pickup: item consumed by this battler this turn */
    u16 wish_hp;       /* Wish (Gen 5+): half the wisher's max HP, kept across switches in this slot */
    G6Future future;   /* Future Sight / Doom Desire (Gen 5+): calculated when it lands, kept across switches */
    gptr illusion_of, illusion;   /* Illusion: the Pokemon it was chosen for, and the one it looks like (0: none, or seen through) */
    u8 illusion_seen;             /* Illusion seen through, its model not made again yet */
    u8 mega_armed;     /* its player switched Mega Evolution on in the move window (host/gen6_mega.inc) */
    u8 mega_wanted;    /* it Mega Evolves this turn, before the first move */
    u8 mega_put;       /* its form's types and ability are put on it since it came out */
    u8 z_armed, z_wanted, z_follow;   /* Z-Moves (host/gen6_zmove.inc): its player's switch, this turn's, a Z-Power's center of attention */
    /* generation 7's (host/gen7_moves.inc) */
    u8 laser_focus, throat_chop;  /* turns left */
    u8 turns_out;                 /* the turns' ends it has seen since it came out (First Impression) */
    u16 speed_swap;               /* its Speed stat after Speed Swap (0: its own) */
    u8 last_failed;               /* its last move failed (Stomping Tantrum) */
    u8 heating, shell_trap, shell_hit;   /* this turn: Beak Blast's heated beak, a set Shell Trap, and a physical hit on it */
    u8 crossed_half;              /* a hit took its HP from above half to half or less (Berserk, Emergency Exit) */
    u16 last_move; u8 last_landed;   /* the last move it used since it came out, and whether it worked (Destiny Bond) */
} G6Volatile;
static struct {
    G6Volatile b[SLOTS];
    u8 wonder_room, magic_room;   /* turns left */
    u8 terrain, terrain_turns;    /* G6_TERRAIN_*, turns left */
    u8 ion_deluge, fairy_lock;
    u8 sticky_web[2], wide_guard[2], quick_guard[2], mat_block[2], crafty_shield[2];
    u8 fainted_last_turn[2], fainted_this_turn[2];   /* Retaliate */
    u8 echoed_turns, echoed_this_turn;                /* Echoed Voice: the turns in a row it has been used (Showdown's field condition) */
    u8 ate_boost;     /* this move's type is Pixilate's or Refrigerate's (1: their power), or Galvanize's (2) */
    u8 alchemy_seen[SLOTS];   /* Power of Alchemy: the Pokemon in each slot has fainted, and its partner has looked */
    u8 gem_used;      /* this move has a Normal Gem's power */
    u8 round_used[2], round_before;   /* Round has been used this turn on each side; by the user's side before this use */
    u16 last_this_turn;   /* the move last used this turn */
    u16 move_before;      /* the move used before the one being used, this turn (Fusion Flare and Fusion Bolt: Showdown's lastMoveThisTurn) */
    u32 turn_seen;
    u8 ally_swapped[2];   /* Ally Switch: whether the two slots on each side are swapped */
    u8 rainbow[2], sea_of_fire[2], swamp[2];   /* Pledge side conditions (4 turns) */
    u8 pledge_pending[2]; u16 pledge_move[2]; gptr pledge_user[2];   /* partner waiting for a Pledge combo this turn */
    u8 pledge_combo_now;  /* 1 Water/Rainbow, 2 Fire/Sea of Fire, 3 Grass/Swamp while the combined Pledge runs */
    u8 no_pickup;         /* Air Balloon popped: Symbiosis yes, Pickup no */
    u8 beat_up_done;      /* Gen 5+ Beat Up already calculated its full damage */
    u8 sky_drop_turn1;    /* Sky Drop's Turn 1 (no contact for King's/Spiky Shield) */
    gptr sky_drop_freed_pending;   /* lifted target freed when its lifter fainted mid-move */
    u8 pivoting, pivot_stopped;    /* U-turn's hit's items running; a Red Card or Eject Button keeps its user in */
    /* each Pokemon's own, for the whole battle, out or not (Showdown's pokemon.ateBerry and lastItem) */
    struct G6Mon { gptr pokemon; u16 entry, last_berry; u8 ate_berry, pouch_done, mega; } mon[12];   /* (mega: its form, host/gen6_mega.inc) */
    u8 not_eating;        /* an item used up but not eaten (Fling's, Natural Gift's) */
    u8 mud_sport, water_sport;   /* generation 6's: the field's, turns left (5), whoever used it out or not */
    /* Mega Evolution (host/gen6_mega.inc): the trainers whose it has been, the turn its pass ran, the extreme weather
     * (X6_*) and the one whose ability holds it */
    gptr mega_trainer[4]; u8 nmega_trainers; u32 mega_turn;
    gptr z_trainer[4]; u8 nz_trainers;   /* the trainers whose Z-Move has been */
    u8 extreme, winds_weakened; gptr extreme_source;
} g6;
typedef struct G6Mon G6Mon;
static int g6_sport(int water) { return water ? g6.water_sport != 0 : g6.mud_sport != 0; }
/* Which Pokemon a battle Pokemon is: the slot's Pokemon is the slot's own (the game swaps the Pokemon that comes out
 * into it: fightPokemonBiosSwap), but its FightPokemon keeps the party Pokemon it is a copy of (its first word, XD's
 * motoPokemon; its copy follows) and its entry in the battle (FightPokemon 0xCE), which the swap carries too */
static gptr g6_mon_of(gptr copy, u16* entry)
{
    gptr fp = copy ? copy - 4 : 0;   /* (the copy is the FightPokemon's +4) */
    if (entry) *entry = fp ? (u16)(pokemonGetStatus(fp, 0, 0xCE, 0) & 0xFFFF) : 0xFFFF;
    gptr own = fp ? rd32(fp) : 0;
    return own ? own : copy;
}
static G6Mon* g6mon_of_copy(gptr copy, int make)
{
    if (!copy) return NULL;
    u16 entry; gptr p = g6_mon_of(copy, &entry);
    for (int i = 0; i < 12; i++) if (g6.mon[i].pokemon == p && g6.mon[i].entry == entry) return &g6.mon[i];
    for (int i = 0; make && i < 12; i++) if (!g6.mon[i].pokemon) { memset(&g6.mon[i], 0, sizeof g6.mon[i]); g6.mon[i].pokemon = p; g6.mon[i].entry = entry; return &g6.mon[i]; }
    return NULL;
}
static G6Mon* g6mon(gptr out) { return g6mon_of_copy(out ? fightOutPokemonGetPokemonPtr(out) : 0, 1); }
enum { G6_TERRAIN_NONE, G6_TERRAIN_ELECTRIC, G6_TERRAIN_GRASSY, G6_TERRAIN_MISTY, G6_TERRAIN_PSYCHIC /* (generation 7's: Genesis Supernova's, host/gen6_zmove.inc) */ };

static G6Volatile* g6vol(gptr out)
{
    if (!out) return NULL;
    for (int i = 0; i < SLOTS; i++) if (g6.b[i].out == out) return &g6.b[i];
    for (int i = 0; i < SLOTS; i++) if (!g6.b[i].out) { memset(&g6.b[i], 0, sizeof g6.b[i]); g6.b[i].out = out; return &g6.b[i]; }
    return NULL;
}
static void g6a_battle_start(void);
static void g6_battle_start(void) { memset(&g6, 0, sizeof g6); g6a_battle_start(); g7_battle_start(); g7a_battle_start(); }
static void g6_sky_drop_free(gptr out, int say);
/* another Pokemon has come out in this one's place: what was its own goes, slot-bound Wish and Future Sight stay */
static void g6_switched_in(gptr out)
{
    G6Volatile* v = g6vol(out);
    if (!v) return;
    if (v->sky_drop_target || v->sky_dropped_by) g6_sky_drop_free(out, 0);
    /* if the outgoing Pokemon had a pending Future Sight / Doom Desire, it is no longer active on the field */
    for (int i = 0; i < SLOTS; i++) if (g6.b[i].future.active && g6.b[i].future.user_out == out) g6.b[i].future.user_out = 0;
    u16 wish_hp = v->wish_hp;
    G6Future future = v->future;
    memset(v, 0, sizeof *v);
    v->out = out;
    v->wish_hp = wish_hp;
    v->future = future;
}

/* ---- the game's added effects, by Showdown's status, volatile and boosts (MOVE_EFFECT_*) ---- */
static const u8 g6_status_effect[7] = { 0, 1 /* sleep */, 2 /* poison */, 3 /* burn */, 4 /* freeze */, 5 /* paralysis */, 6 /* bad poison */ };
static u32 g6_boost_effect(u32 stat, int amount)
{
    if (amount == 1) return 0x0F + stat - 1;
    if (amount == -1) return 0x16 + stat - 1;
    if (amount >= 2) return 0x27 + stat - 1;
    return 0x2E + stat - 1;
}

/* a stat change by a script, as the game's Swords Dance and Growl make theirs (statbuffchange): `amount` stages of
 * `stat` (1 to 7: Attack, Defense, Speed, Sp. Atk, Sp. Def, accuracy, evasion) to the user or the target; "won't go
 * any higher" said without the animation; nothing when it can't change at all (Clear Body, Mist: the game says why) */
static void ws_g6_stat(int user, u32 stat, int amount, u32 skip, u32 say)
{
    u32 size = amount < 0 ? (u32)-amount : (u32)amount;
    /* the game's command changes 1, 2 or (with patches/series/82) 3 stages (0x10..0x30, 0x90..0xB0); a user's own,
     * certain (0x80: as the game's self-lowering moves have it, past Mist and the substitute check) */
    u32 stages = size >= 3 ? 3 : size >= 2 ? 2 : 1;
    ws_set_byte(A_STAT_CHANGE, (amount < 0 ? 0x80 : 0) | stages << 4 | stat);
    ws_change_stat_stage(user ? 0xE1 : 0x01, skip);
    ws_jump_if_byte(0, A_RESULT, 2, say);
    ws_jump_if_byte(0, A_RESULT, 3, skip);
    ws_prepare_stat_change_animation();
    ws_play_animation(user ? B_ATTACKER : B_DEFENDER, 1, A_STAT_ANIM);
    ws_wait_animation(7);
    ws_label(say);
    ws_print_message_from_table(T_STAT_MESSAGES);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_label(skip);
}

/* the move whose script is being written */
static const G6Move* g6_writing;

/* after a hit of Showdown's data: its added effects (secondaries), each by the row's chance (the game's roll and its
 * Shield Dust and substitute checks), certain at 100; then its user's own certain stat changes (V-create) */
static void g6_after_hit(void)
{
    const G6Move* m = g6_writing;
    if (!m) return;
    enum { NO_ADDED = 58 };
    if (m->sec[0].chance) { ws_ext(X6_SHEER_FORCE); ws_to(L(NO_ADDED)); }   /* (Sheer Force takes them away) */
    for (int k = 0; k < 2; k++) {
        const G6Secondary* s = &m->sec[k];
        if (!s->chance) continue;
        u32 how = (s->chance >= 100 ? ME_CERTAIN : 0) | (s->self ? ME_USER : 0);
        if (s->status) ws_added(g6_status_effect[s->status] | how);
        if (s->vol == 1) ws_added(ME_FLINCH | how);
        if (s->vol == 2) ws_added(7 | how);
        for (u32 stat = 1; stat <= 7; stat++) if (s->boosts[stat - 1]) ws_added(g6_boost_effect(stat, s->boosts[stat - 1]) | how);
    }
    if (m->sec[0].chance) ws_label(NO_ADDED);
    if (m->boosts_self && m->self_chance)
        for (u32 stat = 1; stat <= 7; stat++)
            if (m->boosts[stat - 1]) ws_added(g6_boost_effect(stat, m->boosts[stat - 1]) | ME_USER | (m->self_chance >= 100 ? ME_CERTAIN : 0));
}

/* a status move that changes stats (Showdown's `boosts`): its user's (Quiver Dance, Shell Smash) or its target's (Noble
 * Roar), each stat in Showdown's order after one animation of the move; to the target, its accuracy checked first,
 * unless the move ignores a substitute (Play Nice, Confide: the game's accuracy check stops at one) */
static void g6_build_boosts(const G6Move* m)
{
    enum { MISS = 1, STATS = 2 /* to 2 + 14 */ };
    static const u8 order[7] = { 1, 2, 4, 5, 3, 6, 7 };   /* Showdown's boosts in its order: atk, def, spa, spd, spe, accuracy, evasion */
    int user = m->boosts_self;
    ws_check_attack_allowed();
    if (!user) ws_sub_blocked(S_FAILED);
    if (!user) ws_check_accuracy(S_HIT_MISS, 0);
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    u32 label = STATS;
    /* Shell Smash's are its data's order: Defense and Sp. Def down first */
    for (int i = 0; i < 7; i++) {
        u32 stat = m->num == N_SHELL_SMASH ? (const u8[]){ 2, 5, 1, 4, 3, 6, 7 }[i] : order[i];
        if (!m->boosts[stat - 1]) continue;
        for (int left = m->boosts[stat - 1]; left; ) {   /* (Cotton Guard's +3 in one "rose drastically") */
            int now = left > 3 ? 3 : left < -3 ? -3 : left;
            ws_g6_stat(user, stat, now, L(label), L(label + 1));
            label += 2;
            left -= now;
        }
    }
    ws_jump(S_MOVE_END);
    (void)MISS;
}

/* ---- the moves with code of their own ---- */
static void g6_build_hit(const G6Move* m) { g6_writing = m; ws_hit(g6_after_hit); }
static void after_flame_burst(void) { ws_ext(X6_FLAME_BURST); }
static void g6_build_flame_burst(const G6Move* m) { g6_writing = m; ws_hit(after_flame_burst); }
static void after_relic_song(void) { g6_after_hit(); ws_ext(X6_RELIC_SONG); }
static void g6_build_relic_song(const G6Move* m) { g6_writing = m; ws_hit(after_relic_song); }

static gptr g6_say(u32 key);
static u32 g6_weight(const Battler* b, gptr looker);
/* -- Autotomize: Speed up two (it fails at +6: Contrary's -6), then 100 kg lighter while it's out, "became nimble!"
 * (Showdown's onTryHit and onHit) */
static void cmd6_autotomize(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    if (!rd8(pc + 2)) {   /* the check */
        u32 speed = pokemonGetStatus(attacker, 0, 0xE8 + 2, 0) & 0xFF;   /* (Speed's stage, 0xEA) */
        int contrary = g6_ability_of(attacker) == AB6_CONTRARY;
        x6_branch(pc + 1, contrary ? speed == 0 : speed == 12);
        return;
    }
    Battler a; read_battler(attacker, &a);
    G6Volatile* v = g6vol(attacker);
    pc_set(pc + 7);
    if (v && g6_weight(&a, 0) > 1) { v->lost_weight++; build_scripts(); run(g6_say(M6_NIMBLE)); }
}
static void g6_build_autotomize(const G6Move* m)
{
    (void)m;
    ws_check_attack_allowed();
    ws_ext(X6_AUTOTOMIZE); ws_b(0); ws_to(S_FAILED);
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_g6_stat(1, 3, 2, L(2), L(3));
    ws_ext(X6_AUTOTOMIZE); ws_b(1); ws_to(S_MOVE_END);
    ws_jump(S_MOVE_END);
}

/* the builders by move (a move's own number past 468); none: from its data */
static void (*g6_builders[EFFECT_G6_COUNT])(const G6Move*);

static void g6_build(const G6Move* m)
{
    void (*own)(const G6Move*) = g6_builders[m->num - G6_FIRST_MOVE];
    if (own) { g6_writing = m; own(m); return; }
    int damaging = (wazaGetStatus(0, G6MOVE(m->num), 7, 0) & 0xFFFF) != 0 || m->sec[0].chance || m->drain_n || m->recoil_n || m->hits_max > 1;
    g6_writing = m;
    if (m->hits_max == 2 && m->hits_min == 2) { ws_jump(colo_effect_script(44)); return; }   /* Double Kick's */
    if (m->hits_max == 5) { ws_jump(colo_effect_script(29)); return; }                       /* DoubleSlap's: 2 to 5 */
    if (m->drain_n && m->drain_n * 4 == m->drain_d * 3) { ws_jump(effect_scripts[EFFECT_DRAINING_KISS - EFFECT_FIRST]); return; }
    if (m->drain_n) { ws_jump(colo_effect_script(3)); return; }                               /* the drains' (half) */
    if (m->recoil_n && m->recoil_n * 4 == m->recoil_d) { ws_jump(colo_effect_script(48)); return; }   /* Take Down's quarter */
    if (m->recoil_n && m->recoil_n * 3 == m->recoil_d) { ws_set_byte(EFFECT_BYTE, ME_RECOIL_33 | ME_USER | ME_CERTAIN); ws_jump(S_HIT); return; }
    if (m->recoil_n && m->recoil_n * 2 == m->recoil_d) { ws_jump(effect_scripts[EFFECT_HEAD_SMASH - EFFECT_FIRST]); return; }
    int boosts = 0;
    for (int i = 0; i < 7; i++) boosts |= m->boosts[i] != 0;
    if (!damaging && boosts) {
        g6_build_boosts(m);
        return;
    }
    if (!damaging) { ws_fail(); return; }
    ws_hit(g6_after_hit);
}

static gptr g6_scripts[EFFECT_G6_COUNT];
static void g6_install_builders(void);
static void g6_build_field_scripts(void);
static void g6_build_ability_scripts(void);
static void g6_build_item_scripts(void);
static void g6_build_crash(void);
static gptr s6_flame_burst;
/* Flame Burst's splash on battler 21 (the target's partner): its HP and message as a hazard's hurt (build_hazard_hurts),
 * then its faint played there, and nothing more. The hazards' script goes on to the game's faint and switch
 * (S_FAINT_SWITCH) for one that fainted, which is right as a Pokemon comes out, but in the middle of a move it sent out
 * the next one for every fainted slot at once, the move's own target among them before its faint was played: that
 * target's faint was then never played (its trainer's next one was out in the slot), so its model stayed standing on
 * the field beside the one that replaced it. One that faints here is sent for after the move, with the target's, as
 * after any move that hits both foes */
static void build_splash_hurts(u32 message)
{
    ws_play_animation(B_SCRIPT, 0x18, 0);
    ws_wait_animation(0);
    ws_apply_damage_and_update_hp(B_SCRIPT);
    ws_wait_hp_animation(B_SCRIPT);
    ws_print_message(message);
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_handle_fainted_battler(B_SCRIPT, 0, 0);
    ws_return_sequence();
}
static void g6_build_old_moves(void);
static void g6_build_conversion(void);
static void g6_build_crafty(void);
static void g6_build_scripts(void)
{
    g6_install_builders();
    g6_build_field_scripts();
    g6_build_ability_scripts();
    g6_build_item_scripts();
    g6_build_crash();
    { gptr start = ws_begin(); build_splash_hurts(MSG(M6_FLAME_BURST)); s6_flame_burst = ws_end(start); }
    g6_build_old_moves();
    g6_build_conversion();
    g6_build_crafty();
    g6m_build_scripts();
    g6z_build_scripts();
    g7_build_scripts();
    for (u32 i = 0; i < EFFECT_G6_COUNT; i++) {
        gptr start = ws_begin();
        g6_build(&g6_moves[i]);
        g6_scripts[i] = ws_end(start);
        if (logging() && getenv("COLO_G6_DUMP") && (u32)atoi(getenv("COLO_G6_DUMP")) == g6_moves[i].num) {
            char line[400]; int n = 0;
            for (gptr p = start; p < ws_area + ws_used && n < 380; p++) n += snprintf(line + n, sizeof line - n, "%02x ", rd8(p));
            colo_log("gen6: script of %u at %08x: %s\n", g6_moves[i].num, start, line);
        }
    }
    g6_writing = 0;
}
static gptr g6_effect_script(u32 effect)
{
    if (effect < EFFECT_G6_FIRST || effect >= EFFECT_G6_FIRST + EFFECT_G6_COUNT) return 0;
    build_scripts();
    return g6_scripts[effect - EFFECT_G6_FIRST];
}

/* ---- what the moves change in the damage, the power, the critical hit, the accuracy and the type chart ---- */

/* the critical-hit stage a move adds (critRatio), and whether it always is one (Storm Throw, Frost Breath) */
static u32 g6_crit_stage(u32 move) { const G6Move* m = g6_data(move); return m ? m->crit : 0; }
static int g6_will_crit(u32 move) { return (g6_flags(move) & G6F_WILL_CRIT) != 0; }

/* the stats a move goes by (Showdown's overrideDefensiveStat, overrideOffensivePokemon, ignoreDefensive) */
static void g6_stats(const Battler* a, const Battler* d, u32 move, int physical, u32* attack, u32* defense, int* astage, int* dstage)
{
    u32 f = g6_flags(move);
    if (f & G6F_FOUL) { *attack = physical ? d->atk : d->spa; *astage = physical ? d->stage_atk : d->stage_spa; }
    if (f & G6F_DEF_STAT) { *defense = d->def; *dstage = d->stage_def; }
    if (f & G6F_IGNORE_DEFENSIVE) *dstage = 0;
}

/* a Pokemon's weight in hectograms (Showdown's weighthg): its species', less Autotomize's 100 kg a use (at least
 * 0.1 kg), doubled by Heavy Metal, halved by Light Metal, halved by a Float Stone */
enum { AB_HEAVY_METAL = 135, AB_LIGHT_METAL = 136 };
static int g6i_float_stone(const Battler* b);
/* a species' weight in hectograms: a form's own by its row (its row has its base's National number), else by its
 * National number (host/gen6_weights.h) */
#if COLO_XD
extern u32 colo_rules_species(u32 species);
#endif
static u32 g6_species_weight(u32 species)
{
    species &= 0xFFFF;
#if COLO_XD
    u32 row = colo_rules_species(species);
#else
    u32 row = species;
#endif
    for (u32 i = 0; i < sizeof g6_form_weights / sizeof g6_form_weights[0]; i++) if (g6_form_weights[i].row == row) return g6_form_weights[i].hg;
    u32 national = pokemonGetStatus(0, species, 0x65, 0) & 0xFFFF;
    return national < sizeof g6_weights / sizeof g6_weights[0] ? g6_weights[national] : 1;
}
static u32 g6_weight(const Battler* b, gptr looker)
{
    u32 w = g6_species_weight(b->species);
    w = g6m_weight(b->out, w);   /* (a Mega Evolution's own) */
    G6Volatile* v = g6vol(b->out);
    if (v && v->lost_weight) w = w > 1000u * v->lost_weight ? w - 1000u * v->lost_weight : 1;
    /* (the abilities as Mold Breaker leaves them: an attacker's own breaks the target's) */
    int abilities = !looker || looker == b->out || !breaks_mold(fightOutPokemonGetTokuseiDataId(looker));
    if (abilities && b->ability == AB_HEAVY_METAL) w *= 2;
    if (abilities && b->ability == AB_LIGHT_METAL) w = w / 2 ? w / 2 : 1;
    if (g6i_float_stone(b)) w = w / 2 ? w / 2 : 1;
    return w;
}

/* the power of a move whose power Showdown works out (basePowerCallback), or 0 to leave it as it is */
static u32 g6_stage_sum(gptr out)
{
    u32 sum = 0;
    for (u32 field = 0xE6; field <= 0xEC; field++) { u32 stage = pokemonGetStatus(out, 0, field, 0) & 0xFF; if (stage > 6) sum += stage - 6; }
    return sum;
}
static u32 g6_power(gptr attacker, gptr defender, u32 move, u32 power)
{
    u32 n = g6_national(move);
    /* Gust and Twister double against a target airborne in Sky Drop (Showdown's skydrop.condition.onAnyBasePower) */
    if (n == 16 || n == 239) {
        G6Volatile* vd = g6vol(defender);
        if (vd && (vd->sky_dropped_by || vd->sky_drop_target) && attacker != vd->sky_dropped_by) return power * 2;
    }
    if (g6.pledge_combo_now && (n == N_WATER_PLEDGE || n == N_FIRE_PLEDGE || n == N_GRASS_PLEDGE)) return 150;
    if (n < G6_FIRST_MOVE || n > G6_LAST_MOVE) return 0;
    Battler a, d;
    read_battler(attacker, &a);
    read_battler(defender, &d);
    switch (n) {
    case N_HEAVY_SLAM: case N_HEAT_CRASH: {   /* by how many times heavier the user is */
        u32 wa = g6_weight(&a, attacker), wd = g6_weight(&d, attacker), ratio = wd ? wa / wd : 5;
        return ratio >= 5 ? 120 : ratio == 4 ? 100 : ratio == 3 ? 80 : ratio == 2 ? 60 : 40;
    }
    case N_ELECTRO_BALL: {   /* by how many times faster, by their Speed now (Showdown's getStat: one that came out
                              * this turn has no speed of the turn's order) */
        u32 sa = speed_of(attacker, &a), sd = speed_of(defender, &d), ratio = sa / (sd ? sd : 1);
        return ratio >= 4 ? 150 : ratio >= 3 ? 120 : ratio >= 2 ? 80 : ratio >= 1 ? 60 : 40;
    }
    case N_STORED_POWER: return 20 + 20 * g6_stage_sum(attacker);
    case N_HEX: return d.status ? power * 2 : power;
    case N_VENOSHOCK: return has_joutai(defender, 3) || has_joutai(defender, 4) ? power * 2 : power;
    case N_ACROBATICS: return (fightOutPokemonGetSoubiItemDataId(attacker) & 0xFFFF) ? power : power * 2;
    case N_RETALIATE: { int side = side_of_out(attacker); return side >= 0 && g6.fainted_last_turn[side] ? power * 2 : power; }
    case N_ROUND: return g6.round_before ? power * 2 : power;
    case N_ECHOED_VOICE: { u32 times = g6.echoed_turns ? g6.echoed_turns : 1; return 40 * (times > 5 ? 5 : times); }
    case N_FUSION_FLARE: return g6.move_before == G6MOVE(N_FUSION_BOLT) ? power * 2 : power;
    case N_FUSION_BOLT: return g6.move_before == G6MOVE(N_FUSION_FLARE) ? power * 2 : power;
    }
    return g7_power(attacker, defender, n, power);   /* (generation 7's: host/gen7_moves.inc) */
}

/* how a move's type meets a defender's types, past the chart (Freeze-Dry, Flying Press, Thousand Arrows): the
 * effectiveness in quarters, from `e` the chart's */
static u32 g6_effectiveness(const Battler* a, const Battler* d, u32 move, u32 type, u32 e, int* handled)
{
    u32 n = g6_national(move);
    (void)a;
    *handled = 0;
    if (n == N_FREEZE_DRY && e && (d->types[0] == TYPE_WATER || d->types[1] == TYPE_WATER)) {
        /* super effective on Water: the chart's half for Water undone, then doubled */
        return e * 4;
    }
    if (n == N_FLYING_PRESS && e) {
        u32 f = matchup(TYPE_FLYING, d->types[0], d->types[1]);
        return f ? e * f / 4 : e;
    }
    e = g6m_effectiveness(d, move, type, e);   /* (Delta Stream's winds) */
    if (n == N_THOUSAND_ARROWS && !e && (d->types[0] == TYPE_FLYING || d->types[1] == TYPE_FLYING)) {
        /* it hits a Flying type that isn't grounded, neutral by its other type */
        u32 other = d->types[0] == TYPE_FLYING ? d->types[1] : d->types[0];
        *handled = 1;
        return other == TYPE_FLYING ? 4 : matchup(TYPE_GROUND, other, other);
    }
    return e;
}

/* the accuracy a move has (Hurricane in rain and sun); 0 for the row's */
static u32 g6_accuracy(u32 move)
{
    u32 n = g6_national(move), weather = weather_now();
    if (n == N_HURRICANE) return weather == WEATHER_RAIN ? 0xFF : weather == WEATHER_SUN ? 50 : 0;
    return 0;
}

/* each turn's start: what lasted a turn goes */
static void g6_turn_over(void)
{
    for (int side = 0; side < 2; side++) {
        g6.fainted_last_turn[side] = g6.fainted_this_turn[side]; g6.fainted_this_turn[side] = 0;
        g6.wide_guard[side] = g6.quick_guard[side] = g6.mat_block[side] = g6.crafty_shield[side] = 0;
        g6.pledge_pending[side] = 0; g6.pledge_move[side] = 0; g6.pledge_user[side] = 0;
    }
    g6.pledge_combo_now = 0; g6.beat_up_done = 0; g6.sky_drop_turn1 = 0;
    if (!g6.echoed_this_turn) g6.echoed_turns = 0;
    g6.echoed_this_turn = 0;
    g6.round_used[0] = g6.round_used[1] = 0;
    g6.move_before = g6.last_this_turn = 0;
    g6.ion_deluge = 0;
    g6m_turn_over();
    g7_turn_over();
    for (int i = 0; i < SLOTS; i++) { g6.b[i].z_wanted = g6.b[i].z_armed = g6.b[i].z_follow = 0; }
    for (int i = 0; i < SLOTS; i++) { G6Volatile* v = &g6.b[i]; v->powder = v->electrify = v->quashed = v->after_you = 0; v->protect_kind = 0; v->consumed_this_turn = 0; v->rage_powder = 0; }
}

/* a move has been used (its user said so): what the next moves this turn go by */
static int g6_is_doubles(void);
static gptr g6_partner(gptr out);
static int g6_order_prioritize(gptr actor, gptr target);
static void g6_move_used(u32 move)
{
    u32 n = g6_national(move);
    if (n == N_ECHOED_VOICE && !g6.echoed_this_turn) { g6.echoed_this_turn = 1; if (g6.echoed_turns < 5) g6.echoed_turns++; }
    if (n == N_ROUND) {
        int side = side_of_out(g4.mover);
        g6.round_before = side >= 0 && g6.round_used[side];
        if (side >= 0) g6.round_used[side] = 1;
        /* a partner's Round to come this turn comes next (Showdown's prioritizeAction) */
        gptr p = colo_mechanic(M_MOVES) && g6_is_doubles() ? g6_partner(g4.mover) : 0;
        if (p && alive(p) && !colo_gen4_moved(p) && g6_national(selected_move(p)) == N_ROUND) g6_order_prioritize(g4.mover, p);
    }
    if (n == N_RAGE_POWDER) { G6Volatile* v = g6vol(g4.mover); if (v) v->rage_powder = 1; }
    /* Mud Sport and Water Sport (generation 6: the field's, 5 turns, Showdown's pseudoWeather) */
    if (colo_mechanic(M_MOVES) && n == 300 && !g6.mud_sport) g6.mud_sport = 5;
    if (colo_mechanic(M_MOVES) && n == 346 && !g6.water_sport) g6.water_sport = 5;
    g6.move_before = g6.last_this_turn;
    g6.last_this_turn = (u16)(move & 0xFFFF);
}
/* Rage Powder's center of attention: not for one immune to powder (a Grass type, Overcoat, Safety Goggles: Showdown's
 * runStatusImmunity('powder')) */
static int g6_powder_immune(gptr out);
static int g6_rage_powder_skips(gptr follow, gptr attacker)
{
    G6Volatile* v = g6vol(follow);
    return v && v->rage_powder && g6_powder_immune(attacker);
}

/* a command of one operand byte and two branches, as outcome()'s: on (pc + 11), to its first label (failed), or to
 * its second */
static void outcome1(u32 pc, int result)
{
    if (result == 1) wr8(wsa(A_RESULT_MESSAGE), 0);
    pc_set(result == 1 ? rd32(pc + 3) : result == 2 ? rd32(pc + 7) : pc + 11);
}
/* a status move at a target, by a command of one operand (to "But it failed!" when it fails), then `message` */
static void ws_say(u32 key);
/* X6_SUB_BLOCKED label: to label ("But it failed!") when the target's substitute stops the user's status move
 * (Showdown's: a move without bypasssub, unless the user has Infiltrator) */
static int g6_sub_blocks(gptr attacker, gptr defender)
{
    if (!attacker || !defender || attacker == defender || !fightOutPokemonGetJoutaiMigawariHp(defender)) return 0;
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    return !(g6_any_flags(move) & G6O_BYPASSSUB) && g6_ability_of(attacker) != AB6_INFILTRATOR;
}
static void cmd6_sub_blocked(u32 pc)
{
    x6_branch(pc, g6_sub_blocks(fightTargetGetPtrAsNowFightType(0x11, 0), fightTargetGetPtrAsNowFightType(0x12, 0)));
}
static void ws_sub_blocked(u32 label) { ws_ext(X6_SUB_BLOCKED); ws_to(label); }
static void ws_ext_aimed(u32 command, u32 operand, u32 message)
{
    enum { FAIL = 40 };
    ws_check_attack_allowed();
    ws_sub_blocked(L(FAIL));
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_ext(command); ws_b(operand); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_say(message);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
/* a message the script prints, and its wait */
static void ws_say(u32 key) { ws_print_message(MSG(key)); ws_wait_message(0x40); }
/* a command of one label: to it when `taken`, else on (pc + 6) */
static void x6_branch(u32 pc, int taken) { pc_set(taken ? rd32(pc + 2) : pc + 6); }

static void cmd6_relic_song(u32 pc);
static void cmd6_crash(u32 pc);
static void cmd6_immune_crash(u32 pc);
static void cmd6_flame_burst(u32 pc);
static void cmd6_conversion(u32 pc);
static void cmd6_growth(u32 pc);
static void cmd6_crafty(u32 pc);
static void cmd6_mega_fx(u32 pc), cmd6_mega_swap(u32 pc), cmd6_mega_fx_end(u32 pc), cmd6_mega_cam(u32 pc), cmd6_mega_hide(u32 pc), cmd6_mega_show(u32 pc);   /* host/gen6_mega.inc */
/* X6_SHEER_FORCE label: to label (past the added effects) when the user has Sheer Force */
static void cmd6_sheer_force(u32 pc) { x6_branch(pc, fightOutPokemonGetTokuseiDataId(fightTargetGetPtrAsNowFightType(0x11, 0)) == AB6_SHEER_FORCE); }

/* -- Smack Down, Thousand Arrows: the target is grounded until it leaves; it "fell straight down" when it was in the
 * air (Flying, Levitate, Magnet Rise, Telekinesis, or up with Fly or Bounce, which it is brought out of) */
enum { J_FLY_ = 0x2E };   /* (Fly's and Bounce's vanishing, the game's semi-invulnerable condition) */
static int g6_airborne(gptr out, const Battler* b);
static void cmd6_smack_down(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    G6Volatile* v = g6vol(defender);
    if (!alive(defender) || fightOutPokemonGetJoutaiMigawariHp(defender) || !v) { x6_branch(pc, 1); return; }
    Battler d; read_battler(defender, &d);
    int was = g6_airborne(defender, &d) || has_joutai(defender, J_IN_THE_AIR) || v->sky_drop_target != 0 || v->sky_dropped_by != 0;
    v->smacked_down = 1;
    v->telekinesis = 0;
    Volatile* gv = vol(defender);
    if (gv) gv->magnet_rise = 0;
    if (has_joutai(defender, J_IN_THE_AIR)) bring_down(defender);
    if (v->sky_drop_target || v->sky_dropped_by) g6_sky_drop_free(defender, 1);
    x6_branch(pc, !was);
}
static void after_smack_down(void)
{
    enum { NONE = 30 };
    g6_after_hit();
    ws_ext(X6_SMACK_DOWN); ws_to(L(NONE));
    ws_say(M6_FELL_DOWN);
    ws_label(NONE);
}
static void g6_build_smack_down(const G6Move* m) { (void)m; ws_hit(after_smack_down); }

/* -- Thousand Waves: the target can no longer escape (as Mean Look), unless it already can't, or it fainted */
static void cmd6_waves(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    G6Volatile* v = g6vol(defender);
    /* (its hit must have reached the target itself: not a substitute, not an immune one) */
    int took = physical_taken(defender) || special_taken(defender);
    int skip = !alive(defender) || !v || v->thousand_waves || has_joutai(defender, 0x1C) || !landed() || !took;
    if (!skip) v->thousand_waves = 1;
    x6_branch(pc, skip);
}
static void after_waves(void)
{
    enum { NONE = 30 };
    ws_ext(X6_WAVES); ws_to(L(NONE));
    ws_say(M6_CANT_ESCAPE);
    ws_label(NONE);
}
static void g6_build_waves(const G6Move* m) { (void)m; ws_hit(after_waves); }

/* -- Clear Smog: the target's stat stages all back to 0 when the hit lands, not through a substitute */
static void cmd6_clear_smog(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    gptr waza = pokemonGetStatus(fightTargetGetPtrAsNowFightType(0x11, 0), 0, 0xD9, 0);
    int took = physical_taken(defender) || special_taken(defender);   /* (not through a substitute) */
    if (!alive(defender) || (wazaGetStatus(waza, 0, 0x2E, 0) == 0) || g4.hit_e == 0 || !took) { x6_branch(pc, 1); return; }
    for (u32 field = 0xE6; field <= 0xEC; field++) pokemonSetStatus(defender, 0, field, 0, 6);
    x6_branch(pc, 0);
}
static void after_clear_smog(void)
{
    enum { NONE = 30 };
    ws_ext(X6_CLEAR_SMOG); ws_to(L(NONE));
    ws_say(M6_STATS_REMOVED);
    ws_label(NONE);
}
static void g6_build_clear_smog(const G6Move* m) { (void)m; ws_hit(after_clear_smog); }

/* -- Fell Stinger: the user's Attack up 2 (generation 6's) when the hit made the target faint */
static void cmd6_fell_stinger(u32 pc) { x6_branch(pc, alive(fightTargetGetPtrAsNowFightType(0x12, 0)) || !alive(fightTargetGetPtrAsNowFightType(0x11, 0))); }
static void after_fell_stinger(void)
{
    enum { NONE = 30, THREE = 33 };
    ws_ext(X6_FELL_STINGER); ws_to(L(NONE));
    ws_ext(X7_FIRST); ws_b(S7_GEN7); ws_to(L(THREE));   /* (generation 7's three: host/gen7_moves.inc) */
    ws_g6_stat(1, 1, 2, L(NONE + 1), L(NONE + 2));
    ws_jump(L(NONE));
    ws_label(THREE);
    ws_g6_stat(1, 1, 3, L(THREE + 1), L(THREE + 2));
    ws_label(NONE);
}
static void g6_build_fell_stinger(const G6Move* m) { (void)m; ws_hit(after_fell_stinger); }

/* -- Final Gambit: damage equal to the user's HP (typeless but for immunity: a Ghost isn't hit), then the user faints
 * if it landed */
static void cmd6_final_gambit(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    Battler a; read_battler(attacker, &a);
    wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, a.hp);
    next(pc, 2);
}
static void cmd6_self_faint(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    Battler a; read_battler(attacker, &a);
    if (!landed() || !(wazaGetStatus(waza, 0, 0x2E, 0)) || !alive(attacker)) { x6_branch(pc, 1); return; }
    wazaSetStatus(waza, 0, 0x2D, 0, a.hp);
    x6_branch(pc, 0);
}
static void after_final_gambit(void)
{
    enum { NONE = 30 };
    ws_ext(X6_SELF_FAINT); ws_to(L(NONE));
    ws_set_word_bits(A_FLAGS, 0x100100);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_wait_hp_animation(B_ATTACKER);
    ws_handle_fainted_battler(B_ATTACKER, 0, 0);
    ws_label(NONE);
}
static void g6_build_final_gambit(const G6Move* m)
{
    (void)m;
    ws_check_attack_allowed();
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_announce_move();
    ws_consume_pp();
    ws_ext(X6_FINAL_GAMBIT);
    ws_calculate_type_without_messages();
    ws_adjust_fixed_damage();
    ws_jump(L(1));
    ws_label(1);
    /* the hit as the game's fixed-damage moves go on (S_HIT_DAMAGE), with the user's faint after */
    ws_set_byte(A_PURSUIT_FLAG, 0);
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_compat_effectiveness_sound();
    ws_animate_damage(B_DEFENDER);
    ws_compat_wait_state();
    ws_apply_damage_and_update_hp(B_DEFENDER);
    ws_print_result_message();
    ws_wait_message(0x40);
    ws_wait_hp_animation(B_DEFENDER);
    ws_wait_animation(6);
    ws_handle_fainted_battler(B_DEFENDER, 0, 0);
    after_final_gambit();
    ws_set_byte(A_WKC, 0);
    ws_finish_move_effects(0, 0);
    ws_end_move();
}

/* -- Synchronoise: only a target that shares a type with the user (Showdown's onTryImmunity): else it isn't affected */
static void cmd6_synchronoise(u32 pc)
{
    Battler a, d;
    read_battler(fightTargetGetPtrAsNowFightType(0x11, 0), &a);
    read_battler(fightTargetGetPtrAsNowFightType(0x12, 0), &d);
    x6_branch(pc, !(has_type(&d, a.types[0]) || has_type(&d, a.types[1])));
}
static void g6_build_synchronoise(const G6Move* m)
{
    enum { NOT = 1 };
    (void)m;
    ws_check_attack_allowed();
    ws_ext(X6_SYNCHRONOISE); ws_to(L(NOT));
    ws_hit_body(NULL);
    ws_label(NOT);
    ws_announce_move();
    ws_consume_pp();
    ws_wait_frames(0x20);
    ws_print_message(GM_DOESNT_AFFECT);
    ws_wait_message(0x40);
    ws_jump(S_MOVE_END);
}

/* -- Incinerate: the target's Berry (generation 6: and Gem) burns up when the hit lands (not through a substitute) */
static void item_gone(gptr out);
static void item_removed(gptr out);
static int g6_is_berry(u32 item);
static void cmd6_incinerate(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 item = fightOutPokemonGetSoubiItemDataId(defender) & 0xFFFF;
    Battler d; read_battler(defender, &d);
    /* a Berry or (generation 6's) a Gem, unless Sticky Hold holds it fast (Showdown's takeItem) */
    int burnable = g6_is_berry(item) || g6_holds(&d, G6_HOLD_NORMAL_GEM);
    if (!item || !burnable || !landed() || fightOutPokemonGetJoutaiMigawariHp(defender) ||
        (g6_ability_of(defender) == AB_STICKY_HOLD && !breaks_mold(fightOutPokemonGetTokuseiDataId(fightTargetGetPtrAsNowFightType(0x11, 0))))) { x6_branch(pc, 1); return; }
    fightFloorSetStatus(0, 0, 0x56, 0, item);
    item_removed(defender);
    x6_branch(pc, 0);
}
static void after_incinerate(void)
{
    enum { NONE = 30 };
    ws_ext(X6_INCINERATE); ws_to(L(NONE));
    ws_say(M6_BURNED_UP);
    ws_label(NONE);
}
static void g6_build_incinerate(const G6Move* m) { (void)m; ws_hit(after_incinerate); }

/* -- moves that set a type or an ability (Soak, Trick-or-Treat, Forest's Curse, Reflect Type, Simple Beam,
 * Entrainment), as Showdown's onHit: each fails where Showdown's does */
enum { T6_SOAK = 1, T6_TRICK_OR_TREAT, T6_FORESTS_CURSE, T6_REFLECT_TYPE };
extern void fightOutPokemonSetZokuseiDataId(gptr out, u8 slot, u16 type);
enum { AB_MULTITYPE_6 = 121, AB_TRUANT_6 = 54, AB_SIMPLE_6 = 86, AB_STANCE_CHANGE_6 = 177, AB_ZEN_MODE_6 = 162,
       AB_TRACE_6 = 36, AB_FORECAST_6 = 59, AB_FLOWER_GIFT_6 = 122, AB_ILLUSION_6 = 150, AB_IMPOSTER_6 = 151,
       AB_WONDER_GUARD_6 = 25 };
static void cmd6_types(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 kind = rd8(pc + 2);
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    G6Volatile* v = g6vol(defender);
    int fail = !v || !alive(defender);
    if (!fail) switch (kind) {
    case T6_SOAK:   /* fails on a Water type alone (and Arceus) */
        if ((d.types[0] == TYPE_WATER && d.types[1] == TYPE_WATER) || raw_ability(defender) == AB_MULTITYPE_6) fail = 1;
        else { fightOutPokemonSetZokuseiDataId(defender, 0, TYPE_WATER); fightOutPokemonSetZokuseiDataId(defender, 1, TYPE_WATER); v->third_type = 0; }
        break;
    case T6_TRICK_OR_TREAT: case T6_FORESTS_CURSE: {
        u32 type = kind == T6_TRICK_OR_TREAT ? TYPE_GHOST : TYPE_GRASS;
        if (has_type(&d, type)) fail = 1;
        else v->third_type = (u8)(type + 1);   /* (replacing the other's added type) */
        break;
    }
    case T6_REFLECT_TYPE:   /* the user takes the target's types (fails on Arceus' own) */
        if (raw_ability(attacker) == AB_MULTITYPE_6) { fail = 1; break; }
        fightOutPokemonSetZokuseiDataId(attacker, 0, (u16)d.types[0]);
        fightOutPokemonSetZokuseiDataId(attacker, 1, (u16)d.types[1]);
        { G6Volatile* va = g6vol(attacker); G6Volatile* vd = g6vol(defender); if (va) va->third_type = vd ? vd->third_type : 0; }
        break;
    }
    outcome1(pc, fail);
}
static void cmd6_ability(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 kind = rd8(pc + 2), target = raw_ability(defender), mine = raw_ability(attacker);
    int fail;
    if (kind == 0) {   /* Simple Beam: fails on Simple, Truant, Multitype, Stance Change */
        fail = target == AB_SIMPLE_6 || target == AB_TRUANT_6 || target == AB_MULTITYPE_6 || target == AB_STANCE_CHANGE_6;
        if (!fail) pokemonSetStatus(defender, 0, 0x100, 0, AB_SIMPLE_6);
    } else {   /* Entrainment: the target gets the user's (not onto Truant, Multitype, Stance Change; not Trace, Forecast, Flower Gift, Zen Mode, Illusion, Imposter, Multitype, Stance Change: Showdown's gen6 noentrain; a Wonder Guard it gives) */
        fail = target == mine || target == AB_TRUANT_6 || target == AB_MULTITYPE_6 || target == AB_STANCE_CHANGE_6 ||
               mine == AB_TRACE_6 || mine == AB_FORECAST_6 || mine == AB_FLOWER_GIFT_6 || mine == AB_ZEN_MODE_6 ||
               mine == AB_ILLUSION_6 || mine == AB_IMPOSTER_6 || mine == AB_MULTITYPE_6 || mine == AB_STANCE_CHANGE_6;
        if (!fail) {
            pokemonSetStatus(defender, 0, 0x100, 0, mine);
            msgctrlSetValue(0x1B, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(mine))));
        }
    }
    outcome1(pc, fail || !alive(defender));
}

/* -- Guard Split, Power Split: the user's and the target's Defense and Sp. Def (Attack and Sp. Atk) each the two's
 * average, rounded down, for as long as they're out (read_battler takes them) */
static void cmd6_split(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 power = rd8(pc + 2);
    G6Volatile *va = g6vol(attacker), *vd = g6vol(defender);
    if (!va || !vd || !alive(defender)) { outcome1(pc, 1); return; }
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    if (power) {
        u16 atk = (u16)((a.atk + d.atk) / 2), spa = (u16)((a.spa + d.spa) / 2);
        va->split_atk = vd->split_atk = atk; va->split_spa = vd->split_spa = spa;
    } else {
        u16 def = (u16)((a.def + d.def) / 2), spd = (u16)((a.spd + d.spd) / 2);
        va->split_def = vd->split_def = def; va->split_spd = vd->split_spd = spd;
    }
    outcome1(pc, 0);
}

/* -- Bestow: the user gives its item to a target holding none (not a Mail, nor a Drive from Genesect... as Showdown's
 * takeItem allows; through a substitute, and to a Sticky Hold target too, as it takes nothing from it) */
static int g6_can_pass_item(gptr from, u32 item);
static int g6_item_fixed(gptr from, u32 item);
static void cmd6_bestow(u32 pc)
{
    extern void fightOutPokemonDoItemSoubi(gptr pokemon, u32 item, u32 a, u32 b);
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 item = fightOutPokemonGetSoubiItemDataId(attacker) & 0xFFFF;
    if (!item || (fightOutPokemonGetSoubiItemDataId(defender) & 0xFFFF) || !alive(defender) || !g6_can_pass_item(attacker, item) ||
        g6_item_fixed(defender, item)) { outcome1(pc, 1); return; }   /* (nor a Plate to Arceus: the item's own TakeItem) */
    item_removed(attacker);
    fightOutPokemonDoItemSoubi(defender, item, 1, 0);
    if (fightOutPokemonIsUseHensinBuff(defender) == 1) fightOutPokemonSetHensinPokemonStatusId(defender, 0x82, 0, item);
    fightFloorSetStatus(0, 0, 0x56, 0, item);
    outcome1(pc, 0);
}

/* -- Heal Pulse: the target's HP back by half its most (Showdown: rounded up), unless full or under Heal Block */
static void cmd6_heal_pulse(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    /* Both games can substitute a foe for a missing partner before the script runs.
     * Check the field now, including when the partner fainted earlier this turn. */
    if (g6_is_doubles() && !g6_partner(attacker)) { outcome1(pc, 1); return; }
    Battler d; read_battler(defender, &d);
    Volatile* vd = vol(defender);
    if (!alive(defender) || d.hp >= d.max_hp || (vd && vd->heal_block)) { outcome1(pc, 1); return; }
    u32 heal = (d.max_hp + 1) / 2;
    /* Mega Launcher's: three quarters (Showdown's modify(maxhp, 0.75)) */
    if (g6_ability_of(attacker) == AB6_MEGA_LAUNCHER) heal = (d.max_hp * 3072 + 2047) / 4096;
    if (heal > d.max_hp - d.hp) heal = d.max_hp - d.hp;
    wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, (u32)-(s32)heal);
    outcome1(pc, 0);
}

/* -- Venom Drench: only a poisoned target (to the fail branch else) */
static void cmd6_venom_drench(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    outcome1(pc, !(has_joutai(defender, 3) || has_joutai(defender, 4)));
}

/* -- Topsy-Turvy: the target's stat stages each turned the other way; fails when they're all 0 */
static void cmd6_topsy_turvy(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    int any = 0;
    for (u32 field = 0xE6; field <= 0xEC; field++) any |= (pokemonGetStatus(defender, 0, field, 0) & 0xFF) != 6;
    if (!any || !alive(defender)) { outcome1(pc, 1); return; }
    for (u32 field = 0xE6; field <= 0xEC; field++) pokemonSetStatus(defender, 0, field, 0, 12 - (pokemonGetStatus(defender, 0, field, 0) & 0xFF));
    outcome1(pc, 0);
}

/* the status moves above, as ws_status_move / ws_aimed_move write them */
static void g6_build_soak(const G6Move* m) { (void)m; ws_ext_aimed(X6_TYPES, T6_SOAK, M6_TRANSFORMED_WATER); }
static void g6_build_trick_or_treat(const G6Move* m) { (void)m; ws_ext_aimed(X6_TYPES, T6_TRICK_OR_TREAT, M6_GHOST_ADDED); }
static void g6_build_forests_curse(const G6Move* m) { (void)m; ws_ext_aimed(X6_TYPES, T6_FORESTS_CURSE, M6_GRASS_ADDED); }
static void g6_build_reflect_type(const G6Move* m) { (void)m; ws_ext_aimed(X6_TYPES, T6_REFLECT_TYPE, M6_TYPE_LIKE); }
static void g6_build_simple_beam(const G6Move* m) { (void)m; ws_ext_aimed(X6_ABILITY, 0, M6_ACQUIRED_SIMPLE); }
static void g6_build_entrainment(const G6Move* m) { (void)m; ws_ext_aimed(X6_ABILITY, 1, M6_ACQUIRED); }
static void g6_build_guard_split(const G6Move* m) { (void)m; ws_ext_aimed(X6_SPLIT, 0, M6_SHARED_GUARD); }
static void g6_build_power_split(const G6Move* m) { (void)m; ws_ext_aimed(X6_SPLIT, 1, M6_SHARED_POWER); }
static void g6_build_bestow(const G6Move* m)
{
    enum { FAIL = 1 };
    (void)m;
    ws_check_attack_allowed();
    ws_ext(X6_BESTOW); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_say(M6_RECEIVED);
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
static void g6_build_topsy_turvy(const G6Move* m) { (void)m; ws_ext_aimed(X6_TOPSY_TURVY, 0, M6_STATS_REVERSED); }
/* Heal Pulse: its heal shown as the target's HP rising */
static void g6_build_heal_pulse(const G6Move* m)
{
    enum { FAIL = 1 };
    (void)m;
    ws_check_attack_allowed();
    ws_sub_blocked(L(FAIL));
    ws_check_accuracy(S_HIT_MISS, 0);   /* (it never misses: the check is Protect's) */
    ws_ext(X6_HEAL_PULSE); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_set_word_bits(A_FLAGS, 0x100);
    ws_apply_damage_and_update_hp(B_DEFENDER);
    ws_wait_hp_animation(B_DEFENDER);
    ws_say(M6_HP_RESTORED);
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
/* Venom Drench: Attack, Sp. Atk and Speed of a poisoned target down one each */
static void g6_build_venom_drench(const G6Move* m)
{
    enum { FAIL = 1, STATS = 2 };
    (void)m;
    ws_check_attack_allowed();
    ws_sub_blocked(L(FAIL));
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_ext(X6_VENOM_DRENCH); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_g6_stat(0, 1, -1, L(STATS), L(STATS + 1));
    ws_g6_stat(0, 4, -1, L(STATS + 2), L(STATS + 3));
    ws_g6_stat(0, 3, -1, L(STATS + 4), L(STATS + 5));
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
/* the moves with no effect but their message (Celebrate, Hold Hands, Happy Hour) */
static void g6_build_say_only(u32 key)
{
    ws_check_attack_allowed();
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_say(key);
    ws_jump(S_MOVE_END);
}
/* X6_NEEDS_PARTNER label: to label ("But it failed!") without a partner in a double battle (Hold Hands, Rage Powder:
 * Showdown's activePerHalf, adjacentAlly) */
static void cmd6_needs_partner(u32 pc)
{
    gptr p = g6_is_doubles() ? g6_partner(fightTargetGetPtrAsNowFightType(0x11, 0)) : 0;
    x6_branch(pc, !p || !alive(p));
}
static void g6_build_celebrate(const G6Move* m) { (void)m; g6_build_say_only(M6_CELEBRATE); }
static void g6_build_hold_hands(const G6Move* m)
{
    (void)m;
    ws_check_attack_allowed();
    ws_ext(X6_NEEDS_PARTNER); ws_to(S_FAILED);
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_say(M6_HOLD_HANDS);
    ws_jump(S_MOVE_END);
}
static void g6_build_happy_hour(const G6Move* m) { (void)m; g6_build_say_only(M6_HAPPY_HOUR); }

/* -- the moves that play another's script: Volt Switch as U-turn, Phantom Force as Shadow Force, Hold Back as False
 * Swipe, Infestation as Wrap, Dragon Tail and Circle Throw: the hit, then the target forced out as Roar does */
static void g6_build_volt_switch(const G6Move* m) { (void)m; ws_hit(after_u_turn); }
static void g6_build_phantom_force(const G6Move* m) { (void)m; ws_jump(effect_scripts[EFFECT_SHADOW_FORCE - EFFECT_FIRST]); }
static void g6_build_hold_back(const G6Move* m) { (void)m; ws_jump(colo_effect_script(101)); }
static void g6_build_infestation(const G6Move* m) { (void)m; ws_jump(colo_effect_script(42)); }
static void after_drag(void)
{
    enum { STAY = 30 };
    ws_ext(X6_DRAG); ws_to(L(STAY));
    ws_force_random_switch(L(STAY));
    ws_label(STAY);
}
/* X6_DRAG label: on when the hit landed on the target itself (not a substitute) and it still stands */
static void cmd6_drag(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    gptr waza = pokemonGetStatus(fightTargetGetPtrAsNowFightType(0x11, 0), 0, 0xD9, 0);
    x6_branch(pc, !alive(defender) || !landed() || !wazaGetStatus(waza, 0, 0x2E, 0) || fightOutPokemonGetJoutaiMigawariHp(defender));
}
static void g6_build_drag(const G6Move* m) { (void)m; ws_hit(after_drag); }
/* X6_RED_CARD label: a Red Card's forced switch (host/gen6_items.inc s6i_red_card), with the attacker swapped in as the
 * defender: one of its trainer's others that can come in, at random, put down for the switch as the game's Roar puts
 * its pick (wsCmd8F: floor 0x45, the defender's 0x121 and 0x119), but never failing on the levels, and without Roar's
 * own switch script, which plays the move again and ends the move from inside the card's script (the battle hung
 * there). To label when there is none */
static void cmd6_red_card(u32 pc)
{
    gptr out = fightTargetGetPtrAsNowFightType(0x12, 0);
    gptr trainer = out ? fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, out) : 0;
    gptr in[6];
    u32 n = 0;
    for (u32 m = 0; trainer && m < 6; m++) {
        gptr p = fightTrainerGetStatus(trainer, 0, 0x45, m);
        if (p && (fightPokemonCheckFightOut(p) & 0xFF) && !fightTrainerCheckFightPokemonFightOut(trainer, p)) in[n++] = p;
    }
    s16 entry = n ? (s16)pokemonGetStatus(in[GSrand() % n], 0, 0xCE, 0) : -1;
    if (entry < 0) { x6_branch(pc, 1); return; }
    fightFloorSetStatus(0, 0, 0x45, 0, out);
    pokemonSetStatus(out, 0, 0x121, 0, (u32)entry);
    pokemonSetStatus(out, 0, 0x119, 0, 1);
    if (logging()) colo_log("gen6: Red Card sends in entry %d of %u\n", entry, n);
    x6_branch(pc, 0);
}
/* Hyperspace Hole, Hyperspace Fury: the hit through the target's protection, which it loses (as Shadow Force's) */
static void after_breaks_protect(void)
{
    enum { UNPROTECTED = 30 };
    ws_ext(X_BROKE_THROUGH); ws_to(L(UNPROTECTED));
    ws_print_message(MSG(M_BROKE_THROUGH));
    ws_wait_message(0x40);
    ws_label(UNPROTECTED);
    g6_after_hit();
}
static void g6_build_breaks_protect(const G6Move* m) { (void)m; ws_hit(after_breaks_protect); }

/* ---- the field's and the sides' conditions of generations 5 and 6 ---- */
static gptr s6_say[M6_LAST - 0x600], s6_grassy_heals, s6_kings_shield, s6_spiky_hurts, s6_powder;
static gptr s6_sea_of_fire_hurts, s6_sky_drop_skip, s6_future_immune;
static gptr g6_say(u32 key) { build_scripts(); return key >= 0x600 && key < M6_LAST ? s6_say[key - 0x600] : 0; }
static int g6_side(gptr out) { return side_of_out(out); }
static int g6_is_grounded(gptr out) { if (!out) return 0; Battler b; read_battler(out, &b); return !g6_airborne(out, &b); }

/* -- Wonder Room, Magic Room (5 turns; used again while it lasts, it ends: Showdown's pseudoWeather restart) */
static void cmd6_room(u32 pc)
{
    u8* room = rd8(pc + 2) ? &g6.magic_room : &g6.wonder_room;
    if (*room) { *room = 0; outcome1(pc, 2); return; }
    *room = 5;
    outcome1(pc, 0);
}
static void g6_build_room(int magic)
{
    ws_check_attack_allowed();
    ws_ext(X6_ROOM); ws_b((u32)magic); ws_to(L(40)); ws_to(L(41));
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_say(magic ? M6_MAGIC_ROOM : M6_WONDER_ROOM);
    ws_jump(S_MOVE_END);
    ws_label(41);
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_say(magic ? M6_MAGIC_ROOM_ENDS : M6_WONDER_ROOM_ENDS);
    ws_jump(S_MOVE_END);
    ws_label(40);
    ws_jump(S_FAILED);
}
static void g6_build_wonder_room(const G6Move* m) { (void)m; g6_build_room(0); }
static void g6_build_magic_room(const G6Move* m) { (void)m; g6_build_room(1); }

/* -- the terrains: 5 turns; fails when the same one is up */
static void cmd6_terrain(u32 pc)
{
    u32 kind = rd8(pc + 2);
    if (g6.terrain == kind) { outcome1(pc, 1); return; }
    g6.terrain = (u8)kind; g6.terrain_turns = g7i_terrain_extender(fightTargetGetPtrAsNowFightType(0x11, 0)) ? 8 : 5;   /* (Terrain Extender) */
    outcome1(pc, 0);
}
static void g6_build_terrain(u32 kind, u32 message)
{
    ws_check_attack_allowed();
    ws_ext(X6_TERRAIN); ws_b(kind); ws_to(L(40)); ws_to(L(40));
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_say(message);
    ws_jump(S_MOVE_END);
    ws_label(40);
    ws_jump(S_FAILED);
}
static void g6_build_electric_terrain(const G6Move* m) { (void)m; g6_build_terrain(G6_TERRAIN_ELECTRIC, M6_ELECTRIC_TERRAIN); }
static void g6_build_grassy_terrain(const G6Move* m) { (void)m; g6_build_terrain(G6_TERRAIN_GRASSY, M6_GRASSY_TERRAIN); }
static void g6_build_misty_terrain(const G6Move* m) { (void)m; g6_build_terrain(G6_TERRAIN_MISTY, M6_MISTY_TERRAIN); }

/* -- the simple ones of a flag: Sticky Web (the foes' side, once), Ion Deluge (this turn), Fairy Lock (the next turn's
 * end; fails while it lasts), Telekinesis (3 turns; not on one already lifted, rooted, or smacked down), Powder and
 * Electrify (the target, this turn; Electrify fails on one that has moved) */
static u32 g6_national_species(gptr out) { return pokemonGetStatus(0, figthOutPokemonGetPokemonDataId(out) & 0xFFFF, 0x65, 0) & 0xFFFF; }
static void cmd6_flag(u32 pc)
{
    u32 n = rd8(pc + 1);
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    G6Volatile* d = g6vol(defender);
    int fail = 0, foes = g6_side(attacker) ^ 1;
    switch (n) {
    case X6_STICKY_WEB: if (foes < 0 || foes > 1 || g6.sticky_web[foes]) fail = 1; else g6.sticky_web[foes] = 1; break;
    case X6_ION_DELUGE: if (g6.ion_deluge) fail = 1; else g6.ion_deluge = 1; break;   /* (once a turn: Showdown's pseudoWeather) */
    case X6_FAIRY_LOCK: if (g6.fairy_lock) fail = 1; else g6.fairy_lock = 2; break;
    case X6_TELEKINESIS:
        if (!d || d->telekinesis || d->smacked_down || has_joutai(defender, J_INGRAIN) || !alive(defender) || g4.gravity ||
            g6_national_species(defender) == 50 || g6_national_species(defender) == 51) fail = 1;   /* (not Diglett nor Dugtrio, nor under Gravity) */
        else d->telekinesis = 3;
        break;
    case X6_POWDER: if (!d || !alive(defender) || d->powder || g6_powder_immune(defender)) fail = 1; else d->powder = 1; break;   /* (a powder move itself) */
    case X6_ELECTRIFY: if (!d || !alive(defender) || colo_gen4_moved(defender)) fail = 1; else d->electrify = 1; break;
    }
    outcome(pc, fail);
}
static void g6_build_flag(u32 command, u32 message, int aimed)
{
    ws_check_attack_allowed();
    if (aimed) ws_sub_blocked(L(40));
    if (aimed) ws_check_accuracy(S_HIT_MISS, 0);
    ws_ext(command); ws_to(L(40)); ws_to(L(40));
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_say(message);
    ws_jump(S_MOVE_END);
    ws_label(40);
    ws_jump(S_FAILED);
}
static void g6_build_sticky_web(const G6Move* m) { (void)m; g6_build_flag(X6_STICKY_WEB, M6_STICKY_WEB, 0); }
static int g6_clear_web(int side) { if (side < 0 || side > 1 || !g6.sticky_web[side]) return 0; g6.sticky_web[side] = 0; return 1; }
static u32 g6_sticky_web_move(void) { return G6MOVE(N_STICKY_WEB); }
static void g6_build_ion_deluge(const G6Move* m) { (void)m; g6_build_flag(X6_ION_DELUGE, M6_ION_DELUGE, 0); }
static void g6_build_fairy_lock(const G6Move* m) { (void)m; g6_build_flag(X6_FAIRY_LOCK, M6_FAIRY_LOCK, 0); }
static void g6_build_telekinesis(const G6Move* m) { (void)m; g6_build_flag(X6_TELEKINESIS, M6_HURLED, 1); }
static void g6_build_powder(const G6Move* m) { (void)m; g6_build_flag(X6_POWDER, M6_POWDER, 1); }
static void g6_build_electrify(const G6Move* m) { (void)m; g6_build_flag(X6_ELECTRIFY, M6_ELECTRIFIED, 1); }

/* -- the guards of a side for this turn (Wide Guard, Quick Guard, Mat Block, Crafty Shield): each fails when its
 * user moves last (Showdown's willAct), and Mat Block but on its user's first turn out */
enum { GUARD_WIDE, GUARD_QUICK, GUARD_MAT, GUARD_CRAFTY };
static int g6_others_to_move(gptr attacker)
{
    for (int i = 0; i < SLOTS; i++) {
        gptr o = g4.b[i].out;
        if (o && o != attacker && alive(o) && fightOutPokemonCheckFightOut(o) == 1 && !colo_gen4_moved(o)) return 1;
    }
    return 0;
}
static void cmd6_guard(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    u32 kind = rd8(pc + 2);
    int side = g6_side(attacker);
    Volatile* v = vol(attacker);
    int fail = side < 0 || side > 1 || !g6_others_to_move(attacker) ||
               (kind == GUARD_MAT && v && v->entered_turn != g4.total_turns + 1 && g4.total_turns != 0);
    if (!fail) {
        u8* guard = kind == GUARD_WIDE ? g6.wide_guard : kind == GUARD_QUICK ? g6.quick_guard : kind == GUARD_MAT ? g6.mat_block : g6.crafty_shield;
        guard[side] = 1;
    }
    outcome1(pc, fail);
}
static void g6_build_guard(u32 kind, u32 message)
{
    ws_check_attack_allowed();
    ws_ext(X6_GUARD); ws_b(kind); ws_to(L(40)); ws_to(L(40));
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_say(message);
    ws_jump(S_MOVE_END);
    ws_label(40);
    ws_jump(S_FAILED);
}
static void g6_build_wide_guard(const G6Move* m) { (void)m; g6_build_guard(GUARD_WIDE, M6_WIDE_GUARD); }
static void g6_build_quick_guard(const G6Move* m) { (void)m; g6_build_guard(GUARD_QUICK, M6_QUICK_GUARD); }
static void g6_build_mat_block(const G6Move* m) { (void)m; g6_build_guard(GUARD_MAT, M6_MAT_BLOCK); }
static void g6_build_crafty_shield(const G6Move* m) { (void)m; g6_build_guard(GUARD_CRAFTY, M6_CRAFTY_SHIELD); }

/* -- King's Shield, Spiky Shield: the game's Protect (its odds in a row), which this one marks as its own kind */
static void cmd6_protect_kind(u32 pc)
{
    G6Volatile* v = g6vol(fightTargetGetPtrAsNowFightType(0x11, 0));
    if (v) v->protect_kind = rd8(pc + 2);
    next(pc, 3);
}
static void g6_build_kings_shield(const G6Move* m) { (void)m; ws_ext(X6_PROTECT_KIND); ws_b(1); ws_jump(rd32(A_EFFECT_TABLE + 111 * 4)); }
static void g6_build_spiky_shield(const G6Move* m) { (void)m; ws_ext(X6_PROTECT_KIND); ws_b(2); ws_jump(rd32(A_EFFECT_TABLE + 111 * 4)); }

/* -- Rototiller (grounded Grass types: Attack and Sp. Atk up one), Flower Shield (Grass types: Defense up one),
 * Magnetic Flux (its side's Plus and Minus: Defense and Sp. Def up one), Aromatic Mist (the partner's Sp. Def):
 * each Pokemon out that qualifies, in turn as the script's target (the game's 0x12 for the stat command); fails when
 * none does */
enum { FB_ROTOTILLER, FB_FLOWER_SHIELD, FB_MAGNETIC_FLUX, FB_AROMATIC_MIST };
static struct { gptr list[SLOTS]; int n, at; gptr defender; } fb;
enum { AB_PLUS_6 = 57, AB_MINUS_6 = 58 };
static int fb_qualifies(u32 kind, gptr attacker, gptr out)
{
    if (!out || !alive(out) || fightOutPokemonCheckFightOut(out) != 1) return 0;
    Battler b; read_battler(out, &b);
    switch (kind) {
    case FB_ROTOTILLER: return has_type(&b, TYPE_GRASS) && !g6_airborne(out, &b);
    case FB_FLOWER_SHIELD: return has_type(&b, TYPE_GRASS);
    case FB_MAGNETIC_FLUX: return g6_side(out) == g6_side(attacker) && (b.ability == AB_PLUS_6 || b.ability == AB_MINUS_6);
    case FB_AROMATIC_MIST: return out != attacker && g6_side(out) == g6_side(attacker);
    }
    return 0;
}
static void cmd6_field_boost_pick(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    u32 kind = rd8(pc + 2);
    fb.n = fb.at = 0;
    fb.defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    gptr order[SLOTS]; int n = speed_order(order);
    for (int i = 0; i < n; i++) if (fb_qualifies(kind, attacker, order[i])) fb.list[fb.n++] = order[i];
    /* Rototiller doesn't fail while a Pokemon out is out of the ground's reach (Showdown's anyAirborne) */
    int airborne = 0;
    if (kind == FB_ROTOTILLER && !fb.n)
        for (int i = 0; i < n; i++) {
            Battler b; read_battler(order[i], &b);
            if (alive(order[i]) && g6_airborne(order[i], &b)) airborne = 1;
        }
    outcome1(pc, fb.n == 0 && !airborne);
}
/* X6_FIELD_BOOST_NEXT label: the next one as the target (fightFloor 0x42, the defender fightTargetGetPtrAsNowFightType reads), or to label when done */
static void cmd6_field_boost_next(u32 pc)
{
    if (fb.at >= fb.n) { fightFloorSetStatus(0, 0, 0x42, 0, fb.defender); x6_branch(pc, 1); return; }
    fightFloorSetStatus(0, 0, 0x42, 0, fb.list[fb.at++]);
    x6_branch(pc, 0);
}
static void g6_build_field_boost(u32 kind, const u8* stats, int n)
{
    enum { FAIL = 40, NEXT, DONE };
    ws_check_attack_allowed();
    ws_ext(X6_FIELD_BOOST_PICK); ws_b(kind); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_label(NEXT);
    ws_ext(X6_FIELD_BOOST_NEXT); ws_to(L(DONE));
    for (int i = 0; i < n; i++) ws_g6_stat(0, stats[i], 1, L(2 + 2 * i), L(3 + 2 * i));
    ws_jump(L(NEXT));
    ws_label(DONE);
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
static void g6_build_rototiller(const G6Move* m) { static const u8 s[] = { 1, 4 }; (void)m; g6_build_field_boost(FB_ROTOTILLER, s, 2); }
static void g6_build_flower_shield(const G6Move* m) { static const u8 s[] = { 2 }; (void)m; g6_build_field_boost(FB_FLOWER_SHIELD, s, 1); }
static void g6_build_magnetic_flux(const G6Move* m) { static const u8 s[] = { 2, 5 }; (void)m; g6_build_field_boost(FB_MAGNETIC_FLUX, s, 2); }
static void g6_build_aromatic_mist(const G6Move* m) { static const u8 s[] = { 5 }; (void)m; g6_build_field_boost(FB_AROMATIC_MIST, s, 1); }

/* -- After You, Quash, Ally Switch, Pledge combinations, and Sky Drop -- */
static int g6_is_doubles(void) { return (fightFloorGetStatus(0, 0, 0x19, 0) & 0xFFFF) >= 2; }
static gptr g6_partner(gptr out);
/* read and write the game's live 8-slot turn-order array (fightFloor 0x59 / 0x5A in both Colosseum and XD) */
static void g6_order_read(gptr ary[8])
{
    for (int i = 0; i < 8; i++) ary[i] = (gptr)fightFloorGetStatus(0, 0, 0x59, (u32)i);
}
static void g6_order_write(const gptr ary[8])
{
    extern gptr colo_low_alloc(u32 size);
    static gptr buf;
    if (!buf) buf = colo_low_alloc(32);
    for (int i = 0; i < 8; i++) wr32(buf + (u32)i * 4, ary[i]);
    fightFloorSetStatus(0, 0, 0x5A, 0, buf);
}
/* move `target` to immediately after `actor` in the remaining turn order (After You, Pledge combo) */
static int g6_order_prioritize(gptr actor, gptr target)
{
    gptr ary[8];
    g6_order_read(ary);
    int pa = -1, pt = -1;
    for (int i = 0; i < 8; i++) {
        if (ary[i] == actor) pa = i;
        if (ary[i] == target) pt = i;
    }
    if (pa < 0 || pt <= pa) return 0;
    for (int k = pt; k > pa + 1; k--) ary[k] = ary[k - 1];
    ary[pa + 1] = target;
    g6_order_write(ary);
    return 1;
}
/* move `target` to the very end of the remaining turn order (Quash) */
static int g6_order_quash(gptr actor, gptr target)
{
    gptr ary[8];
    g6_order_read(ary);
    int pa = -1, pt = -1, last = -1;
    for (int i = 0; i < 8; i++) {
        if (ary[i]) last = i;
        if (ary[i] == actor) pa = i;
        if (ary[i] == target) pt = i;
    }
    if (pa < 0 || pt <= pa || last < pt) return 0;
    for (int k = pt; k < last; k++) ary[k] = ary[k + 1];
    ary[last] = target;
    g6_order_write(ary);
    return 1;
}
static void cmd6_order(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 quash = rd8(pc + 2);
    int ok = g6_is_doubles() && alive(defender) && !colo_gen4_moved(defender);
    if (ok) ok = quash ? g6_order_quash(attacker, defender) : g6_order_prioritize(attacker, defender);
    outcome1(pc, !ok);
}
static void g6_build_after_you(const G6Move* m) { (void)m; ws_ext_aimed(X6_ORDER, 0, M6_AFTER_YOU); }
static void g6_build_quash(const G6Move* m) { (void)m; ws_ext_aimed(X6_ORDER, 1, M6_QUASH); }

/* Ally Switch: swaps the user and its partner's positions on their side in a double battle; moves targeting a slot
 * resolve via colo_gen6_ally_slot (patches/series/82, series-xd 415), and slot-bound Wish / Future Sight move with
 * the position. */
static void g6_swap_slot_joutai(gptr a, gptr b, u16 id)
{
    int ha = has_joutai(a, id), hb = has_joutai(b, id);
    if (ha && !hb) { copy_joutai(b, a, id); end_joutai(a, id); }
    else if (!ha && hb) { copy_joutai(a, b, id); end_joutai(b, id); }
}
static void cmd6_no_ally(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    gptr partner = g6_is_doubles() ? g6_partner(attacker) : 0;
    int side = side_of_out(attacker);
    if (!partner || !alive(partner) || side < 0 || side > 1) { outcome1(pc, 1); return; }
    g6.ally_swapped[side] ^= 1;
    Volatile *va4 = vol(attacker), *vp4 = vol(partner);
    if (va4 && vp4) { u8 tw = va4->wish; va4->wish = vp4->wish; vp4->wish = tw; }
    G6Volatile *va6 = g6vol(attacker), *vp6 = g6vol(partner);
    if (va6 && vp6) {
        u16 tw = va6->wish_hp; va6->wish_hp = vp6->wish_hp; vp6->wish_hp = tw;
        G6Future tf = va6->future; va6->future = vp6->future; vp6->future = tf;
    }
    g6_swap_slot_joutai(attacker, partner, 0x34);
    g6_swap_slot_joutai(attacker, partner, 0x35);
    fightFloorSetStatus(0, 0, 0x42, 0, partner);
    outcome1(pc, 0);
}
static void g6_build_ally_switch(const G6Move* m)
{
    enum { FAIL = 40 };
    (void)m;
    ws_check_attack_allowed();
    ws_ext(X6_NO_ALLY); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_say(M6_SWITCHED_PLACES);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
u32 colo_gen6_ally_slot(u32 side, u32 j)
{
    if (!colo_gen4_rules() || side >= 2 || j >= 2) return j;
    return j ^ g6.ally_swapped[side];
}

/* -- Pledge combinations (Fire Pledge, Water Pledge, Grass Pledge): in doubles, when an ally that has yet to move is
 * using a different Pledge, the first user waits and pulls the partner to move immediately next; the partner then
 * executes the combined 150 BP STAB move and sets Rainbow (Water+Fire, user's side), Sea of Fire (Fire+Grass, foes'
 * side) or Swamp (Grass+Water, foes' side) for 4 turns (Showdown's data/moves.ts). */
static int g6_is_pledge(u32 n) { return n == N_WATER_PLEDGE || n == N_FIRE_PLEDGE || n == N_GRASS_PLEDGE; }
static void cmd6_pledge(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    u32 n = g6_national(fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF);
    int side = side_of_out(attacker);
    if (side >= 0 && side <= 1 && g6.pledge_pending[side] && g6.pledge_user[side] != attacker && g6.pledge_move[side] != n) {
        u32 a = g6.pledge_move[side], b = n;
        g6.pledge_pending[side] = 0; g6.pledge_move[side] = 0; g6.pledge_user[side] = 0;
        if ((a == N_WATER_PLEDGE && b == N_FIRE_PLEDGE) || (a == N_FIRE_PLEDGE && b == N_WATER_PLEDGE)) g6.pledge_combo_now = 1;
        else if ((a == N_FIRE_PLEDGE && b == N_GRASS_PLEDGE) || (a == N_GRASS_PLEDGE && b == N_FIRE_PLEDGE)) g6.pledge_combo_now = 2;
        else g6.pledge_combo_now = 3;
        pc_set(rd32(pc + 6));   /* COMBO */
        return;
    }
    if (side >= 0 && side <= 1 && g6_is_doubles()) {
        gptr partner = g6_partner(attacker);
        if (partner && alive(partner) && !colo_gen4_moved(partner)) {
            u32 pm = g6_national(selected_move(partner));
            if (g6_is_pledge(pm) && pm != n && g6_order_prioritize(attacker, partner)) {
                g6.pledge_pending[side] = 1;
                g6.pledge_move[side] = (u16)n;
                g6.pledge_user[side] = attacker;
                pc_set(rd32(pc + 2));   /* WAIT */
                return;
            }
        }
    }
    g6.pledge_combo_now = 0;
    pc_set(pc + 10);   /* NORMAL */
}
static void cmd6_pledge_after(u32 pc)
{
    u8 combo = g6.pledge_combo_now;
    g6.pledge_combo_now = 0;
    next(pc, 2);
    if (!combo || !landed()) return;
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    int side = side_of_out(attacker), foe = 1 - side;
    if (side < 0 || side > 1) return;
    u32 msg = 0;
    if (combo == 1 && !g6.rainbow[side]) { g6.rainbow[side] = 4; msg = M6_RAINBOW; }
    else if (combo == 2 && !g6.sea_of_fire[foe]) { g6.sea_of_fire[foe] = 4; msg = M6_SEA_OF_FIRE; }
    else if (combo == 3 && !g6.swamp[foe]) { g6.swamp[foe] = 4; msg = M6_SWAMP; }
    if (msg) { build_scripts(); run(g6_say(msg)); }
}
static void after_pledge(void) { ws_ext(X6_PLEDGE_AFTER); }
static void g6_build_pledge(const G6Move* m)
{
    enum { WAIT = 1, COMBO = 2, DO_HIT = 3, MISS = 4, NORM_MISS = 5 };
    (void)m;
    ws_check_attack_allowed();
    ws_ext(X6_PLEDGE); ws_to(L(WAIT)); ws_to(L(COMBO));
    ws_check_accuracy(L(NORM_MISS), 0);
    ws_announce_move(); ws_consume_pp();
    ws_jump(L(DO_HIT));
    ws_label(WAIT);
    ws_announce_move(); ws_consume_pp();
    ws_say(M6_PLEDGE_WAITING);
    ws_jump(S_MOVE_END);
    ws_label(COMBO);
    ws_announce_move(); ws_consume_pp();
    ws_say(M6_PLEDGE_COMBINED);
    ws_check_accuracy(L(MISS), 0);
    ws_label(DO_HIT);
    ws_hit_damage(after_pledge);
    ws_label(NORM_MISS);
    ws_announce_move(); ws_consume_pp();
    ws_label(MISS);
    ws_wait_frames(0x20);
    ws_play_animation(B_DEFENDER, 0x17, 0);
    ws_compat_effectiveness_sound();
    ws_print_result_message();
    ws_wait_message(0x40);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
}

/* -- Rage Powder: Follow Me's (the game's effect 172), which powder immunity lets through (Showdown's onFoeRedirectTarget) */
static void g6_build_rage_powder(const G6Move* m)
{
    (void)m;
    ws_ext(X6_NEEDS_PARTNER); ws_to(L(1));
    ws_jump(colo_effect_script(172));
    ws_label(1);   /* (the canceler once, either way) */
    ws_check_attack_allowed();
    ws_jump(S_FAILED);
}

/* -- the moves of two turns: the first charges (its message; a Power Herb skips it), the second strikes (Freeze Shock,
 * Ice Burn: the hit with its added effect) or raises (Geomancy). Sky Drop: as Fly (the user up and out of reach) */
static void g6_two_turn(u32 message, void (*second)(void))
{
    enum { STRIKE = 1 };
    ws_jump_if_condition_alternate(B_ATTACKER, 0x22, L(STRIKE));
    ws_jump_if_word(4, A_FLAGS, 0x200, L(STRIKE));
    ws_check_attack_allowed();
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(7);
    ws_set_word_bits(A_FLAGS, 0x8000000);
    ws_set_byte(EFFECT_BYTE, 0x4C);   /* charging (MOVE_EFFECT_CHARGING, on the user) */
    ws_apply_primary_effect();
    ws_say(message);
    ws_wait_animation(6);
    ws_power_herb(L(STRIKE + 1));
    ws_label(STRIKE);
    ws_check_attack_allowed();
    ws_label(STRIKE + 1);
    ws_set_byte(EFFECT_BYTE, 0x0C);
    ws_set_byte(A_ANIM_SECOND_TURN, 1);
    ws_clear_effect_condition(B_ATTACKER);
    ws_set_word_bits(A_FLAGS, 0x800);   /* no PP used */
    ws_set_byte(EFFECT_BYTE, 0);
    second();
}
static void g6_second_hit(void) { ws_hit_body(g6_after_hit); }
static void g6_second_geomancy(void)
{
    ws_announce_move();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_g6_stat(1, 4, 2, L(20), L(21));
    ws_g6_stat(1, 5, 2, L(22), L(23));
    ws_g6_stat(1, 3, 2, L(24), L(25));
    ws_jump(S_MOVE_END);
}
static void g6_build_freeze_shock(const G6Move* m) { (void)m; g6_two_turn(M6_FREEZING_LIGHT, g6_second_hit); }
static void g6_build_ice_burn(const G6Move* m) { (void)m; g6_two_turn(M6_FREEZING_AIR, g6_second_hit); }
static void g6_build_geomancy(const G6Move* m) { (void)m; g6_two_turn(M6_ABSORBING_POWER, g6_second_geomancy); }
/* -- Sky Drop: Turn 1 lifts the target (fails on ally, substitute, vanished, >= 200 kg; blocked by Protect with no
 * contact penalty), hides both in the sky and keeps the target from acting or switching; Turn 2 drops the target for
 * 60 BP Flying physical contact damage (Flying-type targets are immune and freed without damage). Gravity, Smack Down,
 * Thousand Arrows or the lifter fainting frees the target. */
static void g6_sky_drop_free(gptr out, int say)
{
    G6Volatile* v = g6vol(out);
    if (!v) return;
    gptr lifter = v->sky_drop_target ? out : v->sky_dropped_by;
    gptr lifted = v->sky_drop_target ? v->sky_drop_target : (v->sky_dropped_by ? out : 0);
    if (!lifter && !lifted) return;
    G6Volatile *vl = g6vol(lifter), *vt = g6vol(lifted);
    if (vl) vl->sky_drop_target = 0;
    if (vt) vt->sky_dropped_by = 0;
    if (lifter) {
        fightOutPokemonSetVisibility(lifter, 1);
        fightOutPokemonInitJoutaiKeep(lifter);
    }
    if (lifted) {
        fightOutPokemonSetVisibility(lifted, 1);
        if (say && alive(lifted)) {
            build_scripts();
            gptr was4b = fightFloorGetStatus(0, 0, 0x4B, 0);
            fightFloorSetStatus(0, 0, 0x4B, 0, lifted);
            run(g6_say(M6_SKY_DROP_FREED));
            fightFloorSetStatus(0, 0, 0x4B, 0, was4b);
        }
    }
}
static void cmd6_sky_drop_up(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    G6Volatile *va = g6vol(attacker), *vd = g6vol(defender);
    g6.sky_drop_turn1 = 1;
    if (!va || !vd || !alive(defender) || side_of_out(attacker) == side_of_out(defender) ||
        fightOutPokemonGetJoutaiMigawariHp(defender) || vd->sky_dropped_by || vd->sky_drop_target ||
        colo_gen4_vanished(defender)) {
        pc_set(rd32(pc + 2));   /* FAIL */
        return;
    }
    if (has_joutai(defender, J_PROTECT)) {
        pc_set(rd32(pc + 6));   /* PROT */
        return;
    }
    Battler d; read_battler(defender, &d);
    if (g6_weight(&d, fightTargetGetPtrAsNowFightType(0x11, 0)) >= 2000) {
        pc_set(rd32(pc + 10));   /* HEAVY */
        return;
    }
    va->sky_drop_target = defender;
    vd->sky_dropped_by = attacker;
    fightOutPokemonSetVisibility(attacker, 0);
    fightOutPokemonSetVisibility(defender, 0);
    pc_set(pc + 14);   /* OK */
}
static void cmd6_sky_drop_down(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    G6Volatile* va = g6vol(attacker);
    gptr target = va ? va->sky_drop_target : 0;
    G6Volatile* vt = g6vol(target);
    g6.sky_drop_turn1 = 0;
    if (va) va->sky_drop_target = 0;
    if (vt) vt->sky_dropped_by = 0;
    fightOutPokemonSetVisibility(attacker, 1);
    if (target) {
        fightOutPokemonSetVisibility(target, 1);
        fightFloorSetStatus(0, 0, 0x42, 0, target);
    }
    if (!target || !alive(target)) { pc_set(rd32(pc + 2)); return; }   /* FAIL */
    Battler d; read_battler(target, &d);
    if (has_type(&d, TYPE_FLYING)) {
        fightFloorSetStatus(0, 0, 0x4B, 0, target);
        pc_set(rd32(pc + 6));   /* IMMUNE */
        return;
    }
    pc_set(pc + 10);   /* DROP HIT */
}
static void cmd6_sky_drop_after(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    if (!alive(defender)) { x6_branch(pc, 1); return; }
    fightFloorSetStatus(0, 0, 0x4B, 0, defender);
    x6_branch(pc, 0);
}
static void after_sky_drop(void)
{
    enum { DONE = 30 };
    ws_ext(X6_SKY_DROP_AFTER); ws_to(L(DONE));
    ws_say(M6_SKY_DROP_FREED);
    ws_label(DONE);
}
static void g6_build_sky_drop(const G6Move* m)
{
    enum { DROP = 1, FAIL, PROT, HEAVY, IMMUNE };
    (void)m;
    ws_jump_if_condition_alternate(B_ATTACKER, 0x22, L(DROP));
    ws_jump_if_word(4, A_FLAGS, 0x200, L(DROP));
    ws_check_attack_allowed();
    ws_ext(X6_SKY_DROP_UP); ws_to(L(FAIL)); ws_to(L(PROT)); ws_to(L(HEAVY));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(7);
    ws_set_word_bits(A_FLAGS, 0x8000000);
    ws_set_byte(EFFECT_BYTE, 0x4C);   /* charging (0x22) so Turn 2 runs Sky Drop */
    ws_apply_primary_effect();
    ws_say(M6_SKY_DROP);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
    ws_label(PROT);
    ws_announce_move(); ws_consume_pp();
    ws_say(M6_PROTECTED);
    ws_jump(S_MOVE_END);
    ws_label(HEAVY);
    ws_announce_move(); ws_consume_pp();
    ws_say(M6_SKY_DROP_HEAVY);
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
    ws_label(DROP);
    ws_check_attack_allowed();
    ws_set_byte(EFFECT_BYTE, 0x0C);
    ws_set_byte(A_ANIM_SECOND_TURN, 1);
    ws_clear_effect_condition(B_ATTACKER);
    ws_set_word_bits(A_FLAGS, 0x800);   /* no PP used on Turn 2 */
    ws_set_byte(EFFECT_BYTE, 0);
    ws_ext(X6_SKY_DROP_DOWN); ws_to(L(FAIL)); ws_to(L(IMMUNE));
    ws_hit_body(after_sky_drop);
    ws_label(IMMUNE);
    ws_announce_move();
    ws_wait_frames(0x20);
    ws_print_message(GM_DOESNT_AFFECT);
    ws_wait_message(0x40);
    ws_say(M6_SKY_DROP_FREED);
    ws_jump(S_MOVE_END);
}

/* -- Parting Shot: the target's Attack and Sp. Atk down one, then the user switches out as U-turn's does (Showdown's
 * generation 6: whether or not they fell; generation 7's, M_GEN7_MOVES: only when one of them changed) */
static void after_u_turn(void);
static void g6_build_parting_shot(const G6Move* m)
{
    (void)m;
    enum { STAYS = 24 };
    ws_check_attack_allowed();
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_ext(X7_FIRST); ws_b(S7_PARTING_BEFORE);   /* (host/gen7_moves.inc) */
    ws_g6_stat(0, 1, -1, L(20), L(21));
    ws_g6_stat(0, 4, -1, L(22), L(23));
    ws_ext(X7_FIRST); ws_b(S7_PARTING_KEPT); ws_to(L(STAYS));
    after_u_turn();
    ws_label(STAYS);
    ws_jump(S_MOVE_END);
}

/* ---- at a move's start and end, and the turn's: the guards' and shields' protection ----
 * The game's own Protect (condition 0x2B) is what stops a move (its several checks, the message, Feint): for the
 * move being used, a Pokemon behind its side's guard gets it, where the guard stops the move, and one behind King's
 * Shield loses it, where the move is a status move King's Shield lets through; it's put back once the move is over. */
enum { J_PROTECT_6 = 0x2B };
static struct { gptr given[SLOTS], taken[SLOTS]; int ngiven, ntaken; gptr shielded_by; u8 shield_kind; u16 move, lent_flag; } pr;
static void g6a_move_over(void);
static void g6a_move_starts(gptr attacker, u32 move);
static void g6a_move_ends(void);
static void g6i_move_ends(gptr attacker);
static void g6_move_over(void)
{
    g6a_move_over();
    for (int i = 0; i < pr.ngiven; i++) if (pr.given[i]) end_joutai(pr.given[i], J_PROTECT_6);
    for (int i = 0; i < pr.ntaken; i++) if (pr.taken[i]) start_joutai(pr.taken[i], J_PROTECT_6, 0);
    pr.ngiven = pr.ntaken = 0;
    if (pr.lent_flag) { wazaSetStatus(0, pr.lent_flag, 0xE, 0, 0); pr.lent_flag = 0; }   /* (Crafty Shield's: below) */
}
static int g6_priority_bonus(gptr out, u32 move);
static u32 g6_priority(gptr attacker, u32 move) { (void)attacker; return wazaGetStatus(0, move, 4, 0) & 0xFF; }   /* (the row's priority) */
static void g6_move_starts(gptr attacker, u32 move)
{
    g6_move_over();
    pr.shielded_by = 0; pr.shield_kind = 0; pr.move = (u16)move;
    g6.pledge_combo_now = 0;
    g6.sky_drop_turn1 = 0;
    g6.beat_up_done = 0;
    g6a_move_starts(attacker, move);
    if (attacker && move) g7_move_starts(attacker, move);   /* (Beak Blast's and Shell Trap's turn, a move that ignores abilities) */
    if (attacker && move) g6z_move_starts(attacker, move);   /* (its Z-Move: host/gen6_zmove.inc) */
    if (!attacker || !move) return;
    u32 power = wazaGetStatus(0, move, 7, 0) & 0xFFFF, range = wazaGetStatus(0, move, 5, 0) & 0xFF;
    int priority = (s8)g6_priority(attacker, move) + g6_priority_bonus(attacker, move);
    for (int i = 0; i < SLOTS; i++) {
        gptr o = g4.b[i].out;
        if (!o || o == attacker || !alive(o) || fightOutPokemonCheckFightOut(o) != 1) continue;
        int side = g6_side(o);
        if (side < 0 || side > 1) continue;
        G6Volatile* v = g6vol(o);
        if (has_joutai(o, J_PROTECT_6)) {
            if (v && v->protect_kind == 1 && !power && pr.ntaken < SLOTS) { end_joutai(o, J_PROTECT_6); pr.taken[pr.ntaken++] = o; }
            continue;
        }
        /* Crafty Shield: any status move aimed at a Pokemon (not the user's own, the field's or a side's: range 5 and
         * 7), a partner's too, and one Protect lets through, for which the move lends itself Protect's flag till it's
         * over (Showdown's onTryHit: all but self and all targets). The game's scripts without a Protect check of
         * their own (Transform's; Mean Look's at a Pokemon that can still escape) ask first: X6_CRAFTY */
        int crafty = g6.crafty_shield[side] && !power && (range == 0 || range == 4 || range == 6);
        int guarded = (g6.wide_guard[side] && (range == 4 || range == 6) && power) ||   /* (not a status move: gen6's) */
                      (g6.quick_guard[side] && priority > 0) ||
                      (g6.mat_block[side] && power) || crafty;
        if (crafty && !pr.lent_flag && !(wazaGetStatus(0, move, 0xE, 0) & 0xFF)) { wazaSetStatus(0, move, 0xE, 0, 1); pr.lent_flag = (u16)move; }
        if (guarded && pr.ngiven < SLOTS) { start_joutai(o, J_PROTECT_6, 0); pr.given[pr.ngiven++] = o; }
    }
}
/* the move is over: King's Shield lowers by 2 the Attack of one whose contact move it stopped; Spiky Shield hurts it
 * an eighth (Showdown's onTryHit on the shield) */
static void g6_move_ends(gptr attacker)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    G6Volatile* v = g6vol(defender);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    int stopped = !g6.sky_drop_turn1 && v && v->protect_kind && has_joutai(defender, J_PROTECT_6) && !landed() && (move_flags(move) & FLAG_CONTACT || (g6_flags(move) & G6F_CONTACT))
        && !g7a_no_contact(attacker);   /* (Long Reach, Protective Pads) */
    if (stopped && alive(attacker)) {
        Battler a; read_battler(attacker, &a);
        build_scripts();
        fightFloorSetStatus(0, 0, 0x4B, 0, attacker);
        if (v->protect_kind == 1) { g6_stat_source(defender); run(s6_kings_shield); g6_stat_source(0); }   /* (the holder's drop: Defiant answers) */
        else if (v->protect_kind == 2 && a.ability != AB_MAGIC_GUARD) {   /* (Baneful Bunker's 3: host/gen7_moves.inc) */
            /* the move's state fresh for the hurt (its miss keeps the game's HP command from taking any), then back,
             * as the hazards' hurt does (hurt_by) */
            extern gptr colo_low_alloc(u32 size);
            static gptr saved;
            if (!saved) saved = colo_low_alloc(0xC0);
            gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
            fightWazaBiosCopy(saved, waza);
            fightWazaInitJoutai(waza);
            run_hp_script(attacker, s6_spiky_hurts, -divided(-(s32)a.max_hp, 8));
            fightWazaBiosCopy(waza, saved);
        }
    }
    /* Sky Drop: if the lifter was stopped on Turn 2 (paralysis/sleep/confusion/flinch) and lost 0x22, free the target;
     * or if a lifter fainted during this move, announce the target freed */
    {
        G6Volatile* va = g6vol(attacker);
        if (va && va->sky_drop_target && !has_joutai(attacker, 0x22)) g6_sky_drop_free(attacker, 1);
    }
    if (g6.sky_drop_freed_pending) {
        gptr freed = g6.sky_drop_freed_pending;
        g6.sky_drop_freed_pending = 0;
        if (alive(freed)) {
            build_scripts();
            gptr was4b = fightFloorGetStatus(0, 0, 0x4B, 0);
            fightFloorSetStatus(0, 0, 0x4B, 0, freed);
            run(g6_say(M6_SKY_DROP_FREED));
            fightFloorSetStatus(0, 0, 0x4B, 0, was4b);
        }
    }
    g6.pledge_combo_now = 0;
    g6.sky_drop_turn1 = 0;
    g7_move_ends(attacker, defender, stopped, move);
    g7i_seeds();   /* (a terrain the move started: its Seeds) */
    g6_move_over();
    g6a_move_ends();
    g6i_move_ends(attacker);
}

/* the end of each turn: the field's turns (the terrains, Wonder and Magic Room, Fairy Lock), Pledge side conditions,
 * and Telekinesis' */
static void g6_turn_end_field(void)
{
    build_scripts();
    if (colo_turn_end_by_effect() && s_turn_part == TP_FIELD) {   /* generation 5's: Showdown's field order (27) */
        if (g6.water_sport && !--g6.water_sport) run(g6_say(M6_WATER_SPORT_ENDS));
        if (g6.mud_sport && !--g6.mud_sport) run(g6_say(M6_MUD_SPORT_ENDS));
        if (g6.wonder_room && !--g6.wonder_room) run(g6_say(M6_WONDER_ROOM_ENDS));
        if (g6.magic_room && !--g6.magic_room) run(g6_say(M6_MAGIC_ROOM_ENDS));
        if (g6.terrain && !--g6.terrain_turns) { g6.terrain = 0; run(g6_say(M6_TERRAIN_ENDS)); }
        if (g6.fairy_lock) g6.fairy_lock--;
    } else if (!colo_turn_end_by_effect()) {
    if (g6.terrain && !--g6.terrain_turns) { g6.terrain = 0; run(g6_say(M6_TERRAIN_ENDS)); }
    if (g6.wonder_room && !--g6.wonder_room) run(g6_say(M6_WONDER_ROOM_ENDS));
    if (g6.magic_room && !--g6.magic_room) run(g6_say(M6_MAGIC_ROOM_ENDS));
    if (g6.fairy_lock) g6.fairy_lock--;
    if (g6.mud_sport && !--g6.mud_sport) run(g6_say(M6_MUD_SPORT_ENDS));
    if (g6.water_sport && !--g6.water_sport) run(g6_say(M6_WATER_SPORT_ENDS));
    }
    if (colo_turn_end_part(TP_SIDES))
    for (int side = 0; side < 2; side++) {
        if (g6.rainbow[side] && !--g6.rainbow[side]) { fightFloorSetStatus(0, 0, 0x36, 0, side_first(side)); run(g6_say(M6_RAINBOW_ENDS)); }
        if (g6.sea_of_fire[side] && !--g6.sea_of_fire[side]) { fightFloorSetStatus(0, 0, 0x36, 0, side_first(side)); run(g6_say(M6_SEA_OF_FIRE_ENDS)); }
        if (g6.swamp[side] && !--g6.swamp[side]) { fightFloorSetStatus(0, 0, 0x36, 0, side_first(side)); run(g6_say(M6_SWAMP_ENDS)); }
    }
    g7_turn_end_field();   /* (Aurora Veil, with the sides') */
    if (colo_turn_end_part(TP_TELEKINESIS))
    for (int i = 0; i < SLOTS; i++) {
        G6Volatile* v = &g6.b[i];
        if (v->out && v->telekinesis && !--v->telekinesis && alive(v->out)) { fightFloorSetStatus(0, 0, 0x4B, 0, v->out); run(g6_say(M6_TELEKINESIS_ENDS)); }
    }
}
/* each Pokemon's end of the turn: Grassy Terrain gives a grounded one a sixteenth back (before Leftovers), and
 * Sea of Fire hurts non-Fire types an eighth */
static void g6a_turn_end(gptr out);
static void g6_turn_end_battler(gptr out)
{
    if (!colo_turn_end_by_effect()) g6a_turn_end(out);   /* (generation 5's order: colo_gen4_turn_end_battler) */
    g7_turn_end_battler(out);
    Battler b; read_battler(out, &b);
    int side = g6_side(out);
    if (side >= 0 && side <= 1 && g6.sea_of_fire[side] && b.hp && !has_type(&b, TYPE_FIRE) && b.ability != AB_MAGIC_GUARD) {
        build_scripts();
        run_hp_script(out, s6_sea_of_fire_hurts, -divided(-(s32)b.max_hp, 8));
        read_battler(out, &b);
    }
    Volatile* v = vol(out);
    if (g6.terrain != G6_TERRAIN_GRASSY || !b.hp || b.hp >= b.max_hp || g6_airborne(out, &b) || (v && v->heal_block)) return;
    build_scripts();
    run_hp_script(out, s6_grassy_heals, -divided((s32)b.max_hp, 16));
}
/* a Pokemon comes out onto Sticky Web: grounded, its Speed down one (Clear Body and the like stop it) */
enum { AB_CLEAR_BODY_6 = 29, AB_WHITE_SMOKE_6 = 73, AB_CONTRARY_6 = 127, AB_SIMPLE_6B = 86, AB_DEFIANT_6 = 129, AB_COMPETITIVE_6 = 173 };
static void g6a_answer_drop(gptr target);
static void g6a_move_ends(void);
static void g6_entry_hazards(gptr out, int s, const Battler* b)
{
    if (s < 0 || s > 1 || !g6.sticky_web[s] || g6_airborne(out, b)) return;
    build_scripts();
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    run(g6_say(M6_CAUGHT_WEB));
    if (b->ability == AB_CLEAR_BODY_6 || b->ability == AB_WHITE_SMOKE_6) return;
    if (fightSideIsJoutaiDataId(side_ptr(s), 0x4C) == 1) return;   /* (its side's Mist stops it) */
    int stage = (int)(pokemonGetStatus(out, 0, 0xEA, 0) & 0xFF), by = b->ability == AB_SIMPLE_6B ? 2 : 1;
    if (b->ability == AB_CONTRARY_6) by = -by;
    int to = stage - by; if (to < 0) to = 0; if (to > 12) to = 12;
    if (to == stage) return;
    pokemonSetStatus(out, 0, 0xEA, 0, (u32)to);
    run(g6_say(M6_SPEED_FELL));
    /* the web is the foes': Defiant and Competitive answer at once (Showdown's boost from the foe's active) */
    if (to < stage) { g6a_answer_drop(out); g6a_move_ends(); }
}
/* Sky Drop (lifted target cannot move) and Powder (a Fire move explodes, a quarter of its HP, before the move) */
static gptr s6_hoopa_cant;
enum { SP_HOOPA = 720 + NEW_SPECIES };
static gptr g6_cant_use(gptr out, u32 move)
{
    G6Volatile* v = g6vol(out);
    if (!v) return 0;
    if (v->sky_dropped_by) { build_scripts(); return s6_sky_drop_skip; }
    { gptr chopped = g7_cant_use(out, move); if (chopped) return chopped; }   /* (Throat Chop: host/gen7_moves.inc) */
    { gptr extreme = g6m_cant_use(out, move); if (extreme) return extreme; }   /* (the extreme weathers: host/gen6_mega.inc) */
    { gptr z = g6z_script(out, move & 0xFFFF); if (z) return z; }   /* (a Z-Move: host/gen6_zmove.inc) */
    /* Hyperspace Fury: Hoopa Confined can't (Showdown's onTry: only Hoopa Unbound, its own row) */
    if (g6_national(move) == N_HYPERSPACE_FURY && (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) == SP_HOOPA) { build_scripts(); return s6_hoopa_cant; }
    if (!v->powder || used_type(out, move & 0xFFFF) != TYPE_FIRE) return 0;
    build_scripts();
    Battler b; read_battler(out, &b);
    wazaSetStatus(pokemonGetStatus(out, 0, 0xD9, 0), 0, 0x2D, 0, b.ability == AB_MAGIC_GUARD ? 0 : (u32)-divided(-(s32)b.max_hp, 4));
    return s6_powder;
}

/* the scripts these need, built with the port's (build_scripts) */
static void g6_build_field_scripts(void)
{
    for (u32 k = 0x600; k < M6_LAST; k++) { gptr start = ws_begin(); build_say(MSG(k)); s6_say[k - 0x600] = ws_end(start); }
    { gptr start = ws_begin(); build_end_heal(MSG(M6_GRASSY_HEALS)); s6_grassy_heals = ws_end(start); }
    { gptr start = ws_begin(); build_weather_hurts(MSG(M6_GOT_HURT)); s6_spiky_hurts = ws_end(start); }
    { gptr start = ws_begin(); build_weather_hurts(MSG(M6_SEA_OF_FIRE_HURTS)); s6_sea_of_fire_hurts = ws_end(start); }
    { gptr start = ws_begin(); ws_end_move(); s6_sky_drop_skip = ws_end(start); }
    { gptr start = ws_begin(); ws_announce_move(); ws_consume_pp(); ws_say(M6_HOOPA_CANT); ws_jump(S_MOVE_END); s6_hoopa_cant = ws_end(start); }
    {
        gptr start = ws_begin();
        ws_say(M6_FUTURE_TOOK);
        ws_print_message(GM_DOESNT_AFFECT);
        ws_wait_message(0x40);
        ws_end_sequence();
        s6_future_immune = ws_end(start);
    }
    {   /* King's Shield: the attacker's Attack down two */
        gptr start = ws_begin();
        ws_g6_stat(1, 1, -2, L(1), L(2));
        ws_end_sequence();
        s6_kings_shield = ws_end(start);
    }
    {   /* Powder's explosion: its message, the HP, and the move is over */
        gptr start = ws_begin();
        ws_announce_move();
        ws_say(M6_POWDER_EXPLODES);
        ws_set_word_bits(A_FLAGS, 0x100100);
        ws_apply_damage_and_update_hp(B_ATTACKER);
        ws_wait_hp_animation(B_ATTACKER);
        ws_handle_fainted_battler(B_ATTACKER, 0, 0);
        ws_jump(S_MOVE_END);
        s6_powder = ws_end(start);
    }
}

static void g6_install_builders(void)
{
    static const struct { u16 num; void (*build)(const G6Move*); } own[] = {
        { N_SMACK_DOWN, g6_build_smack_down }, { N_THOUSAND_ARROWS, g6_build_smack_down }, { N_THOUSAND_WAVES, g6_build_waves },
        { N_CLEAR_SMOG, g6_build_clear_smog }, { N_FELL_STINGER, g6_build_fell_stinger }, { N_FINAL_GAMBIT, g6_build_final_gambit },
        { N_SYNCHRONOISE, g6_build_synchronoise }, { N_INCINERATE, g6_build_incinerate },
        { N_SOAK, g6_build_soak }, { N_TRICK_OR_TREAT, g6_build_trick_or_treat }, { N_FORESTS_CURSE, g6_build_forests_curse },
        { N_REFLECT_TYPE, g6_build_reflect_type }, { N_SIMPLE_BEAM, g6_build_simple_beam }, { N_ENTRAINMENT, g6_build_entrainment },
        { N_GUARD_SPLIT, g6_build_guard_split }, { N_POWER_SPLIT, g6_build_power_split }, { N_BESTOW, g6_build_bestow },
        { N_TOPSY_TURVY, g6_build_topsy_turvy }, { N_HEAL_PULSE, g6_build_heal_pulse }, { N_VENOM_DRENCH, g6_build_venom_drench },
        { N_CELEBRATE, g6_build_celebrate }, { N_HOLD_HANDS, g6_build_hold_hands }, { N_HAPPY_HOUR, g6_build_happy_hour },
        { N_VOLT_SWITCH, g6_build_volt_switch }, { N_PHANTOM_FORCE, g6_build_phantom_force }, { N_HOLD_BACK, g6_build_hold_back },
        { N_INFESTATION, g6_build_infestation }, { N_DRAGON_TAIL, g6_build_drag }, { N_CIRCLE_THROW, g6_build_drag },
        { N_HYPERSPACE_HOLE, g6_build_breaks_protect }, { N_HYPERSPACE_FURY, g6_build_breaks_protect },
        { N_WONDER_ROOM, g6_build_wonder_room }, { N_MAGIC_ROOM, g6_build_magic_room },
        { N_ELECTRIC_TERRAIN, g6_build_electric_terrain }, { N_GRASSY_TERRAIN, g6_build_grassy_terrain }, { N_MISTY_TERRAIN, g6_build_misty_terrain },
        { N_AUTOTOMIZE, g6_build_autotomize }, { N_STICKY_WEB, g6_build_sticky_web }, { N_ION_DELUGE, g6_build_ion_deluge }, { N_FAIRY_LOCK, g6_build_fairy_lock },
        { N_TELEKINESIS, g6_build_telekinesis }, { N_POWDER, g6_build_powder }, { N_ELECTRIFY, g6_build_electrify },
        { N_WIDE_GUARD, g6_build_wide_guard }, { N_QUICK_GUARD, g6_build_quick_guard }, { N_MAT_BLOCK, g6_build_mat_block },
        { N_CRAFTY_SHIELD, g6_build_crafty_shield }, { N_KINGS_SHIELD, g6_build_kings_shield }, { N_SPIKY_SHIELD, g6_build_spiky_shield },
        { N_ROTOTILLER, g6_build_rototiller }, { N_FLOWER_SHIELD, g6_build_flower_shield }, { N_MAGNETIC_FLUX, g6_build_magnetic_flux },
        { N_AROMATIC_MIST, g6_build_aromatic_mist }, { N_AFTER_YOU, g6_build_after_you }, { N_QUASH, g6_build_quash },
        { N_ALLY_SWITCH, g6_build_ally_switch }, { N_RAGE_POWDER, g6_build_rage_powder }, { N_FREEZE_SHOCK, g6_build_freeze_shock },
        { N_ICE_BURN, g6_build_ice_burn }, { N_GEOMANCY, g6_build_geomancy }, { N_SKY_DROP, g6_build_sky_drop },
        { N_PARTING_SHOT, g6_build_parting_shot }, { N_RELIC_SONG, g6_build_relic_song }, { N_FLAME_BURST, g6_build_flame_burst },
        { N_WATER_PLEDGE, g6_build_pledge }, { N_FIRE_PLEDGE, g6_build_pledge }, { N_GRASS_PLEDGE, g6_build_pledge },
    };
    for (u32 i = 0; i < sizeof own / sizeof own[0]; i++) g6_builders[own[i].num - G6_FIRST_MOVE] = own[i].build;
    g7_install_builders();
}

/* the port's commands for these moves (colo_ws_extended: X6_FIRST on) */
static void g6_command(u32 pc, u32 n)
{
    static void (*const commands[X6_LAST - X6_FIRST])(u32) = {
        [X6_SMACK_DOWN - X6_FIRST] = cmd6_smack_down, [X6_CLEAR_SMOG - X6_FIRST] = cmd6_clear_smog,
        [X6_FELL_STINGER - X6_FIRST] = cmd6_fell_stinger, [X6_FINAL_GAMBIT - X6_FIRST] = cmd6_final_gambit,
        [X6_SELF_FAINT - X6_FIRST] = cmd6_self_faint, [X6_SYNCHRONOISE - X6_FIRST] = cmd6_synchronoise,
        [X6_INCINERATE - X6_FIRST] = cmd6_incinerate, [X6_TYPES - X6_FIRST] = cmd6_types, [X6_ABILITY - X6_FIRST] = cmd6_ability,
        [X6_SPLIT - X6_FIRST] = cmd6_split, [X6_BESTOW - X6_FIRST] = cmd6_bestow, [X6_HEAL_PULSE - X6_FIRST] = cmd6_heal_pulse,
        [X6_VENOM_DRENCH - X6_FIRST] = cmd6_venom_drench, [X6_TOPSY_TURVY - X6_FIRST] = cmd6_topsy_turvy,
        [X6_WAVES - X6_FIRST] = cmd6_waves, [X6_DRAG - X6_FIRST] = cmd6_drag, [X6_SHEER_FORCE - X6_FIRST] = cmd6_sheer_force, [X6_RELIC_SONG - X6_FIRST] = cmd6_relic_song, [X6_CRASH - X6_FIRST] = cmd6_crash, [X6_IMMUNE_CRASH - X6_FIRST] = cmd6_immune_crash, [X6_FLAME_BURST - X6_FIRST] = cmd6_flame_burst, [X6_CONVERSION - X6_FIRST] = cmd6_conversion, [X6_GROWTH - X6_FIRST] = cmd6_growth,
        [X6_ROOM - X6_FIRST] = cmd6_room, [X6_TERRAIN - X6_FIRST] = cmd6_terrain, [X6_STICKY_WEB - X6_FIRST] = cmd6_flag,
        [X6_ION_DELUGE - X6_FIRST] = cmd6_flag, [X6_FAIRY_LOCK - X6_FIRST] = cmd6_flag, [X6_TELEKINESIS - X6_FIRST] = cmd6_flag,
        [X6_POWDER - X6_FIRST] = cmd6_flag, [X6_ELECTRIFY - X6_FIRST] = cmd6_flag, [X6_GUARD - X6_FIRST] = cmd6_guard,
        [X6_PROTECT_KIND - X6_FIRST] = cmd6_protect_kind, [X6_FIELD_BOOST_PICK - X6_FIRST] = cmd6_field_boost_pick,
        [X6_FIELD_BOOST_NEXT - X6_FIRST] = cmd6_field_boost_next, [X6_ORDER - X6_FIRST] = cmd6_order, [X6_NO_ALLY - X6_FIRST] = cmd6_no_ally,
        [X6_PLEDGE - X6_FIRST] = cmd6_pledge, [X6_PLEDGE_AFTER - X6_FIRST] = cmd6_pledge_after,
        [X6_SKY_DROP_UP - X6_FIRST] = cmd6_sky_drop_up, [X6_SKY_DROP_DOWN - X6_FIRST] = cmd6_sky_drop_down,
        [X6_SKY_DROP_AFTER - X6_FIRST] = cmd6_sky_drop_after, [X6_SUB_BLOCKED - X6_FIRST] = cmd6_sub_blocked,
        [X6_AUTOTOMIZE - X6_FIRST] = cmd6_autotomize, [X6_NEEDS_PARTNER - X6_FIRST] = cmd6_needs_partner,
        [X6_CRAFTY - X6_FIRST] = cmd6_crafty, [X6_MEGA_FX - X6_FIRST] = cmd6_mega_fx, [X6_MEGA_SWAP - X6_FIRST] = cmd6_mega_swap, [X6_MEGA_FX_END - X6_FIRST] = cmd6_mega_fx_end, [X6_MEGA_CAM - X6_FIRST] = cmd6_mega_cam, [X6_MEGA_HIDE - X6_FIRST] = cmd6_mega_hide, [X6_MEGA_SHOW - X6_FIRST] = cmd6_mega_show,
        [X6_RED_CARD - X6_FIRST] = cmd6_red_card,
    };
    if (n == X7_FIRST) { g7_command(pc); return; }   /* (generation 7's: host/gen7_moves.inc) */
    void (*c)(u32) = n >= X6_FIRST && n < X6_LAST ? commands[n - X6_FIRST] : 0;
    if (c) c(pc); else { colo_log("gen6: unknown script command %02x at %08x\n", n, pc); pc_set(pc + 2); }
}

/* a Pokemon in the air (Showdown's isGrounded, negated): Flying, Levitate, Magnet Rise, Telekinesis, unless grounded
 * by Gravity, Iron Ball, Ingrain or Smack Down */
static int g6_airborne(gptr out, const Battler* b)
{
    G6Volatile* v = g6vol(out);
    Volatile* gv = vol(out);
    if (g4.gravity || b->hold == G4_SPEED_DOWN_GROUNDED || has_joutai(out, J_INGRAIN) || (v && v->smacked_down)) return 0;
    return (has_type(b, TYPE_FLYING) && !colo_gen4_roosting(out)) || b->ability == AB_LEVITATE || (gv && gv->magnet_rise) ||
           (v && v->telekinesis) || g6_holds(b, G6_HOLD_AIR_BALLOON);
}
static int g6_is_berry(u32 item) { const G4Item* it = g4_item(item); return (it && it->gift_power) || (item >= 0x85 && item <= 0xAF); }   /* (the game's own Berries: Cheri to Enigma) */

/* ---- what these moves leave on a battler, for the damage (read_battler) ---- */
static void g6_form_stats(gptr out, Battler* b);
static void g6_battler(gptr out, Battler* b)
{
    G6Volatile* v = g6vol(out);
    if (!v) return;
    if (v->split_atk) { b->atk = v->split_atk; b->spa = v->split_spa; }
    if (v->split_def) { b->def = v->split_def; b->spd = v->split_spd; }
    if (v->form) g6_form_stats(out, b);
    g6m_battler(out, b);   /* (a Mega Evolution's or Primal Reversion's: host/gen6_mega.inc) */
    if (g6.wonder_room) { u32 t = b->def; b->def = b->spd; b->spd = t; }   /* (Showdown: the stats, not their stages) */
    if (v->third_type) b->type3 = v->third_type - 1u;
}
static int g6_grounded(gptr out) { G6Volatile* v = g6vol(out); return v && v->smacked_down; }
static int g6_floating(gptr out) { G6Volatile* v = g6vol(out); return v && v->telekinesis && !v->smacked_down; }

/* ---- what the field's conditions and these moves change elsewhere ---- */
static int g6_items_off(void) { return g6.magic_room != 0; }
static int g6_trapped(gptr out) { G6Volatile* v = g6vol(out); return g6.fairy_lock || (v && (v->thousand_waves || v->sky_dropped_by != 0)); }
/* the type a move is used as: Ion Deluge makes Normal moves Electric, Electrify any of its target's; Techno Blast
 * Genesect's Drive's; Pledge combinations force their combined type */
enum { SP_GENESECT = 649 + NEW_SPECIES, ITEM_DOUSE_DRIVE = 670, ITEM_SHOCK_DRIVE, ITEM_BURN_DRIVE, ITEM_CHILL_DRIVE };
static u32 g6_item_number(u32 item);
static u32 g6_ate_type(gptr attacker, u32 type);
static u32 g6_type_used(gptr attacker, u32 move, u32 type)
{
    G6Volatile* v = g6vol(attacker);
    if (g6.pledge_combo_now && g6_is_pledge(g6_national(move)))
        return g6.pledge_combo_now == 1 ? TYPE_WATER : g6.pledge_combo_now == 2 ? TYPE_FIRE : TYPE_GRASS;
    type = g7_type(attacker, move, type);   /* (Revelation Dance, Multi-Attack: host/gen7_moves.inc) */
    type = g7a_type(attacker, move, type);  /* (Liquid Voice: host/gen7_abilities.inc) */
    type = g6_ate_type(attacker, type);
    if (g6_national(move) == N_TECHNO_BLAST && (figthOutPokemonGetPokemonDataId(attacker) & 0xFFFF) == SP_GENESECT && !colo_gen4_item_suppressed(attacker)) {
        u32 drive = g6_item_number(fightOutPokemonGetSoubiItemDataId(attacker) & 0xFFFF);
        if (drive == ITEM_DOUSE_DRIVE) type = TYPE_WATER;
        else if (drive == ITEM_SHOCK_DRIVE) type = TYPE_ELECTRIC;
        else if (drive == ITEM_BURN_DRIVE) type = TYPE_FIRE;
        else if (drive == ITEM_CHILL_DRIVE) type = TYPE_ICE;
    }
    if (v && v->electrify) return TYPE_ELECTRIC;
    if (g6.ion_deluge && type == TYPE_NORMAL) return TYPE_ELECTRIC;
    return type;
}
/* Telekinesis: every move but the one-hit knockouts hits its target */
static int g6_sure_hit(gptr defender, u32 move)
{
    G6Volatile* v = g6vol(defender);
    u32 effect = wazaGetStatus(0, move, 9, 0) & 0xFFFF;
    return v && v->telekinesis && effect != 38 && !g4.gravity;   /* (the game's OHKO effect; Gravity brings it down) */
}
/* the terrains' power (generation 6's): Electric and Grass moves of a grounded user half again, Dragon moves at a
 * grounded target in Misty Terrain halved, Earthquake, Bulldoze and Magnitude at a grounded one in Grassy Terrain
 * halved; in 4096ths */
static u32 g6_terrain_power(gptr attacker, gptr defender, u32 move, u32 type)
{
    if (!g6.terrain) return 4096;
    u32 n = g6_national(move);
    int user_down = g6_is_grounded(attacker), target_down = g6_is_grounded(defender);
    if (g6.terrain == G6_TERRAIN_ELECTRIC && type == TYPE_ELECTRIC && user_down) return 6144;
    if (g6.terrain == G6_TERRAIN_GRASSY && type == TYPE_GRASS && user_down) return 6144;
    if (g6.terrain == G6_TERRAIN_GRASSY && target_down && (move == 89 || move == 222 || n == N_BULLDOZE)) return 2048;
    if (g6.terrain == G6_TERRAIN_MISTY && type == TYPE_DRAGON && target_down) return 2048;
    if (g6.terrain == G6_TERRAIN_PSYCHIC && type == TYPE_PSYCHIC && user_down) return 6144;   /* (generation 7's half again) */
    return 4096;
}
/* a status from a move or an ability, as the target's ability is asked about it (colo_gen4_effect_ability): grounded
 * in Misty Terrain no status takes, in Electric Terrain no sleep; the game says why as for an ability
 * that prevents it */
enum { AB_INSOMNIA_6 = 15, AB_IMMUNITY_6 = 17, AB_OWN_TEMPO_6 = 20, AB_WATER_VEIL_6 = 41, AB_MAGMA_ARMOR_6 = 40, AB_LIMBER_6 = 7 };
static int g6_side_has(gptr out, u32 ability);
static u32 g6_status_ability(gptr target, u32 effect, u32 ability)
{
    u32 e = effect & 0x3F;
    /* Comatose, Shields Down, Water Bubble: said as the status's own ability would (host/gen7_abilities.inc) */
    if (e >= 1 && e <= 6 && g7a_status_immune(target, e))
        return e == 1 ? AB_INSOMNIA_6 : e == 3 ? AB_WATER_VEIL_6 : e == 4 ? AB_MAGMA_ARMOR_6 : e == 5 ? AB_LIMBER_6 : AB_IMMUNITY_6;
    /* Sweet Veil: no sleep on its side; Flower Veil: no status on its side's Grass types (the game says why, as for an
     * ability of the target's own) */
    if (e == 1 && g6_side_has(target, AB6_SWEET_VEIL)) return AB_INSOMNIA_6;
    if (e >= 1 && e <= 6) { Battler t; read_battler(target, &t); if (has_type(&t, TYPE_GRASS) && g6_side_has(target, AB6_FLOWER_VEIL)) return e == 1 ? AB_INSOMNIA_6 : e == 3 ? AB_WATER_VEIL_6 : e == 4 ? AB_MAGMA_ARMOR_6 : e == 5 ? AB_LIMBER_6 : AB_IMMUNITY_6; }
    if (!g6.terrain || !g6_is_grounded(target)) return ability;
    if (g6.terrain == G6_TERRAIN_ELECTRIC && e == 1) return AB_INSOMNIA_6;
    if (g6.terrain == G6_TERRAIN_MISTY)
        switch (e) {
        case 1: return AB_INSOMNIA_6;
        case 2: case 6: return AB_IMMUNITY_6;
        case 3: return AB_WATER_VEIL_6;
        case 4: return AB_MAGMA_ARMOR_6;
        case 5: return AB_LIMBER_6;
        case 7: if (colo_mechanic(M_GEN7_MOVES)) return AB_OWN_TEMPO_6;   /* (generation 7's stops confusion too) */
            break;
        /* (confusion takes under generation 6's: Misty Terrain stops only the statuses, Showdown's gen6 mod) */
        }
    return ability;
}
/* a Pokemon's HP is set: one brought to 0 has fainted this turn, for its side's Retaliate next turn; if a Sky Drop
 * lifter faints, its lifted target is immediately freed (and announced at move end) */
static void g6_hp_set(gptr target, s32 to)
{
    int side = g6_side(target);
    if (to <= 0 && side >= 0 && side < 2) g6.fainted_this_turn[side] = 1;
    if (to <= 0) {
        G6Volatile* v = g6vol(target);
        if (v && v->sky_drop_target) {
            gptr lifted = v->sky_drop_target;
            g6_sky_drop_free(target, 0);
            g6.sky_drop_freed_pending = lifted;
        } else if (v && v->sky_dropped_by) {
            g6_sky_drop_free(target, 0);
        }
    }
}
static int g6_thaws(u32 move) { return (g6_flags(move) & G6F_THAWS) != 0; }
static u32 g6_item_number(u32 item);
static int g6_later_item(u32 item) { return g6_item_number(item & 0xFFFF) >= 0x28A; }
/* an item used up but not eaten: Fling's, Natural Gift's (Harvest brings a Berry back; Belch isn't let) */
static void g6_used_not_eaten(gptr out) { g6.not_eating = 1; item_gone(out); g6.not_eating = 0; }
/* a Berry eaten some other way than the holder's own (Pluck's, a flung one): Belch can be used */
static void g6_ate_berry(gptr out, u32 item) { G6Mon* m = g6mon(out); (void)item; if (m) m->ate_berry = 1; }
/* an item's number in the launcher's (Colosseum's) numbers */
static u32 g6_item_number(u32 item)
{
#if COLO_XD
    return item >= GAME_NEW_ITEM ? item - GAME_NEW_ITEM + 0x224 : item;
#else
    return item;
#endif
}

/* the game's Protect command (patches/series/78-gen6-moves.patch): King's Shield, Spiky Shield and Baneful Bunker
 * (generation 7's 661) are Protect's effect (111) to it, and its uses in a row go on after them */
static int g6_shield(u32 n) { return n == N_KINGS_SHIELD || n == N_SPIKY_SHIELD || n == 661 /* Baneful Bunker */; }
u32 colo_gen6_protect_effect(u32 effect, u32 move)
{
    return colo_gen4_rules() && g6_shield(g6_national(move)) ? 111 : effect;
}
int colo_gen6_protect_move(u32 move)
{
    return colo_gen4_rules() && g6_shield(g6_national(move));
}

/* a move of generations 5 and 6's flags as Platinum's table counts them (move_flags): punch, recoil, sound, contact */
static u32 g6_move_flag_bits(u32 move)
{
    const G6Move* m = g6_data(move);
    if (!m) return 0;
    return (m->flags & G6F_PUNCH ? FLAG_PUNCH : 0) | (m->recoil_n ? FLAG_RECOIL : 0) | (m->flags & G6F_SOUND ? FLAG_SOUND : 0) |
           (m->flags & G6F_CONTACT ? FLAG_CONTACT : 0);
}

/* ---- generations 5 and 6's changes to the first four generations' moves (M_MOVES) ---- */
/* Feint breaks the side's guards it gets past too (Wide Guard, Quick Guard, Mat Block, Crafty Shield) */
static int g6_feint_breaks(gptr defender)
{
    int side = side_of_out(defender);
    if (side < 0 || side > 1) return 0;
    int had = g6.wide_guard[side] || g6.quick_guard[side] || g6.mat_block[side] || g6.crafty_shield[side];
    g6.wide_guard[side] = g6.quick_guard[side] = g6.mat_block[side] = g6.crafty_shield[side] = 0;
    return had;
}
/* X6_CRASH label: Jump Kick's and Hi Jump Kick's crash, generation 5 and 6's: half the user's most HP (to label
 * for the game's own, without the mechanic) */
static gptr s6_crash;
static void cmd6_crash(u32 pc)
{
    if (!colo_mechanic(M_MOVES)) { pc_set(rd32(pc + 2)); return; }
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    Battler a; read_battler(attacker, &a);
    if (a.ability == AB_MAGIC_GUARD) { pc_set(S_MOVE_END); return; }
    wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, a.max_hp / 2 ? a.max_hp / 2 : 1);
    build_scripts();
    pc_set(s6_crash);
}
static void g6_build_crash(void)
{
    gptr start = ws_begin();
    ws_say(M6_CRASHED);
    ws_set_word_bits(A_FLAGS, 0x100100);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_wait_hp_animation(B_ATTACKER);
    ws_handle_fainted_battler(B_ATTACKER, 0, 0);
    ws_jump(S_MOVE_END);
    s6_crash = ws_end(start);
}
/* Growth: Attack and Sp. Atk up one each, two in the sun (X6_GROWTH: the amount, by the weather, into the script's
 * stat changes) */
static void cmd6_growth(u32 pc)
{
    int sun = weather_now() == WEATHER_SUN;
    x6_branch(pc, sun);
}

/* the moves that do twice the damage to a Minimized target and never miss it (Showdown's minimize flag, generation 6):
 * Stomp's double is the game's own (its effect's power), so for the damage it isn't counted again */
static int g6_punishes_minimize(u32 move, int stomp_too)
{
    if (!colo_mechanic(M_MOVES)) return 0;
    u32 n = g6_national(move);
    if (n == 23) return stomp_too;
    return n == 34 || n == 407 || n == 467 || n == N_FLYING_PRESS || n == N_PHANTOM_FORCE || n == N_HEAT_CRASH || n == N_STEAMROLLER;
}
/* the first four generations' status moves generation 5 or 6 changed (the launcher gives them these effects under
 * those rules: src/generations/gen6-colosseum.json oldMoves) */
static void g6_build_old_moves(void) {}
static void build_g6_tail_glow(void)
{
    ws_check_attack_allowed();
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_g6_stat(1, 4, 3, L(1), L(2));
    ws_jump(S_MOVE_END);
}
static void build_g6_growth(void)
{
    enum { SUN = 10 };
    ws_check_attack_allowed();
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_ext(X6_GROWTH); ws_to(L(SUN));
    ws_g6_stat(1, 1, 1, L(1), L(2));
    ws_g6_stat(1, 4, 1, L(3), L(4));
    ws_jump(S_MOVE_END);
    ws_label(SUN);
    ws_g6_stat(1, 1, 2, L(5), L(6));
    ws_g6_stat(1, 4, 2, L(7), L(8));
    ws_jump(S_MOVE_END);
}
static void build_g6_minimize(void)
{
    ws_check_attack_allowed();
    ws_set_minimize();
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_g6_stat(1, 7, 2, L(1), L(2));
    ws_jump(S_MOVE_END);
}

/* X6_IMMUNE_CRASH label: with generation 5 and 6's moves, to label when the move can't affect its target by its type
 * (Jump Kick into a Ghost type, unless Foresight, Scrappy or a Ring Target let it) */
static void cmd6_immune_crash(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    if (!colo_mechanic(M_MOVES)) { x6_branch(pc, 0); return; }
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    u32 type = TYPE_FIGHTING, e;
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    type_chart(&a, &d, move, type, wazaGetStatus(0, move, 7, 0) & 0xFFFF, 0, &e);
    x6_branch(pc, e == 0);
}

static gptr g6_partner(gptr out);
/* Belch: not until its user has eaten a Berry this battle (Showdown's onDisableMove) */
static int g6_belch_banned(gptr out, u32 move)
{
    G6Volatile* v = g6vol(out);
    G6Mon* mon = g6mon(out);
    (void)v;
    return g6_national(move) == N_BELCH && !(mon && mon->ate_berry);
}
/* X6_FLAME_BURST: the hit's target's partner takes a sixteenth (not with Magic Guard), once it landed */
enum { SPLASH_FLAGS = 0x1100140u };
static void cmd6_flame_burst(u32 pc)
{
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0), partner = g6_partner(defender);
    next(pc, 2);
    if (!landed() || !partner || !alive(partner)) return;
    Battler p; read_battler(partner, &p);
    if (p.ability == AB_MAGIC_GUARD) return;
    build_scripts();
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    u32 saved = wazaGetStatus(waza, 0, 0x2D, 0);
    gptr was46 = fightFloorGetStatus(0, 0, 0x46, 0);   /* (the script's battler, 0x15: its fightFloor 0x46) */
    fightFloorSetStatus(0, 0, 0x4B, 0, partner);
    fightFloorSetStatus(0, 0, 0x46, 0, partner);
    wazaSetStatus(waza, 0, 0x2D, 0, (u32)-divided(-(s32)p.max_hp, 16));
    /* the battle's flags for the splash: not a hit's HP (0x100000), past a substitute (0x100), and a faint to it is
     * no move's (Showdown's damage by Flame Burst's condition): not for Grudge (0x1000000: the game's faint command looks
     * at the move's target for it, whoever faints) nor for a Destiny Bond's mark (0x40), which are the target's; then
     * the move's own flags back */
    u32 flags = rd32(wsa(A_FLAGS));
    wr32(wsa(A_FLAGS), (flags & ~SPLASH_FLAGS) | 0x1100100u);
    run(s6_flame_burst);
    wr32(wsa(A_FLAGS), (rd32(wsa(A_FLAGS)) & ~SPLASH_FLAGS) | (flags & SPLASH_FLAGS));
    wazaSetStatus(waza, 0, 0x2D, 0, saved);
    fightFloorSetStatus(0, 0, 0x46, 0, was46);
}

/* Camouflage's type (what 0), Secret Power's added effect (1) and the move Nature Power calls (2) under generation 6's
 * terrains (Showdown's: Electric Terrain's Electric type, paralysis and Thunderbolt; Grassy's Grass, sleep and Energy
 * Ball; Misty's Fairy, Sp. Atk down one and Moonblast), else the building's the caller gives
 * (patches/series/80-gen6-terrains.patch) */
u32 colo_gen6_terrain_kind(u32 building, u32 what)
{
    switch (g6.terrain) {
    case G6_TERRAIN_ELECTRIC: return what == 0 ? TYPE_ELECTRIC : what == 1 ? 5 : 85;
    case G6_TERRAIN_GRASSY: return what == 0 ? TYPE_GRASS : what == 1 ? 1 : G6MOVE(412);   /* (Energy Ball, generation 4's) */
    case G6_TERRAIN_MISTY: return what == 0 ? TYPE_FAIRY : what == 1 ? 0x19 : G6MOVE(N_MOONBLAST);
    case G6_TERRAIN_PSYCHIC: return what == 0 ? TYPE_PSYCHIC : what == 1 ? 0x18 /* Speed down one */ : 94 /* Psychic */;
    }
    return building;
}

/* Conversion, generation 6's (M_MOVES): its user becomes the type of its first move; fails when it has that type */
static gptr s6_conversion;
static void cmd6_conversion(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    Battler a; read_battler(attacker, &a);
    u32 first = pokemonGetStatus(fightOutPokemonGetPokemonPtr(attacker), 0, 0x7F, 0) & 0xFFFF;
    u32 type = first ? wazaGetStatus(0, first, 3, 0) & 0xFF : TYPE_MYSTERY;
    if (type == TYPE_MYSTERY || has_type(&a, type) || raw_ability(attacker) == AB_MULTITYPE) { outcome(pc, 1); return; }
    fightOutPokemonSetZokuseiDataId(attacker, 0, (u16)type);
    fightOutPokemonSetZokuseiDataId(attacker, 1, (u16)type);
    G6Volatile* v = g6vol(attacker); if (v) v->third_type = 0;
    outcome(pc, 0);
}
static void g6_build_conversion(void)
{
    gptr start = ws_begin();
    ws_check_attack_allowed();
    ws_ext(X6_CONVERSION); ws_to(L(40)); ws_to(L(40));
    ws_announce_move(); ws_consume_pp(); ws_play_move_animation(); ws_wait_animation(5);
    ws_say(M6_CONVERTED);
    ws_jump(S_MOVE_END);
    ws_label(40);
    ws_jump(S_FAILED);
    s6_conversion = ws_end(start);
}
/* Crafty Shield against the game's moves whose scripts never ask about Protect: Transform (effect 57), and Mean Look,
 * Spider Web and Block (106) at a Pokemon that can still escape. Their scripts start with X6_CRAFTY: at a Pokemon
 * (not the user) behind its side's Crafty Shield, the move is stopped as Protect stops one, by the game's own check
 * (the target has Protect's condition and the move its flag for now: g6_move_starts); else the game's script */
static gptr s6_crafty[2];
static void cmd6_crafty(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    int side = defender ? g6_side(defender) : -1;
    x6_branch(pc, defender && defender != attacker && side >= 0 && side <= 1 && g6.crafty_shield[side]);
}
static void g6_build_crafty(void)
{
    static const u8 effects[2] = { 57, 106 };
    for (int i = 0; i < 2; i++) {
        gptr start = ws_begin();
        ws_ext(X6_CRAFTY); ws_to(L(40));
        ws_jump(game_scripts[effects[i]] ? game_scripts[effects[i]] : rd32(A_EFFECT_TABLE + effects[i] * 4));
        ws_label(40);
        ws_check_attack_allowed();
        ws_check_accuracy(S_HIT_MISS, 0xFFFF);
        ws_jump(S_FAILED);   /* (not reached: the check finds Protect's condition) */
        s6_crafty[i] = ws_end(start);
    }
}
/* the game's own effects generations 5 and 6 play otherwise: Conversion (30); Rest (37) fails in the sun for one with
 * Leaf Guard (Showdown's generation 5 Leaf Guard, onSetStatus); Transform (57) and Mean Look (106) ask about Crafty
 * Shield first */
enum { AB_LEAF_GUARD_6 = 102 };
static gptr g6_old_effect(u32 effect)
{
    if (effect == 30 && colo_mechanic(M_MOVES)) return s6_conversion;
    if ((effect == 57 || effect == 106) && colo_mechanic(M_MOVES)) return s6_crafty[effect == 106];
    if (effect == 37 && colo_mechanic(M_ABILITIES) && weather_now() == WEATHER_SUN) {
        gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
        if (attacker && fightOutPokemonGetTokuseiDataId(attacker) == AB_LEAF_GUARD_6) return S_FAILED;
    }
    return 0;
}

/* the recoil of a move's added effect (the game's 1/4 and 1/3: patches/series/81, series-xd 414): generation 5 and 6's
 * rounds it (Showdown's Math.round(damage * 1 / 4), and its [33, 100] for a third), the game's rounds down */
s32 colo_gen6_recoil(s32 dealt, u32 part)
{
    if (!colo_gen4_rules() || !colo_mechanic(M_MOVES)) return dealt / (s32)part;
    return part == 3 ? (dealt * 33 + 50) / 100 : (dealt + 2) / 4;
}

/* ---- +3/-3 stat change wording ("rose drastically" / "severely fell"): patches/series/82, series-xd 415 ---- */
u32 colo_gen6_stat_word(int delta)
{
    if (!colo_gen4_rules()) return 0;
    if (delta >= 3) return MSG(M6_ROSE_DRASTICALLY);
    if (delta <= -3) return MSG(M6_FELL_SEVERELY);
    return 0;
}

/* ---- Pledge helpers for gen4.c (forceSTAB, Rainbow secondary doubling, Swamp quartering speed) ---- */
static int g6_force_stab(void) { return g6.pledge_combo_now != 0; }
static u32 g6_rainbow_chance(gptr attacker, u32 move, u32 chance)
{
    int side = side_of_out(attacker);
    if (side < 0 || side > 1 || !g6.rainbow[side]) return chance;
    if ((move & 0xFFFF) == 290) return chance;   /* (Showdown: Secret Power unaffected) */
    return chance * 2;
}
static u32 g6_swamp_speed(gptr out, u32 speed)
{
    int side = side_of_out(out);
    if (side >= 0 && side <= 1 && g6.swamp[side]) { speed /= 4; if (!speed) speed = 1; }
    return speed;
}

/* ---- Sky Drop vanished & accuracy helpers for gen4.c ---- */
static u32 g6_sky_drop_vanished(gptr out)
{
    G6Volatile* v = g6vol(out);
    if (!v || (!v->sky_dropped_by && !v->sky_drop_target)) return 0;
    /* when the lifter is executing its Turn 2 drop on its own lifted target, do not treat the target as vanished */
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    if (attacker && v->sky_dropped_by == attacker) return 0;
    return J_IN_THE_AIR;
}
static int g6_hits_airborne(u32 move)
{
    u32 n = g6_national(move);
    return n == 16 /* Gust */ || n == 239 /* Twister */ || n == 327 /* Sky Uppercut */ || n == 87 /* Thunder */ ||
           n == N_HURRICANE || n == N_SMACK_DOWN || n == N_THOUSAND_ARROWS;
}
/* 0: fall through to normal accuracy; 2: miss (airborne); 3: bypass Fly's 0x1F check (Hurricane/Smack Down/Thousand Arrows) */
static int g6_sky_drop_accuracy(gptr attacker, gptr defender, u32 move)
{
    G6Volatile* vd = g6vol(defender);
    u32 effect = wazaGetStatus(0, move & 0xFFFF, 9, 0) & 0xFFFF;
    if (vd && (vd->sky_dropped_by || vd->sky_drop_target)) {
        if (attacker == vd->sky_dropped_by) return 0;
        if (g6_hits_airborne(move)) return 0;
        if (effect != 148 && effect != 168 && effect != 176) return 2;
    }
    if (has_joutai(defender, J_IN_THE_AIR) && (g6_national(move) == N_HURRICANE || g6_national(move) == N_SMACK_DOWN || g6_national(move) == N_THOUSAND_ARROWS))
        return 3;
    return 0;
}

/* ---- Wish (Gen 5+, M_MOVES): heals half of the wisher's max HP, not the recipient's ---- */
void colo_gen6_wish_set(u32 out)
{
    if (!colo_gen4_rules() || !out) return;
    G6Volatile* v = g6vol(out);
    if (!v) return;
    Battler b; read_battler(out, &b);
    u32 h = b.max_hp / 2;
    v->wish_hp = (u16)(h ? h : 1);
}
s32 colo_gen6_wish_heal(u32 out, s32 game_heal)
{
    if (!colo_gen4_rules() || !colo_mechanic(M_MOVES) || !out) return game_heal;
    G6Volatile* v = g6vol(out);
    if (!v || !v->wish_hp) return game_heal;
    s32 h = -(s32)v->wish_hp;
    v->wish_hp = 0;
    return h;
}

/* ---- Future Sight and Doom Desire (Gen 5+, M_MOVES): calculated when they land, with types, STAB, immunities ---- */
static void g6_future_set(gptr attacker, gptr defender, u32 move)
{
    G6Volatile* vd = g6vol(defender);
    if (!vd) return;
    vd->future.active = 1;
    vd->future.move = (u16)(move & 0xFFFF);
    vd->future.user_out = attacker;
    vd->future.user_pokemon = fightOutPokemonGetPokemonPtr(attacker);
    vd->future.helping_hand = has_joutai(attacker, 0x32) ? 1 : 0;
    read_battler(attacker, &vd->future.user_snap);
    /* if the user switches out before it lands, its stages reset to 0 */
    vd->future.user_snap.stage_atk = vd->future.user_snap.stage_def = 0;
    vd->future.user_snap.stage_spa = vd->future.user_snap.stage_spd = 0;
    vd->future.user_snap.out = 0;
}
gptr colo_gen6_future_land(gptr target, gptr waza, u32 move, gptr default_script)
{
    if (!colo_gen4_rules() || !colo_mechanic(M_MOVES) || !target || !waza) return default_script;
    G6Volatile* vd = g6vol(target);
    if (!vd || !vd->future.active) return default_script;
    G6Future f = vd->future;
    vd->future.active = 0;
    Battler a, d;
    read_battler(target, &d);
    int user_active = f.user_out && alive(f.user_out) && fightOutPokemonCheckFightOut(f.user_out) == 1 &&
                      fightOutPokemonGetPokemonPtr(f.user_out) == f.user_pokemon;
    if (user_active) read_battler(f.user_out, &a);
    else a = f.user_snap;
    u32 power = (move & 0xFFFF) == 353 ? 140 : 120;
    u32 type = (move & 0xFFFF) == 353 ? TYPE_STEEL : TYPE_PSYCHIC;
    if (a.ability == AB_NORMALIZE) type = TYPE_NORMAL;
    gptr side = fightTargetGetPtrAsNowFightType(2, target);
    u32 crit = 1;
    /* Showdown Gen 6: Future Sight / Doom Desire can land a critical hit */
    if (!ignorable(&a, &d, AB_BATTLE_ARMOR) && !ignorable(&a, &d, AB_SHELL_ARMOR)) {
        int dside = side_of_out(target);
        if (!(dside >= 0 && g4.lucky_chant[dside])) {
            static const u8 rates6[] = { 16, 8, 2, 1, 1 };
            u32 stage = (user_active ? (has_joutai(f.user_out, J_FOCUS_ENERGY) * 2 + colo_gen4_crit_boost(f.user_out)) : 0) +
                        (a.hold == G4_CRITRATE_UP) + (a.ability == AB_SUPER_LUCK);
            if (stage > 4) stage = 4;
            if (GSrand() % rates6[stage] == 0) crit = 2;
        }
    }
    u32 dmg = calc6(&a, &d, side, move & 0xFFFF, power, type, crit, 10);
    if (f.helping_hand && dmg) dmg = modify(dmg, 6144);
    if (g4.hit_e == 0 || !dmg) {
        build_scripts();
        return s6_future_immune;
    }
    wazaSetStatus(waza, 0, 0x2D, 0, dmg);
    wazaSetStatus(waza, 0, 0x2B, 0, crit);
    wr8(wsa(A_RESULT_MESSAGE), g4.hit_e > 4 ? 1 : g4.hit_e < 4 ? 2 : 0);
    if (g4.hit_e > 4) fightFloorSetStatus(0, 0, 0x3B, 0, AISYOU_SUPER);
    else if (g4.hit_e < 4) fightFloorSetStatus(0, 0, 0x3B, 0, AISYOU_NOT_VERY);
    /* Life Orb recoil if the user is still active on the field (Showdown Gen 5+) */
    if (user_active && a.hold == G4_HP_DRAIN_ON_ATK && a.ability != AB_MAGIC_GUARD && a.hp) {
        s32 recoil = divided((s32)a.max_hp, 10);
        if (recoil > 0) {
            u32 nhp = (u32)recoil >= a.hp ? 0 : a.hp - (u32)recoil;
            pokemonSetStatus(a.pokemon, 0, 0x83, 0, nhp);
            if (fightOutPokemonIsUseHensinBuff(f.user_out) == 1) fightOutPokemonSetHensinPokemonStatusId(f.user_out, 0x83, 0, nhp);
        }
    }
    if (logging()) colo_log("gen6: future land move %u type %u power %u e %u/4 dmg %u\n", move & 0xFFFF, type, power, g4.hit_e, dmg);
    return default_script;
}

/* ---- Beat Up (Gen 5+, M_MOVES): Dark-type physical, BP = floor(baseAtk / 10) + 5, user's stats/stages/STAB ---- */
int colo_gen6_beat_up_member_ok(gptr attacker, gptr pokemon, int game_ok)
{
    if (game_ok) return 1;
    if (!colo_gen4_rules() || !colo_mechanic(M_MOVES)) return 0;
    return pokemon && pokemon == fightOutPokemonGetPokemonPtr(attacker) && pokemonGetStatus(pokemon, 0, 0x83, 0) > 0;
}
static int g6_beat_up_is_done(void) { int r = g6.beat_up_done; g6.beat_up_done = 0; return r; }
s32 colo_gen6_beat_up_damage(gptr attacker, gptr defender, gptr waza, u32 member_species, s32 game_damage)
{
    if (!colo_gen4_rules() || !colo_mechanic(M_MOVES)) { g6.beat_up_done = 0; return game_damage; }
    u32 base_atk = pokemonGetStatus(0, member_species & 0xFFFF, 4, 0) & 0xFFFF;
    u32 bp = 5 + base_atk / 10;
    gptr side = fightTargetGetPtrAsNowFightType(2, defender);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    u32 crit = critical(attacker, defender, move);
    u32 dmg = calc(attacker, defender, side, move, bp, TYPE_DARK, crit, 10);
    wazaSetStatus(waza, 0, 0x2B, 0, crit);
    wazaSetStatus(waza, 0, 0x2D, 0, dmg);
    wr8(wsa(A_RESULT_MESSAGE), g4.hit_e == 0 ? 0 : g4.hit_e > 4 ? 1 : g4.hit_e < 4 ? 2 : 0);
    if (g4.hit_e > 4) fightFloorSetStatus(0, 0, 0x3B, 0, AISYOU_SUPER);
    else if (g4.hit_e < 4) fightFloorSetStatus(0, 0, 0x3B, 0, AISYOU_NOT_VERY);
    g6.beat_up_done = 1;
    return (s32)dmg;
}
