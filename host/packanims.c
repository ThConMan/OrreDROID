/* A pack Pokemon's model (Colosseum's .pkx, as the launcher gives it, in both games) with its material and texture
 * tracks made to play as the game's animations need them.
 *
 * A Pokemon's eyes and mouth are a texture slid over an atlas of frames: each animation set slides it (its material
 * animation joint's texture tracks), and the game plays the set the body plays (GSmodelLinkTexAnimToAnim). A track
 * keeps what it last wrote until the next writes, so an idle that holds the eyes open must say so, or a face stays as
 * the move before it left it. The add-on writes a channel that holds one value all through an action as a single key,
 * and HSD never writes a track of one key: FObjLoadData sets op_intrp, which FObjUpdateAnim goes by, only when it loads
 * a second key, and with none left it returns before (state 6 with op_intrp still none). The launcher's Pokedex reads
 * the key as it is, so the face looks right there and not in the game. Battle Revolution's models (tools/pbr2pkx) give
 * every texture track two keys, and their texture tracks end where the set's joints do.
 *
 * So each material and texture track of one key gets a second, the same, one frame later (a hold), and a set's
 * material and texture tracks that end before its joints end with them (the add-on ends a track at its last key: a
 * hold at frame 0 ends at 0). The new keys go after the archive's data, before its relocation table, which the
 * header's sizes say where to find; every pointer stays where it was. Retail's models and Battle Revolution's don't
 * come here changed.
 *
 * A move's sequence names a slot of its user's model to play (WazaSequence +0x13), and some Pokemon have their own
 * sequence for a move that plays a slot of their own (XD's pokemon_waza_wzx_data: Pichu's Tail Whip plays its slot 14).
 * A model with fewer slots than the sequence names plays the game's stand-in (XD's WazaSequence::LoadData,
 * Colosseum's fn_801DC5F0): slot 0 for 11, slot 1 for 12 to 15. A pack model has all 17, and Battle Revolution's leave
 * 11, 14 and 16 empty (tools/pbr2pkx: PBR has nothing for them), so the stand-in never came and an empty slot played
 * the idle, which never ends: the sequence waited for it and the battle stopped there. An empty slot 11 to 15 is the
 * stand-in's slot here, as the game would play it for a model without it. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void put32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static f32 bef(const u8* p) { u32 u = be32(p); f32 f; memcpy(&f, &u, 4); return f; }
static void putf(u8* p, f32 f) { u32 u; memcpy(&u, &f, 4); put32(p, u); }

enum { PKX_HEAD = 0x40, DAT_HEAD = 0x20, MAX_DEPTH = 64, MAX_LIST = 256 };
/* keyframe opcodes (HSD_A_OP_*): which carry a value, a slope and a wait */
enum { OP_CON = 1, OP_LIN, OP_SPL0, OP_SPL, OP_SLP, OP_KEY };

typedef struct {
    u8* d;          /* the archive's data block */
    u32 n;          /* its size */
    u8* add;        /* new keys */
    u32 add_n, add_cap;
    u32 holds, ends;
} Dat;

/* an offset in the data block with room for n bytes, or 0 */
static int ok(const Dat* t, u32 at, u32 n) { return at && at <= t->n && n <= t->n - at; }

static u32 value_size(u8 frac)
{
    switch (frac & 0xE0) {
    case 0x00: return 4;              /* float */
    case 0x20: case 0x40: return 2;   /* s16, u16 */
    default: return 1;                /* s8, u8 */
    }
}

/* FObjDesc: +0 next, +4 length, +8 start frame, +0xC type, +0xD value format, +0xE slope format, +0x10 data. A track
 * of one key: one pack (opcode, count 0), a value (and a slope for SPL), a wait. It becomes two keys: the key with a
 * wait of 1, then the key again with a wait of 0. */
static void hold_track(Dat* t, u32 f)
{
    if (!ok(t, f, 0x14)) return;
    u32 len = be32(t->d + f + 4), ad = be32(t->d + f + 0x10);
    if (!ok(t, ad, len) || len < 2) return;
    const u8* k = t->d + ad;
    u8 op = k[0] & 0xF;
    if (k[0] & 0xF0) return;   /* (a count past one key, or more pack bytes) */
    if (op < OP_CON || op > OP_SPL) return;
    u32 vs = value_size(t->d[f + 0xD]), body = vs + (op == OP_SPL ? value_size(t->d[f + 0xE]) : 0);
    if (len != 1 + body + 1 || k[1 + body] != 0) return;   /* (one key, then a wait of 0) */
    u32 need = 1 + (body + 1) * 2, at = (t->add_n + 3) & ~3u;
    if (at + need > t->add_cap) {
        u32 cap = (at + need) * 2 + 64;
        u8* grown = realloc(t->add, cap);
        if (!grown) return;
        t->add = grown; t->add_cap = cap;
    }
    memset(t->add + t->add_n, 0, at - t->add_n);
    u8* w = t->add + at;
    w[0] = (u8)(op | 0x10);   /* (count 1: two keys) */
    memcpy(w + 1, k + 1, body); w[1 + body] = 1;
    memcpy(w + 2 + body, k + 1, body); w[2 + 2 * body] = 0;
    put32(t->d + f + 4, need);
    put32(t->d + f + 0x10, t->n + at);   /* (the new keys follow the data block) */
    t->add_n = at + need;
    t->holds++;
}

/* AObjDesc: +0 flags, +4 end frame, +8 its tracks */
static void hold_aobj(Dat* t, u32 a, f32 end)
{
    if (!ok(t, a, 0x10)) return;
    if (end > 0 && bef(t->d + a + 4) < end) { putf(t->d + a + 4, end); t->ends++; }
    u32 f = be32(t->d + a + 8);
    for (int i = 0; f && i < MAX_LIST; i++, f = ok(t, f, 4) ? be32(t->d + f) : 0) hold_track(t, f);
}

/* the end frame of an animation joint tree's tracks (AnimJoint: +0 child, +4 next, +8 AObjDesc) */
static f32 joint_end(const Dat* t, u32 j, int depth)
{
    f32 end = 0;
    for (int i = 0; j && i < MAX_LIST && depth < MAX_DEPTH; i++) {
        if (!ok(t, j, 0xC)) break;
        u32 a = be32(t->d + j + 8);
        if (ok(t, a, 8) && bef(t->d + a + 4) > end) end = bef(t->d + a + 4);
        f32 c = joint_end(t, be32(t->d + j), depth + 1);
        if (c > end) end = c;
        j = be32(t->d + j + 4);
    }
    return end;
}

/* MatAnimJoint: +0 child, +4 next, +8 MatAnim (+0 next, +4 AObjDesc, +8 TexAnim: +0 next, +4 id, +8 AObjDesc) */
static void hold_materials(Dat* t, u32 j, f32 end, int depth)
{
    for (int i = 0; j && i < MAX_LIST && depth < MAX_DEPTH; i++) {
        if (!ok(t, j, 0xC)) return;
        u32 m = be32(t->d + j + 8);
        for (int k = 0; m && k < MAX_LIST && ok(t, m, 0xC); k++, m = be32(t->d + m)) {
            hold_aobj(t, be32(t->d + m + 4), end);
            u32 x = be32(t->d + m + 8);
            for (int l = 0; x && l < MAX_LIST && ok(t, x, 0xC); l++, x = be32(t->d + x)) hold_aobj(t, be32(t->d + x + 8), end);
        }
        hold_materials(t, be32(t->d + j), end, depth + 1);
        j = be32(t->d + j + 4);
    }
}

/* Slots 11 to 15 that play nothing, given the stand-in's (above), in a Colosseum .pkx (the DAT and GPT1 at 32, then
 * its animation entries, 0xD0 bytes: +4 how many sub-animations, +0x8C each's type and animation, type 0 the one that
 * plays). A slot past the model's count is the game's own to stand in for. How many there are; filled when `fill`. */
enum { ENTRY = 0xD0, ENTRY_SUBS = 0x8C, FIRST_STANDIN = 11, LAST_STANDIN = 15 };
static int slot_plays(const u8* e)
{
    for (u32 k = 0, subs = be32(e + 4); k < subs && k < 8; k++)
        if (be32(e + ENTRY_SUBS + k * 8) == 0) return 1;
    return 0;
}
static int stand_in_slots(u8* pkx, u32 n, int fill)
{
    if (n < PKX_HEAD) return 0;
    u32 dat_n = be32(pkx), gpt_n = be32(pkx + 4), count = be32(pkx + 8);
    u32 meta = PKX_HEAD + ((dat_n + 31) & ~31u) + ((gpt_n + 31) & ~31u);
    if (dat_n > n || gpt_n > n || count > 64 || meta > n || count * ENTRY > n - meta) return 0;
    int found = 0;
    for (u32 i = FIRST_STANDIN; i <= LAST_STANDIN && i < count; i++) {
        u8* e = pkx + meta + i * ENTRY;
        const u8* from = pkx + meta + (i == FIRST_STANDIN ? 0 : 1) * ENTRY;
        if (slot_plays(e) || !slot_plays(from)) continue;
        found++;
        if (fill) memcpy(e, from, ENTRY);
    }
    return found;
}

/* The model with its tracks held and its empty slots stood in for (a new allocation, *out_n its size), or NULL where
 * nothing needs it or it can't be read (the caller keeps the model as it is) */
u8* colo_pack_model_hold_tracks(const u8* pkx, u32 n, u32* out_n)
{
    if (n < PKX_HEAD + DAT_HEAD) return NULL;
    u32 dat_n = be32(pkx);
    if (dat_n < DAT_HEAD || dat_n > n - PKX_HEAD) return NULL;
    const u8* dat = pkx + PKX_HEAD;
    u32 size = be32(dat), data_n = be32(dat + 4), nrel = be32(dat + 8), nroot = be32(dat + 0xC);
    if (size != dat_n || data_n > dat_n - DAT_HEAD || nrel > (dat_n - DAT_HEAD - data_n) / 4 ||
        nroot > (dat_n - DAT_HEAD - data_n - nrel * 4) / 8)
        return NULL;
    Dat t = { 0 };
    t.n = data_n;
    t.d = malloc(data_n ? data_n : 1);
    if (!t.d) return NULL;
    memcpy(t.d, dat + DAT_HEAD, data_n);
    /* the scene's root ("scene_data", else the first): +0 its model sets (ModelSet: +4 animation joints, +8 material
     * animation joints, one of each per set) */
    const u8* roots = dat + DAT_HEAD + data_n + nrel * 4;
    const u8* strings = roots + nroot * 8;
    u32 strings_n = (u32)(dat + dat_n - strings), scene = nroot ? be32(roots) : 0;
    for (u32 r = 0; r < nroot; r++) {
        u32 s = be32(roots + r * 8 + 4);
        if (s < strings_n && strings_n - s >= 11 && !memcmp(strings + s, "scene_data", 11)) { scene = be32(roots + r * 8); break; }
    }
    u32 sets = ok(&t, scene, 4) ? be32(t.d + scene) : 0;
    for (int s = 0; ok(&t, sets, 4) && s < MAX_LIST; s++, sets += 4) {
        u32 set = be32(t.d + sets);
        if (!set || !ok(&t, set, 0x10)) break;
        u32 anims = be32(t.d + set + 4), mats = be32(t.d + set + 8);
        for (int i = 0; ok(&t, mats, 4) && i < MAX_LIST; i++, mats += 4) {
            u32 mj = be32(t.d + mats);
            if (!mj) break;
            u32 aj = ok(&t, anims + 4 * (u32)i, 4) ? be32(t.d + anims + 4 * i) : 0;
            hold_materials(&t, mj, aj ? joint_end(&t, aj, 0) : 0, 0);
        }
    }
    u8* out = NULL;
    if (t.holds || t.ends) {
        u32 add = (t.add_n + 31) & ~31u, rest = PKX_HEAD + ((dat_n + 31) & ~31u);   /* (the GPT1 and the rest follow at 32) */
        u32 new_dat = dat_n + add, total = PKX_HEAD + ((new_dat + 31) & ~31u) + (rest < n ? n - rest : 0);
        out = calloc(1, total);
        if (out) {
            memcpy(out, pkx, PKX_HEAD);
            put32(out, new_dat);
            u8* nd = out + PKX_HEAD;
            memcpy(nd, dat, DAT_HEAD);
            put32(nd, new_dat); put32(nd + 4, data_n + add);
            memcpy(nd + DAT_HEAD, t.d, data_n);
            if (t.add_n) memcpy(nd + DAT_HEAD + data_n, t.add, t.add_n);
            memcpy(nd + DAT_HEAD + data_n + add, dat + DAT_HEAD + data_n, dat_n - DAT_HEAD - data_n);
            if (rest < n) memcpy(out + PKX_HEAD + ((new_dat + 31) & ~31u), pkx + rest, n - rest);
            *out_n = total;
        }
    }
    free(t.d); free(t.add);
    if (stand_in_slots(out ? out : (u8*)pkx, out ? *out_n : n, 0)) {   /* (only read, when it's the caller's) */
        if (!out && (out = malloc(n)) != NULL) { memcpy(out, pkx, n); *out_n = n; }
        if (out) stand_in_slots(out, *out_n, 1);
    }
    return out;
}
