#ifndef COLO_PARTY_MOVES_H
#define COLO_PARTY_MOVES_H
#include "colo.h"

/* A species row and its MORE extension. The Party menu never reads EGGS. */
enum { PARTY_LEVEL_MAX = 60 };
u32 colo_level_moves(gptr pokemon, u16* moves, u8* levels);
void colo_party_moves(gptr pokemon);
int colo_party_moves_active(void);
void colo_party_moves_draw(void);
void colo_party_face(gptr pokemon, s32 x, s32 y, s32 size);
void colo_party_sound(int event);
void colo_party_rect(s32 x, s32 y, s32 w, s32 h, u32 color);
void colo_party_pointer(int rows);
void colo_party_click(gptr keys);
extern void GXPC_GamePointer(int open);
extern int GXPC_GameClick(int* x, int* y);
#endif
