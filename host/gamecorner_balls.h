/* The games have twelve sets of throw, send-out and healing machine assets.
 * Only visual lookups use these stand-ins, never capture or inventory. */
u32 colo_ball_visual(u32 ball)
{
    switch (ball) {
    case DUSK_BALL: return 11;    /* Luxury */
    case HEAL_BALL: return 12;    /* Premier */
    case QUICK_BALL: return 3;    /* Great */
    case CHERISH_BALL: return 4;
    default: return ball;
    }
}

/* Generation IV modifiers, in tenths. Both engines start at turn 1.
 * Terrain 7 is cave. Orre has no day/night cycle, so use local time. */
static u32 ball_rate(u32 ball, u32 turn, u32 terrain, int hour)
{
    if (ball == QUICK_BALL && turn == 1) return 40;
    if (ball == DUSK_BALL && (terrain == 7 || hour >= 20 || hour < 4)) return 35;
    return 10;
}

u32 colo_ball_rate(u32 ball, u32 turn, u32 terrain)
{
    int hour = 0;   /* deterministic runs use the game clock’s fixed midnight */
    if (ball == DUSK_BALL && !colo_det) {
        time_t now = time(NULL);
        struct tm lt;
        if (localtime_r(&now, &lt)) hour = lt.tm_hour;
    }
    const u32 rate = ball_rate(ball, turn, terrain, hour);
    if (log_on()) colo_log("game corner: ball %u turn %u terrain %u rate %u/10\n", ball, turn, terrain, rate);
    return rate;
}

gptr colo_ball_row(u32 item)
{
    static gptr rows;
    if (!extra_ball(item)) return 0;
    if (!rows) {
        const gptr base = itemDataBiosGetPtr(4);
        if (!base) return 0;
        rows = colo_low_alloc(4 * 0x28);
        if (!rows) return 0;
        for (u32 i = 0; i < 4; i++) {
            const gptr row = rows + i * 0x28;
            memcpy(G(row), G(base), 0x28);
            wr16(row + 6, i == HEAL_ITEM - DUSK_ITEM ? 300 : 1000);
            wr32(row + 0x10, ITEM_TEXT(BALL_NAME + i));
            wr32(row + 0x14, ITEM_TEXT(BALL_DOC + i));
            wr32(row + 0x18, DUSK_BALL + i);
        }
    }
    return rows + (item - DUSK_ITEM) * 0x28;
}
