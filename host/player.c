/* Play as: walk the story as one of the Game Boy Advance heroes Colosseum already has, rather than Wes. Mt. Battle
 * shows a player who brought a Ruby/Sapphire or FireRed/LeafGreen team as that game's hero, in the field and in battle,
 * so the game has both models of each of them: Brendan, May, Red and Leaf.
 *
 * Choosing: a new game from the title asks who to play as before the name screen (colo_player_choose, from
 * titleMenuMain: patches/series/170-play-as.patch). The picker shows each hero's own model turning on the menu's
 * model renderer (menuModelInit, as the name screen shows Wes), Left and Right go through them, A asks "Play as ...?".
 * The choice goes in the save (a stamp in the save body, below), so it is the save's hero from then on, on every
 * launch; a save without the stamp (every save made before, and Wes's) is Wes's. The original game and Dolphin never
 * read the stamp, so there the save plays as Wes. COLO_CHOOSE_HERO=0 asks nothing (a new save is Wes's).
 * COLO_PLAYER=wes, brendan, may, red or leaf (or 0-4) plays as that hero whatever the save says, asks nothing, and
 * stamps a new save with it: the launcher's Customize page sets it ("Play the story as"), so a save made before, or as
 * another hero, can be played as the one chosen there; the save's own stamp is left as it is.
 *
 * The field: heroMoveInit opens the hero (people object 100) as Wes, 0xF70400, unless flag 0x8AE is set and the floor is
 * one of Mt. Battle's, where a table (lbl_80272A10) gives the hero of the saved battle team's game. heroMoveGetKenObjID
 * answers the same, and floor.c (fn_801123D4) loads that model from the people archive into group 0x9A whenever it
 * isn't Wes, before the floor's people are opened. patches/series/170-play-as.patch passes both answers through
 * colo_player_hero, which turns Wes into the chosen hero, so the game loads and opens it as it does in Mt. Battle.
 * The field models have their own skeletons and seven clips to Wes's eleven: idle, walk and run are the same clips
 * (0-3); 4-6 are others and 7-10 are missing, which GSmodelSetAnimIndex ignores (cutscenes that play those on the hero
 * show the hero standing). HD models (host/hdmodels.c) go by the model's own id, and all four have HD versions.
 *
 * Menus: the name screen, Continue's trainer card and the P*DA ask the menu's model renderer for Wes by id
 * (menuPokemonModelRequestById, wrapped), which gets the chosen hero instead. Its model is opened from what is loaded
 * (GSresFindById), so on the title (the picker, the name screen, Continue) the hero's file is loaded into group 0x9A
 * as floor.c would; in the field it is there already. The picker lets go of what it loaded once the name is entered
 * (colo_player_named); Continue leaves it for the field, which then has the hero it would have loaded.
 *
 * Battles: a trainer's battle model is the index fightTrainerCreateSequence reads from its record (status 9) into
 * lbl_80370840: 1 is Wes, 2 Brendan, 3 May, 10 Leaf, 11 Red. wazaSequenceTrainerCreate is wrapped: index 1 makes the
 * chosen hero's model. A menu over a battle (the bag, the party) saves the battle's models and remakes them from their
 * sequences' own indices when it closes (fightGSfloorPopData), so the hero's index is caught too. The GBA heroes' models
 * never snag, so their slot 7 (Wes's Snag Machine throw, which the Snag Ball's throw plays) is empty and would leave
 * them standing still while the ball flies; each made sequence's slot 7 becomes a copy of its slot 1, the Poke Ball
 * throw. Slot 6 (Wes's other Snag clip) stays empty: an empty slot plays the idle clip. Wes's slot 7 clip is one long
 * move (he raises the Snag Machine, the ball turns into a Snag Ball in close-up, then he throws); the battle's camera
 * keeps that close-up, which with a GBA hero shows the wall behind them for about a second before they throw, on the
 * same beat as Wes. The heroes' own index is also another player's in Battle Mode, who gets the same slot 7.
 *
 * The world map's ride: the hero rides Wes's motorcycle in his place (below, the rides between places).
 *
 * What stays Wes: the opening (he rides in on the bike in the movie), every movie and the cutscene-only models.
 * Online battles don't use the save's hero: there each player battles as the hero the launcher says (look lines,
 * host/online.c), the one they chose on its Customize page and in their colours, which both games show alike. */
#include "colo.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern int colo_online_enabled(void);   /* host/online.c */

#define WES_FIELD 0x00F70400u
#define WES_BATTLE 1u

typedef struct { const char* name; const char* label; const char* from; u32 field; u32 battle; } Hero;
static const Hero HEROES[] = {
    {"wes", "WES", "POKéMON Colosseum", WES_FIELD, WES_BATTLE},
    {"brendan", "BRENDAN", "POKéMON Ruby and Sapphire", 0x0D220400u, 2},   /* agb_m_b1, pkx_agb_m_a1 */
    {"may", "MAY", "POKéMON Ruby and Sapphire", 0x031E0400u, 3},           /* agb_f_b1, pkx_agb_f_a1 */
    {"red", "RED", "POKéMON FireRed and LeafGreen", 0x0D270400u, 11},      /* akami_m_b1, pkx_akami_m_a1 */
    {"leaf", "LEAF", "POKéMON FireRed and LeafGreen", 0x0D260400u, 10},    /* akami_f_b1, pkx_akami_f_a1 */
};
#define NHEROES (int)(sizeof HEROES / sizeof HEROES[0])

static int logging(void)
{
    static int on = -1;
    if (on < 0) on = getenv("COLO_PLAYER_LOG") != NULL;
    return on;
}

/* ---- the choice, kept in the save ---- */

#define CURRENT_SAVE 0x8047ADB8u   /* the save in use */
#define STAMP 0x1DFC0u             /* in the save body: after save anywhere's (0x1DFA0, 0x20 bytes), up to its end (0x1DFD0) */
#define STAMP_SIZE 0x10u
#define STAMP_MAGIC 0x43504852u    /* CPHR */
#define STAMP_VERSION 1u
#define CHECK 0x4E20C0DEu

static u32 stamp_check(gptr at)
{
    u32 h = CHECK;
    for (u32 i = 0; i < 12; i += 4) h = (h ^ rd32(at + i)) * 0x01000193u;
    return h;
}

/* the hero a save is stamped with, 0 (Wes) for none */
static int stamp_hero(gptr save)
{
    gptr at = save + STAMP;
    if (!save || rd32(at) != STAMP_MAGIC || rd8(at + 4) != STAMP_VERSION || rd32(at + 12) != stamp_check(at)) return 0;
    int hero = rd8(at + 5);
    return hero < NHEROES ? hero : 0;
}

/* Wes's save has no stamp, as a save of the original game */
static void write_stamp(gptr save, int hero)
{
    gptr at = save + STAMP;
    memset(G(at), 0, STAMP_SIZE);
    if (!hero) return;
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
        if (e && *e) {
            for (int i = 0; i < NHEROES; i++)
                if (!strcasecmp(e, HEROES[i].name) || (e[0] == '0' + i && !e[1])) pick = i;
            if (pick >= 0) colo_log("play as: %s (COLO_PLAYER)\n", HEROES[pick].name);
        }
    }
    return pick;
}

static int choosing = -1;   /* a new game's hero, from the picker until its save is made */

static int chosen(void)
{
    if (colo_online_enabled()) return 0;
    int e = env_hero();
    if (e >= 0) return e;
    int hero = choosing >= 0 ? choosing : stamp_hero(rd32(CURRENT_SAVE));
    static int last = 0;
    if (hero != last && logging()) colo_log("play as: %s\n", HEROES[hero].name);
    last = hero;
    return hero;
}

static int choose_enabled(void)
{
    const char* e = getenv("COLO_CHOOSE_HERO");
    return !(e && !strcmp(e, "0"));
}

/* A save made (savedataCreate, wrapped in host/randomizer.c): the title's new game is the hero chosen for it, any other
 * save made afresh is Wes's. */
void colo_player_created(gptr save, int new_game)
{
    if (!save) return;
    int hero = 0;
    if (new_game) hero = env_hero() >= 0 ? env_hero() : choosing > 0 ? choosing : 0;
    write_stamp(save, hero);
    if (new_game && logging()) colo_log("play as: the new save is %s's\n", HEROES[hero].name);
    choosing = -1;
}

/* ---- the hero's file, loaded for the menu's model renderer on the title ---- */

#define GROUP 0x9A   /* the resident group floor.c loads a hero who isn't Wes into */
extern s32 fn_8017B2CC(s32 group);              /* the group's state: 0 loaded, 1 loading, -1 empty */
extern void fsysRequestEntry(s32 group, u32 id);
extern void fn_800F915C(s32 group);
extern void GSresReleaseById(s32 group);
extern gptr GSresFindById(u32 id);
extern void _threadSwitch(void);

static u32 loaded;   /* the hero's file this loaded into the group, 0 for none */

static void let_go(void)
{
    if (!loaded) return;
    while (fn_8017B2CC(GROUP) == 1) _threadSwitch();
    if (fn_8017B2CC(GROUP) == 0) { fn_800F915C(GROUP); GSresReleaseById(GROUP); }
    if (logging()) colo_log("play as: let go of %08X\n", loaded);
    loaded = 0;
}

/* the model with this id can be opened (GSresFindById), loading it into the group if need be */
static int make_ready(u32 id)
{
    if (GSresFindById(id)) return 1;
    if (fn_8017B2CC(GROUP) != -1) {
        if (!loaded) return 0;   /* the group is the game's */
        let_go();
    }
    fsysRequestEntry(GROUP, id);
    for (int frames = 0; frames < 600; frames += colo_vi_whole_frame()) {
        s32 state = fn_8017B2CC(GROUP);
        if (state == 0) break;
        if (state < 0) return 0;
        _threadSwitch();
    }
    loaded = id;
    if (logging()) colo_log("play as: loaded %08X\n", id);
    return GSresFindById(id) != 0;
}

/* The menu's model renderer asked for a people model: Wes is the chosen hero. */
extern s32 __real_menuPokemonModelRequestById(gptr model, u32 id);
s32 __wrap_menuPokemonModelRequestById(gptr model, u32 id)
{
    int hero = chosen();
    if (hero && id == WES_FIELD && make_ready(HEROES[hero].field)) id = HEROES[hero].field;
    return __real_menuPokemonModelRequestById(model, id);
}

/* ---- the picker ---- */

extern s32 menuModelInit(gptr model, s32 w, s32 h);
extern s32 menuModelTerm(gptr model);
extern s32 menuModelFree(gptr model);
extern s32 menuModelSetMotion(gptr model, u32 motion);
extern gptr menuModelRender(gptr model);
extern gptr peopleInfoBiosGetPtr(u32 id);
extern void fn_8018F4C8(gptr bios, s32 kind, gptr motion, gptr other);
extern void GSmodelSetRotation(gptr model, gptr rotation);
extern void GScameraGetPerspective(gptr camera, gptr fov, gptr aspect, gptr near, gptr far);
extern void GScameraSetPerspective(gptr camera, f32 fov, f32 aspect, f32 near, f32 far);
extern gptr windowGetKeyInfo(void);
extern void menuPlaySe(u32 id, s32 event);
extern void winMsgOpen(s32 kind, u32 message, s32 a, s32 b);
extern void winMsgClose(s32 a);
extern s8 menuSubOpenYesNo(s32 a, s32 x, s32 y, s32 b);
extern s32 GSmsgPrintColor(s32 x, s32 y, s32 color, u32 key);
extern s32 GSmsgGetRect(u32 key);
extern gptr GSmsgOpen(gptr group);
extern void fn_800FE6D0(s16 x, s16 y);
extern void fn_800FE6AC(gptr x, gptr y);
extern void fn_800FE35C(void);
extern void spriteSetEnv(void);
extern void fn_8001E644(s32 x, s32 y, s32 width, s32 height, u8 alpha);
extern void gfxSetFlags(s32 flags);
extern void gfxClearFlags(s32 flags);
extern void gfxSetBlendMode(s32 a, s32 b, s32 c);
extern void gfxLoadTexture(s32 slot, gptr texture);
extern void gfxSetPrimitive(s32 primitive);
extern void gfxSetVtxDesc(gptr desc);
extern void gfxBegin(s32 count);
extern void gfxVtxPos2s16(s32 x, s32 y);
extern void gfxVtxColor4u8(s32 slot, u32 r, u32 g, u32 b, u32 a);
extern void gfxVtxTexCoord(s32 slot, f32 u, f32 v);
extern void gfxEnd(void);

enum {
    MSG_GROUP = 0x7CA, TEXT_ROOM = 96,
    M_HEAD = 1, M_HINT, M_NAME = 0x10, M_FROM = 0x20, M_ASK = 0x30,
    K_LEFT = 0x4, K_RIGHT = 0x8, K_A = 0x10,
    SOUND_MENU = 0xAA, SE_MOVE = 1, SE_DECIDE = 2,
    /* in the game's 640x480: the model's picture (its texture's size), the name under it, arrows beside it */
    MODEL_W = 288, MODEL_H = 320, MODEL_X = (640 - MODEL_W) / 2, MODEL_Y = 62,
    NAME_W = 400, NAME_X = (640 - NAME_W) / 2, NAME_Y = MODEL_Y + MODEL_H + 2, NAME_H = 46,
    HEAD_W = 400, HEAD_X = (640 - HEAD_W) / 2, HEAD_Y = 30,
    ARROW = 18, ARROW_GAP = 26,
    FADE_FRAMES = 8, TURN_FRAMES = 600   /* a whole turn of the model */
};
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))
#define VTX_COLOR 0x80314E08u     /* lbl_80314E08: position and colour */
#define VTX_TEXTURE 0x80314F98u   /* lbl_80314F98: position, colour and texture */
#define MESSAGES 0x80478B08u      /* the message system, its first group at +8 */
#define MODEL_SIZE 0x48           /* a menu model (menuModelInit) */
#define NAME_CHOICES 0x80266DE0u   /* lbl_80266DC0's first list (+0x18): the names the name screen offers a player, and how many */
#define ZOOM 0.72f                /* its camera's field of view, of the loader's */

static struct {
    int shown, at;
    float frames;          /* since shown, in 60 fps frames (colo_vi_frame_share) */
    gptr model, scratch;   /* the menu model; game memory for what the game writes out */
    gptr names;            /* the name the name screen offers a GBA hero */
    float turning;         /* 60 fps frames since the shown hero's model was asked for */
    int zoomed;            /* its camera is drawn in */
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

/* the picker's texts, in a message group of the port's own (as host/starters.c's), joined to the game's */
static gptr msg_group;
static void make_messages(void)
{
    enum { MAX = 2 + 3 * 8 };
    u32 keys[MAX], n = 0, size;
    char text[MAX][TEXT_ROOM];
    keys[n] = M_HEAD; snprintf(text[n++], TEXT_ROOM, "Who will you play as?");
    keys[n] = M_HINT; snprintf(text[n++], TEXT_ROOM, "Left/Right: Choose     A: OK");
    for (int i = 0; i < NHEROES; i++) { keys[n] = M_NAME + i; snprintf(text[n++], TEXT_ROOM, "%s", HEROES[i].label); }
    for (int i = 0; i < NHEROES; i++) { keys[n] = M_FROM + i; snprintf(text[n++], TEXT_ROOM, "%s", HEROES[i].from); }
    for (int i = 0; i < NHEROES; i++) { keys[n] = M_ASK + i; snprintf(text[n++], TEXT_ROOM, "Play as %s?", HEROES[i].label); }
    size = 0x10 + n * 8;
    for (u32 i = 0; i < n; i++) size += encode(text[i], 0) + 2;
    msg_group = colo_low_alloc(size);
    memset(G(msg_group), 0, size);
    wr16(msg_group, MSG_GROUP);
    wr16(msg_group + 4, (u16)n);
    /* the keys are made in order, as the game looks a key up (a binary search) */
    u32 at = 0x10 + n * 8;
    for (u32 i = 0; i < n; i++) {
        wr32(msg_group + 0x10 + i * 8, keys[i]);
        wr32(msg_group + 0x14 + i * 8, at);
        at += encode(text[i], msg_group + at) + 2;
    }
}

static int attach_messages(void)
{
    gptr system = rd32(MESSAGES);
    if (!system || !rd32(system + 8)) return 0;
    if (!msg_group) make_messages();
    for (gptr g = rd32(system + 8); g; g = rd32(g + 8)) {
        if (g == msg_group || rd16(g) == MSG_GROUP) return 1;
        if (rd16(g) == 0) wr8(msg_group + 3, rd8(g + 3));   /* the font of the game's first group */
    }
    GSmsgOpen(msg_group);
    return 1;
}

static void quad(s32 x, s32 y, s32 w, s32 h, u32 top, u32 bottom)
{
    gfxSetFlags(1);
    gfxClearFlags(6);
    gfxSetPrimitive(6);
    gfxSetVtxDesc(VTX_COLOR);
    gfxBegin(4);
    gfxVtxPos2s16(x, y);         gfxVtxColor4u8(0, top >> 24, top >> 16 & 0xFF, top >> 8 & 0xFF, top & 0xFF);
    gfxVtxPos2s16(x + w, y);     gfxVtxColor4u8(0, top >> 24, top >> 16 & 0xFF, top >> 8 & 0xFF, top & 0xFF);
    gfxVtxPos2s16(x + w, y + h); gfxVtxColor4u8(0, bottom >> 24, bottom >> 16 & 0xFF, bottom >> 8 & 0xFF, bottom & 0xFF);
    gfxVtxPos2s16(x, y + h);     gfxVtxColor4u8(0, bottom >> 24, bottom >> 16 & 0xFF, bottom >> 8 & 0xFF, bottom & 0xFF);
    gfxEnd();
}

/* an arrow pointing left (dir -1) or right (1), its tip at x: a quad with two corners at the tip */
static void arrow(s32 x, s32 y, s32 dir, u32 color)
{
    s32 back = x - dir * ARROW;
    gfxSetFlags(1);
    gfxClearFlags(6);
    gfxSetPrimitive(6);
    gfxSetVtxDesc(VTX_COLOR);
    gfxBegin(4);
    gfxVtxPos2s16(back, y - ARROW); gfxVtxColor4u8(0, color >> 24, color >> 16 & 0xFF, color >> 8 & 0xFF, color & 0xFF);
    gfxVtxPos2s16(x, y);            gfxVtxColor4u8(0, color >> 24, color >> 16 & 0xFF, color >> 8 & 0xFF, color & 0xFF);
    gfxVtxPos2s16(x, y);            gfxVtxColor4u8(0, color >> 24, color >> 16 & 0xFF, color >> 8 & 0xFF, color & 0xFF);
    gfxVtxPos2s16(back, y + ARROW); gfxVtxColor4u8(0, color >> 24, color >> 16 & 0xFF, color >> 8 & 0xFF, color & 0xFF);
    gfxEnd();
}

static void print_centered(s32 x, s32 w, s32 y, u32 color, u32 key)
{
    GSmsgPrintColor(x + (w - (GSmsgGetRect(key) >> 16)) / 2, y, (s32)color, key);
}

/* the model's picture, as the name screen draws its own (menuNameEntryBackDrawHumanModel) */
static void draw_model(u32 a)
{
    gptr tex = rd8(pk.model) == 2 ? menuModelRender(pk.model) : 0;
    if (!tex) return;
    gfxClearFlags(4);
    gfxSetFlags(3);
    gfxSetVtxDesc(VTX_TEXTURE);
    gfxLoadTexture(0, tex);
    gfxSetPrimitive(7);
    gfxBegin(2);
    gfxVtxPos2s16(MODEL_X, MODEL_Y);                     gfxVtxColor4u8(0, 255, 255, 255, a); gfxVtxTexCoord(0, 0.0f, 0.0f);
    gfxVtxPos2s16(MODEL_X + MODEL_W, MODEL_Y + MODEL_H); gfxVtxColor4u8(0, 255, 255, 255, a); gfxVtxTexCoord(0, 1.0f, 1.0f);
    gfxEnd();
}

static void draw_picker(void)
{
    u32 a = pk.frames >= FADE_FRAMES ? 255 : (u32)(255 * pk.frames / FADE_FRAMES);
    u32 white = 0xFFFFFF00u | a, gold = 0xFFE06000u | a, faint = 0xFFFFFF00u | (a * 0xB0 / 255);
    gfxSetBlendMode(1, 6, 7);
    /* the backdrop, past the 4:3 edges for a wide screen, with a light where the hero stands */
    quad(-400, 0, 1440, 240, 0x1E3C4A00u | a, 0x15303A00u | a);
    quad(-400, 240, 1440, 240, 0x15303A00u | a, 0x0B1A2000u | a);
    for (s32 i = 0; i < 6; i++) {   /* nested, so its edges are soft */
        s32 x = MODEL_X + 30 + i * 12, y = MODEL_Y + 20 + i * 10, w = MODEL_W - 60 - i * 24, h = MODEL_H - 30 - i * 20;
        quad(x, y, w, h / 2, 0x6AC8E600u, 0x6AC8E600u | (a * 0x0C / 255));
        quad(x, y + h / 2, w, h - h / 2, 0x6AC8E600u | (a * 0x0C / 255), 0x6AC8E600u);
    }

    fn_8001E644(HEAD_X, HEAD_Y, HEAD_W, 24, (u8)a);
    print_centered(HEAD_X, HEAD_W, HEAD_Y + 4, white, MSG(M_HEAD));

    draw_model(a);

    s32 mid = MODEL_Y + MODEL_H / 2;
    arrow(MODEL_X - ARROW_GAP, mid, -1, gold);
    arrow(MODEL_X + MODEL_W + ARROW_GAP, mid, 1, gold);

    fn_8001E644(NAME_X, NAME_Y, NAME_W, NAME_H, (u8)a);
    print_centered(NAME_X, NAME_W, NAME_Y + 3, gold, MSG(M_NAME + (u32)pk.at));
    print_centered(NAME_X, NAME_W, NAME_Y + 23, faint, MSG(M_FROM + (u32)pk.at));

    /* where the hero is among them */
    s32 dots = NHEROES * 14 - 6, dx = (640 - dots) / 2;
    for (int i = 0; i < NHEROES; i++)
        quad(dx + i * 14, NAME_Y + NAME_H + 8, 8, 8, i == pk.at ? gold : 0xFFFFFF00u | (a / 3), i == pk.at ? gold : 0xFFFFFF00u | (a / 3));

    print_centered(0, 640, NAME_Y + NAME_H + 22, faint, MSG(M_HINT));
}

/* The menu daemon's pass before the windows (host/starters.c wraps menuOffScreenDraw): the picker, under the yes/no. */
void colo_player_draw(void)
{
    if (!pk.shown) return;
    /* the model turns slowly, from facing the screen */
    gptr model = rd8(pk.model) == 2 ? rd32(pk.model + 0x24) : 0;
    if (model && !pk.zoomed) {
        /* the loader frames the whole model with room around it (_menuPokemonModelSetupView): closer, for a person */
        gptr camera = rd32(pk.model + 0x38);
        GScameraGetPerspective(camera, pk.scratch + 0x28, pk.scratch + 0x2C, pk.scratch + 0x30, pk.scratch + 0x34);
        GScameraSetPerspective(camera, rdf32(pk.scratch + 0x28) * ZOOM, rdf32(pk.scratch + 0x2C), rdf32(pk.scratch + 0x30),
                               rdf32(pk.scratch + 0x34));
        pk.zoomed = 1;
    }
    if (model) {
        f32 turn = 6.2831853f * fmodf(pk.turning, (f32)TURN_FRAMES) / TURN_FRAMES;
        /* the loader's own rotation (lbl_8047CE78-80, _menuPokemonModelLoadThread's), turned about the vertical */
        wrf32(pk.scratch + 8, rdf32(0x8047CE78u));
        wrf32(pk.scratch + 12, rdf32(0x8047CE7Cu) + turn);
        wrf32(pk.scratch + 16, rdf32(0x8047CE80u));
        GSmodelSetRotation(model, pk.scratch + 8);
        pk.turning += colo_vi_frame_share();
    }
    fn_800FE6AC(pk.scratch, pk.scratch + 2);
    fn_800FE6D0(0, 0);
    fn_800FE35C();
    spriteSetEnv();
    draw_picker();
    pk.frames += colo_vi_frame_share();
    fn_800FE6D0((s16)rd16(pk.scratch), (s16)rd16(pk.scratch + 2));
    gfxSetBlendMode(1, 6, 7);
}

/* the model loads on the model renderer's thread: wait for it, a few seconds at most */
static void wait_model(void)
{
    for (int frames = 0; rd8(pk.model) == 1 && frames < 300; frames += colo_vi_whole_frame()) _threadSwitch();
}

/* the hero's model in the picker, the one shown before let go first (its file may be the one that goes) */
static void show_hero(int hero)
{
    wait_model();
    menuModelFree(pk.model);
    wr32(pk.model + 0x08, 0);   /* the key asked for: none, so asking again for a hero shown before loads it */
    wr32(pk.model + 0x18, 0);
    u32 id = HEROES[hero].field;
    if (!make_ready(id)) { colo_log("play as: couldn't load %s's model\n", HEROES[hero].name); return; }
    __real_menuPokemonModelRequestById(pk.model, id);
    /* its standing clip, from its people record, as the name screen asks for Wes's */
    wr32(pk.scratch + 0x20, 0);
    fn_8018F4C8(peopleInfoBiosGetPtr(id), 1, pk.scratch + 0x20, pk.scratch + 0x24);
    menuModelSetMotion(pk.model, rd32(pk.scratch + 0x20));
    pk.turning = 0;
    pk.zoomed = 0;
}

/* Left and Right until A: the hero chosen */
static int pick_hero(void)
{
    for (;;) {
        _threadSwitch();
        gptr keys = windowGetKeyInfo();
        u16 press = keys ? rd16(keys + 4) : 0, repeat = keys ? rd16(keys + 6) : 0;
        if (press & K_A) { menuPlaySe(SOUND_MENU, SE_DECIDE); return pk.at; }
        int was = pk.at;
        if (repeat & K_LEFT) pk.at = (pk.at + NHEROES - 1) % NHEROES;
        else if (repeat & K_RIGHT) pk.at = (pk.at + 1) % NHEROES;
        if (pk.at != was) {
            menuPlaySe(SOUND_MENU, SE_MOVE);
            show_hero(pk.at);
            if (logging()) colo_log("play as: showing %s\n", HEROES[pk.at].name);
        }
    }
}

/* the game's message window with a yes/no, where the title asks to start a new game: 1 for YES */
static int ask(u32 message)
{
    winMsgOpen(2, message, 1, 1);
    s8 answer = menuSubOpenYesNo(0, 0x3C, 0xA6, 0);   /* the cursor on YES */
    winMsgClose(1);
    return answer == 0;
}

static int offered;                 /* the name screen offers the hero's name, in place of these: */
static u32 wes_names, wes_names_n;

/* The title's new game, before the name screen: who to play as. */
void colo_player_choose(void)
{
    choosing = -1;
    if (env_hero() >= 0 || !choose_enabled() || colo_online_enabled() || !attach_messages()) return;
    if (!pk.model) { pk.model = colo_low_alloc(MODEL_SIZE); pk.scratch = colo_low_alloc(0x40); memset(G(pk.model), 0, MODEL_SIZE); }
    if (!menuModelInit(pk.model, MODEL_W, MODEL_H)) { colo_log("play as: no menu model for the picker\n"); return; }
    /* a hero's file the field left in the group (the title again after a reset) is free to go: no model of it is open */
    for (int i = 1; i < NHEROES && !loaded && fn_8017B2CC(GROUP) == 0; i++)
        if (GSresFindById(HEROES[i].field)) loaded = HEROES[i].field;
    pk.at = 0;
    pk.frames = 0;
    show_hero(0);
    pk.shown = 1;
    for (;;) {
        int hero = pick_hero();
        if (ask(MSG(M_ASK + (u32)hero))) { choosing = hero; break; }
    }
    if (logging()) colo_log("play as: chose %s\n", HEROES[choosing].name);
    /* the name screen offers Wes's names (WES, SETH, THOMAS): a GBA hero is offered their own */
    if (choosing && !offered) {
        if (!pk.names) pk.names = colo_low_alloc(4);
        wr32(pk.names, MSG(M_NAME + (u32)choosing));
        offered = 1;
        wes_names = rd32(NAME_CHOICES);
        wes_names_n = rd32(NAME_CHOICES + 4);
        wr32(NAME_CHOICES, pk.names);
        wr32(NAME_CHOICES + 4, 1);
    }
    /* the name screen shows the hero with a model of its own: the file stays for it */
    pk.shown = 0;
    wait_model();
    menuModelTerm(pk.model);
}

/* The name is entered: the hero's file loaded on the title goes (the field loads it again as its floor opens). */
void colo_player_named(void)
{
    if (offered) { wr32(NAME_CHOICES, wes_names); wr32(NAME_CHOICES + 4, wes_names_n); offered = 0; }
    let_go();
}

/* the field hero's model: Wes becomes the chosen hero */
u32 colo_player_hero(u32 id)
{
    int p = chosen();
    return p && id == WES_FIELD ? HEROES[p].field : id;
}

/* ---- the Snag Ball's throw ----
 * The launcher makes each Game Boy Advance hero's battle model file with Wes's Snag Machine motions moved onto it (its
 * src/hero-snag.js buildColosseumSnagModel): slots 6 and 7 play them, on Wes's timings, with the hand where his is in the
 * snag's close-ups and the Snag Ball in its palm. COLO_HERO_SNAG names their folder (brendan.pkx, may.pkx, red.pkx,
 * leaf.pkx); each is served in place of the disc's file when its archive opens (host/hdmodels.c prepare_archive), for
 * whoever battles as that hero. Each file ends with the hero's height against Wes's ('CHCS', a big-endian float, 8 bytes
 * of 0), which isn't served: battleCameraStartWaza scales the camera's moves about the trainer's model by it for the
 * snag's slots (colo_hero_camera_scale, patches/series/615-hero-snag-camera.patch), so the close-ups, made about Wes,
 * frame the shorter hero's hand and ball as they frame his. Without a file the hero snags as before (below). */
#define SNAG_MAGIC 0x43484353u
#define SNAG_TRAILER 0x10u
static const char* const SNAG_ARCHIVE[NHEROES] = {NULL, "pkx_agb_m_a1.fsys", "pkx_agb_f_a1.fsys", "pkx_akami_m_a1.fsys", "pkx_akami_f_a1.fsys"};
static f32 snag_scale[NHEROES];   /* each hero's height against Wes's, once their file is served; 0 before */

static int snag_path(const char* archive, char* path, size_t size)
{
    const char* folder = getenv("COLO_HERO_SNAG");
    if (!folder || !*folder || !archive) return 0;
    for (int i = 1; i < NHEROES; i++)
        if (!strcmp(archive, SNAG_ARCHIVE[i])) return snprintf(path, size, "%s/%s.pkx", folder, HEROES[i].name) < (int)size ? i : 0;
    return 0;
}

/* a hero's battle model archive that has a file with Wes's Snag Machine motions */
int colo_player_snag_archive(const char* archive)
{
    char path[1024];
    FILE* f = snag_path(archive, path, sizeof path) ? fopen(path, "rb") : NULL;
    if (f) fclose(f);
    return f != NULL;
}

/* that file (the caller's to free) without its height, checked as sequence.c reads a battle model: its load mode, 17
 * slots, and the model's size within it; NULL leaves the disc's */
u8* colo_player_snag(const char* archive, u32* n)
{
    char path[1024];
    const int hero = snag_path(archive, path, sizeof path);
    FILE* f = hero ? fopen(path, "rb") : NULL;
    if (!f) return NULL;
    u8* d = NULL;
    long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (size > 0x40 + SNAG_TRAILER && size < (16 << 20) && !fseek(f, 0, SEEK_SET) && (d = malloc((size_t)size)) && fread(d, 1, (size_t)size, f) != (size_t)size) {
        free(d);
        d = NULL;
    }
    fclose(f);
    #define BE32(p) ((u32)(p)[0] << 24 | (u32)(p)[1] << 16 | (u32)(p)[2] << 8 | (p)[3])
    const u32 body = d ? (u32)size - SNAG_TRAILER : 0;
    union { u32 u; f32 f; } scale = {d ? BE32(d + body + 4) : 0};
    if (!d || BE32(d + body) != SNAG_MAGIC || !(scale.f > 0.5f && scale.f < 2.0f) || BE32(d + 0x10) != 5 || BE32(d + 8) != 17 || BE32(d) > body - 0x40) {
        colo_log("play as: %s isn't a battle model with Wes's snag motions; the disc's is used\n", path);
        free(d);
        return NULL;
    }
    #undef BE32
    snag_scale[hero] = scale.f;
    *n = body;
    colo_log("play as: %s has Wes's snag motions (camera x%.3f)\n", archive, (double)scale.f);
    return d;
}

/* ---- an imported character ----
 * The launcher's Customize page makes a character from a model of the player's own (its src/model-import.js: the
 * model's own mesh, skeleton and textures) and, when the story is played as it, the two files the game reads for it in
 * a folder, COLO_HERO_MODEL (its src/imported-hero.js): field.dat, Wes's field model (field_common.fsys 0xF70400) as the
 * character, with each of Wes's field clips moved onto its skeleton at that clip's index, and battle.pkx, his battle
 * model (pkx_ken_a1.fsys) likewise, with his battle motion slots naming the character's joints. Each is served in place
 * of Wes's when its archive opens (host/hdmodels.c prepare_archive), so wherever the game loads Wes's models (the
 * field, battles, the name screen and the menus) it gets the character's. The launcher plays the story as Wes then
 * (COLO_PLAYER=wes). A file that isn't what the game reads leaves Wes's; online battles never use them. */
#define MODEL_FIELD_ARCHIVE "field_common.fsys"
#define MODEL_BATTLE_ARCHIVE "pkx_ken_a1.fsys"
#define MODEL_LIMIT (24u << 20)

static int model_path(const char* archive, char* path, size_t size)
{
    const char* folder = getenv("COLO_HERO_MODEL");
    if (!folder || !*folder || !archive || colo_online_enabled()) return 0;
    const char* file = !strcmp(archive, MODEL_FIELD_ARCHIVE) ? "field.dat" : !strcmp(archive, MODEL_BATTLE_ARCHIVE) ? "battle.pkx" : NULL;
    return file && snprintf(path, size, "%s/%s", folder, file) < (int)size;
}

/* the file (the caller's to free), or NULL */
static u8* model_read(const char* path, u32* n)
{
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    u8* d = NULL;
    long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (size > 0x60 && (u32)size < MODEL_LIMIT && !fseek(f, 0, SEEK_SET) && (d = malloc((size_t)size)) && fread(d, 1, (size_t)size, f) != (size_t)size) {
        free(d);
        d = NULL;
    }
    fclose(f);
    if (d) *n = (u32)size;
    return d;
}

#define BE32(p) ((u32)(p)[0] << 24 | (u32)(p)[1] << 16 | (u32)(p)[2] << 8 | (p)[3])
/* an HSD file as the game reads one: its size, and its data, relocations and roots within it */
static int hsd_file_ok(const u8* d, u32 n)
{
    return n >= 0x20 && BE32(d) <= n && 0x20 + (u64)BE32(d + 4) + 4ull * BE32(d + 8) + 8ull * (BE32(d + 12) + BE32(d + 16)) <= BE32(d) && BE32(d + 12) > 0;
}

/* an archive with an imported character's file for it */
int colo_player_model_archive(const char* archive)
{
    char path[1024];
    FILE* f = model_path(archive, path, sizeof path) ? fopen(path, "rb") : NULL;
    if (f) fclose(f);
    return f != NULL;
}

/* The character's battle model for pkx_ken_a1.fsys, checked as sequence.c reads a battle model (load mode 5, 17 slots,
 * the model within the file); NULL leaves Wes's */
u8* colo_player_model_battle(const char* archive, u32* n)
{
    char path[1024];
    u8* d = archive && !strcmp(archive, MODEL_BATTLE_ARCHIVE) && model_path(archive, path, sizeof path) ? model_read(path, n) : NULL;
    if (!d) return NULL;
    if (BE32(d + 0x10) != 5 || BE32(d + 8) != 17 || 0x40ull + BE32(d) > *n || !hsd_file_ok(d + 0x40, BE32(d))) {
        colo_log("imported hero: %s isn't a battle model the game reads; Wes's is used\n", path);
        free(d);
        return NULL;
    }
    colo_log("imported hero: battle model from %s (%u bytes)\n", path, *n);
    return d;
}

/* The title has a model with the same id. Only reserve space for the actual imported field file. */
static u32 imported_field_size;

/* The character's field model, for field_common.fsys's entry `id` when it is Wes's; NULL for any other */
u8* colo_player_model_field(const char* archive, u32 id, u32* n)
{
    char path[1024];
    if (id != WES_FIELD || !archive || strcmp(archive, MODEL_FIELD_ARCHIVE) || !model_path(archive, path, sizeof path)) return NULL;
    u8* d = model_read(path, n);
    if (d && !hsd_file_ok(d, *n)) {
        colo_log("imported hero: %s isn't a model the game reads; Wes's is used\n", path);
        free(d);
        return NULL;
    }
    if (d) {
        imported_field_size = *n;
        colo_log("imported hero: field model from %s (%u bytes)\n", path, *n);
    }
    return d;
}

/* The imported field file stays loaded while travelling and can leave too little room for Phenac's
 * buildings and collision data even after the ride. Register a port-owned buffer under the usual key.
 * The loader still decompresses and parses into it, and releasing the group drops the registration
 * without freeing the buffer. The same field_common file is used throughout the run. */
extern void GSresRegisterResource(gptr data, u32 group, u32 id, gptr release);
extern gptr GSresGetResource(u32 group, u32 id);
#include "field_archive.inc"

gptr colo_player_field_buffer(u32 group, u32 id, u32 total)
{
    static gptr buffer;
    if (id != WES_FIELD || !imported_field_size || total != ((imported_field_size + 31) & ~31u) + 0x60 ||
        colo_online_enabled() || GSresFindById(id)) return 0;
    if (!buffer) buffer = colo_low_alloc(total);
    GSresRegisterResource(buffer, group, id, 0);
    if (GSresGetResource(group, id) != buffer) return 0;
    if (logging()) colo_log("imported hero: field buffer outside the floor heap (%u bytes)\n", total);
    return buffer;
}

/* ---- the rides between places ----
 * The world map's ride is one model with Wes in it: his motorcycle (world_map.fsys 0x0C6B0400 with Rui in the
 * sidecar, 0x0C6C0400 with Umbreon and Espeon), its rider's skeleton and meshes on a joint of its own. The launcher
 * makes each with the hero in Wes's place (its src/hero-vehicle.js: Wes's meshes taken off, every joint kept, the
 * hero's battle model seated as he sits and moved by the motorcycle's clip), COLO_HERO_VEHICLES/<hero>/<archive>/<entry>.dat
 * for each Game Boy Advance hero (the archive's name without .fsys, the entry's id in 8 hex digits), and an imported
 * character's in COLO_HERO_MODEL/vehicles/<archive>/<entry>.dat. Except for an imported character on the world map
 * (colo_player_world_bike below), each replaces the disc's entry in the world map, Outskirt Stand and people archives
 * when it opens (host/hdmodels.c prepare_archive), for the hero played then. people_archive.fsys first opens on the title, where a new game's picker can be browsing the heroes, so it gets
 * the hero's only when one is settled. Wes's own (and a file that isn't one) leaves the disc's. */
static const char* const VEHICLE_ARCHIVES[] = {"world_map.fsys", "s1_out.fsys", "people_archive.fsys"};

static int vehicle_path(const char* archive, u32 id, char* path, size_t size)
{
    int found = 0;
    for (size_t i = 0; archive && i < sizeof VEHICLE_ARCHIVES / sizeof VEHICLE_ARCHIVES[0]; i++) found |= !strcmp(archive, VEHICLE_ARCHIVES[i]);
    if (!found || colo_online_enabled() || (choosing >= 0 && !strcmp(archive, "people_archive.fsys"))) return 0;
    const int stem = (int)strlen(archive) - 5;   /* without .fsys */
    const char* imported = getenv("COLO_HERO_MODEL");
    if (imported && *imported) return snprintf(path, size, "%s/vehicles/%.*s/%08x.dat", imported, stem, archive, id) < (int)size;
    const char* folder = getenv("COLO_HERO_VEHICLES");
    int p = chosen();
    return p && folder && *folder && snprintf(path, size, "%s/%s/%.*s/%08x.dat", folder, HEROES[p].name, stem, archive, id) < (int)size;
}

/* an archive that may hold a ride with the hero on it */
int colo_player_vehicle_archive(const char* archive)
{
    char path[1024];
    return vehicle_path(archive, 0, path, sizeof path);
}

static u8* read_vehicle(const char* archive, u32 id, u32* n)
{
    char path[1024];
    if (!vehicle_path(archive, id, path, sizeof path)) return NULL;
    u8* d = model_read(path, n);
    if (d && !hsd_file_ok(d, *n)) {
        colo_log("play as: %s isn't a model the game reads; the disc's ride is used\n", path);
        free(d);
        return NULL;
    }
    if (d) colo_log("play as: %s's ride %08x from %s\n", archive, id, path);
    return d;
}

/* Keep the disc's small bikes in world_map.fsys for imported characters. Both variants load alongside
 * the field hero, with their compressed buffers still live. Even a 5 MiB hero can exhaust the floor heap
 * before floorReadObjPreFunc registers either model, leaving worldMapBikeRide with a NULL resource. */
u8* colo_player_vehicle(const char* archive, u32 id, u32* n)
{
    const char* imported = getenv("COLO_HERO_MODEL");
    if (imported && *imported && archive && !strcmp(archive, "world_map.fsys")) return NULL;
    return read_vehicle(archive, id, n);
}

/* floorOpenObject asks for the selected bike's model set. As for the co-op partner, parse the file once in
 * port memory. The two sidecars have distinct skeletons. Keep each set alive for later trips, and return
 * NULL to leave the disc model in place if the imported ride is missing or cannot be read. */
extern u32 std092_getCurrentRoomID(void);
extern s32 HSD_ArchiveParse(gptr archive, gptr src, u32 size);
extern gptr HSD_ArchiveGetPublicAddress(gptr archive, gptr name);

gptr colo_player_world_bike(u32 id, gptr name)
{
    static gptr models[2];
    static int tried[2];
    const char* imported = getenv("COLO_HERO_MODEL");
    if (!imported || !*imported || colo_online_enabled() || std092_getCurrentRoomID() != 0x38e) return 0;
    const int sidecar = id == 0x0c6b1000;   /* Rui, otherwise Umbreon and Espeon */
    if (!tried[sidecar]) {
        tried[sidecar] = 1;
        u32 n = 0;
        u8* raw = read_vehicle("world_map.fsys", (id & 0xffff0000u) | 0x0400, &n);
        if (!raw) return 0;
        const gptr archive = colo_low_alloc(0x60 + n), data = archive + 0x60;
        memcpy(G(data), raw, n);
        free(raw);
        if (HSD_ArchiveParse(archive, data, n) < 0) return 0;
        const gptr scene = HSD_ArchiveGetPublicAddress(archive, name);
        if (scene && rd32(scene)) models[sidecar] = rd32(rd32(scene));
    }
    return models[sidecar];
}
#undef BE32

/* battleCameraStartWaza's question: how much bigger to make the camera's moves about the trainer model `owner` for the
 * motion `sequence` plays, 1 but for a hero's snag slots played from their file */
#define OWNER_INDEX 0x70        /* u16: the model's index (lbl_80370840) */
#define OWNER_IS_POKEMON 0x75
#define SEQUENCE_SLOT 0x0C      /* the trainer's slot the motion plays */
f32 colo_hero_camera_scale(gptr owner, gptr sequence)
{
    if (!owner || !sequence || rd8(owner + OWNER_IS_POKEMON)) return 1.0f;
    const u32 slot = rd32(sequence + SEQUENCE_SLOT);
    if (slot != 6 && slot != 7) return 1.0f;
    for (int i = 1; i < NHEROES; i++)
        if (rd16(owner + OWNER_INDEX) == HEROES[i].battle && snag_scale[i] > 0.0f) {
            if (logging()) colo_log("play as: %s's snag slot %u filmed at x%.3f\n", HEROES[i].name, slot, (double)snag_scale[i]);
            return snag_scale[i];
        }
    return 1.0f;
}

#define SEQ_COUNT 0x14      /* u16: how many motion slots */
#define SEQ_SLOTS 0x2C      /* the slots, 0xD4 bytes each */
#define SLOT_SIZE 0xD4
#define SLOT_FIRST_KIND 0x94   /* the slot's first clip: kind 0 plays a clip, 1 means none (the idle clip) */
#define SLOT_THROW 1
#define SLOT_SNAG 7

extern gptr __real_wazaSequenceTrainerCreate(u32 index);
gptr __wrap_wazaSequenceTrainerCreate(u32 index)
{
    int p = chosen();
    u32 i = index & 0xFFFF;
    /* Wes's index, or the hero's own: a battle remakes its models from their sequences' indices whenever a menu
     * over it closes (fightGSfloorPopData), which is how the Snag Ball's throw comes to be the hero's own index */
    if (!p || (i != WES_BATTLE && i != HEROES[p].battle)) return __real_wazaSequenceTrainerCreate(index);
    gptr sequence = __real_wazaSequenceTrainerCreate(HEROES[p].battle);
    if (sequence && rd16(sequence + SEQ_COUNT) > SLOT_SNAG) {
        gptr slots = rd32(sequence + SEQ_SLOTS);
        if (slots && rd32(slots + SLOT_SNAG * SLOT_SIZE + SLOT_FIRST_KIND) != 0)
            memcpy(G(slots + SLOT_SNAG * SLOT_SIZE), G(slots + SLOT_THROW * SLOT_SIZE), SLOT_SIZE);
    }
    return sequence;
}
