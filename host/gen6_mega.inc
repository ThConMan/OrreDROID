/* ---- Mega Evolution and Primal Reversion (M_MEGA), for both games ----
 * Included by host/gen4.c (after host/gen6_items.inc). Pokemon Showdown is the reference: sim/battle-actions.ts
 * (canMegaEvo, runMegaEvo), sim/pokemon.ts (formeChange), data/items.ts (the Mega Stones, the Red and Blue Orbs),
 * data/abilities.ts and data/conditions.ts (Desolate Land, Primordial Sea, Delta Stream), all as generation 6 has them.
 *
 * - A Pokemon holding its Mega Stone (host/gen6_megas.h), or Rayquaza knowing Dragon Ascent, can Mega Evolve once its
 *   trainer chooses to with its move (the move window's Mega Evolution switch, host/megaevolve.c; an online player's
 *   choice comes with theirs; the game's trainers always do when they can). One per trainer a battle.
 * - A turn's Mega Evolutions come after its switches and before its first move (Showdown's megaEvo action, order 104,
 *   after switches' 103): run as the turn's first move starts (colo_gen4_move_starts), fastest first by the Speed they
 *   had before. Generation 6 doesn't work the turn's order out again: a Pokemon that is faster Mega Evolved still
 *   moves where it was (generation 7's change, battle.ts runAction's megaEvo, isn't this).
 * - It is that form for the rest of the battle, out or not (formeChange's isPermanent: its baseSpecies): its types,
 *   ability, base stats (HP is its own) and weight are the form's (host/gen6_megas.h, Showdown's species data). Its
 *   ability starts as if it had just come out (Drought, Intimidate, Trace...).
 * - Groudon holding a Red Orb and Kyogre holding a Blue Orb undergo Primal Reversion as they come out, before any
 *   ability (data/items.ts onSwitchIn, onPrimal), once: they stay Primal.
 * - Neither stone nor orb can be taken from the Pokemon it's for (onTakeItem: Knock Off, Trick, Thief, Bestow...).
 * - Desolate Land, Primordial Sea and Delta Stream: extremely harsh sunlight (the game's sun, which damaging Water moves
 *   fail in), heavy rain (its rain; damaging Fire moves fail) and strong winds (no game weather; the Flying type's
 *   weaknesses are gone from a Flying type's matchups). No other weather can start while one is on (the move fails,
 *   the ability does nothing, both said); one of these three can replace another. Each lasts until no Pokemon out has
 *   its ability (it switched out, fainted or lost it: g6m_extreme_check).
 *
 * The model: the form's (host/packlooks.c's form models, colo_pack_form_model by the 3DS games' form number), made
 * again in its Mega Evolution's script (the game's wsCmdE6, as Castform's change), and the one it comes out in again
 * (colo_gen6_pokemon_model, the game's pokemonCreateSequence). Where the launcher made no model of that form, the
 * Pokemon looks as it did. */

static const G6Mega* g6m_entry(u32 i) { return i && i <= G6_MEGAS ? &g6_megas[i - 1] : 0; }
static u32 g6m_national_of(u32 species) { return pokemonGetStatus(0, species & 0xFFFF, 0x65, 0) & 0xFFFF; }
static u32 g6m_national(gptr out) { return out ? g6m_national_of(figthOutPokemonGetPokemonDataId(out)) : 0; }
static int g6m_on(void) { return colo_gen4_rules() && colo_mechanic(M_MEGA); }
/* a Pokemon's own item, in the launcher's (Colosseum's) numbers, whatever suppresses it (Showdown's getItem: Klutz,
 * Embargo and Magic Room don't stop Mega Evolution) */
static u32 g6m_item(gptr out) { return out ? g6_item_number(fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF) : 0; }
static int g6m_knows(gptr pokemon, u32 national_move)
{
    for (u32 slot = 0; pokemon && slot < 4; slot++) {
        u32 move = pokemonGetStatus(pokemon, 0, 0x7F, slot) & 0xFFFF;
        if (move && g6_national(move) == national_move) return 1;
    }
    return 0;
}
/* the Mega Evolution (primal 0) or Primal Reversion (1) a Pokemon would have by what it is and holds (its index + 1 in
 * g6_megas), 0 for none */
/* generation 7's Ultra Burst (the Mega table's last: host/gen6_megas.h): Ultranecrozium Z, held by Necrozma's Dusk Mane
 * or Dawn Wings (their rows, the launcher's 884 and 885) */
enum { G6_ULTRA_ITEM = 0x2F7, ROW_DUSK_MANE = 884, ROW_DAWN_WINGS = 885 };
#if COLO_XD
extern u32 colo_rules_species(u32 species);
#define G6M_ROW(s) colo_rules_species(s)
#else
#define G6M_ROW(s) (s)
#endif
static int g6m_ultra_row(gptr out)
{
    u32 row = G6M_ROW(figthOutPokemonGetPokemonDataId(out) & 0xFFFF);
    return row == ROW_DUSK_MANE || row == ROW_DAWN_WINGS;
}
static u32 g6m_form_for(gptr out, int primal)
{
    if (!out) return 0;
    u32 national = g6m_national(out), item = g6m_item(out);
    gptr pokemon = fightOutPokemonGetPokemonPtr(out);
    for (u32 i = 0; i < G6_MEGAS; i++) {
        const G6Mega* m = &g6_megas[i];
        if (m->national != national || m->primal != (u8)primal) continue;
        if (m->item == G6_ULTRA_ITEM && !g6m_ultra_row(out)) continue;   /* (Ultra Burst: Dusk Mane's or Dawn Wings' only) */
        if (m->item ? m->item == item : g6m_knows(pokemon, N_DRAGON_ASCENT)) return i + 1;
    }
    return 0;
}
/* the form a Pokemon is in for the battle (its index + 1), 0 for none */
static u32 g6m_form(gptr out) { G6Mon* m = out && g6m_on() ? g6mon(out) : 0; return m ? m->mega : 0; }
static const G6Mega* g6m_of(gptr out) { return g6m_entry(g6m_form(out)); }
static int g6m_used(gptr trainer)
{
    for (u32 i = 0; i < g6.nmega_trainers; i++) if (g6.mega_trainer[i] == trainer) return 1;
    return 0;
}
static gptr g6m_trainer(gptr out) { return out ? fightFloorGetFightOutPokemonPtrToFightTrainerPtr(0, out) : 0; }
/* whether a Pokemon can Mega Evolve now: what it holds or knows, not in a form already, not transformed, its trainer's
 * Mega Evolution not used */
static u32 g6m_can(gptr out)
{
    if (!g6m_on() || !out || !alive(out) || g6m_form(out) || fightOutPokemonIsUseHensinBuff(out) == 1) return 0;
    gptr trainer = g6m_trainer(out);
    if (!trainer || g6m_used(trainer)) return 0;
    return g6m_form_for(out, 0);
}

/* ---- what the form changes: types and ability as it comes in or changes, stats, weight, model ---- */
static void g6m_put_form(gptr out, const G6Mega* m)
{
    fightOutPokemonSetZokuseiDataId(out, 0, m->types[0]);
    fightOutPokemonSetZokuseiDataId(out, 1, m->types[1]);
    fightOutPokemonSetTokuseiDataId(out, m->ability);
}
/* its stats (read_battler, by way of g6_battler): the form's base stats with its own level, IVs, EVs and nature */
static void g6m_battler(gptr out, Battler* b)
{
    const G6Mega* m = g6m_of(out);
    if (!m) return;
    b->atk = g6_stat_from(b->pokemon, b->level, m->stats[1], 1);
    b->def = g6_stat_from(b->pokemon, b->level, m->stats[2], 2);
    b->spa = g6_stat_from(b->pokemon, b->level, m->stats[3], 3);
    b->spd = g6_stat_from(b->pokemon, b->level, m->stats[4], 4);
    if (colo_gen4_power_trick(out)) { u32 t = b->atk; b->atk = b->def; b->def = t; }   /* (Power Trick swaps the form's) */
}
static u32 g6m_speed(gptr out, u32 speed)
{
    const G6Mega* m = g6m_of(out);
    /* generation 7's (M_MEGA_SPEED): one that Mega Evolves this turn moves at its form's Speed already, as the turn's
     * order is worked out before its Mega Evolution */
    if (!m && colo_mechanic(M_MEGA_SPEED)) { G6Volatile* v = g6vol(out); if (v && v->mega_wanted) m = g6m_entry(g6m_can(out)); }
    if (!m) return speed;
    return g6_stat_from(fightOutPokemonGetPokemonPtr(out), figthOutPokemonGetLevel(out), m->stats[5], 5);
}
static u32 g6m_weight(gptr out, u32 weight) { const G6Mega* m = g6m_of(out); return m ? m->weight : weight; }
extern u16 colo_pack_form_face(u32 species, u32 form, int shiny);
extern gptr colo_pack_form_name(u32 species, u32 form);
extern u32 colo_pokemon_look_form(gptr pokemon, u32 species, int in_battle);
extern int colo_pokemon_is_default_name(gptr pokemon, u32 species);
extern void colo_menu_status_write_name_face(gptr src, gptr dst, u16 face_id);
extern u8 pokemonCheckValid(gptr pokemon);
extern u8 pokemonBiosGetTamagoFlag(gptr pokemon);
extern s32 pokemonCheckRare(gptr pokemon);
extern void fightMenuFightOutPokemonRenewStatusMenu(gptr out, u32 slot, u32 active);
#if COLO_XD
extern s32 menuFaceLoadFromID(u16 key, gptr callback, gptr arg);
extern s8 menuFaceSearchEnable(u16 key);
extern u16 menuFaceGetID(gptr pokemon);
extern void GSthreadSwitch(void);
#else
extern u16 menuFaceRequestPokemon(u16 key, gptr callback, u32 arg);
extern s8 menuFaceIsReady(u16 key);
extern u16 pokemonGetFaceSpriteId(gptr pokemon);
extern void _threadSwitch(void);
#endif

static int g6m_announcing;   /* 1 while M6M_EVOLVED / M6M_PRIMAL prints so "[0x4B] has Mega Evolved into [0xD]!" keeps the base name for [0x4B] */
static gptr g6m_mega_game_name(u32 i) { return i && i <= G6_MEGAS ? GSmsgGetGSchar(MSG(M6M_NAME + i - 1)) : 0; }

/* Resolve the active form (3DS form number | FORM_FEMALE, or 0) and optional form display name (*out_name) for a
 * Pokemon (with optional FightOutPokemon `out`). Checks Illusion, Mega/Primal, Gen 4/5/6 battle forms, forced Variant,
 * natural look, and separate-species form rows (722+, form 0). */
static u32 g6m_active_form(gptr out, gptr pokemon, u32 species, gptr* out_name)
{
    if (out_name) *out_name = 0;
    species &= 0xFFFF;
    if (!species) return 0;
    int in_battle = side_ptr(0) && side_ptr(1);
    if (out) {
        if (colo_gen4_rules()) {
            gptr d = g6_illusion(out);
            if (d) {
                u32 dsp = pokemonGetStatus(d, 0, 0x6E, 0) & 0xFFFF;
                u32 df = colo_pokemon_look_form(d, dsp, 1);
                if (out_name) {
                    gptr n = colo_pack_form_name(dsp, df);
                    if (!n && (df & FORM_FEMALE)) n = colo_pack_form_name(dsp, df & 0x7F);
                    *out_name = n;
                }
                return df;
            }
        }
        const G6Mega* m = g6m_of(out);
        if (m) {
            if (out_name) *out_name = g6m_mega_game_name(g6m_form(out));
            return m->form;
        }
        if (species == SP_CHERRIM) {
            Volatile* v = vol(out);
            if (v && v->sunshine) {
                if (out_name) *out_name = colo_pack_form_name(species, 1);
                return 1;
            }
        }
        if (colo_gen4_rules() && g6_model_form(species)) {
            G6Volatile* gv = g6vol(out);
            if (gv && gv->form_shown) {
                if (out_name) *out_name = colo_pack_form_name(species, 1);
                return 1;
            }
        }
        gptr own = pokemon ? pokemon : fightOutPokemonGetPokemonPtr(out);
        u32 lf = own ? colo_pokemon_look_form(own, species, 1) : 0;
        if (out_name) {
            gptr n = colo_pack_form_name(species, lf);
            if (!n && (lf & FORM_FEMALE)) n = colo_pack_form_name(species, lf & 0x7F);
            *out_name = n;
        }
        return lf;
    }
    if (pokemon && in_battle) {
        for (int i = 0; i < SLOTS; i++) {
            gptr o = g4.b[i].out;
            if (o && fightOutPokemonGetPokemonPtr(o) == pokemon)
                return g6m_active_form(o, pokemon, species, out_name);
        }
        if (g6m_on()) {
            G6Mon* mon = g6mon_of_copy(pokemon, 0);
            if (!mon) {
                for (int i = 0; i < 12; i++) if (g6.mon[i].pokemon == pokemon && g6.mon[i].mega) { mon = &g6.mon[i]; break; }
            }
            const G6Mega* m = mon ? g6m_entry(mon->mega) : 0;
            if (m && m->national == g6m_national_of(species)) {
                if (out_name) *out_name = g6m_mega_game_name(mon->mega);
                return m->form;
            }
        }
    }
    u32 lf = pokemon ? colo_pokemon_look_form(pokemon, species, 0) : 0;
    if (out_name) {
        gptr n = colo_pack_form_name(species, lf);
        if (!n && (lf & FORM_FEMALE)) n = colo_pack_form_name(species, lf & 0x7F);
        *out_name = n;
    }
    return lf;
}

static u16 g6m_face_for_form(u32 species, u32 form, int shiny)
{
    if (!form) return 0;
    u16 f = colo_pack_form_face(species & 0xFFFF, form, shiny);
    if (!f && (form & 0x7F)) f = colo_pack_form_face(species & 0xFFFF, form & 0x7F, shiny);
    return f;
}

/* Form face key for any Pokemon* (Team Preview, Party, Switch, Summary, Battle start/switch-in face load), or 0 */
u16 colo_pokemon_form_face(gptr pokemon, u32 species, s32 shiny)
{
    if (!pokemon || !species) return 0;
    u32 form = g6m_active_form(0, pokemon, species, NULL);
    return g6m_face_for_form(species, form, shiny != 0);
}

/* A Pokemon's form's PC box picture (patches/series/641, series-xd/641): the id of its body sprite in Colosseum's
 * poke_body, of its animated icon in XD's poke_dance, for the form its face shows (a female model, a forced Variant, a
 * natural look; a female one of a form without her own picture takes the form's), or 0 for its species' own */
u32 colo_pokemon_form_box(gptr pokemon, u32 species, s32 shiny)
{
    extern u32 colo_pack_form_box(u32 species, u32 form, int shiny);
    if (!pokemon || !(species & 0xFFFF)) return 0;
    u32 form = g6m_active_form(0, pokemon, species & 0xFFFF, NULL);
    if (!form) return 0;
    u32 id = colo_pack_form_box(species & 0xFFFF, form, shiny != 0);
    if (!id && (form & 0x7F)) id = colo_pack_form_box(species & 0xFFFF, form & 0x7F, shiny != 0);
    return id;
}

/* Form face key for an active FightOutPokemon* (with its MenuPokemonStatus stack copy `copy`), or 0 */
u16 colo_fight_out_form_face(gptr out, gptr copy, u32 species, s32 shiny)
{
    if (!out && !copy) return 0;
    if (!species && copy) species = pokemonGetStatus(copy, 0, 0x6E, 0) & 0xFFFF;
    if (!species && out) species = figthOutPokemonGetPokemonDataId(out) & 0xFFFF;
    if (out && colo_gen4_rules()) {
        gptr d = g6_illusion(out);
        if (d) {
            u32 dsp = pokemonGetStatus(d, 0, 0x6E, 0) & 0xFFFF;
            u32 df = colo_pokemon_look_form(d, dsp, 1);
            return g6m_face_for_form(dsp, df, (pokemonCheckRare(d) & 0xFF) != 0);
        }
    }
    u32 form = g6m_active_form(out, copy ? copy : (out ? fightOutPokemonGetPokemonPtr(out) : 0), species, NULL);
    return g6m_face_for_form(species, form, shiny != 0);
}

/* Display name for any Pokemon* (Team Preview, Party, Switch, Move window, Exp panel): form name if un-nicknamed, else fallback */
gptr colo_pokemon_display_name(gptr pokemon, gptr fallback)
{
    if (!pokemon || !pokemonCheckValid(pokemon) || pokemonBiosGetTamagoFlag(pokemon)) return fallback;
    u32 species = pokemonGetStatus(pokemon, 0, 0x6E, 0) & 0xFFFF;
    if (!species || !colo_pokemon_is_default_name(pokemon, species)) return fallback;
    gptr name = 0;
    g6m_active_form(0, pokemon, species, &name);
    return name ? name : fallback;
}

/* Display name for an active FightOutPokemon* (battle HUD, Move window, battle messages) */
gptr colo_fight_out_display_name(gptr out, gptr fallback)
{
    if (!out) return fallback;
    if (colo_gen4_rules()) {
        gptr ill = colo_gen6_illusion_name(out);
        if (ill) return ill;
    }
    if (g6m_announcing && out == fightFloorGetStatus(0, 0, 0x4B, 0)) return fallback;
    gptr pokemon = fightOutPokemonGetPokemonPtr(out);
    u32 species = figthOutPokemonGetPokemonDataId(out) & 0xFFFF;
    if (!pokemon || !species || !colo_pokemon_is_default_name(pokemon, species)) return fallback;
    gptr name = 0;
    g6m_active_form(out, pokemon, species, &name);
    return name ? name : fallback;
}

/* Update MenuPokemonStatus (`dest`: name at +0x00, faceId at +0x26 in both games) for an active FightOutPokemon* */
void colo_fight_out_menu_status(gptr out, gptr copy, gptr dest)
{
    if (!out || !dest) return;
    gptr src = copy ? copy : fightOutPokemonGetPokemonPtr(out);
    u32 species = src ? pokemonGetStatus(src, 0, 0x6E, 0) & 0xFFFF : (figthOutPokemonGetPokemonDataId(out) & 0xFFFF);
    int shiny = src ? ((pokemonCheckRare(src) & 0xFF) != 0) : 0;
    u16 face = colo_fight_out_form_face(out, copy, species, shiny);
    if (face) wr16(dest + 0x26, face);
    else face = rd16(dest + 0x26);
    gptr base_nick = src ? pokemonGetStatus(src, 0, 0x77, 0) : 0;
    gptr shown = colo_fight_out_display_name(out, base_nick);
    if (shown) colo_menu_status_write_name_face(shown, dest, face);
}

/* Preload a face texture synchronously into the game's menu face cache, then refresh the active battler's status HUD */
static void g6m_load_face_key(u16 key)
{
    if (!key) return;
#if COLO_XD
    menuFaceLoadFromID(key, 0, 0);
    for (int t = 0; t < 240 && menuFaceSearchEnable(key) == 0; t++) GSthreadSwitch();
#else
    menuFaceRequestPokemon(key, 0, 0);
    for (int t = 0; t < 240 && menuFaceIsReady(key) == 0; t++) _threadSwitch();
#endif
}

static void g6m_refresh_hud(gptr out)
{
    if (!out) return;
    gptr pokemon = fightOutPokemonGetPokemonPtr(out);
    u32 species = figthOutPokemonGetPokemonDataId(out) & 0xFFFF;
    int shiny = pokemon ? ((pokemonCheckRare(pokemon) & 0xFF) != 0) : 0;
    u16 key = colo_fight_out_form_face(out, pokemon, species, shiny);
    if (!key && pokemon) {
#if COLO_XD
        key = menuFaceGetID(pokemon);
#else
        key = pokemonGetFaceSpriteId(pokemon);
#endif
    }
    g6m_load_face_key(key);
    int was = g6m_announcing;
    g6m_announcing = 0;
    fightMenuFightOutPokemonRenewStatusMenu(out, fightFloorGetStatus(0, 0, 0x14, 0), 1);
    g6m_announcing = was;
}

/* ---- the summary in battle (patches/series/800, series-xd/800): a Pokemon that has Mega Evolved (or reverted to its
 * Primal form) this battle is shown in that form, as the 3DS games' summary shows it until the battle ends: its model
 * (colo_gen6_pokemon_model), its form's stats (its own level, IVs, EVs and nature; its HP is its own, as a form keeps
 * it), ability and types. The summary is given the battle's own copy of the Pokemon (a FightPokemon's, out or not) or
 * the party's; either finds its G6Mon, as its face does (g6m_active_form). Outside battle, or for any other Pokemon,
 * the summary is the game's. ---- */
static const G6Mega* g6m_of_pokemon(gptr pokemon)
{
    if (!pokemon || !g6m_on() || !side_ptr(0) || !side_ptr(1)) return 0;
    for (int i = 0; i < SLOTS; i++)
        if (g4.b[i].out && fightOutPokemonGetPokemonPtr(g4.b[i].out) == pokemon) return g6m_of(g4.b[i].out);
    G6Mon* mon = g6mon_of_copy(pokemon, 0);
    for (int i = 0; !mon && i < 12; i++) if (g6.mon[i].pokemon == pokemon && g6.mon[i].mega) mon = &g6.mon[i];
    const G6Mega* m = mon ? g6m_entry(mon->mega) : 0;
    return m && m->national == g6m_national_of(pokemonGetStatus(pokemon, 0, 0x6E, 0) & 0xFFFF) ? m : 0;
}
/* the summary's Attack (0x88), Defense, Sp. Atk, Sp. Def and Speed (0x8C): `value`, the Pokemon's own, or its form's */
u32 colo_gen6_summary_stat(gptr pokemon, u32 kind, u32 value)
{
    const G6Mega* m = g6m_of_pokemon(pokemon);
    if (!m || kind < 0x88 || kind > 0x8C) return value;
    u32 k = kind - 0x88 + 1;   /* (the form's stats[] and g6_stat_from: 1 Attack, 2 Defense, 3 Sp. Atk, 4 Sp. Def, 5 Speed) */
    return g6_stat_from(pokemon, pokemonGetStatus(pokemon, 0, 0x7A, 0) & 0xFF, m->stats[k], k);
}
/* its ability, and its type in `slot` (0, 1): the Pokemon's own (`id`), or its form's */
u32 colo_gen6_summary_ability(gptr pokemon, u32 id) { const G6Mega* m = g6m_of_pokemon(pokemon); return m ? m->ability : id; }
u32 colo_gen6_summary_type(gptr pokemon, u32 slot, u32 type) { const G6Mega* m = g6m_of_pokemon(pokemon); return m ? m->types[slot & 1] : type; }

/* the model to make for a battler in its form (fightOutPokemonCreateSequence), or `model` */
static u32 g6m_model(gptr out, u32 species, u32 model)
{
    const G6Mega* m = g6m_of(out);
    u32 form = m ? colo_pack_form_model(species & 0xFFFF, m->form) : 0;
    return form ? form : model;
}
/* The model the game makes for a Pokemon as it comes out (pokemonCreateSequence: patches/series/296, series-xd/511):
 * a Mega Evolved or Primal one's form's, for the rest of the battle */
u32 colo_gen6_pokemon_model(gptr pokemon, u32 species, u32 model)
{
    extern u32 colo_pokemon_look_in(gptr pokemon, u32 species, u32 model, int in_battle);
    int battle = pokemon && side_ptr(0) && side_ptr(1);
    if (battle) {   /* (a battle slot's own copy) */
        int slot = 0;
        for (int i = 0; i < SLOTS; i++) if (g4.b[i].out && fightOutPokemonGetPokemonPtr(g4.b[i].out) == pokemon) slot = 1;
        battle = slot;
    }
    if (pokemon && g6m_on() && side_ptr(0) && side_ptr(1)) {
        /* a battle slot's own copy, as it comes out; or, for the summary, any Pokemon of the battle that has Mega
         * Evolved (g6m_of_pokemon: its FightPokemon's copy, or the party's) */
        int slot = 0;
        for (int i = 0; i < SLOTS; i++) if (g4.b[i].out && fightOutPokemonGetPokemonPtr(g4.b[i].out) == pokemon) slot = 1;
        G6Mon* mon = slot ? g6mon_of_copy(pokemon, 0) : 0;
        const G6Mega* m = mon ? g6m_entry(mon->mega) : g6m_of_pokemon(pokemon);
        u32 form = m ? colo_pack_form_model(species & 0xFFFF, m->form) : 0;
        if (m && logging()) colo_log("gen6: mega: %08x %s as form %u (model %x)\n", pokemon, slot ? "comes out" : "is shown", m->form, form);
        if (form) return form;
    }
    return colo_pokemon_look_in(pokemon, species, model, battle);   /* (its variant: host/pokemonlook.c) */
}

/* ---- the 3DS games' Mega Evolution effect (port_src/megafx_core.inc plays it) ----
 * The launcher bakes it from the player's 3DS ROM (scripts/3ds2pkx/megafx.py) and names the file in COLO_MEGA_EFFECT;
 * it is read into the game's memory once, the first time it's wanted. Without it the change is shown as Castform's. */
static gptr g6m_fx_file;
static int g6m_fx_tried;
static gptr g6m_fx(void)
{
    if (g6m_fx_tried) return g6m_fx_file;
    g6m_fx_tried = 1;
    const char* path = getenv("COLO_MEGA_EFFECT");
    FILE* f = path && *path ? fopen(path, "rb") : NULL;
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size > 0x20 && size < 0x1000000) {
        extern gptr colo_low_alloc(u32 size);
        gptr at = colo_low_alloc((u32)size);
        if (fread(G(at), 1, (size_t)size, f) == (size_t)size && rd32(at) == 0x4D474658u && rd32(at + 4) >= 2 && rd32(at + 4) <= 4) g6m_fx_file = at;
#if COLO_XD
        /* XD's GX layer names a texture by its physical address (host/xd/gxtex.c), which the port's low memory has
         * none of: the textures (after the parts; the move window's pictures after them, version 3 on, stay:
         * host/movecategory.c copies the ones it draws) go where the port's menu pictures are (host/xd/menutex.c) */
        if (g6m_fx_file) {
            extern gptr colo_xd_texture_alloc(u32 size);
            const u32 n = rd32(at + 0x10), table = at + rd32(at + 0x14);
            const u32 end = rd32(at + 4) >= 3 && rd32(at + 0x24) ? rd32(at + 0x24) : (u32)size;
            u32 first = end;
            for (u32 i = 0; i < n; i++) if (rd32(table + 16 * i + 12) < first) first = rd32(table + 16 * i + 12);
            const gptr moved = first < end ? colo_xd_texture_alloc(end - first) : 0;
            if (moved) {
                memcpy(G(moved), G(at + first), (size_t)(end - first));
                for (u32 i = 0; i < n; i++) wr32(table + 16 * i + 12, moved + (rd32(table + 16 * i + 12) - first) - at);
            } else g6m_fx_file = 0;
        }
#endif
    }
    fclose(f);
    colo_log("gen6: Mega Evolution effect %s: %s\n", path, g6m_fx_file ? "read" : "not a Mega Evolution effect file");
    return g6m_fx_file;
}
void* colo_megafx_file(void) { return G(g6m_fx()); }
/* picture i of what the file has for the move window's Mega Evolution switch (version 4: scripts/3ds2pkx/megafx.py
 * UI_PICTURES, 0 the Mega Evolution symbol, 1 the Z-Power emblem, 2 the pearly surface, 3 the gold one): its 16-byte
 * record (u16 width, height, x, y, width, height of what's drawn in it, u32 the GX RGBA8 texels' offset), 0 for none
 * (no file, or an older one) */
gptr colo_gen6_ui_picture(u32 i)
{
    gptr fx = g6m_fx();
    return fx && rd32(fx + 4) >= 4 && i < rd32(fx + 0x20) ? fx + rd32(fx + 0x24) + 16 * i : 0;
}
gptr colo_gen6_ui_file(void) { return g6m_fx(); }
/* The running effect's ball (the shell, the jewel): its radius, in GameCube units (port_src/megafx_core.inc
 * MFX_BALL, 3, times the size the effect took for the Pokemon), which the camera's shots of it keep in view; 0 when
 * none runs */
static f32 g6m_fx_radius;
/* Groudon rears up and Kyogre rises well above the jewel. Reframe at
 * the break so their poses fit without shrinking the jewel beforehand. */
static f32 g6m_primal_height;
f32 colo_mega_primal_height(void) { return g6m_primal_height; }
void colo_megafx_note(u32 what, u32 a, u32 b, u32 c)
{
    extern u32 colo_retrace_count(void);
    if (what == 1) g6m_fx_radius = (s32)a / 1000.0f * 3.0f;
    if (what == 1) colo_log("gen6: Mega Evolution effect starts at retrace %u: size %.2f (the Pokemon's joints %.2f high, %.2f across)\n", colo_retrace_count(), (s32)a / 1000.0, (s32)b / 1000.0, (s32)c / 1000.0);
    else colo_log("gen6: Mega Evolution effect %u: %08x %08x %08x\n", what, a, b, c);
}
/* X6_MEGA_FX: the effect starts on the script's battler (0x4B), where its model stands */
extern void colo_megafx_start(void* model, void* camera, u32 set);   /* port_src/megafx.c, port_src/xd/megafx.c */
/* the file's effects (scripts/3ds2pkx/megafx.py SETS): Mega Evolution's, and Primal Reversion's, Kyogre's and Groudon's */
enum { FX_MEGA, FX_PRIMAL_KYOGRE, FX_PRIMAL_GROUDON };
static gptr g6m_fx_set(u32 set) { gptr fx = g6m_fx(); return fx && set < rd32(fx + 0x18) ? fx + rd32(fx + 0x1C) + 16 * set : 0; }
#if COLO_XD
extern gptr fightOutPokemon_GetSequencePtr(gptr out);
extern void colo_xd_mega_camera(gptr seq);   /* (patches/series-xd/550-xd-mega-camera.patch: the camera held on it; 0 lets go) */
#else
extern gptr wazaSequenceOwnerGetModel(gptr owner);
/* the battle's camera on one Pokemon (as its idle camera turns to one: battleCameraStartRandom), and back */
extern void fn_801D2C74(gptr owner);
extern void fn_801D2F94(void);
#endif

#if COLO_XD
/* XD asks only during its held shots. */
f32 colo_mega_camera_span(void) { return g6m_primal_height ? 2.5f * g6m_primal_height : 2.0f * g6m_fx_radius; }
#else
/* Hold on the shell or jewel instead of following a joint on the replacement
 * model. Only our shots change the framing (patches/series/710-mega-camera.patch). */
static int g6m_camera_turning;
int colo_mega_shell_active(void) { return g6m_fx_radius > 0.0f; }
f32 colo_mega_camera_span(void)
{
    if (!g6m_camera_turning) return 0.0f;
    return g6m_primal_height ? 2.0f * g6m_primal_height : 2.0f * g6m_fx_radius;
}
static void g6m_camera(gptr owner)
{
    g6m_camera_turning = 1;
    fn_801D2C74(owner);
    g6m_camera_turning = 0;
}
#endif
static void cmd6_mega_fx(u32 pc)
{
    gptr out = fightFloorGetStatus(0, 0, 0x4B, 0), model = 0, camera = 0;
#if COLO_XD
    gptr owner = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    if (owner && rd32(owner + 8) == 1) { model = rd32(owner + 0x94); camera = rd32(owner + 0x34); }   /* a ModelSequence's model, camera */
#else
    gptr owner = out ? pokemonGetStatus(out, 0, 0xEE, 0) : 0;
    if (owner) model = wazaSequenceOwnerGetModel(owner);
#endif
    const G6Mon* mon = out ? g6mon(out) : 0;
    const G6Mega* form = mon ? g6m_entry(mon->mega) : 0;
    const u32 set = form && form->primal ? (form->national == 382 ? FX_PRIMAL_KYOGRE : FX_PRIMAL_GROUDON) : FX_MEGA;
    if (model && g6m_fx_set(set)) {
        colo_megafx_start(G(model), G(camera), set);
#if COLO_XD
        colo_xd_mega_camera(owner);
#else
        g6m_camera(owner);
#endif
    } else colo_log("gen6: Mega Evolution effect: no model for %08x\n", out);
    pc_set(pc + 2);
}

/* X6_MEGA_SWAP: the script's battler's model made again in its new form, as Castform's change makes it (wsPlayAnimation's
 * animation 0, without its two effects: the shell hides the change): the form's model (colo_gen4_form_model) made, put in
 * the battle grid where the old one was, and the old one freed */
#if COLO_XD
extern gptr fightOutPokemonCreateSequence(gptr out, u32 weather, u32 rare);
extern void fightOutPokemon_SetSequencePtr(gptr out, gptr seq);
extern void Sequence_Free(gptr seq);
extern void Sequence_SetVisibility(gptr seq, u32 visible);
#else
extern void wazaSequenceOwnerSetVisibility(gptr owner, u32 visible);
extern void wazaSequenceOwnerPlayIdle(gptr owner, s32 type, s32 restart);
extern gptr fightOutPokemonCreateSequence(gptr out, u32 weather);
extern void wazaSequenceOwnerFree(gptr owner);
#endif
extern void battleGridReplacePokemon(gptr old, gptr made);
extern void battleGridUpdate(void);
/* A battler's model made again (colo_gen4_form_model's) and shown at once: the battle lab's model tour (host/online.c) */
void colo_gen6_remake_model(gptr out)
{
#if COLO_XD
    (void)out;
#else
    u32 weather = (u32)fightFloorGetNowTenkouDataId(0, 1) & 0xFF;
    gptr old = out ? pokemonGetStatus(out, 0, 0xEE, 0) : 0;
    gptr made = old ? fightOutPokemonCreateSequence(out, weather) : 0;
    if (!made) return;
    battleGridReplacePokemon(old, made);
    battleGridUpdate();
    pokemonSetStatus(out, 0, 0xEE, 0, made);
    wazaSequenceOwnerFree(old);
    wazaSequenceOwnerSetVisibility(made, 1);
    wazaSequenceOwnerPlayIdle(made, 0, 1);
#endif
}
static void cmd6_mega_swap(u32 pc)
{
    gptr out = fightFloorGetStatus(0, 0, 0x4B, 0);
    u32 weather = (u32)fightFloorGetNowTenkouDataId(0, 1) & 0xFF;
#if COLO_XD
    gptr old = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    gptr made = old ? fightOutPokemonCreateSequence(out, weather, 0xFFFFFFFFu) : 0;
    if (made) {
        battleGridReplacePokemon(old, made);
        battleGridUpdate();
        fightOutPokemon_SetSequencePtr(out, made);
        Sequence_Free(old);
        Sequence_SetVisibility(made, 0);   /* keep even a larger new form inside the closed shell */
        colo_xd_mega_camera(made);         /* the camera on it still (it was on the old one) */
    }
#else
    gptr old = out ? pokemonGetStatus(out, 0, 0xEE, 0) : 0;
    gptr made = old ? fightOutPokemonCreateSequence(out, weather) : 0;
    if (made) {
        battleGridReplacePokemon(old, made);
        battleGridUpdate();
        pokemonSetStatus(out, 0, 0xEE, 0, made);
        wazaSequenceOwnerFree(old);
        wazaSequenceOwnerSetVisibility(made, 0);
        /* and stands as it does: its idle motion (animation slot 0). Not wazaSequenceOwnerStartMotion, which plays
         * slot 10, the fainting one: Mega Charizard X fell nose first as it was revealed */
        wazaSequenceOwnerPlayIdle(made, 0, 1);
        g6m_camera(made);                          /* the camera on it still (it was the old one's) */
    }
#endif
    if (logging()) colo_log("gen6: mega: %08x's model made again (%08x for %08x)\n", out, made, old);
    if (out) {
        g6m_refresh_hud(out);
        const G6Mon* mon = g6mon(out);
        if (mon && mon->mega) msgctrlSetValue(0xD, GSmsgGetGSchar(MSG(M6M_NAME + mon->mega - 1)));
    }
    pc_set(pc + 2);
}

/* X6_MEGA_CAM: the camera on the script's battler again (each turn of the battle's camera to a Pokemon is a short move,
 * after which it goes back to the whole field: turned to it again, it takes another way to it, a new shot) */
static void cmd6_mega_cam(u32 pc)
{
#if !COLO_XD
    gptr out = fightFloorGetStatus(0, 0, 0x4B, 0), owner = out ? pokemonGetStatus(out, 0, 0xEE, 0) : 0;
    if (owner) g6m_camera(owner);
#endif
    pc_set(pc + 2);
}

/* X6_MEGA_HIDE, X6_MEGA_SHOW: the script's battler hidden while the effect covers it (the ball, the jewel), as the 3DS's
 * Pokemon is inside them, so no head or tail of it shows through from any camera; shown as it breaks open */
static void g6m_show(int shown)
{
    extern u32 fightOutPokemonGetVoiceSndId(gptr out);
    extern u8 colo_battle_sound_ok(void);
    gptr out = fightFloorGetStatus(0, 0, 0x4B, 0);
#if COLO_XD
    extern void Sequence_DoAnimation(gptr seq, s32 section);
    extern u8 GSsndPlay(u32 id, s32 a, u32 b);
    gptr owner = out ? fightOutPokemon_GetSequencePtr(out) : 0;
    if (!owner) return;
    Sequence_SetVisibility(owner, (u32)shown);
#else
    extern u8 wazaSequencePokemonMotionStart(gptr owner, s32 enabled);
    extern u32 soundStart(u32 id, u32 fade, u32 volume, u32 arg3);
    gptr owner = out ? pokemonGetStatus(out, 0, 0xEE, 0) : 0;
    if (!owner) return;
    wazaSequenceOwnerSetVisibility(owner, (u32)shown);
#endif
    const G6Mega* m = shown ? g6m_of(out) : NULL;
    if (!m || m->item == G6_ULTRA_ITEM) return;
    if (m->primal) {
#if COLO_XD
        /* XD targets the model origin. Allow for Kyogre's fins and tail at the top of its dive. */
        g6m_primal_height = (m->national == 382 ? 1.76f : 1.34f) * g6m_fx_radius;
        colo_xd_mega_camera(owner);
#else
        g6m_primal_height = 1.34f * g6m_fx_radius;
        g6m_camera(owner);
#endif
    }
    u32 species = figthOutPokemonGetPokemonDataId(out) & 0xFFFF;
    /* The 3DS form's extra section plays once, then the sequence's own callback resumes idle.
     * Older conversions have only the standard sections. Leave those models in their idle. */
    int motion = 0;
    if (colo_pack_form_model(species, m->form)) {
#if COLO_XD
        /* ModelSequence::Load stores the section count in m_modelID. */
        if (rd32(owner + 8) == 1 && rd8(owner + 0x51) == MEGA_REVEAL_SLOT + 1) {
            Sequence_DoAnimation(owner, MEGA_REVEAL_SLOT);
            motion = 1;
        }
#else
        /* The section count and current section in WazaSequenceOwner. A new owner's
         * section has no lead-in, so MotionStart starts its first track straight away. */
        if (rd16(owner + 0x14) == MEGA_REVEAL_SLOT + 1 && rd32(owner + 0x2C)) {
            wr16(owner + 0x32, MEGA_REVEAL_SLOT);
            motion = wazaSequencePokemonMotionStart(owner, 1);
        }
#endif
    }
    u32 voice = colo_pack_form_voice(species, m->form);
    if (!voice) voice = fightOutPokemonGetVoiceSndId(out) & 0xFFFF;
    if (logging()) colo_log("gen6: mega: %s reveal motion %d, voice %u\n", m->name, motion, voice);
    if (!voice || !colo_battle_sound_ok()) return;
#if COLO_XD
    GSsndPlay(voice, 0, 0);
#else
    soundStart(voice, 0, 0xFF, 0);
#endif
}
static void cmd6_mega_hide(u32 pc) { g6m_show(0); pc_set(pc + 2); }
static void cmd6_mega_show(u32 pc) { g6m_show(1); pc_set(pc + 2); }

/* X6_MEGA_FX_END: the camera the battle's again */
static void cmd6_mega_fx_end(u32 pc)
{
    g6m_fx_radius = g6m_primal_height = 0.0f;
#if COLO_XD
    colo_xd_mega_camera(0);
#else
    fn_801D2F94();
#endif
    pc_set(pc + 2);
}

/* ---- the scripts ---- */
enum { MEGA_SHOT = 80 };   /* the frames each shot of the camera on the Pokemon lasts (its own move takes about 85) */
static gptr s6m_say[M6M_LAST - M6M_FIRST], s6m_change[3];
static void g6m_build_fail_scripts(void);
static void g6m_build_bond(void);
static void g6m_build_scripts(void)
{
    g6m_build_fail_scripts();
    g6m_build_bond();
    for (u32 k = M6M_FIRST; k < M6M_LAST; k++) { gptr start = ws_begin(); build_say(MSG(k)); s6m_say[k - M6M_FIRST] = ws_end(start); }
    for (int k = 0; k < 3; k++) {   /* (Mega Evolution, Primal Reversion, generation 7's Ultra Burst) */
        gptr start = ws_begin();
        /* (Kyogre's and Groudon's Primal Reversion take the same time: the script is the one) */
        const gptr fx = g6m_fx_set(k == 1 ? FX_PRIMAL_KYOGRE : FX_MEGA);
        if (fx) {
            /* the 3DS's effect; its model made again while the effect hides it (the shell, the jewel), said as the
             * mark shows */
            const u32 swap = rd16(fx + 4), end = rd16(fx + 6), cover = rd16(fx + 8), reveal = rd16(fx + 10);
            /* Earlier files reveal at 240 (sphere) or 275 (jewel), while still solid.
             * Both jewels start separating at 314, much later than the white sphere. */
            const u32 earliest = k == 1 ? 324 : 266;
            const u32 open = reveal < earliest ? earliest : reveal;
            const u32 show = open > swap && open < end ? open : swap;
            /* Keep the camera through the one-shot, including the message's 64 frames.
             * Primal Groudon takes 108 frames and Kyogre 120 at 30 Hz. Their poses
             * outlast the jewel. Mega Sableye takes 110 and finishes just after the mark. */
            const u32 tail = k == 0 ? 20 : 140;
            u32 said = end > show + tail ? end - tail : show + 1;
            if (k == 1) said = show + 2 * 120 - 64;
            /* its moments, in order: hidden under the effect, changed, shown again as it breaks, said; a new shot of
             * the camera every SHOT frames between them */
            const struct { u32 at, command; } moments[] = {
                { cover < swap ? cover : swap, X6_MEGA_HIDE }, { swap, X6_MEGA_SWAP },
                { show, X6_MEGA_SHOW }, { said, X6_MEGA_CAM } };
            u32 at = 0, shot = 0;
            ws_ext(X6_MEGA_FX);
            for (u32 m = 0; m < sizeof moments / sizeof moments[0]; m++) {
                while (at < moments[m].at) {
                    const u32 next = shot + MEGA_SHOT < moments[m].at ? shot + MEGA_SHOT : moments[m].at;
                    ws_wait_frames(next - at);
                    at = next;
                    if (at == shot + MEGA_SHOT) { shot = at; ws_ext(X6_MEGA_CAM); }
                }
                ws_ext(moments[m].command);
                /* The Primal swap and reveal each start a shot of their own. */
                if (k == 1 && (at == swap || at == show)) shot = at;
            }
        } else {   /* its model made again (Castform's change: wsCmdE6 and animation 0), then said */
            ws_animate_form_change();
            ws_play_animation(25, 0, 0);
            ws_wait_animation(0);
            ws_compat_wait_state();
        }
        ws_print_message(MSG(k == 2 ? M7_ULTRA_BURST : k ? M6M_PRIMAL : M6M_EVOLVED));
        ws_wait_message(0x40);
        ws_wait_animation(6);
        if (fx) ws_ext(X6_MEGA_FX_END);
        ws_end_sequence();
        s6m_change[k] = ws_end(start);
    }
}
static void g6m_say(u32 key) { build_scripts(); if (key >= M6M_FIRST && key < M6M_LAST) run(s6m_say[key - M6M_FIRST]); }

/* the switch-in pass's abilities for a Pokemon whose ability is new: as if it had just come out (Showdown's
 * setAbility from formeChange runs the ability's Start) */
static void g6m_ability_starts(gptr out)
{
    Volatile* v = vol(out);
    if (!v) return;
    v->announced &= ANN_ITEM;
    colo_gen4_switch_in(0);
}

/* A Pokemon changes into form i (its index + 1): its form's types, ability and stats, "has Mega Evolved into Mega X!"
 * (or its Primal Reversion) with its model made again, then its ability starts */
static void g6m_change(gptr out, u32 i, int start_ability)
{
    const G6Mega* m = g6m_entry(i);
    G6Mon* mon = g6mon(out);
    if (!m || !mon) return;
    mon->mega = (u8)i;
    G6Volatile* v = g6vol(out);
    if (v) v->mega_put = 1;
    g6m_put_form(out, m);
    build_scripts();
    gptr was = fightFloorGetStatus(0, 0, 0x4B, 0);
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    msgctrlSetValue(0xD, GSmsgGetGSchar(MSG(M6M_NAME + i - 1)));
    g6m_announcing = 1;
    run(s6m_change[m->item == G6_ULTRA_ITEM ? 2 : m->primal]);
    g6m_announcing = 0;
    if (!g6m_fx_set(m->primal ? FX_PRIMAL_KYOGRE : FX_MEGA)) g6m_refresh_hud(out);
    fightFloorSetStatus(0, 0, 0x4B, 0, was);
    if (logging()) colo_log("gen6: mega: %08x (#%u) is %s now (types %u/%u, ability %u)\n", out, m->national, m->name, m->types[0], m->types[1], m->ability);
    if (start_ability) g6m_ability_starts(out);
}
/* Mega Evolution: "X's Charizardite X is reacting to Y's Mega Ring!" (Rayquaza: "Y's fervent wish has reached X!"),
 * then the change; its trainer's for the battle */
static void g6m_mega_evolve(gptr out)
{
    u32 i = g6m_can(out);
    G6Volatile* v = g6vol(out);
    if (v) v->mega_wanted = 0;
    if (!i) return;
    gptr trainer = g6m_trainer(out);
    if (g6.nmega_trainers < 4) g6.mega_trainer[g6.nmega_trainers++] = trainer;
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    fightFloorSetStatus(0, 0, 0x56, 0, fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF);
    if (trainer) msgctrlSetValue(0x23, fightTrainerGetNamePtr(trainer));
    if (g6m_entry(i)->item == G6_ULTRA_ITEM) run(g7_say(M7_ULTRA_LIGHT));
    else g6m_say(g6m_entry(i)->item ? M6M_REACTING : M6M_WISH);
    g6m_change(out, i, 1);
}

/* ---- a turn's Mega Evolutions, as its first move starts (colo_gen4_move_starts) ---- */
static void g6m_move_starts(void)
{
    if (!g6m_on() || g6.mega_turn == g4.total_turns + 1) return;
    g6.mega_turn = g4.total_turns + 1;
    /* (only when one does: sorting by speed draws a random number for each tie, which a battle without one mustn't) */
    int any = 0;
    for (int i = 0; i < SLOTS; i++) any |= g6.b[i].out && g6.b[i].mega_wanted;
    if (!any) return;
    gptr order[SLOTS]; int n = speed_order(order);
    gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0), script = fightFloorGetStatus(0, 0, 0x4B, 0);
    for (int i = 0; i < n; i++) {
        G6Volatile* v = g6vol(order[i]);
        if (v && v->mega_wanted) g6m_mega_evolve(order[i]);
    }
    fightFloorSetStatus(0, 0, 0x4B, 0, script);
    (void)attacker;
}

/* ---- coming out: a Mega Evolved or Primal one is in its form again; Groudon and Kyogre with their orbs undergo Primal
 * Reversion; before any ability (colo_gen4_switch_in) ---- */
static void g6m_extreme_check(void);
static void g6m_abilities_appear(gptr* order, int n);
static void g6m_appear(gptr* order, int n)
{
    if (!g6m_on()) return;
    for (int i = 0; i < n; i++) {
        gptr out = order[i];
        G6Volatile* v = g6vol(out);
        const G6Mega* m = g6m_of(out);
        if (!v || !alive(out) || v->mega_put) continue;
        if (m) { v->mega_put = 1; g6m_put_form(out, m); continue; }
        u32 primal = fightOutPokemonIsUseHensinBuff(out) == 1 ? 0 : g6m_form_for(out, 1);
        if (!primal) continue;
        fightFloorSetStatus(0, 0, 0x4B, 0, out);
        g6m_change(out, primal, 0);
        g6m_abilities_appear(&order[i], 1);   /* (its weather at once, before the next one's Primal Reversion) */
    }
    g6m_extreme_check();
}

/* ---- the extreme weathers ---- */
enum { X6_NONE, X6_SUN, X6_RAIN, X6_WIND };
static u32 g6m_extreme_ability(u32 kind) { return kind == X6_SUN ? AB6_DESOLATE_LAND : kind == X6_RAIN ? AB6_PRIMORDIAL_SEA : kind == X6_WIND ? AB6_DELTA_STREAM : 0; }
static u32 g6m_extreme_of(u32 ability) { return ability == AB6_DESOLATE_LAND ? X6_SUN : ability == AB6_PRIMORDIAL_SEA ? X6_RAIN : ability == AB6_DELTA_STREAM ? X6_WIND : X6_NONE; }
/* the game's weather a kind is: the sun or the rain that lasts (an ability's of generation 3, joutai 0x4F and 0x50 in
 * both games), which no turns wear off */
enum { J_LASTING_SUN = 0x4F, J_LASTING_RAIN = 0x50 };
static void g6m_game_weather(u32 kind)
{
    for (u32 w = 0x4F; w <= J_HAIL_MOVE + 3; w++) if (fightFloorCheckWriteJoutaiDataId(0, w) != 2) fightFloorInitJoutaiDataId(0, w);
    g4.weather = 0; g4.weather_extra = 0; g4.hail_lasts = 0;
    if (kind == X6_SUN || kind == X6_RAIN) fightFloorWriteJoutaiDataId(0, kind == X6_SUN ? J_LASTING_SUN : J_LASTING_RAIN, 0);
}
/* one of the three starts (an ability's, as it comes out or changes into a form that has it): another of them is
 * replaced; the same one goes on, its holder this one */
static void g6m_extreme_starts(gptr out, u32 kind)
{
    if (g6.extreme == kind) { g6.extreme_source = out; return; }
    g6.extreme = (u8)kind; g6.extreme_source = out;
    g6m_game_weather(kind);
    fightFloorSetStatus(0, 0, 0x4B, 0, out);
    g6m_say(kind == X6_SUN ? M6M_SUN_START : kind == X6_RAIN ? M6M_RAIN_START : M6M_WIND_START);
    if (logging()) colo_log("gen6: extreme weather %u from %08x\n", kind, out);
}
/* none out has its ability any more: it ends (Showdown's onEnd: another with it holds it on); `leaving` is going */
static void g6m_extreme_ends_unless_held(gptr leaving);
static void g6m_extreme_check(void) { g6m_extreme_ends_unless_held(0); }
static void g6m_switching_out(gptr out) { if (g6.extreme && g6m_on()) g6m_extreme_ends_unless_held(out); }
static void g6m_winds_said(void) { g6m_say(M6M_WIND_WEAKENED); }
static void g6m_extreme_ends_unless_held(gptr leaving)
{
    if (!g6.extreme) return;
    u32 ability = g6m_extreme_ability(g6.extreme);
    for (int i = 0; i < SLOTS; i++) {
        gptr o = g4.b[i].out;
        if (o && o != leaving && fightOutPokemonCheckFightOut(o) == 1 && alive(o) && g6_ability_of(o) == ability) { g6.extreme_source = o; return; }
    }
    u32 kind = g6.extreme;
    g6.extreme = 0; g6.extreme_source = 0;
    g6m_game_weather(X6_NONE);
    g6m_say(kind == X6_SUN ? M6M_SUN_END : kind == X6_RAIN ? M6M_RAIN_END : M6M_WIND_END);
    if (logging()) colo_log("gen6: extreme weather %u ends\n", kind);
}
/* each turn's end: the turn's choices are over */
static void g6m_turn_over(void)
{
    for (int i = 0; i < SLOTS; i++) g6.b[i].mega_wanted = g6.b[i].mega_armed = 0;
}
/* whether the weather is one of these three, as the battle has it (Cloud Nine and Air Lock: none) */
static u32 g6m_extreme_now(void)
{
    if (!g6.extreme) return X6_NONE;
    if (g6.extreme == X6_WIND) return g6_field_has(AB_CLOUD_NINE) || g6_field_has(AB_AIR_LOCK) ? X6_NONE : X6_WIND;
    return weather_now() ? g6.extreme : X6_NONE;
}
/* another weather can't start: a weather ability (the switch-in pass's) or move. 1: it's stopped, said */
static int g6m_weather_blocked(gptr out, int say)
{
    if (!g6.extreme) return 0;
    if (say) { fightFloorSetStatus(0, 0, 0x4B, 0, out); g6m_say(g6.extreme == X6_SUN ? M6M_SUN_BLOCK : g6.extreme == X6_RAIN ? M6M_RAIN_BLOCK : M6M_WIND_BLOCK); }
    return 1;
}
/* a move that can't be used (g6_cant_use): a damaging Water move in the extremely harsh sun, a Fire one in the heavy
 * rain (Showdown's onTryMove), a weather move under any of the three */
enum { N_SUNNY_DAY_ = 241, N_RAIN_DANCE_ = 240, N_SANDSTORM_ = 201, N_HAIL_ = 258 };
static gptr s6m_fails[2], s6m_blocked[3];
static gptr g6m_cant_use(gptr out, u32 move)
{
    if (!g6.extreme || !move) return 0;
    u32 n = g6_national(move) ? g6_national(move) : move;
    u32 kind = g6m_extreme_now(), power = wazaGetStatus(0, move, 7, 0) & 0xFFFF, type = used_type(out, move);
    if (n == N_SUNNY_DAY_ || n == N_RAIN_DANCE_ || n == N_SANDSTORM_ || n == N_HAIL_) { build_scripts(); return s6m_blocked[g6.extreme - X6_SUN]; }
    if (power && ((kind == X6_SUN && type == TYPE_WATER) || (kind == X6_RAIN && type == TYPE_FIRE))) { build_scripts(); return s6m_fails[kind == X6_RAIN]; }
    return 0;
}
static void g6m_build_fail_scripts(void)
{
    /* a Water move evaporates, a Fire move fizzles out: said once it's used, its PP spent, the move over */
    for (int k = 0; k < 2; k++) {
        gptr start = ws_begin();
        ws_announce_move(); ws_consume_pp();
        ws_say(k ? M6M_RAIN_FAIL : M6M_SUN_FAIL);
        ws_jump(S_MOVE_END);
        s6m_fails[k] = ws_end(start);
    }
    /* a weather move under one of them: "not lessened at all!", "no relief", "blow on regardless!" */
    static const u16 said[3] = { M6M_SUN_BLOCK, M6M_RAIN_BLOCK, M6M_WIND_BLOCK };
    for (int k = 0; k < 3; k++) {
        gptr start = ws_begin();
        ws_announce_move(); ws_consume_pp();
        ws_say(said[k]);
        ws_jump(S_MOVE_END);
        s6m_blocked[k] = ws_end(start);
    }
}
/* Delta Stream's winds: a damaging move's matchup with the Flying type of a Flying type is neutral where it was super
 * effective (Showdown's onEffectiveness) */
static u32 g6m_effectiveness(const Battler* d, u32 move, u32 type, u32 e)
{
    if (g6m_extreme_now() != X6_WIND || !e || !(wazaGetStatus(0, move, 7, 0) & 0xFFFF) || !has_type(d, TYPE_FLYING)) return e;
    u32 f = matchup(type, TYPE_FLYING, TYPE_FLYING);
    if (f <= 4) return e;
    g6.winds_weakened = 1;
    return e * 4 / f;
}
/* the extreme weathers' abilities, as a Pokemon comes out (g6_appear) */
static void g6m_abilities_appear(gptr* order, int n)
{
    for (int i = 0; i < n; i++) {
        Volatile* v = vol(order[i]);
        u32 kind = g6m_extreme_of(g6_ability_of(order[i]));
        if (!v || !kind || (v->announced & ANN6_EXTREME) || !alive(order[i])) continue;
        v->announced |= ANN6_EXTREME;
        g6m_extreme_starts(order[i], kind);
    }
}

/* ---- Parental Bond (Mega Kangaskhan's): a damaging move hits twice, the second hit half as hard (Showdown's
 * onPrepareHit and modifyDamage, generation 6's 0.5): not a status move, one that hits more than once of itself,
 * charges first or is Future Sight's (g6_no_bond), one of no power of its own (the fixed-damage moves, which keep one
 * hit here), nor a move at more than one target. The second hit is the port's own script, the game's plain hit from
 * its critical-hit roll on, once the move's first is over (colo_gen4_move_ends): its own damage and added effect,
 * then "Hit 2 times!" ---- */
static gptr s6m_bond, s6m_bond_g6[G6_LAST_MOVE - G6_FIRST_MOVE + 1];
/* `m`: one of generations 5 and 6's moves with added effects of Showdown's data (g6_after_hit's), which its second hit has too */
static void g6m_write_bond(const G6Move* m)
{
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
    ws_apply_effect_with_chance();
    if (m) { g6_writing = m; g6_after_hit(); g6_writing = 0; }
    ws_handle_fainted_battler(B_DEFENDER, 0, 0);
    ws_print_message(MSG(M6M_HIT_TWICE));
    ws_wait_message(0x40);
    ws_end_sequence();
}
static void g6m_build_bond(void)
{
    gptr start = ws_begin();
    g6m_write_bond(0);
    s6m_bond = ws_end(start);
    for (u32 i = 0; i < sizeof g6_moves / sizeof g6_moves[0]; i++) {
        const G6Move* m = &g6_moves[i];
        if (!m->sec[0].chance && !m->sec[1].chance && !m->self_chance && !m->drain_n) continue;
        start = ws_begin();
        g6m_write_bond(m);
        s6m_bond_g6[i] = ws_end(start);
    }
}
static int g6m_bond_skips(u32 national)
{
    for (u32 i = 0; i < sizeof g6_no_bond / sizeof g6_no_bond[0]; i++) if (g6_no_bond[i] == national) return 1;
    return 0;
}
/* the move's first hit is over: its second (1: it was had) */
static int g6m_parental_bond(gptr attacker)
{
    if (!colo_gen4_rules() || g6m_bond_now || !attacker || !alive(attacker) || g6_ability_of(attacker) != AB6_PARENTAL_BOND) return 0;
    gptr defender = fightTargetGetPtrAsNowFightType(0x12, 0);
    u32 move = fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF, power = wazaGetStatus(0, move, 7, 0) & 0xFFFF;
    u32 range = wazaGetStatus(0, move, 5, 0) & 0xFF;
    if (!defender || defender == attacker || !alive(defender) || fightOutPokemonCheckFightOut(defender) != 1) return 0;
    if (power <= 1 || !g4.landed || !g4.dealt || g6m_bond_skips(g6_national(move))) return 0;
    if ((range == 4 || range == 6) && g4.spread_hits > 1) return 0;   /* (its spread hit: Showdown's spreadHit) */
    g6m_bond_now = 1;
    build_scripts();
    if (logging()) colo_log("gen6: Parental Bond: %08x hits %08x again with move %u\n", attacker, defender, move);
    u32 national = g6_national(move);
    gptr own = national >= G6_FIRST_MOVE && national <= G6_LAST_MOVE ? s6m_bond_g6[national - G6_FIRST_MOVE] : 0;
    run(own ? own : s6m_bond);
    g6m_bond_now = 0;
    return 1;
}

/* ---- the choice: the move window's switch, an online player's, the game's trainers' ---- */
/* whether a Pokemon can Mega Evolve this turn (the move window shows its switch) */
int colo_gen6_mega_possible(gptr out) { return g6m_can(out) != 0; }
/* the player's switch for it in the move window: on (1) or off (0); -1 asks */
int colo_gen6_mega_armed(gptr out, int on)
{
    G6Volatile* v = out && g6m_on() ? g6vol(out) : 0;
    if (!v) return 0;
    if (on >= 0) v->mega_armed = on && g6m_can(out) ? 1 : 0;
    return v->mega_armed;
}
/* A trainer's choice for a Pokemon is made (the game's fightOutPokemonCreateFightActionAttackWaza, or another action:
 * colo_online_note_waza, _note_action): it Mega Evolves with its move when its player switched it on, or as the
 * game's trainers do when they can (theirs: `auto_mega`) */
void colo_gen6_mega_chosen(gptr out, int move, int auto_mega)
{
    G6Volatile* v = out && g6m_on() ? g6vol(out) : 0;
    if (!v) return;
    v->mega_wanted = move && (v->mega_armed || auto_mega) && g6m_can(out);
    if (move) v->mega_armed = 0;   /* (XD notes a move's plain action before the move itself: only the move's takes it) */
    if (v->mega_wanted && logging()) colo_log("gen6: mega: %08x will Mega Evolve\n", out);
}
/* the online choice's (host/online.c's m=): which of a trainer's two out want it, and that set from the other side */
int colo_gen6_mega_wanted(gptr out) { G6Volatile* v = out && g6m_on() ? g6vol(out) : 0; return v && v->mega_wanted; }
void colo_gen6_mega_want(gptr out) { G6Volatile* v = out && g6m_on() ? g6vol(out) : 0; if (v && g6m_can(out)) v->mega_wanted = 1; }
/* the move window's switch's words (host/movecategory.c) */
u32 colo_gen6_mega_message(int on) { return MSG((on & 2) ? ((on & 1) ? M6M_PILL_R_ON : M6M_PILL_R) : (on & 1) ? M6M_PILL_ON : M6M_PILL); }   /* (2: with "R: ") */
