/* Generation 6's held items the port adds with its items mechanic (host/mechanics.h M_ITEMS), after Diamond and
 * Pearl's (gen4_items.h) and their rowless Enigma Berry's, as rows of their own (colo_gen4_item_row) and hold effects past Platinum's (gen4_hold.h).
 * Written by hand from Pokemon Showdown's data (data/items.ts): what each does is host/gen4.c's (colo_gen6_item). */
#include "gen6_megas.h"   /* the Mega Stones and the Red and Blue Orbs, after these (0x2A5 on) */
#include "gen6_zmoves.h"   /* and the Z-Crystals after them (0x2D6 on) */
#include "gen7_items.h"   /* and generation 7's held items after those (0x2F8 on: host/gen7_items.inc) */
/* and last the Ability Capsule (0x310) and Ability Patch (0x311), items used from the bag rather than held:
 * the Capsule with the items mechanic, the Patch with it and hidden abilities (M_HIDDEN_ABILITIES) (host/abilityitems.c) */
enum { G6_FIRST_ITEM = 0x28A, G6_HELD_ITEMS = 27, G6_MEGA_ROW = NEW_ITEMS + ROWLESS_ITEMS + G6_HELD_ITEMS,
       G6_Z_ROW = G6_MEGA_ROW + G6_MEGA_ITEMS, G7_ROW = G6_Z_ROW + G6_Z_ITEMS, G6_CAPSULE_ROW = G7_ROW + G7_HELD_ITEMS,
       G6_ABILITY_CAPSULE = G7_FIRST_ITEM + G7_HELD_ITEMS, G6_ABILITY_PATCH, G6_USED_ITEMS = 2,
       G6_NEW_ITEMS = G6_HELD_ITEMS + G6_MEGA_ITEMS + G6_Z_ITEMS + G7_HELD_ITEMS + G6_USED_ITEMS };
enum { G6_HOLD_ASSAULT_VEST = 150, G6_HOLD_EVIOLITE, G6_HOLD_ROCKY_HELMET, G6_HOLD_WEAKNESS_POLICY,
       G6_HOLD_AIR_BALLOON, G6_HOLD_RED_CARD, G6_HOLD_RING_TARGET, G6_HOLD_BINDING_BAND, G6_HOLD_ABSORB_BULB, G6_HOLD_CELL_BATTERY, G6_HOLD_EJECT_BUTTON, G6_HOLD_FLOAT_STONE, G6_HOLD_LUMINOUS_MOSS, G6_HOLD_SNOWBALL, G6_HOLD_SAFETY_GOGGLES, G6_HOLD_NORMAL_GEM, G6_HOLD_PIXIE_PLATE, G6_HOLD_ROSELI_BERRY, G6_HOLD_KEE_BERRY, G6_HOLD_MARANGA_BERRY, G6_HOLD_DOUSE_DRIVE, G6_HOLD_SHOCK_DRIVE, G6_HOLD_BURN_DRIVE, G6_HOLD_CHILL_DRIVE, G6_HOLD_PRISM_SCALE, G6_HOLD_WHIPPED_DREAM, G6_HOLD_SACHET,
       G6_HOLD_MEGA_STONE, G6_HOLD_RED_ORB, G6_HOLD_BLUE_ORB, G6_HOLD_Z_CRYSTAL,
       G7_HOLD_ELECTRIC_SEED, G7_HOLD_PSYCHIC_SEED, G7_HOLD_MISTY_SEED, G7_HOLD_GRASSY_SEED, G7_HOLD_TERRAIN_EXTENDER,
       G7_HOLD_PROTECTIVE_PADS, G7_HOLD_ADRENALINE_ORB, G7_HOLD_MEMORY };
/* item, its row (after gen4_items.h's NEW_ITEMS), hold effect, parameter, Fling power, Fling effect, Natural Gift's power
 * and type, Pluck, price */
static const G4Item g6_items[] = {
    { 0x28A, NEW_ITEMS + ROWLESS_ITEMS + 0, G6_HOLD_ASSAULT_VEST, 50, 80, 0, 0, 255, 0, 1000 },     /* Assault Vest */
    { 0x28B, NEW_ITEMS + ROWLESS_ITEMS + 1, G6_HOLD_EVIOLITE, 50, 40, 0, 0, 255, 0, 1000 },         /* Eviolite */
    { 0x28C, NEW_ITEMS + ROWLESS_ITEMS + 2, G6_HOLD_ROCKY_HELMET, 0, 60, 0, 0, 255, 0, 1000 },      /* Rocky Helmet */
    { 0x28D, NEW_ITEMS + ROWLESS_ITEMS + 3, G6_HOLD_WEAKNESS_POLICY, 0, 80, 0, 0, 255, 0, 1000 },   /* Weakness Policy */
    { 0x28E, NEW_ITEMS + ROWLESS_ITEMS + 4, G6_HOLD_AIR_BALLOON, 0, 10, 0, 0, 255, 0, 1000 },   /* Air Balloon */
    { 0x28F, NEW_ITEMS + ROWLESS_ITEMS + 5, G6_HOLD_RED_CARD, 0, 10, 0, 0, 255, 0, 1000 },   /* Red Card */
    { 0x290, NEW_ITEMS + ROWLESS_ITEMS + 6, G6_HOLD_RING_TARGET, 0, 10, 0, 0, 255, 0, 1000 },   /* Ring Target */
    { 0x291, NEW_ITEMS + ROWLESS_ITEMS + 7, G6_HOLD_BINDING_BAND, 0, 30, 0, 0, 255, 0, 1000 },   /* Binding Band */
    { 0x292, NEW_ITEMS + ROWLESS_ITEMS + 8, G6_HOLD_ABSORB_BULB, 0, 30, 0, 0, 255, 0, 1000 },   /* Absorb Bulb */
    { 0x293, NEW_ITEMS + ROWLESS_ITEMS + 9, G6_HOLD_CELL_BATTERY, 0, 30, 0, 0, 255, 0, 1000 },   /* Cell Battery */
    { 0x294, NEW_ITEMS + ROWLESS_ITEMS + 10, G6_HOLD_EJECT_BUTTON, 0, 30, 0, 0, 255, 0, 1000 },   /* Eject Button */
    { 0x295, NEW_ITEMS + ROWLESS_ITEMS + 11, G6_HOLD_FLOAT_STONE, 0, 30, 0, 0, 255, 0, 1000 },   /* Float Stone */
    { 0x296, NEW_ITEMS + ROWLESS_ITEMS + 12, G6_HOLD_LUMINOUS_MOSS, 0, 30, 0, 0, 255, 0, 1000 },   /* Luminous Moss */
    { 0x297, NEW_ITEMS + ROWLESS_ITEMS + 13, G6_HOLD_SNOWBALL, 0, 30, 0, 0, 255, 0, 1000 },   /* Snowball */
    { 0x298, NEW_ITEMS + ROWLESS_ITEMS + 14, G6_HOLD_SAFETY_GOGGLES, 0, 80, 0, 0, 255, 0, 1000 },   /* Safety Goggles */
    { 0x299, NEW_ITEMS + ROWLESS_ITEMS + 15, G6_HOLD_NORMAL_GEM, 0, 0, 0, 0, 255, 0, 1000 },   /* Normal Gem */
    { 0x29A, NEW_ITEMS + ROWLESS_ITEMS + 16, G6_HOLD_PIXIE_PLATE, 0, 90, 0, 0, 255, 0, 1000 },   /* Pixie Plate */
    { 0x29B, NEW_ITEMS + ROWLESS_ITEMS + 17, G6_HOLD_ROSELI_BERRY, 0, 10, 0, 80, 18, 0, 20 },   /* Roseli Berry */
    { 0x29C, NEW_ITEMS + ROWLESS_ITEMS + 18, G6_HOLD_KEE_BERRY, 0, 10, 0, 100, 18, 0, 20 },   /* Kee Berry */
    { 0x29D, NEW_ITEMS + ROWLESS_ITEMS + 19, G6_HOLD_MARANGA_BERRY, 0, 10, 0, 100, 17, 0, 20 },   /* Maranga Berry */
    { 0x29E, NEW_ITEMS + ROWLESS_ITEMS + 20, G6_HOLD_DOUSE_DRIVE, 0, 70, 0, 0, 255, 0, 1000 },   /* Douse Drive */
    { 0x29F, NEW_ITEMS + ROWLESS_ITEMS + 21, G6_HOLD_SHOCK_DRIVE, 0, 70, 0, 0, 255, 0, 1000 },   /* Shock Drive */
    { 0x2A0, NEW_ITEMS + ROWLESS_ITEMS + 22, G6_HOLD_BURN_DRIVE, 0, 70, 0, 0, 255, 0, 1000 },   /* Burn Drive */
    { 0x2A1, NEW_ITEMS + ROWLESS_ITEMS + 23, G6_HOLD_CHILL_DRIVE, 0, 70, 0, 0, 255, 0, 1000 },   /* Chill Drive */
    { 0x2A2, NEW_ITEMS + ROWLESS_ITEMS + 24, G6_HOLD_PRISM_SCALE, 0, 30, 0, 0, 255, 0, 1000 },   /* Prism Scale */
    { 0x2A3, NEW_ITEMS + ROWLESS_ITEMS + 25, G6_HOLD_WHIPPED_DREAM, 0, 80, 0, 0, 255, 0, 1000 },   /* Whipped Dream */
    { 0x2A4, NEW_ITEMS + ROWLESS_ITEMS + 26, G6_HOLD_SACHET, 0, 80, 0, 0, 255, 0, 1000 },   /* Sachet */
    G6_MEGA_ITEM_ROWS
    G6_Z_ITEM_ROWS
    G7_ITEM_ROWS
    /* no hold effect; bought with Poke Coupons at Mt. Battle (host/abilityitems.c) */
    { G6_ABILITY_CAPSULE, G6_CAPSULE_ROW, 0, 0, 30, 0, 0, 255, 0, 10000, 3000 },     /* Ability Capsule */
    { G6_ABILITY_PATCH, G6_CAPSULE_ROW + 1, 0, 0, 30, 0, 0, 255, 0, 10000, 6000 },   /* Ability Patch */
};
_Static_assert(G6_CAPSULE_ROW + G6_USED_ITEMS <= 0x100, "the item rows' names and descriptions are 0x400 and 0x500 past their rows");
#define G6_CAPSULE_TEXTS \
    { 0x400 + G6_CAPSULE_ROW, "ABILITY CAPSULE" }, { 0x500 + G6_CAPSULE_ROW, "Swaps a POKéMON's{00}ABILITY for its{00}other usual one." }, \
    { 0x400 + G6_CAPSULE_ROW + 1, "ABILITY PATCH" }, { 0x500 + G6_CAPSULE_ROW + 1, "Switches a POKéMON{00}to or from its{00}hidden ABILITY." },
/* what using them says ({32}: the Pokemon's nickname, {4D}: the ability's name, as the bag's own messages set them) */
enum { M_ABILITY_ASK = 0xE00, M_ABILITY_CHANGED };
#define ABILITY_ITEM_MESSAGES \
    { M_ABILITY_ASK, "Change {32}'s ABILITY{00}to {4D}?" }, \
    { M_ABILITY_CHANGED, "{32}'s ABILITY became{00}{4D}!{03}" },
#define G6_ITEM_TEXTS \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 0, "ASSAULT VEST" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 0, "An item to be held by a Pokémon. It{00}raises Sp. Def, but the holder can't{00}use status moves." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 1, "EVIOLITE" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 1, "A mysterious evolutionary lump. It{00}raises the Defense and Sp. Def of a{00}Pokémon that can still evolve." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 2, "ROCKY HELMET" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 2, "If the holder is hit by a move that{00}makes contact, the attacker is hurt{00}too." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 3, "WEAKNESS POLICY" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 3, "Hit by a supereffective move, the{00}holder sharply raises its Attack and{00}Sp. Atk, and uses the item up." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 4, "AIR BALLOON" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 4, "An item to be held by a Pokémon.{00}The holder will float in the air until hit.{00}Once hit, this item will burst." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 5, "RED CARD" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 5, "An item to be held by a Pokémon.{00}When the holder is hit by an attack,{00}the attacker is removed from battle." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 6, "RING TARGET" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 6, "An item to be held by a Pokémon.{00}Moves that normally have no effect{00}will land on a Pokémon holding it." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 7, "BINDING BAND" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 7, "An item to be held by a Pokémon.{00}A band that increases the power of{00}binding moves used by the holder." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 8, "ABSORB BULB" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 8, "An item to be held by a Pokémon.{00}It boosts Sp. Atk if hit with a Water-{00}type attack. It can only be used once." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 9, "CELL BATTERY" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 9, "An item to be held by a Pokémon.{00}It boosts Attack if hit with an Electric-{00}type attack. It can only be used once." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 10, "EJECT BUTTON" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 10, "An item to be held by a Pokémon.{00}If the holder is hit by an attack, it{00}will be switched out of battle." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 11, "FLOAT STONE" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 11, "An item to be held by a Pokémon.{00}This very light stone reduces the{00}weight of a Pokémon when held." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 12, "LUMINOUS MOSS" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 12, "An item to be held by a Pokémon.{00}It boosts Sp. Def if hit with a Water-{00}type attack. It can only be used once." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 13, "SNOWBALL" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 13, "An item to be held by a Pokémon.{00}It boosts Attack if hit with an Ice-type{00}attack. It can only be used once." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 14, "SAFETY GOGGLES" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 14, "An item to be held by a Pokémon.{00}These goggles protect the holder from{00}both weather-related damage and powder." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 15, "NORMAL GEM" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 15, "A gem with an ordinary essence.{00}When held, it strengthens the power{00}of a Normal-type move one time." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 16, "PIXIE PLATE" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 16, "An item to be held by a Pokémon.{00}It is a stone tablet that boosts the{00}power of Fairy-type moves." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 17, "ROSELI BERRY" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 17, "Weakens a supereffective Fairy-type{00}attack against the holding Pokémon." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 18, "KEE BERRY" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 18, "If held by a Pokémon, this Berry{00}will increase the holder’s Defense{00}if it’s hit with a physical move." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 19, "MARANGA BERRY" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 19, "If held by a Pokémon, this Berry will{00}increase the holder’s Sp. Def{00}if it’s hit with a special move." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 20, "DOUSE DRIVE" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 20, "A cassette to be held by Genesect.{00}It changes Genesect’s Techno Blast{00}move so it becomes Water type." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 21, "SHOCK DRIVE" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 21, "A cassette to be held by Genesect.{00}It changes Genesect’s Techno Blast{00}move so it becomes Electric type." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 22, "BURN DRIVE" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 22, "A cassette to be held by Genesect.{00}It changes Genesect’s Techno Blast{00}move so it becomes Fire type." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 23, "CHILL DRIVE" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 23, "A cassette to be held by Genesect.{00}It changes Genesect’s Techno Blast{00}move so it becomes Ice type." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 24, "PRISM SCALE" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 24, "A mysterious scale that causes{00}a certain Pokémon to evolve.{00}It shines in rainbow colors." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 25, "WHIPPED DREAM" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 25, "A soft and sweet treat made of fluffy,{00}puffy, whipped and whirled cream.{00}It’s loved by a certain Pokémon." }, \
    { 0x400 + NEW_ITEMS + ROWLESS_ITEMS + 26, "SACHET" }, { 0x500 + NEW_ITEMS + ROWLESS_ITEMS + 26, "A sachet filled with fragrant perfumes{00}that are just slightly too overwhelming.{00}Yet it’s loved by a certain Pokémon." },
