/* Shadowtrade and live Pokemon, what both games share (shadowtrade-work/SPEC.md, the launcher's protocol), over the
 * launcher link (host/launcherlink.c): the game sends "live" whenever its save changes (the live picture: its save as it
 * is now, party, boxes, Shadow flags, and a table of each Shadow Pokemon's state from the game's own functions; the
 * whole of it when the save's bytes change, its 0x40-byte header alone when only that does), takes "command" (a take, a
 * give or a return), does it at a safe moment, saves, and answers "result". Without a link nothing happens.
 * Each game's half: host/shadowtrade.c (Colosseum), host/xd/shadowtrade.c (XD). */
#include "shadowtrade.h"
#include "launcherlink.h"
#include "arrival.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIVE_MAGIC 0x4353544Cu   /* CSTL */
#define LIVE_VERSION 1u
#define HEAD 0x40u

#define SEND_WAIT (1u << 20)   /* a whole picture waits while this much is queued for the launcher still */

static int on = -1;
static u32 skip_at, skip_size;   /* in the picture: left out of the hash */
static u8* file;          /* the live picture as last made */
static u32 file_size, file_cap;
static u64 sent_body, sent_head;   /* hashes of what the launcher has: the picture past its header, and its header */
static int sent;          /* 0: the launcher has no whole picture of this one yet */
static char pending[8192];   /* the command the launcher sent, not read yet */
static u32 pending_size;
static u32 pending_link;      /* the link it came on (colo_launcher_link_number) */
static char running_id[17];  /* the command under way (read, no result yet) */
static u32 sequence, last_id, busy, frames, field_frame;
static u64 done_id;       /* the last command done (or refused) this run */
static int done_any;
static char last_result[1600];   /* its result, sent again if the same command comes again */

/* "command": kept for the field's next safe moment (colo_st_read_command); one not read yet is replaced */
static void on_command(const char* line, const u8* data, u32 size)
{
    (void)line;
    if (pending_size) colo_log("shadowtrade: a command came before the last was read: the last is let go\n");
    if (size >= sizeof pending) { size = sizeof pending - 1; colo_log("shadowtrade: a command too long\n"); }
    if (size) memcpy(pending, data, size);
    pending[size] = 0;
    pending_size = size ? size : 1;   /* (an empty one is read, and refused) */
    pending_link = colo_launcher_link_number();
    if (colo_st_test("log")) colo_log("shadowtrade: test: a command came, %u bytes\n", size);
}

/* the id hex of a command's text: its first line, "id <16 hex>" ("" when it has none) */
static void id_of(const char* text, char out[17])
{
    out[0] = 0;
    if (!strncmp(text, "id ", 3) && strspn(text + 3, "0123456789abcdefABCDEF") >= 16) {
        for (int i = 0; i < 16; i++) out[i] = (char)(text[3 + i] | 0x20);
        out[16] = 0;
    }
}

static void answer(const char* id, const char* result)
{
    char text[2048];
    snprintf(text, sizeof text, "id %s\n%s\n", id, result);
    colo_launcher_send("result", text, (u32)strlen(text));
}

/* "cancel id=<hex>": the launcher has given up waiting. A command not started yet is let go ("error cancelled"); one done
 * has its result again; one under way answers when it is done. So a command never happens after the launcher stopped
 * waiting for it without the launcher being told. */
static void on_cancel(const char* line, const u8* data, u32 size)
{
    (void)data; (void)size;
    char id[40], have[17];
    if (!colo_launcher_word(line, "id", id, sizeof id) || strlen(id) != 16) return;
    for (int i = 0; i < 16; i++) id[i] = (char)(id[i] | 0x20);
    id_of(pending, have);
    if (pending_size && !strcmp(have, id)) {
        pending_size = 0;
        pending[0] = 0;
        colo_log("shadowtrade: command %s cancelled before it started\n", id);
        answer(id, "error cancelled");
        return;
    }
    if (!strcmp(running_id, id)) return;   /* its result comes when it is done */
    char done_hex[17];
    snprintf(done_hex, sizeof done_hex, "%016llx", (unsigned long long)done_id);
    answer(id, done_any && !strcmp(done_hex, id) ? last_result : "error cancelled");
}

/* test aid (COLO_SHADOWTRADE_TEST "press"): A pressed every 30 pad reads while a command runs, for what it shows (a
 * trade evolution's scene and its messages, the save's), and never otherwise, so the rest of the run is as scripted */
extern int (*colo_test_step_input)(u16* buttons, s8* x, s8* y);
extern u32 colo_pad_reads(void);
static int press_while_busy(u16* buttons, s8* x, s8* y)
{
    (void)x; (void)y;
    if (!busy || colo_arrival_showing() || colo_pad_reads() % 30 >= 8) return 0;   /* (the card has its own test aid) */
    if (colo_arrival_pc) {   /* the PC: B to leave its box screen, once it has been up a while */
        extern u32 VIGetRetraceCount(void);
        if (VIGetRetraceCount() - (u32)colo_arrival_pc < 400) return 0;
        *buttons = 0x0200;
        return 1;
    }
    *buttons = 0x0100;
    return 1;
}

int colo_st_enabled(void)
{
    if (on < 0) {
        on = colo_launcher_wanted();
        if (on && colo_st_test("press")) colo_test_step_input = press_while_busy;
        if (on) {
            colo_launcher_handle("cancel", on_cancel);
            colo_launcher_handle("command", on_command);
            colo_arrival_init();
            colo_log("shadowtrade: live over the launcher link\n");
        }
    }
    return on;
}

int colo_st_test(const char* what)
{
    const char* t = getenv("COLO_SHADOWTRADE_TEST");
    return t && strstr(t, what) != NULL;
}

static void put32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }

static u64 hash_bytes(u64 h, const u8* p, size_t n)
{
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        u64 w;
        memcpy(&w, p + i, 8);
        h = (h ^ w) * 0x100000001B3ull;
        h ^= h >> 29;
    }
    for (; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

static void header(const StLive* l)
{
    put32(file + 0x00, LIVE_MAGIC);
    put32(file + 0x04, LIVE_VERSION);
    put32(file + 0x08, COLO_XD ? 1 : 0);
    put32(file + 0x10, (l->state & ~ST_BUSY) | (busy ? ST_BUSY : 0));
    put32(file + 0x14, l->trainer);
    put32(file + 0x18, l->save_count);
    put32(file + 0x1C, last_id);
    put32(file + 0x30, COLO_SHADOW_ENTRIES);
}

void colo_st_publish(const StLive* l, int full)
{
    if (!colo_st_enabled()) return;
    if (full || !file) {
        const int have = (l->state & ST_SAVE_IN_MEMORY) && full;
        const u32 body = have ? l->body_size : 0, extra = have && l->extra ? l->extra_size : 0;
        const u32 table = have ? ST_TABLE_SIZE : 0, sidebytes = have && l->side ? l->side_size : 0;
        const u32 size = HEAD + body + extra + table + sidebytes;
        if (size > file_cap) {
            u8* n = realloc(file, size);
            if (!n) return;
            file = n;
            file_cap = size;
        }
        memset(file, 0, HEAD);
        if (body) memcpy(file + HEAD, G(l->body), body);
        if (extra) memcpy(file + HEAD + body, l->extra, extra);
        if (table) memcpy(file + HEAD + body + extra, l->table, table);
        if (sidebytes) memcpy(file + HEAD + body + extra + table, G(l->side), sidebytes);
        put32(file + 0x34, sidebytes ? HEAD + body + extra + table : 0);   /* the sidecar's entries, ids ST_SIDE_FIRST + n */
        put32(file + 0x38, sidebytes);
        put32(file + 0x3C, sidebytes ? l->side_entry : 0);
        put32(file + 0x20, body);
        put32(file + 0x24, extra);
        put32(file + 0x28, table ? HEAD + body + extra : 0);
        put32(file + 0x2C, table);
        file_size = size;
        skip_at = body && l->skip_size && l->skip_at + l->skip_size <= body ? HEAD + l->skip_at : 0;
        skip_size = skip_at ? l->skip_size : 0;
    }
    header(l);
    put32(file + 0x0C, 0);
    if (!colo_launcher_linked()) { sent = 0; return; }
    const u64 head = hash_bytes(0xCBF29CE484222325ull, file, HEAD);
    u64 body = hash_bytes(0xCBF29CE484222325ull, file + HEAD, (skip_size ? skip_at : file_size) - HEAD);
    if (skip_size) body = hash_bytes(body, file + skip_at + skip_size, file_size - skip_at - skip_size);
    const int whole = !sent || body != sent_body;
    if (!whole && head == sent_head) return;
    if (whole && colo_launcher_queued() > SEND_WAIT) return;   /* the launcher is behind: the next frame's will do */
    put32(file + 0x0C, sequence + 1);
    char line[64];
    snprintf(line, sizeof line, "live part=%s seq=%u", whole ? "all" : "head", sequence + 1);
    if (!colo_launcher_send(line, file, whole ? file_size : HEAD)) { sent = 0; return; }
    sequence++;
    sent_head = head;
    if (whole) { sent_body = body; sent = 1; }
    static int logged;
    if (!logged++ || colo_st_test("log")) colo_log("shadowtrade: live %u (%s): state %u, %u bytes\n", sequence, whole ? "all" : "head", (file[0x10] << 24 | file[0x11] << 16 | file[0x12] << 8 | file[0x13]), whole ? file_size : HEAD);
}

void colo_st_forget(void)
{
    free(file);
    file = NULL;
    file_cap = file_size = skip_at = skip_size = 0;
    sent = 0;
}

u32 colo_st_last_id(void) { return last_id; }
int colo_st_busy(void) { return busy != 0; }
void colo_st_set_busy(int b) { busy = b != 0; }

u32 colo_st_frame(void) { return ++frames; }
void colo_st_field_ran(void) { field_frame = frames; }
int colo_st_field_recent(void) { return frames - field_frame <= 2; }

/* ---- a command ---- */

static int hexval(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

static int hex_bytes(const char* s, size_t len, u8* out, size_t want)
{
    if (len != want * 2) return 0;
    for (size_t i = 0; i < want; i++) {
        int a = hexval(s[2 * i]), b = hexval(s[2 * i + 1]);
        if (a < 0 || b < 0) return 0;
        out[i] = (u8)(a << 4 | b);
    }
    return 1;
}

static int hex_word(const char* s, u32* out)
{
    char* end;
    if (!*s) return 0;
    unsigned long long v = strtoull(s, &end, 16);
    if (*end || v > 0xFFFFFFFFull) return 0;
    *out = (u32)v;
    return 1;
}

static int dec_word(const char* s, u32* out)
{
    char* end;
    if (!*s) return 0;
    unsigned long v = strtoul(s, &end, 10);
    if (*end || v > 0xFFFF) return 0;
    *out = (u32)v;
    return 1;
}

static void bad(StCommand* c, const char* why) { c->kind = ST_BAD; snprintf(c->why, sizeof c->why, "%s", why); }

int colo_st_read_command(StCommand* c, u32 pokemon_size, int game_xd)
{
    if (!colo_st_enabled() || !pending_size) return 0;
    if (!colo_launcher_linked() || colo_launcher_link_number() != pending_link) {   /* the launcher has gone: nobody would hear how it went */
        colo_log("shadowtrade: the link closed: a command not started is let go\n");
        pending_size = 0;
        return 0;
    }
    char buf[sizeof pending];
    size_t n = strlen(pending);
    memcpy(buf, pending, n + 1);
    pending_size = 0;
    memset(c, 0, sizeof *c);
    snprintf(c->id_hex, sizeof c->id_hex, "0000000000000000");
    if (n >= sizeof buf - 1) { bad(c, "too long"); return 1; }
    int have_id = 0;
    for (char *line = buf, *next; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\r' || line[len - 1] == ' ')) line[--len] = 0;
        if (!len) continue;
        if (!strncmp(line, "show ", 5)) {   /* arrive: what to show, kept as it is (names may have spaces) */
            const size_t have = strlen(c->show);
            snprintf(c->show + have, sizeof c->show - have, "%s\n", line + 5);
            continue;
        }
        char* words[8];
        int nw = 0;
        for (char* w = strtok(line, " "); w && nw < 8; w = strtok(NULL, " ")) words[nw++] = w;
        if (!strcmp(words[0], "id")) {
            if (nw != 2 || strlen(words[1]) != 16) { bad(c, "id"); continue; }
            u8 b[8];
            if (!hex_bytes(words[1], 16, b, 8)) { bad(c, "id"); continue; }
            c->id = 0;
            for (int i = 0; i < 8; i++) c->id = c->id << 8 | b[i];
            for (int i = 0; i < 16; i++) c->id_hex[i] = (char)(words[1][i] | 0x20);
            have_id = 1;
        } else if ((!strcmp(words[0], "take") || !strcmp(words[0], "trade-take") || !strcmp(words[0], "evolve")) && c->kind == ST_NONE) {
            /* (the same words: where it is, and who it is) */
            if (nw != 7) { bad(c, words[0]); continue; }
            c->kind = !strcmp(words[0], "take") ? ST_TAKE : !strcmp(words[0], "evolve") ? ST_EVOLVE : ST_TRADE_TAKE;
            if (!strcmp(words[1], "party")) c->box_area = 0;
            else if (!strcmp(words[1], "box")) c->box_area = 1;
            else { bad(c, "area"); continue; }
            if (!dec_word(words[2], &c->box) || !dec_word(words[3], &c->slot) || !hex_word(words[4], &c->species) ||
                !hex_word(words[5], &c->rnd) || !hex_word(words[6], &c->trainer)) bad(c, "take");
        } else if (!strcmp(words[0], "arrive") && c->kind == ST_NONE) {   /* where it is, who it is, and 1 to evolve it */
            if (nw != 8) { bad(c, "arrive"); continue; }
            c->kind = ST_ARRIVE;
            if (!strcmp(words[1], "party")) c->box_area = 0;
            else if (!strcmp(words[1], "box")) c->box_area = 1;
            else { bad(c, "area"); continue; }
            if (!dec_word(words[2], &c->box) || !dec_word(words[3], &c->slot) || !hex_word(words[4], &c->species) ||
                !hex_word(words[5], &c->rnd) || !hex_word(words[6], &c->trainer)) { bad(c, "arrive"); continue; }
            c->evolve = !strcmp(words[7], "1");
        } else if (!strcmp(words[0], "partner")) {   /* evolve, arrive: the species it was traded for (hello's trade-partner.1) */
            if (nw != 2 || !hex_word(words[1], &c->partner) || c->partner > 0xFFFF) { bad(c, "partner"); continue; }
        } else if (!strcmp(words[0], "return") && c->kind == ST_NONE) {   /* a cancelled trade: the save's own Shadow back */
            c->kind = ST_RETURN;
            if (nw != 2 || !hex_bytes(words[1], strlen(words[1]), c->pokemon, pokemon_size)) { bad(c, "return"); continue; }
            c->pokemon_size = pokemon_size;
        } else if (!strcmp(words[0], "trade-give") && c->kind == ST_NONE) {   /* a Pokemon not a Shadow, as this game has it */
            c->kind = ST_TRADE_GIVE;
            if (nw != 2 || !hex_bytes(words[1], strlen(words[1]), c->pokemon, pokemon_size)) { bad(c, "trade-give"); continue; }
            c->pokemon_size = pokemon_size;
        } else if (!strcmp(words[0], "give") && c->kind == ST_NONE) {
            c->kind = ST_GIVE;
            if ((nw != 2 && nw != 4) || !hex_bytes(words[1], strlen(words[1]), c->pokemon, pokemon_size)) { bad(c, "give"); continue; }
            c->pokemon_size = pokemon_size;
            if (nw == 4) {
                if (!game_xd || strcmp(words[2], "record") || !hex_bytes(words[3], strlen(words[3]), c->record, 0x48)) { bad(c, "record"); continue; }
                c->has_record = 1;
            }
        } else if (c->kind != ST_BAD) {
            bad(c, "unknown line");
        }
    }
    if (!have_id && c->kind != ST_BAD) bad(c, "no id");
    if (c->kind == ST_NONE) bad(c, "no command");
    if (have_id && done_any && c->id == done_id) {   /* done already: the launcher has its result, or will again */
        colo_st_finish(c, last_result);
        return 0;
    }
    snprintf(running_id, sizeof running_id, "%s", c->id_hex);
    return 1;
}

void colo_st_finish(const StCommand* c, const char* result)
{
    char text[2048];
    snprintf(text, sizeof text, "id %s\n%s\n", c->id_hex, result);
    if (result != last_result) snprintf(last_result, sizeof last_result, "%s", result);
    if (!colo_launcher_send("result", text, (u32)strlen(text))) colo_log("shadowtrade: no link to send the result on\n");
    running_id[0] = 0;
    done_id = c->id;
    done_any = 1;
    last_id = (u32)c->id;
    colo_log("shadowtrade: command %s: %.60s\n", c->id_hex, result);
}

/* ---- entries past the save's own tables (SPEC.md v2, phase 2): a sidecar beside the save ----
 * Each game keeps SIDE_MAX more entries, ids SIDE_FIRST and up, in memory (colo_low_alloc, so game code can read them)
 * and in <save>.shadows beside the save file. The save names its entries by a stamp (its game's half puts it in the
 * save) holding a hash of them; the file keeps the entries of the last SIDE_SLOTS different saves, each with its hash,
 * so whichever copy of the save the game loads finds its own (as host/pcboxes.c keeps boxes 4 to 32). A slot is a
 * 0x20-byte head (magic CSSE, version 1, generation, entry size, entries, hash u64, check) and that many entries; an
 * entry all zero is free. Written before every card write, loaded after a load. */
#define SIDE_MAGIC 0x43535345u   /* CSSE */
#define SIDE_SLOTS 6
static gptr side;
static u32 side_size, side_max;

extern void colo_card_path(const char* name, const char* ext, char* out, size_t n);
static u32 get32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }

gptr colo_st_side(u32 entry_size, u32 max)
{
    if (!side && entry_size && max) {
        side = colo_low_alloc(entry_size * max);
        if (side) { memset(G(side), 0, entry_size * max); side_size = entry_size; side_max = max; }
    }
    return side;
}

u32 colo_st_side_used(void)
{
    u32 n = side_max;
    while (n && !hash_bytes(0, G(side + (n - 1) * side_size), side_size)) n--;   /* (hash of zeros is 0) */
    return side ? n : 0;
}

void colo_st_side_clear(void) { if (side) memset(G(side), 0, side_size * side_max); }

static u32 side_check(const u8* h) { u32 c = 0x811C9DC5u; for (int i = 0; i < 28; i++) c = (c ^ h[i]) * 0x01000193u; return c; }

/* the entries' hash (0: none in use), and the file has them */
u64 colo_st_side_store(const char* save_name)
{
    const u32 used = side ? colo_st_side_used() : 0;
    if (!used) return 0;
    const u32 bytes = used * side_size;
    u64 h = hash_bytes(0x9E3779B97F4A7C15ull, G(side), bytes) | 1;
    char p[700];
    colo_card_path(save_name, "shadows", p, sizeof p);
    FILE* f = fopen(p, "r+b");
    if (!f) f = fopen(p, "w+b");
    if (!f) { colo_log("shadowtrade: can't write %s\n", p); return h; }
    u8 head[0x20];
    long at = 0, pos[SIDE_SLOTS]; int n = 0, oldest = -1; u32 newest = 0, oldest_gen = 0;
    while (n < SIDE_SLOTS && !fseek(f, at, SEEK_SET) && fread(head, 1, sizeof head, f) == sizeof head && get32(head) == SIDE_MAGIC &&
           get32(head + 28) == side_check(head)) {
        const u32 gen = get32(head + 8), size = get32(head + 12) * get32(head + 16);
        const u64 hh = (u64)get32(head + 20) << 32 | get32(head + 24);
        if (hh == h) { fclose(f); return h; }   /* kept already */
        pos[n] = at;
        if (gen > newest) newest = gen;
        if (oldest < 0 || gen < oldest_gen) { oldest = n; oldest_gen = gen; }
        n++;
        at += (long)sizeof head + (long)size;
    }
    /* a new slot at the end while there's room, else the file is written again without the oldest */
    u8* keep = NULL; long keep_n = 0;
    if (n >= SIDE_SLOTS) {
        fseek(f, 0, SEEK_END);
        const long total = ftell(f);
        keep = malloc((size_t)total);
        if (keep && !fseek(f, 0, SEEK_SET) && fread(keep, 1, (size_t)total, f) == (size_t)total) {
            const long skip_from = pos[oldest], skip_to = oldest + 1 < n ? pos[oldest + 1] : at;
            memmove(keep + skip_from, keep + skip_to, (size_t)(total - skip_to));
            keep_n = total - (skip_to - skip_from);
        }
        fclose(f);
        f = fopen(p, "wb");
        if (!f) { free(keep); return h; }
        if (keep_n) fwrite(keep, 1, (size_t)keep_n, f);
        free(keep);
        at = keep_n;
    }
    memset(head, 0, sizeof head);
    put32(head, SIDE_MAGIC); put32(head + 4, 1); put32(head + 8, newest + 1); put32(head + 12, side_size); put32(head + 16, used);
    put32(head + 20, (u32)(h >> 32)); put32(head + 24, (u32)h); put32(head + 28, side_check(head));
    int ok = !fseek(f, at + (long)sizeof head, SEEK_SET) && fwrite(G(side), 1, bytes, f) == bytes;   /* the entries, then their head */
    if (ok) ok = !fflush(f) && !fseek(f, at, SEEK_SET) && fwrite(head, 1, sizeof head, f) == sizeof head;
    if (fclose(f) || !ok) colo_log("shadowtrade: writing %s failed\n", p);
    return h;
}

/* host/autosave.c: the entries as a file of their own in *out (NULL: none in use), and their hash. 0: no memory for it */
int colo_st_side_entry(u8** out, u32* size, u64* hash)
{
    const u32 used = side ? colo_st_side_used() : 0, bytes = used * side_size;
    *out = NULL;
    *size = 0x20 + bytes;
    *hash = 0;
    if (!used) return 1;
    u8* f = calloc(1, *size);
    if (!f) return 0;
    *hash = hash_bytes(0x9E3779B97F4A7C15ull, G(side), bytes) | 1;
    put32(f, SIDE_MAGIC); put32(f + 4, 1); put32(f + 8, 1); put32(f + 12, side_size); put32(f + 16, used);
    put32(f + 20, (u32)(*hash >> 32)); put32(f + 24, (u32)*hash); put32(f + 28, side_check(f));
    memcpy(f + 0x20, G(side), bytes);
    *out = f;
    return 1;
}

/* a save was loaded: its entries (hash 0: none), 0 when the file doesn't have them */
int colo_st_side_load(const char* save_name, u64 h)
{
    if (!side) return 0;
    colo_st_side_clear();
    if (!h) return 1;
    char p[700];
    colo_card_path(save_name, "shadows", p, sizeof p);
    FILE* f = fopen(p, "rb");
    if (!f) { colo_log("shadowtrade: this save's entries are not in %s\n", p); return 0; }
    u8 head[0x20]; long at = 0; int found = 0;
    for (int n = 0; n < SIDE_SLOTS && !found && !fseek(f, at, SEEK_SET) && fread(head, 1, sizeof head, f) == sizeof head &&
                    get32(head) == SIDE_MAGIC && get32(head + 28) == side_check(head); n++) {
        const u32 count = get32(head + 16), size = get32(head + 12) * count;
        if (((u64)get32(head + 20) << 32 | get32(head + 24)) == h && get32(head + 12) == side_size && count <= side_max)
            found = fread(G(side), 1, size, f) == size && (hash_bytes(0x9E3779B97F4A7C15ull, G(side), size) | 1) == h;
        at += (long)sizeof head + (long)size;
    }
    fclose(f);
    if (!found) { colo_st_side_clear(); colo_log("shadowtrade: this save's entries are not in %s\n", p); }
    else colo_log("shadowtrade: entries past the save's tables loaded\n");
    return found;
}
