/* XD, testing: a tour of the game's floors (maps). COLO_XD_WARP=all (or a list of floor IDs in hex, comma-separated,
 * or FROM-TO) sends the player to each floor in turn: every COLO_XD_WARP_EVERY (default 600) frames in which the
 * player may move (the script's heroMoveMain), floorLink to the next floor that has positions, at its first position.
 * COLO_XD_WARP_START=N starts at the Nth (from 0); COLO_XD_WARP_POS=N goes to its Nth position instead; a floor where the player can't move for COLO_XD_WARP_STUCK retraces
 * (default 1800) is left for the next all the same. Each warp is logged ("warp N/M: floor X"), so a run that stops or crashes says where. tools/link.py wraps
 * heroMoveMain. Without COLO_XD_WARP nothing changes.
 *
 * Also, for tests: COLO_XD_TEST_BATTLE=N:ENCOUNTER starts that battle (fightEncount, in a thread of the floor, as the
 * debug menu's dbgMenuFightEncount does) once the player has been able to move for N frames (a list, N:ENCOUNTER,...: each
 * the next time the player has moved N frames in all; N:ENCOUNTER:scriptfade as a script's scriptEncount(ENCOUNTER, 1, 0)
 * does, which shows the field again itself after the battle); COLO_XD_LIST_ENCOUNTERS=1
 * logs each encounter's kind, music (its sound id), trainers and name the first time the player can move (=ENCOUNTER, past 1: the Shadow
 * Pokemon of each trainer of the deck that encounter reads, too). COLO_XD_TEST_FLAGS=ID,ID=VALUE,... (hex) sets those
 * story flags (to 1, or VALUE) the first time the player can move (0x3F1: the field menu has the P*DA; 0x3C4=1E0: the
 * story far enough on for every Poke Spot). COLO_XD_TEST_TRADE=N opens the trade with a
 * GBA after N frames (host/xd/gbalink.c). COLO_XD_TEST_NOTICE, COLO_XD_TEST_CHAMBER, COLO_XD_LIST_FLOORS,
 * COLO_XD_TEST_FLOOR, COLO_XD_TEST_FOLLOWER, COLO_XD_TEST_RELIVE and COLO_XD_HERO_MOTION_LOG: below; COLO_XD_TEST_POKESPOT:
 * host/xd/pokespot.c. */
#include "../colo.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

extern s32 __real_heroMoveMain(void);
extern void floorLink(u32 floorID, u32 posIndex);

#define FLOORDATA_PTR 0x804E8A34u      /* floordata (common.rel's table, 64-byte FloorData entries) */
#define FLOORDATA_NUM_PTR 0x804E8A30u  /* floordata_number */

static u16 floors[1024];
static int nfloors = -1, next, frames;
static u32 warp_at, warp_seen;   /* the retraces of the last warp, and of the last frame the player could move */

/* once a frame (host/xd/presence.c): a floor where the player can't move (a cutscene's, one waiting for what leads into
 * it) never counts the tour's frames, so after COLO_XD_WARP_STUCK retraces (default 1800) of that it goes on to the next */
void colo_xd_warp_watchdog(void)
{
    /* COLO_XD_HERO_MOTION_LOG=1 logs the clip the player's model plays whenever it changes (a test aid) */
    static int motion_log = -1;
    if (motion_log < 0) motion_log = getenv("COLO_XD_HERO_MOTION_LOG") != NULL;
    if (motion_log) {
        extern gptr peopleGet(u32 group, u32 id);
        extern gptr peopleBiosGetModelPtr(gptr work);
        extern void GSmodelGetAnimIndex(gptr model, gptr index, gptr blend);
        extern u32 VIGetRetraceCount(void);
        static gptr out;
        static s32 last = -2, last_blend = -2;
        static gptr last_model;
        if (!out) out = colo_low_alloc(8);
        const gptr work = peopleGet(0, 0x64), model = work ? peopleBiosGetModelPtr(work) : 0;
        if (model) {
            GSmodelGetAnimIndex(model, out, out + 4);
            const s32 index = (s32)rd32(out), blend = (s32)rd32(out + 4);
            if (index != last || blend != last_blend || model != last_model)
                colo_log("hero motion: %d (blend %d) model %08x at retrace %u\n", index, blend, model, VIGetRetraceCount());
            last = index; last_blend = blend; last_model = model;
        }
    }
    static const char* spec = (const char*)1;
    if (spec == (const char*)1) spec = getenv("COLO_XD_WARP");
    if (!spec || nfloors <= 0 || next >= nfloors || !warp_at) return;
    static int stuck = -1;
    if (stuck < 0) stuck = getenv("COLO_XD_WARP_STUCK") ? atoi(getenv("COLO_XD_WARP_STUCK")) : 1800;
    extern u32 VIGetRetraceCount(void);
    const u32 now = VIGetRetraceCount();
    if (now - warp_at < (u32)stuck || now - warp_seen < (u32)stuck) return;
    colo_log("warp %d/%d: floor %x (the player couldn't move on the last for %d retraces)\n", next + 1, nfloors, floors[next], stuck);
    frames = 0;
    warp_at = now;
    floorLink(floors[next++], 0);
}

static int wanted(u32 id, const char* spec)
{
    if (!strcmp(spec, "all")) return 1;
    for (const char* p = spec; *p;) {
        unsigned a = 0, b = 0;
        if (sscanf(p, "%x-%x", &a, &b) == 2) { if (id >= a && id <= b) return 1; }
        else if (sscanf(p, "%x", &a) == 1 && id == a) return 1;
        const char* c = strchr(p, ','); if (!c) break; p = c + 1;
    }
    return 0;
}

static void collect(const char* spec)
{
    nfloors = 0;
    gptr table = rd32(FLOORDATA_PTR), np = rd32(FLOORDATA_NUM_PTR);
    if (!table || !np) return;
    u32 n = rd32(np);
    if (getenv("COLO_XD_WARP_DUMP"))
        for (u32 i = 0; i < 4; i++) {
            colo_log("floordata %08x:", table + i * 64);
            for (u32 k = 0; k < 64; k += 4) colo_log(" %08x", rd32(table + i * 64 + k));
            colo_log("\n");
        }
    for (u32 i = 0; i < n && nfloors < 1024; i++) {
        gptr e = table + i * 64;
        u32 id = rd16(e + 2), pos = rd32(e + 0x10);   /* its positions: somewhere to put the player */
        if (pos && wanted(id, spec)) floors[nfloors++] = (u16)id;
    }
    colo_log("warp: %d floors with positions (of %u):", nfloors, n);
    for (int i = 0; i < nfloors; i++) colo_log(" %x", floors[i]);
    colo_log("\n");
    if (getenv("COLO_XD_WARP_START")) next = atoi(getenv("COLO_XD_WARP_START"));   /* (from the Nth of them, 0 first) */
}

static void list_encounters(void)
{
    extern gptr fightEncountDataBiosGetPtr(u16 id);
    extern u32 fightEncountDataBiosGetFightKind(gptr data);
    extern u16 fightEncountDataBiosGetFightTrainerDataId(gptr data, u8 index);
    extern u32 fightEncountDataBiosGetFightName(gptr data);
    extern u32 fightEncountDataBiosGetBgmSndId(gptr data);
    extern gptr GSmsgGetGSchar(u32 key);
    extern s32 fightReadDeck(u16 id);
    extern void fightFreeDeck(u16 id);
    extern gptr _ZN11DeckTrainer17getDeckTrainerObjEm(u32 id);   /* DeckTrainer::getDeckTrainerObj */
    extern u16 _ZNK11DeckTrainer20getDarkPokemonDataIDEh(gptr trainer, u8 index);
    gptr np = rd32(0x804E8980u);   /* fight_encount_data_number */
    u32 n = np ? rd32(np) : 0;
    u32 deck = getenv("COLO_XD_LIST_ENCOUNTERS") ? (u32)atoi(getenv("COLO_XD_LIST_ENCOUNTERS")) : 0;
    if (deck > 1) fightReadDeck((u16)deck);   /* an encounter of the deck whose Shadow Pokemon are listed */
    colo_log("encounters: %u\n", n);
    for (u32 i = 1; i < n; i++) {
        gptr d = fightEncountDataBiosGetPtr((u16)i);
        if (!d) continue;
        char name[48] = { 0 };
        u32 key = fightEncountDataBiosGetFightName(d);
        gptr t = key ? GSmsgGetGSchar(key) : 0;
        for (int k = 0; t && k < 40; k++) { u16 c = rd16(t + k * 2); if (!c || c == 0xFFFF) break; name[k] = c < 0x80 ? (char)c : '?'; }
        u16 trainer = fightEncountDataBiosGetFightTrainerDataId(d, 1);
        char shadows[64] = { 0 };
        if (deck > 1 && trainer && trainer < 5000) {
            gptr t = _ZN11DeckTrainer17getDeckTrainerObjEm(trainer);
            for (u8 k = 0; t && k < 6; k++) {
                u16 dark = _ZNK11DeckTrainer20getDarkPokemonDataIDEh(t, k);
                if (dark) snprintf(shadows + strlen(shadows), sizeof shadows - strlen(shadows), " %u", dark);
            }
        }
        colo_log("encounter %u: kind %u, music %u, trainers %u %u %u %u, name %s%s%s\n", i, fightEncountDataBiosGetFightKind(d) & 0xFF,
                 fightEncountDataBiosGetBgmSndId(d),
                 fightEncountDataBiosGetFightTrainerDataId(d, 0), trainer, fightEncountDataBiosGetFightTrainerDataId(d, 2),
                 fightEncountDataBiosGetFightTrainerDataId(d, 3), name, shadows[0] ? ", Shadow Pokemon" : "", shadows);
    }
    if (deck > 1) fightFreeDeck((u16)deck);
}

s32 __wrap_heroMoveMain(void)
{
    static int moves, listed, battled;
    moves++;
    { extern void colo_xd_player_free(void); colo_xd_player_free(); }   /* player.c: scenes' cameras wait for this */
    { extern void colo_xd_story_frame(void); colo_xd_story_frame(); }   /* story.c: step mode's place */
    { extern void colo_shadowtrade_field(void); colo_shadowtrade_field(); }   /* shadowtrade.c: the live picture, trades */
    { extern int colo_xd_cheats_hero_move(void); if (colo_xd_cheats_hero_move()) return 0; }   /* cheathooks.c: Heal Party, a warp */
    { extern void colo_xd_autosave_field(void); colo_xd_autosave_field(); }   /* autosavegame.c */
    { extern void colo_xd_coop_field(void); colo_xd_coop_field(); }   /* coop.c: split-screen co-op's player 2 */
    { extern void colo_xd_snaglist_field(void); colo_xd_snaglist_field(); }   /* snaglist.c: where listed Shadow Pokemon's trainers are */
    { extern void colo_xd_story_teams_field(void); colo_xd_story_teams_field(); }   /* randomizer.c: the Story editor's Your run */
    { extern void colo_xd_extra_shadows_field(void); colo_xd_extra_shadows_field(); }   /* randomizer.c: extra Shadow Pokemon and Miror B. */
    if (moves == 1) { extern void colo_randomizer_test_stamp(void); colo_randomizer_test_stamp(); }   /* (a test aid) */
    if (moves == 1) { extern void colo_xd_player_test_stamp(void); colo_xd_player_test_stamp(); }   /* (a test aid) */
    if (!listed && getenv("COLO_XD_LIST_ENCOUNTERS")) { listed = 1; list_encounters(); }
    const char* tb = getenv("COLO_XD_TEST_BATTLE");
    for (int i = 0; tb && i < battled; i++) { tb = strchr(tb, ','); if (tb) tb++; }   /* N:ENCOUNTER,N:ENCOUNTER,...: one after another */
    if (tb && *tb && moves > atoi(tb)) {
        extern s32 dbgMenuFightEncount(u16 id);
        const char* c = strchr(tb, ':'), * next = strchr(tb, ',');
        const char* sf = c ? strstr(c, ":scriptfade") : NULL;
        const int script = sf && (!next || sf < next);
        battled++;
        colo_log("test battle: encounter %u after %d frames%s\n", c ? (unsigned)strtoul(c + 1, NULL, 0) : 0u, moves, script ? " (as a script that fades in itself starts it)" : "");
        extern int colo_xd_test_script_fade;   /* coop.c: the battle's wrap does what scriptEncount(id, 1, 0) does around it */
        colo_xd_test_script_fade = script;
        if (c) dbgMenuFightEncount((u16)strtoul(c + 1, NULL, 0));
    }
    /* COLO_XD_TEST_NOTICE=N:KIND opens the field's notice after N field frames, as the game's scripts do: KIND 0 new
     * P*DA mail (menuScriptReciveMail), 1 Poke Snacks at a Poke Spot (menuScriptInfoEsa), 2 the party's lead ready to
     * purify (menuScriptInfoRelive); 3 the Miror Radar's icon (menu 0xC1, menuIntUnderTakerMenuOpen, with the story
     * flag that shows it set: undertakerdata's +0x24) */
    static int noticed;
    const char* tn = getenv("COLO_XD_TEST_NOTICE");
    if (tn && !noticed && moves > atoi(tn)) {
        extern void menuScriptReciveMail(void);
        extern void menuScriptInfoEsa(void);
        extern void menuScriptInfoRelive(gptr pokemon, u8 flag);
        extern gptr savedataGetStatus(gptr save, s32 kind);
        extern gptr heroBiosGetPokemonPtr(gptr hero, u16 index);
        const char* c = strchr(tn, ':');
        const int kind = c ? atoi(c + 1) : 0;
        noticed = 1;
        colo_log("test notice: kind %d after %d frames\n", kind, moves);
        if (kind == 3) {
            extern void menuIntUnderTakerMenuOpen(void);
            extern void GSflagSet(u32 id, u32 on);
            gptr data = rd32(0x804E87FCu);   /* undertakerdata */
            if (data) GSflagSet(rd32(data + 0x24), 1);
            menuIntUnderTakerMenuOpen();
        } else if (kind == 1) menuScriptInfoEsa();
        else if (kind == 2) { gptr hero = savedataGetStatus(0, 2); menuScriptInfoRelive(hero ? heroBiosGetPokemonPtr(hero, 0) : 0, 1); }
        else menuScriptReciveMail();
    }
    /* COLO_XD_TEST_CHAMBER=N[:K]: after N field frames the Purification Chamber is open (story flag 0x3C4 at flag_etc's
     * reliveOpenFlag, as CReliveHall::isOpen reads it: the PC's menu has it) and its first chamber's four places hold
     * copies of the party's first four Pokemon (savedata part 0x15, CReliveHall::getPointer's: 0xC4 bytes each); with K,
     * its visitor's place (the fifth) a copy of party Pokemon K; with K:DARK, K made Shadow Pokemon DARK first, its heart
     * open (menuPocketDebugMakeDarkPokemonByID, as COLO_XD_TEST_RELIVE does) and its record in the chamber */
    static int chambered;
    const char* tc = getenv("COLO_XD_TEST_CHAMBER");
    if (tc && !chambered && moves > atoi(tc)) {
        extern gptr savedataGetStatus(gptr save, s32 kind);
        extern gptr heroBiosGetPokemonPtr(gptr hero, u16 index);
        extern void GSflagSet(u32 id, u32 on);
        const gptr flag_etc = rd32(0x804E893Cu), hero = savedataGetStatus(0, 2);
        const gptr hall = savedataGetStatus(savedataGetStatus(0, 0), 0x15);
        chambered = 1;
        if (flag_etc) GSflagSet(0x3C4, rd32(flag_etc + 0x428));
        for (u16 i = 0; hall && hero && i < 4; i++) {
            const gptr from = heroBiosGetPokemonPtr(hero, i);
            for (u32 b = 0; from && b < 0xC4; b++) wr8(hall + i * 0xC4 + b, rd8(from + b));
        }
        const char* k = strchr(tc, ':');
        const gptr visitor = k && hall && hero ? heroBiosGetPokemonPtr(hero, (u16)atoi(k + 1)) : 0;
        const char* dark = k ? strchr(k + 1, ':') : NULL;
        if (visitor && dark) {
            extern void _Z34menuPocketDebugMakeDarkPokemonByIDR7Pokemontf(gptr pokemon, u16 id, f32 mult);
            extern gptr darkPokemonGetDarkPokemon(u16 id);
            extern void _ZN11DarkPokemon8setPlaceE16darkPokemonWhereh(gptr record, s32 where, u8 sub);
            _Z34menuPocketDebugMakeDarkPokemonByIDR7Pokemontf(visitor, (u16)atoi(dark + 1), 0.0f);
            const gptr record = darkPokemonGetDarkPokemon((u16)atoi(dark + 1));
            if (record) _ZN11DarkPokemon8setPlaceE16darkPokemonWhereh(record, 3, 0);
        }
        for (u32 b = 0; visitor && b < 0xC4; b++) wr8(hall + 4 * 0xC4 + b, rd8(visitor + b));
        colo_log("test chamber: after %d frames, open at %u\n", moves, flag_etc ? rd32(flag_etc + 0x428) : 0);
    }
    /* COLO_XD_TEST_FOLLOWER=ID[:EVERY]: the story's follower ID (1 Jovi; 2 and 3 the debug menu's other "PT in" entries)
     * joins the hero the first time the player can move, as the debug menu's dbgMenuManaPTin does (heroSetFollowerWithID:
     * the save's follower, whom heroMoveInit brings along from the next floor on: COLO_XD_WARP or a door). With EVERY,
     * the hero's and the follower's places are logged every EVERY field frames ("test follower: ...") */
    static int followed;
    const char* tfo = getenv("COLO_XD_TEST_FOLLOWER");
    if (tfo) {
        extern void heroSetFollowerWithID(u8 id, u8 variant);
        extern void peopleGetPos(s32 group, s32 id, gptr pos);
        static gptr at;
        static const s32 RES[4] = {0, 0x65, 0x68, 0x69};   /* heroMove.cpp getResID's members 1 to 3 */
        const int id = atoi(tfo) & 3;
        const char* c = strchr(tfo, ':');
        const int every = c ? atoi(c + 1) : 0;
        if (!followed) {
            followed = 1;
            colo_log("test follower: %d joins after %d frames\n", id, moves);
            heroSetFollowerWithID((u8)id, 0);
        }
        if (every > 0 && id && moves % every == 0) {
            if (!at) at = colo_low_alloc(32);
            peopleGetPos(0, 0x64, at);
            peopleGetPos(0, RES[id], at + 16);
            const f32 dx = rdf32(at) - rdf32(at + 16), dz = rdf32(at + 8) - rdf32(at + 24);
            extern u32 VIGetRetraceCount(void);
            colo_log("test follower: frame %d (retrace %u) hero %.2f %.2f %.2f follower %.2f %.2f %.2f apart %.2f\n", moves, VIGetRetraceCount(), rdf32(at),
                     rdf32(at + 4), rdf32(at + 8), rdf32(at + 16), rdf32(at + 20), rdf32(at + 24), sqrtf(dx * dx + dz * dz));
            /* and the floor's people collision slots (GScolsys2: 48 of 0x14 bytes at +0xA00: group, index, radius,
             * height, flags), when they change */
            extern gptr GScolsys2GetCurFloor(void);
            static char last[1024];
            char now[1024] = "";
            const gptr floor = GScolsys2GetCurFloor();
            for (u32 i = 0; floor && i < 48 && strlen(now) < sizeof now - 48; i++) {
                const gptr e = floor + 0xA00 + i * 0x14;
                if (rd16(e + 0x10) & 1)
                    snprintf(now + strlen(now), sizeof now - strlen(now), " %u:%x/%x r%.1f h%.1f f%x", i, rd32(e), rd32(e + 4),
                             rdf32(e + 8), rdf32(e + 12), rd16(e + 0x10));
            }
            if (strcmp(now, last)) { strcpy(last, now); colo_log("test follower: slots%s\n", now); }
        }
    }
    static int flagged;   /* COLO_XD_TEST_FLAGS=ID,ID=VALUE,... (hex): those story flags set (to 1, or VALUE) once the player can move */
    if (!flagged) {
        extern void GSflagSet(u32 id, u32 on);
        const char* f = getenv("COLO_XD_TEST_FLAGS");
        flagged = 1;
        while (f && *f) {
            char* end;
            u32 id = (u32)strtoul(f, &end, 16);
            if (end == f) break;
            u32 value = *end == '=' ? (u32)strtoul(end + 1, &end, 16) : 1;
            colo_log("test flags: %#x set to %#x\n", id, value);
            GSflagSet(id, value);
            f = *end ? end + 1 : end;
        }
    }
    { extern void colo_xd_snaglist_test(void); colo_xd_snaglist_test(); }   /* COLO_XD_TEST_SHADOWS (host/snaglist.c) */
    /* COLO_XD_LIST_FLOORS=1 logs every floor's id, kind and functions (before, each frame, after: retail addresses), once;
     * COLO_XD_TEST_FLOOR=N:ID changes to floor ID (GSfloorChange, as menus do: one without positions, such as the
     * credits') after N field frames; N:ID:push pushes it as the field's scripts do (GSfloorPush: the PC is 391, and
     * the field comes back when it closes) */
    static int floors_listed, floor_changed;
    if (!floors_listed && getenv("COLO_XD_LIST_FLOORS")) {
        gptr table = rd32(FLOORDATA_PTR), np = rd32(FLOORDATA_NUM_PTR);
        floors_listed = 1;
        for (u32 i = 0; table && np && i < rd32(np); i++) {
            gptr e = table + i * 64;
            colo_log("floor %x: kind %u, archive %x, functions %08x %08x %08x\n", rd16(e + 2), rd8(e + 1), rd32(e + 0x2C), rd32(e + 0x1C), rd32(e + 0x20), rd32(e + 0x24));
        }
    }
    const char* tf = getenv("COLO_XD_TEST_FLOOR");
    if (tf && !floor_changed && moves > atoi(tf) && strchr(tf, ':')) {
        extern u8 GSfloorChange(u32 id);
        floor_changed = 1;
        colo_log("test floor: %s after %d frames\n", strchr(tf, ':') + 1, moves);
        if (strstr(tf, ":push")) { extern void GSfloorPush(s32 id); GSfloorPush((s32)strtoul(strchr(tf, ':') + 1, NULL, 16)); }
        else GSfloorChange((u32)strtoul(strchr(tf, ':') + 1, NULL, 16));
    }
    /* COLO_XD_TEST_TRADE=N: the trade with a GBA (menuPokemonChange, as the TRADE CENTER attendant's script, M1_pc_B1,
     * and the debug menu's dbgMenuMenuTestPokemonChangeMenu open it) after N field frames */
    static int traded;
    const char* tt = getenv("COLO_XD_TEST_TRADE");
    if (tt && !traded && moves > atoi(tt)) {
        extern void menuPokemonChange(void);
        extern void heroMoveInitEvent(void);
        extern void heroMoveTermEvent(void);
        traded = 1;
        colo_log("test trade: after %d frames\n", moves);
        heroMoveInitEvent();
        menuPokemonChange();
        heroMoveTermEvent();
    }
    /* COLO_XD_TEST_PURIFY_CHAMBER=N[:FLOOR] opens the Purification Chamber after N field frames: its menu floor 0x3A3
     * (GSfloorPush, as the debug menu's dbgMenuMenuTestReliveHallMenu does; FLOOR another, such as 0x391 the PC's boxes) */
    static int chamber_opened;
    const char* tpc = getenv("COLO_XD_TEST_PURIFY_CHAMBER");
    if (tpc && !chamber_opened && moves > atoi(tpc)) {
        extern void GSfloorPush(s32 floor);
        const s32 floor = strchr(tpc, ':') ? (s32)strtol(strchr(tpc, ':') + 1, NULL, 0) : 0x3A3;
        chamber_opened = 1;
        colo_log("test purify chamber: floor %x after %d frames\n", floor, moves);
        GSfloorPush(floor);
    }
    /* COLO_XD_TEST_ITEMS=N:ITEM[*COUNT],... puts items in the bag after N field frames (heroItemAddItemDataId, as the debug
     * menu's dbgMenuItemCreate does); COLO_XD_TEST_SHOP=N:SHOP opens a shop then (menuShopOpen, as the debug menu's
     * dbgMenuMenuTestShopMenu does: 0 to 11, and 0x10) */
    static int itemed, shopped;
    const char* ti = getenv("COLO_XD_TEST_ITEMS");
    if (ti && !itemed && moves > atoi(ti)) {
        extern void heroItemAddItemDataId(gptr hero, u32 item, u32 count, s32 slot);
        itemed = 1;
        for (const char* c = strchr(ti, ':'); c && c[1]; c = strchr(c + 1, ',')) {
            char* end;
            u32 item = (u32)strtoul(c + 1, &end, 0), count = *end == '*' ? (u32)strtoul(end + 1, NULL, 0) : 1;
            colo_log("test item: %u x%u after %d frames\n", item, count, moves);
            heroItemAddItemDataId(0, item, count, -1);
        }
    }
    const char* tsh = getenv("COLO_XD_TEST_SHOP");
    if (tsh && !shopped && moves > atoi(tsh) && strchr(tsh, ':')) {
        extern void menuShopOpen(s32 shop);
        extern void heroMoveInitEvent(void);
        extern void heroMoveTermEvent(void);
        shopped = 1;
        colo_log("test shop: %s after %d frames\n", strchr(tsh, ':') + 1, moves);
        heroMoveInitEvent();
        menuShopOpen((s32)strtol(strchr(tsh, ':') + 1, NULL, 0));
        heroMoveTermEvent();
    }
    /* COLO_XD_TEST_EEVEE=N[:nodoc][:ability=A] opens the Gateon Port PARTS SHOP navigator's EEVEE item picker after N
     * field frames (menuScriptEevee, as his script does; it needs that floor, 0x97: COLO_XD_TEST_FLOOR=M:97 first) and
     * gives the item picked; :nodoc first points Vaporeon's ability's description at a message the game hasn't, and
     * :ability=A makes Vaporeon's first ability A (series-xd/860) */
    static int eeveed;
    const char* tev = getenv("COLO_XD_TEST_EEVEE");
    if (tev && !eeveed && moves > atoi(tev)) {
        extern s32 menuScriptEevee(void);
        extern void heroMoveInitEvent(void);
        extern void heroMoveTermEvent(void);
        eeveed = 1;
        colo_log("test eevee: after %d frames\n", moves);
        if (strstr(tev, ":nodoc")) {   /* Vaporeon's ability's description names a message the game hasn't (as on a disc whose
                                        * ability table was changed: player report 63916297) */
            extern gptr pokemonDataBiosGetPtr(u32 species);
            extern u8 pokemonDataBiosGetTokuseiDataId(gptr data, u32 slot);
            extern gptr pokemonTokuseiDataBiosGetPtr(u32 ability);
            extern gptr GSmsgGetGSchar(u32 key);
            const u32 ability = pokemonDataBiosGetTokuseiDataId(pokemonDataBiosGetPtr(0x86), 0);
            const gptr row = pokemonTokuseiDataBiosGetPtr(ability);
            if (row) wr32(row + 8, 0x000FFFFEu);
            colo_log("test eevee: ability %u's description is message %x now (text %08x)\n", ability, row ? rd32(row + 8) : 0,
                     row ? GSmsgGetGSchar(rd32(row + 8)) : 0);
        }
        if (strstr(tev, ":ability=")) {   /* Vaporeon's first ability is another (one of the port's later ones has a line break) */
            extern gptr pokemonDataBiosGetPtr(u32 species);
            const gptr vaporeon = pokemonDataBiosGetPtr(0x86);
            if (vaporeon) wr8(vaporeon + 0x32, (u8)atoi(strstr(tev, ":ability=") + 9));   /* (XD's species row: its two abilities) */
            colo_log("test eevee: Vaporeon's first ability is %u now\n", vaporeon ? rd8(vaporeon + 0x32) : 0);
        }
        heroMoveInitEvent();
        const s32 picked = menuScriptEevee();
        colo_log("test eevee: picked %d\n", picked);
        if (picked >= 0 && picked < 5) {   /* and gives it as his script does (scriptGetItem: floorEventGetTresure) */
            extern s32 scriptGetItem(s32 item, s32 count);
            static const s32 items[5] = { 0x61, 0x60, 0x5F, 0x205, 0x204 };
            colo_log("test eevee: item %#x gave %d\n", items[picked], scriptGetItem(items[picked], 1));
        }
        heroMoveTermEvent();
    }
    /* COLO_XD_TEST_RELIVE=N[:DARK] makes party Pokemon 1 Shadow Pokemon DARK (default 1) with its heart open after N
     * field frames (menuPocketDebugMakeDarkPokemonByID, as the debug menu does) and starts the Relic Stone's purification
     * (preReliveSetParameter, as the Relic Stone's script and the debug menu's dbgMenuRelive do): the party opens to pick it */
    static int relived;
    const char* tr = getenv("COLO_XD_TEST_RELIVE");
    if (tr && !relived && moves > atoi(tr)) {
        extern gptr heroGetStatus(gptr hero, u32 selector, u16 index);
        extern void _Z34menuPocketDebugMakeDarkPokemonByIDR7Pokemontf(gptr pokemon, u16 id, f32 mult);
        extern void preReliveSetParameter(s32 a, s32 b, u8 c);
        extern void heroMoveInitEvent(void);
        extern void heroMoveTermEvent(void);
        const char* c = strchr(tr, ':');
        relived = 1;
        colo_log("test relive: Shadow Pokemon %s after %d frames\n", c ? c + 1 : "1", moves);
        _Z34menuPocketDebugMakeDarkPokemonByIDR7Pokemontf(heroGetStatus(0, 3, 0), (u16)(c ? atoi(c + 1) : 1), 0.0f);
        heroMoveInitEvent();
        preReliveSetParameter(0, 0, 1);
        heroMoveTermEvent();
    }
    static const char* spec = (const char*)1;
    if (spec == (const char*)1) spec = getenv("COLO_XD_WARP");
    { extern u32 VIGetRetraceCount(void); warp_seen = VIGetRetraceCount(); }
    if (spec) {
        static int every = -1;
        if (every < 0) every = getenv("COLO_XD_WARP_EVERY") ? atoi(getenv("COLO_XD_WARP_EVERY")) : 600;
        if (nfloors < 0) collect(spec);
        if (++frames >= every && next < nfloors) {
            frames = 0;
            colo_log("warp %d/%d: floor %x\n", next + 1, nfloors, floors[next]);
            if (getenv("COLO_XD_WARP_DUMP")) {   /* (the floor's entry, and what its holders point at now) */
                gptr table = rd32(FLOORDATA_PTR); u32 n = rd32(rd32(FLOORDATA_NUM_PTR));
                for (u32 i = 0; i < n; i++) if (rd16(table + i * 64 + 2) == floors[next]) {
                    gptr e = table + i * 64;
                    colo_log("  entry %08x: chars %08x -> %08x, positions %08x -> %08x\n", e, rd32(e + 0xC), rd32(e + 0xC) ? rd32(rd32(e + 0xC)) : 0,
                             rd32(e + 0x10), rd32(e + 0x10) ? rd32(rd32(e + 0x10)) : 0);
                }
            }
            floorLink(floors[next++], getenv("COLO_XD_WARP_POS") ? (u32)atoi(getenv("COLO_XD_WARP_POS")) : 0);
            { extern u32 VIGetRetraceCount(void); warp_at = VIGetRetraceCount(); }
        }
    }
    { extern void colo_pokespot_test(int frames); colo_pokespot_test(moves); }   /* host/xd/pokespot.c's test aid */
    /* host/evolutions.c's test aids (COLO_TEST_PARTY, COLO_TEST_EVOLVE, COLO_TEST_RELEARN), from the field */
    { extern void colo_evolutions_test(u32 reads); extern u32 VIGetRetraceCount(void); colo_evolutions_test(VIGetRetraceCount()); }
    { extern void colo_rewards_test(u32 reads); extern u32 VIGetRetraceCount(void); colo_rewards_test(VIGetRetraceCount()); }   /* host/rewards.c's */
    { extern void colo_capsule_test(u32 reads); extern u32 VIGetRetraceCount(void); colo_capsule_test(VIGetRetraceCount()); }   /* host/abilityitems.c's */
    { extern void colo_gamecorner_field(int free); extern int colo_xd_free_to_walk(void); colo_gamecorner_field(colo_xd_free_to_walk()); }   /* host/gamecorner.c */
    return __real_heroMoveMain();
}
