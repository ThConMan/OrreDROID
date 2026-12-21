/* host/gen4.c's per-game layer: what its Generation 4 code needs of each game's battle script engine, by name, so
 * that one copy of the logic builds for both (Colosseum, and XD with COLO_XD=1). The logic is the same in both; only
 * these differ:
 *   - the battle script's program counter and how the port runs a script from C (pc_get, pc_set, run_script);
 *   - the game's own scripts the port's go on to or runs (S_*), its message tables (T_*), the battle RAM the scripts
 *     name (A_*) and how C code reaches it (wsa: XD's scripts name part of it by an offset into its UserWork);
 *   - the game's message ids the port's scripts print (GM_*);
 *   - the script commands' opcodes and the wait command's channels: host/gen4_ws.h (Colosseum's) and
 *     host/xd/gen4_ws.h (XD's) emit the same commands, by the same names, each in its own game's encoding.
 * Colosseum's values are its retail addresses (GC6E01); XD's (GXXE01) were found by walking both games' scripts side
 * by side from their effect tables and by their decomps (the evidence is in host/xd/gen4_ws.h and the XD section). */
#ifndef COLO_GEN4_GAME_H
#define COLO_GEN4_GAME_H

#if COLO_XD
/* ---- XD ---- (each value found as the Colosseum one beside it is: by the scripts' side-by-side walk, the decomp's
 * labels, and for the messages their text in both discs' fight_common.fsys) */
#define GEN4_WS_H "xd/gen4_ws.h"   /* (its WS_OP_STOCKPILE and WS_OP_SWALLOW too) */
#define GAME_EFFECTS 218   /* WazaEffectTbl's: Colosseum's 214 and the Shadow moves' 214 to 217 (host/xd/packs.c renumbers) */
#define A_PC 0x804EB930u   /* _wazaSeqAdrs: a 4-byte guest pointer, as the game's code is built (fightSeq_GetWazaSeq) */
static inline u32 pc_get(void) { return rd32(A_PC); }
static inline void pc_set(u32 pc) { wr32(A_PC, pc); }
/* the address a script's memory operand names, for C code: XD's scripts name its UserWork (a pointer, 0x804EB924) by
 * 0xFF000000 | the offset, which WS_SETVALUE, WS_IF8/16/32 and WS_FIGHT_EFFECT read so (fightSeq's wsResolve) */
static inline gptr wsa(u32 a) { return (a >> 24) == 0xFF ? rd32(0x804EB924u) + (a & 0xFFFFFF) : a; }

/* the game's scripts (effect 0's and the rest, in the order of its effect table's data) */
#define S_HIT 0x80414090u                 /* effect 0: a plain hit */
#define S_HIT_ANNOUNCE 0x804140E6u        /* the plain hit from its announcement */
#define S_HIT_DAMAGE 0x804140ECu          /* the plain hit from its damage done */
#define S_MOVE_END 0x8041410Fu            /* the plain hit's ending: the move's effects finish */
#define S_HIT_MISS 0x8041412Du            /* the plain hit's miss */
#define S_HIT_MISS_ANNOUNCED 0x8041412Fu  /* the miss, past its announcing */
#define S_DREAM_EATER_AWAKE 0x804141A4u   /* Dream Eater at one awake: it fails */
#define S_RAISE_USER 0x8041443Au          /* Swords Dance's raise, after its check_attack_allowed */
#define S_LOWER_TARGET 0x804144DFu        /* Growl's lowering, from its announcement */
#define S_CONVERSION 0x804146F6u
#define S_RECOVER 0x80414718u
#define S_TWO_TURN_SECOND 0x804148EDu     /* a two-turn move's second turn */
#define S_TWO_TURN_STRIKE 0x804148EEu     /* its strike */
#define S_TWO_TURN_CHARGE 0x80414930u     /* its charging turn */
#define S_JUMP_KICK_CRASH 0x80414A6Fu
#define S_CONVERSION_2 0x8041508Eu
#define S_SOLAR_BEAM_NOW 0x80415A75u      /* Solar Beam in the sun */
#define S_FLY_SECOND 0x80415BC9u
#define S_FLY_STRIKE 0x80415BCAu
#define S_PRESENT_HEAL 0x80415C46u
#define S_PRESENT_FULL 0x80415C67u
#define S_FAILED 0x80415C91u                    /* announces the move, then "But it failed!" */
#define S_FAILED_AFTER_ANNOUNCING 0x80415C93u   /* "But it failed!" once the move is announced */
#define S_SPIT_UP_FAILED 0x80415D5Fu
#define A_SWALLOW_TARGET 0x80415D7Fu      /* Swallow's WS_NOMIKOMU's branch operand: its failure */
#define S_WILL_O_WISP_ANNOUNCE 0x80415E33u
#define S_ROLE_PLAY 0x80416148u
#define S_SKILL_SWAP 0x804163AEu
#define S_CAMOUFLAGE 0x80416873u
#define S_FAINT_SWITCH 0x804169EBu        /* a Pokemon fainted: its trainer's next */
#define S_PURSUIT_HIT 0x80416B55u         /* Pursuit's strike at one switching out */
#define S_SANDSTORM_HAIL 0x80416BBBu      /* the end of the turn's weather */
#define S_RAIN_GOES_ON 0x80416CB2u
#define S_SUN_GOES_ON 0x80416CCFu
#define S_LEECH_OOZE 0x80416E38u
#define S_LEECH_HEAL 0x80416E69u
#define S_SPIKES_DEFENDER 0x8041702Fu     /* Spikes hurt the one coming out, by which battler names it */
#define S_SPIKES_ATTACKER 0x80416FFCu
#define S_SPIKES_SCRIPT 0x80417062u
#define S_POISON_HURTS 0x804174FDu
#define S_BURN_HURTS 0x80417525u
#define S_BIND_HURTS 0x80417643u
#define S_NIGHTMARE_HURTS 0x804176A0u
#define S_CURSE_HURTS 0x804176BDu
#define S_TRACE 0x80417906u
#define S_SHED_SKIN 0x8041793Fu
#define S_ABSORB_HEAL 0x804179BCu         /* Volt and Water Absorb (_PP: from past the PP used) */
#define S_ABSORB_HEAL_PP 0x804179BDu
#define S_ABSORB_USELESS 0x804179F9u      /* ... at full HP: made useless */
#define S_ABSORB_USELESS_PP 0x804179FAu
#define S_FLASH_FIRE 0x80417A29u
#define S_FLASH_FIRE_PP 0x80417A2Au
#define S_STICKY_HOLD 0x80417B95u
#define S_ROUGH_SKIN 0x80417BE1u
#define S_CONTACT_STATUS 0x80417C0Bu      /* Static and the like */
#define S_CUTE_CHARM 0x80417C10u
#define S_LEPPA 0x80417E25u
#define S_SHELL_BELL 0x80417E41u
#define A_EFFECT_TABLE 0x80417EDFu        /* WazaEffectTbl: the move effects' scripts, 218 */

/* message tables (print_message_from_table) */
#define T_RAIN_MESSAGES 0x802F8F78u
#define T_LEECH_MESSAGES 0x802F8FA8u
#define T_STAT_MESSAGES 0x802F8FC8u
#define T_SWITCH_IN_MESSAGES 0x802F90E0u
#define T_SANDSTORM_HAIL_MESSAGES 0x802F8F54u
#define T_STOCKPILE_MESSAGES 0x804EEAF8u
#define T_DRAIN_MESSAGES 0x804EEB60u

/* the battle RAM the scripts name */
#define A_PURSUIT_FLAG 0x804EB978u           /* fight_seq_oiuchiflag: the plain hit sets 0, Pursuit 1 */
#define A_WORD 0x804EB928u
#define A_FLAGS 0x804EB938u               /* the battle's flags (ServerStatusFlag) */
#define A_WKC 0x804EB947u
#define A_TWO_TURN_STRING 0x804EB949u
#define A_HALF 0x804EB95Cu                /* the scripts' halfword */
#define A_BYTE 0x804EB95Eu                /* and byte */
#define A_LOOP 0x804EB96Au
#define A_LOOP_END 0x804EB96Bu
#define A_EFFECT 0x804E85C3u              /* the added effect (ServerWork[3]) */
#define A_RESULT 0x804E85C5u              /* a command's result (ServerWork[5]) */
#define A_RESULT_MESSAGE 0x804E85C6u      /* the result message's index (ServerWork[6]) */
#define A_SHORT_80 0x804E85C8u
#define A_SHORT_82 0x804E85CAu
#define A_ANIM_SECOND_TURN 0xFF016002u
#define A_STAT_CHANGE 0xFF01601Eu         /* the stat change: its amount in the high nibble (0x80 down), the stat low */
#define A_STAT_ANIM 0xFF0160A4u
/* other data */
#define A_MOVE_COUNT_PTR 0x804E87F0u
#define A_MOVE_TABLE_PTR 0x804E87F4u
#define A_MESSAGE_SYSTEM 0x804E8348u      /* _pMw, the message system; its groups (banks) listed from +4 */
#define MESSAGE_GROUPS 4
#define A_SCRIPT_CONTEXT 0x804EB94Cu

/* the game's messages the port's scripts print */
#define GM_DOESNT_AFFECT 0x4E34u          /* It doesn't affect {10}... */
#define GM_DREAM_EATEN 0x4E55u
#define GM_FLINCHED 0x4E61u
#define GM_SWALLOW_HEALED 0x4E62u
#define GM_SAND_TOMB_TRAPPED 0x4E76u
#define GM_HIT_WITH_RECOIL 0x4E7Fu        /* {0f} is hit with recoil! */
#define GM_SANDSTORM_HURTS 0x4E81u
#define GM_HAIL_HURTS 0x4E82u
#define GM_IDENTIFIED 0x4EB1u             /* {0f} identified {10}! */
#define GM_CHARGE 0x4EC0u
#define GM_WISH_CAME_TRUE 0x4ECCu
#define GM_BUT_IT_FAILED 0x4F29u
#define GM_SUN_GOES_ON 0x4F35u
#define GM_HAZE 0x4F3Cu

/* runs a script from C, as the game's end of turn does: fightSeqExec(fight_seq_now_fight_action_ptr, script, 0) */
extern void fightSeq_CallWazaSeq(gptr script);
#define RUN_SCRIPT(script) fightSeq_CallWazaSeq(script)

/* the game's functions where XD's name, arguments or result differ (Colosseum's are below, by its decomp's names) */
#define J_HAIL_MOVE 0x53   /* a move's hail, then sun, rain, sandstorm (XD has Shadow Sky at 0x52) */
#define GAME_NEW_ITEM 0x252   /* Diamond and Pearl's items, past XD's key items (Colosseum's 0x224 on) */
extern void fightOutPokemonInitJoutaiDataId(gptr pokemon, u16 joutai);   /* ends a condition (WS_SAKUJO's) */
extern void fightOutPokemonWriteJoutaiDataId(gptr pokemon, u16 joutai, u32 value);   /* starts one */
extern void fightOutPokemonCopyJoutaiDataId(gptr dst, gptr src, u16 joutai);
#define end_joutai fightOutPokemonInitJoutaiDataId
#define start_joutai fightOutPokemonWriteJoutaiDataId
#define copy_joutai fightOutPokemonCopyJoutaiDataId
extern void Sequence_ResetStatus(gptr sequence, u8 flags);
#define reset_sequence Sequence_ResetStatus
extern void fightSeqFightOutPokemonTokuseiCheckAppear(gptr pokemon);
#define game_appear_abilities fightSeqFightOutPokemonTokuseiCheckAppear
extern gptr fightSeqSelectDefensePokemonPtr(gptr pokemon, u16 move, u32 kind, gptr select, u8 random, u8 special, s8 range);
#define select_target fightSeqSelectDefensePokemonPtr
extern void fightOutPokemonSetKaisuuJoutaiDataId(gptr pokemon, u16 joutai, u8 turns);
#define set_joutai_turns fightOutPokemonSetKaisuuJoutaiDataId
extern s32 fightSeqFightOutPokemonTokuseiCheckWazaHitAfter(gptr attacker, gptr defender);
#define abilities_after_hit fightSeqFightOutPokemonTokuseiCheckWazaHitAfter
extern u8 fightSeqSoubiItemCheckTurn(gptr pokemon, u8 mode);
#define game_held_item_check fightSeqSoubiItemCheckTurn
extern s32 fightOutPokemonGetCountAsJoutaiDataId(gptr pokemon, u16 joutai);
#define joutai_count fightOutPokemonGetCountAsJoutaiDataId
/* Intimidate for one Pokemon, the game's (XD's is a static C++ function: series-xd/180 gives it this name) */
extern void colo_xd_intimidate(gptr pokemon);
#define game_intimidate colo_xd_intimidate
extern u8 fightOutPokemonBiosGetFightActionFlag(gptr out);
#define MOVED_FLAG(out) fightOutPokemonBiosGetFightActionFlag(out)   /* (Colosseum's FightOutPokemon 0x696) */
extern s32 fightOutPokemonGetJoutaiMigawariHp(gptr pokemon);
extern u8 fightFloorCheckWriteJoutaiDataId(gptr floor, u16 joutai);
extern u8 fightSideCheckWriteJoutaiDataId(gptr side, u16 joutai);
extern s32 fightSideGetNowKaisuuJoutaiDataId(gptr side, u16 joutai);
extern s8 fightFloorGetNowKaisuuJoutaiDataId(gptr floor, u16 joutai);
extern u8 fightOutPokemonGetWazaZokuseiDataId(gptr pokemon);
extern u8 pokemonWazaGetMaxPP(gptr pokemon, u16 slot);
extern u8 fightTrainerCheckDoFight(gptr trainer);
extern u8 fightWazaCheckWriteJoutaiDataId(gptr waza, u16 joutai);
extern void fightWazaWriteJoutaiDataId(gptr waza, u16 joutai, u32 value);
#else
/* ---- Colosseum ---- */
#define GEN4_WS_H "gen4_ws.h"
#define WS_OP_STOCKPILE 0x85   /* wsCmd85 and wsCmd87, which the format has no names for */
#define WS_OP_SWALLOW 0x87
#define GAME_EFFECTS 214   /* the move effects the game has scripts for; the port's are numbered on from here */
#define A_PC 0x8047B610u   /* the battle script's program counter (lbl_8047B610) */
static inline u32 pc_get(void) { return rd32(A_PC); }
static inline void pc_set(u32 pc) { wr32(A_PC, pc); }
/* the address a script's memory operand names, for C code: the same */
#define wsa(a) (a)

/* the game's scripts (effect 0's and the rest, in the order of its effect table's data) */
#define S_HIT 0x80375F40u                 /* effect 0: a plain hit */
#define S_HIT_ANNOUNCE 0x80375F96u        /* the plain hit from its announcement */
#define S_HIT_DAMAGE 0x80375F9Cu          /* the plain hit from its damage done */
#define S_MOVE_END 0x80375FBFu            /* the plain hit's ending: the move's effects finish */
#define S_HIT_MISS 0x80375FDDu            /* the plain hit's miss */
#define S_HIT_MISS_ANNOUNCED 0x80375FDFu  /* the miss, past its announcing */
#define S_DREAM_EATER_AWAKE 0x80376054u   /* Dream Eater at one awake: it fails */
#define S_RAISE_USER 0x803762E7u          /* Swords Dance's raise, after its check_attack_allowed */
#define S_LOWER_TARGET 0x8037638Cu        /* Growl's lowering, from its announcement */
#define S_CONVERSION 0x80376597u
#define S_RECOVER 0x803765B9u
#define S_TWO_TURN_SECOND 0x8037678Eu     /* a two-turn move's second turn */
#define S_TWO_TURN_STRIKE 0x8037678Fu     /* its strike */
#define S_TWO_TURN_CHARGE 0x803767D1u     /* its charging turn */
#define S_JUMP_KICK_CRASH 0x80376910u
#define S_CONVERSION_2 0x80376F2Fu
#define S_SOLAR_BEAM_NOW 0x8037790Eu      /* Solar Beam in the sun */
#define S_FLY_SECOND 0x80377A3Bu
#define S_FLY_STRIKE 0x80377A3Cu
#define S_PRESENT_HEAL 0x80377AB8u
#define S_PRESENT_FULL 0x80377AD9u
#define S_FAILED 0x80377B03u                    /* announces the move, then "But it failed!" */
#define S_FAILED_AFTER_ANNOUNCING 0x80377B05u   /* "But it failed!" once the move is announced */
#define S_SPIT_UP_FAILED 0x80377BD1u
#define A_SWALLOW_TARGET 0x80377BF1u      /* Swallow's heal command's branch operand: its failure */
#define S_WILL_O_WISP_ANNOUNCE 0x80377CA3u
#define S_ROLE_PLAY 0x80377FB8u
#define S_SKILL_SWAP 0x8037821Eu
#define S_CAMOUFLAGE 0x803786DDu
#define S_FAINT_SWITCH 0x80378798u        /* a Pokemon fainted: its trainer's next */
#define S_PURSUIT_HIT 0x80378902u         /* Pursuit's strike at one switching out */
#define S_SANDSTORM_HAIL 0x80378968u      /* the end of the turn's weather */
#define S_RAIN_GOES_ON 0x80378A5Fu
#define S_SUN_GOES_ON 0x80378A7Cu
#define S_LEECH_OOZE 0x80378BCAu
#define S_LEECH_HEAL 0x80378BF2u
#define S_SPIKES_DEFENDER 0x80378DAFu     /* Spikes hurt the one coming out, by which battler names it */
#define S_SPIKES_ATTACKER 0x80378D7Cu
#define S_SPIKES_SCRIPT 0x80378DE2u
#define S_POISON_HURTS 0x8037925Fu
#define S_BURN_HURTS 0x80379287u
#define S_BIND_HURTS 0x803793A5u
#define S_NIGHTMARE_HURTS 0x80379402u
#define S_CURSE_HURTS 0x8037941Fu
#define S_TRACE 0x80379667u
#define S_SHED_SKIN 0x8037969Fu
#define S_ABSORB_HEAL 0x80379714u         /* Volt and Water Absorb (_PP: from past the PP used) */
#define S_ABSORB_HEAL_PP 0x80379715u
#define S_ABSORB_USELESS 0x80379752u      /* ... at full HP: made useless */
#define S_ABSORB_USELESS_PP 0x80379753u
#define S_FLASH_FIRE 0x80379783u
#define S_FLASH_FIRE_PP 0x80379784u
#define S_STICKY_HOLD 0x803798D8u
#define S_ROUGH_SKIN 0x80379907u
#define S_CONTACT_STATUS 0x8037992Fu      /* Static and the like */
#define S_CUTE_CHARM 0x80379932u
#define S_LEPPA 0x80379B45u
#define S_SHELL_BELL 0x80379B61u
#define A_EFFECT_TABLE 0x80379BFFu        /* the move effects' scripts, 214 */

/* message tables (print_message_from_table) */
#define T_RAIN_MESSAGES 0x80279D58u
#define T_LEECH_MESSAGES 0x80279D88u
#define T_STAT_MESSAGES 0x80279DA8u
#define T_SWITCH_IN_MESSAGES 0x80279EA0u
#define T_SANDSTORM_HAIL_MESSAGES 0x8047E538u
#define T_STOCKPILE_MESSAGES 0x8047E560u
#define T_DRAIN_MESSAGES 0x8047E5C8u

/* the battle RAM the scripts name */
#define A_PURSUIT_FLAG 0x8047B600u           /* fight_seq_oiuchiflag: the plain hit sets 0, Pursuit 1 */
#define A_WORD 0x8047B608u
#define A_FLAGS 0x8047B618u               /* the battle's flags (lbl_8047B618) */
#define A_WKC 0x8047B627u
#define A_TWO_TURN_STRING 0x8047B629u
#define A_HALF 0x8047B63Cu                /* the scripts' halfword */
#define A_BYTE 0x8047B63Eu                /* and byte */
#define A_LOOP 0x8047B648u
#define A_LOOP_END 0x8047B649u
#define A_EFFECT 0x80478D7Bu              /* the added effect (lbl_80478D78[3]) */
#define A_RESULT 0x80478D7Du              /* a command's result (lbl_80478D78[5]) */
#define A_RESULT_MESSAGE 0x80478D7Eu      /* the result message's index (lbl_80478D78[6]) */
#define A_SHORT_80 0x80478D80u
#define A_SHORT_82 0x80478D82u
#define A_ANIM_SECOND_TURN 0x8038FF5Au
#define A_STAT_CHANGE 0x8038FF76u         /* the stat change: its amount in the high nibble (0x80 down), the stat low */
#define A_STAT_ANIM 0x8038FFFCu
/* other data */
#define A_MOVE_COUNT_PTR 0x80478DF8u
#define A_MOVE_TABLE_PTR 0x80478DFCu
#define A_MESSAGE_SYSTEM 0x80478B08u      /* the message system; its groups listed from +8 */
#define MESSAGE_GROUPS 8
#define A_SCRIPT_CONTEXT 0x8047B62Cu

/* the game's messages the port's scripts print */
#define GM_DOESNT_AFFECT 0x7543u          /* It doesn't affect {10}... */
#define GM_DREAM_EATEN 0x7567u
#define GM_FLINCHED 0x7575u
#define GM_SWALLOW_HEALED 0x7576u
#define GM_SAND_TOMB_TRAPPED 0x758Bu
#define GM_HIT_WITH_RECOIL 0x7594u        /* {0f} is hit with recoil! */
#define GM_SANDSTORM_HURTS 0x7596u
#define GM_HAIL_HURTS 0x7597u
#define GM_IDENTIFIED 0x75C6u             /* {0f} identified {10}! */
#define GM_CHARGE 0x75D6u
#define GM_WISH_CAME_TRUE 0x75E3u
#define GM_BUT_IT_FAILED 0x7647u
#define GM_SUN_GOES_ON 0x7653u
#define GM_HAZE 0x765Bu

/* runs a script from C, as the game's end of turn does */
extern void wsRunScript(gptr ctx, gptr script, u8 preserve);
#define RUN_SCRIPT(script) wsRunScript(rd32(A_SCRIPT_CONTEXT), (script), 0)

/* the game's functions where XD's name, arguments or result differ */
#define J_HAIL_MOVE 0x52   /* a move's hail, then sun, rain, sandstorm */
#define GAME_NEW_ITEM 0x224   /* the game's numbers for Diamond and Pearl's items (FIRST_NEW_ITEM's) */
extern void fightOutPokemonWriteJoutaiDataId(gptr pokemon, u32 joutai);   /* ends a condition (as wsCmd18 does) */
extern s16 fightOutPokemonWritePokemonJoutaiDataId(gptr pokemon, u32 joutai, u32 param);   /* starts one */
extern void fightOutPokemonCopyPokemonJoutai(gptr dst, gptr src, u32 joutai);
#define end_joutai fightOutPokemonWriteJoutaiDataId
#define start_joutai fightOutPokemonWritePokemonJoutaiDataId
#define copy_joutai fightOutPokemonCopyPokemonJoutai
extern void fn_801DA36C(gptr effect, s32 kind);
#define reset_sequence fn_801DA36C
extern void fightOutPokemonTokuseiCheckAppear(gptr pokemon);
#define game_appear_abilities fightOutPokemonTokuseiCheckAppear
extern u32 fightSeqSelectTarget(gptr pokemon, u32 move, u32 floor, u32 a, u32 b, u32 c, s32 d);
#define select_target fightSeqSelectTarget
extern u16 fightOutPokemonSetPokemonJoutaiKaisuu(gptr pokemon, u32 joutai, u32 turns);
#define set_joutai_turns fightOutPokemonSetPokemonJoutaiKaisuu
extern u32 _wsTokuseiAfterDamage(gptr attacker, gptr defender);
#define abilities_after_hit _wsTokuseiAfterDamage
extern u32 fightOutPokemonDoSoubiItemCheck(gptr pokemon, u8 mode);
#define game_held_item_check fightOutPokemonDoSoubiItemCheck
extern s16 fightOutPokemonGetPokemonJoutaiStack(gptr pokemon, u32 joutai);
#define joutai_count fightOutPokemonGetPokemonJoutaiStack
/* Intimidate for one Pokemon, the game's (its mode 1, as the game's passes give it) */
extern u32 _fightDoIkakuSub(gptr pokemon, u32 unused, gptr mode);
#define game_intimidate(b) do { static gptr mode; if (!mode) { extern gptr colo_low_alloc(u32 size); mode = colo_low_alloc(4); } \
                                wr8(mode, 1); _fightDoIkakuSub((b), 0, mode); } while (0)
#define MOVED_FLAG(out) rd8((out) + 0x696)
extern u32 fightOutPokemonGetJoutaiMigawariHp(gptr pokemon);
extern u32 fightFloorCheckWriteJoutaiDataId(gptr floor, u32 joutai);
extern u32 fightSideCheckWriteJoutaiDataId(gptr side, u32 joutai);
extern u32 fightSideGetNowKaisuuJoutaiDataId(gptr side, u32 joutai);
extern u32 fightFloorGetNowKaisuuJoutaiDataId(gptr floor, u32 joutai);
extern u16 fightOutPokemonGetWazaZokuseiDataId(gptr pokemon);
extern u32 pokemonWazaGetMaxPP(gptr pokemon, u32 slot);
extern u32 fightTrainerCheckDoFight(gptr trainer);
extern u32 fightWazaCheckWriteJoutaiDataId(gptr waza, u32 joutai);
extern void fightWazaWriteJoutaiDataId(gptr waza, u32 joutai, u32 value);
#endif

#endif
