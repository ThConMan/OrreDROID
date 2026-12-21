/* A trade's arrival shown by the game: its notice, then a card with Open PC or Close (host/arrival.c). */
#ifndef COLO_ARRIVAL_H
#define COLO_ARRIVAL_H
#include "colo.h"
#ifdef __cplusplus
extern "C" {
#endif
void colo_arrival_init(void);                       /* takes the launcher's pictures ("art"); once the link handlers are set */
void colo_arrival_parse(const char* show_lines);    /* the command's "show" lines, each "KEY VALUE" */
void colo_arrival_set_sound(void (*fn)(int which)); /* the game's sounds: 0 the notice, 1 a move, 2 yes, 3 no */
void colo_arrival_toast(const char* place, void (*yield)(void));
int colo_arrival_card(int evolved, const char* place, void (*yield)(void));   /* 1: Open PC */
int colo_arrival_showing(void);
void colo_arrival_done(void);                       /* the whole arrival is over (a test aid's recording stops soon) */
extern int colo_arrival_pc;                         /* the PC is open from the card: the retrace it opened (| 1) */
int colo_arrival_pad(u16 buttons, int stick_x, int stick_y);   /* PADRead (host/pad.cpp): 1 = the game sees it idle */
#ifdef __cplusplus
}
#endif
#endif
