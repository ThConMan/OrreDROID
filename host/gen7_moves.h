/* Generation 7's moves: the script command, its sub-operations and battle text host/gen7_moves.inc has, for host/gen4.c */
/* its sub-operations: 0xFF, X7_FIRST, the sub-operation, its operands */
enum { X7_FIRST = 0xE0 };
enum { S7_SHORE_UP, S7_FIRST_TURN, S7_FLORAL_HEALING, S7_STRENGTH_SAP, S7_STRENGTH_SAP_HEAL, S7_SPOTLIGHT, S7_TOXIC_THREAD,
       S7_LASER_FOCUS, S7_GEAR_UP, S7_THROAT_CHOP, S7_ALLY, S7_POLLEN_HEAL, S7_FIRE_USER, S7_BURN_UP, S7_SPEED_SWAP, S7_PURIFY,
       S7_PURIFY_HEAL, S7_CORE_ENFORCER, S7_AURORA_VEIL, S7_SPARKLING_ARIA, S7_SPECTRAL_THIEF, S7_MIND_BLOWN_DAMP,
       S7_MIND_BLOWN, S7_PLASMA_FISTS, S7_SHELL_TRAP, S7_GEAR_UP_NEXT, S7_INSTRUCT, S7_INSTRUCT_GO, S7_DANCER, S7_DANCE_GO, S7_GEN7,
       S7_PARTING_BEFORE, S7_PARTING_KEPT, S7_LAST };

/* the battle text (MSG(0xA00 + n): past the Mega Evolutions' names, 0x980 on, and the Z-Moves', 0x9C0 on) */
enum { M7_FIRST = 0xA00, M7_HEATING_UP = M7_FIRST, M7_SHELL_TRAP_SET, M7_SHELL_TRAP_FAILED, M7_THROAT_CHOP_CANT, M7_LASER_FOCUS,
       M7_SPOTLIGHT, M7_PSYCHIC_TERRAIN, M7_AURORA_VEIL, M7_AURORA_VEIL_ENDS, M7_BURNED_OUT, M7_SPEED_SWAP, M7_STOLE_BOOSTS,
       M7_BURN_HEALED, M7_STATUS_CURED, M7_HP_RESTORED, M7_INSTRUCTED, M7_ABILITY_SUPPRESSED, M7_PSYCHIC_PROTECTS,
       M7_ATTACK_ROSE, M7_SPATK_ROSE, M7_POISONED, M7_BURNED, M7_PARALYZED, M7_STATS_ROSE, M7_DANCER,
       /* the abilities' (host/gen7_abilities.inc) */
       M7_CANT_USE_PRIORITY, M7_ULTRA_LIGHT, M7_ULTRA_BURST, M7_DISGUISE_DECOY, M7_DISGUISE_BUSTED, M7_SCHOOL, M7_SOLO, M7_SHIELDS_DOWN, M7_SHIELDS_UP, M7_BOND, M7_PRESENCE, M7_COMPLETE,
       M7_LAST };
#define G7_MOVE_TEXTS \
    { M7_HEATING_UP, "{1e} started heating up{00}its beak!" }, \
    { M7_SHELL_TRAP_SET, "{1e} set a shell trap!" }, \
    { M7_SHELL_TRAP_FAILED, "{0f}'s shell trap{00}didn't work!" }, \
    { M7_THROAT_CHOP_CANT, "The effects of THROAT CHOP prevent{00}{0f} from using certain moves!" }, \
    { M7_LASER_FOCUS, "{0f} concentrated intensely!" }, \
    { M7_SPOTLIGHT, "{10} became the center{00}of attention!" }, \
    { M7_PSYCHIC_TERRAIN, "The battlefield got weird!" }, \
    { M7_AURORA_VEIL, "AURORA VEIL made {20}'s team stronger{00}against physical and special moves!" }, \
    { M7_AURORA_VEIL_ENDS, "{20}'s team's AURORA VEIL{00}wore off!" }, \
    { M7_BURNED_OUT, "{0f} burned itself out!" }, \
    { M7_SPEED_SWAP, "{0f} switched SPEED{00}with its target!" }, \
    { M7_STOLE_BOOSTS, "{0f} stole the target's{00}boosted stats!" }, \
    { M7_BURN_HEALED, "{10}'s burn was healed." }, \
    { M7_STATUS_CURED, "{10}'s status returned{00}to normal!" }, \
    { M7_HP_RESTORED, "{0f}'s HP was restored." }, \
    { M7_INSTRUCTED, "{10} followed {0f}'s{00}instructions!" }, \
    { M7_ABILITY_SUPPRESSED, "{10}'s ability{00}was suppressed!" }, \
    { M7_PSYCHIC_PROTECTS, "{10} is protected{00}by the Psychic Terrain!" }, \
    { M7_ATTACK_ROSE, "{1e}'s ATTACK rose!" }, { M7_SPATK_ROSE, "{1e}'s SP. ATK rose!" }, \
    { M7_STATS_ROSE, "{1e}'s stats rose!" }, \
    { M7_DANCER, "{1e} joined in the dance!" }, \
    { M7_POISONED, "{1e} was poisoned!" }, { M7_BURNED, "{1e} was burned!" }, { M7_PARALYZED, "{1e} is paralyzed!{00}It may be unable to move!" }, \
    { M7_CANT_USE_PRIORITY, "{0f} cannot use {28}!" }, \
    { M7_ULTRA_LIGHT, "Bright light is about to burst{00}out of {1e}!" }, { M7_ULTRA_BURST, "{1e} regained its true power{00}through Ultra Burst!" }, \
    { M7_DISGUISE_DECOY, "Its disguise served it{00}as a decoy!" }, { M7_DISGUISE_BUSTED, "{1e}'s disguise was busted!" }, \
    { M7_SCHOOL, "{1e} formed a school!" }, { M7_SOLO, "{1e} stopped schooling!" }, \
    { M7_SHIELDS_DOWN, "SHIELDS DOWN deactivated!{00}{1e}'s shell broke!" }, { M7_SHIELDS_UP, "SHIELDS DOWN activated!{00}{1e}'s shell is up!" }, \
    { M7_BOND, "{1e} became{00}Ash-Greninja!" }, { M7_PRESENCE, "You sense the presence{00}of many!" }, \
    { M7_COMPLETE, "{1e} transformed into{00}its Complete Forme!" },

_Static_assert(X6_LAST <= X7_FIRST, "the port's script commands run into generation 7's");
