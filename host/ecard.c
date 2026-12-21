/* e-Reader cards without an e-Reader, a port feature: when the game asks for a Pokémon Colosseum-e card to be scanned,
 * the card comes from a dump of it (a .raw file) instead of a Game Boy Advance and its e-Reader.
 *
 * The Japanese release read battle cards (Card-e) with the e-Reader+ over the GameCube-GBA cable. The US game keeps all
 * of it: the reception in Phenac City (floor 0x80, M1_carde_1), the battle menu (floor 0x393, cardeBattleRun), the
 * card decoder (cardeDecode, cardedecode.c) and English text for it all (carde_menu.fsys). It takes two links:
 *
 *  - at the reception, std200_gbaConnectEvent (gbaBootPrepare(1)) saves the card-reading program on the e-Reader,
 *    walking the player through it state by state (gbaBootRun), and on success ("The e-Reader is ready to scan.")
 *    sends the player on to the battle menu;
 *  - to read a card there, fn_80034280 (gbaBootPrepare(0)) sends the GBA one of the disc's e-Reader programs
 *    (bg0-2thumbcode.bin), waits for the card's data (state 20), and decodes it from the link's buffer
 *    (0x803F7A30 + 0x2388, 0x1040 bytes) into the card the menu shows (cardeDecode).
 *
 * With COLO_ECARD set, both are answered here. The reception's link checks for a moment ("Checking the link...",
 * state 17) and succeeds. A scan loads the next card: the first gbaBootRun says the data has come, and the link's
 * buffer holds the card's data, so the game's own decoder, checks, battles and rewards take it from there.
 * fn_80034280 doesn't look at whether cardeDecode accepted the card, so the card is decoded once here first, and one
 * the game's decoder refuses is answered as a failed link (the game's "There was a communication failure" message).
 *
 * A card dump (.raw, as dumped from the dot code) is the card's blocks: each 104 bytes, 2 of the strip's header and
 * 102 of data. The data bytes of a long strip (28 blocks) are spread over 44 codewords of 64 bytes, each 48 of data
 * and 16 to correct errors: codeword k holds data bytes k, k + 44, k + 88, ... The 48 data bytes of each codeword, in
 * order, are the card's 2112 bytes: a header (0x30 bytes: NINTENDO, the game's name, ...) and the card itself from
 * byte 0x51, the bit stream cardeDecode reads (its first 4 bits the card's kind: 0 a trainer card, 1 a stadium card).
 * Dumps are read as they are, without correcting errors: cardeDecode refuses a card whose fields are out of range.
 *
 * The card save code (cardesavedata.c) copies its names with wcscpy, the game's: 16-bit characters, as the GameCube's
 * wchar_t. The port doesn't build the game's C library, so its calls went to the host's, whose wchar_t is 32 bits on
 * macOS and Linux: a copy went on in 4-byte steps to a 32-bit zero, past a name's end, over the next level's name
 * (the Normal tab's white box), a VR TRAINER's species and the first letter of a card's trainer. __wrap_wcscpy is the
 * game's own, for every e-Reader card, read here or by an e-Reader in an emulated GBA.
 *
 * The reception is behind Phenac Stadium's left door (floor 0x0D), which the US game keeps shut: the door's script
 * says "It doesn't appear as if it can be opened yet." (0x3B9B, one of the e-Reader's messages). With COLO_ECARD set,
 * that line opens the door instead: the player goes through to the reception (floorLink to floor 0x80 by its door,
 * as the game links floors), and from there back out the way they came.
 *
 * COLO_ECARD=<a .raw file, or a folder of them>: which card a folder gives is below. COLO_ECARD_NEXT=<a file>: the
 * launcher writes a card's path there to have the next scan give that card. COLO_ECARD_LOG=1 logs each card given.
 * Unset, the game asks the GBA as on a console. */
#include "colo.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

extern void __real_gbaBootPrepare(s32 request);
extern s32 __real_gbaBootRun(s32 code, gptr state);
extern void __real_gbaBootWaitThread(void);
extern u32 __real_cardeDecode(gptr output, gptr packed, u32 size);

#define LINK_BUFFER   (0x803F7A30u + 0x2388u)   /* where the e-Reader's data comes in (fn_80034280) */
#define LINK_SIZE     0x1040u
#define CARD_E        0x803A3334u              /* the card the menu shows (cardeDecode's output) */
#define STATE_DONE    20                        /* gbaBootRun, a scan: the card's data has come */
#define STATE_FAILED  19                        /* gbaBootRun, a scan: no link ("There was a communication failure ...") */
#define STATE_SAVED   17                        /* gbaBootRun, the reception: "Checking the link...", then saved */

#define BLOCK         104
#define BLOCK_DATA    102
#define LONG_BLOCKS   28
#define CODEWORDS     44
#define CODEWORD_DATA 48
#define CARD_SIZE     (CODEWORDS * CODEWORD_DATA)   /* 2112 */
#define CARD_STREAM   0x51                          /* the bit stream cardeDecode reads */

enum { NONE, RECEPTION, SCAN };
static int active;      /* the link being answered here, if one is */
static int ready;       /* a scan: the card is in the link's buffer; the reception: its answer has been given */
static unsigned last = ~0u;   /* the folder's card given last (its place in name order) */

#define STADIUM_LOBBY  0x0D      /* Phenac Stadium's lobby (M1_stadium_1F) */
#define RECEPTION_FLOOR 0x80     /* the e-Reader reception (M1_carde_1) */
#define DOOR_SHUT      0x3B9B    /* "It doesn't appear as if it can be opened yet." */

extern gptr floorDataBiosGetCurrentPtr(void);
extern u32 floorDataBiosGetFloorID(gptr floor);
extern void floorLink(u32 id, u32 entry);

static int logging(void) { const char* v = getenv("COLO_ECARD_LOG"); return v && *v && *v != '0'; }

static int by_name(const void* a, const void* b) { return strcmp(*(char* const*)a, *(char* const*)b); }

static int is_raw(const char* name)
{
    size_t n = strlen(name);
    return n > 4 && name[0] != '.' && !strcasecmp(name + n - 4, ".raw");
}

/* a .raw dump's card: its 2112 bytes, 0 when it isn't a long strip's dump */
static int read_card(const char* path, u8 card[CARD_SIZE])
{
    u8 raw[LONG_BLOCKS * BLOCK + 1], data[LONG_BLOCKS * BLOCK_DATA];
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    size_t got = fread(raw, 1, sizeof raw, f);
    fclose(f);
    if (got != LONG_BLOCKS * BLOCK) return 0;
    for (int b = 0; b < LONG_BLOCKS; b++) memcpy(data + b * BLOCK_DATA, raw + b * BLOCK + 2, BLOCK_DATA);
    for (int k = 0; k < CODEWORDS; k++)
        for (int j = 0; j < CODEWORD_DATA; j++) card[k * CODEWORD_DATA + j] = data[k + CODEWORDS * j];
    return memcmp(card + 0x1A, "NINTENDO", 8) == 0;
}


/* ---- which card a scan gives ----
 * COLO_ECARD a file: that card. A folder: the card the launcher asked for (COLO_ECARD_NEXT, a file holding a card's
 * path, emptied once read), else the trainer card with the easiest level still to win, round the folder's name order
 * from the card given last: each card plays at its first level whose panel is empty, and a fight lost (or skipped:
 * "Would you like to battle again?" No) leaves its panel empty, so it comes back after the others at that level. With
 * every panel won, the folder's cards go round in order; a stadium card is given only when asked for. */
#define CARD_SERIES  0x08   /* CARD_E: the series (its panels' grid in the save) */
#define CARD_ROW     0x24
#define CARD_COLUMN  0x26
#define CARD_LEVELS  0x58
#define GRID_SIZE    0x4000  /* the save's e-Reader grids (savedataGetStatus(0, 0xD)) */
extern gptr savedataGetStatus(u32 index, u32 type);

typedef struct { char path[1024]; u8 kind, series, levels; s8 row, column; } Card;
static Card cards[128];
static unsigned card_count;

/* the card in the link's buffer, decoded into CARD_E: 1 when the game's decoder takes it */
static int decode(const u8 card[CARD_SIZE])
{
    memset(G(LINK_BUFFER), 0, LINK_SIZE);
    memcpy(G(LINK_BUFFER), card + CARD_STREAM, CARD_SIZE - CARD_STREAM);
    return __real_cardeDecode(CARD_E, LINK_BUFFER, LINK_SIZE) != 0;
}

/* the folder's cards the game's decoder takes, in name order, with each one's series, place and levels */
static void index_folder(const char* folder)
{
    card_count = 0;
    DIR* dir = opendir(folder);
    if (!dir) return;
    char* names[128];
    unsigned n = 0;
    for (struct dirent* e; (e = readdir(dir)) && n < 128;)
        if (is_raw(e->d_name)) names[n++] = strdup(e->d_name);
    closedir(dir);
    qsort(names, n, sizeof *names, by_name);
    u8 card[CARD_SIZE];
    for (unsigned i = 0; i < n; i++) {
        Card* c = &cards[card_count];
        snprintf(c->path, sizeof c->path, "%s/%s", folder, names[i]);
        free(names[i]);
        if (!read_card(c->path, card) || (card[CARD_STREAM] >> 4) > 1 || !decode(card)) continue;
        c->kind = card[CARD_STREAM] >> 4;
        c->series = rd8(CARD_E + CARD_SERIES);
        c->row = (s8)rd8(CARD_E + CARD_ROW);
        c->column = (s8)rd8(CARD_E + CARD_COLUMN);
        c->levels = rd8(CARD_E + CARD_LEVELS);
        card_count++;
    }
}

/* the first level whose panel for the card is still empty in the save (its levels when every one is won), as the
 * game's grids keep them (cardesavedata.c: a series' header, then per level 0x76 bytes and 0x10 a panel) */
static int level_to_win(const Card* c)
{
    const gptr arena = savedataGetStatus(0, 0xD);
    if (!arena) return 0;
    for (gptr at = arena; at + 0x24 <= arena + GRID_SIZE && rd16(at);) {
        const u8 levels = rd8(at + 0x1B), rows = rd8(at + 0x1C), columns = rd8(at + 0x1D);
        if (levels > 3 || rows > 6 || columns > 5) break;
        const u32 stride = 0x76 + rows * columns * 0x10;
        if (rd8(at + 0x1A) == c->series) {
            if (c->row < 0 || c->row >= rows || c->column < 0 || c->column >= columns) return 0;
            for (int l = 0; l < levels; l++)
                if (!rd8(at + 0x24 + l * stride + 0x76 + (c->row * columns + c->column) * 0x10 + 0xC)) return l;
            return levels;
        }
        at += 0x24 + levels * stride;
    }
    return 0;   /* a series not played yet */
}

/* the card the launcher asked for, if it did (COLO_ECARD_NEXT), the request then used up */
static int requested(char* out, size_t n)
{
    const char* file = getenv("COLO_ECARD_NEXT");
    if (!file || !*file) return 0;
    FILE* f = fopen(file, "rb");
    if (!f) return 0;
    size_t got = fread(out, 1, n - 1, f);
    fclose(f);
    out[got] = 0;
    while (got && (out[got - 1] == '\n' || out[got - 1] == '\r' || out[got - 1] == ' ')) out[--got] = 0;
    if (!got) return 0;
    f = fopen(file, "wb");
    if (f) fclose(f);
    return 1;
}

/* the card to give */
static int card_path(char* out, size_t n)
{
    const char* path = getenv("COLO_ECARD");
    struct stat st;
    if (!path || !*path || stat(path, &st)) return 0;
    if (!S_ISDIR(st.st_mode)) { snprintf(out, n, "%s", path); return 1; }
    index_folder(path);
    if (requested(out, n)) {
        for (unsigned i = 0; i < card_count; i++) if (!strcmp(cards[i].path, out)) last = i;
        if (logging()) colo_log("ecard: the launcher asked for %s\n", out);
        return 1;
    }
    if (!card_count) return 0;
    int best = -1, best_level = 99;
    for (unsigned k = 1; k <= card_count; k++) {
        const unsigned i = (last + k) % card_count;
        if (cards[i].kind != 0) continue;
        const int level = level_to_win(&cards[i]);
        if (level < cards[i].levels && level < best_level) { best = (int)i; best_level = level; }
    }
    last = best >= 0 ? (unsigned)best : (last + 1) % card_count;
    snprintf(out, n, "%s", cards[last].path);
    return 1;
}

/* the next card into the link's buffer; 0 when there's none to give */
static int load(void)
{
    char path[1024];
    u8 card[CARD_SIZE];
    if (!card_path(path, sizeof path)) { colo_log("ecard: no card: COLO_ECARD is no .raw file or folder of them\n"); return 0; }
    if (!read_card(path, card)) { colo_log("ecard: %s isn't an e-Reader card dump (a long strip's .raw)\n", path); return 0; }
    const u8 kind = card[CARD_STREAM] >> 4;
    if (kind > 1) { colo_log("ecard: %s isn't a Pokemon Colosseum-e card\n", path); return 0; }
    if (!decode(card)) { colo_log("ecard: the game refused %s: a field is out of range\n", path); return 0; }
    if (logging()) colo_log("ecard: scanned %s (%s card)\n", path, kind ? "stadium" : "trainer");
    return 1;
}

void __wrap_gbaBootPrepare(s32 request)
{
    const char* path = getenv("COLO_ECARD");
    active = !path || !*path ? NONE : request == 0 ? SCAN : request == 1 ? RECEPTION : NONE;
    ready = 0;
    if (active == NONE) __real_gbaBootPrepare(request);
    else if (active == SCAN) ready = load();
    else if (logging()) colo_log("ecard: the reception's link answered: the e-Reader is ready to scan\n");
}

s32 __wrap_gbaBootRun(s32 code, gptr state)
{
    if (active == NONE) return __real_gbaBootRun(code, state);
    if (code == 0) return 0;
    if (active == SCAN) return ready ? STATE_DONE : STATE_FAILED;
    if (ready) return 0;   /* the reception: its script goes on from "Checking the link..." */
    ready = 1;
    return STATE_SAVED;
}

void __wrap_gbaBootWaitThread(void)
{
    if (active == NONE) __real_gbaBootWaitThread();   /* no link thread ran */
}

/* the game decodes the card (again): the scan is over */
u32 __wrap_cardeDecode(gptr output, gptr packed, u32 size)
{
    if (active == SCAN) active = ready = 0;
    return __real_cardeDecode(output, packed, size);
}


/* the game's wcscpy (crt/string.c): 16-bit characters to and with the terminating 0 */
u16* __wrap_wcscpy(u16* dst, const u16* src)
{
    u16* d = dst;
    while ((*d++ = *src++) != 0) {}
    return dst;
}

/* Phenac Stadium's left door: its "can't be opened" line takes the player through to the reception, when there are
 * cards to give (1: the line is not to be shown) */
int colo_ecard_door(u32 message)
{
    if (message != DOOR_SHUT) return 0;
    const char* path = getenv("COLO_ECARD");
    const gptr floor = floorDataBiosGetCurrentPtr();
    const u32 id = floor ? floorDataBiosGetFloorID(floor) : 0;
    if (logging()) colo_log("ecard: the e-Reader door's line on floor %#x\n", id);
    if (!path || !*path || id != STADIUM_LOBBY) return 0;
    floorLink(RECEPTION_FLOOR, 0);
    return 1;
}

extern s32 __real_winMsgOpenField(u32 message, u32 wait, u32 pause);
s32 __wrap_winMsgOpenField(u32 message, u32 wait, u32 pause)
{
    extern int colo_mtbattle_skip_question(u32 message);
    if (colo_ecard_door(message)) return 0;
    if (colo_mtbattle_skip_question(message)) return 0;   /* Mt. Battle's "Advance to the next ZONE?" (host/mtbattle.c) */
    return __real_winMsgOpenField(message, wait, pause);
}
extern void __real_winMsgOpen(s32 slot, u32 message, s32 a, s32 b);
void __wrap_winMsgOpen(s32 slot, u32 message, s32 a, s32 b)
{
    if (colo_ecard_door(message)) return;
    __real_winMsgOpen(slot, message, a, b);
}

