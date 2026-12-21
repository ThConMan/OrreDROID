/* Mega Evolution and Primal Reversion's battle text (host/gen6_mega.inc, MSG(0x900 + n)): {1e} the Pokemon, {29} its
 * item, {23} its trainer, {0d} its form's name. The games' words (X and Y, Omega Ruby and Alpha Sapphire). */
enum { M6M_FIRST = 0x900, M6M_REACTING = M6M_FIRST, M6M_WISH, M6M_EVOLVED, M6M_PRIMAL,
       M6M_SUN_START, M6M_SUN_END, M6M_SUN_BLOCK, M6M_SUN_FAIL,
       M6M_RAIN_START, M6M_RAIN_END, M6M_RAIN_BLOCK, M6M_RAIN_FAIL,
       M6M_WIND_START, M6M_WIND_END, M6M_WIND_BLOCK, M6M_WIND_WEAKENED,
       M6M_PILL, M6M_PILL_ON, M6M_PILL_R, M6M_PILL_R_ON, M6M_HIT_TWICE,
       M6M_LAST, M6M_NAME = 0x980 /* the forms' names, G6_MEGAS of them (host/gen6_megas.h) */ };
#define G6_MEGA_MESSAGES \
    { M6M_REACTING, "{1e}'s {29} is reacting{00}to {23}'s Mega Ring!" }, \
    { M6M_WISH, "{23}'s fervent wish{00}has reached {1e}!" }, \
    { M6M_EVOLVED, "{1e} has Mega Evolved{00}into {0d}!" }, \
    { M6M_PRIMAL, "{1e}'s Primal Reversion!{00}It reverted to its primal form!" }, \
    { M6M_SUN_START, "The sunlight turned{00}extremely harsh!" }, \
    { M6M_SUN_END, "The extremely harsh sunlight{00}faded!" }, \
    { M6M_SUN_BLOCK, "The extremely harsh sunlight{00}was not lessened at all!" }, \
    { M6M_SUN_FAIL, "The Water-type attack evaporated{00}in the extremely harsh sunlight!" }, \
    { M6M_RAIN_START, "A heavy rain began to fall!" }, \
    { M6M_RAIN_END, "The heavy rain has lifted!" }, \
    { M6M_RAIN_BLOCK, "There is no relief from{00}this heavy rain!" }, \
    { M6M_RAIN_FAIL, "The Fire-type attack fizzled out{00}in the heavy rain!" }, \
    { M6M_WIND_START, "Mysterious strong winds are{00}protecting Flying-type POKéMON!" }, \
    { M6M_WIND_END, "The mysterious strong winds{00}have dissipated!" }, \
    { M6M_WIND_BLOCK, "The mysterious strong winds{00}blow on regardless!" }, \
    { M6M_WIND_WEAKENED, "The mysterious strong winds{00}weakened the attack!" }, \
    { M6M_PILL, "{07:03}MEGA EVOLUTION" }, \
    { M6M_PILL_ON, "{07:03}MEGA EVOLUTION" }, \
    { M6M_PILL_R, "{07:03}R: MEGA EVOLUTION" }, \
    { M6M_PILL_R_ON, "{07:03}R: MEGA EVOLUTION" }, \
    { M6M_HIT_TWICE, "Hit 2 time(s)!" },

/* Z-Moves' battle text (host/gen6_zmove.inc, MSG(0x940 + n)), and their names (M6Z_NAME + crystal, host/gen6_zmoves.h) */
enum { M6Z_FIRST = 0x940, M6Z_POWER = M6Z_FIRST, M6Z_UNLEASH, M6Z_BROKEN, M6Z_HEALED, M6Z_CLEARED, M6Z_CRIT, M6Z_FOLLOW,
       M6Z_PILL, M6Z_PILL_ON, M6Z_PILL_R, M6Z_PILL_R_ON, M6Z_PSYCHIC_TERRAIN, M6Z_PSYCHIC_PROTECTS, M6Z_LAST, M6Z_NAME = 0x9C0 };
#define G6_Z_MESSAGES \
    { M6Z_POWER, "{1e} surrounded itself{00}with its Z-Power!" }, \
    { M6Z_UNLEASH, "{1e} unleashes its{00}full-force Z-Move!" }, \
    { M6Z_BROKEN, "{1e} couldn't fully protect{00}itself and got hurt!" }, \
    { M6Z_HEALED, "{0f} restored its HP{00}using its Z-Power!" }, \
    { M6Z_CLEARED, "{1e} returned its decreased{00}stats to normal using its Z-Power!" }, \
    { M6Z_CRIT, "{1e} boosted its critical-hit{00}ratio using its Z-Power!" }, \
    { M6Z_FOLLOW, "{1e} became the center{00}of attention!" }, \
    { M6Z_PILL, "{07:03}Z-MOVE" }, \
    { M6Z_PILL_ON, "{07:03}Z-MOVE" }, \
    { M6Z_PILL_R, "{07:03}R: Z-MOVE" }, \
    { M6Z_PILL_R_ON, "{07:03}R: Z-MOVE" }, \
    { M6Z_PSYCHIC_TERRAIN, "The battlefield got weird!" }, \
    { M6Z_PSYCHIC_PROTECTS, "{10} is protected{00}by the Psychic Terrain!" },
