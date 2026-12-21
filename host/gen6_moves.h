/* Generations 5 and 6's moves: the script commands and battle text host/gen6_moves.inc has, for host/gen4.c */
/* ---- the port's script commands for these moves: 0xFF, one of X6_*, its operands ---- */
enum { X6_FIRST = 0xA0, X6_SMACK_DOWN = X6_FIRST, X6_CLEAR_SMOG, X6_FELL_STINGER, X6_FINAL_GAMBIT, X6_SELF_FAINT,
       X6_SYNCHRONOISE, X6_INCINERATE, X6_TYPES, X6_ABILITY, X6_SPLIT, X6_BESTOW, X6_HEAL_PULSE, X6_VENOM_DRENCH,
       X6_TOPSY_TURVY, X6_SET, X6_THAW, X6_BOOSTED, X6_WAVES, X6_GROUNDED_GRASS, X6_DRAG,
       X6_ROOM, X6_TERRAIN, X6_STICKY_WEB, X6_ION_DELUGE, X6_FAIRY_LOCK, X6_TELEKINESIS, X6_POWDER, X6_ELECTRIFY,
       X6_GUARD, X6_PROTECT_KIND, X6_FIELD_BOOST_PICK, X6_FIELD_BOOST_NEXT, X6_ORDER, X6_NO_ALLY, X6_PARTING_SHOT, X6_SHEER_FORCE, X6_RELIC_SONG, X6_CRASH, X6_GROWTH, X6_IMMUNE_CRASH, X6_FLAME_BURST, X6_CONVERSION,
       X6_PLEDGE, X6_PLEDGE_AFTER, X6_SKY_DROP_UP, X6_SKY_DROP_DOWN, X6_SKY_DROP_AFTER, X6_SUB_BLOCKED, X6_AUTOTOMIZE, X6_NEEDS_PARTNER, X6_CRAFTY, X6_MEGA_FX, X6_MEGA_SWAP, X6_MEGA_FX_END, X6_MEGA_CAM, X6_MEGA_HIDE, X6_MEGA_SHOW, X6_RED_CARD, X6_LAST };
/* the port's battle text for these moves (MSG(0x600 + n)) */
enum { M6_FELL_DOWN = 0x600, M6_STATS_REMOVED, M6_BURNED_UP, M6_TRANSFORMED_WATER, M6_GHOST_ADDED, M6_GRASS_ADDED,
       M6_TYPE_LIKE, M6_ACQUIRED_SIMPLE, M6_ACQUIRED, M6_SHARED_GUARD, M6_SHARED_POWER, M6_RECEIVED, M6_HP_RESTORED,
       M6_STATS_REVERSED, M6_CANT_ESCAPE, M6_CELEBRATE, M6_HOLD_HANDS, M6_HAPPY_HOUR, M6_FREEZING_LIGHT, M6_FREEZING_AIR,
       M6_ABSORBING_POWER, M6_PROTECTED, M6_SHIELD, M6_GOT_HURT, M6_STICKY_WEB, M6_CAUGHT_WEB, M6_WEB_GONE,
       M6_ELECTRIC_TERRAIN, M6_GRASSY_TERRAIN, M6_MISTY_TERRAIN, M6_TERRAIN_ENDS, M6_GRASSY_HEALS, M6_MISTY_PROTECTS,
       M6_ELECTRIC_PROTECTS, M6_WONDER_ROOM, M6_WONDER_ROOM_ENDS, M6_MAGIC_ROOM, M6_MAGIC_ROOM_ENDS, M6_ION_DELUGE,
       M6_ELECTRIFIED, M6_POWDER, M6_POWDER_EXPLODES, M6_FAIRY_LOCK, M6_HURLED, M6_TELEKINESIS, M6_TELEKINESIS_ENDS,
       M6_AFTER_YOU, M6_QUASH, M6_SWITCHED_PLACES, M6_RAGE_POWDER, M6_WIDE_GUARD, M6_QUICK_GUARD, M6_MAT_BLOCK,
       M6_CRAFTY_SHIELD, M6_WIDE_GUARD_PROTECTED, M6_QUICK_GUARD_PROTECTED, M6_MAT_BLOCKED, M6_CRAFTY_PROTECTED,
       M6_SKY_DROP, M6_SKY_DROP_FREED, M6_INFESTATION, M6_BELCH_CANT, M6_FLOWER_SHIELD, M6_PLEDGE_WAITING,
       M6_RAINBOW, M6_SEA_OF_FIRE, M6_SWAMP, M6_RAINBOW_ENDS, M6_SEA_OF_FIRE_ENDS, M6_SWAMP_ENDS, M6_SEA_OF_FIRE_HURTS,
       M6_PLEDGE_COMBINED, M6_SPEED_FELL, M6_CRASHED, M6_FLAME_BURST, M6_IMPOSTER, M6_CONVERTED,
       M6_ROSE_DRASTICALLY, M6_FELL_SEVERELY, M6_SKY_DROP_HEAVY, M6_FUTURE_TOOK, M6_NIMBLE, M6_MUD_SPORT_ENDS, M6_WATER_SPORT_ENDS, M6_HOOPA_CANT, M6_LAST };
#define G6_MOVE_TEXTS \
    { M6_FELL_DOWN, "{10} fell straight down!" }, \
    { M6_STATS_REMOVED, "{10}'s stat changes{00}were removed!" }, \
    { M6_BURNED_UP, "{10}'s {29}{00}was burned up!" }, \
    { M6_TRANSFORMED_WATER, "{10} transformed{00}into the Water type!" }, \
    { M6_GHOST_ADDED, "Ghost type was added{00}to {10}!" }, \
    { M6_GRASS_ADDED, "Grass type was added{00}to {10}!" }, \
    { M6_TYPE_LIKE, "{0f}'s type{00}changed to match {10}'s!" }, \
    { M6_ACQUIRED_SIMPLE, "{10} acquired{00}SIMPLE!" }, \
    { M6_ACQUIRED, "{10} acquired{00}{1b}!" }, \
    { M6_SHARED_GUARD, "{0f} shared its guard{00}with the target!" }, \
    { M6_SHARED_POWER, "{0f} shared its power{00}with the target!" }, \
    { M6_RECEIVED, "{10} received {29}{00}from {0f}!" }, \
    { M6_HP_RESTORED, "{10}'s HP{00}was restored." }, \
    { M6_STATS_REVERSED, "{10}'s stat changes{00}were all reversed!" }, \
    { M6_CANT_ESCAPE, "{10} can no longer{00}escape!" }, \
    { M6_CELEBRATE, "Congratulations, {20}!" }, \
    { M6_HOLD_HANDS, "{0f} and {10} held hands!" }, \
    { M6_HAPPY_HOUR, "Everyone is caught up{00}in the happy atmosphere!" }, \
    { M6_FREEZING_LIGHT, "{0f} became cloaked{00}in a freezing light!" }, \
    { M6_FREEZING_AIR, "{0f} became cloaked{00}in freezing air!" }, \
    { M6_ABSORBING_POWER, "{0f} is absorbing power!" }, \
    { M6_PROTECTED, "{10} protected itself!" }, \
    { M6_SHIELD, "{0f} protected itself!" }, \
    { M6_GOT_HURT, "{1e} was hurt!" }, \
    { M6_STICKY_WEB, "A sticky web spreads out on the{00}ground around {43}!" }, \
    { M6_CAUGHT_WEB, "{1e} was caught{00}in a sticky web!" }, \
    { M6_WEB_GONE, "The sticky web has disappeared from{00}the ground around {43}!" }, \
    { M6_ELECTRIC_TERRAIN, "An electric current runs{00}across the battlefield!" }, \
    { M6_GRASSY_TERRAIN, "Grass grew to cover{00}the battlefield!" }, \
    { M6_MISTY_TERRAIN, "Mist swirls around{00}the battlefield!" }, \
    { M6_TERRAIN_ENDS, "The battlefield returned{00}to normal." }, \
    { M6_GRASSY_HEALS, "{0f}'s HP was restored." }, \
    { M6_MISTY_PROTECTS, "{10} surrounds itself{00}with a protective mist!" }, \
    { M6_ELECTRIC_PROTECTS, "{10} is protected{00}by the Electric Terrain!" }, \
    { M6_WONDER_ROOM, "It created a bizarre area in which the{00}Defense and Sp. Def stats are swapped!" }, \
    { M6_WONDER_ROOM_ENDS, "Wonder Room wore off, and the Defense{00}and Sp. Def stats returned to normal!" }, \
    { M6_MAGIC_ROOM, "It created a bizarre area in which{00}Pokémon's held items lose their effects!" }, \
    { M6_MAGIC_ROOM_ENDS, "Magic Room wore off, and the held{00}items' effects returned to normal!" }, \
    { M6_ION_DELUGE, "A deluge of ions showers{00}the battlefield!" }, \
    { M6_ELECTRIFIED, "{10}'s moves{00}have been electrified!" }, \
    { M6_POWDER, "{10} is covered in powder!" }, \
    { M6_POWDER_EXPLODES, "When the flame touched the powder{00}on the Pokémon, it exploded!" }, \
    { M6_FAIRY_LOCK, "No one will be able to run away{00}during the next turn!" }, \
    { M6_HURLED, "{10} was hurled{00}into the air!" }, \
    { M6_TELEKINESIS_ENDS, "{1e} was freed{00}from the telekinesis!" }, \
    { M6_AFTER_YOU, "{10} took the kind offer!" }, \
    { M6_QUASH, "{10}'s move{00}was postponed!" }, \
    { M6_SWITCHED_PLACES, "{0f} and {10}{00}switched places!" }, \
    { M6_RAGE_POWDER, "{0f} became the center{00}of attention!" }, \
    { M6_WIDE_GUARD, "WIDE GUARD protected {20}!" }, \
    { M6_QUICK_GUARD, "QUICK GUARD protected {20}!" }, \
    { M6_MAT_BLOCK, "{0f} intends to flip up a mat{00}and block incoming attacks!" }, \
    { M6_CRAFTY_SHIELD, "CRAFTY SHIELD protected {20}!" }, \
    { M6_WIDE_GUARD_PROTECTED, "WIDE GUARD protected {10}!" }, \
    { M6_QUICK_GUARD_PROTECTED, "QUICK GUARD protected {10}!" }, \
    { M6_MAT_BLOCKED, "{10} was protected{00}by the kicked-up mat!" }, \
    { M6_CRAFTY_PROTECTED, "CRAFTY SHIELD protected {10}!" }, \
    { M6_SKY_DROP, "{0f} took {10}{00}into the sky!" }, \
    { M6_SKY_DROP_FREED, "{1e} was freed{00}from the SKY DROP!" }, \
    { M6_INFESTATION, "{10} has been afflicted{00}with an infestation by {0f}!" }, \
    { M6_FLOWER_SHIELD, "{1e}'s DEFENSE rose!" }, \
    { M6_PLEDGE_WAITING, "{0f} is waiting for{00}its ally's move..." }, \
    { M6_RAINBOW, "A rainbow appeared in the sky{00}on {20}'s side!" }, \
    { M6_SEA_OF_FIRE, "A sea of fire enveloped{00}{43}!" }, \
    { M6_SWAMP, "A swamp enveloped{00}{43}!" }, \
    { M6_RAINBOW_ENDS, "The rainbow on {20}'s{00}side disappeared!" }, \
    { M6_SEA_OF_FIRE_ENDS, "The sea of fire around {20}{00}disappeared!" }, \
    { M6_SWAMP_ENDS, "The swamp around {20}{00}disappeared!" }, \
    { M6_SEA_OF_FIRE_HURTS, "{0f} is hurt by{00}the sea of fire!" }, \
    { M6_PLEDGE_COMBINED, "The two moves have become one!{00}It's a combined move!" }, \
    { M6_SPEED_FELL, "{1e}'s SPEED fell!" }, \
    { M6_CRASHED, "{0f} kept going{00}and crashed!" }, \
    { M6_BELCH_CANT, "{11} hasn't eaten a Berry,{00}so it can't use {28}!" }, \
    { M6_FLAME_BURST, "The bursting flame{00}hit {1e}!" }, \
    { M6_IMPOSTER, "{0f} transformed{00}into {10}!" }, \
    { M6_CONVERTED, "{0f}'s type{00}changed!" }, \
    { M6_ROSE_DRASTICALLY, COLO_XD ? "rose drastically" : "rose drastically!" }, \
    { M6_FELL_SEVERELY, COLO_XD ? "severely fell" : "severely fell!" }, \
    { M6_SKY_DROP_HEAVY, "{10} is too heavy{00}to be lifted!" }, \
    { M6_FUTURE_TOOK, "{10} took the{00}{0d} attack!" }, \
    { M6_NIMBLE, "{0f} became nimble!" }, \
    { M6_MUD_SPORT_ENDS, "The effects of MUD SPORT{00}have faded." }, \
    { M6_WATER_SPORT_ENDS, "The effects of WATER SPORT{00}have faded." }, \
    { M6_HOOPA_CANT, "But {0f} can't use it{00}the way it is now!" },

