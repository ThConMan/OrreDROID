/* Save slots: more than one save of a game, each on a card of its own (host/card.c), chosen at the title's New Game
 * and Continue (host/saveslots.c). */
#ifndef SAVESLOTS_H
#define SAVESLOTS_H
#include "autosave.h"

enum { COLO_CARD_SLOTS_MAX = 99 };
typedef struct {
    int n;             /* slot number: 1 is card-a, N card-a-N */
    int has_save;      /* the game's save is on it */
    int never_saved;   /* and it is only the file a new game makes: nobody has saved in it yet */
    long long saved;   /* when the save was last written (seconds since 1970), 0 without one */
    char trainer[48];  /* the launcher's summary of it (save-info.txt), or empty */
    char detail[160];
    int has_auto;      /* it has auto saves (host/autosave.c), and the newest */
    ColoAutoSave autosave;
    int is_auto;       /* in a list of saves: this row is that auto save, not the slot's own save */
} ColoCardSlot;

int colo_card_slot(void);                        /* the slot in use */
int colo_card_slots(ColoCardSlot* out, int max); /* every slot there is, and the one in use, by number */
int colo_card_free_slot(void);                   /* a slot number no folder has yet, or 0 */
int colo_card_use_slot(int n);                   /* play on slot n from now on (0 if done) */
void colo_card_want_auto(const char* id);        /* the next load reads this auto save of the slot in use */
int colo_card_damaged(void);                     /* the card in use has a save of the player's that can't be loaded */
int colo_card_playing_auto(void);                /* the save in use came from one */
#endif
