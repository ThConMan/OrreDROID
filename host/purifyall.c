/* Colosseum: Purify all, at the Relic Stone in Agate Village, as XD's Purification Chamber has it (host/xd/purifyall.c).
 * When two or more Pokemon of the party have opened the door to their hearts, the Relic Stone first asks whether to
 * purify them all at once; the question says their nicknames can be given later at the Day-Care in Agate Village (its
 * NAME RATER), as none is asked. YES goes to the ceremony's room in the dark (its mode 2) and plays the purification's
 * jingle once, then purifies each as its ceremony does (reliveCeremonyAll), with none of its scene and no message but
 * what needs a choice: a move to learn over four, for which the Pokemon's scene shows while the game asks; an
 * evolution. Back at the stone, one message names them. NO goes straight to the party, to purify one as the game does;
 * with one ready the stone is the game's own. The game's side is patches/series/860-purify-all.patch (preReliveMain,
 * reliveMain, reliveCeremonyAll, _expRecover); this file has the question, the text, in the language pack's language
 * (English for Japanese, as XD's), and its switch.
 *
 * COLO_PURIFY_ALL=0 leaves the Relic Stone as retail's. Test aid: COLO_TEST_RELIVE=read:slot=id[/exp],... makes those
 * party Pokemon Shadow Pokemon id with their hearts open (and exp stored EXP), then starts the Relic Stone, as its
 * script does (preReliveSetParameter), in a GS thread of the floor. */
#include "colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    MSG_GROUP = 0x7D2,   /* the port's message group for it, as XD's (host/snaglist.c has 0x7D1, ...) */
    M_ASK = 1, M_DONE, M_COUNT,
    TEXT_ROOM = 640,     /* each text's room, written as it is shown */
    PARTY = 6,
    NAME = 10,           /* a nickname's characters */
    LIST = PARTY * (NAME + 8),   /* the names, with what goes between them */
    WIDTH = 34,          /* a line's characters in the field's window (the Relic Stone's own lines reach 35) */
    LINES = 3,           /* a page's lines */
};
#define MESSAGES 0x80478B08u   /* the message system: its groups at +8 */
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))

extern gptr GSmsgOpen(gptr group);
extern gptr savedataGetStatus(u32 index, u32 type);
extern gptr heroGetStatus(gptr hero, u32 field, u32 index);
extern gptr pokemonBiosGetNicknamePtr(gptr pokemon);
extern u8 pokemonCheckValid(gptr pokemon);
extern u32 pokemonBiosGetDarkFlag(gptr pokemon);
extern f32 pokemonGetDp(gptr pokemon);
extern void reliveCeremonyAll(u32 index);
extern void std130_soundUnk_801653cc(u32 id, u32 a, u32 volume);
extern s32 winMsgOpenField(u32 message, u32 wait, u32 pause);
extern void winMsgCloseField(u32 wait);
extern s32 std011_dialogDisplayYesNoMenu(void);
extern const char* colo_language_code(void);

#define JINGLE 0x3F7       /* the purification's (reliveCeremonyAll) */
#define STONE_LINE 0x3B0F  /* "There's a POKeMON that may open the door to its heart!": the font the stone's text is in */

static int enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_PURIFY_ALL"); on = !(e && !strcmp(e, "0")); }
    return on;
}

/* ---- what it says, in each language pack's language ({0xA0}: a space a line doesn't break at) ---- */

typedef struct { const char *code, *ready /* %d: how many */, *nicknames, *ask, *and_two, *and_last, *done_one, *done_many /* %s: the names */; } Words;
static const Words WORDS[] = {
    { "", "%d POKéMON are ready to purify.", "Their nicknames can be given later at the Day-Care in Agate Village.",
      "Purify them all at once?", " and ", ", and ", "%s has been purified!", "%s have been purified!" },
    { "fr", "%d POKéMON sont prêts à être purifiés.", "Tu pourras leur donner un surnom plus tard à la Pension.",
      "Les purifier tous à la fois\xC2\xA0?", " et ", " et ", "%s a été purifié\xC2\xA0!", "%s ont été purifiés\xC2\xA0!" },
    { "de", "%d POKéMON können erlöst werden.", "Spitznamen kannst du ihnen später in der Pension geben.",
      "Alle auf einmal erlösen?", " und ", " und ", "%s wurde erlöst!", "%s wurden erlöst!" },
    { "es", "Hay %d POKéMON listos para purificar.", "Podrás ponerles mote más tarde en la Guardería.",
      "¿Purificarlos todos a la vez?", " y ", " y ", "¡%s ha sido purificado!", "¡%s han sido purificados!" },
    { "it", "%d POKéMON sono pronti per la purificazione.", "Potrai dare loro un soprannome più tardi alla Pensione.",
      "Purificarli tutti insieme?", " e ", " e ", "%s è stato purificato!", "%s sono stati purificati!" },
};

static const Words* words(void)
{
    const char* code = colo_language_code();
    for (u32 i = 1; code && i < sizeof WORDS / sizeof WORDS[0]; i++)
        if (!strcmp(code, WORDS[i].code)) return &WORDS[i];
    return &WORDS[0];
}

/* ---- the message group ---- */

static gptr msg_group;

/* the group of the game's list (from `first`) that message `key` is drawn from: the one the game finds it in (most
 * of the game's groups share id 0, so its id alone doesn't say) */
static gptr group_of(gptr first, u32 key)
{
    extern gptr GSmsgGetGSchar(u32 key);
    const gptr text = GSmsgGetGSchar(key);
    if (!text) return 0;
    for (gptr g = first; g; g = rd32(g + 8)) {
        if (rd16(g) != key >> 20) continue;
        for (u32 i = 0, n = rd16(g + 4); i < n; i++)
            if (rd32(g + 0x10 + i * 8) == (key & 0xFFFFF) && g + rd32(g + 0x14 + i * 8) == text) return g;
    }
    return 0;
}

/* the group (its texts' rooms, by key) joins the game's, in the font of the stone's own line (or the game's first) */
static int attach_messages(void)
{
    const gptr system = rd32(MESSAGES);
    if (!system || !rd32(system + 8)) return 0;
    if (!msg_group) {
        const u32 entries = M_COUNT - 1, size = 0x10 + 8 * entries + TEXT_ROOM * entries;
        if (!(msg_group = colo_low_alloc(size))) return 0;
        memset(G(msg_group), 0, size);
        wr16(msg_group, MSG_GROUP); wr16(msg_group + 4, (u16)entries);
        for (u32 i = 0; i < entries; i++) {
            wr32(msg_group + 0x10 + 8 * i, i + 1);
            wr32(msg_group + 0x14 + 8 * i, 0x10 + 8 * entries + TEXT_ROOM * i);
        }
    }
    gptr font = 0;
    for (gptr g = rd32(system + 8); g; g = rd32(g + 8)) {
        if (g == msg_group) return 1;
        if (rd16(g) == MSG_GROUP) { static int said; if (!said++) colo_log("purify all: message group %x is the game's own\n", MSG_GROUP); return 0; }
        if (!font && rd16(g) == 0) font = g;
    }
    const gptr stone = group_of(rd32(system + 8), STONE_LINE);
    if (stone) font = stone;
    if (font) wr8(msg_group + 3, rd8(font + 3));
    GSmsgOpen(msg_group);
    return 1;
}

static gptr room(u32 key) { return msg_group + rd32(msg_group + 0x14 + 8 * (key - 1)); }

/* ---- text, as the game's UTF-16 big-endian ({XX} a control code), wrapped by words to the window's lines ---- */

typedef struct { gptr at; u32 n; int col, line, len; u16 word[NAME + 24]; } Out;

static void out_code(Out* o, u8 code)
{
    if (o->n + 3 + 5 > TEXT_ROOM) return;
    wr8(o->at + o->n, 0xFF); wr8(o->at + o->n + 1, 0xFF); wr8(o->at + o->n + 2, code);
    o->n += 3;
}
static void out_char(Out* o, u16 c)
{
    if (o->n + 2 + 8 > TEXT_ROOM) return;   /* (room kept for a page's end and the text's) */
    wr8(o->at + o->n, (u8)(c >> 8)); wr8(o->at + o->n + 1, (u8)c);
    o->n += 2; o->col++;
}
/* the word gathered so far, on this line or the next ({00}), each page LINES lines ({03} ends one) */
static void out_word(Out* o)
{
    if (!o->len) return;
    if (o->col && o->col + 1 + o->len > WIDTH) { out_code(o, o->line % LINES == LINES - 1 ? 0x03 : 0x00); o->line++; o->col = 0; }
    else if (o->col) out_char(o, ' ');
    for (int i = 0; i < o->len; i++) out_char(o, o->word[i]);
    o->len = 0;
}
static void word_char(Out* o, u16 c)
{
    if (c == ' ') out_word(o);
    else if (o->len < (int)(sizeof o->word / sizeof o->word[0])) o->word[o->len++] = c == 0xA0 ? ' ' : c;
}
/* what follows starts a page of its own */
static void out_page(Out* o)
{
    out_word(o);
    if (o->col) { out_code(o, 0x03); o->line = 0; o->col = 0; }
}
/* UTF-8 (one- and two-byte), a word at each space, `arg` (UTF-16) in place of a %s; the last word stays open */
static void out_text(Out* o, const char* s, const u16* arg, u32 arg_n)
{
    for (; *s; s++) {
        if (s[0] == '%' && s[1] == 's') {
            for (u32 i = 0; i < arg_n; i++) word_char(o, arg[i]);
            s++;
            continue;
        }
        u32 u = (u8)*s;
        if ((u & 0xE0) == 0xC0 && s[1]) { u = (u & 0x1F) << 6 | ((u8)s[1] & 0x3F); s++; }
        word_char(o, (u16)u);
    }
}
/* the text's end: {02} (waits for a button) when the window closes after it, nothing before the YES/NO */
static void out_end(Out* o, int wait)
{
    out_word(o);
    if (wait) out_code(o, 0x02);
    wr8(o->at + o->n, 0); wr8(o->at + o->n + 1, 0);
}

/* ---- the party ---- */

static gptr party(u32 slot) { return heroGetStatus(0, 3, slot); }

/* a Pokemon whose heart is open, as the game counts them for the stone (scriptGetDarkPointZeroPokemonNum) */
static int ready(gptr p) { return p && pokemonCheckValid(p) && (u8)pokemonBiosGetDarkFlag(p) && pokemonGetDp(p) == 0.0f; }

typedef struct { u16 name[NAME]; u32 n; } Purified;
static Purified purified[PARTY];
static u32 purified_count;
static int quiet;

int colo_purify_all_quiet(void) { return quiet; }

/* the screen faded to black, as the game's fade to black leaves it (effect/fade.c: held, mode 2, after a type with bit
 * 0); a fade to black from there starts clear, and would show the room for its half second */
#define FADE 0x80466E30u   /* FadeState: mode, pending, type */
static int black(void) { return rd8(FADE) == 2 && !rd8(FADE + 1) && (rd16(FADE + 2) & 1); }

/* patch 860, in the dark: the game's fade to black, unless the screen already is */
void colo_purify_all_darken(void)
{
    extern void fadeSet(u16 type, f32 seconds);
    extern s8 fadeCheck(u8 wait);
    if (black()) return;
    fadeSet(3, 0.5f);
    fadeCheck(1);
}

static void add(gptr p)
{
    if (purified_count >= PARTY) return;
    Purified* q = &purified[purified_count++];
    const gptr name = pokemonBiosGetNicknamePtr(p);
    q->n = 0;
    for (u32 i = 0; name && i < NAME; i++) {
        const u16 c = rd16(name + 2 * i);
        if (!c || c == 0xFFFF) break;
        q->name[q->n++] = c;
    }
}

/* preReliveMain, before it asks which Pokemon: with two or more ready, whether to purify them all at once.
 * 1: YES (*first: the first one's place in the party), -1: NO, 0: not asked */
s32 colo_purify_all_ask(s32* first)
{
    s32 count = 0, at = -1;
    for (u32 i = 0; i < PARTY; i++)
        if (ready(party(i))) { if (at < 0) at = (s32)i; count++; }
    if (count < 2 || !enabled() || !attach_messages()) return 0;
    const Words* w = words();
    Out o = { room(M_ASK) };
    char line[96];
    snprintf(line, sizeof line, w->ready, (int)count);
    out_text(&o, line, 0, 0);
    out_text(&o, " ", 0, 0);
    out_text(&o, w->nicknames, 0, 0);
    out_page(&o);
    out_text(&o, w->ask, 0, 0);
    out_end(&o, 0);
    winMsgOpenField(MSG(M_ASK), 1, 1);
    const s8 answer = (s8)std011_dialogDisplayYesNoMenu();
    winMsgCloseField(1);
    colo_log("purify all: %d ready, %s\n", (int)count, answer == 0 ? "YES" : "NO");
    if (answer != 0) return -1;
    *first = at;
    return 1;
}

/* reliveMain's mode 2, in the ceremony's room, in the dark: the jingle once, then each Pokemon ready, purified as its
 * ceremony does, quietly (patch 860) */
void colo_purify_all_run(void)
{
    purified_count = 0;
    std130_soundUnk_801653cc(JINGLE, 0, 0xFF);   /* (heard out: it plays to its end) */
    quiet = 1;
    for (u32 i = 0; i < PARTY; i++) {
        if (!ready(party(i))) continue;
        reliveCeremonyAll(i);
        add(party(i));   /* (its name now: an evolution's, unless it has a nickname) */
        extern u16 pokemonBiosGetPokemonWazaDataId(gptr pokemon, u16 slot);
        extern u32 pokemonGetStatus(gptr pokemon, u32 species, u32 field, u32 index);
        const gptr p = party(i);
        colo_log("purify all: party %u purified: Pokemon %d, level %d, moves %u %u %u %u\n", i, (int)(s16)pokemonGetStatus(p, 0, 0x6E, 0),
                 (int)pokemonGetStatus(p, 0, 0x7A, 0), pokemonBiosGetPokemonWazaDataId(p, 0), pokemonBiosGetPokemonWazaDataId(p, 1),
                 pokemonBiosGetPokemonWazaDataId(p, 2), pokemonBiosGetPokemonWazaDataId(p, 3));
    }
    quiet = 0;
    colo_log("purify all: %u purified\n", purified_count);
}

/* preReliveMain, back at the stone with the field shown: "A, B, and C have been purified!", up until a button */
void colo_purify_all_said(void)
{
    const u32 n = purified_count;
    purified_count = 0;
    if (!n || !attach_messages()) return;
    const Words* w = words();
    u16 list[LIST];
    u32 list_n = 0;
    for (u32 i = 0; i < n; i++) {
        const char* between = !i ? "" : n == 2 ? w->and_two : i == n - 1 ? w->and_last : ", ";
        for (; *between && list_n < LIST; between++) list[list_n++] = (u8)*between;
        for (u32 c = 0; c < purified[i].n && list_n < LIST; c++) list[list_n++] = purified[i].name[c];
    }
    Out o = { room(M_DONE) };
    out_text(&o, n == 1 ? w->done_one : w->done_many, list, list_n);
    out_end(&o, 1);
    winMsgOpenField(MSG(M_DONE), 1, 0);
    winMsgCloseField(1);
}

/* test aid (host/test.c): COLO_TEST_RELIVE=read:slot=id[/exp],... */
void colo_purify_all_test(u32 reads)
{
    static int done;
    const char* t = getenv("COLO_TEST_RELIVE");
    if (!t || done || reads <= (u32)atoi(t)) return;
    extern void fn_801EE958(u32 id, u8 value);   /* met */
    extern void fn_801EEB34(u32 id, u8 value);   /* snagged */
    extern void pokemonBiosSetPoolExp(gptr pokemon, u32 exp);
    extern gptr GSthreadCreate(u32, gptr, u32, u32, u32, gptr);
    extern COLO_GAME_VA void GSthreadSetArgs(gptr, u32, ...);
    extern gptr floorGetCurrentContext(void);
    done = 1;
    for (const char* c = strchr(t, ':'); c && c[1]; c = strchr(c + 1, ',')) {
        char* end;
        const u32 slot = (u32)strtoul(c + 1, &end, 0);
        if (*end != '=' || slot >= PARTY) break;
        const u32 id = (u32)strtoul(end + 1, &end, 0);
        const u32 exp = *end == '/' ? (u32)strtoul(end + 1, &end, 0) : 0;
        const gptr p = party(slot);
        if (!p || !pokemonCheckValid(p)) { colo_log("purify all: test: party %u is empty\n", slot); continue; }
        fn_801EE958(id, 1);
        fn_801EEB34(id, 1);
        wr16(p + 0xD8, (u16)id);
        wr32(p + 0xDC, 0);   /* the heart gauge: open */
        pokemonBiosSetPoolExp(p, exp);
        colo_log("purify all: test: party %u is Shadow Pokemon %u, heart open, %u EXP stored (ready %d)\n", slot, id, exp, ready(p));
    }
    const gptr thread = GSthreadCreate(1, floorGetCurrentContext(), 0x4000, 1, 1, 0x8025F2C0u);   /* preReliveSetParameter */
    if (thread) GSthreadSetArgs(thread, 2, 0, 0);
    colo_log("purify all: test: the Relic Stone, thread %08x @%u\n", thread, reads);
}
