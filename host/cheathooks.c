/* Colosseum's side of the cheats (host/cheats.c has the menu's rows; host/xd/cheathooks.c is XD's), and the F8 warp
 * menu's list of places.
 *
 * Battles work on copies of the party (the fight Pokemon's 0xCC), which fightActionFlowSyuuryouPost copies back when
 * the battle ends, so a battle cheat changes the copy and the party's own Pokemon are left to the field.
 *   - Infinite HP and One-Hit KO: every HP change of a battle goes through wsCmd0B, which hands the change to
 *     colo_gen4_resist_berry_hit (host/gen4.c), which asks colo_cheat_battle_damage. Infinite HP keeps a loss off the
 *     player's Pokemon (a hit, recoil, poison, weather); One-Hit KO makes a hit of the player's on another's Pokemon
 *     take all of its HP (a hit: the defender losing HP to the attacker, not at the end of a turn, not recoil). A
 *     Substitute takes the hit before this.
 *   - Infinite PP: wsCmd03 spends the attacker's PP (Pressure's too); a player's attacker keeps what it had.
 *   - Out of battle, Infinite HP keeps poison from taking the party's HP as they walk (pokemonBiosSetHp).
 *   - Money Multiplier scales the prize factor of the trainer's kind (fightTrainerKindDataBiosGetSyoukinBairitu, read
 *     only by wsCmd5D), so the "got $" message says what is added.
 *   - Fast Purification scales each drop of a heart gauge (pokemonAddDpFormPokemonDpFilterId: battles, walking,
 *     the day care, Call, scents).
 *   - Always Snag, Snag Any Pokemon, EXP Multiplier, Walk Speed and Shiny Shadow Pokemon are asked by the game's code
 *     (patches/series/180-cheats.patch).
 *   - Heal Party heals as a Pokemon Center does (pokemonAllKaihuku on each of the party) when the player is next free
 *     to walk (heroMoveMain, the field script's native for the walking player).
 *
 * The warp menu lists the field floors (kind 1) of the floor table by their place names, and warps with floorLink to
 * a floor's first position, as the player is free to walk. COLO_WARP_LOG=1 logs the list. */
#include "colo.h"
#include "cheats.h"
#include "port_include/port_warp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern void pokemonSetStatus(gptr pokemon, u32 species, u32 field, u32 index, u32 value);
extern gptr savedataGetStatus(u32 index, u32 type);
extern u32 heroGetStatus(gptr hero, u32 field, u32 index);
extern gptr heroBiosGetPokemonPtr(gptr hero, u16 index);
extern u8 pokemonCheckValid(gptr pokemon);
extern void pokemonAllKaihuku(gptr pokemon);
extern u8 fightIsBattleActive(void);
extern u8 fightOutPokemonIsGcHeroFightOutPokemon(gptr out);
extern gptr fightTargetGetPtrAsNowFightType(u32 kind, u32 index);
extern gptr fightOutPokemonGetPokemonPtr(gptr out);
extern u8 darkPokemonCheckFlag12(u16 id);
extern u8 darkPokemonCheckFlag14(u16 id);
extern u8 darkPokemonCheckFlag16(u16 id);
extern void darkPokemonSaveSet8(u16 id, u32 value);
extern u8 dbgMenuIsOpen(void);
extern u8 menuIsCheck(u32 menu);
extern s32 GSscene_GetMode(void);
extern u8 peopleTestFlagsByID(u32 group, u32 index, u32 mask);
extern u32 floorDataBiosGetFloorKind(gptr floor);
extern gptr floorDataBiosGetCurrentPtr(void);
extern u32 floorDataBiosGetPlaceName(gptr floor);
extern gptr GSmsgGetGSchar(u32 key);
extern void floorLink(u32 floor, s32 position);

#define HERO_MOVE 0x80426BD0u     /* lbl_80426BD0, HeroMoveWork (game/hero_move.h) */
#define FLOOR_COUNT 0x80478FB8u   /* points to the floor table's header (+0 the number of floors) */
#define FLOOR_TABLE 0x80478FBCu   /* points to its 0x4C-byte entries */
#define FLOOR_SIZE 0x4C

static u32 player_id(void)
{
    gptr hero = savedataGetStatus(0, 2);
    return hero ? heroGetStatus(hero, 2, 0) : 0;
}

/* --- battles --- */

s32 colo_cheat_battle_damage(gptr target, u32 battler, s32 damage, u32 flags)
{
    if (damage <= 0 || !target) return damage;
    const int mine = fightOutPokemonIsGcHeroFightOutPokemon(target) == 1;
    if (mine && colo_cheat(CHEAT_HP)) {
        if (colo_cheats_logging()) colo_log("cheats: Infinite HP kept %d HP\n", (int)damage);
        return 0;
    }
    if (!mine && battler == 0x12 && !(flags & 0x20) && !(flags & 0x100000) && colo_cheat(CHEAT_OHKO)) {
        gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
        if (attacker && attacker != target && fightOutPokemonIsGcHeroFightOutPokemon(attacker) == 1) {
            s32 hp = (s32)(pokemonGetStatus(fightOutPokemonGetPokemonPtr(target), 0, 0x83, 0) & 0xFFFF);
            if (hp > damage) {
                if (colo_cheats_logging()) colo_log("cheats: One-Hit KO, %d damage made %d\n", (int)damage, (int)hp);
                return hp;
            }
        }
    }
    return damage;
}

extern void __real_wsCmd03(void);
void __wrap_wsCmd03(void)
{
    gptr attacker = colo_cheat(CHEAT_PP) ? fightTargetGetPtrAsNowFightType(0x11, 0) : 0;
    gptr pokemon = attacker && fightOutPokemonIsGcHeroFightOutPokemon(attacker) == 1 ? fightOutPokemonGetPokemonPtr(attacker) : 0;
    u32 pp[4];
    for (int i = 0; pokemon && i < 4; i++) pp[i] = pokemonGetStatus(pokemon, 0, 0x80, i) & 0xFF;
    __real_wsCmd03();
    for (int i = 0; pokemon && i < 4; i++)
        if ((pokemonGetStatus(pokemon, 0, 0x80, i) & 0xFF) < pp[i]) {
            pokemonSetStatus(pokemon, 0, 0x80, i, pp[i]);
            if (colo_cheats_logging()) colo_log("cheats: Infinite PP kept move %d at %u PP\n", i, pp[i]);
        }
}

static int party_pokemon(gptr p)
{
    gptr hero = savedataGetStatus(0, 2);
    for (int i = 0; hero && p && i < 6; i++)
        if (heroBiosGetPokemonPtr(hero, (u16)i) == p) return 1;
    return 0;
}

extern void __real_pokemonBiosSetHp(gptr pokemon, u16 hp);
void __wrap_pokemonBiosSetHp(gptr pokemon, u16 hp)
{
    if (pokemon && colo_cheat(CHEAT_HP) && !fightIsBattleActive() && party_pokemon(pokemon)) {
        u16 now = (u16)pokemonGetStatus(pokemon, 0, 0x83, 0);
        if (hp < now) return;
    }
    __real_pokemonBiosSetHp(pokemon, hp);
}

extern u16 __real_fightTrainerKindDataBiosGetSyoukinBairitu(gptr kind);
u16 __wrap_fightTrainerKindDataBiosGetSyoukinBairitu(gptr kind)
{
    u32 factor = __real_fightTrainerKindDataBiosGetSyoukinBairitu(kind), times = (u32)colo_cheat_times(CHEAT_MONEY);
    if (times > 1 && colo_cheats_logging()) colo_log("cheats: prize factor %u x%u\n", factor, times);
    factor *= times;
    return (u16)(factor > 0xFFFF ? 0xFFFF : factor);
}

extern void __real_pokemonAddDpFormPokemonDpFilterId(gptr pokemon, u16 item, u16 filter);
void __wrap_pokemonAddDpFormPokemonDpFilterId(gptr pokemon, u16 item, u16 filter)
{
    const u32 times = pokemon ? (u32)colo_cheat_times(CHEAT_PURIFY) : 1;
    const s32 before = times > 1 ? (s32)pokemonGetStatus(pokemon, 0, 0xC5, 0) : 0;
    __real_pokemonAddDpFormPokemonDpFilterId(pokemon, item, filter);
    if (times <= 1) return;
    const s32 after = (s32)pokemonGetStatus(pokemon, 0, 0xC5, 0);
    if (after >= before) return;
    s32 scaled = before - (before - after) * (s32)times;
    if (scaled < 0) scaled = 0;
    pokemonSetStatus(pokemon, 0, 0xC5, 0, (u32)scaled);
    if (colo_cheats_logging()) colo_log("cheats: heart gauge %d to %d, not %d (filter %u)\n", (int)before, (int)scaled, (int)after, filter);
}

/* --- asked by patches/series/180-cheats.patch --- */

int colo_cheat_always_snag(void) { return colo_cheat(CHEAT_SNAG) != 0; }
int colo_cheat_snag_any(void) { return colo_cheat(CHEAT_SNAG_ANY) != 0; }
u32 colo_cheat_exp_times(void) { return (u32)colo_cheat_times(CHEAT_EXP); }

/* a Shadow Pokemon's personality as its trainer's team is made: the first time it is met, shiny or not at the set odds;
 * shiny for the player under the cheat, unless it has been snagged or purified; one met before is changed in its record
 * too, as the first meeting's is saved after this */
u32 colo_cheat_shadow_personality(u16 dark, u32 rnd)
{
    /* first met (its personality is saved after this): shiny for the player at COLO_SHINY_ODDS (host/shiny.c), as it can be
     * once snagged */
    extern u32 colo_shiny_odds(u32 id, u32 rnd, const char* what);
    if (dark && !darkPokemonCheckFlag16(dark)) rnd = colo_shiny_odds(player_id(), rnd, "Shadow Pokemon, first met");
    if (!dark || !colo_cheat(CHEAT_SHINY) || darkPokemonCheckFlag12(dark) || darkPokemonCheckFlag14(dark)) return rnd;
    const u32 id = player_id();
    const u32 shiny = colo_cheat_shiny_personality(id, rnd);
    if (shiny == rnd) return rnd;
    if (darkPokemonCheckFlag16(dark)) darkPokemonSaveSet8(dark, shiny);
    if (colo_cheats_logging()) colo_log("cheats: Shadow Pokemon %u personality %08x made %08x (player %08x)\n", dark, rnd, shiny, id);
    return shiny;
}

/* --- the field --- */

/* the player is free to walk: heroMoveMain's own early returns, and on a field floor out of battle */
static int free_to_walk(void)
{
    if (dbgMenuIsOpen() || menuIsCheck(0xCA) || GSscene_GetMode() == 6 || fightIsBattleActive()) return 0;
    if ((s32)rd32(HERO_MOVE + 0x188) > 0 || rd32(HERO_MOVE + 0x18C)) return 0;   /* lockFrame, autoEvent */
    const s32 leader = (s32)rd32(HERO_MOVE);
    if (leader < 0 || leader > 1 || peopleTestFlagsByID(0, 100 + (u32)leader, 0x80000000)) return 0;   /* in an event */
    gptr floor = floorDataBiosGetCurrentPtr();
    return floor && floorDataBiosGetFloorKind(floor) == 1;
}
int colo_field_free_to_walk(void) { return free_to_walk(); }   /* host/follower.c */

void colo_cheats_heal_party(void)
{
    gptr hero = savedataGetStatus(0, 2);
    for (int i = 0; hero && i < 6; i++) {
        gptr p = heroBiosGetPokemonPtr(hero, (u16)i);
        if (!p || !pokemonCheckValid(p)) continue;
        const u32 hp = pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF;
        pokemonAllKaihuku(p);
        if (colo_cheats_logging())
            colo_log("cheats: heal party %d: HP %u to %u of %u\n", i, hp, pokemonGetStatus(p, 0, 0x83, 0) & 0xFFFF, pokemonGetStatus(p, 0, 0x87, 0) & 0xFFFF);
    }
}

static volatile u32 warp_ready_at;   /* colo_cheats_millis() when the player was last free to walk */
static volatile int warp_floor = -1, warp_list_wanted;

extern u32 __real_heroMoveMain(void);
u32 __wrap_heroMoveMain(void)
{
    const int free = free_to_walk();
    { extern void colo_shadowtrade_field(int free); colo_shadowtrade_field(free); }   /* host/shadowtrade.c */
    if (free) { extern void colo_save_anywhere_free(void); colo_save_anywhere_free(); }   /* host/saveanywhere.c */
    { extern void colo_autosave_field(int free); colo_autosave_field(free); }   /* host/autosave.c */
    { extern void colo_gamecorner_field(int free); colo_gamecorner_field(free); }   /* host/gamecorner.c */
    if (free) {
        warp_ready_at = colo_cheats_millis();
        colo_cheats_field_tick();
        colo_warp_field_tick();
        if (warp_floor >= 0) {
            const int floor = warp_floor;
            warp_floor = -1;
            colo_log("warp: to floor %d\n", floor);
            floorLink((u32)floor, 0);
            return 0;
        }
    }
    /* host/coop.c: player 2, read before the hero moves (the hero's START or menu button can run the field menu here
     * until it closes) */
    { extern void colo_coop_field(int free); colo_coop_field(free); }
    return __real_heroMoveMain();
}

/* --- the warp menu's list (port_include/port_warp.h) --- */

static PortWarpEntry* entries;
static volatile int nentries = -1;

static void text_from_game(char* out, size_t size, gptr s)
{
    size_t n = 0;
    for (; s && n + 1 < size; s += 2) {
        u16 c = rd16(s);
        if (!c) break;
        if (c == 0xFFFF) { s += 2; continue; }   /* a control code and its argument */
        if (c >= 0x20 && c < 0x7F) out[n++] = (char)c;
        else if (c == 0xE9) out[n++] = 'e';   /* stb_easy_font has ASCII only */
        else if (c >= 0x80) out[n++] = '?';
    }
    out[n] = 0;
}

/* sorted by area (the town, roughly the story's order), then by floor */
static int by_area(const void* a, const void* b)
{
    const PortWarpEntry *x = a, *y = b;
    return x->episode != y->episode ? x->episode - y->episode : x->area - y->area;
}

void colo_warp_field_tick(void)
{
    if (!warp_list_wanted || nentries >= 0) return;
    const gptr header = rd32(FLOOR_COUNT), table = rd32(FLOOR_TABLE);
    const u32 count = header ? rd32(header) : 0;
    if (!table || !count || count > 1024) return;
    PortWarpEntry* list = calloc(count, sizeof *list);
    int n = 0;
    for (u32 i = 0; i < count; i++) {
        const gptr f = table + i * FLOOR_SIZE;
        if ((rd8(f) >> 5) != 1) continue;   /* a field floor */
        char place[PORT_WARP_WORLD_LEN];
        const u32 key = floorDataBiosGetPlaceName(f);
        text_from_game(place, sizeof place, key ? GSmsgGetGSchar(key) : 0);
        if (!place[0]) snprintf(place, sizeof place, "Area %u", rd8(f + 1));
        PortWarpEntry* e = &list[n++];
        const u32 id = rd32(f + 0xC);
        snprintf(e->name, sizeof e->name, "%s", place);   /* numbered below if the area has more than one */
        e->area = (int)id;
        e->episode = rd8(f + 1);   /* the area, until the list is made */
        snprintf(e->scene, sizeof e->scene, "%u", id);
        if (getenv("COLO_WARP_LOG")) colo_log("warp: floor %u area %u: %s\n", id, rd8(f + 1), place);
    }
    qsort(list, (size_t)n, sizeof *list, by_area);
    /* an area is named for its first floor (the town, or its first room); a place it has more than once is numbered */
    for (int i = 0, first = 0; i < n; i++) {
        if (list[i].episode != list[first].episode) first = i;
        snprintf(list[i].world, sizeof list[i].world, "%s", list[first].name);
    }
    char (*places)[PORT_WARP_NAME_LEN] = calloc((size_t)n + 1, sizeof *places);   /* the names before numbering */
    for (int i = 0; i < n; i++) memcpy(places[i], list[i].name, sizeof places[i]);
    for (int i = 0; i < n; i++) {
        int k = 0, of = 0;
        for (int j = 0; j < n; j++)
            if (list[j].episode == list[i].episode && !strcmp(places[j], places[i])) {
                of++;
                if (j <= i) k++;
            }
        if (of > 1) snprintf(list[i].name, sizeof list[i].name, "%.40s %d", places[i], k);
    }
    free(places);
    for (int i = 0; i < n; i++) list[i].episode = 0;
    entries = list;
    __atomic_store_n(&nentries, n, __ATOMIC_RELEASE);
    colo_log("warp: %d places\n", n);
}

void port_warp_want_list(void) { warp_list_wanted = 1; }
int port_warp_count(void) { return __atomic_load_n(&nentries, __ATOMIC_ACQUIRE) > 0 ? nentries : 0; }
int port_warp_entry(int i, PortWarpEntry* out)
{
    if (i < 0 || i >= port_warp_count()) return 0;
    memcpy(out, &entries[i], sizeof *entries);
    return 1;
}
int port_warp_ready(void) { return colo_cheats_warp_allowed() && colo_cheats_millis() - warp_ready_at < 250; }
void port_warp_request(int area, int episode)
{
    (void)episode;
    if (colo_cheats_warp_allowed()) warp_floor = area;
}
