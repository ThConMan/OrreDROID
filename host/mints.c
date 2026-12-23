/* The nature mints, Sword and Shield's 21 items that each give a Pokemon one nature, in both games under any rules. They
 * are sold, and using one works, with the launcher's Mints switch (COLO_MINTS=1; the launcher sets it unless the player
 * turns the switch off). Without it they are still items that do nothing, so the bag keeps the ones it has, and two
 * players' games agree on a held one whatever each has the switch at. Their rows
 * are the port's (host/gen6_items.h G6_MINT_LIST, after the Ability Capsule's and Patch's; host/gen4.c gives them under
 * generation 3's rules too), priced as a vitamin is (HP UP's 9800). They go through the Ability Capsule's hooks (host/abilityitems.c:
 * patches/series/701-ability-items.patch, series-xd/701-xd-ability-items):
 *   - Bought: the shop that sells vitamins sells them after its vitamins (colo_shop_goods): Agate Village's in
 *     Colosseum, Phenac City's in XD (no other shop has vitamins).
 *   - Used: the bag's USE asks colo_ability_item_use, which asks colo_mint_use for an item that is neither ability item.
 *
 * Used: the party to pick a Pokemon from. The mint's nature is kept apart from the personality, which stays as it was
 * (its size, gender, shininess, Unown letter and Wurmple's evolution all come from it): in a field neither game uses
 * (MINT_AT, the main block's spare u16 the GBA games' Pokemon have too, which only a GBA trade copies), as 'M' then the
 * nature. Each game's nature lookup asks colo_pokemon_nature, which gives that one (patches/series/702-mint-nature.patch:
 * pokemonGetStatus's 0xBF; series-xd/702-xd-mint-nature.patch: _pokemonGetSeikaku, pokemon_GetSeikaku and
 * Pokemon::getSeikaku), so its stats (made again: pokemonResetBasisStatus), summary and purification all have it. Then
 * the mint is used up: "...'s nature became ...!". A Pokemon that has the mint's nature already is told the game's "It
 * won't have any effect.", and a Shadow Pokemon the game's line for one; either keeps the mint. A new Pokemon has no
 * mint's nature (colo_mint_forget, from host/species.c colo_new_pokemon: neither game's pokemonInit clears the field).
 * An online battle needs nothing here: the launcher sends a Pokemon with a mint's nature as one whose personality gives
 * that nature (its src/battle-personality.js).
 *
 * COLO_MINTS_LOG=1 logs each use, and each shop the mints are added to. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

enum { ST_PERSONALITY = 0x6F, ST_NATURE = 0xBF, NATURES = 25, MINTS = 21, MINT_MARK = 'M' };
#if COLO_XD
enum { MINT_AT = 0x0A };    /* Pokemon::amari */
#else
enum { MINT_AT = 0xD4 };    /* PokemonBios::amari */
#endif

extern s32 colo_gen4_mint_nature(u32 item);   /* host/gen4.c: the nature a mint gives, -1 for another item */
extern u32 colo_gen4_mint_message(void);       /* "...'s nature became ...!" */
extern u32 colo_gen4_mint_items(u16* out, u32 room);   /* the mints, into out: how many */
extern u16* colo_goods_insert(gptr goods, u32 n, u32 at, const u16* add, u32 m);   /* host/abilityitems.c: a shop's list */
extern gptr colo_bag_pick(u32 item, s32* slot);   /* and the bag's party screen and messages */
extern void colo_bag_close(s32 slot);
extern void colo_bag_tell(u32 message, gptr pokemon, gptr text);
extern void colo_bag_no_effect(void);
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern void pokemonResetBasisStatus(gptr pokemon);
extern gptr pokemonSeikakuDataBiosGetPtr(u32 nature);
extern u32 pokemonSeikakuDataBiosGetName(gptr data);
extern gptr GSmsgGetGSchar(u32 key);

/* Whether the player has the mints (the launcher's Mints switch) */
static int mints_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_MINTS"); on = e && *e && strcmp(e, "0"); }
    return on;
}

static int logging(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_MINTS_LOG"); on = e && *e && strcmp(e, "0"); }
    return on;
}

/* ---- the vitamin shop ---- */

enum { HP_UP = 63, CALCIUM = 67, ZINC = 70 };   /* the vitamins: HP UP to CALCIUM, and ZINC */

static int vitamin(u32 item) { return (item >= HP_UP && item <= CALCIUM) || item == ZINC; }

/* A shop's goods (u16 items, 0 after the last), from its own list: the mints added after the last vitamin of a shop that
 * sells vitamins (Agate Village's; XD's Phenac City's, shop 2), in their table's order (host/abilityitems.c
 * colo_ability_goods asks, for a shop that isn't the coupon exchange) */
u16* colo_shop_goods(u16* goods_p)
{
    if (!mints_on()) return goods_p;
    const gptr goods = GA(goods_p);
    u32 n = 0, at = ~0u;
    for (u16 it; (it = rd16(goods + n * 2)); n++) {
        if (colo_gen4_mint_nature(it) >= 0) return goods_p;   /* (listed already) */
        if (vitamin(it)) at = n + 1;
    }
    if (at == ~0u) return goods_p;
    u16 mints[MINTS];
    const u32 m = colo_gen4_mint_items(mints, MINTS);
    if (logging()) colo_log("mints: a shop lists %u mints at %u of its %u goods\n", m, at, n);
    return colo_goods_insert(goods, n, at, mints, m);
}

/* ---- the nature it gives ---- */

/* A Pokemon's nature: the one a mint gave it, else `natural`, its personality's (each game's nature lookup asks) */
u32 colo_pokemon_nature(void* pokemon_p, u32 natural)
{
    const gptr pokemon = GA(pokemon_p);
    const u32 mark = pokemon ? rd16(pokemon + MINT_AT) : 0;
    return mark >> 8 == MINT_MARK && (mark & 0xFF) < NATURES ? mark & 0xFF : natural;
}

/* a new Pokemon: no mint's nature (host/species.c colo_new_pokemon) */
void colo_mint_forget(gptr pokemon)
{
    if (pokemon && rd16(pokemon + MINT_AT) >> 8 == MINT_MARK) wr16(pokemon + MINT_AT, 0);
}

/* ---- using one ---- */

/* A mint used on a party Pokemon (host/abilityitems.c colo_ability_item_use asks): 0 when it was used (one to take from
 * the bag), 1 when not; -1 for an item that isn't a mint */
s32 colo_mint_use(u32 item)
{
    const s32 nature = colo_gen4_mint_nature(item);
    if (nature < 0) return -1;
    if (!mints_on()) { colo_bag_no_effect(); return 1; }
    s32 slot;
    const gptr pokemon = colo_bag_pick(item, &slot);
    const u32 old = pokemon ? pokemonGetStatus(pokemon, 0, ST_NATURE, 0) : 0;
    const int used = pokemon && old != (u32)nature;
    if (pokemon && !used) colo_bag_no_effect();
    colo_bag_close(slot);
    if (!used) return 1;

    wr16(pokemon + MINT_AT, (u16)(MINT_MARK << 8 | nature));
    pokemonResetBasisStatus(pokemon);
    if (logging()) colo_log("mints: item %u: party %d's nature %u is now %u (personality %08x kept)\n", item, slot, old,
                            (u32)nature, pokemonGetStatus(pokemon, 0, ST_PERSONALITY, 0));
    colo_bag_tell(colo_gen4_mint_message(), pokemon, GSmsgGetGSchar(pokemonSeikakuDataBiosGetName(pokemonSeikakuDataBiosGetPtr((u32)nature))));
    return 0;
}
