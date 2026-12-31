/* The pad: the game's four controllers from the keyboard, SDL game controllers and GameCube
 * adapters (after sms-pc-port's platform/pad/pad.cpp).
 *
 * Controllers 1-4: every SDL game controller gets a controller of its own, in the order they
 * were plugged in (the lowest free one), and keeps it while it stays connected; the controller's
 * player light shows which. A GameCube adapter's ports feed the controllers of the same number.
 * The keyboard is controller 1. COLO_PADS=single puts every controller on controller 1 (any of
 * them plays). COLO_PAD_PORTS="xbox=1,dualsense=2" puts a controller whose name holds the text
 * (any case) on that controller.
 *
 * SDL knows most controllers (Xbox, PlayStation, Switch Pro and Joy-Cons, 8BitDo, Stadia,
 * Steam, ... through XInput, HIDAPI and its controller database); gamecontrollerdb.txt (from
 * github.com/mdqinc/SDL_GameControllerDB) next to the game or in COLO_CONTROLLER_DB adds more.
 *
 * Bindings: bindings.txt in the working directory (or COLO_BINDINGS=path), lines
 *   CONTROL = KEY|PAD_BUTTON|FIRST+SECOND ...
 * replacing that control's keys and/or controller buttons (a line with only keys keeps the
 * controller layout, and the other way round). Controls: A B X Y Z L R START DPAD_UP DPAD_DOWN
 * DPAD_LEFT DPAD_RIGHT STICK_UP STICK_DOWN STICK_LEFT STICK_RIGHT CSTICK_UP CSTICK_DOWN
 * CSTICK_LEFT CSTICK_RIGHT HALF_TILT FAST_FORWARD. Keys: letters, digits, ENTER SPACE TAB
 * LSHIFT ... F1-F12, KP_0-KP_9, or #<SDL scancode>. Controller buttons, named for an Xbox
 * controller (SDL puts other controllers' in the same places): PAD_A PAD_B PAD_X PAD_Y PAD_LB
 * PAD_RB PAD_LT PAD_RT PAD_START PAD_BACK PAD_GUIDE PAD_LSTICK PAD_RSTICK PAD_DPUP PAD_DPDOWN
 * PAD_DPLEFT PAD_DPRIGHT PAD_MISC PAD_PADDLE1-4 PAD_TOUCHPAD. The sticks always move the sticks.
 * The overlay (the backtick key) lists the bindings as they end up, as a button guide (publish_controls).
 *
 * Game Boy Advance (host/gba.c): GBA (G, a controller's Back) switches controller 1 and the
 * keyboard between the game and a GBA that is on, and holding it for a second turns the GBA on or
 * off (GBA_POWER does that at once). While a GBA has them: A, B, START, L, R, the D-pad and the
 * stick are its own, and Z, X or Y is its SELECT. While a GBA is on or being looked for by the
 * game, its socket has no controller; otherwise a controller shares the port.
 *
 * Touch controls (host/touch.c): on on an iPhone, and with COLO_TOUCH=1 elsewhere, where the mouse touches them.
 *
 * Fast-forward: holding L and R together (a GameCube controller's or a bound pair of
 * triggers, Q + E on the keyboard), or FAST_FORWARD's binding (Tab, or LB + RB on a controller,
 * the defaults bindings.txt and the launcher list), runs the game 4x (os.c) and skips movies
 * (thp.c); it presses no buttons, and the game sees neither L nor R (nor LB and RB) meanwhile.
 * COLO_FAST_FORWARD=toggle makes it a switch instead: pressing them turns it on and pressing them
 * again turns it off, with "Fast-forward" at the top right while it is on. A press still skips
 * the movie playing, but a movie that starts while it is on plays.
 *
 * Settings (environment):
 *   COLO_STICK_DEADZONE=percent  the sticks' dead zone (default 10, the game's own)
 *   COLO_TRIGGER_CLICK=percent   how far an analog trigger goes before it clicks (L/R pressed),
 *                                default 85
 *   COLO_RUMBLE=0                no rumble; COLO_RUMBLE_STRENGTH=percent (default 100)
 *   COLO_FAST_FORWARD=toggle     fast-forward on and off with a press, not while held
 *   COLO_FAST_FORWARD_SPEED=x    how many times faster fast-forward runs, to a tenth (default 4,
 *                                1.5 to 10)
 *   COLO_BACKGROUND_INPUT=1      input while the window does not have focus
 *   COLO_CSTICK_MOVE=1           Colosseum: the C-Stick moves and picks as the Control Stick does while
 *                                that is still, where the game doesn't use the C-Stick (host/gameplay.c)
 *   COLO_DEBUG_PAD=1             log what each controller reads, and each time the game turns a
 *                                motor on or off
 */
#include "colo.h"
#include "gc_adapter.h"
#include "settings.h"
#include "quitmenu.h"
#include "arrival.h"
#include "touch.h"
#include <SDL2/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>

extern "C" {
void sms_gx_set_event_callback(void (*cb)(const union SDL_Event* ev));
void sms_gx_pump_events(void);
void sms_gx_pump_events_held_ok(void);
int GXPC_GameInputBlocked(void);
int colo_test_pad(u16* buttons, s8* x, s8* y);   /* test.c: scripted input (COLO_INPUT) */
int colo_test_pad2(u16* buttons, s8* x, s8* y);  /* testpad.c: the second controller's (COLO_INPUT2) */
#if !COLO_XD
int colo_cstick_as_stick(void);                  /* gameplay.c: COLO_CSTICK_MOVE, where the game doesn't read the C-Stick */
#endif
extern s8 colo_test_cx, colo_test_cy;            /* testpad.c: its C-stick */
u16 colo_online_pad(void);                       /* online.c: B for a player whose choice time is up */
int colo_online_catching_up(void);               /* online.c: a spectator's game has turns waiting */
int colo_netcoop_fast_forward(void);             /* netcoop.c: online co-op's joining game runs at the host's (-1: its own) */
void colo_netcoop_say(const char* text);         /* netcoop.c: a co-op notice, for a few seconds */
int colo_online_blocks_pad(void);                /* online.c: and its controller has no say on this screen */
int colo_replay_on(void);                        /* replay.c: the spectator's game plays a saved battle */
int colo_replay_pad(u16* buttons, int* sx, int* sy);   /* its buttons, and whether it's paused */
int colo_replay_hold(u16 buttons, int sx, int sy);    /* while paused: 0 once it goes on */
void GXPC_PresentAgain(void);
int colo_online_enabled(void);                   /* online.c */
volatile int colo_fast_forward;                  /* os.c: the retrace clock runs colo_fast_forward_tenths */
volatile int colo_fast_forward_tenths = 40;      /* os.c: fast-forward's speed, 10 is normal */
volatile int colo_fast_forward_held;             /* thp.c: the fast-forward buttons are down, which skips a movie */
void GXPC_ExtOverlaySet(int panel, const char* text);   /* sms_gx: 1 is the status panel at the top right */
volatile u16 colo_pad_now;                       /* thp.c: A skips a movie */
int colo_exp_panel_pad(u16 buttons);             /* exppanel.c: level-up stat card input */
int colo_saves_pad(u16 buttons, int sx, int sy); /* saveslots.c: the title's list of saves */
volatile int colo_pad_moving;                    /* follower.c: so, or the C-Stick is, which can walk too */
int colo_gamecorner_pad(u16 buttons, int sx, int sy, int cx, int cy); /* gamecorner.c: the slots, capsule machines and counter */
volatile int colo_pad_steering;                  /* sdk.c: the stick or the Control Pad is pushed (fast-forward's step) */
int colo_gba_socket(int chan);                   /* gba.c */
int colo_gba_active(int chan);
int colo_gba_any(void);
int colo_gba_powered(int chan);
int colo_gba_wants_power(int chan);
u32 colo_gba_type(int chan, int link);
void colo_gba_set_power(int chan, int on);
void colo_gba_set_keys(int chan, u16 keys);
int colo_gba_looked_for(int chan);
int colo_gba_playable(int chan);
const char* colo_gba_desc(int chan);
void colo_gba_card(const char* path);
void colo_gba_attempt(int chan, u32 type);
void GXPC_GBAState(int socket, int state, const char* caption);   /* sms_gx */
void GXPC_OverlaySetControls(const char* lines);                  /* sms_gx: the overlay's list (backtick) */
void GXPC_NoteInputDevice(int controller, int sdlType, const char* name); /* sms_gx: gx_prompts.cpp */
int GXPC_PromptStyle(void);                                       /* 0 GC, 1 Xbox, 2 PS, 3 Deck, 4 Switch, 5 KB */
}

namespace {

enum {
    BTN_LEFT = 0x0001, BTN_RIGHT = 0x0002, BTN_DOWN = 0x0004, BTN_UP = 0x0008, TRIG_Z = 0x0010, TRIG_R = 0x0020,
    TRIG_L = 0x0040, BTN_A = 0x0100, BTN_B = 0x0200, BTN_X = 0x0400, BTN_Y = 0x0800, BTN_START = 0x1000,
};
enum Control {
    C_A, C_B, C_X, C_Y, C_Z, C_L, C_R, C_START, C_DUP, C_DDOWN, C_DLEFT, C_DRIGHT,
    C_UP, C_DOWN, C_LEFT, C_RIGHT, C_CUP, C_CDOWN, C_CLEFT, C_CRIGHT, C_HALF, C_FF, C_GBA, C_GBA_POWER, C_COUNT
};
const char* const kControlNames[C_COUNT] = {
    "A", "B", "X", "Y", "Z", "L", "R", "START", "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT",
    "STICK_UP", "STICK_DOWN", "STICK_LEFT", "STICK_RIGHT", "CSTICK_UP", "CSTICK_DOWN", "CSTICK_LEFT", "CSTICK_RIGHT",
    "HALF_TILT", "FAST_FORWARD", "GBA", "GBA_POWER",
};
struct Name { const char* name; int code; };
// SDL scancodes are USB HID usage ids
const Name kKeys[] = {
    {"A", 4}, {"B", 5}, {"C", 6}, {"D", 7}, {"E", 8}, {"F", 9}, {"G", 10}, {"H", 11}, {"I", 12}, {"J", 13}, {"K", 14},
    {"L", 15}, {"M", 16}, {"N", 17}, {"O", 18}, {"P", 19}, {"Q", 20}, {"R", 21}, {"S", 22}, {"T", 23}, {"U", 24},
    {"V", 25}, {"W", 26}, {"X", 27}, {"Y", 28}, {"Z", 29}, {"1", 30}, {"2", 31}, {"3", 32}, {"4", 33}, {"5", 34},
    {"6", 35}, {"7", 36}, {"8", 37}, {"9", 38}, {"0", 39}, {"ENTER", 40}, {"RETURN", 40}, {"ESCAPE", 41}, {"ESC", 41},
    {"BACKSPACE", 42}, {"TAB", 43}, {"SPACE", 44}, {"MINUS", 45}, {"EQUALS", 46}, {"LBRACKET", 47}, {"RBRACKET", 48},
    {"SEMICOLON", 51}, {"APOSTROPHE", 52}, {"COMMA", 54}, {"PERIOD", 55}, {"SLASH", 56}, {"F1", 58}, {"F2", 59},
    {"F3", 60}, {"F4", 61}, {"F5", 62}, {"F6", 63}, {"F7", 64}, {"F8", 65}, {"F9", 66}, {"F10", 67}, {"F11", 68},
    {"F12", 69}, {"RIGHT", 79}, {"LEFT", 80}, {"DOWN", 81}, {"UP", 82}, {"KP_DIVIDE", 84}, {"KP_MULTIPLY", 85},
    {"KP_MINUS", 86}, {"KP_PLUS", 87}, {"KP_ENTER", 88}, {"KP_1", 89}, {"KP_2", 90}, {"KP_3", 91}, {"KP_4", 92},
    {"KP_5", 93}, {"KP_6", 94}, {"KP_7", 95}, {"KP_8", 96}, {"KP_9", 97}, {"KP_0", 98}, {"LCTRL", 224},
    {"LSHIFT", 225}, {"LALT", 226}, {"RCTRL", 228}, {"RSHIFT", 229}, {"RALT", 230},
};
// SDL_CONTROLLER_BUTTON_* numbers, and the two triggers
enum { SRC_LT = SDL_CONTROLLER_BUTTON_MAX, SRC_RT, SRC_COUNT };
const Name kPadButtons[] = {
    {"PAD_A", SDL_CONTROLLER_BUTTON_A}, {"PAD_B", SDL_CONTROLLER_BUTTON_B}, {"PAD_X", SDL_CONTROLLER_BUTTON_X},
    {"PAD_Y", SDL_CONTROLLER_BUTTON_Y}, {"PAD_BACK", SDL_CONTROLLER_BUTTON_BACK}, {"PAD_GUIDE", SDL_CONTROLLER_BUTTON_GUIDE},
    {"PAD_START", SDL_CONTROLLER_BUTTON_START}, {"PAD_LSTICK", SDL_CONTROLLER_BUTTON_LEFTSTICK},
    {"PAD_RSTICK", SDL_CONTROLLER_BUTTON_RIGHTSTICK}, {"PAD_LB", SDL_CONTROLLER_BUTTON_LEFTSHOULDER},
    {"PAD_RB", SDL_CONTROLLER_BUTTON_RIGHTSHOULDER}, {"PAD_DPUP", SDL_CONTROLLER_BUTTON_DPAD_UP},
    {"PAD_DPDOWN", SDL_CONTROLLER_BUTTON_DPAD_DOWN}, {"PAD_DPLEFT", SDL_CONTROLLER_BUTTON_DPAD_LEFT},
    {"PAD_DPRIGHT", SDL_CONTROLLER_BUTTON_DPAD_RIGHT}, {"PAD_MISC", SDL_CONTROLLER_BUTTON_MISC1},
    {"PAD_PADDLE1", SDL_CONTROLLER_BUTTON_PADDLE1}, {"PAD_PADDLE2", SDL_CONTROLLER_BUTTON_PADDLE2},
    {"PAD_PADDLE3", SDL_CONTROLLER_BUTTON_PADDLE3}, {"PAD_PADDLE4", SDL_CONTROLLER_BUTTON_PADDLE4},
    {"PAD_TOUCHPAD", SDL_CONTROLLER_BUTTON_TOUCHPAD}, {"PAD_LT", SRC_LT}, {"PAD_RT", SRC_RT},
};

const char* const kDefaultBindings =
    "A = SPACE X\n"
    "B = LSHIFT C\n"
    "X = V\n"
    "Y = F\n"
    "Z = Z\n"
    "L = Q\n"
    "R = E\n"
    "START = ENTER\n"
    "DPAD_UP = 1\n"
    "DPAD_DOWN = 2\n"
    "DPAD_LEFT = 3\n"
    "DPAD_RIGHT = 4\n"
    "STICK_UP = W UP\n"
    "STICK_DOWN = S DOWN\n"
    "STICK_LEFT = A LEFT\n"
    "STICK_RIGHT = D RIGHT\n"
    "CSTICK_UP = I\n"
    "CSTICK_DOWN = K\n"
    "CSTICK_LEFT = J\n"
    "CSTICK_RIGHT = L\n"
    "HALF_TILT = LCTRL\n"
    "FAST_FORWARD = TAB\n"
    "A = PAD_A\n"
    "B = PAD_B\n"
    "X = PAD_X\n"
    "Y = PAD_Y\n"
    "Z = PAD_RB\n"
    "L = PAD_LT\n"
    "R = PAD_RT\n"
    "START = PAD_START\n"
    "DPAD_UP = PAD_DPUP\n"
    "DPAD_DOWN = PAD_DPDOWN\n"
    "DPAD_LEFT = PAD_DPLEFT\n"
    "DPAD_RIGHT = PAD_DPRIGHT\n"
    "FAST_FORWARD = PAD_LB+PAD_RB\n"
    "GBA = G\n"
    "GBA = PAD_BACK\n";

// a binding: one key or button, or two held together (FIRST+SECOND, the second's code plus one
// above kComboShift)
const int kComboShift = 10, kMaxBind = 8;
int combo(int a, int b) { return a | (b + 1) << kComboShift; }
int first(int bind) { return bind & ((1 << kComboShift) - 1); }
int second(int bind) { return (bind >> kComboShift) - 1; }
int g_kbind[C_COUNT][kMaxBind], g_nk[C_COUNT];
int g_pbind[C_COUNT][kMaxBind], g_np[C_COUNT];

int g_deadzone = 10;          // percent of a stick's travel
const int kGameDeadzone = 10; // the game's own (InputClampStick)
int g_click = 85 * 255 / 100; // trigger travel that counts as L/R pressed
u16 g_rumble = 0xFFFF;        // rumble strength, 0 off
bool g_single, g_background, g_debug;
// split-screen co-op with the keyboard as player 1 (COLO_COOP_PADS=keyboard): the controllers are numbered from player 2
bool g_coopKeyboard;
bool g_ffToggle;              // COLO_FAST_FORWARD=toggle: a press turns fast-forward on or off
bool g_ffOn, g_ffWasHeld;     // toggled on; its buttons were down at the last read
int g_ffOwnTenths = 40;       // this player's own fast-forward speed (the host's takes its place while co-op follows it)
bool g_scriptOnly;           // COLO_INPUT_ONLY=1 (tests): only COLO_INPUT, no keyboard or controller
bool g_focused = true;
static volatile int g_window_focused = 1;   // real window focus, even with COLO_BACKGROUND_INPUT=1 (for COLO_MUTE_UNFOCUSED)
extern "C" int colo_window_focused(void) { return __atomic_load_n(&g_window_focused, __ATOMIC_RELAXED); }

// --- controllers --------------------------------------------------------------
struct Ctl {
    SDL_GameController* gc;
    SDL_JoystickID id;
    int port;          // 0-3
    char name[64];
};
const int kMaxCtl = 16;
Ctl g_ctl[kMaxCtl];
int g_nctl;
bool g_motor[4];       // each controller's motor, as the game set it
bool g_rescan = true;  // a controller came or went

struct PortRule { char text[48]; int port; };
PortRule g_rules[8];
int g_nrules;

int name_port(const char* name)
{
    char low[64]; size_t i = 0;
    for (; name[i] && i < sizeof low - 1; i++) low[i] = (char)tolower((unsigned char)name[i]);
    low[i] = 0;
    for (int r = 0; r < g_nrules; r++) if (strstr(low, g_rules[r].text)) return g_rules[r].port;
    return -1;
}

void set_rumble(const Ctl& c, bool on)
{
    const u16 s = on ? g_rumble : 0;
    SDL_GameControllerRumble(c.gc, s, s, s ? 10000 : 0);   // until the game stops it
}

#ifdef __APPLE__
// Which of SDL's drivers reads a controller, and over what, for the log: the GUID's driver byte
// ('h' SDL's HIDAPI driver, 'm' Apple's GameController framework, 0 the plain IOKit driver), and
// for HIDAPI the bus that starts its path ("USB_057e_2009_..." or "Bluetooth_057e_2009_...").
std::string mac_driver_note(SDL_GameController* gc)
{
    SDL_Joystick* j = SDL_GameControllerGetJoystick(gc);
    if (!j) return "";
    const Uint8 driver = SDL_JoystickGetGUID(j).data[14];
    std::string note = driver == 'h' ? "HIDAPI" : driver == 'm' ? "Apple GameController" : driver == 0 ? "IOKit" : "driver ";
    if (driver != 'h' && driver != 'm' && driver != 0) note += (char)driver;
    const char* path = SDL_JoystickPath(j);
    if (driver == 'h' && path) {
        const char* end = strchr(path, '_');
        note += ", " + (end ? std::string(path, end - path) : std::string(path));
        if (end && !strncmp(path, "Bluetooth", 9) && SDL_GameControllerGetType(gc) == SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO)
            note += "; turned on before the game starts, Apple's driver reads it instead";
    }
    return " (" + note + ")";
}
#endif

void rescan()
{
    // gone
    for (int i = 0; i < g_nctl;) {
        if (SDL_GameControllerGetAttached(g_ctl[i].gc)) { i++; continue; }
        colo_log("[pad] controller %d: %s disconnected\n", g_ctl[i].port + 1, g_ctl[i].name);
        SDL_GameControllerClose(g_ctl[i].gc);
        g_ctl[i] = g_ctl[--g_nctl];
    }
    // new
    for (int d = 0; d < SDL_NumJoysticks() && g_nctl < kMaxCtl; d++) {
        if (!SDL_IsGameController(d)) continue;
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(d);
        bool known = false;
        for (int i = 0; i < g_nctl; i++) known = known || g_ctl[i].id == id;
        if (known) continue;
        SDL_GameController* gc = SDL_GameControllerOpen(d);
#ifdef __APPLE__
        if (!gc) {
            const char* name = SDL_GameControllerNameForIndex(d);
            colo_log("[pad] couldn't open %s: %s\n", name ? name : "a controller", SDL_GetError());
        }
#endif
        if (!gc) continue;
        Ctl& c = g_ctl[g_nctl++];
        c.gc = gc; c.id = id;
        snprintf(c.name, sizeof c.name, "%s", SDL_GameControllerName(gc) ? SDL_GameControllerName(gc) : "(no name)");
        int port = g_single ? 0 : name_port(c.name);
        if (port < 0) {   // the lowest controller no other SDL controller has
            port = g_coopKeyboard ? 1 : 0;
            for (int p = g_coopKeyboard ? 1 : 0; p < 4; p++) {
                bool used = false;
                for (int i = 0; i < g_nctl - 1; i++) used = used || g_ctl[i].port == p;
                if (!used) { port = p; break; }
            }
        }
        c.port = port;
        SDL_GameControllerSetPlayerIndex(gc, port);
        if (g_motor[port] && g_focused) set_rumble(c, true);
#ifdef __APPLE__
        colo_log("[pad] controller %d: %s%s%s\n", port + 1, c.name,
                 SDL_GameControllerHasRumble(gc) ? "" : " (no rumble)", mac_driver_note(gc).c_str());
#else
        colo_log("[pad] controller %d: %s%s\n", port + 1, c.name,
                 SDL_GameControllerHasRumble(gc) ? "" : " (no rumble)");
#endif
    }
}

// --- bindings -----------------------------------------------------------------
int lookup(const Name* t, size_t n, const char* s)
{
    for (size_t i = 0; i < n; i++) if (!strcasecmp(t[i].name, s)) return t[i].code;
    return -1;
}
int key_code(const char* s) { return s[0] == '#' ? atoi(s + 1) : lookup(kKeys, sizeof kKeys / sizeof kKeys[0], s); }
int pad_code(const char* s) { return lookup(kPadButtons, sizeof kPadButtons / sizeof kPadButtons[0], s); }

void parse_bindings(const char* text, const char* src)
{
    int line = 0;
    for (const char* p = text; *p;) {
        line++;
        char buf[256];
        size_t n = strcspn(p, "\r\n");
        if (n >= sizeof buf) n = sizeof buf - 1;
        memcpy(buf, p, n); buf[n] = 0;
        p += n; while (*p == '\r' || *p == '\n') { if (*p == '\n') { p++; break; } p++; }
        if (char* h = strchr(buf, '#')) if (h == buf || h[-1] == ' ' || h[-1] == '\t') *h = 0;
        char* eq = strchr(buf, '=');
        if (!eq) continue;
        *eq = 0;
        char* name = strtok(buf, " \t");
        if (!name) continue;
        int c = -1;
        for (int i = 0; i < C_COUNT; i++) if (!strcasecmp(kControlNames[i], name)) c = i;
        if (c < 0) { colo_log("[pad] %s:%d: unknown control '%s'\n", src, line, name); continue; }
        int keys[kMaxBind], nk = 0, pads[kMaxBind], np = 0;
        bool anyKey = false, anyPad = false;
        for (char* k = strtok(eq + 1, " \t,"); k; k = strtok(NULL, " \t,")) {
            char* two = strchr(k, '+');
            if (two) *two++ = 0;
            const bool pad = !strncasecmp(k, "PAD_", 4);
            if (two && (!strncasecmp(two, "PAD_", 4)) != pad) {
                colo_log("[pad] %s:%d: '%s+%s' mixes a key and a controller button\n", src, line, k, two);
                continue;
            }
            int a = pad ? pad_code(k) : key_code(k), b = two ? (pad ? pad_code(two) : key_code(two)) : -1;
            if (a < 0 || (two && b < 0)) { colo_log("[pad] %s:%d: unknown %s '%s'\n", src, line, pad ? "button" : "key", a < 0 ? k : two); continue; }
            if (pad) { anyPad = true; if (np < kMaxBind) pads[np++] = two ? combo(a, b) : a; }
            else { anyKey = true; if (nk < kMaxBind) keys[nk++] = two ? combo(a, b) : a; }
        }
        if (anyKey || !anyPad) { memcpy(g_kbind[c], keys, sizeof keys[0] * nk); g_nk[c] = nk; }
        if (anyPad) { memcpy(g_pbind[c], pads, sizeof pads[0] * np); g_np[c] = np; }
    }
}

// --- reading --------------------------------------------------------------------
const u8* g_keys;
int g_nkeys;
bool key(int code) { return g_focused && !g_scriptOnly && code >= 0 && code < g_nkeys && g_keys[code]; }

// one port's SDL controllers, put together
struct PadState { bool btn[SDL_CONTROLLER_BUTTON_MAX]; int axis[SDL_CONTROLLER_AXIS_MAX]; bool any; };

int trigger(const PadState& s, int src) { int v = s.axis[src == SRC_LT ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT]; return v > 0 ? v * 255 / 32767 : 0; }
bool src_down(const PadState& s, int src) { return src >= SRC_LT ? trigger(s, src) >= g_click : s.btn[src]; }

// the controller buttons FAST_FORWARD is held on, when two held together (LB + RB): meanwhile they press nothing
// else (RB is also Z), as L and R press nothing while they fast-forward
int g_ffButtons[2] = {-1, -1};

// a control held on the keyboard (port 1 only) or on this port's controllers
bool held(int c, const PadState& s, bool keyboard)
{
    if (keyboard)
        for (int i = 0; i < g_nk[c]; i++) {
            const int a = first(g_kbind[c][i]), b = second(g_kbind[c][i]);
            if (key(a) && (b < 0 || key(b))) return true;
        }
    for (int i = 0; i < g_np[c]; i++) {
        const int a = first(g_pbind[c][i]), b = second(g_pbind[c][i]);
        if (c != C_FF && b < 0 && (a == g_ffButtons[0] || a == g_ffButtons[1])) continue;
        if (src_down(s, a) && (b < 0 || src_down(s, b))) return true;
    }
    return false;
}
// L or R's travel: the bound triggers' own, full for a key or button
int analog(int c, const PadState& s, bool keyboard)
{
    int v = 0;
    for (int i = 0; i < g_np[c]; i++) {
        const int a = g_pbind[c][i];
        if (a >= SRC_LT && second(a) < 0) v = std::max(v, trigger(s, a));
    }
    return held(c, s, keyboard) ? 255 : v;
}

int axis100(int v) { return std::max(v * 100 / 32767, -100); }
// the player's dead zone in place of the game's: what is past it spreads over the travel past
// the game's, so the rim reads the same at any setting and the default changes nothing
int dead_zone(int x)
{
    const int m = x < 0 ? -x : x;
    if (m <= g_deadzone) return 0;
    const int v = kGameDeadzone + (m - g_deadzone) * (100 - kGameDeadzone) / (100 - g_deadzone);
    return x < 0 ? -std::min(v, 127) : std::min(v, 127);
}

struct Status { u16 b; int sx, sy, cx, cy, l, r; bool connected; };

void fill(int port, Status& st)
{
    PadState s = {};
    // one take of SDL's controllers' lock for them all, not one for each button and stick: on Windows the controllers
    // update on a thread of their own, which holds that lock through each update, and an update can take half a
    // second (ext/sms_gx gx_platform.cpp padThread)
    const bool lock = g_nctl > 0 && g_focused && !g_scriptOnly;
    if (lock) SDL_LockJoysticks();
    for (int i = 0; i < g_nctl; i++) {
        if (g_ctl[i].port != port || !g_focused || g_scriptOnly) continue;
        s.any = true;
        for (int k = 0; k < SDL_CONTROLLER_BUTTON_MAX; k++) s.btn[k] = s.btn[k] || SDL_GameControllerGetButton(g_ctl[i].gc, (SDL_GameControllerButton)k);
        for (int k = 0; k < SDL_CONTROLLER_AXIS_MAX; k++) {
            int v = SDL_GameControllerGetAxis(g_ctl[i].gc, (SDL_GameControllerAxis)k);
            if (abs(v) > abs(s.axis[k])) s.axis[k] = v;
        }
    }
    if (lock) SDL_UnlockJoysticks();
    const bool kb = port == 0;
    g_ffButtons[0] = g_ffButtons[1] = -1;
    for (int i = 0; port == 0 && i < g_np[C_FF]; i++) {
        const int a = first(g_pbind[C_FF][i]), b = second(g_pbind[C_FF][i]);
        if (b >= 0 && src_down(s, a) && src_down(s, b)) { g_ffButtons[0] = a; g_ffButtons[1] = b; break; }
    }
    static const struct { int c; u16 bit; } map[] = {
        {C_A, BTN_A}, {C_B, BTN_B}, {C_X, BTN_X}, {C_Y, BTN_Y}, {C_Z, TRIG_Z}, {C_START, BTN_START},
        {C_DUP, BTN_UP}, {C_DDOWN, BTN_DOWN}, {C_DLEFT, BTN_LEFT}, {C_DRIGHT, BTN_RIGHT},
    };
    u16 b = 0;
    for (auto& m : map) if (held(m.c, s, kb)) b |= m.bit;
    int l = analog(C_L, s, kb), r = analog(C_R, s, kb);
    if (l >= g_click) b |= TRIG_L;
    if (r >= g_click) b |= TRIG_R;
    // sticks: raw, about +-100 at the rim (the game applies its dead zone and circle)
    const int full = held(C_HALF, s, kb) ? 50 : 100;
    int x = (held(C_RIGHT, s, kb) - held(C_LEFT, s, kb)) * full, y = (held(C_UP, s, kb) - held(C_DOWN, s, kb)) * full;
    if (x && y) { x = x * 7 / 10; y = y * 7 / 10; }
    int cx = (held(C_CRIGHT, s, kb) - held(C_CLEFT, s, kb)) * 100, cy = (held(C_CUP, s, kb) - held(C_CDOWN, s, kb)) * 100;
    int sx = dead_zone(axis100(s.axis[SDL_CONTROLLER_AXIS_LEFTX])), sy = dead_zone(axis100(-s.axis[SDL_CONTROLLER_AXIS_LEFTY]));
    int pcx = dead_zone(axis100(s.axis[SDL_CONTROLLER_AXIS_RIGHTX])), pcy = dead_zone(axis100(-s.axis[SDL_CONTROLLER_AXIS_RIGHTY]));
    bool connected = s.any || kb;
    // the GameCube adapter's port of the same number
    GcAdapterInput gc;
    if (g_focused && !g_scriptOnly && gc_adapter_read(port, &gc)) {
        connected = true;
        static const u16 b1[8] = {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_LEFT, BTN_RIGHT, BTN_DOWN, BTN_UP};
        static const u16 b2[4] = {BTN_START, TRIG_Z, TRIG_R, TRIG_L};
        for (int k = 0; k < 8; k++) if (gc.b1 & (1 << k)) b |= b1[k];
        for (int k = 0; k < 4; k++) if (gc.b2 & (1 << k)) b |= b2[k];
        int al = gc.lt > 30 ? (gc.lt - 30) * 255 / 225 : 0, ar = gc.rt > 30 ? (gc.rt - 30) * 255 / 225 : 0;
        l = std::max(l, (gc.b2 & 8) ? 255 : al); r = std::max(r, (gc.b2 & 4) ? 255 : ar);
        // its stick wins once past the dead zone, so one that drifts does not hide another's
        const int gx = dead_zone(gc.lx), gy = dead_zone(gc.ly), gcx = dead_zone(gc.cx), gcy = dead_zone(gc.cy);
        if (gx || gy) { sx = gx; sy = gy; }
        if (gcx || gcy) { pcx = gcx; pcy = gcy; }
        if (port == 0 && (gc.b1 || (gc.b2 & 0x0F) || gx || gy || gcx || gcy))
            GXPC_NoteInputDevice(2, 0, "GameCube");
    }
    if (port == 0 && colo_touch_on()) {
        bool used = false;
        for (int k = 0; k < SDL_CONTROLLER_BUTTON_MAX; k++) used = used || s.btn[k];
        for (int k = 0; k < SDL_CONTROLLER_AXIS_MAX; k++) used = used || abs(s.axis[k]) > 16000;
        TouchPad t;
        colo_touch_read(&t, used);
        b |= t.buttons;
        l = std::max(l, t.l); r = std::max(r, t.r);
        if (t.sx || t.sy) { sx = t.sx; sy = t.sy; }
        if (t.cx || t.cy) { pcx = t.cx; pcy = t.cy; }
        if (t.active) GXPC_NoteInputDevice(COLO_AOT ? 0 : 2, 0, "GameCube");   // (0 on a phone is the touch controls)
    }
    st.b = b; st.l = l; st.r = r;
    st.sx = x ? x : sx; st.sy = y ? y : sy;
    st.cx = cx ? cx : pcx; st.cy = cy ? cy : pcy;
    st.connected = connected;
    if (port == 0 && held(C_FF, s, kb)) st.b |= 0x8000;   // FAST_FORWARD's own binding (not a GameCube button)
}

}  // namespace
/* a key for the renderer's own menus (the warp menu), from the touch controls: again: it repeats */
extern "C" void colo_touch_key(int key, int down, int again)
{
    static const SDL_Scancode codes[] = {SDL_SCANCODE_F8, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_RETURN, SDL_SCANCODE_ESCAPE};
    SDL_Event e = {};
    e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.key.repeat = (Uint8)again;
    e.key.keysym.scancode = codes[key];
    e.key.keysym.sym = SDL_GetKeyFromScancode(codes[key]);
    SDL_PushEvent(&e);
}
namespace {

// the mouse as a finger on the touch controls, for testing them
void mouse_finger(int what, u32 window, u32 mouse, int x, int y)
{
    int w = 0, h = 0;
    if (!colo_touch_on() || mouse == SDL_TOUCH_MOUSEID) return;   // (SDL's mouse events for a finger)
    SDL_GetWindowSize(SDL_GetWindowFromID(window), &w, &h);
    if (w > 0 && h > 0) colo_touch_finger(what, -1, (float)x / (float)w, (float)y / (float)h);
}

void on_event(const union SDL_Event* e)
{
    const SDL_Event& ev = *(const SDL_Event*)e;
    switch (ev.type) {
    case SDL_CONTROLLERDEVICEADDED:
    case SDL_CONTROLLERDEVICEREMOVED:
        g_rescan = true;
        break;
#if COLO_ANDROID
    case SDL_KEYDOWN:   // Android's Back (SDL makes it a key): the pause menu, as the touch controls' MENU has it, for a
        // player with a controller and no MENU on the screen (the game saves for itself first)
        if (ev.key.keysym.scancode == SDL_SCANCODE_AC_BACK && !ev.key.repeat) colo_leave(0);
        break;
#endif
    case SDL_FINGERDOWN: colo_touch_finger(TOUCH_DOWN, ev.tfinger.fingerId, ev.tfinger.x, ev.tfinger.y); break;
    case SDL_FINGERMOTION: colo_touch_finger(TOUCH_MOVE, ev.tfinger.fingerId, ev.tfinger.x, ev.tfinger.y); break;
    case SDL_FINGERUP: colo_touch_finger(TOUCH_UP, ev.tfinger.fingerId, ev.tfinger.x, ev.tfinger.y); break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        if (ev.button.button == SDL_BUTTON_LEFT)
            mouse_finger(ev.type == SDL_MOUSEBUTTONDOWN ? TOUCH_DOWN : TOUCH_UP, ev.button.windowID, ev.button.which, ev.button.x, ev.button.y);
        break;
    case SDL_MOUSEMOTION:
        mouse_finger(TOUCH_MOVE, ev.motion.windowID, ev.motion.which, ev.motion.x, ev.motion.y);
        break;
    case SDL_DROPFILE:   // an e-Reader card's dot code, for a GBA with an e-Reader (gba.c)
        if (ev.drop.file) { colo_gba_card(ev.drop.file); SDL_free(ev.drop.file); }
        break;
    case SDL_WINDOWEVENT:
        if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            __atomic_store_n(&g_window_focused, 0, __ATOMIC_RELAXED);
            if (g_focused && !g_background) {
                g_focused = false;
                colo_touch_release();
                for (int i = 0; i < g_nctl; i++) set_rumble(g_ctl[i], false);
                for (int p = 0; p < 4; p++) gc_adapter_rumble(p, false);
            }
        } else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
            __atomic_store_n(&g_window_focused, 1, __ATOMIC_RELAXED);
            if (!g_focused) {
                g_focused = true;
                for (int i = 0; i < g_nctl; i++) if (g_motor[g_ctl[i].port]) set_rumble(g_ctl[i], true);
                for (int p = 0; p < 4; p++) gc_adapter_rumble(p, g_motor[p] && g_rumble);
            }
        }
        break;
    }
}

void stop_rumble_at_exit()
{
    for (int i = 0; i < g_nctl; i++) set_rumble(g_ctl[i], false);
    for (int p = 0; p < 4; p++) gc_adapter_rumble(p, false);
    gc_adapter_flush_rumble();
}

int env_int(const char* n, int def, int lo, int hi)
{
    const char* e = getenv(n);
    if (!e || !*e) return def;
    int v = atoi(e);
    return v < lo ? lo : v > hi ? hi : v;
}

// --- the overlay's list of controls ---------------------------------------------
// The overlay (backtick) lists the controls as they are bound now (defaults, then bindings.txt or the launcher's
// COLO_BINDINGS), so it can be used as a button guide.
std::string key_label(int code)
{
    for (const Name& n : kKeys) {
        if (n.code != code) continue;
        const char* k = n.name;
        if (!k[1] || (k[0] == 'F' && isdigit((unsigned char)k[1]))) return k;
        std::string out;
        size_t i = 0;
        if (!strncmp(k, "KP_", 3)) out = "Num ", i = 3;   /* KP_8: Num 8, KP_ENTER: Num Enter */
        if ((k[0] == 'L' || k[0] == 'R') && (!strcmp(k + 1, "SHIFT") || !strcmp(k + 1, "CTRL") || !strcmp(k + 1, "ALT"))) out += k[i++];
        out += k[i++];
        for (; k[i]; i++) out += (char)tolower((unsigned char)k[i]);
        return out;
    }
    const char* sdl = SDL_GetScancodeName((SDL_Scancode)code);
    return sdl && *sdl ? sdl : "#" + std::to_string(code);
}
std::string pad_label(int code)
{
    switch (code) {
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return "L3";
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return "R3";
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return "LB";
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "RB";
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return "D-pad up";
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return "D-pad down";
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return "D-pad left";
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return "D-pad right";
    case SDL_CONTROLLER_BUTTON_MISC1: return "Share";
    case SDL_CONTROLLER_BUTTON_TOUCHPAD: return "Touchpad";
    }
    for (const Name& n : kPadButtons) {
        if (n.code != code) continue;
        std::string out = n.name + 4;   /* PAD_BACK: Back */
        for (size_t i = 1; i < out.size() && out.size() > 2; i++) out[i] = (char)tolower((unsigned char)out[i]);
        return out;
    }
    return "?";
}
std::string bind_label(int bind, bool pad)
{
    const int a = first(bind), b = second(bind);
    std::string out = pad ? pad_label(a) : key_label(a);
    if (b >= 0) out += " + " + (pad ? pad_label(b) : key_label(b));
    return out;
}
// a control's keys or buttons, "Space, X"
std::string binds(int c, bool pad)
{
    std::string out;
    const int n = pad ? g_np[c] : g_nk[c];
    for (int i = 0; i < n; i++) out += (i ? ", " : "") + bind_label(pad ? g_pbind[c][i] : g_kbind[c][i], pad);
    return out;
}
// four controls' (up, down, left, right) keys or buttons: "W S A D, arrows"
std::string directions(int up, bool pad, const char* arrows)
{
    const int* const bind[4] = {pad ? g_pbind[up] : g_kbind[up], pad ? g_pbind[up + 1] : g_kbind[up + 1],
                                pad ? g_pbind[up + 2] : g_kbind[up + 2], pad ? g_pbind[up + 3] : g_kbind[up + 3]};
    int n = kMaxBind;
    for (int d = 0; d < 4; d++) n = std::min(n, pad ? g_np[up + d] : g_nk[up + d]);
    // the arrow keys (or the D-pad's buttons) in their own places say so in one word
    const int same[4] = {pad ? SDL_CONTROLLER_BUTTON_DPAD_UP : 82, pad ? SDL_CONTROLLER_BUTTON_DPAD_DOWN : 81,
                         pad ? SDL_CONTROLLER_BUTTON_DPAD_LEFT : 80, pad ? SDL_CONTROLLER_BUTTON_DPAD_RIGHT : 79};
    std::string out;
    for (int i = 0; i < n; i++) {
        bool arrow = true;
        for (int d = 0; d < 4; d++) arrow = arrow && bind[d][i] == same[d];
        std::string one;
        if (arrow) one = arrows;
        else
            for (int d = 0; d < 4; d++) one += (d ? " " : "") + bind_label(bind[d][i], pad);
        out += (i ? ", " : "") + one;
    }
    return out;
}
void publish_controls()
{
    std::string t;
    auto row = [&](const std::string& what, const std::string& keys, const std::string& pad) {
        t += what + "\t" + (keys.empty() ? "-" : keys) + "\t" + (pad.empty() ? "-" : pad) + "\n";
    };
    row("GameCube", "Keyboard", "Controller");
    static const struct { int c; const char* name; } buttons[] = {
        {C_A, "A"}, {C_B, "B"}, {C_X, "X"}, {C_Y, "Y"}, {C_Z, "Z"}, {C_L, "L"}, {C_R, "R"}, {C_START, "Start"},
    };
    for (auto& b : buttons) row(b.name, binds(b.c, false), binds(b.c, true));
    row("Control Stick", directions(C_UP, false, "arrow keys"), "left stick" + (directions(C_UP, true, "D-pad").empty() ? std::string() : ", " + directions(C_UP, true, "D-pad")));
    row("  half tilt (walk)", binds(C_HALF, false), binds(C_HALF, true));
    row("C-Stick", directions(C_CUP, false, "arrow keys"), "right stick" + (directions(C_CUP, true, "D-pad").empty() ? std::string() : ", " + directions(C_CUP, true, "D-pad")));
    row("Control Pad", directions(C_DUP, false, "arrow keys"), directions(C_DUP, true, "D-pad"));
    // fast-forward: L and R together, or its own binding
    char what[64];
    const int t10 = colo_fast_forward_tenths;
    if (t10 % 10) snprintf(what, sizeof what, "Fast-forward %d.%dx%s", t10 / 10, t10 % 10, g_ffToggle ? " (on/off)" : "");
    else snprintf(what, sizeof what, "Fast-forward %dx%s", t10 / 10, g_ffToggle ? " (on/off)" : "");
    auto both = [&](bool pad) {
        std::string l = (pad ? g_np[C_L] : g_nk[C_L]) ? bind_label(pad ? g_pbind[C_L][0] : g_kbind[C_L][0], pad) : "";
        std::string r = (pad ? g_np[C_R] : g_nk[C_R]) ? bind_label(pad ? g_pbind[C_R][0] : g_kbind[C_R][0], pad) : "";
        std::string out = !l.empty() && !r.empty() ? l + " + " + r : "";
        const std::string own = binds(C_FF, pad);
        if (!own.empty()) out += (out.empty() ? "" : ", ") + own;
        return out;
    };
    row(what, both(false), both(true));
    row("Game Boy Advance (hold: on/off)", binds(C_GBA, false), binds(C_GBA, true));
    row("Online co-op (pause menu)", binds(C_Z, false) + ", Backspace", "Select / View, " + binds(C_Z, true));
    t += "Directions go up, down, left, right. GameCube controllers on an adapter play as on a GameCube.\n";
    GXPC_OverlaySetControls(t.c_str());
}

bool g_inited;
void init()
{
    if (g_inited) return;
    g_inited = true;
    g_deadzone = env_int("COLO_STICK_DEADZONE", kGameDeadzone, 0, 50);
    g_click = env_int("COLO_TRIGGER_CLICK", 85, 10, 100) * 255 / 100;
    if (const char* e = getenv("COLO_RUMBLE")) if (!strcmp(e, "0")) g_rumble = 0;
    if (g_rumble) g_rumble = (u16)(env_int("COLO_RUMBLE_STRENGTH", 100, 0, 100) * 0xFFFF / 100);
    g_single = getenv("COLO_PADS") && !strcasecmp(getenv("COLO_PADS"), "single");
    g_coopKeyboard = !g_single && getenv("COLO_COOP_PADS") && !strcasecmp(getenv("COLO_COOP_PADS"), "keyboard") &&
                     getenv("COLO_COOP") && strcmp(getenv("COLO_COOP"), "0") != 0;
    g_background = getenv("COLO_BACKGROUND_INPUT") || getenv("COLO_INPUT");
    g_scriptOnly = getenv("COLO_INPUT_ONLY") != NULL;
    g_debug = getenv("COLO_DEBUG_PAD") != NULL;
    if (const char* e = getenv("COLO_FAST_FORWARD")) g_ffToggle = !strcasecmp(e, "toggle");
    if (const char* e = getenv("COLO_FAST_FORWARD_SPEED")) {
        const double x = atof(e);
        if (x > 0) colo_fast_forward_tenths = std::min(std::max((int)(x * 10 + 0.5), 15), 100);
    }
    g_ffOwnTenths = colo_fast_forward_tenths;
    if (g_ffToggle || colo_fast_forward_tenths != 40)
        colo_log("[pad] fast-forward %d.%dx, %s\n", colo_fast_forward_tenths / 10, colo_fast_forward_tenths % 10,
                 g_ffToggle ? "on and off with a press" : "while held");
    if (const char* e = getenv("COLO_PAD_PORTS")) {   // name=port,...
        char buf[512]; snprintf(buf, sizeof buf, "%s", e);
        for (char* t = strtok(buf, ","); t && g_nrules < 8; t = strtok(NULL, ",")) {
            char* eq = strrchr(t, '=');
            if (!eq) continue;
            *eq = 0;
            PortRule& r = g_rules[g_nrules++];
            size_t i = 0;
            for (; t[i] && i < sizeof r.text - 1; i++) r.text[i] = (char)tolower((unsigned char)t[i]);
            r.text[i] = 0;
            r.port = std::min(std::max(atoi(eq + 1), 1), 4) - 1;
        }
    }
    // controller database: gamecontrollerdb.txt here, or COLO_CONTROLLER_DB
    const char* db = getenv("COLO_CONTROLLER_DB");
    int n = SDL_GameControllerAddMappingsFromFile(db ? db : "gamecontrollerdb.txt");
    if (n > 0) colo_log("[pad] %d controller mappings from %s\n", n, db ? db : "gamecontrollerdb.txt");
    parse_bindings(kDefaultBindings, "defaults");
    const char* path = getenv("COLO_BINDINGS");
    if (FILE* f = fopen(path ? path : "bindings.txt", "rb")) {
        static char text[16384];
        size_t m = fread(text, 1, sizeof text - 1, f);
        text[m] = 0;
        fclose(f);
        parse_bindings(text, path ? path : "bindings.txt");
        colo_log("[pad] bindings from %s\n", path ? path : "bindings.txt");
    }
    publish_controls();
    if (g_rumble != 0xFFFF) colo_log("[pad] rumble %s\n", g_rumble ? "weaker" : "off");
    if (g_single) colo_log("[pad] every controller is controller 1 (COLO_PADS=single)\n");
    if (g_coopKeyboard) colo_log("[pad] the keyboard is player 1, the controllers from player 2 (COLO_COOP_PADS=keyboard)\n");
    gc_adapter_start();
    sms_gx_set_event_callback(on_event);
    atexit(stop_rumble_at_exit);
}

Status g_last[4];

// --- Game Boy Advance -------------------------------------------------------------
int g_gbaFocus = -1;     // the socket whose GBA controller 1 and the keyboard play, -1 the game
volatile u16 g_gbaKeys;  // controller 1 as a GBA's buttons, each read (colo_pad_gba_keys)
u32 g_gbaHeld;           // reads GBA has been held
bool g_gbaScripted;      // COLO_INPUT's 4000 bit (test.c): GBA held, for tests
bool g_gbaHeldDone;      // this hold has already switched the power
bool g_gbaPowerWas;
char g_gbaCaption[4][96];
int g_gbaShown[4] = {-1, -1, -1, -1};

// the name a binding shows for a control: its controller button when a controller is connected,
// else its key
const char* binding_name(int c)
{
    static char buf[32];
    if (g_nctl > 0 && g_np[c] > 0) {
        const int b = first(g_pbind[c][0]);
        switch (b) {
        case SDL_CONTROLLER_BUTTON_BACK: return "Back";
        case SDL_CONTROLLER_BUTTON_START: return "Start";
        case SDL_CONTROLLER_BUTTON_GUIDE: return "Guide";
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return "L3";
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return "R3";
        case SDL_CONTROLLER_BUTTON_MISC1: return "Share";
        case SDL_CONTROLLER_BUTTON_TOUCHPAD: return "Touchpad";
        }
        for (const Name& n : kPadButtons) if (n.code == b) { snprintf(buf, sizeof buf, "%s", n.name + 4); return buf; }
    }
    if (g_nk[c] > 0) {
        const int k = first(g_kbind[c][0]);
        for (const Name& n : kKeys) if (n.code == k) return n.name;
        snprintf(buf, sizeof buf, "#%d", k); return buf;
    }
    return "?";
}

// Controller 1 as a GBA's buttons: A, B, SELECT (Z, X or Y), START, the D-pad or stick, R and L.
u16 gba_keys(const Status& s)
{
    u16 k = 0;
    if (s.b & BTN_A) k |= 0x001;
    if (s.b & BTN_B) k |= 0x002;
    if (s.b & (TRIG_Z | BTN_X | BTN_Y)) k |= 0x004;
    if (s.b & BTN_START) k |= 0x008;
    if ((s.b & BTN_RIGHT) || s.sx > 50) k |= 0x010;
    if ((s.b & BTN_LEFT) || s.sx < -50) k |= 0x020;
    if ((s.b & BTN_UP) || s.sy > 50) k |= 0x040;
    if ((s.b & BTN_DOWN) || s.sy < -50) k |= 0x080;
    if ((s.b & TRIG_R) || s.r >= g_click) k |= 0x100;
    if ((s.b & TRIG_L) || s.l >= g_click) k |= 0x200;
    return k;
}

// Each read: GBA switches between the game and the GBAs that are on; held a second, it turns the
// one it is on (or the first) on or off. Then each GBA's line over its screen.
void gba_controls(bool blocked)
{
    if (!colo_gba_any()) return;
    PadState ps = {};
    for (int i = 0; i < g_nctl; i++) {
        if (g_ctl[i].port != 0 || !g_focused || g_scriptOnly) continue;
        for (int k = 0; k < SDL_CONTROLLER_BUTTON_MAX; k++) ps.btn[k] = ps.btn[k] || SDL_GameControllerGetButton(g_ctl[i].gc, (SDL_GameControllerButton)k);
        for (int k = 0; k < SDL_CONTROLLER_AXIS_MAX; k++) {
            int v = SDL_GameControllerGetAxis(g_ctl[i].gc, (SDL_GameControllerAxis)k);
            if (abs(v) > abs(ps.axis[k])) ps.axis[k] = v;
        }
    }
    const bool held_now = !blocked && (held(C_GBA, ps, true) || g_gbaScripted);
    const bool power_now = !blocked && held(C_GBA_POWER, ps, true);
    // the socket the GBA control is about: the one in use, else the first with a GBA
    int target = g_gbaFocus;
    if (target < 0) for (int i = 0; i < 4 && target < 0; i++) if (colo_gba_socket(i)) target = i;
    if (held_now) {
        if (++g_gbaHeld == 60 && target >= 0) {   // about a second: power
            colo_gba_set_power(target, !colo_gba_wants_power(target));
            g_gbaHeldDone = true;
        }
    } else {
        if (g_gbaHeld && !g_gbaHeldDone) {
            // a tap: the next GBA that is on, then back to the game
            int next = -1;
            for (int i = g_gbaFocus + 1; i < 4; i++) if (colo_gba_powered(i) && colo_gba_playable(i)) { next = i; break; }
            g_gbaFocus = next;
            if (next >= 0) colo_gba_set_keys(next, 0);
        }
        g_gbaHeld = 0; g_gbaHeldDone = false;
    }
    if (power_now && !g_gbaPowerWas && target >= 0) colo_gba_set_power(target, !colo_gba_wants_power(target));
    g_gbaPowerWas = power_now;
    if (g_gbaFocus >= 0 && !colo_gba_wants_power(g_gbaFocus)) { colo_gba_set_keys(g_gbaFocus, 0); g_gbaFocus = -1; }
    // what each GBA's line says
    const char* key = binding_name(C_GBA);
    for (int i = 0; i < 4; i++) {
        if (!colo_gba_socket(i)) continue;
        char cap[96];
        int state;
        if (!colo_gba_playable(i)) {
            // a virtual GBA (the save alone): a line while the game uses it, nothing to switch to
            state = colo_gba_powered(i) || colo_gba_looked_for(i) ? 1 : 0;
            if (state) snprintf(cap, sizeof cap, "GBA %d: %s", i + 1, colo_gba_desc(i));
            else cap[0] = 0;
        } else if (colo_gba_powered(i)) {
            state = g_gbaFocus == i ? 2 : 1;
            if (g_gbaFocus == i) snprintf(cap, sizeof cap, "GBA %d   %s: back to the game   hold %s: turn off", i + 1, key, key);
            else snprintf(cap, sizeof cap, "GBA %d   %s: use it", i + 1, key);
        } else if (colo_gba_wants_power(i)) {
            state = 1; snprintf(cap, sizeof cap, "GBA %d: turning on...", i + 1);
        } else if (colo_gba_looked_for(i)) {
            state = 1; snprintf(cap, sizeof cap, "GBA %d is off   hold %s: turn on", i + 1, key);
        } else {
            state = 0; cap[0] = 0;
        }
        if (state != g_gbaShown[i] || strcmp(cap, g_gbaCaption[i])) {
            g_gbaShown[i] = state;
            snprintf(g_gbaCaption[i], sizeof g_gbaCaption[i], "%s", cap);
            GXPC_GBAState(i, state, cap);
        }
    }
}

} // namespace

/* controller 1 as a GBA's buttons: a virtual GBA's player is the one at the GameCube (gba_virtual.c) */
extern "C" u16 colo_pad_gba_keys(void) { return g_gbaKeys; }

/* Keycap label for the pause-menu Host Online Game shortcut, matching the active input device or prompt style:
 * Keyboard -> bound Z key (default "Z", or "BKSP"); GameCube -> "Z" (*is_gc = 1); Xbox / Steam Deck -> "VIEW";
 * PlayStation -> "SHARE" (PS3/PS4) or "CREATE" (PS5); Nintendo Switch -> "−". */
extern "C" void colo_pad_coop_shortcut_prompt(char* out, size_t n, int* is_gc)
{
    if (!out || !n) return;
    if (is_gc) *is_gc = 0;
    const int style = GXPC_PromptStyle();
    if (style == 0) {
        if (is_gc) *is_gc = 1;
        snprintf(out, n, "Z");
        return;
    }
    if (style == 1 || style == 3) {
        snprintf(out, n, "VIEW");
        return;
    }
    if (style == 2) {
        int ps_type = 0;
        for (int i = 0; i < g_nctl; i++) {
            if (g_ctl[i].port != 0 && !g_single) continue;
            const int t = (int)SDL_GameControllerGetType(g_ctl[i].gc);
            if (t == 3 || t == 4 || t == 7) { ps_type = t; break; }
        }
        snprintf(out, n, (ps_type == 3 || ps_type == 4) ? "SHARE" : "CREATE");
        return;
    }
    if (style == 4) {
        snprintf(out, n, "\xE2\x88\x92");   /* UTF-8 minus sign (−) */
        return;
    }
    /* Keyboard: player's actual Z binding (default "Z"), uppercased, or BKSP if unbound */
    std::string k = g_nk[C_Z] > 0 ? bind_label(g_kbind[C_Z][0], false) : "BKSP";
    for (char& ch : k) ch = (char)toupper((unsigned char)ch);
    snprintf(out, n, "%s", k.c_str());
}

#ifdef __APPLE__
extern "C" int colo_macos_switch_pro_buses(void);   // pad_macos.c
#endif
/* PS4 and PS5 controllers rumble through SDL's HIDAPI driver only when asked to, before SDL
 * starts (main). */
extern "C" void colo_pad_early_init(void)
{
#ifdef __APPLE__
    /* A Nintendo Switch Pro Controller on Bluetooth is left to Apple's GameController framework
     * (SDL's MFi driver), as macOS drives it itself over Bluetooth; SDL's HIDAPI driver keeps a
     * wired one, as it did. SDL 2.32's HIDAPI driver gets no input from one on Bluetooth on macOS:
     * SDL found macOS and itself both talking to the controller as it starts, which mixes up the
     * replies or locks the controller up, and waits 250 ms for macOS first, but the SDL 2 copy of
     * that wait tests SDL_PLATFORM_MACOS, which only SDL 3 defines, so it never waits; and HIDAPI's
     * reads over Bluetooth on macOS starve while rumble is sent (SDL issue 16727), where Apple's
     * driver keeps reading. SDL's MFi driver leaves a Switch Pro Controller to HIDAPI whenever HIDAPI
     * has one, and SDL has one setting for both buses (SDL_JOYSTICK_HIDAPI_SWITCH), so this looks
     * before SDL starts: one on Bluetooth and none wired turns HIDAPI's Switch Pro driver off for
     * this run. Otherwise (none, or one wired too, which SDL then reads by its cable) HIDAPI reads
     * them as before. An environment value wins. */
    const int buses = colo_macos_switch_pro_buses();
    if (buses) {
        const bool apple = (buses & 2) && !(buses & 1) && !getenv("SDL_JOYSTICK_HIDAPI_SWITCH");
        if (apple) setenv("SDL_JOYSTICK_HIDAPI_SWITCH", "0", 0);
        colo_log("[pad] Switch Pro Controller on%s%s%s: %s\n", buses & 1 ? " USB" : "", buses & 2 ? " Bluetooth" : "",
                 buses & 4 ? " another bus" : "",
                 apple ? "Apple's GameController driver reads it" : getenv("SDL_JOYSTICK_HIDAPI_SWITCH") ? "SDL_JOYSTICK_HIDAPI_SWITCH is set"
                                                                    : "SDL's HIDAPI driver reads it");
    }
#endif
#ifdef _WIN32
    if (!getenv("SDL_JOYSTICK_HIDAPI_PS4_RUMBLE")) _putenv("SDL_JOYSTICK_HIDAPI_PS4_RUMBLE=1");
    if (!getenv("SDL_JOYSTICK_HIDAPI_PS5_RUMBLE")) _putenv("SDL_JOYSTICK_HIDAPI_PS5_RUMBLE=1");
#else
    setenv("SDL_JOYSTICK_HIDAPI_PS4_RUMBLE", "1", 0);
    setenv("SDL_JOYSTICK_HIDAPI_PS5_RUMBLE", "1", 0);
#endif
}

/* PADStatus: u16 button, s8 stickX, stickY, substickX, substickY, u8 triggerL, triggerR,
 * analogA, analogB, s8 err (12 bytes, big-endian) */
extern "C" int colo_coop_shared_pad;   // player 2 drives the story for now (host/coop.c, host/xd/coop.c)
int colo_coop_shared_pad;
extern "C" u32 PADRead(gptr st)
{
    colo_poll();
    init();
    sms_gx_pump_events_held_ok();   /* where the sound can go on while Windows holds the window (audio.c) */
    if (colo_touch_on()) colo_touch_visit();
    if (g_rescan) { g_rescan = false; rescan(); colo_touch_controllers(g_nctl); }
    int nk = 0;
    g_keys = SDL_GetKeyboardState(&nk);
    g_nkeys = g_keys ? nk : 0;
    const bool blocked = GXPC_GameInputBlocked();   // the renderer's menus have the input
    const bool pause_shortcut_zone = colo_settings_pause_menu_open() && !colo_quitmenu_is_open() && g_gbaFocus < 0;
    gba_controls(blocked || pause_shortcut_zone);
    bool select_held = false;
    if (!blocked && !g_scriptOnly && g_focused) {
        if (g_keys && SDL_SCANCODE_BACKSPACE < g_nkeys && g_keys[SDL_SCANCODE_BACKSPACE]) select_held = true;
        for (int i = 0; i < g_nctl && !select_held; i++) {
            if (g_ctl[i].port != 0 && !g_single) continue;
            if (SDL_GameControllerGetButton(g_ctl[i].gc, SDL_CONTROLLER_BUTTON_BACK)) select_held = true;
        }
    }
    u32 mask = 0;
    for (int port = 0; port < 4; port++) {
        Status s = {};
        /* an online battle has two controllers and one player here: whichever the game asks is the player */
        const bool online = port < 2 && colo_online_enabled();
        if (port == 1 && online) s = g_last[0];
        else fill(port, s);
        if (blocked) { bool c = s.connected; s = Status(); s.connected = c; }
        if (online) s.connected = true;
        if (colo_gba_active(port)) s = Status();   // a GBA is using this socket: no controller
        /* COLO_INPUT_PORTS=N: the script's buttons on the first N controllers, all connected (testing a game mode
         * that reads another controller, such as XD's quick battles); the script runs once per read, on the first */
        static int test_ports = -1;
        if (test_ports < 0) test_ports = getenv("COLO_INPUT_PORTS") ? atoi(getenv("COLO_INPUT_PORTS")) : 1;
        static u16 test_b; static s8 test_x, test_y;
        if (port > 0 && port < test_ports) { s.connected = true; s.b |= test_b; if (test_x || test_y) { s.sx = test_x; s.sy = test_y; } }
        if (port == 1) { u16 b2; s8 x2, y2; if (colo_test_pad2(&b2, &x2, &y2)) { s.connected = true; s.b |= b2; if (x2 || y2) { s.sx = x2; s.sy = y2; } } }
        if (port == 0) {
            s8 tx, ty; u16 tb;
            test_b = 0; test_x = test_y = 0;
            if (colo_test_pad(&tb, &tx, &ty)) {
                s.b |= tb; if (tx || ty) { s.sx = tx; s.sy = ty; } test_b = tb; test_x = tx; test_y = ty;
                if (colo_test_cx || colo_test_cy) { s.cx = colo_test_cx; s.cy = colo_test_cy; }
            }
            if (online) s.b |= colo_online_pad();
            if (s.b & 0x2000) select_held = true;   // a touch button (host/touch.c)
            s.b &= (u16)~0x2000;
            g_gbaScripted = (s.b & 0x4000) != 0;   // GBA's control in a script: read next time (gba_controls)
            s.b &= (u16)~0x4000;
            g_gbaKeys = gba_keys(s);
            if (g_gbaFocus >= 0) {
                // the player is using a GBA: its buttons, and nothing for the game
                colo_gba_set_keys(g_gbaFocus, g_gbaKeys);
                const bool c = s.connected; s = Status(); s.connected = c;
            }
            /* the Settings screen (settingsmenu.c) has the controller: the game sees it idle */
            if (colo_settings_pad_ex(s.b, s.sx, s.sy, select_held ? 1 : 0)) { const bool c = s.connected; s = Status(); s.connected = c; }
            /* the in-game Quit pop-up (quitmenu.c) has the controller: the game sees it idle */
            if (colo_quitmenu_pad(s.b, s.sx, s.sy)) { const bool c = s.connected; s = Status(); s.connected = c; }
            /* a trade's arrival card (arrival.c) has it: the game sees it idle */
            if (colo_arrival_pad(s.b, s.sx, s.sy)) { const bool c = s.connected; s = Status(); s.connected = c; }
            /* Exp All's level-up stat card (exppanel.c) has it: the game sees it idle */
            if (colo_exp_panel_pad(s.b)) { const bool c = s.connected; s = Status(); s.connected = c; }
            /* the title's list of saves (saveslots.c) has it: the game sees it idle */
            if (colo_saves_pad(s.b, s.sx, s.sy)) { const bool c = s.connected; s = Status(); s.connected = c; }
            /* the Game Corner (gamecorner.c): A at a slot or capsule machine, and its screens */
            if (colo_gamecorner_pad(s.b, s.sx, s.sy, s.cx, s.cy)) { const bool c = s.connected; s = Status(); s.connected = c; }

            /* L + R held (or FAST_FORWARD): fast-forward. The game runs faster (os.c, 4x unless
             * COLO_FAST_FORWARD_SPEED) and sees neither L nor R; it presses nothing itself, so the
             * player's own buttons move text on and pick choices as usual (thp.c skips movies).
             * In toggle mode a press turns it on or off, and L and R are the game's again once let go. */
            const bool held = (s.b & (TRIG_L | TRIG_R)) == (TRIG_L | TRIG_R) || (s.b & 0x8000);
            bool ff = held;
            const int host_ff = colo_netcoop_fast_forward();
            if (host_ff >= 0 && held && !g_ffWasHeld) {
                colo_netcoop_say("Fast-forward follows the host's in co-op");
                colo_log("[pad] fast-forward follows the host's\n");
            }
            if (g_ffToggle && host_ff < 0) {
                if (held && !g_ffWasHeld) {
                    g_ffOn = !g_ffOn;
                    colo_log("[pad] fast-forward %s\n", g_ffOn ? "on" : "off");
                    char text[32] = "";
                    const int t = colo_fast_forward_tenths;
                    if (g_ffOn) {
                        if (t % 10) snprintf(text, sizeof text, "Fast-forward %d.%dx", t / 10, t % 10);
                        else snprintf(text, sizeof text, "Fast-forward %dx", t / 10);
                    }
                    GXPC_ExtOverlaySet(1, text);
                }
                ff = g_ffOn;
            }
            g_ffWasHeld = held;
            /* online co-op's joining game: fast-forward is the host's, on and off and at its speed, and this player's own
             * buttons don't change it (host/netcoop.c colo_netcoop_fast_forward says why) */
            static int hostFF = -1;
            if (host_ff != hostFF) {
                char text[48] = "";
                if (host_ff > 0) {
                    if (host_ff % 10) snprintf(text, sizeof text, "Fast-forward %d.%dx (host)", host_ff / 10, host_ff % 10);
                    else snprintf(text, sizeof text, "Fast-forward %dx (host)", host_ff / 10);
                } else if (host_ff < 0 && g_ffOn) {
                    const int t = g_ffOwnTenths;
                    if (t % 10) snprintf(text, sizeof text, "Fast-forward %d.%dx", t / 10, t % 10);
                    else snprintf(text, sizeof text, "Fast-forward %dx", t / 10);
                }
                if (hostFF >= 0 || host_ff > 0) GXPC_ExtOverlaySet(1, text);
                if (host_ff >= 0 || hostFF >= 0) colo_log("[pad] fast-forward %s\n", host_ff > 0 ? "on, the host's" : host_ff == 0 ? "off, the host's" : "this player's own again");
                colo_fast_forward_tenths = host_ff > 0 ? host_ff : g_ffOwnTenths;
                hostFF = host_ff;
            }
            if (host_ff >= 0) ff = host_ff > 0;
            /* a spectator's game that came in late plays the turns it has waiting fast-forward, saying so (a replay's
             * own bar says where a seek is going) */
            static bool catching;
            const bool behind = online && colo_online_catching_up();
            if (behind != catching) { catching = behind; GXPC_ExtOverlaySet(1, behind && !colo_replay_on() ? "Catching up" : ""); }
            ff = ff || behind;
            colo_fast_forward = ff;
            colo_fast_forward_held = held;
            if (held) {
                s.b &= (u16)~(TRIG_L | TRIG_R);
                s.l = s.r = 0;
            }
            s.b &= 0x7FFF;
            /* a replay (replay.c) has Start, the Control Pad and the stick for its own; paused, the game is held here,
             * its last frame shown again, until the player or the launcher lets it go on */
            if (online && colo_replay_pad(&s.b, &s.sx, &s.sy)) {
                colo_log("[pad] replay paused\n");
                for (;;) {
                    colo_poll();
                    GXPC_PresentAgain();   /* (pumps the window's events) */
                    int nk = 0;
                    g_keys = SDL_GetKeyboardState(&nk);
                    g_nkeys = g_keys ? nk : 0;
                    Status h = {};
                    fill(0, h);
                    s8 hx = 0, hy = 0; u16 hb = 0;
                    if (colo_test_pad(&hb, &hx, &hy)) { h.b |= hb; if (hx || hy) { h.sx = hx; h.sy = hy; } }
                    if (!colo_replay_hold(h.b, h.sx, h.sy)) break;
                    SDL_Delay(16);
                }
                colo_log("[pad] replay goes on\n");
                s.b = 0; s.sx = s.sy = 0;
            }
            /* (after the replay's: its buttons work on a spectator's choosing screen too) */
            if (online && colo_online_blocks_pad()) { s.b = 0; s.sx = s.sy = s.cx = s.cy = 0; s.l = s.r = 0; }
            colo_pad_now = s.b;
            colo_pad_steering = abs(s.sx) > kGameDeadzone || abs(s.sy) > kGameDeadzone ||
                                (s.b & (BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT)) != 0;
            colo_pad_moving = colo_pad_steering || abs(s.cx) > kGameDeadzone || abs(s.cy) > kGameDeadzone;
        }
#if !COLO_XD
        /* the C-Stick as the Control Stick while that is still (gameplay.c; XD does this itself) */
        if (abs(s.sx) < kGameDeadzone && abs(s.sy) < kGameDeadzone && (abs(s.cx) >= kGameDeadzone || abs(s.cy) >= kGameDeadzone)
            && colo_cstick_as_stick()) { s.sx = s.cx; s.sy = s.cy; }
#endif
#if COLO_ANDROID   /* for a report, with the log's times (host/main.c) */
        if (const unsigned now = s.b & ~g_last[port].b) {
            static const char* const names[16] = {"Left", "Right", "Down", "Up", "Z", "R", "L", 0, "A", "B", "X", "Y", "Start", 0, 0, 0};
            for (int i = 0; i < 16; i++) if ((now >> i & 1) && names[i]) colo_log("press: %s\n", names[i]);
        }
#endif
        if (g_debug && memcmp(&s, &g_last[port], sizeof s))
            colo_log("[pad] %d: buttons %04x stick %d,%d c %d,%d L %d R %d%s\n", port + 1, s.b, s.sx, s.sy, s.cx, s.cy, s.l, s.r, s.connected ? "" : " (none)");
        g_last[port] = s;
        gptr p = st + port * 12;
        memset(G(p), 0, 12);
        if (!s.connected) { wr8(p + 10, (u8)-1); continue; }   /* PAD_ERR_NO_CONTROLLER */
        #define CL(v) ((v) > 127 ? 127 : (v) < -128 ? -128 : (v))
        wr16(p, s.b);
        wr8(p + 2, (u8)CL(s.sx)); wr8(p + 3, (u8)CL(s.sy)); wr8(p + 4, (u8)CL(s.cx)); wr8(p + 5, (u8)CL(s.cy));
        wr8(p + 6, (u8)s.l); wr8(p + 7, (u8)s.r);
        wr8(p + 8, (s.b & BTN_A) ? 255 : 0); wr8(p + 9, (s.b & BTN_B) ? 255 : 0);
        mask |= 0x80000000u >> port;
    }
    /* split-screen co-op: while a talk or an event player 2 began runs (host/coop.c, host/xd/coop.c:
     * colo_coop_shared_pad 1), their controller reads it on and picks the answers too: its face buttons and Control Pad
     * added to the first controller's. While they choose for their Pokémon in battle (host/coopbattle.c: 2) it is the
     * first controller, all of it, in place of player 1's. A button counts once it has been let go since that began
     * (the A that began it doesn't turn the first page as well), and the stick once it has been still; and when the
     * battle's choice comes back to player 1, so do theirs. */
    static u16 armed, armed1 = 0xFFFF;
    static bool stick_armed, stick1_armed = true;
    static int last_mode;
    const int mode = colo_coop_shared_pad;
    const bool both = (mask & 0xC0000000u) == 0xC0000000u;
    if (mode != last_mode) {
        if (last_mode == 2) { armed1 = 0; stick1_armed = false; }
        armed = 0; stick_armed = false;
        last_mode = mode;
    }
    const Status& one = g_last[0];
    if (g_debug && mode) { static u16 lastw; static int lastm; if (rd16(st) != lastw || mode != lastm) colo_log("[pad] co-op %d: first controller %04x, armed %04x/%04x\n", mode, rd16(st), armed, armed1); lastw = rd16(st); lastm = mode; }
    armed1 |= (u16)~one.b;
    if (abs(one.sx) <= kGameDeadzone && abs(one.sy) <= kGameDeadzone) stick1_armed = true;
    if (mode && both) {
        const Status& two = g_last[1];
        const u16 share = mode == 2 ? (u16)(0x7FFF & ~BTN_START) : (u16)(BTN_A | BTN_B | BTN_X | BTN_Y | BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT);
        armed |= (u16)(share & ~two.b);
        const u16 add = (u16)(two.b & share & armed);
        const bool still2 = abs(two.sx) <= kGameDeadzone && abs(two.sy) <= kGameDeadzone;
        if (still2) stick_armed = true;
        if (mode == 2) {
            wr16(st, add);
            wr8(st + 2, stick_armed ? (u8)CL(two.sx) : 0); wr8(st + 3, stick_armed ? (u8)CL(two.sy) : 0);
            wr8(st + 4, (u8)CL(two.cx)); wr8(st + 5, (u8)CL(two.cy));
            wr8(st + 6, (u8)two.l); wr8(st + 7, (u8)two.r);
            wr8(st + 8, (add & BTN_A) ? 255 : 0); wr8(st + 9, (add & BTN_B) ? 255 : 0);
        } else {
            wr16(st, (u16)(rd16(st) | add));
            if (add & BTN_A) wr8(st + 8, 255);
            if (add & BTN_B) wr8(st + 9, 255);
            const int sx = (s8)rd8(st + 2), sy = (s8)rd8(st + 3);
            if (stick_armed && !still2 && abs(sx) <= kGameDeadzone && abs(sy) <= kGameDeadzone) {
                wr8(st + 2, (u8)CL(two.sx)); wr8(st + 3, (u8)CL(two.sy));
            }
        }
    } else if ((mask & 0x80000000u) && (armed1 != 0xFFFF || !stick1_armed)) {
        wr16(st, (u16)(rd16(st) & (armed1 | BTN_START)));
        if (!(armed1 & BTN_A)) wr8(st + 8, 0);
        if (!(armed1 & BTN_B)) wr8(st + 9, 0);
        if (!stick1_armed) { wr8(st + 2, 0); wr8(st + 3, 0); }
    }
    return mask;
}

#if COLO_XD
extern "C" int colo_xd_gba_looking;   /* host/xd/gbalink.c: XD's link screen is open */
#define GBA_LOOKING colo_xd_gba_looking
#else
#define GBA_LOOKING 1
#endif
static u32 pad_si_type(s32 chan)
{
    return chan >= 0 && chan < 4 && (chan == 0 || g_last[chan].connected) ? 0x09000000u : 0x8u;
}
/* a controller in the port (the game asks before it reads one). XD probes every socket each frame
 * (gbaCommandKeyRead), so there it is looking for a GBA only while a link screen is open */
extern "C" u32 SIProbe(s32 chan)
{
    if (chan >= 0 && chan < 4 && (GBA_LOOKING ? colo_gba_socket(chan) : colo_gba_active(chan)))
        return colo_gba_type(chan, GBA_LOOKING);   /* a GBA on the cable (gba.c) */
    return pad_si_type(chan);
}
/* The game's controller check (inputPadCallback, patches/series/52-gba-controller-probe.patch): the
 * same answer, but a GBA doesn't take it for the game looking for one */
extern "C" u32 colo_pad_probe(s32 chan)
{
    if (chan >= 0 && chan < 4 && colo_gba_active(chan)) return colo_gba_type(chan, 0);
    return pad_si_type(chan);
}
extern "C" u32 SIGetType(s32 chan) { return SIProbe(chan); }
extern "C" u32 SIGetTypeAsync(s32 chan, gptr cb)
{
    /* the GBA library, before each command to a GBA */
    u32 t = chan >= 0 && chan < 4 && colo_gba_socket(chan) ? colo_gba_type(chan, 1) : pad_si_type(chan);
#if COLO_XD
    if (chan >= 0 && chan < 4) colo_gba_attempt(chan, t);   /* (gba.c: a command, if the GBA is there) */
#endif
    if (cb) colo_call(cb, (u32)chan, t, 0, 0);
    return t;
}

/* Rumble: the GameCube's motor is on or off; the game rumbles weakly by running it on some
 * frames only. PADControlAllMotors is fn_800AB4FC in the decomp. */
extern "C" void PADControlMotor(s32 chan, u32 cmd)
{
    if (chan < 0 || chan > 3) return;
    init();
    const bool on = cmd == 1;   /* PAD_MOTOR_RUMBLE; STOP and STOP_HARD stop it */
    if (on == g_motor[chan]) return;
    g_motor[chan] = on;
    if (g_debug) colo_log("[pad] %d: motor %s\n", chan + 1, on ? "on" : "off");
    if (!g_focused || !g_rumble) return;
    for (int i = 0; i < g_nctl; i++) if (g_ctl[i].port == chan) set_rumble(g_ctl[i], on);
    gc_adapter_rumble(chan, on);
}
extern "C" void fn_800AB4FC(gptr cmds)
{
    for (int ch = 0; ch < 4; ch++) PADControlMotor(ch, rd32(cmds + ch * 4));
}

extern "C" int PADInit(void) { return 1; }
extern "C" int PADReset(u32 m) { (void)m; return 1; }
extern "C" int PADRecalibrate(u32 m) { (void)m; return 1; }
extern "C" void PADSetSpec(u32 s) { (void)s; }
extern "C" void PADSetAnalogMode(u32 m) { (void)m; }
extern "C" int PADSync(void) { return 1; }
extern "C" void PADSetSamplingRate(u32 r) { (void)r; }
extern "C" void PADClamp(gptr st) { (void)st; }         /* the game clamps the sticks itself */
extern "C" void PADClampCircle(gptr st) { (void)st; }
