/* Colosseum's test aids (linked with --wrap); the scripted input both games share is host/testpad.c. */
#include "colo.h"
#include "autosave.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
extern u32 colo_test_reads;
#define reads colo_test_reads

/* every menu window the game opens (menuOpenCustom -> windowOpen) */
extern gptr __real_windowOpen(gptr cursor, s32 id, s32 parent, u32 flags, s32 argc, gptr args);
gptr __wrap_windowOpen(gptr cursor, s32 id, s32 parent, u32 flags, s32 argc, gptr args)
{
    { extern void colo_test_window_opened(u32 id); colo_test_window_opened((u32)id); }
    { extern void colo_save_anywhere_window(u32 id, int opened, s32 value); colo_save_anywhere_window((u32)id, 1, 0); }
    if (getenv("COLO_DEBUG_MENU")) { extern u32 VIGetRetraceCount(void); colo_log("windowOpen(0x%x) @%u\n", id, reads); }
    return __real_windowOpen(cursor, id, parent, flags, argc, args);
}
/* Test aids around floors and the save menu (linked with --wrap). */
u32 __real_fn_801D0748(u32 a, u32 b, u32 c);
u32 __wrap_fn_801D0748(u32 a, u32 b, u32 c)
{
    if (getenv("COLO_SKIP_MEMCARD")) { colo_log("save menu skipped: new game\n"); return 0; }
    extern void colo_save_anywhere_card(u32 task, int after);
    extern void colo_pc_boxes_card(u32 task, int after);
    extern void colo_shadowtrade_card(u32 task, int after, u32 result);
    extern void colo_form_rows_card(u32 task, int after);
    extern void colo_card_load_begin(void), colo_card_load_end(void);   /* host/card.c: the save to load may be an auto save */
    colo_autosave_card(a, 0, 0);
    if (a == 1 || a == 2) colo_card_load_begin();
    { extern void colo_items_pocket_card(int after); colo_items_pocket_card(0); }   /* the Items pocket into the save (host/itemspocket.c) */
    colo_shadowtrade_card(a, 0, 0);
    colo_save_anywhere_card(a, 0);
    colo_form_rows_card(a, 0);   /* (forms as a save keeps them, before boxes 4 to 32 are put by: host/formids.c) */
    colo_pc_boxes_card(a, 0);
    u32 r = __real_fn_801D0748(a, b, c);
    colo_pc_boxes_card(a, 1);
    colo_form_rows_card(a, 1);   /* (after boxes 4 to 32 are loaded, before Shadowtrade sends its picture of the save) */
    colo_save_anywhere_card(a, 1);
    { extern void colo_items_pocket_card(int after); colo_items_pocket_card(1); }   /* (a loaded save's pocket, before Shadowtrade's picture of it) */
    colo_shadowtrade_card(a, 1, r);
    if (a == 1 || a == 2) colo_card_load_end();
    colo_autosave_card(a, 1, (int)r);
    return r;
}
void __real_floorLink(u32 id, u32 b);
void __wrap_floorLink(u32 id, u32 b)
{
    extern u32 VIGetRetraceCount(void);
    colo_log("floorLink(0x%x, %u) @%u\n", id, b, VIGetRetraceCount());
    __real_floorLink(id, b);
}
void __real_floorRequestChange(u32 id);
void __wrap_floorRequestChange(u32 id)
{
    extern u32 VIGetRetraceCount(void);
    colo_log("floorRequestChange(0x%x) @%u\n", id, VIGetRetraceCount());
    { extern void colo_save_anywhere_floor(u32 floor); colo_save_anywhere_floor(id); }
    { extern void colo_netcoop_floor_request(u32 id); colo_netcoop_floor_request(id); }   /* online co-op: the other comes too */
    __real_floorRequestChange(id);
}
s32 __real_windowGetValue(u32 id);
s32 __wrap_windowGetValue(u32 id)
{
    s32 v = __real_windowGetValue(id);
    { extern void colo_save_anywhere_window(u32 id, int opened, s32 value); colo_save_anywhere_window(id, 0, v); }
    if (id == 0x11 && v == 1 && getenv("COLO_AUTO_YES")) v = 0;   /* test aid: answer YES to the start-a-new-story prompt */
    if (getenv("COLO_DEBUG_MENU")) { extern u32 VIGetRetraceCount(void); colo_log("windowGetValue(0x%x) = %d @%u\n", id, v, VIGetRetraceCount()); }
    return v;
}
u16 __real_fn_800F7BC4(s32 id);
u16 __wrap_fn_800F7BC4(s32 id)
{
    extern void colo_randomizer_sync(void);
    extern void colo_pokemon_packs_sync(void);
    colo_pokemon_packs_sync();
    colo_randomizer_sync();
    { extern void colo_items_pocket_sync(void); colo_items_pocket_sync(); }   /* (host/itemspocket.c) */
    { extern void colo_story_edits_sync(void); colo_story_edits_sync(); }   /* (host/storyedits.c, after the randomizer's) */
    u16 b = __real_fn_800F7BC4(id);
    { extern void colo_save_anywhere_trace(void); colo_save_anywhere_trace(); }   /* (a test aid of host/saveanywhere.c's) */
    if (reads > 1300) { extern void colo_randomizer_test_stamp(void); colo_randomizer_test_stamp(); }   /* (a test aid of host/randomizer.c's) */
    static u16 last;
    if (getenv("COLO_DEBUG_MENU") && b != last) { extern u32 VIGetRetraceCount(void); colo_log("buttons(%d) = %04x @%u\n", id, b, VIGetRetraceCount()); last = b; }
    /* test aid: COLO_TEST_BATTLE=read:encounter starts that battle once: fightStartEncount (0x8020DAD0) in a GS thread
     * of the floor; read:encounter:script starts it as a floor's script does, through its std call fieldStartEncount
     * (0x801CA5C4), so what the port does around fightStartEncount (host/coop.c) happens too; read:encounter:scriptfade
     * as a script that shows the field again itself after it does (its fade argument). A comma list starts each
     * in turn (read:encounter,read:encounter: a rematch) */
    static int battled;
    const char* tb = getenv("COLO_TEST_BATTLE");
    for (int i = 0; tb && i < battled; i++) { tb = strchr(tb, ','); if (tb) tb++; }
    if (tb && *tb && reads > (u32)atoi(tb)) {
        extern gptr GSthreadCreate(u32, gptr, u32, u32, u32, gptr);
        extern COLO_GAME_VA void GSthreadSetArgs(gptr, u32, ...);   /* the game's `...`: System V on Windows too */
        extern gptr floorGetCurrentContext(void);
        const char* c = strchr(tb, ':'), * next = strchr(tb, ',');
        u32 encounter = c ? (u32)strtoul(c + 1, NULL, 0) : 1;
        const char* sc = c ? strstr(c, ":script") : NULL;
        const int script = sc && (!next || sc < next), fade = script && !strncmp(sc, ":scriptfade", 11);
        battled++;
        gptr t = GSthreadCreate(1, floorGetCurrentContext(), 0x4000, 1, 1, script ? 0x801CA5C4u : 0x8020DAD0u);
        colo_log("test battle: encounter %u%s, thread %08x @%u\n", encounter, fade ? " (as a script that fades in itself starts it)" : script ? " (as a script starts it)" : "", t, reads);
        if (t && script) GSthreadSetArgs(t, 3, encounter, fade, 0);
        else if (t) GSthreadSetArgs(t, 1, encounter);
    }
    /* test aid: COLO_TEST_FLAGS=read:FLAG=1,FLAG=0,... sets or clears story flags (hex ids) once, as a script does
     * (std079_flagSetTrue, std078_flagSetFalse), e.g. 2400:A55=1,A53=0 for the Shadow Pokemon Lab's alarm */
    static int flagged;
    const char* tf = getenv("COLO_TEST_FLAGS");
    if (tf && !flagged && reads > (u32)atoi(tf)) {
        extern void std079_flagSetTrue(s32 id);
        extern void std078_flagSetFalse(s32 id);
        flagged = 1;
        for (const char* p = strchr(tf, ':'); p && *++p;) {
            char* end;
            const s32 id = (s32)strtol(p, &end, 16);
            const int on = *end == '=' ? atoi(end + 1) : 1;
            if (on) std079_flagSetTrue(id); else std078_flagSetFalse(id);
            colo_log("test flags: 0x%x = %d @%u\n", id, on, reads);
            p = strchr(end, ',');
        }
    }
    /* test aid: COLO_TEST_STORY=read:flag jumps to that point of the story once, with the game's own story jump
     * (fn_8018FE30: the story's flags up to that one, its items, party and money, then its floor), e.g. 1300:1027
     * for Pyrite Town with Rui (the Pyrite Building is then COLO_BOOT_FLOOR=L0x19 to L0x1c) */
    { extern void colo_save_anywhere_trace(void); colo_save_anywhere_trace(); }   /* (a test aid of host/saveanywhere.c's) */
    static int jumped;
    const char* tj = getenv("COLO_TEST_STORY");
    if (tj && strchr(tj, ':') && !jumped && reads > (u32)atoi(tj)) {
        extern void fn_8018FE30(int flag);
        jumped = 1;
        const int flag = (int)strtol(strchr(tj, ':') + 1, NULL, 0);
        colo_log("test story: jump to flag %d @%u\n", flag, reads);
        fn_8018FE30(flag);
    }
    /* test aid: COLO_LIST_ENCOUNTERS=1 logs each encounter (as COLO_TEST_BATTLE numbers them) once: its kind, the music it
     * plays (its sound id: fightEncountGetBgmSndDataId, the encounter's own or its trainer kind's), its first two trainers,
     * whether a loss takes the player back to a Pokemon Center (its zenmetu flag) and its name, where the game has the
     * name's text loaded */
    static int listed;
    if (getenv("COLO_LIST_ENCOUNTERS") && !listed && reads > 200) {
        extern gptr fightEncountDataBiosGetPtr(u16 index);
        extern u32 fightEncountGetBgmSndDataId(u16 index);
        extern gptr GSmsgGetGSchar(u32 key);
        listed = 1;
        const gptr count = rd32(0x80478F50u);   /* the encounter table's count (fightEncountDataBiosGetPtr's) */
        for (u32 i = 1, n = count ? rd32(count) : 0; i < n; i++) {
            gptr d = fightEncountDataBiosGetPtr((u16)i);
            if (!d) continue;
            char name[48] = {0};
            u32 key = rd32(d + 8);   /* FightEncountData: kind at 0, the name's message at 8, trainers at 0x18 and 0x20 */
            gptr t = key ? GSmsgGetGSchar(key) : 0;
            for (int k = 0; t && k < 40; k++) { u16 c = rd16(t + k * 2); if (!c || c == 0xFFFF) break; name[k] = c < 0x80 ? (char)c : '?'; }
            colo_log("encounter %u: kind %u, music %u, trainers %u %u, loss %s, name %s\n", i, rd8(d), fightEncountGetBgmSndDataId((u16)i),
                     rd16(d + 0x18), rd16(d + 0x20), rd8(d + 2) ? "to a Pokemon Center" : "goes on", name);
        }
    }
    /* test aid: COLO_TEST_GIFT=read:kind runs the script native that hands over a gift Pokemon, once
     * (kind: 3 Plusle, 4 Ho-Oh) */
    static int gifted;
    const char* tg = getenv("COLO_TEST_GIFT");
    if (tg && !gifted && reads > (u32)atoi(tg)) {
        extern u32 std217_playerReceiveGiftPokemon(u32 kind);
        const char* c = strchr(tg, ':');
        gifted = 1;
        extern u32 colo_randomizer_gift(u32 gift);   /* (host/randomizer.c: the species the story's lines name) */
        const u32 kind = c ? (u32)atoi(c + 1) : 3, gift = kind == 4 ? 2 : 1;
        colo_log("test gift: %u @%u, the run names species %u\n", kind, reads, colo_randomizer_gift(gift));
        std217_playerReceiveGiftPokemon(kind);
        colo_log("test gift: given; the run names species %u now\n", colo_randomizer_gift(gift));
    }
    /* test aid: COLO_TEST_ITEMS=read:item[*count],... puts items in the bag once (heroItemAddItemDataId, as a
     * floor's item pickup does); COLO_TEST_SHOP=read:shop opens a shop once, as its clerk's script does
     * (menuShopOpen, 0x8002DC6C, in a GS thread of the floor; 0xB and 0xC are the Poke Coupon shops) */
    static int itemed, shopped;
    const char* ti = getenv("COLO_TEST_ITEMS");
    if (ti && !itemed && reads > (u32)atoi(ti)) {
        extern s32 heroItemAddItemDataId(gptr hero, u16 item, u16 count, s32 slot);
        itemed = 1;
        for (const char* c = strchr(ti, ':'); c && c[1]; c = strchr(c + 1, ',')) {
            char* end;
            u32 item = (u32)strtoul(c + 1, &end, 0), count = *end == '*' ? (u32)strtoul(end + 1, NULL, 0) : 1;
            colo_log("test item: %u x%u -> %d @%u\n", item, count, heroItemAddItemDataId(0, (u16)item, (u16)count, -1), reads);
        }
    }
    const char* tsh = getenv("COLO_TEST_SHOP");
    if (tsh && !shopped && reads > (u32)atoi(tsh)) {
        extern gptr GSthreadCreate(u32, gptr, u32, u32, u32, gptr);
        extern COLO_GAME_VA void GSthreadSetArgs(gptr, u32, ...);
        extern gptr floorGetCurrentContext(void);
        const char* c = strchr(tsh, ':');
        u32 shop = c ? (u32)strtoul(c + 1, NULL, 0) : 0xB;
        shopped = 1;
        gptr t = GSthreadCreate(1, floorGetCurrentContext(), 0x4000, 1, 1, 0x8002DC6Cu);
        colo_log("test shop: %u, thread %08x @%u\n", shop, t, reads);
        if (t) GSthreadSetArgs(t, 1, shop);
    }
    /* test aid: COLO_TEST_SHADOWS=read:id[s|p],... marks Shadow ids met once, as a trainer sending one out does
     * (fn_801EE958: the first-met order and the place, here the floor Wes is on); s: snagged too (fn_801EEB34, as a
     * snag does); p: purified too (host/snaglist.c's Snag List, in headless runs) */
    static int shadowed;
    const char* tsd = getenv("COLO_TEST_SHADOWS");
    if (tsd && !shadowed && reads > (u32)atoi(tsd)) {
        extern void fn_801EE958(u32 id, u8 value);
        extern void fn_801EEB34(u32 id, u8 value);
        extern void darkPokemonSetFlag14(u32 id, u32 on);
        shadowed = 1;
        for (const char* c = strchr(tsd, ':'); c && c[1]; c = strchr(c + 1, ',')) {
            char* end;
            u32 id = (u32)strtoul(c + 1, &end, 0);
            fn_801EE958(id, 1);
            if (*end == 's' || *end == 'p') fn_801EEB34(id, 1);
            if (*end == 'p') darkPokemonSetFlag14(id, 1);
            colo_log("test shadow: id %u met%s @%u\n", id, *end == 's' ? ", snagged" : *end == 'p' ? ", snagged, purified" : "", reads);
        }
    }
    { extern void colo_evolutions_test(u32 reads); colo_evolutions_test(reads); }   /* host/evolutions.c's test aids */
    { extern void colo_purify_all_test(u32 reads); colo_purify_all_test(reads); }   /* host/purifyall.c's COLO_TEST_RELIVE */
    { extern void colo_rewards_test(u32 reads); colo_rewards_test(reads); }   /* host/rewards.c's */
    { extern void colo_mtbattle_test(u32 reads); colo_mtbattle_test(reads); }   /* host/mtbattle.c's COLO_TEST_FLAG_VALUES */
    { extern void colo_online_frame(void); colo_online_frame(); }
    /* test aid: COLO_TEST_SAVE=N saves the game (as a PC's "save" does: the script native
     * std235_menuShowSaveMenu) once, in a GS thread of the floor, after pad read N */
    static int saved;
    const char* ts = getenv("COLO_TEST_SAVE");
    if (ts && !saved && reads > (u32)atoi(ts)) {
        extern void std128_mapSetReturnMap(u32 floor, u32 prev_floor, u8 position);
        saved = 1;
        /* a PC's script sets the floor a save returns to first (here: where Wes is) */
        u32 fl = getenv("COLO_TEST_SAVE_FLOOR") ? (u32)strtoul(getenv("COLO_TEST_SAVE_FLOOR"), NULL, 0) : 1;
        std128_mapSetReturnMap(fl, fl, 0);
        /* (in a GS thread of the floor, as a PC's script runs it: from here, outside one, the menu's waits can't yield) */
        extern gptr GSthreadCreate(u32, gptr, u32, u32, u32, gptr);
        extern gptr floorGetCurrentContext(void);
        gptr t = GSthreadCreate(1, floorGetCurrentContext(), 0x4000, 1, 1, 0x801C766Cu);   /* std235_menuShowSaveMenu */
        colo_log("test save: start, thread %08x @%u\n", t, reads);
    }
    return b;
}
s32 __real_menuModelInit(gptr obj, u32 a, u32 b, u32 c, u32 d, u32 e);
s32 __wrap_menuModelInit(gptr obj, u32 a, u32 b, u32 c, u32 d, u32 e)
{
    s32 r = __real_menuModelInit(obj, a, b, c, d, e);
    if (getenv("COLO_DEBUG_MENU")) colo_log("menuModelInit(%08x, %x, %x) = %d count=%d\n", obj, a, b, r, (s32)rd32(0x8047AD40));
    return r;
}
s32 __real_menuModelTerm(gptr obj);
s32 __wrap_menuModelTerm(gptr obj)
{
    if (getenv("COLO_DEBUG_MENU")) colo_log("menuModelTerm(%08x) count=%d\n", obj, (s32)rd32(0x8047AD40));
    return __real_menuModelTerm(obj);
}
s8 __real_GSinputGetLeftStickXData(s32 id, s32 f);
s8 __wrap_GSinputGetLeftStickXData(s32 id, s32 f)
{
    s8 v = __real_GSinputGetLeftStickXData(id, f);
    static int n; if (getenv("COLO_DEBUG_STICK") && v && n++ < 20) { extern u32 VIGetRetraceCount(void); colo_log("stickX(%d,%d)=%d @%u from ", id, f, v, VIGetRetraceCount()); extern void colo_print_addr(void*); colo_print_addr(__builtin_return_address(0)); }
    return v;
}

/* a message-control callback's result, when it is a string or message to insert (mode 1:
 * a pointer): report it if it is not an address the game could have meant */
void colo_print_addr(void* a);
void colo_msgctrl_check(u32 control, u32 cb, u32 mode, u32 result)
{
    static int n;
    /* (game thread stacks live below 0x80000000 on the host: a string built on the stack is fine) */
    if (mode == 1 && result != 0 && (result < 0x70000000u || result >= 0x84000000u) && n++ < 20) {
        colo_log("msgctrl %u: callback ", control); colo_print_addr((void*)(uintptr_t)colo_fn_host(cb)); colo_log("  returned %08x\n", result);
    }
}

/* test aid: who sets a message string variable (0x4D, 0x57) to something that is not a pointer */
extern void __real_msgctrlSetValue(u32 id, u32 value);
void __wrap_msgctrlSetValue(u32 id, u32 value)
{
    { extern u32 colo_reward_message(u32 id, u32* value); id = colo_reward_message(id, &value); }   /* host/rewards.c: coupons */
    { extern void colo_battle_log_value(u32 id, u32 value); colo_battle_log_value(id, value); }
    if ((id == 0x4D || id == 0x57) && value != 0 && (value < 0x80000000u || value >= 0x84000000u)) {
        colo_log("msgctrlSetValue(0x%x, %08x) from ", id, value); colo_print_addr(__builtin_return_address(0));
    }
    __real_msgctrlSetValue(id, value);
}

/* test aid (COLO_DEBUG_PP): who sets a Pokémon's move PP, and to what */
extern void __real_pokemonBiosSetPokemonWazaPp(gptr p, u32 idx, u32 v);
void __wrap_pokemonBiosSetPokemonWazaPp(gptr p, u32 idx, u32 v)
{
    static int n; if (getenv("COLO_DEBUG_PP") && n++ < 60) { colo_log("SetWazaPp(%08x, %u, %u) from ", p, idx, v & 0xFF); colo_print_addr(__builtin_return_address(0)); }
    __real_pokemonBiosSetPokemonWazaPp(p, idx, v);
}
