/* Battle speed, the launcher's setting: COLO_BATTLE_SPEED=1.5 or 4 runs a battle's animations that
 * many times faster, to a tenth; COLO_BATTLE_SPEED=skip runs them through without showing them.
 *
 * Game time is the retrace clock, so the clock is what speeds up (os.c), as fast-forward does.
 * It only speeds up while the game says something is animating (colo_battle_anim, called from the
 * hooks in tools/manual_fixes.py), so menus stay at normal speed. Messages stay readable: the battle
 * script's waits count normal time (colo_battle_wait_step) and none goes in under a second (colo_battle_msg).
 *
 * Skipping lets the game play each sequence to its end rather than leaving it out: sequences also
 * do what the battle needs done (a Pokemon appears at the end of its send-out, a fainted one goes).
 * The clock runs SKIP_SPEED times faster, no frame is shown and the sequence's sounds are not played.
 *
 * Quick status effects, another setting (COLO_FAST_STATUS=1): a status condition or stat change shows over the
 * move that caused it, and the battle goes on once its message closes. Each is a sequence of its own (variant 4,
 * wazaSequenceSysStartWaza): 0x26 to 0x2C and 0x3C the stat changes (_wsPlayAnimationSelectId), 0x2E to 0x33
 * the major conditions and 0x34 confusion, when one starts and at the top of a turn alike. It opens with its
 * message and cuts to a camera of its own, and runs on for about three seconds after its effect has played (for
 * paralysis, 260 frames in all, the message up for 66 of them), and the battle script waits for its end. Here it
 * keeps its camera, which cuts to its Pokemon at once (Intimidate's on each foe, Growl's on the target, confusion
 * from Petal Dance on the user, a condition at the top of a turn), and what is left of it once its message closes
 * ends (finish, below), unless another message opens. (It once played without one, wazaSequenceClearFlag16, to stay
 * on the move's hit, but the hit is over by then, so the picture stayed on whoever was last shown.) A sequence
 * lasts as long as its Pokemon's motion (260 frames for Snorlax, 138 for Mew), so a status move's hit (Thunder
 * Wave, Spore, Screech: variant 2 of a move of power 0) holds on a still target for seconds after its sparks have
 * gone: that rest goes too once every part of the sequence has played. A damaging move's hit is left alone.
 *
 * XD (COLO_XD) has the same settings and the same rules, through its own functions:
 * - XD times its frames by the console's timer, not by retraces (GSgfxVideoGetLastRenderTime: OSGetTime between two
 *   frames), so a faster retrace clock alone would only draw more frames of the same game. Its frame time is scaled by
 *   the clock's speed as well (colo_xd_clock_scale, patches/series-xd/40), which also makes fast-forward work in XD.
 * - A sequence is animating when wazaSequenceSysUpdate (once a frame) has any playing, in a battle (fightMain's GS
 *   thread running); the HP and EXP bars say so in menuFightStatusWaitAnimeHP/EXP, a sequence's sound is SoundEntry::Start,
 *   the script's waits are _fightMainWaitFrameSub (series-xd/40) and the messages winMsgOpenFight, winMsgOpenFight2,
 *   winMsgOpenFightNoWait and winMsgCloseFight (wrapped).
 * - Every sequence starts through WazaSequence_Start(sequence, camera) (wrapped): a status condition or stat change is
 *   kind 4 with the same ids as Colosseum's (fightSeqFightOutPokemonEffect), and starts with camera 0, which is how XD
 *   plays a sequence without a camera of its own (WazaSequence::Start: battleCameraStartWaza only with one), when the
 *   camera's last shot was its Pokemon's (the move's hit, or an effect before it). Some of XD's status moves have no hit
 *   (Growl: the user's motion only), so the camera is still on the user: their effect keeps the game's shot, else it
 *   would play out of sight. XD's script goes on once the effect's message closes rather than waiting out the
 *   sequence, so here it is mostly the shot that goes, and the sparks' tail. A status
 *   move's hit is kind 2, of the move the attacker is using (fightOutPokemonGetUseWazaDataId, its wzx id
 *   wazaDB_GetWazawzxdataId). Their entries (WazaSequence +0x20, an entry's next at +0x24, kind at +0xC, 3 particles,
 *   state at +0x18, 2 over) say when every part has played, and WazaSequence_Stop ends what is left: it is how a
 *   sequence ends in XD anyway (NullSequence::Update marks it finished, then ApplyStop stops its parts and puts its
 *   Pokemon back to idle).
 */
#include "colo.h"
#include <stdlib.h>
#include <string.h>

enum { NORMAL_SPEED = 10, SKIP_SPEED = 320, SKIP_BAR_SPEED = 80, HOLD_FRAMES = 2, MESSAGE_SECONDS = 1 };   /* speeds in tenths */
#define COLO_TICKS_PER_SECOND 40500000ull   /* colo_time_ticks: the console's timer */

extern void GXPC_SkipNextPresent(int skip);
extern unsigned int GXPC_FrameCount(void);
extern u32 colo_retrace_count(void);

volatile int colo_battle_tenths = NORMAL_SPEED;   /* os.c: how fast the retrace clock runs now, 10 is normal */
static int setting;                   /* 0 not read yet, NORMAL_SPEED off, tenths faster, -1 skip */
static int skipping;                  /* a sequence is being skipped */
static int seen, held, hold;
static u64 msg_opened;                /* when the battle message up now opened, 0 for none */
static gptr effect_owner;             /* quick status effects: the effect sequence playing (its owner and id; XD: the sequence) */
static int effect_said;               /* its message has closed */
static gptr hit_owner;                /* the hit of a status move playing (its target's sequences, and the move; XD: the sequence) */
#if !COLO_XD
static s32 effect_id, hit_id;
#endif
static int msg_boosted;               /* the clock has been fast since then */
static int in_sequence;               /* a sequence's parts are being updated (the sound waits, below) */

static void read_setting(void)
{
    const char* e = getenv("COLO_BATTLE_SPEED");
    setting = NORMAL_SPEED;
    if (!e) return;
    int tenths = (int)(atof(e) * NORMAL_SPEED + 0.5);
    if (!strcmp(e, "skip")) setting = -1;
    else if (tenths > NORMAL_SPEED) setting = tenths;
}

/* game hooks: what is animating this frame */
void colo_battle_anim(u32 what) { seen |= (int)what; }

/* fightMainWaitFrame's frame step. The battle script prints a message and waits a number of frames
 * before closing it, often with a sequence playing, so messages would race past with the clock: the
 * wait counts normal time instead (the rest of a step carries over). Fast-forward still hurries it. */
u32 colo_battle_wait_step(u32 step)
{
    extern volatile int colo_fast_forward;
    static u32 rest;
    if (colo_battle_tenths == NORMAL_SPEED || colo_fast_forward) { rest = 0; return step; }
    rest += step * NORMAL_SPEED;
    step = rest / (u32)colo_battle_tenths;
    rest %= (u32)colo_battle_tenths;
    return step;
}

/* A battle message is about to close (0) or open (1). Some close with their sequence rather than after
 * a wait, so a fast sequence would take them with it: 1 means not yet (the game waits a frame and asks
 * again), until a message a boost has run under has been up for MESSAGE_SECONDS of real time. */
u8 colo_battle_msg(u32 open)
{
    extern volatile int colo_fast_forward;
    u64 now = colo_time_ticks();
    if (msg_opened && msg_boosted && !colo_fast_forward && now - msg_opened < MESSAGE_SECONDS * COLO_TICKS_PER_SECOND) return 1;
    if (getenv("COLO_BATTLE_SPEED_LOG")) colo_log("battle speed: message %s at frame %u, retrace %u, %.3f s\n", open ? "opens" : "closes", GXPC_FrameCount(), colo_retrace_count(), (double)now / COLO_TICKS_PER_SECOND);
    msg_opened = open ? now : 0;
    msg_boosted = colo_battle_tenths > NORMAL_SPEED;
    if (!open && effect_owner) effect_said = 1;
    return 0;
}

/* A battle message has opened and its window has returned (winMsgOpenFight with its wait). One that waits for the
 * player's button, a page or the end of its box (controls 3 and 2: "gained 139 EXP. Points!", "grew to LV. 6!"),
 * returns once the player has pressed it, its text gone: no sequence can take it with it, so it needn't stay up
 * the rest of MESSAGE_SECONDS, which it would as an empty box the player thinks needs another press. */
void colo_battle_msg_read(u32 message, u32 wait)
{
    extern gptr GSmsgGetGSchar(u32 key);
    gptr text = wait && msg_opened ? GSmsgGetGSchar(message) : 0;
    for (u32 at = 0; text && at < 0x400;) {
        u16 c = rd16(text + at);
        if (!c) break;
        if (c != 0xFFFF) { at += 2; continue; }
        u8 control = rd8(text + at + 2);
        if (control == 2 || control == 3) {
            if (getenv("COLO_BATTLE_SPEED_LOG")) colo_log("battle speed: message %x read at frame %u\n", message, GXPC_FrameCount());
            msg_opened = 0;
            break;
        }
        /* (the controls that take a byte after them) */
        at += 3 + (control == 0x07 || control == 0x09 || control == 0x38 || control == 0x53 || control == 0x5B || control == 0x5C);
    }
}

static int fast_status(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("COLO_FAST_STATUS"); on = e && *e && strcmp(e, "0"); }
    return on;
}

#if !COLO_XD
/* every sequence a battle plays starts here */
extern void __real_wazaSequenceSysStartWaza(gptr owner, s32 id, s32 variant);
void __wrap_wazaSequenceSysStartWaza(gptr owner, s32 id, s32 variant)
{
    extern u32 wazaGetStatus(gptr data, u32 id, u32 field, u32 index);
    extern gptr wazaDataBiosGetPtr(u32 id);
    int effect = variant == 4 && ((id >= 0x26 && id <= 0x2C) || id == 0x3C || (id >= 0x2E && id <= 0x34));
    effect_owner = hit_owner = 0;
    /* a move that does no damage (power, field 7, is 0) hitting its target */
    if (variant == 2 && owner && id > 0 && fast_status() && wazaDataBiosGetPtr((u32)id) && (s16)wazaGetStatus(0, (u32)id, 7, 0) == 0) {
        hit_owner = owner;
        hit_id = id;
    }
    if (effect && owner && fast_status()) {
        if (getenv("COLO_BATTLE_SPEED_LOG")) colo_log("battle speed: effect %x at frame %u\n", (unsigned)id, GXPC_FrameCount());
        effect_owner = owner;
        effect_id = id;
        effect_said = 0;
    }
    __real_wazaSequenceSysStartWaza(owner, id, variant);
}

/* every part of a sequence (WazaSequence +0x24, a WazaSequenceNode's next at +0xA8) has played (runtimeState, +0x6C,
 * is 2): it goes on only until its Pokemon's motion is over (wazaSequenceUpdate), with nothing more to show */
static int parts_over(gptr owner, s32 id, s32 variant, int particles_only)
{
    extern gptr GetWaza__12NullSequenceCFUsUs(gptr owner, u32 id, u32 variant);
    gptr seq = GetWaza__12NullSequenceCFUsUs(owner, (u32)id, (u32)variant);
    if (!seq) return 0;
    for (gptr node = rd32(seq + 0x24); node; node = rd32(node + 0xA8))
        if ((!particles_only || rd32(node + 4) == 3) && rd32(node + 0x6C) != 2) return 0;   /* kind 3: particles */
    return 1;
}

/* What is left of a sequence can go: an effect that has said what it does and whose sparks (particles) are over,
 * or the hit of a status move that has played every part of it (not while an HP bar moves). It ends at once
 * rather than being skipped through: a skip still draws every frame it hides, so the picture sat still for as
 * long as that took (a second and a half here) before the next shot. The sequence's clock (WazaSequence +0,
 * frames) goes to its end, its Pokemon's motion length (marker 2, fn_801DA74C), which is past everything the
 * battle script waits for in a sequence; then an effect is stopped as the game stops one it replaces
 * (wazaSequenceSysStopWaza: its parts end, its Pokemon goes back to idle), since some of its parts run on for most
 * of that length after anything shows (paralysis: sparks to frame 106, another part past 137), and a hit, with
 * nothing left playing, ends as wazaSequenceUpdate ends any other. */
static void finish(gptr owner, s32 id, s32 variant, int stop)
{
    extern void wazaSequenceSysStopWaza(gptr owner, s32 id, s32 variant);
    extern gptr GetWaza__12NullSequenceCFUsUs(gptr owner, u32 id, u32 variant);
    extern s32 fn_801DA74C(gptr owner, s32 id, s32 variant, s32 time);
    gptr seq = GetWaza__12NullSequenceCFUsUs(owner, (u32)id, (u32)variant);
    if (!seq) return;
    s32 end = fn_801DA74C(owner, id, variant, 2);
    if ((s32)rd32(seq) < end) wr32(seq, (u32)end);
    if (stop) wazaSequenceSysStopWaza(owner, id, variant);
}

static void effects_frame(void)
{
    extern s32 wazaSequenceSysIsPlayingWaza(gptr owner, s32 id, s32 variant);
    if (effect_owner && !wazaSequenceSysIsPlayingWaza(effect_owner, effect_id, 4)) effect_owner = 0;
    if (hit_owner && !wazaSequenceSysIsPlayingWaza(hit_owner, hit_id, 2)) hit_owner = 0;
    if (msg_opened) return;
    if (effect_owner && effect_said && parts_over(effect_owner, effect_id, 4, 1)) { finish(effect_owner, effect_id, 4, 1); effect_owner = 0; }
    if (hit_owner && !(seen & COLO_ANIM_BAR) && parts_over(hit_owner, hit_id, 2, 0)) finish(hit_owner, hit_id, 2, 0);
}

#else   /* XD */
extern int colo_gsthread_entry_running(gptr entry);
#define FIGHT_MAIN 0x801EEFC4u   /* fightMain: the battle's GS thread */
static int in_battle(void) { return colo_gsthread_entry_running(FIGHT_MAIN); }

/* XD's game clock: how much faster than the console's timer a frame's time runs (video.cpp, series-xd/40) */
float colo_xd_clock_scale(void)
{
    extern int colo_clock_tenths(void);
    return (float)colo_clock_tenths() / NORMAL_SPEED;
}

static gptr shot_owner;   /* whose sequence the camera was last set for (WazaSequence +0x24, its owner) */

/* every sequence starts here (WazaSequence +0xC its wzx id, +0xE its kind: 4 the generic ones) */
extern void __real_WazaSequence_Start(gptr seq, int camera);
void __wrap_WazaSequence_Start(gptr seq, int camera)
{
    extern u32 fightTargetGetPtrAsNowFightType(u32 target, u32 from);
    extern u32 fightOutPokemonGetUseWazaDataId(gptr out);
    extern u32 wazaDB_GetWazawzxdataId(u32 move);
    extern gptr wazaDataBiosGetPtr(u32 id);
    extern s16 wazaDataBiosGetIryoku(gptr row);
    extern s32 wazaSequenceSysIsValidWaza(gptr seq);
    if (seq && (wazaSequenceSysIsValidWaza(seq) & 0xFF) && in_battle()) {
        u32 id = rd16(seq + 0xC), kind = rd8(seq + 0xE);
        int effect = kind == 4 && ((id >= 0x26 && id <= 0x2C) || id == 0x3C || (id >= 0x2E && id <= 0x34));
        if (getenv("COLO_BATTLE_SPEED_LOG")) colo_log("battle speed: sequence %x kind %u at frame %u\n", id, kind, GXPC_FrameCount());
        if (fast_status() && effect) {
            /* no camera of its own when the camera is on its Pokemon already (the move's hit, or its own last
             * effect); XD has moves with no hit of their own (Growl: the user's motion only), whose effect on the
             * target would then play out of sight, so those keep the game's shot */
            if (rd32(seq + 0x24) == shot_owner) camera = 0;
            effect_owner = seq;
            effect_said = 0;
        } else if (fast_status() && kind == 2) {
            /* a move that does no damage hitting its target */
            gptr attacker = fightTargetGetPtrAsNowFightType(0x11, 0);
            u32 move = attacker ? fightOutPokemonGetUseWazaDataId(attacker) & 0xFFFF : 0;
            gptr row = move ? wazaDataBiosGetPtr(move) : 0;
            if (row && wazaDataBiosGetIryoku(row) == 0 && (wazaDB_GetWazawzxdataId(move) & 0xFFFF) == id) hit_owner = seq;
        }
    }
    if (seq && camera) shot_owner = rd32(seq + 0x24);
    __real_WazaSequence_Start(seq, camera != 0);
}

static int seq_playing(gptr seq)
{
    extern s32 wazaSequenceSysIsValidWaza(gptr seq);
    extern s32 WazaSequence_IsActive(gptr seq);
    return (wazaSequenceSysIsValidWaza(seq) & 0xFF) && (WazaSequence_IsActive(seq) & 0xFF);
}

/* every part of a sequence that shows (or every particle part) has played: state 2, or -1 for one that never
 * started. Its camera, sound and event parts (kinds 1, 5, 6) run to the sequence's end in XD, so they don't count. */
static int parts_over(gptr seq, int particles_only)
{
    for (gptr e = rd32(seq + 0x20); e; e = rd32(e + 0x24)) {
        s32 state = (s32)rd32(e + 0x18);
        u32 kind = rd32(e + 0xC);
        if (kind == 1 || kind == 5 || kind == 6) continue;
        if ((!particles_only || kind == 3) && state != 2 && state != -1) return 0;
    }
    return 1;
}

static void effects_frame(void)
{
    extern void WazaSequence_Stop(gptr seq);
    if (effect_owner && !seq_playing(effect_owner)) effect_owner = 0;
    if (hit_owner && !seq_playing(hit_owner)) hit_owner = 0;
    if (msg_opened) return;
    if (effect_owner && effect_said && parts_over(effect_owner, 1)) { WazaSequence_Stop(effect_owner); effect_owner = 0; }
    if (hit_owner && !(seen & COLO_ANIM_BAR) && parts_over(hit_owner, 0)) { WazaSequence_Stop(hit_owner); hit_owner = 0; }
}

/* once a frame: a sequence playing in a battle is animating */
extern void __real_wazaSequenceSysUpdate(void);
void __wrap_wazaSequenceSysUpdate(void)
{
    extern u32 wazaSequenceSysGetActiveWazaNum(void);
    extern void colo_xd_sequence_parts_check_all(void);   /* host/xd/seqparts.c: no list of parts that leads astray */
    colo_xd_sequence_parts_check_all();
    in_sequence = 1;   /* (every sequence's parts, SoundEntry::Update among them: the sound waits below) */
    __real_wazaSequenceSysUpdate();
    in_sequence = 0;
    extern void colo_coop_battle_frame(void);   /* host/coopbattle.c: both players' trainers (XD) */
    colo_coop_battle_frame();
    if ((wazaSequenceSysGetActiveWazaNum() & 0xFFFF) && in_battle()) colo_battle_anim(COLO_ANIM_SEQUENCE);
}

/* the battle's messages open and close here (as Colosseum's do in winMsgOpenFight and winMsgCloseFight) */
extern void GSthreadSwitch(void);
extern s32 __real_winMsgOpenFight(u32 message, u32 wait, u32 pause);
extern s32 __real_winMsgOpenFight2(u32 message, u32 wait, u32 pause, u32 arg);
extern s32 __real_winMsgOpenFightNoWait(u32 message, u32 wait, u32 pause);
extern void __real_winMsgCloseFight(u32 wait);
/* (and Generation 4's own line for a message, as Colosseum's host/battlelog.c wraps have it, then the test log) */
extern u32 colo_gen4_message(u32 message);
extern void colo_xd_battle_log(u32 message);
s32 __wrap_winMsgOpenFight(u32 message, u32 wait, u32 pause)
{
    while (colo_battle_msg(1)) GSthreadSwitch();
    message = colo_gen4_message(message);
    colo_xd_battle_log(message);
    s32 opened = __real_winMsgOpenFight(message, wait, pause);
    colo_battle_msg_read(message, wait);   /* (read, it needn't stay up) */
    return opened;
}
s32 __wrap_winMsgOpenFight2(u32 message, u32 wait, u32 pause, u32 arg)
{
    while (colo_battle_msg(1)) GSthreadSwitch();
    message = colo_gen4_message(message);
    colo_xd_battle_log(message);
    s32 opened = __real_winMsgOpenFight2(message, wait, pause, arg);
    colo_battle_msg_read(message, wait);   /* (read, it needn't stay up) */
    return opened;
}
s32 __wrap_winMsgOpenFightNoWait(u32 message, u32 wait, u32 pause)
{
    while (colo_battle_msg(1)) GSthreadSwitch();
    message = colo_gen4_message(message);
    colo_xd_battle_log(message);
    return __real_winMsgOpenFightNoWait(message, wait, pause);
}
void __wrap_winMsgCloseFight(u32 wait) { while (colo_battle_msg(0)) GSthreadSwitch(); __real_winMsgCloseFight(wait); }

/* _fightMainWaitFrameSub's step (series-xd/40): XD's frame time, in retraces, which runs at the battle speed; the
 * message waits count normal time, as colo_battle_wait_step has them (whole retraces, the rest carried over, as the
 * game rounds the sum down) */
float colo_battle_wait_stepf(float step)
{
    extern volatile int colo_fast_forward;
    static float rest;
    if (colo_battle_tenths == NORMAL_SPEED || colo_fast_forward) { rest = 0; return step; }
    rest += step * NORMAL_SPEED / (float)colo_battle_tenths;
    float whole = (float)(int)rest;
    rest -= whole;
    return whole;
}
#endif

/* Sound waits on a fast clock. A move's or a cry's sound is a part of its sequence, and a sequence plays until every
 * part has (Colosseum's wazaSequenceEntryUpdate asks GSsndGetStatus whether the sound still plays; so does XD's
 * SoundEntry::Update), so the battle script after it waits for the sound too. Sound plays in real time (host/audio.c's
 * clock), not on the retrace clock, so with the clock running faster (fast-forward, battle speed) everything hurried but
 * these waits: at 4x a turn still waited out each cry and move sound at 1x. Here, while the clock runs fast, a
 * sequence's sound still playing counts as over once as much game time has gone since it started as the sound takes:
 * the real time it has played, plus what its samples have left (colo_snd_left, port_src/musyx_dsp.c). It is not cut:
 * it plays on to its end, and the game's stop of it that follows (Colosseum's soundKill, as the sequence's part ends;
 * XD's GSsndClose) leaves it alone, as MusyX frees a voice once it has played. A looping sample, or a sound with no
 * sample playing yet, is waited for as before; so is every sound at normal speed, and in a deterministic run (whose
 * sound follows the retraces already). Only a sequence's parts are answered so (in_sequence): the game's other waits on
 * a sound may free what it plays from once it ends. */
enum { SOUNDS = 32 };
#define TICKS_PER_RETRACE (COLO_TICKS_PER_SECOND * 1001 / 60000)   /* 59.94 Hz */
#define TICKS_PER_SAMPLE (COLO_TICKS_PER_SECOND / 32000.0)          /* the output's 32 kHz */
static struct sound { u32 id, vid, retrace; u64 start; int over; } sounds[SOUNDS];

extern u32 colo_snd_voice(u32 id);  /* port_src/musyx_dsp.c */
extern s32 colo_snd_left(u32 id);
extern int colo_clock_tenths(void);
extern int colo_effects_tenths(void);   /* host/audio.c */
extern s32 __real_GSsndGetStatus(u32 id);

/* the sound playing as `id` now (its voice id, vid), from when it was first asked about */
static struct sound* sound_find(u32 id, u32 vid, int add)
{
    struct sound* oldest = &sounds[0];
    for (int i = 0; i < SOUNDS; i++) {
        if (sounds[i].vid == vid && sounds[i].id == id && sounds[i].start) return &sounds[i];
        if (sounds[i].start < oldest->start) oldest = &sounds[i];
    }
    if (!add) return NULL;
    oldest->id = id; oldest->vid = vid; oldest->over = 0;
    oldest->start = colo_time_ticks(); oldest->retrace = colo_retrace_count();
    return oldest;
}

s32 __wrap_GSsndGetStatus(u32 id)
{
    s32 status = __real_GSsndGetStatus(id);
    if (status != 2 || colo_det || !in_sequence) return status;
    u32 vid = colo_snd_voice(id);
    if (vid == 0xFFFFFFFFu) return status;
    struct sound* s = sound_find(id, vid, 1);
    if (s->over) return 0;
    if (colo_clock_tenths() <= NORMAL_SPEED) return status;
    s32 left = colo_snd_left(id);
    if (left < 0) return status;
    u64 game = (u64)(colo_retrace_count() - s->retrace) * TICKS_PER_RETRACE, real = colo_time_ticks() - s->start;
    /* (sound effects that keep pace with fast-forward, host/audio.c, have played that much more of their samples) */
    const double played = (double)real * colo_effects_tenths() / NORMAL_SPEED;
    if ((double)game < played + left * TICKS_PER_SAMPLE) return status;
    s->over = 1;
    if (getenv("COLO_BATTLE_SPEED_LOG"))
        colo_log("battle speed: sound %x over after %.3f s of game time, %.3f s played, %.3f s left to play, retrace %u\n", id,
                 (double)game / COLO_TICKS_PER_SECOND, played / COLO_TICKS_PER_SECOND, left / 32000.0, colo_retrace_count());
    return 0;
}

/* the game stops a sound: not one that is over here, while it plays on */
static int sound_plays_on(u32 id)
{
    u32 vid = colo_snd_voice(id);
    struct sound* s = vid == 0xFFFFFFFFu ? NULL : sound_find(id, vid, 0);
    if (!s || !s->over || __real_GSsndGetStatus(id) != 2) return 0;
    if (getenv("COLO_BATTLE_SPEED_LOG")) colo_log("battle speed: sound %x plays on, %.3f s after it started\n", id, (double)(colo_time_ticks() - s->start) / COLO_TICKS_PER_SECOND);
    return 1;
}
#if COLO_XD
extern u32 __real_GSsndClose(u32 id);
u32 __wrap_GSsndClose(u32 id) { return sound_plays_on(id) ? 1 : __real_GSsndClose(id); }
#else
extern void __real_soundKill(u32 id);
void __wrap_soundKill(u32 id) { if (!sound_plays_on(id)) __real_soundKill(id); }
/* a part of a sequence plays on (1) or is over (0), once a frame */
extern u8 __real_wazaSequenceEntryUpdate(gptr entry, s32 elapsed);
u8 __wrap_wazaSequenceEntryUpdate(gptr entry, s32 elapsed)
{
    in_sequence = 1;
    u8 playing = __real_wazaSequenceEntryUpdate(entry, elapsed);
    in_sequence = 0;
    return playing;
}
#endif

/* a sequence's sound effect: not while it is being skipped */
u8 colo_battle_sound_ok(void) { return !skipping; }

/* A sequence's music. A part of a sequence can play a jingle (an ME: the sound part's flag 1) rather than a sound: the
 * part starts it in a thread of its own, which pauses the music, plays the jingle to its end and brings the music back
 * (XD's SoundEntry::Start, soundOpenPlayME; Colosseum's wazaSequenceEntryStart, std130_soundUnk_801653cc), and keeps
 * that thread in gSoundThread (Colosseum lbl_8047B408). The jingle at the start of a Colosseum round, under the
 * Colosseum's name in white letters ("Pyrite Colosseum-Final"), is one, in the floor's introduction sequence
 * (fightActionFlowKaisiPre: fightFloor_GetSyoukaiWzxDataId). Such a sequence ends with its trainer's motion, not with the
 * jingle (WazaSequence::Update, wazaSequenceUpdate: past its marker 2), and its end stops its parts, the jingle too
 * (SoundEntry::Stop's GSsndClose, Colosseum's soundKill); next the opponent says their line. At 1x the jingle is over
 * by then; on a fast clock the motion is over first, so the jingle was cut off under the line. A jingle is music, which
 * plays in real time: while one plays, the clock stays at normal speed, so its sequence ends where it would at 1x. */
#if COLO_XD
#define SEQUENCE_MUSIC_THREAD 0x804EB728u   /* gSoundThread */
#else
#define SEQUENCE_MUSIC_THREAD 0x8047B408u   /* lbl_8047B408 */
#endif
static int sequence_music(void)
{
    extern u8 GSthreadIsRunning(gptr thread);
    static int was_playing;
    static u64 started;
    const gptr thread = rd32(SEQUENCE_MUSIC_THREAD);
    const int playing = thread && (GSthreadIsRunning(thread) & 0xFF);
    if (getenv("COLO_BATTLE_SPEED_LOG") && playing != was_playing) {
        const u64 now = colo_time_ticks();
        if (playing) started = now;
        /* (no thread now: its part was stopped while the jingle played) */
        colo_log("battle speed: a sequence's music %s at frame %u, retrace %u, %.3f s, %.3f s after it started\n",
                 playing ? "starts" : thread ? "ends" : "is stopped with its sequence", GXPC_FrameCount(), colo_retrace_count(),
                 (double)now / COLO_TICKS_PER_SECOND, (double)(now - started) / COLO_TICKS_PER_SECOND);
    }
    was_playing = playing;
    return playing;
}

/* once a frame (VIWaitForRetrace) */
void colo_battle_speed_frame(void)
{
    if (!setting) read_setting();
    if (getenv("COLO_BATTLE_SPEED_LOG")) {   /* test aid: when each menu window takes the keys, to time a turn by */
        extern u32 windowGetActiveID(void);
        static u32 last_window = 0xFFFFFFFFu;
        u32 w = windowGetActiveID();
        if (w != last_window) colo_log("battle speed: window %x at retrace %u, %.3f s\n", w, colo_retrace_count(), (double)colo_time_ticks() / COLO_TICKS_PER_SECOND);
        last_window = w;
    }
    effects_frame();
    const int music = sequence_music();
    if (setting == NORMAL_SPEED) { seen = 0; return; }
    if (music) seen = held = hold = 0;   /* (a jingle plays in real time: above) */
    /* the gap between one sequence and the next is a frame or two: no slowing down for it */
    extern int colo_fps(void);
    const int unlimited = colo_fps() > 120;   /* (its frames are no part of a retrace one could count: whole ones are) */
    if (seen) { held = seen; hold = HOLD_FRAMES * (colo_fps() >= 120 && !unlimited ? 2 : 1); }
    else if (hold > 0) hold -= unlimited ? colo_vi_whole_frame() : 1;
    else held = 0;
    seen = 0;
    int speed = !held ? NORMAL_SPEED : setting > 0 ? setting : held & COLO_ANIM_SEQUENCE ? SKIP_SPEED : SKIP_BAR_SPEED;
    int skip = setting < 0 && (held & COLO_ANIM_SEQUENCE);
    if (speed != colo_battle_tenths && getenv("COLO_BATTLE_SPEED_LOG"))
        colo_log("battle speed: %d.%dx at frame %u, retrace %u, %.3f s\n", speed / NORMAL_SPEED, speed % NORMAL_SPEED, GXPC_FrameCount(),
                 colo_retrace_count(), (double)colo_time_ticks() / COLO_TICKS_PER_SECOND);
    colo_battle_tenths = speed;
    if (speed > NORMAL_SPEED) msg_boosted = 1;
    skipping = skip;
    if (skip) GXPC_SkipNextPresent(2);
}
