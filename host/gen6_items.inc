/* ---- generations 5 and 6's held items (host/gen6_items.h: 0x28E to 0x2A4, after the four gen6_items.h had), for both
 * games ----
 * Included by host/gen4.c (after host/gen6_abilities.inc), with the items mechanic (M_ITEMS, as the four before them).
 * What each does is Showdown's (data/items.ts). The Drives are Techno Blast's (host/gen6_moves.inc), and Prism Scale,
 * Whipped Dream and Sachet only evolve. */
static gptr s6i_say[M6I_LAST - M6I_FIRST], s6i_raised[7], s6i_red_card, s6i_eject;
static int g6_holds(const Battler* b, u32 hold) { return b && colo_mechanic(M_ITEMS) && b->hold == hold; }
static void g6i_say(gptr out, u32 key) { build_scripts(); fightFloorSetStatus(0, 0, 0x4B, 0, out); run(s6i_say[key - M6I_FIRST]); }

static void after_u_turn(void);
static void g6_build_item_scripts(void)
{
    for (u32 k = M6I_FIRST; k < M6I_LAST; k++) { gptr start = ws_begin(); build_say(MSG(k)); s6i_say[k - M6I_FIRST] = ws_end(start); }
    for (u32 k = 0; k < 7; k++) {   /* an item's raise, its stat's animation on the holder (the script's battler) */
        gptr start = ws_begin();
        ws_prepare_stat_change_animation();
        ws_play_animation(B_SCRIPT, 1, A_STAT_ANIM);
        ws_wait_animation(7);
        ws_print_message(MSG(M6I_RAISED + k));
        ws_wait_message(0x40);
        ws_wait_animation(6);
        ws_end_sequence();
        s6i_raised[k] = ws_end(start);
    }
    {   /* Red Card: the attacker forced out, as Roar forces its target (the two swapped, so the attacker is the one
         * switched): the pick (X6_RED_CARD), then the steps of the game's Roar switch (its 0x80378CCE) but its move
         * animation and its end of the move, so the card's script comes back here and the two are swapped back */
        gptr start = ws_begin();
        enum { STAY = 1 };
        ws_print_message(MSG(M6I_RED_CARD));
        ws_wait_message(0x40);
        ws_swap_attacker_and_defender();
        ws_ext(X6_RED_CARD); ws_to(L(STAY));
        ws_apply_switch_out_ability(B_DEFENDER);
        ws_return_battler_to_ball(B_DEFENDER);
        ws_compat_wait_state();
        ws_load_switched_battler(B_DEFENDER);
        ws_initialize_switched_battler(B_DEFENDER, 2);
        ws_print_message(MSG(M6I_DRAGGED));
        ws_animate_switch_in(B_DEFENDER, 2);
        ws_compat_wait_state();
        ws_switch_in_effects_in_move(B_DEFENDER);
        ws_label(STAY);
        ws_swap_attacker_and_defender();
        ws_end_sequence();
        s6i_red_card = ws_end(start);
    }
    {   /* Eject Button: its holder (the defender, swapped in as the attacker for the game's switch commands) goes back
         * and another of its trainer's comes out, as U-turn's user does (subscript_switch_out... without Pursuit) */
        gptr start = ws_begin();
        enum { STAY = 1 };
        ws_swap_attacker_and_defender();
        ws_jump_if_cannot_switch(B_ATTACKER, L(STAY), 0);
        ws_print_message(MSG(M_WENT_BACK));
        ws_wait_message(0x40);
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
        ws_swap_attacker_and_defender();
        ws_end_sequence();
        s6i_eject = ws_end(start);
    }
}

/* the turn's start for a Pokemon coming out with an Air Balloon (its message) */
static void g6i_appear(gptr* order, int n)
{
    for (int i = 0; i < n; i++) {
        Volatile* v = vol(order[i]);
        Battler b; read_battler(order[i], &b);
        if (!v || !b.hp || (v->announced & 0x1000) || !g6_holds(&b, G6_HOLD_AIR_BALLOON)) continue;
        v->announced |= 0x1000;
        g6i_say(order[i], M6I_BALLOON);
    }
}
/* the Air Balloon's immunity to Ground moves (where nothing grounds its holder) */
static int g6i_balloon(const Battler* d)
{
    return g6_holds(d, G6_HOLD_AIR_BALLOON) && !g4.gravity && !g6_grounded(d->out) && !has_joutai(d->out, J_INGRAIN);
}
/* the power's modifier from items (onBasePower): the Pixie Plate's Fairy moves, the Normal Gem's first Normal move */
static u32 g6_item_power(const Battler* a, u32 move, u32 type)
{
    u32 m = 4096;
    if (g6_holds(a, G6_HOLD_PIXIE_PLATE) && type == TYPE_FAIRY) m = chain(m, 4915);
    if (g6_holds(a, G6_HOLD_NORMAL_GEM) && type == TYPE_NORMAL && (wazaGetStatus(0, move, 7, 0) & 0xFFFF)) { m = chain(m, 5325); g6.gem_used = 1; }
    return m;
}
/* the move is over: a Normal Gem used is gone */
static void g6i_move_ends(gptr attacker)
{
    if (!g6.gem_used) return;
    g6.gem_used = 0;
    if (!landed()) return;
    Battler a; read_battler(attacker, &a);
    if (!g6_holds(&a, G6_HOLD_NORMAL_GEM)) return;
    g6i_say(attacker, M6I_GEM);
    item_gone(attacker);
}
/* a hit taken (colo_gen4_items_on_hit): the Air Balloon pops; Absorb Bulb, Cell Battery, Luminous Moss and Snowball
 * at their type's hit, Kee and Maranga Berries at a physical and a special one, raise a stat and are used up; a Red
 * Card sends the attacker out; an Eject Button its holder */
static void g6i_raise(gptr out, u32 stat)
{
    static const u16 field[8] = { 0, 0xE6, 0xE7, 0xEA, 0xE8, 0xE9, 0xEB, 0xEC };
    u32 item = held_item(out);
    int done = g6_change_stage(out, stat, 1);
    if (!done) { item_gone(out); return; }
    (void)field;
    fightFloorSetStatus(0, 0, 0x56, 0, item);
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    wr8(wsa(A_STAT_CHANGE), 0x10 | stat);
    run(s6i_raised[stat - 1]);
    item_gone(out);
}
static int g6_sheer_forced(gptr attacker);
/* its trainer has another to send out in its place (Colosseum: has_next; XD's scripts' own switch checks see to it) */
static int g6_can_switch_out(gptr out)
{
#if COLO_XD
    (void)out;
    return 1;
#else
    return has_next(out);
#endif
}
/* lifted by Sky Drop, or lifting with it (Showdown's isSkyDropped: no switching) */
static int g6_sky_dropped(gptr out) { G6Volatile* v = g6vol(out); return v && (v->sky_dropped_by || v->sky_drop_target); }
/* a Kee or Maranga Berry eaten by another way than its own (Pluck, Bug Bite, a flung one): its stat up all the same
 * (Showdown's onEat) */
static int g6_eaten_raise(gptr eater, u32 hold, u32 item)
{
    if (!colo_mechanic(M_ITEMS) || (hold != G6_HOLD_KEE_BERRY && hold != G6_HOLD_MARANGA_BERRY)) return 0;
    u32 stat = hold == G6_HOLD_KEE_BERRY ? 2 : 5;
    if (!g6_change_stage(eater, stat, 1)) return 1;
    build_scripts();
    fightFloorSetStatus(0, 0, 0x56, 0, item);
    fightFloorSetStatus(0, 0, 0x4B, 0, eater);
    wr8(wsa(A_STAT_CHANGE), 0x10 | stat);
    run(s6i_raised[stat - 1]);
    return 1;
}
static void g6i_on_hit(gptr attacker, gptr defender, const Battler* a, const Battler* d, int took)
{
    if (!took || !colo_mechanic(M_ITEMS)) return;
    u32 type = g4.hit_type;
    /* (the items after the move's added effects, Showdown's onAfterMoveSecondary: none when Sheer Force took those) */
    int after_secondary = !g6_sheer_forced(attacker);
    if (g6_holds(d, G6_HOLD_AIR_BALLOON)) {
        g6i_say(defender, M6I_POPPED);
        g6.no_pickup = 1;
        item_gone(defender);   /* (Showdown: Air Balloon pops trigger Symbiosis, not Pickup) */
        g6.no_pickup = 0;
        return;
    }
    if (!d->hp) return;
    if ((g6_holds(d, G6_HOLD_ABSORB_BULB) && type == TYPE_WATER)) { g6i_raise(defender, 4); return; }
    if ((g6_holds(d, G6_HOLD_CELL_BATTERY) && type == TYPE_ELECTRIC)) { g6i_raise(defender, 1); return; }
    if ((g6_holds(d, G6_HOLD_LUMINOUS_MOSS) && type == TYPE_WATER)) { g6i_raise(defender, 5); return; }
    if ((g6_holds(d, G6_HOLD_SNOWBALL) && type == TYPE_ICE)) { g6i_raise(defender, 1); return; }
    if (!after_secondary) return;
    if (g6_holds(d, G6_HOLD_KEE_BERRY) && physical_taken(defender) && !g6_unnerved(defender)) { g6i_raise(defender, 2); return; }
    if (g6_holds(d, G6_HOLD_MARANGA_BERRY) && special_taken(defender) && !g6_unnerved(defender)) { g6i_raise(defender, 5); return; }
    /* Red Card: only when the attacker's trainer has another to send out (Showdown's canSwitch; the card is kept else);
     * Suction Cups and Ingrain hold the attacker in, the card used up all the same */
    if (g6_holds(d, G6_HOLD_RED_CARD) && a->hp && attacker != defender && g6_can_switch_out(attacker) && !g6_sky_dropped(attacker)) {
        int held_in = g6_ability_of(attacker) == 21 /* Suction Cups */ || has_joutai(attacker, J_INGRAIN);
        fightFloorSetStatus(0, 0, 0x56, 0, held_item(defender));
        item_gone(defender);
        fightFloorSetStatus(0, 0, 0x4B, 0, defender);
        run(s6i_red_card);
        if (!held_in && g6.pivoting) g6.pivot_stopped = 1;
        return;
    }
    /* Eject Button: when its holder's trainer has another (the button is kept else); U-turn's user then stays */
    if (g6_holds(d, G6_HOLD_EJECT_BUTTON) && attacker != defender && g6_can_switch_out(defender) && !g6_sky_dropped(defender)) {
        fightFloorSetStatus(0, 0, 0x56, 0, held_item(defender));
        item_gone(defender);
        went_back_trainer(defender);
        run(s6i_eject);
        if (g6.pivoting) g6.pivot_stopped = 1;
        return;
    }
}
/* U-turn's (and Volt Switch's) hit, generation 5 on (Showdown's): every item the hit sets off, as for any other move,
 * then its user's Life Orb and Shell Bell, before it goes */
static void g6_pivot_items(gptr attacker, gptr defender)
{
    g6.pivot_stopped = 0;
    g6.pivoting = 1;
    colo_gen4_items_on_hit(attacker, defender);
    g6.pivoting = 0;
    g4.pivoted = 1;
    Battler a; read_battler(attacker, &a);
    if (g6.pivot_stopped || !a.hp || fightOutPokemonCheckFightOut(attacker) != 1) return;
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF;
    if (a.hold == G4_HP_DRAIN_ON_ATK && a.ability != AB_MAGIC_GUARD && landed() && !status_move(move) && !g6_sheer_forced(attacker)) life_orb(attacker);
    read_battler(attacker, &a);
    s32 dealt = (s16)pokemonGetStatus(defender, 0, 0x11B, 0);
    if (a.hold == G4_HP_RESTORE_ON_DMG && a.hp && a.hp < a.max_hp && landed() && dealt > 0 && attacker != defender && !g6_sheer_forced(attacker)) {
        build_scripts();
        fightFloorSetStatus(0, 0, 0x56, 0, held_item(attacker));
        fightFloorSetStatus(0, 0, 0x49, 0, attacker);
        fightFloorSetStatus(0, 0, 0x4B, 0, attacker);
        wazaSetStatus(pokemonGetStatus(attacker, 0, 0xD9, 0), 0, 0x2D, 0, (u32)-divided(dealt, (s32)a.power));
        pokemonSetStatus(defender, 0, 0x11B, 0, 0);
        run(S_SHELL_BELL);
    }
}
static int g6_pivot_stays(void) { int stopped = g6.pivot_stopped; g6.pivot_stopped = 0; return stopped; }
/* Ring Target: its holder's type immunities don't hold (Showdown's onNegateImmunity) */
static int g6i_ring_target(const Battler* d) { return g6_holds(d, G6_HOLD_RING_TARGET); }
/* Safety Goggles: no powder move nor the weather's hurt */
static int g6i_goggles(const Battler* b) { return g6_holds(b, G6_HOLD_SAFETY_GOGGLES); }
/* immune to powder moves (Showdown's runStatusImmunity('powder')): a Grass type (generation 6's), Overcoat, Safety
 * Goggles */
static int g6_powder_immune(gptr out)
{
    Battler b; read_battler(out, &b);
    return (colo_mechanic(M_POWDER) && has_type(&b, TYPE_GRASS)) || b.ability == AB6_OVERCOAT || g6i_goggles(&b);
}
/* Float Stone halves the weight */
static int g6i_float_stone(const Battler* b) { return g6_holds(b, G6_HOLD_FLOAT_STONE); }

/* Binding Band: a Pokemon bound by its holder is hurt a sixth a turn */
static void g6_bound_by(gptr target, const Battler* binder) { G6Volatile* v = g6vol(target); if (v) v->band = g6_holds(binder, G6_HOLD_BINDING_BAND); }
static int g6_band_bound(gptr out) { G6Volatile* v = g6vol(out); return v && v->band; }
