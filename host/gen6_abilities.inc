/* ---- generations 5 and 6's abilities, for both games ----
 * Included by host/gen4.c (after host/gen6_moves.inc). The game's numbers: 125 to 192, one past Showdown's (124 is the
 * port's Tangled Feet). Pokemon Showdown's code (data/abilities.ts, its generation 6 mod) is the reference for each. The
 * names and descriptions are X and Y's (host/gen6_abilities.h, keys 0x700 + the ability and 0x800 + it).
 * Parental Bond and Aerilate (Mega Evolutions') and the Primal abilities have no Pokemon here: they do nothing.
 * Generation 7's the Alola forms have (AB7_: Slush Rush, Galvanize, Surge Surfer, Tangling Hair, Power of Alchemy) are
 * Showdown's generation 7 ones, numbered the same way (203 to 224). */

/* generation 7's (host/gen7_abilities.inc) */
static int g7a_on(void);
static int g7a_priority(gptr out, u32 move, int gen6_bonus);
static gptr g7a_blocks(gptr attacker, gptr defender, u32 move, int pp_used);
static int g7a_stops_drop(gptr target, int own);
static int g7a_after_damage(gptr attacker, gptr defender, int took, u32 type, int physical);
static void g7a_appear(gptr* order, int n);
static void g7a_fainted(gptr gone);
static void g7a_turn_end(gptr out);
static gptr s6a_say[M6A_LAST - M6A_FIRST], s6a_sap[2], s6_terrain_protects[2][2], s6a_telepathy[2];
static gptr s6a_imposter, s6a_illusion_off;
static gptr g6a_say_script(u32 key) { build_scripts(); return key >= M6A_FIRST && key < M6A_LAST ? s6a_say[key - M6A_FIRST] : 0; }
static void g6_build_ability_scripts(void)
{
    for (u32 k = M6A_FIRST; k < M6A_LAST; k++) {
        gptr start = ws_begin();
        int raised = k >= M6A_UP1 && k < M6A_DOWN1 + 7;
        build_ability_say(MSG(k), raised);
        s6a_say[k - M6A_FIRST] = ws_end(start);
    }
    for (int k = 0; k < 2; k++) { gptr start = ws_begin(); build_motor_drive(k, MSG(M6A_SAP_ATK)); s6a_sap[k] = ws_end(start); }
    for (int t = 0; t < 2; t++)   /* a terrain's protection, said as a move its target can't be affected by */
        for (int k = 0; k < 2; k++) {
            gptr start = ws_begin();
            if (!k) ws_consume_pp();
            ws_announce_move();
            ws_wait_frames(0x20);
            ws_print_message(MSG(t ? M6_MISTY_PROTECTS : M6_ELECTRIC_PROTECTS));
            ws_wait_message(0x40);
            ws_set_status_halfword(7, 0, 0, 0x3B, 0, A_SHORT_82);   /* (as build_move_immune's) */
            ws_jump(S_MOVE_END);
            s6_terrain_protects[t][k] = ws_end(start);
        }
    for (int k = 0; k < 2; k++) {   /* Telepathy: its partner's move doesn't reach it (as build_move_immune's, its own words) */
        gptr start = ws_begin();
        if (!k) ws_consume_pp();
        ws_announce_move();
        ws_wait_frames(0x20);
        ws_print_message(MSG(M6A_TELEPATHY));
        ws_wait_message(0x40);
        ws_set_status_halfword(7, 0, 0, 0x3B, 0, A_SHORT_82);
        ws_jump(S_MOVE_END);
        s6a_telepathy[k] = ws_end(start);
    }
    {   /* Imposter's transformation, then its model made again in the foe's look (Castform's change, the game's wsCmdE6
         * and animation 0, through fightOutPokemonCreateSequence, of floor status 0x4B: g6a_imposter): the command
         * copies the foe but, unlike the move, has no animation of Transform's to make the model */
        gptr start = ws_begin();
        ws_transform_into_target();
        ws_animate_form_change();
        ws_play_animation(25, 0, 0);
        ws_wait_animation(0);
        ws_compat_wait_state();
        ws_say(M6_IMPOSTER);
        ws_wait_animation(6);
        ws_end_sequence();
        s6a_imposter = ws_end(start);
    }
    {   /* Illusion seen through: its model made again (Castform's change, the game's wsCmdE6 and animation 0, through
         * fightOutPokemonCreateSequence: colo_gen6_illusion_look), then said */
        gptr start = ws_begin();
        ws_animate_form_change();
        ws_play_animation(25, 0, 0);
        ws_wait_animation(0);
        ws_compat_wait_state();
        ws_print_message(MSG(M6A_ILLUSION_OFF));
        ws_wait_message(0x40);
        ws_wait_animation(6);
        ws_return_ability();
        s6a_illusion_off = ws_end(start);
    }
}
/* a Pokemon's ability's message ({1e} it, {1c} its ability) */
static void g6a_say(gptr out, u32 key)
{
    Battler b; read_battler(out, &b);
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    msgctrlSetValue(0x1C, GSmsgGetGSchar(pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(b.ability))));
    run(key >= M7_FIRST && key < M7_LAST ? g7_say(key) : g6a_say_script(key));   /* (generation 7's: host/gen7_abilities.inc) */
}
static u32 g6_ability_of(gptr out) { return out ? fightOutPokemonGetTokuseiDataId(out) & 0xFFFF : 0; }
static int g6_has(gptr out, u32 ability) { return out && alive(out) && g6_ability_of(out) == ability; }

/* ---- Illusion (Showdown's gen6 illusion): a Pokemon with it comes out looking like the last Pokemon in its party
 * that can still fight, other than itself: that one's name, species, gender, shininess and Poke Ball, in its model,
 * its HP box and the battle's messages (its own level, HP and status). A move's damage to it (not to its substitute)
 * shows what it is, as losing the ability does, until it comes out again. The game makes the model it comes out in
 * before its slot has it (colo_gen6_illusion_disguise); the slot keeps the one it looks like from the first time the
 * game asks after that (G6Volatile, cleared as another comes out in its place), chosen the same way. ---- */
extern gptr fightFloorGetFightOutPokemonPtrToFightTrainerPtr(gptr floor, gptr out);
extern gptr fightTrainerGetStatus(gptr trainer, u32 slot, u32 field, u32 index);
extern u32 fightPokemonCheckFightOut(gptr pokemon);
extern gptr fightPokemonGetPokemonPtr(gptr fight_pokemon);
extern u32 pokemonGetTokuseiDataId(gptr pokemon);   /* (a Pokemon's own ability, its hidden one included: host/species.c) */
/* the trainer's Pokemon (FightPokemon) one coming out with Illusion looks like: the last that can still fight, not
 * itself (0: none) */
static gptr g6_disguise_for(gptr trainer, gptr own)
{
    if (!trainer || !own || !colo_gen4_rules() || (pokemonGetTokuseiDataId(own) & 0xFFFF) != AB6_ILLUSION || !(pokemonGetStatus(own, 0, 0x83, 0) & 0xFFFF))
        return 0;
    for (int m = 5; m >= 0; m--) {
        gptr fp = fightTrainerGetStatus(trainer, 0, 0x45, m);
        gptr p = fp && (fightPokemonCheckFightOut(fp) & 0xFF) ? fightPokemonGetPokemonPtr(fp) : 0;
        if (p && p != own) return fp;
    }
    return 0;
}
/* the game makes the model of one coming out (its FightPokemon), and loads its face for the HP box: the disguise's
 * (FightPokemon) for one with Illusion, else 0 (patches/series/295, series-xd/510) */
gptr colo_gen6_illusion_disguise(gptr trainer, gptr fight_pokemon)
{
    return fight_pokemon ? g6_disguise_for(trainer, fightPokemonGetPokemonPtr(fight_pokemon)) : 0;
}
/* the disguise as it was when its Pokemon came out: a copy of its FightPokemon in the slot's own buffer, whose Pokemon
 * (the FightPokemon's +4, as g6_mon_of has it, the party Pokemon and entry before it) is the one it looks like. The
 * FightPokemon itself won't do: the one that comes out in its place is swapped into it (fightPokemonBiosSwap), so in a
 * double battle the last party slot can come to hold the partner that fainted, and the HP box and the names followed it,
 * not the model */
#if COLO_XD
enum { ILLUSION_COPY = 0x100 };   /* (motoPokemon, the Pokemon, its condition, entryId and flags: past them, the AI's) */
#else
enum { ILLUSION_COPY = 0x154 };   /* (all of it, as fightPokemonBiosSwap swaps) */
#endif
static gptr g6_illusion_copy(const G6Volatile* v, gptr fight_pokemon)
{
    extern gptr colo_low_alloc(u32 size);
    static gptr copies;
    int i = (int)(v - g6.b);
    if (!fight_pokemon || i < 0 || i >= SLOTS) return 0;
    if (!copies) copies = colo_low_alloc(SLOTS * ILLUSION_COPY);
    gptr to = copies + (u32)i * ILLUSION_COPY;
    for (u32 k = 0; k < ILLUSION_COPY; k++) wr8(to + k, rd8(fight_pokemon + k));
    return fightPokemonGetPokemonPtr(to);   /* (its +4) */
}
static gptr g6_illusion(gptr out)
{
    gptr own = out && colo_gen4_rules() ? fightOutPokemonGetPokemonPtr(out) : 0;
    /* (only a Pokemon of its own with Illusion takes a slot's record: the game asks this of every one it names) */
    if (!own || (pokemonGetTokuseiDataId(own) & 0xFFFF) != AB6_ILLUSION) return 0;
    G6Volatile* v = g6vol(out);
    if (!v) return 0;
    if (v->illusion_of != own && alive(out)) {   /* (it has just come out) */
        v->illusion_of = own;
        gptr fp = fightOutPokemonIsUseHensinBuff(out) != 1 ? g6_disguise_for(fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, out), own) : 0;
        v->illusion = fp ? g6_illusion_copy(v, fp) : 0;
        if (v->illusion && logging())
            colo_log("gen6: Illusion: %08x (species %u) looks like species %u\n", out, pokemonGetStatus(own, 0, 0x6E, 0) & 0xFFFF,
                     pokemonGetStatus(v->illusion, 0, 0x6E, 0) & 0xFFFF);
    }
    return v->illusion;
}
/* the game asks what a Pokemon looks like: its model (fightOutPokemonCreateSequence) and its HP box
 * (fightOutPokemonToMenuPokemonStatus) take a copy of it, onto which the disguise's species, personality (gender,
 * shininess, form), original trainer's ID, Poke Ball and name are put; 1 when it's disguised */
int colo_gen6_illusion_look(gptr out, gptr copy)
{
    extern void colo_pokemon_copy_variant(gptr dst, gptr src);
    gptr d = g6_illusion(out);
    if (!d) return 0;
    static const u16 fields[] = { 0x6E, 0x6F, 0x75, 0x73, 0x77 };   /* species, personality, trainer ID, ball, name */
    for (u32 i = 0; copy && i < sizeof fields / sizeof fields[0]; i++)
        pokemonSetStatus(copy, 0, fields[i], 0, pokemonGetStatus(d, 0, fields[i], 0));
    colo_pokemon_copy_variant(copy, d);
    return 1;
}
/* the one it looks like (the HP box's gender mark: menuSubGetPokemonSexForFightDisp), 0 when it isn't disguised */
gptr colo_gen6_illusion_pokemon(gptr out) { return g6_illusion(out); }
/* its name in the battle's messages (fightOutPokemonGetNicknamePtr): the disguise's, 0 for its own */
gptr colo_pokemon_display_name(gptr pokemon, gptr fallback);
gptr colo_gen6_illusion_name(gptr out)
{
    gptr d = g6_illusion(out);
    return d ? colo_pokemon_display_name(d, pokemonGetStatus(d, 0, 0x77, 0)) : 0;
}
/* seen through: its own name from now on, and its model made again and said at the next chance (g6_illusion_shown) */
static void g6_illusion_seen(gptr out)
{
    G6Volatile* v = g6_illusion(out) ? g6vol(out) : 0;
    if (!v) return;
    v->illusion = 0;
    v->illusion_seen = 1;
    if (logging()) colo_log("gen6: Illusion: %08x seen through\n", out);
}
/* its model made again and said (Showdown's onEnd): not for one that has fainted, whose model is gone */
static int g6_illusion_shown(gptr out)
{
    G6Volatile* v = 0;
    for (int i = 0; out && i < SLOTS; i++) if (g6.b[i].out == out) v = &g6.b[i];
    if (!v || !v->illusion_seen) return 0;
    v->illusion_seen = 0;
    if (fightOutPokemonCheckFightOut(out) != 1 || !alive(out)) return 0;
    build_scripts();
    gptr was = fightFloorGetStatus(0, 0, 0x4B, 0);
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    run(s6a_illusion_off);
    fightFloorSetStatus(0, 0, 0x4B, 0, was);
    return 1;
}
/* a move's damage to it, as the game takes its HP (colo_gen4_hp_set): seen through at once, so the hit that makes it
 * faint says its own name (Showdown's onDamagingHit comes before the faint) */
static void g6_illusion_hit(gptr target) { if (g6_illusion(target)) g6_illusion_seen(target); }
/* a Pokemon's partner in a double battle (0: none) */
static gptr g6_partner(gptr out)
{
    for (int i = 0; i < SLOTS; i++) {
        gptr o = g4.b[i].out;
        if (o && o != out && alive(o) && fightOutPokemonCheckFightOut(o) == 1 && side_of_out(o) == side_of_out(out)) return o;
    }
    return 0;
}
static int g6_side_has(gptr out, u32 ability) { return g6_has(out, ability) || g6_has(g6_partner(out), ability); }
static int g6_field_has(u32 ability)
{
    for (int i = 0; i < SLOTS; i++) { gptr o = g4.b[i].out; if (o && fightOutPokemonCheckFightOut(o) == 1 && g6_has(o, ability)) return 1; }
    return 0;
}
static gptr g6_partner(gptr out);
static int g6_plus_minus_partner(gptr out)
{
    gptr p = g6_partner(out);
    u32 ab = p && alive(p) ? g6_ability_of(p) : 0;
    return ab == AB_PLUS || ab == AB_MINUS;
}
/* the attacker's Sheer Force took its move's added effects away (and what goes after them: Showdown's hasSheerForce) */
static u32 g6_any_flags(u32 move);
static int g6_sheer_forced(gptr attacker)
{
    return attacker && g6_ability_of(attacker) == AB6_SHEER_FORCE && (g6_any_flags(fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF) & G6O_SECONDARY);
}
/* the game's added-effect check (wsCmd15, WS_TSUIKA_CHECK: patches/series/84, series-xd/417): Sheer Force takes the
 * move's added effects, the certain ones too (Fake Out's flinch) */
int colo_gen6_sheer_force_drops(void)
{
    if (!colo_gen4_rules() || !colo_mechanic(M_ABILITIES)) return 0;
    return g6_sheer_forced(fightTargetGetPtrAsNowFightType(0x11, 0));
}
/* XD's added effect's chance (WS_TSUIKA_CHECK, after Serene Grace's doubling): the Pledges' rainbow doubles it, as
 * Colosseum's colo_gen4_chance has it */
int colo_gen6_effect_chance(int chance)
{
    if (!colo_gen4_rules()) return chance;
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    return attacker ? (int)g6_rainbow_chance(attacker, fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF, (u32)chance) : chance;
}
/* the flags of any move (the first four generations' too), in G6O_* terms: Showdown's generation 6 data */
static u32 g6_any_flags(u32 move)
{
    u32 colo = move & 0xFFFF;
#if COLO_XD
    colo = colo_rules_move(colo);
#endif
    if (colo >= 355 && colo < 358) return 0;   /* (the game's own: Shadow Rush and its neighbours have no National number) */
    u32 n = g6_national(move);
    u32 f = n && n < sizeof g6_old_flags / sizeof g6_old_flags[0] ? g6_old_flags[n] : 0;
    return g6z_no_contact(move) ? f & ~(G6O_CONTACT | G6O_SECONDARY) : f;   /* (a Z-Move: no contact, no added effects) */
}

/* ---- a stat stage changed by an ability (not the game's command): Contrary turns it about, Simple doubles it ---- */
static int g6_change_stage(gptr out, u32 stat, int by)
{
    static const u16 field[8] = { 0, 0xE6, 0xE7, 0xEA, 0xE8, 0xE9, 0xEB, 0xEC };
    u32 ability = g6_ability_of(out);
    if (ability == AB6_CONTRARY) by = -by;
    if (ability == AB_SIMPLE && colo_mechanic(M_ABILITIES)) by *= 2;
    int stage = (int)(pokemonGetStatus(out, 0, field[stat], 0) & 0xFF), to = stage + by;
    if (to < 0) to = 0;
    if (to > 12) to = 12;
    pokemonSetStatus(out, 0, field[stat], 0, (u32)to);
    return to - stage;
}
/* an ability raising (or lowering) its holder's stat, said as Download's is; a foe's ability lowering it (Gooey), said
 * as a plain fall */
static void g6a_answer_drop(gptr target);
static void g6a_change(gptr out, u32 stat, int by, int own)
{
    int done = g6_change_stage(out, stat, by);
    if (!done) return;
    build_scripts();
    /* the say's stat animation is the one the stat change byte names (wsCmd47: its stat and its direction), so it's set
     * to this change for the say, as the game's stat command sets it, and put back after: else the animation was
     * whatever change the last stat command left (none at all after a plain hit: Moxie, Beast Boost) */
    u8 was = rd8(wsa(A_STAT_CHANGE));
    wr8(wsa(A_STAT_CHANGE), (u8)((done < 0 ? 0x80 : 0) | (done >= 2 || done <= -2 ? 0x20 : 0x10) | stat));
    if (logging()) colo_log("gen6: ability: stat %u by %d (the stat change byte was %02x)\n", stat, done, was);
    g6a_say(out, (done >= 2 ? M6A_UP2 : done > 0 ? M6A_UP1 : own ? M6A_DOWN1 : M6A_FELL) + stat - 1);
    wr8(wsa(A_STAT_CHANGE), was);
    if (done < 0 && !own) g6a_answer_drop(out);   /* (a foe's Gooey: Defiant answers) */
}
static void g6a_boost(gptr out, u32 stat, int by) { g6a_change(out, stat, by, 1); }

/* ---- the damage ---- */
static int g6_moves_last(gptr out);
/* the power's modifier from abilities (Showdown's onBasePower), in 4096ths */
static u32 g6_ability_power(const Battler* a, const Battler* d, u32 move, u32 type)
{
    u32 m = 4096, f = g6_any_flags(move);
    if (a->ability == AB6_SHEER_FORCE && (f & G6O_SECONDARY)) m = chain(m, 5325);
    if (a->ability == AB6_SAND_FORCE && weather_now() == WEATHER_SANDSTORM && (type == TYPE_ROCK || type == TYPE_GROUND || type == TYPE_STEEL)) m = chain(m, 5325);
    if (a->ability == AB6_ANALYTIC && g6_moves_last(a->out)) m = chain(m, 5325);
    if (a->ability == AB6_TOUGH_CLAWS && (f & G6O_CONTACT)) m = chain(m, 5325);
    if (a->ability == AB6_STRONG_JAW && (f & G6O_BITE)) m = chain(m, 6144);
    if (a->ability == AB6_MEGA_LAUNCHER && (f & G6O_PULSE)) m = chain(m, 6144);
    if (g6.ate_boost) m = chain(m, g6.ate_boost == 2 || g7a_on() ? 4915 : 5325);   /* (generation 7's: a fifth) */   /* Pixilate, Refrigerate (generation 6's 1.3), Galvanize (generation 7's 1.2) */
    /* the auras: Dark and Fairy moves a third again while any Pokemon out has the type's aura; Aura Break turns it to
     * three quarters. A Mold Breaker's move goes past them all (Showdown's suppressingAbility before generation 8) */
    if (!breaks_mold(a->ability) && ((type == TYPE_DARK && g6_field_has(AB6_DARK_AURA)) || (type == TYPE_FAIRY && g6_field_has(AB6_FAIRY_AURA))))
        m = chain(m, g6_field_has(AB6_AURA_BREAK) ? 3072 : 5448);
    if (ignorable(a, d, AB_DRY_SKIN) && 0) {}
    return m;
}
/* the attacking stat's modifier (onModifyAtk, onModifySpA) and the defending stat's (onModifyDef, onModifySpD) */
static u32 g6_ability_attack(const Battler* a, const Battler* d, int physical)
{
    u32 m = 4096;
    (void)d;
    if (a->ability == AB6_DEFEATIST && a->hp <= a->max_hp / 2) m = chain(m, 2048);
    if (physical && a->ability == AB6_TOXIC_BOOST && (has_joutai(a->out, 3) || has_joutai(a->out, 4))) m = chain(m, 6144);
    if (!physical && a->ability == AB6_FLARE_BOOST && has_joutai(a->out, J_BURN)) m = chain(m, 6144);
    return m;
}
static u32 g6_ability_defense(const Battler* a, const Battler* d, int physical)
{
    u32 m = 4096;
    if (physical && ignorable(a, d, AB6_FUR_COAT)) m = chain(m, 8192);
    if (physical && ignorable(a, d, AB6_GRASS_PELT) && g6.terrain == G6_TERRAIN_GRASSY) m = chain(m, 6144);
    return m;
}
/* the final modifier (onSourceModifyDamage): Multiscale at full HP, the target's partner's Friend Guard */
static u32 g6_ability_final(const Battler* a, const Battler* d)
{
    u32 m = 4096;
    if (ignorable(a, d, AB6_MULTISCALE) && d->hp >= d->max_hp) m = chain(m, 2048);
    gptr p = g6_partner(d->out);
    if (p && g6_ability_of(p) == AB6_FRIEND_GUARD && !breaks_mold(a->ability)) m = chain(m, 3072);
    return m;
}
/* the screens don't weaken an Infiltrator's moves */
static int g6_infiltrates(const Battler* a) { return a->ability == AB6_INFILTRATOR; }
/* Analytic: the user moves after every other Pokemon this turn */
static int g6_moves_last(gptr out)
{
    for (int i = 0; i < SLOTS; i++) {
        gptr o = g4.b[i].out;
        if (o && o != out && alive(o) && fightOutPokemonCheckFightOut(o) == 1 && !colo_gen4_moved(o)) return 0;
    }
    return 1;
}
/* Pixilate, Refrigerate (and Aerilate): a Normal move is the ability's type, and a third stronger (g6.ate_boost);
 * Galvanize (Alolan Geodude's) Electric, a fifth stronger, as generation 7 has it */
static u32 g6_ate_type(gptr attacker, u32 type)
{
    u32 ab = g6_ability_of(attacker);
    u32 to = ab == AB6_PIXILATE ? TYPE_FAIRY : ab == AB6_REFRIGERATE ? TYPE_ICE : ab == AB6_AERILATE ? TYPE_FLYING
           : ab == AB7_GALVANIZE ? TYPE_ELECTRIC : TYPE_NONE;
    if (to == TYPE_NONE || type != TYPE_NORMAL) return type;
    g6.ate_boost = ab == AB7_GALVANIZE ? 2 : 1;
    return to;
}

/* ---- priority (Showdown's onModifyPriority): Prankster's status moves, Gale Wings' Flying moves one up ---- */
static int g6_priority_bonus(gptr out, u32 move)
{
    u32 ab = g6_ability_of(out);
    if (!move) return 0;
    int bonus = 0;
    if (ab == AB6_PRANKSTER && !(wazaGetStatus(0, move, 7, 0) & 0xFFFF)) bonus = 1;
    if (ab == AB6_GALE_WINGS && used_type(out, move) == TYPE_FLYING) bonus = 1;
    return g7a_priority(out, move, bonus);   /* (Triage; generation 7's Gale Wings: host/gen7_abilities.inc) */
}
/* ---- speed: Sand Rush doubles it in a sandstorm, Slush Rush in hail, Surge Surfer on Electric Terrain ---- */
static u32 g6_speed(const Battler* b, u32 speed)
{
    if (b->ability == AB6_SAND_RUSH && weather_now() == WEATHER_SANDSTORM) return speed * 2;
    if (b->ability == AB7_SLUSH_RUSH && weather_now() == WEATHER_HAIL) return speed * 2;
    if (b->ability == AB7_SURGE_SURFER && g6.terrain == G6_TERRAIN_ELECTRIC) return speed * 2;
    return speed;
}
/* ---- accuracy: Victory Star (its side's moves), Wonder Skin (status moves at it to 50) ---- */
static u32 g6_ability_accuracy(const Battler* a, const Battler* d, u32 move, u32 rate)
{
    if (ignorable(a, d, AB6_WONDER_SKIN) && !(wazaGetStatus(0, move, 7, 0) & 0xFFFF) && rate > 50) rate = 50;
    if (g6_side_has(a->out, AB6_VICTORY_STAR)) rate = rate * 4506 / 4096;
    return rate;
}
/* ---- the weather's hurt: Overcoat keeps off sandstorm and hail, Sand Force and Sand Rush sandstorm, Slush Rush hail ---- */
static int g6i_goggles(const Battler* b);
static int g6_weather_proof(const Battler* b, u32 weather)
{
    if (b->ability == AB6_OVERCOAT || g6i_goggles(b)) return 1;
    return (weather == WEATHER_SANDSTORM && (b->ability == AB6_SAND_FORCE || b->ability == AB6_SAND_RUSH))
        || (weather == WEATHER_HAIL && b->ability == AB7_SLUSH_RUSH);
}

/* ---- Telepathy's partner, in a move whose script walks its own targets (Earthquake's, Magnitude's, Explosion's and
 * Teeter Dance's: colo_gen4_spread_next): the move goes on to the others, as Showdown's spread moves do. A script that
 * ends at S_MOVE_END would end the whole move there, so this target takes the game's miss instead (fightCheckAccuracy's
 * branch, as its fightWazaIsHit failure takes it), whose result message is `message` in place of Levitate's
 * (colo_gen4_result_message). 0 for any other move, or when the game isn't at that accuracy check ---- */
static int g6_skip_target(gptr defender, u32 move, u32 message)
{
    u32 effect = wazaGetStatus(0, move, 9, 0) & 0xFFFF, pc = pc_get();
    if (effect != 7 && effect != 126 && effect != 147 && effect != 199) return 0;
    if (!pc || rd8(pc) != 0x01) return 0;   /* (check_accuracy: its miss branch follows) */
    fightFloorSetStatus(0, 0, 0x3B, 0, 0x40);
    pokemonSetStatus(defender, 0, 0xF3, 0, 0);
    pokemonSetStatus(defender, 0, 0xF4, 0, 9);
    wr8(wsa(A_RESULT_MESSAGE), 4);
    g6_result_said = message;
    if (logging()) colo_log("gen6: a target passed over (move %u)\n", move);
    pc_set(rd32(pc + 1));
    return 1;
}
/* ---- a move its target's ability takes, before it hits (colo_gen4_absorb): Sap Sipper (Grass: Attack up one),
 * Bulletproof (ball and bomb moves), Overcoat (powder moves), Telepathy (its partner's moves), Aroma Veil (Taunt,
 * Torment, Encore, Disable, Heal Block, Attract at its side), Sweet Veil's side can't be put to sleep (as Leaf Guard's,
 * g6_status_ability). 0, or the script the game goes on to ---- */
enum { MOVE_TAUNT_6 = 269, MOVE_TORMENT_6 = 259, MOVE_ENCORE_6 = 227, MOVE_DISABLE_6 = 50, MOVE_ATTRACT_6 = 213, MOVE_HEAL_BLOCK_6 = 377 + NEW_MOVE };
static gptr g6_absorb(gptr attacker, gptr defender, u32 move, u32 type, u32 power, int pp_used)
{
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    if (attacker == defender) return 0;
    u32 f = g6_any_flags(move);
    if (ignorable(&a, &d, AB6_SAP_SIPPER) && type == TYPE_GRASS) {
        u32 stage = pokemonGetStatus(defender, 0, 0xE6, 0) & 0xFF;
        if (stage >= 12) return pp_used ? S_ABSORB_USELESS_PP : S_ABSORB_USELESS;
        pokemonSetStatus(defender, 0, 0xE6, 0, stage + 1);
        wr8(wsa(A_STAT_CHANGE), 0x11);
        build_scripts();
        return s6a_sap[pp_used];
    }
    if (ignorable(&a, &d, AB6_TELEPATHY) && power && side_of_out(attacker) == side_of_out(defender)) {
        build_scripts();
        return g6_skip_target(defender, move, MSG(M6A_TELEPATHY)) ? G6_SKIPPED : s6a_telepathy[pp_used];
    }
    int immune = (ignorable(&a, &d, AB6_BULLETPROOF) && (f & G6O_BULLET)) ||
                 (ignorable(&a, &d, AB6_OVERCOAT) && (f & G6O_POWDER)) || (g6i_goggles(&d) && (f & G6O_POWDER));
    if (!immune && (move == MOVE_TAUNT_6 || move == MOVE_TORMENT_6 || move == MOVE_ENCORE_6 || move == MOVE_DISABLE_6 ||
                    move == MOVE_ATTRACT_6 || move == MOVE_HEAL_BLOCK_6) && !breaks_mold(a.ability) && g6_side_has(defender, AB6_AROMA_VEIL))
        immune = 1;
    if (!immune) { gptr blocked = g7a_blocks(attacker, defender, move, pp_used); if (blocked) return blocked; }   /* (Queenly Majesty, Dazzling, Prankster at a Dark type) */
    {   /* Psychic Terrain: a grounded foe isn't reached by a move of raised priority (Showdown's onTryHit) */
        extern gptr colo_gen6_psychic_protects(int pp_used);
        int priority = (s8)g6_priority(attacker, move) + g6_priority_bonus(attacker, move);
        if (!immune && g6.terrain == G6_TERRAIN_PSYCHIC && priority > 0 && g6_is_grounded(defender) && side_of_out(attacker) != side_of_out(defender))
            return colo_gen6_psychic_protects(pp_used);
    }
    if (!immune && g6.terrain && g6_is_grounded(defender) && !substitute(defender) &&
        ((g6.terrain == G6_TERRAIN_MISTY && (f & G6O_STATUSES)) || (g6.terrain == G6_TERRAIN_ELECTRIC && (f & G6O_SLEEPS)))) {
        build_scripts();   /* (a terrain keeps a grounded target from a status move's status, and says so) */
        return s6_terrain_protects[g6.terrain == G6_TERRAIN_MISTY][pp_used];
    }
    if (!immune) return 0;
    build_scripts();
    return s_move_immune[pp_used];
}

/* ---- after a hit (colo_gen4_after_damage): what the target's ability does, and the attacker's ---- */
static void g6a_poison(gptr target)
{
    Battler t; read_battler(target, &t);
    int side = side_of_out(target);
    if (!alive(target) || t.status || has_type(&t, TYPE_POISON) || has_type(&t, TYPE_STEEL) || t.ability == AB_IMMUNITY ||
        fightOutPokemonGetJoutaiMigawariHp(target) || (side >= 0 && fightSideIsJoutaiDataId(side_ptr(side), 0x4B) == 1)) return;
    /* (Showdown's: an added effect, so not past Shield Dust; nor Leaf Guard in the sun, Flower Veil on a Grass type,
     * Misty Terrain on one grounded) */
    if (t.ability == 19 /* Shield Dust */ || (t.ability == 102 /* Leaf Guard */ && weather_now() == WEATHER_SUN) ||
        (has_type(&t, TYPE_GRASS) && g6_side_has(target, AB6_FLOWER_VEIL)) || (g6.terrain == G6_TERRAIN_MISTY && g6_is_grounded(target))) return;
    start_joutai(target, 3, 0);
    g6a_say(target, M6A_POISON_TOUCH);
}
/* an item taken from `from` by `to` (Pickpocket, Magician): to holds none, from's isn't held fast (Sticky Hold) */
static void item_removed(gptr out);
static int g6a_steal(gptr to, gptr from, u32 key)
{
    u32 item = fightOutPokemonGetSoubiItemDataId(from) & 0xFFFF;
    if (!alive(to) || !item || (fightOutPokemonGetSoubiItemDataId(to) & 0xFFFF) || g6_ability_of(from) == AB_STICKY_HOLD ||
        colo_gen4_item_move_blocked(to, from, 0)) return 0;
    extern void fightOutPokemonDoItemSoubi(gptr pokemon, u32 item, u32 a, u32 b);
    item_removed(from);
    fightOutPokemonDoItemSoubi(to, item, 1, 0);
    fightFloorSetStatus(0, 0, 0x56, 0, item);
    g6a_say(to, key);
    return 1;
}
static void g6m_winds_said(void);
static int g6_after_damage(gptr attacker, gptr defender, int hit, int contact)
{
    Battler a, d; read_battler(attacker, &a); read_battler(defender, &d);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    gptr waza = pokemonGetStatus(attacker, 0, 0xD9, 0);
    int took = (pokemonGetStatus(defender, 0, 0x11C, 0) & 0xFFFF) || (pokemonGetStatus(defender, 0, 0x11E, 0) & 0xFFFF);
    int ran = 0;
    if (g6.winds_weakened) { g6.winds_weakened = 0; if (hit) { g6m_winds_said(); ran = 1; } }   /* (Delta Stream: host/gen6_mega.inc) */
    if (hit) g6z_after_hit(attacker, defender);   /* (a Z-Move through protection, said) */
    if (!hit || attacker == defender) return 0;
    u32 type = g4.hit_type;
    build_scripts();
    /* the attacker's: Moxie (a knockout: Attack up one), Magician (the target's item, if it took the hit) */
    if (!d.hp && a.hp && a.ability == AB6_MOXIE) { g6a_boost(attacker, 1, 1); ran = 1; }
    /* (not with Sheer Force's move, after a Gem, nor Fling's: Showdown's onAfterMoveSecondarySelf) */
    if (took && a.hp && a.ability == AB6_MAGICIAN && d.hp >= 0 && !g6_sheer_forced(attacker) && !g6.gem_used && g6_national(move) != 374)
        ran |= g6a_steal(attacker, defender, M6A_MAGICIAN);
    ran |= g7a_after_damage(attacker, defender, took && !substitute(defender), type, (pokemonGetStatus(defender, 0, 0x11C, 0) & 0xFFFF) != 0);   /* (host/gen7_abilities.inc) */
    if (!took || substitute(defender)) return ran;
    /* Illusion: a move's damage showed what it is (g6_illusion_hit): its model made again and said */
    ran |= g6_illusion_shown(defender);
    /* the target's, as it took the hit: Justified (Dark), Rattled (Bug, Ghost, Dark), Weak Armor (physical) */
    if (d.hp) {
        if (d.ability == AB6_JUSTIFIED && type == TYPE_DARK) { g6a_boost(defender, 1, 1); ran = 1; }
        if (d.ability == AB6_RATTLED && (type == TYPE_BUG || type == TYPE_GHOST || type == TYPE_DARK)) { g6a_boost(defender, 3, 1); ran = 1; }
        if (d.ability == AB6_WEAK_ARMOR && (pokemonGetStatus(defender, 0, 0x11C, 0) & 0xFFFF)) { g6a_boost(defender, 2, -1); g6a_boost(defender, 3, g7a_on() ? 2 : 1); ran = 1; }
    }
    /* Cursed Body: three times in ten, the move disabled (not through a substitute; not Struggle; the holder fainting
     * too, Showdown's onDamagingHit; not past the attacker's side's Aroma Veil) */
    if (d.ability == AB6_CURSED_BODY && a.hp && !has_joutai(attacker, 0x29) && move != 165 && !g6_side_has(attacker, AB6_AROMA_VEIL) && GSrand() % 10 < 3) {
        start_joutai(attacker, 0x29, 4);
        g6a_say(attacker, M6A_CURSED_BODY);
        ran = 1;
    }
    if (!contact || !a.hp || fightOutPokemonCheckFightOut(attacker) != 1) return ran;
    /* the contact ones: Iron Barbs (an eighth, as Rough Skin), Gooey (Speed down one), Mummy (the attacker's ability
     * becomes Mummy), Poison Touch (the attacker's: three in ten, poison), Pickpocket (the attacker's item) */
    if (d.ability == AB6_IRON_BARBS && a.ability != AB_MAGIC_GUARD) {
        wazaSetStatus(waza, 0, 0x2D, 0, (u32)-divided(-(s32)a.max_hp, 8));
        run(S_ROUGH_SKIN);
        ran = 1;
    }
    /* Rocky Helmet (generation 5 on: each contact hit, the holder's fainting too; Showdown's onDamagingHit) */
    if (colo_mechanic(M_ITEMS) && g6_holds(&d, G6_HOLD_ROCKY_HELMET) && a.ability != AB_MAGIC_GUARD) {
        fightFloorSetStatus(0, 0, 0x56, 0, held_item(defender));
        run_hp_script(attacker, s_item_recoil[d.hp != 0], -divided(-(s32)a.max_hp, 6));
        read_battler(attacker, &a);
        ran = 1;
        if (!a.hp) return ran;
    }
    /* Gooey and Tangling Hair: the attacker's Speed down one (not past its Clear Body or White Smoke, nor its side's Mist) */
    if ((d.ability == AB6_GOOEY || d.ability == AB7_TANGLING_HAIR) && a.ability != 29 && a.ability != 73 && !(side_of_out(attacker) >= 0 && fightSideIsJoutaiDataId(side_ptr(side_of_out(attacker)), 0x4C) == 1)) {
        g6a_change(attacker, 3, -1, 0); ran = 1;
    }
    if (d.ability == AB6_MUMMY && a.ability != AB6_MUMMY && a.ability != AB_MULTITYPE && a.ability != AB6_STANCE_CHANGE) {
        pokemonSetStatus(attacker, 0, 0x100, 0, AB6_MUMMY);
        g6a_say(attacker, M6A_MUMMY);
        ran = 1;
    }
    if (a.ability == AB6_POISON_TOUCH && d.hp && GSrand() % 10 < 3) { g6a_poison(defender); ran = 1; }
    if (d.ability == AB6_PICKPOCKET && d.hp && !g6_sheer_forced(attacker)) ran |= g6a_steal(defender, attacker, M6A_PICKPOCKET);
    return ran;
}

/* ---- a stat change by the game's command (patches/series/79-gen6-abilities.patch) ---- */
static struct { gptr out; u32 stat; } g6a_answer[SLOTS];
static int g6a_answers;
static gptr g6a_stat_pending_target, g6a_stat_anim_target;
static u32 g6a_stat_pending_stat, g6a_stat_anim_stat;
static int g6a_stat_anim_delta, g6a_stat_anim_valid;
static int g6a_stat_cap_delta, g6a_stat_cap_valid;
static void g6a_stat_clear(void)
{
    g6a_stat_pending_target = 0; g6a_stat_pending_stat = 0;
    g6a_stat_anim_target = 0; g6a_stat_anim_stat = 0; g6a_stat_anim_delta = 0; g6a_stat_anim_valid = 0;
    g6a_stat_cap_delta = 0; g6a_stat_cap_valid = 0;
}
static void g6a_battle_start(void) { g6a_answers = 0; g6a_stat_clear(); }
static void g6a_move_ends(void);
static void g6a_answer_drop(gptr target);
int colo_gen6_stat_delta(u32 target, int delta, u32 stat, u32 flags)
{
    g6a_stat_clear();
    if (!colo_gen4_rules() || !delta) return delta;
    g6a_stat_pending_target = target;
    g6a_stat_pending_stat = stat;
    u32 ab = g6_ability_of(target);
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    int certain = (flags & 0x80) != 0, own = (flags & 0x40) != 0 || target == attacker;
    Battler a; read_battler(attacker, &a);
    if (delta < 0 && !certain && g7a_stops_drop(target, own)) return 100;   /* (Full Metal Body: host/gen7_abilities.inc) */
    /* Big Pecks: no fall in Defense a foe makes; Flower Veil: none for its side's Grass types */
    if (delta < 0 && !certain && !own && !breaks_mold(a.ability)) {
        if (ab == AB6_BIG_PECKS && stat == 2) return 100;
        Battler t; read_battler(target, &t);
        if (has_type(&t, TYPE_GRASS) && g6_side_has(target, AB6_FLOWER_VEIL)) return 100;
    }
    /* (a foe's Mold Breaker gets past both: Showdown's breakable) */
    int broken = !own && breaks_mold(a.ability);
    if (ab == AB6_CONTRARY && !broken) delta = -delta;
    if (ab == AB_SIMPLE && colo_mechanic(M_ABILITIES) && !broken) delta *= 2;
    return delta;
}
static gptr g6a_source;   /* (who lowers a stat when it isn't the attacker: Intimidate's user, King's Shield's) */
static void g6_stat_source(gptr out) { g6a_source = out; if (!out) g6a_move_ends(); }
void colo_gen6_stat_changed(u32 target, int delta, u32 flags, u32 result)
{
    if (!colo_gen4_rules() || !delta) return;
    if (g6a_stat_pending_target == target && g6a_stat_pending_stat >= 1 && g6a_stat_pending_stat <= 7) {
        if (result == 2) { g6a_stat_cap_delta = delta; g6a_stat_cap_valid = 1; }
        else { g6a_stat_anim_target = target; g6a_stat_anim_stat = g6a_stat_pending_stat; g6a_stat_anim_delta = delta; g6a_stat_anim_valid = 1; }
    }
    g6a_stat_pending_target = 0;
    if (delta >= 0 || result == 2) return;
    gptr source = g6a_source ? g6a_source : fightTargetGetPtrAsNowFightType(0x11, 0);
    if ((flags & 0x40 && !g6a_source) || target == source || side_of_out(target) == side_of_out(source)) return;
    g6a_answer_drop(target);
}
/* the stat change animation's sequence id (patches/series/910, series-xd 910): after Contrary turns a drop into a
 * rise (or a rise into a drop), or a +/-3 change (Cotton Guard, Tail Glow) that the game's 4-case table doesn't name,
 * play the animation matching the actual stat and direction rather than the move's original one */
u32 colo_gen6_stat_anim(u32 target, u32 id)
{
    if (!g6a_stat_anim_valid || target != g6a_stat_anim_target) return id;
    u32 stat = g6a_stat_anim_stat;
    int up = g6a_stat_anim_delta > 0;
    g6a_stat_anim_valid = 0;
    switch (stat) {
    case 1: case 4: return up ? 0x26 : 0x27;
    case 2: case 5: case 7: return up ? 0x28 : 0x29;
    case 3: return up ? 0x2A : 0x2B;
    case 6: return up ? 0x2C : 0x3C;
    default: return id;
    }
}
/* the stat cap message ("won't go higher!" / "won't go lower!", patches/series/910, series-xd 910): Contrary turns a
 * lower at +6 into "won't go higher!" and a raise at -6 into "won't go lower!", and a script stat message clears any
 * unplayed animation (e.g. AncientPower) */
u32 colo_gen6_stat_message(u32 msg)
{
#if COLO_XD
    enum { UP_CAP = 0x4E56, DOWN_CAP = 0x4E57, UP0 = 0x4F13, UP1 = 0x4F14, DOWN0 = 0x4F16, DOWN1 = 0x4F17 };
#else
    enum { UP_CAP = 0x7568, DOWN_CAP = 0x7569, UP0 = 0x762A, UP1 = 0x762B, DOWN0 = 0x762D, DOWN1 = 0x762E };
#endif
    if (msg == UP0 || msg == UP1 || msg == DOWN0 || msg == DOWN1) g6a_stat_anim_valid = 0;
    if (msg == UP_CAP || msg == DOWN_CAP) {
        g6a_stat_anim_valid = 0;
        if (g6a_stat_cap_valid) {
            int up = g6a_stat_cap_delta > 0;
            g6a_stat_cap_valid = 0;
            return up ? UP_CAP : DOWN_CAP;
        }
    }
    return msg;
}
/* a stat of the Pokemon lowered by a foe: its Defiant (Attack) or Competitive (Sp. Atk) answers, two up, once the
 * move is over */
static void g6a_answer_drop(gptr target)
{
    u32 ab = g6_ability_of(target);
    if ((ab == AB6_DEFIANT || ab == AB6_COMPETITIVE) && g6a_answers < SLOTS) {
        g6a_answer[g6a_answers].out = target; g6a_answer[g6a_answers++].stat = ab == AB6_DEFIANT ? 1 : 4;
    }
}
/* the move is over: Defiant's and Competitive's answers (two up), each once */
static void g6a_move_ends(void)
{
    g6a_stat_clear();
    int n = g6a_answers;
    g6a_answers = 0;
    for (int i = 0; i < n; i++) if (alive(g6a_answer[i].out)) g6a_boost(g6a_answer[i].out, g6a_answer[i].stat, 2);
}

/* ---- a Pokemon comes out: what's said (Teravolt, Turboblaze, Unnerve, the auras, Aura Break) ---- */
enum { ANN6_SAID = 0x800, ANN6_EXTREME = 0x1000 };
static void g6i_appear(gptr* order, int n);
/* Imposter: as it comes out, it transforms into the foe facing it (as Transform does: the game's command, with it the
 * attacker and the foe the defender for it), unless that one is behind a substitute or transformed already */
static gptr s6a_imposter;
static void g6a_imposter(gptr out)
{
    gptr e[2];
    int n = enemies_of(out, e);
    if (!n) return;
    /* the one facing it: in a double battle the foe on the other side of the field from it (Showdown's
     * foe.active[length - 1 - position]) */
    int mine = 0, pos = 0, side = side_of_out(out);
    for (u32 t = 0; t < 2 && side >= 0; t++) {
        gptr trainer = side_ptr(side) ? fightSideGetValidFightTrainerPtr(side_ptr(side), t) : 0;
        for (u32 k = 0; trainer && k < 2 && mine < 2; k++) {
            gptr o = fightTrainerGetValidFightOutPokemonPtr(trainer, k);
            if (o) { if (o == out) pos = mine; mine++; }
        }
    }
    gptr foe = n == 2 && pos <= 1 ? e[1 - pos] : e[0];
    if (!alive(foe)) return;
    if (fightOutPokemonGetJoutaiMigawariHp(foe) || fightOutPokemonIsUseHensinBuff(foe) == 1 || g6_illusion(foe)) return;   /* (nor one in disguise: Showdown's transformInto) */
    extern u8 pokemonIsDarkPokemon(gptr pokemon);
    if (pokemonIsDarkPokemon(fightOutPokemonGetPokemonPtr(foe)) == 1) return;   /* (nor a Shadow Pokemon, as Transform fails on one) */
    build_scripts();
    gptr was_a = fightFloorGetStatus(0, 0, 0x36, 0), was_d = fightFloorGetStatus(0, 0, 0x42, 0);
    gptr was_s = fightFloorGetStatus(0, 0, 0x4B, 0);
    fightFloorSetStatus(0, 0, 0x36, 0, out);
    fightFloorSetStatus(0, 0, 0x42, 0, foe);
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    run(s6a_imposter);
    fightFloorSetStatus(0, 0, 0x36, 0, was_a);
    fightFloorSetStatus(0, 0, 0x42, 0, was_d);
    fightFloorSetStatus(0, 0, 0x4B, 0, was_s);
}
static void g6_origin_appears(gptr out);
static void g6m_abilities_appear(gptr* order, int n);
static void g6_appear(gptr* order, int n)
{
    for (int i = 0; i < n; i++) g6_origin_appears(order[i]);
    g6m_abilities_appear(order, n);   /* (Desolate Land, Primordial Sea, Delta Stream: host/gen6_mega.inc) */
    g6i_appear(order, n);
    static const struct { u32 ability, message; } said[] = {
        { AB6_TERAVOLT, M6A_TERAVOLT }, { AB6_TURBOBLAZE, M6A_TURBOBLAZE }, { AB6_UNNERVE, M6A_UNNERVE },
        { AB6_DARK_AURA, M6A_DARK_AURA }, { AB6_FAIRY_AURA, M6A_FAIRY_AURA }, { AB6_AURA_BREAK, M6A_AURA_BREAK } };
    for (int i = 0; i < n; i++) {
        Volatile* v = vol(order[i]);
        u32 ab = g6_ability_of(order[i]);
        if (!v || (v->announced & ANN6_SAID) || !alive(order[i])) continue;
        if (ab == AB6_IMPOSTER) { v->announced |= ANN6_SAID; g6a_imposter(order[i]); continue; }
        for (u32 k = 0; k < sizeof said / sizeof said[0]; k++)
            if (said[k].ability == ab) { v->announced |= ANN6_SAID; g6a_say(order[i], said[k].message); }
    }
    g7a_appear(order, n);   /* (the Surges, Schooling, Shields Down: host/gen7_abilities.inc) */
}
/* Unnerve: a Pokemon whose foe has it eats no Berry */
static int g6_unnerved(gptr out)
{
    for (int i = 0; i < SLOTS; i++) {
        gptr o = g4.b[i].out;
        if (o && side_of_out(o) != side_of_out(out) && fightOutPokemonCheckFightOut(o) == 1 && g6_has(o, AB6_UNNERVE)) return 1;
    }
    return 0;
}
/* the game's own held-item check (patches/series/83, series-xd/416): a Berry its holder would eat, which a foe's Unnerve
 * keeps it from (Showdown's onFoeTryEatItem: any Berry; not one eaten for another's move, Pluck's or Fling's) */
int colo_gen6_unnerved_item(gptr out, u32 item)
{
    if (!colo_gen4_rules() || !colo_mechanic(M_ABILITIES) || !out || g4.feeding) return 0;
    item &= 0xFFFF;
    return item && g6_is_berry(item) && g6_unnerved(out);
}

/* ---- a Pokemon goes back (the game's switch-out ability, wsCmdE2): Regenerator gives a third of its HP back ---- */
static void g6m_switching_out(gptr out);
void colo_gen6_switch_out(u32 out)
{
    if (colo_gen4_rules() && out) g6m_switching_out(out);   /* (an extreme weather its ability held ends: host/gen6_mega.inc) */
    if (!colo_gen4_rules() || !out || g6_ability_of(out) != AB6_REGENERATOR) return;
    gptr p = fightOutPokemonGetPokemonPtr(out);
    u32 hp = pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF, max = pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF;
    if (!hp || hp >= max) return;
    u32 to = hp + max / 3;
    pokemonSetStatus(p, 0, 0x83, 0, to > max ? max : to);
    if (fightOutPokemonIsUseHensinBuff(out) == 1) fightOutPokemonSetHensinPokemonStatusId(out, 0x83, 0, 0);
}

/* ---- Power of Alchemy (Alolan Grimer's and Muk's; Showdown's generation 7 powerofalchemy, onAllyFaint): as its partner
 * faints, it takes on that one's ability, unless Showdown marks it noreceiver (of those here: Trace, Wonder Guard,
 * Forecast, Flower Gift, Multitype, Illusion, Imposter, Zen Mode, Stance Change, Power of Alchemy). Looked for after
 * every move and at each Pokemon's end of the turn, once for each faint. */
static int g6a_alchemy_takes(u32 ab)
{
    return ab && ab != AB_TRACE && ab != AB_WONDER_GUARD && ab != AB_FORECAST && ab != AB_FLOWER_GIFT && ab != AB_MULTITYPE
        && ab != AB6_ILLUSION && ab != AB6_IMPOSTER && ab != AB6_ZEN_MODE && ab != AB6_STANCE_CHANGE && ab != AB7_POWER_OF_ALCHEMY
        && ab != AB7_RECEIVER && ab != AB7_SCHOOLING && ab != AB7_DISGUISE && ab != AB7_SHIELDS_DOWN && ab != AB7_RKS_SYSTEM
        && ab != AB7_BATTLE_BOND && ab != AB7_POWER_CONSTRUCT && ab != AB7_COMATOSE;
}
static void g6a_alchemy(void)
{
    if (!colo_gen4_rules()) return;
    for (int i = 0; i < SLOTS; i++) {
        gptr gone = g4.b[i].out;
        if (!gone || alive(gone)) { g6.alchemy_seen[i] = 0; continue; }
        if (g6.alchemy_seen[i]) continue;
        g6.alchemy_seen[i] = 1;
        g7a_fainted(gone);   /* (Soul-Heart: host/gen7_abilities.inc) */
        u32 ab = g6_ability_of(gone);
        if (!g6a_alchemy_takes(ab)) continue;
        for (int j = 0; j < SLOTS; j++) {
            gptr out = g4.b[j].out;
            if (!out || out == gone || side_of_out(out) != side_of_out(gone) || !alive(out) || fightOutPokemonCheckFightOut(out) != 1) continue;
            if (g6_ability_of(out) != AB7_POWER_OF_ALCHEMY && g6_ability_of(out) != AB7_RECEIVER) continue;   /* (and Receiver, the same) */
            build_scripts();
            pokemonSetStatus(out, 0, 0x100, 0, ab);   /* (as Mummy's) */
            g6a_say(out, M6A_ALCHEMY);
            break;
        }
    }
}

/* ---- each Pokemon's end of the turn: Moody, Harvest, Healer, Zen Mode ---- */
static void g6_zen_mode(gptr out);
/* which of them: all (0), else in generation 5's order (colo_turn_end_by_effect) Healer in TP_RESIDUAL (1) and the rest
 * in TP_LATE (2), Zen Mode last of all (colo_gen4_turn_end_battler) */
static int g6a_turn_end_only;
static void g6a_turn_end_residual(gptr out) { g6a_turn_end_only = 1; g6a_turn_end(out); g6a_turn_end_only = 0; }
static void g6a_turn_end_late(gptr out) { g6a_turn_end_only = 2; g6a_turn_end(out); g6a_turn_end_only = 0; }
static void g6a_turn_end(gptr out)
{
    g6a_alchemy();   /* (a partner fainted to the turn's end: poison, the weather...) */
    Battler b; read_battler(out, &b);
    if (!b.hp) return;
    build_scripts();
    int residual = g6a_turn_end_only != 2, late = g6a_turn_end_only != 1;
    if (!g6a_turn_end_only) g6_zen_mode(out);
    if (late) g7a_turn_end(out);   /* (Schooling, Shields Down, Power Construct: host/gen7_abilities.inc) */
    G6Volatile* v = g6vol(out);
    /* Harvest: a Berry used up comes back, half the time (in the sun, always) */
    G6Mon* mon = g6mon(out);
    if (late && b.ability == AB6_HARVEST && (weather_now() == WEATHER_SUN || (GSrand() & 1)) && mon && mon->last_berry &&
        !(fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF)) {
        extern void fightOutPokemonDoItemSoubi(gptr pokemon, u32 item, u32 a, u32 b);
        u32 berry = mon->last_berry;
        mon->last_berry = 0;
        fightOutPokemonDoItemSoubi(out, berry, 1, 1);
        fightFloorSetStatus(0, 0, 0x56, 0, berry);
        g6a_say(out, M6A_HARVEST);
    }
    /* Pickup (generation 5 and 6's, M_ABILITIES): if holding nothing, picks up an item consumed by another active
     * Pokemon this turn (Showdown's onResidual) */
    if (late && b.ability == 53 /* AB_PICKUP */ && colo_mechanic(M_ABILITIES) && !(fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF)) {
        gptr srcs[SLOTS]; int ns = 0;
        for (int i = 0; i < SLOTS; i++) {
            gptr o = g4.b[i].out;
            if (!o || o == out || !alive(o) || fightOutPokemonCheckFightOut(o) != 1) continue;
            G6Volatile* vo = g6vol(o);
            if (vo && vo->consumed_this_turn && vo->consumed_item) srcs[ns++] = o;
        }
        if (ns) {
            G6Volatile* vo = g6vol(srcs[GSrand() % ns]);
            u32 item = vo->consumed_item;
            vo->consumed_item = 0; vo->consumed_this_turn = 0;
            extern void fightOutPokemonDoItemSoubi(gptr pokemon, u32 item, u32 a, u32 b);
            fightOutPokemonDoItemSoubi(out, item, 1, 0);
            if (fightOutPokemonIsUseHensinBuff(out) == 1) fightOutPokemonSetHensinPokemonStatusId(out, 0x82, 0, item);
            fightFloorSetStatus(0, 0, 0x56, 0, item);
            g6a_say(out, M6A_PICKUP);
        }
    }
    /* Healer: three in ten, its partner's status cured */
    gptr p = g6_partner(out);
    if (residual && b.ability == AB6_HEALER && p && !fightOutPokemonIsJoutaiNormal(p) && GSrand() % 10 < 3) {
        static const u8 statuses[] = { 8, 3, 4, 6, 7, 5 };
        for (u32 i = 0; i < sizeof statuses; i++) if (has_joutai(p, statuses[i])) end_joutai(p, statuses[i]);
        g6a_say(out, M6A_HEALER);
    }
    /* Moody: one stat (of the seven) up two, another down one */
    if (late && b.ability == AB6_MOODY) {
        static const u16 field[8] = { 0, 0xE6, 0xE7, 0xEA, 0xE8, 0xE9, 0xEB, 0xEC };
        u32 up[7], down[7], nu = 0, nd = 0;
        for (u32 s = 1; s <= 7; s++) {
            u32 st = pokemonGetStatus(out, 0, field[s], 0) & 0xFF;
            if (st < 12) up[nu++] = s;
        }
        u32 raised = nu ? up[GSrand() % nu] : 0;
        for (u32 s = 1; s <= 7; s++) {
            u32 st = pokemonGetStatus(out, 0, field[s], 0) & 0xFF;
            if (st > 0 && s != raised) down[nd++] = s;
        }
        u32 lowered = nd ? down[GSrand() % nd] : 0;
        if (raised) g6a_boost(out, raised, 2);
        if (lowered) g6a_boost(out, lowered, -1);
    }
}
/* a Berry eaten by its holder: Cheek Pouch's third of the HP more (Showdown's onEatItem) */
static void g6a_ate(gptr out, u32 item)
{
    (void)item;
    Battler b; read_battler(out, &b);
    if (b.ability == AB6_CHEEK_POUCH && b.hp && b.hp < b.max_hp) {
        build_scripts();
        run_hp_script(out, s_item_heals, -divided((s32)b.max_hp, 3));
    }
}

/* ---- at a move's start: Protean (the user's type becomes the move's), Magic Bounce (a reflectable status move at it
 * comes back, as Magic Coat sends it: the game's condition for it, for the move) ---- */
enum { J_MAGIC_COAT_6 = 0x37 };   /* (the game's Magic Coat: wsCmdDF) */
static gptr g6a_coated[SLOTS];
static int g6a_ncoated;
static void g6a_move_over(void)
{
    for (int i = 0; i < g6a_ncoated; i++) if (g6a_coated[i]) end_joutai(g6a_coated[i], J_MAGIC_COAT_6);
    g6a_ncoated = 0;
}
static void g6_stance_change(gptr attacker, u32 move);
static void g6_zen_mode(gptr out);
static void g6a_move_starts(gptr attacker, u32 move)
{
    g6a_move_over();
    g6.ate_boost = 0;
    if (!attacker || !move) return;
    Battler a; read_battler(attacker, &a);
    g6_stance_change(attacker, move);
    if (a.ability == AB6_PROTEAN && move != 165) {
        u32 type = used_type(attacker, move);
        if (type != TYPE_NONE && (a.types[0] != type || a.types[1] != type)) {
            fightOutPokemonSetZokuseiDataId(attacker, 0, (u16)type);
            fightOutPokemonSetZokuseiDataId(attacker, 1, (u16)type);
            G6Volatile* v = g6vol(attacker);
            if (v) v->third_type = 0;
            build_scripts();
            g6a_say(attacker, M6A_PROTEAN);
        }
    }
    if (!(g6_any_flags(move) & G6O_REFLECTABLE) || breaks_mold(a.ability)) return;
    for (int i = 0; i < SLOTS; i++) {
        gptr o = g4.b[i].out;
        if (!o || o == attacker || !alive(o) || g6_ability_of(o) != AB6_MAGIC_BOUNCE || has_joutai(o, J_MAGIC_COAT_6)) continue;
        start_joutai(o, J_MAGIC_COAT_6, 0);
        if (g6a_ncoated < SLOTS) g6a_coated[g6a_ncoated++] = o;
    }
}

/* ---- the battle forms: Aegislash (Stance Change: Blade Forme to attack, Shield Forme for King's Shield), Darmanitan
 * (Zen Mode: at half HP or less at a turn's end), Meloetta (Relic Song: Pirouette Forme and back). A form has its own
 * base stats and types; its stats are worked out as the game's (its level, IVs, EVs and nature), its HP its own. The
 * models stay the base form's. ---- */
enum { SP_DARMANITAN = 555 + NEW_SPECIES, SP_MELOETTA = 648 + NEW_SPECIES, SP_AEGISLASH = 681 + NEW_SPECIES };
typedef struct { u16 species; u8 stats[6]; u8 types[2]; u8 base_types[2]; } G6Form;   /* stats: HP Atk Def SpA SpD Spe */
static const G6Form g6_forms[] = {
    { SP_DARMANITAN, { 105, 30, 105, 140, 105, 55 }, { TYPE_FIRE, TYPE_PSYCHIC }, { TYPE_FIRE, TYPE_FIRE } },          /* Zen Mode */
    { SP_MELOETTA, { 100, 128, 90, 77, 77, 128 }, { TYPE_NORMAL, TYPE_FIGHTING }, { TYPE_NORMAL, TYPE_PSYCHIC } },     /* Pirouette */
    { SP_AEGISLASH, { 60, 150, 50, 150, 50, 60 }, { TYPE_STEEL, TYPE_GHOST }, { TYPE_STEEL, TYPE_GHOST } },            /* Blade */
    /* Giratina holding a Griseous Orb is its Origin Forme (as it is out of battle in the 3DS and DS games), with
     * Levitate (colo_gen4_ability) */
    { SP_GIRATINA, { 150, 120, 100, 120, 100, 90 }, { TYPE_GHOST, TYPE_DRAGON }, { TYPE_GHOST, TYPE_DRAGON } },
    /* generation 7's (host/gen7_abilities.inc): Wishiwashi's School Form, Minior's Meteor Form (its row is its Core),
     * Mimikyu's Busted Form (its stats), Zygarde's Complete Forme (from 50% and 10%), Ash-Greninja */
    { 746 + 70 + NEW_SPECIES - 26, { 45, 140, 130, 140, 135, 30 }, { TYPE_WATER, TYPE_WATER }, { TYPE_WATER, TYPE_WATER } },
    { 774 + 70 + NEW_SPECIES - 26, { 60, 60, 100, 60, 100, 60 }, { TYPE_ROCK, TYPE_FLYING }, { TYPE_ROCK, TYPE_FLYING } },
    { 778 + 70 + NEW_SPECIES - 26, { 55, 90, 80, 50, 105, 96 }, { TYPE_GHOST, TYPE_FAIRY }, { TYPE_GHOST, TYPE_FAIRY } },
    { 718 + NEW_SPECIES, { 216, 100, 121, 91, 95, 85 }, { TYPE_DRAGON, TYPE_GROUND }, { TYPE_DRAGON, TYPE_GROUND } },
    { 886 + NEW_SPECIES - 26, { 216, 100, 121, 91, 95, 85 }, { TYPE_DRAGON, TYPE_GROUND }, { TYPE_DRAGON, TYPE_GROUND } },
    { 887 + NEW_SPECIES - 26, { 72, 145, 67, 153, 71, 132 }, { TYPE_WATER, TYPE_DARK }, { TYPE_WATER, TYPE_DARK } },
};
/* the game's Castform check (fightGetForecastForm, XD's fightSeqTokuseiTenkiyaAct: colo_gen4_cherrim_form), after each
 * move and turn's end, for a battle form's model: 0 for any other Pokemon, else 0x100, and the change when its model
 * should be made again (2 into its form, 1 back: Castform's change script, "transformed!"), where it has its form's
 * model (the launcher's model-form1.pkx: colo_pack_form_model) */
extern u32 colo_pack_form_model(u32 species, u32 form);
static void g6m_refresh_hud(gptr out);
static int g7a_form_species(u32 species);
static int g6_model_form(u32 species) { return species == SP_DARMANITAN || species == SP_MELOETTA || species == SP_AEGISLASH || g7a_form_species(species); }
static u32 g6_form_model_change(gptr out)
{
    /* Illusion: an ability lost (Gastro Acid, Worry Seed, Simple Beam, Entrainment) shows what it is, after the move */
    {
        Battler b;
        if (g6_illusion(out)) { read_battler(out, &b); if (b.ability != AB6_ILLUSION) g6_illusion_seen(out); }
        g6_illusion_shown(out);   /* (and one a hit showed that the move's after-damage didn't: a move with none) */
    }
    u32 species = out ? figthOutPokemonGetPokemonDataId(out) & 0xFFFF : 0;
    if (!g6_model_form(species) || !colo_pack_form_model(species, 1)) return 0;
    G6Volatile* v = g6vol(out);
    if (!v || !alive(out) || v->form == v->form_shown) return 0x100;
    v->form_shown = v->form;
    g6m_refresh_hud(out);
    return 0x100 | (v->form ? 2u : 1u);
}
/* the model fightOutPokemonCreateSequence makes for it: its form's, while it's in it */
static u32 g6m_model(gptr out, u32 species, u32 model);
static u32 g6_form_model(gptr out, u32 species, u32 model)
{
    { u32 mega = out ? g6m_model(out, species, model) : model; if (mega != model) return mega; }   /* (host/gen6_mega.inc) */
    species &= 0xFFFF;
    if (!out || !g6_model_form(species)) return model;
    G6Volatile* v = g6vol(out);
    u32 form = v && v->form_shown ? colo_pack_form_model(species, 1) : 0;
    return form ? form : model;
}
/* Giratina in its Origin Forme by its Griseous Orb: on as it comes out holding one (the orb can't be taken from it) */
static int g6_origin(gptr out)
{
    /* (by its orb itself, so it has Levitate from the moment it comes out, before its announcement) */
    return out && colo_mechanic(M_ITEMS) && (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) == SP_GIRATINA &&
           (fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF) == ITEM_GRISEOUS_ORB;
}
static void g6_origin_appears(gptr out)
{
    G6Volatile* v = g6vol(out);
    if (v && colo_mechanic(M_ITEMS) && (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) == SP_GIRATINA &&
        (fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF) == ITEM_GRISEOUS_ORB) v->form = 1;
}
static const G6Form* g6_form_of(gptr out)
{
    u32 species = figthOutPokemonGetPokemonDataId(out) & 0xFFFF;
    for (u32 i = 0; i < sizeof g6_forms / sizeof g6_forms[0]; i++) if (g6_forms[i].species == species) return &g6_forms[i];
    return 0;
}
/* a stat from a base, as the game works it out: (2B + IV + EV/4) * level / 100 + 5, then the nature's tenth either way */
static u32 g6_stat_from(gptr pokemon, u32 level, u32 base, u32 k)
{
    u32 iv = pokemonGetStatus(pokemon, 0, 0x93 + k, 0) & 0xFF, ev = pokemonGetStatus(pokemon, 0, 0x8D + k, 0) & 0xFF;
    u32 nature = pokemonGetStatus(pokemon, 0, 0xBF, 0) & 0xFF;   /* (a mint's, or its personality's: host/mints.c) */
    static const u8 by_nature[6] = { 0xFF, 0, 1, 3, 4, 2 };   /* HP Atk Def SpA SpD Spe as the natures order them: Atk Def Spe SpA SpD */
    u32 stat = (2 * base + iv + ev / 4) * level / 100 + 5, up = nature / 5, down = nature % 5;
    if (k && up != down) {
        if (by_nature[k] == up) stat = stat * 110 / 100;
        if (by_nature[k] == down) stat = stat * 90 / 100;
    }
    return stat;
}
static void g6_form_stats(gptr out, Battler* b)
{
    const G6Form* f = g6_form_of(out);
    if (!f) return;
    b->atk = g6_stat_from(b->pokemon, b->level, f->stats[1], 1);
    b->def = g6_stat_from(b->pokemon, b->level, f->stats[2], 2);
    b->spa = g6_stat_from(b->pokemon, b->level, f->stats[3], 3);
    b->spd = g6_stat_from(b->pokemon, b->level, f->stats[4], 4);
}
/* its Speed in the form, for the turn's order (speed_of), from the game's */
static u32 g6m_speed(gptr out, u32 speed);
static u32 g6_form_speed(gptr out, u32 speed)
{
    speed = g6m_speed(out, speed);   /* (a Mega Evolution's: host/gen6_mega.inc) */
    G6Volatile* v = g6vol(out);
    const G6Form* f = v && v->form ? g6_form_of(out) : 0;
    if (!f) return speed;
    gptr p = fightOutPokemonGetPokemonPtr(out);
    return g6_stat_from(p, figthOutPokemonGetLevel(out), f->stats[5], 5);
}
static void g6_set_form(gptr out, int form, u32 message)
{
    G6Volatile* v = g6vol(out);
    const G6Form* f = g6_form_of(out);
    if (!v || !f || v->form == form) return;
    v->form = (u8)form;
    const u8* t = form ? f->types : f->base_types;
    fightOutPokemonSetZokuseiDataId(out, 0, t[0]);
    fightOutPokemonSetZokuseiDataId(out, 1, t[1]);
    build_scripts();
    if (message) g6a_say(out, message);   /* (0: none: Minior's Meteor Form as it comes out) */
}
/* Stance Change, at a move's start */
static void g6_stance_change(gptr attacker, u32 move)
{
    if (g6_ability_of(attacker) != AB6_STANCE_CHANGE || (figthOutPokemonGetPokemonDataId(attacker) & 0xFFFF) != SP_AEGISLASH) return;
    if (g6_national(move) == N_KINGS_SHIELD) g6_set_form(attacker, 0, M6A_SHIELD);
    else if (wazaGetStatus(0, move, 7, 0) & 0xFFFF) g6_set_form(attacker, 1, M6A_BLADE);
}
/* Zen Mode, at the turn's end */
static void g6_zen_mode(gptr out)
{
    Battler b; read_battler(out, &b);
    if (b.ability != AB6_ZEN_MODE || (b.species & 0xFFFF) != SP_DARMANITAN || !b.hp) return;
    G6Volatile* v = g6vol(out);
    if (b.hp <= b.max_hp / 2 && v && !v->form) g6_set_form(out, 1, M6A_ZEN);
    else if (b.hp > b.max_hp / 2 && v && v->form) g6_set_form(out, 0, M6A_ZEN_END);
}
/* Relic Song: Meloetta changes after the hit (not with Sheer Force) */
static void cmd6_relic_song(u32 pc)
{
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
    G6Volatile* v = g6vol(attacker);
    if (v && landed() && alive(attacker) && g6_ability_of(attacker) != AB6_SHEER_FORCE &&
        (figthOutPokemonGetPokemonDataId(attacker) & 0xFFFF) == SP_MELOETTA)
        g6_set_form(attacker, !v->form, M6A_TRANSFORMED);
    next(pc, 2);
}

/* an HP Berry the game's own code has its holder eat (colo_gen4_berry_hp): Harvest's to bring back, and Cheek Pouch's
 * third more with it */
static s32 g6_berry_hp(gptr out, s32 amount)
{
    G6Mon* mon = g6mon(out);
    Battler b; read_battler(out, &b);
    if (b.ability == AB6_CHEEK_POUCH) { amount += divided((s32)b.max_hp, 3); if (mon) mon->pouch_done = 1; }
    return amount;
}

/* Symbiosis and Pickup: called when a Pokemon consumes its held item (fightOutPokemonDoItemSoubi with update == 1,
 * mode == 0). Records the consumed item for Pickup (unless Air Balloon popped, g6.no_pickup), and if the consumer's
 * partner has Symbiosis and holds a transferable item, passes it over immediately. */
static int g6_item_fixed(gptr from, u32 item);
static int g6_can_pass_item(gptr from, u32 item)
{
    u32 n = g6_item_number(item);
    /* not a Mail (0x79..0x84), nor one its holder can't lose */
    if (n >= 0x79 && n <= 0x84) return 0;
    return !g6_item_fixed(from, item);
}
/* an item its holder can't lose to anything (Showdown's onTakeItem false): a Drive on Genesect, a Plate on Arceus, a
 * Griseous Orb on Giratina */
static u32 g6m_national_of(u32 species);
static int g6_item_fixed(gptr from, u32 item)
{
    u32 n = g6_item_number(item);
    if (!from || !item) return 0;
    /* a Mega Stone on the Pokemon it's for, the Red Orb on Groudon, the Blue Orb on Kyogre (their onTakeItem) */
    if (n >= G6_FIRST_MEGA_ITEM && n < G6_FIRST_MEGA_ITEM + G6_MEGA_ITEMS && g6_mega_items[n - G6_FIRST_MEGA_ITEM].national == g6m_national_of(figthOutPokemonGetPokemonDataId(from)))
        return 1;
    if ((item & 0xFFFF) == ITEM_GRISEOUS_ORB && (figthOutPokemonGetPokemonDataId(from) & 0xFFFF) == SP_GIRATINA) return 1;
    u32 sp = figthOutPokemonGetPokemonDataId(from) & 0xFFFF;
    if (sp == SP_GENESECT && n >= ITEM_DOUSE_DRIVE && n <= ITEM_CHILL_DRIVE) return 1;
    if (raw_ability(from) == AB_MULTITYPE_6) {
        const G4Item* it = g4_item(item);
        if (it && it->hold >= G4_ARCEUS_FIGHTING && it->hold <= G4_ARCEUS_DARK) return 1;
        if (it && it->hold == G6_HOLD_PIXIE_PLATE) return 1;
    }
    return 0;
}
void colo_gen6_item_consumed(u32 out, u32 item)
{
    static int in_symbiosis;
    if (!colo_gen4_rules() || !out || !item) return;
    G6Volatile* v = g6vol(out);
    if (v && !g6.no_pickup) { v->consumed_item = (u16)item; v->consumed_this_turn = 1; }
    /* a Berry used up: Harvest's to bring back (Showdown's lastItem: a flung one or Natural Gift's too, not one eaten
     * from another's, Pluck's); eaten by its holder, Belch can be used and Cheek Pouch heals (an HP Berry's with its
     * own heal: g6_berry_hp) */
    G6Mon* mon = g6mon((gptr)out);
    if (mon && g6_is_berry(item)) {
        if (!g4.feeding) mon->last_berry = (u16)item;
        if (!g6.not_eating) {
            mon->ate_berry = 1;
            if (!mon->pouch_done) g6a_ate((gptr)out, item);
        }
        mon->pouch_done = 0;
    }
    if (in_symbiosis || !alive(out) || (fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF)) return;
    gptr partner = g6_partner(out);
    if (!partner || !alive(partner) || g6_ability_of(partner) != AB6_SYMBIOSIS) return;
    u32 pitem = fightOutPokemonGetSoubiItemDataId(partner) & 0xFFFF;
    if (!pitem || !g6_can_pass_item(partner, pitem)) return;
    in_symbiosis = 1;
    extern void fightOutPokemonDoItemSoubi(gptr pokemon, u32 item, u32 a, u32 b);
    fightOutPokemonDoItemSoubi(partner, 0, 0, 0);
    if (fightOutPokemonIsUseHensinBuff(partner) == 1) fightOutPokemonSetHensinPokemonStatusId(partner, 0x82, 0, 0);
    fightOutPokemonDoItemSoubi(out, pitem, 1, 0);
    if (fightOutPokemonIsUseHensinBuff(out) == 1) fightOutPokemonSetHensinPokemonStatusId(out, 0x82, 0, pitem);
    build_scripts();
    gptr was42 = fightFloorGetStatus(0, 0, 0x42, 0);
    fightFloorSetStatus(0, 0, 0x56, 0, pitem);
    fightFloorSetStatus(0, 0, 0x42, 0, out);
    g6a_say(partner, M6A_SYMBIOSIS);
    fightFloorSetStatus(0, 0, 0x42, 0, was42);
    in_symbiosis = 0;
}
