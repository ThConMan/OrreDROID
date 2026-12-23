/* XD: SETTINGS and QUIT in the field menu (Start or X in the field), between SAVE and EXIT.
 * SETTINGS opens the port's Settings screen (colo_settings_open, host/settings*.c), and QUIT
 * opens the port's Quit pop-up (colo_quitmenu_open, host/quitmenu.c) with Close Game, Main Menu,
 * Reload Save and Cancel; on Cancel or after Settings closes, the field menu opens again with the
 * cursor where it was, as after the bag or SAVE.
 *
 * The field menu is menu 0x57 (POKéMON, P★DA, BAG, SAVE, EXIT) or 0x58 without the P★DA, both drawn by
 * menuFieldDrawItem2. A menu is a chain of items in the menu item table (_menu_itemmx, 0x1C bytes each: flags +0, 0x80
 * a cursor stop and 0x40 the chain's last, its y +8, its message +0x10, the next item +0x18), and each button is
 * made of one item in each of six runs: the frame's middle pieces (with its top and bottom), the button's plate, the
 * bar that lights under the cursor, the spinning ball, the label (the cursor stop) and the arrow. The window code finds
 * every item through menuItemBiosGetPtr (wrapped; it is given the menu), so for these two menus each run gets up to
 * two more items (copies of its last one a button lower each), the frame's bottom piece moves down accordingly, and
 * the label slots become SETTINGS and QUIT while the new last label stays EXIT. The retail table is left as it is
 * (menu 0x70 shares 0x57's items, and keeps them).
 *
 * The new items have numbers past the table, which menuFieldDrawItem2 (wrapped) doesn't know: each is drawn as the
 * fifth button (0x57's fifth, index 4). For button index 4 in 0x58 that uses _menuFiledAlpha[4] directly; for any
 * button past index 4 (index 5 in 0x58, indices 5 and 6 in 0x57) it is drawn as index 4 with the window's cursor and
 * previous cursor swapped between 4 and its real index, and _menuFiledAlpha[4] swapped with its own extra_alpha slot.
 *
 * menuFieldMain reads a choice from menuOpen (wrapped): SETTINGS and QUIT are handled there, as the game handles its
 * own (the window closed, the overlay until it is closed, the menu opened again on Cancel). For Main Menu or Reload
 * Save, menuOpen returns EXIT so menuFieldMain cleanly releases the offscreen capture, restores audio and camera, and
 * ends the field event; then __wrap_menuFieldMain performs the floor transition or save reload.
 *
 * COLO_SETTINGS_MENU=0 leaves out SETTINGS, and COLO_QUIT_MENU=0 leaves out QUIT. */
#include "../colo.h"
#include "../quitmenu.h"
#include <stdlib.h>
#include <string.h>

extern void colo_settings_open(void);   /* the Settings screen (host/settings*.c) */
extern int colo_settings_is_open(void);
extern void colo_settings_pause_menu(int open);

enum {
    FIELD_MENU = 0x57, FIELD_MENU_NO_PDA = 0x58,
    ITEM = 0x1C, STEP = 36,              /* a button lower */
    LAST = 0x40,
    MSG_GROUP = 0x7CD, M_SETTINGS = 1, M_QUIT = 2,
    RUNS = 6,                            /* body, plate, bar, ball, label, arrow */
    MAX_ADD = 2,                         /* SETTINGS and QUIT */
    NEW_FIRST = 0x7F00,                  /* 0x57: 0x7F00..0x7F0B, 0x58: 0x7F20..0x7F2B */
    MENU_STRIDE = 0x20,
};
#define MESSAGES 0x804E8348u          /* _pMw: the message system, its first group at +4 */
#define ALPHA 0x80435510u             /* _menuFiledAlpha[5]: each button's highlight */
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))

/* each menu's runs: the last item of each, and the frame's bottom piece; the item each run's new button is drawn as */
typedef struct {
    u32 menu;
    s16 last[RUNS];       /* body, plate, bar, ball, label, arrow */
    s16 bottom;
    s16 drawn_as[RUNS];   /* bar, ball, label, arrow: menuFieldDrawItem2's item for index 4 (0: no callback) */
    s16 base_choice;      /* retail EXIT index (4 for 0x57, 3 for 0x58) */
} Menu;

static const Menu menus[2] = {
    { FIELD_MENU,        { 0x0D,  0x14,  0x19,  0x1E,  0x23,  0x66F }, 0x0E,  { 0, 0, 0x19, 0x1E, 0x23, 0x66F }, 4 },
    { FIELD_MENU_NO_PDA, { 0x2BC, 0x2C2, 0x2C6, 0x2CA, 0x2CE, 0x673 }, 0x2BD, { 0, 0, 0x19, 0x1E, 0x23, 0x66F }, 3 },
};

/* per menu: copies of the items changed (each run's last, then the bottom piece) and the new ones */
static gptr copies[2], added[2];
static f32 extra_alpha[MAX_ADD];   /* highlights for buttons at indices 5 and 6 */
static gptr msg_group;
static int pending_quit_action;    /* COLO_QUIT_MAIN_MENU or COLO_QUIT_RELOAD_SAVE, run when menuFieldMain ends */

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

static int add_count(void) { return (settings_enabled() ? 1 : 0) + (quit_enabled() ? 1 : 0); }

static s32 settings_choice(int m) { return settings_enabled() ? menus[m].base_choice : -1; }
static s32 quit_choice(int m) { return quit_enabled() ? menus[m].base_choice + (settings_enabled() ? 1 : 0) : -1; }
static s32 exit_choice(int m) { return menus[m].base_choice + add_count(); }

static int menu_index(u32 menu) { return menu == FIELD_MENU ? 0 : menu == FIELD_MENU_NO_PDA ? 1 : -1; }

/* ---- the labels' text ---- */

static void attach_messages(void)
{
    extern gptr GSmsgOpen(gptr group);
    static const char* const texts[2] = { "SETTINGS", "QUIT" };
    gptr system = rd32(MESSAGES);
    if (!system || !rd32(system + 4)) return;
    if (!msg_group) {
        u32 size = 0x10 + 2 * 8;
        for (u32 k = 0; k < 2; k++) size += ((u32)strlen(texts[k]) + 1) * 2;
        msg_group = colo_low_alloc(size);
        if (!msg_group) return;
        memset(G(msg_group), 0, size);
        wr16(msg_group, MSG_GROUP);
        wr16(msg_group + 4, 2);
        u32 at = 0x10 + 2 * 8;
        for (u32 k = 0; k < 2; k++) {
            const u32 n = (u32)strlen(texts[k]);
            wr32(msg_group + 0x10 + k * 8, k + 1);
            wr32(msg_group + 0x14 + k * 8, at);
            for (u32 i = 0; i < n; i++) wr16(msg_group + at + i * 2, (u8)texts[k][i]);
            at += (n + 1) * 2;
        }
    }
    for (gptr g = rd32(system + 4); g; g = rd32(g + 8)) {
        if (g == msg_group) return;
        if (rd16(g) == MSG_GROUP) { static int said; if (!said++) colo_log("settings item: message group %x is the game's own\n", MSG_GROUP); return; }
        if (rd16(g) == 0) wr8(msg_group + 3, rd8(g + 3));   /* the font of the game's first group (the menu labels') */
    }
    GSmsgOpen(msg_group);
}

/* ---- the items ---- */

extern gptr __real_menuItemBiosGetPtr(s32 menu, u32 index);

static u32 added_label_msg(int slot)
{
    if (settings_enabled() && quit_enabled()) return slot == 0 ? MSG(M_SETTINGS) : MSG(M_QUIT);
    return settings_enabled() ? MSG(M_SETTINGS) : MSG(M_QUIT);
}

static void build(int m)
{
    const int nadd = add_count();
    if (nadd <= 0) return;
    const Menu* d = &menus[m];
    if (copies[m] || !(copies[m] = colo_low_alloc((u32)(RUNS + 1 + nadd * RUNS) * ITEM))) return;
    added[m] = copies[m] + (RUNS + 1) * ITEM;
    for (int r = 0; r < RUNS; r++) {
        const gptr real = __real_menuItemBiosGetPtr((s32)d->menu, (u32)d->last[r]);
        const gptr copy = copies[m] + (u32)r * ITEM;
        const u16 base_y = rd16(real + 8);
        const u8 real_flags = rd8(real);
        memcpy(G(copy), G(real), ITEM);
        wr16(copy + 0x18, (u16)(NEW_FIRST + m * MENU_STRIDE + r));
        if (real_flags & LAST) wr8(copy, (u8)(real_flags & ~LAST));
        if (r == 4) wr32(copy + 0x10, added_label_msg(0));
        for (int s = 0; s < nadd; s++) {
            const gptr add = added[m] + (u32)(s * RUNS + r) * ITEM;
            memcpy(G(add), G(real), ITEM);
            wr16(add + 8, (u16)(base_y + (s + 1) * STEP));
            if (s + 1 < nadd) {
                wr16(add + 0x18, (u16)(NEW_FIRST + m * MENU_STRIDE + (s + 1) * RUNS + r));
                if (real_flags & LAST) wr8(add, (u8)(real_flags & ~LAST));
                if (r == 4) wr32(add + 0x10, added_label_msg(s + 1));
            }
            /* the last added slot keeps real's next, LAST flag, and EXIT label */
        }
    }
    /* the frame: its bottom piece moves down by nadd buttons */
    const gptr bottom = copies[m] + RUNS * ITEM;
    memcpy(G(bottom), G(__real_menuItemBiosGetPtr((s32)d->menu, (u32)d->bottom)), ITEM);
    wr16(bottom + 8, (u16)(rd16(bottom + 8) + nadd * STEP));
}

gptr __wrap_menuItemBiosGetPtr(s32 menu, u32 index)
{
    { extern gptr colo_follower_menu_item(s32 menu, u32 index); gptr f = colo_follower_menu_item(menu, index); if (f) return f; }
    const int nadd = add_count();
    const int m = nadd > 0 ? menu_index((u32)menu) : -1;
    if (m < 0) return __real_menuItemBiosGetPtr(menu, index);
    build(m);
    if (!copies[m]) return __real_menuItemBiosGetPtr(menu, index);
    const s32 i = (s16)index;
    const s32 base = NEW_FIRST + m * MENU_STRIDE;
    if (i >= base && i < base + nadd * RUNS) return added[m] + (u32)(i - base) * ITEM;
    for (int r = 0; r < RUNS; r++) if (i == menus[m].last[r]) return copies[m] + (u32)r * ITEM;
    if (i == menus[m].bottom) return copies[m] + RUNS * ITEM;
    return __real_menuItemBiosGetPtr(menu, index);
}

/* ---- drawing the new buttons ---- */

static s16 swap_cursor(s16 c, s16 target) { return c == target ? 4 : c == 4 ? target : c; }

extern void __real_menuFieldDrawItem2(gptr window, gptr sprite);
void __wrap_menuFieldDrawItem2(gptr window, gptr sprite)
{
    const s32 id = window && sprite ? (s16)rd16(sprite + 6) : 0;
    const int m = id >= NEW_FIRST && id < NEW_FIRST + 2 * MENU_STRIDE ? (id - NEW_FIRST) / MENU_STRIDE : -1;
    const int off = m >= 0 ? (id - NEW_FIRST) % MENU_STRIDE : -1;
    const int slot = off >= 0 ? off / RUNS : -1;
    const int r = off >= 0 ? off % RUNS : -1;
    if (m < 0 || slot >= add_count() || r >= RUNS || !menus[m].drawn_as[r]) {
        __real_menuFieldDrawItem2(window, sprite);
        return;
    }
    const s16 target = (s16)(menus[m].base_choice + 1 + slot);
    wr16(sprite + 6, (u16)menus[m].drawn_as[r]);
    if (target <= 4) {
        __real_menuFieldDrawItem2(window, sprite);
    } else {
        /* drawn as index 4, with cursor (+0x9E), previous cursor (+0xA2) and _menuFiledAlpha[4] swapped */
        const int aidx = target - 5;
        const u16 cursor = rd16(window + 0x9E), prev = rd16(window + 0xA2);
        const f32 alpha = rdf32(ALPHA + 16);
        wr16(window + 0x9E, (u16)swap_cursor((s16)cursor, target));
        wr16(window + 0xA2, (u16)swap_cursor((s16)prev, target));
        wrf32(ALPHA + 16, extra_alpha[aidx]);
        __real_menuFieldDrawItem2(window, sprite);
        extra_alpha[aidx] = rdf32(ALPHA + 16);
        wrf32(ALPHA + 16, alpha);
        wr16(window + 0x9E, cursor);
        wr16(window + 0xA2, prev);
    }
    wr16(sprite + 6, (u16)id);
}

/* ---- the choice ---- */

extern s32 __real_menuOpen(s32 menu, u8 check_cursor);
s32 __wrap_menuOpen(s32 menu, u8 check_cursor)
{
    const int m = add_count() > 0 && check_cursor ? menu_index((u32)menu) : -1;
    if (m < 0) return __real_menuOpen(menu, check_cursor);
    extern void menuCloseCustom(s32 menu, s32 flags, s32 wait);
    extern void GSthreadSwitch(void);
    attach_messages();
    extra_alpha[0] = extra_alpha[1] = 0.0f;
    for (;;) {
        colo_settings_pause_menu(1);
        const s32 r = __real_menuOpen(menu, check_cursor);
        colo_settings_pause_menu(0);
        if (r == settings_choice(m)) {
            colo_log("settings item: SETTINGS in field menu 0x%x\n", (u32)menu);
            menuCloseCustom(menu, 0, 1);
            colo_settings_open();
            while (colo_settings_is_open() && !colo_quit) GSthreadSwitch();
            GSthreadSwitch();
            colo_log("settings item: back to the field menu\n");
            extra_alpha[0] = extra_alpha[1] = 0.0f;
            continue;
        }
        if (r == quit_choice(m)) {
            colo_log("quit menu: QUIT in field menu 0x%x\n", (u32)menu);
            menuCloseCustom(menu, 0, 1);
            colo_quitmenu_open();
            while (colo_quitmenu_is_open() && !colo_quit) GSthreadSwitch();
            GSthreadSwitch();
            const int act = colo_quitmenu_result();
            if (act == COLO_QUIT_CLOSE_GAME) {
                colo_quitmenu_close_game();
            } else if (act == COLO_QUIT_MAIN_MENU || act == COLO_QUIT_RELOAD_SAVE) {
                pending_quit_action = act;
                return exit_choice(m);
            }
            colo_log("quit menu: back to the field menu\n");
            extra_alpha[0] = extra_alpha[1] = 0.0f;
            continue;
        }
        return r;
    }
}

static void xd_reload_save_here(void)
{
    extern void colo_netcoop_stop_host(void);
    extern void heroMoveInitEvent(void);
    extern void heroMoveTermEvent(void);
    extern void pokecoloStartCountPlayTime(s32 on);
    extern s32 memcardTaskCall(s32 kind, s32 type, s32 arg);
    extern u32 gamedatasaveGetStatus(void* save, s32 kind);
    extern void heroMoveSyncWithHero(void);
    extern void floorSetContinueMode(u8 v);
    extern void floorClearReturnPoint(void);
    extern void floorReturnSavePoint(void);
    colo_netcoop_stop_host();
    heroMoveInitEvent();
    pokecoloStartCountPlayTime(0);
    const s32 status = memcardTaskCall(2, 2, 0);
    if (status == 3 && gamedatasaveGetStatus(0, 4) != 0) {
        colo_log("quit menu: reloaded save from card, returning to saved point\n");
        heroMoveSyncWithHero();
        floorSetContinueMode(1);
        floorClearReturnPoint();
        floorReturnSavePoint();
    } else {
        colo_log("quit menu: reload save failed (status %d)\n", status);
    }
    pokecoloStartCountPlayTime(1);
    heroMoveTermEvent();
}

extern s32 __real_menuFieldMain(u8 mode);
s32 __wrap_menuFieldMain(u8 mode)
{
    extern void colo_autosave_soon(void);   /* host/autosave.c */
    if (mode == 0) colo_autosave_soon();
    pending_quit_action = 0;
    const s32 r = __real_menuFieldMain(mode);
    const int act = pending_quit_action;
    pending_quit_action = 0;
    if (act == COLO_QUIT_MAIN_MENU) {
        extern void colo_netcoop_stop_host(void);
        extern void floorSetContinueMode(u8 v);
        extern void floorClearReturnPoint(void);
        extern void menuTitleSetStartStatus(s32 s);
        extern void soundOpenPlayFadeOutIn(s32 id, s32 fadeOut, s32 fadeIn, s32 vol);
        extern u8 GSfloorChange(u32 floorID);
        colo_log("quit menu: returning to main menu\n");
        colo_netcoop_stop_host();
        floorSetContinueMode(0);
        floorClearReturnPoint();
        menuTitleSetStartStatus(1);
        soundOpenPlayFadeOutIn(8, 1000, 0, 0x7f);
        GSfloorChange(0x384);
    } else if (act == COLO_QUIT_RELOAD_SAVE) {
        xd_reload_save_here();
    }
    return r;
}
