/* An online battle's music, each player's own choice (both games).
 *
 * The launcher passes the song a player chose for their online battles as COLO_ONLINE_MUSIC, a sound id from their own
 * disc (the Jukebox's list: Colosseum's music rows of its sound table, XD's own sound test's songs). Unset or 0, the
 * battle plays what the game would. The battle's music comes from fightEncountGetBgmSndDataId in both games (the
 * encounter's song, else its fight floor's, else its trainers' kinds'), for each place the battle starts or restarts
 * it, and series patch 697 (697-xd for XD) passes its answer through here. Only the battle's own music changes: the
 * screens around it (both trainers, choosing the Pokemon, the results) keep the game's.
 *
 * It's a player's own: nothing the battle works out reads the song, so two players can hear different ones and their
 * games still agree (the digests of host/onlinedigest.c don't see the music), and a spectator's or a replay's game plays
 * the viewer's choice. Only COLO_ONLINE games use it: the story's battles, and online co-op's, are the game's.
 * Colosseum's soundPlay passes over an id past its sound table; the launcher only offers songs on the player's disc. */
#include "colo.h"
#include <stdlib.h>

extern int colo_online_enabled(void);

u32 colo_online_battle_music(u32 snd)
{
    static int looked;
    static u32 chosen, said;
    if (!looked) {
        looked = 1;
        const char* text = getenv("COLO_ONLINE_MUSIC");
        const long value = text ? strtol(text, NULL, 0) : 0;
        chosen = value > 0 && value < 0x10000 ? (u32)value : 0;
    }
    if (!colo_online_enabled()) return snd;
    const u32 song = chosen ? chosen : snd;
    if (said != snd + 1) {   /* once for each song the game asks for */
        said = snd + 1;
        if (chosen) colo_log("online: battle music %u, the player's choice (the game's own is %u)\n", song, snd);
        else colo_log("online: battle music %u, the game's own\n", song);
    }
    return song;
}
