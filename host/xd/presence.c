/* XD: Discord activity, as host/presence.c gives Colosseum's: with COLO_PRESENCE=1 each change in what the player
 * is doing is printed as one `[presence] {...}` line on stdout, which the launcher reads and passes to Discord.
 *
 *   mode      "boot" (no floor yet), "field", "battle", "scene" (a floor of the story's without a place to walk:
 *             a cutscene's) or "menu" (the title, VS mode's screens: a floor with no place name)
 *   story     1 when the last floor that wasn't a battle's was a named place, 0 after the menus
 *   floor     the floor's id, area its area (the table's byte at +0), place the game's own name for it (the floor's
 *             place name message, +0x18)
 *   opponent  in a battle, the trainer on the other side as the game names them, e.g. "CIPHER PETER"
 *   lead      the first Pokémon in the player's party that isn't an egg, and its level
 *
 * Read once a frame (GSgfxRender, below). A battle is the game's fightMain thread running. */
#include "../colo.h"
#include <stdio.h>
#include <stdlib.h>

enum { TEXT = 64 };
#define FIGHT_MAIN 0x801EEFC4u   /* fightMain: the battle's GS thread */
#define FLOOR_KIND_FIELD 1
#define FLOOR_MANAGER 0x804EB150u   /* _floorManager: 0 until the floor manager starts */

extern s32 GSfloorGetCurrent(void);
extern gptr floorDataBiosGetPtr(u32 key);
extern gptr GSmsgGetGSchar(u32 key);
extern gptr fightFloorGetValidFightSidePtr(gptr floor, u16 side);
extern gptr fightSideGetValidFightTrainerPtr(gptr side, u16 idx);
extern u32 fightTrainerGetNamePtr(gptr trainer);
extern gptr fightTrainerGetPrefixNamePtr(gptr trainer);
extern gptr savedataGetStatus(gptr save, s32 kind);
extern gptr heroBiosGetPokemonPtr(gptr hero, u16 index);
extern u32 pokemonBiosGetPokemonDataId(gptr pokemon);
extern u8 pokemonBiosGetLevel(gptr pokemon);
extern u8 pokemonBiosGetTamagoFlag(gptr pokemon);
extern gptr pokemonDataBiosGetPtr(u16 species);
extern u32 pokemonDataBiosGetName(gptr data);
extern int colo_gsthread_entry_running(gptr entry);

typedef struct { const char* mode; u32 floor, area, level, story; char place[TEXT], opponent[TEXT], lead[TEXT]; } Presence;
static int enabled = -1;
static Presence last;

/* the game's text (UTF-16, big-endian, ending at 0 or a control code) as UTF-8 with JSON's escapes */
static void text_from_game(char* out, size_t size, gptr text)
{
    size_t n = 0;
    out[0] = 0;
    if (!text) return;
    for (int i = 0; i < 48; i++) {
        u16 c = rd16(text + 2 * i);
        if (!c || c == 0xFFFF) break;
        char u[8]; int len = 0;
        if (c == '"' || c == '\\') { u[0] = '\\'; u[1] = (char)c; len = 2; }
        else if (c < 0x20) continue;
        else if (c < 0x80) u[len++] = (char)c;
        else if (c < 0x800) { u[len++] = (char)(0xC0 | c >> 6); u[len++] = (char)(0x80 | (c & 0x3F)); }
        else if (c >= 0xD800 && c < 0xE000) continue;
        else { u[len++] = (char)(0xE0 | c >> 12); u[len++] = (char)(0x80 | (c >> 6 & 0x3F)); u[len++] = (char)(0x80 | (c & 0x3F)); }
        if (n + (size_t)len + 1 > size) break;
        memcpy(out + n, u, (size_t)len);
        n += (size_t)len;
    }
    out[n] = 0;
}
static void message_text(char* out, size_t size, u32 key) { if (key) text_from_game(out, size, GSmsgGetGSchar(key)); else out[0] = 0; }

static void opponent(char* out, size_t size)
{
    out[0] = 0;
    gptr side = fightFloorGetValidFightSidePtr(0, 1);
    if (!side) return;
    for (u16 i = 0; i < 2; i++) {
        gptr trainer = fightSideGetValidFightTrainerPtr(side, i);
        if (!trainer) continue;
        char prefix[TEXT], name[TEXT];
        text_from_game(prefix, sizeof prefix, fightTrainerGetPrefixNamePtr(trainer));
        text_from_game(name, sizeof name, fightTrainerGetNamePtr(trainer));
        if (!name[0]) continue;
        snprintf(out, size, "%s%s%s", prefix, prefix[0] ? " " : "", name);
        return;
    }
}

static void lead(Presence* p)
{
    static u32 named = 0xFFFF;
    static char name[TEXT];
    gptr hero = savedataGetStatus(0, 2);
    for (u16 i = 0; hero && i < 6; i++) {
        gptr pokemon = heroBiosGetPokemonPtr(hero, i);
        u32 species = pokemon ? (pokemonBiosGetPokemonDataId(pokemon) & 0xFFFF) : 0;
        if (!species || pokemonBiosGetTamagoFlag(pokemon)) continue;
        if (species != named) {
            gptr data = pokemonDataBiosGetPtr((u16)species);
            message_text(name, sizeof name, data ? pokemonDataBiosGetName(data) : 0);
            named = species;
        }
        memcpy(p->lead, name, sizeof name);
        p->level = pokemonBiosGetLevel(pokemon);
        return;
    }
}

static int same(const Presence* a, const Presence* b)
{
    return a->mode == b->mode && a->story == b->story && a->floor == b->floor && a->area == b->area && a->level == b->level &&
           !strcmp(a->place, b->place) && !strcmp(a->opponent, b->opponent) && !strcmp(a->lead, b->lead);
}

void colo_presence_frame(void)
{
    if (enabled < 0) { const char* e = getenv("COLO_PRESENCE"); enabled = e && !strcmp(e, "1"); }
    if (!enabled) return;
    Presence p;
    memset(&p, 0, sizeof p);
    static u32 floor_id = ~0u;
    static gptr floor;
    static char place[TEXT];
    p.floor = rd32(FLOOR_MANAGER) ? (u32)GSfloorGetCurrent() : 0;
    if ((s32)p.floor < 0) p.floor = 0;
    if (p.floor != floor_id) {
        floor_id = p.floor;
        floor = p.floor ? floorDataBiosGetPtr(p.floor) : 0;
        place[0] = 0;
        if (floor) message_text(place, sizeof place, rd32(floor + 0x18));
    }
    u8 kind = 0;
    if (floor) { p.area = rd8(floor); kind = rd8(floor + 1); memcpy(p.place, place, sizeof place); }
    if (colo_gsthread_entry_running(FIGHT_MAIN)) { p.mode = "battle"; opponent(p.opponent, sizeof p.opponent); }
    else if (!floor) p.mode = "boot";
    else p.mode = !p.place[0] ? "menu" : kind == FLOOR_KIND_FIELD ? "field" : "scene";
    static u8 story;
    if (floor && p.mode[0] != 'b') story = p.place[0] != 0;
    p.story = story;
    if (floor) lead(&p);
    if (last.mode && same(&p, &last)) return;
    last = p;
    printf("[presence] {\"mode\":\"%s\",\"story\":%u,\"floor\":%u,\"area\":%u,\"place\":\"%s\",\"opponent\":\"%s\",\"lead\":\"%s\",\"level\":%u}\n",
           p.mode, p.story, p.floor, p.area, p.place, p.opponent, p.lead, p.level);
    fflush(stdout);
}

/* XD's frame: the main loop renders once a frame (pokecolo.cpp), on the game's thread; XD waits for its retraces
 * elsewhere than VIWaitForRetrace, where Colosseum's frame hooks are. tools/link.py wraps GSgfxRender. */
extern void __real_GSgfxRender(void);
void __wrap_GSgfxRender(void)
{
    { extern void colo_xd_packs_frame(void); colo_xd_packs_frame(); }   /* (host/xd/packs.c) */
    { extern void colo_randomizer_sync(void); colo_randomizer_sync(); }   /* (host/randomizer.c, after the packs' rows) */
    { extern void colo_items_pocket_sync(void); colo_items_pocket_sync(); }   /* (host/itemspocket.c) */
    { extern void colo_story_edits_frame(void); colo_story_edits_frame(); }   /* (host/storyedits.c: the shops' lists) */
    colo_presence_frame();
    { extern void colo_launcher_frame(void); colo_launcher_frame(); }   /* (host/launcherlink.c) */
    { extern void colo_shadowtrade_frame(void); colo_shadowtrade_frame(); }   /* (host/xd/shadowtrade.c) */
    { extern void colo_shader_warmup_frame(void); colo_shader_warmup_frame(); }   /* (host/gx_glue.cpp) */
    { extern void colo_battle_speed_frame(void); colo_battle_speed_frame(); }   /* (host/battlespeed.c) */
    { extern void colo_xd_warp_watchdog(void); colo_xd_warp_watchdog(); }   /* (host/xd/warp.c: COLO_XD_WARP's tour) */
    { extern void colo_xd_hq_music_frame(void); colo_xd_hq_music_frame(); }   /* (host/xd/hqmusic.c) */
    { extern void colo_battle_light_frame(void); colo_battle_light_frame(); }   /* (host/battlelight.c) */
    { extern void colo_follower_frame(void); colo_follower_frame(); }   /* (host/follower.c) */
    {   /* test aid: COLO_INPUT's wID entries (host/testpad.c) count a menu window taking the keys as its opening */
        extern u32 windowGetActiveID(void);
        extern void colo_test_window_opened(u32 id);
        static u32 last_window;
        u32 w = windowGetActiveID();
        if (w != last_window && w) { extern void colo_autosave_changed(int big); colo_test_window_opened(w); colo_autosave_changed(0); }
        if (w != last_window && getenv("COLO_DEBUG_MENU")) { extern u32 VIGetRetraceCount(void); colo_log("window 0x%x @%u\n", w, VIGetRetraceCount()); }
        last_window = w;
    }
    __real_GSgfxRender();
}
