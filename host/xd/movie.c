/* XD: movies. XD plays them with its GS engine's GSmovie (the THP player's frames as a texture), and waits for one
 * with GSmoviePlayCheck. The full-screen movies can be skipped, as all of Colosseum's can (host/thp.c): pressing A,
 * or holding fast-forward's buttons (host/pad.cpp), stops the movie playing, which is then reported as played to its
 * end. They are the logos (0x7D9, 0x7DA), the opening (0x7DB), and the ending (0x8EB) and the credits (0x7DD) once the
 * game is beaten, which retail XD plays to their end, as retail Colosseum does its credits (the port skips those too).
 * The credits open a window (menu 0xE0) for their last seconds, which the game closes when they reach 193.12 s:
 * closed here when they are skipped while it is open. A button already held when the ending or the credits start (a
 * Yes/No just answered) doesn't skip them. The title's attract demo (0x7DC) stops for A, B or Start by itself
 * (menuAutoDemoMain). Movies on screens in the world (floorOffscreen: the TVs) are not touched. COLO_SKIP_MOVIES=1
 * skips the full-screen ones every time. On a wider screen the two logo movies fill it with their background colour,
 * as Colosseum's do (host/thp.c); the others stay 4:3, as Colosseum's opening and credits do.
 * tools/link.py wraps the game's calls of GSmoviePlay, GSmoviePlayCheck and THPGXYuv2RgbDraw. */
#include "../colo.h"
#include <stdlib.h>
#include <string.h>

extern s32 __real_GSmoviePlayCheck(u32 id);
extern void __real_GSmoviePlay(u32 id, s8 onMemory, s8 loop, gptr tex);
extern void GSmovieStop(u32 id);
extern volatile u16 colo_pad_now;
extern volatile int colo_fast_forward_held;

enum { TPC = 0x7D9, GENIUS = 0x7DA, OPENING = 0x7DB, ATTRACT = 0x7DC, CREDITS = 0x7DD, ENDING = 0x8EB, CREDITS_WINDOW = 0xE0 };
#define CREDITS_TIME 0x804EA9F0u   /* menuStaffRollMain's seconds of the credits played (a double) */
static u32 playing;   /* the movie GSmoviePlay started last */
static u16 last;      /* the buttons held when A was last looked at */

static int full_screen(u32 id) { return (id >= TPC && id <= CREDITS) || id == ENDING; }

void __wrap_GSmoviePlay(u32 id, s8 onMemory, s8 loop, gptr tex)
{
    playing = id;
    colo_log("movie %x\n", id);
    if (id == CREDITS || id == ENDING) last = colo_pad_now;   /* (a press from before doesn't count) */
    __real_GSmoviePlay(id, onMemory, loop, tex);
}

s32 __wrap_GSmoviePlayCheck(u32 id)
{
    static int skip = -1;
    if (skip < 0) skip = getenv("COLO_SKIP_MOVIES") != NULL;
    if (!full_screen(id)) return __real_GSmoviePlayCheck(id);
    const u16 now = colo_pad_now;
    const int pressed = (now & ~last & 0x0100) != 0;   /* A, newly pressed */
    last = now;
    const s32 r = __real_GSmoviePlayCheck(id);
    if (r != 1) return r;
    /* (the attract demo's own buttons stop it and go on to the title's menu: left to the game) */
    const char* why = skip ? "" : id == ATTRACT ? NULL : pressed ? " (A)" : colo_fast_forward_held ? " (fast-forward)" : NULL;
    if (!why) return r;
    colo_log("movie %x skipped%s\n", id, why);
    GSmovieStop(id);
    if (id == CREDITS) {
        u64 bits = (u64)rd32(CREDITS_TIME) << 32 | rd32(CREDITS_TIME + 4);
        double t;
        memcpy(&t, &bits, sizeof t);
        if (t >= 186.16f && t < 193.12f) {   /* (as the game would) */
            extern void menuClose(s32 id);
            colo_log("movie %x: its window closed at %.2f s\n", id, t);
            menuClose(CREDITS_WINDOW);
        }
    }
    return 0;
}

/* The logo movies' frames: first the frame's width filled from three tiny textures of the movie's edge colour
 * (host/thp.c colo_thp_edge_colour), which the renderer stretches across a wide frame, then the movie itself, which
 * it keeps in the 4:3 middle. */
extern u16 __real_THPGXYuv2RgbDraw(gptr yTex, gptr uTex, gptr vTex, s16 x, s16 y, u16 textureW, u16 textureH,
                                   s16 polygonW, s16 polygonH);
extern u8 colo_thp_edge_colour(gptr tex, u32 w, u32 h);
extern void colo_gx_invalidate(gptr addr, u32 len);
extern gptr colo_xd_texture_alloc(u32 size);
u16 __wrap_THPGXYuv2RgbDraw(gptr yTex, gptr uTex, gptr vTex, s16 x, s16 y, u16 textureW, u16 textureH,
                            s16 polygonW, s16 polygonH)
{
    static gptr fill;   /* in MEM1: XD's GX layer names a texture by its physical address (host/xd/menutex.c) */
    if (!fill && (playing == TPC || playing == GENIUS)) fill = colo_xd_texture_alloc(3 * 64);
    if (fill && (playing == TPC || playing == GENIUS) && textureW >= 16 && textureH >= 16) {
        memset(G(fill), colo_thp_edge_colour(yTex, textureW, textureH), 64);
        memset(G(fill + 64), colo_thp_edge_colour(uTex, textureW / 2u, textureH / 2u), 64);
        memset(G(fill + 128), colo_thp_edge_colour(vTex, textureW / 2u, textureH / 2u), 64);
        colo_gx_invalidate(fill, 3 * 64);   /* the renderer keeps textures it has read until told they changed */
        /* across the GameCube frame's whole width (GSmovie centres a movie in it), at the movie's height */
        __real_THPGXYuv2RgbDraw(fill, fill + 64, fill + 128, 0, y, 8, 8, 640, polygonH);
    }
    return __real_THPGXYuv2RgbDraw(yTex, uTex, vTex, x, y, textureW, textureH, polygonW, polygonH);
}

/* The opening's ship scene (Shadow Lugia lifting the S.S. Libra, after New Game) is no movie: it is a floor whose
 * script (opening_event.fsys) plays it in the game's engine. Its hero_main sets the floor up, calls the script's
 * opening_demo_movie, which plays the scene (play_init, then play_scene01 to play_scene17), and then goes on to the
 * HQ lab the way every floor change does (floorLink to floor 0x8D, with the script's own fade_out and fade_in). The
 * scene sets no story flags and the script nothing else. With COLO_SKIP_MOVIES, opening_demo_movie returns at once
 * (its first two instructions become the two it ends with), so hero_main goes straight on to the lab, by the path it
 * takes after the scene. Retail XD has no button for it (the script's button_check is never started). Done when the
 * floor registers its script (tools/link.py wraps floorRegisterScriptModule), before hero_main runs; checked against
 * the script's bytes, so another script is never touched. */
enum { OPENING_FLOOR = 0xB6, OPENING_FLOOR_SCRIPT_MAIN = 0x01000004, OPENING_DEMO_MOVIE = 0x01000017 };
extern u32 __real_floorRegisterScriptModule(u8 kind, u32 group, u32 pre, u32 main, u32 post);
extern s32 GSfloorGetCurrent(void);
extern void* _Z20floorGetCurentScriptv(void);                          /* floorGetCurentScript() */
extern void* _ZN8GSscript4Tiga17getIdToCodeAdressEi(void* tiga, int id);   /* GSscript::Tiga::getIdToCodeAdress */
u32 __wrap_floorRegisterScriptModule(u8 kind, u32 group, u32 pre, u32 main, u32 post)
{
    static int skip = -1;
    if (skip < 0) skip = getenv("COLO_SKIP_MOVIES") != NULL;
    const u32 floor = (u32)GSfloorGetCurrent();
    if (skip && floor == OPENING_FLOOR && pre == 0x01000000 && main == OPENING_FLOOR_SCRIPT_MAIN && post == 0x01000001) {
        void* tiga = _Z20floorGetCurentScriptv();
        const gptr code = tiga ? GA(_ZN8GSscript4Tiga17getIdToCodeAdressEi(tiga, OPENING_DEMO_MOVIE)) : 0;
        /* line 1174; call play_init (its first two), as retail USA has them; it ends with clearTop 0; ret */
        if (code && rd32(code) == 0x10000496u && rd32(code + 4) == 0x0700008Du) {
            wr32(code, 0x0E000000u);
            wr32(code + 4, 0x08000000u);
            colo_log("opening ship scene skipped (skip movies)\n");
        } else {
            colo_log("opening ship scene: not the script expected, played\n");
        }
    }
    return __real_floorRegisterScriptModule(kind, group, pre, main, post);
}
