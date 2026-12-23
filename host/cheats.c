/* Cheats: the F9 menu's rows (ext/port_headers/port_include/port_cheats.h; ext/sms_gx/src/gx_cheat_menu.cpp draws
 * them), for Colosseum and XD alike. Each starts off in every session, and none is saved.
 *
 * The menu changes a row's value on its own thread; the game reads it in the hooks below (colo_cheat). A button
 * (Heal Party) is a request that the game carries out on its own thread at a safe moment (colo_cheats_field_tick,
 * which the field calls while the player is free to walk).
 *
 * Online, every cheat is off and the menu shows its rows dim: both games (and a spectator's) play the whole battle,
 * so a cheat in one would part them (docs/DEVELOPMENT.md, "Online battles").
 *
 * COLO_CHEATS (a test aid) sets values at start: a comma-separated list of NAME=VALUE (the names in rows[] below;
 * VALUE is the index of a choice, so hp=1,exp=3 is Infinite HP and 10x EXP), and heal to press Heal Party.
 * COLO_CHEATS_HEAL_AT=N (a test aid) presses Heal Party at retrace N. COLO_CHEATS_LOG=1 logs what each cheat changes. */
#include "colo.h"
#include "cheats.h"
#include "port_include/port_cheats.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern int colo_online_enabled(void);

static const char* const on_off[] = {"OFF", "ON"};
static const char* const times4[] = {"OFF", "2x", "5x", "10x"};
static const int times4_values[] = {1, 2, 5, 10};
static const char* const walk_names[] = {"OFF", "1.5x", "2x", "3x"};
static const char* const heal_names[] = {"HEAL"};

/* in the order of enum CheatId */
static const struct {
    PortCheatRow row;
    const char* name;  /* COLO_CHEATS's */
} rows[CHEAT_COUNT] = {
    {{"BATTLE", "Infinite HP", on_off, 2}, "hp"},
    {{NULL, "One-Hit KO", on_off, 2}, "ohko"},
    {{NULL, "Infinite PP", on_off, 2}, "pp"},
    {{NULL, "EXP Multiplier", times4, 4}, "exp"},
    {{"SHADOW POKEMON", "Always Snag", on_off, 2}, "snag"},
    {{NULL, "Snag Any Pokemon", on_off, 2}, "snagany"},
    {{NULL, "Shiny Shadow Pokemon", on_off, 2}, "shiny"},
    {{NULL, "Fast Purification", times4, 4}, "purify"},
    {{"ITEMS", "Money Multiplier", times4, 4}, "money"},
    {{"PARTY", "Heal Party", heal_names, 0}, "heal"},
    {{"FIELD", "Walk Speed", walk_names, 4}, "walk"},
};

static volatile int values[CHEAT_COUNT];
static volatile int heal_wanted;
static char note[96];
static volatile int note_serial;

static int online(void)
{
    static int wanted = -1;
    if (wanted < 0) wanted = getenv("COLO_ONLINE") != NULL;
    return wanted || colo_online_enabled();
}

int colo_cheats_logging(void)
{
    static int on = -1;
    if (on < 0) on = getenv("COLO_CHEATS_LOG") != NULL;
    return on;
}

static void set_note(const char* text)
{
    snprintf(note, sizeof note, "%s", text);
    note_serial++;
}

static void apply_pair(const char* name, const char* val, int allow_action, const char* source)
{
    for (int i = 0; i < CHEAT_COUNT; i++) {
        if (strcmp(name, rows[i].name)) continue;
        if (!rows[i].row.count) {
            if (allow_action) {
                heal_wanted = 1;
                colo_log("cheats: %s set from %s\n", rows[i].row.label, source);
            }
        } else if (val) {
            int v = atoi(val);
            if (v < 0) v = 0;
            if (v >= rows[i].row.count) v = rows[i].row.count - 1;
            values[i] = v;
            if (v) colo_log("cheats: %s %s (from %s)\n", rows[i].row.label, rows[i].row.names[v], source);
        }
        return;
    }
}

static void save_cheats(void)
{
    const char* path = getenv("COLO_CHEATS_SAVE");
    if (!path || !*path) return;
    FILE* f = fopen(path, "wb");
    if (!f) return;
    for (int i = 0; i < CHEAT_COUNT; i++) {
        if (rows[i].row.count && values[i]) fprintf(f, "%s=%d\n", rows[i].name, values[i]);
    }
    fclose(f);
}

static void read_env(void)
{
    static int done;
    if (done) return;
    done = 1;
    const char* save_path = getenv("COLO_CHEATS_SAVE");
    if (save_path && *save_path) {
        FILE* f = fopen(save_path, "rb");
        if (f) {
            char line[128];
            while (fgets(line, sizeof line, f)) {
                char* nl = strpbrk(line, "\r\n");
                if (nl) *nl = 0;
                char* eq = strchr(line, '=');
                if (!eq) continue;
                *eq = 0;
                apply_pair(line, eq + 1, 0, "saved cheats");
            }
            fclose(f);
        }
    }
    const char* e = getenv("COLO_CHEATS");
    if (!e) return;
    char buf[256];
    snprintf(buf, sizeof buf, "%s", e);
    for (char* tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
        char* eq = strchr(tok, '=');
        if (eq) *eq = 0;
        apply_pair(tok, eq ? eq + 1 : NULL, 1, "COLO_CHEATS");
    }
}

int colo_cheat(int id)
{
    read_env();
    if ((unsigned)id >= CHEAT_COUNT || online()) return 0;
    return values[id];
}

int colo_cheat_times(int id)
{
    const int v = colo_cheat(id);
    if (id == CHEAT_WALK) return v;  /* the caller scales by walk_scale */
    return rows[id].row.names == times4 ? times4_values[v] : 1;
}

float colo_cheat_walk_scale(void)
{
    static const float scale[] = {1.0f, 1.5f, 2.0f, 3.0f};
    return scale[colo_cheat(CHEAT_WALK)];
}

u32 colo_cheats_millis(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u32)((u64)t.tv_sec * 1000u + (u64)t.tv_nsec / 1000000u);
}

int colo_cheats_warp_allowed(void) { return !online(); }

/* a personality as near rnd as can be that is shiny for trainer id `id`: its low byte (gender, ability) and its nature
 * (rnd % 25) kept, the high half chosen so the four halves XOR under 8 */
u32 colo_cheat_shiny_personality(u32 id, u32 rnd)
{
    const u32 tid = id & 0xFFFF, sid = id >> 16;
    if (((rnd >> 16) ^ (rnd & 0xFFFF) ^ tid ^ sid) < 8) return rnd;
    for (u32 hi = 0; hi < 0x100; hi++) {
        const u32 lo = (hi << 8) | (rnd & 0xFF);
        for (u32 k = 0; k < 8; k++) {
            const u32 p = ((lo ^ tid ^ sid ^ k) << 16) | lo;
            if (p % 25 == rnd % 25) return p;
        }
    }
    return rnd;
}

/* the field's per-frame tick, while the player can walk: carries out the buttons pressed */
void colo_cheats_field_tick(void)
{
    read_env();
    static long heal_at = -2;
    if (heal_at == -2) heal_at = getenv("COLO_CHEATS_HEAL_AT") ? atol(getenv("COLO_CHEATS_HEAL_AT")) : -1;
    if (heal_at >= 0) {
        extern u32 VIGetRetraceCount(void);
        if (VIGetRetraceCount() >= (u32)heal_at) { heal_wanted = 1; heal_at = -1; }
    }
    if (!heal_wanted) return;
    heal_wanted = 0;
    if (online()) return;
    colo_cheats_heal_party();
    set_note("Party healed.");
    if (colo_cheats_logging()) colo_log("cheats: party healed\n");
}

/* --- the menu's side (port_cheats.h) --- */

int port_cheat_rows(void) { return CHEAT_COUNT; }

const PortCheatRow* port_cheat_row(int index) { return (unsigned)index < CHEAT_COUNT ? &rows[index].row : NULL; }

int port_cheat_get(int index)
{
    read_env();
    return (unsigned)index < CHEAT_COUNT ? values[index] : 0;
}

void port_cheat_set(int index, int value)
{
    if ((unsigned)index >= CHEAT_COUNT || !port_cheat_usable(index) || !rows[index].row.count) return;
    if (value < 0 || value >= rows[index].row.count) return;
    values[index] = value;
    save_cheats();
    colo_log("cheats: %s %s\n", rows[index].row.label, rows[index].row.names[value]);
}

void port_cheat_press(int index)
{
    if ((unsigned)index >= CHEAT_COUNT || !port_cheat_usable(index) || rows[index].row.count) return;
    if (index == CHEAT_HEAL) {
        heal_wanted = 1;
        set_note("Heal Party: the party is healed when you can walk.");
        colo_log("cheats: Heal Party pressed\n");
    }
}

int port_cheat_usable(int index)
{
    (void)index;
    return !online();
}

const char* port_cheat_note(void)
{
    if (online()) return "Cheats are off in online battles.";
    return note[0] ? note : NULL;
}

int port_cheat_note_serial(void) { return note_serial * 2 + online(); }
