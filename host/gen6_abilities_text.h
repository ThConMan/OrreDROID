/* Generations 5 and 6's abilities' battle text (host/gen6_abilities.inc), for host/gen4.c's texts[] */
/* the port's battle text for these abilities (MSG(0x680 + n)): {1e} the Pokemon, {1c} its ability */
enum { M6A_FIRST = 0x680, M6A_TERAVOLT = M6A_FIRST, M6A_TURBOBLAZE, M6A_UNNERVE, M6A_DARK_AURA, M6A_FAIRY_AURA, M6A_AURA_BREAK,
       M6A_UP1, M6A_UP2 = M6A_UP1 + 7, M6A_DOWN1 = M6A_UP2 + 7, M6A_FELL = M6A_DOWN1 + 7, M6A_MUMMY = M6A_FELL + 7, M6A_POISON_TOUCH, M6A_PICKPOCKET,
       M6A_MAGICIAN, M6A_HARVEST, M6A_HEALER, M6A_CURSED_BODY, M6A_CHEEK_POUCH, M6A_PROTEAN, M6A_ZEN, M6A_ZEN_END,
       M6A_BLADE, M6A_SHIELD, M6A_SAP_ATK, M6A_TRANSFORMED, M6A_SYMBIOSIS, M6A_PICKUP, M6A_ILLUSION_OFF, M6A_ALCHEMY, M6A_TELEPATHY, M6A_LAST };
#define G6_ABILITY_MESSAGES \
    { M6A_TERAVOLT, "{1e} is radiating{00}a bursting aura!" }, { M6A_TURBOBLAZE, "{1e} is radiating{00}a blazing aura!" }, \
    { M6A_UNNERVE, "{1e}'s foes are too nervous{00}to eat Berries!" }, { M6A_DARK_AURA, "{1e} is radiating{00}a dark aura!" }, \
    { M6A_FAIRY_AURA, "{1e} is radiating{00}a fairy aura!" }, { M6A_AURA_BREAK, "{1e} reversed all other{00}Pokémon's auras!" }, \
    { M6A_UP1 + 0, "{1e}'s {1c}{00}raised its ATTACK!" }, { M6A_UP1 + 1, "{1e}'s {1c}{00}raised its DEFENSE!" }, \
    { M6A_UP1 + 2, "{1e}'s {1c}{00}raised its SPEED!" }, { M6A_UP1 + 3, "{1e}'s {1c}{00}raised its SP. ATK!" }, \
    { M6A_UP1 + 4, "{1e}'s {1c}{00}raised its SP. DEF!" }, { M6A_UP1 + 5, "{1e}'s {1c}{00}raised its accuracy!" }, \
    { M6A_UP1 + 6, "{1e}'s {1c}{00}raised its evasiveness!" }, \
    { M6A_UP2 + 0, "{1e}'s {1c}{00}sharply raised its ATTACK!" }, { M6A_UP2 + 1, "{1e}'s {1c}{00}sharply raised its DEFENSE!" }, \
    { M6A_UP2 + 2, "{1e}'s {1c}{00}sharply raised its SPEED!" }, { M6A_UP2 + 3, "{1e}'s {1c}{00}sharply raised its SP. ATK!" }, \
    { M6A_UP2 + 4, "{1e}'s {1c}{00}sharply raised its SP. DEF!" }, { M6A_UP2 + 5, "{1e}'s {1c}{00}sharply raised its accuracy!" }, \
    { M6A_UP2 + 6, "{1e}'s {1c}{00}sharply raised its evasiveness!" }, \
    { M6A_DOWN1 + 0, "{1e}'s {1c}{00}lowered its ATTACK!" }, { M6A_DOWN1 + 1, "{1e}'s {1c}{00}lowered its DEFENSE!" }, \
    { M6A_DOWN1 + 2, "{1e}'s {1c}{00}lowered its SPEED!" }, { M6A_DOWN1 + 3, "{1e}'s {1c}{00}lowered its SP. ATK!" }, \
    { M6A_DOWN1 + 4, "{1e}'s {1c}{00}lowered its SP. DEF!" }, { M6A_DOWN1 + 5, "{1e}'s {1c}{00}lowered its accuracy!" }, \
    { M6A_DOWN1 + 6, "{1e}'s {1c}{00}lowered its evasiveness!" }, \
    { M6A_FELL + 0, "{1e}'s ATTACK fell!" }, { M6A_FELL + 1, "{1e}'s DEFENSE fell!" }, { M6A_FELL + 2, "{1e}'s SPEED fell!" }, \
    { M6A_FELL + 3, "{1e}'s SP. ATK fell!" }, { M6A_FELL + 4, "{1e}'s SP. DEF fell!" }, { M6A_FELL + 5, "{1e}'s accuracy fell!" }, \
    { M6A_FELL + 6, "{1e}'s evasiveness fell!" }, \
    { M6A_MUMMY, "{1e}'s ability{00}became MUMMY!" }, { M6A_POISON_TOUCH, "{1e} was poisoned by{00}the foe's POISON TOUCH!" }, \
    { M6A_PICKPOCKET, "{1e} stole{00}the {29}!" }, { M6A_MAGICIAN, "{1e} stole{00}the {29}!" }, \
    { M6A_HARVEST, "{1e} harvested{00}one {29}!" }, { M6A_HEALER, "{1e}'s HEALER cured{00}its partner's problem!" }, \
    { M6A_CURSED_BODY, "{1e}'s move was disabled{00}by the foe's CURSED BODY!" }, { M6A_CHEEK_POUCH, "{1e}'s {1c}{00}restored its HP!" }, \
    { M6A_PROTEAN, "{1e}'s {1c}{00}changed its type!" }, { M6A_ZEN, "ZEN MODE triggered!" }, { M6A_ZEN_END, "ZEN MODE ended!" }, \
    { M6A_BLADE, "Changed to Blade Forme!" }, { M6A_SHIELD, "Changed to Shield Forme!" }, \
    { M6A_SAP_ATK, "{10}'s {1b}{00}raised its ATTACK!" }, { M6A_TRANSFORMED, "{1e} transformed!" }, \
    { M6A_SYMBIOSIS, "{1e} passed its {29}{00}to {10} using SYMBIOSIS!" }, { M6A_PICKUP, "{1e} found one {29}!" }, \
    { M6A_ILLUSION_OFF, "{1e}'s illusion{00}wore off!" }, { M6A_ALCHEMY, "{1e} took on its partner's{00}{1c}!" }, \
    { M6A_TELEPATHY, "{10} avoids attacks{00}by its ally Pokémon!" },


enum { AB6_PICKPOCKET = 125, AB6_SHEER_FORCE, AB6_CONTRARY, AB6_UNNERVE, AB6_DEFIANT, AB6_DEFEATIST, AB6_CURSED_BODY,
       AB6_HEALER, AB6_FRIEND_GUARD, AB6_WEAK_ARMOR, AB6_HEAVY_METAL, AB6_LIGHT_METAL, AB6_MULTISCALE, AB6_TOXIC_BOOST,
       AB6_FLARE_BOOST, AB6_HARVEST, AB6_TELEPATHY, AB6_MOODY, AB6_OVERCOAT, AB6_POISON_TOUCH, AB6_REGENERATOR,
       AB6_BIG_PECKS, AB6_SAND_RUSH, AB6_WONDER_SKIN, AB6_ANALYTIC, AB6_ILLUSION, AB6_IMPOSTER, AB6_INFILTRATOR,
       AB6_MUMMY, AB6_MOXIE, AB6_JUSTIFIED, AB6_RATTLED, AB6_MAGIC_BOUNCE, AB6_SAP_SIPPER, AB6_PRANKSTER, AB6_SAND_FORCE,
       AB6_IRON_BARBS, AB6_ZEN_MODE, AB6_VICTORY_STAR, AB6_TURBOBLAZE, AB6_TERAVOLT, AB6_AROMA_VEIL, AB6_FLOWER_VEIL,
       AB6_CHEEK_POUCH, AB6_PROTEAN, AB6_FUR_COAT, AB6_MAGICIAN, AB6_BULLETPROOF, AB6_COMPETITIVE, AB6_STRONG_JAW,
       AB6_REFRIGERATE, AB6_SWEET_VEIL, AB6_STANCE_CHANGE, AB6_GALE_WINGS, AB6_MEGA_LAUNCHER, AB6_GRASS_PELT,
       AB6_SYMBIOSIS, AB6_TOUGH_CLAWS, AB6_PIXILATE, AB6_GOOEY, AB6_AERILATE, AB6_PARENTAL_BOND, AB6_DARK_AURA,
       AB6_FAIRY_AURA, AB6_AURA_BREAK, AB6_PRIMORDIAL_SEA, AB6_DESOLATE_LAND, AB6_DELTA_STREAM };
/* generation 7's (Showdown's numbers + 1, as the rest) */
enum { AB7_STAMINA = 193, AB7_WIMP_OUT, AB7_EMERGENCY_EXIT, AB7_WATER_COMPACTION, AB7_MERCILESS, AB7_SHIELDS_DOWN, AB7_STAKEOUT,
       AB7_WATER_BUBBLE, AB7_STEELWORKER, AB7_BERSERK, AB7_SLUSH_RUSH, AB7_LONG_REACH, AB7_LIQUID_VOICE, AB7_TRIAGE, AB7_GALVANIZE,
       AB7_SURGE_SURFER, AB7_SCHOOLING, AB7_DISGUISE, AB7_BATTLE_BOND, AB7_POWER_CONSTRUCT, AB7_CORROSION, AB7_COMATOSE,
       AB7_QUEENLY_MAJESTY, AB7_INNARDS_OUT, AB7_DANCER, AB7_BATTERY, AB7_FLUFFY, AB7_DAZZLING, AB7_SOUL_HEART, AB7_TANGLING_HAIR,
       AB7_RECEIVER, AB7_POWER_OF_ALCHEMY, AB7_BEAST_BOOST, AB7_RKS_SYSTEM, AB7_ELECTRIC_SURGE, AB7_PSYCHIC_SURGE, AB7_MISTY_SURGE,
       AB7_GRASSY_SURGE, AB7_FULL_METAL_BODY, AB7_SHADOW_SHIELD, AB7_PRISM_ARMOR, AB7_NEUROFORCE };
_Static_assert(AB7_SLUSH_RUSH == 203 && AB7_GALVANIZE == 207 && AB7_TANGLING_HAIR == 222 && AB7_NEUROFORCE == 234, "generation 7's abilities: Showdown's numbers + 1");

/* generations 5 and 6's held items' battle text (host/gen6_items.inc) */
enum { M6I_FIRST = 0x6E0, M6I_BALLOON = M6I_FIRST, M6I_POPPED, M6I_RED_CARD, M6I_RAISED, M6I_GEM = M6I_RAISED + 7, M6I_DRAGGED, M6I_LAST };
#define G6_ITEM_MESSAGES \
    { M6I_BALLOON, "{1e} floats in the air{00}with its AIR BALLOON!" }, { M6I_POPPED, "{1e}'s AIR BALLOON popped!" }, \
    { M6I_RED_CARD, "{1e} held up its RED CARD{00}against the foe!" }, \
    { M6I_RAISED + 0, "The {29} raised{00}{1e}'s ATTACK!" }, { M6I_RAISED + 1, "The {29} raised{00}{1e}'s DEFENSE!" }, \
    { M6I_RAISED + 2, "The {29} raised{00}{1e}'s SPEED!" }, { M6I_RAISED + 3, "The {29} raised{00}{1e}'s SP. ATK!" }, \
    { M6I_RAISED + 4, "The {29} raised{00}{1e}'s SP. DEF!" }, { M6I_RAISED + 5, "The {29} raised{00}{1e}'s accuracy!" }, \
    { M6I_RAISED + 6, "The {29} raised{00}{1e}'s evasiveness!" }, \
    { M6I_GEM, "The NORMAL GEM strengthened{00}{0f}'s power!" }, { M6I_DRAGGED, "{10} was dragged out!" },
