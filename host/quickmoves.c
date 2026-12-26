/* Quick moves, the launcher's setting (COLO_QUICK_MOVES=1): in a battle's command menu, Z (the right bumper, R1, on
 * other controllers) opens
 * the moves, where A, B, X and Y use the first, second, third and fourth move at once, as Pokemon
 * Stadium has them on buttons. Z again goes back. FIGHT, the cursor and B work as before.
 *
 * Both menus are the game's own windows: 0x4B (FIGHT, POKEMON, ITEM, RUN/CALL; items 0xB5 to 0xB8)
 * and 0x4C (the four moves; items lbl_80478850[0..3], 0xC4 to 0xC7, a slot without a move not
 * selectable). The menu daemon (menuDaemon, once a frame) reads its keys through windowGetKeyInfo,
 * whose pressed keys (+4: 0x10 A, 0x20 B, 0x40 X, 0x80 Y, 0x100 Z, 0x400 R) decide what the active
 * window does. So once a frame this puts the cursor on what a press picks and makes the press A
 * (pick it) or B (back): FIGHT for Z on the command menu, a move for a face button on the move
 * window opened that way. The game then goes on as if the player had moved the cursor there and
 * pressed A: a move that can't be used says why, and a doubles battle asks for the target.
 *
 * The key info is the menus' own, filled again each frame, so a press is changed once: the daemon's
 * first read in a frame changes it, and later reads see that.
 *
 * Only the input of these two menus changes, so an online battle is the same on both sides whatever
 * each player has set.
 *
 * A move window opened by Z shows each move's button beside it, as the controller in use has it:
 * the renderer's button prompts (ext/sms_gx gx_prompts.cpp, SMS_BUTTON_PROMPTS and the launcher's
 * pictures in SMS_BUTTON_PROMPT_DIR, as Super Mario Sunshine's port has them) follow the last device
 * used, and draw each button as bound (GameCube, Xbox, PlayStation, Steam Deck, Switch, or the key).
 * Each picture is made a texture of the game's own (a GStextureHandle in low memory, RGBA8, loaded by
 * GStextureLoad) and drawn in the move's item draw (menuFightDrawWaza, wrapped) as the window draws its
 * sprites: winSpriteDraw has put the item's place in the matrix, and sets its state again after. Such a
 * window has no cursor: a button picks its move, and the cursor would sit on the buttons. The command menu shows
 * that Z does this: its button right after its FIGHT label (end of this file).
 *
 * XD (COLO_XD) has the same two menus with the same keys (its _menuUpdateKeyInfo maps the pad as Colosseum's does):
 * the command menu 0x3A (FIGHT is item 0x12C; 0x8E is its other layout) and the move window 0x39 (0x90 in a link
 * battle; the moves are items 0x110, 0x112, 0x114, 0x116). Its window takes keys in phase 2 (+1) until it closes
 * (+0xA4). Its move window draws its cursor itself (menuFightDrawWaza, items 0x10F to 0x115, behind each move), so
 * that is what is left out; its pictures are drawn through winSpriteDrawTexture (host/xd/menutex.c). XD's VS MODE
 * Quick Battle has no command menu: its moves are on a panel picked with the C-stick, where Z turns A, B, X and Y into
 * the moves' buttons (near the end of this file). Without Quick moves the menus are as before.
 *
 * This file also has what the screen where Pokemon are picked before a battle needs (both games): the stick as the
 * Control Pad there, and its buttons as the controller in use shows them. */
#include "colo.h"
#include "partymoves.h"
#if COLO_XD   /* (host/xd/menutex.c: where XD's GX can name a texture) */
extern gptr colo_xd_texture_alloc(u32 size);
#define TEX_ALLOC colo_xd_texture_alloc
#else
#define TEX_ALLOC colo_low_alloc
#endif
#include <stdlib.h>
#include <string.h>

enum { KEY_A = 0x10, KEY_B = 0x20, KEY_X = 0x40, KEY_Y = 0x80, KEY_Z = 0x100, KEY_L = 0x200 };
#if COLO_XD
enum { COMMAND_MENU = 0x3A, COMMAND_MENU2 = 0x8E, MOVE_MENU = 0x39, MOVE_MENU2 = 0x90, FIGHT_ITEM = 0x12C, MOVE_ITEM = 0x110,
       W_CLOSING = 0xA4, W_ALPHA = 0x93, W_CURSORS = 0x28 };
static u32 move_item(int slot) { return MOVE_ITEM + 2u * (u32)slot; }
#else
enum { COMMAND_MENU = 0x4B, COMMAND_MENU2 = COMMAND_MENU, MOVE_MENU = 0x4C, MOVE_MENU2 = MOVE_MENU, FIGHT_ITEM = 0xB5,
       W_CLOSING = 0x98, W_ALPHA = 0x8B, W_CURSORS = 0x20 };
#define MOVE_ITEMS 0x80478850u   /* lbl_80478850: the move window's four items, u16 each */
static u32 move_item(int slot) { return rd16(MOVE_ITEMS + 2 * (u32)slot); }
#endif

extern u32 windowGetActiveID(void);
extern gptr windowSearchID(u32 id);
extern s32 menuGetCursorFromItemID(u32 id, u32 item);
extern s32 menuSetCursor(u32 id, s32 cursor);
extern gptr windowGetAllocPtr(gptr window);
extern gptr GStextureLoad(gptr data);
extern void gfxSetFlags(s32 flags);
extern void gfxClearFlags(s32 flags);
extern void gfxLoadTexture(s32 slot, gptr texture);
extern void gfxSetPrimitive(s32 primitive);
extern void gfxSetVtxDesc(gptr desc);
extern void gfxBegin(s32 count);
extern void gfxVtxPos2s16(s32 x, s32 y);
extern void gfxVtxColor4u8(s32 slot, u32 r, u32 g, u32 b, u32 a);
extern void gfxVtxTexCoord(s32 slot, f32 u, f32 v);
extern void gfxEnd(void);
extern void winSpriteSetDisp(gptr sprite, u32 enable);
#if !COLO_XD
extern gptr menuItemBiosGetPtr(s32 item);
#endif
extern u32 GSmsgGetRect(u32 key);
extern const void* GXPC_ButtonPrompt(int glyph, int* style);   /* ext/sms_gx gx_prompts.cpp */

static int in_daemon, looked;     /* menuDaemon is running; its keys have been looked at this frame */
static int quick;                  /* the move window was opened by Z */

static int enabled = -1;
int colo_quick_moves_enabled(void)
{
    if (enabled < 0) { const char* e = getenv("COLO_QUICK_MOVES"); enabled = e && *e && strcmp(e, "0"); }
    return enabled;
}
/* the touch controls' own button for them: whoever presses it wants them, whatever the setting */
void colo_quick_moves_turn_on(void) { enabled = 1; }

/* puts the cursor of menu `id` on `item`; 0 when the item can't be picked (a slot with no move) */
static int put_cursor(u32 id, u32 item)
{
    s32 cursor = menuGetCursorFromItemID(id, item);
    if (cursor < 0) return 0;
    menuSetCursor(id, cursor);
    return 1;
}

static void change_keys(gptr info)
{
    u32 id = windowGetActiveID();
    gptr w = windowSearchID(id);
    /* a window takes keys in phase 2, until it closes (+0x98) */
    if (!w || rd8(w + 1) != 2 || rd8(w + W_CLOSING)) return;
    u16 pressed = rd16(info + 4);
    if (id == COMMAND_MENU || id == COMMAND_MENU2) {
        quick = 0;
        if (!(pressed & KEY_Z) || (pressed & (KEY_A | KEY_B))) return;
        if (!put_cursor(id, FIGHT_ITEM)) return;
        wr16(info + 4, KEY_A);
        quick = 1;
        if (getenv("COLO_QUICK_MOVES_LOG")) colo_log("quick moves: fight\n");
    } else if ((id == MOVE_MENU || id == MOVE_MENU2) && quick) {
        int slot = pressed & KEY_A ? 0 : pressed & KEY_B ? 1 : pressed & KEY_X ? 2 : pressed & KEY_Y ? 3 : -1;
        if (slot >= 0) {
            int ok = put_cursor(id, move_item(slot));
            wr16(info + 4, ok ? KEY_A : 0);
            if (getenv("COLO_QUICK_MOVES_LOG")) colo_log("quick moves: move %d%s\n", slot + 1, ok ? "" : " (none)");
        } else if (pressed & KEY_Z) {
            wr16(info + 4, KEY_B);
        }
    }
}

extern void __real_menuDaemon(void);
#if COLO_XD
static u32 daemon_frames;   /* menuDaemon's runs: a frame of the menus (Quick Battle's panel, below) */
#endif
void __wrap_menuDaemon(void)
{
#if COLO_XD
    daemon_frames++;
#endif
    in_daemon = 1;
    looked = 0;
    __real_menuDaemon();
    in_daemon = 0;
}

/* ---- Mega Evolution (host/gen6_mega.inc): its switch on the move window, a tab of the window's own beside the
 * Pokemon's name (drawn by host/movecategory.c, with the 3DS's symbol: the launcher's Mega Evolution effect file,
 * COLO_MEGA_EFFECT, version 4). Up from the top row of moves puts the window's cursor on it (host/movecategory.c moves
 * the cursor's sprites there), A there switches the Pokemon's Mega Evolution on and off for the move it is about to
 * choose, Down puts the cursor back on the moves, and B goes back as it does from the moves. A Pokemon with a Z-Crystal
 * has the Z-Move switch there instead. R switches it too, from the moves (as it did before there was a tab: without
 * the file the window shows a tag saying so). ---- */
enum { KEY_R = 0x400, KEY_UP = 1, KEY_DOWN = 2, KEY_LEFT = 4, KEY_RIGHT = 8, KEY_DIRS = 0xF };
extern int colo_gen6_mega_possible(gptr out);
extern int colo_gen6_mega_armed(gptr out, int on);
extern int colo_gen6_z_possible(gptr out);
extern int colo_gen6_z_armed(gptr out, int on);
extern gptr colo_gen6_ui_picture(u32 i);
/* the switch for the window's Pokemon: its Mega Evolution, else its Z-Move (it holds a Mega Stone or a Z-Crystal) */
static int special_toggle(gptr out, s32 id, const char* where)
{
    extern void menuPlaySe(s32 id, s32 event);
    int z = !colo_gen6_mega_possible(out);
    if (!out || (z ? !colo_gen6_z_possible(out) : 0)) return 0;
    int on = z ? !colo_gen6_z_armed(out, -1) : !colo_gen6_mega_armed(out, -1);
    if (z) colo_gen6_z_armed(out, on); else colo_gen6_mega_armed(out, on);
    menuPlaySe(id, on ? 2 : 1);
    if (getenv("COLO_QUICK_MOVES_LOG")) colo_log("%s: %sswitched %s\n", z ? "z-move" : "mega evolution", where, on ? "on" : "off");
    return 1;
}
static gptr focus_window;   /* the move window whose cursor is on the button, 0 for none */
int colo_special_button_focus(gptr window) { return window && window == focus_window; }
/* the window's cursor back on its move (host/movecategory.c moved its sprites to the switch) */
static void cursor_back(gptr w)
{
    extern void windowCreateCursorSprite(gptr window);
    windowCreateCursorSprite(w);
#if COLO_XD
    /* and XD's ring behind the move under it (items 0x10F to 0x115, odd: the one before each move's) */
    extern gptr windowSearchItemID(gptr window, u32 item);
    s32 at = (s16)rd16(w + 0x9E);
    gptr ring = at >= 0 && at < 4 && !quick ? windowSearchItemID(w, MOVE_ITEM - 1 + 2u * (u32)at) : 0;
    if (ring) winSpriteSetDisp(ring, 1);
#endif
}
/* whether the cursor is on the window's top row of moves: no move above it */
static int cursor_on_top(gptr w, u32 id)
{
#if COLO_XD
    (void)id;
    return (s16)rd16(w + 0x9E) < 2;   /* (XD's moves are two rows of two, the top row's first) */
#else
    extern s32 menuGetCursorItemID(u32 id);
    gptr at = menuItemBiosGetPtr(menuGetCursorItemID(id));
    if (!at) return 0;
    for (int slot = 0; slot < 4; slot++) {   /* (Colosseum's are two rows of two) */
        gptr item = menuItemBiosGetPtr((s32)move_item(slot));
        if (item && (rd8(item) & 0x80) && (s16)rd16(item + 4) < (s16)rd16(at + 4)) return 0;
    }
    return 1;
#endif
}
static void mega_keys(gptr info)
{
    extern void menuPlaySe(s32 id, s32 event);
    u32 id = windowGetActiveID();
    gptr w = id == MOVE_MENU || id == MOVE_MENU2 ? windowSearchID(id) : 0;
    if (!w || rd8(w + 1) != 2 || rd8(w + W_CLOSING)) {
        if (w == 0) focus_window = 0;
        return;
    }
    if (focus_window && focus_window != w) focus_window = 0;
    u16 pressed = rd16(info + 4), repeat = rd16(info + 6);
    gptr work = windowGetAllocPtr(w);
    gptr out = work ? rd32(work + 0x40) : 0;   /* (the window's Pokemon: host/movecategory.c) */
    int button = out && (colo_gen6_mega_possible(out) || colo_gen6_z_possible(out)) && colo_gen6_ui_picture(0);
    if (pressed & KEY_R) {
        special_toggle(out, (s32)id, "");
        pressed &= ~KEY_R;
    }
    if (!button) {
        if (focus_window) { focus_window = 0; cursor_back(w); }
    } else if (!focus_window) {
        if ((repeat & KEY_UP) && !(pressed & (KEY_A | KEY_B)) && cursor_on_top(w, id)) {
            focus_window = w;
            menuPlaySe((s32)id, 1);
            pressed &= ~KEY_DIRS; repeat &= ~KEY_DIRS;
            if (getenv("COLO_QUICK_MOVES_LOG")) colo_log("special button: the cursor on it\n");
        }
    } else {
        if (pressed & KEY_A) special_toggle(out, (s32)id, "on its button: ");
        if ((repeat & KEY_DOWN) || (pressed & KEY_B)) {   /* (B then goes back, as from the moves) */
            focus_window = 0;
            cursor_back(w);
            if (!(pressed & KEY_B)) menuPlaySe((s32)id, 1);
            if (getenv("COLO_QUICK_MOVES_LOG")) colo_log("special button: the cursor back on the moves\n");
        }
        pressed &= ~(KEY_DIRS | KEY_A); repeat &= ~KEY_DIRS;
    }
    wr16(info + 4, pressed);
    wr16(info + 6, repeat);
}

extern gptr __real_windowGetKeyInfo(void);
gptr __wrap_windowGetKeyInfo(void)
{
    gptr info = __real_windowGetKeyInfo();
    if (in_daemon && !looked) {
        looked = 1;
        colo_party_click(info);
        mega_keys(info);
        if (colo_quick_moves_enabled()) change_keys(info);
    }
    return info;
}

/* ---- the buttons beside the moves */
enum { STYLES = 8, GLYPHS = 14, CELL = 64, TEX_HEAD = 0x80, TEX_SIZE = TEX_HEAD + CELL * CELL * 4 };
#define SPRITE_VTX_DESC 0x80314F98u   /* lbl_80314F98: winSpriteDrawTexture's vertex format (position, colour, texture) */
enum { ICON_X = -22, ICON_Y = 2, ICON_SIZE = 20 };   /* from the move's name, in the window's units: centred on its capitals */

/* the texture of button glyph g (0 A, 1 B, 2 X, 3 Y, 4 Z, 5 L, 6 R; 10 up, 11 down, 12 left, 13 right) as the
 * controller in use shows it, 0 for none */
static gptr prompt_block[STYLES];   /* each controller style's textures, TEX_SIZE each, made as it's first shown (in XD
                                     * they take room the port's other pictures need: host/xd/menutex.c) */
static gptr prompt_texture(int glyph)
{
    static gptr made[STYLES][GLYPHS];
    int style = -1;
    const void* img = GXPC_ButtonPrompt(glyph, &style);
    if (!img || style < 0 || style >= STYLES || glyph >= GLYPHS) return 0;
    if (made[style][glyph]) return made[style][glyph];
    gptr block = prompt_block[style];
    if (!block && !(block = prompt_block[style] = TEX_ALLOC(GLYPHS * TEX_SIZE))) return 0;
    gptr t = block + (u32)glyph * TEX_SIZE;
    /* GStextureHandle: size, 32 bits a texel, one level, RGBA8 (0x45), linear filters (2), its level at +0x80 */
    memset(G(t), 0, TEX_HEAD);
    wr16(t, CELL); wr16(t + 2, CELL); wr8(t + 4, 32); wr8(t + 5, 1); wr8(t + 6, 1);
    wr32(t + 8, 0x45); wr32(t + 0x18, 2); wr32(t + 0x1C, 2);
    wr32(t + 0x28, TEX_HEAD); wr32(t + 0x4C, CELL * CELL * 4);
    memcpy(G(t + TEX_HEAD), img, CELL * CELL * 4);   /* already in GX's tiled RGBA8 */
    return made[style][glyph] = GStextureLoad(t);
}

#if COLO_XD
/* a square of texture tex (prompt_texture's) at x, y, from the item's place, as the window's own pictures */
static gptr draw_window, draw_sprite;   /* the item being drawn */
static void draw_texture(gptr tex, s32 x0, s32 y0, s32 size, u32 alpha)
{
    extern void colo_xd_menu_texture_rgba(gptr window, gptr sprite, u32 n, gptr tex, s32 x, s32 y, s32 w, s32 h, s32 u, s32 uw, s32 th, u32 rgba);
    /* (the window's own fade applies too; alpha is the sprite's) */
    u32 n = 0;   /* (its picture number: its style's and glyph's) */
    for (int s = 0; s < STYLES; s++)
        if (prompt_block[s] && tex >= prompt_block[s] && tex < prompt_block[s] + GLYPHS * TEX_SIZE) n = (u32)s * GLYPHS + (u32)((tex - prompt_block[s]) / TEX_SIZE);
    colo_xd_menu_texture_rgba(draw_window, draw_sprite, n, tex, x0, y0, size, size, 0, CELL, CELL,
                              0xFFFFFF00u | (alpha & 0xFF));
}
#else
/* a square of texture tex at x, y (the window's units, from the item's place), as winSpriteDrawTexture draws */
static void draw_texture(gptr tex, s32 x0, s32 y0, s32 size, u32 alpha)
{
    static const f32 u[4] = {0, 0, 1, 1}, v[4] = {1, 0, 0, 1};
    const s32 x[4] = {x0, x0, x0 + size, x0 + size};
    const s32 y[4] = {y0 + size, y0, y0, y0 + size};
    gfxSetFlags(3);
    gfxClearFlags(4);
    gfxLoadTexture(0, tex);
    gfxSetPrimitive(6);
    gfxSetVtxDesc(SPRITE_VTX_DESC);
    gfxBegin(4);
    for (int i = 0; i < 4; i++) {
        gfxVtxPos2s16(x[i], y[i]);
        gfxVtxColor4u8(0, 255, 255, 255, alpha);
        gfxVtxTexCoord(0, u[i], v[i]);
    }
    gfxEnd();
}
#endif

/* menuFightDrawWaza draws one move of the move window (item 0xC4 to 0xC7, at sprite +6) */
extern void __real_menuFightDrawWaza(gptr window, gptr sprite);
#if COLO_XD
/* XD: items 0x110 to 0x116 (even) are the moves, their names at 0x17 across; the odd ones before each draw the cursor
 * behind it, which a window opened by Z leaves out */
enum { ICON_XD_X = -2, ICON_XD_Y = 0, ICON_XD_SIZE = 22 };
void __wrap_menuFightDrawWaza(gptr window, gptr sprite)
{
    extern void winSpriteSetDisp(gptr sprite, u32 enable);
    if (colo_special_button_focus(window) && sprite) {   /* the cursor on the Mega Evolution switch: no ring on a move */
        s32 at = (s16)rd16(sprite + 6);
        if (at >= (s32)MOVE_ITEM - 1 && at <= (s32)MOVE_ITEM + 5 && ((at - (s32)MOVE_ITEM) & 1)) { winSpriteSetDisp(sprite, 0); return; }
    }
    int prompts = quick && window && sprite && (rd32(window + 4) == MOVE_MENU || rd32(window + 4) == MOVE_MENU2) && GXPC_ButtonPrompt(0, NULL);
    s32 item = sprite ? (s16)rd16(sprite + 6) : 0;
    if (prompts && item >= (s32)MOVE_ITEM - 1 && item <= (s32)MOVE_ITEM + 5 && ((item - (s32)MOVE_ITEM) & 1)) { winSpriteSetDisp(sprite, 0); return; }
    __real_menuFightDrawWaza(window, sprite);
    if (!prompts || item < (s32)MOVE_ITEM || item > (s32)MOVE_ITEM + 6 || ((item - MOVE_ITEM) & 1)) return;
    for (gptr c = rd32(window + W_CURSORS); c; c = rd32(c)) winSpriteSetDisp(c, 0);
    int slot = (item - MOVE_ITEM) / 2;
    gptr rows = windowGetAllocPtr(window);   /* the moves: 12 bytes each from +4, the name first */
    if (!rows || !rd32(rows + 4 + 12 * (u32)slot)) return;
    gptr tex = prompt_texture(slot);
    if (!tex) return;
    draw_window = window; draw_sprite = sprite;
    draw_texture(tex, ICON_XD_X, ICON_XD_Y, ICON_XD_SIZE, 255);
}
#else
void __wrap_menuFightDrawWaza(gptr window, gptr sprite)
{
    __real_menuFightDrawWaza(window, sprite);
    if (!quick || !window || !sprite || rd32(window + 4) != MOVE_MENU || !GXPC_ButtonPrompt(0, NULL)) return;
    /* the cursor (the window's cursor sprites, +0x20, drawn after the items) would sit on the buttons, and
     * picks nothing here: hidden */
    for (gptr c = rd32(window + 0x20); c; c = rd32(c)) winSpriteSetDisp(c, 0);
    int slot = (int)(s16)rd16(sprite + 6) - 0xC4;
    gptr rows = slot >= 0 && slot < 4 ? windowGetAllocPtr(window) : 0;   /* the moves: 12 bytes each, the move at +4 */
    if (!rows || !rd32(rows + 12 * (u32)slot + 4)) return;
    gptr tex = prompt_texture(slot);
    if (!tex) return;
    draw_texture(tex, ICON_X, ICON_Y, ICON_SIZE, rd8(window + 0x8B));
}
#endif


/* ---- the command menu says Z opens the moves: its button, as the controller in use has it, right after
 * its FIGHT label (item 0xB5, its message at +0x12), as a menu shows a shortcut beside its entry. Drawn with the
 * window's name tab (item 0xB4, drawn by menuFightDrawCmdMsg), placed from the two items' places in the item table
 * (+2, +4) and the label's width (GSmsgGetRect). Only with Quick moves on and button pictures to show. */
enum { TAB_ITEM = 0xB4, NEXT_ITEM = 0xB6, HINT_ICON = 24, HINT_MIN = 16, HINT_AFTER = 6, HINT_CY = 11, HINT_ROOM = 4 };

#if COLO_XD
/* XD: the tab is item 0x137 (the Pokemon's name); the labels are items of their own, FIGHT's 0x133 and the one beside
 * it on its row 0x135, with their places (+0x50) and messages (+0x4C) set by the game (menuFightMainCtrl) */
enum { XD_TAB_ITEM = 0x137, XD_FIGHT_LABEL = 0x133, XD_NEXT_LABEL = 0x135 };
extern void __real_menuFightDrawCmdMsg(gptr window, gptr sprite);
void __wrap_menuFightDrawCmdMsg(gptr window, gptr sprite)
{
    extern gptr windowSearchItemID(gptr window, u32 item);
    __real_menuFightDrawCmdMsg(window, sprite);
    if (!colo_quick_moves_enabled() || !window || !sprite || (rd32(window + 4) != COMMAND_MENU && rd32(window + 4) != COMMAND_MENU2)) return;
    if ((s16)rd16(sprite + 6) != XD_TAB_ITEM) return;
    gptr z = prompt_texture(4), fight = windowSearchItemID(window, XD_FIGHT_LABEL), next = windowSearchItemID(window, XD_NEXT_LABEL);
    if (!z || !fight || !next || !rd32(fight + 0x4C)) return;
    s32 tx = (s16)rd16(sprite + 0x50), ty = (s16)rd16(sprite + 0x52);
    s32 x = (s16)rd16(fight + 0x50) - tx + (s16)(GSmsgGetRect(rd32(fight + 0x4C)) >> 16) + HINT_AFTER;
    /* smaller when a long label (another language's) leaves less room before the entry beside it */
    s32 room = (s16)rd16(next + 0x50) - tx - HINT_ROOM - x, size = HINT_ICON;
    if (size > room) size = room;
    if (size < HINT_MIN) return;
    s32 y = (s16)rd16(fight + 0x52) - ty + (s16)rd16(fight + 0x56) / 2 - size / 2;   /* centred on the label */
    if (getenv("COLO_QUICK_MOVES_LOG")) { static int once; if (!once++) colo_log("quick moves: hint at %d, %d, size %d, room %d\n", x, y, size, room); }
    draw_window = window; draw_sprite = sprite;
    draw_texture(z, x, y, size, 255);
}
#else
extern void __real_menuFightDrawCmdMsg(gptr window, gptr sprite);
void __wrap_menuFightDrawCmdMsg(gptr window, gptr sprite)
{
    __real_menuFightDrawCmdMsg(window, sprite);
    if (!colo_quick_moves_enabled() || !window || !sprite || rd32(window + 4) != COMMAND_MENU) return;
    if ((s16)rd16(sprite + 6) != TAB_ITEM) return;
    gptr z = prompt_texture(4);
    gptr tab = menuItemBiosGetPtr(TAB_ITEM), fight = menuItemBiosGetPtr(FIGHT_ITEM), next = menuItemBiosGetPtr(NEXT_ITEM);
    if (!z || !tab || !fight || !next) return;
    u32 label = rd16(fight + 0x12);
    if (!label) return;
    s32 x = (s16)rd16(fight + 2) - (s16)rd16(tab + 2) + (s16)(GSmsgGetRect(label) >> 16) + HINT_AFTER;
    /* smaller when a long label (another language's) leaves less room before the entry beside it */
    s32 room = (s16)rd16(next + 2) - (s16)rd16(tab + 2) - HINT_ROOM - x, size = HINT_ICON;
    if (size > room) size = room;
    if (size < HINT_MIN) return;
    s32 y = (s16)rd16(fight + 4) - (s16)rd16(tab + 4) + HINT_CY - size / 2;   /* centred on the label's capitals */
    if (getenv("COLO_QUICK_MOVES_LOG")) { static int once; if (!once++) colo_log("quick moves: hint at %d, %d, size %d, room %d\n", x, y, size, room); }
    u32 alpha = rd8(window + 0x8B);
    draw_texture(z, x, y, size, alpha);
}


#endif


/* ---- The screen where Pokemon are picked before a battle: Colosseum's Battle Mode and online battles (window 0xC6),
 * XD's online battles and VS MODE's 2-Player Battle (window 0xC6 too, menuCB_PokemonEntry). */

/* It takes its picks from the Control Pad (Left, Up, Y, Down, Right, X), which a keyboard has on 1 to 4 while its
 * arrow keys and WASD are the Control Stick: a player there pressed the arrows and nothing was picked. So the stick's
 * direction counts as the pad's on this screen (Colosseum's series 67, XD's series-xd 210). held: the direction as it
 * is, for looking at a Pokemon with R; else only as the stick gets there, as a press. The games keep the stick's up as
 * less than 0, and a full tilt as 56; their own menus take more than 32 as a direction. */
extern s8 GSinputGetLeftStickXData(u32 device, u32 raw);
extern s8 GSinputGetLeftStickYData(u32 device, u32 raw);
enum { STICK_PICKS = 32, PAD_LEFT = 1, PAD_RIGHT = 2, PAD_DOWN = 4, PAD_UP = 8 };

u32 colo_pick_stick(s32 device, s32 held)
{
    static u32 was[8];
    int x = GSinputGetLeftStickXData((u32)device, 0), y = GSinputGetLeftStickYData((u32)device, 0);
    int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    u32 now = ax < STICK_PICKS && ay < STICK_PICKS ? 0 : ax >= ay ? (x < 0 ? PAD_LEFT : PAD_RIGHT) : (y < 0 ? PAD_UP : PAD_DOWN);
    if (held) return now;
    u32 pressed = now & ~was[device & 7];
    was[device & 7] = now;
    return pressed;
}

/* The screen shows a GameCube controller's buttons: the Control Pad's four directions, Y and X beside the first
 * player's six Pokemon, and L and R in its bar below them (Colosseum: Cancel and Check; XD: Deselect and Summary). With
 * another controller's or the keyboard's pictures chosen they show those instead, as bound: winSpriteDrawTexture asks
 * here before it draws a sprite. The six are sprites of their own, drawn as the picture in their place; Colosseum's L
 * and R are part of the bar's art, so theirs go on top of it, XD's are sprites too. Only with every picture there (a
 * launcher from before the directions has none of those): half the buttons as another controller's would say less
 * than the game's own. */
enum { PICK_WINDOW = 0xC6, GAMECUBE_STYLE = 0 };
enum { GLYPH_X = 2, GLYPH_Y = 3, GLYPH_L = 5, GLYPH_R = 6, GLYPH_UP = 10, GLYPH_DOWN, GLYPH_LEFT, GLYPH_RIGHT };

static int pick_prompts(void)
{
    static const int all[] = {GLYPH_X, GLYPH_Y, GLYPH_L, GLYPH_R, GLYPH_UP, GLYPH_DOWN, GLYPH_LEFT, GLYPH_RIGHT};
    int style = -1;
    for (u32 i = 0; i < sizeof all / sizeof all[0]; i++) if (!GXPC_ButtonPrompt(all[i], &style)) return 0;
    return style != GAMECUBE_STYLE;
}

/* Online, the screen has a cursor instead (colo_pick_cursor). A button for each Pokemon is how players at one TV pick
 * without showing each other, and an online player has a screen of their own. A player there picked two with the
 * arrows and found the arrows picked no more: two of the six are Y's and X's. The cursor starts on the first Pokemon;
 * the directions (Control Pad or stick) move it on the screen's three by two (stopping at its edges), A picks the
 * Pokemon under it, B (as L does) takes back the last one picked, Start is A's "that's all" in XD, and R shows the
 * Pokemon under the cursor. The six button pictures give way to A's on the Pokemon under the cursor, and L's in the bar
 * to B's. */
extern int colo_online_pick_cursor(void);   /* online.c, host/xd/online.c: an online choosing screen with this player at it */
enum { PAD_A = 0x100, PAD_B = 0x200, PAD_L = 0x40, PAD_START = 0x1000, PAD_Y = 0x800, PAD_X = 0x400, PICK_COLUMNS = 3,
       GLYPH_A = 0, GLYPH_B = 1, PICK_AWAY = 30 /* retraces without a read: another screen */ };
static const u32 pick_slot_pad[6] = {PAD_LEFT, PAD_UP, PAD_Y, PAD_DOWN, PAD_RIGHT, PAD_X};   /* the game's button for each */
static int pick_at, pick_screen;
static u32 pick_frame;

/* The screen's buttons (pressed this read, the stick's directions in them: XD's _menuCBPokemonEntryEntCheck, Colosseum's
 * menuCBEntryPadInput) for player, who has count Pokemon: what the screen is to take them as. still: the screen isn't
 * taking picks (paused, or asking whether that's all), so the cursor stays where it is */
u32 colo_pick_cursor(s32 player, u32 buttons, s32 count, s32 still)
{
    extern void menuPlaySe(s32 id, s32 event);
    if (player != 0 || !colo_online_pick_cursor()) { pick_screen = 0; return buttons; }
    extern u32 VIGetRetraceCount(void);
    u32 now = VIGetRetraceCount();
    if (!pick_screen || now - pick_frame > PICK_AWAY) pick_at = 0;   /* a new screen */
    pick_screen = 1;
    pick_frame = now;
    if (count < 1) return 0;
    if (count > 6) count = 6;
    if (pick_at >= count) pick_at = count - 1;
    if (still) return buttons & (PAD_A | PAD_B | PAD_START);
    /* It stops at the edges rather than going round: from the first Pokemon (where it starts), Left went to the third,
     * so a player's first Left moved it right. */
    int column = pick_at % PICK_COLUMNS, row = pick_at / PICK_COLUMNS, at = pick_at;
    if ((buttons & PAD_LEFT) && column > 0) at = pick_at - 1;
    else if ((buttons & PAD_RIGHT) && column < PICK_COLUMNS - 1) at = pick_at + 1;
    else if ((buttons & PAD_UP) && row > 0) at = pick_at - PICK_COLUMNS;
    else if ((buttons & PAD_DOWN) && row == 0) at = pick_at + PICK_COLUMNS;
    if (at >= count) {
        /* past the last Pokemon: down, to the last one (on the row below); else it stays */
        at = (buttons & PAD_DOWN) && count - 1 >= PICK_COLUMNS ? count - 1 : pick_at;
    }
    if (at != pick_at) { pick_at = at; menuPlaySe(PICK_WINDOW, 1); }
    u32 out = buttons & PAD_L;
    if (buttons & PAD_A) out |= pick_slot_pad[pick_at];
    if (buttons & PAD_B) out |= PAD_L;
    if (buttons & PAD_START) out |= PAD_A;
    return out;
}

/* the Pokemon under the cursor (for R), or -1 without one */
s32 colo_pick_cursor_at(void) { return pick_screen && colo_online_pick_cursor() ? pick_at : -1; }

/* the buttons held, as R reads them to show a Pokemon (Colosseum's fn_800676EC): with the cursor, as if the button of
 * the Pokemon under it were held, and no other Pokemon's */
u32 colo_pick_held(u32 buttons)
{
    if (colo_pick_cursor_at() < 0) return buttons;
    return (buttons & ~(u32)(PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN | PAD_X | PAD_Y)) | pick_slot_pad[pick_at];
}

#if COLO_XD
/* XD: the six are items 0x4AE to 0x4B3 of window 0xC6, from the last Pokemon to the first (X, Right, Down, Y, Up,
 * Left), and the bar's L and R items 0x3F9 and 0x3F8 */
enum { PICK_FIRST = 0x4AE, PICK_L = 0x3F9, PICK_R = 0x3F8, PICK_ICON = 28 };
static s32 vs_sprite(gptr window, gptr sprite, s32 after);


/* 1 when the sprite has been drawn here, 0 for the game to draw it; 2 when the game draws it and then asks again (after) */
s32 colo_prompt_sprite(gptr window, gptr sprite, s32 after)
{
    static const int slots[6] = {GLYPH_X, GLYPH_RIGHT, GLYPH_DOWN, GLYPH_Y, GLYPH_UP, GLYPH_LEFT};
    static int busy;   /* (a picture drawn here goes through winSpriteDrawTexture as a copy of the sprite, which asks again) */
    if (busy || !window || !sprite) return 0;
    s32 r = 0;
    busy = 1;
    if (rd32(window + 4) != PICK_WINDOW) r = vs_sprite(window, sprite, after);
    else {
        s32 item = (s16)rd16(sprite + 6);
        int glyph = item >= PICK_FIRST && item < PICK_FIRST + 6 ? slots[item - PICK_FIRST] : item == PICK_L ? GLYPH_L : item == PICK_R ? GLYPH_R : -1;
        int cursor = colo_pick_cursor_at() >= 0;
        if (cursor && item >= PICK_FIRST && item < PICK_FIRST + 6) {
            /* (the items go from the last Pokemon to the first) */
            if (PICK_FIRST + 5 - item != pick_at) { busy = 0; return 1; }
            glyph = GLYPH_A;
        }
        if (cursor && item == PICK_L) glyph = GLYPH_B;
        /* with the cursor, the game's own pictures (a GameCube controller's) do too */
        gptr tex = glyph >= 0 && (cursor || pick_prompts()) ? prompt_texture(glyph) : 0;
        if (tex) {
            s32 x = (s16)rd16(sprite + 0x50), y = (s16)rd16(sprite + 0x52), w = (s16)rd16(sprite + 0x54), h = (s16)rd16(sprite + 0x56);
            w = w < 0 ? -w : w; h = h < 0 ? -h : h;
            draw_window = window; draw_sprite = sprite;
            draw_texture(tex, x + w / 2 - PICK_ICON / 2, y + h / 2 - PICK_ICON / 2, PICK_ICON, rd8(sprite + 0x67));
            r = 1;
        }
    }
    busy = 0;
    return r;
}
#else
enum { PICK_FIRST = 0xB7A, PICK_BAR = 0xBEF, PICK_ICON = 28 };
/* L and R in the bar's art, from the bar's corner: their centres */
enum { BAR_L_X = 88, BAR_R_X = 200, BAR_LR_Y = 149 };

/* 1 when the sprite has been drawn here, 0 for the game to draw it; 2 when the game draws it and then asks again (after) */
s32 colo_prompt_sprite(gptr window, gptr sprite, s32 after)
{
    /* the first player's six, in the screen's order: Left, Up, Y, Down, Right, X */
    static const int slots[6] = {GLYPH_LEFT, GLYPH_UP, GLYPH_Y, GLYPH_DOWN, GLYPH_RIGHT, GLYPH_X};
    if (!window || !sprite || rd32(window + 4) != PICK_WINDOW) return 0;
    s32 item = (s16)rd16(sprite + 6);
    if ((item < PICK_FIRST || item >= PICK_FIRST + 6) && item != PICK_BAR) return 0;
    int cursor = colo_pick_cursor_at() >= 0;
    if (cursor && item != PICK_BAR && item - PICK_FIRST != pick_at) return 1;   /* (the cursor's A only) */
    if (!cursor && !pick_prompts()) return 0;
    u32 alpha = rd8(sprite + 0x67) * rd8(window + 0x8B) / 255;
    s32 x = (s16)rd16(sprite + 0x50), y = (s16)rd16(sprite + 0x52), w = (s16)rd16(sprite + 0x54), h = (s16)rd16(sprite + 0x56);
    if (item == PICK_BAR) {
        if (!after) return 2;
        gptr l = prompt_texture(cursor ? GLYPH_B : GLYPH_L), r = prompt_texture(GLYPH_R);
        if (l) draw_texture(l, x + BAR_L_X - PICK_ICON / 2, y + BAR_LR_Y - PICK_ICON / 2, PICK_ICON, alpha);
        if (r) draw_texture(r, x + BAR_R_X - PICK_ICON / 2, y + BAR_LR_Y - PICK_ICON / 2, PICK_ICON, alpha);
        return 0;
    }
    gptr tex = prompt_texture(cursor ? GLYPH_A : slots[item - PICK_FIRST]);
    if (!tex) return 0;
    draw_texture(tex, x + w / 2 - PICK_ICON / 2, y + h / 2 - PICK_ICON / 2, PICK_ICON, alpha);
    return 1;
}
#endif

#if COLO_XD
/* ---- XD's VS MODE Quick Battle (fight kinds 10 and 0x11) picks moves on a panel of its own, 0x9E (0xA1 for the
 * second player), with no command menu or cursor: the C-stick picks a move, up, right, down and left for the first to
 * the fourth, and the panel shows those four directions as yellow arrows beside them (items 0x165 to 0x168; 0x19A to
 * 0x19D on 0xA1). X held shows the Pokemon list, R with the C-stick a move's details (0x114, 0x115).
 * With Quick moves on, Z there turns quick buttons on (series-xd 211, colo_quick_moves_vs), as it opens Colosseum's
 * quick move window: A, B, X and Y then count as the C-stick's directions for the first to the fourth move (picking
 * it, or with R held its details), and X no longer opens the list; Z again turns them off. The panel shows the buttons
 * in place of the arrows while they're on, and Z's own button after its P1 (P2) tab, as the command menu shows it
 * after FIGHT, whenever Quick moves are on and there are button pictures to show (and in the move details, the move's
 * button in place of its arrow). Each time the panel opens, the
 * buttons start off, as Colosseum's moves start from the command menu. */
enum { VS_MENU = 0x9E, VS_MENU2 = 0xA1, VS_TAB = 0x13C, VS_ARROW = 0x165, VS_SECOND = 0x35, /* 0xA1's items: 0x9E's + 0x35 */
       VS_ICON = 24, VS_HINT = 26, VS_HINT_AFTER = 2, VS_TAB_CY = 12 };   /* (the tab's pill is its top 25 or so) */
enum { VS_DETAILS = 0x114, VS_DETAILS2 = 0x115, VS_DETAILS_ARROW = 0x253, VS_DETAILS_SECOND = 0x16 };
static s32 details_sprite(gptr window, gptr sprite);
static int vs_quick[2];
static u32 vs_seen[2], vs_result[2];

/* The panel's keys this frame (menuFightButtonIwaza1p, for window id): the C-stick directions the face buttons give
 * (pressed in bits 0-3, held in 8-11), and 0x10000 when they are quick buttons (X picks, not the list) */
u32 colo_quick_moves_vs(s32 id, u32 trigger, u32 press)
{
    extern void menuPlaySe(s32 id, s32 event);
    static const u16 keys[4] = {KEY_A, KEY_B, KEY_X, KEY_Y};
    static const u16 dirs[4] = {1, 8, 2, 4};   /* the C-stick's up, right, down and left, as the panel reads them */
    {   /* Mega Evolution's switch: L here (R with the C-stick is a move's details), once a frame */
        static u32 mega_seen[2];
        int s = id == VS_MENU2;
        if ((trigger & KEY_L) && mega_seen[s] != daemon_frames) {
            gptr w = windowSearchID((u32)id), work = w ? windowGetAllocPtr(w) : 0, out = work ? rd32(work + 0x40) : 0;
            special_toggle(out, id, "quick battle ");
        }
        mega_seen[s] = daemon_frames;
    }
    if (!colo_quick_moves_enabled()) return 0;
    int side = id == VS_MENU2;
    if (vs_seen[side] == daemon_frames) return vs_result[side];   /* (once a frame: the panel's button can run twice) */
    if (vs_seen[side] + 1 != daemon_frames) vs_quick[side] = 0;   /* just opened */
    vs_seen[side] = daemon_frames;
    if (trigger & KEY_Z) {
        vs_quick[side] = !vs_quick[side];
        menuPlaySe(id, 1);
        if (getenv("COLO_QUICK_MOVES_LOG")) colo_log("quick moves: quick battle buttons %s\n", vs_quick[side] ? "on" : "off");
    }
    u32 r = 0;
    if (vs_quick[side]) {
        r = 0x10000;
        for (int i = 0; i < 4; i++) {
            if (trigger & keys[i]) {
                r |= dirs[i];
                if (getenv("COLO_QUICK_MOVES_LOG")) colo_log("quick moves: quick battle move %d\n", i + 1);
            }
            if (press & keys[i]) r |= (u32)dirs[i] << 8;
        }
    }
    return vs_result[side] = r;
}

/* the panel's sprites, for colo_prompt_sprite */
static s32 vs_sprite(gptr window, gptr sprite, s32 after)
{
    u32 id = rd32(window + 4);
    {   /* Mega Evolution's switch after the tab (and Z's button there), where the Pokemon can Mega Evolve */
        extern void colo_mega_pill_at(gptr window, gptr sprite, gptr out, s32 x, s32 y);
        int s = id == VS_MENU2;
        s32 tab = (s16)rd16(sprite + 6) - (s ? VS_SECOND : 0);
        if ((id == VS_MENU || id == VS_MENU2) && tab == VS_TAB) {
            if (!after) return 2;
            gptr work = windowGetAllocPtr(window), out = work ? rd32(work + 0x40) : 0;
            s32 x = (s16)rd16(sprite + 0x50), y = (s16)rd16(sprite + 0x52), w = (s16)rd16(sprite + 0x54);
            w = w < 0 ? -w : w;
            int z = colo_quick_moves_enabled() && GXPC_ButtonPrompt(0, NULL) && prompt_texture(4);
            if (z) { draw_window = window; draw_sprite = sprite; draw_texture(prompt_texture(4), x + w + VS_HINT_AFTER, y + VS_TAB_CY - VS_HINT / 2, VS_HINT, rd8(sprite + 0x67)); }
            colo_mega_pill_at(window, sprite, out, x + w + VS_HINT_AFTER + (z ? VS_HINT + 4 : 0), y);
            return 0;
        }
    }
    if ((id != VS_MENU && id != VS_MENU2 && id != VS_DETAILS && id != VS_DETAILS2) || !colo_quick_moves_enabled() || !GXPC_ButtonPrompt(0, NULL))
        return 0;
    if (id == VS_DETAILS || id == VS_DETAILS2) return details_sprite(window, sprite);
    int side = id == VS_MENU2;
    s32 item = (s16)rd16(sprite + 6) - (side ? VS_SECOND : 0);
    s32 x = (s16)rd16(sprite + 0x50), y = (s16)rd16(sprite + 0x52), w = (s16)rd16(sprite + 0x54), h = (s16)rd16(sprite + 0x56);
    w = w < 0 ? -w : w; h = h < 0 ? -h : h;
    draw_window = window; draw_sprite = sprite;
    if (item == VS_TAB) {   /* Z's button after the tab */
        if (!after) return 2;
        gptr z = prompt_texture(4);
        if (z) draw_texture(z, x + w + VS_HINT_AFTER, y + VS_TAB_CY - VS_HINT / 2, VS_HINT, rd8(sprite + 0x67));
        return 0;
    }
    if (item < VS_ARROW || item >= VS_ARROW + 4 || !vs_quick[side] || vs_seen[side] + 1 < daemon_frames) return 0;
    gptr tex = prompt_texture(item - VS_ARROW);   /* A, B, X, Y for the first to the fourth */
    if (!tex) return 0;
    draw_texture(tex, x + w / 2 - VS_ICON / 2, y + h / 2 - VS_ICON / 2, VS_ICON, rd8(sprite + 0x67));
    return 1;
}

/* the move details' sprites (0x114, 0x115): its move's arrow (items 0x253 to 0x256, 0x269 to 0x26C on 0x115; the third
 * and fourth the other way round) as its button while the quick buttons are on */
static s32 details_sprite(gptr window, gptr sprite)
{
    static const int slots[4] = {0, 1, 3, 2};
    u32 id = rd32(window + 4);
    int side = id == VS_DETAILS2;
    s32 item = (s16)rd16(sprite + 6) - (side ? VS_DETAILS_SECOND : 0);
    if (item < VS_DETAILS_ARROW || item >= VS_DETAILS_ARROW + 4 || !vs_quick[side] || vs_seen[side] + 1 < daemon_frames) return 0;
    s32 x = (s16)rd16(sprite + 0x50), y = (s16)rd16(sprite + 0x52), w = (s16)rd16(sprite + 0x54), h = (s16)rd16(sprite + 0x56);
    w = w < 0 ? -w : w; h = h < 0 ? -h : h;
    draw_window = window; draw_sprite = sprite;
    gptr tex = prompt_texture(slots[item - VS_DETAILS_ARROW]);
    if (!tex) return 0;
    draw_texture(tex, x + w / 2 - VS_ICON / 2, y + h / 2 - VS_ICON / 2, VS_ICON, rd8(sprite + 0x67));
    return 1;
}
#endif

/* A button's picture (glyph: 0 A ... 6 R, as prompt_texture's) at x, y in a window item's units, as the controller in
 * use shows it, for the other files that draw on the battle menus (host/movecategory.c's Mega Evolution switch).
 * 0 when there are no pictures to show. */
int colo_menu_button(gptr window, gptr sprite, int glyph, s32 x, s32 y, s32 size, u32 alpha)
{
    gptr tex = GXPC_ButtonPrompt(0, NULL) ? prompt_texture(glyph) : 0;
    if (!tex) return 0;
#if COLO_XD
    draw_window = window; draw_sprite = sprite;
#else
    (void)window; (void)sprite;
#endif
    draw_texture(tex, x, y, size, alpha);
    return 1;
}
/* whether colo_menu_button has a picture of the glyph to draw */
int colo_menu_button_shown(int glyph) { return GXPC_ButtonPrompt(0, NULL) && prompt_texture(glyph); }
