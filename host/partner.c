/* Walk through Rui: in the field, Wes and the partner who follows him no longer block each other, so turning round on a
 * narrow walkway doesn't mean pushing her back one slow step at a time. Each still collides with walls, the people
 * standing about and everything else as before, and she still follows at her usual distance and steps back from him.
 * COLO_PARTNER_PASS=0 keeps the game's own collision (the launcher's switch); it is on unless turned off.
 *
 * A person who collides with people has a cylinder in the floor's human-collision slots (peopleRegisterHumanCollision,
 * keys: its people group and index). A moving person (peopleMoveCommit, flag 0x400) is pushed out of every other
 * slot's cylinder by GScolsys2CheckCollision; patches/series/240-walk-through-partner.patch skips the pair here says
 * pass. The field party's people are group 0, index 100 (the leader, Wes) and 101 (the partner, Rui): hero_move's
 * getResID. Only the two of them pass through each other, so Rui still stops other people, and a scene that places
 * her as an ordinary person (another group and index) keeps her collision.
 *
 * XD has the same for Jovi, and for anyone else the story has follow Michael: the same switch and the same pair skipped,
 * in XD's checkCollision (patches/series-xd/604-xd-walk-through-partner.patch). Its field party is group 0, index 0x64
 * (the hero) and 0x65, 0x68 and 0x69 (the follower: heroMove.cpp's getResID, heroSetFollowerWithID). XD's own game
 * shrinks the hero and follower's distance a little (checkCollisionHeadToHead's 0.99) but still holds them apart, so a
 * follower who can't step back, as Jovi on Gateon Port's narrow stairs, stops the hero dead. XD's split-screen player 2
 * (0x6A) keeps its collision. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

int colo_partner_pass(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_PARTNER_PASS"); on = !(e && !strcmp(e, "0")); }
    return on;
}

#if COLO_XD
static int party_person(s32 group, s32 index) { return group == 0 && (index == 0x64 || index == 0x65 || index == 0x68 || index == 0x69); }
#else
static int party_person(s32 group, s32 index) { return group == 0 && (index == 100 || index == 101); }
extern int colo_coop_person(s32 group, s32 index);   /* host/coop.c: split-screen co-op's player 2 */
#endif

/* 1: the person in slot `self` (keys a0/a1) moves through the one in `other` (b0/b1) */
int colo_partner_pass_pair(s32 a0, s32 a1, s32 b0, s32 b1)
{
#if !COLO_XD
    /* split-screen co-op's player 2 and the party always pass through each other, whatever the switch says */
    if ((colo_coop_person(a0, a1) && party_person(b0, b1)) || (party_person(a0, a1) && colo_coop_person(b0, b1))) return 1;
#endif
    return colo_partner_pass() && party_person(a0, a1) && party_person(b0, b1) && a1 != b1;
}
