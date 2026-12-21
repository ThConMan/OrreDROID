/* Discord activity, for the launcher: with COLO_PRESENCE=1 (the launcher sets it), each change in what the
 * player is doing is printed to stdout as one `[presence] {...}` line. The launcher reads those lines and
 * talks to Discord itself, so the game has no network code for it and plays the same without it.
 *
 *   mode      "boot" (no floor yet), "movie", "field", "battle", "scene" (a story cutscene's own floor) or
 *             "menu" (the title, the mode menu, Battle Mode's screens: any other floor)
 *   story     1 when the last floor that wasn't a stadium's was a place in the story (a field or a cutscene),
 *             so a battle is the story's; 0 after the menus, so in Battle Mode
 *   floor     the floor's id, area its area (the floor table's byte at +1), place the game's own name for
 *             the place (the floor's place name message), as the save screen shows it
 *   opponent  in a battle, the trainer on the other side as the game names them, e.g. "RIDER WILLIE"
 *   lead      the first Pokemon in the player's party that isn't an egg, and its level
 * Names are the game's text as it is, in capitals; the launcher decides how to show them.
 *
 * Read once a frame from VIWaitForRetrace, the game's frame boundary; a line is printed only when one of
 * these changes. COLO_PRESENCE_FLOORS=1 also prints the whole floor table once (a test aid). */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TEXT = 64, MOVIE_FRAMES = 30 };
/* Floor kinds (the table's top 3 bits): a field, a floor battles are fought on (a stadium's too), an event (a cutscene's floor, or a
 * menu's when it has no place name) */
enum { FLOOR_ENTRY = 0x4C, FLOOR_KIND_FIELD = 1, FLOOR_KIND_FIGHT = 2, FLOOR_KIND_EVENT = 5 };
static const char MODE_BATTLE[] = "battle", MODE_MOVIE[] = "movie";
#define FLOOR_COUNT 0x80478FB8u   /* lbl_80478FB8: points to the floor table's header (+0 the number of floors) */
#define FLOOR_TABLE 0x80478FBCu   /* lbl_80478FBC: points to its 0x4C-byte entries (floorDataBiosGetPtr) */
#define FLOOR_CONTEXT 0x8047ACC8u /* lbl_8047ACC8: the floor manager's context, 0 until it starts (std092_getCurrentRoomID) */

extern u32 std092_getCurrentRoomID(void);
extern gptr floorDataBiosGetPtr(u32 floor);
extern u8 floorDataBiosGetArea(gptr floor);
extern u32 floorDataBiosGetPlaceName(gptr floor);
extern gptr GSmsgGetGSchar(u32 key);
extern u8 fightIsBattleActive(void);
extern gptr fightFloorBiosGetFightFloorPtr(void);
extern gptr fightFloorBiosGetFightSidePtr(gptr fight, u16 side);
extern gptr fightSideBiosGetFightTrainerPtr(gptr side, u16 trainer);
extern u8 fightTrainerCheckValid(gptr trainer);
extern gptr fightTrainerGetNamePtr(gptr trainer);
extern gptr fightTrainerGetKindPrefixName(gptr trainer);
extern gptr savedataGetStatus(u32 index, u32 type);
extern gptr heroBiosGetPokemonPtr(gptr hero, u16 slot);
extern u16 pokemonBiosGetPokemonDataId(gptr pokemon);
extern u8 pokemonBiosGetLevel(gptr pokemon);
extern u8 pokemonBiosGetTamagoFlag(gptr pokemon);
extern gptr pokemonDataBiosGetPtr(u16 species);
extern u32 pokemonDataBiosGetName(gptr data);

typedef struct {
    const char* mode;
    u32 floor, area;
    char place[TEXT], opponent[TEXT], lead[TEXT];
    u32 level, story;
} Presence;

static int enabled = -1;
static Presence last;
static u32 movie_frames = MOVIE_FRAMES;   /* frames since a movie frame was drawn, from thp.c */

void colo_presence_movie_frame(void) { movie_frames = 0; }

/* The game's text (UTF-16, big-endian, ending at 0) as UTF-8 with JSON's escapes, cut to fit. A control code
 * (0xFFFF and what follows) ends it: names have none. */
static void text_from_game(char* out, size_t size, gptr text)
{
    size_t n = 0;
    out[0] = 0;
    if (!text) return;
    for (int i = 0; i < 48; i++) {
        u16 c = rd16(text + 2 * i);
        if (!c || c == 0xFFFF) break;
        char utf8[8]; int len = 0;
        if (c == '"' || c == '\\') { utf8[0] = '\\'; utf8[1] = (char)c; len = 2; }
        else if (c < 0x20) continue;
        else if (c < 0x80) utf8[len++] = (char)c;
        else if (c < 0x800) { utf8[len++] = (char)(0xC0 | c >> 6); utf8[len++] = (char)(0x80 | (c & 0x3F)); }
        else if (c >= 0xD800 && c < 0xE000) continue;
        else { utf8[len++] = (char)(0xE0 | c >> 12); utf8[len++] = (char)(0x80 | (c >> 6 & 0x3F)); utf8[len++] = (char)(0x80 | (c & 0x3F)); }
        if (n + (size_t)len + 1 > size) break;
        memcpy(out + n, utf8, (size_t)len);
        n += (size_t)len;
    }
    out[n] = 0;
}

static void message_text(char* out, size_t size, u32 key) { if (key) text_from_game(out, size, GSmsgGetGSchar(key)); else out[0] = 0; }

/* The trainer battling the player: side 1's first trainer the game has as valid. */
static void opponent(char* out, size_t size)
{
    out[0] = 0;
    gptr fight = fightFloorBiosGetFightFloorPtr();
    gptr side = fight ? fightFloorBiosGetFightSidePtr(fight, 1) : 0;
    if (!side) return;
    for (u16 i = 0; i < 2; i++) {
        gptr trainer = fightSideBiosGetFightTrainerPtr(side, i);
        if (!trainer || !fightTrainerCheckValid(trainer)) continue;
        char prefix[TEXT], name[TEXT];
        text_from_game(prefix, sizeof prefix, fightTrainerGetKindPrefixName(trainer));
        text_from_game(name, sizeof name, fightTrainerGetNamePtr(trainer));
        if (!name[0]) continue;
        snprintf(out, size, "%s%s%s", prefix, prefix[0] ? " " : "", name);
        return;
    }
}

static void lead(Presence* p)
{
    static u16 named = 0xFFFF;
    static char name[TEXT];
    gptr hero = savedataGetStatus(0, 2);
    for (u16 i = 0; hero && i < 6; i++) {
        gptr pokemon = heroBiosGetPokemonPtr(hero, i);
        u16 species = pokemon ? pokemonBiosGetPokemonDataId(pokemon) : 0;
        if (!species || pokemonBiosGetTamagoFlag(pokemon)) continue;
        if (species != named) {
            gptr data = pokemonDataBiosGetPtr(species);
            message_text(name, sizeof name, data ? pokemonDataBiosGetName(data) : 0);
            named = species;
        }
        memcpy(p->lead, name, sizeof name);
        p->level = pokemonBiosGetLevel(pokemon);
        return;
    }
}

static void dump_floors(void)
{
    gptr header = rd32(FLOOR_COUNT), table = rd32(FLOOR_TABLE);
    u32 count = header ? rd32(header) : 0;
    if (!table || count > 0x1000) return;
    for (u32 i = 0; i < count; i++) {
        gptr f = table + i * FLOOR_ENTRY;
        char place[TEXT];
        message_text(place, sizeof place, floorDataBiosGetPlaceName(f));
        colo_log("floor %u: id %u kind %u area %u group 0x%x map 0x%x place 0x%x \"%s\"\n", i, rd32(f + 0xC), rd8(f) >> 5 & 7,
                 rd8(f + 1), rd32(f + 4), rd32(f + 8), floorDataBiosGetPlaceName(f), place);
    }
}

static int same(const Presence* a, const Presence* b)
{
    return a->mode == b->mode && a->story == b->story && a->floor == b->floor && a->area == b->area && a->level == b->level && !strcmp(a->place, b->place) &&
           !strcmp(a->opponent, b->opponent) && !strcmp(a->lead, b->lead);
}

void colo_presence_frame(void)
{
    if (enabled < 0) {
        const char* e = getenv("COLO_PRESENCE");
        enabled = e && !strcmp(e, "1");
    }
    if (movie_frames < MOVIE_FRAMES) movie_frames++;
    if (!enabled) return;

    Presence p;
    memset(&p, 0, sizeof p);
    /* the floor table is searched only when the floor changes (a missing floor is logged by the game) */
    static u32 floor_id = ~0u;
    static gptr floor;
    static char place[TEXT];
    p.floor = rd32(FLOOR_CONTEXT) ? std092_getCurrentRoomID() : 0;
    if (p.floor != floor_id) {
        floor_id = p.floor;
        floor = p.floor ? floorDataBiosGetPtr(p.floor) : 0;
        place[0] = 0;
        if (floor) message_text(place, sizeof place, floorDataBiosGetPlaceName(floor));
        static int dumped;
        if (floor && !dumped && getenv("COLO_PRESENCE_FLOORS")) { dumped = 1; dump_floors(); }
    }
    u8 kind = 0;   /* the table's kind, not floorDataBiosGetFloorKind's, which has a stadium out of a battle as a field */
    if (floor) { p.area = floorDataBiosGetArea(floor); kind = rd8(floor) >> 5 & 7; memcpy(p.place, place, sizeof place); }
    if (movie_frames < MOVIE_FRAMES) p.mode = MODE_MOVIE;
    else if (fightIsBattleActive()) { p.mode = MODE_BATTLE; opponent(p.opponent, sizeof p.opponent); }
    else if (!floor) p.mode = "boot";
    else p.mode = kind == FLOOR_KIND_FIELD || kind == FLOOR_KIND_FIGHT ? "field" : kind == FLOOR_KIND_EVENT && p.place[0] ? "scene" : "menu";
    /* Story or not, by the last field, cutscene or menu floor: a stadium's floor is also Battle Mode's */
    static u8 story;
    if (floor && kind != FLOOR_KIND_FIGHT) story = (kind == FLOOR_KIND_FIELD || kind == FLOOR_KIND_EVENT) && p.place[0];
    p.story = story;
    if (floor) lead(&p);

    if (last.mode && same(&p, &last)) return;
    last = p;
    printf("[presence] {\"mode\":\"%s\",\"story\":%u,\"floor\":%u,\"area\":%u,\"place\":\"%s\",\"opponent\":\"%s\",\"lead\":\"%s\",\"level\":%u}\n",
           p.mode, p.story, p.floor, p.area, p.place, p.opponent, p.lead, p.level);
    /* a pipe is fully buffered: the launcher should see the change now */
    fflush(stdout);
}
