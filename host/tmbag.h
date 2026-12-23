#ifndef COLO_TM_BAG_H
#define COLO_TM_BAG_H
/* Persistent item IDs are separate from the machine indices (50..57 are HMs). */
enum { TM_FIRST_ITEM = 1200, TM_FIRST_MACHINE = 58, TM_EXTRA = 134,
       TM_GROUP = 0x7C6, TM_UNAVAILABLE = 0xBFFF, TM_NAME = 0xC000, TM_DOC = 0xD000, TM_SLOTS = TM_FIRST_MACHINE + TM_EXTRA };
#define TM_MESSAGE(key) ITEM_TEXT(key)   /* the added TMs' names and descriptions (below) */
int colo_tm_item(u32 id);
gptr colo_tm_row(u32 id);
/* The retail Ball pocket has 16 stacks in both games. The first 12 items
 * already exist. Items 13..16 are medicine, so only a caught Pokémon's
 * ball byte uses those numbers. The Bag uses separate, permanent IDs. */
enum { DUSK_ITEM = 900, HEAL_ITEM, QUICK_ITEM, CHERISH_ITEM,
       DUSK_BALL = 13, HEAL_BALL, QUICK_BALL, CHERISH_BALL,
       BALL_NAME = 0x4F8, BALL_DOC = 0x5F8 };
/* Their names and descriptions are with the added items' (host/gen4.c ITEM_GROUP, keys 0x400 to 0x5FF), as the
 * added TMs' are (TM_UNAVAILABLE to TM_DOC + TM_EXTRA), in the font of the game's own item text: in the port's battle
 * text group XD drew them taller, spilling out of the description box */
enum { ITEM_TEXT_GROUP = 0x7CC };
#define ITEM_TEXT(key) ((u32)ITEM_TEXT_GROUP << 20 | (u32)(key))

static inline int extra_ball(u32 item) { return item >= DUSK_ITEM && item <= CHERISH_ITEM; }

gptr colo_ball_row(u32 item);
/* Where the expanded TM case is in the save (host/gamecorner_case.h): XD's reserve 1, Colosseum's save body. The
 * Items pocket's 100 slots (host/itemspocket.c) are checked against it. */
#if COLO_XD
#define TM_CASE_AT 0x80u
#else
#define TM_CASE_AT 0x1DC00u
#endif
#define TM_CASE_SIZE (8u + TM_SLOTS * 4u)
#endif
