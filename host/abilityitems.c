/* The Ability Capsule and Ability Patch, generation 6's and 8's items that change a Pokemon's ability, in both games with
 * generation 6's items (the launcher's items mechanic, host/mechanics.h M_ITEMS, under generation 4's rules or later);
 * the Patch also needs hidden abilities (M_HIDDEN_ABILITIES). Their rows are the port's
 * (host/gen6_items.h, host/gen4.c colo_gen4_item_row); this is where they are bought and used.
 *
 * Bought with Poke Coupons, at the price of the item row's coupons (+8, from host/gen6_items.h), as the shops read every
 * item's, and listed before the shop's berries, or last (colo_ability_goods):
 *   XD (patches/series-xd/701-xd-ability-items.patch): a coupon exchange (a shop of mode 2 to 4, as menuShopMain sends
 *   it to couponProc) opened on one of Mt. Battle's floors (their place name, MT. BATTLE): menuShopOpen tells
 *   colo_xd_shop_opened the floor, as the shop's own screen is a floor of its own after that.
 *   Colosseum (patches/series/701-ability-items.patch, and 850-ability-items-prize-list.patch for its PRIZE LIST): the
 *   Poke Coupon exchange (the shop locations of type 2 to 4,
 *   which menuPokeCouponMain opens: they share one list of goods).
 *
 * Used: the bag's USE asks colo_ability_item_use before the item row's use function (theirs have none), and they are
 * used as the games' evolution stones are: the party to pick a Pokemon from, then "Change ...'s ABILITY to ...?".
 *   The capsule swaps a Pokemon's first ability for its second or back (its ability flag, pokemonSetStatus 0xB7). It
 *   has no effect on a Pokemon whose species has one usual ability, or one with its hidden ability.
 *   The patch gives a Pokemon its species' hidden ability (host/species.c's mark), or takes it back to its usual one.
 *   It has no effect without the hidden abilities mechanic, or on a species without a hidden ability.
 * NO, or B at the party, keeps the item. "It won't have any effect." keeps it too, and a Shadow Pokemon gets the game's
 * own line for one. Neither can be used in battle.
 *
 * The same hooks serve the nature mints (host/mints.c): the bag's USE of another item asks colo_mint_use, and a shop
 * that isn't the coupon exchange colo_shop_goods (the vitamin shop's mints); the bag's party screen and messages
 * below are theirs too (colo_bag_pick, colo_bag_no_effect, colo_bag_tell, colo_bag_close).
 *
 * COLO_ABILITY_ITEMS_LOG=1 logs each shop and use; COLO_TEST_CAPSULE (below, XD) is a test aid. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

enum {
    FIRST_BERRY = 133, LAST_BERRY = 175,   /* the berries (Cheri to Enigma): the items are listed before them */
    ST_SPECIES = 0x6E, ST_ABILITY_FLAG = 0xB7,
    MSG_ARG_NAME = 0x32, MSG_ARG_TEXT = 0x4D,      /* the messages' {32}, a nickname, and {4D}, a text */
#if COLO_XD
    MT_BATTLE_PLACE = 0xDB4,      /* the place name of Mt. Battle's floors (floordata +0x18) */
    MSG_NO_EFFECT = 0xC374, MSG_SHADOW = 0xC371,   /* the bag's "It won't have any effect." and a Shadow Pokemon's */
    POKEMON_MENU = 0x4C,          /* the party screen's window, open while the bag's own messages show */
#else
    MSG_NO_EFFECT = 0x4261, MSG_SHADOW = 0x424C,
#endif
};

extern u32 colo_gen4_ability_item(int patch);
extern u32 colo_gen4_ability_message(u32 which);   /* "Change ...'s ABILITY to ...?" (0), "...'s ABILITY became..." (1) */
extern s32 colo_mint_use(u32 item);              /* host/mints.c: a mint used on a party Pokemon */
extern u16* colo_shop_goods(u16* goods);         /* host/mints.c: the mints at a shop that sells vitamins */
extern u32 colo_species_hidden(u32 species);
extern int colo_pokemon_hidden(gptr pokemon);
extern u32 colo_hidden_ability(gptr pokemon);
extern void colo_pokemon_set_hidden(gptr pokemon, int on);
extern u8 pokemonIsDarkPokemon(gptr pokemon);
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern void pokemonSetStatus(gptr pokemon, u32 species, u32 field, u32 index, u32 value);
extern u32 pokemonGetTokuseiDataId(gptr pokemon);
extern gptr pokemonDataBiosGetPtr(u32 species);
extern u8 pokemonDataBiosGetTokuseiDataId(gptr data, u32 index);
extern gptr pokemonTokuseiDataBiosGetPtr(u32 ability);
extern u32 pokemonTokuseiDataBiosGetName(gptr data);
extern gptr pokemonBiosGetNicknamePtr(gptr pokemon);
extern gptr GSmsgGetGSchar(u32 key);
extern void msgctrlSetValue(u32 slot, u32 value);
extern s32 winMsgOpen(s32 type, u32 message, s32 wait, s32 b);
extern void winMsgClose(s32 flag);
extern s8 menuSubOpenYesNo(u8 type, s16 x, s16 y, s32 initial);
#if COLO_XD
extern u32 GSfloorGetCurrent(void);
extern u32 floorGetPlaceName(u32 floor);
extern u8 fightIsFight(void);
extern s32 menuPocket2OpenPokemonMenu(u32 item, s32 use);
extern void menuPocket2GetTemochiPokemon(s32 slot, gptr pokemon, gptr fight_pokemon);
extern void menuPocket2ClosePokemonMenu(s32 slot);
extern u8 menuOffScreenSetPriority(u8 value);
extern s8 winMsgCheck(void);
extern gptr windowSearchID(s32 id);
extern void GSthreadSwitch(void);
extern u8 GSsndPlayNow(u32 id);
#else
extern s32 itemUseOpenPartyMenu(s32 item, s32 use);
extern void itemUseGetTargetPokemon(s32 slot, gptr pokemon, gptr fight_pokemon);
extern void itemUseClosePartyMenu(s32 slot);
#endif

/* the bag's party screen: opened for an item (the slot picked, or < 0), the Pokemon in a slot, and closing it */
static s32 open_party(u32 item)
{
#if COLO_XD
    return menuPocket2OpenPokemonMenu(item, 1);
#else
    return itemUseOpenPartyMenu((s32)item, 1);
#endif
}
static void get_target(s32 slot, gptr out)
{
#if COLO_XD
    menuPocket2GetTemochiPokemon(slot, out, out + 4);
#else
    itemUseGetTargetPokemon(slot, out, out + 4);
#endif
}
static void close_party(s32 slot)
{
#if COLO_XD
    menuOffScreenSetPriority(0);
    menuPocket2ClosePokemonMenu(slot);
#else
    itemUseClosePartyMenu(slot);
#endif
}

/* which of the two the item is: 0 the capsule, 1 the patch, -1 neither (or they are off) */
static int which_item(u32 item)
{
    for (int patch = 0; patch < 2; patch++)
        if (item && item == colo_gen4_ability_item(patch)) return patch;
    return -1;
}

static int logging(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_ABILITY_ITEMS_LOG"); on = e && *e && strcmp(e, "0"); }
    return on;
}

/* ---- the coupon exchange ---- */

#if COLO_XD
static int at_mt_battle;   /* the shop being opened was opened on one of Mt. Battle's floors */

void colo_xd_shop_opened(s32 shop)
{
    const u32 floor = GSfloorGetCurrent();
    at_mt_battle = floorGetPlaceName(floor) == MT_BATTLE_PLACE;
    if (logging()) colo_log("ability items: shop %d opened on floor 0x%x%s\n", shop, floor, at_mt_battle ? " (Mt. Battle)" : "");
}
#endif

/* A shop's goods (n items, then 0) with m items added at index at, in low memory, which is never freed: the list is kept for
 * the next time, grown if one is longer (one shop is open at a time). host/mints.c's too. */
u16* colo_goods_insert(gptr goods, u32 n, u32 at, const u16* add, u32 m)
{
    static gptr list;
    static u32 room;
    if (n + m + 1 > room) {
        room = n + m + 1;
        list = colo_low_alloc(room * 2);
    }
    memcpy(G(list), G(goods), at * 2);
    for (u32 i = 0; i < m; i++) wr16(list + (at + i) * 2, add[i]);
    memcpy(G(list + (at + m) * 2), G(goods + at * 2), (n - at) * 2);
    wr16(list + (n + m) * 2, 0);
    return G(list);
}

/* a shop's goods (u16 items, 0 after the last), the items added when it is the coupon exchange (a shop of mode 2 to 4,
 * on Mt. Battle in XD): before the first berry (the exchange's last prizes), or at the end; another shop's are
 * colo_shop_goods' (the mints at the vitamin shop) */
u16* colo_ability_goods(u32 mode, u16* goods_p)
{
    const gptr goods = GA(goods_p);
    mode &= 0xFF;
    if (mode < 2 || mode > 4) return colo_shop_goods(goods_p);
#if COLO_XD
    if (!at_mt_battle) return goods_p;
#endif
    u16 add[2];
    u32 adds = 0;
    for (int patch = 0; patch < 2; patch++)
        if ((add[adds] = (u16)colo_gen4_ability_item(patch))) adds++;
    if (!adds) return goods_p;
    u32 n = 0, at = ~0u;
    for (u16 it; (it = rd16(goods + n * 2)); n++) {
        if (it == add[0]) return goods_p;
        if (at == ~0u && it >= FIRST_BERRY && it <= LAST_BERRY) at = n;
    }
    if (at == ~0u) at = n;
    if (logging()) colo_log("ability items: a shop of mode %u lists %u of them at %u of its %u goods\n", mode, adds, at, n);
    return colo_goods_insert(goods, n, at, add, adds);
}

/* ---- using them ---- */

/* a message in the bag, as its own: XD's over the party screen while that is open (menuUseItem.cpp dispMsg),
 * Colosseum's as its evolution stones' (itemFieldUseEvolutionStone) */
static void say(u32 message)
{
#if COLO_XD
    if (message == MSG_SHADOW) GSsndPlayNow(0x13);
    if (!windowSearchID(POKEMON_MENU)) {
        winMsgOpen(2, message, 1, 0);
    } else {
        winMsgOpen(2, message, 0, 0);
        do { menuOffScreenSetPriority(0); GSthreadSwitch(); } while (winMsgCheck() != 0);
    }
#else
    winMsgOpen(2, message, 1, 0);
#endif
    winMsgClose(1);
}

void colo_bag_no_effect(void) { say(MSG_NO_EFFECT); }
/* a message naming a Pokemon ({32}: its nickname) and a text ({4D}: a GSchar text) */
void colo_bag_tell(u32 message, gptr pokemon, gptr text)
{
    msgctrlSetValue(MSG_ARG_NAME, pokemonBiosGetNicknamePtr(pokemon));
    msgctrlSetValue(MSG_ARG_TEXT, text);
    say(message);
}

/* the bag's party screen, opened for the item: the Pokemon picked, 0 for none (B, or a Shadow Pokemon, told the game's
 * line for one); *slot is the slot to close (colo_bag_close) */
gptr colo_bag_pick(u32 item, s32* slot)
{
    static gptr picked;   /* (game memory: the party screen's answer) */
    if (!picked) picked = colo_low_alloc(8);
    *slot = open_party(item);
    if (*slot < 0) return 0;
    get_target(*slot, picked);
    const gptr pokemon = rd32(picked);
    if (pokemon && pokemonIsDarkPokemon(pokemon)) { say(MSG_SHADOW); return 0; }
    return pokemon;
}
void colo_bag_close(s32 slot) { close_party(slot); }

typedef struct { u32 ability, flag, hidden; } Change;

/* what the item would make of the Pokemon's ability, 0 when it would have no effect */
static int change_of(int patch, gptr pokemon, Change* c)
{
    const u32 species = pokemonGetStatus(pokemon, 0, ST_SPECIES, 0) & 0xFFFF, now = pokemonGetTokuseiDataId(pokemon) & 0xFFFF;
    const u32 hidden = colo_species_hidden(species), flag = pokemonGetStatus(pokemon, 0, ST_ABILITY_FLAG, 0) == 1;
    const int has_hidden = colo_hidden_ability(pokemon) != 0;
    const gptr data = pokemonDataBiosGetPtr(species);
    if (!data) return 0;
    const u32 usual[2] = { pokemonDataBiosGetTokuseiDataId(data, 0), pokemonDataBiosGetTokuseiDataId(data, 1) };
    if (!patch) {   /* the capsule: the other usual one */
        if (has_hidden) return 0;
        *c = (Change){ usual[!flag], !flag, 0 };
    } else if (has_hidden) {   /* the patch, back from the hidden one: the usual one its flag gives (Colosseum's mark was its flag: the first) */
        const u32 back = COLO_XD ? flag : 0;
        *c = (Change){ usual[back], back, 0 };
    } else {
        if (!hidden) return 0;
        *c = (Change){ hidden, flag, 1 };
    }
    return c->ability && c->ability != now;
}

static u32 ability_name(u32 ability) { return pokemonTokuseiDataBiosGetName(pokemonTokuseiDataBiosGetPtr(ability)); }

/* The capsule or patch used on a party Pokemon (the bag's USE asks first): as a use function answers, 0 when it was used
 * (*out the count to take from the bag), 1 when not; -1 for another item, which the game uses */
s32 colo_ability_item_use(u32 item, int* out_p)
{
    const gptr out = GA(out_p);
    item &= 0xFFFF;
#if COLO_XD
    if (fightIsFight()) return -1;
#endif
    const int patch = which_item(item);
    if (patch < 0) {   /* (a mint, or the game's own item) */
        const s32 used = colo_mint_use(item);
        if (used >= 0) wr32(out, used == 0);
        return used;
    }
    wr32(out, 0);

    s32 slot;
    const gptr pokemon = colo_bag_pick(item, &slot);
    Change c;
    const int can = pokemon && change_of(patch, pokemon, &c);
    if (pokemon && !can) colo_bag_no_effect();
    colo_bag_close(slot);
    if (!can) return 1;

    const gptr nickname = pokemonBiosGetNicknamePtr(pokemon), name = GSmsgGetGSchar(ability_name(c.ability));
    msgctrlSetValue(MSG_ARG_NAME, nickname);
    msgctrlSetValue(MSG_ARG_TEXT, name);
    winMsgOpen(2, colo_gen4_ability_message(0), 1, 0);
    const s8 no = menuSubOpenYesNo(0, -1, -1, 0);
    winMsgClose(1);
    if (no) return 1;

    if (!c.hidden) pokemonSetStatus(pokemon, 0, ST_ABILITY_FLAG, 0, c.flag);
    colo_pokemon_set_hidden(pokemon, (int)c.hidden);
    if (logging())
        colo_log("ability items: %s on party %d: its ability is now %u (flag %u, hidden %d)\n", patch ? "patch" : "capsule", slot,
                 pokemonGetTokuseiDataId(pokemon) & 0xFFFF, pokemonGetStatus(pokemon, 0, ST_ABILITY_FLAG, 0), colo_pokemon_hidden(pokemon));
    colo_bag_tell(colo_gen4_ability_message(1), pokemon, name);
    wr32(out, 1);
    return 0;
}

/* ---- test aid ---- */

#if COLO_XD
/* COLO_TEST_CAPSULE=read[:shop] (host/xd/warp.c, from the field, with the retrace count as `read`): once, puts a capsule and
 * a patch in the bag and opens that shop (menuShopOpen, as a script's 0x27 does): shop 11 is the one Mt. Battle's clerk
 * opens (mode 4) */
void colo_capsule_test(u32 reads)
{
    static int done;
    const char* e = done ? 0 : getenv("COLO_TEST_CAPSULE");
    if (!e || reads < (u32)atoi(e)) return;
    extern s32 heroItemAddItemDataId(gptr hero, u32 item, u32 count, s32 slot);
    extern void menuShopOpen(s32 shop);
    done = 1;
    for (int patch = 0; patch < 2; patch++) {
        const u32 item = colo_gen4_ability_item(patch);
        colo_log("capsule test: item %u, added %d, floor 0x%x\n", item, item ? heroItemAddItemDataId(0, item, 1, -1) : -1, GSfloorGetCurrent());
    }
    const char* shop = strchr(e, ':');
    if (shop) menuShopOpen(atoi(shop + 1));
}
#endif
