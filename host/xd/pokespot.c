/* XD: more Pokemon at the Poke Spots (on unless COLO_POKESPOT_POOL=0, the launcher's "More Poke Spot Pokemon"
 * switch).
 *
 * On the disc each Poke Spot (esaba.cpp; esabapokemondata_E1 to E3: Rock, Oasis, Cave) draws from three species, with
 * Munchlax and Bonsly (esabapokemondata_EX) as rare visitors to any of them. With the switch on, when a Pokemon comes
 * to eat (_esabaAppearPokemonSub and Sub2, patches/series-xd/370-xd-pokespot-pool.patch) the spot draws instead from
 * every species the game has that a player could meet in the wild:
 *   - each first form, and each Pokemon that doesn't evolve: no Pokemon some other species of the table evolves into
 *     (host/evolutions.c's added evolutions count, and so do Leafeon and Glaceon, which Eevee's full row can't hold);
 *   - not a legendary or mythical Pokemon, nor Munchlax and Bonsly, which keep their own chance as on the disc;
 *   - the later generations' Pokemon (host/xd/packs.c's rows) when the player has them, and packs' own Pokemon.
 * Each spot has its own share, by type: the Cave a Pokemon with any of Poison, Ghost, Dark, Psychic, Steel, Ice,
 * Dragon or Fighting; else the Oasis one with any of Water, Grass, Bug or Electric; else the Rock spot (Normal, Ground,
 * Rock, Fire and Flying). The disc's own three of each spot stay at their spot. A Pokemon that is easy to catch comes
 * more often (its weight is 1 + catch rate / 64, so 1 to 4), and the spot's own three most often (8 each).
 *
 * The draw takes one HSD_Rand, as the disc's draw does, so a recorded run plays the same. With the switch off nothing
 * is drawn here and the disc's tables are used. The battle (_fightTrainerCreateDeckWildPoke) gives a Pokemon that
 * isn't one of the spot's three a level in the spot's range (the patch).
 *
 * A visitor of the pool's has no field model on the disc. The spots' scripts (esaba_A/B/C) show the visitor with a
 * branch for each species they know: their three, Munchlax and Bonsly, each setting the wild Pokemon's person to that
 * species' field model (a people model in people_archive.fsys), shiny colours if it's rare, and showing it. Any other
 * species fell through every branch and stayed hidden: "It's a wild GROWLITHE!" by an empty snack. When the script asks
 * for its visitor (patches/series-xd/450-xd-pokespot-field-models.patch), colo_pokespot_field does what a branch does
 * for one it has none for, with a field model made from the visitor's battle model. The disc's own field models are
 * just that: Sandshrew's is its battle model's joints, meshes and textures with only its idle clip, at the clip's
 * index in the battle model. Ours keeps the whole battle model (the one a battle shows, a pack's or a Battle Revolution
 * model too) with each clip slot pointing at its idle, so whatever clip the people code plays is the idle. It's an
 * entry of an archive of the port's (pokespot_people.fsys, handle PEOPLE_ARCHIVE in GSfsys.toc), made when it's needed;
 * floorReadResourceID reads it from there, not people_archive (the patch), and GSfsys forgets the archive's last
 * header before it holds the next visitor (colo_fsys_forget, the patch). The floor frees the model as it does every
 * people model it reads. Shiny colours are the battle model's, as the scripts' own table (_pokeRareCol) has for their three.
 *
 * Test aids: COLO_POKESPOT_LOG=1 logs each draw and field model. COLO_XD_TEST_POKESPOT=N:PLACE:SPECIES puts that
 * species at that spot (esabaSetPokemon, as the debug menu's dbgMenuMenuTestEsabaSet does) with 10 Poke Snacks after N
 * field frames (N:PLACE:SPECIES:shiny, with a personality that makes it shiny); its notice waits for A.
 * COLO_XD_TEST_POKESPOT=N:PLACE:draw:K makes K draws at it instead (the last one stays) and logs them.
 * COLO_XD_TEST_POKESPOT=N:PLACE:arrive:S empties the spot, puts S Poke Snacks in it and sets its step count so the
 * player's next step brings a visitor as in play (_esabaAppearPokemon), then logs the spot's snacks and visitor each
 * time they change (the last arrive's spot only). Several, with ';' between them, are each made once. */
#include "../colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    SPOTS = 3, ENTRY = 12, E_SPECIES = 2, MAX_SPECIES = 4096, MUNCHLAX = 413, BONSLY = 414,
    SPECIES_SIZE = 0x124, SP_CATCH = 0x01, SP_NATIONAL = 0x12, SP_TYPES = 0x30, SP_EVOLUTIONS = 0xA6, EVOLUTIONS = 5, EVOLUTION_SIZE = 6,
    OWN_WEIGHT = 8,
    T_FIGHTING = 1, T_FLYING = 2, T_POISON = 3, T_BUG = 6, T_GHOST = 7, T_STEEL = 8, T_WATER = 11, T_GRASS = 12, T_ELECTRIC = 13,
    T_PSYCHIC = 14, T_ICE = 15, T_DRAGON = 16, T_DARK = 17,
    ROCK = 0, OASIS = 1, CAVE = 2
};
#define SPECIES_TABLE 0x804EA638u   /* pokemon_data (host/xd/packs.c may point it at a bigger copy) */
#define SPECIES_COUNT 0x804EA634u   /* pokemon_data_number */
/* each spot's table: esabapokemondata_E1 (Rock) to E3 (Cave), and their counts */
static const u32 SPOT_TABLE[SPOTS] = { 0x804E89BCu, 0x804E89B0u, 0x804E89A4u };
static const u32 SPOT_COUNT[SPOTS] = { 0x804E89B8u, 0x804E89ACu, 0x804E89A0u };
static const char* const SPOT_NAME[SPOTS] = { "Rock", "Oasis", "Cave" };
/* each spot's state: esabadata's 0x1C-byte rows of flag ids (snacks, steps at +4, ..., species at +0xC); the flags'
 * table (6 bytes each, the width in the first); esabaappdata (a visitor comes once the steps reach limitB, at +2) */
#define ESABA_DATA 0x804E898Cu
#define ESABA_FLAGS 0x804E8A14u
#define ESABA_APP 0x804E89C4u
enum { SPOT_DATA_SIZE = 0x1C, D_STEPS = 0x4, D_SPECIES = 0xC, APP_LIMIT_B = 0x2 };

static const u16 LEGENDARIES[] = { 144, 145, 146, 150, 151, 243, 244, 245, 249, 250, 251, 377, 378, 379, 380, 381, 382, 383, 384, 385, 386,
    480, 481, 482, 483, 484, 485, 486, 487, 488, 489, 490, 491, 492, 493,
    494, 638, 639, 640, 641, 642, 643, 644, 645, 646, 647, 648, 649,
    716, 717, 718, 719, 720, 721,
    772, 773, 785, 786, 787, 788, 789, 790, 791, 792, 793, 794, 795, 796, 797, 798, 799, 800, 801, 802, 803, 804, 805, 806, 807 };
/* Evolutions the table can't hold, by National Pokedex number (host/randomizer.c's): Eevee's five places are full */
static const u16 UNHELD[] = { 470, 471, 700 };

extern u32 HSD_Rand(void);
extern int colo_pokemon_packs_species(u32 id);
extern int colo_pokemon_packs_generation_species(u32 id);

extern u32 esabaGetEsaNum(s32 place);
extern u16 esabaGetPokemonID(s32 place);

static int on = -1, log_on = -1;
static int watching = -1;   /* the spot COLO_XD_TEST_POKESPOT's arrive watches */
static u8 evolved[MAX_SPECIES];

static gptr row(u32 id) { return rd32(SPECIES_TABLE) + id * SPECIES_SIZE; }
static u32 species_count(void)
{
    u32 n = rd32(SPECIES_TABLE) && rd32(SPECIES_COUNT) ? rd32(rd32(SPECIES_COUNT)) : 0;
    return n > MAX_SPECIES ? MAX_SPECIES : n;
}
static u32 spot_count(u32 place) { gptr p = rd32(SPOT_COUNT[place]); return p ? rd32(p) : 0; }
static u16 spot_species(u32 place, u32 k) { return rd16(rd32(SPOT_TABLE[place]) + k * ENTRY + E_SPECIES); }

int colo_pokespot_pool_on(void)
{
    if (on < 0) {
        const char* e = getenv("COLO_POKESPOT_POOL");
        on = !(e && !strcmp(e, "0"));
        log_on = getenv("COLO_POKESPOT_LOG") != NULL;
        if (on) colo_log("pokespot: more Poke Spot Pokemon\n");
    }
    return on;
}

/* patches/series-xd/930: a visitor eats one Poke Snack as it comes and stays until the player meets it, instead of
 * eating one every so many steps and leaving with the last (on unless COLO_POKESPOT_STAY=0, which keeps the disc's) */
int colo_pokespot_stay(void)
{
    static int stay = -1;
    if (stay < 0) {
        const char* e = getenv("COLO_POKESPOT_STAY");
        stay = !(e && !strcmp(e, "0"));
        if (stay) colo_log("pokespot: visitors eat one snack and stay\n");
    }
    return stay;
}

static int listed(const u16* list, u32 n, u32 number)
{
    for (u32 i = 0; i < n; i++) if (list[i] == number) return 1;
    return 0;
}

/* The spot whose own three include a species, or -1 */
static int own_spot(u32 id)
{
    for (u32 p = 0; p < SPOTS; p++)
        for (u32 k = 0, n = spot_count(p); k < n && k < 16; k++) if (spot_species(p, k) == id) return (int)p;
    return -1;
}

static int has_type(const u8* t, u8 a, u8 b, u8 c, u8 d)
{
    for (int i = 0; i < 2; i++) if (t[i] == a || t[i] == b || t[i] == c || t[i] == d) return 1;
    return 0;
}

/* Which spot a species of the pool goes to, by its types */
static u32 type_spot(u32 id)
{
    const u8 t[2] = { rd8(row(id) + SP_TYPES), rd8(row(id) + SP_TYPES + 1) };
    if (has_type(t, T_POISON, T_GHOST, T_DARK, T_PSYCHIC) || has_type(t, T_STEEL, T_ICE, T_DRAGON, T_FIGHTING)) return CAVE;
    if (has_type(t, T_WATER, T_GRASS, T_BUG, T_ELECTRIC)) return OASIS;
    return ROCK;
}

/* What every species of the table evolves into, marked in evolved[] */
static void mark_evolved(u32 count)
{
    memset(evolved, 0, sizeof evolved);
    for (u32 id = 1; id < count; id++) {
        for (u32 e = 0; e < EVOLUTIONS; e++) {
            gptr at = row(id) + SP_EVOLUTIONS + e * EVOLUTION_SIZE;
            u32 to = rd16(at + 4);
            if (rd8(at) && to && to != id && to < count) evolved[to] = 1;
        }
    }
}

/* A species of the pool's weight at a spot, or 0 if it isn't in that spot's pool */
static u32 weight(u32 place, u32 id)
{
    u32 number = rd16(row(id) + SP_NATIONAL), rate = rd8(row(id) + SP_CATCH);
    if (!number || !rate || id == MUNCHLAX || id == BONSLY) return 0;
    int own = own_spot(id);
    if (own >= 0) return own == (int)place ? OWN_WEIGHT : 0;
    if (evolved[id]) return 0;
    int pack = colo_pokemon_packs_species(id) && !colo_pokemon_packs_generation_species(id);
    if (!pack && (listed(LEGENDARIES, sizeof LEGENDARIES / sizeof *LEGENDARIES, number) || listed(UNHELD, sizeof UNHELD / sizeof *UNHELD, number)))
        return 0;
    if (type_spot(id) != place) return 0;
    return 1 + rate / 64;
}

/* patches/series-xd/370: the species a Poke Spot's new visitor is, or 0 for the disc's own draw */
u16 colo_pokespot_pick(u16 place)
{
    extern u16 colo_story_spot(u32 place);
    int pool = colo_pokespot_pool_on();
    if (place >= SPOTS) return 0;
    u16 edited = colo_story_spot(place);
    if (edited) {
        if (log_on) colo_log("pokespot: %s spot draws species %u from the Story editor\n", SPOT_NAME[place], edited);
        return edited;
    }
    if (!pool) return 0;
    u32 count = species_count(), total = 0, n = 0;
    if (!count) return 0;
    mark_evolved(count);
    for (u32 id = 1; id < count; id++) { u32 w = weight(place, id); total += w; n += w != 0; }
    if (!total) return 0;
    u32 roll = (u16)HSD_Rand() % total;
    for (u32 id = 1; id < count; id++) {
        u32 w = weight(place, id);
        if (roll < w) {
            if (log_on) colo_log("pokespot: %s spot draws species %u (national %u) of %u species\n", SPOT_NAME[place], id, rd16(row(id) + SP_NATIONAL), n);
            return (u16)id;
        }
        roll -= w;
    }
    return 0;
}

/* Test aid: COLO_XD_TEST_POKESPOT (above), from host/xd/warp.c's field frames */
static int test_one(const char* e, int frames)
{
    int after = 0;
    unsigned place = 0;
    char what[16] = { 0 };
    int count = -1;   /* draw's K, arrive's S */
    if (sscanf(e, "%d:%u:%15[^:]:%d", &after, &place, what, &count) < 3 || frames <= after || place >= SPOTS) return 0;
    colo_pokespot_pool_on();
    extern void esabaSetPokemon(u16 place, u16 id);
    extern void esabaSetEsaNum(s32 place, s32 n);
    extern u32 GSflagGet(u32 id);
    extern void GSflagSet(u32 id, u32 value);
    gptr data = rd32(ESABA_DATA);
    {   /* where each spot keeps its state (esabadata's flags: snacks, steps, species, personality) and their widths */
        gptr flags = rd32(ESABA_FLAGS);
        for (u32 p = 0; data && p < SPOTS; p++) {
            u32 id = rd32(data + p * SPOT_DATA_SIZE + D_SPECIES);
            colo_log("pokespot: %s spot: own %u species, species flag %u (%u bits), now %u\n", SPOT_NAME[p], spot_count(p), id,
                     flags ? rd8(flags + id * 6) & 0x3F : 0, GSflagGet(id));
        }
    }
    esabaSetEsaNum((s32)place, !strcmp(what, "arrive") && count >= 0 ? count : 10);
    if (!strcmp(what, "arrive") && data) {
        /* no visitor, and the step count at limitB: the player's next step calls _esabaAppearPokemon */
        u32 limit = rd16(rd32(ESABA_APP) + APP_LIMIT_B);
        esabaSetPokemon((u16)place, 0);
        GSflagSet(rd32(data + place * SPOT_DATA_SIZE + D_STEPS), limit);
        watching = (int)place;
        colo_log("pokespot: test: %u snacks at the %s spot and its steps at %u, a visitor comes with the next step\n",
                 esabaGetEsaNum((s32)place), SPOT_NAME[place], limit);
        return 1;
    }
    if (!strcmp(what, "draw")) {
        int draws = count >= 0 ? count : 1, was = log_on;
        u16 last = 0;
        log_on = 1;
        for (int i = 0; i < draws; i++) { u16 s = colo_pokespot_pick((u16)place); if (s) last = s; }
        log_on = was;
        if (last) esabaSetPokemon((u16)place, last);
        colo_log("pokespot: test: %d draws at the %s spot, the last (%u) stays\n", draws, SPOT_NAME[place], last);
    } else {
        u16 species = (u16)strtoul(what, NULL, 0);
        esabaSetPokemon((u16)place, species);
        int shiny = strstr(e, ":shiny") != NULL;
        if (shiny) {   /* the first personality (high half, low half 0) that is shiny with the player's ids */
            extern void esabaSetPokemonRnd(s32 place, u32 rnd);
            extern u8 esabaGetPokemonIsRare(s32 place);
            u32 hi = 0;
            for (; hi < 0x10000; hi++) { esabaSetPokemonRnd((s32)place, hi << 16); if (esabaGetPokemonIsRare((s32)place)) break; }
            if (hi == 0x10000) shiny = 0;
        }
        colo_log("pokespot: test: species %u%s at the %s spot after %d frames\n", species, shiny ? " (shiny)" : "", SPOT_NAME[place], frames);
    }
    return 1;
}

void colo_pokespot_test(int frames)
{
    static unsigned done;   /* a bit for each entry (';' between them), each made once */
    const char* all = getenv("COLO_XD_TEST_POKESPOT");
    for (int k = 0; all && *all && k < 32; k++) {
        const char* end = strchr(all, ';');
        char one[64];
        snprintf(one, sizeof one, "%.*s", end ? (int)(end - all) : (int)strlen(all), all);
        if (!(done & 1u << k) && test_one(one, frames)) done |= 1u << k;
        all = end ? end + 1 : NULL;
    }
    if (watching >= 0) {   /* arrive: log the watched spot's snacks and visitor as they change */
        static u32 last_snacks = ~0u, last_species = ~0u;
        u32 snacks = esabaGetEsaNum(watching), species = esabaGetPokemonID(watching);
        if (snacks != last_snacks || species != last_species) {
            last_snacks = snacks;
            last_species = species;
            colo_log("pokespot: test: frame %d, %s spot: %u snacks, visitor %u\n", frames, SPOT_NAME[watching], snacks, species);
        }
    }
}

/* ---- a visitor's field model ---- */

enum {
    PEOPLE_ARCHIVE = 0xEFE,          /* our archive's handle: after the disc's (to 0xADD), before host/xd/cries.c's and packs' */
    PEOPLE_ROOM = 16u << 20,         /* the largest field model it holds */
    PEOPLE_TYPE = 2,                 /* a people model's fsys type (people_archive's entries') */
    FIELD_ID_BASE = 0xA000,          /* our models' resource ids: FIELD_ID, with a people model's type bits */
    PKX_TYPE_XD = 0xC, PKX_HEAD = 0x84, PKX_SECTION = 0xD0, SECTION_COUNT = 4, SECTION_MOTIONS = 0x8C, MOTIONS = 8,
    PKX_SWAP = 0x70, PKX_MOD = 0x80, UNOWN = 0xC9, DEOXYS = 0x19A, RARE_ROW = 12,
    S_MODELS = 0, SET_ANIMS = 4, SET_LISTS = 3   /* a model set's joint, then its animation, material and shape lists */
};
#define FIELD_ID(species) ((u32)(FIELD_ID_BASE + (species)) << 16 | 0x0400u)
#define MODEL_TABLE 0x8040D0A8u    /* pokemon_pkx_data: {group, resource} by model id */
#define MODEL_COUNT 0x804E84F8u    /* pokemon_pkx_data_number */
#define UNOWN_TABLE 0x8040FD08u    /* unknown_pokemon_pkx_data: Unown's letters */
#define UNOWN_COUNT 0x804E8510u
#define RARE_TABLE 0x8040FDE8u     /* rare_pokemon_pkx_data: {model id, -, group, resource}, separate shiny models */
#define RARE_COUNT 0x804E8518u
#define DEOXYS_TABLE 0x80412F60u      /* deoxys_pokemon_pkx_data: Deoxys's forms, then its shiny ones */
#define DEOXYS_COUNT 0x804E8520u
#define RARE_DEOXYS_TABLE 0x80412F80u
#define RARE_DEOXYS_COUNT 0x804E8528u
#define EX_TABLE 0x804E8998u       /* esabapokemondata_EX: Munchlax and Bonsly */
#define EX_COUNT 0x804E8994u
#define SP_PKX 0x2C                /* a species row's model id */
/* the wild Pokemon's person at each spot, as the script names it (its GIRI list: {room's group, person}) */
static const u32 SPOT_GROUP[SPOTS] = { 0x82B, 0x82C, 0x82D };
static const u32 SPOT_PERSON[SPOTS] = { 3, 1, 3 };

extern u8 esabaGetPokemonIsRare(s32 place);
extern u32 esabaGetPokemonRnd(s32 place);
extern u8 pokemonGetAnnonKatati(u32 rnd);
extern u32 floorGetCurrentGroupID(void);
extern u32 peopleGetHumanID(u32 group, u32 id);
extern u8 floorReadCharacter(u32 group, u32 id, u32 model);
extern u8 peopleReadObject(u32 group, u32 id, u32 model);
extern s32 peopleSetMotion(u32 group, u32 id, s32 motion, s32 frame, u8 loop);
extern void peopleSetDisp(u32 group, u32 id, u8 disp);
extern gptr GSresGetResource(u32 group, u32 id);
extern void GSmodelEnableColorSwap(gptr model, gptr channels);
extern void GSmodelEnableModulation(gptr model, gptr color);
extern u32 colo_pack_model(u32 index, u32 variant, gptr group, gptr resource);
extern void colo_pokemon_packs_open(int entry);
extern u8 colo_fsys_forget(u32 id);

static int people_entry = -1;
static u8* people_file;          /* the archive's bytes now */
static u32 people_species;       /* whose field model it holds */
static u32 people_rnd;           /* its personality (for Unown's letter) */
static int people_rare, people_own_shiny;   /* for a shiny visitor (its shiny model of its own, or not) */
static u8 people_swap[4], people_mod[4];    /* its shiny colours */
static gptr scratch;             /* guest bytes: colo_pack_model's answers, the colour swap and modulation */

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u16 be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }
static void put32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u32 align32(u32 n) { return (n + 31) & ~31u; }
static int prepare_people(u32 species, int rare, u32 rnd);

/* At the disc's opening (host/xd/packs.c's colo_pokemon_packs_init): our archive's file, empty until a visitor needs it */
void colo_pokespot_init(void)
{
    if (people_entry >= 0) return;
    people_entry = colo_disc_add_space("pokespot_people.fsys", PEOPLE_ROOM);
    if (people_entry < 0) colo_log("pokespot: no room for the visitors' field models\n");
}

/* Its handle for GSfsys.toc (host/xd/packs.c's extend_toc), or 0 */
u32 colo_pokespot_people_archive(void) { return people_entry >= 0 ? PEOPLE_ARCHIVE : 0; }

/* patches/series-xd/450: where floorReadResourceID reads a people model from (0x9A, people_archive, for all but ours).
 * Continuing a save made inside a Poke Spot restores the visitor's saved FIELD_ID (peopleRestoreAnywaySaveData) before
 * the spot's script calls cmpEsaba(0x11) / colo_pokespot_field, so build the archive on demand here. If a FIELD_ID
 * cannot be built (e.g. a removed pack's species), return 0 instead of 0x9A so GSfsysReadID never falls back to reading
 * the whole people_archive.fsys into heap 3. */
u32 colo_pokespot_people_group(u32 id)
{
    if ((id & 0xFFFFu) != 0x0400u || (id >> 16) <= FIELD_ID_BASE) return 0x9A;
    u32 species = (id >> 16) - FIELD_ID_BASE;
    if (species >= MAX_SPECIES) return 0x9A;
    int rare = 0;
    u32 rnd = 0, group = floorGetCurrentGroupID();
    for (u32 place = 0; place < SPOTS; place++) {
        if (SPOT_GROUP[place] == group && esabaGetPokemonID((s32)place) == species) {
            rare = esabaGetPokemonIsRare((s32)place) != 0;
            rnd = esabaGetPokemonRnd((s32)place);
            break;
        }
    }
    if (!prepare_people(species, rare, rnd)) {
        colo_log("pokespot: field model %#x (species %u) unavailable\n", id, species);
        return 0;
    }
    return PEOPLE_ARCHIVE;
}

/* A whole archive by its handle (GSfsys.toc's 16-byte rows: {handle, name}; the file is the name + ".fsys"), the
 * caller's to free, or NULL */
static u8* archive_file(u32 handle, u32* out_n)
{
    u32 off, n; int dir;
    int toc = colo_fst_find("/GSfsys.toc", &off, &n);
    if (toc < 0 || n < 0x20) return NULL;
    u8* t = malloc(n);
    if (!t || colo_disc_read(t, off, n) != (s64)n) { free(t); return NULL; }
    u32 count = be32(t + 8), table = be32(t + 0x10);
    char path[64] = { 0 };
    for (u32 i = 0; table < n && i < (n - table) / 16 && i < count; i++) {
        const u8* row = t + table + i * 16;
        u32 name = be32(row + 4);
        if (be32(row) != handle || name >= n) continue;
        snprintf(path, sizeof path, "/%.*s.fsys", (int)strnlen((const char*)t + name, n - name), (const char*)t + name);
        break;
    }
    free(t);
    int e = path[0] ? colo_fst_find(path, &off, &n) : -1;
    if (e < 0) return NULL;
    colo_pokemon_packs_open(e);   /* (a Battle Revolution model's archive is made when it's first opened: host/packlooks.c) */
    if (!colo_fst_entry(e, &off, &n, &dir) || dir || n < 0x60) return NULL;
    u8* f = malloc(n);
    if (!f || colo_disc_read(f, off, n) != (s64)n) { free(f); return NULL; }
    *out_n = n;
    return f;
}

/* An fsys entry's LZSS (Okumura's, as host/hdmodels.c reads it: a 4096-byte window from 0xFEE, flag bits low first, 1 a
 * literal) unpacked, the caller's to free, or NULL */
static u8* lzss_read(const u8* p, u32 stored, u32* out_n)
{
    if (stored < 16 || memcmp(p, "LZSS", 4)) return NULL;
    u32 want = be32(p + 4), i = 16, o = 0, r = 0xFEE, flags = 0;
    u8 ring[4096];
    memset(ring, 0, sizeof ring);
    u8* out = malloc(want ? want : 1);
    while (out && i < stored && o < want) {
        if (!((flags >>= 1) & 0x100)) { flags = p[i++] | 0xFF00u; if (i >= stored) break; }
        if (flags & 1) { u8 c = p[i++]; out[o++] = c; ring[r] = c; r = (r + 1) & 0xFFF; }
        else {
            if (i + 1 >= stored) break;
            u32 a = p[i], b = p[i + 1], off = a | (b & 0xF0) << 4, len = (b & 0xF) + 3;
            i += 2;
            for (u32 k = 0; k < len && o < want; k++) { u8 c = ring[(off + k) & 0xFFF]; out[o++] = c; ring[r] = c; r = (r + 1) & 0xFFF; }
        }
    }
    if (out && o != want) { free(out); return NULL; }
    *out_n = want;
    return out;
}

/* An archive's entry by its resource id (or its only one), unpacked; the caller's to free, or NULL */
static u8* archive_entry(const u8* f, u32 n, u32 id, u32* out_n)
{
    if (memcmp(f, "FSYS", 4)) return NULL;
    u32 count = be32(f + 0xC), table = be32(f + 0x18), list = table + 4 <= n ? be32(f + table) : n;
    if (list > n || count > (n - list) / 4) return NULL;
    for (u32 k = 0; k < count; k++) {
        u32 r = be32(f + list + k * 4);
        if (r > n - 0x28 || (be32(f + r) != id && count != 1)) continue;
        u32 off = be32(f + r + 4), size = be32(f + r + 8), flags = be32(f + r + 0xC), stored = be32(f + r + 0x14);
        if (off > n) return NULL;
        if (flags & 0x80000000u) return stored > n - off ? NULL : lzss_read(f + off, stored, out_n);
        if (size > n - off) return NULL;
        u8* o = malloc(size);
        if (o) { memcpy(o, f + off, size); *out_n = size; }
        return o;
    }
    return NULL;
}

/* The battle model (an XD pkx) the game would load for a model id (a species row's, or a form's: host/pokemonlook.c),
 * as ModelSequence picks it (a pack's or a Battle Revolution model first: host/xd/packs.c's colo_pack_model). rnd: the
 * personality (Unown's letter, Deoxys's form). *own_shiny: it's a shiny model of its own, shown as it is. The caller's
 * to free, or NULL. */
u8* colo_battle_pkx(u32 id, int rare, u32 rnd, int* own_shiny, u32* out_n)
{
    u32 group = 0, resource = 0;
    *own_shiny = 0;
    if (!scratch) scratch = colo_low_alloc(16);
    u32 pack = scratch ? colo_pack_model(id, (u32)rare, scratch, scratch + 4) : 0;
    if (pack) { group = rd32(scratch); resource = rd32(scratch + 4); *own_shiny = pack == 2; }
    else if (id && id < rd32(MODEL_COUNT)) {
        gptr at = MODEL_TABLE + id * 8;
        if (id == UNOWN && rd32(UNOWN_COUNT)) at = UNOWN_TABLE + (pokemonGetAnnonKatati(rnd) % rd32(UNOWN_COUNT)) * 8;
        else if (id == DEOXYS && rare && rd32(RARE_DEOXYS_COUNT)) { at = RARE_DEOXYS_TABLE + (rnd % rd32(RARE_DEOXYS_COUNT)) * 8; *own_shiny = 1; }
        else if (id == DEOXYS && rd32(DEOXYS_COUNT)) at = DEOXYS_TABLE + (rnd % rd32(DEOXYS_COUNT)) * 8;
        group = rd32(at); resource = rd32(at + 4);
        for (u32 i = 0; rare && !*own_shiny && i < rd32(RARE_COUNT); i++) {
            gptr r = RARE_TABLE + i * RARE_ROW;
            if (rd16(r) == id && rd32(r + 4) && rd32(r + 8)) { group = rd32(r + 4); resource = rd32(r + 8); *own_shiny = 1; break; }
        }
    }
    if (!group || !resource) return NULL;
    u32 fn = 0;
    u8* f = archive_file(group, &fn);
    u8* pkx = f ? archive_entry(f, fn, resource, out_n) : NULL;
    free(f);
    return pkx;
}

/* a species' */
static u8* battle_model(u32 species, int rare, u32 rnd, int* own_shiny, u32* out_n)
{
    return colo_battle_pkx(rd32(row(species) + SP_PKX) & 0xFFFF, rare, rnd, own_shiny, out_n);
}

/* The game's own battle model of a species (Colosseum's numbers), never a pack's or a Battle Revolution model: the model
 * table's archive and entry for its row's model id (host/packlooks.c reads its size class and idle box). The caller's
 * to free, or NULL. */
u8* colo_xd_own_model(u32 species, u32* out_n)
{
    extern u32 colo_xd_species(u32 species);
    u32 id = rd32(row(colo_xd_species(species)) + SP_PKX) & 0xFFFF;
    if (!id || id >= rd32(MODEL_COUNT) || id == UNOWN) return NULL;
    u32 group = rd32(MODEL_TABLE + id * 8), resource = rd32(MODEL_TABLE + id * 8 + 4), fn = 0;
    if (!group || !resource) return NULL;
    u8* f = archive_file(group, &fn);
    u8* pkx = f ? archive_entry(f, fn, resource, out_n) : NULL;
    free(f);
    return pkx;
}

/* A field model from a battle model: its .dat as it is, with every slot of its model's animation, material animation
 * and shape animation lists pointing at the idle's (ModelSequence::IdleMotion: the first motion of its first section),
 * so whichever the people code plays (floorOpenObject starts the first) is the idle. Its shiny colours to *swap and
 * *mod, as ModelSequence::LoadData reads them. The caller's to free, or NULL. */
static u8* field_model(const u8* x, u32 n, u8 swap[4], u8 mod[4], u32* out_n)
{
    if (n < PKX_HEAD || be16(x + 0x1A) != PKX_TYPE_XD) return NULL;
    u32 dat_n = be32(x), gpt = be32(x + 8), count = be32(x + 0x10);
    if (!count || count > 64) return NULL;
    u32 at = align32(PKX_HEAD + count * PKX_SECTION) + align32(gpt);
    if (at > n || dat_n > n - at || dat_n < 0x20) return NULL;
    u32 idle = 0;
    for (u32 k = 0, c = be32(x + PKX_HEAD + SECTION_COUNT); k < c && k < MOTIONS; k++) {
        const u8* m = x + PKX_HEAD + SECTION_MOTIONS + k * 8;
        if (be32(m)) { idle = be32(m + 4); break; }
    }
    for (int i = 0; i < 4; i++) { s32 v = (s32)be32(x + PKX_SWAP + i * 4); swap[i] = (u8)(v >= 0 && v < 4 ? v : i); }
    memcpy(mod, x + PKX_MOD, 4);
    mod[3] = 0xFF;
    u8* d = malloc(dat_n);
    if (!d) return NULL;
    memcpy(d, x + at, dat_n);
    /* the .dat: a 0x20-byte header (size, data size, relocations, roots, references), the data, its relocations, then
     * the roots ({offset, name}) and references, then their names */
    u32 data_n = be32(d + 4), relocs = be32(d + 8), roots = be32(d + 0xC), refs = be32(d + 0x10);
    u64 rt = 0x20 + (u64)data_n + (u64)relocs * 4, names = rt + ((u64)roots + refs) * 8;
    u8* data = d + 0x20;
    #define IN(o, len) ((u64)(o) + (len) <= data_n)
    int done = 0;
    for (u32 i = 0; names <= dat_n && i < roots && !done; i++) {
        u32 off = be32(d + rt + i * 8), name = be32(d + rt + i * 8 + 4);
        if (names + name >= dat_n || strncmp((const char*)d + names + name, "scene_data", dat_n - (names + name))) continue;
        if (!IN(off, 4)) break;
        u32 models = be32(data + off + S_MODELS);
        if (!models || !IN(models, 4)) break;
        u32 set = be32(data + models);
        if (!set || !IN(set, 4 + SET_LISTS * 4)) break;
        for (int l = 0; l < SET_LISTS; l++) {
            u32 list = be32(data + set + SET_ANIMS + l * 4), len = 0;
            if (!list) continue;
            while (IN(list + len * 4, 4) && be32(data + list + len * 4)) len++;
            if (idle >= len) continue;
            u32 v = be32(data + list + idle * 4);
            for (u32 k = 0; k < len; k++) put32(data + list + k * 4, v);
        }
        done = 1;
    }
    #undef IN
    if (!done) { free(d); return NULL; }
    *out_n = dat_n;
    return d;
}

/* Our archive with one people model in it, laid out as host/xd/packs.c's model_archive lays a pkx out */
static u8* people_archive(u32 id, const u8* dat, u32 dat_n, u32* out_n)
{
    u32 toc = 0x100, end = align32(toc + dat_n), n = end + 0x20;
    u8* f = calloc(1, n);
    if (!f) return NULL;
    memcpy(f, "FSYS", 4); put32(f + 4, 0x201); put32(f + 8, PEOPLE_ARCHIVE); put32(f + 0xC, 1);
    put32(f + 0x10, 0x80000000u); put32(f + 0x14, 3); put32(f + 0x18, 0x40); put32(f + 0x1C, toc); put32(f + 0x20, n);
    put32(f + 0x40, 0x60); put32(f + 0x44, 0x70); put32(f + 0x48, toc);
    put32(f + 0x60, 0x80);
    snprintf((char*)f + 0x70, 0x10, "pokespot");
    u8* r = f + 0x80;
    put32(r, id); put32(r + 4, toc); put32(r + 8, dat_n); put32(r + 0x14, dat_n);
    put32(r + 0x20, PEOPLE_TYPE); put32(r + 0x24, 0x70);
    memcpy(f + toc, dat, dat_n);
    memcpy(f + n - 4, "FSYS", 4);
    *out_n = n;
    return f;
}

/* Whether the spot's script has a branch for a species: its three, Munchlax and Bonsly */
static int scripted(u32 place, u32 species)
{
    for (u32 k = 0, n = spot_count(place); k < n && k < 16; k++) if (spot_species(place, k) == species) return 1;
    gptr ex = rd32(EX_TABLE), ex_n = rd32(EX_COUNT);
    for (u32 k = 0, n = ex && ex_n ? rd32(ex_n) : 0; k < n && k < 4; k++) if (rd16(ex + k * ENTRY + E_SPECIES) == species) return 1;
    return 0;
}

static int prepare_people(u32 species, int rare, u32 rnd)
{
    if (people_entry < 0 || !species || species >= species_count()) return 0;
    if (people_species == species && people_rare == rare && (species != UNOWN || people_rnd == rnd)) return 1;
    u32 pkx_n = 0, dat_n = 0, n = 0;
    int own_shiny = 0;
    u8 swap[4], mod[4];
    u8* pkx = battle_model(species, rare, rnd, &own_shiny, &pkx_n);
    u8* dat = pkx ? field_model(pkx, pkx_n, swap, mod, &dat_n) : NULL;
    u8* f = dat ? people_archive(FIELD_ID(species), dat, dat_n, &n) : NULL;
    free(pkx); free(dat);
    /* GSfsys keeps an archive's header from one read for the next: the last visitor's, which hasn't this one */
    if (!f || !colo_fsys_forget(PEOPLE_ARCHIVE) || !colo_disc_fill(people_entry, f, n)) {
        free(f);
        return 0;
    }
    free(people_file);
    people_file = f; people_species = species; people_rnd = rnd; people_rare = rare; people_own_shiny = own_shiny;
    memcpy(people_swap, swap, 4); memcpy(people_mod, mod, 4);
    return 1;
}

/* patches/series-xd/450: the script asks for its visitor (preprocess, before its branches). One it has no branch for is
 * set up here as a branch would: the person's model, shiny colours if it's rare, shown. */
void colo_pokespot_field(s32 place)
{
    colo_pokespot_pool_on();
    if (place < 0 || place >= SPOTS || people_entry < 0) return;
    u32 species = esabaGetPokemonID(place), group = SPOT_GROUP[place], who = SPOT_PERSON[place];
    if (!species || species >= species_count() || scripted((u32)place, species) || floorGetCurrentGroupID() != group) return;
    int rare = esabaGetPokemonIsRare(place) != 0;
    if (!prepare_people(species, rare, esabaGetPokemonRnd(place))) {
        colo_log("pokespot: %s spot: no field model for species %u\n", SPOT_NAME[place], species);
        return;
    }
    u32 id = FIELD_ID(species);
    u8 ok = peopleGetHumanID(group, who) == 0 ? floorReadCharacter(group, who, id) : peopleReadObject(group, who, id);
    gptr model = GSresGetResource(group, who);
    if (!ok || !model) {
        colo_log("pokespot: %s spot: species %u's field model didn't load\n", SPOT_NAME[place], species);
        return;
    }
    if (rare && !people_own_shiny && scratch) {   /* (as cmpPeople's 0x70 colours the scripts' three) */
        for (int i = 0; i < 4; i++) { wr8(scratch + 8 + i, people_swap[i]); wr8(scratch + 12 + i, people_mod[i]); }
        GSmodelEnableColorSwap(model, scratch + 8);
        GSmodelEnableModulation(model, scratch + 12);
    }
    peopleSetMotion(group, who, 0, 0, 1);
    peopleSetDisp(group, who, 1);
    if (log_on) colo_log("pokespot: %s spot: species %u (national %u) shown from its battle model%s\n", SPOT_NAME[place], species,
                         rd16(row(species) + SP_NATIONAL), rare ? ", shiny" : "");
}
