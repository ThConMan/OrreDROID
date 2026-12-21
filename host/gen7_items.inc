/* ---- generation 7's held items (host/gen7_items.h: 0x2F8 to 0x30F, after the Z-Crystals), for both games ----
 * Included by host/gen4.c after host/gen7_abilities.inc, with generation 7's items mechanic (M_GEN7_ITEMS). What each
 * does is Pokemon Showdown's generation 7 (data/items.ts):
 *   - the Seeds: the Defense (Electric, Grassy) or Sp. Def (Psychic, Misty) of their holder up one, used up, as soon as
 *     their terrain is on the field with it there (onStart, onTerrainChange);
 *   - Terrain Extender: a terrain its holder starts, by a move or a Surge, lasts 8 turns, not 5;
 *   - Protective Pads: its holder's contact moves set off nothing that answers contact (Rough Skin, Rocky Helmet,
 *     Static, the shields...), as Long Reach's (checkMoveMakesContact); Tough Claws and Fluffy still count the contact;
 *   - Adrenaline Orb: its holder's Speed up one when Intimidate lowers its Attack, used up;
 *   - the Memories: Multi-Attack their type (host/gen7_moves.inc), Silvally with RKS System their type, both its types
 *     (colo_gen4_type), and its look (host/pokemonlook.c).
 * Generation 7's changes to older items under the same mechanic: the Soul Dew powers Latios's and Latias's Psychic and
 * Dragon moves by a fifth, in place of their Sp. Atk and Sp. Def by half (calc6). */

static int g7i_on(void) { return colo_gen4_rules() && colo_mechanic(M_GEN7_ITEMS); }
static int g7i_holds(gptr out, u32 hold)
{
    if (!out || !g7i_on() || colo_gen4_item_suppressed(out)) return 0;
    const G4Item* it = g4_item(fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF);
    return it && it->hold == hold;
}

static int g7i_terrain_extender(gptr out) { return g7i_holds(out, G7_HOLD_TERRAIN_EXTENDER); }
static int g7i_pads(gptr out) { return g7i_holds(out, G7_HOLD_PROTECTIVE_PADS); }

/* ---- the Seeds: each Pokemon out holding the Seed of the terrain there is ---- */
static void g7i_seeds(void)
{
    static const struct { u8 terrain; u8 hold; u8 stat; } seeds[] = {
        { G6_TERRAIN_ELECTRIC, G7_HOLD_ELECTRIC_SEED, 2 }, { G6_TERRAIN_PSYCHIC, G7_HOLD_PSYCHIC_SEED, 5 },
        { G6_TERRAIN_MISTY, G7_HOLD_MISTY_SEED, 5 }, { G6_TERRAIN_GRASSY, G7_HOLD_GRASSY_SEED, 2 } };
    if (!g7i_on() || !g6.terrain) return;
    for (int j = 0; j < SLOTS; j++) {
        gptr out = g4.b[j].out;
        if (!out || !alive(out) || fightOutPokemonCheckFightOut(out) != 1) continue;
        for (u32 k = 0; k < sizeof seeds / sizeof seeds[0]; k++) {
            if (seeds[k].terrain != g6.terrain || !g7i_holds(out, seeds[k].hold)) continue;
            build_scripts();
            g6i_raise(out, seeds[k].stat);
            break;
        }
    }
}

/* ---- Adrenaline Orb: Intimidate (by `from`) lowered a foe's Attack: `before` its foes' Attack stages before it ---- */
static void g7i_intimidated(gptr from, const u8* before, gptr* foes, int n)
{
    if (!g7i_on()) return;
    (void)from;
    for (int i = 0; i < n; i++) {
        if (i == 1 && foes[1] == foes[0]) break;
        gptr out = foes[i];
        if (!out || !alive(out) || !g7i_holds(out, G7_HOLD_ADRENALINE_ORB)) continue;
        if ((pokemonGetStatus(out, 0, 0xE6, 0) & 0xFF) >= before[i]) continue;   /* (its Attack didn't fall) */
        build_scripts();
        g6i_raise(out, 3);
    }
}

/* ---- the Memories ---- */
/* the type a Memory is (the game's numbers), TYPE_NONE for another item. item: the table's number (Colosseum's) */
static u32 g7i_memory_of(u32 item)
{
    const G4Item* it = item ? g4_item(item & 0xFFFF) : 0;
    return it && it->hold == G7_HOLD_MEMORY ? it->param : TYPE_NONE;
}
/* Multi-Attack's type: its user's Memory's (any holder's: Showdown's runEvent('Memory')) */
static u32 g7_memory_type(gptr out)
{
    if (!out || !g7i_on() || colo_gen4_item_suppressed(out)) return TYPE_NONE;
    return g7i_memory_of(fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF);
}
/* Silvally's type by RKS System: its Memory's, even under Klutz or Embargo (its forme is the item's: forcedForme) */
static u32 g7i_rks_type(gptr out)
{
    if (!out || !g7i_on() || (figthOutPokemonGetPokemonDataId(out) & 0xFFFF) != SP_SILVALLY) return TYPE_NONE;
    if ((pokemonGetStatus(out, 0, 0x100, 0) & 0xFFFF) != AB7_RKS_SYSTEM) return TYPE_NONE;
    return g7i_memory_of(fightOutPokemonGetSoubiItemDataId(out) & 0xFFFF);
}
/* The type a Memory makes Silvally look (TYPE_NONE another item), for host/pokemonlook.c. item: the game's number */
u32 colo_gen7_memory_type(u32 item)
{
    return g7i_memory_of(item);   /* (g4_item takes XD's numbers as its own) */
}

/* ---- the Soul Dew under generation 7's rules: Latios's and Latias's Psychic and Dragon moves by a fifth ---- */
static u32 g7i_power(const Battler* a, u32 type)
{
    if (g7i_on() && a->hold == G4_LATI_SPECIAL && (a->species == SP_LATIOS || a->species == SP_LATIAS) && (type == TYPE_PSYCHIC || type == TYPE_DRAGON))
        return 4915;
    return 4096;
}
