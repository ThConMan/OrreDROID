/* What differs between the two games for the host code both share: retail addresses the host reads, and names.
 * Built with COLO_XD=1 for Pokémon XD (tools/link.py), without for Colosseum. A feature only one game has keeps
 * its addresses in its own file (host/xd/ for XD). */
#ifndef COLO_GAME_H
#define COLO_GAME_H
#ifndef COLO_XD
#define COLO_XD 0   /* (Colosseum: host code tests it in expressions too) */
#endif
#if COLO_XD
#define GAME_NAME "Pokemon XD: Gale of Darkness"
#define GAME_TITLE "Pok\xc3\xa9mon XD: Gale of Darkness"   /* the window's (UTF-8) */
#define GAME_ID "GXXE01"
#define GAME_EXE "xd"                     /* the executable, under build/ */
#define GAME_DOL_END 0x804EFD84u          /* the end of the DOL's bss: the heap is above it */
#define GAME_RAND_SEED_PTR 0x804E8614u    /* __hsd_rand_seed_hold: the pointer to HSD_Rand's seed */
#define GAME_CARD_ICON 0x802F6508u        /* _memcardIconImage: the save file's icon (CI8 32x32 frames, then the TLUT) */
#else
#define GAME_NAME "Pokemon Colosseum"
#define GAME_TITLE "Pok\xc3\xa9mon Colosseum"
#define GAME_ID "GC6E01"
#define GAME_EXE "colosseum"
#define GAME_DOL_END 0x8047E740u
#define GAME_RAND_SEED_PTR 0x80478C94u    /* HSD_RandSeedPtr */
#define GAME_CARD_ICON (0x802758E8u + 96 * 32 * 2)
#endif
#endif
