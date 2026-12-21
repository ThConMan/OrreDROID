/* Shadowtrade and live Pokemon: what both games' halves share (host/shadowtrade_io.c), the launcher protocol (SPEC.md)
 * over the launcher link (host/launcherlink.c). Each game's half (host/shadowtrade.c for Colosseum, host/xd/shadowtrade.c
 * for XD) knows its save; this part sends the live picture and results, and takes commands. */
#ifndef SHADOWTRADE_H
#define SHADOWTRADE_H
#include "colo.h"

#define COLO_SHADOW_ENTRIES 2   /* a traded-in Shadow Pokemon gets an entry of its own (SPEC.md v2); the live picture's 0x30 says it too */

#define ST_SAVE_IN_MEMORY 1u   /* the live picture's state bits */
#define ST_SAFE 2u
#define ST_MAY_SAVE 4u
#define ST_BUSY 8u
#define ST_TABLE_ENTRIES 128
#define ST_TABLE_SIZE (ST_TABLE_ENTRIES * 8)

typedef struct {
    u32 state, trainer, save_count;
    gptr body; u32 body_size;     /* game memory, copied as it is (big-endian already) */
    u32 skip_at, skip_size;       /* part of the body left out of the check for a change: the play time, which counts
                                     every frame (it is written with whatever else changes) */
    const u8* extra; u32 extra_size;
    u8 table[ST_TABLE_SIZE];
    gptr side; u32 side_size, side_entry;   /* entries past the save's tables (ids ST_SIDE_FIRST + index), in use */
} StLive;

enum { ST_NONE, ST_TAKE, ST_GIVE, ST_BAD, ST_RETURN,
       ST_TRADE_TAKE, ST_TRADE_GIVE, ST_EVOLVE,   /* Online Trades (SPEC-trades.md): any Pokemon not a Shadow; a trade evolution */
       ST_ARRIVE };                               /* a trade's arrival shown (host/arrival.c), with its trade evolution */
typedef struct {
    int kind;
    u64 id;
    char id_hex[17];
    int box_area;                 /* take: 1 box, 0 party */
    u32 box, slot, species, rnd, trainer;
    u8 pokemon[0x138];            /* give */
    u32 pokemon_size;
    u8 record[0x48];              /* give, XD */
    int has_record;
    char why[64];                 /* ST_BAD: what was wrong */
    int evolve;                   /* arrive: do its trade evolution too */
    u32 partner;                  /* evolve, arrive: the species (this game's number) of the Pokemon it was traded for,
                                     from a "partner" line; 0 none (host/evolutions.c's kind 23: Karrablast, Shelmet) */
    char show[3072];              /* arrive: the "show" lines, "KEY VALUE\n" each */
} StCommand;

int colo_st_enabled(void);
/* the live picture: a whole new picture (full) or only the header's fields of the last one */
void colo_st_publish(const StLive* live, int full);
/* a save was loaded or made afresh: what the live picture showed of the old one is gone */
void colo_st_forget(void);
/* the command the launcher sent, if there is one not read yet: 1 with *c filled (kind ST_BAD for one that can't be read) */
int colo_st_read_command(StCommand* c, u32 pokemon_size, int game_xd);
/* its result to the launcher; its id is remembered (the live picture's 0x1C) */
void colo_st_finish(const StCommand* c, const char* result);
u32 colo_st_last_id(void);
int colo_st_busy(void);
void colo_st_set_busy(int busy);
/* frames since the field hook last ran: the per-frame refresh says when the field isn't running */
u32 colo_st_frame(void);
void colo_st_field_ran(void);
int colo_st_field_recent(void);
int colo_st_test(const char* what);
/* entries past the save's own tables, in a sidecar beside the save (phase 2) */
#define ST_SIDE_FIRST 0x100      /* their ids */
#define ST_SIDE_MAX 2048
gptr colo_st_side(u32 entry_size, u32 max);   /* the table (made on first use) */
u32 colo_st_side_used(void);
void colo_st_side_clear(void);
u64 colo_st_side_store(const char* save_name);
int colo_st_side_entry(u8** out, u32* size, u64* hash);
int colo_st_side_load(const char* save_name, u64 hash);   /* COLO_SHADOWTRADE_TEST has this word (test aids) */
#endif
