/* Save anywhere: SAVE in the field menu (Start, X or Y in the field), between ITEMS and EXIT, saves
 * the game where Wes stands, and Continue puts him back there.
 *
 * The game's save holds no position: a floor, the floor before it and one of the floor's entry
 * points (gamedatasave), copied from the "return map" a PC's script sets as Wes uses it. Continue
 * (floorReturnToSavedRoom) loads that floor at that entry point, and so does losing a battle.
 *
 * The menu (0x41) is a chain of items in the game's item table (lbl_802EF0A8, 0x1C bytes each; an
 * item has its place at +2, its label's message at +0x12 and the next item at +0x18): the bracket
 * (97 bottom, 98 and 99 middle pieces, 100 top) and the buttons (101 POKéMON, 3504 P★DA, 3505 ITEMS,
 * 3506 EXIT), 43 units apart. Every item of the table is in use and other data follows it, so the
 * two this adds, a SAVE button and a middle piece that makes the bracket a button longer, live here
 * and are found through menuItemBiosGetPtr (wrapped), as the window code finds every item. EXIT and
 * the bracket's bottom move a button down. The menu's callback (fn_8000D3AC) lights the button under
 * the cursor by item for its four selections; fn_801081F8 (wrapped) is given this menu's items. The
 * label is "Save" (0x1B5D, the PC's), printed in capitals as the others are: labels print from their
 * message inside the message code, so while the field menu's event runs and prints it
 * (GSmsgPrintColor, GSmsgGetRect, wrapped) its letters are capitals, put back straight after.
 *
 * SAVE closes the menu, then the game's own question ("Would you like to save your progress?") and
 * the save a floor's script makes (std235_menuShowSaveMenu, with the card's messages), with the
 * save's floor fields left as they are: a lost battle goes back to the last PC, and a retail game or
 * Dolphin loads this save there. The place itself goes into the save body, in a part no section owns
 * (after the randomizer's stamp, host/randomizer.c), so it goes wherever the save goes (backups, .gci
 * export and import). Continue finds it and starts the floor at that place (as a script's
 * floorChangePos does) instead of the entry point.
 *
 * The stamp is only in memory between loading a card and Continue: every save the game makes
 * itself clears it before writing, and it is cleared after any write and once used, so a lost
 * battle, a later PC save or a new game never meets an old one. It also names the floor fields
 * it was saved with: a save whose fields are different is not the save it was made for.
 *
 * SETTINGS, between SAVE and EXIT, opens the port's Settings screen (host/settingsmenu.c): it is added the same way, a
 * button and a bracket piece more (EXIT and the bracket's bottom move down another button). Its label is a message of
 * the port's own, "SETTINGS", in a message group of its own (as host/starters.c's): an item's label is a 16-bit message
 * number, so the item names SETTINGS_LABEL, a number no message has, and the wrapped GSmsgPrintColor and GSmsgGetRect
 * print the port's message for it while the field menu's event runs. Picking it closes the menu; the field menu's event
 * ends as for EXIT, the Settings screen opens with Wes held and the field's models paused, as a menu holds them, and when
 * it closes the field menu opens again (with the cursor on SETTINGS, as the menu remembers it).
 *
 * COLO_SAVE_ANYWHERE=0 leaves out SAVE (a save made here then loads at its PC), and COLO_SETTINGS_MENU=0 leaves out
 * SETTINGS; with both the menu is as it was. */
#include "colo.h"
#include "autosave.h"
#include "settings.h"
#include "quitmenu.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CURRENT_SAVE 0x8047ADB8u   /* the save in use */
#define FLOOR_WORK 0x80408378u     /* lbl_80408378: floor links (+0 previous floor, +4 next, +8 use an entry point, +0x10 position, +0x1C rotation, +0x51 a pending return) */
#define FIELD_MENU 0x41            /* POKéMON, P★DA, ITEMS, EXIT (0x109 is the other one, which has no saving) */
#define STAMP 0x1DFA0u             /* in the save body: after the randomizer's (0x1DF80, 0x20 bytes), before its end (0x1DFD0) */
#define STAMP_SIZE 0x20u
#define STAMP_MAGIC 0x43505331u    /* CPS1 */
#define CHECK 0x5A7E0A11u
#define ITEM_TABLE 0x802EF0A8u
#define ITEM(i) (ITEM_TABLE + (u32)(i) * 0x1C)
#define BRACKET_BOTTOM 97
#define BRACKET_MIDDLE 99
#define ITEMS_BUTTON 3505
#define EXIT_BUTTON 3506
#define SAVE_BUTTON 4818           /* past the table's 4818 items: here */
#define SAVE_BRACKET 4819
#define SETTINGS_BUTTON 4820
#define SETTINGS_BRACKET 4821
#define QUIT_BUTTON 4822
#define QUIT_BRACKET 4823
#define ADDED_ITEMS 6
#define STEP 0x2B                  /* between buttons */
#define SAVE_LABEL 0x1B5D          /* "Save" */
#define SETTINGS_LABEL 0xFFF7      /* no message: the port's "SETTINGS" (below) */
#define QUIT_LABEL 0xFFF6          /* no message: the port's "QUIT" (below) */
#define MSG_GROUP 0x7CB            /* the port's message group for it (0x7CA: other branches') */
#define MSG_SETTINGS ((u32)MSG_GROUP << 20 | 1u)
#define MSG_NO_SAVE ((u32)MSG_GROUP << 20 | 2u)
#define MSG_QUIT ((u32)MSG_GROUP << 20 | 3u)
#define MESSAGES 0x80478B08u       /* the message system: its groups at +8 */
#define MESSAGE_GROUPS 8

extern gptr colo_low_alloc(u32 size);
extern u32 gamedatasaveGetStatus(gptr data, s32 kind);

typedef struct { u32 floor, prev; f32 x, y, z, rot; u32 fields; } Place;

static int menu_open;        /* the field menu's window is open */
static int in_field_menu;    /* heroMoveRunEvent's field menu (mode 0) is running */
static int pending;          /* SAVE was picked: save when the field menu's event ends */
static int pending_settings; /* SETTINGS was picked: open the Settings screen then */
static int pending_quit;     /* QUIT was picked: open the Quit pop-up then */
static int saving;           /* std235_menuShowSaveMenu is saving here */
static Place here;           /* where that save is */
static gptr added;           /* the items added to the menu: SAVE, SETTINGS, QUIT (button + bracket each) */
static u32 choices[7];       /* the button of each of the menu's selections */
static int nchoices, save_choice = -1, settings_choice = -1, quit_choice = -1;

static int enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_SAVE_ANYWHERE"); on = !(e && !strcmp(e, "0")); }
    return on;
}

static int settings_enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_SETTINGS_MENU"); on = !(e && !strcmp(e, "0")); }
    return on;
}

static int quit_enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_QUIT_MENU"); on = !(e && !strcmp(e, "0")); }
    return on;
}

/* the floor fields a save has (gamedatasave: floor, the floor before, entry point), as one word */
static u32 floor_fields(void)
{
    return gamedatasaveGetStatus(0, 5) * 0x9E3779B1u ^ gamedatasaveGetStatus(0, 7) * 0x85EBCA77u ^ (gamedatasaveGetStatus(0, 8) & 0xFF);
}

static u32 stamp_check(gptr at)
{
    u32 h = CHECK;
    for (u32 i = 4; i < 28; i += 4) h = (h ^ rd32(at + i)) * 0x01000193u;
    return h;
}

static void clear_stamp(gptr save)
{
    if (save) memset(G(save + STAMP), 0, STAMP_SIZE);
}

static void write_stamp(gptr save, const Place* p)
{
    gptr at = save + STAMP;
    clear_stamp(save);
    wr32(at, STAMP_MAGIC);
    wr16(at + 4, (u16)p->floor);
    wr16(at + 6, (u16)p->prev);
    wrf32(at + 8, p->x);
    wrf32(at + 12, p->y);
    wrf32(at + 16, p->z);
    wrf32(at + 20, p->rot);
    wr32(at + 24, p->fields);
    wr32(at + 28, stamp_check(at));
}

static int read_stamp(gptr save, Place* p)
{
    gptr at = save + STAMP;
    if (!save || rd32(at) != STAMP_MAGIC || rd32(at + 28) != stamp_check(at)) return 0;
    p->floor = rd16(at + 4);
    p->prev = rd16(at + 6);
    p->x = rdf32(at + 8);
    p->y = rdf32(at + 12);
    p->z = rdf32(at + 16);
    p->rot = rdf32(at + 20);
    p->fields = rd32(at + 24);
    return p->floor != 0 && isfinite(p->x) && isfinite(p->y) && isfinite(p->z) && isfinite(p->rot);
}

/* A field floor (not a battle, a menu room or a movie): the field menu only opens on one, but
 * the place has to be one Continue can start. */
static int field_floor(void)
{
    extern gptr floorDataBiosGetCurrentPtr(void);
    extern u32 floorDataBiosGetFloorKind(gptr floor);
    extern u32 std092_getCurrentRoomID(void);
    gptr floor = floorDataBiosGetCurrentPtr();
    u32 id = std092_getCurrentRoomID();
    return floor && floorDataBiosGetFloorKind(floor) == 1 && id != 0 && id < 0x10000;
}

/* ---- the menu ---- */

extern gptr __real_menuItemBiosGetPtr(s32 idx);
gptr __wrap_menuItemBiosGetPtr(s32 idx)
{
    { extern gptr colo_follower_menu_item(s32 idx); gptr f = colo_follower_menu_item(idx); if (f) return f; }
    if (added && idx >= SAVE_BUTTON && idx < SAVE_BUTTON + ADDED_ITEMS) return added + (u32)(idx - SAVE_BUTTON) * 0x1C;
    return __real_menuItemBiosGetPtr(idx);
}

static gptr item(u32 i) { return i >= SAVE_BUTTON ? added + (i - SAVE_BUTTON) * 0x1C : ITEM(i); }

/* text (ASCII, {XX} a control) as the game's UTF-16 big-endian with no end, at `out` (0 measures) */
static u32 encode_msg(const char* text, gptr out)
{
    u32 n = 0;
    for (const char* c = text; *c; c++) {
        if (c[0] == '{' && c[1] && c[2] && c[3] == '}') {
            char hex[3] = { c[1], c[2], 0 };
            if (out) { wr8(out + n, 0xFF); wr8(out + n + 1, 0xFF); wr8(out + n + 2, (u8)strtoul(hex, NULL, 16)); }
            n += 3; c += 3;
            continue;
        }
        if (out) wr16(out + n, (u8)*c);
        n += 2;
    }
    return n;
}

/* the port's message group: SETTINGS, mid-event save refusal, and QUIT, joined to the game's once it has some */
static void attach_label(void)
{
    static gptr group;
    extern gptr GSmsgOpen(gptr group);
    const gptr system = rd32(MESSAGES);
    if ((!enabled() && settings_choice < 0 && quit_choice < 0) || !system || !rd32(system + MESSAGE_GROUPS)) return;
    static const char* const texts[3] = {
        "SETTINGS",
        "You can't save in the middle of an event.{00}Try again once you've moved to another area.{02}",   /* ({02}: waits for A or B) */
        "QUIT",
    };
    if (!group) {
        u32 size = 0x10 + 3 * 8;
        for (u32 k = 0; k < 3; k++) size += encode_msg(texts[k], 0) + 2;
        if (!(group = colo_low_alloc(size))) return;
        memset(G(group), 0, size);
        wr16(group, MSG_GROUP);
        wr16(group + 4, 3);
        u32 at = 0x10 + 3 * 8;
        for (u32 k = 0; k < 3; k++) {
            wr32(group + 0x10 + k * 8, k + 1);
            wr32(group + 0x14 + k * 8, at);
            at += encode_msg(texts[k], group + at) + 2;
        }
    }
    for (gptr g = rd32(system + MESSAGE_GROUPS); g; g = rd32(g + 8)) {
        if (g == group || rd16(g) == MSG_GROUP) return;
        if (rd16(g) == 0) wr8(group + 3, rd8(g + 3));   /* the font of the game's own */
    }
    GSmsgOpen(group);
}

/* SAVE, SETTINGS and QUIT between ITEMS and EXIT, and the bracket a button longer for each; once, before the menu first
 * opens: each new button is a copy of ITEMS where EXIT was, and each bracket piece a copy of a middle one where the
 * bottom was, and EXIT and the bottom move down a button */
static void add_items(void)
{
    if (added || !(enabled() || settings_enabled() || quit_enabled()) || !(added = colo_low_alloc(ADDED_ITEMS * 0x1C))) return;
    memset(G(added), 0, ADDED_ITEMS * 0x1C);
    u32 prev_button = ITEMS_BUTTON, prev_bracket = BRACKET_MIDDLE;
    nchoices = 0;
    choices[nchoices++] = 101;
    choices[nchoices++] = 3504;
    choices[nchoices++] = ITEMS_BUTTON;
    for (int k = 0; k < 3; k++) {
        if (k == 0 ? !enabled() : k == 1 ? !settings_enabled() : !quit_enabled()) continue;
        const u32 button = k == 0 ? SAVE_BUTTON : k == 1 ? SETTINGS_BUTTON : QUIT_BUTTON;
        const u32 bracket = k == 0 ? SAVE_BRACKET : k == 1 ? SETTINGS_BRACKET : QUIT_BRACKET;
        const u16 label = k == 0 ? SAVE_LABEL : k == 1 ? SETTINGS_LABEL : QUIT_LABEL;
        memcpy(G(item(bracket)), G(ITEM(BRACKET_MIDDLE)), 0x1C);    /* a middle piece where the bottom was */
        wr16(item(bracket) + 4, rd16(ITEM(BRACKET_BOTTOM) + 4));
        wr16(item(bracket) + 0x18, rd16(item(prev_bracket) + 0x18));
        wr16(item(prev_bracket) + 0x18, (u16)bracket);
        wr16(ITEM(BRACKET_BOTTOM) + 4, (u16)(rd16(ITEM(BRACKET_BOTTOM) + 4) + STEP));
        memcpy(G(item(button)), G(ITEM(ITEMS_BUTTON)), 0x1C);       /* a button as ITEMS is, where EXIT was */
        wr16(item(button) + 0x12, label);
        wr16(item(button) + 4, rd16(ITEM(EXIT_BUTTON) + 4));
        wr16(item(button) + 0x18, EXIT_BUTTON);
        wr16(item(prev_button) + 0x18, (u16)button);
        wr16(ITEM(EXIT_BUTTON) + 4, (u16)(rd16(ITEM(EXIT_BUTTON) + 4) + STEP));
        if (k == 0) save_choice = nchoices; else if (k == 1) settings_choice = nchoices; else quit_choice = nchoices;
        choices[nchoices++] = button;
        prev_button = button;
        prev_bracket = bracket;
    }
    choices[nchoices++] = EXIT_BUTTON;
}

/* the button of each of the menu's selections */
static u32 field_item(s32 sel)
{
    return sel >= 0 && sel < nchoices ? choices[sel] : 0;
}

/* The menu's callback (fn_8000D3AC, wrapped; its state: +1 mode, +2 initialized, +4 the menu,
 * +0x95 the selection, +0x97 the last) lights the selection's button (0x10) and dims the last's
 * (0x15) by item, for selections 0-3 only. Here it handles every selection of menu 0x41 (including
 * SAVE, SETTINGS, QUIT and EXIT, and reopening with the cursor past 3). */
extern s32 __real_fn_8000D3AC(gptr state);
s32 __wrap_fn_8000D3AC(gptr state)
{
    if (!added || !state || rd32(state + 4) != FIELD_MENU) return __real_fn_8000D3AC(state);
    extern void winSeqSetMenu(s32 menuId, s32 seq);
    extern void fn_801081F8(gptr state, u32 item, u32 seq);
    const s32 mode = (s8)rd8(state + 1);
    const s32 sel = (s8)rd8(state + 0x95), prev = (s8)rd8(state + 0x97);
    if (mode == 0) {
        if (!rd8(state + 2)) {
            winSeqSetMenu(FIELD_MENU, 1);
            if (field_item(sel)) fn_801081F8(state, field_item(sel), 0x10);
            wr8(state + 2, 1);
        }
        return 0;
    }
    if (mode == 2) {
        if (prev != sel) {
            if (field_item(sel)) fn_801081F8(state, field_item(sel), 0x10);
            if (field_item(prev)) fn_801081F8(state, field_item(prev), 0x15);
        }
        return 0;
    }
    return __real_fn_8000D3AC(state);
}

/* The field menu's window (host/test.c wraps windowOpen and windowGetValue, which the menu reads as
 * it closes), while the field menu's event runs (heroMoveRunEvent). */
void colo_save_anywhere_window(u32 id, int opened, s32 value)
{
    if (opened) colo_autosave_changed(0);
    if (id != FIELD_MENU) return;
    if (opened) {
        menu_open = in_field_menu;
        if (menu_open) colo_settings_pause_menu(1);
    } else if (menu_open) {
        menu_open = 0;
        colo_settings_pause_menu(0);
        if (added && value == save_choice) pending = 1;
        if (added && value == settings_choice) pending_settings = 1;
        if (added && value == quit_choice) pending_quit = 1;
    }
}

/* The save, run here as a floor's script runs one: the question in the field's message window
 * ("Would you like to save your progress?", the game's own), then std235_menuShowSaveMenu (the
 * script native that saves, with the card's own messages), with the event held as a script's. */
#define MSG_SAVE_PROGRESS 0x444C

/* ---- a moment a save can come back to ----
 *
 * A floor sets itself up from the story's flags as it loads. Between two parts of a story scene
 * (after Folly and Trudly's battle in Phenac City, before Rui is let out of the sack), SAVE would
 * record flags that load Phenac into a softlock (the villager stops Wes and waits forever). So SAVE
 * is refused while story flags have changed since the floor was requested (floorRequestChange), and
 * saves already stuck at that Phenac moment are mended on Continue.
 *
 * The story's flags are the ones the game's own jump to a point in the story (fn_8018FE30) sets on as
 * the story passes them: in its chain of flags (lbl_80478F98: count, first; lbl_80478F9C: 8 bytes a
 * flag, +1 an index into the jump's values at lbl_80478ED4, +6 the next) with a value that isn't 0.
 * Flags whose value is 0 are only cleared by a jump: the head of the chain holds those, the names Wes
 * has heard (lbl_80478F84's hear flags, which a trainer's first battle sets as it starts) and 210-985.
 * They don't set a floor up, and counting them refused SAVE after any battle with a new trainer
 * until Wes left the area.
 *
 * A trainer's own flag, the one that says Wes has beaten them, is a story flag too in that chain (the
 * Pyrite Building's trainers, 2557-2564, among them): its script checks it, starts the battle when the
 * trainer sees Wes, and sets it once he wins. Beating a trainer is no part of a scene, and the floor
 * sets a beaten trainer up as beaten, so the first story flag a script sets after a battle it started,
 * one it had checked and found unset before that battle, doesn't count until the next floor. One flag a
 * battle: a scene that goes on after its battle (Folly and Trudly's) sets others, and SAVE waits.
 *
 * A scene that is over is no part of a scene either: once a script gives Wes back to the player (heroMoveTermEvent,
 * the end of each event that held him), the story's flags as they are then count as the floor's, as if he had come in
 * with them. Before, SAVE stayed refused after every scene until Wes left the area: after Rui was out of the sack, all
 * through Phenac City, and wherever a scene had played. The one moment known to load into a softlock, Phenac City
 * between Folly and Trudly's battle and Rui out of the sack (Wes is free to walk then), stays refused by what Continue
 * mends (stuck, below), whatever the scene's end said.
 *
 * A floor's own scene on the way in (the first of the game, at the Outskirt Stand) plays before the floor has Wes walk at
 * all, so nothing is given back at its end, and it sets its flag last: the first time the player has Wes on a floor, that
 * scene is over as well.
 *
 * Two of the game's levels of flags are for a while only: level 1 a floor's, level 2 an area's. Entering a floor of
 * another area clears them (floor.c floorEnterReset), after the floor was asked for, and Continue always enters from
 * another area: one of those that is 0 now and wasn't then is not the story moving on, and is 0 after a Continue too.
 * Without this, SAVE was refused on the first floor of an area whenever the one before had set one. */
#define FLAGS_MAX 4096
#define JUMP_VALUES 0x80478ED4u     /* lbl_80478ED4: the value a story jump gives a flag, by its +1 index */
static u32 floor_story[FLAGS_MAX];   /* the story's flags as the floor was asked for */
static u32 story_count;              /* how many of them (0: not taken yet) */
#define TRAINERS_MAX 32
static s32 trainer_flags[TRAINERS_MAX];   /* the flags of trainers whose battle started on this floor */
static u32 trainer_count;
#define THREADS_MAX 64
#define CHECKED_MAX 8
/* a script thread's last story flags checked unset, and whether a battle it started still waits for its trainer's flag */
static struct { gptr thread; s32 flags[CHECKED_MAX]; u32 n; int battled; } scripts[THREADS_MAX];
static u32 scripts_next;

static int story_flag(s32 f)
{
    const gptr config = rd32(0x80478F98u), defs = rd32(0x80478F9Cu), values = rd32(JUMP_VALUES);
    if (!config || !defs || f < 0 || (u32)f >= rd32(config)) return 0;
    const u32 index = rd8(defs + (u32)f * 8 + 1);
    return index && (!values || rd32(values + index * 4));
}

/* a floor's or an area's flag, which the game clears by itself */
static int passing(s32 f) { const u32 level = rd8(rd32(0x80478F9Cu) + (u32)f * 8) >> 6; return level == 1 || level == 2; }

static int trainer_flag(s32 f)
{
    for (u32 i = 0; i < trainer_count; i++) if (trainer_flags[i] == f) return 1;
    return 0;
}

static u32 story_flags(u32* out, s32* ids)
{
    extern u32 std082_flagGetValue(s32 flag);
    const gptr config = rd32(0x80478F98u), defs = rd32(0x80478F9Cu), values = rd32(JUMP_VALUES);
    if (!config || !defs) return 0;
    const u32 count = rd32(config);
    u32 n = 0, steps = 0;
    for (s32 f = (s16)rd16(config + 4); f >= 0 && (u32)f < count && steps < count && n < FLAGS_MAX; f = (s16)rd16(defs + (u32)f * 8 + 6), steps++) {
        const u32 index = rd8(defs + (u32)f * 8 + 1);
        if (index && (!values || rd32(values + index * 4))) { if (ids) ids[n] = f; out[n++] = std082_flagGetValue(f); }
    }
    return n;
}

static int stuck_now(void);
static int own_event;   /* the field menu, and what it opens, hold Wes: closing them is not a scene's end (or opening the menu in
                         * the middle of one and picking SAVE would always do) */

/* the scene is over, and its flags are the floor's from now on */
static u32 asked_floor, arrived = 1;   /* the floor last asked for; the player has had Wes on it */
static void scene_over(void)
{
    static u32 now[FLAGS_MAX];
    if (!enabled() || !story_count) return;
    const u32 n = story_flags(now, NULL);
    if (n != story_count || !memcmp(now, floor_story, n * sizeof *now)) return;
    memcpy(floor_story, now, n * sizeof *now);
    colo_log("save anywhere: the scene is over: its story flags are this floor's now%s\n", stuck_now() ? " (still a moment Continue can't come back to)" : "");
}

/* a script gave Wes back to the player */
extern void __real_heroMoveTermEvent(void);
void __wrap_heroMoveTermEvent(void)
{
    __real_heroMoveTermEvent();
    if (!own_event) scene_over();
}

/* each frame the player has Wes on a field (host/cheathooks.c) */
void colo_save_anywhere_free(void)
{
    extern u32 std092_getCurrentRoomID(void);
    if (arrived || std092_getCurrentRoomID() != asked_floor) return;
    arrived = 1;
    scene_over();
}

/* a floor is asked for (host/test.c wraps floorRequestChange; online co-op's following, host/netcoop.c) */
void colo_save_anywhere_floor(u32 floor)
{
    asked_floor = floor;
    arrived = 0;
    colo_autosave_changed(1);
    own_event = 0;   /* (its threads are gone, whatever they were in) */
    if (enabled()) story_count = story_flags(floor_story, NULL);
    trainer_count = 0;
    memset(scripts, 0, sizeof scripts);
}

/* the running script thread's entry (a new one when `make`), or -1 */
static int script_entry(int make)
{
    extern gptr GSthreadGetCurrentThread(void);
    const gptr thread = GSthreadGetCurrentThread();
    if (!thread) return -1;
    for (int i = 0; i < THREADS_MAX; i++) if (scripts[i].thread == thread) return i;
    if (!make) return -1;
    const int i = (int)scripts_next;
    scripts_next = (scripts_next + 1) % THREADS_MAX;
    memset(&scripts[i], 0, sizeof scripts[i]);
    scripts[i].thread = thread;
    return i;
}

/* a script checked a flag (std081_flagCheckTrue, wrapped in host/gbatrade.c) */
void colo_save_anywhere_flag_checked(s32 flag, u32 set)
{
    if (set || !enabled() || !story_flag(flag)) return;
    const int i = script_entry(1);
    if (i < 0) return;
    for (u32 k = 0; k < scripts[i].n; k++) if (scripts[i].flags[k] == flag) return;
    if (scripts[i].n == CHECKED_MAX) { memmove(scripts[i].flags, scripts[i].flags + 1, (CHECKED_MAX - 1) * sizeof(s32)); scripts[i].n--; }
    scripts[i].flags[scripts[i].n++] = flag;
}

/* a battle starts (fightStartEncount, wrapped in host/coop.c) */
void colo_save_anywhere_battle(void)
{
    colo_autosave_changed(1);
    const int i = enabled() ? script_entry(0) : -1;
    if (i >= 0) scripts[i].battled = 1;
}

/* a script sets a flag (std078_flagSetFalse, which sets it to 1, and _flagSet, wrapped below) */
static void flag_set(s32 flag, u32 value)
{
    if (!value || !enabled() || !story_flag(flag)) return;
    const int i = script_entry(0);
    if (i < 0 || !scripts[i].battled) return;
    for (u32 k = 0; k < scripts[i].n; k++) {
        if (scripts[i].flags[k] != flag) continue;
        scripts[i].battled = 0;
        if (!trainer_flag(flag) && trainer_count < TRAINERS_MAX) trainer_flags[trainer_count++] = flag;
        colo_log("save anywhere: flag %d is the trainer's just beaten\n", flag);
        return;
    }
}
extern void __real_std078_flagSetFalse(s32 flag);
void __wrap_std078_flagSetFalse(s32 flag) { __real_std078_flagSetFalse(flag); flag_set(flag, 1); }
extern void __real__flagSet(s32 flag, u32 value);
void __wrap__flagSet(s32 flag, u32 value) { __real__flagSet(flag, value); flag_set(flag, value); }

static int story_moved(int log)
{
    static u32 now[FLAGS_MAX];
    static s32 ids[FLAGS_MAX];
    const u32 n = story_flags(now, ids);
    if (!story_count || n != story_count) return 1;
    char changed[256]; int at = 0, moved = 0;
    for (u32 i = 0; i < n; i++)
        if (now[i] != floor_story[i] && !trainer_flag(ids[i]) && (now[i] || !passing(ids[i]))) {
            moved = 1;
            if (log && at < 200) at += snprintf(changed + at, sizeof changed - (size_t)at, " %d", ids[i]);
        }
    if (moved && log) colo_log("save anywhere: story flags changed on this floor:%s\n", changed);
    return moved;
}

/* Test aid: COLO_SAVE_ANYWHERE_TRACE=1 logs each change of a story flag as the game reads its pad (host/test.c), with
 * the floor and whether SAVE would count it, so what refuses SAVE on a floor shows where it happened */
void colo_save_anywhere_trace(void)
{
    static int on = -1;
    static u32 last[FLAGS_MAX], last_n;
    static s32 last_ids[FLAGS_MAX];
    if (on < 0) on = getenv("COLO_SAVE_ANYWHERE_TRACE") != NULL;
    if (!on) return;
    extern u32 std092_getCurrentRoomID(void);
    extern u32 colo_test_reads;
    static u32 now[FLAGS_MAX];
    static s32 ids[FLAGS_MAX];
    const u32 n = story_flags(now, ids);
    if (n == last_n)
        for (u32 i = 0; i < n; i++)
            if (now[i] != last[i] && ids[i] == last_ids[i])
                colo_log("save anywhere trace: story flag %d %u -> %u on floor 0x%x @%u%s\n", ids[i], last[i], now[i],
                         std092_getCurrentRoomID(), colo_test_reads, trainer_flag(ids[i]) ? " (a beaten trainer's)" : "");
    memcpy(last, now, n * sizeof *now); memcpy(last_ids, ids, n * sizeof *ids); last_n = n;
}

/* ---- a floor set up from the way Wes came in ----
 *
 * Continue loads the place's floor with the floor Wes had come from as the floor before (floorGetPrevFloorID), so a
 * floor that sets itself up from the way Wes came in is as it was. THE UNDER's (0x2F, M4_out) UFO is one more thing:
 * the flying platform (the floor's person 0xF) that carries Wes between its docks, the main one (0) and those of the
 * F-DISK (1: the UNDER COLOSSEUM's), the R-DISK (2: VENUS's studio's) and the L-DISK (3). Where it waits is the floor
 * script's global 6, which the floor's setup (its function 35) takes from the floor before: from the studio (0x37) its
 * dock, from the UNDER COLOSSEUM (0x79) or 0x7F the F-DISK's, after a ride in from Pyrite (0xF, 0x18) or from below
 * (0x3E) the main one once the ride is over, from 0x39 one of two by story flags, and from any other the main one. A
 * ride moves it, and the save holds no such thing: a save made on a dock the UFO had carried Wes to came back with the
 * UFO at another, and on the studio's dock, which nothing else reaches, Wes had no way back (the ride back starts only
 * while the UFO is there; issue 597).
 * So a save made on that floor names, as the floor before, one the setup puts the UFO back at its dock from: the floor
 * Wes came from when it does, otherwise the studio for its dock, the UNDER COLOSSEUM for the F-DISK's and the floor
 * itself (a floor no case names) for the main one. No floor before sets the UFO up at the L-DISK's dock, so SAVE is
 * refused there, as in the middle of an event. A disc whose script isn't the retail one (its counts below) is left as
 * it is. */
#define VM_SCRIPTS (0x80401BF8u + 8)   /* lbl_80401BF8 (the GS VM): its loaded scripts (id u16 +0, functions u16 +4,
                                          * globals' offset +0x10, next +0x14) */
#define UNDER 0x2Fu

/* a global of the floor's script (0x100), when it is the one with this many functions and its globals here */
static int floor_global(u32 functions, u32 globals, u32 index, s32* out)
{
    u32 n = 0;
    for (gptr s = rd32(VM_SCRIPTS); s && n < 64; s = rd32(s + 0x14), n++)
        if (rd16(s) == 0x100 && rd16(s + 4) == functions && rd32(s + 0x10) == globals) {
            *out = (s32)rd32(s + globals + index * 4);
            return 1;
        }
    return 0;
}

/* the floor before for a save made here now (`prev`: the floor Wes came from); 0 when no floor before sets this floor
 * up as it is */
static u32 floor_before(u32 prev)
{
    extern u32 std092_getCurrentRoomID(void);
    s32 dock;
    if (std092_getCurrentRoomID() != UNDER || !floor_global(43, 0xC4, 6, &dock)) return prev;
    s32 from;   /* where the setup puts the UFO, coming from `prev` (-1: no one dock to count on) */
    switch (prev) {
    case 0x37: from = 2; break;
    case 0x79: case 0x7F: from = 1; break;
    case 0x0F: case 0x18: case 0x39: case 0x3E: from = -1; break;
    default: from = 0; break;
    }
    if (from == dock) return prev;
    const u32 stand_in = dock == 0 ? UNDER : dock == 1 ? 0x79 : dock == 2 ? 0x37 : 0;
    colo_log("save anywhere: THE UNDER's UFO is at dock %d (coming from 0x%x it would be at %d): %s\n", dock, prev, from,
             stand_in ? "saved as if from a floor that sets it there" : "no floor before sets it there");
    return stand_in;
}

static void save_here(void)
{
    extern void heroMoveGetHeroPos(gptr out);
    extern void heroMoveGetHeroRot(gptr out);
    extern u32 std092_getCurrentRoomID(void);
    extern u32 floorGetPrevFloorID(void);
    extern void heroMoveInitEvent(void);
    extern void heroMoveTermEvent(void);
    extern s32 winMsgOpenField(u32 message, u32 wait, u32 pause);
    extern void winMsgCloseField(u32 wait);
    extern s32 std011_dialogDisplayYesNoMenu(void);
    extern u32 std235_menuShowSaveMenu(void);
    static gptr vec;
    if (!vec) vec = colo_low_alloc(16);
    if (!vec || !field_floor()) return;
    const u32 prev = floor_before(floorGetPrevFloorID());
    if (story_moved(1) || stuck_now() || !prev) {
        if (!prev) colo_log("save anywhere: not now (floor 0x%x can't be set up as it is)\n", std092_getCurrentRoomID());
        else if (stuck_now()) colo_log("save anywhere: not now (a moment on floor 0x%x Continue can't come back to)\n", std092_getCurrentRoomID());
        else colo_log("save anywhere: not now (the story moved on since floor 0x%x loaded)\n", std092_getCurrentRoomID());
        own_event++;
        heroMoveInitEvent();
        attach_label();
        winMsgOpenField(MSG_NO_SAVE, 1, 0);
        winMsgCloseField(1);
        heroMoveTermEvent();
        if (own_event > 0) own_event--;
        return;
    }
    heroMoveGetHeroPos(vec);
    here.x = rdf32(vec); here.y = rdf32(vec + 4); here.z = rdf32(vec + 8);
    heroMoveGetHeroRot(vec);
    here.rot = rdf32(vec + 4);
    here.floor = std092_getCurrentRoomID();
    here.prev = prev;
    colo_log("save anywhere: floor 0x%x (from 0x%x) at %.1f %.1f %.1f, facing %.2f\n", here.floor, here.prev, here.x, here.y, here.z, here.rot);
    own_event++;
    heroMoveInitEvent();
    winMsgOpenField(MSG_SAVE_PROGRESS, 1, 0);
    const s8 answer = (s8)std011_dialogDisplayYesNoMenu();
    winMsgCloseField(1);
    if (answer == 0) {
        saving = 1;
        const u32 r = std235_menuShowSaveMenu() & 0xFF;
        saving = 0;
        colo_log("save anywhere: %s\n", r ? "saved" : "not saved");
    }
    heroMoveTermEvent();
    if (own_event > 0) own_event--;
}

/* host/shadowtrade.c: the game may be saved here now (what SAVE checks), and a save made now as SAVE makes one, without
 * its question: Continue puts Wes here. 1 when it saved. */
int colo_save_anywhere_can_save(void)
{
    extern u32 floorGetPrevFloorID(void);
    return field_floor() && (!enabled() || (!story_moved(0) && !stuck_now() && floor_before(floorGetPrevFloorID())));
}

/* host/autosave.c: the save in use holds the place Wes stands at now, as SAVE's does. 0: nowhere to come back to */
int colo_save_anywhere_stamp(void)
{
    extern void heroMoveGetHeroPos(gptr out);
    extern void heroMoveGetHeroRot(gptr out);
    extern u32 std092_getCurrentRoomID(void);
    extern u32 floorGetPrevFloorID(void);
    static gptr vec;
    if (!vec) vec = colo_low_alloc(16);
    const u32 prev = floor_before(floorGetPrevFloorID());
    const gptr save = rd32(CURRENT_SAVE);
    if (!vec || !save || !field_floor() || !prev) return 0;
    Place p;
    heroMoveGetHeroPos(vec);
    p.x = rdf32(vec); p.y = rdf32(vec + 4); p.z = rdf32(vec + 8);
    heroMoveGetHeroRot(vec);
    p.rot = rdf32(vec + 4);
    p.floor = std092_getCurrentRoomID();
    p.prev = prev;
    p.fields = floor_fields();
    write_stamp(save, &p);
    return 1;
}

int colo_save_anywhere_save_now(void)
{
    extern void heroMoveGetHeroPos(gptr out);
    extern void heroMoveGetHeroRot(gptr out);
    extern u32 std092_getCurrentRoomID(void);
    extern u32 floorGetPrevFloorID(void);
    extern void heroMoveInitEvent(void);
    extern void heroMoveTermEvent(void);
    extern u32 std235_menuShowSaveMenu(void);
    static gptr vec;
    if (!vec) vec = colo_low_alloc(16);
    const u32 prev = floor_before(floorGetPrevFloorID());
    if (!vec || !field_floor() || !prev) return 0;
    heroMoveGetHeroPos(vec);
    here.x = rdf32(vec); here.y = rdf32(vec + 4); here.z = rdf32(vec + 8);
    heroMoveGetHeroRot(vec);
    here.rot = rdf32(vec + 4);
    here.floor = std092_getCurrentRoomID();
    here.prev = prev;
    own_event++;
    heroMoveInitEvent();
    saving = 1;
    const u32 r = std235_menuShowSaveMenu() & 0xFF;
    saving = 0;
    heroMoveTermEvent();
    if (own_event > 0) own_event--;
    colo_log("save anywhere: %s for a trade, floor 0x%x at %.1f %.1f %.1f\n", r ? "saved" : "not saved", here.floor, here.x, here.y, here.z);
    return r != 0;
}

/* The Settings screen, with Wes held and the field's models paused as a menu holds them, until it closes */
static void settings_here(void)
{
    extern void heroMoveInitEvent(void);
    extern void heroMoveTermEvent(void);
    extern void GSmodelAllPauseAnimation(void);
    extern void GSmodelAllUnpauseAnimation(void);
    extern void _threadSwitch(void);
    heroMoveInitEvent();
    GSmodelAllPauseAnimation();
    colo_settings_open();
    while (colo_settings_is_open() && !colo_quit) _threadSwitch();
    GSmodelAllUnpauseAnimation();
    heroMoveTermEvent();
}

/* The Quit pop-up, with Wes held and the field's models paused until the player picks an action or cancels */
static int quit_here(void)
{
    extern void heroMoveInitEvent(void);
    extern void heroMoveTermEvent(void);
    extern void GSmodelAllPauseAnimation(void);
    extern void GSmodelAllUnpauseAnimation(void);
    extern void _threadSwitch(void);
    heroMoveInitEvent();
    GSmodelAllPauseAnimation();
    colo_quitmenu_open();
    while (colo_quitmenu_is_open() && !colo_quit) _threadSwitch();
    GSmodelAllUnpauseAnimation();
    heroMoveTermEvent();
    return colo_quitmenu_result();
}

static void reload_save_here(void)
{
    extern void colo_netcoop_stop_host(void);
    extern void heroMoveInitEvent(void);
    extern void heroMoveTermEvent(void);
    extern s32 fn_801D0748(s32 kind, s32 work, s32 chan);
    extern void fn_800056E4(u8 val);
    extern void heroMoveSyncWithHero(void);
    extern void floorReturnToSavedRoom(void);
    colo_netcoop_stop_host();
    heroMoveInitEvent();
    fn_800056E4(0);
    const s32 status = fn_801D0748(2, 2, 0);
    if (status == 3 && gamedatasaveGetStatus(0, 4) != 0) {
        colo_log("quit menu: reloaded save from card, returning to saved room\n");
        wr8(FLOOR_WORK + 0x51, 0);
        heroMoveSyncWithHero();
        floorReturnToSavedRoom();
    } else {
        colo_log("quit menu: reload save failed (status %d)\n", status);
    }
    fn_800056E4(1);
    heroMoveTermEvent();
}

extern u32 __real_heroMoveRunEvent(u32 mode);
static u32 run_event(u32 mode);
u32 __wrap_heroMoveRunEvent(u32 mode)
{
    const int menu = (mode & 0xFF) == 0;
    own_event += menu;
    const u32 r = run_event(mode);
    if (menu && own_event > 0) own_event--;
    return r;
}
static u32 run_event(u32 mode)
{
    /* An online game has no field menu: it has no save loaded, and its host waits in the stadium, a battle floor, which
     * has no field camera for POKeMON's or the P*DA's screen to come back to (GScameraSaveState read address 4) */
    { extern int colo_online_enabled(void); if ((mode & 0xFF) == 0 && colo_online_enabled()) return 0; }
    if ((mode & 0xFF) == 0) colo_autosave_soon();
    add_items();
    attach_label();
    u32 r;
    for (;;) {
        in_field_menu = (mode & 0xFF) == 0;
        r = __real_heroMoveRunEvent(mode);
        in_field_menu = 0;
        menu_open = 0;
        colo_settings_pause_menu(0);
        if (pending) { pending = 0; save_here(); }
        if (pending_quit) {
            pending_quit = 0;
            const int act = quit_here();
            if (act == COLO_QUIT_CLOSE_GAME) {
                colo_quitmenu_close_game();
            } else if (act == COLO_QUIT_MAIN_MENU) {
                extern void colo_netcoop_stop_host(void);
                extern void fn_800205B8(u32 val);
                extern void floorRequestChange(u32 floor);
                colo_log("quit menu: returning to main menu\n");
                colo_netcoop_stop_host();
                fn_800205B8(1);
                floorRequestChange(0x384);
                break;
            } else if (act == COLO_QUIT_RELOAD_SAVE) {
                reload_save_here();
                break;
            }
            continue;   /* Cancel: back to the field menu */
        }
        if (!pending_settings) break;
        pending_settings = 0;
        settings_here();   /* and the field menu again */
    }
    { extern void colo_evolutions_event(void); colo_evolutions_event(); }   /* host/evolutions.c's test aid */
    return r;
}

/* The return map std235_menuShowSaveMenu copies into the save: here, the save's own floor fields, unchanged. */
extern void __real_fn_8011418C(gptr floor, gptr prev, gptr entry);
void __wrap_fn_8011418C(gptr floor, gptr prev, gptr entry)
{
    if (!saving) { __real_fn_8011418C(floor, prev, entry); return; }
    if (floor) wr32(floor, gamedatasaveGetStatus(0, 5));
    if (prev) wr32(prev, gamedatasaveGetStatus(0, 7));
    if (entry) wr8(entry, (u8)gamedatasaveGetStatus(0, 8));
}

/* The memory card task (fn_801D0748; host/test.c wraps it): a save (task 4) carries the stamp
 * when it is one made here, and none otherwise; after a write the save in use has none. */
void colo_save_anywhere_card(u32 task, int after)
{
    if (task != 4) return;
    gptr save = rd32(CURRENT_SAVE);
    if (!save) return;
    if (!after && saving) {
        here.fields = floor_fields();
        write_stamp(save, &here);
    } else {
        clear_stamp(save);
    }
}

/* a new save (savedataCreate; host/randomizer.c wraps it): a save loaded before leaves no place in it */
void colo_save_anywhere_created(gptr save)
{
    clear_stamp(save);
}

/* Saves made before SAVE knew those moments, at one a Continue can't come back from: the story's flags the
 * moment had set on its floor are put back as they were when Wes came in, and the save starts at its last PC,
 * so the scene plays again from the start. */
static const struct { u16 floor; s16 during, after; s16 undo[6]; const char* what; } stuck[] = {
    /* Phenac City, after Folly and Trudly's battle, before Rui is out of the sack */
    { 0x3, 995, 996, { 2911, 992, 993, 994, 995, -1 }, "Phenac City, after the battle with Folly and Trudly" },
};

/* Wes is at one of those moments now */
static int stuck_now(void)
{
    extern u32 std082_flagGetValue(s32 flag);
    extern u32 std092_getCurrentRoomID(void);
    for (u32 i = 0; i < sizeof stuck / sizeof stuck[0]; i++)
        if (std092_getCurrentRoomID() == stuck[i].floor && std082_flagGetValue(stuck[i].during) && !std082_flagGetValue(stuck[i].after)) return 1;
    return 0;
}

static int unstick(const Place* p)
{
    extern u32 std082_flagGetValue(s32 flag);
    extern void _flagSet(s32 flag, u32 value);
    for (u32 i = 0; i < sizeof stuck / sizeof stuck[0]; i++) {
        if (p->floor != stuck[i].floor || !std082_flagGetValue(stuck[i].during) || std082_flagGetValue(stuck[i].after)) continue;
        for (u32 k = 0; k < 6 && stuck[i].undo[k] >= 0; k++) _flagSet(stuck[i].undo[k], 0);
        colo_log("save anywhere: this save was made where Continue can't come back (%s): that part of the story starts again, from the last PC\n", stuck[i].what);
        return 1;
    }
    return 0;
}

/* Continue (and a lost battle, and fainting from poison in the field): the place, when the save
 * in use was made here; otherwise the save's floor, at its entry point. */
extern void __real_floorReturnToSavedRoom(void);
void __wrap_floorReturnToSavedRoom(void)
{
    extern u32 std092_getCurrentRoomID(void);
    extern void floorRequestChange(u32 floor);
    gptr save = rd32(CURRENT_SAVE);
    Place p;
    const int stamped = read_stamp(save, &p);
    clear_stamp(save);
    if (stamped && !rd8(FLOOR_WORK + 0x51) && unstick(&p)) { __real_floorReturnToSavedRoom(); return; }
    if (!stamped || !enabled() || rd8(FLOOR_WORK + 0x51) || p.fields != floor_fields()) {
        if (stamped) colo_log("save anywhere: not this save's place (floor 0x%x)\n", p.floor);
        __real_floorReturnToSavedRoom();
        return;
    }
    colo_log("save anywhere: continue at floor 0x%x (from 0x%x) at %.1f %.1f %.1f\n", p.floor, p.prev, p.x, p.y, p.z);
    wrf32(FLOOR_WORK + 0x10, p.x);
    wrf32(FLOOR_WORK + 0x14, p.y);
    wrf32(FLOOR_WORK + 0x18, p.z);
    wrf32(FLOOR_WORK + 0x1C, 0.0f);
    wrf32(FLOOR_WORK + 0x20, p.rot);
    wrf32(FLOOR_WORK + 0x24, 0.0f);
    wr32(FLOOR_WORK + 0x0, std092_getCurrentRoomID());
    wr32(FLOOR_WORK + 0x4, p.floor);
    wr8(FLOOR_WORK + 0x8, 0);   /* the position above, not an entry point */
    floorRequestChange(p.floor);
    wr32(FLOOR_WORK + 0x0, p.prev);
}

/* ---- the label in capitals ---- */

extern gptr GSmsgGetGSchar(u32 key);
static int caps_on(gptr t, u16 saved[8])
{
    int n = 0;
    for (int i = 0; i < 8; i++) {
        u16 c = rd16(t + 2 * i);
        saved[i] = c;
        if (!c) break;
        if (c >= 'a' && c <= 'z') wr16(t + 2 * i, (u16)(c - 32));
        n = i + 1;
    }
    return n;
}
static void caps_off(gptr t, const u16 saved[8], int n) { for (int i = 0; i < n; i++) wr16(t + 2 * i, saved[i]); }
#define CAPS_WRAP(call) do { gptr t_ = (added && in_field_menu && key == SAVE_LABEL) ? GSmsgGetGSchar(SAVE_LABEL) : 0; u16 sv_[8]; int n_ = t_ ? caps_on(t_, sv_) : 0; if (added && in_field_menu && key == SETTINGS_LABEL) key = MSG_SETTINGS; if (added && in_field_menu && key == QUIT_LABEL) key = MSG_QUIT; call; if (t_) caps_off(t_, sv_, n_); } while (0)

extern s32 __real_GSmsgPrintColor(s32 x, s32 y, s32 color, u32 key);
s32 __wrap_GSmsgPrintColor(s32 x, s32 y, s32 color, u32 key)
{ extern s32 colo_snaglist_tint(s32 color); color = colo_snaglist_tint(color);   /* (host/snaglist.c: an extra's row) */
  s32 r; CAPS_WRAP(r = __real_GSmsgPrintColor(x, y, color, key)); return r; }
extern u32 __real_GSmsgGetRect(u32 key);
u32 __wrap_GSmsgGetRect(u32 key)
{ u32 r; CAPS_WRAP(r = __real_GSmsgGetRect(key)); return r; }
