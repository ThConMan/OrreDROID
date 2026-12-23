/* Game Corner controls, shared with tools/test_gamecorner.c. */
enum {
    B_LEFT = 0x0001, B_RIGHT = 0x0002, B_DOWN = 0x0004, B_UP = 0x0008,
    B_DIRS = B_LEFT | B_RIGHT | B_DOWN | B_UP,
    B_Z = 0x0010, B_R = 0x0020, B_L = 0x0040,
    B_A = 0x0100, B_B = 0x0200, B_X = 0x0400, B_Y = 0x0800, B_START = 0x1000,
};

static u16 stick_dirs(int x, int y)
{
    return (x < -48 ? B_LEFT : x > 48 ? B_RIGHT : 0)
         | (y < -48 ? B_DOWN : y > 48 ? B_UP : 0);
}

static u16 corner_buttons(int counter, u16 buttons, int sx, int sy, int cx, int cy)
{
    /* Walking up to the clerk must not immediately repeat Up and wrap to
     * Cancel. Ignore only the directions held on entry, until released on
     * that control. The other stick and the D-pad can move immediately. */
    static u16 carried[3];
    const u16 dirs[] = { buttons & B_DIRS, stick_dirs(sx, sy), stick_dirs(cx, cy) };
    if (!counter) {
        memcpy(carried, dirs, sizeof carried);
        return buttons | dirs[1];   /* slots and capsules use the main stick */
    }
    u16 move = 0;
    for (int i = 0; i < 3; i++) {
        carried[i] &= dirs[i];
        if (!move) move = dirs[i] & ~carried[i];  /* D-pad first, then either stick */
    }
    return (buttons & ~B_DIRS) | move;
}

/* The screens are drawn on the CPU, a whole window's worth of pixels, from the controller read. XD reads the
 * controller every retrace and fast-forward runs the retraces four times as fast (up to ten), so at 4x a screen was
 * drawn 240 times a second: more than a PC at 1440p can draw, and the game had no time left to show a frame. The
 * clerk's menu stood still on screen whatever was pressed, as if frozen, until A on Play Battle Bingo closed it.
 * A screen is drawn again no sooner than DRAW_GAP_NS after the last began, and no sooner than twice as long as the
 * last one took, so the drawing never takes more than half the game's time. At normal speed (a read every 16.7 ms)
 * every read still draws, as before. */
enum { DRAW_GAP_NS = 13333333 };   /* (1/75 s) */
static int corner_draw_due(u64 now_ns, u64 last_start_ns, u64 last_cost_ns)
{
    if (!last_start_ns) return 1;
    const u64 gap = 2 * last_cost_ns > DRAW_GAP_NS ? 2 * last_cost_ns : DRAW_GAP_NS;
    return now_ns - last_start_ns >= gap;
}

/* A held Up or Down repeats after 21 retraces, then every 6, at the console's speed: under fast-forward (tenths of
 * normal speed, 40 at 4x) the same time in faster retraces, so a held direction doesn't fly through the list. */
static u32 corner_repeat_retraces(int first, int tenths)
{
    if (tenths < 10) tenths = 10;
    return (u32)((first ? 21 : 6) * tenths / 10);
}
