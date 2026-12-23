/* Pokemon packs' own cries, a port feature: a pack Pokemon (or a later generation's, host/pokemonpacks.c) cries with a
 * sound of its own instead of its base's. The launcher sends them in the packs file's CRYS chunk:
 *   CRYS  u32 count, then each: u16 species, u16 form (0 for the species), u32 rate (Hz), u32 sample count, then that many 16-bit samples
 *         (big-endian, mono), padded to 4.
 *
 * How the game plays a cry (the decompilation): a species row's voice (+0x0E, pokemonDataBiosGetVoice) is a sound id;
 * soundStartRaw takes that row of common_rel's sound table (12 bytes: flags, MusyX group, reverb, wave index, FX id,
 * and the row's work while it plays) and starts its FX (soundStartFX, sndFXStartEx). The FX names a macro, and the
 * macro's StartSample (mcmdStartSample) takes the sample from the group's sample directory (dataGetSample).
 *
 * So each cry gets a sound id of its own: a row after retail's in a bigger copy of the sound table (common_rel publishes
 * it through a pointer and its count, as it does the species table), a copy of its base's row with the FX id
 * FX_FIRST + the cry's number. The species row's voice is that id (make_row). synthFXStart takes the base's FX for it
 * and tells colo_pack_cry_voice which voice it started, and when that voice's macro starts its sample,
 * colo_pack_cry_sample has it play ours (patches/series/71-pack-cries.patch). Everything else is the base's: the
 * macro, volume, panning, reverb and how the game stops it, and the pitch: the sample keeps the base's root key, so
 * at the base's key (every cry's is 60, its root key's too) it plays at its own rate.
 *
 * The samples are PCM16 in ARAM past the 16 MiB the game has (host/sdk.c gives ARAM colo_pack_cries_aram() more), in
 * SLOTS places taken in turn: a cry is copied there when its voice starts, so only the cries playing need room. */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

enum {
    SOUND_ROW = 12, SR_FLAGS = 0, SR_FX = 4, SR_WORK = 8,
    FLAG_RUNNING = 0x30,                 /* active and paused: the row's own state while it plays */
    FX_FIRST = 0xF000, MAX_CRIES = 0x0FFF,
    SLOTS = 8, LONGEST = 32000 * 4,      /* samples: no cry of Battle Revolution's is near 4 s at 32000 Hz */
    SLOT_BYTES = LONGEST * 2,
    SI_INFO = 0, SI_ADDR = 4, SI_EXTRA = 8, SI_OFFSET = 0xC, SI_LENGTH = 0x10, SI_LOOP = 0x14, SI_LOOP_LENGTH = 0x18,
    SI_COMP = 0x1C, PCM16 = 2
};
#define SOUND_TABLE 0x80478FACu
#define SOUND_COUNT 0x80478FA8u
#define SOUND_SLOTS 0x8047B0E8u   /* soundInit's copy of the count: what the game's loops over the table run to */

typedef struct {
    u16 species, form, base_fx;     /* base_fx: the FX of its base's row, when the table was copied */
    u32 rate, n;
    const u8* pcm;            /* in the packs file, big-endian as ARAM has it */
} Cry;

static Cry* cries;
static u32 ncries;
static gptr table_copy, count_copy;   /* the sound table's bigger copy, and its count */
static u32 retail_sounds;             /* retail's count: our rows are from there */
static struct { u32 id; int cry; } voices[256];   /* by MusyX voice: the voice id that plays a cry of ours, and which
                                                      (cry 0 is none, else the cry's number + 1) */
static u32 next_slot;

void colo_pack_cries_load(const u8* d, u32 n)
{
    if (n < 4) return;
    u32 count = (u32)d[0] << 24 | (u32)d[1] << 16 | (u32)d[2] << 8 | d[3], at = 4;
    if (count > MAX_CRIES) count = MAX_CRIES;
    cries = calloc(count ? count : 1, sizeof *cries);
    for (u32 i = 0; i < count; i++) {
        if (at + 12 > n) break;
        Cry* c = &cries[ncries];
        c->species = (u16)(d[at] << 8 | d[at + 1]);
        c->form = (u16)(d[at + 2] << 8 | d[at + 3]);
        c->rate = (u32)d[at + 4] << 24 | (u32)d[at + 5] << 16 | (u32)d[at + 6] << 8 | d[at + 7];
        c->n = (u32)d[at + 8] << 24 | (u32)d[at + 9] << 16 | (u32)d[at + 10] << 8 | d[at + 11];
        at += 12;
        if (c->n > (n - at) / 2) break;
        c->pcm = d + at;
        at = (at + c->n * 2 + 3) & ~3u;
        if (!c->n || !c->rate || c->rate > 48000) continue;
        if (c->n > LONGEST) c->n = LONGEST;   /* the rest wouldn't fit its place in ARAM */
        ncries++;
    }
    if (ncries) colo_log("pokemon packs: %u cries\n", ncries);
}

/* What ARAM needs past the game's 16 MiB: the cries' places, when there are any */
u32 colo_pack_cries_aram(void) { return ncries ? SLOTS * SLOT_BYTES : 0; }

static int cry_of(u32 species, u32 form)
{
    for (u32 i = 0; i < ncries; i++) if (cries[i].species == species && cries[i].form == form) return (int)i;
    return -1;
}

u16 colo_pack_form_voice(u32 species, u32 form)
{
    int k = cry_of(species, form);
    if (k < 0 || !table_copy || rd32(SOUND_TABLE) != table_copy || !cries[k].base_fx) return 0;
    return (u16)(retail_sounds + (u32)k);
}

/* The species' voice, a sound id of our rows, or 0 when it has no cry of its own (or the table isn't ours yet).
 * base_voice is its row's voice as the launcher wrote it: its base's. */
u16 colo_pack_cry_voice_of(u32 species, u16 base_voice)
{
    return base_voice < retail_sounds ? colo_pack_form_voice(species, 0) : 0;
}

/* Each frame, from colo_pokemon_packs_sync: the sound table copied with our rows, once common_rel has published it
 * (and again whenever it's linked again). voice_of(species) is the voice the species' row has from the launcher. */
void colo_pack_cries_sync(u16 (*voice_of)(u32 species))
{
    if (!ncries) return;
    gptr table = rd32(SOUND_TABLE), count_p = rd32(SOUND_COUNT);
    if (!table || !count_p || table == table_copy) {
        /* soundInit copies the count once; if it did so from retail's table, it's raised to ours */
        if (table && table == table_copy && rd32(SOUND_SLOTS) == retail_sounds) wr32(SOUND_SLOTS, retail_sounds + ncries);
        return;
    }
    u32 count = rd32(count_p), rows = count + ncries;
    if (table_copy && count != retail_sounds) return;   /* not the table it was */
    if (!table_copy) {
        if (count + ncries > 0xFFFF) return;
        retail_sounds = count;
        table_copy = colo_low_alloc(rows * SOUND_ROW + 4);
        count_copy = table_copy + rows * SOUND_ROW;
    }
    memset(G(table_copy), 0, rows * SOUND_ROW);
    memcpy(G(table_copy), G(table), count * SOUND_ROW);
    for (u32 k = 0; k < ncries; k++) {
        u16 base = voice_of(cries[k].species);
        gptr row = table_copy + (count + k) * SOUND_ROW;
        if (!base || base >= count) continue;   /* left empty: flags 0, nothing plays */
        memcpy(G(row), G(table + base * SOUND_ROW), SOUND_ROW);
        wr8(row + SR_FLAGS, rd8(row + SR_FLAGS) & ~FLAG_RUNNING);
        wr32(row + SR_WORK, 0);
        cries[k].base_fx = rd16(row + SR_FX);
        wr16(row + SR_FX, (u16)(FX_FIRST + k));
    }
    wr32(count_copy, rows);
    wr32(SOUND_TABLE, table_copy); wr32(SOUND_COUNT, count_copy);
    if (rd32(SOUND_SLOTS) == count) wr32(SOUND_SLOTS, rows);
    colo_log("pokemon packs: the sound table has %u sounds\n", rows);
}

/* synthFXStart: the FX to start for fid, the base's for one of ours */
u32 colo_pack_cry_fx(u32 fid)
{
    u32 k = (fid & 0xFFFF) - FX_FIRST;
    return (fid & 0xFFFF) >= FX_FIRST && k < ncries && cries[k].base_fx ? cries[k].base_fx : fid & 0xFFFF;
}

/* synthFXStart, after starting one of ours: voice is the voice's id (vidGetInternalId's), its low byte its number */
void colo_pack_cry_voice(u32 fid, u32 voice)
{
    u32 k = (fid & 0xFFFF) - FX_FIRST;
    if (k >= ncries || voice == 0xFFFFFFFFu) return;
    voices[voice & 0xFF].id = voice;
    voices[voice & 0xFF].cry = (int)k + 1;
}

/* mcmdStartSample, once dataGetSample has filled info (a SAMPLE_INFO): the sample of a voice that plays a cry of ours
 * becomes that cry, in the next of the places past the game's ARAM. Only the voice's first sample is ours. */
void colo_pack_cry_sample(u32 voice, gptr info)
{
    extern gptr colo_aram_base(void);
    if (voices[voice & 0xFF].id != voice || !voices[voice & 0xFF].cry || !colo_pack_cries_aram()) return;
    const Cry* c = &cries[voices[voice & 0xFF].cry - 1];
    voices[voice & 0xFF].cry = 0;
    u32 at = ARAM_SIZE + (next_slot++ % SLOTS) * SLOT_BYTES;
    memcpy(G(colo_aram_base() + at), c->pcm, c->n * 2);
    wr32(info + SI_INFO, (rd32(info + SI_INFO) & 0xFF000000u) | c->rate);   /* the base's root key, our rate */
    wr32(info + SI_ADDR, at);
    wr32(info + SI_EXTRA, 0);
    wr32(info + SI_LENGTH, c->n);
    wr32(info + SI_LOOP, 0);
    wr32(info + SI_LOOP_LENGTH, 0);
    wr8(info + SI_COMP, PCM16);
}
