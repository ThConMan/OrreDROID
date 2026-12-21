/* Prize money and Poke Coupons, two port settings (the launcher's Gameplay list), in both games. Unset, or 1, each is
 * the original game's, and nothing here changes a number or a script.
 *
 * COLO_PRIZE_MONEY=x: a won battle's prize money is x times the game's, rounded to the nearest whole one. The game works
 * it out in one place, the battle script's prize command (Colosseum's wsCmd5D, XD's WS_OKODUKAI_CALC: the trainer's
 * kind's prize factor x the highest level x the player's factor (an Amulet Coin's 2) x 1, 2 or 4), which pays it
 * (heroAddPokedoru) and sets the "got $" message's numbers, or, in a Colosseum's (Phenac Stadium, Pyrite Colosseum,
 * Orre Colosseum...) rounds, adds it to the prize the place pays at the end (scriptAddPremium): both take colo_prize_money
 * (patches/series/663-reward-multipliers.patch, series-xd/663-xd-reward-multipliers.patch), so the message and the
 * Colosseum's prize say what is paid. XD's battle menu shows the money the player will have after a win (menuFight.cpp
 * getKane), which takes it too. Pay Day's coins and the F9 cheats menu's Money Multiplier (host/cheathooks.c, the prize
 * factor) are left as they are; the cheat stacks on top.
 *
 * COLO_POKE_COUPONS=x: the Poke Coupons the game gives are x times the game's. Every coupon reward of the story is a
 * script's (in Colosseum, Mt. Battle's rest areas and its summit, the floor scripts' scriptAddPokecoupon; in XD, Mt.
 * Battle's areas and summit, Battle Bingo's prizes (D4_tower_1F_2), the prize for clearing every Battle CD (D4_tower_1F_3)
 * and D7_out's prize, the scripts' Hero method 0x3F, scriptAddPoint), so a script's add of more than 0 coupons is
 * scaled (__wrap_scriptAddPokecoupon,
 * __wrap_scriptAddPoint); what is spent (an add below 0: XD's Move Teacher) stays. Colosseum's Battle Mode works out what
 * a challenge earns in couponCalcEarned, saved as the run's coupons until they go to the story's save: that is scaled
 * (__wrap_couponCalcEarned), so its screens say the same. e-Reader cards' coupons (host/ecard.c) and the GBA's are left.
 *
 * The scripts say what they give: each sets the message's number (msgctrlSetValue, 0x2F or 0x30) from the same number it
 * gives, an immediate or a variable. When a floor's script loads (Colosseum: cms_RegisterScript; XD: colo_xd_script_mapped,
 * as the floor maps it), each coupon add is found, and each message number set from the same source (the same immediate;
 * the same variable, in the same function; the same array's entry) gets the id's bit 0x8000; msgctrlSetValue (wrapped)
 * scales a number so marked and clears the bit. A script without coupons isn't changed; marking a script twice changes
 * nothing more (a marked id isn't matched again). With x at 1, no script is touched. On the USA discs that's 10 adds and
 * 10 messages in Colosseum (D2_rest_1-9, D2_crater_colo) and 14 adds and 17 messages in XD; COLO_REWARDS_LOG=1 logs them.
 * One line has its number in its text, not a value: XD's Battle CD prize says "15,000 POKé COUPONS!" whatever is given
 * (the next line, "received {number}", says what is). The "got $" message of prize money is the battle's own value.
 *
 * x is 1 to 10, in tenths ("1.5"); the launcher offers 1, 1.5, 2, 3 and 5. The hero can hold 9,999,999 of each
 * (heroBiosSetPokedoru, heroBiosSetPokecoupon), so an amount is capped there. Online battles (COLO_ONLINE, or an online
 * battle running) keep the game's numbers.
 *
 * COLO_TEST_REWARDS=read:money:coupons (a test aid) gives that many through the script calls' path (scriptAddPokedoru
 * is not scaled; the coupons go through the wrapped add) after `read` pad reads, and logs the hero's money and coupons. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

extern int colo_online_enabled(void);

enum { HOLD_MAX = 9999999 };   /* the most money, and coupons, the hero can have */

/* "1.5" -> 15: the multiplier in tenths, 10 unless set to 1 to 10 (parsed by hand: strtod follows the locale) */
static u32 tenths_of(const char* text)
{
    u32 whole = 0, tenth = 0, digits = 0;
    const char* c = text;
    if (!c) return 10;
    for (; *c >= '0' && *c <= '9'; c++, digits++) whole = whole * 10 + (u32)(*c - '0');
    if (*c == '.' || *c == ',') {
        c++;
        if (*c >= '0' && *c <= '9') tenth = (u32)(*c++ - '0');
        while (*c >= '0' && *c <= '9') c++;
    }
    if (!digits || *c || whole > 10) return 10;
    u32 t = whole * 10 + tenth;
    return t < 10 || t > 100 ? 10 : t;
}

static int logging(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_REWARDS_LOG"); on = e && *e && strcmp(e, "0"); }
    return on;
}

static u32 setting(int coupons)
{
    static u32 money_t, coupon_t;
    u32* t = coupons ? &coupon_t : &money_t;
    if (!*t) *t = tenths_of(getenv(coupons ? "COLO_POKE_COUPONS" : "COLO_PRIZE_MONEY"));
    return *t;
}

/* the multiplier now, in tenths: 10 online */
static u32 times(int coupons)
{
    u32 t = setting(coupons);
    if (t == 10) return 10;
    static int online_env = -1;
    if (online_env < 0) online_env = getenv("COLO_ONLINE") != NULL;
    return online_env || colo_online_enabled() ? 10 : t;
}

static u32 scaled(u32 amount, u32 t)
{
    u64 v = ((u64)amount * t + 5) / 10;
    return v > HOLD_MAX ? (amount > HOLD_MAX ? amount : HOLD_MAX) : (u32)v;
}

u32 colo_prize_money(u32 amount)
{
    const u32 t = times(0);
    if (t == 10) return amount;
    const u32 out = scaled(amount, t);
    static u32 logged = 0xFFFFFFFFu;
    if (logging() && amount != logged) { logged = amount; colo_log("rewards: prize money %u x%u.%u = %u\n", amount, t / 10, t % 10, out); }
    return out;
}

/* coupons the game gives (more than 0), scaled */
s32 colo_poke_coupons(s32 amount)
{
    const u32 t = times(1);
    if (t == 10 || amount <= 0) return amount;
    const s32 out = (s32)scaled((u32)amount, t);
    if (logging()) colo_log("rewards: %d Poke Coupons x%u.%u = %d\n", amount, t / 10, t % 10, out);
    return out;
}

/* msgctrlSetValue's id and number, for a number a script marked as its coupons */
u32 colo_reward_message(u32 id, u32* value)
{
    if (!(id & 0x8000) || id >= 0x10000) return id;
    id &= 0x7FFF;
    *value = (u32)colo_poke_coupons((s32)*value);
    return id;
}

#if !COLO_XD
/* ---- Colosseum ---- */

/* Colosseum's script calls (the GS VM: an opcode byte, then its operands' descriptor bytes; 08 02 is "push the int
 * that follows", 25 calls the standard function whose number was pushed first, with its argument count after) */
enum { STD_MSG_VALUE = 132 /* msgctrlSetValue */, STD_ADD_COUPONS = 186 /* scriptAddPokecoupon */ };

static int push_int(gptr at, u32 value) { return rd8(at) == 8 && rd8(at + 1) == 2 && rd32(at + 2) == value; }
static int call_std(gptr at, u32 args) { return rd8(at) == 0x25 && rd8(at + 1) == 0 && rd8(at + 2) == 1 && rd8(at + 3) == 0 && rd8(at + 4) == args; }

static void mark_script(gptr script)
{
    if (times(1) == 10 || !script) return;
    /* the code is the functions' (offsets at +0x18, as many as +4 says), and on the disc no script has more than 4 KB
     * after its last function's start */
    const u32 funcs = rd16(script + 4);
    if (!funcs || funcs > 4096) return;
    u32 from = 0xFFFFFFFFu, to = 0;
    for (u32 i = 0; i < funcs; i++) {
        const u32 o = rd32(script + 0x18 + i * 4);
        if (o < from) from = o;
        if (o > to) to = o;
    }
    if (from >= to + 1 || to > 0x100000) return;
    to += 0x2000;
    enum { MAX_ADDS = 16 };
    s32 amount[MAX_ADDS];
    u32 adds = 0, marked = 0;
    /* push 186; push N; call with 2: scriptAddPokecoupon(N) */
    for (u32 o = from; o + 17 <= to && adds < MAX_ADDS; o++)
        if (push_int(script + o, STD_ADD_COUPONS) && rd8(script + o + 6) == 8 && rd8(script + o + 7) == 2 && call_std(script + o + 12, 2)) {
            const s32 n = (s32)rd32(script + o + 8);
            if (n > 0) amount[adds++] = n;
        }
    if (!adds) return;
    /* push 132; push id; push N; call with 3: msgctrlSetValue(id, N), for an N given above */
    for (u32 o = from; o + 23 <= to; o++) {
        if (!push_int(script + o, STD_MSG_VALUE) || rd8(script + o + 6) != 8 || rd8(script + o + 7) != 2 || rd8(script + o + 12) != 8 ||
            rd8(script + o + 13) != 2 || !call_std(script + o + 18, 3))
            continue;
        const u32 id = rd32(script + o + 8);
        const s32 n = (s32)rd32(script + o + 14);
        if (id >= 0x8000) continue;
        for (u32 k = 0; k < adds; k++)
            if (amount[k] == n) { wr32(script + o + 8, id | 0x8000); marked++; break; }
    }
    if (logging()) colo_log("rewards: script %04x: %u coupon adds, %u messages marked\n", rd16(script), adds, marked);
}

extern void __real_cms_RegisterScript(gptr script);
void __wrap_cms_RegisterScript(gptr script)
{
    mark_script(script);
    __real_cms_RegisterScript(script);
}

extern u32 __real_scriptAddPokecoupon(s32 delta);
u32 __wrap_scriptAddPokecoupon(s32 delta) { return __real_scriptAddPokecoupon(colo_poke_coupons(delta)); }

extern s32 __real_couponCalcEarned(void);
s32 __wrap_couponCalcEarned(void) { return colo_poke_coupons(__real_couponCalcEarned()); }

#else
/* ---- XD ---- */

/* XD's scripts (Tiga: a word an instruction, its opcode the top byte; an int pushed is 02010000 and the int) */
enum {
    OBJ_HERO = 0x1103002Bu, HERO_ADD_POINT = 0x092B003Fu,   /* the hero; its method 0x3F, scriptAddPoint */
    OBJ_MENU = 0x11030028u, MENU_MSG_VALUE = 0x0928001Cu,   /* the menu; its method 0x1C, msgctrlSetValue */
    PUSH_INT = 0x02010000u, CALL_RESULT = 0x03020000u,
};

/* where the value an instruction ending at word k pushed comes from: an immediate, a variable, or an array's entry
 * (load index; the array; get (global 0x97, or the array's method 0x10); pop; the call's result) */
typedef struct { u32 kind, a, b, func; } Source;
static int source_of(gptr code, u32 k, Source* s)
{
#define W(i) rd32(code + (i) * 4)
    s->a = s->b = 0;
    if (k >= 1 && W(k - 1) == PUSH_INT) { s->kind = 1; s->a = W(k); return 1; }
    const u32 x = W(k);
    if ((x >> 24) != 3) return 0;
    if (x != CALL_RESULT) { s->kind = 2; s->a = x; return 1; }
    if (k < 4 || (W(k - 1) >> 24) != 6 || (W(k - 2) != 0x09000097u && W(k - 2) != 0x09070010u) || (W(k - 3) >> 24) != 0x11 ||
        (W(k - 4) >> 24) != 3)
        return 0;
    s->kind = 3; s->a = W(k - 4); s->b = W(k - 3);
    return 1;
}

/* the function word k is in: the nearest function entry (0Dxx0000) before it */
static u32 function_of(gptr code, u32 k)
{
    while (k > 0 && !((W(k) >> 24) == 0x0D && (W(k) & 0xFFFF) == 0)) k--;
    return k;
#undef W
}

void colo_xd_rewards_script(const void* script)
{
    gptr at = GA(script);
    if (times(1) == 10 || !at || rd32(at) != 0x54434F44u) return;   /* "TCOD" */
    const u32 size = rd32(at + 4);
    if (size < 0x20 || size > 0x100000) return;
    const u32 words = size / 4;
    enum { MAX_ADDS = 16 };
    Source add[MAX_ADDS];
    u32 adds = 0, marked = 0;
    for (u32 i = 3; i < words && adds < MAX_ADDS; i++) {
        if (rd32(at + i * 4) != HERO_ADD_POINT || rd32(at + (i - 1) * 4) != OBJ_HERO) continue;
        Source s;
        if (!source_of(at, i - 2, &s) || (s.kind == 1 && (s32)s.a <= 0)) continue;
        s.func = function_of(at, i);
        add[adds++] = s;
    }
    if (!adds) return;
    for (u32 j = 5; j < words; j++) {
        if (rd32(at + j * 4) != MENU_MSG_VALUE || rd32(at + (j - 1) * 4) != OBJ_MENU || rd32(at + (j - 3) * 4) != PUSH_INT) continue;
        const u32 id = rd32(at + (j - 2) * 4);
        Source s;
        if (id >= 0x8000 || !source_of(at, j - 4, &s)) continue;
        const u32 func = s.kind == 1 ? 0 : function_of(at, j);
        for (u32 k = 0; k < adds; k++)
            if (add[k].kind == s.kind && add[k].a == s.a && add[k].b == s.b && (s.kind == 1 || add[k].func == func)) {
                wr32(at + (j - 2) * 4, id | 0x8000);
                marked++;
                break;
            }
    }
    if (logging()) colo_log("rewards: script of %u bytes: %u coupon adds, %u messages marked\n", size, adds, marked);
}

extern s32 __real_scriptAddPoint(s32 n);
s32 __wrap_scriptAddPoint(s32 n) { return __real_scriptAddPoint(colo_poke_coupons(n)); }

extern void __real_msgctrlSetValue(s32 id, u32 value);
void __wrap_msgctrlSetValue(s32 id, u32 value)
{
    id = (s32)colo_reward_message((u32)id, &value);
    __real_msgctrlSetValue(id, value);
}
#endif

/* COLO_TEST_REWARDS=read:money:coupons (test aid): gives them as a script would, once, and logs the totals */
void colo_rewards_test(u32 reads)
{
    static int done;
    const char* e = getenv("COLO_TEST_REWARDS");
    if (done || !e || reads <= (u32)atoi(e)) return;
    done = 1;
    extern u32 heroGetStatus(gptr hero, u32 field, u32 index);
    const char* m = strchr(e, ':');
    const s32 money = m ? atoi(m + 1) : 0;
    const char* c = m ? strchr(m + 1, ':') : NULL;
    const s32 coupons = c ? atoi(c + 1) : 0;
    const u32 money0 = heroGetStatus(0, 0xC, 0), coupons0 = heroGetStatus(0, 0xD, 0);
#if COLO_XD
    if (coupons) __wrap_scriptAddPoint(coupons);
#else
    if (coupons) __wrap_scriptAddPokecoupon(coupons);
#endif
    const u32 prize = colo_prize_money((u32)money);
    extern void heroAddPokedoru(gptr hero, u32 offset);
    if (money) heroAddPokedoru(0, prize);
    colo_log("test rewards: money %u -> %u (prize %d -> %u), coupons %u -> %u (gave %d) @%u\n", money0, heroGetStatus(0, 0xC, 0), money, prize,
             coupons0, heroGetStatus(0, 0xD, 0), coupons, reads);
}
