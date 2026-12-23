/* XD: Pokemon packs' own cries (the launcher's CRYS chunk, host/packcries.c has its format), as XD plays its own.
 *
 * Colosseum plays a cry as a MusyX sound effect whose sample host/packcries.c swaps. XD streams them instead: a cry's
 * row of GSsnd's sound table (snd_data: 12 bytes, flags in the third byte, its file at +6) is a stream, whose file is a
 * row of snd_file ({archive, header entry, data entry}) in stm_se_nakigoe_archive.fsys. Its header entry ("I_SF", 0xC0
 * bytes) has the rate, sample count, two channels, the 0x8000-byte interleave, the start and end nibble addresses, and
 * each channel's DSP-ADPCM coefficients and first predictor/scale (at 0x40 and 0x80); its data entry is the two
 * channels' ADPCM in alternating blocks of 0x8000 bytes. _sndPlaySTREAM reads them with GSfsysReadStreamingEX.
 *
 * So each cry here is the same: its PCM encoded as DSP-ADPCM (both channels alike), an archive of our own with every
 * cry's two entries (stm_pack_cries.fsys, handle ARCHIVE, added to the disc's file table here and to GSfsys.toc by
 * host/xd/packs.c), a row of snd_file after retail's in a bigger copy, and a row of snd_data after retail's in a bigger
 * copy: its base's cry row with our file. The species row's voice is that row (host/xd/packs.c's make_species_row).
 * Everything but the samples is the base's cry's: its volume, reverb and how the game plays it. */
#include "../colo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    SOUND_ROW = 12, SR_FLAGS = 2, SR_FILE = 6, SR_WORK = 8, FLAG_RUNNING = 0x0C, FLAG_STREAM = 0x40,   /* open, paused */
    FILE_ROW = 12, ARCHIVE = 0xEFF, MAX_CRIES = 0x400, LONGEST = 48000 * 4,
    T_HEAD = 0x14, T_DATA = 0x15, HEAD_N = 0xC0, BLOCK = 0x8000, RECORD = 0x70
};
#define SOUND_TABLE 0x804E8A24u   /* snd_data */
#define SOUND_COUNT 0x804E8A20u   /* snd_data_number */
#define SOUND_SLOTS 0x804EB518u   /* GSsnd's _maxSoundID: its copy of the count, what its loops over the table run to */
#define FILE_TABLE 0x804E8844u    /* snd_file */
#define FILE_COUNT 0x804E8840u    /* snd_file_number */
#define HEAD_ID(k) ((0x7000u + 2 * (k)) << 16 | 0x2800u)   /* (ids past the disc's own) */
#define DATA_ID(k) ((0x7001u + 2 * (k)) << 16 | 0x2A00u)

typedef struct { u16 species, form; u32 rate, n; const u8* pcm; } Cry;
static Cry* cries;
static u32 ncries;
static int added;                                 /* the archive is on the disc */
static u32 toc_size;                              /* its table of contents' bytes */
static gptr sounds_copy, sounds_count; static u32 retail_sounds;
static gptr files_copy, files_count; static u32 retail_files;

static void put16(u8* p, u16 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static void put32(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u32 align32(u32 v) { return (v + 31) & ~31u; }

/* ---- DSP-ADPCM ---- */

/* Eight predictors (pairs of 4.11 coefficients), from one of XD's own cries' headers: each frame of 14 samples takes the
 * pair and scale that come closest, decoded as the DSP decodes them */
static const s16 COEFS[16] = { 2042, -1032, 3206, -1552, 2535, -778, 3399, -1484, 2580, -1045, 3443, -1619, 2813, -911, 3513, -1523 };

static int frame_error(const s16* x, int n, int pred, int scale, s32 h1, s32 h2, u8* nib, s32* oh1, s32* oh2)
{
    s32 c1 = COEFS[pred * 2], c2 = COEFS[pred * 2 + 1];
    long long err = 0;
    for (int i = 0; i < 14; i++) {
        s32 want = i < n ? x[i] : 0;
        s32 predicted = (c1 * h1 + c2 * h2 + 1024) >> 11;
        s32 diff = want - predicted;
        s32 q = diff >= 0 ? (diff + (1 << scale >> 1)) >> scale : -((-diff + (1 << scale >> 1)) >> scale);
        if (q > 7) q = 7;
        if (q < -8) q = -8;
        s32 out = ((q << scale << 11) + 1024 + c1 * h1 + c2 * h2) >> 11;
        if (out > 32767) out = 32767;
        if (out < -32768) out = -32768;
        nib[i] = (u8)(q & 15);
        h2 = h1; h1 = out;
        if (i < n) err += (long long)(want - out) * (want - out);
    }
    *oh1 = h1; *oh2 = h2;
    return err > 0x7FFFFFFF ? 0x7FFFFFFF : (int)err;
}

/* n samples (big-endian PCM16) as DSP-ADPCM frames into out (8 bytes each); the first frame's predictor/scale */
static u8 encode(const u8* pcm, u32 n, u8* out)
{
    s32 h1 = 0, h2 = 0;
    u8 first = 0;
    for (u32 at = 0, f = 0; at < n; at += 14, f++) {
        s16 x[14];
        int m = n - at < 14 ? (int)(n - at) : 14;
        for (int i = 0; i < m; i++) x[i] = (s16)(pcm[(at + i) * 2] << 8 | pcm[(at + i) * 2 + 1]);
        int best = -1, best_p = 0, best_s = 0;
        u8 nib[14], best_nib[14];
        s32 b1 = 0, b2 = 0;
        for (int p = 0; p < 8; p++) for (int s = 0; s < 12; s++) {
            s32 o1, o2;
            int e = frame_error(x, m, p, s, h1, h2, nib, &o1, &o2);
            if (best < 0 || e < best) { best = e; best_p = p; best_s = s; memcpy(best_nib, nib, 14); b1 = o1; b2 = o2; }
        }
        u8* fr = out + f * 8;
        fr[0] = (u8)(best_p << 4 | best_s);
        for (int i = 0; i < 7; i++) fr[1 + i] = (u8)(best_nib[i * 2] << 4 | best_nib[i * 2 + 1]);
        if (!f) first = fr[0];
        h1 = b1; h2 = b2;
    }
    return first;
}

/* ---- the chunk, and the archive ---- */

void colo_xd_cries_load(const u8* d, u32 n)
{
    extern u32 colo_xd_species(u32 species);
    if (n < 4) return;
    u32 count = be32(d), at = 4;
    if (count > MAX_CRIES) count = MAX_CRIES;
    cries = calloc(count ? count : 1, sizeof *cries);
    for (u32 i = 0; i < count; i++) {
        if (at + 12 > n) break;
        Cry* c = &cries[ncries];
        c->species = (u16)colo_xd_species((u32)(d[at] << 8 | d[at + 1]));
        c->form = (u16)(d[at + 2] << 8 | d[at + 3]);
        c->rate = be32(d + at + 4); c->n = be32(d + at + 8);
        at += 12;
        if (c->n > (n - at) / 2) break;
        c->pcm = d + at;
        at = (at + c->n * 2 + 3) & ~3u;
        if (!c->n || !c->rate || c->rate > 48000) continue;
        if (c->n > LONGEST) c->n = LONGEST;
        ncries++;
    }
    if (ncries) colo_log("pokemon packs: %u cries\n", ncries);
}

/* A cry's two entries: the I_SF header, and the data (each channel's ADPCM in blocks of BLOCK, alternating) */
static u8* stream_of(const Cry* c, u8* head, u32* data_n)
{
    u32 frames = (c->n + 13) / 14, bytes = frames * 8, blocks = (bytes + BLOCK - 1) / BLOCK;
    u8* adpcm = calloc(1, blocks * BLOCK);
    u8* data = calloc(1, blocks * BLOCK * 2);
    if (!adpcm || !data) { free(adpcm); free(data); return NULL; }
    u8 ps = encode(c->pcm, c->n, adpcm);
    for (u32 b = 0; b < blocks; b++) for (int ch = 0; ch < 2; ch++) memcpy(data + (b * 2 + ch) * BLOCK, adpcm + b * BLOCK, BLOCK);
    free(adpcm);
    u32 nibbles = frames * 16;
    memset(head, 0, HEAD_N);
    memcpy(head, "I_SF", 4); put32(head + 4, 0x20040109); put32(head + 8, c->rate); put32(head + 0xC, c->n);
    put32(head + 0x10, nibbles); put32(head + 0x14, 2); put32(head + 0x18, BLOCK);
    put32(head + 0x20, 2); put32(head + 0x24, nibbles - 1); put32(head + 0x28, nibbles - 1);
    for (int ch = 0; ch < 2; ch++) {
        u8* h = head + 0x40 + ch * 0x40;
        for (int k = 0; k < 16; k++) put16(h + k * 2, (u16)COEFS[k]);
        put16(h + 0x22, ps); put16(h + 0x28, ps);
    }
    *data_n = blocks * BLOCK * 2;
    return data;
}

/* At the disc's opening (host/xd/packs.c's colo_pokemon_packs_init): the archive of every cry, laid out as XD's own */
void colo_xd_cries_init(void)
{
    if (!ncries || added) return;
    u32 entries = ncries * 2, list = 0x60, names = (list + entries * 4 + 15) & ~15u, records = (names + entries * 16 + 15) & ~15u;
    u32 toc = align32(records + entries * RECORD), size = toc;
    u8** blobs = calloc(entries, sizeof *blobs);
    u32* blob_n = calloc(entries, sizeof *blob_n);
    for (u32 k = 0; k < ncries; k++) {
        blobs[k * 2] = malloc(HEAD_N); blob_n[k * 2] = HEAD_N;
        blobs[k * 2 + 1] = stream_of(&cries[k], blobs[k * 2], &blob_n[k * 2 + 1]);
        if (!blobs[k * 2 + 1]) blob_n[k * 2 + 1] = 0;
        size = align32(size) + HEAD_N; size = align32(size) + blob_n[k * 2 + 1];
    }
    u32 n = align32(size) + 0x20;
    u8* f = calloc(1, n);
    memcpy(f, "FSYS", 4); put32(f + 4, 0x201); put32(f + 8, ARCHIVE); put32(f + 0xC, entries);
    put32(f + 0x10, 0x80000000u); put32(f + 0x14, 3); put32(f + 0x18, 0x40); put32(f + 0x1C, toc); put32(f + 0x20, n);
    put32(f + 0x40, list); put32(f + 0x44, names); put32(f + 0x48, toc);
    u32 at = toc;
    for (u32 e = 0; e < entries; e++) {
        u8* r = f + records + e * RECORD;
        at = align32(at);
        put32(f + list + e * 4, records + e * RECORD);
        snprintf((char*)f + names + e * 16, 16, "cry%u_%s", e / 2, e & 1 ? "data" : "head");
        put32(r, e & 1 ? DATA_ID(e / 2) : HEAD_ID(e / 2)); put32(r + 4, at); put32(r + 8, blob_n[e]); put32(r + 0x14, blob_n[e]);
        put32(r + 0x20, e & 1 ? T_DATA : T_HEAD); put32(r + 0x24, names + e * 16);
        if (blob_n[e]) memcpy(f + at, blobs[e], blob_n[e]);
        at += blob_n[e];
        free(blobs[e]);
    }
    free(blobs); free(blob_n);
    memcpy(f + n - 4, "FSYS", 4);
    if (colo_disc_add_file("stm_pack_cries.fsys", f, n) >= 0) { added = 1; toc_size = toc; colo_log("pokemon packs: %u cries streamed as XD's (%u KB)\n", ncries, n >> 10); }
    else free(f);
}

/* Its table of contents' size, which XD's file loader reads whole into its heap (host/xd/packs.c's
 * colo_xd_fsys_heap_extra), or 0 */
u32 colo_xd_cries_toc(void) { return added ? toc_size : 0; }

/* The archive's handle for GSfsys.toc, or 0 */
u32 colo_xd_cries_archive(void) { return added ? ARCHIVE : 0; }

/* ARAM past the game's 16 MiB (host/sdk.c): XD's cries stream, so none */
u32 colo_pack_cries_aram(void) { return 0; }

/* ---- the tables ---- */

static int cry_of(u32 species, u32 form)
{
    for (u32 i = 0; i < ncries; i++) if (cries[i].species == species && cries[i].form == form) return (int)i;
    return -1;
}

/* A species' voice: our row of the sound table, or 0 */
u16 colo_pack_form_voice(u32 species, u32 form)
{
    int k = cry_of(species, form);
    if (k < 0 || !added || !sounds_copy || rd32(SOUND_TABLE) != sounds_copy) return 0;
    u32 id = retail_sounds + (u32)k;
    return rd8(sounds_copy + id * SOUND_ROW + SR_FLAGS) & FLAG_STREAM ? (u16)id : 0;
}

/* A table common_rel publishes through a pointer and a pointer to its count, copied with `extra` rows of ours: retail's
 * count, or 0 when it is ours already (or not the table it was) */
static u32 grow(gptr table_at, gptr count_at, u32 row, u32 extra, gptr* copy, gptr* copy_count, u32* from)
{
    gptr table = rd32(table_at), count_p = rd32(count_at);
    if (!table || !count_p || table == *copy) return 0;
    u32 count = rd32(count_p);
    if (*copy && count != *from) return 0;
    if (!*copy) { *from = count; *copy = colo_low_alloc((count + extra) * row + 4); *copy_count = *copy + (count + extra) * row; }
    memset(G(*copy), 0, (count + extra) * row);
    memcpy(G(*copy), G(table), count * row);
    wr32(*copy_count, count + extra);
    wr32(table_at, *copy); wr32(count_at, *copy_count);
    return count;
}

/* each frame (host/xd/packs.c): the file and sound tables copied with our rows; voice_of(species) is the voice its
 * base has in XD, whose row ours copies */
void colo_xd_cries_sync(u16 (*voice_of)(u32 species))
{
    if (!ncries || !added) return;
    if (grow(FILE_TABLE, FILE_COUNT, FILE_ROW, ncries, &files_copy, &files_count, &retail_files))
        for (u32 k = 0; k < ncries; k++) {
            gptr row = files_copy + (retail_files + k) * FILE_ROW;
            wr32(row, ARCHIVE); wr32(row + 4, HEAD_ID(k)); wr32(row + 8, DATA_ID(k));
        }
    if (!files_copy || rd32(FILE_TABLE) != files_copy) return;
    gptr table = rd32(SOUND_TABLE);
    u32 had = table && table != sounds_copy && rd32(SOUND_COUNT) ? rd32(rd32(SOUND_COUNT)) : 0;
    if (!grow(SOUND_TABLE, SOUND_COUNT, SOUND_ROW, ncries, &sounds_copy, &sounds_count, &retail_sounds)) {
        /* GSsnd copies the count once; if it did so from retail's table, it's raised to ours */
        if (sounds_copy && rd32(SOUND_TABLE) == sounds_copy && rd32(SOUND_SLOTS) == retail_sounds) wr32(SOUND_SLOTS, retail_sounds + ncries);
        return;
    }
    for (u32 k = 0; k < ncries; k++) {
        u16 base = voice_of(cries[k].species);
        gptr row = sounds_copy + (retail_sounds + k) * SOUND_ROW;
        if (!base || base >= retail_sounds || !(rd8(table + base * SOUND_ROW + SR_FLAGS) & FLAG_STREAM)) continue;   /* (empty: nothing plays) */
        memcpy(G(row), G(table + base * SOUND_ROW), SOUND_ROW);
        wr8(row + SR_FLAGS, rd8(row + SR_FLAGS) & ~FLAG_RUNNING);
        wr32(row + SR_WORK, 0);
        wr16(row + SR_FILE, (u16)(retail_files + k));
    }
    if (rd32(SOUND_SLOTS) == had) wr32(SOUND_SLOTS, retail_sounds + ncries);
    colo_log("pokemon packs: the sound table has %u sounds, its file table %u\n", retail_sounds + ncries, retail_files + ncries);
}
