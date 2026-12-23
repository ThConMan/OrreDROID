/* Game Corner save layout and card serialization. Included by gamecorner.c and its offline tests. */
#if COLO_XD
#define COINS_AT 0x390u             /* reserve 1, after the expanded TM case */
#else
#define COINS_AT 0x1DF20u           /* in the save body: before the PC boxes' stamps (0x1DF40, 0x1DF60) */
#endif
#define COINS_SIZE 0x10u
#define COINS_MAGIC 0x43434F4Eu     /* CCON */
#define COINS_CHECK 0x6A3E9C51u
#define MAX_COINS 9999

static u32 coins_check(gptr at)
{
    u32 h = COINS_CHECK;
    for (u32 i = 0; i < 12; i += 4) h = (h ^ rd32(at + i)) * 0x01000193u;
    return h;
}

static int coins_valid(gptr at) { return at && rd32(at) == COINS_MAGIC && rd32(at + 12) == coins_check(at) && rd32(at + 4) <= MAX_COINS; }

#include "gamecorner_case.h"

static int get_coins(void)
{
    const gptr at = coins_at();
#if !COLO_XD
    /* Migrate the prototype only when it has a valid coin stamp. Never
     * touch the expanded PC boxes' stamp, which now occupies this address. */
    const gptr old = at ? at - COINS_AT + 0x1DF40u : 0;
    if (coins_valid(old)) {
        if (!coins_valid(at)) memcpy(G(at), G(old), COINS_SIZE);
        memset(G(old), 0, COINS_SIZE);
    }
#endif
    return coins_valid(at) ? (int)rd32(at + 4) : 0;
}

static void set_coins(int n)
{
    const gptr at = coins_at();
    if (!at) return;
    if (n < 0) n = 0;
    if (n > MAX_COINS) n = MAX_COINS;
    memset(G(at), 0, COINS_SIZE);
    if (!n) return;   /* none: nothing in the save, as the original game */
    wr32(at, COINS_MAGIC);
    wr32(at + 4, (u32)n);
    wr32(at + 12, coins_check(at));
}

static void add_coins(int n) { set_coins(get_coins() + n); }

#if COLO_XD
/* series-xd/70 (host/randomizer.c's colo_randomizer_xd_pack/_unpack): reserve 1's room in the card's pack */
void colo_gamecorner_xd_pack(gptr reserve)
{
    const gptr at = coins_at();
    if (!reserve) return;
    if (coins_valid(at)) memcpy(G(reserve + COINS_AT), G(at), COINS_SIZE);
    else memset(G(reserve + COINS_AT), 0, COINS_SIZE);
    if (case_valid(case_at())) memcpy(G(reserve + CASE_AT), G(case_at()), CASE_SIZE);
    else memset(G(reserve + CASE_AT), 0, CASE_SIZE);
}

void colo_gamecorner_xd_unpack(gptr reserve, gptr save)
{
    if (!save) return;
    if (reserve && coins_valid(reserve + COINS_AT)) memcpy(G(save + COINS_AT), G(reserve + COINS_AT), COINS_SIZE);
    /* Older prototypes stored coins where XD now keeps its PC box stamp. */
    else if (reserve && coins_valid(reserve + 0x60u)) memcpy(G(save + COINS_AT), G(reserve + 0x60u), COINS_SIZE);
    else memset(G(save + COINS_AT), 0, COINS_SIZE);
    if (reserve && case_valid(reserve + CASE_AT)) memcpy(G(save + CASE_AT), G(reserve + CASE_AT), CASE_SIZE);
    else memset(G(save + CASE_AT), 0, CASE_SIZE);
}
#else
/* a save made afresh (host/randomizer.c's savedataCreate wrap): no coins; the game doesn't clear this part itself */
void colo_gamecorner_created(gptr save)
{
    if (!save) return;
    memset(G(save + COINS_AT), 0, COINS_SIZE);
    memset(G(save + CASE_AT), 0, CASE_SIZE);
    if (coins_valid(save + 0x1DF40u)) memset(G(save + 0x1DF40u), 0, COINS_SIZE);
}
#endif
