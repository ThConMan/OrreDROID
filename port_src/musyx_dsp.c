/* The MusyX DSP microcode's mixing, done on the host.
 *
 * Every 5 ms MusyX's salBuildCommandList prepares each voice's parameter block (_PB, the
 * same layout as AX's) and a list of per-millisecond updates to it, then mails the
 * command list to the DSP, which decodes each voice's sample from ARAM, resamples it,
 * applies the envelope and volumes and writes 160 stereo samples for the AI to play.
 * colo_musyx_mix does that work for the frame from the voices of every active studio:
 * ADPCM (with its loop contexts), PCM8 and PCM16, the sample rate conversion (the DSP's
 * 4-tap polyphase filter, or linear), the envelope (ve), the per-sample volume ramps, the
 * update lists, the depop fades, and the aux sends: each voice's aux A/B mix goes to its
 * studio's aux buffer for the frame, which MusyX's CPU-side effect (reverb) processes, and
 * the buffer it processed earlier is mixed back into the output (MIX_AUXA/B). Surround,
 * ITD and the low-pass filter (XD's MusyX has one) are not mixed; every studio goes to the
 * main output.
 *
 * Each voice is scaled by the Settings screen's Music or Sound effects volume (host/settings.c): a voice is a song's
 * when its synth voice (the same number) is not a sound effect's (fxFlag), or is a stream's (block: XD's streamed
 * sound and its movies' sound, which voiceBlock marks as effects).
 *
 * Sound effects keep pace with fast-forward (COLO_FAST_FORWARD_SOUND, host/audio.c's colo_effects_tenths): while it
 * is on, a sound effect's voice (not a song's or a stream's) reads its sample that many times faster, as a tape
 * played faster does, so a move's sound or a cry ends with what it goes with rather than seconds after it. A looping
 * sample (the crowd, a hum) plays at its pitch: it lasts as long as the game keeps it on anyway. The parts of a sound
 * (its macro's waits, colo_effects_wait) come that much sooner too. Music plays as it does. COLO_SFX_LOG=1 logs each
 * effect voice's start and end (a test aid).
 *
 * A song the player replaces (host/music.c) mixes silently (a sequence's voices: the file is mixed in after them,
 * colo_music_bus) or has its voices play the file in place of their samples (a stream's: its volume, fades, panning and
 * reverb stay the stream's); either way the voices keep their places in their samples, as the game follows them.
 *
 * Compiled like game code (befix), so the PB fields read as the console wrote them. */
#include "dolphin/types.h"
#include "musyx/runtime/hw_dspctrl.h"
#include "musyx/runtime/synth_voice.h"

extern DSPvoice* lbl_8047B024;          /* dspVoice */
extern SYNTH_VOICE* lbl_8047AF48;       /* synthVoice */

extern DSPstudioinfo lbl_80447E60[8];   /* dspStudio */
extern u8 lbl_8047B05C;                 /* salMaxStudioNum */
extern u8 lbl_8047B05E;                 /* salAuxFrame */
extern u8* colo_aram_base(void);        /* host: ARAM, mapped below 4 GiB */
extern int colo_volume_group(int music); /* host/settings.c: the Settings screen's Music or Sound effects, 256 as played */
extern int colo_music_frame(void);       /* host/music.c: the player's own songs this frame, 1 if any play */
extern int colo_music_voice(u32 voice, u32 midiSet, u32 fxFlag);
extern s32 colo_music_sample(int tag, int i);
extern s32 colo_music_bus(int i, int ch);
extern int colo_volume_cry(void);        /* host/settings.c: Pokemon cries' own volume, 256 as played, -1 for their group's */

#define FRAME 160
#define SUB 32

static s32 mixL[FRAME], mixR[FRAME];
static s16 poly[3][128][4];            /* the DSP's polyphase filters, from host/resample.c at the first mix */
static int poly_ready;
extern int colo_dsp_polyphase(int i);  /* host/resample.c */

static s16 clamp16(s32 v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : (s16)v; }

/* the next source sample of the voice: decode at the current address and advance */
static s16 next_sample(_PB* pb, const u8* aram)
{
    u32 cur = ((u32)pb->addr.currentAddressHi << 16) | pb->addr.currentAddressLo;
    u32 end = ((u32)pb->addr.endAddressHi << 16) | pb->addr.endAddressLo;
    s32 s;

    switch (pb->addr.format) {
    case 0: {   /* DSP ADPCM: 8-byte frames, a header byte then 14 nibbles; addresses in nibbles */
        s32 nib, scale, c1, c2, idx;
        u8 ps;
        if ((cur & 15) == 0) {
            pb->adpcm.pred_scale = aram[cur >> 1];
            cur += 2;
        }
        ps = (u8)pb->adpcm.pred_scale;
        nib = (cur & 1) ? (aram[cur >> 1] & 15) : (aram[cur >> 1] >> 4);
        if (nib >= 8) nib -= 16;
        scale = 1 << (ps & 15);
        idx = (ps >> 4) & 7;
        c1 = (s16)pb->adpcm.a[idx][0];
        c2 = (s16)pb->adpcm.a[idx][1];
        s = ((nib * scale) << 11) + c1 * (s16)pb->adpcm.yn1 + c2 * (s16)pb->adpcm.yn2;
        s = clamp16((s + 1024) >> 11);
        pb->adpcm.yn2 = pb->adpcm.yn1;
        pb->adpcm.yn1 = (u16)s;
        break;
    }
    case 0xA:   /* PCM16: addresses in samples */
        s = (s16)((aram[cur * 2] << 8) | aram[cur * 2 + 1]);
        break;
    case 0x19:  /* PCM8: addresses in bytes */
        s = (s8)aram[cur] << 8;
        break;
    default:
        return 0;
    }
    if (cur == end) {
        if (pb->addr.loopFlag) {
            cur = ((u32)pb->addr.loopAddressHi << 16) | pb->addr.loopAddressLo;
            if (pb->addr.format == 0) {
                pb->adpcm.pred_scale = pb->adpcmLoop.loop_pred_scale;
                if (pb->loopType == 0) {
                    pb->adpcm.yn1 = pb->adpcmLoop.loop_yn1;
                    pb->adpcm.yn2 = pb->adpcmLoop.loop_yn2;
                }
            }
            pb->streamLoopCnt++;
        } else {
            pb->state = 0;
        }
    } else {
        cur++;
    }
    pb->addr.currentAddressHi = (u16)(cur >> 16);
    pb->addr.currentAddressLo = (u16)cur;
    return (s16)s;
}

/* apply one parameter update: a PB word index and its new value */
static void pb_update(_PB* pb, u16 word, u16 value)
{
    if (word < sizeof(_PB) / 2) ((u16*)pb)[word] = value;
}

/* the voice is a song's or a stream's (1), a sound effect's (0), or can't be told (-1) */
static int voice_music(DSPvoice* v)
{
    const u32 i = (u32)(v - lbl_8047B024);
    if (lbl_8047B024 == NULL || lbl_8047AF48 == NULL || v < lbl_8047B024 || i >= 64) return -1;
    return !lbl_8047AF48[i].fxFlag || lbl_8047AF48[i].block;
}

/* host/music.c's word for the voice: -1 as it is, 0 silent, else the file's samples (that tag) in place of its own */
static int voice_replaced(DSPvoice* v)
{
    const u32 i = (u32)(v - lbl_8047B024);
    if (lbl_8047B024 == NULL || lbl_8047AF48 == NULL || v < lbl_8047B024 || i >= 64) return -1;
    return colo_music_voice(i, lbl_8047AF48[i].midiSet, lbl_8047AF48[i].fxFlag);
}

/* Pokemon cries (COLO_CRY_VOLUME, host/settings.c). Colosseum plays a cry as a sound effect of one of its two cry groups
 * (a sound table row's MusyX group: nakigoe and nakigoe2; a pack's own cry is a copy of its base's row, host/packcries.c),
 * and soundStartFX says which voices it started (patches/series/671). A voice plays the cry while it keeps the id it had
 * then: MusyX gives a voice a new id each time it starts it again. */
enum { CRY_GROUP = 4, CRY_GROUP_2 = 9 };
extern u32 vidGetInternalId(u32 vid);
static u32 cry_id[64];
static u8 cry_voice[64];

void colo_cry_fx_started(u32 group, u32 vid)
{
    u32 id;
    int n;
    if ((group != CRY_GROUP && group != CRY_GROUP_2) || vid == 0xFFFFFFFF || colo_volume_cry() < 0 || lbl_8047AF48 == NULL)
        return;
    id = vidGetInternalId(vid);
    for (n = 0; id != 0xFFFFFFFF && (id & 0xFF) < 64 && n < 64; n++) {   /* the voice, and any it started */
        cry_id[id & 0xFF] = id;
        cry_voice[id & 0xFF] = 1;
        id = lbl_8047AF48[id & 0xFF].child;
    }
}

static int voice_cry(DSPvoice* v)
{
    const u32 i = (u32)(v - lbl_8047B024);
    if (lbl_8047B024 == NULL || lbl_8047AF48 == NULL || v < lbl_8047B024 || i >= 64) return 0;
    return cry_voice[i] && cry_id[i] == lbl_8047AF48[i].id;
}

/* the Settings screen's volume for the voice: Music or Sound effects, or a cry's own */
static s32 voice_volume(DSPvoice* v)
{
    const int cry = colo_volume_cry();
    if (cry >= 0 && voice_cry(v)) return cry;
    return colo_volume_group(voice_music(v) == 1);
}

/* One voice's 5 ms. At each millisecond its updates go into the PB, then 32 samples are made from the PB as it stands
 * (MusyX ends a volume ramp part way through the frame with an update that zeroes its delta, and changes the pitch and
 * the envelope there): the sample rate conversion (srcSelect 0, MusyX's default: the DSP's 4-tap polyphase filter, set
 * coefSelect, on the last four source samples; 1: linear; 2: none), the envelope, and the volumes with their ramps. The
 * last value each output got is left in the PB's depop fields, which MusyX fades out from when it stops the voice. */
/* effects: how fast a sound effect's voice plays now, in tenths (10 as recorded); music: a song of the player's plays */
static void mix_voice(DSPvoice* v, const u8* aram, s32* auxA, s32* auxB, int effects, int music)
{
    const int tag = music ? voice_replaced(v) : -1;
    const s32 volume = tag == 0 ? 0 : voice_volume(v);
    const int speed = effects != 10 && voice_music(v) == 0 ? effects : 10;
    _PB* pb = v->pb;
    u16* upd = (u16*)(((u32)pb->update.dataHi << 16) | pb->update.dataLo);
    s16 t[4];   /* the last four source samples, oldest first */
    u32 frac = pb->src.currentAddressFrac;
    int s, i, k;
    for (k = 0; k < 4; k++) t[k] = (s16)pb->src.last_samples[k];

    for (s = 0; s < 5; s++) {
        u16 n = pb->update.updNum[s];
        s32 vl, vr, dl, dr, al, ar, dal, dar, bl, br, dbl, dbr, env, envd;
        s32 outL = 0, outR = 0, outAL = 0, outAR = 0, outBL = 0, outBR = 0;
        u32 ratio;
        const s16* c;
        u16 src;
        if (upd != NULL) {
            while (n--) { pb_update(pb, upd[0], upd[1]); upd += 2; }
        }
        vl = (s16)pb->mix.vL; vr = (s16)pb->mix.vR; dl = (s16)pb->mix.vDeltaL; dr = (s16)pb->mix.vDeltaR;
        al = (s16)pb->mix.vAuxAL; ar = (s16)pb->mix.vAuxAR; dal = (s16)pb->mix.vDeltaAuxAL; dar = (s16)pb->mix.vDeltaAuxAR;
        bl = (s16)pb->mix.vAuxBL; br = (s16)pb->mix.vAuxBR; dbl = (s16)pb->mix.vDeltaAuxBL; dbr = (s16)pb->mix.vDeltaAuxBR;
        if (pb->state != 1) {
            /* keep the volume ramps moving while silent */
            pb->mix.vL = (u16)(vl + dl * SUB); pb->mix.vR = (u16)(vr + dr * SUB);
            pb->mix.vAuxAL = (u16)(al + dal * SUB); pb->mix.vAuxAR = (u16)(ar + dar * SUB);
            pb->mix.vAuxBL = (u16)(bl + dbl * SUB); pb->mix.vAuxBR = (u16)(br + dbr * SUB);
            continue;
        }
        env = pb->ve.currentVolume;
        envd = (s16)pb->ve.currentDelta;
        src = pb->srcSelect;
        ratio = src == 2 ? 0x10000 : ((u32)pb->src.ratioHi << 16) | pb->src.ratioLo;
        if (speed != 10 && !pb->addr.loopFlag) ratio = (u32)((unsigned long long)ratio * (u32)speed / 10);
        c = poly[pb->coefSelect < 3 ? pb->coefSelect : 2][0];
        for (i = 0; i < SUB; i++) {
            s32 smp;
            if (tag > 0) {
                smp = colo_music_sample(tag, s * SUB + i);
            } else if (src == 0) {
                const s16* p = c + (frac >> 9) * 4;
                smp = clamp16(((s32)t[0] * p[0] + (s32)t[1] * p[1] + (s32)t[2] * p[2] + (s32)t[3] * p[3]) >> 15);
            } else {
                smp = t[2] + (((s32)(t[3] - t[2]) * (s32)frac) >> 16);
            }
            smp = (smp * env) >> 15;
            smp = (smp * volume) >> 8;
            outL = (smp * vl) >> 15;
            outR = (smp * vr) >> 15;
            mixL[s * SUB + i] += outL;
            mixR[s * SUB + i] += outR;
            if (auxA) {
                outAL = (smp * al) >> 15;
                outAR = (smp * ar) >> 15;
                auxA[s * SUB + i] += outAL;
                auxA[FRAME + s * SUB + i] += outAR;
            }
            if (auxB) {
                outBL = (smp * bl) >> 15;
                outBR = (smp * br) >> 15;
                auxB[s * SUB + i] += outBL;
                auxB[FRAME + s * SUB + i] += outBR;
            }
            vl += dl; vr += dr; al += dal; ar += dar; bl += dbl; br += dbr;
            env += envd;
            if (env < 0) env = 0;
            if (env > 0x7FFF) env = 0x7FFF;
            frac += ratio;
            while (frac >= 0x10000) {
                frac -= 0x10000;
                t[0] = t[1]; t[1] = t[2]; t[2] = t[3];
                t[3] = pb->state == 1 ? next_sample(pb, aram) : 0;
            }
        }
        pb->ve.currentVolume = (u16)env;
        pb->mix.vL = (u16)vl; pb->mix.vR = (u16)vr;
        pb->mix.vAuxAL = (u16)al; pb->mix.vAuxAR = (u16)ar;
        pb->mix.vAuxBL = (u16)bl; pb->mix.vAuxBR = (u16)br;
        pb->dpop.aL = (u16)clamp16(outL); pb->dpop.aR = (u16)clamp16(outR);
        pb->dpop.aAuxAL = (u16)clamp16(outAL); pb->dpop.aAuxAR = (u16)clamp16(outAR);
        pb->dpop.aAuxBL = (u16)clamp16(outBL); pb->dpop.aAuxBR = (u16)clamp16(outBR);
    }
    pb->src.currentAddressFrac = (u16)frac;
    for (k = 0; k < 4; k++) pb->src.last_samples[k] = (u16)t[k];
}

/* A studio's output starts with its depop fade, from the SPB (a 32-bit start, then its step per sample): what the
 * voices MusyX stopped last were playing, eased to nothing instead of cut off with a click. */
static void depop(s32* buf, const u16* spb)
{
    s32 v = (s32)(((u32)spb[0] << 16) | spb[1]);
    const s32 d = (s16)spb[2];
    int i;
    if (v != 0) for (i = 0; i < FRAME; i++) { buf[i] += v; v += d; }
}

/* A sound effect's macro waits a time (synthmacros.c's mcmdWait, patches/series/626-sound-effects-fast-forward.patch):
 * fast-forward's share of it, so a sound made of parts (a sample, a wait, the next) keeps pace too, a looping
 * sample's parts included */
u32 colo_effects_wait(SYNTH_VOICE* svoice, u32 time)
{
    extern int colo_effects_tenths(void);
    const int speed = colo_effects_tenths();
    if (speed == 10 || svoice == NULL || !svoice->fxFlag || svoice->block) return time;
    return (u32)((unsigned long long)time * 10 / (u32)speed);
}

/* COLO_SFX_LOG=1: each sound effect voice's start and end, in output time (5 ms frames); host/audio.c logs it */
extern int colo_sfx_log_on(void);
extern void colo_sfx_log_voice(u32 voice, u32 frames, u32 start, int effects);
static void log_effects(int effects)
{
    static u32 frames, start[64];
    static u8 playing[64];
    u32 i;
    if (lbl_8047B024 == NULL || !colo_sfx_log_on()) return;
    frames++;
    for (i = 0; i < 64; i++) {
        DSPvoice* v = &lbl_8047B024[i];
        const int now = v->state != 0 && v->pb != NULL && v->pb->state == 1 && voice_music(v) == 0;
        if (now && !playing[i]) start[i] = frames;
        else if (!now && playing[i]) colo_sfx_log_voice(i, frames, start[i], effects);
        playing[i] = (u8)now;
    }
}

/* mix the frame into dest: 160 stereo s16 frames (L, R) */
void colo_musyx_mix(s16* dest)
{
    extern int colo_effects_tenths(void);   /* host/audio.c: fast-forward's speed for sound effects, 10 for none */
    const u8* aram = colo_aram_base();
    const int effects = colo_effects_tenths();
    const int music = colo_music_frame();
    u8 st;
    int i;
    DSPvoice* v;

    if (!poly_ready) {
        for (i = 0; i < 3 * 128 * 4; i++) poly[i >> 9][(i >> 2) & 127][i & 3] = (s16)colo_dsp_polyphase(i);
        poly_ready = 1;
    }
    for (i = 0; i < FRAME; i++) mixL[i] = mixR[i] = 0;
    for (st = 0; st < lbl_8047B05C; st++) {
        DSPstudioinfo* sp = &lbl_80447E60[st];
        const u16* spb = (const u16*)sp->spb;
        s32* auxA = NULL;
        s32* auxB = NULL;
        u8 w = lbl_8047B05E, r = (u8)((lbl_8047B05E + 1) % 3);
        if (sp->state != 1) continue;
        /* the main output's depop fades (SPB words 0-2 left, 3-5 right). The aux buses have theirs too (words 9-14 and
         * 18-23), left out: MusyX stops fading under 160 and leaves that much in for good, which the reverb builds up
         * into an offset of thousands, headroom the music then lacks */
        if (spb != NULL) { depop(mixL, spb); depop(mixR, spb + 3); }
        /* the aux buffers: this frame's sends are written to [salAuxFrame] for the CPU effect,
         * and the one it processed is read back from [salAuxFrame + 1] */
        if (sp->auxAHandler != NULL) {
            auxA = sp->auxA[w];
            for (i = 0; i < 3 * FRAME; i++) auxA[i] = 0;
            for (i = 0; i < FRAME; i++) { mixL[i] += sp->auxA[r][i]; mixR[i] += sp->auxA[r][FRAME + i]; }
        }
        if (sp->type == 0 && sp->auxBHandler != NULL) {
            auxB = sp->auxB[w];
            for (i = 0; i < 3 * FRAME; i++) auxB[i] = 0;
            for (i = 0; i < FRAME; i++) { mixL[i] += sp->auxB[r][i]; mixR[i] += sp->auxB[r][FRAME + i]; }
        }
        for (v = sp->voiceRoot; v != NULL; v = v->next) {
            if (v->state != 0 && v->pb != NULL) mix_voice(v, aram, auxA, auxB, effects, music);
        }
    }
    if (music) for (i = 0; i < FRAME; i++) { mixL[i] += colo_music_bus(i, 0); mixR[i] += colo_music_bus(i, 1); }
    log_effects(effects);
    for (i = 0; i < FRAME; i++) {
        dest[i * 2] = clamp16(mixL[i]);
        dest[i * 2 + 1] = clamp16(mixR[i]);
    }
}

/* For host/battlespeed.c's sound waits on a fast clock: a sound effect of the game's sound table (GSsnd: 12-byte
 * entries, flag 0x80 an effect, its work at +8 and the work's MusyX voice id at +8), its voice id (0xFFFFFFFF when it
 * is not an effect or has none), and how long it has left to play. */
extern u8* lbl_80478FAC;                /* GSsnd's table */
extern u32 vidGetInternalId(u32 vid);
u32 colo_snd_voice(u32 id)
{
    const u8* entry = lbl_80478FAC + id * 12;
    const u8* work;
    if (lbl_80478FAC == NULL || !(entry[0] & 0x80)) return 0xFFFFFFFF;
    work = *(u8**)(entry + 8);
    return work == NULL ? 0xFFFFFFFF : *(u32*)(work + 8);
}
/* in output samples (32 kHz): the most that any of its voices' samples has left at its pitch; -1 when that can't be
 * said (not an effect, a looping sample, or no sample playing yet) */
s32 colo_snd_left(u32 id)
{
    u32 vid = colo_snd_voice(id), vi;
    s32 most = -1;

    if (vid == 0xFFFFFFFF || lbl_8047B024 == NULL || lbl_8047AF48 == NULL) return -1;
    /* the voice and the layers it started (child) */
    for (vi = vidGetInternalId(vid); vi != 0xFFFFFFFF; vi = lbl_8047AF48[vi & 0xFF].child) {
        DSPvoice* v;
        _PB* pb;
        u32 cur, end, left, ratio;
        if ((vi & 0xFF) >= 64) return -1;
        v = &lbl_8047B024[vi & 0xFF];
        pb = v->pb;
        if (pb == NULL || v->state == 0 || pb->state != 1) continue;
        if (pb->addr.loopFlag) return -1;
        cur = ((u32)pb->addr.currentAddressHi << 16) | pb->addr.currentAddressLo;
        end = ((u32)pb->addr.endAddressHi << 16) | pb->addr.endAddressLo;
        left = end >= cur ? end - cur + 1 : 0;
        switch (pb->addr.format) {
        case 0: left = left / 16 * 14; break;   /* ADPCM: 14 samples to 16 nibbles */
        case 0xA: case 0x19: break;
        default: return -1;
        }
        ratio = pb->srcSelect == 2 ? 0x10000 : ((u32)pb->src.ratioHi << 16) | pb->src.ratioLo;
        if (ratio == 0) return -1;
        left = (u32)(((unsigned long long)left << 16) / ratio);
        if ((s32)left > most) most = (s32)left;
    }
    return most;
}
