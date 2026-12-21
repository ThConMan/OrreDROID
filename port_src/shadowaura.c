/* Shadow aura (off unless COLO_SHADOW_AURA=1, host/shadowaura.c): a Shadow Pokemon's black aura stays on it for the whole battle once
 * it is known to be one, as when Rui first sees it, instead of only for that moment and in Hyper Mode.
 *
 * The game shows the aura with a sequence of its own (0x3A, the "identify" one fightOutPokemonDarkPokemonEffect plays:
 * the aura effect and its particles), loaded onto the Pokemon's sequence owner, played once and freed. Here each Shadow
 * Pokemon in the battle that the player knows is one (its fight Pokemon's 0xD1, set when Rui sees it or the player's own
 * is sent out) gets a copy of that sequence of its own, loaded onto the same owner the same way (fn_801DDD28) but under a
 * key no one else asks for (AURA_VARIANT), so nothing the game plays, stops or waits for by its key ever finds it. It is
 * never the owner's current sequence and stays marked inactive, so the owner's update (fn_801DD158) passes it by and a
 * move started on the Pokemon does not stop it: the aura goes on through moves, Hyper Mode and the rest. Each battle
 * frame (fn_801EF488, patches/series/300-shadow-aura.patch) steps it as wazaSequenceUpdate steps a sequence's entries,
 * without its sound or anything that would touch the Pokemon itself, and starts it over when it ends. It is on the
 * owner's list, so it is drawn with the owner and freed with it, as the owner's other sequences are.
 *
 * It looks as it does when Rui sees the Pokemon: the game starts 0x3A with the Pokemon drawn after the aura's particles
 * (wazaSequencePokemonMotionStart, from the sequence's flag 2), so the Pokemon stands in front of its aura, and the aura
 * shows around it rather than over its face. While no sequence of the game's is playing, the Pokemon is drawn so here
 * too; during a move the game's own order stands (aura_draw_order).
 *
 * Its random numbers are its own: everything it starts, and every generator and particle that comes of them, rolls from a
 * generator of its own (host/shadowaura.c), so the battle's rolls are the same with the aura on or off.
 *
 * Compiled like game code (befix). */
#include "game/battle/battle_waza_types.h"

extern void fn_801DDEE4(void* owner, u16 group, u16 type, u8 variant, u32* resourceGroup, u32* resourceId);
extern void* GSresGetResource(u32 group, u32 resource);
extern WazaSequence* wazaSequenceAllocNode(void);
extern u8 wazaSequenceLoadData(void* sequence, void* resource);
extern void wazaSequenceFree(void* obj);
extern u8 wazaSequenceEntryStart(void* entry);
extern u8 wazaSequenceEntryUpdate(void* entry, s32 elapsed);
extern u8 wazaSequenceEntryStop(void* entry, BOOL immediate);
extern void* fightFloorGetValidFightSidePtr(u32 floor, u32 side);
extern void* fightSideGetValidFightTrainerPtr(void* side, u32 index);
extern void* fightTrainerGetValidFightOutPokemonPtr(void* trainer, u32 slot);
extern void* fightOutPokemonGetPokemonPtr(void* fightOutPokemon);
extern void* pokemonGetStatus(void* pokemon, u32 a, u32 selector, u32 index);
extern u8 pokemonIsDarkPokemon(void* pokemon);
extern u16 pokemonBiosGetHp(void* pokemon);
extern u32 GSmodelGetVisibility(void* model);
extern s32 fn_80118DA8(u8* particle);   /* a particle node's generators' longest life left: 1 once they stop making
                                          * particles, 0 once those have faded too */
/* fn_800E3CC8 / fn_800E3CBC (battle_waza_types.h): set / whether the model is drawn after the first pass's particles */
/* fn_8017B2CC (battle_waza_types.h): an archive's state, 0 loaded, 1 loading, -1 not in a slot */
extern s32 fn_8017B3E4(u32 fileHandle);   /* start loading an archive into its slot */
extern u8 lbl_80467CC0[];   /* the sequence owners: +0 the first, +4 how many (0x8C each) */
extern u8 fightIsBattleActive(void);
/* patches/series/690-shadow-aura-depth.patch (gs_model_main.c): whether GSmodelDrawAll draws one of these models in the
 * slot, and whether another */
extern void colo_models_in_slot(u8 slot, struct GSmodel** models, u32 count, s32* mine, s32* others);

/* host/shadowaura.c */
extern s32 colo_shadow_aura_on(void);
extern u32 colo_shadow_aura_rolls_begin(void);
extern void colo_shadow_aura_rolls_end(u32 own);
extern void colo_shadow_aura_note(u32 what, u32 a, u32 b, u32 c);

enum {
    AURA_SEQUENCE = 0x3A,   /* fightOutPokemonDarkPokemonEffect's first: the aura when the Pokemon is seen to be one */
    AURA_TYPE = 4,          /* its kind of sequence, as the game loads it (fn_801DDD28(owner, 0x3A, 4, 0)) */
    AURA_VARIANT = 0xA0A4,  /* the key it is kept under: no sequence of the game's has it */
    MAX_OUT = 8
};

/* the sequence's entries: what it starts (the aura effect, its particles), not what would change the Pokemon or be heard */
static int aura_entry(WazaSequenceNode* node)
{
    /* 3: particles, the aura itself (0x3A's six generators go on until they are killed). Not 1: the timing that ends
     * the sequence (171 frames for 0x3A), so the aura doesn't; 2: a model of its own; 4: screen and colour filters (0x3A's
     * darken the scene and the Pokemon); 5: sound; 6: the owner's visibility and texture animations */
    return node->kind == 3;
}

static void dump(WazaSequence* seq)
{
    WazaSequenceNode* node;
    colo_shadow_aura_note(0x100, seq->flags, (u32)seq->kind, seq->cameraActive);
    for (node = seq->firstNode; node != NULL; node = node->next) {
        colo_shadow_aura_note(0x101, (u32)node->kind | ((u32)node->resourceId << 8),
                              (u32)node->startTime | ((u32)node->timing[node->timingIndex - 1] << 16),
                              (u32)node->animation);
    }
}

/* the aura's own copy of the sequence on this owner, loaded as fn_801DDD28 loads one: only from a file the battle has */
static WazaSequence* aura_load(WazaSequenceOwner* owner)
{
    u32 group = 0;
    u32 id = 0;
    void* resource;
    WazaSequence* seq;

    fn_801DDEE4(owner, AURA_SEQUENCE, AURA_TYPE, 0, &group, &id);
    if (group == 0 || id == 0) return NULL;
    /* the file, as sequenceWaitResource has it loaded, but without waiting: the game frees it once its own copy of the
     * sequence is gone, so the aura asks for it and comes back on a later frame */
    {
        static u32 asked;
        s32 state = fn_8017B2CC(group);
        resource = state == 0 ? GSresGetResource(group, id) : NULL;
        if (resource == NULL) {
            if (state != 1 && (asked++ % 60) == 0) {
                fn_8017B3E4(group);
                colo_shadow_aura_note(6, (u32)owner->id, group, (u32)state);
            }
            return NULL;
        }
    }
    seq = wazaSequenceAllocNode();
    if (seq == NULL) return NULL;
    seq->moveIndex = AURA_SEQUENCE;
    seq->animationMode = AURA_VARIANT;
    *(u16*)((u8*)seq + 0x30) = (u16)group;
    seq->owner = owner;
    {
        u32 own = colo_shadow_aura_rolls_begin();
        u8 loaded = wazaSequenceLoadData(seq, resource);
        colo_shadow_aura_rolls_end(own);
        if (!loaded) {
            /* on the list for a moment, so its free unlinks it as it would any other */
            seq->next = owner->sequenceList;
            if (owner->sequenceList != NULL) owner->sequenceList->previous = seq;
            seq->previous = NULL;
            owner->sequenceList = seq;
            wazaSequenceFree(seq);
            return NULL;
        }
    }
    seq->active = 0;
    seq->stopping = 0;
    seq->cameraActive = 0;
    seq->state = 0;
    seq->previous = NULL;
    seq->next = owner->sequenceList;
    if (owner->sequenceList != NULL) owner->sequenceList->previous = seq;
    owner->sequenceList = seq;
    {
        WazaSequenceNode* node;
        for (node = seq->firstNode; node != NULL; node = node->next) node->runtimeState = 2;
    }
    dump(seq);
    colo_shadow_aura_note(1, (u32)owner->id, group, id);
    return seq;
}

/* from its first entry again, as wazaSequenceStart starts a loaded sequence over */
static void aura_restart(WazaSequence* seq)
{
    WazaSequenceNode* node;
    for (node = seq->firstNode; node != NULL; node = node->next) node->runtimeState = aura_entry(node) ? 0 : 2;
    seq->state = 0;
}

/* whether a sequence of the game's is playing on any owner (a move, a sighting, ...) */
static int any_playing(void)
{
    WazaSequenceOwner* owner = *(WazaSequenceOwner**)lbl_80467CC0;
    u32 k;
    for (k = 0; k < *(u16*)(lbl_80467CC0 + 4); k++, owner++) {
        if (owner->active && owner->currentSequence != NULL) return 1;
    }
    return 0;
}

/* the Pokemon the auras drew in front of them in the last battle frame */
static struct GSmodel* in_front[MAX_OUT];
static u32 in_front_count;

/* the Pokemon drawn in front of its aura, as 0x3A draws it. Drawn so, it comes after every particle of the first pass, not
 * only its aura's, so only while no sequence of the game's is playing: while one is, the Pokemon is drawn as the game
 * draws it (as its own sequence says, or as usual for another's), and a move's effects on or around it draw as they
 * always have */
static void aura_draw_order(WazaSequence* seq, u8 on)
{
    WazaSequenceOwner* owner = seq->owner;
    if (owner->model == NULL || owner->currentSequence != NULL) return;
    if ((seq->flags & 2) == 0) return;
    if (on && any_playing()) on = 0;
    if ((fn_800E3CBC(owner->model) != 0) != (on != 0)) fn_800E3CC8(owner->model, on);
    if (on && in_front_count < MAX_OUT) in_front[in_front_count++] = owner->model;
}

/* GSgfxDrawScene (690): whether the second pass keeps the first's depth. The game clears it there, so what the second pass
 * draws is drawn over everything: right for the moment Rui sees the Pokemon, with the camera on it, but the aura keeps
 * the Pokemon there all battle, where a trainer standing in front of it must still hide it. So while the auras' Pokemon
 * are the only models drawn there and no sequence of the game's plays, the depth stays: the Pokemon is still drawn after
 * its aura's particles, and what is in front of it still hides it */
s32 colo_shadow_aura_keeps_depth(void)
{
    s32 mine, others;
    if (!colo_shadow_aura_on() || in_front_count == 0 || !fightIsBattleActive() || any_playing()) return 0;
    colo_models_in_slot(1, in_front, in_front_count, &mine, &others);
    return mine && !others;
}

/* stopped, its particles gone: the Pokemon is hidden or no longer shows it */
static void aura_halt(WazaSequence* seq)
{
    WazaSequenceNode* node;
    aura_draw_order(seq, 0);
    for (node = seq->firstNode; node != NULL; node = node->next) wazaSequenceEntryStop(node, TRUE);
    for (node = seq->firstNode; node != NULL; node = node->next) {
        if (node->kind == 3 && node->state == 0 && node->resource != NULL) gsParticleKill((u8*)node->resource, 1);
    }
}

/* the auras playing now (a loaded one not here is halted) */
static WazaSequence* running[MAX_OUT];
static int is_running(WazaSequence* seq)
{
    u32 k;
    for (k = 0; k < MAX_OUT; k++) {
        if (running[k] == seq) return 1;
    }
    return 0;
}
static void set_running(WazaSequence* seq, int on)
{
    u32 k;
    for (k = 0; k < MAX_OUT; k++) {
        if (on ? running[k] == NULL : running[k] == seq) {
            running[k] = on ? seq : NULL;
            return;
        }
    }
}

/* one step, as wazaSequenceUpdate steps the entries; over again once none is left or its timing says it is done */
static void aura_step(WazaSequence* seq)
{
    WazaSequenceNode* node;
    s32 elapsed = GSgetFrameStep();
    s32 live = 0;
    u32 own = colo_shadow_aura_rolls_begin();

    aura_draw_order(seq, 1);
    seq->state += elapsed;
    for (node = seq->firstNode; node != NULL; node = node->next) {
        switch (node->runtimeState) {
        case 0:
            if (node->startTime <= (s32)seq->state) {
                if (wazaSequenceEntryStart(node)) live++;
            } else {
                node->currentTime = node->startTime;
                live++;
            }
            break;
        case 1:
            /* a generator spent (no more particles from it): another started at once while its particles fade, so the
             * aura never thins out (waiting until they have all faded leaves it bare for a second every few seconds) */
            if (node->kind == 3 && node->particle != NULL && fn_80118DA8((u8*)node->particle) <= 1) {
                if (wazaSequenceEntryStart(node)) live++;
                break;
            }
            if (wazaSequenceEntryUpdate(node, elapsed) == 0) {
                wazaSequenceEntryStop(node, FALSE);
            } else {
                live++;
            }
            break;
        }
    }
    if (live == 0 || seq->stopping != 0) {
        colo_shadow_aura_note(2, (u32)seq->owner->id, seq->state, (u32)seq->stopping | (live << 8));
        aura_halt(seq);
        aura_restart(seq);
        seq->stopping = 0;
    }
    colo_shadow_aura_rolls_end(own);
}

/* whether a sequence is an aura's: the game's frees of a turn's sequences (wazaSequenceSysFreeAll after each action,
 * fn_801DA83C at the end of a turn) keep it, so the aura goes on (the owner's own free, fn_801DD3E4, still frees it) */
s32 colo_shadow_aura_is(void* sequence)
{
    WazaSequence* seq = (WazaSequence*)sequence;
    return seq->moveIndex == AURA_SEQUENCE && seq->animationMode == AURA_VARIANT;
}

static WazaSequence* aura_of(WazaSequenceOwner* owner)
{
    return (WazaSequence*)GetWaza__12NullSequenceCFUsUs(owner, AURA_SEQUENCE, AURA_VARIANT);
}

/* each battle frame, after the game's own sequences (fn_801EF488) */
void colo_shadow_aura_frame(void)
{
    WazaSequenceOwner* shown[MAX_OUT];
    u32 count = 0;
    u32 side;
    u32 i;
    WazaSequenceOwner* owner;

    if (!colo_shadow_aura_on()) return;
    in_front_count = 0;

    /* forget those freed with their owners since */
    for (i = 0; i < MAX_OUT; i++) {
        WazaSequence* seq = running[i];
        u32 k;
        s32 found = 0;
        if (seq == NULL) continue;
        owner = *(WazaSequenceOwner**)lbl_80467CC0;
        for (k = 0; k < *(u16*)(lbl_80467CC0 + 4); k++, owner++) {
            if (owner->active && aura_of(owner) == seq) found = 1;
        }
        if (!found) running[i] = NULL;
    }

    /* the owners of the Shadow Pokemon out now that the player knows are */
    for (side = 0; side < 2; side++) {
        void* sidePtr = fightFloorGetValidFightSidePtr(0, side);
        u32 t;
        for (t = 0; sidePtr != NULL && t < 2; t++) {
            void* trainer = fightSideGetValidFightTrainerPtr(sidePtr, t);
            u32 slot;
            for (slot = 0; trainer != NULL && slot < 2 && count < MAX_OUT; slot++) {
                void* out = fightTrainerGetValidFightOutPokemonPtr(trainer, slot);
                void* pokemon;
                void* fight;
                if (out == NULL) continue;
                pokemon = fightOutPokemonGetPokemonPtr(out);
                if (pokemon == NULL || !pokemonIsDarkPokemon(pokemon) || pokemonBiosGetHp(pokemon) == 0) continue;
                fight = pokemonGetStatus(out, 0, 0xD6, 0);
                if (fight == NULL || pokemonGetStatus(fight, 0, 0xD1, 0) == NULL) continue;
                owner = (WazaSequenceOwner*)pokemonGetStatus(out, 0, 0xEE, 0);
                if (owner != NULL && owner->active) shown[count++] = owner;
            }
        }
    }

    /* every owner: its aura on while it shows one and is seen, off otherwise */
    owner = *(WazaSequenceOwner**)lbl_80467CC0;
    for (i = 0; i < *(u16*)(lbl_80467CC0 + 4); i++, owner++) {
        WazaSequence* seq;
        u32 k;
        s32 wanted = 0;
        if (!owner->active) continue;
        for (k = 0; k < count; k++) {
            if (shown[k] == owner) wanted = 1;
        }
        seq = aura_of(owner);
        if (wanted && (owner->flags & 1) == 1 && owner->model != NULL && GSmodelGetVisibility(owner->model)) {
            if (seq == NULL) seq = aura_load(owner);
            if (seq == NULL) continue;
            if (!is_running(seq)) {   /* from the start */
                aura_restart(seq);
                seq->stopping = 0;
                set_running(seq, 1);
                colo_shadow_aura_note(3, (u32)owner->id, 0, 0);
            }
            aura_step(seq);
        } else if (seq != NULL && is_running(seq)) {
            aura_halt(seq);
            set_running(seq, 0);
            colo_shadow_aura_note(4, (u32)owner->id, (u32)wanted, (u32)owner->flags);
        }
    }
}
