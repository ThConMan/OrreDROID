#include "gx_warp_menu.h"
#include "gx_internal.h"

#include "port_include/port_warp.h"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace {

// Layout units, except kCapH: stb_easy_font's capitals are 7 font pixels high.
const int kCapH = 7;
const int kPad = 6, kTitleH = 17, kRowH = 14, kFooterH = 18, kNoteH = 14;
const int kRows = 14;  // rows shown at once; the list scrolls
// Worked by touch: rows a finger can hit, as many as fit the screen
const int kTouchTitleH = 26, kTouchRowH = 24, kTouchBarW = 4;
const int kColumnGap = 16, kMinWidth = 200, kMaxWidth = 340;
const float kSizeScale = 1.20f;  // as the cheat menu's

const uint8_t kPanelBg[4] = {15, 15, 15, 240};
const uint8_t kLine[4] = {80, 80, 92, 240};
const uint8_t kTitleBg[4] = {41, 74, 122, 255};
const uint8_t kText[4] = {255, 255, 255, 255};
const uint8_t kTextDim[4] = {128, 128, 128, 255};
const uint8_t kNote[4] = {240, 200, 90, 255};
const uint8_t kRowSelected[4] = {34, 60, 94, 240};
const uint8_t kAccent[4] = {66, 150, 250, 255};

struct World {
    std::string name;
    int first, count;  // its episodes in s_entries
};

// The game's list, copied once it is built (it does not change afterwards).
std::vector<PortWarpEntry> s_entries;
std::vector<World> s_worlds;

bool s_visible = false;
int s_level = 0;           // 0: the worlds, 1: the episodes of s_world
int s_world = 0, s_episode = 0;
int s_scroll = 0;          // the first row shown
int s_rows = kRows;        // rows shown at once (rowsFor)
int s_touch = 0;           // 1: on a phone, 2: and worked by touch now (GXPC_WarpMenuTouch)
int s_winW = 0, s_winH = 0;  // as last drawn
struct {
    bool down, moved;
    int y, rowY, on;  // where it went down, where the list last scrolled, and the row under it or a Hit
} s_finger;
bool s_notReady = false;   // a warp was picked while none could start
bool s_heldKey[SDL_NUM_SCANCODES];
bool s_heldButton[SDL_CONTROLLER_BUTTON_MAX];

// A held d-pad direction or stick steps again after a pause, as a key repeats.
int s_padDir = 0, s_stickDir = 0;
uint32_t s_repeatAt = 0;
const uint32_t kRepeatDelay = 350, kRepeatRate = 70;

// GL thread: the bitmap last uploaded and what it shows
typedef std::array<int, 12> Shown;
std::vector<uint8_t> s_pixels;
Shown s_shown;
bool s_shownValid = false;

void loadList() {
    if (!s_entries.empty()) return;
    const int n = port_warp_count();
    if (n <= 0) return;
    s_entries.resize(n);
    for (int i = 0; i < n; i++) port_warp_entry(i, &s_entries[i]);
    s_worlds.clear();
    for (int i = 0; i < n; i++) {
        if (s_worlds.empty() || s_worlds.back().name != s_entries[i].world)
            s_worlds.push_back(World{s_entries[i].world, i, 0});
        s_worlds.back().count++;
    }
}

int rowCount() {
    if (s_worlds.empty()) return 1;  // "Loading..."
    return s_level == 0 ? int(s_worlds.size()) : s_worlds[s_world].count;
}

int& selected() { return s_level == 0 ? s_world : s_episode; }

void keepInView() {
    const int n = rowCount();
    int& sel = selected();
    sel = std::clamp(sel, 0, n - 1);
    if (sel < s_scroll) s_scroll = sel;
    if (sel >= s_scroll + s_rows) s_scroll = sel - s_rows + 1;
    s_scroll = std::clamp(s_scroll, 0, std::max(0, n - s_rows));
}

void move(int delta, bool wrap) {
    if (s_worlds.empty()) return;
    const int n = rowCount();
    int& sel = selected();
    if (wrap) sel = ((sel + delta) % n + n) % n;
    else sel = std::clamp(sel + delta, 0, n - 1);
    s_notReady = false;
    keepInView();
}

void open() {
    s_finger.down = false;
    s_visible = true;
    s_notReady = false;
    port_warp_want_list();
    loadList();
}

void close() {
    s_visible = false;
    s_finger.down = false;
    s_padDir = s_stickDir = 0;
}

void enterLevel(int level) {
    s_level = level;
    s_scroll = 0;
    s_notReady = false;
    if (level == 1) s_episode = 0;
    keepInView();
}

void activate() {
    if (s_worlds.empty()) return;
    if (s_level == 0) {
        enterLevel(1);
        return;
    }
    if (!port_warp_ready()) {
        s_notReady = true;
        return;
    }
    const PortWarpEntry& e = s_entries[s_worlds[s_world].first + s_episode];
    port_warp_request(e.area, e.episode);
    close();
}

void back() {
    if (s_level == 1) {
        enterLevel(0);
        return;
    }
    close();
}

// str cut to fit maxPx font pixels, with "..." where it was cut.
std::string fit(const char* str, int maxPx) {
    std::string s = str;
    if (gx::overlayTextWidth(s.c_str()) <= maxPx) return s;
    while (!s.empty() && gx::overlayTextWidth((s + "...").c_str()) > maxPx) s.pop_back();
    return s + "...";
}

struct Rect {
    int x0, y0, x1, y1;
    bool contains(int x, int y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

int titleH() { return s_touch ? kTouchTitleH : kTitleH; }
int rowH() { return s_touch ? kTouchRowH : kRowH; }
int rowTop(int i) { return titleH() + 3 + i * rowH(); }

// The panel's rectangles, in window pixels from its top-left.
struct Layout {
    int glyph;         // window pixels per font pixel
    float unit;        // window pixels per layout unit
    int logicalWidth;  // layout units
    int width, height;
    int x, y;  // the panel's top-left in the window

    int at(float units) const { return int(std::lround(units * unit)); }
    int textY(const Rect& band) const { return band.y0 + (band.y1 - band.y0 - kCapH * glyph) / 2; }
    Rect title() const { return {0, 0, width, at(titleH())}; }
    Rect closeBox() const { return {at(logicalWidth - (s_touch ? 40 : titleH())), 0, width, at(titleH())}; }
    Rect backBox() const { return {0, 0, at(46), at(titleH())}; }  // by touch, over the episodes
    Rect row(int i) const { return {0, at(rowTop(i)), width, at(rowTop(i) + rowH())}; }
    int footerTop() const { return rowTop(s_rows) + 3; }
};

int logicalHeight() { return rowTop(s_rows) + 3 + kFooterH + (s_notReady || !port_warp_ready() ? kNoteH : 0); }

// As wide as the longest name and its column need, within kMinWidth..kMaxWidth.
int contentWidth() {
    int w = 0;
    for (const World& world : s_worlds) w = std::max(w, gx::overlayTextWidth(world.name.c_str()) + 30);
    for (const PortWarpEntry& e : s_entries)
        w = std::max(w, gx::overlayTextWidth(e.name) + kColumnGap + gx::overlayTextWidth(e.scene));
    return std::clamp(kPad + w + kPad, kMinWidth, kMaxWidth);
}

Layout placedAt(int glyph, int logicalWidth, int winW, int winH) {
    Layout l;
    l.glyph = glyph;
    l.unit = glyph * kSizeScale;
    l.logicalWidth = logicalWidth;
    l.width = l.at(logicalWidth);
    l.height = l.at(logicalHeight());
    l.x = (winW - l.width) / 2;
    l.y = std::max(0, (winH - l.height) / 3);
    return l;
}

Layout layoutFor(int winW, int winH) {
    int logicalWidth = contentWidth();
    if (s_touch) {
        // A row is a finger's height, about a twelfth of the screen's shorter side
        const int g = std::clamp(int(std::lround(std::min(winW, winH) / 280.0f)), 2, 6);
        const float unit = g * kSizeScale;
        logicalWidth = std::min(std::max(logicalWidth, 260), int(winW * 0.96f / unit));
        const int other = kTouchTitleH + 6 + kFooterH + kNoteH;
        s_rows = std::clamp((int(winH * 0.94f / unit) - other) / kTouchRowH, 3, 9);
        Layout t = placedAt(g, logicalWidth, winW, winH);
        t.y = std::max(0, (winH - t.height) / 2);
        return t;
    }
    s_rows = kRows;
    int glyph = std::max(2, (winH + 360) / 720);  // a font pixel is about a 720th of the height
    Layout l = placedAt(glyph, logicalWidth, winW, winH);
    while (glyph > 1 && (l.x < 0 || l.height > winH)) l = placedAt(--glyph, logicalWidth, winW, winH);
    return l;
}

void rasterize(const Layout& l) {
    const int w = l.width, h = l.height, g = l.glyph;
    s_pixels.resize(size_t(w) * h * 4);
    auto fill = [&](const Rect& r, const uint8_t c[4]) { gx::overlayFillRect(s_pixels, w, h, r.x0, r.y0, r.x1, r.y1, c); };
    auto text = [&](int x, int y, const std::string& str, const uint8_t c[4]) {
        gx::overlayText(s_pixels, w, h, x, y, str.c_str(), c, g);
    };
    auto textWidth = [&](const std::string& str) { return gx::overlayTextWidth(str.c_str()) * g; };
    // Font pixels a row's text may take, of the panel's width
    const int innerPx = int((l.logicalWidth - 2 * kPad) * kSizeScale);
    fill(Rect{0, 0, w, h}, kPanelBg);
    const Rect title = l.title();
    fill(title, kTitleBg);
    const std::string heading = s_level == 1 && !s_worlds.empty() ? s_worlds[s_world].name : "Warp";
    const bool byTouch = s_touch == 2;
    if (byTouch) {
        // Close and Back are buttons, as wide as they look
        auto button = [&](Rect r, const char* str) {
            const int in = l.at(3);
            r = Rect{r.x0 + in, r.y0 + in, r.x1 - in, r.y1 - in};
            fill(r, kAccent);
            text(r.x0 + (r.x1 - r.x0 - textWidth(str)) / 2, l.textY(r), str, kText);
        };
        const int from = s_level == 1 ? 50 : kPad;
        if (s_level == 1) button(l.backBox(), "Back");
        button(l.closeBox(), "Close");
        text(l.at(from), l.textY(title), fit(heading.c_str(), int((l.logicalWidth - from - 44) * kSizeScale)), kText);
    } else {
        text(l.at(kPad), l.textY(title), fit(heading.c_str(), innerPx - 20), kText);
        text(l.at(l.logicalWidth - kPad - 5), l.textY(title), "X", kText);
    }
    const int n = rowCount();
    for (int i = 0; i < s_rows && s_scroll + i < n; i++) {
        const int index = s_scroll + i;
        const Rect r = l.row(i);
        if (s_worlds.empty()) {
            text(l.at(kPad), l.textY(r), port_warp_ready() ? "Loading..." : "No places yet", kTextDim);
            break;
        }
        const bool sel = byTouch ? s_finger.down && !s_finger.moved && s_finger.on == index : index == selected();
        if (sel) {
            fill(r, kRowSelected);
            fill(Rect{0, r.y0, 2 * g, r.y1}, kAccent);
        }
        std::string label, right;
        if (s_level == 0) {
            label = s_worlds[index].name;
            right = ">";
        } else {
            const PortWarpEntry& e = s_entries[s_worlds[s_world].first + index];
            label = e.name;
            right = e.scene;
        }
        if (byTouch) {
            if (s_level == 1) right.clear();  // (the room's file name says nothing to a player)
            if (index + 1 < n && i + 1 < s_rows) fill(Rect{l.at(kPad), r.y1 - std::max(1, g / 3), w - l.at(kPad + kTouchBarW), r.y1}, kRowSelected);
        }
        const int rightPx = gx::overlayTextWidth(right.c_str());
        text(l.at(kPad), l.textY(r), fit(label.c_str(), innerPx - rightPx - kColumnGap), kText);
        text(w - l.at(kPad + (byTouch ? kTouchBarW : 0)) - textWidth(right), l.textY(r), right, kTextDim);
    }
    if (byTouch && n > s_rows) {  // how far down the list is
        const int top = l.at(rowTop(0)), room = l.at(rowTop(s_rows)) - top, tall = std::max(room * s_rows / n, l.at(8));
        const int y = top + (room - tall) * s_scroll / (n - s_rows);
        fill(Rect{w - l.at(kTouchBarW), y, w - l.at(1), y + tall}, kTextDim);
    }
    const int footerY = l.at(l.footerTop());
    // Where the selection is in a list longer than the rows shown
    std::string position;
    if (n > s_rows && !s_worlds.empty() && !byTouch) position = std::to_string(selected() + 1) + "/" + std::to_string(n);
    if (!position.empty()) text(w - l.at(kPad) - textWidth(position), footerY + l.at(4), position, kTextDim);
#if defined(__ANDROID__) || defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__)
    const char* hint = s_level == 0 ? "A  Open     B  Close" : "A  Warp     B  Back";
#else
    const char* hint = s_level == 0 ? "A/Enter Open   B/Esc Close" : "A/Enter Warp   B/Esc Back";
#endif
    if (byTouch && s_worlds.empty()) hint = "";
    else if (byTouch) hint = n > s_rows ? s_level == 0 ? "Tap a place, or slide for more" : "Tap where to go, or slide for more"
                             : s_level == 0 ? "Tap a place" : "Tap where to go";
    text(l.at(kPad), footerY + l.at(4), fit(hint, innerPx - gx::overlayTextWidth(position.c_str()) - kColumnGap),
         kTextDim);
    if (s_notReady || !port_warp_ready())
        text(l.at(kPad), footerY + l.at(kFooterH + 2), fit("Warps work while you can walk around", innerPx),
             s_notReady ? kNote : kTextDim);
    // Hairlines stay one or two window pixels thick at any scale.
    const int t = std::max(1, g / 2);
    fill(Rect{0, footerY, w, footerY + t}, kLine);
    fill(Rect{0, 0, w, t}, kLine);
    fill(Rect{0, h - t, w, h}, kLine);
    fill(Rect{0, 0, t, h}, kLine);
    fill(Rect{w - t, 0, w, h}, kLine);
}

Shown shownState(int winW, int winH) {
    return Shown{winW, winH, s_level, s_world, s_episode, s_scroll, int(s_entries.size()), s_notReady,
                 port_warp_ready(), s_rows, s_touch, s_finger.down && !s_finger.moved ? s_finger.on : -1};
}

// Up and down step and repeat; the rest act once. False for keys that are not the menu's.
bool menuKey(SDL_Scancode key, bool repeat) {
    switch (key) {
    case SDL_SCANCODE_UP: move(-1, !repeat); return true;
    case SDL_SCANCODE_DOWN: move(1, !repeat); return true;
    case SDL_SCANCODE_PAGEUP: move(-s_rows, false); return true;
    case SDL_SCANCODE_PAGEDOWN: move(s_rows, false); return true;
    case SDL_SCANCODE_HOME: move(-rowCount(), false); return true;
    case SDL_SCANCODE_END: move(rowCount(), false); return true;
    default: break;
    }
    if (repeat) return s_heldKey[key];
    switch (key) {
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
    case SDL_SCANCODE_SPACE:
    case SDL_SCANCODE_RIGHT: activate(); return true;
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_BACKSPACE:
    case SDL_SCANCODE_ESCAPE: back(); return true;
    default: return false;
    }
}

bool onKey(const SDL_KeyboardEvent& ev) {
    const SDL_Scancode key = ev.keysym.scancode;
    if (unsigned(key) >= SDL_NUM_SCANCODES) return false;
    if (ev.type == SDL_KEYUP) {
        const bool held = s_heldKey[key];
        s_heldKey[key] = false;
        return held;
    }
    if (ev.repeat) {
        if (!s_heldKey[key]) return false;
        if (s_visible) menuKey(key, true);
        return true;  // still the menu's after it closed: a repeating Escape would quit the game
    }
    if (!s_visible || !menuKey(key, false)) return false;
    s_heldKey[key] = true;
    return true;
}

// A first step on a held direction; warpMenuTick repeats it.
void stepHeld(int dir, bool wrap) {
    move(dir, wrap);
    s_repeatAt = SDL_GetTicks() + kRepeatDelay;
}

// Every button pressed while the menu is open is the menu's, and so is its
// release: closing the menu with B must not also press B in the game.
bool onButton(const SDL_ControllerButtonEvent& ev) {
    const int b = ev.button;
    if (b < 0 || b >= SDL_CONTROLLER_BUTTON_MAX) return false;
    if (ev.type == SDL_CONTROLLERBUTTONUP) {
        const bool held = s_heldButton[b];
        s_heldButton[b] = false;
        if ((b == SDL_CONTROLLER_BUTTON_DPAD_UP && s_padDir < 0) || (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN && s_padDir > 0))
            s_padDir = 0;
        return held;
    }
    if (!s_visible) return false;
    s_heldButton[b] = true;
    switch (b) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        s_padDir = -1;
        stepHeld(-1, true);
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        s_padDir = 1;
        stepHeld(1, true);
        break;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: move(-s_rows, false); break;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: move(s_rows, false); break;
    case SDL_CONTROLLER_BUTTON_A:
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: activate(); break;
    case SDL_CONTROLLER_BUTTON_B:
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: back(); break;
    case SDL_CONTROLLER_BUTTON_START: close(); break;
    default: break;
    }
    return true;
}

// The left stick steps through the list too. Its motion still reaches the
// game's pad, which reads nothing while the menu is open.
void onAxis(const SDL_ControllerAxisEvent& ev) {
    if (!s_visible || ev.axis != SDL_CONTROLLER_AXIS_LEFTY) return;
    const int dir = ev.value < -16000 ? -1 : ev.value > 16000 ? 1 : 0;
    if (dir == s_stickDir) return;
    s_stickDir = dir;
    if (dir) stepHeld(dir, true);
}

bool onMouse(const SDL_Event& ev) {
    if (!s_visible) return false;
    // A finger SDL also reports as the mouse is GXPC_WarpMenuFinger's.
    if ((ev.type == SDL_MOUSEMOTION ? ev.motion.which : ev.type == SDL_MOUSEWHEEL ? ev.wheel.which : ev.button.which) == SDL_TOUCH_MOUSEID)
        return true;
    const bool motion = ev.type == SDL_MOUSEMOTION;
    const bool wheel = ev.type == SDL_MOUSEWHEEL;
    const Uint32 windowID = motion ? ev.motion.windowID : wheel ? ev.wheel.windowID : ev.button.windowID;
    int winW = 0, winH = 0, drawW = 0, drawH = 0;
    if (SDL_Window* window = SDL_GetWindowFromID(windowID)) {
        SDL_GetWindowSize(window, &winW, &winH);
        SDL_GL_GetDrawableSize(window, &drawW, &drawH);
    }
    if (winW <= 0 || winH <= 0) return true;
    if (wheel) {
        move(ev.wheel.y > 0 ? -3 : ev.wheel.y < 0 ? 3 : 0, false);
        return true;
    }
    // Events are in window coordinates, the panel in drawable pixels: they differ at high DPI.
    const int px = (motion ? ev.motion.x : ev.button.x) * drawW / winW;
    const int py = (motion ? ev.motion.y : ev.button.y) * drawH / winH;
    const Layout l = layoutFor(drawW, drawH);
    const int x = px - l.x, y = py - l.y;
    const bool inside = x >= 0 && y >= 0 && x < l.width && y < l.height;
    int row = -1;
    for (int i = 0; inside && !s_worlds.empty() && i < s_rows && s_scroll + i < rowCount(); i++)
        if (l.row(i).contains(x, y)) row = s_scroll + i;
    if (row >= 0 && (motion || ev.type == SDL_MOUSEBUTTONDOWN) && row != selected()) {
        selected() = row;
        s_notReady = false;
    }
    if (ev.type != SDL_MOUSEBUTTONDOWN) return true;
    if (ev.button.button == SDL_BUTTON_RIGHT) back();
    else if (ev.button.button == SDL_BUTTON_LEFT) {
        if (inside && l.closeBox().contains(x, y)) close();
        else if (row >= 0) activate();
    }
    return true;
}

enum Hit { HIT_NONE = -1, HIT_CLOSE = -2, HIT_BACK = -3, HIT_OUTSIDE = -4 };  // else a row

int hitAt(const Layout& l, int x, int y) {
    if (x < 0 || y < 0 || x >= l.width || y >= l.height) return HIT_OUTSIDE;
    if (l.closeBox().contains(x, y)) return HIT_CLOSE;
    if (s_level == 1 && l.backBox().contains(x, y)) return HIT_BACK;
    for (int i = 0; !s_worlds.empty() && i < s_rows && s_scroll + i < rowCount(); i++)
        if (l.row(i).contains(x, y)) return s_scroll + i;
    return HIT_NONE;
}

}  // namespace

extern "C" int GXPC_WarpMenuOpen(void) { return s_visible; }

extern "C" void GXPC_WarpMenuTouch(int how) { s_touch = how; }

// what: 0 down, 1 moved, 2 up, below 0 let go of. A tap acts when it is let go where it began; a slide scrolls.
extern "C" int GXPC_WarpMenuFinger(int what, float fx, float fy) {
    if (what < 0 || !s_visible || s_winW <= 0) {
        s_finger.down = false;
        return 0;
    }
    const Layout l = layoutFor(s_winW, s_winH);
    const int x = int(fx * s_winW) - l.x, y = int(fy * s_winH) - l.y;
    if (what == 0) {
        s_finger = {true, false, y, y, hitAt(l, x, y)};
        s_notReady = false;
        return 1;
    }
    if (!s_finger.down) return 1;
    const int rh = l.at(rowH());
    if (what == 1) {
        if (std::abs(y - s_finger.y) > rh / 2) s_finger.moved = true;
        const int most = std::max(0, rowCount() - s_rows);
        while (s_finger.moved && std::abs(y - s_finger.rowY) >= rh) {
            const int dir = y > s_finger.rowY ? 1 : -1;
            s_finger.rowY += dir * rh;
            if (s_finger.on != HIT_OUTSIDE) s_scroll = std::clamp(s_scroll - dir, 0, most);
        }
        return 1;
    }
    const int on = s_finger.on;
    s_finger.down = false;
    if (s_finger.moved || hitAt(l, x, y) != on) return 1;
    if (on == HIT_CLOSE || on == HIT_OUTSIDE) close();
    else if (on == HIT_BACK) back();
    else if (on >= 0) {
        selected() = on;
        activate();
    }
    return 1;
}

namespace gx {

bool warpMenuVisible() { return s_visible; }

void warpMenuToggle() {
    if (s_visible) close();
    else open();
}

bool warpMenuHandleEvent(const SDL_Event& ev) {
    switch (ev.type) {
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        return onKey(ev.key);
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP:
        return onButton(ev.cbutton);
    case SDL_CONTROLLERAXISMOTION:
        onAxis(ev.caxis);
        return false;
    case SDL_MOUSEMOTION:
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
    case SDL_MOUSEWHEEL:
        return onMouse(ev);
    default:
        return false;
    }
}

void warpMenuTick() {
    if (!s_visible) return;
    if (s_entries.empty()) {
        loadList();
        if (!s_entries.empty()) keepInView();
    }
    const int dir = s_padDir ? s_padDir : s_stickDir;
    if (dir && int32_t(SDL_GetTicks() - s_repeatAt) >= 0) {
        move(dir, false);
        s_repeatAt = SDL_GetTicks() + kRepeatRate;
    }
}

void warpMenuRender(int winW, int winH) {
    if (!s_visible || winW <= 0 || winH <= 0) {
        s_shownValid = false;
        return;
    }
    s_winW = winW;
    s_winH = winH;
    const Layout l = layoutFor(winW, winH);
    s_scroll = std::clamp(s_scroll, 0, std::max(0, rowCount() - s_rows));  // (a phone was turned)
    const Shown state = shownState(winW, winH);
    const bool changed = !s_shownValid || state != s_shown;
    if (changed) {
        rasterize(l);
        s_shown = state;
        s_shownValid = true;
    }
    drawOverlayPanel(OVERLAY_WARP_MENU, changed ? s_pixels.data() : nullptr, l.width, l.height, l.x, l.y, 1, winW, winH);
}

}  // namespace gx
