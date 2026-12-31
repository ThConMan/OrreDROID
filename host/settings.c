/* Settings: the options the in-game Settings screen (host/settingsmenu.c) shows, for Colosseum and XD alike, on three
 * pages: Display, Graphics and Sound. They are the launcher's options of the same names (src/port.js), the ones that can
 * change while the game runs.
 *
 * The picture and window options are the renderer's (ext/sms_gx: gx_settings.cpp and gx_settings_extra.cpp, its
 * port_settings.h tables, which apply a change at once or say when): this file picks the launcher's among them, in the
 * launcher's words, and leaves out what the launcher has no setting for (the colour and HDR options, and the ones only
 * Sunshine has). A row shows only where it can be changed now, as the renderer says (no Monitor row with one monitor, no
 * Fullscreen resolution unless fullscreen is exclusive, no HD textures row when the pack was off at start).
 *
 * The volumes and frame rate are this file's: Master (all the game's sound: host/audio.c scales what it plays), Music
 * and Sound effects (MusyX keeps the two apart: a voice of a song is music, one of a sound effect, a cry or an ambient
 * sound an effect; port_src/musyx_dsp.c scales each voice as it mixes it, XD's streamed sound with the music), and Frame
 * rate (30, 60 or 120 fps, or unlimited, host/sdk.c, starting from COLO_FPS). Volumes start from COLO_VOLUME, COLO_MUSIC_VOLUME and
 * COLO_SFX_VOLUME (percent, 100 as the game plays). COLO_CRY_VOLUME (the launcher's own volume for Pokemon cries) gives
 * cries a volume of their own in place of their group's; it has no row here.
 *
 * Changes last until the game closes. When the launcher starts the game it names a file in COLO_SETTINGS_SAVE, and every
 * change made here is written to it at once, as a JSON object of the launcher's setting names and the values' names as
 * this screen shows them ({"msaa": "4x", "volumeMusic": "60"}); the launcher reads it when the game closes and keeps
 * them, so the next game starts with them (src/game-settings.js). */
#include "colo.h"
#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the volumes ---- */

enum { VOL_MASTER, VOL_MUSIC, VOL_EFFECTS, VOLUMES };
enum { VOL_STEP = 5, VOL_VALUES = 100 / VOL_STEP + 1 };
static volatile int volume[VOLUMES] = {100, 100, 100};

static void read_volumes(void)
{
    static int done;
    if (done) return;
    done = 1;
    static const char* const env[VOLUMES] = {"COLO_VOLUME", "COLO_MUSIC_VOLUME", "COLO_SFX_VOLUME"};
    for (int i = 0; i < VOLUMES; i++) {
        const char* e = getenv(env[i]);
        if (!e || !*e) continue;
        int v = atoi(e);
        volume[i] = v < 0 ? 0 : v > 100 ? 100 : v;
        if (volume[i] != 100) colo_log("settings: %s %d\n", env[i], volume[i]);
    }
}

extern int colo_window_focused(void);   /* pad.cpp: real SDL window focus */
static int mute_unfocused = -1;
static int read_mute_unfocused(void)
{
    if (mute_unfocused < 0) {
        const char* e = getenv("COLO_MUTE_UNFOCUSED");
        mute_unfocused = e && !strcmp(e, "1");
        if (mute_unfocused) colo_log("settings: COLO_MUTE_UNFOCUSED 1\n");
    }
    return mute_unfocused;
}

int colo_volume_master(void)
{
    read_volumes();
    if (read_mute_unfocused() && !colo_window_focused()) return 0;
    return volume[VOL_MASTER] * 256 / 100;
}

int colo_volume_group(int music)
{
    read_volumes();
    return volume[music ? VOL_MUSIC : VOL_EFFECTS] * 256 / 100;
}

/* COLO_CRY_VOLUME (percent): Pokemon cries at a volume of their own, 256 as played, in place of their group's (both
 * games' port_src/musyx_dsp.c tell a cry's voices). -1 when unset: a cry keeps its group's volume, as it always has, the
 * sound effects' in Colosseum and the music's in XD, which streams its cries as it streams its songs. */
int colo_volume_cry(void)
{
    static volatile int cry = -2;
    if (cry == -2) {
        const char* e = getenv("COLO_CRY_VOLUME");
        int v = -1;
        if (e && *e) {
            v = atoi(e);
            v = v < 0 ? 0 : v > 100 ? 100 : v;
            colo_log("settings: COLO_CRY_VOLUME %d\n", v);
            v = v * 256 / 100;
        }
        cry = v;
    }
    return cry;
}

static int vol_count(void) { return VOL_VALUES; }
static const char* vol_name(int value)
{
    static char text[8];
    snprintf(text, sizeof text, "%d", value * VOL_STEP);
    return text;
}
#define VOLUME_ROW(N, I)                                                                    \
    static int vol_get_##N(void) { read_volumes(); return (volume[I] + VOL_STEP / 2) / VOL_STEP; } \
    static int vol_set_##N(int value)                                                       \
    {                                                                                       \
        if (value < 0 || value >= VOL_VALUES) return 0;                                     \
        volume[I] = value * VOL_STEP;                                                       \
        return 1;                                                                           \
    }
VOLUME_ROW(master, VOL_MASTER)
VOLUME_ROW(music, VOL_MUSIC)
VOLUME_ROW(effects, VOL_EFFECTS)

static int mute_unfocused_count(void) { return 2; }
static const char* mute_unfocused_name(int value) { return value ? "On" : "Off"; }
static int mute_unfocused_get(void) { return read_mute_unfocused(); }
static int mute_unfocused_set(int value) { mute_unfocused = value ? 1 : 0; return 1; }
static const PortSetting mute_unfocused_setting = {
    "muteUnfocused", 0, 0, "", "", 0, NULL, mute_unfocused_count, mute_unfocused_name, mute_unfocused_get, mute_unfocused_set
};

static const PortSetting volumes[VOLUMES] = {
    {"volumeMaster", 0, 0, "", "", 0, NULL, vol_count, vol_name, vol_get_master, vol_set_master},
    {"volumeMusic", 0, 0, "", "", 0, NULL, vol_count, vol_name, vol_get_music, vol_set_music},
    {"volumeEffects", 0, 0, "", "", 0, NULL, vol_count, vol_name, vol_get_effects, vol_set_effects},
};

/* ---- frame rate ---- */

static const int fps_values[] = {30, 60, 120, COLO_FPS_UNLIMITED};
static const char* const fps_names[] = {"30 fps", "60 fps", "120 fps", "Unlimited"};
enum { FPS_VALUES = sizeof fps_values / sizeof fps_values[0] };

static int fps_count(void) { return FPS_VALUES; }
static const char* fps_name(int value)
{
    return (unsigned)value < FPS_VALUES ? fps_names[value] : "";
}
static int fps_get(void)
{
    const int cur = colo_fps();
    if (cur < 60) return 0;
    if (cur > 120) return 3;
    if (cur >= 120) return 2;
    return 1;
}
static int fps_set(int value)
{
    if ((unsigned)value >= FPS_VALUES) return 0;
    colo_set_fps(fps_values[value]);
    return 1;
}
static const PortSetting frame_rate_setting = {
    "frameRate", 0, 0, "", "", 0, NULL, fps_count, fps_name, fps_get, fps_set
};

/* ---- online co-op (host/netcoop.c): open or close a room for the active singleplayer save ---- */
extern int colo_netcoop_live_state(void);
extern const char* colo_netcoop_code(void);
extern void colo_netcoop_peer(char* out, size_t n);
extern int colo_netcoop_can_host(const char** why);
extern int colo_netcoop_request_host(void);
extern void colo_netcoop_stop_host(void);
extern int colo_netcoop_copy_code(void);
extern int colo_netcoop_public(void);
extern int colo_netcoop_set_public(int on);

static int coop_room_count(void) { return 2; }
static int coop_room_get(void)
{
    const int st = colo_netcoop_live_state();
    return st == 2 || st == 3 ? 1 : 0;
}
static const char* coop_room_name(int value)
{
    (void)value;
    static char buf[64];
    const int st = colo_netcoop_live_state();
    if (st == 1) return "Opening...";
    if (st == 2) return "Close room";
    if (st == 3) {
        char peer[32]; colo_netcoop_peer(peer, sizeof peer);
        snprintf(buf, sizeof buf, "Playing (%s) - Close", peer[0] ? peer : "Player 2");
        return buf;
    }
    if (st == 4) {
        char peer[32]; colo_netcoop_peer(peer, sizeof peer);
        snprintf(buf, sizeof buf, "Joined %s", peer[0] ? peer : "host");
        return buf;
    }
    return colo_netcoop_can_host(NULL) ? "Open room" : "Unavailable";
}
static int coop_room_set(int value)
{
    (void)value;
    const int st = colo_netcoop_live_state();
    if (st == 0) return colo_netcoop_request_host();
    if (st == 1 || st == 2 || st == 3) { colo_netcoop_stop_host(); return 1; }
    return 0;
}

static int coop_code_avail(void)
{
    const int st = colo_netcoop_live_state();
    return (st == 2 || st == 3) && colo_netcoop_code()[0] != 0;
}
static int coop_code_count(void) { return 1; }
static int coop_code_get(void) { return 0; }
static const char* coop_code_name(int value)
{
    (void)value;
    static char buf[48];
    snprintf(buf, sizeof buf, "%s  (Copy)", colo_netcoop_code());
    return buf;
}
static int coop_code_set(int value)
{
    (void)value;
    return colo_netcoop_copy_code();
}

static int coop_public_avail(void) { return colo_netcoop_live_state() != 4; }
static int coop_public_count(void) { return 2; }
static const char* coop_public_name(int value) { return value ? "On" : "Off"; }
static int coop_public_get(void) { return colo_netcoop_public(); }
static int coop_public_set(int value) { return colo_netcoop_set_public(value); }

static const PortSetting coop_settings[3] = {
    {"coopRoom", 0, 0, "", "", 0, NULL, coop_room_count, coop_room_name, coop_room_get, coop_room_set},
    {"coopPublic", 0, 0, "", "", 0, coop_public_avail, coop_public_count, coop_public_name, coop_public_get, coop_public_set},
    {"coopCode", 0, 0, "", "", 0, coop_code_avail, coop_code_count, coop_code_name, coop_code_get, coop_code_set},
};

/* ---- the Pokemon that follows the player (host/follower.c) ---- */
extern int colo_follower_on(void);
extern void colo_follower_set(int on);
static int follow_count(void) { return 2; }
static const char* follow_name(int value) { return value ? "On" : "Off"; }
static int follow_get(void) { return colo_follower_on() != 0; }
static int follow_set(int value) { colo_follower_set(value); return 1; }
static const PortSetting follow_setting = {
    "pokemonFollow", 0, 0, "", "", 0, NULL, follow_count, follow_name, follow_get, follow_set
};

/* ---- the cheats (host/cheats.c, the F9 menu's), which keep themselves ---- */
#include "cheats.h"
#include "port_include/port_cheats.h"
extern int colo_netcoop_guest(void);
/* a joined story's cheats are its host's */
static int cheat_avail(void) { return port_cheat_usable(0) && !colo_netcoop_guest(); }
#define CHEAT_SETTING(ID) \
    static int count_##ID(void) { return port_cheat_row(CHEAT_##ID)->count; } \
    static const char* name_##ID(int value) { return !value ? "Off" : count_##ID() == 2 ? "On" : port_cheat_row(CHEAT_##ID)->names[value]; } \
    static int get_##ID(void) { return port_cheat_get(CHEAT_##ID); } \
    static int set_##ID(int value) { port_cheat_set(CHEAT_##ID, value); return port_cheat_get(CHEAT_##ID) == value; }
CHEAT_SETTING(WALK) CHEAT_SETTING(PURIFY) CHEAT_SETTING(EXP) CHEAT_SETTING(MONEY) CHEAT_SETTING(HP) CHEAT_SETTING(OHKO)
CHEAT_SETTING(PP) CHEAT_SETTING(SNAG) CHEAT_SETTING(SNAG_ANY) CHEAT_SETTING(SHINY)
static int button_count(void) { return 1; }
static int button_get(void) { return 0; }
static const char* heal_name(int value) { (void)value; return "Heal"; }
static int heal_set(int value) { (void)value; port_cheat_press(CHEAT_HEAL); return 1; }
static const char* clear_name(int value) { (void)value; return "Turn off"; }
static int clear_set(int value)
{
    (void)value;
    for (int i = 0; i < CHEAT_COUNT; i++) if (port_cheat_get(i)) port_cheat_set(i, 0);
    return 1;
}
#define CHEAT_ROW(ID, KEY) {KEY, 0, 0, "", "", 0, cheat_avail, count_##ID, name_##ID, get_##ID, set_##ID}
static const PortSetting cheat_settings[] = {
    CHEAT_ROW(WALK, "cheatWalk"), CHEAT_ROW(PURIFY, "cheatPurify"), CHEAT_ROW(EXP, "cheatExp"), CHEAT_ROW(MONEY, "cheatMoney"),
    CHEAT_ROW(HP, "cheatHp"), CHEAT_ROW(OHKO, "cheatOhko"), CHEAT_ROW(PP, "cheatPp"), CHEAT_ROW(SNAG, "cheatSnag"),
    CHEAT_ROW(SNAG_ANY, "cheatSnagAny"), CHEAT_ROW(SHINY, "cheatShiny"),
    {"cheatHeal", 0, 0, "", "", 0, cheat_avail, button_count, heal_name, button_get, heal_set},
    {"cheatsOff", 0, 0, "", "", 0, cheat_avail, button_count, clear_name, button_get, clear_set},
};
enum { CHEAT_SETTINGS = sizeof cheat_settings / sizeof cheat_settings[0] };

/* ---- the rows ---- */

static const struct {
    int page;
    const char* id;   /* the launcher's name for it, and the renderer's */
    const char* label;
    const char* hint;
    int kind;
} defs[] = {
    {COLO_SETTINGS_DISPLAY, "fullscreen", "Fullscreen", "Fills the whole screen. F11 or Alt+Enter does this too.", COLO_ROW_SWITCH},
    {COLO_SETTINGS_DISPLAY, "fullscreenMode", "Fullscreen type",
     "Borderless covers the desktop. Exclusive switches the display to the fullscreen resolution.", COLO_ROW_LIST},
    {COLO_SETTINGS_DISPLAY, "exclusiveResolution", "Fullscreen resolution",
     "The display's resolution in exclusive fullscreen. Desktop leaves it as it is.", COLO_ROW_LIST},
    {COLO_SETTINGS_DISPLAY, "display", "Monitor", "Moves the game to another monitor.", COLO_ROW_LIST},
    {COLO_SETTINGS_DISPLAY, "aspect", "Aspect ratio",
     "Keep the picture's shape, stretch it to fill the screen, or scale it in whole steps.", COLO_ROW_LIST},
    {COLO_SETTINGS_DISPLAY, "brightness", "Brightness", "100 shows the picture as the game draws it.", COLO_ROW_LIST},
    {COLO_SETTINGS_DISPLAY, "frameRate", "Frame rate",
     "30 is the GameCube's own, 60 the default, 120 smoother on a fast display. Unlimited draws all it can, and runs hot.", COLO_ROW_LIST},
    {COLO_SETTINGS_DISPLAY, "vsync", "V-Sync",
     "Waits for the display before showing each frame: no tearing, but it can hold the frame rate down.", COLO_ROW_LIST},
    {COLO_SETTINGS_DISPLAY, "overlay", "Performance overlay", "Shows the frame rate and where each frame's time goes.",
     COLO_ROW_SWITCH},
    {COLO_SETTINGS_GRAPHICS, "resolution", "Resolution",
     "How sharp the game is drawn. Higher costs speed and video memory. Native is the GameCube's own.", COLO_ROW_LIST},
    {COLO_SETTINGS_GRAPHICS, "msaa", "Anti-aliasing", "Smooths the edges of models. Costs speed at high resolutions.",
     COLO_ROW_LIST},
    {COLO_SETTINGS_GRAPHICS, "fxaa", "FXAA", "Smooths the jagged edges anti-aliasing leaves, at a small cost.", COLO_ROW_SWITCH},
    {COLO_SETTINGS_GRAPHICS, "anisotropic", "Anisotropic filtering", "Keeps the ground and walls sharp when seen at a slant.",
     COLO_ROW_LIST},
    {COLO_SETTINGS_GRAPHICS, "sharpen", "Sharpening", "Sharpens the picture as it is scaled to the screen.", COLO_ROW_LIST},
    {COLO_SETTINGS_GRAPHICS, "presentFilter", "Upscaler",
     "How the picture is scaled to the screen. FSR 1 and NIS draw at a lower resolution and scale it up.", COLO_ROW_LIST},
    {COLO_SETTINGS_GRAPHICS, "fsrMode", "Upscaling quality",
     "The resolution FSR 1 or NIS draws at. Performance is the fastest, Quality the sharpest.", COLO_ROW_LIST},
    {COLO_SETTINGS_GRAPHICS, "textures", "HD textures", "The HD texture pack in place of the game's own textures.",
     COLO_ROW_SWITCH},
    {COLO_SETTINGS_GRAPHICS, "shaderWarmup", "Shader warm-up",
     "Prepares each area's shaders while it loads, so they don't stutter as you play. From the next area.",
     COLO_ROW_SWITCH},
    {COLO_SETTINGS_GRAPHICS, "pokemonFollow", "Pokémon follow", "A Pokémon from your party walks behind you. Pick any with FOLLOW in the Party menu.",
     COLO_ROW_SWITCH},
    {COLO_SETTINGS_SOUND, "volumeMaster", "Master volume", "Everything the game plays.", COLO_ROW_SLIDER},
    {COLO_SETTINGS_SOUND, "volumeMusic", "Music", "The game's music.", COLO_ROW_SLIDER},
    {COLO_SETTINGS_SOUND, "volumeEffects", "Sound effects",
     "Moves, Pokémon cries, menus, footsteps and the sounds around you.", COLO_ROW_SLIDER},
    {COLO_SETTINGS_SOUND, "muteUnfocused", "Mute when unfocused",
     "Mutes the game's sound while another window is in front.", COLO_ROW_SWITCH},
    {COLO_SETTINGS_COOP, "coopRoom", "Online co-op",
     "Open your active save as an online co-op room so a friend can join with a code. Local split-screen: press START on controller 2 in the field.", COLO_ROW_ACTION},
    {COLO_SETTINGS_COOP, "coopPublic", "Public lobby",
     "List your co-op room in the launcher's public lobby so anyone on the same game and version can join.", COLO_ROW_SWITCH},
    {COLO_SETTINGS_COOP, "coopCode", "Co-op code",
     "Press A to copy this code to your clipboard and send it to a friend to join from the launcher.", COLO_ROW_ACTION},
    {COLO_SETTINGS_CHEATS, "cheatWalk", "Walk speed", "You walk and run this much faster.", COLO_ROW_LIST},
    {COLO_SETTINGS_CHEATS, "cheatPurify", "Faster purification", "A Shadow Pokémon's heart gauge opens this many times as fast.", COLO_ROW_LIST},
    {COLO_SETTINGS_CHEATS, "cheatExp", "EXP multiplier", "Battles give this many times the EXP. Points.", COLO_ROW_LIST},
    {COLO_SETTINGS_CHEATS, "cheatMoney", "Money multiplier", "Winning a battle pays this many times as much.", COLO_ROW_LIST},
    {COLO_SETTINGS_CHEATS, "cheatHp", "Infinite HP", "Your Pokémon lose no HP.", COLO_ROW_SWITCH},
    {COLO_SETTINGS_CHEATS, "cheatOhko", "One-hit KO", "Any damaging hit by your Pokémon knocks out its target.", COLO_ROW_SWITCH},
    {COLO_SETTINGS_CHEATS, "cheatPp", "Infinite PP", "Your Pokémon's moves use no PP.", COLO_ROW_SWITCH},
    {COLO_SETTINGS_CHEATS, "cheatSnag", "Always catch", "Every ball you throw catches.", COLO_ROW_SWITCH},
    {COLO_SETTINGS_CHEATS, "cheatSnagAny", "Snag any Pokémon", "Snag trainers' ordinary Pokémon, not only Shadow Pokémon.", COLO_ROW_SWITCH},
    {COLO_SETTINGS_CHEATS, "cheatShiny", "Shiny Shadow Pokémon", "Shadow Pokémon you haven't snagged yet are shiny. That stays in your save.", COLO_ROW_SWITCH},
    {COLO_SETTINGS_CHEATS, "cheatHeal", "Heal party", "Heals your party when you close the menus.", COLO_ROW_ACTION},
    {COLO_SETTINGS_CHEATS, "cheatsOff", "All cheats", "Turns every cheat off.", COLO_ROW_ACTION},
};
enum { DEFS = sizeof defs / sizeof defs[0] };

static ColoSettingRow rows[DEFS];
static int built;

static const PortSetting* find(const char* id)
{
    const PortSetting* (*const tables[])(int*) = {gx_port_settings, gx_port_settings_extra};
    for (unsigned t = 0; t < sizeof tables / sizeof tables[0]; t++) {
        int n = 0;
        const PortSetting* s = tables[t](&n);
        for (int i = 0; i < n; i++)
            if (!strcmp(s[i].id, id)) return &s[i];
    }
    for (int i = 0; i < VOLUMES; i++)
        if (!strcmp(volumes[i].id, id)) return &volumes[i];
    if (!strcmp(mute_unfocused_setting.id, id)) return &mute_unfocused_setting;
    if (!strcmp(frame_rate_setting.id, id)) return &frame_rate_setting;
    if (!strcmp(follow_setting.id, id)) return &follow_setting;
    for (int i = 0; i < 3; i++)
        if (!strcmp(coop_settings[i].id, id)) return &coop_settings[i];
    for (int i = 0; i < CHEAT_SETTINGS; i++)
        if (!strcmp(cheat_settings[i].id, id)) return &cheat_settings[i];
    return NULL;
}

static void build(void)
{
    if (built) return;
    built = 1;
    for (int i = 0; i < DEFS; i++) {
        rows[i].label = defs[i].label;
        rows[i].hint = defs[i].hint;
        rows[i].kind = defs[i].kind;
        rows[i].s = find(defs[i].id);
        if (!rows[i].s) colo_log("settings: the renderer has no option %s\n", defs[i].id);
    }
}

static int shown(int i)
{
    const PortSetting* s = rows[i].s;
#if COLO_AOT   /* a phone's game always has the whole screen, one screen, and stops when another app is in front */
    static const char* const window[] = {"fullscreen", "fullscreenMode", "exclusiveResolution", "display", "muteUnfocused"};
    for (int k = 0; k < (int)(sizeof window / sizeof window[0]); k++) if (!strcmp(defs[i].id, window[k])) return 0;
#endif
    return s && (!s->available || s->available()) && s->count() > 0;
}

const char* colo_settings_page_name(int page)
{
    static const char* const names[COLO_SETTINGS_PAGES] = {"Display", "Graphics", "Sound", "Co-op", "Cheats"};
    return (unsigned)page < COLO_SETTINGS_PAGES ? names[page] : "";
}

int colo_settings_rows(int page)
{
    build();
    int n = 0;
    for (int i = 0; i < DEFS; i++) n += defs[i].page == page && shown(i);
    return n;
}

const ColoSettingRow* colo_settings_row(int page, int index)
{
    build();
    for (int i = 0; i < DEFS; i++)
        if (defs[i].page == page && shown(i) && index-- == 0) return &rows[i];
    return NULL;
}

/* ---- kept for the launcher ---- */

#define KEPT_MAX 32
static struct { const char* id; char value[40]; } kept[KEPT_MAX];
static int nkept;

int colo_settings_kept(void)
{
    const char* path = getenv("COLO_SETTINGS_SAVE");
    return path && *path;
}

static void json_string(FILE* f, const char* s)
{
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') fprintf(f, "\\%c", *s);
        else if ((unsigned char)*s < 0x20) fprintf(f, "\\u%04x", (unsigned char)*s);
        else fputc(*s, f);
    }
    fputc('"', f);
}

static void keep(const char* id, const char* value)
{
    if (!colo_settings_kept()) return;
    int i = 0;
    while (i < nkept && strcmp(kept[i].id, id)) i++;
    if (i == KEPT_MAX) return;
    if (i == nkept) { kept[i].id = id; nkept++; }
    snprintf(kept[i].value, sizeof kept[i].value, "%s", value);
    const char* path = getenv("COLO_SETTINGS_SAVE");
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE* f = fopen(tmp, "wb");
    if (!f) { colo_log("settings: could not write %s\n", tmp); return; }
    fputs("{", f);
    for (int k = 0; k < nkept; k++) {
        fputs(k ? ",\n  " : "\n  ", f);
        json_string(f, kept[k].id);
        fputs(": ", f);
        json_string(f, kept[k].value);
    }
    fputs("\n}\n", f);
    const int ok = fclose(f) == 0;
    remove(path);   /* on Windows rename doesn't replace a file */
    if (!ok || rename(tmp, path)) colo_log("settings: could not write %s\n", path);
}

int colo_settings_set(const ColoSettingRow* row, int value)
{
    if (!row || !row->s) return 0;
    if (row->kind != COLO_ROW_ACTION && (value < 0 || value >= row->s->count())) return 0;
    const PortSetting* s = row->s;
    if (!s->set(value)) {
        colo_log("settings: %s %s refused\n", row->label, s->valueName(value));
        return 0;
    }
    /* the value now in force (the renderer can list a value again in another place, or round it) */
    const char* name = s->valueName(s->get());
    colo_log("settings: %s %s\n", row->label, name);
    if (row->kind != COLO_ROW_ACTION && strncmp(s->id, "coop", 4) && strncmp(s->id, "cheat", 5)) keep(s->id, name);
    return 1;
}
