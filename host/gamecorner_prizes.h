/* Included by gamecorner.c. Each distinct teachable move gets one place in
 * the exchange and one chance in the machine, even if it has many TM numbers. */
/* The Move Relearner charges 1,000 Coupons. Coins exchange 1:1 for
 * Coupons and cost P$20 each, making the counter one third cheaper. */
enum { COIN_PRICE = 20, CASINO_CAPSULE_PRICE = 100, MART_CAPSULE_PRICE = 3000 };
static const u16 COIN_LOTS[] = {50, CASINO_CAPSULE_PRICE, 500};
typedef struct { u8 gen, number; u16 move; u32 learners[26]; } Machine;
#include "gamecorner_tms.inc"

typedef struct {
    u16 item, coins;
    const Machine* tm;
} Prize;
static const Prize HELD_ITEMS[] = {
    {194, 800, NULL}, {205, 1000, NULL}, {215, 1000, NULL}, {209, 1000, NULL},
};
#include "gamecorner_balls.h"
/* Both games charge P$1,200 for a 2x Ultra Ball. Keep the basic shop
 * prices and scale specialty balls by their best multiplier in tenths.
 * Luxury has a fixed premium price. Master stays out of the exchange. */
enum { ULTRA_BALL_COINS = 1200 / COIN_PRICE };
#define SPECIAL_BALL_COINS(rate10) (ULTRA_BALL_COINS * (rate10) / 20)
static const Prize BALLS[] = {
    {4, 200 / COIN_PRICE, NULL},                   /* Poké */
    {3, 600 / COIN_PRICE, NULL},                   /* Great */
    {2, ULTRA_BALL_COINS, NULL},
    {12, 200 / COIN_PRICE, NULL},                  /* Premier */
    {5, SPECIAL_BALL_COINS(10), NULL},             /* Safari */
    {6, SPECIAL_BALL_COINS(30), NULL},             /* Net */
    {7, SPECIAL_BALL_COINS(35), NULL},             /* Dive */
    {8, SPECIAL_BALL_COINS(39), NULL},             /* Nest at level 1 */
    {9, SPECIAL_BALL_COINS(30), NULL},             /* Repeat */
    {10, SPECIAL_BALL_COINS(40), NULL},            /* Timer */
    {11, 3000 / COIN_PRICE, NULL},                 /* Luxury */
    {DUSK_ITEM, SPECIAL_BALL_COINS(35), NULL},
    {HEAL_ITEM, SPECIAL_BALL_COINS(10), NULL},
    {QUICK_ITEM, SPECIAL_BALL_COINS(40), NULL},
    {CHERISH_ITEM, SPECIAL_BALL_COINS(10), NULL},
};
#undef SPECIAL_BALL_COINS
static const char* const BALL_TIPS[] = {
    "A standard BALL for catching POKéMON.",
    "A step up from a POKé BALL.",
    "Twice as effective as a POKé BALL.",
    "A white commemorative BALL with the same catch rate as a POKé BALL.",
    "A camouflaged BALL with the same catch rate as a POKé BALL.",
    "Especially effective on WATER- and BUG-type POKéMON.",
    "Especially effective in battles on water.",
    "Works better on lower-level POKéMON.",
    "Works better on POKéMON you have caught before.",
    "Grows more effective as the battle goes on.",
    "Makes it easier for a caught POKéMON to grow friendly.",
    "Works better in caves and at night, from 8 PM to 4 AM.",
    "Restores HP and PP and cures status problems on capture.",
    "Four times as effective on the first turn of a battle.",
    "A special red BALL with the same catch rate as a POKé BALL.",
};
#define COUNT_OF(a) ((int)(sizeof(a) / sizeof((a)[0])))
_Static_assert(COUNT_OF(BALLS) == 15 && COUNT_OF(BALL_TIPS) == COUNT_OF(BALLS), "ball exchange");
int colo_corner_item(u32 id) { return colo_tm_item(id) || extra_ball(id); }

/* Only XD shares the clerk with Battle Bingo. Keep the coin lot indices
 * independent of the extra menu row. */
enum { PLAY_BINGO = 0, FIRST_COIN_LOT = COLO_XD ? 1 : 0,
       BUY_COUPONS = FIRST_COIN_LOT + COUNT_OF(COIN_LOTS), BUY_PRIZES, BUY_BALLS, COUNTER_CANCEL };
static Prize prizes[COUNT_OF(MACHINES) + COUNT_OF(HELD_ITEMS)];
static int tm_count, prize_count;
static u32 active_gens;
static const u16 COUPON_LOTS[] = {50, 500, 5000};

extern u32 colo_gamecorner_generations(void);
extern int colo_packs_brings_move(u32 move);

static u32 game_move(u16 move)
{
    if (move < 355) return move;
#if COLO_XD
    extern u32 colo_xd_move(u32 move);
    return colo_xd_move(move + 3);
#else
    return move + 3;
#endif
}

#define TM(number, move, label) [number - 51] = move,
static const u16 extra_moves[] = {
#include "tm_items.inc"
};
#undef TM
_Static_assert(COUNT_OF(extra_moves) == TM_EXTRA, "TM item count");

int colo_tm_item(u32 id)
{
    return id >= TM_FIRST_ITEM && id < TM_FIRST_ITEM + TM_EXTRA;
}

u32 colo_tm_move(u32 machine)
{
    const u32 index = machine - TM_FIRST_MACHINE;
    if (index >= TM_EXTRA) return 0;
    const u16 national = extra_moves[index];
    const u32 move = game_move(national);
    return national < 355 || colo_packs_brings_move(move) ? move : 0;
}

/* Inherit the disc's field-use routine and attributes. Register even when a
 * pack is absent, so a saved item stays readable and cannot teach move zero. */
gptr colo_tm_row(u32 id)
{
    static gptr rows;
    if (!colo_tm_item(id)) return 0;
    if (!rows) {
        const gptr base = itemDataBiosGetPtr(289);
        if (!base) return 0;
        rows = colo_low_alloc(TM_EXTRA * 0x28);
        if (!rows) return 0;
        for (u32 i = 0; i < TM_EXTRA; i++) {
            const gptr row = rows + i * 0x28;
            memcpy(G(row), G(base), 0x28);
            wr32(row + 0x10, TM_MESSAGE(TM_NAME + i));
            wr32(row + 0x18, TM_FIRST_MACHINE + i);
        }
    }
    const u32 index = id - TM_FIRST_ITEM;
    const gptr row = rows + index * 0x28;
    const u32 doc = colo_tm_move(TM_FIRST_MACHINE + index) ? TM_DOC + index : TM_UNAVAILABLE;
    wr32(row + 0x14, TM_MESSAGE(doc));
    return row;
}

int colo_tm_learns(gptr row, u32 machine)
{
    if (!row || !colo_tm_move(machine)) return 0;
    const u16 n = rd16(row + SP_NATIONAL);
    if (!n || n > 807) return 0;
    const u32 gens = colo_gamecorner_generations();
    const u16 move = extra_moves[machine - TM_FIRST_MACHINE];
    for (int i = 0; i < COUNT_OF(MACHINES); i++) {
        const Machine* m = &MACHINES[i];
        if (m->move == move && (gens & (1u << (m->gen - 1))) && (m->learners[n / 32] & (1u << (n % 32)))) return 1;
    }
    return 0;
}

static u16 price_for(u16 item)
{
    switch (item) {
    case 301: case 312: case 323: return 4000;
    case 318: return 4500;
    case 317: case 311: return 3500;
    case 320: return 1500;
    default: return 2000;
    }
}

static int active_machine(const Machine* tm)
{
    return (active_gens & (1u << (tm->gen - 1))) != 0;
}

static void build_prizes(void)
{
    u16 native[704] = {0};
    u8 seen[704] = {0};
    for (int i = 0; i < TM_EXTRA; i++) native[extra_moves[i]] = TM_FIRST_ITEM + i;
    active_gens = colo_gamecorner_generations();
    tm_count = 0;
    for (u16 item = 289; item <= 338; item++) {
        const gptr data = itemDataBiosGetPtr(item);
        const u32 no = data ? itemDataBiosGetWazaMachineNo(data) : 0;
        const u32 move = data && no < 50 ? itemDataBiosGetWazaIDByWazaMachineNo(no) : 0;
        if (move && move < 355) native[move] = item;
    }
    for (int i = 0; i < COUNT_OF(MACHINES); i++) {
        const Machine* tm = &MACHINES[i];
        if (!active_machine(tm) || seen[tm->move]) continue;
        const u32 move = game_move(tm->move);
        if (tm->move >= 355 && !colo_packs_brings_move(move)) continue;
        const u16 item = native[tm->move];
        if (!item) continue;
        prizes[tm_count++] = (Prize){item, price_for(item), tm};
        seen[tm->move] = 1;
    }
    memcpy(prizes + tm_count, HELD_ITEMS, sizeof HELD_ITEMS);
    prize_count = tm_count + COUNT_OF(HELD_ITEMS);
    if (log_on()) colo_log("game corner: generations %u, %d distinct TMs\n", active_gens, tm_count);
}

static int can_receive(const Prize* p)
{
    return heroItemCheckAddItemDataId(0, p->item) > 0;
}

static int give_prize(const Prize* p)
{
    return can_receive(p) && heroItemAddItemDataId(0, p->item, 1, -1) == 0;
}

/* Check room for the entire purchase before the Bag can change. */
static const char* buy_balls(const Prize* p, int count)
{
    if (count < 1 || count > 99 || get_coins() < count * p->coins) return "You don't have enough COINS.";
    if (heroItemCheckAddItemDataId(0, p->item) < count ||
        heroItemAddItemDataId(0, p->item, count, -1) != 0) return "There isn't enough room in your BAG.";
    add_coins(-count * p->coins);
    return NULL;
}

/* Rejection sampling avoids a modulo bias. Full stacks never cost a turn. */
static const Prize* draw_capsule(void)
{
    int eligible[COUNT_OF(MACHINES)], n = 0;
    for (int i = 0; i < tm_count; i++)
        if (can_receive(&prizes[i])) eligible[n++] = i;
    if (!n) return NULL;
    int r;
    do r = rnd16(); while (r >= 65536 - 65536 % n);
    return &prizes[eligible[r % n]];
}

/* Each attempt checks its own tender, including replays. Only a disc that
 * actually reached the Bag costs anything. Never fall back to the other wallet. */
static const char* buy_capsule(int coins, const Prize** won)
{
    *won = NULL;
    if (coins) {
        if (get_coins() < CASINO_CAPSULE_PRICE) return "You need more COINS. You can buy some from the clerk.";
    } else if (get_money() < MART_CAPSULE_PRICE) return "You don't have enough money...";
    if (!tm_count) return "No TMs are available.";
    const Prize* p = draw_capsule();
    if (!p || !give_prize(p)) return "You can't carry any more TMs.";
    if (coins) add_coins(-CASINO_CAPSULE_PRICE);
    else heroDecPokedoru(hero_ptr(), MART_CAPSULE_PRICE);
    *won = p;
    return NULL;
}
