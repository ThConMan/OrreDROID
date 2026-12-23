/* Offline tests of the nature mints (host/mints.c): a mint changes a Pokemon's nature without touching its personality,
 * so its size, gender, shininess and Wurmple's evolution stay. From the port root:
 * cc -std=c11 -O2 -Wall -Wextra tools/test_mints.c -o /tmp/test_mints && /tmp/test_mints
 * Run it again with any argument for the switch off. Repeat with -DCOLO_XD=1 for XD's Pokemon layout. */
#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifndef COLO_XD
#define COLO_XD 0
#endif
#define COLO_H   /* (host/colo.h's guard: the game's memory and log are these instead) */
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t s32;
typedef u32 gptr;
static u8 memory[0x1000];
static void* G(gptr a) { return a ? memory + a : NULL; }
static gptr GA(const void* p) { return p ? (gptr)((const u8*)p - memory) : 0; }
static u16 rd16(gptr a) { return (u16)(memory[a] << 8 | memory[a + 1]); }
static void wr16(gptr a, u16 v) { memory[a] = (u8)(v >> 8); memory[a + 1] = (u8)v; }
static void colo_log(const char* fmt, ...) { va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a); }

/* the game, as the port has it: one party Pokemon, its personality, and its nature as the patched lookups
 * read it (patches/series/702-mint-nature.patch, series-xd/702-xd-mint-nature.patch: colo_pokemon_nature) */
enum { POKEMON = 0x100, BRAVE = 2, ADAMANT = 3, ADAMANT_MINT = 787 };
static u32 personality, resets, said, no_effect, picked;
u32 colo_pokemon_nature(void* pokemon_p, u32 natural);
u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index)
{
    (void)species; (void)index;
    assert(pokemon == POKEMON);
    if (field == 0x6F) return personality;
    assert(field == 0xBF);
    return colo_pokemon_nature(G(pokemon), personality % 25);
}
void pokemonResetBasisStatus(gptr pokemon) { assert(pokemon == POKEMON); resets++; }
s32 colo_gen4_mint_nature(u32 item) { return item == ADAMANT_MINT ? ADAMANT : -1; }
u32 colo_gen4_mint_message(void) { return 0xE02; }
u32 colo_gen4_mint_items(u16* out, u32 room) { (void)out; (void)room; return 0; }
u16* colo_goods_insert(gptr goods, u32 n, u32 at, const u16* add, u32 m) { (void)goods; (void)n; (void)at; (void)add; (void)m; return 0; }
gptr colo_bag_pick(u32 item, s32* slot) { (void)item; *slot = 0; return picked; }
void colo_bag_close(s32 slot) { (void)slot; }
void colo_bag_tell(u32 message, gptr pokemon, gptr text) { (void)message; (void)pokemon; (void)text; said++; }
void colo_bag_no_effect(void) { no_effect++; }
gptr pokemonSeikakuDataBiosGetPtr(u32 nature) { return nature; }
u32 pokemonSeikakuDataBiosGetName(gptr data) { return data; }
gptr GSmsgGetGSchar(u32 key) { return key; }

static const char* mints_switch;   /* COLO_MINTS */
static char* test_getenv(const char* name) { return strcmp(name, "COLO_MINTS") ? NULL : (char*)mints_switch; }
#include <stdlib.h>
#define getenv test_getenv
#include "../host/mints.c"

/* Wurmple's evolution, as the GameCube games and Gen 3 roll it: the personality's upper half, mod 10 (Silcoon below 5) */
static u32 wurmple_roll(u32 p) { return (p >> 16) % 10; }

int main(int argc, char** argv)
{
    (void)argv;
    /* with the switch off (any argument: the switch is read once), a mint is still an item, and does nothing */
    if (argc > 1) {
        personality = 0x1237003Bu; picked = POKEMON;
        assert(colo_mint_use(ADAMANT_MINT) == 1 && no_effect == 1 && !resets && !said);
        assert(pokemonGetStatus(POKEMON, 0, 0xBF, 0) == BRAVE);
        assert(colo_mint_use(1) == -1);
        wr16(POKEMON + MINT_AT, (u16)(MINT_MARK << 8 | ADAMANT));   /* (one used before: the nature stays) */
        assert(pokemonGetStatus(POKEMON, 0, 0xBF, 0) == ADAMANT);
        printf("test_mints (%s, switch off): ok\n", COLO_XD ? "XD" : "Colosseum");
        return 0;
    }
    mints_switch = "1";

    /* the review's example: trainer 0x12345678, personality 0x1237003B (Brave), an Adamant Mint. Rewriting the personality
     * made it 0x0203543B, which made a 2.00x Pokemon 1.01x and Wurmple's roll 3 a 5. */
    personality = 0x1237003Bu; picked = POKEMON;
    assert(personality % 25 == BRAVE && wurmple_roll(personality) == 3);
    assert(colo_mint_use(ADAMANT_MINT) == 0);
    assert(personality == 0x1237003Bu);   /* kept: its size, gender, shininess and Unown letter with it */
    assert(wurmple_roll(personality) == 3);
    assert(pokemonGetStatus(POKEMON, 0, 0xBF, 0) == ADAMANT);
    assert(resets == 1 && said == 1 && !no_effect);

    /* the same mint again: no effect, and the mint is kept */
    assert(colo_mint_use(ADAMANT_MINT) == 1 && no_effect == 1 && resets == 1);

    /* no Pokemon picked (cancelled, or a Shadow Pokemon): the mint is kept, nothing changes */
    picked = 0;
    assert(colo_mint_use(ADAMANT_MINT) == 1 && resets == 1);
    picked = POKEMON;

    /* an item that isn't a mint isn't this code's */
    assert(colo_mint_use(1) == -1);

    /* a new Pokemon made where this one was has its personality's nature again */
    colo_mint_forget(POKEMON);
    assert(pokemonGetStatus(POKEMON, 0, 0xBF, 0) == BRAVE);

    /* whatever else the spare field holds (a GBA Pokemon's, say) is no mint's nature, and a new Pokemon keeps it */
    wr16(POKEMON + MINT_AT, 0x1234);
    assert(pokemonGetStatus(POKEMON, 0, 0xBF, 0) == BRAVE);
    wr16(POKEMON + MINT_AT, (u16)('M' << 8 | 25));   /* (no nature 25) */
    assert(pokemonGetStatus(POKEMON, 0, 0xBF, 0) == BRAVE);
    wr16(POKEMON + MINT_AT, 0x1234);
    colo_mint_forget(POKEMON);
    assert(rd16(POKEMON + MINT_AT) == 0x1234);

    printf("test_mints (%s): ok\n", COLO_XD ? "XD" : "Colosseum");
    return 0;
}
