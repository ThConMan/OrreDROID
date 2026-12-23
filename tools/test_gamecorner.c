/* Offline tests of controller input, prize selection and storage. From the port root:
 * cc -std=c11 -O2 -Wall -Wextra tools/test_gamecorner.c -o /tmp/test_gamecorner && /tmp/test_gamecorner
 * Repeat with -DCOLO_XD=1 for XD's save layout and move numbering. */
#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifndef COLO_XD
#define COLO_XD 0
#endif
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef unsigned long long u64;
typedef int32_t s32;
typedef u32 gptr;
static u8 memory[0x1DFD0];
#define G(a) (memory + (a))
static u32 rd32(gptr a) { u32 v; memcpy(&v, G(a), 4); return v; }
static void wr32(gptr a, u32 v) { memcpy(G(a), &v, 4); }
static void wr16(gptr a, u16 v) { memcpy(G(a), &v, 2); }
static gptr colo_low_alloc(u32 size) { assert(size <= 6000); return size == 4 * 0x28 ? 15000 : 8192; }
static gptr savedataGetStatus(u32 index, u32 field) { assert(!index && field == 2); return 1; }
static gptr heroGetStatus(gptr hero, u32 field, u32 index) { assert(hero == 1 && field == 7 && !index); return 4096; }
static u16 rd16(gptr a) { u16 v; memcpy(&v, G(a), 2); return v; }
static gptr coins_at(void);
#include "../host/gamecorner_save.h"
static gptr coins_at(void) { return COINS_AT; }

enum { SP_NATIONAL = 0x12 };
static u32 gens, roll, missing;
static int colo_det;
static int full, remainder, room = 1, added;
static u16 disc[50];
static u32 cash;
static u32 get_money(void) { return cash; }
static gptr hero_ptr(void) { return 1; }
static void heroDecPokedoru(gptr h, u32 n) { assert(h == 1 && cash >= n); cash -= n; }
static u16 rnd16(void) { return (u16)roll++; }
static gptr itemDataBiosGetPtr(u32 item) { return item; }
static u32 itemDataBiosGetWazaMachineNo(gptr data) { return data - 289; }
static u32 itemDataBiosGetWazaIDByWazaMachineNo(u32 no) { return disc[no]; }
static int heroItemCheckAddItemDataId(gptr h, u32 item) { assert(!h && item != 0); return full ? 0 : room; }
static int heroItemAddItemDataId(gptr h, u32 item, u32 n, int index)
{ assert(!h && item && n >= 1 && index == -1); if (!remainder) added += n; return remainder; }
static int log_on(void) { return 0; }
#define colo_log(...) ((void)0)
u32 colo_gamecorner_generations(void) { return gens; }
int colo_packs_brings_move(u32 move) { return move != missing; }
u32 colo_xd_move(u32 move) { return move + 17; }
#include "../host/gamecorner_prizes.h"

#include "../host/gamecorner_input.h"

static void test_counter_controls(void)
{
    /* Walk up with A held, then use the D-pad without centring the stick. */
    assert(corner_buttons(0, B_A, 0, 80, 0, 0) == (B_A | B_UP));
    for (int i = 0; i < 30; i++)
        assert(corner_buttons(1, B_A, 0, 80, 0, 0) == B_A);
    assert(corner_buttons(1, B_DOWN, 0, 80, 0, 0) == B_DOWN);
    assert(corner_buttons(1, B_UP, 0, 80, 0, 0) == B_UP);
    assert(!corner_buttons(1, 0, 0, 0, 0, 0));
    assert(corner_buttons(1, 0, 0, 80, 0, 0) == B_UP);
    assert(corner_buttons(1, B_DOWN, 0, 80, 0, 0) == B_DOWN);

    /* On reopening, a held D-pad cannot block either stick or cancel. */
    assert(corner_buttons(0, B_UP, 0, 0, 0, -80) == B_UP);
    assert(!corner_buttons(1, B_UP, 0, 0, 0, -80));
    assert(corner_buttons(1, B_UP, 0, -80, 0, 0) == B_DOWN);
    assert(corner_buttons(1, B_UP, 0, 0, 0, -80) == B_DOWN);
    assert(corner_buttons(1, B_B, 0, 0, 80, 0) == (B_B | B_RIGHT));
    assert(!corner_buttons(1, 0, 48, -48, 48, -48));
}

static void test_fast_forward(void)
{
    /* Reads as XD makes them, one a retrace: 4x fast-forward is 240 a second. With a draw taking 10 ms (a 1440p
     * screen on a slower PC), the drawing kept up with every read before and took 2.4 s of every second. */
    for (int tenths = 10; tenths <= 100; tenths += 30) {
        const u64 read_gap = 16683350ull * 10 / (u64)tenths;
        for (u64 cost = 1000000; cost <= 30000000; cost *= 3) {
            u64 t = 1, last = 0, last_cost = 0, busy = 0;
            int draws = 0, reads = 0;
            while (t < 1000000000ull) {
                reads++;
                if (corner_draw_due(t, last, last_cost)) { last = t; last_cost = cost; busy += cost; draws++; t += cost; }
                t += read_gap;
            }
            assert(busy * 2 <= t + cost);           /* never more than about half the time drawing */
            assert(draws <= 76);                    /* no more than about 75 a second */
            if (tenths == 10 && cost < 6000000) assert(draws == reads);   /* normal speed: every read, as before */
            if (cost < 6000000) assert(draws >= 50); /* a cheap screen still looks smooth at any speed */
        }
    }
    /* A held direction repeats after the same real time at any speed. */
    assert(corner_repeat_retraces(1, 10) == 21 && corner_repeat_retraces(0, 10) == 6);
    assert(corner_repeat_retraces(1, 40) == 84 && corner_repeat_retraces(0, 40) == 24);
    assert(corner_repeat_retraces(1, 0) == 21);
}

static void test_balls(void)
{
    /* Indexed by saved ball ID, independent of the order in the shop. */
    static const u16 prices[] = {
        0, 0, 60, 30, 10, 30, 90, 105, 117, 90, 120, 150, 10, 105, 30, 120, 30
    };
    assert(prices[2] * COIN_PRICE == 1200);
    assert(prices[11] * COIN_PRICE == 3000);
    u32 seen = 0;
    for (int i = 0; i < COUNT_OF(BALLS); i++) {
        const Prize* p = &BALLS[i];
        assert(!p->tm && p->coins > 0 && p->coins <= 9999);
        u32 ball = p->item;
        if (extra_ball(p->item)) {
            assert(colo_corner_item(p->item) && !colo_tm_item(p->item));
            const gptr row = colo_ball_row(p->item);
            ball = rd32(row + 0x18);
            assert(ball == (u32)DUSK_BALL + p->item - DUSK_ITEM);
            assert(rd32(row + 0x10) == TM_MESSAGE(BALL_NAME + ball - 13));
            assert(rd32(row + 0x14) == TM_MESSAGE(BALL_DOC + ball - 13));
        }
        assert(ball >= 2 && ball <= 16 && !(seen & (1u << ball)));
        assert(p->coins == prices[ball]);
        seen |= 1u << ball;
        assert(colo_ball_visual(ball) >= 1 && colo_ball_visual(ball) <= 12);
        set_coins(p->coins - 1); added = 0;
        assert(buy_balls(p, 1) && get_coins() == p->coins - 1 && !added);
        set_coins(p->coins);
        full = 1;
        assert(buy_balls(p, 1) && get_coins() == p->coins && !added);
        full = 0; remainder = 1;
        assert(buy_balls(p, 1) && get_coins() == p->coins && !added);
        remainder = 0;
        assert(!buy_balls(p, 1) && !get_coins() && added == 1);
    }
    assert(colo_ball_visual(1) == 1); /* Master Balls still work outside the exchange. */
    assert(seen == 0x1fffc && !colo_ball_row(13) && !colo_ball_row(16));
    set_coins(1200); added = 0; room = 10;
    assert(buy_balls(&BALLS[6], 11) && get_coins() == 1200 && !added);
    assert(!buy_balls(&BALLS[6], 10) && get_coins() == 150 && added == 10);
    room = 1;
    assert(ball_rate(QUICK_BALL, 1, 0, 12) == 40 && ball_rate(QUICK_BALL, 2, 0, 12) == 10);
    assert(ball_rate(DUSK_BALL, 0, 7, 12) == 35 && ball_rate(DUSK_BALL, 0, 0, 12) == 10);
    for (int h = 0; h < 24; h++) {
        assert(ball_rate(DUSK_BALL, 1, 0, h) == (h >= 4 && h < 20 ? 10 : 35));
        assert(ball_rate(HEAL_BALL, 0, 7, h) == 10 && ball_rate(CHERISH_BALL, 0, 7, h) == 10);
    }
}

int main(void)
{
    test_counter_controls();
    test_fast_forward();
    test_balls();
    assert(COUNT_OF(MACHINES) == 598);
    assert(CASE_AT + CASE_SIZE <= COINS_AT);
    for (int i = 0; i < COUNT_OF(MACHINES); ++i) {
        const Machine* tm = &MACHINES[i];
        assert(tm->move && tm->move < 704);
        if (tm->gen == 3) disc[tm->number - 1] = tm->move;
    }
    for (gens = 0; gens < 128; gens++) {
        build_prizes();
        u8 seen[704] = {0};
        assert(prize_count == tm_count + 4);
        for (int i = 0; i < tm_count; i++) {
            const Prize* p = &prizes[i];
            assert(active_machine(p->tm) && !seen[p->tm->move]++);
            if (colo_tm_item(p->item)) {
                const gptr row = colo_tm_row(p->item);
                assert(rd32(row + 0x18) == p->item - TM_FIRST_ITEM + 58u);
                assert(colo_tm_move(rd32(row + 0x18)) == game_move(p->tm->move));
            } else assert(disc[p->item - 289] == p->tm->move);
            roll = i;
            assert(draw_capsule() == p);
        }
        for (int i = 0; i < COUNT_OF(MACHINES); ++i)
            if (active_machine(&MACHINES[i])) assert(seen[MACHINES[i].move]);
        if (!gens) assert(!draw_capsule());
        if (gens == 4) assert(tm_count == 50 && prizes[0].item == 289 && prizes[49].item == 338);
        if (gens == 1 || gens == 2) assert(tm_count == 50);
        if (gens == 8) assert(tm_count == 92);
        if (gens == 16) assert(tm_count == 95);
        if (gens == 32) assert(tm_count == 101 && seen[249] && seen[290]); /* both TM94s */
        if (gens == 64) assert(tm_count == 121 && seen[29] && seen[526]); /* both TM01s */
        if (gens == 124) assert(tm_count == 147);
        if (gens == 60) assert(tm_count == 123);
        if (gens == 127) assert(tm_count == 184);
    }
    gens = 4;
    build_prizes();
    roll = 65535;
    assert(draw_capsule() == &prizes[0]);
    remainder = 1;
    assert(!give_prize(&prizes[0]));
    full = 1;
    assert(!draw_capsule());
    gens = 12;
    build_prizes();
    const Prize* roost = &prizes[50];
    assert(roost->tm->move == 355 && roost->item == TM_FIRST_ITEM);
    assert(game_move(355) == (COLO_XD ? 375 : 358));
    wr16(2048 + SP_NATIONAL, 16); /* Pidgey */
    assert(colo_tm_learns(2048, 58));
    wr16(2048 + SP_NATIONAL, 129); /* Magikarp */
    assert(!colo_tm_learns(2048, 58));
    assert(!colo_tm_move(255) && !colo_tm_learns(2048, 255));
    assert(!draw_capsule());
    full = remainder = 0;
    assert(give_prize(roost));
    const gptr original = retail_pocket();
    wr16(original, 312);
    wr16(original + 2, 3);
    wr32(CASE_AT + CASE_SIZE, 0x11223344);
    const gptr items = colo_tm_pocket(original, 2000);
    assert(rd16(2000) == 192 && rd32(items) == rd32(original));
    for (int i = 1; i < TM_SLOTS; i++) {
        wr16(items + 4*i, i < 58 ? 289 + i : TM_FIRST_ITEM + i - 58);
        wr16(items + 4*i + 2, 1);
    }
    wr16(items + 2, 2);
    mirror_tms();
    assert(rd16(original + 2) == 2 && !rd16(original + 58*4));
    assert(rd32(CASE_AT + CASE_SIZE) == 0x11223344);
    assert(colo_tm_pocket(original, 2000) == items && rd16(items + 4*191) == TM_FIRST_ITEM + 133);
    wr16(original + 2, 7);
    assert(colo_tm_pocket(original, 2000) == items && rd16(items + 2) == 7);
    assert(rd16(items + 4*191) == TM_FIRST_ITEM + 133);
    set_coins(321);
#if COLO_XD
    /* Simulate the card between the PC box and Game Corner callbacks. */
    const gptr card = 20000, loaded = 22000;
    memset(G(card + 0x60), 0x5a, 0x20);
    memset(G(loaded + 0x60), 0x5a, 0x20);
    colo_gamecorner_xd_pack(card);
    colo_gamecorner_xd_unpack(card, loaded);
    for (int i = 0x60; i < 0x80; ++i)
        assert(*G(card + i) == 0x5a && *G(loaded + i) == 0x5a);
    assert(coins_valid(loaded + COINS_AT) && rd32(loaded + COINS_AT + 4) == 321);
    assert(!memcmp(G(loaded + CASE_AT), G(CASE_AT), CASE_SIZE));
    memcpy(G(card + 0x60), G(card + COINS_AT), COINS_SIZE);
    memset(G(card + COINS_AT), 0, COINS_SIZE);
    colo_gamecorner_xd_unpack(card, loaded);
    assert(coins_valid(loaded + COINS_AT) && rd32(loaded + COINS_AT + 4) == 321);
    wr32(card + 0x64, 123);
    colo_gamecorner_xd_unpack(card, loaded);
    assert(!rd32(loaded + COINS_AT) && rd32(loaded + 0x60) == 0x5a5a5a5a);
#else
    wr32(0x1DF40, 0x43504258);
    assert(get_coins() == 321 && rd32(0x1DF40) == 0x43504258);
#endif
    gens = 8;
    missing = game_move(355);
    assert(!colo_tm_move(58));
    assert(rd32(colo_tm_row(TM_FIRST_ITEM) + 0x14) == TM_MESSAGE(TM_UNAVAILABLE));
    build_prizes();
    assert(tm_count == 91);
    const Prize* won;
    assert(COIN_LOTS[1] == CASINO_CAPSULE_PRICE && CASINO_CAPSULE_PRICE * COIN_PRICE < MART_CAPSULE_PRICE);
    set_coins(100);
    cash = 3000;
    full = 1;
    assert(buy_capsule(1, &won) && !won && get_coins() == 100);
    full = 0;
    remainder = 1;
    assert(buy_capsule(0, &won) && !won && cash == 3000);
    remainder = 0;
    assert(!buy_capsule(1, &won) && won->tm && get_coins() == 0 && cash == 3000);
    assert(buy_capsule(1, &won) && !won && cash == 3000);
    set_coins(100);
    assert(!buy_capsule(0, &won) && won->tm && cash == 0 && get_coins() == 100);
    assert(buy_capsule(0, &won) && !won && get_coins() == 100);
    puts("Game Corner controller, ball and TM tests passed");
}
