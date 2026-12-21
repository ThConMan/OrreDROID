/* What differs between the games in an auto save (host/autosave.c): the format of their saves. Colosseum's is in
 * host/autosavegame.c, XD's in host/xd/autosavegame.c. */
#ifndef AUTOSAVEGAME_H
#define AUTOSAVEGAME_H
#include "colo.h"
#include "autosave.h"

#if COLO_XD
#define AUTOSAVE_NAME "PokemonXD"
#define AUTOSAVE_GAME "GXXE01"
#define AUTOSAVE_TITLE "POK\xE9MON XD"
#define AUTOSAVE_ICONS 0x55555555u
#define AUTOSAVE_SAVE 0x804EB6F8u           /* now_savedata_ptr: the save in use */
#define AUTOSAVE_TASK 0x804EB6ECu           /* _memcardStatusPtr: the memory card task */
#define AUTOSAVE_BESIDE {"boxes", "shadows"}
enum { BODY = 0x27FD0, COPY = 0x28000, COPIES = 2, BESIDE = 2 };
#else
#define AUTOSAVE_NAME "pokemon_colosseum"
#define AUTOSAVE_GAME "GC6E01"
#define AUTOSAVE_TITLE "POK\xE9MON COLOSSEUM"
#define AUTOSAVE_ICONS 0x5555AAAAu
#define AUTOSAVE_SAVE 0x8047ADB8u
#define AUTOSAVE_TASK 0x8047B3D4u
#define AUTOSAVE_BESIDE {"boxes", "boxes2", "shadows"}
enum { BODY = 0x1DFD0, COPY = 0x1E000, COPIES = 3, BESIDE = 3 };
#endif
/* BODY: the save in memory, and in a copy of it on the card; COPY: a copy there, COPIES in a file after its head */
enum { HEAD = 0x6000, FILE_SIZE = HEAD + COPIES * COPY };

typedef struct {
    char card[512];
    u8 body[BODY];          /* as colo_autosave_take left it for colo_autosave_make */
    u32 count;              /* the save's count on the card */
    struct { u8* bytes; u32 size; } beside[BESIDE];   /* the files the save names, in AUTOSAVE_BESIDE's order; none: NULL */
    char info[300];
} ColoAutoJob;

static inline void put32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static inline u32 get32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }

int colo_autosave_can(void);                        /* SAVE would save here and now */
int colo_autosave_take(ColoAutoJob* j);             /* the save in use, as SAVE would save it, into j. It may change the save (and
                                                     * boxes 9 and up): host/autosave.c puts those back. 0: it can't be had */
u32 colo_autosave_place(void);                      /* the place's name, a message, or 0 */
void colo_autosave_make(const ColoAutoJob* j, u8* file);   /* the card file but for its title and their sum; not on the game's thread */
int colo_autosave_copy_head(const u8 head[0x20]);   /* a copy's head is one the game takes: with one it doesn't, it refuses the whole card */
u32 colo_autosave_copy_count(const u8 head[0x20]);  /* the count in a copy's head, 0 when it holds no game */
int colo_autosave_copy_blank(const u8* copy);       /* the copy is as the game makes it before a first save */
int colo_autosave_copy_whole(u8* copy);             /* the game would load it (it is deciphered in place) */
#endif
