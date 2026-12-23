/* Story edits, a port feature: the launcher's Story editor changes the Pokemon the story's trainers battle with, and
 * what each shop sells, in both games. COLO_STORY_EDITS=file is the launcher's (src/story-edits.js compileEdits), made
 * from the player's chosen set of edits each time the game starts; with no file the game plays as the disc has it.
 *
 * The launcher works out every byte from the disc, so the game only puts them where they go. Lines:
 *   storyedits 1
 *   row DECK ROW HEX [shiny]  a trainer's Pokemon, its whole row: Colosseum's common_rel table of trainers' Pokemon
 *                             (DECK 0, 0x50 bytes), XD's decks' DPKM rows (DECK 1 the story, 2 Mt. Battle, 6 the Orre
 *                             Colosseum: getDeckResourceID's kinds; 0x20 bytes)
 *                             A row asks for its Pokemon's hidden ability with Colosseum's ability byte (0x00) 2, or
 *                             XD's last byte (0x1F) with 0x40; the disc's rows never have either. The Pokemon has it
 *                             where its species has one under the rules' mechanics, else its first ability
 *                             (host/species.c colo_trainer_hidden).
 *   quote DECK TRAINER SLOT HEX   a battle line (intro, trainer wins, trainer loses), up to 28 UTF-16BE characters
 *   spot PLACE SPECIES...    XD: the regular visitors, equally likely. Special visitors still use the story's draw.
 *   chest ID ITEM COUNT      an ordinary item box in floor_tresure_list, leaving its event flag untouched
 *   tm NUMBER MOVE           what TM01 through TM50 teach, with their original compatibility
 *   team DECK TRAINER SLOT ROW  XD: a trainer's (DTNR row's) Pokemon SLOT is the deck's ROW (0: none) and not a Shadow id
 *   dark ID LEVEL M1 M2 M3 M4   XD: Shadow id ID's DDPK row: the level it battles and shows at, and its Shadow moves
 *   shadow ID WAS NOW           Shadow id ID, species WAS on the disc, is NOW: what a save's list of Shadow Pokemon
 *                               says (the PDA's Snag List, XD's Shadow Monitor), as the randomizer's runs do
 *   shop ID ITEM...             what shop ID sells, in order (none: nothing)
 *   price ITEM PRICE COUPONS    item ITEM's price in Poke Dollars and in Poke Coupons (the game's numbers: XD's later
 *                               items are its own, 0x252 on), in every shop: its row's, so selling it pays half
 *   addshadow DECK TRAINER SLOT LEVEL M1 M2 M3 M4
 *                             that trainer's Pokemon in SLOT (0-5) is a Shadow Pokemon, with an extra Shadow id the game
 *                             gives it (below). Colosseum: DECK 0, TRAINER its index in the trainer table, the row
 *                             trainer_first(TRAINER) + SLOT as the row lines (or the disc, or a run) have it; LEVEL and
 *                             the moves are left out, as Colosseum's Shadow Pokemon battle at their row's level with
 *                             their row's moves (Shadow Rush the game's own). XD: DECK 1 (the story's; others are left
 *                             out), TRAINER its DTNR row, SLOT the slot as the team lines leave it (a row the editor
 *                             added too); LEVEL (0: the row's) and M1-M4 (all 0: those of the story's Shadow Pokemon
 *                             it is made from) are its DDPK row's level and Shadow moves.
 *
 * Species. A row's species is any the running game has: Colosseum's numbers, or XD's in XD (a later generation's and a
 * pack's own come 2 later there from Colosseum's 413 on: host/mechanics.c colo_xd_species; XD's own Bonsly and Munchlax
 * are 413 and 414). One this play hasn't loaded (past the species count, an empty row, or a later generation's or a
 * pack's Pokemon whose generation or pack isn't on: host/randomizer.c colo_species_usable) leaves that row as the disc
 * or the run has it, and is logged; so does an XD team slot that points at such a row the editor added. A row of a
 * later generation's or a pack's species is given the species' name (Colosseum's row has one for the Snag List, which
 * the launcher can't number), and either game's row drops the second ability when the species has none.
 *
 * Added Shadow Pokemon are host/randomizer.c's extras (Difficulty's More Shadow Pokemon), placed by it with the edits'
 * (colo_story_edits_shadow_get): the extra ids (Colosseum's e-Reader ids, XD's DDPK rows 0x54-0x7F), from the lowest
 * free one up in the file's order (an id one met with the same trainer as the same species, Colosseum, or as the same
 * species, XD, first; never one the save met as another Pokemon), where More Shadow Pokemon takes them from the top down
 * and skips these. Colosseum places them again once the save in use has met one of their ids as another Pokemon (they
 * are first placed for the blank save the game starts with, before Continue loads the player's). Each is an extra in
 * every way: its record in the save, met and snagged followed (snagged, it battles as an ordinary Pokemon), counted among
 * the story's once met (Colosseum's Ho-Oh, XD's counts), named with its trainer in the Snag List / Shadow Monitor, kept
 * from Shadowtrade, and in XD one that gets away is Miror B.'s. Its species is its row's: a run or More Shadow Pokemon
 * never rolls it again. One with no id to have (all taken, or the save gave them to Shadowtrade), or on an empty slot or
 * one already a Shadow Pokemon, stays as it is, and is logged.
 *
 * Trainers' Pokemon. Colosseum's table is common_rel's (host/randomizer.c's ROW_TABLE): the rows are written when the
 * table is there, again whenever common_rel is linked (its table is the disc's again), and after the randomizer has
 * rewritten the table for a run or put it back (colo_story_edits_reapply), so an edit wins over a run's choice. XD's
 * decks are read from the disc as the game needs each (deckRegister): host/randomizer.c's apply_deck, which runs as each
 * is registered and when a run changes, writes the edits (colo_story_edits_deck) after the run's choices and before
 * More Shadow Pokemon's (which never take a Pokemon the editor set) and Showdown sets (which leave the
 * editor's rows as they are), and the DDPK rows' with colo_story_edits_dark.
 *
 * Shops. Both games keep their shops in the pocket_menu rel, linked while a shop is open: a 4-byte row for each shop
 * (its messages, its kind, and where its list starts: an index of u16s into the lists) and the lists, item ids each
 * ended by a 0, which main.dol's pointers reach once the rel's _prolog has run. The rel has no room to spare, and is
 * the disc's again at each link, so the edited shops' tables are made here, in low memory, from the linked rel's own:
 * each frame, the pointers to the rows and the lists are pointed at these when the rel has set them to its own. The
 * game looks a shop's list up as it opens it (menuShop's shopOpenItemList, XD's getGoodsList), which is frames after
 * the link. Prices are the item table's: a price line writes its item's row (itemDataBiosGetPtr's, the port's own for
 * a later generation's item: host/gen4.c colo_gen4_item_row) each frame once a shop's rel has been linked, as XD's
 * common_rel or the port's later rows may be made after the file is read. An item this play has no row for (a later
 * generation's whose rules are off) is left out; the launcher never sells one.
 *
 * The launcher looks for "story edits: " in the game, to know it takes the file, and for "story edits: shadows and
 * later species" to know it takes addshadow lines and later species, for "story edits: prices" to know it takes
 * price lines, and for "story edits: hidden abilities" to know a row may ask for its Pokemon's hidden ability. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_ROWS = 8192, MAX_TEAM = 2048, MAX_DARK = 256, MAX_SHOPS = 64, MAX_GOODS = 128, MAX_ADDED_SHADOWS = 96, MAX_PRICES = 1024 };
#if COLO_XD
enum { ROW_SIZE = 0x20, TRAINER_ROW = 0x38, TR_DARK_FLAGS = 4, TR_POKEMON = 0x1C, DARK_ROW = 0x18, DD_LEVEL = 2, DD_MOVES = 0x0C };
#define SHOP_ROWS 0x804E8864u
#define SHOP_COUNT 0x804E8860u
#define SHOP_GOODS 0x804E8854u
#else
enum { ROW_SIZE = 0x50 };
#define ROW_TABLE 0x80478F14u
#define ROW_COUNT 0x80478F10u
#define SHOP_ROWS 0x80478E54u
#define SHOP_COUNT 0x80478E50u
#define SHOP_GOODS 0x80478E44u
#endif

typedef struct { u8 deck, said, shiny; u16 row; u8 bytes[ROW_SIZE]; } Row;   /* (said: its species was logged as not loaded) */
typedef struct { u8 deck, slot; u16 trainer, row; } Team;
typedef struct { u8 deck, slot, level; u16 trainer; u16 moves[4]; } AddedShadow;
typedef struct { u8 set, level; u16 moves[4]; } Dark;
typedef struct { u8 set; u16 count; u16 items[MAX_GOODS]; } Shop;
typedef struct { u16 item, price, coupons; } Price;

enum { MAX_CHESTS = 128, TMS = 50, QUOTE_GROUP = 0x7D5, MAX_QUOTES = 3 * 820, QUOTE_BYTES = 56 };
typedef struct { u16 id, item, count; } Chest;
typedef struct { u16 trainer; u8 deck, slot, text[QUOTE_BYTES]; } Quote;
static Chest chests[MAX_CHESTS];
static u16 tms[TMS];
static Quote* quotes;
static u32 nchests, ntms, nquotes, nshiny;
#if COLO_XD
static u32 current_kind;   /* the last deck registered, or 0 for a deck the editor does not change */
static u16 spots[3][32];
#define BOX_TABLE 0x804E88F4u
#define TM_TABLE 0x804053A0u
#define MSG_HEAD (rd32(0x804E8348u) + 4)
#define MOVE_COUNT 0x804E87F0u
#else
#define BOX_TABLE 0x80478EBCu
#define TM_TABLE 0x80368018u
#define MSG_HEAD (rd32(0x80478B08u) + 8)
#define MOVE_COUNT 0x80478DF8u
#endif

static int loaded;
static Row* rows;
static u32 nrows;
static Team teams[MAX_TEAM];
static u32 nteams;
static Dark dark[MAX_DARK];
static u16 shadow_was[MAX_DARK], shadow_now[MAX_DARK];
static Shop shops[MAX_SHOPS];
static u32 nshops_edited;
static Price prices[MAX_PRICES];
static u32 nprices;
static AddedShadow added[MAX_ADDED_SHADOWS];
static u32 nadded;

/* host/randomizer.c: whether this play has a species (the game's numbers), its name, and whether it has a second ability */
extern int colo_species_usable(u32 id);
extern int colo_species_later(u32 id);
extern u32 colo_species_name(u32 id);
extern int colo_species_ability2(u32 id);

static int hexbyte(const char* s)
{
    int v = 0;
    for (int i = 0; i < 2; i++) {
        char c = s[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= c - '0';
        else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
        else return -1;
    }
    return v;
}

/* The file, read once: a line the game can't use is left out, and said */
static void load(void)
{
    if (loaded) return;
    loaded = 1;
    const char* path = getenv("COLO_STORY_EDITS");
    if (!path || !*path) return;
    FILE* f = fopen(path, "r");
    if (!f) { colo_log("story edits: can't open %s\n", path); return; }
    static char line[4096];
    u32 bad = 0;
    while (fgets(line, sizeof line, f)) {
        char word[16] = {0};
        int at = 0;
        if (sscanf(line, "%15s %n", word, &at) < 1 || word[0] == '#') continue;
        const char* rest = line + at;
        if (!strcmp(word, "storyedits")) continue;
        if (!strcmp(word, "row")) {
            unsigned deck, row; char hex[161], flag[8] = {0};
            if (sscanf(rest, "%u %u %160s %7s", &deck, &row, hex, flag) < 3 || strlen(hex) != ROW_SIZE * 2 || row >= 0x10000) { bad++; continue; }
            if (!rows) rows = calloc(MAX_ROWS, sizeof *rows);
            if (!rows || nrows >= MAX_ROWS) { bad++; continue; }
            Row* r = &rows[nrows];
            int ok = 1;
            for (u32 i = 0; i < ROW_SIZE && ok; i++) { int v = hexbyte(hex + i * 2); if (v < 0) ok = 0; else r->bytes[i] = (u8)v; }
            if (!ok) { bad++; continue; }
            r->deck = (u8)deck; r->row = (u16)row;
            r->shiny = !strcmp(flag, "shiny");
            nshiny += r->shiny;
            nrows++;
        } else if (!strcmp(word, "quote")) {
            unsigned deck, trainer, slot;
            char hex[QUOTE_BYTES * 2 + 2];
            if (sscanf(rest, "%u %u %u %113s", &deck, &trainer, &slot, hex) != 4 || deck > 6 || trainer >= 5000 ||
                slot >= 3 || nquotes >= MAX_QUOTES || strlen(hex) % 4) { bad++; continue; }
            if (!quotes) quotes = calloc(MAX_QUOTES, sizeof *quotes);
            if (!quotes) { bad++; continue; }
            Quote q = { .trainer = (u16)trainer, .deck = (u8)deck, .slot = (u8)slot };
            int ok = 1;
            for (u32 i = 0; hex[i * 2]; i++) {
                int b = hexbyte(hex + i * 2);
                if (b < 0 || (!(i & 1) && b == 0xFF)) { ok = 0; break; }  /* never take message controls */
                q.text[i] = (u8)b;
            }
            if (ok) quotes[nquotes++] = q;
            else bad++;
#if COLO_XD
        } else if (!strcmp(word, "spot")) {
            unsigned place, id;
            int used = 0;
            if (sscanf(rest, "%u %n", &place, &used) != 1 || place >= 3) { bad++; continue; }
            const char* p = rest + used;
            u32 n = 0;
            memset(spots[place], 0, sizeof spots[place]);
            while (n < 32 && sscanf(p, "%u%n", &id, &used) == 1) {
                if (id && id < 4096 && id != 413 && id != 414) spots[place][n++] = (u16)id;
                p += used;
            }
#endif
        } else if (!strcmp(word, "chest")) {
            unsigned id, item, count;
            if (sscanf(rest, "%u %u %u", &id, &item, &count) != 3 || !id || id >= MAX_CHESTS || !item ||
                item > 0xFFFF || !count || count > 99 || nchests >= MAX_CHESTS) { bad++; continue; }
            chests[nchests++] = (Chest){ (u16)id, (u16)item, (u16)count };
        } else if (!strcmp(word, "tm")) {
            unsigned number, move;
            if (sscanf(rest, "%u %u", &number, &move) != 2 || !number || number > TMS || !move || move > 0xFFFF ||
                (move > 354 && move <= (COLO_XD ? 374 : 356))) { bad++; continue; }
            if (!tms[number - 1]) ntms++;
            tms[number - 1] = (u16)move;
        } else if (!strcmp(word, "team")) {
            unsigned deck, trainer, slot, row;
            if (sscanf(rest, "%u %u %u %u", &deck, &trainer, &slot, &row) != 4 || slot >= 6 || nteams >= MAX_TEAM) { bad++; continue; }
            teams[nteams++] = (Team){ (u8)deck, (u8)slot, (u16)trainer, (u16)row };
        } else if (!strcmp(word, "dark")) {
            unsigned id, level, m[4];
            if (sscanf(rest, "%u %u %u %u %u %u", &id, &level, &m[0], &m[1], &m[2], &m[3]) != 6 || id >= MAX_DARK || level > 100) { bad++; continue; }
            dark[id].set = 1; dark[id].level = (u8)level;
            for (int i = 0; i < 4; i++) dark[id].moves[i] = (u16)m[i];
        } else if (!strcmp(word, "shadow")) {
            unsigned id, was, now;
            if (sscanf(rest, "%u %u %u", &id, &was, &now) != 3 || id >= MAX_DARK || !was || !now) { bad++; continue; }
            shadow_was[id] = (u16)was; shadow_now[id] = (u16)now;
        } else if (!strcmp(word, "addshadow")) {
            unsigned deck, trainer, slot, level, m[4];
            if (sscanf(rest, "%u %u %u %u %u %u %u %u", &deck, &trainer, &slot, &level, &m[0], &m[1], &m[2], &m[3]) != 8 || slot >= 6 ||
                level > 100 || trainer >= 0x10000 || nadded >= MAX_ADDED_SHADOWS) { bad++; continue; }
            int twice = 0;
            for (u32 i = 0; i < nadded; i++) twice |= added[i].deck == deck && added[i].trainer == trainer && added[i].slot == slot;
            if (twice) { bad++; continue; }
            AddedShadow* a = &added[nadded++];
            a->deck = (u8)deck; a->trainer = (u16)trainer; a->slot = (u8)slot; a->level = (u8)level;
            for (int i = 0; i < 4; i++) a->moves[i] = (u16)m[i];
        } else if (!strcmp(word, "shop")) {
            unsigned id; int n = 0;
            if (sscanf(rest, "%u %n", &id, &n) < 1 || id >= MAX_SHOPS) { bad++; continue; }
            Shop* s = &shops[id];
            s->set = 1; s->count = 0;
            const char* p = rest + n;
            unsigned item; int used;
            while (s->count < MAX_GOODS && sscanf(p, "%u%n", &item, &used) == 1) {
                if (item && item < 0x10000) s->items[s->count++] = (u16)item;
                p += used;
            }
            nshops_edited++;
        } else if (!strcmp(word, "price")) {
            unsigned item, price, coupons;
            if (sscanf(rest, "%u %u %u", &item, &price, &coupons) != 3 || !item || item > 0xFFFF || price > 0xFFFF || coupons > 0xFFFF) { bad++; continue; }
            u32 i = 0;
            while (i < nprices && prices[i].item != item) i++;   /* (the same item again: the last line's) */
            if (i == MAX_PRICES) { bad++; continue; }
            if (i == nprices) nprices++;
            prices[i] = (Price){ (u16)item, (u16)price, (u16)coupons };
        } else bad++;
    }
    fclose(f);
    u32 shadows = 0;
    for (u32 i = 0; i < MAX_DARK; i++) shadows += shadow_now[i] != 0;
    /* the launcher looks for this line's start in the game, to know it takes story edits */
    colo_log("story edits: %u Pokemon rows, %u team slots, %u Shadow Pokemon renamed, %u shops, from %s%s\n",
             nrows, nteams, shadows, nshops_edited, path, bad ? " (some lines left out)" : "");
    /* and for this one's, to know it takes addshadow lines and later generations' and packs' species */
    colo_log("story edits: shadows and later species: %u Shadow Pokemon added\n", nadded);
    /* and for this one's, to know it takes price lines */
    colo_log("story edits: prices: %u items priced\n", nprices);
    /* and for this one's, to know a row may ask for its Pokemon's hidden ability */
    u32 hidden = 0;
    for (u32 i = 0; i < nrows; i++) hidden += COLO_XD ? (rows[i].bytes[0x1F] & 0x40) != 0 : rows[i].bytes[0] == 2;
    colo_log("story edits: hidden abilities: %u trainers' Pokemon ask for theirs\n", hidden);
    colo_log("story edits: encounters: %u quotes, %u shiny opponents, %u chests, %u TMs\n", nquotes, nshiny, nchests, ntms);
    if (bad) colo_log("story edits: %u lines the game can't use were left out\n", bad);
}

/* A row line's bytes, if its species is one this play has (0, no Pokemon, too); a later generation's or a pack's gets
 * its name (Colosseum), and either game's drops the second ability the species hasn't. Logged once when left out. */
static int row_usable(Row* r)
{
#if COLO_XD
    u32 species = (u32)r->bytes[0] << 8 | r->bytes[1];
#else
    u32 species = (u32)r->bytes[0x0A] << 8 | r->bytes[0x0B];
#endif
    if (species && !colo_species_usable(species)) {
        if (!r->said) colo_log("story edits: deck %u row %u: species %u isn't loaded in this play (its generation or pack isn't on): the row is left as it was\n",
                               r->deck, r->row, species);
        r->said = 1;
        return 0;
    }
    if (!species) return 1;
#if COLO_XD
    if ((r->bytes[0x1E] & 1) && !colo_species_ability2(species)) r->bytes[0x1E] &= ~1;
#else
    if (colo_species_later(species)) {
        u32 name = colo_species_name(species);
        for (int i = 0; i < 4; i++) r->bytes[0x14 + i] = (u8)(name >> (24 - 8 * i));
    }
    if (r->bytes[0] == 1 && !colo_species_ability2(species)) r->bytes[0] = 0;
#endif
    return 1;
}

#if COLO_XD
static u32 slot_now(u32 deck, u32 trainer, u32 slot);
#else
static u32 slot_now(u32 deck, u32 trainer, u32 slot) { (void)deck; (void)trainer; return slot; }
#endif

/* ---- for host/randomizer.c ---- */
/* The added Shadow Pokemon, in the file's order */
u32 colo_story_edits_shadow_count(void) { load(); return nadded; }
int colo_story_edits_shadow_get(u32 i, u32* deck, u32* trainer, u32* slot, u32* level, u16* moves)
{
    load();
    if (i >= nadded) return 0;
    *deck = added[i].deck; *trainer = added[i].trainer; *slot = slot_now(added[i].deck, added[i].trainer, added[i].slot); *level = added[i].level;
    for (int m = 0; m < 4; m++) moves[m] = added[i].moves[m];
    return 1;
}
/* A trainer's Pokemon the editor made a Shadow Pokemon */
int colo_story_edits_shadow_slot(u32 deck, u32 trainer, u32 slot)
{
    load();
    for (u32 i = 0; i < nadded; i++) if (added[i].deck == deck && added[i].trainer == trainer && slot_now(deck, trainer, added[i].slot) == slot) return 1;
    return 0;
}
/* A deck's row as the editor has it (its bytes), or NULL: none, or its species isn't loaded */
const u8* colo_story_edits_row(u32 deck, u32 row)
{
    load();
    for (u32 i = nrows; i-- > 0; )   /* (the last line for a row is the one written) */
        if (rows[i].deck == deck && rows[i].row == row) return row_usable(&rows[i]) ? rows[i].bytes : NULL;
    return NULL;
}

/* The species a save's list of Shadow Pokemon names for Shadow id `id` (`species`, the disc's), or 0: unchanged */
u16 colo_story_edits_shadow(u32 id, u32 species)
{
    load();
    return id < MAX_DARK && shadow_now[id] && species == shadow_was[id] ? shadow_now[id] : 0;
}

/* A quote belongs to one trainer, even if several share a message on the disc. Use a private
 * message group only in the battle flow, so its dialogue doesn't replace any field scripts. */
u32 colo_story_quote(u32 trainer, u32 slot, u32 original)
{
    static gptr group;
    if (!nquotes || MSG_HEAD < 16) return original;
    u32 deck = 0;
#if COLO_XD
    deck = current_kind;
#endif
    for (u32 i = 0; i < nquotes; i++) {
        if (quotes[i].deck != deck || quotes[i].trainer != trainer || quotes[i].slot != slot) continue;
        if (!group) {
            u32 size = 16 + nquotes * (8 + QUOTE_BYTES + 2);
            group = colo_low_alloc(size);
            if (!group) return original;
            memset(G(group), 0, size);
            wr16(group, QUOTE_GROUP);
            wr16(group + 4, (u16)nquotes);
            for (u32 j = 0; j < nquotes; j++) {
                u32 offset = 16 + nquotes * 8 + j * (QUOTE_BYTES + 2);
                wr32(group + 16 + j * 8, j + 1);
                wr32(group + 20 + j * 8, offset);
                memcpy(G(group + offset), quotes[j].text, QUOTE_BYTES);
            }
        }
        if (!colo_msg_group_join(rd32(MSG_HEAD), group, original, 0)) return original;
        return (u32)QUOTE_GROUP << 20 | (i + 1);
    }
    return original;
}

/* A common_rel reload puts the disc's chests back. Leave special boxes, key items and
 * already collected flags alone. Wait for the later item and move tables before using them. */
static void field_frame(void)
{
    extern gptr itemDataBiosGetPtr(u32 item);
    extern gptr wazaDataBiosGetPtr(u32 move);
    extern u32 wazaDataBiosGetDoc(gptr move);
    extern u32 colo_item_end(int all);
    extern int colo_corner_item(u32 item);   /* permanent TM and Ball IDs beyond the regular item table */
    extern int colo_mint_item(u32 item);     /* and the mints (host/gen4.c) */
    if (nchests && rd32(BOX_TABLE) && rd32(BOX_TABLE - 4)) {
        u32 count = rd32(rd32(BOX_TABLE - 4));
        for (u32 i = 0; i < nchests; i++) {
            const Chest* c = &chests[i];
            if (c->id >= count || (c->item >= colo_item_end(0) && !colo_corner_item(c->item) && !colo_mint_item(c->item))) continue;
            gptr box = rd32(BOX_TABLE) + 28 * c->id;
            if (rd8(box) != 0x24 || (rd32(box + 12) == c->item && rd8(box + 1) == c->count)) continue;
            gptr before = itemDataBiosGetPtr(rd32(box + 12)), after = itemDataBiosGetPtr(c->item);
            if (!before || !after || rd8(before) == 5 || rd8(after) == 5 || rd8(after) == 7) continue;
            wr32(box + 12, c->item);
            wr8(box + 1, (u8)c->count);
            colo_log("story edits: chest %u gives %u of item %u\n", c->id, c->count, c->item);
        }
    }
    if (ntms && rd32(MOVE_COUNT)) {
        u32 count = rd32(rd32(MOVE_COUNT));
        for (u32 i = 0; i < TMS; i++) {
            gptr at = TM_TABLE + i * 8 + 4;
            if (!tms[i] || tms[i] >= count || rd32(at) == tms[i]) continue;
            gptr move = wazaDataBiosGetPtr(tms[i]);
            if (!move || !rd32(move + 0x20)) continue;
            gptr item = itemDataBiosGetPtr(289 + i);   /* TM01 is item 289 in both games */
            u32 doc = wazaDataBiosGetDoc(move);
            if (item && doc) wr32(item + 0x14, doc);
            wr32(at, tms[i]);
            colo_log("story edits: TM%02u teaches move %u\n", i + 1, tms[i]);
        }
    }
}

/* ---- shops (both games) ---- */
static gptr my_rows, my_goods;
static u32 my_rows_size, my_goods_size;

/* The price lines' items' rows, once a shop's rel has been linked (before, nothing shows a price, and the port's later
 * rows may not be made yet) */
static void prices_frame(void)
{
    extern gptr itemDataBiosGetPtr(u32 item);
    if (!nprices || !rd32(SHOP_ROWS)) return;
    u32 n = 0;
    for (u32 i = 0; i < nprices; i++) {
        gptr row = itemDataBiosGetPtr(prices[i].item);
        if (!row) continue;
        if (rd16(row + 6) != prices[i].price) wr16(row + 6, prices[i].price);
        if (rd16(row + 8) != prices[i].coupons) wr16(row + 8, prices[i].coupons);
        n++;
    }
    static int said;
    if (!said++) colo_log("story edits: %u of %u items priced as the edits have them%s\n", n, nprices, n < nprices ? " (the rest have no row in this play)" : "");
}

static void shops_frame(void)
{
    prices_frame();
    if (!nshops_edited) return;
    gptr theirs = rd32(SHOP_ROWS), goods = rd32(SHOP_GOODS);
    if (!theirs || !goods || theirs == my_rows) return;
    u32 count = rd32(SHOP_COUNT) ? rd32(rd32(SHOP_COUNT)) : 0;
    if (!count || count > MAX_SHOPS) count = COLO_XD ? 21 : 14;
    /* each shop's list: the edit's, or the rel's own (each its own copy, shared lists apart) */
    u32 total = 0;
    for (u32 s = 0; s < count; s++) {
        if (shops[s].set) { total += shops[s].count + 1; continue; }
        gptr list = goods + rd16(theirs + s * 4 + 2) * 2;
        u32 n = 0;
        while (n < 0x400 && rd16(list + n * 2)) n++;
        total += n + 1;
    }
    if (!my_rows || my_rows_size < count * 4) { my_rows = colo_low_alloc(count * 4); my_rows_size = my_rows ? count * 4 : 0; }
    if (!my_goods || my_goods_size < total * 2) { my_goods = colo_low_alloc(total * 2); my_goods_size = my_goods ? total * 2 : 0; }
    if (!my_rows || !my_goods) return;
    u32 at = 0;
    for (u32 s = 0; s < count; s++) {
        wr8(my_rows + s * 4, rd8(theirs + s * 4));
        wr8(my_rows + s * 4 + 1, rd8(theirs + s * 4 + 1));
        wr16(my_rows + s * 4 + 2, (u16)at);
        if (shops[s].set)
            for (u32 i = 0; i < shops[s].count; i++) wr16(my_goods + at++ * 2, shops[s].items[i]);
        else {
            gptr list = goods + rd16(theirs + s * 4 + 2) * 2;
            for (u32 n = 0; n < 0x400 && rd16(list + n * 2); n++) wr16(my_goods + at++ * 2, rd16(list + n * 2));
        }
        wr16(my_goods + at++ * 2, 0);
    }
    wr32(SHOP_ROWS, my_rows);
    wr32(SHOP_GOODS, my_goods);
    static int said;
    if (!said++) colo_log("story edits: the shops' lists are the edited ones (%u shops, %u items)\n", count, total - count);
}

#if !COLO_XD
/* ---- Colosseum: common_rel's table of trainers' Pokemon ---- */
static gptr applied_table;
static u32 applied_species;   /* the species count when written: a row of a later species waits for the packs' table */
static int dirty = 1;
extern u32 colo_randomizer_species(void);

static void apply_rows(void)
{
    gptr table = rd32(ROW_TABLE);
    u32 count = rd32(ROW_COUNT) ? rd32(rd32(ROW_COUNT)) : 0;
    if (!table || !count) return;
    u32 n = 0;
    for (u32 i = 0; i < nrows; i++) {
        if (rows[i].deck != 0 || rows[i].row >= count || !row_usable(&rows[i])) continue;
        memcpy(G(table + rows[i].row * ROW_SIZE), rows[i].bytes, ROW_SIZE);
        n++;
    }
    static int said;
    if (!said++) colo_log("story edits: %u trainers' Pokemon written\n", n);
    applied_table = table;
    applied_species = colo_randomizer_species();
    dirty = 0;
    /* (a row's Shadow id is the extras' own: an added Shadow Pokemon's, or More Shadow Pokemon's) */
    { extern void colo_randomizer_rows_edited(void); colo_randomizer_rows_edited(); }
}

/* Each frame, on the game's thread, after the randomizer's (host/test.c) */
void colo_story_edits_sync(void)
{
    load();
    if (nrows && (dirty || rd32(ROW_TABLE) != applied_table || colo_randomizer_species() != applied_species)) apply_rows();
    field_frame();
    shops_frame();
}

/* The randomizer has rewritten or restored the table, or common_rel was linked again: the edits go back in */
void colo_story_edits_reapply(void) { dirty = 1; if (loaded && nrows && rd32(ROW_TABLE)) apply_rows(); }
void colo_story_edits_linked(u32 module) { if (module == 125) { dirty = 1; applied_table = 0; } }

#else
/* ---- XD: the decks ---- */
void colo_story_edits_frame(void)
{
    load();
    field_frame();
    shops_frame();
}

/* A Pokemon the launcher adds to a team goes in a row past the deck's own (ROW >= its count): the decks have no room,
 * so those rows are made here, in low memory, and DeckPokemon::getDeckPokemonObj (wrapped; tools/link.py) finds them
 * for the deck the game has registered last, the one it reads (deckRegister keeps only that deck's DPKM rows). */
enum { MAX_KIND = 8, MAX_EXTRA = 1024 };
typedef struct { u32 count, n, disc; gptr rows; } Extra;
static Extra extra[MAX_KIND];

/* host/randomizer.c's deckRegister and deckUnRegister: `kind`, getDeckResourceID's, or 0 for another deck */
void colo_story_edits_registered(u32 kind) { current_kind = kind < MAX_KIND ? kind : 0; }
void colo_story_edits_unregistered(u32 kind) { if (kind == current_kind) current_kind = 0; }

extern void* __real__ZN11DeckPokemon17getDeckPokemonObjEm(unsigned long index);
void* __wrap__ZN11DeckPokemon17getDeckPokemonObjEm(unsigned long index)
{
    void* row = __real__ZN11DeckPokemon17getDeckPokemonObjEm(index);
    if (row || !current_kind) return row;
    const Extra* x = &extra[current_kind];
    if (x->rows && index >= x->count && index < x->count + x->n) return G(x->rows + (u32)(index - x->count) * ROW_SIZE);
    return row;
}

/* A team ends at its first empty slot (_fightTrainerCreateDeckNormal), so a slot the editor emptied before one it kept,
 * or one it filled past the team's end, would leave out every Pokemon after the gap (Greesix's Shadow Pokemon among
 * them). The team lines' trainers' slots close up, each Shadow Pokemon's flag with its slot. The addshadow lines and
 * colo_story_edits_edited count slots as the team lines have them: `to` says where each went (an empty one: the
 * first empty slot, so an added Shadow Pokemon there is still left out). */
enum { MAX_MOVED = 512 };
typedef struct { u8 deck, filled, to[6]; u16 trainer; } Moved;
static Moved moved[MAX_MOVED];
static u32 nmoved;

static const Moved* moved_of(u32 deck, u32 trainer)
{
    for (u32 i = 0; i < nmoved; i++) if (moved[i].deck == deck && moved[i].trainer == trainer) return &moved[i];
    return 0;
}
static u32 slot_now(u32 deck, u32 trainer, u32 slot)
{
    const Moved* m = moved_of(deck, trainer);
    return m && slot < 6 ? m->to[slot] : slot;
}
/* the slot as the team lines have it, for slot `now` the game has; 6 for none */
static u32 slot_was(u32 deck, u32 trainer, u32 now)
{
    const Moved* m = moved_of(deck, trainer);
    if (!m) return now;
    for (u32 s = 0; s < 6; s++) if ((m->filled & 1u << s) && m->to[s] == now) return s;
    return 6;
}
static u32 close_gaps(u32 kind, gptr trainers, u32 ntrainers)
{
    u32 keep = 0, closed = 0;
    for (u32 i = 0; i < nmoved; i++) if (moved[i].deck != kind) moved[keep++] = moved[i];   /* (made again for this deck) */
    nmoved = keep;
    for (u32 i = 0; i < nteams; i++) {
        const Team* t = &teams[i];
        if (t->deck != kind || t->trainer >= ntrainers || moved_of(kind, t->trainer)) continue;
        int twice = 0;
        for (u32 j = 0; j < i && !twice; j++) twice = teams[j].deck == kind && teams[j].trainer == t->trainer;
        if (twice) continue;
        gptr tr = trainers + t->trainer * TRAINER_ROW;
        u16 slot[6];
        u32 flags = rd8(tr + TR_DARK_FLAGS), gap = 0, n = 0;
        for (u32 s = 0; s < 6; s++) { slot[s] = rd16(tr + TR_POKEMON + s * 2); gap |= s && slot[s] && !slot[s - 1]; }
        if (!gap) continue;
        if (nmoved >= MAX_MOVED) { colo_log("story edits: deck %u trainer %u: too many teams to close up: its Pokemon after an empty slot are left out\n", kind, t->trainer); continue; }
        Moved* m = &moved[nmoved++];
        memset(m, 0, sizeof *m);
        m->deck = (u8)kind; m->trainer = t->trainer;
        u32 now_flags = flags & ~0x3Fu;
        for (u32 s = 0; s < 6; s++) {
            if (!slot[s]) continue;
            m->to[s] = (u8)n; m->filled |= (u8)(1u << s);
            if (flags & 1u << s) now_flags |= 1u << n;
            wr16(tr + TR_POKEMON + n * 2, slot[s]);
            n++;
        }
        for (u32 s = 0; s < 6; s++) if (!slot[s]) m->to[s] = (u8)n;
        for (u32 s = n; s < 6; s++) wr16(tr + TR_POKEMON + s * 2, 0);
        wr8(tr + TR_DARK_FLAGS, (u8)now_flags);
        closed++;
    }
    return closed;
}

/* A deck (`kind`, getDeckResourceID's) as the disc or a randomized run has it: the edited rows and teams go in. `disc` is
 * the deck's own rows, which the launcher counts from; `count` is what the deck holds now, more with Difficulty's TEAM
 * (host/randomizer.c's blank rows past the disc's). A row the launcher adds (ROW >= disc) goes past `count`, so it never
 * lands in a row TEAM gave to another trainer. */
void colo_story_edits_deck(u32 kind, gptr rows_at, u32 count, u32 disc, gptr trainers, u32 ntrainers)
{
    load();
    if (kind >= MAX_KIND) return;
    if (disc > count) disc = count;
    Extra* x = &extra[kind];
    x->disc = disc;
    if (!x->rows || x->count != count) {   /* the rows past the deck's own, made once */
        u32 n = 0;
        for (u32 i = 0; i < nrows; i++)
            if (rows[i].deck == kind && rows[i].row >= disc && rows[i].row - disc < MAX_EXTRA && rows[i].row - disc + 1 > n) n = rows[i].row - disc + 1;
        if (n > x->n || !x->rows) {
            x->rows = 0; x->n = 0;
            if (n && (x->rows = colo_low_alloc(n * ROW_SIZE))) x->n = n;
        }
        if (x->rows) memset(G(x->rows), 0, x->n * ROW_SIZE);
        x->count = count;
    }
    u32 written = 0, added_rows = 0, slots = 0, left = 0;
    static u8 added_ok[MAX_EXTRA];   /* each row past the deck's own the editor wrote, with a species this play has */
    memset(added_ok, 0, sizeof added_ok);
    for (u32 i = 0; i < nrows; i++) {
        if (rows[i].deck != kind) continue;
        if (!row_usable(&rows[i])) { left++; continue; }
        if (rows[i].row < disc) { memcpy(G(rows_at + rows[i].row * ROW_SIZE), rows[i].bytes, ROW_SIZE); written++; }
        else if (rows[i].row - disc < x->n) {
            memcpy(G(x->rows + (rows[i].row - disc) * ROW_SIZE), rows[i].bytes, ROW_SIZE);
            added_ok[rows[i].row - disc] = 1;
            added_rows++;
        }
    }
    for (u32 i = 0; trainers && i < nteams; i++) {
        const Team* t = &teams[i];
        if (t->deck != kind || t->trainer >= ntrainers) continue;
        u32 row = t->row;
        if (row >= disc) {   /* an added row: where it is now */
            if (row - disc >= x->n) continue;
            if (!added_ok[row - disc]) { left++; continue; }   /* (its species isn't loaded: the slot stays the disc's) */
            row = count + (row - disc);
            if (row > 0xFFFF) continue;
        }
        gptr tr = trainers + t->trainer * TRAINER_ROW;
        wr8(tr + TR_DARK_FLAGS, rd8(tr + TR_DARK_FLAGS) & ~(1u << t->slot));
        wr16(tr + TR_POKEMON + t->slot * 2, (u16)row);
        slots++;
    }
    u32 closed = trainers ? close_gaps(kind, trainers, ntrainers) : 0;
    if (written || added_rows || slots || left)
        colo_log("story edits: deck %u: %u Pokemon written, %u added past its %u rows (%u now), %u team slots%s\n", kind, written, added_rows, disc,
                 count, slots, left ? " (some left as they were: species not loaded)" : "");
    if (closed) colo_log("story edits: deck %u: %u trainers' teams closed up over the slots the editor left empty\n", kind, closed);
}

/* A deck's row past its own `count` (one the editor added), as the game's getDeckPokemonObj finds it; 0 for none */
gptr colo_story_edits_deck_row(u32 kind, u32 index, u32 count)
{
    if (kind >= MAX_KIND || index < count) return 0;
    const Extra* x = &extra[kind];
    return x->rows && x->count == count && index - count < x->n ? x->rows + (index - count) * ROW_SIZE : 0;
}

/* XD: a trainer's team slot a team line sets, or whose disc row a row line writes (`row`, below the deck's own) */
int colo_story_edits_edited(u32 kind, u32 trainer, u32 slot, u32 row)
{
    load();
    slot = slot_was(kind, trainer, slot);
    for (u32 i = 0; i < nteams; i++) if (teams[i].deck == kind && teams[i].trainer == trainer && teams[i].slot == slot) return 1;
    for (u32 i = 0; row && i < nrows; i++) if (rows[i].deck == kind && rows[i].row == row) return 1;
    return 0;
}

/* DeckData_DarkPokemon's DDPK rows, as they are registered */
void colo_story_edits_dark(gptr dark_rows, u32 count)
{
    load();
    u32 n = 0;
    for (u32 id = 1; dark_rows && id < count && id < MAX_DARK; id++) {
        if (!dark[id].set) continue;
        gptr at = dark_rows + id * DARK_ROW;
        if (dark[id].level) wr8(at + DD_LEVEL, dark[id].level);
        for (int i = 0; i < 4; i++) wr16(at + DD_MOVES + i * 2, dark[id].moves[i]);
        n++;
    }
    if (n) colo_log("story edits: %u Shadow Pokemon's levels and Shadow moves written\n", n);
}
#endif

/* A shiny opponent keeps its nature, gender and ability. Never change a snag's personality.
 * XD rerolls the trainer ID to avoid shinies, so apply the request after that last check. */
extern u32 colo_cheat_shiny_personality(u32 id, u32 rnd);
static int shiny_row(u32 deck, u32 row)
{
    for (u32 i = nrows; i-- > 0; )
        if (rows[i].deck == deck && rows[i].row == row) return rows[i].shiny && row_usable(&rows[i]);
    return 0;
}

#if COLO_XD
/* Translate a runtime deck index back to the editor's row. Difficulty inserts its own
 * rows between the disc and the editor's additions. Those have no editor row. */
static u32 xd_editor_row(u32 index)
{
    const Extra* x = &extra[current_kind];
    if (index >= x->count) return x->disc + (index - x->count);
    return index < x->disc ? index : 0;
}

int colo_story_xd_edited(u32 index)
{
    if (!current_kind || !nrows) return 0;
    u32 row = xd_editor_row(index);
    return row && colo_story_edits_row(current_kind, row) != NULL;
}

void colo_story_shiny(gptr pokemon, u32 trainer)
{
    extern u16 pokemon_GetFightTrainerPokemonDataId(gptr pokemon);
    extern u16 pokemon_GetDarkpokemonDataId(gptr pokemon);
    extern u32 pokemon_GetRnd(gptr pokemon);
    extern void pokemon_SetRnd(gptr pokemon, u32 rnd);
    if (!nshiny || !current_kind || !pokemon || pokemon_GetDarkpokemonDataId(pokemon)) return;
    u32 row = pokemon_GetFightTrainerPokemonDataId(pokemon);
    row = xd_editor_row(row);
    if (row && shiny_row(current_kind, row)) {
        pokemon_SetRnd(pokemon, colo_cheat_shiny_personality(trainer, pokemon_GetRnd(pokemon)));
        colo_log("story edits: shiny opponent in deck %u row %u\n", current_kind, row);
    }
}

/* Only loaded species take part. No usable choices leaves the usual draw and RNG alone. */
u16 colo_story_spot(u32 place)
{
    extern u32 HSD_Rand(void);
    u16 available[32];
    u32 n = 0;
    load();
    if (place >= 3) return 0;
    for (u32 i = 0; i < 32 && spots[place][i]; i++)
        if (colo_species_usable(spots[place][i])) available[n++] = spots[place][i];
    return n ? available[(u16)HSD_Rand() % n] : 0;
}
#else
u32 colo_story_shiny(u32 row, u32 trainer, u32 rnd)
{
    if (!nshiny || !rd32(ROW_TABLE) || !rd32(ROW_COUNT) || row >= rd32(rd32(ROW_COUNT))) return rnd;
    if (rd8(rd32(ROW_TABLE) + row * ROW_SIZE + 3) || !shiny_row(0, row)) return rnd;
    colo_log("story edits: shiny opponent in row %u\n", row);
    return colo_cheat_shiny_personality(trainer, rnd);
}
#endif
