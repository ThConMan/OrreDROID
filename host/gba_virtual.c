/* A virtual Game Boy Advance on a controller socket: the GBA end of the GCN-GBA cable with no GBA
 * emulated, answering the game from a Gen 3 Pokémon save file alone (host/gba.c chooses it when a
 * socket has a save and no Game Pak: COLO_GBA2_SAVE without COLO_GBA2).
 *
 * On a console the game sends a program to the GBA (colbtl.bin and others from the disc), which the
 * Pokémon Game Pak takes at its copyright screen (pokeemerald's libgcnmultiboot.s) and runs. That
 * program reads and writes the Game Pak's save for the game, through commands over the cable. Here
 * both halves are played on the host:
 *
 *  - the Game Pak's receiver: the handshake (game code, key A, key B), the image, the key C
 *    derivation and the boot key, with the same arithmetic, so the game's checks pass as they do on
 *    a console. Then the GBA leaves JOY Bus mode for a moment while the program starts, which the
 *    game waits to see;
 *  - the program: after each reset it offers the game's boot key; the game echoes it and sends a
 *    command (0xAA ping with the GBA's buttons, 0x99 the trainer and party, 0x33 the Poké Coupons
 *    and the PC's items, 0x22 those back as the game changed them, 0x55 a trade, 0x44 "all saved?",
 *    and others), and the data follows a word at a time.
 *
 * XD (COLO_XD) sends its own programs (maxcng.bin for a trade at the TRADE CENTER, maxbtl.bin for Battle Mode) with the
 * same receiver and commands, and adds to the flags word (xd_flags); it has no Poké Coupons (0x33, 0x22), and may send
 * 0x60 (back to the title). Its link screen and hooks: host/xd/gbalink.c.
 *
 * The JOY Bus registers behave as the GBA's: a GameCube write sets RECV until the GBA takes the word,
 * a word the GBA offers sets SEND until the GameCube reads it, and the GBA here takes and offers
 * words at once, as a GBA's interrupt handler would.
 *
 * The save is read when the GBA is switched on and written as soon as an upload or a trade has come:
 * to the other of the save's two slots, with the save counter one higher, as the games write it, so
 * the one before stays as it was. */
#include "colo.h"
#include "gba_virtual.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- the save */
#define SAVE_SIZE 0x20000
#define SLOT_SIZE 0xE000
#define SECTION_SIZE 0x1000
#define SECTIONS 14
#define SECTOR_DATA 0xF80          /* data bytes a section can hold */
static const u16 section_size[SECTIONS] = {3884, 3968, 3968, 3968, 3848, 3968, 3968, 3968, 3968, 3968, 3968, 3968, 3968, 2000};

enum { GAME_RS, GAME_FRLG, GAME_E };
typedef struct {
    int game;
    u16 sb1_party_count, sb1_party, sb1_pc_items, sb1_ribbons, sb1_seen1, sb1_seen2;
    u8 pc_items;                   /* entries */
    const char* name;
} GameLayout;
/* from pret's pokeruby, pokefirered and pokeemerald (include/global.h) */
static const GameLayout layouts[3] = {
    {GAME_RS, 0x234, 0x238, 0x498, 0x3110, 0x938, 0x3A8C, 50, "Ruby/Sapphire"},
    {GAME_FRLG, 0x034, 0x038, 0x298, 0x309C, 0x5F8, 0x3A18, 30, "FireRed/LeafGreen"},
    {GAME_E, 0x234, 0x238, 0x498, 0x31A8, 0x988, 0x3B24, 50, "Emerald"},
};
/* SaveBlock2's Pokédex: the Unown and Spinda first recorded, and the caught and seen flags */
#define SB2_DEX_UNOWN 0x1C
#define SB2_DEX_SPINDA 0x20
#define SB2_DEX_OWNED 0x28
#define SB2_DEX_SEEN 0x5C

/* The Gen 3 games' species numbers (Colosseum's too) as National Pokédex numbers: the same up to
 * Celebi (251); 252-276 are unused; the Hoenn Pokémon, 277 on, are in another order. */
static const u16 hoenn_national[135] = {
    252, 253, 254, 255, 256, 257, 258, 259, 260, 261, 262, 263, 264, 265, 266,
    267, 268, 269, 270, 271, 272, 273, 274, 275, 290, 291, 292, 276, 277, 285,
    286, 327, 278, 279, 283, 284, 320, 321, 300, 301, 352, 343, 344, 299, 324,
    302, 339, 340, 370, 341, 342, 349, 350, 318, 319, 328, 329, 330, 296, 297,
    309, 310, 322, 323, 363, 364, 365, 331, 332, 361, 362, 337, 338, 298, 325,
    326, 311, 312, 303, 307, 308, 333, 334, 360, 355, 356, 315, 287, 288, 289,
    316, 317, 357, 293, 294, 295, 366, 367, 368, 359, 353, 354, 336, 335, 369,
    304, 305, 306, 351, 313, 314, 345, 346, 347, 348, 280, 281, 282, 371, 372,
    373, 374, 375, 376, 377, 378, 379, 382, 383, 384, 380, 381, 385, 386, 358,
};
static u16 national_dex(u16 species)
{
    if (species >= 1 && species <= 251) return species;
    if (species >= 277 && species <= 411) return hoenn_national[species - 277];
    return 0;
}

/* a party Pokémon's species and personality (its four substructures are encrypted with the
 * personality and the trainer id, and ordered by personality % 24; growth holds the species) */
static u16 mon_species(const u8* mon)
{
    static const char order[24][5] = {"GAEM", "GAME", "GEAM", "GEMA", "GMAE", "GMEA", "AGEM", "AGME", "AEGM", "AEMG",
        "AMGE", "AMEG", "EGAM", "EGMA", "EAGM", "EAMG", "EMGA", "EMAG", "MGAE", "MGEA", "MAGE", "MAEG", "MEGA", "MEAG"};
    const u32 personality = (u32)mon[0] | (u32)mon[1] << 8 | (u32)mon[2] << 16 | (u32)mon[3] << 24;
    const u32 key = personality ^ ((u32)mon[4] | (u32)mon[5] << 8 | (u32)mon[6] << 16 | (u32)mon[7] << 24);
    const u32 growth = (u32)(strchr(order[personality % 24], 'G') - order[personality % 24]) * 12;
    const u8* w = mon + 0x20 + growth;
    return (u16)(((u32)w[0] | (u32)w[1] << 8 | (u32)w[2] << 16 | (u32)w[3] << 24) ^ key);
}

typedef struct {
    u8 raw[SAVE_SIZE + 0x100];     /* emulators add the real-time clock after the 128 KiB (16 bytes) */
    size_t size;                   /* the file's, kept when it is written back */
    int slot;                      /* the slot it was read from */
    u32 counter;
    u8 sb2[SECTOR_DATA];           /* section 0 */
    u8 sb1[SECTOR_DATA * 4];       /* sections 1-4 */
    const GameLayout* g;
} Save;

static u16 section_checksum(const u8* d, u32 size)
{
    u32 s = 0;
    for (u32 i = 0; i + 3 < size; i += 4) s += (u32)d[i] | (u32)d[i + 1] << 8 | (u32)d[i + 2] << 16 | (u32)d[i + 3] << 24;
    return (u16)((s >> 16) + s);
}
static u32 le32(const u8* p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static void put32(u8* p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

/* the slot's sections by id, or -1 when the slot isn't a whole valid save */
static int slot_sections(const u8* raw, int slot, int at[SECTIONS], u32* counter)
{
    for (int i = 0; i < SECTIONS; i++) at[i] = -1;
    u32 count = 0; int first = 1;
    for (int k = 0; k < SECTIONS; k++) {
        const u8* s = raw + slot * SLOT_SIZE + k * SECTION_SIZE;
        u16 id = (u16)(s[0xFF4] | s[0xFF5] << 8);
        if (le32(s + 0xFF8) != 0x08012025 || id >= SECTIONS || at[id] >= 0) return -1;
        if (section_checksum(s, section_size[id]) != (u16)(s[0xFF6] | s[0xFF7] << 8)) return -1;
        u32 c = le32(s + 0xFFC);
        if (first) { count = c; first = 0; } else if (c != count) return -1;
        at[id] = slot * SLOT_SIZE + k * SECTION_SIZE;
    }
    *counter = count;
    return 0;
}

static int save_load(Save* s, const char* path, char* err, size_t errlen)
{
    FILE* f = fopen(path, "rb");
    if (!f) { snprintf(err, errlen, "can't open the save %s", path); return -1; }
    size_t n = fread(s->raw, 1, sizeof s->raw, f);
    fclose(f);
    s->size = n < SAVE_SIZE ? SAVE_SIZE : n;
    if (n < 2 * SLOT_SIZE) { snprintf(err, errlen, "%s is %zu bytes, not a Gen 3 save (128 KB)", path, n); return -1; }
    int at[2][SECTIONS]; u32 counter[2]; int ok[2];
    for (int k = 0; k < 2; k++) ok[k] = slot_sections(s->raw, k, at[k], &counter[k]) == 0;
    if (!ok[0] && !ok[1]) { snprintf(err, errlen, "%s has no complete save in it", path); return -1; }
    /* the newer slot (the counter wraps only after four billion saves) */
    s->slot = ok[0] && (!ok[1] || counter[0] >= counter[1]) ? 0 : 1;
    s->counter = counter[s->slot];
    memcpy(s->sb2, s->raw + at[s->slot][0], SECTOR_DATA);
    for (int i = 0; i < 4; i++) memcpy(s->sb1 + i * SECTOR_DATA, s->raw + at[s->slot][1 + i], SECTOR_DATA);
    /* which game: SaveBlock2's 0xAC is 0 in Ruby/Sapphire, 1 in FireRed/LeafGreen, Emerald's key otherwise */
    u32 code = le32(s->sb2 + 0xAC);
    s->g = &layouts[code == 0 ? GAME_RS : code == 1 ? GAME_FRLG : GAME_E];
    return 0;
}

/* The save as the game writes it: the other slot, every section with the counter one higher, the
 * sections in the order the game puts them (rotated by the counter), and the file written whole. */
static int save_write(Save* s, const char* path, char* err, size_t errlen)
{
    int at[SECTIONS]; u32 counter;
    if (slot_sections(s->raw, s->slot, at, &counter) != 0) { snprintf(err, errlen, "the save changed under us"); return -1; }
    const int to = s->slot ^ 1;
    const u32 next = s->counter + 1;
    u8 sections[SECTIONS][SECTION_SIZE];
    for (int id = 0; id < SECTIONS; id++) memcpy(sections[id], s->raw + at[id], SECTION_SIZE);
    memcpy(sections[0], s->sb2, SECTOR_DATA);
    for (int i = 0; i < 4; i++) memcpy(sections[1 + i], s->sb1 + i * SECTOR_DATA, SECTOR_DATA);
    for (int id = 0; id < SECTIONS; id++) {
        u8* d = sections[id];
        memset(d + section_size[id], 0, 0xFF4 - section_size[id]);   /* past the data: as the game leaves it */
        d[0xFF4] = (u8)id; d[0xFF5] = 0;
        u16 c = section_checksum(d, section_size[id]);
        d[0xFF6] = (u8)c; d[0xFF7] = (u8)(c >> 8);
        put32(d + 0xFF8, 0x08012025);
        put32(d + 0xFFC, next);
        memcpy(s->raw + to * SLOT_SIZE + ((id + next) % SECTIONS) * SECTION_SIZE, d, SECTION_SIZE);
    }
    char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE* f = fopen(tmp, "wb");
    if (!f) { snprintf(err, errlen, "can't write %s", tmp); return -1; }
    size_t n = fwrite(s->raw, 1, s->size, f);
    if (fclose(f) != 0 || n != s->size) { remove(tmp); snprintf(err, errlen, "can't write the save"); return -1; }
#ifdef _WIN32
    remove(path);   /* rename doesn't replace a file on Windows */
#endif
    if (rename(tmp, path) != 0) { remove(tmp); snprintf(err, errlen, "can't replace %s", path); return -1; }
    s->slot = to; s->counter = next;
    return 0;
}

/* Gen 3 text to ASCII, for the log and the launcher (letters, digits, space and some marks) */
static void gen3_text(const u8* t, int n, char* out)
{
    int k = 0;
    for (int i = 0; i < n && t[i] != 0xFF; i++) {
        u8 c = t[i]; char a = '?';
        if (c >= 0xBB && c <= 0xD4) a = (char)('A' + c - 0xBB);
        else if (c >= 0xD5 && c <= 0xEE) a = (char)('a' + c - 0xD5);
        else if (c >= 0xA1 && c <= 0xAA) a = (char)('0' + c - 0xA1);
        else if (c == 0x00) a = ' ';
        else if (c == 0xAD) a = '.';
        else if (c == 0xAE) a = '-';
        out[k++] = a;
    }
    out[k] = 0;
}

/* ---------------------------------------------------------------- the device */
#define TIMER_CLOCK (162000000u / 4u)   /* os.c's: game ticks a second */
#define JSTAT_RECV 0x02
#define JSTAT_SEND 0x08
/* the Game Pak's receiver (libgcnmultiboot): the same magic numbers */
#define MB_GAME_CODE 0x45565841u   /* "AXVE", which every Gen 3 game sends */
#define MB_KEYA 0xDD
#define MB_KEYB 0xEE
#define MB_COUNTER2 0xCC
#define MB_KEYC 0xFF
#define MB_BOOTKEY 0xBB
#define MB_HASH 0xA1C1
#define MB_KAWA 0x6177614Bu
#define MB_MAX_WORDS 0x8000u       /* the image may be no more than this many words (as libgcnmultiboot) */

enum {
    BOOT_WAIT_RESET,      /* at the copyright screen: waiting for the game's first reset */
    BOOT_GAME_CODE,       /* "AXVE" offered, waiting for the game to send it back */
    BOOT_KEYA,            /* waiting for key A */
    BOOT_SIZE,            /* key B offered, waiting for the image's size */
    BOOT_IMAGE,           /* taking the image */
    BOOT_KEYC,            /* image taken: counter 2, then the key C derivation, waiting for the boot key */
    BOOT_STARTING,        /* the program is starting: off the cable for a moment */
    SERVE,                /* the program: commands */
    STOPPED,              /* something went wrong: nothing answers until the GBA is switched off and on */
};

/* what the program is in the middle of */
enum { CMD_NONE, CMD_KEY_ECHO, CMD_WORD, CMD_SEND, CMD_TAKE, CMD_COMMIT };

struct VGba {
    char path[1024];
    Save save;
    int loaded;
    char err[256];
    /* JOY Bus registers */
    u8 joystat;
    u32 trans;
    /* receiver */
    int state;
    u32 keya, keyb, keyc;
    u32 image_words, image_got;
    u32* image;
    u32 boot_key;          /* the program's: the game's disc id, in the image's header */
    u64 starting_until;    /* BOOT_STARTING ends (game ticks) */
    /* program */
    int cmd, cmd_state;
    u8* out; u32 out_len, out_at;     /* words being sent */
    u8 in[0x2000]; u32 in_len, in_at;  /* words being taken */
    u8 block[0x2000];
};

u16 colo_pad_gba_keys(void);   /* pad.cpp */
#if COLO_XD
int colo_gba_trading(void);   /* host/xd/gbalink.c: the trade's program is the one sent */
#else
/* the trade's state (gbaTradeRun): nonzero from its floor's start until it ends */
#define TRADE_STATE 0x8047A42Cu
static int colo_gba_trading(void) { return rd32(TRADE_STATE) != 0; }
#endif

static void log_v(VGba* v, const char* what) { colo_log("[gba] virtual: %s\n", what); (void)v; }

/* libgcnmultiboot's hash: the value XOR the word, shifted 32 times, 0xA1C1 folded in at each set bit */
static u32 mb_hash(u32 value, u32 word)
{
    value ^= word;
    for (int i = 0; i < 32; i++) value = value & 1 ? (value >> 1) ^ MB_HASH : value >> 1;
    return value;
}

VGba* vgba_new(const char* save_path, char* err, size_t errlen)
{
    VGba* v = calloc(1, sizeof *v);
    if (!v) { snprintf(err, errlen, "out of memory"); return NULL; }
    snprintf(v->path, sizeof v->path, "%s", save_path);
    if (save_load(&v->save, save_path, err, errlen) != 0) { free(v); return NULL; }
    v->loaded = 1;
    v->state = STOPPED;
    return v;
}

void vgba_free(VGba* v)
{
    if (!v) return;
    free(v->image);
    free(v);
}

/* "ASH's Emerald": for the log and the overlay */
void vgba_describe(const VGba* v, char* out, size_t n)
{
    char name[16]; gen3_text(v->save.sb2, 7, name);
    snprintf(out, n, "%s's %s", name, v->save.g->name);
}

/* Power on: the Game Pak's game starts, and its copyright screen waits for the GameCube. The save
 * is read again, as the player may have played on it since. */
void vgba_reset(VGba* v)
{
    char err[256];
    if (save_load(&v->save, v->path, err, sizeof err) != 0) colo_log("[gba] virtual: %s; using the save as it was\n", err);
    v->joystat = JSTAT_SEND;   /* as the Game Pak's receiver leaves it at its start */
    v->trans = 0;
    v->state = BOOT_WAIT_RESET;
    v->cmd = 0; v->cmd_state = CMD_NONE;
    v->image_got = v->image_words = 0;
    v->keyc = 0;
}

int vgba_listening(const VGba* v, u64 now)
{
    if (v->state == STOPPED) return 0;
    if (v->state == BOOT_STARTING) return now >= v->starting_until;
    return 1;
}

/* the GBA offers a word: the GameCube's next read takes it */
static void offer(VGba* v, u32 word) { v->trans = word; v->joystat |= JSTAT_SEND; }

static void stop(VGba* v, const char* why)
{
    colo_log("[gba] virtual: the link stopped: %s\n", why);
    v->state = STOPPED;
    v->joystat = 0;
}

/* ---------------------------------------------------------------- the program's data */
/* the flags word at the start of the trainer block (the game's checks, in cardesavedata.c):
 * bit 1 the save was made in a Pokémon Center, bit 2 a Kanto game (FireRed/LeafGreen), bits 0 and 3
 * the game has gone far enough (Hoenn, Kanto), bits 4-7 the language (2 English) */
static u32 hero_flags(const VGba* v)
{
    const Save* s = &v->save;
    u32 f = 2u << 4;   /* English: the language this copy of Colosseum links with */
    if (s->sb2[0x09] & 0x02) f |= 0x02;                       /* POKECENTER_SAVEWARP */
    if (s->g->game == GAME_RS) {
        /* Ruby and Sapphire keep no link flags: the Pokédex (FLAG_SYS_POKEDEX_GET, 0x801) stands in.
         * Not checked against a Ruby or Sapphire Game Pak */
        if (s->sb1[0x1220 + 0x801 / 8] & (1u << (0x801 % 8))) f |= 0x01;
        return f;
    }
    const u32 link = le32(s->sb2 + 0xA8);                     /* gcnLinkFlags */
    if (s->g->game == GAME_FRLG) {
        f |= 0x04;
        if (link & 1) f |= 0x08;
    } else if (link & 1) {
        f |= 0x01;
    }
    return f;
}

#if COLO_XD
/* a party Pokémon's game of origin (the misc substructure's origins: bits 7-10), 0 when the slot is empty */
static u32 mon_origin(const u8* mon)
{
    static const char order[24][5] = {"GAEM", "GAME", "GEAM", "GEMA", "GMAE", "GMEA", "AGEM", "AGME", "AEGM", "AEMG",
        "AMGE", "AMEG", "EGAM", "EGMA", "EAGM", "EAMG", "EMGA", "EMAG", "MGAE", "MGEA", "MAGE", "MAEG", "MEGA", "MEAG"};
    const u32 personality = le32(mon), key = personality ^ le32(mon + 4);
    const u32 misc = (u32)(strchr(order[personality % 24], 'M') - order[personality % 24]) * 12;
    return ((le32(mon + 0x20 + misc) ^ key) >> 23) & 0xF;
}

/* XD's trade program (maxcng.bin) adds to the flags word (menuGBAC.cpp, pokeconv.cpp): the Game Pak, bits 10-13
 * (1 Ruby, 2 Sapphire, 3 FireRed, 4 LeafGreen, 5 Emerald: the Deoxys form and the trainer's home region follow it),
 * and the Hall of Fame its trades need: bit 14 for Ruby, Sapphire and Emerald, bit 3 for FireRed and LeafGreen (which
 * need the Network Machine on One Island too, the postgame link flags). The Game Pak's Hall of Fame is its game-clear
 * flag (pret: "XD additionally requires FLAG_SYS_GAME_CLEAR"). A save doesn't say which of a pair it was made by: the
 * player's own Pokémon in the party (their trainer id) say where they were caught; else Ruby, or FireRed. */
static u32 xd_flags(const VGba* v, u32 f)
{
    const Save* s = &v->save;
    static const u16 flags_at[3] = {0x1220, 0x0EE0, 0x1270}, clear_flag[3] = {0x804, 0x82C, 0x864};
    const int g = s->g->game;
    const u16 at = flags_at[g], fl = clear_flag[g];
    const int clear = (s->sb1[at + fl / 8] >> (fl % 8)) & 1;
    u32 ver = g == GAME_E ? 5 : g == GAME_FRLG ? 3 : 1;
    const u8 count = s->sb1[s->g->sb1_party_count];
    for (int i = 0; i < 6 && i < count; i++) {
        const u8* mon = s->sb1 + s->g->sb1_party + i * 100;
        if (memcmp(mon + 4, s->sb2 + 0x0A, 4)) continue;   /* (another trainer's) */
        const u32 o = mon_origin(mon);
        if (g == GAME_RS && (o == 1 || o == 2)) { ver = o == 2 ? 1 : 2; break; }      /* Ruby, Sapphire */
        if (g == GAME_FRLG && (o == 4 || o == 5)) { ver = o == 4 ? 3 : 4; break; }    /* FireRed, LeafGreen */
    }
    f |= ver << 10;
    if (g == GAME_FRLG) {
        f &= ~0x08u;
        if (clear && (le32(s->sb2 + 0xA8) & 0x08)) f |= 0x08;   /* gcnLinkFlags bit 3: SetPostgameFlags */
    } else if (clear) {
        f |= 0x4000;
    }
    return f;
}
#endif

/* the 0x99 block, 0x278 bytes: flags, the trainer's name, gender and id, the party, gift ribbons */
static u32 build_hero(VGba* v, u8* b)
{
    const Save* s = &v->save;
    memset(b, 0, 0x278);
#if COLO_XD
    put32(b, xd_flags(v, hero_flags(v)));
#else
    put32(b, hero_flags(v));
#endif
    for (int i = 0; i < 7 && s->sb2[i] != 0xFF; i++) b[4 + i] = s->sb2[i];
    int len = 0; while (len < 7 && s->sb2[len] != 0xFF) len++;
    b[4 + len] = 0xFF;
    b[0x0C] = s->sb2[0x08];
    memcpy(b + 0x10, s->sb2 + 0x0A, 4);
    const u8 count = s->sb1[s->g->sb1_party_count];
    for (int i = 0; i < 6 && i < count; i++) memcpy(b + 0x14 + i * 100, s->sb1 + s->g->sb1_party + i * 100, 100);
    memcpy(b + 0x26C, s->sb1 + s->g->sb1_ribbons, 11);
    return 0x278;
}

/* The Poké Coupons Colosseum keeps in the save (ExternalEventData, just after the gift ribbons): the
 * coupons to spend and the total ever earned, 24 bits each above a byte of something else, and the
 * reward flags (bit 3 the bonus disc's Celebi) in the byte below the total. */
#define EXT(s) ((s)->sb1 + (s)->g->sb1_ribbons + 11)
static u32 get24(const u8* p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16; }
static void put24(u8* p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); }

/* the 0x33 block: a 16-byte header (the coupons, the total earned, the reward flags, and the number of
 * item slots with the party's size above it), then the PC's item storage as (item, quantity) words. The game sends the header back with the
 * items when it changes them (0x22): the coupon exchange, and Mt. Battle's winnings */
static u32 build_items(VGba* v, u8* b)
{
    const Save* s = &v->save;
    const u32 n = s->g->pc_items;
    memset(b, 0, 16 + n * 4);
    put32(b, get24(EXT(s) + 8));
    put32(b + 4, get24(EXT(s) + 12));
    put32(b + 8, EXT(s)[11]);
    put32(b + 12, n | (u32)s->sb1[s->g->sb1_party_count] << 16);   /* and the party's size above */
    memcpy(b + 16, s->sb1 + s->g->sb1_pc_items, n * 4);
    return 16 + n * 4;
}

/* an upload (0x22): the coupons and the PC's items as the game left them, and a Pokémon to add.
 * Applied to the save in memory, which taken() then writes. Returns 1 when there is something to write. */
static int apply_upload(VGba* v, const u8* b, u32 len)
{
    Save* s = &v->save;
    if (len < 16) return 0;
    const u32 h = le32(b + 12), n = h & 0xFFFF, species = h >> 16;
    if (n != s->g->pc_items || len < 16 + n * 4 + (species ? 0x70 : 0)) { log_v(v, "an upload of the wrong size: left out"); return 0; }
    const u32 coupons = le32(b), total = le32(b + 4);
    if (coupons > 0xFFFFFF || total > 0xFFFFFF) { log_v(v, "an upload with too many coupons: left out"); return 0; }
    put24(EXT(s) + 8, coupons);
    put24(EXT(s) + 12, total);
    EXT(s)[11] = (u8)le32(b + 8);
    memcpy(s->sb1 + s->g->sb1_pc_items, b + 16, n * 4);
    { char line[96]; snprintf(line, sizeof line, "%u Poké Coupons (%u earned in all)", coupons, total); log_v(v, line); }
    if (species) {
        const u8* mon = b + 16 + n * 4;
        u8* count = s->sb1 + s->g->sb1_party_count;
        if (*count < 6) {
            memcpy(s->sb1 + s->g->sb1_party + *count * 100, mon, 100);
            (*count)++;
            log_v(v, "a Pokémon joins the party");
        } else {
            log_v(v, "the party is full: the Pokémon would go to the PC (not done yet)");
            return 0;
        }
    }
    return 1;
}

/* A trade (0x55, 0x78 bytes): the party slot that goes to the GameCube, the species and a flag, then
 * the Pokémon that takes its place as the GBA keeps it (100 bytes), and the gift ribbons. The program
 * saves and then says it's done with a zero word, which the game waits for. Returns 1 to write. */
static int apply_trade(VGba* v, const u8* b)
{
    Save* s = &v->save;
    const u32 slot = le32(b);
    const u8 count = s->sb1[s->g->sb1_party_count];
    if (slot >= count || slot >= 6) { log_v(v, "a trade for a party slot that isn't there: left out"); return 0; }
    const u8* mon = b + 8;
    const u16 species = mon_species(mon), dex = national_dex(species);
    if (!dex) { log_v(v, "a trade of a Pokémon these games don't have: left out"); return 0; }
    memcpy(s->sb1 + s->g->sb1_party + slot * 100, mon, 100);
    /* the Pokédex: seen and caught, as the games record a Pokémon they receive (with the personality
     * of the first Unown or Spinda seen, which the Pokédex draws) */
    const u32 i = (u32)(dex - 1) / 8; const u8 bit = (u8)(1u << ((dex - 1) % 8));
    if (!(s->sb2[SB2_DEX_SEEN + i] & bit) && (dex == 201 || dex == 327))
        memcpy(s->sb2 + (dex == 201 ? SB2_DEX_UNOWN : SB2_DEX_SPINDA), mon, 4);
    s->sb2[SB2_DEX_SEEN + i] |= bit;
    s->sb1[s->g->sb1_seen1 + i] |= bit;
    s->sb1[s->g->sb1_seen2 + i] |= bit;
    s->sb2[SB2_DEX_OWNED + i] |= bit;
    char line[96]; snprintf(line, sizeof line, "traded: party slot %u gets species %u (No. %u)", slot, species, dex);
    log_v(v, line);
    return 1;
}

/* ---------------------------------------------------------------- commands */
static void command(VGba* v, u8 cmd)
{
    v->cmd = cmd;
    switch (cmd) {
    case 0xAA: {   /* ping, with the GBA's buttons. In a trade the GBA's player chooses their side's
                    * Pokémon and agrees to the trade with them (the game reads the GBA as port 2's
                    * controller): here that player is the one at the GameCube, so the GBA's buttons
                    * are controller 1's while a trade runs, and none otherwise */
        const u16 keys = colo_gba_trading() ? colo_pad_gba_keys() : 0;
        u32 echo = 0xAA | (u32)keys << 16;
        offer(v, echo);
        v->cmd_state = CMD_NONE;
        break;
    }
    case 0x99: {   /* the trainer and the party */
        offer(v, 0x99);
        v->out = v->block; v->out_len = build_hero(v, v->block); v->out_at = 0;
        v->cmd_state = CMD_SEND;
        char d[64]; vgba_describe(v, d, sizeof d);
        colo_log("[gba] virtual: %s's trainer and party for the game\n", d);
        break;
    }
    case 0x33: {   /* the PC's items (and the save's identity, which an upload brings back) */
        offer(v, 0x33);
        v->out = v->block; v->out_len = build_items(v, v->block); v->out_at = 0;
        v->cmd_state = CMD_SEND;
        break;
    }
    case 0x22: case 0x55: case 0x66: case 0x77: case 0x88: {   /* the game sends data: take it */
        offer(v, cmd);
        v->in_len = cmd == 0x55 ? 0x78 : cmd == 0x77 ? 4 : cmd == 0x88 ? 0x780 : 0;   /* 0x22 and 0x66: from what comes */
        v->in_at = 0;
        v->cmd_state = CMD_TAKE;
        break;
    }
    case 0x44: {   /* is everything saved? the echo, then a zero word */
        offer(v, 0x44);
        v->cmd_state = CMD_COMMIT;
        break;
    }
    case 0x11:     /* keep-alive, while the game saves its own side: nothing to answer */
        v->cmd_state = CMD_NONE;
        break;
#if COLO_XD
    case 0x60:     /* XD: back to the Game Pak's title (the game's memory card write failed after a trade,
                    * memcard.cpp): the program ends, and the GBA leaves the cable */
        stop(v, "the game sent the GBA back to its title screen");
        break;
#endif
    default: {
        char why[64]; snprintf(why, sizeof why, "command 0x%02x isn't known", cmd);
        stop(v, why);
        break;
    }
    }
}

/* a whole upload has come */
static void taken(VGba* v)
{
    char line[160]; int k = snprintf(line, sizeof line, "upload 0x%02x, %u bytes:", v->cmd, v->in_at);
    for (u32 i = 0; i < v->in_at && i < 32 && k < (int)sizeof line - 4; i++) k += snprintf(line + k, sizeof line - k, " %02x", v->in[i]);
    log_v(v, line);
    if (v->cmd != 0x22 && v->cmd != 0x55) return;
    /* An upload (0x22) or a trade (0x55) is saved at once, as the program does, and then the zero word
     * the game waits for says it's done (it keeps the link alive with 0x11 meanwhile); a nonzero word
     * fails it, and the game says so. */
    int ok = v->cmd == 0x22 ? apply_upload(v, v->in, v->in_at) : apply_trade(v, v->in);
    char err[256];
    if (ok && save_write(&v->save, v->path, err, sizeof err) != 0) { colo_log("[gba] virtual: %s\n", err); ok = 0; }
    if (ok) log_v(v, "the save is written");
    offer(v, ok ? 0 : 1);
}

/* the GameCube took the word the GBA offered */
static void sent(VGba* v)
{
    switch (v->state) {
    case SERVE:
        if (v->cmd_state == CMD_SEND) {
            if (v->out_at < v->out_len) { offer(v, le32(v->out + v->out_at)); v->out_at += 4; }
            else v->cmd_state = CMD_NONE;
        } else if (v->cmd_state == CMD_COMMIT) {
            /* the 0x44 echo is read: the zero word says everything sent is saved (it already is) */
            offer(v, 0);
            v->cmd_state = CMD_NONE;
        }
        break;
    }
}

/* the GameCube wrote a word */
static void received(VGba* v, u32 w, u64 now)
{
    switch (v->state) {
    case BOOT_GAME_CODE:
        if (w != MB_GAME_CODE) { stop(v, "the game didn't send the game code back"); return; }
        v->joystat = 0x10;
        v->state = BOOT_KEYA;
        break;
    case BOOT_KEYA: {
        if ((w >> 24) != MB_KEYA) { stop(v, "key A has the wrong magic number"); return; }
        v->keya = w;
        /* key B: three bytes of "entropy" (vcount, a counter) and its magic; valid for the game's check
         * (7 to 14 bits set in the top 24) */
        v->keyb = 0x2BFF0000u;
        offer(v, v->keyb + MB_KEYB);
        v->joystat |= 0x20;   /* 0x30 */
        v->state = BOOT_SIZE;
        break;
    }
    case BOOT_SIZE: {
        if (w >= MB_MAX_WORDS) { stop(v, "the image is too big"); return; }
        v->image_words = (w + 1) * 2;
        v->image_got = 0;
        free(v->image);
        v->image = calloc(v->image_words, 4);
        if (!v->image) { stop(v, "out of memory"); return; }
        v->state = BOOT_IMAGE;   /* the status stays 0x30 */
        break;
    }
    case BOOT_IMAGE:
        /* each word's status: ((where it goes & 4) + 8) << 2, so 0x20 and 0x30 in turn */
        v->joystat = (u8)((((v->image_got * 4) & 4) + 8) << 2);
        v->image[v->image_got++] = w;
        if (v->image_got == v->image_words) {
            /* decrypt and hash the image past its header, as the Game Pak does each frame */
            u32 hash = v->keya ^ v->keyb;
            u32 session = hash * MB_KAWA + 1;
            for (u32 i = 0xA0 / 4; i < v->image_words; i++) {
                u32 plain = (v->image[i] ^ session) + hash;
                v->image[i] = plain;
                hash = mb_hash(hash, plain);
                session = session * MB_KAWA + 1;
            }
            /* the program's boot key: the game's disc id, which pkjbPrepare put at 0xAC */
            v->boot_key = v->image[0xAC / 4];
            v->keyc = (0xB0u << 24) - 1;   /* (vcount << 24) - 1, vcount 176 */
            u32 deriv = mb_hash(v->keyc, hash);
            v->state = BOOT_KEYC;
            v->joystat = 0x38;
            v->trans = deriv << 8 | MB_KEYC;
            v->joystat |= JSTAT_SEND;
        }
        break;
    case BOOT_KEYC:
        if ((w >> 24) != MB_BOOTKEY) { stop(v, "the boot key has the wrong magic number"); return; }
        if ((w & 0xFFFF) != mb_hash(v->keyc, MB_BOOTKEY)) { stop(v, "the boot key doesn't match"); return; }
        /* the program starts: off the cable while it sets up, as the game waits to see */
        v->state = BOOT_STARTING;
        v->starting_until = now + TIMER_CLOCK / 4;
        v->joystat = 0;
        log_v(v, "the game's program has started");
        break;
    case SERVE:
        switch (v->cmd_state) {
        case CMD_KEY_ECHO:
            if (w != v->boot_key) { stop(v, "the game didn't echo the boot key"); return; }
            v->cmd_state = CMD_WORD;
            break;
        case CMD_WORD:
            command(v, (u8)(w >> 24));
            break;
        case CMD_TAKE:
            if (v->in_at + 4 > sizeof v->in) { stop(v, "an upload too big"); return; }
            put32(v->in + v->in_at, w);
            v->in_at += 4;
            if (v->cmd == 0x22 && v->in_at == 16) {
                /* its size: the header's count of item words, and a Pokémon (0x70 bytes) when its species is set */
                const u32 h = le32(v->in + 12);
                v->in_len = 16 + (h & 0xFFFF) * 4 + ((h >> 16) ? 0x70 : 0);
            }
            if (v->cmd == 0x66 && v->in_len == 0) v->in_len = 0x2000;   /* taken until the game stops */
            if (v->in_len && v->in_at >= v->in_len) { taken(v); v->cmd_state = CMD_NONE; }
            break;
        default:
            break;   /* a 0x11 keep-alive or a word nothing waits for */
        }
        break;
    }
}

/* the GameCube reset the JOY Bus */
static void reset(VGba* v, u64 now)
{
    switch (v->state) {
    case BOOT_WAIT_RESET:
        offer(v, MB_GAME_CODE);
        v->joystat = 0x10 | JSTAT_SEND;
        v->state = BOOT_GAME_CODE;
        break;
    case BOOT_STARTING:
        if (now < v->starting_until) break;
        v->state = SERVE;
        /* fall through */
    case SERVE:
        v->joystat = 0;
        offer(v, v->boot_key);
        v->cmd_state = CMD_KEY_ECHO;
        break;
    default:
        break;
    }
}

int vgba_joybus(VGba* v, u8 data[5], u64 now)
{
    if (!vgba_listening(v, now)) return 0;
    if (v->state == BOOT_STARTING) v->state = SERVE;   /* back on the cable */
    const u8 cmd = data[0];
    switch (cmd) {
    case 0x00:   /* status */
        data[0] = 0x00; data[1] = 0x04; data[2] = v->joystat;
        return 3;
    case 0xFF: {  /* reset: the reply is the status before the GBA sees it */
        u8 before = v->joystat;
        reset(v, now);
        data[0] = 0x00; data[1] = 0x04; data[2] = before;
        return 3;
    }
    case 0x14: {  /* read: the word the GBA offered */
        put32(data, v->trans);
        data[4] = v->joystat;
        v->joystat &= (u8)~JSTAT_SEND;
        sent(v);
        return 5;
    }
    case 0x15: {  /* write */
        u32 w = le32(data + 1);
        v->joystat |= JSTAT_RECV;
        data[0] = v->joystat;
        v->joystat &= (u8)~JSTAT_RECV;   /* taken at once */
        received(v, w, now);
        return 1;
    }
    }
    return 0;
}
