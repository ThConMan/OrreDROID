/* Rooms for both games (crossplay=1): one set of Pokemon both Colosseum and XD make alike, and one way of making them.
 *
 * A battle between the two games is lockstep (host/online.c, host/xd/online.c): each game makes both teams from the
 * same member lines and plays the same battle. A value one game took and the other refused would make two different
 * Pokemon, and the battles would part without CHECK seeing it (it sees the random numbers, not HP). So with
 * crossplay=1 neither game asks its own tables what to accept: both run this file, which decides from tables of its own,
 * and makes the Pokemon with the same calls in both.
 *
 * The set is what both games' tables have the same (compared from both discs, the battle fields of every row):
 * - species 1 to 251 and 277 to 411: the same base stats, types, abilities, gender ratio, growth, base friendship and
 *   level-up moves in both. Not 0, the empty rows 252 to 276 between the second generation and the third, 412 (the egg),
 *   XD's Poke Spot rows 413 and 414, or a later generation's (Pokemon packs). Weight differs in units only (Colosseum
 *   pounds, XD kilograms), which XD plays in pounds with crossplay=1 (colo_online_weight).
 * - moves 1 to 354: the same in every field a battle reads. Not the Shadow moves (Colosseum's 355 to 357, XD's 355 to
 *   374) or a later generation's.
 * - held items: the third generation's that a Pokemon can hold (balls, items and berries; the launcher's formats.js
 *   HOLDABLE), whose kind, held effect, its parameter and item_param record are the same in both. Not the empty ids
 *   between them (both games give those an empty row, which would count as holding something), the Enigma Berry (no
 *   effect in either), TMs, key items, or XD's items past Colosseum's last (548 on) and Colosseum's 520 to 522.
 * - the second ability, only for a species that has one (the same species in both).
 * - balls 1 to 12; IVs up to 31; EVs up to 255 each and 510 in all; friendship up to 255; PP Ups up to 3.
 * - nickname letters: host/online.c's nickname_letter, the same in both. What a game's font can't draw is the
 *   screen's business: both make the same Pokemon.
 *
 * A value outside the set is put in its place the same way in both games: no item, the first ability, a Poke Ball,
 * IVs and friendship cut to the most, no EVs at all past a limit, a move dropped (and with none left, the moves it
 * learned on the way up, which come from the same tables), no nickname. A slot with no member line gets the team
 * builder's default set, and a species outside the set leaves its slot out of the party.
 *
 * Under Pokemon Platinum's battle rules (the room's rules file, host/mechanics.c: colo_gen4_rules) the set has the
 * fourth generation's as well, which both games take from that same file and play by the same host/gen4.c: its
 * Pokemon 413 to 519, its moves 358 to 470, and Diamond and Pearl's held items 0x224 to 0x289 with the Enigma Berry
 * (host/gen4_items.h), all by Colosseum's numbers (XD's game turns them into its own, host/xd/online.c), and the
 * second ability of any species whose row has one as the fourth generation has it (Scizor's Technician).
 *
 * With the Fairy type (host/types.c), under either rules, the set has its seven moves too, from the same file. */
#include "crossplay.h"
#include "mechanics.h"
#include <string.h>

extern void pokemonSetStatus(gptr pokemon, u32 species, u32 field, u32 index, u32 value);
extern void pokemonWazaCreate(gptr pokemon, u32 slot, u32 waza);
extern void pokemonWazaInit(gptr pokemon, u32 slot);
extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
extern int colo_gen4_rules(void);
extern u32 colo_mechanics_generation(void);

enum { LAST_SPECIES = 411, LAST_MOVE = 354, BALLS = 12, IV_MOST = 31, EV_MOST = 255, EV_TOTAL = 510, PP_UPS = 3 };
/* the fourth generation's, by Colosseum's numbers, under Platinum's rules, and generations 5 and 6's under X and Y's */
enum { LATER_SPECIES = 413, LATER_LAST_SPECIES = 519, LATER_MOVE = 358, LATER_LAST_MOVE = 470, ENIGMA_BERRY = 175,
       FIRST_NEW_ITEM = 0x224, NEW_ITEMS = 102 /* host/gen4_items.h */,
       GEN6_SPECIES = 520, GEN6_LAST_SPECIES = 791 /* (the forms with stats of their own past Volcanion: Deoxys' to the Alola forms) */, GEN6_MOVE = 471, GEN6_LAST_MOVE = 624,
       GEN6_FIRST_ITEM = 0x28A, GEN6_NEW_ITEMS = 27 /* host/gen6_items.h */,
       MEGA_FIRST_ITEM = 0x2A5, MEGA_ITEMS = 49 /* host/gen6_megas.h: the Mega Stones, the Red and Blue Orbs */,
       Z_FIRST_ITEM = 0x2D6, Z_ITEMS = 34 /* host/gen6_zmoves.h: the Z-Crystals, generation 7's Pokémon's too */,
       GEN7_FIRST_ITEM = 0x2F8, GEN7_NEW_ITEMS = 24 /* host/gen7_items.h: the Terrain Seeds to the Memories */,
       /* generation 7's under Sun and Moon's rules: its Pokemon (792 on: the launcher's src/generations.js speciesId) and
        * its forms' rows (878 on), its moves (Shore Up's 662 to Photon Geyser's 725: 3 past their own) */
       GEN7_SPECIES = 792, GEN7_LAST_SPECIES = 887, GEN7_MOVE = 625, GEN7_LAST_MOVE = 745 };

static int gen6_rules(void) { return colo_gen4_rules() && colo_mechanics_generation() >= 6; }
static int gen7_rules(void) { return colo_gen4_rules() && colo_mechanics_generation() >= 7; }
static int later_species(u32 id)
{
    return (colo_gen4_rules() && id >= LATER_SPECIES && id <= LATER_LAST_SPECIES)
        || (gen6_rules() && id >= GEN6_SPECIES && id <= GEN6_LAST_SPECIES)
        || (gen7_rules() && id >= GEN7_SPECIES && id <= GEN7_LAST_SPECIES);
}

int colo_cross_species(u32 id) { return (id >= 1 && id <= 251) || (id >= 277 && id <= LAST_SPECIES) || later_species(id); }

/* species with a second ability, in both games' tables alike */
static const u16 SECOND_ABILITY[] = {
    19, 20, 23, 24, 50, 51, 54, 55, 58, 59, 60, 61, 62, 63, 64, 65, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84,
    85, 88, 89, 95, 98, 99, 100, 101, 104, 105, 108, 111, 112, 113, 118, 119, 120, 121, 131, 138, 139, 140, 141, 142,
    143, 161, 162, 163, 164, 165, 166, 167, 168, 170, 171, 175, 176, 177, 178, 183, 184, 185, 186, 190, 193, 194, 195,
    199, 203, 206, 207, 208, 209, 210, 211, 214, 215, 218, 219, 222, 225, 226, 227, 228, 229, 242, 295, 296, 297, 298,
    299, 300, 313, 314, 320, 326, 327, 332, 333, 334, 335, 336, 337, 338, 350, 351, 352, 355, 363, 367, 368, 381, 382,
    383, 384, 386, 392, 393, 394,
};
int colo_cross_second_ability(u32 species)
{
    /* under Platinum's rules, the species' row as the rules file has made it in both games (its Pokemon's rows, and
     * every species' abilities as the fourth generation has them: host/mechanics.c colo_mechanics_sync), by XD's
     * number for it there */
    if (colo_gen4_rules() && colo_cross_species(species)) {
#if COLO_XD
        extern u32 colo_xd_species(u32 species);
        species = colo_xd_species(species);
#endif
        return (pokemonGetStatus(0, species, 0x17, 1) & 0xFF) != 0;
    }
    for (size_t i = 0; i < sizeof SECOND_ABILITY / sizeof SECOND_ABILITY[0]; i++) if (SECOND_ABILITY[i] == species) return 1;
    return 0;
}

/* the held items, first to last (the launcher's formats.js HOLDABLE) */
static const u16 ITEMS[][2] = {
    {1, 51}, {63, 71}, {73, 81}, {83, 86}, {93, 98}, {103, 104}, {106, 111}, {133, 174}, {179, 225}, {254, 258},
};
int colo_cross_item(u32 id)
{
    for (size_t i = 0; i < sizeof ITEMS / sizeof ITEMS[0]; i++) if (id >= ITEMS[i][0] && id <= ITEMS[i][1]) return 1;
    if (colo_gen4_rules() && (id == ENIGMA_BERRY || (id >= FIRST_NEW_ITEM && id < FIRST_NEW_ITEM + NEW_ITEMS))) return 1;
    if (colo_gen4_rules() && (colo_mechanic(M_ITEMS) || colo_mechanic(M_MEGA)) && id >= MEGA_FIRST_ITEM && id < MEGA_FIRST_ITEM + MEGA_ITEMS) return 1;
    if (colo_gen4_rules() && colo_mechanic(M_ZMOVES) && id >= Z_FIRST_ITEM && id < Z_FIRST_ITEM + Z_ITEMS) return 1;
    if (colo_gen4_rules() && colo_mechanic(M_GEN7_ITEMS) && id >= GEN7_FIRST_ITEM && id < GEN7_FIRST_ITEM + GEN7_NEW_ITEMS) return 1;
    return colo_gen4_rules() && (gen6_rules() || colo_mechanic(M_ITEMS)) && id >= GEN6_FIRST_ITEM && id < GEN6_FIRST_ITEM + GEN6_NEW_ITEMS;
}

/* With the Fairy type (the room's rules file, host/types.c), its moves too, which both games take from that file: Disarming
 * Voice, Draining Kiss, Play Rough, Fairy Wind, Moonblast, Dazzling Gleam and Baby-Doll Eyes, by Colosseum's numbers (the
 * launcher's src/generations.js: 3 past their own) */
static int fairy_move(u32 id)
{
    extern int colo_types_on(void);
    static const u16 FAIRY_MOVES[] = { 577, 580, 586, 587, 588, 608, 611 };
    if (!colo_types_on()) return 0;
    for (size_t i = 0; i < sizeof FAIRY_MOVES / sizeof FAIRY_MOVES[0]; i++) if (FAIRY_MOVES[i] == id) return 1;
    return 0;
}
int colo_cross_move(u32 id)
{
    return (id >= 1 && id <= LAST_MOVE)
        || (colo_gen4_rules() && id >= LATER_MOVE && id <= LATER_LAST_MOVE)
        || (gen6_rules() && id >= GEN6_MOVE && id <= GEN6_LAST_MOVE)
        || (gen7_rules() && id >= GEN7_MOVE && id <= GEN7_LAST_MOVE)
        || fairy_move(id);
}

int colo_cross_letter(u16 c)
{
    return (c >= 0x20 && c <= 0x7E) || (c >= 0xA0 && c <= 0x17F) || c == 0x2640 || c == 0x2642 || (c >= 0x3041 && c <= 0x30FE);
}

/* the team builder's default set (src/team-sets.js defaultSet): a Hardy nature, not shiny against trainer 0 */
static void default_member(u32 species, ColoCrossMember* m)
{
    memset(m, 0, sizeof *m);
    m->species = species;
    m->rnd = 0x00190000u;   /* % 25 = 0, Hardy; 0x19 ^ 0 is 8 or more, not shiny */
    m->trainer = 0;
    m->ball = CROSS_DEFAULT_BALL;
    m->friendship = 255;
    for (int k = 0; k < 6; k++) m->ivs[k] = IV_MOST;
}

int colo_cross_member(int side, int slot, u32 species, const ColoCrossMember* in, ColoCrossMember* out)
{
    static int said, said6;
    if (!said && colo_gen4_rules()) {
        said = 1;   /* (the launcher looks for these words: this game's set has them) */
        colo_log("online: crossplay set: the fourth generation's under Platinum's rules\n");
    }
    if (!said6 && gen6_rules()) {
        said6 = 1;
        colo_log("online: crossplay set: generations 5 and 6 under X and Y's rules\n");
    }
    if (!colo_cross_species(species)) {
        colo_log("online: crossplay: %d.%d species %u isn't one both games have: left out\n", side, slot, species);
        return 0;
    }
    if (!in || in->species != species) {
        colo_log("online: crossplay: %d.%d species %u has no member line: the default set\n", side, slot, species);
        default_member(species, out);
        return 1;
    }
    *out = *in;
    ColoCrossMember* m = out;
    if (m->ball < 1 || m->ball > BALLS) {
        colo_log("online: crossplay: %d.%d ball %u isn't one both games have: a Poke Ball\n", side, slot, m->ball);
        m->ball = CROSS_DEFAULT_BALL;
    }
    if (m->ability != 0 && !(m->ability == 1 && colo_cross_second_ability(species)) && !(m->ability == 2 && colo_species_hidden_of(species))) {
        colo_log("online: crossplay: %d.%d ability slot %u isn't one species %u has: the first\n", side, slot, m->ability, species);
        m->ability = 0;
    }
    if (m->item != 0 && !colo_cross_item(m->item)) {
        colo_log("online: crossplay: %d.%d item %u isn't one both games have alike: none\n", side, slot, m->item);
        m->item = 0;
    }
    if (m->friendship > 255) {
        colo_log("online: crossplay: %d.%d friendship %u: 255\n", side, slot, m->friendship);
        m->friendship = 255;
    }
    for (int k = 0; k < 6; k++)
        if (m->ivs[k] > IV_MOST) {
            colo_log("online: crossplay: %d.%d IV %u: %u\n", side, slot, m->ivs[k], (u32)IV_MOST);
            m->ivs[k] = IV_MOST;
        }
    u32 effort = 0;
    int over = 0;
    for (int k = 0; k < 6; k++) { effort += m->evs[k] <= EV_MOST ? m->evs[k] : 0; over |= m->evs[k] > EV_MOST; }
    if (over || effort > EV_TOTAL) {
        colo_log("online: crossplay: %d.%d EVs over %u each or %u in all: none\n", side, slot, (u32)EV_MOST, (u32)EV_TOTAL);
        memset(m->evs, 0, sizeof m->evs);
    }
    /* the moves both games have, in order and each once */
    u32 moves[4] = {0}, ups[4] = {0}, count = 0;
    for (int k = 0; k < 4; k++) {
        u32 id = in->moves[k];
        if (id == 0) continue;
        int again = 0;
        for (u32 i = 0; i < count; i++) again |= moves[i] == id;
        if (!colo_cross_move(id) || again) {
            colo_log("online: crossplay: %d.%d move %u %s: left out\n", side, slot, id, again ? "twice" : "isn't one both games have");
            continue;
        }
        moves[count] = id; ups[count++] = in->ups[k] <= PP_UPS ? in->ups[k] : 0;
    }
    memcpy(m->moves, moves, sizeof moves); memcpy(m->ups, ups, sizeof ups);
    int length = 0, good = m->nickname[0] != 0;
    for (; length < CROSS_NICKNAME && m->nickname[length]; length++) good &= colo_cross_letter(m->nickname[length]);
    if (m->nickname[0] && !good) colo_log("online: crossplay: %d.%d nickname has a letter outside the set: none\n", side, slot);
    if (!good) memset(m->nickname, 0, sizeof m->nickname);
    m->nickname[CROSS_NICKNAME] = 0;
    return 1;
}

void colo_cross_make(gptr pokemon, const ColoCrossMember* m, gptr nickname)
{
    pokemonSetStatus(pokemon, 0, 0x6F, 0, m->rnd);           /* personality: nature, gender, shininess */
    pokemonSetStatus(pokemon, 0, 0x75, 0, m->trainer);       /* original trainer */
    pokemonSetStatus(pokemon, 0, 0x73, 0, m->ball);
    pokemonSetStatus(pokemon, 0, 0xB7, 0, m->ability == 1);
    colo_pokemon_set_hidden(pokemon, m->ability == 2);   /* (its hidden ability: host/species.c) */
    pokemonSetStatus(pokemon, 0, 0x82, 0, m->item);
    pokemonSetStatus(pokemon, 0, 0x99, 0, m->friendship);
    for (u32 k = 0; k < 6; k++) pokemonSetStatus(pokemon, 0, 0x93 + k, 0, m->ivs[k]);
    for (u32 k = 0; k < 6; k++) pokemonSetStatus(pokemon, 0, 0x8D + k, 0, m->evs[k]);
    u32 count = 0;
    while (count < 4 && m->moves[count]) count++;
    /* with none, the moves pokemonCreate gave it: those it learned on the way up */
    if (count)
        for (u32 k = 0; k < 4; k++) {
            if (k >= count) { pokemonWazaInit(pokemon, k); continue; }
            pokemonWazaCreate(pokemon, k, m->moves[k]);
            pokemonSetStatus(pokemon, 0, 0x81, k, m->ups[k]);
            pokemonSetStatus(pokemon, 0, 0x80, k, 0xFF);     /* full: the game keeps it to the most the PP Ups allow */
        }
    if (m->nickname[0]) {
        int length = 0;
        for (; length < CROSS_NICKNAME && m->nickname[length]; length++) wr16(nickname + (u32)length * 2, m->nickname[length]);
        wr16(nickname + (u32)length * 2, 0);
        pokemonSetStatus(pokemon, 0, 0x77, 0, nickname);
    }
}
