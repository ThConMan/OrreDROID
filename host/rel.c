/* REL modules: OSLink places each module at its fixed home (tools/rels.py), so the
 * module's natively compiled code finds its globals at link-time addresses, and
 * applies its relocations as the SDK does. The header the game holds is updated to
 * describe that copy (section table, prolog/epilog/unresolved as addresses). */
#include "colo.h"

extern const struct ColoRel { const char* name; u32 id, base, size, bss, bss_size; } colo_rels[];
extern const int colo_nrels;
static gptr linked[256];   /* module id -> fixed base, while linked */

static struct ColoRel dyn[256];   /* modules the decomp does not configure: homes made on first link */
static int ndyn;
static gptr dyn_next;   /* after the decomp's modules: set on the first new module */
static const struct ColoRel* rel_by_id(u32 id) { for (int i = 0; i < colo_nrels; i++) if (colo_rels[i].id == id) return &colo_rels[i]; for (int i = 0; i < ndyn; i++) if (dyn[i].id == id) return &dyn[i]; return NULL; }
static const struct ColoRel* rel_new(u32 id, gptr module)
{
    /* size: the image up to its relocation/import tables' end (the header's furthest offset) */
    u32 size = rd32(module + 0x24);   /* relOffset: relocations come after the sections */
    u32 imp = rd32(module + 0x28) + rd32(module + 0x2C);
    if (imp > size) size = imp;
    u32 rel = rd32(module + 0x24);
    /* relocation data runs to the end of the image; bound it by scanning for R_DOLPHIN_END of the last list */
    u32 impsz = rd32(module + 0x2C), last = 0;
    for (u32 i = 0; i < impsz; i += 8) { u32 o = rd32(module + rd32(module + 0x28) + i + 4); if (o > last) last = o; }
    if (last) { u32 p = last; while (rd8(module + p + 2) != 203) p += 8; if (p + 8 > size) size = p + 8; }
    (void)rel;
    u32 bss = rd32(module + 0x20);
    if (!dyn_next) {
        dyn_next = COLO_REL_BASE;
        for (int i = 0; i < colo_nrels; i++) if (colo_rels[i].bss + colo_rels[i].bss_size > dyn_next) dyn_next = colo_rels[i].bss + colo_rels[i].bss_size;
        dyn_next = (dyn_next + 0xFFFF) & ~0xFFFFu;
    }
    struct ColoRel* r = &dyn[ndyn++];
    r->name = "(module)"; r->id = id; r->base = dyn_next; r->size = size;
    r->bss = (dyn_next + size + 63) & ~63u; r->bss_size = bss;
    dyn_next = (r->bss + bss + 0xFFF) & ~0xFFFu;
    if (dyn_next > 0x82000000u) colo_fatal("module homes exhausted");
    return r;
}

static u32 sec_addr(gptr M, u32 sec)
{
    u32 soff = rd32(M + 0x10);   /* already an absolute pointer to the converted table */
    return rd32(soff + sec * 8) & ~1u;
}

/* A module the decomp lays out is linked at a home sized for retail's file. A changed or damaged file
 * would have its relocations write somewhere else in memory, so it stops with a reason instead. */
static void bad_module(const struct ColoRel* r, const char* why)
{
    colo_fatal("%s, a part of the game's code on the disc, isn't the original game's: %s. "
               "The disc file may be modified, by a randomizer or another tool, or damaged. "
               "Choose a clean copy of your own disc.", r->name, why);
}
/* [a, a + n) is inside the module's image or its .bss */
static int in_module(const struct ColoRel* r, gptr a, u32 n)
{
    return (a >= r->base && a - r->base <= r->size && n <= r->size - (a - r->base)) ||
           (r->bss_size && a >= r->bss && a - r->bss <= r->bss_size && n <= r->bss_size - (a - r->bss));
}

static void relocate(const struct ColoRel* r, gptr M, u32 self, u32 target_id, gptr relp)
{
    gptr tgt = target_id == 0 ? 0 : target_id == self ? M : (target_id < 256 ? linked[target_id] : 0);
    if (target_id && !tgt) return;          /* that module is not linked: retail resolves it later */
    u32 cur = 0;
    for (;; relp += 8) {
        if (!in_module(r, relp, 8)) bad_module(r, "its relocations run past its end");
        u16 off = rd16(relp); u8 type = rd8(relp + 2), sec = rd8(relp + 3); u32 add = rd32(relp + 4);
        if (type == 203) break;
        if (type == 202) { cur = sec_addr(M, sec); continue; }
        cur += off;
        if (type == 201) continue;
        if (type && type <= 13 && !in_module(r, cur, type >= 3 && type <= 6 ? 2 : 4)) bad_module(r, "a relocation points outside it");
        u32 S = target_id == 0 ? add : sec_addr(tgt, sec) + add;
        switch (type) {
        case 1: wr32(cur, S); break;
        case 2: wr32(cur, (rd32(cur) & 0xFC000003) | (S & 0x03FFFFFC)); break;
        case 3: case 4: wr16(cur, (u16)S); break;
        case 5: wr16(cur, (u16)(S >> 16)); break;
        case 6: wr16(cur, (u16)((S + 0x8000) >> 16)); break;
        case 10: wr32(cur, (rd32(cur) & 0xFC000003) | ((S - cur) & 0x03FFFFFC)); break;
        case 7: case 8: case 9: wr32(cur, (rd32(cur) & 0xFFFF0003) | (S & 0xFFFC)); break;
        case 11: case 12: case 13: wr32(cur, (rd32(cur) & 0xFFFF0003) | ((S - cur) & 0xFFFC)); break;
        default: break;
        }
    }
}

int OSLink(gptr module, gptr bss)
{
    (void)bss;
    u32 id = rd32(module);
    const struct ColoRel* r = rel_by_id(id);
    if (!r) r = rel_new(id, module);
    {   /* the header's tables, before anything is copied: they must fit the image retail's file is */
        u32 nsec = rd32(module + 0xC), soff = rd32(module + 0x10), rel = rd32(module + 0x24);
        u32 imp = rd32(module + 0x28), impsz = rd32(module + 0x2C);
        if (nsec > 64 || soff > r->size || nsec * 8 > r->size - soff || rel > r->size || imp > r->size || impsz > r->size - imp ||
            rd32(module + 0x20) != r->bss_size)
            bad_module(r, "its header doesn't match the original's");
        for (u32 i = 0; i < nsec; i++) {
            u32 o = rd32(module + soff + i * 8) & ~1u, sz = rd32(module + soff + i * 8 + 4);
            if (o && (o > r->size || sz > r->size - o)) bad_module(r, "a section runs past its end");
        }
        for (u32 i = 0; i < impsz; i += 8)
            if (rd32(module + imp + i + 4) > r->size) bad_module(r, "its relocations start past its end");
    }
    gptr M = r->base;
    memcpy(G(M), G(module), r->size);
    if (r->bss_size) memset(G(r->bss), 0, r->bss_size);
    u32 nsec = rd32(M + 0xC), soff = rd32(M + 0x10);
    for (u32 i = 0; i < nsec; i++) {
        u32 o = rd32(M + soff + i * 8), s = rd32(M + soff + i * 8 + 4);
        if (o & ~1u) wr32(M + soff + i * 8, (o & 1) | (M + (o & ~1u)));
        else if (s) wr32(M + soff + i * 8, r->bss);
    }
    wr32(M + 0x10, M + soff);
    if (id < 256) linked[id] = M;
    u32 imp = rd32(M + 0x28), impsz = rd32(M + 0x2C);
    for (u32 i = 0; i < impsz; i += 8) relocate(r, M, id, rd32(M + imp + i), M + rd32(M + imp + i + 4));
    /* other linked modules' imports of this one */
    for (u32 oid = 0; oid < 256; oid++) {
        if (oid == id || !linked[oid]) continue;
        gptr OM = linked[oid];
        const struct ColoRel* orel = rel_by_id(oid);
        u32 oimp = rd32(OM + 0x28), oimpsz = rd32(OM + 0x2C);
        for (u32 i = 0; i < oimpsz; i += 8) if (rd32(OM + oimp + i) == id) relocate(orel, OM, oid, id, OM + rd32(OM + oimp + i + 4));
    }
    u8 ps = rd8(M + 0x30), es = rd8(M + 0x31), us = rd8(M + 0x32);
    u32 pa = rd32(M + 0x34) + (ps ? sec_addr(M, ps) : 0), ea = rd32(M + 0x38) + (es ? sec_addr(M, es) : 0), ua = rd32(M + 0x3C) + (us ? sec_addr(M, us) : 0);
    wr32(M + 0x34, pa); wr32(M + 0x38, ea); wr32(M + 0x3C, ua);
    /* the header the game holds now describes the copy */
    wr32(module + 0x10, M + soff);
    wr32(module + 0x34, pa); wr32(module + 0x38, ea); wr32(module + 0x3C, ua);
    colo_log("OSLink: %s (module %u) at %08x\n", r->name, id, M);
    { extern void colo_randomizer_linked(u32 module); colo_randomizer_linked(id); }
    return 1;
}
int OSLinkFixed(gptr module, gptr bss) { return OSLink(module, bss); }
int OSUnlink(gptr module)
{
    u32 id = rd32(module);
    if (id < 256) linked[id] = 0;
    colo_log("OSUnlink: module %u\n", id);
    return 1;
}
/* what the game calls: the SDK's public OSUnlink. The decomp's OSUnlink, before it, is the
 * two-argument helper that undoes one module's relocations (src/dolphin, which the port does not build). */
int fn_8009EFE4(gptr module) { return OSUnlink(module); }
void OSSetStringTable(gptr t) { (void)t; }
