/* XD: a sequence's parts checked before the sequence system walks them (player report f0340f7d, Dec 6 2026: a crash in
 * WazaSequence::SetRenderCamera, from a Pokemon's sequence owner's NullSequence::Update, on a part at 0x02000000 a
 * Pokemon's switch after the POKeMON menu in a battle; how that link went bad is not known).
 *
 * Each WazaSequence keeps its parts (SequenceEntry, made by WazaSequence::LoadData) as a list: +0x20 the first, a part's
 * +0x24 the next, its +0x2C the sequence it belongs to. Before each frame's update (host/battlespeed.c's wrap of
 * wazaSequenceSysUpdate, so before its applyStopAll and each owner's update) and again before each sequence's camera pass
 * (series-xd 710: NullSequence::Update, whose first pass may change the parts), every sequence's list is followed: a
 * link to an address outside game memory, unaligned, to a part of another sequence, or longer than the sequence's own
 * count of parts, ends the list there. That part and any after it are left out of the sequence's update, camera and
 * free; the rest play as before. It's logged once a sequence, with what the sequence and the bad link are, so the next
 * report says whose sequence it was. A list that's whole, as every one should be, is left as it is. */
#include "../colo.h"

#define G_SEQUENCES 0x804EB700u   /* g_Sequences: the owners (NullSequence), +0x38 the next, +0x30 their sequences */
#define OWNER_LIST 0x30
#define OWNER_NEXT 0x38
#define OWNER_KIND 0x8            /* 1: a model's (ModelSequence) */
#define SEQ_ID 0xC                /* u16 its wzx id */
#define SEQ_KIND 0xE              /* u8 */
#define SEQ_COUNT 0x12            /* u8 its parts */
#define SEQ_ACTIVE 0x14
#define SEQ_STARTED 0x15
#define SEQ_FINISHED 0x17
#define SEQ_PARTS 0x20
#define SEQ_OWNER 0x24
#define SEQ_NEXT 0x28
#define PART_TYPE 0xC
#define PART_STATE 0x18
#define PART_NEXT 0x24
#define PART_SEQ 0x2C

static int in_game(u32 a) { return a >= MEM1_BASE && a + 0x30 <= COLO_MEM_END && (a & 3) == 0; }

static void bad_link(gptr seq, gptr owner, gptr prev, u32 index, gptr bad, const char* why)
{
    static gptr logged[16];
    static u32 nlogged;
    for (u32 i = 0; i < nlogged && i < 16; i++) if (logged[i] == seq) goto cut;
    if (nlogged < 16) logged[nlogged] = seq;
    nlogged++;
    {
        extern u32 VIGetRetraceCount(void);
        colo_log("sequence parts: sequence %08x (wzx %x, kind %x, %u parts, active %u started %u finished %u) of owner %08x "
                 "(kind %d): part %u's link is %08x (%s), after a part of type %d in state %d; the list ends there "
                 "(retrace %u)\n",
                 seq, rd16(seq + SEQ_ID), rd8(seq + SEQ_KIND), rd8(seq + SEQ_COUNT), rd8(seq + SEQ_ACTIVE), rd8(seq + SEQ_STARTED),
                 rd8(seq + SEQ_FINISHED), owner, in_game(owner) ? (int)rd32(owner + OWNER_KIND) : -1, index, bad, why,
                 prev ? (int)rd32(prev + PART_TYPE) : -1, prev ? (int)rd32(prev + PART_STATE) : -1, VIGetRetraceCount());
    }
cut:
    if (prev) wr32(prev + PART_NEXT, 0);
    else wr32(seq + SEQ_PARTS, 0);
}

/* one sequence's parts (series-xd 710, NullSequence::Update's camera pass) */
void colo_xd_sequence_parts_check(gptr seq)
{
    if (!in_game(seq)) return;
    const u32 count = rd8(seq + SEQ_COUNT);
    gptr prev = 0, e = rd32(seq + SEQ_PARTS);
    for (u32 n = 0; e; n++) {
        const char* why = !in_game(e) ? "not in game memory" : rd32(e + PART_SEQ) != seq ? "a part of another sequence"
                          : n >= count ? "more parts than the sequence has" : NULL;
        if (why) { bad_link(seq, rd32(seq + SEQ_OWNER), prev, n, e, why); return; }
        prev = e;
        e = rd32(e + PART_NEXT);
    }
}

/* every owner's sequences, before the frame's update (host/battlespeed.c) */
void colo_xd_sequence_parts_check_all(void)
{
    gptr owner = rd32(G_SEQUENCES);
    for (u32 o = 0; owner && in_game(owner) && o < 512; o++, owner = rd32(owner + OWNER_NEXT)) {
        gptr seq = rd32(owner + OWNER_LIST);
        for (u32 s = 0; seq && in_game(seq) && s < 256; s++, seq = rd32(seq + SEQ_NEXT)) colo_xd_sequence_parts_check(seq);
    }
}
