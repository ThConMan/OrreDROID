/* ---- generation 7's abilities (the game's 193 to 234, Showdown's numbers + 1), for both games ----
 * Included by host/gen4.c after host/gen6_abilities.inc and host/gen7_moves.inc, on the same hooks (asked from there
 * as g7a_*). Pokemon Showdown's generation 7 code (data/abilities.ts) is the reference for each. Slush Rush, Galvanize,
 * Surge Surfer, Tangling Hair and Power of Alchemy (the Alola forms') are host/gen6_abilities.inc's. Generation 7's
 * changes to older abilities are the mechanic M_GEN7_ABILITIES: Prankster's raised status moves fail against Dark
 * types, Gale Wings works at full HP only, Aerilate, Pixilate and Refrigerate boost by a fifth (not a third), Normalize
 * by a fifth too, Parental Bond's second hit does a quarter, Weak Armor raises Speed by two.
 *
 * The battle forms: Wishiwashi's School Form (Schooling, from level 20 above a quarter of its HP), Minior's Meteor Form
 * (Shields Down, above half: no status takes), Mimikyu's Busted Form (Disguise: the first hit it takes does nothing,
 * once a battle), Ash-Greninja (Battle Bond: when it makes a foe faint), Zygarde's Complete Forme (Power Construct, at
 * half its HP or less at a turn's end: its HP rises by its new HP's difference), Silvally's type by its Memory (RKS
 * System: host/gen7_items.inc). Their stats come from the forms table (host/gen6_abilities.inc g6_forms); the models,
 * where the launcher made the form's (model-form1.pkx), are changed as the generation 6 forms' are. */

enum { ANN7_SURGED = 0x2000 };   /* (Volatile.announced, past ANN6_*) */
static int g7a_on(void) { return colo_gen4_rules() && colo_mechanic(M_GEN7_ABILITIES); }
static u32 g7_ability_of(gptr out) { return g6_ability_of(out); }

/* ---- the battle's own of each Pokemon: Disguise busted, Battle Bond's form, Power Construct's (kept till it ends) ---- */
typedef struct { gptr pokemon; u16 entry; u8 busted, bonded, complete; u16 max_before; } G7Mon;
static G7Mon g7mons[12];
static G7Mon* g7mon(gptr out)
{
    if (!out) return NULL;
    u16 entry; gptr p = g6_mon_of(fightOutPokemonGetPokemonPtr(out), &entry);
    for (int i = 0; i < 12; i++) if (g7mons[i].pokemon == p && g7mons[i].entry == entry) return &g7mons[i];
    for (int i = 0; i < 12; i++) if (!g7mons[i].pokemon) { memset(&g7mons[i], 0, sizeof g7mons[i]); g7mons[i].pokemon = p; g7mons[i].entry = entry; return &g7mons[i]; }
    return NULL;
}
static void g7a_battle_start(void) { memset(g7mons, 0, sizeof g7mons); }

/* the species of the forms, by their numbers in the game (the launcher's: generation 7's Pokemon 70 past their own;
 * a form's row, 878 on) */
enum { SP_WISHIWASHI = 746 + 70 + NEW_SPECIES - 26, SP_MINIOR = 774 + 70 + NEW_SPECIES - 26, SP_MIMIKYU = 778 + 70 + NEW_SPECIES - 26,
       SP_ZYGARDE = 718 + NEW_SPECIES, SP_ZYGARDE_10 = 886 + NEW_SPECIES - 26, SP_GRENINJA_BOND = 887 + NEW_SPECIES - 26,
       SP_SILVALLY = 773 + 70 + NEW_SPECIES - 26 };

/* the message a Pokemon's ability says, by key ({1e} it, {1c} its ability) */
static void g7a_say(gptr out, u32 key) { build_scripts(); fightFloorSetStatus(0, 0, 0x4B, 0, out); run(g7_say(key)); }

/* ---- the damage ---- */
/* the power's (onBasePower): the user's partner's Battery for a special move, Normalize's fifth (generation 7) */
static u32 g7a_power(const Battler* a, const Battler* d, u32 move, u32 type, int physical)
{
    u32 m = 4096;
    (void)d; (void)type;
    gptr p = g6_partner(a->out);
    if (!physical && p && alive(p) && g6_ability_of(p) == AB7_BATTERY) m = chain(m, 5325);
    if (a->ability == AB_NORMALIZE && g7a_on()) m = chain(m, 4915);
    (void)move;
    return m;
}
/* the attacking stat's (onModifyAtk, onModifySpA, the target's onSourceModifyAtk): Steelworker (Steel moves half
 * again), Water Bubble (its Water moves twice; Fire moves at it halved), Stakeout (twice at a Pokemon that came out
 * this turn) */
static u32 g7a_attack(const Battler* a, const Battler* d, u32 type)
{
    u32 m = 4096;
    if (a->ability == AB7_STEELWORKER && type == TYPE_STEEL) m = chain(m, 6144);
    if (a->ability == AB7_WATER_BUBBLE && type == TYPE_WATER) m = chain(m, 8192);
    if (ignorable(a, d, AB7_WATER_BUBBLE) && type == TYPE_FIRE) m = chain(m, 2048);
    if (a->ability == AB7_STAKEOUT) { G6Volatile* v = g6vol(d->out); if (v && !v->turns_out) m = chain(m, 8192); }
    return m;
}
/* the final modifier (onSourceModifyDamage, onModifyDamage): Shadow Shield at full HP and Prism Armor at a super
 * effective hit (not ignorable), Fluffy (contact halved, Fire twice), the user's Neuroforce at a super effective hit */
static u32 g7a_final(const Battler* a, const Battler* d, u32 move, u32 type, u32 e)
{
    u32 m = 4096;
    if (d->ability == AB7_SHADOW_SHIELD && d->hp >= d->max_hp) m = chain(m, 2048);
    if (d->ability == AB7_PRISM_ARMOR && e > 4) m = chain(m, 3072);
    if (ignorable(a, d, AB7_FLUFFY)) {
        int contact = (g6_any_flags(move) & G6O_CONTACT) && a->ability != AB7_LONG_REACH;
        if (contact) m = chain(m, 2048);
        if (type == TYPE_FIRE) m = chain(m, 8192);
    }
    if (a->ability == AB7_NEUROFORCE && e > 4) m = chain(m, 5120);
    return m;
}
/* Disguise: a damaging hit at Mimikyu that isn't busted does nothing (not through a substitute; a Mold Breaker's move
 * goes past it), once a battle; said after the hit (g7a_after_damage) */
static gptr g7a_disguised;
static u32 g7a_disguise(const Battler* a, const Battler* d, u32 damage)
{
    G7Mon* mon = g7mon(d->out);
    if (!damage || !mon || mon->busted || !ignorable(a, d, AB7_DISGUISE) || (d->species & 0xFFFF) != SP_MIMIKYU ||
        fightOutPokemonGetJoutaiMigawariHp(d->out)) return damage;
    mon->busted = 1;
    g7a_disguised = d->out;
    return 0;
}

/* ---- priority (onModifyPriority): Triage's healing moves three up; generation 7's Gale Wings at full HP only; and
 * whether Prankster raised the move (its status moves fail at Dark types, generation 7) ---- */
static int g7a_priority(gptr out, u32 move, int gen6_bonus)
{
    u32 ab = g6_ability_of(out);
    if (ab == AB7_TRIAGE && (g6_any_flags(move) & G6O_HEAL)) return 3;
    if (ab == AB6_GALE_WINGS && g7a_on()) {
        Battler b; read_battler(out, &b);
        if (b.hp < b.max_hp && used_type(out, move) == TYPE_FLYING) return 0;
    }
    return gen6_bonus;
}
/* the scripts for a move stopped at its target (as the game's ability immunities: with PP used or not) */
static gptr s7a_priority_blocked[2], s7a_no_effect[2];
static void g7a_build_scripts(void)
{
    for (int k = 0; k < 2; k++) {
        for (int which = 0; which < 2; which++) {
            gptr start = ws_begin();
            if (!k) ws_consume_pp();
            ws_announce_move();
            ws_wait_frames(0x20);
            ws_print_message(which ? GM_DOESNT_AFFECT : MSG(M7_CANT_USE_PRIORITY));
            ws_wait_message(0x40);
            ws_set_status_halfword(7, 0, 0, 0x3B, 0, A_SHORT_82);
            ws_jump(S_MOVE_END);
            (which ? s7a_no_effect : s7a_priority_blocked)[k] = ws_end(start);
        }
    }
}
/* Queenly Majesty, Dazzling: a foe's move of raised priority at the holder or its partner isn't used (the game says
 * so as for Psychic Terrain's protection); Prankster's raised status move at a Dark type fails (generation 7) */
static gptr g7a_blocks(gptr attacker, gptr defender, u32 move, int pp_used)
{
    if (!attacker || !defender || attacker == defender || side_of_out(attacker) == side_of_out(defender)) return 0;
    Battler a; read_battler(attacker, &a);
    int priority = (s8)g6_priority(attacker, move) + g6_priority_bonus(attacker, move);
    if (priority > 0 && !breaks_mold(a.ability)) {
        gptr p = g6_partner(defender);
        u32 own = g6_ability_of(defender), partner = p && alive(p) ? g6_ability_of(p) : 0;
        if (own == AB7_QUEENLY_MAJESTY || own == AB7_DAZZLING || partner == AB7_QUEENLY_MAJESTY || partner == AB7_DAZZLING) {
            build_scripts();
            return s7a_priority_blocked[pp_used ? 1 : 0];
        }
    }
    if (g7a_on() && a.ability == AB6_PRANKSTER && !(wazaGetStatus(0, move, 7, 0) & 0xFFFF)) {
        Battler d; read_battler(defender, &d);
        if (has_type(&d, TYPE_DARK)) { build_scripts(); return s7a_no_effect[pp_used ? 1 : 0]; }   /* ("It doesn't affect...") */
    }
    return 0;
}

/* ---- the type a move is used as: Liquid Voice's sound moves are Water ---- */
static u32 g7a_type(gptr attacker, u32 move, u32 type)
{
    if (g6_ability_of(attacker) == AB7_LIQUID_VOICE && (g6_any_flags(move) & G6O_SOUND)) return TYPE_WATER;
    return type;
}
/* Long Reach: its moves make no contact; nor do a Protective Pads holder's for what answers contact
 * (host/gen7_items.inc) */
static int g7a_no_contact(gptr attacker) { return g6_ability_of(attacker) == AB7_LONG_REACH || g7i_pads(attacker); }

/* ---- statuses: Comatose (as if asleep: none takes), Minior's Meteor Form (Shields Down: none), Water Bubble (no
 * burn); Corrosion's user poisons Steel and Poison types ---- */
static int g7a_status_immune(gptr target, u32 status)
{
    u32 ab = g6_ability_of(target);
    if (ab == AB7_COMATOSE) return 1;
    if (ab == AB7_SHIELDS_DOWN) { G6Volatile* v = g6vol(target); if (v && v->form && (figthOutPokemonGetPokemonDataId(target) & 0xFFFF) == SP_MINIOR) return 1; }
    if (ab == AB7_WATER_BUBBLE && status == 3) return 1;
    return 0;
}
static int g7a_corrodes(gptr attacker) { return g7a_on() && attacker && g6_ability_of(attacker) == AB7_CORROSION; }
/* the status moves that poison (the game's effects: Toxic's 33, Poison Powder's and Poison Gas's 66) */
static int g7a_poisons(u32 move)
{
    u32 effect = wazaGetStatus(0, move, 9, 0) & 0xFFFF;
    return move && !(wazaGetStatus(0, move, 7, 0) & 0xFFFF) && (effect == 33 || effect == 66);
}
/* Corrosion: while its user's status move that poisons is used, the other Pokemon's Poison and Steel types aren't seen
 * by the game's checks of them (colo_gen4_type), so it poisons them too (Showdown's setStatus: no immunity to the
 * Corrosion user's poison) */
static int g7a_corroded(gptr out, u32 type)
{
    return (type == TYPE_POISON || type == TYPE_STEEL) && g7.corroding && out && out != g7.corroding && alive(g7.corroding);
}

/* ---- stat changes: Full Metal Body stops any a foe makes (not ignorable) ---- */
static int g7a_stops_drop(gptr target, int own)
{
    return !own && g6_ability_of(target) == AB7_FULL_METAL_BODY;
}

/* ---- HP: whether a hit took it from above half to half or less (Berserk, Emergency Exit, Wimp Out) ---- */
static void g7a_hp_set(gptr target, s32 hp, s32 to)
{
    G6Volatile* v = g6vol(target);
    if (!v) return;
    Battler b; read_battler(target, &b);
    if ((u32)hp * 2 > b.max_hp && (u32)to * 2 <= b.max_hp && to > 0) v->crossed_half = 1;
}

/* ---- after a hit (g6_after_damage): the attacker's Beast Boost and Battle Bond (it made the target faint), the
 * target's Disguise said, Stamina, Water Compaction, Berserk, Innards Out, Emergency Exit and Wimp Out ---- */
static u32 g7a_best_stat(gptr out)
{
    Battler b; read_battler(out, &b);
    u32 speed = g6_form_speed(out, pokemonGetStatus(b.pokemon, 0, 0x8C, 0) & 0xFFFF);
    u32 stats[6] = { 0, b.atk, b.def, speed, b.spa, b.spd }, best = 1;   /* (the script's order: Attack, Defense, Speed, Sp. Atk, Sp. Def) */
    static const u8 order[5] = { 1, 2, 4, 5, 3 };   /* (Showdown's ties: atk, def, spa, spd, spe) */
    for (int i = 1; i < 5; i++) if (stats[order[i]] > stats[best]) best = order[i];
    return best;
}
static void g6_set_form(gptr out, int form, u32 message);
static void g7a_bond(gptr out);
static int g6_can_switch_out(gptr out);
static gptr s6i_eject;
static int g7a_after_damage(gptr attacker, gptr defender, int took, u32 type, int physical)
{
    int ran = 0;
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    G6Volatile* vd = g6vol(defender);
    if (g7a_disguised == defender) {
        g7a_disguised = 0;
        g7a_say(defender, M7_DISGUISE_DECOY);
        if (colo_pack_form_model(d.species & 0xFFFF, 1) && vd) { vd->form = 1; }   /* (its Busted Form's model, where made) */
        g7a_say(defender, M7_DISGUISE_BUSTED);
        ran = 1;
    }
    if (!d.hp && a.hp) {
        if (a.ability == AB7_BEAST_BOOST) { g6a_boost(attacker, g7a_best_stat(attacker), 1); ran = 1; }
        if (a.ability == AB7_BATTLE_BOND) { g7a_bond(attacker); ran = 1; }
        if (d.ability == AB7_INNARDS_OUT && a.ability != AB_MAGIC_GUARD) {
            Volatile* v = vol(defender);
            u32 lost = v ? v->last_damage : 0;
            if (lost) { wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, lost); run(S_ROUGH_SKIN); ran = 1; }
        }
    }
    if (!took || !d.hp) { if (vd) vd->crossed_half = 0; return ran; }
    if (d.ability == AB7_STAMINA) { g6a_boost(defender, 2, 1); ran = 1; }
    if (d.ability == AB7_WATER_COMPACTION && type == TYPE_WATER) { g6a_boost(defender, 2, 2); ran = 1; }
    if (vd && vd->crossed_half) {
        vd->crossed_half = 0;
        if (d.ability == AB7_BERSERK && !g6_sheer_forced(attacker)) { g6a_boost(defender, 4, 1); ran = 1; }
        if ((d.ability == AB7_EMERGENCY_EXIT || d.ability == AB7_WIMP_OUT) && g6_can_switch_out(defender)) {
            build_scripts();
            went_back_trainer(defender);
            run(s6i_eject);   /* (as an Eject Button sends it back: its trainer picks the next) */
            ran = 1;
        }
    }
    (void)physical;
    return ran;
}

/* ---- the battle forms ---- */
static int g7a_form_species(u32 species)
{
    return species == SP_WISHIWASHI || species == SP_MINIOR || species == SP_ZYGARDE || species == SP_ZYGARDE_10 ||
           species == SP_GRENINJA_BOND || species == SP_MIMIKYU;
}
/* Schooling and Shields Down, as it comes out and at each turn's end */
static void g7a_check_form(gptr out)
{
    Battler b; read_battler(out, &b);
    G6Volatile* v = g6vol(out);
    u32 species = b.species & 0xFFFF;
    if (!v || !b.hp) return;
    if (b.ability == AB7_SCHOOLING && species == SP_WISHIWASHI) {
        int school = b.level >= 20 && b.hp * 4 > b.max_hp;
        if (school && !v->form) g6_set_form(out, 1, M7_SCHOOL);
        else if (!school && v->form) g6_set_form(out, 0, M7_SOLO);
    }
    if (b.ability == AB7_SHIELDS_DOWN && species == SP_MINIOR) {
        /* (its row is its Core Form; its form 1, the Meteor Form, it comes out in, without a word) */
        int meteor = b.hp * 2 > b.max_hp;
        if (meteor && !v->form) g6_set_form(out, 1, v->turns_out ? M7_SHIELDS_UP : 0);
        else if (!meteor && v->form) g6_set_form(out, 0, M7_SHIELDS_DOWN);
    }
}
/* Battle Bond: Greninja becomes Ash-Greninja, once a battle */
static void g7a_bond(gptr out)
{
    G7Mon* mon = g7mon(out);
    if (!mon || mon->bonded || (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) != SP_GRENINJA_BOND) return;
    mon->bonded = 1;
    g6_set_form(out, 1, M7_BOND);
}
/* Power Construct: Zygarde at half its HP or less at a turn's end becomes its Complete Forme, its HP up by the
 * difference of its new most HP (kept till the battle's over; put back as the battle Pokemon go back to the party:
 * g7a_battle_over) */
static u32 g6_stat_from(gptr pokemon, u32 level, u32 base, u32 k);
static void g7a_power_construct(gptr out)
{
    Battler b; read_battler(out, &b);
    u32 species = b.species & 0xFFFF;
    G6Volatile* v = g6vol(out);
    G7Mon* mon = g7mon(out);
    if (b.ability != AB7_POWER_CONSTRUCT || (species != SP_ZYGARDE && species != SP_ZYGARDE_10) || !b.hp || !v || !mon ||
        mon->complete || b.hp * 2 > b.max_hp) return;
    g7a_say(out, M7_PRESENCE);
    mon->complete = 1;
    v->form = 1;
    u32 base = (b.level * 2 * 216 + (pokemonGetStatus(b.pokemon, 0, 0x93, 0) & 0xFF) * b.level + (pokemonGetStatus(b.pokemon, 0, 0x8D, 0) & 0xFF) / 4 * b.level) / 100;
    u32 max = base + b.level + 10;
    mon->max_before = (u16)b.max_hp;
    if (max > b.max_hp) {
        pokemonSetStatus(b.pokemon, 0, 0x87, 0, max);
        pokemonSetStatus(b.pokemon, 0, 0x83, 0, b.hp + (max - b.max_hp));
    }
    g6_set_form(out, 1, M7_COMPLETE);
}
/* the battle Pokemon go back to the party (fightTrainerBackFightPokemonToTemotiPokemon, wrapped): a Complete Forme's
 * most HP is its own again (its HP no more than that) */
void colo_gen7_battle_over(void)
{
    if (!colo_gen4_rules()) return;
    for (int i = 0; i < SLOTS; i++) {
        gptr out = g4.b[i].out;
        G7Mon* mon = out ? g7mon(out) : 0;
        if (!mon || !mon->complete || !mon->max_before) continue;
        gptr p = fightOutPokemonGetPokemonPtr(out);
        u32 hp = pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF;
        pokemonSetStatus(p, 0, 0x87, 0, mon->max_before);
        if (hp > mon->max_before) pokemonSetStatus(p, 0, 0x83, 0, mon->max_before);
        mon->complete = 0; mon->max_before = 0;
    }
}

/* ---- as it comes out: the Surges (their terrain, 5 turns, 8 with a Terrain Extender), Schooling, Shields Down ---- */
static int g7i_terrain_extender(gptr out);
static void g7a_appear(gptr* order, int n)
{
    static const struct { u16 ability; u8 terrain; u16 message; } surges[] = {
        { AB7_ELECTRIC_SURGE, G6_TERRAIN_ELECTRIC, M6_ELECTRIC_TERRAIN }, { AB7_PSYCHIC_SURGE, G6_TERRAIN_PSYCHIC, M7_PSYCHIC_TERRAIN },
        { AB7_MISTY_SURGE, G6_TERRAIN_MISTY, M6_MISTY_TERRAIN }, { AB7_GRASSY_SURGE, G6_TERRAIN_GRASSY, M6_GRASSY_TERRAIN } };
    for (int i = 0; i < n; i++) {
        gptr out = order[i];
        G6Volatile* v = g6vol(out);
        Volatile* gv = vol(out);
        if (!v || !alive(out)) continue;
        g7a_check_form(out);
        u32 ab = g6_ability_of(out);
        if (!gv || (gv->announced & ANN7_SURGED)) continue;
        for (u32 k = 0; k < sizeof surges / sizeof surges[0]; k++) {
            if (surges[k].ability != ab) continue;
            gv->announced |= ANN7_SURGED;
            if (g6.terrain == surges[k].terrain) break;
            g6.terrain = surges[k].terrain;
            g6.terrain_turns = g7i_terrain_extender(out) ? 8 : 5;
            build_scripts();
            run(surges[k].message >= M7_FIRST ? g7_say(surges[k].message) : g6_say(surges[k].message));
        }
    }
    g7i_seeds();   /* (a Seed for the terrain there: host/gen7_items.inc) */
}

/* ---- at a faint: Soul-Heart (each other Pokemon's: Sp. Atk up one), Receiver (its partner's ability, as Power of
 * Alchemy) ---- */
static void g7a_fainted(gptr gone)
{
    for (int j = 0; j < SLOTS; j++) {
        gptr out = g4.b[j].out;
        if (!out || out == gone || !alive(out) || fightOutPokemonCheckFightOut(out) != 1) continue;
        if (g6_ability_of(out) == AB7_SOUL_HEART) g6a_boost(out, 4, 1);
    }
}

/* ---- each Pokemon's end of the turn: the forms ---- */
static void g7a_turn_end(gptr out)
{
    g7a_check_form(out);
    g7a_power_construct(out);
}


/* ---- Dancer: each other Pokemon out with it uses a dance move another has just used, at once, in turn by Speed
 * (Showdown's runMove dancers: not for a move another one called, nor one a dancer copied) ----
 * Every move's script ends in the game's own S_MOVE_END: its byte cleared, its effects finished (finish_move_effects),
 * the move ended. That start is spliced (once the battle's scripts are there) to a script of the port's that does the
 * same, then asks for a dancer (S7_DANCER): with one, it is swapped in as the attacker and goes on to the move, as
 * Instruct's target does (S7_DANCE_GO), and its move ends there again, for the next dancer; with none, the move ends.
 * Only where S_MOVE_END is as both games have it (set_byte, finish_move_effects, end_move); else no Dancer. */
#if COLO_XD
enum { OP_JUMP = 0x29, OP_SWAP = 0x60, OP_END = 0x3E, OP_SET = 0x2F, OP_FINISH = 0x4A };
#else
enum { OP_JUMP = 0x28, OP_SWAP = 0x5F, OP_END = 0x3D, OP_SET = 0x2E, OP_FINISH = 0x49 };
#endif
static gptr g7a_dance_script;
static struct { gptr user; u16 move; u8 danced; u8 on; } g7d;
/* A Pokemon lent to another's move (a dancer, Instruct's target): its own chosen move (its fight waza, which the move
 * it's lent to takes over) kept, and given back as that move ends (its move end's S7_DANCER), so its own turn to come
 * is still its own */
static gptr g7_lent_out, g7_lent_waza;
static u16 g7_lent_move;   /* (its fight waza's move in use, which the copy doesn't carry) */
static void g7_lend(gptr out)
{
    extern gptr colo_low_alloc(u32 size);
    if (!g7_lent_waza) g7_lent_waza = colo_low_alloc(0xC0);
    if (!g7a_dance_script) return;   /* (given back only where the move end is spliced) */
    fightWazaBiosCopy(g7_lent_waza, pokemonGetStatus(out, 0, 0xD9, 0));
    g7_lent_move = (u16)(fightOutPokemonGetUseWazaDataId(out) & 0xFFFF);
    g7_lent_out = out;
    if (logging()) colo_log("gen7: %08x lent, its own move %u kept\n", out, g7_lent_move);
}
static void g7_give_back(gptr attacker)
{
    if (!g7_lent_out) return;   /* (the move it was lent to goes straight on to its end: this one) */
    if (logging() && attacker != g7_lent_out) colo_log("gen7: a lent move ends with %08x the attacker\n", attacker);
    attacker = g7_lent_out;
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    fightWazaBiosCopy(waza, g7_lent_waza);
    fightWazaSetUseWazaStatus(waza, g7_lent_move);
    if (logging()) colo_log("gen7: %08x's own move %u given back\n", attacker, g7_lent_move);
    g7_lent_out = 0;
}
static void g7a_dancer_hook(void)
{
    memset(&g7d, 0, sizeof g7d);
    g7_lent_out = 0;
    if (!g7a_on()) return;
    if (rd8(S_MOVE_END) == OP_JUMP && g7a_dance_script && rd32(S_MOVE_END + 1) == g7a_dance_script) return;   /* (spliced already) */
    if (rd8(S_MOVE_END) != OP_SET || rd8(S_MOVE_END + 6) != OP_FINISH || rd8(S_MOVE_END + 9) != OP_END) {
        if (logging()) colo_log("gen7: Dancer: the game's move end isn't as expected (%02x %02x %02x): no Dancer\n",
                                rd8(S_MOVE_END), rd8(S_MOVE_END + 6), rd8(S_MOVE_END + 9));
        return;
    }
    extern gptr colo_low_alloc(u32 size);
    if (!g7a_dance_script) g7a_dance_script = colo_low_alloc(32);
    gptr p = g7a_dance_script;
    for (u32 i = 0; i < 9; i++) wr8(p + i, rd8(S_MOVE_END + i));   /* (its byte cleared, its effects finished) */
    u32 at = 9, end = at + 7 + 1 + 3;
    wr8(p + at, 0xFF); wr8(p + at + 1, X7_FIRST); wr8(p + at + 2, S7_DANCER); wr32(p + at + 3, p + end);   /* (no dancer: to the end) */
    at += 7;
    wr8(p + at++, OP_SWAP);
    wr8(p + at, 0xFF); wr8(p + at + 1, X7_FIRST); wr8(p + at + 2, S7_DANCE_GO); at += 3;
    wr8(p + at, OP_END);
    wr8(S_MOVE_END, OP_JUMP); wr32(S_MOVE_END + 1, p);   /* (S_MOVE_END + 5's bytes are left as they were, unreached) */
    if (logging()) colo_log("gen7: Dancer: the game's move end goes by %08x\n", p);
}
static u32 g7a_dance_move(void) { return g7d.move; }
/* S7_DANCER label: the next dancer as the defender (to be swapped in), or to label with none */
static void g7a_cmd_dancer(gptr attacker, u32 pc)
{
    g7_give_back(attacker);   /* (a dancer's or Instruct's target's own move, its own again) */
    if (!g7d.on) {   /* (a move's own end: whether it was a dance another may join) */
        u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
        if (!g7a_on() || !move || !(g6_any_flags(move) & G6O_DANCE) || !landed() || g6z_active(attacker)) { x7_branch(pc, 1); return; }
        g7d.on = 1; g7d.user = attacker; g7d.move = (u16)move; g7d.danced = 0;
    }
    gptr best = 0; int best_slot = -1; u32 best_speed = 0;
    for (int j = 0; j < SLOTS; j++) {
        gptr out = g4.b[j].out;
        if (!out || out == g7d.user || (g7d.danced >> j & 1) || !alive(out) || fightOutPokemonCheckFightOut(out) != 1) continue;
        if (g6_ability_of(out) != AB7_DANCER || fightOutPokemonIsJoutaiKie(out) || colo_gen4_vanished(out)) continue;   /* (not one out of reach) */
        Battler b; read_battler(out, &b);
        u32 speed = speed_of(out, &b);
        if (!best || speed > best_speed) { best = out; best_slot = j; best_speed = speed; }
    }
    if (!best) { memset(&g7d, 0, sizeof g7d); x7_branch(pc, 1); return; }
    g7d.danced |= (u8)(1u << best_slot);
    g7a_say(best, M7_DANCER);
    fightFloorSetStatus(0, 0, 0x42, 0, best);   /* (the defender, swapped in as the attacker next) */
    g7_lend(best);
    x7_branch(pc, 0);
}

/* ---- confusion (the game's roll, patches/series/672 and series-xd/672): whether the random number spares a confused
 * Pokemon: its low bit, as the game and generations 4 to 6 have it; under generation 7's rules (M_CONFUSION) 67 in 100
 * (Showdown's randomChance(33, 100) to hurt itself) ---- */
int colo_gen7_confusion_spares(unsigned int roll)
{
    if (colo_gen4_rules() && colo_mechanic(M_CONFUSION)) return (roll & 0xFFFF) % 100 >= 33;
    return (roll & 1) != 0;
}
