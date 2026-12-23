/* Replays of online battles, in both games: a spectator's game (host/online.c, host/xd/online.c, config SIDE 2) that
 * plays a battle the launcher saved, with every line of it there from the start. The launcher (src/replays.js) sends
 * `replay TURNS` before the config, and the battle then plays at its own pace rather than racing to catch up, with a
 * bar at the top of the window: the turn, how far through the battle it is, the speed, and the buttons.
 *
 *   launcher -> game  replay TURNS [spoilers=0]  start with the overlay already hidden when requested
 *                     seek TURN        play fast until TURN's choices are made, then at the replay's speed (0: none)
 *                     speed TENTHS     how fast the replay plays: 10 is the game's own speed
 *                     pause 0|1        hold the game where it is, or let it go on
 *                     quit             close now: the launcher starts the game again (a seek to a turn already
 *                                      played, another game of the set)
 *                     step 0|1         a turn at a time: the replay waits before each turn (and on the screen with both
 *                                      teams, and the choosing screen) until `next` or Right, while the game goes on
 *                                      drawing it as it is, for someone talking over the battle to go at their own pace
 *                     next             go on from where it waits (pressed early: the next wait doesn't)
 *                     spoilers 0|1     0: no turn numbers, totals or bar, as that tells
 *                                      how it ends; 1 (as before the line): the turn of how many, and the bar
 *   game -> launcher  turn TURN        TURN's choices are made: it plays now (the first is 1)
 *                     goto TURN        the player asked for that turn (the launcher seeks there, starting the game
 *                                      again for one already played: a battle can't go back)
 *                     speed TENTHS     the player changed the speed here
 *                     paused 0|1       and paused or went on
 *                     waiting WHAT     a turn at a time: it waits for `next` at WHAT, `teams` (the screen with both
 *                                      trainers' Pokemon), `picks` (the choosing screen, before the picks show) or the
 *                                      number of the turn about to play
 *
 * The player's buttons, while the replay plays: Start pauses, left and right on the Control Pad or the stick go a turn
 * back or on (a turn at a time, right is `next`), up and down change the speed. A and B still move the game's own text
 * on.
 *
 * A turn is a host's choice: both trainers choose once a turn, and the host's game takes the host's first. A pause holds
 * the game in its controller read (pad.cpp), where the window, the sound and the launcher's lines are still seen to. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#endif

void GXPC_ExtOverlaySet(int panel, const char* text);
enum { PANEL_REPLAY = 4 };   /* sms_gx's GXPC_EXT_OVERLAY_REPLAY: across the top, with the bar */

#define TICKS_PER_SECOND (162000000u / 4u)   /* colo_time_ticks: os.c's TIMER_CLOCK */
enum {
    SEEK_TENTHS = 200,       /* how fast a seek plays: as fast as the machine can, up to 20 times */
    MOST_TENTHS = 160,       /* a replay's speed, with fast-forward held on top of it */
    HINT_SECONDS = 4,        /* the buttons show this long after the replay starts or a button is pressed */
    SHOW_SECONDS = 3,        /* and the bar this long after each turn begins (always while paused or going to a turn),
                                as a film's controls do: it is off the battle's HP boxes the rest of the time */
    STICK_PUSH = 40,         /* how far the stick goes before it counts as a press */
};
static const int SPEEDS[] = {5, 10, 20, 40, 80};
enum { NSPEEDS = sizeof SPEEDS / sizeof SPEEDS[0] };

/* the Control Pad's buttons (PADStatus) */
enum { PAD_LEFT = 0x0001, PAD_RIGHT = 0x0002, PAD_DOWN = 0x0004, PAD_UP = 0x0008, PAD_START = 0x1000 };

static struct {
    int on;
    int turns;                /* the battle's, as the launcher counted them */
    int turn;                 /* the one playing: 0 before the first */
    int seek;                 /* play fast until this turn's choices are made */
    int speed;                /* tenths */
    int paused;
    int over;                 /* the battle has ended */
    void (*say)(const char*); /* online.c's line to the launcher */
    void (*pump)(void);       /* and what reads the launcher's */
    u16 held;                 /* the buttons as they were at the last read */
    int stick;                /* the stick's direction then: PAD_LEFT... or 0 */
    u64 hint_until;           /* the buttons show until then (colo_time_ticks) */
    u64 show_until;           /* and the bar */
    char shown[256];
    int step;                 /* a turn at a time (`step 1`) */
    int spoilers;             /* the turn count and the bar shown (`spoilers 0` hides them) */
    int waiting;              /* a turn at a time: where it waits for `next` (WAIT_TEAMS..., a turn's number), or 0 */
    int passed;               /* the last place it went on from, so that a place asked about each frame waits once */
    int go;                   /* `next` (or Right) while it waits: go on */
    int ahead;                /* and pressed before it waits: the next wait doesn't */
    u64 wait_hint_until;      /* the wait shows in the bar until then */
} r = {.speed = 10, .spoilers = 1};

/* where a turn at a time waits before the turns (a turn's own number is the place before it) */
enum { WAIT_TEAMS = -1, WAIT_PICKS = -2 };

int colo_replay_on(void) { return r.on; }

static void say(const char* fmt, int value)
{
    char line[48];
    snprintf(line, sizeof line, fmt, value);
    colo_log("replay: %s\n", line);
    if (r.say) r.say(line);
}

static void show(void)
{
    if (!r.on) return;
    char text[256]; int at = 0;
    const int seeking = r.seek > r.turn;
    const int speed = r.speed;
    char rate[16];
    if (speed % 10) snprintf(rate, sizeof rate, "%d.%dx", speed / 10, speed % 10);
    else snprintf(rate, sizeof rate, "%dx", speed / 10);
    /* In commentary mode even the turn being played stays out of the overlay. */
    const char* paused = r.paused ? "   PAUSED" : "";
    if (seeking && !r.spoilers) at += snprintf(text + at, sizeof text - (size_t)at, "REPLAY   Seeking...");
    else if (seeking) at += snprintf(text + at, sizeof text - (size_t)at, "REPLAY   Going to turn %d...", r.seek);
    else if (r.over) at += snprintf(text + at, sizeof text - (size_t)at, "REPLAY   The end");
    else if (r.waiting) {
        char where[24];
        if (r.waiting == WAIT_TEAMS) snprintf(where, sizeof where, "The teams");
        else if (r.waiting == WAIT_PICKS) snprintf(where, sizeof where, "Choosing");
        else if (r.spoilers) snprintf(where, sizeof where, "Turn %d next", r.waiting);
        else snprintf(where, sizeof where, "Next turn");
        at += snprintf(text + at, sizeof text - (size_t)at, "REPLAY   %s   %s%s", where, rate, paused);
    }
    else if (r.turn && r.spoilers) at += snprintf(text + at, sizeof text - (size_t)at, "REPLAY   Turn %d of %d   %s%s", r.turn, r.turns, rate, paused);
    else if (r.spoilers) at += snprintf(text + at, sizeof text - (size_t)at, "REPLAY   %d turns   %s%s", r.turns, rate, paused);
    else at += snprintf(text + at, sizeof text - (size_t)at, "REPLAY   %s%s", rate, paused);
    /* the bar: sms_gx draws a line "\x01bar AT OF" as a track with a mark for each turn, filled to AT */
    if (r.spoilers)
        at += snprintf(text + at, sizeof text - (size_t)at, "\n\x01" "bar %d %d", seeking ? r.seek : r.over ? r.turns : r.turn, r.turns);
    const u64 now = colo_time_ticks();
    if (r.paused || now < r.hint_until || now < r.wait_hint_until)
        snprintf(text + at, sizeof text - (size_t)at, r.step ? "\n#b4b4b4 Right: next   Start: %s   Up/Down: speed"
                 : "\n#b4b4b4 Start: %s   Left/Right: turn   Up/Down: speed", r.paused ? "play" : "pause");
    /* before the battle (the screens around it have nothing at the top), paused, going to a turn, at the end, or for a
     * moment after a turn begins, it starts to wait or a button is pressed; while it waits a turn at a time, only that
     * moment (whoever talks over it has the screen to themselves) */
    if (!(r.paused || seeking || r.over || (!r.turn && !r.waiting) || now < r.show_until || now < r.hint_until || now < r.wait_hint_until))
        text[0] = 0;
    if (strcmp(text, r.shown)) {
        snprintf(r.shown, sizeof r.shown, "%s", text);
        GXPC_ExtOverlaySet(PANEL_REPLAY, text);
    }
}

static void hint(void) { r.hint_until = colo_time_ticks() + (u64)HINT_SECONDS * TICKS_PER_SECOND; }
static void flash(void) { r.show_until = colo_time_ticks() + (u64)SHOW_SECONDS * TICKS_PER_SECOND; }

/* `next` or Right, a turn at a time: on from where it waits, or (pressed early, with a turn still playing) on from the
 * next place it would */
static void go_on(void)
{
    if (!r.step || r.over) return;
    if (r.waiting) r.go = 1;
    else r.ahead = 1;
}

void colo_replay_hooks(void (*say_line)(const char*), void (*pump)(void))
{
    r.say = say_line;
    r.pump = pump;
}

/* a line from the launcher: 1 when it was a replay's */
int colo_replay_line(const char* line)
{
    int n;
    int spoilers = 1;  /* older launchers only send the turn count */
    if (sscanf(line, "replay %d spoilers=%d", &n, &spoilers) >= 1) {
        r.spoilers = spoilers != 0;
        r.on = 1; r.turns = n > 0 ? n : 0;
        if (r.spoilers) colo_log("replay: a saved battle of %d turns\n", r.turns);
        else colo_log("replay: hidden turn numbers\n");
        hint();
        show();
        return 1;
    }
    if (!r.on) return 0;
    if (!strcmp(line, "quit")) {
        colo_log("replay: closed to start again\n");
        fflush(NULL);
        _exit(0);
    }
    if (sscanf(line, "seek %d", &n) == 1) {
        r.seek = n;
        r.paused = 0;
        colo_log("replay: to turn %d\n", n);
        show();
        return 1;
    }
    if (sscanf(line, "speed %d", &n) == 1) {
        r.speed = n < 5 ? 5 : n > 80 ? 80 : n;
        flash();
        show();
        return 1;
    }
    if (sscanf(line, "pause %d", &n) == 1) {
        r.paused = n != 0 && !r.over;
        flash();
        show();
        return 1;
    }
    if (sscanf(line, "step %d", &n) == 1) {
        r.step = n != 0;
        if (!r.step) { r.ahead = 0; if (r.waiting) r.go = 1; }   /* (off while it waits: it goes on) */
        colo_log(r.step ? "replay: a turn at a time\n" : "replay: turns as they come\n");   /* (the first: the launcher's sign of `step`) */
        show();
        return 1;
    }
    if (!strcmp(line, "next")) {
        go_on();
        return 1;
    }
    if (sscanf(line, "spoilers %d", &n) == 1) {
        r.spoilers = n != 0;
        show();
        return 1;
    }
    return 0;
}

/* online.c: a turn's choices are being made (the host's, which a turn begins with) */
void colo_replay_turn(void)
{
    if (!r.on) return;
    r.turn++;
    if (r.turn > r.turns) r.turns = r.turn;
    r.waiting = 0;
    flash();
    say("turn %d", r.turn);
    show();
}

/* online.c: the battle has its result */
void colo_replay_over(void)
{
    if (!r.on || r.over) return;
    r.over = 1;
    r.paused = 0;
    r.seek = 0;
    show();
}

/* online.c's colo_online_catching_up: a seek plays fast until its turn's choices are made */
int colo_replay_seeking(void) { return r.on && !r.over && r.seek > r.turn; }

/* os.c: the retrace clock's speed, tenths, as fast-forward and the battle's animations have it: a replay's speed on
 * top of it, or a seek's */
int colo_replay_clock(int tenths)
{
    if (!r.on || colo_det) return tenths;
    if (colo_replay_seeking()) return tenths > SEEK_TENTHS ? tenths : SEEK_TENTHS;
    int t = tenths * r.speed / 10;
    return t < 1 ? 1 : t > MOST_TENTHS ? MOST_TENTHS : t;
}

static void change_speed(int step)
{
    int i = 0;
    while (i < NSPEEDS - 1 && SPEEDS[i] < r.speed) i++;
    i += step;
    if (i < 0 || i >= NSPEEDS) return;
    r.speed = SPEEDS[i];
    say("speed %d", r.speed);
}

/* one read of the player's buttons and stick: what a replay's controls do with them */
static void controls(u16 buttons, int sx, int sy)
{
    const int stick = sx <= -STICK_PUSH ? PAD_LEFT : sx >= STICK_PUSH ? PAD_RIGHT : sy >= STICK_PUSH ? PAD_UP : sy <= -STICK_PUSH ? PAD_DOWN : 0;
    const u16 pressed = (u16)(buttons & ~r.held) | (u16)(stick != r.stick ? stick : 0);
    r.held = buttons;
    r.stick = stick;
    if (!pressed || r.over) return;
    hint();
    if (pressed & PAD_START) {
        r.paused = !r.paused;
        say("paused %d", r.paused);
    }
    /* (a turn back from the first goes to the battle's start: the launcher starts it again) */
    if (pressed & PAD_LEFT) say("goto %d", r.turn > 1 ? r.turn - 1 : 0);
    if ((pressed & PAD_RIGHT) && r.step && !colo_replay_seeking()) go_on();
    else if ((pressed & PAD_RIGHT) && r.turn < r.turns) say("goto %d", (r.seek > r.turn ? r.seek : r.turn) + 1);
    if (pressed & PAD_UP) change_speed(1);
    if (pressed & PAD_DOWN) change_speed(-1);
}

/* pad.cpp, controller 1's read: the replay's buttons are its own (the game sees none of them), and 1 while the replay is
 * paused, for pad.cpp to hold the game */
int colo_replay_pad(u16* buttons, int* sx, int* sy)
{
    if (!r.on) return 0;
    controls(*buttons, *sx, *sy);
    *buttons &= (u16)~(PAD_START | PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN);
    *sx = *sy = 0;
    show();
    return r.paused && !r.over;
}

/* pad.cpp, while it holds a paused game: the launcher's lines and the player's buttons; 0 once the replay goes on */
int colo_replay_hold(u16 buttons, int sx, int sy)
{
    if (r.pump) r.pump();
    controls(buttons, sx, sy);
    show();
    return r.paused && !r.over && !colo_quit;
}

/* online.c, at each place a turn at a time waits (where: WAIT_TEAMS, WAIT_PICKS, or the number of the turn about to
 * play): 1 while it waits there, with the game going on as it is (online.c turns the threads over meanwhile); 0 to go
 * on. Each place waits once; going to a turn passes those before it, and the turn gone to plays. */
static int step_wait(int where)
{
    if (!r.on || !r.step || r.over || colo_replay_seeking() || colo_quit) { r.waiting = 0; return 0; }
    if (where == r.passed) return 0;
    if (r.waiting != where) {
        if (r.ahead) { r.ahead = 0; r.passed = where; return 0; }
        r.waiting = where;
        r.go = 0;
        r.wait_hint_until = colo_time_ticks() + (u64)HINT_SECONDS * TICKS_PER_SECOND;
        if (where == WAIT_TEAMS) say("waiting teams", 0);
        else if (where == WAIT_PICKS) say("waiting picks", 0);
        else say("waiting %d", where);
        show();
        return 1;
    }
    show();
    if (!r.go) return 1;
    r.go = 0;
    r.waiting = 0;
    r.passed = where;
    colo_log("replay: on from %d\n", where);
    show();
    return 0;
}

int colo_replay_wait_teams(void) { return step_wait(WAIT_TEAMS); }
int colo_replay_wait_picks(void) { return step_wait(WAIT_PICKS); }
/* before the next turn's choices are taken (colo_replay_turn says it once they are) */
int colo_replay_wait_turn(void) { return step_wait(r.turn + 1); }
