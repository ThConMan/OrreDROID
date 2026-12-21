/* Shadow aura (off unless COLO_SHADOW_AURA=1, host/shadowaura.c), XD: a Shadow Pokemon's black aura stays on it for the
 * whole battle once the player knows it is one (its fight Pokemon's dark out flag: set when the Snag Machine sees it,
 * or when the player's own is sent out), instead of only for that moment and in Hyper Mode. Colosseum's is
 * port_src/shadowaura.c.
 *
 * Each such Pokemon gets a copy of the sighting's sequence (0x3A) of its own on its sequence owner, under a kind no one
 * else asks for, never started, so the sequence system neither updates nor stops it and a move does not end it; the
 * frees of a turn's sequences after each action keep it (wazaSequenceSysFreeAllWaza), and the owner's own free frees
 * it. patches/series-xd/530-xd-shadow-aura.patch has the parts that reach into the sequence classes (colo_xd_aura_*,
 * wazaSequence.cpp and wazaSequenceSys.cpp) and calls colo_shadow_aura_frame each battle frame, after the game's own
 * sequences (floor.cpp's _floorUpdateWazaSequence). What the aura starts rolls from its own numbers.
 *
 * Compiled like game code (befix). */
#include "dolphin/types.h"

extern void* fightFloorGetValidFightSidePtr(void* floor, u16 side);
extern void* fightSideGetValidFightTrainerPtr(void* side, u16 index);
extern void* fightTrainerGetValidFightOutPokemonPtr(void* trainer, u16 slot);
extern void* fightOutPokemonGetPokemonPtr(void* fightOutPokemon);
extern void* fightOutPokemon_GetFightPokemonPtr(void* fightOutPokemon);
extern void* fightOutPokemon_GetSequencePtr(void* fightOutPokemon);
extern u8 fightPokemon_GetDarkOutFlag(void* fightPokemon);
extern u8 pokemonIsDarkPokemon(void* pokemon);
extern u16 pokemon_GetHp(void* pokemon);
extern void* Sequence_GetWaza(void* owner, u16 wazaID, u16 kind);

/* patches/series-xd/530-xd-shadow-aura.patch */
extern void* colo_xd_aura_load(void* owner);
extern void colo_xd_aura_restart(void* seq);
extern void colo_xd_aura_halt(void* seq);
extern void colo_xd_aura_step(void* seq);
extern void* colo_xd_aura_next_owner(void* owner);
extern s32 colo_xd_aura_owner_valid(void* owner);
extern s32 colo_xd_aura_owner_visible(void* owner);
extern void colo_xd_aura_frame_begin(void);   /* patches/series-xd/690-xd-shadow-aura-depth.patch */
extern void colo_xd_aura_frame_end(void);

/* host/shadowaura.c */
extern s32 colo_shadow_aura_on(void);
extern void colo_shadow_aura_note(u32 what, u32 a, u32 b, u32 c);

enum { MAX_OUT = 8 };

static void* aura_of(void* owner) { return Sequence_GetWaza(owner, 0x3A, 0xA4); }

/* the auras playing now (a loaded one not here is halted) */
static void* running[MAX_OUT];
static int is_running(void* seq)
{
    u32 k;
    for (k = 0; k < MAX_OUT; k++) {
        if (running[k] == seq) return 1;
    }
    return 0;
}
static void set_running(void* seq, int on)
{
    u32 k;
    for (k = 0; k < MAX_OUT; k++) {
        if (on ? running[k] == 0 : running[k] == seq) {
            running[k] = on ? seq : 0;
            return;
        }
    }
}

/* each battle frame, after the game's own sequences */
void colo_shadow_aura_frame(void)
{
    void* shown[MAX_OUT];
    u32 count = 0;
    u16 side;
    u32 i;
    void* owner;

    if (!colo_shadow_aura_on()) return;
    colo_xd_aura_frame_begin();

    /* forget those freed with their owners since */
    for (i = 0; i < MAX_OUT; i++) {
        s32 found = 0;
        if (running[i] == 0) continue;
        for (owner = colo_xd_aura_next_owner(0); owner != 0; owner = colo_xd_aura_next_owner(owner)) {
            if (aura_of(owner) == running[i]) found = 1;
        }
        if (!found) running[i] = 0;
    }

    /* the owners of the Shadow Pokemon out now that the player knows are */
    for (side = 0; side < 2; side++) {
        void* sidePtr = fightFloorGetValidFightSidePtr(0, side);
        u16 t;
        for (t = 0; sidePtr != 0 && t < 2; t++) {
            void* trainer = fightSideGetValidFightTrainerPtr(sidePtr, t);
            u16 slot;
            for (slot = 0; trainer != 0 && slot < 2 && count < MAX_OUT; slot++) {
                void* out = fightTrainerGetValidFightOutPokemonPtr(trainer, slot);
                void* pokemon;
                void* fight;
                if (out == 0) continue;
                pokemon = fightOutPokemonGetPokemonPtr(out);
                if (pokemon == 0 || !pokemonIsDarkPokemon(pokemon) || pokemon_GetHp(pokemon) == 0) continue;
                fight = fightOutPokemon_GetFightPokemonPtr(out);
                if (fight == 0 || !fightPokemon_GetDarkOutFlag(fight)) continue;
                owner = fightOutPokemon_GetSequencePtr(out);
                if (owner != 0 && colo_xd_aura_owner_valid(owner)) shown[count++] = owner;
            }
        }
    }

    /* every owner: its aura on while it shows one and is seen, off otherwise */
    for (owner = colo_xd_aura_next_owner(0); owner != 0; owner = colo_xd_aura_next_owner(owner)) {
        void* seq;
        u32 k;
        s32 wanted = 0;
        for (k = 0; k < count; k++) {
            if (shown[k] == owner) wanted = 1;
        }
        seq = aura_of(owner);
        if (wanted && colo_xd_aura_owner_visible(owner)) {
            if (seq == 0) {
                seq = colo_xd_aura_load(owner);
                if (seq == 0) continue;
                colo_shadow_aura_note(5, 0, 0, 0);
            }
            if (!is_running(seq)) {
                colo_xd_aura_restart(seq);
                set_running(seq, 1);
                colo_shadow_aura_note(3, 0, 0, 0);
            }
            colo_xd_aura_step(seq);
        } else if (seq != 0 && is_running(seq)) {
            colo_xd_aura_halt(seq);
            set_running(seq, 0);
            colo_shadow_aura_note(4, 0, (u32)wanted, 0);
        }
    }
    /* layer 4 keeps the depth of what is drawn before it while only an aura has a Pokemon on it (690's) */
    colo_xd_aura_frame_end();
}
