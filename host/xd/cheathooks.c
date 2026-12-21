/* XD's side of the cheats (host/cheats.c has the menu's rows; host/cheathooks.c is Colosseum's), and the F8 warp
 * menu's list of places.
 *
 * Battles work on copies of the party (each FightPokemon's own Pokemon), copied back when the battle ends, so a battle
 * cheat changes the copy.
 *   - Infinite HP and One-Hit KO: WS_HP_DEC hands each HP change without a Substitute in the way to
 *     colo_gen4_resist_berry_hit (patches/series-xd/180-xd-gen4-effects.patch, host/gen4.c), which asks
 *     colo_cheat_battle_damage, as in Colosseum.
 *   - Infinite PP: every PP write (pokemon_SetPokemonWazaPp: WS_PP_DEC, Pressure, Spite, Grudge) that would lower a
 *     move of one of the player's Pokemon in a battle is left out.
 *   - EXP Multiplier scales the defeated species' EXP yield (pokemonDB_GetGiveExp, read only by WS_GET_EXP), so the
 *     message, EXP. Share and a Shadow Pokemon's stored EXP all follow.
 *   - Money Multiplier scales the player's prize factor (fightTrainer_GetOkaneBai: the prize, Pay Day, the menu's sum).
 *   - Fast Purification scales each drop of a heart gauge (pokemonAddDpFormPokemonDpFilterId: a battle, walking, Call,
 *     scents; pokemonAddDp from the Purify Chamber).
 *   - Walk Speed scales the player's step (peopleMoveForward, called for the stick) and the follower's
 *     (peopleMoveAlongAngle) in one move each frame, so walls and the floor's events are swept as ever.
 *   - Shiny Shadow Pokemon: one met for the first time is rolled shiny for the player (host/shiny.c,
 *     colo_xd_shadow_rare), and one met before but not snagged is given a shiny personality in its record, in the field
 *     (its nature, gender and ability kept), before its trainer's team is next made.
 *   - Always Snag and Snag Any Pokemon are asked by the game's code (patches/series-xd/270-xd-cheats.patch).
 *   - Heal Party heals as the game's own recovery does (recoveryPokemon) when the player is next free to walk.
 *
 * The warp menu lists the field floors (kind 1) of the floor table by their place names, grouped by area, and warps
 * with floorLink to a floor's first position, as the player is free to walk. COLO_WARP_LOG=1 logs the list. */
#include "../colo.h"
#include "../cheats.h"
#include "port_include/port_warp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern gptr savedataGetStatus(u32 index, u32 type);
extern u32 heroGetStatus(gptr hero, u32 field, u32 index);
extern u8 fightIsFight(void);
extern u8 fightOutPokemonIsGcHeroFightOutPokemon(gptr out);
extern gptr fightTargetGetPtrAsNowFightType(u16 kind, gptr index);
extern gptr fightOutPokemonGetPokemonPtr(gptr out);
extern u16 pokemon_GetHp(gptr pokemon);
extern u8 pokemon_GetPokemonWazaPp(gptr pokemon, u32 slot);
extern gptr fightFloorGetGcHeroFightTrainerPtr(gptr floor);
extern gptr fightTrainer_GetFightPokemonPtr(gptr trainer, u16 i);
extern gptr fightTrainer_GetFightoutPokemonPtr(gptr trainer, u16 i);
extern gptr fightPokemonGetPokemonPtr(gptr fp);
extern f32 pokemonGetDp(gptr pokemon);
extern void pokemonSetDp(gptr pokemon, f32 value);
extern void recoveryPokemon(void);
extern s32 dbgMenuIsOpen(void);
extern s32 menuIsCheck(s32 id);
extern u32 floorGetFloorState(void);
extern u8 cameraGetType(void);
extern u8 peopleCheckFlag(u32 group, u32 id, u32 flags);
extern u8 darkPokemonBiosGetFightFlag(u16 id);
extern u8 darkPokemonBiosGetSnatchSuccessFlag(u16 id);
extern u32 darkPokemonBiosGetRnd(u16 id);
extern void darkPokemonBiosSetRnd(u16 id, u32 rnd);
extern gptr darkPokemonGetDarkPokemon(u16 id);
extern u32 floorGetPlaceName(u32 id);
extern gptr GSmsgGetGSchar(u32 key);
extern void floorLink(u32 floor, u32 position);

#define FLOORDATA_PTR 0x804E8A34u      /* floordata (common.rel's table, 64-byte FloorData entries) */
#define FLOORDATA_NUM_PTR 0x804E8A30u  /* floordata_number */
#define HERO_GROUP 0
#define HERO_ID 0x64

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
            s32 hp = pokemon_GetHp(fightOutPokemonGetPokemonPtr(target));
            if (hp > damage) {
                if (colo_cheats_logging()) colo_log("cheats: One-Hit KO, %d damage made %d\n", (int)damage, (int)hp);
                return hp;
            }
        }
    }
    return damage;
}

/* one of the player's Pokemon in this battle (a FightPokemon's own, or one out on the field, Transform's included) */
static int players_in_battle(gptr pokemon)
{
    gptr t = fightFloorGetGcHeroFightTrainerPtr(0);
    if (!t || !pokemon) return 0;
    for (u16 i = 0; i < 6; i++) {
        gptr fp = fightTrainer_GetFightPokemonPtr(t, i);
        if (fp && fightPokemonGetPokemonPtr(fp) == pokemon) return 1;
    }
    for (u16 i = 0; i < 2; i++) {
        gptr out = fightTrainer_GetFightoutPokemonPtr(t, i);
        if (out && fightOutPokemonGetPokemonPtr(out) == pokemon) return 1;
    }
    return 0;
}

extern void __real_pokemon_SetPokemonWazaPp(gptr pokemon, u32 slot, u8 pp);
void __wrap_pokemon_SetPokemonWazaPp(gptr pokemon, u32 slot, u8 pp)
{
    if (pokemon && colo_cheat(CHEAT_PP) && fightIsFight()) {
        const u8 now = pokemon_GetPokemonWazaPp(pokemon, slot);
        if (pp < now && players_in_battle(pokemon)) {
            if (colo_cheats_logging()) colo_log("cheats: Infinite PP kept move %u at %u PP\n", slot, now);
            return;
        }
    }
    __real_pokemon_SetPokemonWazaPp(pokemon, slot, pp);
}

extern u16 __real_pokemonDB_GetGiveExp(u16 species);
u16 __wrap_pokemonDB_GetGiveExp(u16 species)
{
    u32 exp = __real_pokemonDB_GetGiveExp(species), times = (u32)colo_cheat_times(CHEAT_EXP);
    if (times <= 1) return (u16)exp;
    exp *= times;
    if (exp > 4587) exp = 4587;   /* WS_GET_EXP's yield x level 100 / 7 is a u16 */
    if (colo_cheats_logging()) colo_log("cheats: EXP yield of %u x%u: %u\n", species, times, exp);
    return (u16)exp;
}

extern u8 __real_fightTrainer_GetOkaneBai(gptr trainer);
u8 __wrap_fightTrainer_GetOkaneBai(gptr trainer)
{
    u32 factor = __real_fightTrainer_GetOkaneBai(trainer), times = (u32)colo_cheat_times(CHEAT_MONEY);
    if (times <= 1 || trainer != fightFloorGetGcHeroFightTrainerPtr(0)) return (u8)factor;
    if (colo_cheats_logging()) colo_log("cheats: prize factor %u x%u\n", factor, times);
    factor *= times;
    return (u8)(factor > 0xFF ? 0xFF : factor);
}

/* a heart gauge's drop (its new value from `before`), scaled */
static void faster(gptr pokemon, f32 before, const char* what)
{
    const u32 times = (u32)colo_cheat_times(CHEAT_PURIFY);
    const f32 after = pokemonGetDp(pokemon);
    if (times <= 1 || !(after < before)) return;
    f32 scaled = before - (before - after) * (f32)times;
    if (scaled < 0) scaled = 0;
    pokemonSetDp(pokemon, scaled);
    if (colo_cheats_logging()) colo_log("cheats: heart gauge %.2f to %.2f, not %.2f (%s)\n", before, scaled, after, what);
}

extern void __real_pokemonAddDpFormPokemonDpFilterId(gptr pokemon, u16 item, u16 filter);
void __wrap_pokemonAddDpFormPokemonDpFilterId(gptr pokemon, u16 item, u16 filter)
{
    const f32 before = pokemon ? pokemonGetDp(pokemon) : 0;
    __real_pokemonAddDpFormPokemonDpFilterId(pokemon, item, filter);
    if (pokemon) faster(pokemon, before, "filter");
}

extern void __real_pokemonAddDp(gptr pokemon, f32 value);
void __wrap_pokemonAddDp(gptr pokemon, f32 value)
{
    const f32 before = pokemon ? pokemonGetDp(pokemon) : 0;
    __real_pokemonAddDp(pokemon, value);
    if (pokemon && value < 0) faster(pokemon, before, "Purify Chamber");
}

extern u8 __real_peopleMoveForward(u32 group, u32 id, f32 dist);
u8 __wrap_peopleMoveForward(u32 group, u32 id, f32 dist)
{
    if (group == HERO_GROUP && id == HERO_ID) dist *= colo_cheat_walk_scale();
    return __real_peopleMoveForward(group, id, dist);
}

extern u8 __real_peopleMoveAlongAngle(u32 group, u32 id, f32 dist, f32 angle);
u8 __wrap_peopleMoveAlongAngle(u32 group, u32 id, f32 dist, f32 angle)
{
    return __real_peopleMoveAlongAngle(group, id, dist * colo_cheat_walk_scale(), angle);
}

/* --- asked by patches/series-xd/270-xd-cheats.patch and host/shiny.c --- */

int colo_cheat_always_snag(void) { return colo_cheat(CHEAT_SNAG) != 0; }
int colo_cheat_snag_any(void) { return colo_cheat(CHEAT_SNAG_ANY) != 0; }

/* Shadow Pokemon already met and not snagged: shiny for the player in their records */
static void shiny_records(void)
{
    const u32 id = player_id();
    if (!id) return;
    for (u16 dark = 1; dark < 0x80; dark++) {
        if (!darkPokemonBiosGetFightFlag(dark) || darkPokemonBiosGetSnatchSuccessFlag(dark)) continue;
        gptr record = darkPokemonGetDarkPokemon(dark);
        if (!record || rd16(record + 0x16) == 0xB5) continue;   /* its catch floor: one the player gave */
        const u32 rnd = darkPokemonBiosGetRnd(dark), shiny = colo_cheat_shiny_personality(id, rnd);
        if (shiny == rnd) continue;
        darkPokemonBiosSetRnd(dark, shiny);
        if (colo_cheats_logging()) colo_log("cheats: Shadow Pokemon %u personality %08x made %08x (player %08x)\n", dark, rnd, shiny, id);
    }
}

/* --- the field --- */

static int free_to_walk(void)
{
    if (fightIsFight() || dbgMenuIsOpen() || menuIsCheck(0x23) || menuIsCheck(0xA)) return 0;
    const u32 state = floorGetFloorState();
    if (state == 2 || state == 6 || cameraGetType() == 6) return 0;
    return !peopleCheckFlag(HERO_GROUP, HERO_ID, 0x80000000);   /* not in an event (heroMoveInitEvent) */
}

void colo_cheats_heal_party(void)
{
    recoveryPokemon();
}

int colo_xd_free_to_walk(void) { return free_to_walk(); }   /* host/xd/shadowtrade.c */

static volatile u32 warp_ready_at;
static volatile int warp_floor = -1, warp_list_wanted;

/* host/xd/warp.c's heroMoveMain wrapper, first: 1 when it has warped the player (heroMoveMain is then left out) */
int colo_xd_cheats_hero_move(void)
{
    if (!free_to_walk()) return 0;
    warp_ready_at = colo_cheats_millis();
    colo_cheats_field_tick();
    colo_warp_field_tick();
    if (colo_cheat(CHEAT_SHINY)) shiny_records();
    if (warp_floor < 0) return 0;
    const int floor = warp_floor;
    warp_floor = -1;
    colo_log("warp: to floor %d\n", floor);
    floorLink((u32)floor, 0);
    return 1;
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

static int by_area(const void* a, const void* b)
{
    const PortWarpEntry *x = a, *y = b;
    return x->episode != y->episode ? x->episode - y->episode : x->area - y->area;
}

void colo_warp_field_tick(void)
{
    if (!warp_list_wanted || nentries >= 0) return;
    const gptr table = rd32(FLOORDATA_PTR), np = rd32(FLOORDATA_NUM_PTR);
    const u32 count = np ? rd32(np) : 0;
    if (!table || !count || count > 1024) return;
    PortWarpEntry* list = calloc(count, sizeof *list);
    int n = 0;
    for (u32 i = 0; i < count; i++) {
        const gptr f = table + i * 64;
        if (rd8(f + 1) != 1 || !rd32(f + 0x10)) continue;   /* a field floor, with positions */
        const u32 id = rd16(f + 2), key = floorGetPlaceName(id);
        char place[PORT_WARP_WORLD_LEN];
        text_from_game(place, sizeof place, key ? GSmsgGetGSchar(key) : 0);
        if (!place[0]) continue;   /* unnamed: no place the player walks to */
        PortWarpEntry* e = &list[n++];
        snprintf(e->name, sizeof e->name, "%s", place);
        e->area = (int)id;
        e->episode = rd8(f);   /* the area, until the list is made */
        snprintf(e->scene, sizeof e->scene, "%u", id);
        if (getenv("COLO_WARP_LOG")) colo_log("warp: floor %u area %u: %s\n", id, rd8(f), place);
    }
    qsort(list, (size_t)n, sizeof *list, by_area);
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
