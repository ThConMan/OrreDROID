/* Short descriptions for the abilities the port adds (generations 4 to 7: host/gen4_abilities.h, host/gen6_abilities.h),
 * one line each in the style of the disc's own ("Ups GRASS moves in a pinch."). Both games' summaries show an
 * ability's description on one line, in a box made for the disc's 77, so each is written to be no wider than the
 * widest of those (Color Change's, measured with the game's font: colo_gen4_ability_docs_check). Their battle text
 * and names stay as generated. Keyed by the description's message, as texts[] is. */
#define SHORT_ABILITY_DOCS \
    { 0x1FC, "Ups evasion if confused." },   /* TANGLED FEET */ \
    { 0x1CE, "Ups SPEED if hit by ELECTRIC." },   /* MOTOR DRIVE */ \
    { 0x1CF, "Stronger against same gender." },   /* RIVALRY */ \
    { 0x1D0, "Ups SPEED when it flinches." },   /* STEADFAST */ \
    { 0x1D1, "Ups evasion in a hailstorm." },   /* SNOW CLOAK */ \
    { 0x1D2, "Eats a held BERRY early." },   /* GLUTTONY */ \
    { 0x1D3, "Maxes ATTACK after a crit." },   /* ANGER POINT */ \
    { 0x1D4, "Ups SPEED if its item is used." },   /* UNBURDEN */ \
    { 0x1D5, "Halves damage from FIRE." },   /* HEATPROOF */ \
    { 0x1D6, "Doubles stat changes." },   /* SIMPLE */ \
    { 0x1D7, "Hurt by sun, healed by rain." },   /* DRY SKIN */ \
    { 0x1D8, "Adjusts power to the foe." },   /* DOWNLOAD */ \
    { 0x1D9, "Powers up punching moves." },   /* IRON FIST */ \
    { 0x1DA, "Restores HP if poisoned." },   /* POISON HEAL */ \
    { 0x1DB, "Powers up same-type moves." },   /* ADAPTABILITY */ \
    { 0x1DC, "Multi-hit moves hit 5 times." },   /* SKILL LINK */ \
    { 0x1DD, "Heals status problems in rain." },   /* HYDRATION */ \
    { 0x1DE, "Ups SP. ATK, loses HP in sun." },   /* SOLAR POWER */ \
    { 0x1DF, "Ups SPEED if suffering." },   /* QUICK FEET */ \
    { 0x1E0, "All moves become NORMAL." },   /* NORMALIZE */ \
    { 0x1E1, "Powers up critical hits." },   /* SNIPER */ \
    { 0x1E2, "Only hurt by attacks." },   /* MAGIC GUARD */ \
    { 0x1E3, "All attacks always land." },   /* NO GUARD */ \
    { 0x1E4, "Always moves last." },   /* STALL */ \
    { 0x1E5, "Powers up weaker moves." },   /* TECHNICIAN */ \
    { 0x1E6, "Prevents status in sunshine." },   /* LEAF GUARD */ \
    { 0x1E7, "Can't use held items." },   /* KLUTZ */ \
    { 0x1E8, "Moves ignore abilities." },   /* MOLD BREAKER */ \
    { 0x1E9, "Ups critical-hit ratio." },   /* SUPER LUCK */ \
    { 0x1EA, "Hurts the foe that KOs it." },   /* AFTERMATH */ \
    { 0x1EB, "Senses dangerous moves." },   /* ANTICIPATION */ \
    { 0x1EC, "Reveals a foe's move." },   /* FOREWARN */ \
    { 0x1ED, "Ignores foe's stat changes." },   /* UNAWARE */ \
    { 0x1EE, "Ups not very effective moves." },   /* TINTED LENS */ \
    { 0x1EF, "Weakens supereffective hits." },   /* FILTER */ \
    { 0x1F0, "Weak for its first 5 turns." },   /* SLOW START */ \
    { 0x1F1, "Can hit GHOST-type foes." },   /* SCRAPPY */ \
    { 0x1F2, "Draws in WATER moves." },   /* STORM DRAIN */ \
    { 0x1F3, "Slight HP recovery in hail." },   /* ICE BODY */ \
    { 0x1F4, "Weakens supereffective hits." },   /* SOLID ROCK */ \
    { 0x1F5, "Summons hail in battle." },   /* SNOW WARNING */ \
    { 0x1F6, "May gather HONEY." },   /* HONEY GATHER */ \
    { 0x1F7, "Checks the foe's held item." },   /* FRISK */ \
    { 0x1F8, "Powers up recoil moves." },   /* RECKLESS */ \
    { 0x1F9, "Type matches its held PLATE." },   /* MULTITYPE */ \
    { 0x1FA, "Boosts allies in sunshine." },   /* FLOWER GIFT */ \
    { 0x1FB, "Hurts sleeping foes." },   /* BAD DREAMS */ \
    { 0x87D, "Steals items on contact." },   /* PICKPOCKET */ \
    { 0x87E, "No added effects, more power." },   /* SHEER FORCE */ \
    { 0x87F, "Inverts stat changes." },   /* CONTRARY */ \
    { 0x880, "Foes can't eat BERRIES." },   /* UNNERVE */ \
    { 0x881, "Ups ATTACK if a stat falls." },   /* DEFIANT */ \
    { 0x882, "Weakens at half HP or less." },   /* DEFEATIST */ \
    { 0x883, "May disable a foe's move." },   /* CURSED BODY */ \
    { 0x884, "May heal an ally's status." },   /* HEALER */ \
    { 0x885, "Reduces damage to allies." },   /* FRIEND GUARD */ \
    { 0x886, "Hits lower DEF but up SPEED." },   /* WEAK ARMOR */ \
    { 0x887, "Doubles its weight." },   /* HEAVY METAL */ \
    { 0x888, "Halves its weight." },   /* LIGHT METAL */ \
    { 0x889, "Less damage at full HP." },   /* MULTISCALE */ \
    { 0x88A, "Ups ATTACK when poisoned." },   /* TOXIC BOOST */ \
    { 0x88B, "Ups SP. ATK when burned." },   /* FLARE BOOST */ \
    { 0x88C, "May restore a used BERRY." },   /* HARVEST */ \
    { 0x88D, "Dodges allies' attacks." },   /* TELEPATHY */ \
    { 0x88E, "Ups one stat, lowers another." },   /* MOODY */ \
    { 0x88F, "Blocks weather and powder." },   /* OVERCOAT */ \
    { 0x890, "May poison on contact." },   /* POISON TOUCH */ \
    { 0x891, "Heals HP upon switching out." },   /* REGENERATOR */ \
    { 0x892, "Prevents DEFENSE reduction." },   /* BIG PECKS */ \
    { 0x893, "Raises SPEED in a sandstorm." },   /* SAND RUSH */ \
    { 0x894, "Status moves may miss it." },   /* WONDER SKIN */ \
    { 0x895, "Stronger when moving last." },   /* ANALYTIC */ \
    { 0x896, "Disguised as its last ally." },   /* ILLUSION */ \
    { 0x897, "Transforms into the foe." },   /* IMPOSTER */ \
    { 0x898, "Ignores the foe's barriers." },   /* INFILTRATOR */ \
    { 0x899, "Spreads MUMMY on contact." },   /* MUMMY */ \
    { 0x89A, "Ups ATTACK after a KO." },   /* MOXIE */ \
    { 0x89B, "Ups ATTACK if hit by DARK." },   /* JUSTIFIED */ \
    { 0x89C, "Scary hits raise its SPEED." },   /* RATTLED */ \
    { 0x89D, "Reflects status moves." },   /* MAGIC BOUNCE */ \
    { 0x89E, "Ups ATTACK if hit by GRASS." },   /* SAP SIPPER */ \
    { 0x89F, "Status moves go first." },   /* PRANKSTER */ \
    { 0x8A0, "Stronger in a sandstorm." },   /* SAND FORCE */ \
    { 0x8A1, "Hurts to touch." },   /* IRON BARBS */ \
    { 0x8A2, "Changes form at half HP." },   /* ZEN MODE */ \
    { 0x8A3, "Ups its team's accuracy." },   /* VICTORY STAR */ \
    { 0x8A4, "Moves ignore abilities." },   /* TURBOBLAZE */ \
    { 0x8A5, "Moves ignore abilities." },   /* TERAVOLT */ \
    { 0x8A6, "Protects allies from TAUNT." },   /* AROMA VEIL */ \
    { 0x8A7, "Guards GRASS allies' stats." },   /* FLOWER VEIL */ \
    { 0x8A8, "BERRIES also restore HP." },   /* CHEEK POUCH */ \
    { 0x8A9, "Turns into its move's type." },   /* PROTEAN */ \
    { 0x8AA, "Halves physical damage." },   /* FUR COAT */ \
    { 0x8AB, "Steals items with moves." },   /* MAGICIAN */ \
    { 0x8AC, "Blocks ball and bomb moves." },   /* BULLETPROOF */ \
    { 0x8AD, "Ups SP. ATK if a stat falls." },   /* COMPETITIVE */ \
    { 0x8AE, "Powers up biting moves." },   /* STRONG JAW */ \
    { 0x8AF, "NORMAL moves become ICE." },   /* REFRIGERATE */ \
    { 0x8B0, "Prevents sleep for the team." },   /* SWEET VEIL */ \
    { 0x8B1, "Changes form as it battles." },   /* STANCE CHANGE */ \
    { 0x8B2, "FLYING moves go first." },   /* GALE WINGS */ \
    { 0x8B3, "Powers up pulse moves." },   /* MEGA LAUNCHER */ \
    { 0x8B4, "Grassy Terrain ups DEFENSE." },   /* GRASS PELT */ \
    { 0x8B5, "Passes its item to an ally." },   /* SYMBIOSIS */ \
    { 0x8B6, "Powers up contact moves." },   /* TOUGH CLAWS */ \
    { 0x8B7, "NORMAL moves become FAIRY." },   /* PIXILATE */ \
    { 0x8B8, "Lowers SPEED on contact." },   /* GOOEY */ \
    { 0x8B9, "NORMAL moves turn FLYING." },   /* AERILATE */ \
    { 0x8BA, "Its attacks hit twice." },   /* PARENTAL BOND */ \
    { 0x8BB, "Ups all DARK moves." },   /* DARK AURA */ \
    { 0x8BC, "Ups all FAIRY moves." },   /* FAIRY AURA */ \
    { 0x8BD, "Reverses aura abilities." },   /* AURA BREAK */ \
    { 0x8BE, "Heavy rain blocks FIRE." },   /* PRIMORDIAL SEA */ \
    { 0x8BF, "Harsh sun blocks WATER." },   /* DESOLATE LAND */ \
    { 0x8C0, "Winds guard FLYING types." },   /* DELTA STREAM */ \
    { 0x8C1, "Ups DEFENSE when hit." },   /* STAMINA */ \
    { 0x8C2, "Switches out at half HP." },   /* WIMP OUT */ \
    { 0x8C3, "Switches out at half HP." },   /* EMERGENCY EXIT */ \
    { 0x8C4, "Ups DEFENSE if hit by WATER." },   /* WATER COMPACTION */ \
    { 0x8C5, "Always crits poisoned foes." },   /* MERCILESS */ \
    { 0x8C6, "Its shell breaks at half HP." },   /* SHIELDS DOWN */ \
    { 0x8C7, "Hits switch-ins harder." },   /* STAKEOUT */ \
    { 0x8C8, "Ups WATER moves, no burns." },   /* WATER BUBBLE */ \
    { 0x8C9, "Powers up STEEL moves." },   /* STEELWORKER */ \
    { 0x8CA, "Ups SP. ATK at half HP." },   /* BERSERK */ \
    { 0x8CB, "Ups SPEED in a hailstorm." },   /* SLUSH RUSH */ \
    { 0x8CC, "Attacks without contact." },   /* LONG REACH */ \
    { 0x8CD, "Sound moves become WATER." },   /* LIQUID VOICE */ \
    { 0x8CE, "Healing moves go first." },   /* TRIAGE */ \
    { 0x8CF, "NORMAL moves go ELECTRIC." },   /* GALVANIZE */ \
    { 0x8D0, "Electric Terrain ups SPEED." },   /* SURGE SURFER */ \
    { 0x8D1, "Forms a school when healthy." },   /* SCHOOLING */ \
    { 0x8D2, "Its disguise takes a hit." },   /* DISGUISE */ \
    { 0x8D3, "Changes form after a KO." },   /* BATTLE BOND */ \
    { 0x8D4, "Changes form at half HP." },   /* POWER CONSTRUCT */ \
    { 0x8D5, "Can poison any type." },   /* CORROSION */ \
    { 0x8D6, "Acts as if always asleep." },   /* COMATOSE */ \
    { 0x8D7, "Blocks foes' priority moves." },   /* QUEENLY MAJESTY */ \
    { 0x8D8, "Hurts the foe that KOs it." },   /* INNARDS OUT */ \
    { 0x8D9, "Copies dance moves." },   /* DANCER */ \
    { 0x8DA, "Ups allies' special moves." },   /* BATTERY */ \
    { 0x8DB, "Halves contact damage." },   /* FLUFFY */ \
    { 0x8DC, "Blocks foes' priority moves." },   /* DAZZLING */ \
    { 0x8DD, "Ups SP. ATK at each faint." },   /* SOUL-HEART */ \
    { 0x8DE, "Lowers SPEED on contact." },   /* TANGLING HAIR */ \
    { 0x8DF, "Takes a fallen ally's ability." },   /* RECEIVER */ \
    { 0x8E0, "Takes a fallen ally's ability." },   /* POWER OF ALCHEMY */ \
    { 0x8E1, "Ups its best stat after a KO." },   /* BEAST BOOST */ \
    { 0x8E2, "Its type is its disc's." },   /* RKS SYSTEM */ \
    { 0x8E3, "Sets Electric Terrain." },   /* ELECTRIC SURGE */ \
    { 0x8E4, "Sets Psychic Terrain." },   /* PSYCHIC SURGE */ \
    { 0x8E5, "Sets Misty Terrain." },   /* MISTY SURGE */ \
    { 0x8E6, "Sets Grassy Terrain." },   /* GRASSY SURGE */ \
    { 0x8E7, "Prevents stat reduction." },   /* FULL METAL BODY */ \
    { 0x8E8, "Takes less at full HP." },   /* SHADOW SHIELD */ \
    { 0x8E9, "Weakens supereffective hits." },   /* PRISM ARMOR */ \
    { 0x8EA, "Ups supereffective hits." },   /* NEUROFORCE */
