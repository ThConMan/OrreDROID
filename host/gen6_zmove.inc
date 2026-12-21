/* ---- Z-Moves (M_ZMOVES: generation 7's, a mechanic a player turns on), for both games ----
 * Included by host/gen4.c (after host/gen6_mega.inc). Pokemon Showdown is the reference: sim/battle-actions.ts (getZMove,
 * canZMove, getActiveZMove, runZPower, runMove's -zpower), data/conditions.ts (zpower), data/moves.ts (Protect's
 * zBrokeProtect, modifyDamage's quarter), its generation 7 data for each move's Z-Move power and Z-Power effect
 * (host/gen6_zmoves.h, tools/gen6/make_zmoves.js).
 *
 * - A Pokemon holding a Z-Crystal can turn one move into a Z-Move once a battle (its trainer's once, as Showdown's
 *   side.zMoveUsed): a move of the crystal's type, or Pikachu's Volt Tackle (Pikanium Z), Eevee's Last Resort
 *   (Eevium Z), Snorlax's Giga Impact (Snorlium Z) and Mew's Psychic (Mewnium Z). Its player switches it on in the move
 *   window (R, as Mega Evolution's switch: host/quickmoves.c, host/movecategory.c); the game's trainers use their
 *   first move that can be one.
 * - "X surrounded itself with its Z-Power!" as the move starts. A damaging move becomes its type's Z-Move: its name
 *   (BREAKNECK BLITZ...), its Z-Move power, its own category and type, sure to hit, no contact and no added effects,
 *   none of the move's own effects; through a target's protection (Protect, King's Shield, Wide Guard...) for a
 *   quarter of the damage ("couldn't fully protect itself and got hurt!"). A status move is itself, after its
 *   Z-Power: stat raises, full HP, its lowered stats back, a better critical-hit ratio, the center of attention, the
 *   next Pokemon in its place healed, or Curse's (a Ghost's HP, else Attack).
 * - The own Z-Moves: Catastropika (210, Electric, physical), Pulverizing Pancake (210, Normal, physical), Genesis
 *   Supernova (185, Psychic, special, then Psychic Terrain), Extreme Evoboost (each stat +2).
 * The move's animation is its own. */

static int g6z_on(void) { return colo_gen4_rules() && colo_mechanic(M_ZMOVES); }
static void g7z_move_ends(gptr attacker, u32 zmove);   /* (host/gen7_moves.inc) */
/* the crystal a Pokemon holds (its index + 1 in g6_zcrystals), whatever suppresses its item (Showdown's getItem) */
static u32 g6z_crystal(gptr out)
{
    u32 item = out ? g6_item_number(fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF) : 0;
    return item >= G6_FIRST_Z_ITEM && item < G6_FIRST_Z_ITEM + G6_Z_ITEMS ? item - G6_FIRST_Z_ITEM + 1 : 0;
}
static int g6z_used(gptr trainer)
{
    for (u32 i = 0; i < g6.nz_trainers; i++) if (g6.z_trainer[i] == trainer) return 1;
    return 0;
}
static int g6z_status_move(u32 move) { return !(wazaGetStatus(0, move, 7, 0) & 0xFFFF); }
/* the Z-Move `move` would become with what out holds: 0 none, else 1 its type's (or Z-status), 2 its own */
static int g6z_of(gptr out, u32 move)
{
    u32 c = g6z_crystal(out);
    if (!c || !move) return 0;
    const G6ZCrystal* z = &g6_zcrystals[c - 1];
    u32 national = g6_national(move);
    if (z->type == 0xFF) {
        /* its Pokemon (any of up to 4, by National number; a form's own row where it must be that form: Alolan Raichu,
         * Necrozma's Dusk Mane and Dawn Wings), and Ultranecrozium Z's Light That Burns the Sky only once it is Ultra */
        u32 own = g6m_national(out), row = G6M_ROW(figthOutPokemonGetPokemonDataId(out) & 0xFFFF), user = 0;
        for (int k = 0; k < 4 && z->users[k]; k++) if (z->users[k] == own && (!z->rows[k] || z->rows[k] == row)) user = 1;
        if (z->zmove == 723 /* Light That Burns the Sky */) user = own == 800 && g6m_form(out);
        return user && z->move == national ? 2 : 0;
    }
    if ((wazaGetStatus(0, move, 3, 0) & 0xFF) != z->type) return 0;   /* (the row's type, as Showdown's dex type: Hidden Power's Normal) */
    if (g6z_status_move(move)) return 1;
    return national < sizeof g6_zpower && g6_zpower[national] ? 1 : 0;
}
/* whether a Pokemon can use a Z-Move this turn (the move window's switch): a crystal with a move it can make one of */
static int g6z_can(gptr out)
{
    if (!g6z_on() || !out || !alive(out) || !g6z_crystal(out)) return 0;
    gptr trainer = g6m_trainer(out);
    if (!trainer || g6z_used(trainer)) return 0;
    gptr pokemon = fightOutPokemonGetPokemonPtr(out);
    for (u32 slot = 0; slot < 4; slot++) {
        u32 move = pokemonGetStatus(pokemon, 0, 0x7F, slot) & 0xFFFF;
        if (move && (pokemonGetStatus(pokemon, 0, 0x80, slot) & 0xFF) && g6z_of(out, move)) return 1;
    }
    return 0;
}

/* ---- the move being had as a Z-Move ---- */
static struct {
    gptr user;
    u16 move, power, protect_was;
    u32 name_was;
    u8 kind, type, status_pending, broke, lent, script_ready, power_pending, said, in_announce;
} gz;
static gptr s6z_say[M6Z_LAST - M6Z_FIRST], s6z_hit, s6z_boost[8][4], s6z_heal, s6z_evoboost, s6z_psychic_protects[2], s6z_announce;
gptr colo_gen6_psychic_protects(int pp_used) { build_scripts(); return s6z_psychic_protects[pp_used ? 1 : 0]; }
static void g6z_build_scripts(void)
{
    for (u32 k = M6Z_FIRST; k < M6Z_LAST; k++) { gptr start = ws_begin(); build_say(MSG(k)); s6z_say[k - M6Z_FIRST] = ws_end(start); }
    {   /* the Z-Move: the game's plain hit (whether its user can move, then sure to hit: g6z_active), no added effect */
        gptr start = ws_begin();
        ws_hit(0);
        s6z_hit = ws_end(start);
    }
    { gptr start = ws_begin(); ws_announce_move(); ws_end_sequence(); s6z_announce = ws_end(start); }
    for (u32 stat = 1; stat <= 7; stat++)   /* a Z-Power stat raise, 1 to 3 stages, as the game's own raises say it */
        for (int by = 1; by <= 3; by++) {
            gptr start = ws_begin();
            ws_g6_stat(1, stat, by, L(1), L(2));
            ws_end_sequence();
            s6z_boost[stat][by] = ws_end(start);
        }
    { gptr start = ws_begin(); build_end_heal(MSG(M6Z_HEALED)); s6z_heal = ws_end(start); }
    for (int k = 0; k < 2; k++) {   /* Psychic Terrain's protection, said as Electric Terrain's (host/gen6_abilities.inc) */
        gptr start = ws_begin();
        if (!k) ws_consume_pp();
        ws_announce_move();
        ws_wait_frames(0x20);
        ws_print_message(MSG(M6Z_PSYCHIC_PROTECTS));
        ws_wait_message(0x40);
        ws_set_status_halfword(7, 0, 0, 0x3B, 0, A_SHORT_82);
        ws_jump(S_MOVE_END);
        s6z_psychic_protects[k] = ws_end(start);
    }
    {   /* Extreme Evoboost: announced, then each stat sharply up */
        gptr start = ws_begin();
        ws_check_attack_allowed();
        ws_announce_move();
        ws_consume_pp();
        ws_wait_frames(0x20);
        static const u8 stats[5] = { 1, 2, 4, 5, 3 };   /* Attack, Defense, Sp. Atk, Sp. Def, Speed */
        for (int i = 0; i < 5; i++) ws_g6_stat(1, stats[i], 2, L(10 + 2 * i), L(11 + 2 * i));
        ws_set_byte(A_WKC, 0);
        ws_finish_move_effects(0, 0);
        ws_end_move();
        s6z_evoboost = ws_end(start);
    }
}
static void g6z_say(gptr out, u32 key)
{
    build_scripts();
    gptr was = fightFloorGetStatus(0, 0, 0x4B, 0);
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    if (key >= M6Z_FIRST && key < M6Z_LAST) run(s6z_say[key - M6Z_FIRST]);
    fightFloorSetStatus(0, 0, 0x4B, 0, was);
}
/* the move row's name, Protect's flag (0xE): the Z-Move's for the move, back as it ends */
static void g6z_lend(gptr out, u32 move, u32 name)
{
    gz.lent = 1;
    gz.name_was = wazaGetStatus(0, move, 1, 0);
    gz.protect_was = (u16)(wazaGetStatus(0, move, 0xE, 0) & 0xFF);
    if (name) {   /* (and the battle text's move name, which fightSeqRunWaza set before the move started) */
        wazaSetStatus(0, move, 1, 0, name);
        msgctrlSetValue(0x28, GSmsgGetGSchar(name));
    }
    wazaSetStatus(0, move, 0xE, 0, 0);
    (void)out;
}
static void g6z_give_back(void)
{
    if (!gz.lent) return;

    wazaSetStatus(0, gz.move, 1, 0, gz.name_was);
    wazaSetStatus(0, gz.move, 0xE, 0, gz.protect_was);
    gz.lent = 0;
}

/* A move starts (g6_move_starts, before its script): a Pokemon whose Z-Move is chosen has it now, when the move it uses
 * can be one (Showdown: a move it's made to use, as Encore's, can't) */
static void g6z_move_starts(gptr attacker, u32 move)
{
    g6z_give_back();
    memset(&gz, 0, sizeof gz);
    G6Volatile* v = g6vol(attacker);
    if (!g6z_on() || !v || !v->z_wanted) return;
    v->z_wanted = 0;
    int kind = g6z_of(attacker, move);
    gptr trainer = g6m_trainer(attacker);
    if (!kind || !trainer || g6z_used(trainer)) return;
    u32 c = g6z_crystal(attacker);
    const G6ZCrystal* z = &g6_zcrystals[c - 1];
    gz.user = attacker; gz.move = (u16)move; gz.kind = (u8)kind; gz.power_pending = 1;
    u32 national = g6_national(move);
    if (kind == 2) {   /* its own: Catastropika, Pulverizing Pancake, Genesis Supernova, Extreme Evoboost */
        gz.power = z->power; gz.type = z->ztype;
        g6z_lend(attacker, move, MSG(M6Z_NAME + c - 1));
    } else if (g6z_status_move(move)) {
        gz.status_pending = 1;   /* (its Z-Power once it's said: colo_gen4_announced) */
        g6z_lend(attacker, move, 0);
        if (logging()) colo_log("gen6: Z-Move: %08x uses status move %u as a Z-Move\n", attacker, move);
        return;
    } else {
        gz.power = national < sizeof g6_zpower ? g6_zpower[national] : 100;
        gz.type = (u8)(wazaGetStatus(0, move, 3, 0) & 0xFF);
        g6z_lend(attacker, move, MSG(M6Z_NAME + c - 1));
    }
    gz.script_ready = 1;   /* (the move's script is the Z-Move's: colo_effect_script, next) */
    if (logging()) colo_log("gen6: Z-Move: %08x uses move %u as a Z-Move (power %u, type %u)\n", attacker, move, gz.power, gz.type);
}
/* nothing has stopped its user from moving (colo_gen4_move_proceeds: Showdown's BeforeMove passed): its Z-Power, its
 * trainer's Z-Move had now ("surrounded itself with its Z-Power!", and a damaging one's "unleashes its full-force
 * Z-Move!") */
static void g6z_move_proceeds(gptr attacker)
{
    if (!gz.power_pending || gz.user != attacker) return;
    gz.power_pending = 0;
    gptr trainer = g6m_trainer(attacker);
    if (trainer && g6.nz_trainers < 4 && !g6z_used(trainer)) g6.z_trainer[g6.nz_trainers++] = trainer;
    g6z_say(attacker, M6Z_POWER);
    if (!gz.status_pending && !(gz.kind == 2 && g6_zcrystals[g6z_crystal(attacker) - 1].category == 2)) g6z_say(attacker, M6Z_UNLEASH);
}

/* the script a Z-Move has instead of its move's (g6_cant_use): a damaging one's the plain hit, Extreme Evoboost its own */
static gptr g6z_script(gptr out, u32 move)
{
    if (!gz.user || gz.user != out || gz.move != move || gz.status_pending) return 0;
    build_scripts();
    if (gz.kind == 2 && g6_zcrystals[g6z_crystal(out) - 1].category == 2) return s6z_evoboost;
    return s6z_hit;
}
/* its power (colo_gen4_cmd05: past the move's own working out) and type */
static u32 g6z_power(gptr attacker, u32 power) { return gz.user && gz.user == attacker && gz.power ? gz.power : power; }
static int g6z_active(gptr attacker) { return gz.user && gz.user == attacker && !gz.status_pending && gz.power; }
/* the quarter through protection, at modifyDamage's end; Guardian of Alola's own damage, three quarters of the target's
 * HP, before it */
/* Guardian of Alola being used by `attacker` (its power none: not g6z_active's) */
static int g6z_guardian(gptr attacker)
{
    return gz.user && gz.user == attacker && !gz.status_pending && gz.kind == 2 && g6z_crystal(attacker)
           && g6_zcrystals[g6z_crystal(attacker) - 1].zmove == 698;
}
static u32 g6z_damage(gptr attacker, gptr defender, u32 damage)
{
    int guardian = defender && g6z_guardian(attacker);
    if (guardian) {
        gptr p = fightOutPokemonGetPokemonPtr(defender);
        u32 hp = p ? pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF : 0;
        damage = hp * 3 / 4 ? hp * 3 / 4 : 1;
    }
    if ((!g6z_active(attacker) && !guardian) || !defender || !has_joutai(defender, J_PROTECT)) return damage;
    gz.broke = 1;
    return modify(damage, 1024);
}
/* after the hit: said */
static void g6z_after_hit(gptr attacker, gptr defender)
{
    if (!gz.broke || gz.user != attacker) return;
    gz.broke = 0;
    build_scripts();
    gptr was = fightFloorGetStatus(0, 0, 0x4B, 0);
    fightFloorSetStatus(0, 0, 0x4B, 0, defender);
    run(s6z_say[M6Z_BROKEN - M6Z_FIRST]);
    fightFloorSetStatus(0, 0, 0x4B, 0, was);
}
/* Genesis Supernova's Psychic Terrain, once it has hit */
static void g6z_move_ends(gptr attacker)
{
    u32 zmove = gz.user == attacker && gz.kind == 2 && g6z_crystal(attacker) ? g6_zcrystals[g6z_crystal(attacker) - 1].zmove : 0;
    if (zmove == 703 /* Genesis Supernova */ && landed() && g6.terrain != G6_TERRAIN_PSYCHIC) {
        g6.terrain = G6_TERRAIN_PSYCHIC; g6.terrain_turns = 5;
        build_scripts();
        run(s6z_say[M6Z_PSYCHIC_TERRAIN - M6Z_FIRST]);
    }
    g7z_move_ends(attacker, zmove);   /* (generation 7's own Z-Moves' effects: host/gen7_moves.inc) */
    g6z_give_back();
    gz.user = 0;
}
/* a status Z-Move, once it's said (colo_gen4_announced): its Z-Power (runZPower) */
static int g6z_announcing(void) { return gz.in_announce; }
static void g6z_announced(gptr attacker, u32 move)
{
    if (!gz.status_pending || gz.user != attacker || gz.in_announce || gz.power_pending) return;
    gz.status_pending = 0;
    /* "X used Y!" first (the game's own announcement, here), then its Z-Power, and the move's own announcement left
     * out (its flag 0x400, the attack string printed: Showdown's order, |move| before the [zeffect]) */
    build_scripts();
    gz.in_announce = 1;
    run(s6z_announce);
    gz.in_announce = 0;
    wr32(A_FLAGS, rd32(A_FLAGS) | 0x400);
    const G6ZStatus* s = 0;
    u32 national = g6_national(move);
    for (u32 i = 0; i < sizeof g6_zstatus / sizeof g6_zstatus[0]; i++) if (g6_zstatus[i].move == national) s = &g6_zstatus[i];
    if (!s) return;
    build_scripts();
    gptr was36 = fightFloorGetStatus(0, 0, 0x36, 0), was4b = fightFloorGetStatus(0, 0, 0x4B, 0);
    fightFloorSetStatus(0, 0, 0x4B, 0, attacker);
    Battler b; read_battler(attacker, &b);
    int effect = s->effect;
    if (effect == Z_CURSE) effect = has_type(&b, TYPE_GHOST) ? Z_HEAL : 0;
    if (s->effect == Z_CURSE && !has_type(&b, TYPE_GHOST)) run(s6z_boost[1][1]);   /* (Attack up, a non-Ghost's) */
    for (u32 stat = 1; stat <= 7; stat++) {
        int by = s->boosts[stat - 1];
        if (by > 0) run(s6z_boost[stat][by > 3 ? 3 : by]);
    }
    switch (effect) {
    case Z_HEAL:
        if (b.hp && b.hp < b.max_hp) run_hp_script(attacker, s6z_heal, -(s32)(b.max_hp - b.hp));
        break;
    case Z_CLEAR_NEGATIVE: {
        int lowered = 0;
        for (u32 field = 0xE6; field <= 0xEC; field++) if ((pokemonGetStatus(attacker, 0, field, 0) & 0xFF) < 6) { pokemonSetStatus(attacker, 0, field, 0, 6); lowered = 1; }
        if (lowered) run(s6z_say[M6Z_CLEARED - M6Z_FIRST]);
        break;
    }
    case Z_CRIT2:
        if (!has_joutai(attacker, J_FOCUS_ENERGY)) start_joutai(attacker, J_FOCUS_ENERGY, 0);
        run(s6z_say[M6Z_CRIT - M6Z_FIRST]);
        break;
    case Z_REDIRECT: {
        G6Volatile* v = g6vol(attacker);
        if (v) v->z_follow = 1;
        run(s6z_say[M6Z_FOLLOW - M6Z_FIRST]);
        break;
    }
    case Z_HEAL_REPLACEMENT: {   /* (the slot's, as Healing Wish's: colo_gen4's switch-in, v->z_heal) */
        Volatile* v = vol(attacker);
        if (v) v->z_heal = 1;
        break;
    }
    }
    fightFloorSetStatus(0, 0, 0x36, 0, was36);
    fightFloorSetStatus(0, 0, 0x4B, 0, was4b);
    if (logging()) colo_log("gen6: Z-Move: %08x's Z-Power for status move %u (effect %u)\n", attacker, national, s->effect);
}
/* Z-Destiny Bond's and Z-Grudge's center of attention: the foe's moves at the user's side go to it (colo_gen4_redirect,
 * as Follow Me's) this turn */
static gptr g6z_follow(gptr attacker, gptr target)
{
    for (int i = 0; i < SLOTS; i++) {
        gptr o = g6.b[i].out;
        if (o && g6.b[i].z_follow && alive(o) && fightOutPokemonCheckFightOut(o) == 1 && side_of_out(o) != side_of_out(attacker) &&
            side_of_out(o) == side_of_out(target)) return o;
    }
    return 0;
}
/* ---- the choice ---- */
int colo_gen6_z_possible(gptr out) { return g6z_can(out); }
int colo_gen6_z_armed(gptr out, int on)
{
    G6Volatile* v = out && g6z_on() ? g6vol(out) : 0;
    if (!v) return 0;
    if (on >= 0) v->z_armed = on && g6z_can(out) ? 1 : 0;
    return v->z_armed;
}
/* a trainer's move for a Pokemon is chosen (with colo_gen6_mega_chosen): a Z-Move when its player switched it on and
 * the move can be one, or the game's trainer's first move that can */
void colo_gen6_z_chosen(gptr out, int is_move, u32 move, int auto_z)
{
    G6Volatile* v = out && g6z_on() ? g6vol(out) : 0;
    if (!v) return;
    v->z_wanted = is_move && g6z_can(out) && g6z_of(out, move & 0xFFFF) && (v->z_armed || (auto_z && !g6z_status_move(move & 0xFFFF)));
    if (is_move) v->z_armed = 0;
    if (v->z_wanted && logging()) colo_log("gen6: Z-Move: %08x will use move %u as a Z-Move\n", out, move & 0xFFFF);
}
int colo_gen6_z_wanted(gptr out) { G6Volatile* v = out && g6z_on() ? g6vol(out) : 0; return v && v->z_wanted; }
void colo_gen6_z_want(gptr out) { G6Volatile* v = out && g6z_on() ? g6vol(out) : 0; if (v && g6z_can(out)) v->z_wanted = 1; }
/* the move window's switch's words: on/off (1), "R: " (2) */
u32 colo_gen6_z_message(int on) { return MSG((on & 2) ? ((on & 1) ? M6Z_PILL_R_ON : M6Z_PILL_R) : (on & 1) ? M6Z_PILL_ON : M6Z_PILL); }
/* the move being had as a damaging Z-Move: no contact, no added effects (move_flags, g6_any_flags) */
static int g6z_no_contact(u32 move) { return gz.user && gz.power && !gz.status_pending && (move & 0xFFFF) == gz.move && g4.mover == gz.user; }
/* the move whose row a Z-Move has lent its name to (host/mechanics.c leaves it till the move is over), in the
 * launcher's (Colosseum's) numbers; 0 for none */
u32 colo_gen6_z_row_lent(void)
{
    if (!gz.lent) return 0;
#if COLO_XD
    return colo_rules_move(gz.move);
#else
    return gz.move;
#endif
}
/* the script fightSeqRunWaza runs for the move that has just started (colo_effect_script): a damaging Z-Move's, or
 * Extreme Evoboost's, in place of the move's own (whose own checks, Last Resort's, don't apply), once */
static gptr g6z_effect_override(void)
{
    if (!gz.script_ready || !gz.user || gz.user != fightTargetGetPtrAsNowFightType(0x11, 0)) return 0;
    gz.script_ready = 0;
    return g6z_script(gz.user, gz.move);
}
