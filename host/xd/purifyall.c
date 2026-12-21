/* XD: Purify all, in the Purification Chamber. When the chamber's hologram opens with two or more Shadow Pokemon
 * whose hearts are open (their bars fully white), and the PC has room for them all, it first asks whether to purify
 * them all at once; the question says their nicknames can be given later, at the Day-Care in Agate Village, as none is
 * asked. Yes darkens the screen and plays the purification's jingle, then purifies each as its ceremony does, with
 * none of its scene and no message but what needs a choice (a move to learn over four, for which the chamber shows
 * while it asks; an evolution), and sends it to the PC as after the ceremony; then the chambers come back and one
 * message names them and says where they went: the box, when they all went to one, or the PC's boxes. No, a single
 * one ready, or too little room in the PC is the game's own ceremony, one at a time. XD-001 (Lugia) always keeps its
 * ceremony. The game's side is patches/series-xd/672-xd-purify-all.patch (CMenuHologram::purifyAll,
 * reliveQuietFromHologram); this file has its text, in the language pack's language (English for Japanese, whose
 * text this writer can't yet decode), what it says, and its switch.
 *
 * COLO_PURIFY_ALL=0 leaves the chamber as retail's. */
#include "../colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    MSG_GROUP = 0x7D2,   /* a message group of the port's own (host/starters.c has 0x7C8, ...) */
    M_ASK = 1, M_DONE, M_COUNT,
    TEXT_ROOM = 640,     /* each text's room, written as it is shown */
    MOST = 9,            /* Pokemon purified at once: one a chamber, at most */
    NAME = 10,           /* a nickname's or a box name's characters */
    LIST = MOST * (NAME + 8),   /* the names, with what goes between them */
    WIDTH = 38,          /* a line's characters in the hologram's window (32, mostly capitals, fill three quarters of
                          * it), two lines a page */
    BOX_SLOTS = 30,      /* a PC box's places (host/xd/pcboxes.c has the boxes) */
    NOWHERE = -1,
    FONT_KEY = 0xD131,   /* "purify another?": the hologram's own text, whose group's font this group takes */
};
#define MESSAGES 0x804E8348u   /* _pMw: the message system, its first group at +4 */
#define MSG(key) ((u32)MSG_GROUP << 20 | (u32)(key))

extern gptr GSmsgOpen(gptr group);
extern gptr GSmsgGetGSchar(u32 key);
extern gptr savedataGetStatus(gptr save, s32 kind);
extern gptr pokemonBiosGetNicknamePtr(gptr pokemon);
extern u32 pokemonBiosGetRnd(gptr pokemon);
extern s32 pokemonCheckValid(gptr pokemon);
extern const char* colo_language_code(void);

int colo_xd_purify_all_enabled(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_PURIFY_ALL"); on = !(e && !strcmp(e, "0")); }
    return on;
}

/* ---- what it says, in each language pack's language ({0xA0}: a space a line doesn't break at) ---- */

typedef struct {
    const char *code, *ready /* %d: how many */, *nicknames, *ask, *and_two, *and_last, *done_one, *done_many /* %s: the
        names */, *pc_one, *pc_many, *boxes_many, *box_one, *box_many /* %s: the box's name */;
} Words;
static const Words WORDS[] = {
    { "", "%d POKéMON are ready to purify.", "Their nicknames can be given later at the Day-Care in Agate Village.",
      "Purify them all at once?", " and ", ", and ", "%s has been purified!", "%s have been purified!",
      "It was sent to the PC.", "They were sent to the PC.", "They were sent to the PC's boxes.", "It was sent to %s.",
      "They were sent to %s." },
    { "fr", "%d POKéMON sont prêts à être purifiés.", "Tu pourras leur donner un surnom plus tard à la Pension.",
      "Les purifier tous à la fois\xC2\xA0?", " et ", " et ", "%s a été purifié\xC2\xA0!", "%s ont été purifiés\xC2\xA0!",
      "Il a été envoyé sur le PC.", "Ils ont été envoyés sur le PC.", "Ils ont été envoyés dans les boîtes du PC.",
      "Il a été envoyé dans %s.", "Ils ont été envoyés dans %s." },
    { "de", "%d POKéMON können erlöst werden.", "Spitznamen kannst du ihnen später in der Pension geben.",
      "Alle auf einmal erlösen?", " und ", " und ", "%s wurde erlöst!", "%s wurden erlöst!",
      "Es wurde auf den PC geschickt.", "Sie wurden auf den PC geschickt.", "Sie wurden in die Boxen des PCs geschickt.",
      "Es wurde in %s geschickt.", "Sie wurden in %s geschickt." },
    { "es", "Hay %d POKéMON listos para purificar.", "Podrás ponerles mote más tarde en la Guardería.",
      "¿Purificarlos todos a la vez?", " y ", " y ", "¡%s ha sido purificado!", "¡%s han sido purificados!",
      "Se ha enviado al PC.", "Se han enviado al PC.", "Se han enviado a las cajas del PC.", "Se ha enviado a %s.",
      "Se han enviado a %s." },
    { "it", "%d POKéMON sono pronti per la purificazione.", "Potrai dare loro un soprannome più tardi alla Pensione.",
      "Purificarli tutti insieme?", " e ", " e ", "%s è stato purificato!", "%s sono stati purificati!",
      "È stato mandato al PC.", "Sono stati mandati al PC.", "Sono stati mandati nei box del PC.",
      "È stato mandato in %s.", "Sono stati mandati in %s." },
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
    const gptr text = GSmsgGetGSchar(key);
    if (!text) return 0;
    for (gptr g = first; g; g = rd32(g + 8)) {
        if (rd16(g) != key >> 20) continue;
        for (u32 i = 0, n = rd16(g + 4); i < n; i++)
            if (rd32(g + 0x10 + i * 8) == (key & 0xFFFFF) && g + rd32(g + 0x14 + i * 8) == text) return g;
    }
    return 0;
}

/* the group (its texts' rooms, by key) joins the game's, in the font of the hologram's own text */
static int attach_messages(void)
{
    gptr system = rd32(MESSAGES);
    if (!system || !rd32(system + 4)) return 0;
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
    for (gptr g = rd32(system + 4); g; g = rd32(g + 8)) {
        if (g == msg_group) return 1;
        if (rd16(g) == MSG_GROUP) { static int said; if (!said++) colo_log("purify all: message group %x is the game's own\n", MSG_GROUP); return 0; }
    }
    const gptr font = group_of(rd32(system + 4), FONT_KEY);
    if (!font) return 0;   /* (the hologram's text is there whenever it asks) */
    wr8(msg_group + 3, rd8(font + 3));
    GSmsgOpen(msg_group);
    return 1;
}

static gptr room(u32 key) { return msg_group + rd32(msg_group + 0x14 + 8 * (key - 1)); }

/* ---- the PC ---- */

extern s32 colo_xd_pc_box_count(void);                  /* host/xd/pcboxes.c: 32 */
extern gptr colo_xd_pc_box_pokemon(s32 box, s32 slot);
static gptr pc_slot(u32 box, u32 i) { return colo_xd_pc_box_pokemon((s32)box, (s32)i); }

/* the PC's free places: purify all is offered only when they all fit */
int colo_xd_purify_all_pc_room(void)
{
    if (!savedataGetStatus(0, 3)) return 0;
    int free_slots = 0;
    for (u32 b = 0; b < (u32)colo_xd_pc_box_count(); b++)
        for (u32 i = 0; i < BOX_SLOTS; i++)
            if (pc_slot(b, i) && !pokemonCheckValid(pc_slot(b, i))) free_slots++;
    return free_slots;
}

/* ---- the Pokemon purified, and where each went ---- */

typedef struct { u16 name[NAME]; u32 n, rnd; } Purified;
static Purified purified[MOST];
static u32 purified_count;
void colo_xd_purify_all_begin(void) { purified_count = 0; }

/* a Pokemon purified, just before the game puts it away: its nickname, and its personality to find it by */
void colo_xd_purify_all_add(gptr pokemon)
{
    if (!pokemon || purified_count >= MOST) return;
    Purified* p = &purified[purified_count++];
    const gptr name = pokemonBiosGetNicknamePtr(pokemon);
    p->n = 0;
    for (u32 i = 0; name && i < NAME; i++) {
        const u16 c = rd16(name + 2 * i);
        if (!c || c == 0xFFFF) break;
        p->name[p->n++] = c;
    }
    p->rnd = pokemonBiosGetRnd(pokemon);
}

static int same(gptr record, const Purified* p)
{
    if (!record || !pokemonCheckValid(record) || pokemonBiosGetRnd(record) != p->rnd) return 0;
    const gptr name = pokemonBiosGetNicknamePtr(record);
    for (u32 i = 0; i < p->n; i++) if (rd16(name + 2 * i) != p->name[i]) return 0;
    return 1;
}

/* its box (0..31), or NOWHERE */
static int where(const Purified* p)
{
    for (u32 b = 0; savedataGetStatus(0, 3) && b < (u32)colo_xd_pc_box_count(); b++)
        for (u32 i = 0; i < BOX_SLOTS; i++)
            if (same(pc_slot(b, i), p)) return (int)b;
    return NOWHERE;
}

/* ---- text, as the game's UTF-16 big-endian ({XX} a control code), wrapped by words to the window's lines ---- */

typedef struct { gptr at; u32 n; int col, line, len; u16 word[NAME + 24]; } Out;

static void out_code(Out* o, u8 code)
{
    if (o->n + 3 + 2 > TEXT_ROOM) return;
    wr8(o->at + o->n, 0xFF); wr8(o->at + o->n + 1, 0xFF); wr8(o->at + o->n + 2, code);
    o->n += 3;
}
static void out_char(Out* o, u16 c)
{
    if (o->n + 2 + 5 > TEXT_ROOM) return;   /* (room kept for a line's end and the text's) */
    wr8(o->at + o->n, (u8)(c >> 8)); wr8(o->at + o->n + 1, (u8)c);
    o->n += 2; o->col++;
}
/* the word gathered so far, on this line or the next ({00}), each page two lines ({03} ends one) */
static void out_word(Out* o)
{
    if (!o->len) return;
    if (o->col && o->col + 1 + o->len > WIDTH) { out_code(o, o->line % 2 ? 0x03 : 0x00); o->line++; o->col = 0; }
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
static void out_end(Out* o) { out_word(o); wr8(o->at + o->n, 0); wr8(o->at + o->n + 1, 0); }

static void list_ascii(u16* list, u32* n, const char* s) { for (; *s && *n < LIST; s++) list[(*n)++] = (u8)*s; }

/* "A and B have been purified!", "A, B, and C have been purified!", then where they went: the box by its name when
 * all went to one, else the PC's boxes */
static void write_done(void)
{
    const Words* w = words();
    Out o = { room(M_DONE) };
    const u32 n = purified_count;
    u16 list[LIST];
    u32 list_n = 0;
    int box = NOWHERE, boxes = 0, lost = 0;
    for (u32 i = 0; i < n; i++) {
        if (i) list_ascii(list, &list_n, n == 2 ? w->and_two : i == n - 1 ? w->and_last : ", ");
        for (u32 c = 0; c < purified[i].n && list_n < LIST; c++) list[list_n++] = purified[i].name[c];
        const int at = where(&purified[i]);
        if (at == NOWHERE) lost = 1;
        else if (!boxes) { box = at; boxes = 1; }
        else if (at != box) boxes = 2;   /* (more than one) */
    }
    out_text(&o, n == 1 ? w->done_one : w->done_many, list, list_n);
    out_text(&o, " ", 0, 0);
    u16 name[NAME];
    u32 len = 0;
    if (boxes == 1 && !lost) {
        /* the box's name, as PCBoxBox keeps it (plain characters: "BOX 2", or the player's), kept on one line */
        extern gptr colo_xd_pc_box(gptr base, s32 box);
        const gptr at = colo_xd_pc_box(0, box);
        while (at && len < NAME && rd16(at + 2 * len) && rd16(at + 2 * len) != 0xFFFF) {
            const u16 c = rd16(at + 2 * len);
            name[len++] = c == ' ' ? 0xA0 : c;
        }
    }
    if (len) out_text(&o, n == 1 ? w->box_one : w->box_many, name, len);
    else if (boxes > 1 && !lost) out_text(&o, w->boxes_many, 0, 0);
    else out_text(&o, n == 1 ? w->pc_one : w->pc_many, 0, 0);
    out_end(&o);
}

/* the hologram's texts (0: the question, with how many are ready; 1: those purified by name, and where they went),
 * or 0 if they can't be shown */
u32 colo_xd_purify_all_text(int which, int count)
{
    if (!attach_messages()) return 0;
    const Words* w = words();
    if (which == 0) {
        Out o = { room(M_ASK) };
        char line[96];
        snprintf(line, sizeof line, w->ready, count);
        out_text(&o, line, 0, 0);
        out_text(&o, " ", 0, 0);
        out_text(&o, w->nicknames, 0, 0);
        out_page(&o);
        out_text(&o, w->ask, 0, 0);
        out_end(&o);
    } else {
        if (!purified_count) return 0;
        write_done();
    }
    return MSG(which == 0 ? M_ASK : M_DONE);
}
