/* Auto saves (host/autosave.c), Colosseum's */
#ifndef AUTOSAVE_H
#define AUTOSAVE_H
#include <stddef.h>

typedef struct {
    char id[16];        /* its folder's name; a later one sorts after */
    long long saved;    /* seconds since 1970 */
    unsigned played;    /* play time, in seconds */
    char trainer[48], place[64];
} ColoAutoSave;

void colo_autosave_field(int free);                      /* each frame on a field, before the hero moves; free: the player is in control */
void colo_autosave_changed(int big);                     /* something to save happened; big: a new room or a battle */
void colo_autosave_soon(void);                           /* the field menu opens: save what there is first */
void colo_autosave_leave(void);                          /* the game is about to stand still, perhaps for good */
void colo_autosave_card(unsigned task, int after, int result);   /* around the game's own memory card tasks */
int colo_autosave_newest(const char* card, ColoAutoSave* out);   /* 1: the card's folder has one */
void colo_autosave_folder(const char* card, const char* id, char* out, size_t n);
unsigned colo_autosave_count(const char* file);           /* the game's count of the newest save in a card file, 0: no game in it */
int colo_autosave_promote(const char* card);             /* a card with auto saves and no save of the player's, or a damaged one (which is kept
                                                          * beside it): the newest becomes it. 1: so it did */
int colo_autosave_damaged(const char* file);             /* 1: the player's game was in this card file and can't be loaded */
#endif
