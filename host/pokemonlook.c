/* A Pokemon's look among its species' forms' models (host/packlooks.c, the launcher's 3DS conversions: forms/NAME), for
 * both games: the model the game makes for it (pokemonCreateSequence, fightOutPokemonCreateSequence) is its form's.
 *
 * - A variant the launcher's Pokemon editor forced on it: three bytes at the end of the Pokemon (bytes the games keep
 *   with it and never use: Colosseum's 0x135-0x137 of its 0x138, which can hold leftover memory, XD's 0xC1-0xC3 of its
 *   0xC4, the end of its unk5), 'F' 'V' then the form: its number in the 3DS games (bits 0-6), and 0x80 for the female
 *   model. 'F' 'V' 0 is its plain model, forced (a female one's male model).
 * - Else its natural look, as the 3DS games give it: Arceus its Plate's type's, Genesect its Drive's, Giratina holding the
 *   Griseous Orb its Origin Forme, Keldeo knowing Secret Sword its Resolute Form, Xerneas in battle its Active Mode,
 *   Deerling and Sawsbuck the season's (generation 5's: the month's), and the forms a Pokemon gets once and keeps,
 *   by its personality here: Vivillon's pattern, Flabebe's, Floette's and Florges' colour, Shellos' and Gastrodon's
 *   sea; then a female Pokemon's female model, where the launcher made one (Pikachu's tail, Hippowdon's colours...): of
 *   the same models as her species' (Battle Revolution's to Arceus, the 3DS games' after).
 * A form whose model the launcher didn't make is the plain model. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

#if COLO_XD
enum { VARIANT_AT = 0xC1 };
#else
enum { VARIANT_AT = 0x135 };
#endif
enum { VARIANT_MARK0 = 'F', VARIANT_MARK1 = 'V', VARIANT_FEMALE = 0x80 };

#include <time.h>
extern u32 pokemonGetStatus(gptr pokemon, s32 a, s32 what, s32 b);
extern gptr GSmsgGetGSchar(u32 key);
extern u32 colo_pack_form_model(u32 species, u32 form);
extern u16 colo_pack_form_face(u32 species, u32 form, int shiny);
extern u32 colo_gen4_plate_type(u32 item);
extern u32 colo_gen7_memory_type(u32 item);
#if COLO_XD
extern u32 colo_rules_move(u32 move);
static u32 item_number(u32 item) { return item >= 0x252 ? item - 0x2E : item; }   /* (Colosseum's: XD's later items are 0x2E on) */
static u32 national_move(u32 move) { move = colo_rules_move(move); return move >= 358 ? move - 3 : move; }
#else
static u32 item_number(u32 item) { return item; }
static u32 national_move(u32 move) { return move >= 358 ? move - 3 : move; }
#endif
enum { TYPE_NONE_ = 0xFF, ITEM_GRISEOUS_ORB = 0x243, ITEM_DOUSE_DRIVE = 0x29E, ITEM_CHILL_DRIVE = 0x2A1, MOVE_SECRET_SWORD = 548 };

/* the form its own nature gives it (0 none): what it holds or knows, the season, its personality (those from its
 * personality are in the launcher's src/battle-personality.js too) */
static u32 natural_form(gptr pokemon, u32 national, int in_battle)
{
    u32 item = item_number(pokemonGetStatus(pokemon, 0, 0x82, 0) & 0xFFFF), rnd = pokemonGetStatus(pokemon, 0, 0x6F, 0);
    switch (national) {
    case 493: {   /* Arceus: its Plate's type, in the 3DS games' order (the game's types without ???) */
        u32 type = colo_gen4_plate_type(pokemonGetStatus(pokemon, 0, 0x82, 0) & 0xFFFF);
        return type == TYPE_NONE_ || type == 0 ? 0 : type < 9 ? type : type - 1;
    }
    case 773: {   /* Silvally: its Memory's type, in the same order */
        u32 type = colo_gen7_memory_type(pokemonGetStatus(pokemon, 0, 0x82, 0) & 0xFFFF);
        return type == TYPE_NONE_ || type == 0 ? 0 : type < 9 ? type : type - 1;
    }
    case 649: return item >= ITEM_DOUSE_DRIVE && item <= ITEM_CHILL_DRIVE ? item - ITEM_DOUSE_DRIVE + 1 : 0;   /* Genesect */
    case 487: return item == ITEM_GRISEOUS_ORB;   /* Giratina */
    case 647:   /* Keldeo */
        for (u32 slot = 0; slot < 4; slot++) if (national_move(pokemonGetStatus(pokemon, 0, 0x7F, slot) & 0xFFFF) == MOVE_SECRET_SWORD) return 1;
        return 0;
    case 716: return in_battle ? 1 : 0;   /* Xerneas */
    case 585: case 586: {   /* Deerling, Sawsbuck: spring, summer, autumn, winter, a month each, round again */
        time_t now = time(NULL);
        struct tm* t = localtime(&now);
        return t ? (u32)(t->tm_mon % 4) : 0;
    }
    case 666: return rnd % 18;   /* Vivillon: one of its 18 patterns (not the events' Poke Ball and Fancy) */
    case 669: case 670: case 671: return rnd % 5;   /* Flabebe, Floette, Florges: red, yellow, orange, blue, white */
    case 422: case 423: return rnd & 1;   /* Shellos, Gastrodon: the West Sea's, the East Sea's */
    }
    return 0;
}

/* its form as FORM's numbers (FORM_FEMALE for a female model), 0 for its plain model; *forced: the editor's */
static u32 form_of(gptr pokemon, u32 species, int* forced, int in_battle)
{
    *forced = 0;
    if (!pokemon) return 0;
    if (rd8(pokemon + VARIANT_AT) == VARIANT_MARK0 && rd8(pokemon + VARIANT_AT + 1) == VARIANT_MARK1) {
        u32 v = rd8(pokemon + VARIANT_AT + 2);
        *forced = 1;
        return (v & VARIANT_FEMALE ? FORM_FEMALE : 0) | (v & 0x7F);
    }
    u32 natural = natural_form(pokemon, pokemonGetStatus(0, species & 0xFFFF, 0x65, 0) & 0xFFFF, in_battle);
    if (natural && (colo_pack_form_model(species & 0xFFFF, natural) || colo_pack_form_face(species & 0xFFFF, natural, 0))) return natural;
    /* (its gender as the game's pokemonGetSex has it: the species' ratio against the personality) */
    u32 ratio = pokemonGetStatus(0, species & 0xFFFF, 0x13, 0) & 0xFF;
    int female = ratio == 254 || (ratio && ratio < 254 && ratio > (pokemonGetStatus(pokemon, 0, 0x6F, 0) & 0xFF));
    return female ? FORM_FEMALE : 0;
}

/* the form a Pokemon's variant or natural look asks for (FORM_FEMALE for female, 0 for plain) */
u32 colo_pokemon_look_form(gptr pokemon, u32 species, int in_battle)
{
    int forced;
    return form_of(pokemon, species, &forced, in_battle);
}

/* force a look on a Pokemon as the launcher's Pokemon editor's Variant does: the 3DS form number, VARIANT_FEMALE for the
 * female model (host/evolutions.c's test aid COLO_TEST_LOOK) */
void colo_pokemon_force_look(gptr pokemon, u32 look)
{
    if (!pokemon) return;
    wr8(pokemon + VARIANT_AT, VARIANT_MARK0); wr8(pokemon + VARIANT_AT + 1, VARIANT_MARK1); wr8(pokemon + VARIANT_AT + 2, (u8)look);
}

/* copy the 3 variant bytes from `src` to `dst` (used by Illusion so a disguise's forced variant carries over) */
void colo_pokemon_copy_variant(gptr dst, gptr src)
{
    if (!dst || !src) return;
    for (int i = 0; i < 3; i++) wr8(dst + VARIANT_AT + i, rd8(src + VARIANT_AT + i));
}

/* the model id for a Pokemon of `species` whose row's model is `model`: its form's where it has one (in_battle: a battle
 * Pokemon's) */
u32 colo_pokemon_look_in(gptr pokemon, u32 species, u32 model, int in_battle)
{
    int forced;
    u32 form = form_of(pokemon, species, &forced, in_battle);
    u32 id = form ? colo_pack_form_model(species & 0xFFFF, form) : 0;
    if (!id && form && (form & 0x7F)) id = colo_pack_form_model(species & 0xFFFF, form & 0x7F);   /* (a female one's form: its plain one) */
    if (id && getenv("COLO_LOOK_LOG")) colo_log("look: species %u form %x%s: model %x\n", species & 0xFFFF, form, forced ? " (forced)" : "", id);
    return id ? id : model;
}
u32 colo_pokemon_look(gptr pokemon, u32 species, u32 model) { return colo_pokemon_look_in(pokemon, species, model, 0); }

/* ---- form display names: un-nicknamed check + MenuPokemonStatus long-name bridge ---- */
static u16 ascii_upper(u16 c) { return c >= 'a' && c <= 'z' ? (u16)(c - 32) : c; }

/* 1 if `pokemon` has no custom nickname (its nickname is empty or matches its species' own name, ignoring ASCII case) */
int colo_pokemon_is_default_name(gptr pokemon, u32 species)
{
    if (!pokemon || !species) return 0;
    gptr nick = pokemonGetStatus(pokemon, 0, 0x77, 0);
    if (!nick || rd16(nick) == 0) return 1;
    u32 msg = pokemonGetStatus(0, species & 0xFFFF, 0x01, 0);
    gptr sp = msg ? GSmsgGetGSchar(msg) : 0;
    if (!sp) return 0;
    for (u32 i = 0; i < 12; i++) {
        u16 a = ascii_upper(rd16(nick + i * 2u)), b = ascii_upper(rd16(sp + i * 2u));
        if (a != b) return 0;
        if (a == 0) return 1;
    }
    return 1;
}

/* MenuPokemonStatus.name holds only 10 UTF-16BE chars + NUL (22 bytes). When a form name is longer (e.g. "MEGA
 * CHARIZARD X"), we store a 10-char key in MenuPokemonStatus.name (first 9 chars + last char so X/Y forms stay
 * distinct even without form face IDs) and register the full pointer here so the HUD and party draw callbacks recover
 * the full string even after MenuPokemonStatus is copied by value. */
enum { LONG_NAMES = 32 };
static struct { u16 prefix[11]; u16 face_id; gptr full; } long_names[LONG_NAMES];
static u32 long_names_next;

void colo_menu_status_write_name_face(gptr src, gptr dst, u16 face_id)
{
    if (!dst) return;
    if (!src) { wr16(dst, 0); return; }
    u32 total = 0;
    while (total < 32 && rd16(src + total * 2u) != 0) total++;
    u16 buf[11];
    if (total <= 10) {
        for (u32 i = 0; i < total; i++) buf[i] = rd16(src + i * 2u);
        buf[total] = 0;
        for (u32 i = 0; i <= total; i++) wr16(dst + i * 2u, buf[i]);
        return;
    }
    for (u32 i = 0; i < 9; i++) buf[i] = rd16(src + i * 2u);
    buf[9] = rd16(src + (total - 1u) * 2u);
    buf[10] = 0;
    for (u32 i = 0; i <= 10; i++) wr16(dst + i * 2u, buf[i]);
    for (u32 i = 0; i < LONG_NAMES; i++) {
        if (long_names[i].full == src && long_names[i].face_id == face_id) return;
    }
    u32 slot = long_names_next++ % LONG_NAMES;
    memcpy(long_names[slot].prefix, buf, sizeof buf);
    long_names[slot].face_id = face_id;
    long_names[slot].full = src;
}

void colo_menu_status_write_name(gptr src, gptr dst)
{
    colo_menu_status_write_name_face(src, dst, 0);
}

/* Recover the full form name for a MenuPokemonStatus.name buffer, or return `name_ptr` as-is if it's normal/nicknamed */
gptr colo_menu_status_name(gptr name_ptr, u16 face_id)
{
    if (!name_ptr) return 0;
    u16 cur[11];
    u32 len = 0;
    while (len < 10) {
        cur[len] = rd16(name_ptr + len * 2u);
        if (cur[len] == 0) break;
        len++;
    }
    cur[len] = 0;
    if (len == 10) {
        gptr fallback = 0;
        for (u32 i = 0; i < LONG_NAMES; i++) {
            if (!long_names[i].full || memcmp(long_names[i].prefix, cur, sizeof cur) != 0) continue;
            if (face_id && long_names[i].face_id == face_id) return long_names[i].full;
            if (!fallback) fallback = long_names[i].full;
        }
        if (fallback) return fallback;
        gptr by_face = face_id ? colo_pack_form_name_for_face(face_id) : 0;
        if (by_face) {
            int same = 1;
            for (u32 i = 0; i < 9; i++) if (rd16(by_face + i * 2u) != cur[i]) { same = 0; break; }
            if (same) return by_face;
        }
    }
    return name_ptr;
}
