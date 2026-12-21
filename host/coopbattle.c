/* Split-screen co-op in battle, both games: with player 2 joined, the battle is one screen and each player chooses for
 * one Pokémon. The player's side asks its Pokémon for their actions one by one (fightMenuFightTrainerGcHeroOpenMenu: for
 * each, fightFloorSetMenuFightAction sets up its menus, then the command menu, the moves, the target, the bag or the
 * party); the first Pokémon's are player 1's and the second's player 2's, whose controller is then the game's first
 * controller (host/pad.cpp colo_coop_shared_pad 2: its buttons, sticks and triggers in place of player 1's, a button only
 * once it has been let go since the turn changed hands). B from the second Pokémon goes back to the first, and to
 * player 1. A replacement for a fainted Pokémon asked with nobody named (fightMenuFightTrainerGcHeroSelectIrekaeFightPokemon
 * from the turn's end) is player 2's when only the second place is empty. A single battle is player 1's, and so are
 * online battles and the GBA heroes' menus. "Player 2 chooses" shows while it's player 2's turn, and a turn with no
 * second Pokémon out (a single battle, a party of one) says that player 1 chooses. */
#include "colo.h"
#include <stdlib.h>

extern int colo_coop_joined(void);                 /* host/coop.c, host/xd/coop.c */
extern int colo_online_enabled(void);
extern int colo_coop_shared_pad;                    /* host/pad.cpp */
extern void GXPC_ExtOverlaySet(int panel, const char* text);
extern gptr fightTrainerGetValidFightOutPokemonPtr(gptr trainer, u32 slot);

static gptr choosing;        /* the trainer whose actions the menus ask for, 0: none */

static void drive(int p2)
{
    const int was = colo_coop_shared_pad == 2;
    colo_coop_shared_pad = p2 ? 2 : 0;
    if (p2 != was) {
        GXPC_ExtOverlaySet(0, p2 ? "Player 2 chooses" : "");
        colo_log("coop: battle choice is player %d's\n", p2 ? 2 : 1);
    }
}

static int on(void) { return colo_coop_joined() && !colo_online_enabled(); }

extern u32 __real_fightMenuFightTrainerGcHeroOpenMenu(gptr trainer, u32 side, u32 cancel);
u32 __wrap_fightMenuFightTrainerGcHeroOpenMenu(gptr trainer, u32 side, u32 cancel)
{
    /* online co-op's battles (host/netcoop.c): this game's player's Pokemon here, the other's from their game */
    extern int colo_netcoop_battle(void);
    extern u32 colo_netcoop_menu(gptr trainer, u32 side, u32 cancel, u32 (*real)(gptr, u32, u32));
    if (colo_netcoop_battle()) return colo_netcoop_menu(trainer, side, cancel, __real_fightMenuFightTrainerGcHeroOpenMenu);
    if (!on()) return __real_fightMenuFightTrainerGcHeroOpenMenu(trainer, side, cancel);
    const gptr kept = choosing;
    choosing = trainer;
    /* not enough Pokémon for both (a party of one, or a single battle): player 1 chooses, and it's said */
    const int short_side = !fightTrainerGetValidFightOutPokemonPtr(trainer, 1);
    if (short_side) GXPC_ExtOverlaySet(0, "No Pokemon out for player 2: player 1 chooses");
    const u32 r = __real_fightMenuFightTrainerGcHeroOpenMenu(trainer, side, cancel);
    choosing = kept;
    drive(0);
    if (short_side) GXPC_ExtOverlaySet(0, "");
    return r;
}

/* the menus are set up for this Pokémon next: whose turn it is */
extern void __real_fightFloorSetMenuFightAction(gptr floor, gptr pokemon, gptr action);
void __wrap_fightFloorSetMenuFightAction(gptr floor, gptr pokemon, gptr action)
{
    if (choosing && on()) {
        const gptr second = fightTrainerGetValidFightOutPokemonPtr(choosing, 1);
        if (getenv("COLO_COOP_DEBUG")) colo_log("coop: battle menus for %08x (second %08x)\n", pokemon, second);
        drive(pokemon && second == pokemon);
    }
    __real_fightFloorSetMenuFightAction(floor, pokemon, action);
}

#if COLO_XD
typedef s16 Pick;
#else
typedef s32 Pick;
#endif
extern Pick __real_fightMenuFightTrainerGcHeroSelectIrekaeFightPokemon(gptr trainer, gptr pokemon, u32 side, u32 cancel, u32 nested);
Pick __wrap_fightMenuFightTrainerGcHeroSelectIrekaeFightPokemon(gptr trainer, gptr pokemon, u32 side, u32 cancel, u32 nested)
{
    if (pokemon || choosing || !on()) return __real_fightMenuFightTrainerGcHeroSelectIrekaeFightPokemon(trainer, pokemon, side, cancel, nested);
    const int p2 = fightTrainerGetValidFightOutPokemonPtr(trainer, 0) && !fightTrainerGetValidFightOutPokemonPtr(trainer, 1);
    drive(p2);
    const Pick r = __real_fightMenuFightTrainerGcHeroSelectIrekaeFightPokemon(trainer, pokemon, side, cancel, nested);
    drive(0);
    return r;
}

/* ---- both players' trainers on the field ----
 * In a battle the two players fight together (split screen, or online co-op's), the other player's hero stands beside
 * this player's: the battle grid (battleGridUpdate) puts the side's one trainer at the middle of the two Pokémon, and
 * each player's hero goes from there toward their own Pokémon (the first is player 1's, the host's online), most of
 * the way to that Pokémon's place. The other's model is a trainer model of their hero the battle doesn't know of:
 * it turns as this player's does, shows and hides with it, and throws the Poké Ball of its player's Pokémon (the
 * throw plays on it instead: fightTrainerBallThrowEffect). A menu over the battle lets go of every model
 * (wazaSequenceSysRelease) and remakes the battle's own, then lays out the grid again, which makes this one again.
 * It's only shown: the battle's choices, random numbers and what both games check stay as they were. */
#if !COLO_XD   /* XD's is below */
extern int colo_netcoop_battle(void);
extern int colo_netcoop_slot(void);
static int together(void) { return on() || colo_netcoop_battle(); }
static int my_place(void) { return colo_netcoop_battle() ? colo_netcoop_slot() : 0; }

static gptr partner;          /* the other player's trainer model (a sequence), 0: none yet */
static gptr hero_seq, hero_model, hero_trainer_at;   /* this player's, as the grid was laid out last */
static int laying, partner_failed;
static f32 center[3];         /* where the grid put this player's hero, before it's moved aside */

#define GRID 0x80466DE8u       /* the battle grid: 4 rows {trainer, Pokémon x2, u16 count, u8 mirrored, u8 depth} */
#define GRID_X 0x8047DF78u     /* a trainer's distance across, per grid distance */
#define GRID_PAIR 0x8047DF88u  /* a Pokémon's distance from the middle of a pair, per grid distance */
#define TRAINER_SEQUENCE 0x4C  /* fightTrainerGetStatus: the trainer's model */
extern u32 fightFloorGetStatus(u32, u32, u32, u32);
extern gptr fightTargetGetPtr(u32 type, u32 ptr, u32 param);
extern gptr fightSideGetValidFightTrainerPtr(gptr side, u16 index);
extern u8 fightTrainerIsGcHero(gptr trainer);
extern gptr fightTrainerGetStatus(gptr trainer, u32 slot, u32 field, u32 index);
extern void fightTrainerSetStatus(gptr trainer, u32 slot, u32 field, u32 index, u32 value);
extern gptr wazaSequenceOwnerGetModel(gptr seq);
extern u32 GSmodelGetVisibility(gptr model);
extern void GSmodelGetPosition(gptr model, gptr out);
extern void GSmodelGetRotation(gptr model, gptr out);
extern gptr __real_wazaSequenceTrainerCreate(u32 index);
extern void __real_wazaSequenceOwnerSetVisibility(gptr seq, u32 visible);
extern void __real_GSmodelSetPosition(gptr model, gptr pos);
extern void __real_GSmodelSetRotation(gptr model, gptr rot);
extern int colo_coop_partner_hero(void);   /* host/coop.c */
static const u16 BATTLE_MODEL[] = {1, 2, 3, 11, 10};   /* Wes, Brendan, May, Red, Leaf (host/player.c) */
static gptr seq_model(gptr seq) { return seq ? wazaSequenceOwnerGetModel(seq) : 0; }
static void seq_show(gptr seq, u32 v) { __real_wazaSequenceOwnerSetVisibility(seq, v); }
static gptr make_partner(void)
{
    int h = colo_coop_partner_hero();
    if (h < 0 || h >= (int)(sizeof BATTLE_MODEL / sizeof BATTLE_MODEL[0])) h = 0;
    return __real_wazaSequenceTrainerCreate(BATTLE_MODEL[h]);   /* not the play-as wrap: it would make this player's hero */
}
static void model_place(gptr model, gptr pos) { __real_GSmodelSetPosition(model, pos); }
static void model_turn(gptr model, gptr rot) { __real_GSmodelSetRotation(model, rot); }

#define GAP 0.7f   /* of the way from the middle to the Pokémon's place: both stay in the battle's wider shots */
static gptr scratch_v;
static gptr v3(int i) { if (!scratch_v) scratch_v = colo_low_alloc(0x40); return scratch_v + (u32)i * 16; }

/* this player's trainer in the battle: the side's GC hero */
static gptr hero_trainer(void)
{
    const u32 side_id = fightFloorGetStatus(0, 0, 0x14, 0);
    for (u32 type = 4; type <= 5; type++) {
        const gptr side = fightTargetGetPtr(type, 0, side_id);
        for (u16 i = 0; side && i < 2; i++) {
            const gptr t = fightSideGetValidFightTrainerPtr(side, i);
            if (t && fightTrainerIsGcHero(t) == 1) return t;
        }
    }
    return 0;
}

/* how far across (z) each player's hero stands from the middle: toward their own Pokémon's place */
static f32 aside(int place)
{
    s8 mirrored = 0;
    for (u32 i = 0; i < 4; i++) if (rd32(GRID + i * 16) == hero_seq) mirrored = (s8)rd8(GRID + i * 16 + 14);
    const f32 per = rdf32(GRID_X);
    f32 x = center[0] < 0 ? -center[0] : center[0];
    f32 d = per != 0 ? x / per * rdf32(GRID_PAIR) * GAP : 0;
    /* the grid: unmirrored, the first Pokémon at +z and the second at -z; mirrored the other way round */
    const int first_plus = mirrored == 0;
    return (place == 0) == first_plus ? d : -d;
}

static void place_both(void)
{
    if (!hero_model) return;
    const int mine = my_place();
    f32 p[3] = {center[0], center[1], center[2] + aside(mine)};
    wrf32(v3(0), p[0]); wrf32(v3(0) + 4, p[1]); wrf32(v3(0) + 8, p[2]);
    model_place(hero_model, v3(0));
    const gptr pm = seq_model(partner);
    if (!pm) return;
    p[2] = center[2] + aside(1 - mine);
    wrf32(v3(1), p[0]); wrf32(v3(1) + 4, p[1]); wrf32(v3(1) + 8, p[2]);
    model_place(pm, v3(1));
    GSmodelGetRotation(hero_model, v3(2));
    model_turn(pm, v3(2));
}

extern void __real_battleGridUpdate(void);
void __wrap_battleGridUpdate(void)
{
    hero_seq = hero_model = 0;
    const gptr t = together() ? hero_trainer() : 0;
    if (t) {
        hero_trainer_at = t;
        hero_seq = fightTrainerGetStatus(t, 0, TRAINER_SEQUENCE, 0);
        hero_model = seq_model(hero_seq);
        if (hero_model && !partner && !partner_failed) {
            partner = make_partner();
            partner_failed = !partner;
            colo_log("coop: the other player's trainer in battle: %s\n", partner ? "made" : "couldn't be made");
            if (partner) seq_show(partner, GSmodelGetVisibility(hero_model));
        }
    }
    laying = hero_model != 0;
    __real_battleGridUpdate();
    laying = 0;
    if (hero_model) place_both();
}

/* the grid places this player's hero: where it put them is the middle, and both stand aside from it */
void __wrap_GSmodelSetPosition(gptr model, gptr pos)
{
    if (laying && model == hero_model && pos) {
        center[0] = rdf32(pos); center[1] = rdf32(pos + 4); center[2] = rdf32(pos + 8);
        place_both();
        return;
    }
    __real_GSmodelSetPosition(model, pos);
}

void __wrap_GSmodelSetRotation(gptr model, gptr rot)
{
    __real_GSmodelSetRotation(model, rot);
    if (partner && hero_model && model == hero_model && rot) model_turn(seq_model(partner), rot);
}

void __wrap_wazaSequenceOwnerSetVisibility(gptr seq, u32 visible)
{
    __real_wazaSequenceOwnerSetVisibility(seq, visible);
    if (partner && seq && seq == hero_seq) __real_wazaSequenceOwnerSetVisibility(partner, visible);
}

/* every model goes (a menu over the battle, the battle's end): the other player's with them */
extern void __real_wazaSequenceSysRelease(void);
void __wrap_wazaSequenceSysRelease(void)
{
    partner = hero_seq = hero_model = 0;
    partner_failed = 0;
    __real_wazaSequenceSysRelease();
}
extern void __real_wazaSequenceSysInit(s32 count);
void __wrap_wazaSequenceSysInit(s32 count)
{
    partner = hero_seq = hero_model = 0;
    partner_failed = 0;
    __real_wazaSequenceSysInit(count);
}

/* the other player's Pokémon comes out (or goes back) from their own hero's throw */
extern void __real_fightTrainerBallThrowEffect(gptr trainer, gptr pokemon, u8 mode);
void __wrap_fightTrainerBallThrowEffect(gptr trainer, gptr pokemon, u8 mode)
{
    if (!partner || !trainer || trainer != hero_trainer_at || !together() ||
        fightTrainerGetValidFightOutPokemonPtr(trainer, (u32)(1 - my_place())) != pokemon) {
        __real_fightTrainerBallThrowEffect(trainer, pokemon, mode);
        return;
    }
    const gptr own = fightTrainerGetStatus(trainer, 0, TRAINER_SEQUENCE, 0);
    if (getenv("COLO_COOP_DEBUG") && mode == 0) colo_log("coop: the other player's hero throws\n");
    fightTrainerSetStatus(trainer, 0, TRAINER_SEQUENCE, 0, partner);
    __real_fightTrainerBallThrowEffect(trainer, pokemon, mode);
    fightTrainerSetStatus(trainer, 0, TRAINER_SEQUENCE, 0, own);
}
#endif

#if COLO_XD
/* ---- both players' trainers on the field (XD) ----
 * As Colosseum's above: the other player's hero stands beside this player's, each most of the way from the middle
 * toward their own Pokémon's place, and throws their Pokémon's ball. XD's grid places its models through their own
 * methods, and a menu over the battle puts every model back where it was rather than laying the grid out again, so
 * here both are placed after the grid is laid out and again each frame (where this player's hero was put aside
 * stays its place; anywhere else is a new middle), and the other's model is made again whenever it's missing. Its
 * model id is one past the table (host/xd/online.c colo_trainer_model gives that hero's archive). */
extern int colo_netcoop_battle(void);
extern int colo_netcoop_slot(void);
extern u8 fightIsFight(void);
static int together(void) { return (on() || colo_netcoop_battle()) && fightIsFight(); }
static int my_place(void) { return colo_netcoop_battle() ? colo_netcoop_slot() : 0; }

#define GRID 0x80478170u        /* gBattleGrid: 4 rows {trainer, Pokémon x2, u16 count, u8 mirrored, u8 depth} */
#define TRAINER_SEQUENCE 0x3544 /* FightTrainer::sequence */
#define SEQ_VISIBLE 6           /* NullSequence::m_visible */
#define COOP_MODEL 0x102        /* host/xd/online.c */
#define GAP 0.7f
extern gptr Sequence_LoadTrainer(u32 id);
extern void Sequence_SetVisibility(gptr seq, u32 visible);
extern void Sequence_GetPosition(gptr seq, gptr out);
extern void Sequence_SetPosition(gptr seq, gptr pos);
extern void Sequence_GetRotation(gptr seq, gptr out);
extern void Sequence_SetRotation(gptr seq, gptr rot);
extern gptr fightTrainer_GetSequencePtr(gptr trainer);
extern u8 fightTrainerIsGcHero(gptr trainer);

static gptr partner, gc_trainer, hero_seq;
static int partner_failed, have_last;
static f32 last_center[3], last_hero[3];
static gptr scratch_v;
static gptr v3(int i) { if (!scratch_v) scratch_v = colo_low_alloc(0x40); return scratch_v + (u32)i * 16; }
static void getv3(gptr v, f32* o) { o[0] = rdf32(v); o[1] = rdf32(v + 4); o[2] = rdf32(v + 8); }
static void setv3(gptr v, const f32* o) { wrf32(v, o[0]); wrf32(v + 4, o[1]); wrf32(v + 8, o[2]); }

static f32 aside(int place, const f32* center)
{
    s8 mirrored = 0;
    for (u32 i = 0; i < 4; i++) if (rd32(GRID + i * 16) == hero_seq) mirrored = (s8)rd8(GRID + i * 16 + 14);
    const f32 x = center[0] < 0 ? -center[0] : center[0];
    const f32 d = x / 65.0f * 30.0f * GAP;   /* battleGridUpdate: a trainer 65 across, a pair's Pokémon 30 from the middle */
    const int first_plus = mirrored == 0;
    return (place == 0) == first_plus ? d : -d;
}

static void arrange(int fresh)
{
    hero_seq = 0;
    if (!gc_trainer || !together() || fightTrainerIsGcHero(gc_trainer) != 1) return;
    hero_seq = fightTrainer_GetSequencePtr(gc_trainer);
    if (!hero_seq) return;
    if (!partner && !partner_failed) {
        partner = Sequence_LoadTrainer(COOP_MODEL);
        partner_failed = !partner;
        colo_log("coop: the other player's trainer in battle: %s\n", partner ? "made" : "couldn't be made");
    }
    f32 pos[3], center[3];
    Sequence_GetPosition(hero_seq, v3(0)); getv3(v3(0), pos);
    const f32 dx = pos[0] - last_hero[0], dy = pos[1] - last_hero[1], dz = pos[2] - last_hero[2];
    if (!fresh && have_last && dx * dx + dy * dy + dz * dz < 0.01f) memcpy(center, last_center, sizeof center);
    else memcpy(center, pos, sizeof center);
    const int mine = my_place();
    f32 p[3] = {center[0], center[1], center[2] + aside(mine, center)};
    setv3(v3(1), p); Sequence_SetPosition(hero_seq, v3(1));
    memcpy(last_center, center, sizeof center); memcpy(last_hero, p, sizeof p); have_last = 1;
    if (!partner) return;
    p[2] = center[2] + aside(1 - mine, center);
    setv3(v3(1), p); Sequence_SetPosition(partner, v3(1));
    Sequence_GetRotation(hero_seq, v3(2)); Sequence_SetRotation(partner, v3(2));
    const u8 shown = rd8(hero_seq + SEQ_VISIBLE);
    if (rd8(partner + SEQ_VISIBLE) != shown) Sequence_SetVisibility(partner, shown);
}

/* once a frame while sequences run (host/battlespeed.c) */
void colo_coop_battle_frame(void) { if (gc_trainer) arrange(0); }

extern void __real_battleGridUpdate(void);
void __wrap_battleGridUpdate(void)
{
    __real_battleGridUpdate();
    arrange(1);
}

/* this player's trainer, as the battle makes it */
extern void __real_fightTrainerCreate(gptr trainer, gptr hero, u16 id, u32 controller, gptr seq);
void __wrap_fightTrainerCreate(gptr trainer, gptr hero, u16 id, u32 controller, gptr seq)
{
    __real_fightTrainerCreate(trainer, hero, id, controller, seq);
    if (trainer && fightTrainerIsGcHero(trainer) == 1) gc_trainer = trainer;
}

static void forget(void) { partner = hero_seq = 0; partner_failed = 0; have_last = 0; }
extern void __real_wazaSequenceSysRelease(void);
void __wrap_wazaSequenceSysRelease(void) { forget(); __real_wazaSequenceSysRelease(); }
extern void __real_wazaSequenceSysInit(void);
void __wrap_wazaSequenceSysInit(void) { forget(); if (!fightIsFight()) gc_trainer = 0; __real_wazaSequenceSysInit(); }

extern void __real_fightTrainerBallThrowEffect(gptr trainer, gptr pokemon, u8 mode);
void __wrap_fightTrainerBallThrowEffect(gptr trainer, gptr pokemon, u8 mode)
{
    if (!partner || !trainer || trainer != gc_trainer || !together() || rd32(trainer + TRAINER_SEQUENCE) != fightTrainer_GetSequencePtr(trainer) ||
        fightTrainerGetValidFightOutPokemonPtr(trainer, (u32)(1 - my_place())) != pokemon) {
        __real_fightTrainerBallThrowEffect(trainer, pokemon, mode);
        return;
    }
    const gptr own = rd32(trainer + TRAINER_SEQUENCE);
    if (getenv("COLO_COOP_DEBUG") && mode == 0) colo_log("coop: the other player's hero throws\n");
    wr32(trainer + TRAINER_SEQUENCE, partner);
    __real_fightTrainerBallThrowEffect(trainer, pokemon, mode);
    wr32(trainer + TRAINER_SEQUENCE, own);
}
#else
void colo_coop_battle_frame(void) {}
#endif
