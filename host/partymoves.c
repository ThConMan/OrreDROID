/* Remember Moves is a field Party page. It runs on the field menu thread
 * while the original party windows (and their portraits) stay loaded. */
#include "partymoves.h"
#include <stdio.h>
extern void menuSetDisp(u32, u8);
extern gptr windowGetKeyInfo(void);
extern float GXPC_GetWidescreen(void);
extern u32 pokemonGetTokuseiDataId(gptr);
extern gptr pokemonTokuseiDataBiosGetPtr(u32);
extern u32 pokemonTokuseiDataBiosGetName(gptr);
extern gptr itemDataBiosGetPtr(u32);
extern u32 itemDataBiosGetName(gptr);
extern u8 pokemonWazaGetMaxPP(gptr, u16);
#if COLO_XD
extern void GSthreadSwitch(void);
#define _threadSwitch GSthreadSwitch
extern void menuSubDrawCursorBack(s32, s32, s32, s32, s32, u8, u8);
#else
extern void _threadSwitch(void);
extern void gfxSetBlendMode(s32, s32, s32);
#endif
extern s32 menuCloseSync(s32, u8);
extern gptr windowSearchID(u32);
extern u32 GSmsgGetRect(u32);
extern gptr GSmsgGetGSchar(u32);
extern u8 pokemonCheckValid(gptr);
extern u8 pokemonBiosGetTamagoFlag(gptr);
extern u16 pokemonBiosGetDarkpokemonDataId(gptr);
extern gptr pokemonBiosGetNicknamePtr(gptr);
extern gptr colo_pokemon_display_name(gptr, gptr);
extern u32 pokemonGetStatus(gptr, u32, u32, u32);
extern void pokemonWazaCreate(gptr, u32, u32);
extern u32 wazaGetStatus(gptr, u32, u32, u32);
extern u32 colo_move_category_shown(u32);
extern u32 colo_move_category(u32, u32);
#if COLO_XD
extern u8 darkPokemonBiosGetReliveFlag(u16);
extern void menuSubDrawNormalWindow2(s32, s32, s32, s32, s32, u8);
extern s32 GSmsgPrintFit(s32, s32, s32, s16, u32, u32);
extern void windowDrawSprite(s16, s16, gptr, u16, u32, s32);
extern u16 zokuseiBiosGetSpriteID(u16);
#else
extern u8 darkPokemonCheckFlag14(u16);
extern void fn_8001E644(s32, s32, s32, s32, u8);
extern s32 GSmsgPrintFit(s32, s32, s16, u32, u32);
extern void windowDrawSprite(s16, s16, gptr, u16, u32);
extern u16 fn_8010C46C(u16);
#endif

enum {
    FIRST = COLO_XD ? 0x46 : 0x63, ACTIONS = COLO_XD ? 0x4F : 0x6B,
    VISIBLE = 5, GROUP = 0x7D4, ROOM = 180,
    ST_MOVE = 0x7F, ST_PP = 0x80, ST_BOOST = 0x81,
    UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, ACCEPT = 16, CANCEL = 32,
    LIST = 0, SLOT, CONFIRM,
    ROW = 34, LIST_Y = 72, SLOT_Y = 275, SLOT_ROW = 33, FOOT_Y = 417
};
enum {
    REMEMBER = 1, CURRENT, CATEGORY, POWER, ACCURACY, ABILITY, ITEM, EMPTY, NONE,
    YES, NO, BACK, CHOOSE, FORGET, LEARN, NO_MOVES, HP, ATK, DEF, SPA, SPD, SPE,
    NICK, LV, STATS, RANGE = STATS + 6, QUESTION, WARNING, NOTE,
    KIND, POW, ACC, LEVEL, PP, SLOT_PP = PP + VISIBLE, MESSAGES = SLOT_PP + 3
};
#define MSG(k) (((u32)GROUP << 20) | (k))

typedef struct {
    u16 id;
    u8 level, pp, boosted, restorable;
} Move;
typedef struct {
    Move slots[4], choices[PARTY_LEVEL_MAX];
    int nslots, count;
} Moveset;
static struct {
    gptr pokemon;
    Moveset set;
    int stage, choice, first, slot, no, blocked, notice;
    u32 species, ability, sex, item;
    u8 types[2];
} page;
static gptr group;

int colo_party_moves_active(void) { return page.pokemon != 0; }

static int shadow(gptr p)
{
    u16 dark = pokemonBiosGetDarkpokemonDataId(p);
#if COLO_XD
    return dark && !darkPokemonBiosGetReliveFlag(dark);
#else
    return dark && !darkPokemonCheckFlag14(dark);
#endif
}

static void load(gptr p, Moveset* set)
{
    memset(set, 0, sizeof *set);
    for (int i = 0; i < 4; i++) {
        Move* m = &set->slots[i];
        m->id = (u16)pokemonGetStatus(p, 0, ST_MOVE, i);
        set->nslots++;
        if (!m->id) break;   /* Only offer the first empty slot. */
        m->pp = (u8)pokemonGetStatus(p, 0, ST_PP, i);
        m->boosted = (u8)pokemonGetStatus(p, 0, ST_BOOST, i);
    }
    u16 ids[PARTY_LEVEL_MAX];
    u8 levels[PARTY_LEVEL_MAX];
    u32 n = colo_level_moves(p, ids, levels);
    for (u32 i = 0; i < n; i++) {
        int k = 0;
        while (k < 4 && set->slots[k].id != ids[i]) k++;
        if (k < 4) { set->slots[k].restorable = 1; continue; }
        Move* m = &set->choices[set->count++];
        m->id = ids[i];
        m->level = levels[i];
        m->pp = (u8)wazaGetStatus(0, m->id, 2, 0);
    }
}

static u32 name(u16 id) { return id ? wazaGetStatus(0, id, 1, 0) : MSG(EMPTY); }

/* Keep names in their original GSchar encoding. Only the surrounding
 * instructions and numbers are supplied here, in the Party menu's font. */
static gptr text_at(int key)
{
    return group + 16 + MESSAGES * 8 + (key - 1) * ROOM;
}

static void message(int key, const char* format, gptr first, gptr second)
{
    gptr out = text_at(key), end = out + ROOM - 2;
    for (; *format && out < end; format++) {
        if (*format == '@') {
            gptr src = first;
            first = second;
            while (src && out < end && rd16(src) && rd16(src) != 0xFFFF) {
                wr16(out, rd16(src));
                src += 2;
                out += 2;
            }
        } else {
            wr16(out, (u8)*format);
            out += 2;
        }
    }
    wr16(out, 0);
}

static int attach(void)
{
    gptr system = rd32(COLO_XD ? 0x804E8348u : 0x80478B08u);
    gptr first = system ? rd32(system + (COLO_XD ? 4 : 8)) : 0;
    if (!first) return 0;
    if (!group) {
        const int size = 16 + MESSAGES * (8 + ROOM);
        group = colo_low_alloc(size);
        if (!group) return 0;
        memset(G(group), 0, size);
        wr16(group, GROUP);
        wr16(group + 4, MESSAGES);
        for (int i = 1; i <= MESSAGES; i++) {
            wr32(group + 8 + 8*i, i);
            wr32(group + 12 + 8*i, text_at(i) - group);
        }
        static const char* labels[] = {
            "", "REMEMBER MOVES", "CURRENT MOVES", "Category", "Power", "Accuracy",
            "Ability", "Held item", "Empty slot", "---", "YES", "NO", "B  Back",
            "A  Choose move", "A  Replace move", "A  Learn move", "No other moves at this level.",
            "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed"
        };
        for (u32 i = 1; i <= SPE; i++) message(i, labels[i], 0, 0);
    }
    return colo_msg_group_join(first, group, COLO_XD ? 0x3AA3 : 0x2B0F, 0);
}

static void number(int key, const char* fmt, int value, int max)
{
    char buf[48];
    snprintf(buf, sizeof buf, fmt, value, max);
    message(key, buf, 0, 0);
}

static void status(gptr p)
{
    page.species = (u16)pokemonGetStatus(p, 0, 0x6E, 0);
    page.sex = (u8)pokemonGetStatus(p, 0, 0xBA, 0);
    for (int i = 0; i < 2; i++) page.types[i] = (u8)pokemonGetStatus(0, page.species, 0x16, i);
    message(NICK, "@", colo_pokemon_display_name(p, pokemonBiosGetNicknamePtr(p)), 0);
    number(LV, "Lv%d", (u8)pokemonGetStatus(p, 0, 0x7A, 0), 0);
    number(STATS, "%d/%d", (u16)pokemonGetStatus(p, 0, 0x83, 0), (u16)pokemonGetStatus(p, 0, 0x87, 0));
    for (int i = 1; i < 6; i++)
        number(STATS+i, "%d", (u16)pokemonGetStatus(p, 0, 0x87+i, 0), 0);
    gptr data = pokemonTokuseiDataBiosGetPtr(pokemonGetTokuseiDataId(p));
    page.ability = data ? pokemonTokuseiDataBiosGetName(data) : 0;
    u16 item = (u16)pokemonGetStatus(p, 0, 0x82, 0);
    data = item ? itemDataBiosGetPtr(item) : 0;
    page.item = data ? itemDataBiosGetName(data) : 0;
}

static void refresh(void)
{
    load(page.pokemon, &page.set);
    page.stage = LIST;
    page.slot = page.set.slots[page.set.nslots-1].id ? 0 : page.set.nslots-1;
    if (page.choice >= page.set.count) page.choice = page.set.count ? page.set.count - 1 : 0;
    if (page.first + VISIBLE > page.set.count)
        page.first = page.set.count > VISIBLE ? page.set.count - VISIBLE : 0;
    for (int i = 0; i < 4; i++) {
        Move* m = &page.set.slots[i];
        if (m->id) number(SLOT_PP+i, "%d/%d", m->pp, pokemonWazaGetMaxPP(page.pokemon, i));
    }
}

/* The list scrolls under the cursor. Descriptions, names and type badges
 * use the active game tables, including the player's packs. */
static void focus(int at)
{
    if (!page.set.count) return;
    page.choice = (at + page.set.count) % page.set.count;
    if (page.choice < page.first) page.first = page.choice;
    if (page.choice >= page.first + VISIBLE) page.first = page.choice - VISIBLE + 1;
    number(RANGE, "%d/%d", page.choice+1, page.set.count);
    for (int i = 0; i < VISIBLE && i+page.first < page.set.count; i++) {
        int pp = page.set.choices[i+page.first].pp;
        number(PP+i, "%d/%d", pp, pp);
    }
    const Move* m = &page.set.choices[page.choice];
    number(LEVEL, "Lv%d", m->level, 0);
    int power = (s16)wazaGetStatus(0, m->id, 7, 0);
    int accuracy = (u8)wazaGetStatus(0, m->id, 6, 0);
    u32 cat = colo_move_category_shown(m->id);
    if (!cat) cat = power ? colo_move_category(m->id, wazaGetStatus(0, m->id, 3, 0)) : 3;
    message(KIND, cat == 1 ? "Physical" : cat == 2 ? "Special" : "Status", 0, 0);
    number(POW, power > 1 ? "%d" : "---", power, 0);
    number(ACC, accuracy ? "%d%%" : "---", accuracy, 0);
}

static void confirm(void)
{
    const Move* old = &page.set.slots[page.slot];
    gptr next = GSmsgGetGSchar(name(page.set.choices[page.choice].id));
    if (old->id) message(QUESTION, "Replace @ with @?", GSmsgGetGSchar(name(old->id)), next);
    else message(QUESTION, "Learn @?", next, 0);
    const char* warning = "";
    if (old->id && !old->restorable)
        warning = old->boosted ? "Can't relearn it here. PP boosts will be lost." :
                                 "You can't relearn the old move here.";
    else if (old->boosted) warning = "The old move's PP boosts will be lost.";
    message(WARNING, warning, 0, 0);
    page.no = 0;
    page.stage = CONFIRM;
}

static int apply(void)
{
    gptr p = page.pokemon;
    int i = page.slot;
    u16 next = page.set.choices[page.choice].id, old = page.set.slots[i].id;
    if (!pokemonCheckValid(p) || pokemonBiosGetTamagoFlag(p) || shadow(p)) return 0;
    Moveset live;
    load(p, &live);
    if (i >= live.nslots || live.slots[i].id != old || page.choice >= live.count ||
        live.choices[page.choice].id != next) return 0;
    pokemonWazaCreate(p, i, next);
    refresh();
    if (page.set.slots[i].id != next) return 0;
    focus(page.choice);
    message(NOTE, "Learned @!", GSmsgGetGSchar(name(next)), 0);
    page.notice = 1;
    colo_log("party moves: slot %d, move %u -> %u, PP %u\n", i+1, old, next, page.set.slots[i].pp);
    return 1;
}

typedef struct { int left, right, width; } Layout;
static Layout layout(void)
{
    int extra = (int)(320 * (GXPC_GetWidescreen()-1));
    if (extra > 106) extra = 106;
    if (extra < 0) extra = 0;
    /* Keep the outer frame on screen at 4:3 and the list readable up to 16:9. */
    int margin = COLO_XD ? 28 : 22;
    int x = margin - extra;
    return (Layout){x, 320+margin, 320-margin-x};
}

static int mouse(void)
{
    int x, y, button = GXPC_GameClick(&x, &y);
    if (!button) return 0;
    if (button == 2) return CANCEL;
    if (page.stage == CONFIRM) {
        if (button != 1 || y < 248 || y >= 295 || x < 185 || x > 455) return 0;
        page.no = x >= 320;
        return ACCEPT;
    }
    if (page.blocked || !page.set.count) return button == 1 ? CANCEL : 0;
    Layout l = layout();
    if (button == 3 || button == 4) return button == 3 ? UP : DOWN;
    if (y >= FOOT_Y-8 && y <= 455) {
        if (x >= l.right) return CANCEL;
        if (x >= l.left && x < l.left+l.width) return ACCEPT;
    }
    if (x >= l.left && x < l.left+l.width && y >= LIST_Y && y < LIST_Y+ROW*VISIBLE) {
        int at = page.first + (y-LIST_Y)/ROW;
        if (at >= page.set.count) return 0;
        focus(at);
        page.stage = LIST;
        return ACCEPT;
    }
    if (page.stage == SLOT && x >= l.right && x < l.right+l.width &&
        y >= SLOT_Y && y < SLOT_Y+SLOT_ROW*page.set.nslots) {
        page.slot = (y-SLOT_Y)/SLOT_ROW;
        return ACCEPT;
    }
    return 0;
}

static int input(int key)
{
    page.notice = 0;
    if (key & CANCEL) {
        if (page.stage == LIST) return 0;
        page.stage--;
    } else if (page.blocked || !page.set.count) return !(key & ACCEPT);
    else if (page.stage == CONFIRM) {
        if (key & ACCEPT) {
            if (!page.no) return apply();
            page.stage = SLOT;
        } else if (key & (LEFT|RIGHT|UP|DOWN)) page.no ^= 1;
    } else if (page.stage == LIST) {
        if (key & (ACCEPT|RIGHT)) page.stage = SLOT;
        else if (key & (UP|DOWN)) focus(page.choice + (key & UP ? -1 : 1));
    } else {
        if (key & ACCEPT) confirm();
        else if (key & LEFT) page.stage = LIST;
        else if (key & (UP|DOWN)) page.slot = (page.slot + (key & UP ? -1 : 1) + page.set.nslots) % page.set.nslots;
    }
    return 1;
}

void colo_party_moves(gptr p)
{
    if (!p || !pokemonCheckValid(p) || pokemonBiosGetTamagoFlag(p) || !attach() || page.pokemon) return;
    menuCloseSync(ACTIONS, 1);
    memset(&page, 0, sizeof page);
    page.pokemon = p;
    page.blocked = shadow(p);
    status(p);
    refresh();
    focus(0);
    if (page.blocked) message(NOTE, "Purify @ first.", text_at(NICK), 0);
    /* The field Party uses a parent window and six child panels. Preserve
     * which ones were visible instead of rebuilding the party on return. */
    u32 shown = 0;
    for (int i = 0; i < 7; i++) {
        gptr w = windowSearchID(FIRST+i);
        if (w && (rd8(w) & 2)) { shown |= 1u << i; menuSetDisp(FIRST+i, 0); }
    }
    GXPC_GamePointer(1);
    while (!colo_quit) {
        _threadSwitch();
        gptr info = windowGetKeyInfo();
        int key = mouse();
        if (!key && info) key = (rd16(info+4) & (ACCEPT|CANCEL)) | (rd16(info+6) & (UP|DOWN|LEFT|RIGHT));
        if (!key) continue;
        int event = key & CANCEL ? 3 : key & ACCEPT ? 2 : 1;
        colo_party_sound(event);
        if (!input(key)) break;
    }
    GXPC_GamePointer(0);
    page.pokemon = 0;
    for (int i = 0; i < 7; i++) if (shown & (1u << i)) menuSetDisp(FIRST+i, 1);
}

/* Native menu layer, in the same logical coordinates as the field Party. */
#define WHITE 0xFFFFFFFFu
#define GOLD  0xFFDF60FFu
#define FAINT 0xBFD6DEFFu
#define RULE  0xDCF5FF70u
#define RECT colo_party_rect
static void panel(int x, int y, int w, int h)
{
#if COLO_XD
    menuSubDrawNormalWindow2(7, x, y, w, h, 255);
#else
    fn_8001E644(x, y, w, h, 255);
#endif
}

static void text(int x, int y, int width, u32 color, u32 key)
{
    if (!key || width <= 0) return;
#if COLO_XD
    GSmsgPrintFit(7, x, y, width, color, key);
#else
    GSmsgPrintFit(x, y, width, color, key);
#endif
}

static void align(int x, int y, int width, u32 color, u32 key, int centre)
{
    int gap = width - (int)(GSmsgGetRect(key) >> 16);
    if (gap > 0) x += centre ? gap/2 : gap;
    text(x, y, width, color, key);
}

static void badge(int x, int y, u8 type)
{
#if COLO_XD
    windowDrawSprite(x, y, 0, zokuseiBiosGetSpriteID(type), 0, 7);
#else
    windowDrawSprite(x, y, 0, fn_8010C46C(type), 0);
#endif
}

static void cursor(int x, int y, int w)
{
#if COLO_XD
    menuSubDrawCursorBack(7, x, y+2, w, 30, 255, 0);
    windowDrawSprite(x+5, y+8, 0, 0xC2, 0, 7);
#else
    RECT(x, y+2, w, 30, 0xFFC54B38u);
    RECT(x, y+2, w, 1, 0xFFE99AB0u);
    RECT(x, y+31, w, 1, 0xFFE99AB0u);
    windowDrawSprite(x+30, y+7, 0, 0x157, 0);
#endif
}

static void move_row(int x, int y, int w, const Move* m, int pp, int selected, int pinned)
{
    if (selected) cursor(x, y, w);
    else if (pinned) RECT(x, y+2, w, 30, 0xFFDF6048u);
    if (!m->id) {
        text(x+32, y+7, w-36, FAINT, MSG(EMPTY));
        return;
    }
    int column = w > 300 ? 68 : 49;
    int first = COLO_XD ? 25 : 30;
    int start = first + (COLO_XD ? 81 : 85);
    badge(x+first, y+8, (u8)wazaGetStatus(0, m->id, 3, 0));
    text(x+start, y+7, w-start-14-column, selected || pinned ? GOLD : WHITE, name(m->id));
    align(x+w-column-6, y+7, column, WHITE, MSG(pp), 0);
}

static void remember(Layout l)
{
    int x = l.left, w = l.width, count = page.set.count;
    text(x+5, 37, w-78, GOLD, MSG(REMEMBER));
    RECT(x+4, 63, w-8, 1, RULE);
    if (!count || page.blocked) {
        align(x, 210, w, WHITE, MSG(page.blocked ? NOTE : NO_MOVES), 1);
        return;
    }
    align(x+w-70, 37, 65, FAINT, MSG(RANGE), 0);
    for (int j = 0; j < VISIBLE && page.first+j < count; j++) {
        int i = page.first+j;
        int focus = i == page.choice;
        move_row(x, LIST_Y+j*ROW, count > VISIBLE ? w-10 : w, &page.set.choices[i], PP+j,
                 focus && page.stage == LIST, focus);
    }
    if (count > VISIBLE) {
        int h = ROW*VISIBLE-8;
        int thumb = h*VISIBLE/count;
        RECT(x+w-5, LIST_Y+4, 4, h, RULE);
        RECT(x+w-6, LIST_Y+4+(h-thumb)*page.first/(count-VISIBLE), 6, thumb, GOLD);
    }
    RECT(x+4, 249, w-8, 1, RULE);
    const Move* m = &page.set.choices[page.choice];
    text(x+6, 256, w-12, WHITE, wazaGetStatus(0, m->id, 34, 0));
    RECT(x+4, 327, w-8, 1, RULE);
    for (int i = 0; i < 3; i++) {
        int left = x+i*w/3, cw = w/3;
        if (i) RECT(left, 339, 1, 51, RULE);
        align(left+5, 340, cw-10, FAINT, MSG(CATEGORY+i), 1);
        align(left+5, 367, cw-10, WHITE, MSG(KIND+i), 1);
    }
    text(x+5, FOOT_Y, w-85, GOLD, MSG(page.stage == LIST ? CHOOSE : page.set.slots[page.slot].id ? FORGET : LEARN));
    align(x+w-78, FOOT_Y, 72, FAINT, MSG(LEVEL), 0);
}

static void summary(Layout l)
{
    int x = l.right, w = l.width;
    RECT(x+3, 33, 64, 64, RULE);
    RECT(x+4, 34, 62, 62, 0x07141CFFu);
    colo_party_face(page.pokemon, x+4, 34, 62);
    int title = x+76;
    int width = w-76-90;
    text(title, 39, width, WHITE, MSG(NICK));
    if (page.sex < 2) {
        int size = GSmsgGetRect(MSG(NICK)) >> 16;
        text(title+(size < width ? size : width)+3, 39, 18,
             page.sex ? 0xFF829DFFu : 0x72C6FFFFu, (COLO_XD ? 0x9C5 : 0xD67)+page.sex);
    }
    align(x+w-67, 39, 62, GOLD, MSG(LV), 0);
    badge(title, 71, page.types[0]);
    if (page.types[0] != page.types[1]) badge(title+84, 71, page.types[1]);
    RECT(x+4, 102, w-8, 1, RULE);
    RECT(x+w/2, 111, 1, 73, RULE);
    for (int i = 0; i < 6; i++) {
        int left = x+4+(i/3)*(w/2+6), y = 112+(i%3)*26;
        int span = w/2-16, number = i == 0 ? span-32 : 45;
        text(left, y, span-number-4, FAINT, MSG(HP+i));
        align(left+span-number, y, number, WHITE, MSG(STATS+i), 0);
    }
    RECT(x+4, 191, w-8, 1, RULE);
    text(x+5, 199, 107, FAINT, MSG(ABILITY));
    align(x+115, 199, w-122, WHITE, page.ability ? page.ability : MSG(NONE), 0);
    text(x+5, 224, 107, FAINT, MSG(ITEM));
    align(x+115, 224, w-122, WHITE, page.item ? page.item : MSG(NONE), 0);
    RECT(x+4, 249, w-8, 1, RULE);
    text(x+5, 252, w-10, page.stage == LIST ? FAINT : GOLD, MSG(CURRENT));
    for (int i = 0; i < 4; i++)
        move_row(x, SLOT_Y+SLOT_ROW*i, w, &page.set.slots[i], SLOT_PP+i, page.stage != LIST && i == page.slot, 0);
    if (page.notice) text(x+5, FOOT_Y, w-110, GOLD, MSG(NOTE));
    align(x+w-87, FOOT_Y, 82, WHITE, MSG(BACK), 0);
}

void colo_party_moves_draw(void)
{
    Layout l = layout();
#if !COLO_XD
    gfxSetBlendMode(1, 6, 7);
#endif
    RECT(-800, 0, 2240, 480, 0x061520A0u);
    panel(l.left, 32, l.width, 413);
    panel(l.right, 32, l.width, 413);
    RECT(l.left+5, 409, l.width-10, 1, RULE);
    RECT(l.right+5, 409, l.width-10, 1, RULE);
    remember(l);
    summary(l);
    if (page.stage == CONFIRM) {
        RECT(-800, 0, 2240, 480, 0x00000098u);
        panel(65, 185, 510, 107);
        align(73, 191, 494, WHITE, MSG(QUESTION), 1);
        if (rd16(text_at(WARNING))) align(73, 222, 494, GOLD, MSG(WARNING), 1);
        cursor(page.no ? 328 : 192, 252, 119);
        align(205, 259, 102, WHITE, MSG(YES), 1);
        align(341, 259, 102, WHITE, MSG(NO), 1);
    }
}
