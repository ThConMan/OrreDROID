/* ---- generation 7's moves (622 to 742 by their own numbers: the 3DS games' Shore Up to Photon Geyser), for both games ----
 * Included by host/gen4.c after host/gen6_moves.inc, whose table, scripts and hooks they share: each has its effect
 * (300 + its number past 468, src/generations/gen7-colosseum.json) and its row in g6_moves (host/gen6_moves_data.h,
 * Showdown's generation 7 data). A move of Showdown's data alone is built from it there (g6_build); those whose code
 * does more are here, registered by g7_install_builders, with what they change in the power, type, category, critical
 * hit, protection and the turn's order asked by the generation 6 hooks (g7_*). Pokemon Showdown is the reference:
 * data/moves.ts's generation 7 callbacks. Generation 7's changes to older moves are the mechanic M_GEN7_MOVES. */

enum { N_SHORE_UP = 659, N_FIRST_IMPRESSION, N_BANEFUL_BUNKER, N_SPIRIT_SHACKLE, N_DARKEST_LARIAT, N_SPARKLING_ARIA, N_ICE_HAMMER,
       N_FLORAL_HEALING, N_HIGH_HORSEPOWER, N_STRENGTH_SAP, N_SOLAR_BLADE, N_LEAFAGE, N_SPOTLIGHT, N_TOXIC_THREAD, N_LASER_FOCUS,
       N_GEAR_UP, N_THROAT_CHOP, N_POLLEN_PUFF, N_ANCHOR_SHOT, N_PSYCHIC_TERRAIN, N_LUNGE, N_FIRE_LASH, N_POWER_TRIP, N_BURN_UP,
       N_SPEED_SWAP, N_SMART_STRIKE, N_PURIFY, N_REVELATION_DANCE, N_CORE_ENFORCER, N_TROP_KICK, N_INSTRUCT, N_BEAK_BLAST,
       N_CLANGING_SCALES, N_DRAGON_HAMMER, N_BRUTAL_SWING, N_AURORA_VEIL,
       N_SHELL_TRAP = 704, N_FLEUR_CANNON, N_PSYCHIC_FANGS, N_STOMPING_TANTRUM, N_SHADOW_BONE, N_ACCELEROCK, N_LIQUIDATION,
       N_PRISMATIC_LASER, N_SPECTRAL_THIEF, N_SUNSTEEL_STRIKE, N_MOONGEIST_BEAM, N_TEARFUL_LOOK, N_ZING_ZAP, N_NATURES_MADNESS,
       N_MULTI_ATTACK, N_MIND_BLOWN = 720, N_PLASMA_FISTS, N_PHOTON_GEYSER,
       /* generation 7's Z-Moves of their own that ignore abilities (host/gen6_zmove.inc gives the move's number) */
       N_SEARING_SUNRAZE_SMASH = 724, N_MENACING_MOONRAZE_MAELSTROM = 725, N_LIGHT_THAT_BURNS_THE_SKY = 723 };

static struct {
    u8 aurora_veil[2];   /* turns of Aurora Veil left on each side */
    u32 charged_turn;    /* the turn whose Beak Blast and Shell Trap have been readied (g4.total_turns + 1) */
    gptr instructed;     /* Instruct: the Pokemon to use its last move again, after this move */
    u16 instruct_move;   /* and that move */
    u16 sap;             /* Strength Sap: the HP it gives back (the target's Attack before its drop) */
    gptr corroding;      /* Corrosion: the user of a status move that poisons, while it's used (host/gen7_abilities.inc) */
    s8 parting[2];       /* Parting Shot: its target's Attack and Sp. Atk stages before its drops */
    gptr mind_blown;     /* Mind Blown's user, once Damp hasn't stopped it: half its HP goes as the move ends */
} g7;
static void g7_lend(gptr out);   /* (host/gen7_abilities.inc) */
static int g7_moves_on(void) { return colo_gen4_rules() && colo_mechanic(M_GEN7_MOVES); }
static u32 g7_national(u32 move) { return g6_national(move); }
static void x7_branch(u32 pc, int taken) { pc_set(taken ? rd32(pc + 3) : pc + 7); }
/* a sub-operation of one operand and two labels (failed, other), as outcome1's but past the sub-operation byte */
static void x7_outcome(u32 pc, int result)
{
    if (result == 1) wr8(wsa(A_RESULT_MESSAGE), 0);
    pc_set(result == 1 ? rd32(pc + 4) : result == 2 ? rd32(pc + 8) : pc + 12);
}
static void ws_x7(u32 sub) { ws_ext(X7_FIRST); ws_b(sub); }
static gptr s7_say[M7_LAST - M7_FIRST], s7_throat_chop_cant, s7_poisoned, s7_burned, s7_failed, s7_mind_blown;
static gptr g7_say(u32 key) { build_scripts(); return key >= M7_FIRST && key < M7_LAST ? s7_say[key - M7_FIRST] : 0; }
static int g7_stage(gptr out, u32 field) { return (int)(pokemonGetStatus(out, 0, field, 0) & 0xFF) - 6; }

/* ---- the state these leave ---- */
/* (on the generation 6 battler state, G6Volatile: laser_focus, throat_chop, turns_out, speed_swap, last_failed,
 * heating, shell_trap, shell_hit) */

/* a status move that heals its user by the HP its command works out (into the user's damage: negative), then says so */
static void ws_g7_heal_user(u32 sub, u32 message)
{
    enum { FAIL = 44 };
    ws_check_attack_allowed();
    ws_x7(sub); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_set_word_bits(A_FLAGS, 0x100);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_wait_hp_animation(B_ATTACKER);
    ws_say(message);
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
/* a status move at a target that heals it (Floral Healing, Pollen Puff at an ally) */
static void ws_g7_heal_target(u32 sub, int accuracy)
{
    enum { FAIL = 45 };
    ws_check_attack_allowed();
    ws_sub_blocked(L(FAIL));
    if (accuracy) ws_check_accuracy(S_HIT_MISS, 0);
    ws_x7(sub); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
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
/* the heal a command sets: `heal` of HP, as the user's damage (negative), for `by`'s script */
static void g7_set_heal(gptr by, u32 heal) { wazaSetStatus(pokemonGetStatus(by, 0, 0xD9, 0), 0, 0x2D, 0, (u32)-(s32)heal); }
static int g7_heal_blocked(gptr out) { Volatile* v = vol(out); return v && v->heal_block; }

/* -- Shore Up: half its HP back, two thirds in a sandstorm (Showdown's onHit: rounded up) */
static void cmd7_shore_up(gptr attacker, u32 pc)
{
    Battler a; read_battler(attacker, &a);
    if (a.hp >= a.max_hp || g7_heal_blocked(attacker)) { x7_outcome(pc, 1); return; }
    u32 heal = weather_now() == WEATHER_SANDSTORM ? (a.max_hp * 2731 + 2048) / 4096 : (a.max_hp + 1) / 2;
    if (heal > a.max_hp - a.hp) heal = a.max_hp - a.hp;
    g7_set_heal(attacker, heal);
    x7_outcome(pc, 0);
}
/* -- Floral Healing: the target's half back, two thirds on Grassy Terrain; Pollen Puff at an ally: half */
static void cmd7_heal_target(gptr attacker, gptr defender, u32 pc, int grassy)
{
    Battler d; read_battler(defender, &d);
    if (!alive(defender) || d.hp >= d.max_hp || g7_heal_blocked(defender)) { x7_outcome(pc, 1); return; }
    u32 heal = grassy && g6.terrain == G6_TERRAIN_GRASSY ? (d.max_hp * 2731 + 2048) / 4096 : (d.max_hp + 1) / 2;
    if (heal > d.max_hp - d.hp) heal = d.max_hp - d.hp;
    g7_set_heal(attacker, heal);
    x7_outcome(pc, 0);
}

/* -- Strength Sap: its HP back by the target's Attack as it stands (its stage counted), then the target's Attack down
 * one; fails when its Attack can't fall (-6). Liquid Ooze hurts instead (Showdown's onHit) */
static void cmd7_strength_sap(gptr attacker, gptr defender, u32 pc)
{
    (void)attacker;
    if (!alive(defender) || g7_stage(defender, 0xE6) <= -6) { x7_outcome(pc, 1); return; }
    Battler d; read_battler(defender, &d);
    u32 atk = staged(d.stage_atk, d.atk);
    g7.sap = (u16)(atk > 0xFFFF ? 0xFFFF : atk);
    x7_outcome(pc, 0);
}
static void cmd7_strength_sap_heal(gptr attacker, gptr defender, u32 pc)
{
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    u32 heal = g7.sap;
    if (d.ability == AB_LIQUID_OOZE) { wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, heal); x7_branch(pc, 0); return; }
    if (a.hp >= a.max_hp || g7_heal_blocked(attacker)) { x7_branch(pc, 1); return; }
    if (heal > a.max_hp - a.hp) heal = a.max_hp - a.hp;
    g7_set_heal(attacker, heal);
    x7_branch(pc, 0);
}

/* -- Spotlight: the target becomes the center of attention for its foes this turn (as a Z-Power's Follow Me) */
static void cmd7_spotlight(gptr defender, u32 pc)
{
    G6Volatile* v = g6vol(defender);
    if (!v || !alive(defender) || !g6_is_doubles()) { x7_outcome(pc, 1); return; }
    v->z_follow = 1;
    x7_outcome(pc, 0);
}

/* -- Toxic Thread: the target poisoned and its Speed down one; fails only when neither can happen */
static u32 status_of(gptr out);
static void cmd7_toxic_thread(gptr attacker, gptr defender, u32 pc)
{
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    int poison = !d.status && ((!has_type(&d, TYPE_POISON) && !has_type(&d, TYPE_STEEL)) || g7a_corrodes(attacker)) && !ignorable(&a, &d, AB_IMMUNITY);
    int speed = g7_stage(defender, 0xEA) > -6;
    x7_outcome(pc, !alive(defender) || (!poison && !speed));
}

/* -- Laser Focus: its next move this turn or the next is a critical hit */
static void cmd7_laser_focus(gptr attacker, u32 pc)
{
    G6Volatile* v = g6vol(attacker);
    if (!v) { x7_outcome(pc, 1); return; }
    v->laser_focus = 2;
    x7_outcome(pc, 0);
}

/* -- Gear Up: the Attack and Sp. Atk of the user and its partner with Plus or Minus up one; fails with neither */
static int g7_plus_minus(gptr out) { u32 ab = g6_ability_of(out); return out && alive(out) && (ab == AB_PLUS || ab == AB_MINUS); }
static void cmd7_gear_up(gptr attacker, u32 pc)
{
    gptr partner = g6_is_doubles() ? g6_partner(attacker) : 0;
    x7_outcome(pc, !(g7_plus_minus(attacker) || g7_plus_minus(partner)));
}

/* -- Throat Chop: the target can't use sound moves for two turns, once the hit reached it */
static void cmd7_throat_chop(gptr defender, u32 pc)
{
    G6Volatile* v = g6vol(defender);
    int took = physical_taken(defender) || special_taken(defender);
    if (v && alive(defender) && landed() && took) v->throat_chop = 2;
    x7_branch(pc, 1);
}

/* -- Pollen Puff: at the user's partner a heal (half its HP), else a hit */
static void cmd7_ally(gptr attacker, gptr defender, u32 pc)
{
    int ally = defender && defender != attacker && side_of_out(defender) == side_of_out(attacker);
    x7_branch(pc, ally);
}

/* -- Burn Up: fails unless the user is a Fire type; after the hit it is one no more */
static void cmd7_fire_user(gptr attacker, u32 pc) { Battler a; read_battler(attacker, &a); x7_branch(pc, !has_type(&a, TYPE_FIRE)); }
static void cmd7_burn_up(gptr attacker, u32 pc)
{
    Battler a; read_battler(attacker, &a);
    G6Volatile* v = g6vol(attacker);
    if (!alive(attacker)) { x7_branch(pc, 1); return; }
    /* (Fire alone becomes typeless, Showdown's "???"; a Fire third type goes) */
    u32 t0 = a.types[0], t1 = a.types[1];
    if (t0 == TYPE_FIRE && t1 == TYPE_FIRE) t0 = t1 = TYPE_NONE;
    else if (t0 == TYPE_FIRE) t0 = t1;
    else if (t1 == TYPE_FIRE) t1 = t0;
    fightOutPokemonSetZokuseiDataId(attacker, 0, (u16)t0);
    fightOutPokemonSetZokuseiDataId(attacker, 1, (u16)t1);
    if (v && v->third_type == TYPE_FIRE + 1) v->third_type = 0;
    x7_branch(pc, 0);
}

/* -- Speed Swap: the user's and the target's Speed stats change places (not their stages), while they're out */
static void cmd7_speed_swap(gptr attacker, gptr defender, u32 pc)
{
    G6Volatile *va = g6vol(attacker), *vd = g6vol(defender);
    if (!va || !vd || !alive(defender)) { x7_outcome(pc, 1); return; }
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    u32 sa = va->speed_swap ? va->speed_swap : g6_form_speed(attacker, pokemonGetStatus(a.pokemon, 0, 0x8C, 0) & 0xFFFF);
    u32 sd = vd->speed_swap ? vd->speed_swap : g6_form_speed(defender, pokemonGetStatus(d.pokemon, 0, 0x8C, 0) & 0xFFFF);
    va->speed_swap = (u16)sd; vd->speed_swap = (u16)sa;
    x7_outcome(pc, 0);
}
/* a Pokemon's Speed stat with Speed Swap's (speed_of, before its stage) */
static u32 g7_speed_stat(gptr out, u32 speed) { G6Volatile* v = g6vol(out); return v && v->speed_swap ? v->speed_swap : speed; }

/* -- Purify: the target's status cured, and the user's HP back by half; fails on a target without one */
static void cmd7_purify(gptr attacker, gptr defender, u32 pc)
{
    static const u8 statuses[] = { J_SLEEP, J_POISON, J_TOXIC, J_BURN, 7, J_PARALYSIS };
    Battler d; read_battler(defender, &d);
    if (!alive(defender) || !d.status) { x7_outcome(pc, 1); return; }
    for (u32 i = 0; i < sizeof statuses; i++) if (has_joutai(defender, statuses[i])) end_joutai(defender, statuses[i]);
    x7_outcome(pc, 0);
}
static void cmd7_purify_heal(gptr attacker, u32 pc)
{
    Battler a; read_battler(attacker, &a);
    if (!alive(attacker) || a.hp >= a.max_hp || g7_heal_blocked(attacker)) { x7_branch(pc, 1); return; }
    u32 heal = (a.max_hp + 1) / 2;
    if (heal > a.max_hp - a.hp) heal = a.max_hp - a.hp;
    g7_set_heal(attacker, heal);
    x7_branch(pc, 0);
}

/* -- Core Enforcer: the target's ability suppressed, as Gastro Acid does, when it has already moved this turn */
static void cmd7_core_enforcer(gptr defender, u32 pc)
{
    Volatile* v = vol(defender);
    u32 ability = raw_ability(defender);
    int took = physical_taken(defender) || special_taken(defender);
    int skip = !v || !alive(defender) || !landed() || !took || v->gastro_acid || !colo_gen4_moved(defender) ||
               ability == AB_MULTITYPE || g6_ability_flag(ability, G6AF_NO_SUPPRESS);
    if (!skip) v->gastro_acid = 1;
    x7_branch(pc, skip);
}

/* -- Aurora Veil: in a hailstorm only, the user's side takes less damage from both kinds of move for 5 turns (8 with
 * Light Clay); fails while it lasts */
static void cmd7_aurora_veil(gptr attacker, u32 pc)
{
    int side = side_of_out(attacker);
    Battler a; read_battler(attacker, &a);
    if (side < 0 || side > 1 || g7.aurora_veil[side] || weather_now() != WEATHER_HAIL) { x7_outcome(pc, 1); return; }
    g7.aurora_veil[side] = a.hold == G4_EXTEND_SCREENS ? 8 : 5;
    x7_outcome(pc, 0);
}
/* the final modifier Aurora Veil gives the damage at `defender` (4096: none): not a critical hit, nor a category its
 * side's Reflect or Light Screen already covers, nor through Infiltrator (Showdown's auroraveil.onAnyModifyDamage) */
static u32 g7_veil(const Battler* a, gptr defender_side, int side, int physical, u32 crit, u32 effect, int doubles)
{
    if (side < 0 || side > 1 || !g7.aurora_veil[side] || crit > 1 || effect == MOVE_BRICK_BREAK_EFFECT || g6_infiltrates(a)) return 4096;
    if (fightSideIsJoutaiDataId(defender_side, physical ? J_REFLECT : J_LIGHT_SCREEN) == 1) return 4096;
    return doubles ? 2732 : 2048;
}

/* -- Sparkling Aria: a target it hit that is burned is cured of it (not one with Shield Dust: dustproof) */
static void cmd7_sparkling_aria(gptr defender, u32 pc)
{
    int took = physical_taken(defender) || special_taken(defender);
    if (!alive(defender) || !took || !has_joutai(defender, J_BURN) || g6_ability_of(defender) == 19 /* Shield Dust */) { x7_branch(pc, 1); return; }
    end_joutai(defender, J_BURN);
    x7_branch(pc, 0);
}

/* -- Spectral Thief: the target's raised stats become the user's, before the hit (Showdown's stealsBoosts) */
static void cmd7_spectral_thief(gptr attacker, gptr defender, u32 pc)
{
    int any = 0;
    u32 e = 4;
    if (alive(defender)) {   /* (none from one the move can't hit: Showdown steals after the type's immunity) */
        Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
        type_chart(&a, &d, fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF, TYPE_GHOST, 90, 1, &e);
    }
    if (e && alive(defender) && !fightOutPokemonGetJoutaiMigawariHp(defender))
        for (u32 field = 0xE6; field <= 0xEC; field++) {
            int stage = g7_stage(defender, field);
            if (stage <= 0) continue;
            int mine = g7_stage(attacker, field) + stage;
            if (mine > 6) mine = 6;
            pokemonSetStatus(attacker, 0, field, 0, (u32)(mine + 6));
            pokemonSetStatus(defender, 0, field, 0, 6);
            any = 1;
        }
    x7_branch(pc, !any);
}

/* -- Mind Blown: fails with Damp out; else the user loses half its HP (rounded up), unless it has Magic Guard, once
 * the move is over (g7_mind_blown_recoil): once however many it hit, and even when it missed them all (Showdown's
 * onAfterMove). Its script runs again for each Pokemon it goes on to (colo_gen4_spread_next), so it only marks the user */
static void cmd7_mind_blown_damp(gptr attacker, u32 pc)
{
    int damp = 0;
    for (int i = 0; i < SLOTS; i++) { gptr o = g4.b[i].out; if (o && alive(o) && fightOutPokemonGetTokuseiDataId(o) == AB_DAMP) damp = 1; }
    if (!damp) g7.mind_blown = attacker;
    x7_branch(pc, damp);
}
static int g7_mind_blown_taken(gptr attacker)
{
    int mine = attacker && g7.mind_blown == attacker;
    g7.mind_blown = 0;
    return mine;
}
static void g7_mind_blown_recoil(gptr attacker)
{
    if (!attacker || !alive(attacker) || fightOutPokemonCheckFightOut(attacker) != 1) return;
    Battler a; read_battler(attacker, &a);
    if (a.ability == AB_MAGIC_GUARD) return;
    /* the move's state fresh for the HP (a miss keeps the game's HP command from taking any), then back, as Spiky
     * Shield's hurt does (g6_move_ends) */
    extern gptr colo_low_alloc(u32 size);
    static gptr saved;
    if (!saved) saved = colo_low_alloc(0xC0);
    build_scripts();
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    fightWazaBiosCopy(saved, waza);
    fightWazaInitJoutai(waza);
    run_hp_script(attacker, s7_mind_blown, (s32)((a.max_hp + 1) / 2));
    fightWazaBiosCopy(waza, saved);
}

/* -- Plasma Fists: a deluge of ions for the rest of the turn, once the hit landed */
static void cmd7_plasma_fists(u32 pc) { int was = g6.ion_deluge; if (landed()) g6.ion_deluge = 1; x7_branch(pc, was || !landed()); }

/* -- Shell Trap: it works only when a foe's physical move has hit the user this turn */
static void cmd7_shell_trap(gptr attacker, u32 pc) { G6Volatile* v = g6vol(attacker); x7_branch(pc, !(v && v->shell_hit)); }

/* -- Instruct: the target uses again the move it used last, at once (Showdown's runMove from the target), unless it's
 * one Instruct can't repeat (failinstruct, a charge or recharge move, a Z-Move), it no longer knows it or has no PP
 * for it; then (S7_INSTRUCT_GO) the target, swapped in as the attacker, goes on to that move as Copycat's user does */
static int g7_no_instruct(u32 move)
{
    static const u16 no[] = { 117 /* Bide */, 264 /* Focus Punch */, N_KINGS_SHIELD, N_INSTRUCT, N_BEAK_BLAST, N_SHELL_TRAP };
    u32 n = g7_national(move);
    if (!move || (g6_any_flags(move) & (G6O_CHARGE | G6O_NO_ENCORE)) || (n >= 622 && n <= 658) || (n >= 695 && n <= 703) || n == 719 || n >= 723) return 1;   /* (the Z-Moves) */
    if ((wazaGetStatus(0, move, 9, 0) & 0xFFFF) == 80) return 1;   /* (a recharge move: the game's Hyper Beam effect) */
    for (u32 i = 0; i < sizeof no / sizeof no[0]; i++) if (n == no[i]) return 1;
    return 0;
}
static void cmd7_instruct(gptr attacker, gptr defender, u32 pc)
{
    G6Volatile* v = g6vol(defender);
    u32 move = v ? v->last_move : 0;
    int known = 0;
    gptr p = defender ? fightOutPokemonGetPokemonPtr(defender) : 0;
    for (u32 slot = 0; p && move && slot < 4; slot++)
        if ((pokemonGetStatus(p, 0, 0x7F, slot) & 0xFFFF) == move && (pokemonGetStatus(p, 0, 0x80, slot) & 0xFF)) known = 1;
    int fail = !alive(defender) || defender == attacker || !known || g7_no_instruct(move) || !fightOutPokemonCheckFightActionSelect(defender, 1);
    g7.instruct_move = fail ? 0 : (u16)move;
    if (!fail) g7_lend(defender);   /* (its own move kept for its own turn: host/gen7_abilities.inc) */
    x7_branch(pc, fail);
}

/* -- First Impression: only on its first turn out */
static void cmd7_first_turn(gptr attacker, u32 pc) { G6Volatile* v = g6vol(attacker); x7_branch(pc, v && v->turns_out > 0); }

static void g7a_cmd_dancer(gptr attacker, u32 pc);
static u32 g7a_dance_move(void);
static void g7_command(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    switch (rd8(pc + 2)) {
    case S7_SHORE_UP: cmd7_shore_up(attacker, pc); return;
    case S7_FIRST_TURN: cmd7_first_turn(attacker, pc); return;
    case S7_FLORAL_HEALING: cmd7_heal_target(attacker, defender, pc, 1); return;
    case S7_POLLEN_HEAL: cmd7_heal_target(attacker, defender, pc, 0); return;
    case S7_STRENGTH_SAP: cmd7_strength_sap(attacker, defender, pc); return;
    case S7_STRENGTH_SAP_HEAL: cmd7_strength_sap_heal(attacker, defender, pc); return;
    case S7_SPOTLIGHT: cmd7_spotlight(defender, pc); return;
    case S7_TOXIC_THREAD: cmd7_toxic_thread(attacker, defender, pc); return;
    case S7_LASER_FOCUS: cmd7_laser_focus(attacker, pc); return;
    case S7_GEAR_UP: cmd7_gear_up(attacker, pc); return;
    case S7_THROAT_CHOP: cmd7_throat_chop(defender, pc); return;
    case S7_ALLY: cmd7_ally(attacker, defender, pc); return;
    case S7_FIRE_USER: cmd7_fire_user(attacker, pc); return;
    case S7_BURN_UP: cmd7_burn_up(attacker, pc); return;
    case S7_SPEED_SWAP: cmd7_speed_swap(attacker, defender, pc); return;
    case S7_PURIFY: cmd7_purify(attacker, defender, pc); return;
    case S7_PURIFY_HEAL: cmd7_purify_heal(attacker, pc); return;
    case S7_CORE_ENFORCER: cmd7_core_enforcer(defender, pc); return;
    case S7_AURORA_VEIL: cmd7_aurora_veil(attacker, pc); return;
    case S7_SPARKLING_ARIA: cmd7_sparkling_aria(defender, pc); return;
    case S7_SPECTRAL_THIEF: cmd7_spectral_thief(attacker, defender, pc); return;
    case S7_MIND_BLOWN_DAMP: cmd7_mind_blown_damp(attacker, pc); return;
    case S7_PLASMA_FISTS: cmd7_plasma_fists(pc); return;
    case S7_SHELL_TRAP: cmd7_shell_trap(attacker, pc); return;
    case S7_GEN7: x7_branch(pc, g7_moves_on()); return;   /* (to the label under generation 7's moves) */
    /* Parting Shot under generation 7's moves (Showdown's: no switch when the boost did nothing): its target's stages
     * before the drops, then to the label when neither changed (Clear Body, both at -6) */
    case S7_PARTING_BEFORE: g7.parting[0] = (s8)g7_stage(defender, 0xE6); g7.parting[1] = (s8)g7_stage(defender, 0xE8); pc_set(pc + 3); return;
    case S7_PARTING_KEPT:
        x7_branch(pc, g7_moves_on() && g7_stage(defender, 0xE6) == g7.parting[0] && g7_stage(defender, 0xE8) == g7.parting[1]);
        return;
    case S7_INSTRUCT: cmd7_instruct(attacker, defender, pc); return;
    case S7_INSTRUCT_GO: use_move(g7.instruct_move); return;   /* (the target's now: swapped in) */
    case S7_DANCER: g7a_cmd_dancer(attacker, pc); return;
    case S7_DANCE_GO: use_move(g7a_dance_move()); return;   /* (the dancer's now: swapped in) */
    case S7_GEAR_UP_NEXT: {   /* Gear Up's raises: the user's and its partner's, each with Plus or Minus, Attack then Sp. Atk */
        gptr partner = g6_is_doubles() ? g6_partner(attacker) : 0, who[2] = { attacker, partner };
        gptr script = fightFloorGetStatus(0, 0, 0x4B, 0);
        pc_set(pc + 3);
        for (int k = 0; k < 2; k++) {
            if (!g7_plus_minus(who[k])) continue;
            fightFloorSetStatus(0, 0, 0x4B, 0, who[k]);
            static const u16 fields[2] = { 0xE6, 0xE8 }, said[2] = { M7_ATTACK_ROSE, M7_SPATK_ROSE };
            for (int f = 0; f < 2; f++) {
                int stage = g7_stage(who[k], fields[f]);
                if (stage >= 6) continue;
                pokemonSetStatus(who[k], 0, fields[f], 0, (u32)(stage + 7));
                run(g7_say(said[f]));
            }
        }
        fightFloorSetStatus(0, 0, 0x4B, 0, script);
        return;
    }
    }
    colo_log("gen7: unknown sub-operation %u at %08x\n", rd8(pc + 2), pc);
    pc_set(pc + 3);
}

/* ---- the builders ---- */
static void g7_build_shore_up(const G6Move* m) { (void)m; ws_g7_heal_user(S7_SHORE_UP, M6_HP_RESTORED); }
static void g7_build_floral_healing(const G6Move* m) { (void)m; ws_g7_heal_target(S7_FLORAL_HEALING, 1); }
static void g7_build_first_impression(const G6Move* m)
{
    enum { FAIL = 46 };
    ws_x7(S7_FIRST_TURN); ws_to(L(FAIL));
    ws_hit(g6_after_hit);
    ws_label(FAIL);
    ws_fail();
}
/* Baneful Bunker: Protect, which poisons one whose contact move it stopped (g6_move_ends' kind 3) */
static void g7_build_baneful_bunker(const G6Move* m) { (void)m; ws_ext(X6_PROTECT_KIND); ws_b(3); ws_jump(rd32(A_EFFECT_TABLE + 111 * 4)); }
static void after_sparkling_aria(void)
{
    enum { NONE = 47 };
    ws_x7(S7_SPARKLING_ARIA); ws_to(L(NONE));
    ws_say(M7_BURN_HEALED);
    ws_refresh_status_icon(B_DEFENDER);
    ws_label(NONE);
}
static void g7_build_sparkling_aria(const G6Move* m) { (void)m; ws_hit(after_sparkling_aria); }
static void g7_build_strength_sap(const G6Move* m)
{
    enum { FAIL = 48, NO_HEAL, STAT, SAY };
    (void)m;
    ws_check_attack_allowed();
    ws_sub_blocked(L(FAIL));
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_x7(S7_STRENGTH_SAP); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_g6_stat(0, 1, -1, L(STAT), L(SAY));
    ws_x7(S7_STRENGTH_SAP_HEAL); ws_to(L(NO_HEAL));
    ws_set_word_bits(A_FLAGS, 0x100);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_wait_hp_animation(B_ATTACKER);
    ws_say(M7_HP_RESTORED);
    ws_handle_fainted_battler(B_ATTACKER, 0, 0);
    ws_label(NO_HEAL);
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
static void g7_build_aimed(u32 sub, u32 message, int sub_blocks)
{
    enum { FAIL = 52 };
    ws_check_attack_allowed();
    if (sub_blocks) ws_sub_blocked(L(FAIL));
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_x7(sub); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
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
static void g7_build_self(u32 sub, u32 message)
{
    enum { FAIL = 53 };
    ws_check_attack_allowed();
    ws_x7(sub); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    if (message) ws_say(message);
    ws_wait_animation(6);
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
static void g7_build_spotlight(const G6Move* m) { (void)m; g7_build_aimed(S7_SPOTLIGHT, M7_SPOTLIGHT, 0); }
static void g7_build_instruct(const G6Move* m)
{
    enum { FAIL = 53 };
    (void)m;
    ws_check_attack_allowed();
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_x7(S7_INSTRUCT); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_say(M7_INSTRUCTED);
    ws_swap_attacker_and_defender();
    ws_x7(S7_INSTRUCT_GO);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
static void g7_build_toxic_thread(const G6Move* m)
{
    enum { FAIL = 48, STAT = 50, SAY };
    (void)m;
    ws_check_attack_allowed();
    ws_sub_blocked(L(FAIL));
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_x7(S7_TOXIC_THREAD); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_added(2 | ME_CERTAIN);   /* (poison, as the game gives it: its abilities and Safeguard say why not) */
    ws_g6_stat(0, 3, -1, L(STAT), L(SAY));
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
static void g7_build_laser_focus(const G6Move* m) { (void)m; g7_build_self(S7_LASER_FOCUS, M7_LASER_FOCUS); }
static void g7_build_gear_up(const G6Move* m)
{
    enum { FAIL = 52 };
    (void)m;
    ws_check_attack_allowed();
    ws_x7(S7_GEAR_UP); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_x7(S7_GEAR_UP_NEXT);
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
static void after_throat_chop(void) { enum { NONE = 47 }; g6_after_hit(); ws_x7(S7_THROAT_CHOP); ws_to(L(NONE)); ws_label(NONE); }
static void g7_build_throat_chop(const G6Move* m) { (void)m; ws_hit(after_throat_chop); }
static void g7_build_pollen_puff(const G6Move* m)
{
    enum { HEAL = 46 };
    (void)m;
    ws_x7(S7_ALLY); ws_to(L(HEAL));
    ws_hit(g6_after_hit);
    ws_label(HEAL);
    ws_g7_heal_target(S7_POLLEN_HEAL, 0);
}
static void g7_build_psychic_terrain(const G6Move* m) { (void)m; g6_build_terrain(G6_TERRAIN_PSYCHIC, M7_PSYCHIC_TERRAIN); }
static void after_burn_up(void)
{
    enum { NONE = 47 };
    ws_x7(S7_BURN_UP); ws_to(L(NONE));
    ws_say(M7_BURNED_OUT);
    ws_label(NONE);
}
static void g7_build_burn_up(const G6Move* m)
{
    enum { FAIL = 46 };
    (void)m;
    ws_x7(S7_FIRE_USER); ws_to(L(FAIL));
    ws_hit(after_burn_up);
    ws_label(FAIL);
    ws_fail();
}
static void g7_build_speed_swap(const G6Move* m) { (void)m; g7_build_aimed(S7_SPEED_SWAP, M7_SPEED_SWAP, 0); }
static void g7_build_purify(const G6Move* m)
{
    enum { FAIL = 48, NO_HEAL };
    (void)m;
    ws_check_attack_allowed();
    ws_sub_blocked(L(FAIL));
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_x7(S7_PURIFY); ws_b(0); ws_to(L(FAIL)); ws_to(L(FAIL));
    ws_announce_move();
    ws_consume_pp();
    ws_play_move_animation();
    ws_wait_animation(5);
    ws_refresh_status_icon(B_DEFENDER);
    ws_say(M7_STATUS_CURED);
    ws_x7(S7_PURIFY_HEAL); ws_to(L(NO_HEAL));
    ws_set_word_bits(A_FLAGS, 0x100);
    ws_apply_damage_and_update_hp(B_ATTACKER);
    ws_wait_hp_animation(B_ATTACKER);
    ws_say(M7_HP_RESTORED);
    ws_label(NO_HEAL);
    ws_jump(S_MOVE_END);
    ws_label(FAIL);
    ws_jump(S_FAILED);
}
static void after_core_enforcer(void)
{
    enum { NONE = 47 };
    g6_after_hit();
    ws_x7(S7_CORE_ENFORCER); ws_to(L(NONE));
    ws_say(M7_ABILITY_SUPPRESSED);
    ws_label(NONE);
}
static void g7_build_core_enforcer(const G6Move* m) { (void)m; ws_hit(after_core_enforcer); }
static void g7_build_aurora_veil(const G6Move* m) { (void)m; g7_build_self(S7_AURORA_VEIL, M7_AURORA_VEIL); }
static void g7_build_spectral_thief(const G6Move* m)
{
    enum { NONE = 47 };
    (void)m;
    ws_check_attack_allowed();
    ws_check_accuracy(S_HIT_MISS, 0);
    ws_announce_move();
    ws_x7(S7_SPECTRAL_THIEF); ws_to(L(NONE));
    ws_say(M7_STOLE_BOOSTS);
    ws_label(NONE);
    ws_consume_pp();
    ws_hit_damage(g6_after_hit);
}
static void g7_build_mind_blown(const G6Move* m)
{
    enum { FAIL = 46 };
    (void)m;
    ws_x7(S7_MIND_BLOWN_DAMP); ws_to(L(FAIL));
    ws_hit(g6_after_hit);
    ws_label(FAIL);
    ws_fail();
}
static void after_plasma_fists(void)
{
    enum { NONE = 47 };
    g6_after_hit();
    ws_x7(S7_PLASMA_FISTS); ws_to(L(NONE));
    ws_say(M6_ION_DELUGE);
    ws_label(NONE);
}
static void g7_build_plasma_fists(const G6Move* m) { (void)m; ws_hit(after_plasma_fists); }
static void g7_build_shell_trap(const G6Move* m)
{
    enum { FAIL = 46 };
    (void)m;
    ws_x7(S7_SHELL_TRAP); ws_to(L(FAIL));
    ws_hit(g6_after_hit);
    ws_label(FAIL);
    ws_announce_move();
    ws_consume_pp();
    ws_say(M7_SHELL_TRAP_FAILED);
    ws_jump(S_MOVE_END);
}

static void g7_install_builders(void)
{
    static const struct { u16 num; void (*build)(const G6Move*); } own[] = {
        { N_SHORE_UP, g7_build_shore_up }, { N_FIRST_IMPRESSION, g7_build_first_impression }, { N_BANEFUL_BUNKER, g7_build_baneful_bunker },
        { N_SPIRIT_SHACKLE, g6_build_waves }, { N_ANCHOR_SHOT, g6_build_waves }, { N_SPARKLING_ARIA, g7_build_sparkling_aria },
        { N_FLORAL_HEALING, g7_build_floral_healing }, { N_STRENGTH_SAP, g7_build_strength_sap }, { N_SPOTLIGHT, g7_build_spotlight },
        { N_TOXIC_THREAD, g7_build_toxic_thread }, { N_LASER_FOCUS, g7_build_laser_focus }, { N_GEAR_UP, g7_build_gear_up },
        { N_THROAT_CHOP, g7_build_throat_chop }, { N_POLLEN_PUFF, g7_build_pollen_puff }, { N_PSYCHIC_TERRAIN, g7_build_psychic_terrain },
        { N_BURN_UP, g7_build_burn_up }, { N_SPEED_SWAP, g7_build_speed_swap }, { N_PURIFY, g7_build_purify },
        { N_CORE_ENFORCER, g7_build_core_enforcer }, { N_AURORA_VEIL, g7_build_aurora_veil }, { N_SPECTRAL_THIEF, g7_build_spectral_thief }, { N_INSTRUCT, g7_build_instruct },
        { N_MIND_BLOWN, g7_build_mind_blown }, { N_PLASMA_FISTS, g7_build_plasma_fists }, { N_SHELL_TRAP, g7_build_shell_trap },
    };
    for (u32 i = 0; i < sizeof own / sizeof own[0]; i++) g6_builders[own[i].num - G6_FIRST_MOVE] = own[i].build;
}
static void g7a_build_scripts(void);
static void g7_build_scripts(void)
{
    g7a_build_scripts();
    for (u32 k = M7_FIRST; k < M7_LAST; k++) { gptr start = ws_begin(); build_say(MSG(k)); s7_say[k - M7_FIRST] = ws_end(start); }
    /* Throat Chop's: the move isn't used (as Taunt stops one) */
    { gptr start = ws_begin(); ws_say(M7_THROAT_CHOP_CANT); ws_end_move(); s7_throat_chop_cant = ws_end(start); }
    { gptr start = ws_begin(); ws_fail(); s7_failed = ws_end(start); }   /* (announced, its PP used: Showdown's onTry) */
    /* Mind Blown's cost, once the move is over (g7_mind_blown_recoil): the game's weather hurt, without a word */
    { gptr start = ws_begin();
      ws_set_word_bits(A_FLAGS, 0x1100120);
      ws_play_animation(B_ATTACKER, 0x18, 0);
      ws_wait_animation(5);
      ws_apply_damage_and_update_hp(B_ATTACKER);
      ws_animate_damage(B_ATTACKER);
      ws_wait_hp_animation(B_ATTACKER);
      ws_wait_animation(6);
      ws_handle_fainted_battler(B_ATTACKER, 0, 0);
      ws_check_battle_result_and_switch(0);
      ws_clear_word_bits(A_FLAGS, 0x1100120);
      ws_end_sequence();
      s7_mind_blown = ws_end(start); }
    /* a status given by Baneful Bunker or a heated Beak Blast: its icon and its message, for battler 21 */
    { gptr start = ws_begin(); ws_refresh_status_icon(B_SCRIPT); build_say(MSG(M7_POISONED)); s7_poisoned = ws_end(start); }
    { gptr start = ws_begin(); ws_refresh_status_icon(B_SCRIPT); build_say(MSG(M7_BURNED)); s7_burned = ws_end(start); }
}

/* ---- what they change elsewhere (asked by the generation 6 hooks) ---- */

/* the power Showdown works out (basePowerCallback), or 0 */
static u32 g7_power(gptr attacker, gptr defender, u32 n, u32 power)
{
    (void)defender;
    switch (n) {
    case N_POWER_TRIP: return 20 + 20 * g6_stage_sum(attacker);
    case N_STOMPING_TANTRUM: { G6Volatile* v = g6vol(attacker); return v && v->last_failed ? power * 2 : power; }
    }
    return 0;
}
/* the type a move is used as: Revelation Dance its user's first type, Multi-Attack its Memory's */
/* Silvally's Memory's type (host/gen7_items.inc), TYPE_NONE without one */
static u32 g7_memory_type(gptr out);
static u32 g7_type(gptr attacker, u32 move, u32 type)
{
    u32 n = g7_national(move);
    if (n == N_REVELATION_DANCE) { Battler a; read_battler(attacker, &a); return a.types[0] == TYPE_NONE ? TYPE_NORMAL : a.types[0]; }
    if (n == N_MULTI_ATTACK) { u32 t = g7_memory_type(attacker); return t != TYPE_NONE ? t : type; }
    return type;
}
/* the category a move is used as: Photon Geyser physical when the user's Attack is higher than its Sp. Atk, as they
 * stand (Showdown's onModifyMove), else its own (`category`) */
static u32 g7_category(gptr attacker, u32 move, u32 category)
{
    if (!attacker || g7_national(move) != N_PHOTON_GEYSER && g7_national(move) != N_LIGHT_THAT_BURNS_THE_SKY) return category;
    Battler a; read_battler(attacker, &a);
    return staged(a.stage_atk, a.atk) > staged(a.stage_spa, a.spa) ? PHYSICAL : SPECIAL;
}
/* the moves that ignore their target's ability (Showdown's ignoreAbility): Mold Breaker for the move */
static int g7_ignores_abilities(u32 move)
{
    u32 n = g7_national(move);
    return n == N_SUNSTEEL_STRIKE || n == N_MOONGEIST_BEAM || n == N_PHOTON_GEYSER || n == N_SEARING_SUNRAZE_SMASH ||
           n == N_MENACING_MOONRAZE_MAELSTROM || n == N_LIGHT_THAT_BURNS_THE_SKY;
}
/* a critical hit for certain: Laser Focus', and Merciless' at a poisoned target */
static u32 g7_ability_of(gptr out);
static int g7_will_crit(gptr attacker, gptr defender)
{
    G6Volatile* v = g6vol(attacker);
    if (v && v->laser_focus) return 1;
    return g7_ability_of(attacker) == AB7_MERCILESS && defender && (has_joutai(defender, J_POISON) || has_joutai(defender, J_TOXIC));
}
/* a move it can't use: a sound move after Throat Chop (the game says why) */
/* and generation 7's to old moves (M_GEN7_MOVES): Dark Void only Darkrai's, Destiny Bond not twice in a row
 * ("But it failed!") */
enum { SP_DARKRAI = 491 + NEW_SPECIES, N_DARK_VOID = 464, N_DESTINY_BOND = 194 };
static gptr g7_cant_use(gptr out, u32 move)
{
    G6Volatile* v = g6vol(out);
    if (v && v->throat_chop && (g6_any_flags(move) & G6O_SOUND)) { build_scripts(); return s7_throat_chop_cant; }
    if (!g7_moves_on()) return 0;
    u32 n = g7_national(move);
    if (n == N_DARK_VOID && (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) != SP_DARKRAI) { build_scripts(); return s7_failed; }
    if (n == N_DESTINY_BOND && v && v->last_landed && g7_national(v->last_move) == N_DESTINY_BOND) { build_scripts(); return s7_failed; }
    return 0;
}
/* the turn's first move: who readies Beak Blast or Shell Trap says so first, fastest first (Showdown's
 * beforeTurnCallback) */
static void g7_charge_turn(void)
{
    if (g7.charged_turn == g4.total_turns + 1) return;
    g7.charged_turn = g4.total_turns + 1;
    int any = 0;
    for (int i = 0; i < SLOTS; i++) {
        gptr o = g4.b[i].out;
        if (!o || !alive(o)) continue;
        u32 n = g7_national(selected_move(o));
        any |= n == N_BEAK_BLAST || n == N_SHELL_TRAP;
    }
    if (!any) return;
    gptr order[SLOTS]; int n = speed_order(order);
    gptr script = fightFloorGetStatus(0, 0, 0x4B, 0);
    for (int i = 0; i < n; i++) {
        G6Volatile* v = g6vol(order[i]);
        u32 m = g7_national(selected_move(order[i]));
        if (!v || !alive(order[i])) continue;
        if (m == N_BEAK_BLAST) { v->heating = 1; fightFloorSetStatus(0, 0, 0x4B, 0, order[i]); run(g7_say(M7_HEATING_UP)); }
        if (m == N_SHELL_TRAP) { v->shell_trap = 1; v->shell_hit = 0; fightFloorSetStatus(0, 0, 0x4B, 0, order[i]); run(g7_say(M7_SHELL_TRAP_SET)); }
    }
    fightFloorSetStatus(0, 0, 0x4B, 0, script);
}
static void g7_move_starts(gptr attacker, u32 move)
{
    g7_charge_turn();
    g7_ignoring_abilities = (u8)g7_ignores_abilities(move);
    G6Volatile* v = g6vol(attacker);
    if (v && g7_national(move) == N_BEAK_BLAST) v->heating = 0;   /* (its beak cools as it attacks: Showdown's onAfterMove) */
    g7.corroding = g7a_corrodes(attacker) && g7a_poisons(move) ? attacker : 0;
    g7.mind_blown = 0;
}
/* the move is over: whether it failed (Stomping Tantrum's next), Laser Focus spent, Baneful Bunker's poison, a contact
 * hit on a heated Beak Blast burns, a physical hit on a set Shell Trap springs it */
static void g7_move_ends(gptr attacker, gptr defender, int stopped_by_shield, u32 move)
{
    G6Volatile* va = g6vol(attacker), *vd = g6vol(defender);
    g7.corroding = 0;
    if (va) { va->last_failed = !landed(); va->last_move = (u16)move; va->last_landed = (u8)landed(); }
    if (va && va->laser_focus && landed() && (wazaGetStatus(0, move, 7, 0) & 0xFFFF)) va->laser_focus = 0;
    g7_ignoring_abilities = 0;
    int contact = ((move_flags(move) & FLAG_CONTACT) || (g6_flags(move) & G6F_CONTACT)) && !g7a_no_contact(attacker);
    if (stopped_by_shield && vd && vd->protect_kind == 3 && contact && alive(attacker)) {
        Battler a; read_battler(attacker, &a);
        if (!a.status && !has_type(&a, TYPE_POISON) && !has_type(&a, TYPE_STEEL) && a.ability != AB_IMMUNITY) {
            build_scripts();
            fightFloorSetStatus(0, 0, 0x4B, 0, attacker);
            start_joutai(attacker, J_POISON, 0);
            run(s7_poisoned);
        }
    }
    if (!defender || defender == attacker || !landed() || !alive(defender)) return;
    int took = physical_taken(defender) || special_taken(defender);
    if (vd && vd->heating && contact && took && alive(attacker)) {
        Battler a; read_battler(attacker, &a);
        if (!a.status && !has_type(&a, TYPE_FIRE) && a.ability != AB_WATER_VEIL) {
            build_scripts();
            fightFloorSetStatus(0, 0, 0x4B, 0, attacker);
            start_joutai(attacker, J_BURN, 0);
            run(s7_burned);
        }
    }
    if (vd && vd->shell_trap && physical_taken(defender) && side_of_out(attacker) != side_of_out(defender)) {
        vd->shell_hit = 1;
        if (!colo_gen4_moved(defender)) g6_order_prioritize(attacker, defender);   /* (it springs next) */
    }
}
/* each turn's start: what lasted a turn goes */
static void g7_turn_over(void)
{
    for (int i = 0; i < SLOTS; i++) { G6Volatile* v = &g6.b[i]; v->heating = v->shell_trap = v->shell_hit = 0; }
}
/* the field's end of the turn: Aurora Veil's turns */
static void g7_turn_end_field(void)
{
    if (!colo_turn_end_part(TP_SIDES)) return;
    for (int side = 0; side < 2; side++)
        if (g7.aurora_veil[side] && !--g7.aurora_veil[side]) { fightFloorSetStatus(0, 0, 0x36, 0, side_first(side)); run(g7_say(M7_AURORA_VEIL_ENDS)); }
}
/* each Pokemon's end of the turn: Laser Focus and Throat Chop count down, and it has been out a turn */
static void g7_turn_end_battler(gptr out)
{
    G6Volatile* v = g6vol(out);
    if (!v) return;
    if (v->laser_focus) v->laser_focus--;
    if (v->throat_chop) v->throat_chop--;
    if (v->turns_out < 255) v->turns_out++;
}
/* Brick Break and Psychic Fangs break Aurora Veil too (their script breaks the screens: colo_gen4_* asks) */
static void g7_break_veil(gptr defender) { int side = side_of_out(defender); if (side >= 0 && side <= 1) g7.aurora_veil[side] = 0; }
static void g7a_dancer_hook(void);
static void g7_battle_start(void) { memset(&g7, 0, sizeof g7); g7a_dancer_hook(); }


/* ---- generation 7's own Z-Moves' effects, once the move is over (host/gen6_zmove.inc g6z_move_ends): Stoked
 * Sparksurfer paralyzes its target, Clangorous Soulblaze raises each of its user's stats, Splintered Stormshards ends a
 * terrain (Guardian of Alola's damage: g6z_damage; Light That Burns the Sky's kind: g7_category; Searing Sunraze Smash,
 * Menacing Moonraze Maelstrom and Light That Burns the Sky ignore abilities as the moves they come from) ---- */
static void g7z_move_ends(gptr attacker, u32 zmove)
{
    if (!zmove || !landed() || !alive(attacker)) return;
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    if (zmove == 700 && defender && alive(defender) && !fightOutPokemonGetJoutaiMigawariHp(defender)) {
        Battler d; read_battler(defender, &d);
        if (!d.status && !has_type(&d, TYPE_ELECTRIC) && d.ability != 7 /* Limber */) {
            build_scripts();
            fightFloorSetStatus(0, 0, 0x4B, 0, defender);
            start_joutai(defender, J_PARALYSIS, 0);
            run(g7_say(M7_PARALYZED));
        }
    }
    if (zmove == 728) {   /* each stat one up (Showdown's selfBoost) */
        static const u8 stats[5] = { 1, 2, 4, 5, 3 };
        int any = 0;
        for (int i = 0; i < 5; i++) any |= g6_change_stage(attacker, stats[i], 1) != 0;
        if (any) { build_scripts(); fightFloorSetStatus(0, 0, 0x4B, 0, attacker); run(g7_say(M7_STATS_ROSE)); }
    }
    if (zmove == 727 && g6.terrain) { g6.terrain = 0; build_scripts(); run(g6_say(M6_TERRAIN_ENDS)); }
}
