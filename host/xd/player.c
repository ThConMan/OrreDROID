/* XD: play as Wes, Brendan, May, Red or Leaf instead of Michael, as host/player.c does for Colosseum.
 *
 * XD's disc carries Colosseum's battle models of all five (pkx_ken_a1, pkx_agb_m_a1, pkx_agb_f_a1, pkx_akami_m_a1,
 * pkx_akami_f_a1), which XD itself never uses, but no field model of any of them. So:
 *
 * Battles: Michael's battle models are trainer_pkx_data rows 1, 2 and 3 (his three costumes), and 0x42 and 0x43 (the
 * second model the Snag Ball throw and the Aura Reader's reveal show). ModelSequence asks colo_trainer_model about a
 * model id first (patches/series-xd/280-xd-online-heroes.patch); for those five the chosen hero's battle model is
 * loaded instead. The heroes' battle models have no snag clips (row 0x42's slots 6 and 7, the Snag Machine readied and
 * the Snag Ball's throw, which the snag's camera films), so the launcher makes each a copy with Michael's two moved onto
 * it (its src/hero-snag.js), COLO_HERO_FIELD/<name>.pkx, which is served in place of the disc's archive when it opens.
 * The copy has Michael's Poké Ball throw too (slot 1), since the ball flies where his flies, and ends with the hero's
 * height against his, by which the camera films the snag model's close-ups (colo_xd_hero_camera_scale).
 *
 * The field: the launcher makes each hero a field model (its src/hero-field.js): the hero's battle model with
 * Michael's field clips moved onto its skeleton, at the clip numbers XD's people code plays (idle 3, walk 5, run 8...).
 * COLO_HERO_FIELD names their folder (wes.dat, brendan.dat, may.dat, red.dat, leaf.dat). When people_archive opens,
 * each one there becomes an entry of it of its own (FIELD_ID), as host/xd/packs.c adds a pack's sprites, so a hero can
 * be chosen at any time. floorOpenObject, which opens every people model the field, menus and cutscenes show, asks
 * colo_player_object first (patches/series-xd/281-xd-play-as.patch): each of Michael's models (the rinto entries,
 * his costumes included) opens as the hero's.
 *
 * Choosing: a new game's name screen first asks who to play as (colo_xd_player_choose, from menuNameEntry:
 * patches/series-xd/281-xd-play-as.patch), Michael first, then the five, each shown as the screen shows Michael (its
 * own menu model, which XD draws through a camera of its own in the scene), with the picker's panel on the menu layer
 * in menuOffScreenDraw (host/starters.c's wrap). The name screen then offers the hero's own name. It asks only when the
 * launcher has given the heroes' field models. The choice goes in the save: a 16-byte stamp, as
 * Colosseum's, at reserve 1 + 0x20 (body 0x1F960, after the randomizer's), which the memory card's pack carries with the
 * randomizer's (colo_randomizer_xd_pack and _unpack); a save without it is Michael's.
 *
 * COLO_CHOOSE_HERO=0 asks nothing. COLO_PLAYER=wes, brendan, may, red, leaf or michael (or 0-5) plays as that hero
 * whatever the save says, asks nothing and stamps a new save, as in Colosseum: the launcher's Customize page sets it
 * ("Play the story as"). COLO_PLAYER_LOG=1 logs it.
 *
 * The world map's ride: the hero rides Michael's scooter in his place (below, the rides between places).
 *
 * An imported character (the launcher's Customize page makes one from a model of the player's own: its
 * src/model-import.js) plays in Wes's place: COLO_HERO_MODEL names a folder of its XD files (its src/imported-hero.js
 * buildXdModels), field.dat and battle.pkx as COLO_HERO_FIELD's wes.dat and wes.pkx, and fit.txt, the numbers below that
 * are Wes's skeleton's (FIT, NECK_Y): its neck and chest joints, its legs against Michael's and its neck's height. The
 * launcher plays the story as Wes then (COLO_PLAYER=wes). host/player.c does the same for Colosseum. */
#include "../colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>

extern int colo_online_enabled(void);

enum { HEROES = 5, MICHAEL = 5, FIELD_RECORD = 0x70 };
static const char* const NAMES[HEROES] = {"wes", "brendan", "may", "red", "leaf"};
static const char* const LABELS[HEROES + 1] = {"WES", "BRENDAN", "MAY", "RED", "LEAF", "MICHAEL"};
static const char* const FROM[HEROES + 1] = {"POKéMON Colosseum", "POKéMON Ruby and Sapphire", "POKéMON Ruby and Sapphire",
    "POKéMON FireRed and LeafGreen", "POKéMON FireRed and LeafGreen", "POKéMON XD: Gale of Darkness"};
/* each hero's battle model on XD's disc: {archive group, resource} */
static const struct { u32 group, resource; } BATTLE[HEROES] = {
    {0x9D, 0x02901E00u}, {0x37F, 0x06591E00u}, {0x37E, 0x06581E00u}, {0x502, 0x0B351E00u}, {0x501, 0x0B341E00u}};
/* ...and its archive, which XD itself never opens */
static const char* const BATTLE_ARCHIVE[HEROES] = {"pkx_ken_a1.fsys", "pkx_agb_m_a1.fsys", "pkx_agb_f_a1.fsys", "pkx_akami_m_a1.fsys", "pkx_akami_f_a1.fsys"};
/* Michael's battle model ids: his three costumes, then the Snag Ball throw's and the Aura Reader's second model */
static const u16 MICHAEL_BATTLE[] = {1, 2, 3, 0x42, 0x43};
#define FIELD_ID(h) (0x7FF00400u + ((u32)(h) << 16))
/* Michael's field models, people_archive's rinto entries: his three costumes, each in two (the second when a follower
 * walks with him), and another of the Snag Machine costume's (field_common and the title's archives have rinto_0000) */
static const u32 RINTO[] = {0x16C90400u, 0x169E0400u, 0x169F0400u, 0x16A00400u, 0x1EDF0400u, 0x20250400u, 0x1EE20400u};

/* the hero's field model file (COLO_HERO_FIELD/<name>.dat), or NULL: asked before people_archive first opens, which a
 * request for a model it holds can do */
static void fit_imported(const char* folder);
/* an imported character's folder (COLO_HERO_MODEL), when it has a field model: it is Wes's then */
static const char* imported_folder(void)
{
    static int checked;
    static const char* folder;
    if (!checked) {
        checked = 1;
        const char* e = getenv("COLO_HERO_MODEL");
        char path[1024];
        FILE* f = e && *e && snprintf(path, sizeof path, "%s/field.dat", e) < (int)sizeof path ? fopen(path, "rb") : NULL;
        if (f) { fclose(f); folder = e; fit_imported(e); colo_log("play as: an imported character in Wes's place (%s)\n", e); }
    }
    return folder;
}
#define IMPORTED_HERO 0   /* Wes's place */

static const char* field_file(int hero)
{
    static char paths[HEROES][1024];
    static int checked[HEROES];
    const char* folder = getenv("COLO_HERO_FIELD");
    if (hero == IMPORTED_HERO && imported_folder()) folder = imported_folder();
    if (!folder || hero < 0 || hero >= HEROES) return NULL;
    if (!checked[hero]) {
        checked[hero] = 1;
        if (hero == IMPORTED_HERO && folder == imported_folder()) snprintf(paths[hero], sizeof paths[hero], "%s/field.dat", folder);
        else snprintf(paths[hero], sizeof paths[hero], "%s/%s.dat", folder, NAMES[hero]);
        FILE* f = fopen(paths[hero], "rb");
        if (f) fclose(f); else paths[hero][0] = 0;
    }
    return paths[hero][0] ? paths[hero] : NULL;
}
static int added;   /* people_archive has the heroes' field models (or never will) */

static int logging(void)
{
    static int on = -1;
    if (on < 0) on = getenv("COLO_PLAYER_LOG") != NULL;
    return on;
}

/* ---- the choice, kept in the save ---- */

extern gptr savedataGetStatus(u32 index, u32 type);
#define RESERVE1 0x11u          /* savedataGetStatus's reserve 1 (body 0x1F940): the randomizer's stamp, then this */
#define STAMP_AT 0x20u
#define STAMP_SIZE 0x10u
#define STAMP_MAGIC 0x43504852u /* CPHR, as Colosseum's */
#define STAMP_VERSION 1u
#define CHECK 0x4E20C0DEu

static u32 stamp_check(gptr at)
{
    u32 h = CHECK;
    for (u32 i = 0; i < 12; i += 4) h = (h ^ rd32(at + i)) * 0x01000193u;
    return h;
}

/* the hero a stamp says, MICHAEL for none */
static int stamp_hero(gptr at)
{
    if (!at || rd32(at) != STAMP_MAGIC || rd8(at + 4) != STAMP_VERSION || rd32(at + 12) != stamp_check(at)) return MICHAEL;
    return rd8(at + 5) < HEROES ? rd8(at + 5) : MICHAEL;
}

static void write_stamp(gptr at, int hero)
{
    memset(G(at), 0, STAMP_SIZE);
    if (hero == MICHAEL) return;   /* Michael's save has none, as a save of the original game */
    wr32(at, STAMP_MAGIC);
    wr8(at + 4, STAMP_VERSION);
    wr8(at + 5, (u8)hero);
    wr32(at + 12, stamp_check(at));
}

/* COLO_PLAYER's hero, -1 for none */
static int env_hero(void)
{
    static int pick = -2;
    if (pick == -2) {
        const char* e = getenv("COLO_PLAYER");
        pick = -1;
        if (e && *e) for (int i = 0; i <= MICHAEL; i++)
            if (!strcasecmp(e, LABELS[i]) || (e[0] == '0' + i && !e[1])) pick = i;
        if (pick >= 0) colo_log("play as: %s (COLO_PLAYER)\n", LABELS[pick]);
    }
    return pick;
}

static int choosing = -1;   /* a new game's hero, from the picker until its save is made */

/* the hero played as: 0-4, or MICHAEL */
static int chosen(void)
{
    if (colo_online_enabled()) return MICHAEL;
    if (env_hero() >= 0) return env_hero();
    if (choosing >= 0) return choosing;
    gptr reserve = savedataGetStatus(0, RESERVE1);
    int hero = reserve ? stamp_hero(reserve + STAMP_AT) : MICHAEL;
    static int last = MICHAEL;
    if (hero != last && logging()) colo_log("play as: %s\n", LABELS[hero]);
    last = hero;
    return hero;
}

/* a save made afresh (host/starters.c's savedataCreate wrap): a new game's is stamped with the choice, any other is
 * Michael's */
void colo_xd_player_created(int new_game)
{
    gptr reserve = savedataGetStatus(0, RESERVE1);
    int hero = !new_game ? MICHAEL : env_hero() >= 0 ? env_hero() : choosing >= 0 ? choosing : MICHAEL;
    if (reserve) write_stamp(reserve + STAMP_AT, hero);
    if (new_game && logging()) colo_log("play as: the new save is %s's\n", LABELS[hero]);
    choosing = -1;
}

/* the memory card's pack (host/randomizer.c's, reserve 1's room in it): the stamp goes along when there is one */
void colo_xd_player_pack(gptr reserve)
{
    gptr at = savedataGetStatus(0, RESERVE1);
    if (reserve && at && stamp_hero(at + STAMP_AT) != MICHAEL) memcpy(G(reserve + STAMP_AT), G(at + STAMP_AT), STAMP_SIZE);
}

void colo_xd_player_unpack(gptr reserve, gptr save)
{
    if (!save) return;
    if (reserve && stamp_hero(reserve + STAMP_AT) != MICHAEL) memcpy(G(save + STAMP_AT), G(reserve + STAMP_AT), STAMP_SIZE);
    else memset(G(save + STAMP_AT), 0, STAMP_SIZE);
}

/* ModelSequence's question (host/xd/online.c asks it when the game isn't online): the hero's battle model in place of
 * Michael's */
u32 colo_xd_player_model(u32 index, gptr group, gptr resource)
{
    int hero = chosen();
    if (hero == MICHAEL) return 0;
    for (u32 i = 0; i < sizeof MICHAEL_BATTLE / sizeof MICHAEL_BATTLE[0]; i++) {
        if ((index & 0xFFFF) != MICHAEL_BATTLE[i]) continue;
        wr32(group, BATTLE[hero].group);
        wr32(resource, BATTLE[hero].resource);
        if (logging()) colo_log("play as: battle model %#x is %s's\n", index & 0xFFFF, NAMES[hero]);
        return 1;
    }
    return 0;
}

/* Michael's people records (peopleInfoData, common_rel's: 0x34 bytes, the model at +4) go on being the hero's, whose
 * model the people code shows under Michael's id: the neck and chest it turns to look at someone are the hero's joints,
 * its strides (how far a walk and a run cycle carry the model) Michael's times the hero's leg length against his, as
 * the launcher's src/hero-field.js measures them, and Michael's mouth and eyelid parts are none on another skeleton.
 * common_rel's tables are made again when it is linked again, so this is done whenever one of his models opens. */
#define PEOPLE_INFO_N 0x804E88A0u   /* peopleInfoData_number: a pointer to the count */
#define PEOPLE_INFO 0x804E88A4u     /* peopleInfoData: a pointer to the records */
enum { INFO_SIZE = 0x34, INFO_NECK = 1, INFO_CHEST = 2, INFO_MODEL = 4, INFO_WALK = 8, INFO_RUN = 0xC, INFO_PARTS = 0x28, INFO_PARTS_N = 11 };
static struct { u8 neck, chest; f32 legs; } FIT[HEROES] = {
    {34, 25, 1.419f}, {15, 6, 1.246f}, {14, 6, 1.385f}, {19, 10, 1.198f}, {17, 6, 1.284f}};
static void fit_people_info(int hero)
{
    gptr table = rd32(PEOPLE_INFO), count = rd32(PEOPLE_INFO_N);
    if (!table || !count) return;
    for (u32 i = 0, n = rd32(count); i < n && i < 4096; i++) {
        gptr r = table + i * INFO_SIZE;
        u32 id = rd32(r + INFO_MODEL);
        for (u32 k = 0; k < sizeof RINTO / sizeof RINTO[0]; k++) {
            if (id != RINTO[k]) continue;
            if (rd8(r + INFO_NECK) == FIT[hero].neck) continue;   /* fitted since common_rel was last linked */
            wr8(r + INFO_NECK, FIT[hero].neck);
            wr8(r + INFO_CHEST, FIT[hero].chest);
            wrf32(r + INFO_WALK, rdf32(r + INFO_WALK) * FIT[hero].legs);
            wrf32(r + INFO_RUN, rdf32(r + INFO_RUN) * FIT[hero].legs);
            for (u32 b = 0; b < INFO_PARTS_N; b++) wr8(r + INFO_PARTS + b, 0xFF);
        }
    }
}

/* floorOpenObject's question: the hero's field model in place of one of Michael's */
/* ---- split-screen co-op's player 2 (host/xd/coop.c) ----
 * Player 2 is Michael or one of the five. Michael is his first field model, opened as it is even while player 1 plays
 * as someone else (colo_xd_coop_opening keeps colo_player_object out of it). A hero is the field model the launcher
 * made (FIELD_ID), with a people record of its own, so that player 1's hero, fitted into Michael's records, stays as
 * it is: the people records' table gets five more, copies of Michael's first record fitted to each hero
 * (peopleInfoBiosGetPtr finds a model's record by its id), made again whenever the game points it at another table. */
static int coop_opening;
static gptr coop_table;
void colo_xd_coop_opening(int on) { coop_opening = on; }
int colo_xd_player_hero(void) { return chosen(); }
int colo_xd_coop_has_hero(int hero) { return hero == MICHAEL || (hero >= 0 && hero < HEROES && added >= 0 && field_file(hero)); }
static void coop_records(void)
{
    const gptr table = rd32(PEOPLE_INFO), count = rd32(PEOPLE_INFO_N);
    if (!table || !count || table == coop_table) return;
    const u32 n = rd32(count);
    gptr michael = 0;
    for (u32 i = 0; i < n && i < 4096 && !michael; i++)
        if (rd32(table + i * INFO_SIZE + INFO_MODEL) == RINTO[0]) michael = table + i * INFO_SIZE;
    if (!michael) { colo_log("play as: no people record of Michael's (%u records)\n", n); return; }
    f32 legs = 1.0f;   /* Michael's record fitted to player 1's hero already: his own walk back */
    const int p1 = chosen();
    if (p1 >= 0 && p1 < HEROES && rd8(michael + INFO_NECK) == FIT[p1].neck) legs = FIT[p1].legs;
    const gptr t = colo_low_alloc((n + HEROES) * INFO_SIZE);
    memcpy(G(t), G(table), n * INFO_SIZE);
    for (int h = 0; h < HEROES; h++) {
        const gptr r = t + (n + (u32)h) * INFO_SIZE;
        memcpy(G(r), G(michael), INFO_SIZE);
        wr32(r + INFO_MODEL, FIELD_ID(h));
        wr8(r + INFO_NECK, FIT[h].neck);
        wr8(r + INFO_CHEST, FIT[h].chest);
        wrf32(r + INFO_WALK, rdf32(michael + INFO_WALK) / legs * FIT[h].legs);
        wrf32(r + INFO_RUN, rdf32(michael + INFO_RUN) / legs * FIT[h].legs);
        for (u32 b = 0; b < INFO_PARTS_N; b++) wr8(r + INFO_PARTS + b, 0xFF);
        wr8(r, rd8(r) | 0x02);   /* noWalkStart: the heroes' models have no walk-start clip to step out of */
    }
    wr32(PEOPLE_INFO, t);
    wr32(count, n + HEROES);
    coop_table = t;
    if (logging()) colo_log("play as: people records for player 2's heroes after %u\n", n);
}
u32 colo_xd_coop_object(int hero)
{
    if (hero == MICHAEL) return RINTO[0];
    if (!colo_xd_coop_has_hero(hero)) return 0;
    coop_records();
    return FIELD_ID(hero);
}

u32 colo_player_object(u32 id)
{
    if (coop_opening) return id;
    int hero = chosen();
    if (hero == MICHAEL || added < 0 || !field_file(hero)) return id;
    for (u32 i = 0; i < sizeof RINTO / sizeof RINTO[0]; i++) if (id == RINTO[i]) {
        if (logging()) colo_log("play as: field model %#x is %s's\n", id, NAMES[hero]);
        fit_people_info(hero);
        return FIELD_ID(hero);
    }
    return id;
}

/* ---- story scenes' cameras ----
 * A scene's camera (one the script places: cameraUpdate's types 1, 2 and 3, a place and a point looked at or a turn) is
 * set where it frames Michael, in the room's own numbers: reading the mayor's letter in Phenac films his face and the
 * letter, the Snag Machine put on in the HQ lab his arm. Each hero is taller than he is (their neck at NECK_Y against his
 * MICHAEL_NECK_Y, their battle model at the field's scale), so the same shot filmed a hero's chest. Once the script has
 * the camera (the player can't move: colo_xd_player_free isn't called that frame), the camera is moved up by how much
 * higher on the hero the part of Michael it looks at would be (his height times the hero's neck against his up to his
 * neck, the hero's neck above it), where its line of sight passes the player: all the way within SCENE_NEAR of the
 * line up the middle of them, none past SCENE_FAR (a shot of someone else), so the shot frames the hero as it framed
 * him. Michael's own frames are as the game draws them. tools/link.py wraps cameraUpdate (game XD only). */
#define MICHAEL_NECK_Y 10.27f   /* rinto_0000's neck joint (30) at rest; his head's top is 14.33 */
#define MICHAEL_TOP_Y 14.33f
static f32 NECK_Y[HEROES] = {14.37f, 13.68f, 13.54f, 13.41f, 12.88f};   /* the neck joints FIT names, at rest */

/* An imported character's numbers (fit.txt: neck joint, chest joint, legs against Michael's, neck height), in Wes's
 * place; a file that doesn't say them leaves Wes's */
static void fit_imported(const char* folder)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/fit.txt", folder);
    FILE* f = fopen(path, "r");
    unsigned neck = 0, chest = 0;
    float legs = 0, neck_y = 0;
    int got = f ? fscanf(f, "%u %u %f %f", &neck, &chest, &legs, &neck_y) : 0;
    if (f) fclose(f);
    if (got != 4 || neck > 255 || chest > 255 || !(legs > 0.2f && legs < 5.0f) || !(neck_y > 1.0f && neck_y < 100.0f)) {
        colo_log("play as: %s doesn't say the imported character's joints; Wes's are used\n", path);
        return;
    }
    FIT[IMPORTED_HERO].neck = (u8)neck; FIT[IMPORTED_HERO].chest = (u8)chest; FIT[IMPORTED_HERO].legs = legs;
    NECK_Y[IMPORTED_HERO] = neck_y;
}
#define SCENE_NEAR 3.0f
#define SCENE_FAR 9.0f
static u32 free_at = ~0u;   /* the retrace the player last could move on */
void colo_xd_player_free(void) { extern u32 VIGetRetraceCount(void); free_at = VIGetRetraceCount(); }

extern void __real_cameraUpdate(void);
extern u8 cameraGetType(void);
extern void cameraGetRotation(gptr rotation);
extern gptr GScameraGetActiveCamera(void);
extern void GScameraGetPosition(gptr camera, gptr position);
extern void GScameraSetPosition(gptr camera, gptr position);
extern void GScameraGetLookAt(gptr camera, gptr up, gptr target);
extern void GScameraLookAt(gptr camera, gptr up, gptr target);
extern void GScameraLoadActiveCameraMatrix(s32 layer);
extern gptr peopleGet(u32 group, u32 id);
extern gptr peopleBiosGetModelPtr(gptr work);
extern u8 GSmodelGetVisibility(gptr model);
extern void peopleGetPos(u32 group, u32 id, gptr out);

/* how much higher the camera goes for a hero: from where it is (e) and looks (t), the player standing at p */
static f32 scene_lift(int hero, const f32 e[3], const f32 t[3], const f32 p[3])
{
    f32 d[3] = {t[0] - e[0], t[1] - e[1], t[2] - e[2]};
    const f32 len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len < 1e-4f) return 0.0f;
    for (int k = 0; k < 3; k++) d[k] /= len;
    /* the nearest the line of sight comes to the line up through the player (straight down on them: no lift) */
    const f32 w[3] = {e[0] - p[0], e[1] - p[1], e[2] - p[2]}, b = d[1], dw = d[0] * w[0] + d[1] * w[1] + d[2] * w[2];
    const f32 denom = 1.0f - b * b;
    if (denom < 1e-3f) return 0.0f;
    f32 y = (w[1] - b * dw) / denom;
    if (y < 0.0f) y = 0.0f;
    if (y > MICHAEL_TOP_Y) y = MICHAEL_TOP_Y;
    const f32 q[3] = {p[0], p[1] + y, p[2]};
    f32 along = (q[0] - e[0]) * d[0] + (q[1] - e[1]) * d[1] + (q[2] - e[2]) * d[2];
    if (along <= 0.0f) return 0.0f;   /* behind the camera */
    f32 apart = 0.0f;
    for (int k = 0; k < 3; k++) { const f32 c = e[k] + along * d[k] - q[k]; apart += c * c; }
    apart = sqrtf(apart);
    if (apart >= SCENE_FAR) return 0.0f;
    f32 weight = 1.0f;
    if (apart > SCENE_NEAR) { const f32 u = (SCENE_FAR - apart) / (SCENE_FAR - SCENE_NEAR); weight = u * u * (3.0f - 2.0f * u); }
    const f32 on_hero = y <= MICHAEL_NECK_Y ? y * NECK_Y[hero] / MICHAEL_NECK_Y : y + NECK_Y[hero] - MICHAEL_NECK_Y;
    return weight * (on_hero - y);
}

void __wrap_cameraUpdate(void)
{
    __real_cameraUpdate();
    const u8 type = cameraGetType();
    if (type < 1 || type > 3) return;
    const int hero = chosen();
    if (hero == MICHAEL || added < 0 || !field_file(hero)) return;
    extern u32 VIGetRetraceCount(void);
    if (VIGetRetraceCount() - free_at <= 2) return;   /* the player walks about: the room's own camera */
    const gptr work = peopleGet(0, 0x64), model = work ? peopleBiosGetModelPtr(work) : 0, camera = GScameraGetActiveCamera();
    if (!model || !camera || !GSmodelGetVisibility(model)) return;
    static gptr v;
    if (!v) v = colo_low_alloc(0x30);
    GScameraGetPosition(camera, v);
    GScameraGetLookAt(camera, v + 0x0C, v + 0x18);
    peopleGetPos(0, 0x64, v + 0x24);
    f32 e[3], t[3], p[3];
    for (int k = 0; k < 3; k++) { e[k] = rdf32(v + k * 4); t[k] = rdf32(v + 0x18 + k * 4); p[k] = rdf32(v + 0x24 + k * 4); }
    if (type == 3) {
        /* turned rather than aimed (GScameraSetRotation: about X, then Y, then Z): it looks down its -Z */
        cameraGetRotation(v + 0x18);
        const f32 x = rdf32(v + 0x18), y = rdf32(v + 0x1C), z = rdf32(v + 0x20);
        f32 f[3] = {-sinf(y) * cosf(x), sinf(x), -cosf(y) * cosf(x)};
        const f32 fx = f[0] * cosf(z) - f[1] * sinf(z), fy = f[0] * sinf(z) + f[1] * cosf(z);
        f[0] = fx; f[1] = fy;
        for (int k = 0; k < 3; k++) t[k] = e[k] + f[k];
    }
    const f32 lift = scene_lift(hero, e, t, p);
    if (lift < 0.01f) return;
    wrf32(v + 4, e[1] + lift);
    GScameraSetPosition(camera, v);
    if (type != 3) {   /* aimed: at a point as much higher */
        for (int k = 0; k < 3; k++) wrf32(v + 0x18 + k * 4, t[k]);
        wrf32(v + 0x1C, t[1] + lift);
        GScameraLookAt(camera, v + 0x0C, v + 0x18);
    }
    GScameraLoadActiveCameraMatrix(-1);
    static f32 logged = -1.0f;
    if (logging() && fabsf(lift - logged) > 0.25f) { colo_log("play as: scene camera %u up %.2f for %s\n", type, lift, NAMES[hero]); logged = lift; }
}

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void put32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u32 align32(u32 v) { return (v + 31) & ~31u; }

static u8* read_file(const char* path, u32* n)
{
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    u8* data = NULL;
    long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (size >= 0x20 && size < (32 << 20) && !fseek(f, 0, SEEK_SET) && (data = malloc((size_t)size)) && fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        data = NULL;
    }
    fclose(f);
    /* an HSD archive: its size first */
    if (data && be32(data) != (u32)size) { free(data); data = NULL; }
    if (data) *n = (u32)size;
    return data;
}

/* ---- the rides between places ----
 * The world map's ride is one model with Michael in it: his scooter (worldmap_char.fsys scooter_0100 to scooter_6100,
 * one for each costume, with Jovi behind him or not, and made over to hover), its rider's skeleton and meshes on a joint
 * of its own. The launcher makes each with the hero in his place (its src/hero-vehicle.js: Michael's meshes taken off,
 * every joint kept, the hero's battle model seated as he sits and moved by the scooter's clips),
 * COLO_HERO_VEHICLES/<hero>/<archive>/<entry>.dat for each of the five (the archive's name without .fsys, the entry's
 * id in 8 hex digits), and an imported character's in COLO_HERO_MODEL/vehicles/<archive>/<entry>.dat. Each is served in
 * place of the disc's entry in every archive that has one (the world map's, Gateon Port's and the people archive's
 * scooter_2100) when it opens, for the hero played then. people_archive.fsys first opens on the title, where a new game's picker can be browsing the heroes, so it gets
 * the hero's only when one is settled. Michael's own (and a file that isn't one) leaves the disc's. */
static u8* vehicle_file(const char* archive, u32 id, u32* n)
{
    int hero = chosen();
    if (hero == MICHAEL || (choosing >= 0 && !strcmp(archive, "people_archive.fsys"))) return NULL;
    const char* folder = getenv("COLO_HERO_VEHICLES");
    const int stem = (int)strlen(archive) - 5;   /* without .fsys */
    char path[1024];
    if (hero == IMPORTED_HERO && imported_folder()) snprintf(path, sizeof path, "%s/vehicles/%.*s/%08x.dat", imported_folder(), stem, archive, id);
    else if (!folder || !*folder || snprintf(path, sizeof path, "%s/%s/%.*s/%08x.dat", folder, NAMES[hero], stem, archive, id) >= (int)sizeof path) return NULL;
    u8* data = read_file(path, n);
    if (data) colo_log("play as: ride %08x from %s\n", id, path);
    return data;
}

/* The records of `archive` (of `count`, listed at `list` in the table of contents `toc`) with a ride for them point at
 * it in `tail`, which follows the archive at `at`; `head` is the table of contents served. How many. */
static u32 vehicle_records(const char* archive, const u8* toc, u32 toc_n, u32 list, u32 count, u8* head, u8** tail, u32* tail_n, u32 at)
{
    u32 done = 0;
    for (u32 k = 0; k < count; k++) {
        u32 r = be32(toc + list + k * 4), n = 0;
        if (r + 0x28 > toc_n) continue;
        u8* data = vehicle_file(archive, be32(toc + r), &n);
        if (!data) continue;
        u32 place = align32(*tail_n);
        *tail = realloc(*tail, place + n);
        memset(*tail + *tail_n, 0, place - *tail_n);
        memcpy(*tail + place, data, n);
        *tail_n = place + n;
        free(data);
        put32(head + r + 4, at + place); put32(head + r + 8, n); put32(head + r + 0xC, be32(toc + r + 0xC) & ~0x80000000u); put32(head + r + 0x14, n);
        done++;
    }
    return done;
}

/* An archive with the rides with the hero on them in place of the disc's (as host/xd/packs.c serves its own): the same
 * table of contents, each such entry pointing past the archive's end, stored uncompressed, and a trailer after them. */
static void serve_vehicles(int entry, const char* name)
{
    u32 off, n; int dir;
    u8 h[0x40];
    if (!colo_fst_entry(entry, &off, &n, &dir) || dir || n < 0x40 || colo_disc_read(h, off, 0x40) != 0x40 || memcmp(h, "FSYS", 4)) return;
    u32 toc_n = be32(h + 0x1C), count = be32(h + 0xC);
    if (toc_n < 0x60 || toc_n > n || toc_n % 0x20) return;
    u8* toc = malloc(toc_n);
    if (!toc || colo_disc_read(toc, off, toc_n) != (s64)toc_n) { free(toc); return; }
    u32 table = be32(toc + 0x18), list = table + 4 <= toc_n ? be32(toc + table) : toc_n;
    u8* head = NULL;
    u8* tail = NULL;
    u32 tail_n = 0, done = 0;
    if (count && list + count * 4 <= toc_n && (head = malloc(toc_n))) {
        memcpy(head, toc, toc_n);
        done = vehicle_records(name, toc, toc_n, list, count, head, &tail, &tail_n, n);
    }
    if (done) {
        u32 pad = align32(tail_n);
        tail = realloc(tail, pad + 0x20);
        memset(tail + tail_n, 0, pad + 0x20 - tail_n);
        memcpy(tail + pad + 0x1C, "FSYS", 4);
        tail_n = pad + 0x20;
        put32(head + 0x20, n + tail_n);
        if (colo_disc_rebuild(entry, head, toc_n, toc_n, tail, tail_n)) { colo_log("play as: %s: %u rides with the hero on them\n", name, done); head = tail = NULL; }
        else colo_log("play as: %s: failed to serve the rides with the hero on them\n", name);
    }
    free(head); free(tail); free(toc);
}

/* people_archive with the heroes' field models added (as host/xd/packs.c's extend_archive): a bigger table of contents,
 * the disc's entries moved along by as much, then ours, stored uncompressed, each with a copy of rinto_0000's record. */
static u32 extend_people(int entry)
{
    u32 off, n; int dir;
    u8 h[0x40];
    if (!colo_fst_entry(entry, &off, &n, &dir) || dir || n < 0x40 || colo_disc_read(h, off, 0x40) != 0x40 || memcmp(h, "FSYS", 4)) return 0;
    u32 toc_n = be32(h + 0x1C), count = be32(h + 0xC);
    if (toc_n < 0x60 || toc_n > n || toc_n % 0x20) return 0;
    u8* toc = malloc(toc_n);
    if (!toc || colo_disc_read(toc, off, toc_n) != (s64)toc_n) { free(toc); return 0; }
    u32 table = be32(toc + 0x18), list = table + 4 <= toc_n ? be32(toc + table) : toc_n, model = 0;
    if (list + count * 4 > toc_n || !count) { free(toc); return 0; }
    /* rinto_0000's record, which ours copy */
    for (u32 k = 0; k < count; k++) {
        u32 r = be32(toc + list + k * 4);
        if (r + FIELD_RECORD <= toc_n && be32(toc + r) == RINTO[0]) model = r;
    }
    u8* files[HEROES] = {0};
    u32 sizes[HEROES] = {0}, added = 0;
    for (int i = 0; model && i < HEROES; i++) if (field_file(i) && (files[i] = read_file(field_file(i), &sizes[i]))) added++;
    if (!added) { free(toc); return 0; }
    u32 new_list = (toc_n + 15) & ~15u, records = (new_list + (count + added) * 4 + 15) & ~15u, names = records + added * FIELD_RECORD;
    u32 toc2 = align32(names + added * 16), delta = toc2 - toc_n;
    u8* head = calloc(1, toc2);
    memcpy(head, toc, toc_n);
    memcpy(head + new_list, toc + list, count * 4);
    for (u32 k = 0; k < count; k++) {
        u32 r = be32(toc + list + k * 4);
        if (r + 8 <= toc_n) put32(head + r + 4, be32(toc + r + 4) + delta);
    }
    u8* tail = NULL;
    u32 tail_n = 0, at = n + delta, k = 0;
    for (int i = 0; i < HEROES; i++) {
        if (!files[i]) continue;
        u32 place = align32(tail_n);
        tail = realloc(tail, place + sizes[i]);
        memset(tail + tail_n, 0, place - tail_n);
        memcpy(tail + place, files[i], sizes[i]);
        tail_n = place + sizes[i];
        free(files[i]);
        u8* r = head + records + k * FIELD_RECORD;
        memcpy(r, toc + model, FIELD_RECORD);
        put32(r, FIELD_ID(i)); put32(r + 4, at + place); put32(r + 8, sizes[i]); put32(r + 0xC, be32(toc + model + 0xC) & ~0x80000000u);
        put32(r + 0x14, sizes[i]); put32(r + 0x24, names + k * 16);
        snprintf((char*)head + names + k * 16, 16, "hero_%s", NAMES[i]);
        put32(head + new_list + (count + k) * 4, records + k * FIELD_RECORD);
        k++;
    }
    /* and its scooter_2100, the hero's when one is settled */
    u32 rides = vehicle_records("people_archive.fsys", toc, toc_n, list, count, head, &tail, &tail_n, at);
    if (rides) colo_log("play as: people_archive: %u rides with the hero on them\n", rides);
    u32 pad = align32(tail_n);
    tail = realloc(tail, pad + 0x20);
    memset(tail + tail_n, 0, pad + 0x20 - tail_n);
    memcpy(tail + pad + 0x1C, "FSYS", 4);
    tail_n = pad + 0x20;
    put32(head + 0xC, count + k); put32(head + 0x1C, toc2); put32(head + 0x20, n + delta + tail_n);
    put32(head + table, new_list);
    if (table + 12 <= toc_n && be32(toc + table + 8) == toc_n) put32(head + table + 8, toc2);
    if (colo_disc_rebuild(entry, head, toc2, toc_n, tail, tail_n)) colo_log("play as: people_archive: %u heroes' field models added\n", k);
    else { colo_log("play as: people_archive: failed to add %u heroes' field models\n", k); free(head); free(tail); k = 0; }
    free(toc);
    return k;
}

/* Each hero's height against Michael's, for the camera (colo_xd_hero_camera_scale): given at the end of their
 * COLO_HERO_FIELD/<name>.pkx, 0 for none */
static f32 camera_scale[HEROES];
#define SCALE_MAGIC 0x43484353u   /* CHCS, then the scale (a big-endian float) and 8 bytes of 0 */
#define SCALE_SIZE 0x10u

/* The hero's battle model with Michael's snag clips (COLO_HERO_FIELD/<name>.pkx, an XD pkx: the model's size first and
 * type 0xC at 0x1A), the caller's to free, or NULL. The launcher's src/hero-snag.js adds the scale after it, which isn't
 * served. */
static u8* snag_file(int hero, u32* n, f32* scale)
{
    const char* folder = getenv("COLO_HERO_FIELD");
    char path[1024];
    if (hero == IMPORTED_HERO && imported_folder()) snprintf(path, sizeof path, "%s/battle.pkx", imported_folder());
    else if (!folder) return NULL;
    else snprintf(path, sizeof path, "%s/%s.pkx", folder, NAMES[hero]);
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    u8* data = NULL;
    long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (size >= 0x100 && size < (16 << 20) && !fseek(f, 0, SEEK_SET) && (data = malloc((size_t)size)) && fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        data = NULL;
    }
    fclose(f);
    *scale = 0;
    if (data && size >= 0x100 + SCALE_SIZE && be32(data + size - SCALE_SIZE) == SCALE_MAGIC) {
        u32 bits = be32(data + size - SCALE_SIZE + 4);
        f32 f;
        memcpy(&f, &bits, 4);
        if (f > 0.5f && f < 2.5f) *scale = f;
        size -= SCALE_SIZE;
    }
    if (data && (!be32(data) || be32(data) > (u32)size || (data[0x1A] << 8 | data[0x1B]) != 0xC)) { free(data); data = NULL; }
    if (data) *n = (u32)size;
    return data;
}

/* battleCameraStartWaza's question (patches/series-xd/282-xd-hero-camera.patch): how much bigger to make the camera's
 * moves about a battle model. Michael's snag model (0x42, 0x43 in his other costume) films his close-ups, which the
 * Aura Reader's reveal and the Snag Ball's throw show: the hero's, which has his moves (hero-snag.js), is taller than he
 * is, so they are filmed as far away again as the hero is taller, and frame the hero's face and hand as they frame his.
 * The trainer's own model isn't: its moves, the Poké Ball's throw, are filmed from afar, and the ball flies where
 * Michael's does. */
f32 colo_xd_hero_camera_scale(u16 model, u8 pokemon)
{
    if (pokemon || (model != 0x42 && model != 0x43)) return 1.0f;
    int hero = chosen();
    if (hero == MICHAEL || camera_scale[hero] <= 0) return 1.0f;
    return camera_scale[hero];
}

/* The game is opening a file (host/dvd.c, through host/xd/online.c's colo_hd_models_open) */
void colo_xd_player_open(int entry, const char* name)
{
    extern u8* colo_xd_serve_pkx(int entry, u32 resource, const u8* pkx, u32 pkx_n, const char* label);   /* host/xd/online.c */
    static u8* served[HEROES];
    for (int i = 0; i < HEROES; i++) {
        if (served[i] || strcmp(name, BATTLE_ARCHIVE[i])) continue;
        u32 n = 0;
        f32 scale = 0;
        u8* pkx = snag_file(i, &n, &scale);
        if (!pkx) return;
        char label[16];
        snprintf(label, sizeof label, "hero_%s", NAMES[i]);
        if ((served[i] = colo_xd_serve_pkx(entry, BATTLE[i].resource, pkx, n, label))) {
            camera_scale[i] = scale;
            colo_log("play as: %s has %s's snag clips (camera x%.3f)\n", name, NAMES[i], scale > 0 ? scale : 1.0f);
        }
        free(pkx);
        return;
    }
    static int rides[2];
    if (!strcmp(name, "worldmap_char.fsys") || !strcmp(name, "d3_out.fsys")) {
        int* done = &rides[name[0] == 'd'];
        if (!*done) { *done = 1; serve_vehicles(entry, name); }
        return;
    }
    if (added || strcmp(name, "people_archive.fsys")) return;
    added = extend_people(entry) ? 1 : -1;   /* without them, Michael stays */
}

/* ---- the picker ---- */

extern s32 menuModelInit(gptr model, s32 w, s32 h);
extern s32 menuModelLoad(gptr model, s32 id);
extern s32 menuModelFree(gptr model);
extern s32 menuModelSetMotion(gptr model, s32 motion);
extern gptr menuModelRender(gptr model);
extern void menuModelAdjustCamera(gptr model);
extern void menuModelSetSize(gptr model, s32 x, s32 y, s32 w, s32 h);
extern void menuModelSetClip(gptr model, u32 clip);
extern void menuModelSetAngle(gptr model, gptr angle);
extern void menuModelSetZoom(gptr model, f32 zoom);
extern void menuModelSetOffset(gptr model, gptr offset);
extern gptr windowGetKeyInfo(void);
extern void winMsgOpen(s32 kind, u32 message, s32 a, s32 b);
extern void winMsgClose(s32 a);
extern s8 menuSubOpenYesNo(s32 a, s32 x, s32 y, s32 b);
extern gptr GSmsgOpen(gptr group);
extern s32 GSmsgGetRect(u32 key);
extern s32 GSmsgPrint2(s32 layer, s32 x, s32 y, u32 color, u32 key);
extern void menuSubDrawTile(s32 layer, s32 x, s32 y, s32 w, s32 h, gptr color);
extern void spriteSetOffset(s32 layer, s16 x, s16 y);
extern void spriteClearScissor(s32 layer);
extern void spriteClearEnv(s32 layer);
extern void spriteSetEnv(s32 layer);
extern void GSgfxSetupRenderAndSelect(gptr vf);
extern gptr GSgfxVFBuildTemp(s32 a, s32 b, s32 c, s32 d, s32 e, s32 f, s32 g, s32 h, s32 i);
extern void GSgfxSetTUnitUserColorArg(u8 unit, u32 a, u32 b, u32 c, u32 d);
extern void GSgfxSetTUnitUserColorOp(u8 unit, u32 op, u32 bias, u32 scale, u8 clamp, u32 reg);
extern void GSgfxSetTUnitUserAlphaArg(u8 unit, u32 a, u32 b, u32 c, u32 d);
extern void GSgfxSetTUnitUserAlphaOp(u8 unit, u32 op, u32 bias, u32 scale, u8 clamp, u32 reg);
extern void GSgfxSelectTexture(u8 map, gptr texture);
extern void GSgfxSetPrimitiveType(u32 type);
extern void GSgfxBeginSurface(u16 count);
extern void GSgfxVertex2f(f32 x, f32 y);
extern void GSgfxColor4u8(u8 r, u8 g, u8 b, u8 a);
extern void GSgfxTexCoord2f(f32 s, f32 t);
extern void GSgfxEndSurface(void);
extern void GSprimSetBlendMode(s32 mode);
extern gptr menuDataBiosGetPtr(s32 id);
extern gptr menuSeBiosGetPtr(u32 table);
extern u16 menuSeBiosGetSndId(gptr table, s32 event);
extern void GSsndPlayNow(u16 sound);
extern void GSthreadSwitch(void);
extern gptr colo_low_alloc(u32 size);

enum {
    MSG_GROUP = 0x7CA, TEXT_ROOM = 96,
    M_HEAD = 1, M_HINT, M_NAME = 0x10, M_FROM = 0x20, M_ASK = 0x30,
    K_LEFT = 0x4, K_RIGHT = 0x8, K_A = 0x10,
    SOUND_MENU = 0x35, SE_MOVE = 1, SE_DECIDE = 2,
    LAYER = 7,
    /* in the game's 640x480, on the name screen, whose model stands at the left (menuNameEntryBackDrawHumanModel):
     * arrows either side of it, and a panel with the question, the hero's name and game, and the hint at the right */
    ARROW_L = 30, ARROW_R = 262, ARROW_Y = 250, ARROW = 16,
    PANEL_X = 316, PANEL_Y = 150, PANEL_W = 300, PANEL_H = 150,
    FADE_FRAMES = 8, IDLE = 3
};
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))
#define MESSAGES 0x804E8348u   /* _pMw: the message system, its first group at +4 */
#define MICHAEL_FIELD 0x16C90400u
/* the picker's order: Michael, XD's own, first */
static const int ORDER[HEROES + 1] = {MICHAEL, 0, 1, 2, 3, 4};

static struct {
    int shown, at;
    float frames;   /* since shown, in 60 fps frames (colo_vi_frame_share: half a one each at 120 fps) */
    gptr model, color;
} pk;

/* text (UTF-8, é the only character past ASCII here) as the game's UTF-16 big-endian with no end, at out (0 measures) */
static u32 encode(const char* text, gptr out)
{
    u32 n = 0;
    for (const char* c = text; *c; c++) {
        u32 u = (u8)*c;
        if ((u & 0xE0) == 0xC0 && c[1]) { u = (u & 0x1F) << 6 | ((u8)c[1] & 0x3F); c++; }
        if (out) { wr8(out + n, (u8)(u >> 8)); wr8(out + n + 1, (u8)u); }
        n += 2;
    }
    return n;
}

/* the picker's texts, in a message group of the port's own, joined to the game's (as host/starters.c's) */
static gptr msg_group;
static void make_messages(void)
{
    enum { MAX = 2 + 3 * (HEROES + 1) };
    u32 keys[MAX], n = 0, size;
    char text[MAX][TEXT_ROOM];
    keys[n] = M_HEAD; snprintf(text[n++], TEXT_ROOM, "Who will you play as?");
    keys[n] = M_HINT; snprintf(text[n++], TEXT_ROOM, "Left/Right: Choose     A: OK");
    for (int i = 0; i <= HEROES; i++) { keys[n] = M_NAME + (u32)i; snprintf(text[n++], TEXT_ROOM, "%s", LABELS[i]); }
    for (int i = 0; i <= HEROES; i++) { keys[n] = M_FROM + (u32)i; snprintf(text[n++], TEXT_ROOM, "%s", FROM[i]); }
    for (int i = 0; i <= HEROES; i++) { keys[n] = M_ASK + (u32)i; snprintf(text[n++], TEXT_ROOM, "Play as %s?", LABELS[i]); }
    size = 0x10 + n * 8;
    for (u32 i = 0; i < n; i++) size += encode(text[i], 0) + 2;
    msg_group = colo_low_alloc(size);
    memset(G(msg_group), 0, size);
    wr16(msg_group, MSG_GROUP);
    wr16(msg_group + 4, (u16)n);
    /* the keys in order, as the game looks a key up (a binary search) */
    u32 at = 0x10 + n * 8;
    for (u32 i = 0; i < n; i++) {
        wr32(msg_group + 0x10 + i * 8, keys[i]);
        wr32(msg_group + 0x14 + i * 8, at);
        at += encode(text[i], msg_group + at) + 2;
    }
}

static void attach_messages(void)
{
    gptr system = rd32(MESSAGES);
    if (!system || !rd32(system + 4)) return;
    if (!msg_group) make_messages();
    for (gptr g = rd32(system + 4); g; g = rd32(g + 8)) {
        if (g == msg_group || rd16(g) == MSG_GROUP) return;
        if (rd16(g) == 0) wr8(msg_group + 3, rd8(g + 3));   /* the font of the game's first group */
    }
    GSmsgOpen(msg_group);
}

/* a menu's sound (menuPlaySe plays one only while its menu is shown): menu `id`'s sound table */
static void play_se(u32 id, s32 event)
{
    gptr data = menuDataBiosGetPtr((s32)id), table = data ? menuSeBiosGetPtr(rd8(data + 1) >> 4) : 0;
    u16 sound = table ? menuSeBiosGetSndId(table, event) : 0;
    if (sound) GSsndPlayNow(sound);
}

/* XD's plain panel (menuSubDrawTile has one colour): a gradient is strips of them */
static void quad(s32 x, s32 y, s32 w, s32 h, u32 top, u32 bottom)
{
    if (w <= 0 || h <= 0) return;
    s32 strips = top == bottom || h < 16 ? 1 : h / 8;
    for (s32 i = 0; i < strips; i++) {
        s32 y0 = y + h * i / strips, y1 = y + h * (i + 1) / strips;
        u32 c = 0;
        for (int k = 0; k < 32; k += 8) {
            s32 t = (s32)(top >> k & 0xFF), b = (s32)(bottom >> k & 0xFF);
            c |= (u32)(t + (b - t) * (2 * i + 1) / (2 * strips)) << k;
        }
        wr32(pk.color, c);
        menuSubDrawTile(LAYER, x, y0, w, y1 - y0, pk.color);
    }
}

/* an arrow, its tip at x pointing left (dir -1) or right (1): steps of panels */
static void arrow(s32 x, s32 y, s32 dir, u32 color)
{
    for (s32 i = 0; i < ARROW; i += 2) {
        s32 h = (ARROW - i) * 2;
        quad(dir > 0 ? x - ARROW + i : x + ARROW - i - 2, y - h / 2, 2, h, color, color);
    }
}

static void print_centered(s32 x, s32 w, s32 y, u32 color, u32 key)
{
    GSmsgPrint2(LAYER, x + (w - (GSmsgGetRect(key) >> 16)) / 2, y, color, key);
}

static void draw_picker(void)
{
    u32 a = pk.frames >= FADE_FRAMES ? 255 : (u32)(255 * pk.frames / FADE_FRAMES);
    u32 white = 0xFFFFFF00u | a, gold = 0xFFE06000u | a, faint = 0xFFFFFF00u | (a * 0xB0 / 255), dark = 0x08161E00u | (a * 0xD8 / 255);
    int hero = ORDER[pk.at];
    arrow(ARROW_L, ARROW_Y, -1, gold);
    arrow(ARROW_R, ARROW_Y, 1, gold);
    quad(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, dark, dark);
    quad(PANEL_X, PANEL_Y, PANEL_W, 2, 0xB8D8E800u | (a * 0xC0 / 255), 0xB8D8E800u | (a * 0xC0 / 255));
    quad(PANEL_X, PANEL_Y + PANEL_H - 2, PANEL_W, 2, 0xB8D8E800u | (a * 0xC0 / 255), 0xB8D8E800u | (a * 0xC0 / 255));
    print_centered(PANEL_X, PANEL_W, PANEL_Y + 12, white, MSG(M_HEAD));
    print_centered(PANEL_X, PANEL_W, PANEL_Y + 46, gold, MSG(M_NAME + (u32)hero));
    print_centered(PANEL_X, PANEL_W, PANEL_Y + 70, faint, MSG(M_FROM + (u32)hero));
    s32 dots = (HEROES + 1) * 14 - 6, dx = PANEL_X + (PANEL_W - dots) / 2;
    for (int i = 0; i <= HEROES; i++) quad(dx + i * 14, PANEL_Y + 98, 8, 8, i == pk.at ? gold : 0xFFFFFF00u | (a / 3), i == pk.at ? gold : 0xFFFFFF00u | (a / 3));
    print_centered(PANEL_X, PANEL_W, PANEL_Y + 118, faint, MSG(M_HINT));
}

/* The menu daemon's pass before the windows (host/starters.c wraps menuOffScreenDraw): the picker, under the yes/no */
void colo_xd_player_draw(void)
{
    if (!pk.shown) return;
    spriteSetOffset(LAYER, 0, 0);
    spriteClearScissor(LAYER);
    spriteSetEnv(LAYER);
    draw_picker();
    pk.frames += colo_vi_frame_share();
    spriteClearEnv(LAYER);
}

/* the hero's model on the name screen (its own menu model): its standing clip, as the name screen asks for Michael's */
static void show_hero(int hero)
{
    /* menuModelLoad changes over to another model itself, once it has loaded on the renderer's thread */
    menuModelLoad(pk.model, hero == MICHAEL ? (s32)MICHAEL_FIELD : (s32)FIELD_ID(hero));
    menuModelSetMotion(pk.model, IDLE);
}

static int ask(int hero)
{
    winMsgOpen(2, MSG(M_ASK + (u32)hero), 1, 1);
    s8 answer = menuSubOpenYesNo(0, 0x3C, 0xA6, 0);   /* the cursor on YES */
    winMsgClose(1);
    return answer == 0;
}

/* the names the name screen offers (ModeData[0]: the title's new game), Michael's three, or the hero's own */
#define MODE_DATA 0x802EA910u
static u32 own_names[2], names_list;
static void offer_names(int hero)
{
    if (!own_names[0]) { own_names[0] = rd32(MODE_DATA + 8); own_names[1] = rd32(MODE_DATA + 12); }
    if (hero == MICHAEL) { wr32(MODE_DATA + 8, own_names[0]); wr32(MODE_DATA + 12, own_names[1]); return; }
    if (!names_list) names_list = colo_low_alloc(4);
    wr32(names_list, MSG(M_NAME + (u32)hero));
    wr32(MODE_DATA + 8, names_list);
    wr32(MODE_DATA + 12, 1);
}

/* A new game's name screen, once it has faded in and before it offers names (menuNameEntry for the title's mode 0:
 * patches/series-xd/281-xd-play-as.patch): who to play as. `model` is the screen's own, which shows each hero. */
void colo_xd_player_choose(gptr model)
{
    const char* e = getenv("COLO_CHOOSE_HERO");
    choosing = -1;
    if ((e && !strcmp(e, "0")) || env_hero() >= 0 || colo_online_enabled()) { offer_names(env_hero() >= 0 ? env_hero() : MICHAEL); return; }
    int any = 0;
    for (int i = 0; i < HEROES; i++) any |= field_file(i) != NULL;
    if (!any) { offer_names(MICHAEL); return; }   /* the launcher gave no field models: Michael, as before */
    attach_messages();
    if (!pk.color) pk.color = colo_low_alloc(4);
    pk.model = model;
    pk.at = 0;
    pk.frames = 0;
    pk.shown = 1;
    if (logging()) colo_log("play as: choosing\n");
    for (;;) {
        GSthreadSwitch();
        gptr keys = windowGetKeyInfo();
        u16 press = keys ? rd16(keys + 4) : 0, repeat = keys ? rd16(keys + 6) : 0;
        u16 held = press | repeat;
        if (held & (K_LEFT | K_RIGHT)) {
            int n = HEROES + 1;
            pk.at = (pk.at + (held & K_RIGHT ? 1 : n - 1)) % n;
            play_se(SOUND_MENU, SE_MOVE);
            show_hero(ORDER[pk.at]);
        } else if (press & K_A) {
            play_se(SOUND_MENU, SE_DECIDE);
            if (ask(ORDER[pk.at])) break;
        }
    }
    choosing = ORDER[pk.at];
    pk.shown = 0;
    offer_names(choosing);
    if (logging()) colo_log("play as: chose %s\n", LABELS[choosing]);
}

/* Test aid: COLO_PLAYER_STAMP=1 stamps the save in use with COLO_PLAYER's hero, once the player can first move
 * (host/xd/warp.c), so that a save made then keeps it: for trying the memory card's pack. */
void colo_xd_player_test_stamp(void)
{
    gptr reserve = savedataGetStatus(0, RESERVE1);
    if (!getenv("COLO_PLAYER_STAMP") || !reserve || env_hero() < 0) return;
    write_stamp(reserve + STAMP_AT, env_hero());
    colo_log("play as: test stamp (%s) written into the save in use\n", LABELS[env_hero()]);
}

