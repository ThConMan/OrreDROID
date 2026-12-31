// Button prompts for other controllers: the system font's eight button glyphs
// (A B X Y Z L R and the C-stick) drawn as the buttons of the controller being
// used. SMS_BUTTON_PROMPTS picks the style: gamecube (the game's own glyphs,
// the default), xbox, playstation, steamdeck, nintendo, keyboard, or auto, which
// follows the last device used (keyboard and mouse, or the controller type SDL
// reports: Switch controllers are nintendo). With auto, SMS_BUTTON_PROMPT_PAD
// (gamecube, xbox, playstation, steamdeck or nintendo) picks how every
// controller's prompts look, whatever the controller; unset or match follows the
// controller. A game with no button glyphs of its own (Pokemon Colosseum) asks
// GXPC_ButtonPrompt for the image, and has a gamecube.png too. The glyph images come
// from SMS_BUTTON_PROMPT_DIR/<style>.png: eight 64x64 cells in a row, in the
// order A B X Y Z L R C, then (from newer launchers) the one or two keys or
// buttons of SAVE_STATE, which the pause menu's save state hint draws in the
// style of the device in use, whatever the prompt setting, then (for a game
// that asks for them, glyphs 10 to 13 of GXPC_ButtonPrompt) the four directions
// a menu picks with: up, down, left, right. SMS Launcher draws
// them from the player's bindings, so remapped keys and buttons show as bound.
//
// JUTResFont::drawChar_scale (decomp patch zzz-prompts-01) asks
// port_button_glyph for each character of the system font and draws the
// returned GX RGBA8 image in place of the glyph cell when there is one. The
// HUD's own button pictures (the FLUDD gauge's X) are swapped by the texture
// cache, which asks gx::promptImage (gx_texture.cpp).
#include "gx_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#include "third_party/stb_image.h"

// The GX images go in a GXTexObj, which holds 32-bit addresses on 64-bit hosts
// (PTR32), so they need memory below 4 GiB: the port runtime's
// port_low_alloc. The standalone GX tests link without the runtime, and their
// GXTexObj holds whole pointers, so this weak one stands in there.
extern "C" __attribute__((weak)) void* port_low_alloc(unsigned long size) { return malloc(size); }

namespace {

enum Style { S_GAMECUBE, S_XBOX, S_PLAYSTATION, S_STEAMDECK, S_NINTENDO, S_KEYBOARD, S_COUNT };
const char* const kStyleNames[S_COUNT] = {"gamecube", "xbox", "playstation", "steamdeck", "nintendo", "keyboard"};
// The button glyphs, and the cells after them: SAVE_STATE's binding, then the four directions.
const int kCell = 64, kGlyphs = 8, kHintCells = 10, kCells = 14;

struct Atlas {
    bool tried = false, ok = false;
    int cells = 0;                      // kGlyphs, kHintCells with the save state cells, or kCells with the directions too
    uint8_t* tex[kCells] = {};          // GX RGBA8, 64x64 each, below 4 GiB
    std::vector<uint8_t> rgba[kCells];  // the same, row-major RGBA
};

bool s_inited, s_auto, s_explicit;
int s_fixed = S_GAMECUBE;
// auto's style for every controller, or -1 to match the controller's kind
int s_pad = -1;
std::string s_dir;
Atlas s_atlas[S_COUNT];
// the last device used, for auto: keyboard/mouse, or a controller's style
int s_device = S_KEYBOARD;
// A phone has no keyboard: S_KEYBOARD there is the touch controls, whose buttons are named as the GameCube's are
#if defined(__ANDROID__) || defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__)
constexpr int kKeysShown = S_GAMECUBE;
#else
constexpr int kKeysShown = S_KEYBOARD;
#endif

void init() {
    if (s_inited) return;
    s_inited = true;
    const char* e = getenv("SMS_BUTTON_PROMPTS");
    if (const char* d = getenv("SMS_BUTTON_PROMPT_DIR")) s_dir = d;
    if (!e || !*e) return;
    if (!strcmp(e, "auto")) s_auto = true;
    for (int i = 0; i < S_COUNT; i++)
        if (!strcmp(e, kStyleNames[i])) { s_fixed = i == S_KEYBOARD ? kKeysShown : i; s_explicit = true; }
    if (const char* p = getenv("SMS_BUTTON_PROMPT_PAD"))
        for (int i = S_GAMECUBE; i <= S_NINTENDO; i++)
            if (!strcmp(p, kStyleNames[i])) s_pad = i;
    if (s_auto) gx::logmsg("button prompts: automatic, controllers as %s", s_pad < 0 ? "matched" : kStyleNames[s_pad]);
    else gx::logmsg("button prompts: %s", kStyleNames[s_fixed]);
}

// RGBA pixels (row-major) to the GX RGBA8 tiled layout: 4x4 blocks, each an
// AR half (16 A,R pairs) then a GB half.
void toGxRgba8(const uint8_t* rgba, int stride, uint8_t* out) {
    size_t o = 0;
    for (int by = 0; by < kCell; by += 4)
        for (int bx = 0; bx < kCell; bx += 4) {
            for (int half = 0; half < 2; half++)
                for (int y = 0; y < 4; y++)
                    for (int x = 0; x < 4; x++) {
                        const uint8_t* p = rgba + (by + y) * stride + (bx + x) * 4;
                        out[o++] = half ? p[1] : p[3];
                        out[o++] = half ? p[2] : p[0];
                    }
        }
}

const Atlas* atlas(int style) {
    Atlas& a = s_atlas[style];
    if (a.tried) return a.ok ? &a : nullptr;
    a.tried = true;
    if (s_dir.empty()) return nullptr;
    const std::string path = s_dir + "/" + kStyleNames[style] + ".png";
    int w = 0, h = 0, n = 0;
    uint8_t* px = stbi_load(path.c_str(), &w, &h, &n, 4);
    if (!px) {
        gx::logmsg("button prompts: cannot read %s", path.c_str());
        return nullptr;
    }
    if (w < kCell * kGlyphs || h < kCell) {
        gx::logmsg("button prompts: %s is %dx%d, expected %dx%d", path.c_str(), w, h, kCell * kGlyphs, kCell);
        stbi_image_free(px);
        return nullptr;
    }
    a.cells = w >= kCell * kCells ? kCells : w >= kCell * kHintCells ? kHintCells : kGlyphs;
    const size_t cellBytes = kCell * kCell * 4;
    uint8_t* low = (uint8_t*)port_low_alloc(cellBytes * a.cells);
    if (!low) {
        gx::logmsg("button prompts: no memory below 4 GiB for %s", path.c_str());
        stbi_image_free(px);
        return nullptr;
    }
    for (int i = 0; i < a.cells; i++) {
        a.tex[i] = low + i * cellBytes;
        toGxRgba8(px + i * kCell * 4, w * 4, a.tex[i]);
        a.rgba[i].resize(kCell * kCell * 4);
        for (int y = 0; y < kCell; y++)
            memcpy(&a.rgba[i][y * kCell * 4], px + y * w * 4 + i * kCell * 4, kCell * 4);
    }
    stbi_image_free(px);
    a.ok = true;
    gx::logmsg("button prompts: loaded %s", path.c_str());
    return &a;
}

// the glyph index for a system-font character code, -1 for other characters
int glyphIndex(int chr) {
    switch (chr & 0xFF) {
    case '@': return 0;   // A
    case '#': return 1;   // B
    case '+': return 2;   // X
    case 0xA5: return 3;  // Y
    case '$': return 4;   // Z
    case '<': return 5;   // L
    case '>': return 6;   // R
    case '%': return 7;   // C-stick
    default: return -1;
    }
}

// the style shown now: the fixed one, or auto's for the last device used
int currentStyle() {
    init();
    if (!s_auto) return s_fixed;
    if (s_device == S_KEYBOARD) return kKeysShown;
    return s_pad >= 0 ? s_pad : s_device;
}

// The save state hint's style: the one chosen, or with Original or Automatic
// prompts the device in use, so the keys show for the keyboard and the
// buttons for a controller.
int hintStyle() {
    init();
    if (!s_auto && s_fixed != S_GAMECUBE) return s_fixed;
    if (s_device == S_KEYBOARD) return kKeysShown;
    return s_pad > S_GAMECUBE ? s_pad : s_device;
}

}  // namespace

namespace gx {

const uint8_t* promptImage(int glyph, int* style) {
    const int s = currentStyle();
    if (s == S_GAMECUBE || glyph < 0 || glyph >= kGlyphs) return nullptr;
    const Atlas* a = atlas(s);
    if (!a) return nullptr;
    *style = s;
    return a->rgba[glyph].data();
}

// The settings menu's choices (gx_settings_extra.cpp), changed while the game runs. Every bind of a
// button picture and every glyph the font draws asks for the style again, so a change shows at the
// next draw. The style is 0 the game's own (GameCube), 1 automatic, then Xbox, PlayStation, Steam
// Deck, Nintendo and keyboard; the pad is 0 matched to the controller, then GameCube, Xbox,
// PlayStation, Steam Deck and Nintendo.
bool promptsAvailable() {
    init();
    return !s_dir.empty();
}

int promptsStyle() {
    init();
    if (s_auto) return 1;
    return s_fixed == S_GAMECUBE ? 0 : s_fixed + 1;
}

// False when the style's pictures cannot be read (the old style stays).
bool promptsSetStyle(int style) {
    init();
    if (style < 0 || style > S_COUNT) return false;
    if (style >= 2 && !atlas(style - 1)) return false;
    s_auto = style == 1;
    s_explicit = style != 1;
    if (style != 1) s_fixed = style == 0 ? S_GAMECUBE : style - 1;
    if (s_auto) logmsg("button prompts: automatic, controllers as %s", s_pad < 0 ? "matched" : kStyleNames[s_pad]);
    else logmsg("button prompts: %s", kStyleNames[s_fixed]);
    return true;
}

int promptsPad() {
    init();
    return s_pad + 1;
}

bool promptsSetPad(int pad) {
    init();
    if (pad < 0 || pad > S_NINTENDO + 1) return false;
    if (pad >= 2 && !atlas(pad - 1)) return false;
    s_pad = pad - 1;
    if (s_auto) logmsg("button prompts: automatic, controllers as %s", s_pad < 0 ? "matched" : kStyleNames[s_pad]);
    return true;
}

}  // namespace gx

extern "C" {

// From the GX layer's event loop (or pad.cpp for a GameCube adapter): the device the player last used,
// keyboard and mouse (controller 0), an SDL controller (1) with its type and name, or a GameCube adapter (2).
void GXPC_NoteInputDevice(int controller, int sdlType, const char* name) {
    int style = S_KEYBOARD;
    if (controller == 2) {
        style = S_GAMECUBE;
    } else if (controller) {
        // SDL_GameControllerType: 3 PS3, 4 PS4, 7 PS5; 5 Switch Pro and 11 to 13 Joy-Cons (SDL
        // reads their buttons by their letters); the rest use Xbox prompts. SDL 2 has no Steam
        // Deck type, so the Deck's own controls go by name.
        if (sdlType == 3 || sdlType == 4 || sdlType == 7) style = S_PLAYSTATION;
        else if (sdlType == 5 || (sdlType >= 11 && sdlType <= 13)) style = S_NINTENDO;
        else if (name && strstr(name, "Steam Deck")) style = S_STEAMDECK;
        else style = S_XBOX;
    }
    if (style != s_device) {
        s_device = style;
        if (s_auto) gx::logmsg("button prompts: now %s", kStyleNames[style]);
    }
}

// The active prompt style across all input devices (explicit setting, or last device used):
// 0 GameCube, 1 Xbox, 2 PlayStation, 3 Steam Deck, 4 Nintendo Switch, 5 Keyboard.
int GXPC_PromptStyle(void) {
    init();
    if (!s_auto && s_explicit) return s_fixed;
    if (s_device == S_KEYBOARD) return kKeysShown;
    return s_pad >= 0 ? s_pad : s_device;
}

// The device in use for the save state hint (port_savestate.h): 0 keyboard,
// 1 Xbox, 2 PlayStation, 3 Steam Deck, 4 Nintendo.
int GXPC_InputStyle(void) {
    switch (hintStyle()) {
    case S_XBOX: return 1;
    case S_PLAYSTATION: return 2;
    case S_STEAMDECK: return 3;
    case S_NINTENDO: return 4;
    default: return 0;
    }
}

// A GX RGBA8 64x64 image to draw in place of system-font character chr, or
// null to draw the font's own glyph. The codes past a byte,
// PORT_PROMPT_SAVESTATE and the one after it, are SAVE_STATE's binding.
const void* port_button_glyph(int chr) {
    init();
    if (chr == 0x10002) {
        // PORT_PROMPT_PLUS: a white plus, made once
        static uint8_t* plus;
        if (!plus) {
            std::vector<uint8_t> rgba(kCell * kCell * 4, 0);
            for (int y = 0; y < kCell; y++)
                for (int x = 0; x < kCell; x++) {
                    const bool bar = (x >= 8 && x < 56 && y >= 25 && y < 39) || (y >= 8 && y < 56 && x >= 25 && x < 39);
                    if (bar) memset(&rgba[(y * kCell + x) * 4], 255, 4);
                }
            if ((plus = (uint8_t*)port_low_alloc(rgba.size()))) toGxRgba8(rgba.data(), kCell * 4, plus);
        }
        return plus;
    }
    if (chr == 0x10000 || chr == 0x10001) {
        const Atlas* a = atlas(hintStyle());
        return a && a->cells >= kHintCells ? a->tex[kGlyphs + (chr - 0x10000)] : nullptr;
    }
    const int g = glyphIndex(chr);
    if (g < 0) return nullptr;
    const int style = currentStyle();
    if (style == S_GAMECUBE) return nullptr;
    const Atlas* a = atlas(style);
    return a ? a->tex[g] : nullptr;
}


// For a game whose text has no button glyphs: the GX RGBA8 64x64 image of button glyph g (0 A, 1 B,
// 2 X, 3 Y, 4 Z, 5 L, 6 R, 7 C-stick; 10 up, 11 down, 12 left, 13 right, when the pictures have them)
// in the style shown now, GameCube included (gamecube.png), or null when there is none. *style (when given) says which style it is, so a cache can key on it.
const void* GXPC_ButtonPrompt(int glyph, int* style) {
    init();
    if (glyph < 0 || glyph >= kCells || (glyph >= kGlyphs && glyph < kHintCells)) return nullptr;
    const int st = currentStyle();
    const Atlas* a = atlas(st);
    if (!a || glyph >= a->cells) return nullptr;
    if (style) *style = st;
    return a->tex[glyph];
}

}
