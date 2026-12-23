/* Move descriptions for the extra TMs (TM51-TM184, host/tm_items.inc), replacing the
 * "Teaches <MOVE>." placeholder in texts[] (host/gen4.c) while keeping each TM's own
 * TM_DOC message key so host/tmnames.c still draws the TM tab and item picture.
 * Wrapped to <= 19 chars/line (max 3 lines) to fit cleanly inside Colosseum/XD's bag box. */
#define TM_DOCS \
    { TM_DOC + 0, "Heals 50% HP.{00}Flying-type removed{00}'til turn ends." },   /* TM51 ROOST */ \
    { TM_DOC + 1, "10% chance to lower{00}the target's Sp.{00}Def by 1." },   /* TM52 FOCUS BLAST */ \
    { TM_DOC + 2, "10% chance to lower{00}the target's Sp.{00}Def by 1." },   /* TM53 ENERGY BALL */ \
    { TM_DOC + 3, "Always leaves the{00}target with at{00}least 1 HP." },   /* TM54 FALSE SWIPE */ \
    { TM_DOC + 4, "Power doubles if{00}the target's HP is{00}50% or less." },   /* TM55 BRINE */ \
    { TM_DOC + 5, "Flings the user's{00}item at the target.{00}Power varies." },   /* TM56 FLING */ \
    { TM_DOC + 6, "70% chance to raise{00}the user's Sp. Atk{00}by 1." },   /* TM57 CHARGE BEAM */ \
    { TM_DOC + 7, "Survives attacks{00}this turn with at{00}least 1 HP." },   /* TM58 ENDURE */ \
    { TM_DOC + 8, "Generates a shock{00}wave to attack the{00}target." },   /* TM59 DRAGON PULSE */ \
    { TM_DOC + 9, "User recovers 50%{00}of the damage{00}dealt." },   /* TM60 DRAIN PUNCH */ \
    { TM_DOC + 10, "Burns the target." },   /* TM61 WILL-O-WISP */ \
    { TM_DOC + 11, "10% chance to raise{00}all stats by 1." },   /* TM62 SILVER WIND */ \
    { TM_DOC + 12, "For 5 turns, the{00}target's item has{00}no effect." },   /* TM63 EMBARGO */ \
    { TM_DOC + 13, "Hits adjacent{00}Pokemon. The user{00}faints." },   /* TM64 EXPLOSION */ \
    { TM_DOC + 14, "High critical hit{00}ratio." },   /* TM65 SHADOW CLAW */ \
    { TM_DOC + 15, "Power doubles if{00}the user moves{00}after the target." },   /* TM66 PAYBACK */ \
    { TM_DOC + 16, "Restores the item{00}the user last used." },   /* TM67 RECYCLE */ \
    { TM_DOC + 17, "User cannot move{00}next turn." },   /* TM68 GIGA IMPACT */ \
    { TM_DOC + 18, "Raises the user's{00}Speed by 2." },   /* TM69 ROCK POLISH */ \
    { TM_DOC + 19, "Lowers the target's{00}accuracy by 1." },   /* TM70 FLASH */ \
    { TM_DOC + 20, "High critical hit{00}ratio." },   /* TM71 STONE EDGE */ \
    { TM_DOC + 21, "Power doubles if{00}hit by target this{00}turn." },   /* TM72 AVALANCHE */ \
    { TM_DOC + 22, "Paralyzes the{00}target." },   /* TM73 THUNDER WAVE */ \
    { TM_DOC + 23, "More power the{00}slower user is than{00}target." },   /* TM74 GYRO BALL */ \
    { TM_DOC + 24, "Raises the user's{00}Attack by 2." },   /* TM75 SWORDS DANCE */ \
    { TM_DOC + 25, "Hurts foes on{00}switch-in. Factors{00}Rock weakness." },   /* TM76 STEALTH ROCK */ \
    { TM_DOC + 26, "Copies the target's{00}current stat{00}stages." },   /* TM77 PSYCH UP */ \
    { TM_DOC + 27, "Lowers foe Sp. Atk{00}by 2 if opposite{00}gender." },   /* TM78 CAPTIVATE */ \
    { TM_DOC + 28, "20% chance to make{00}the target flinch." },   /* TM79 DARK PULSE */ \
    { TM_DOC + 29, "30% chance to make{00}the foe(s) flinch." },   /* TM80 ROCK SLIDE */ \
    { TM_DOC + 30, "Slashes the target{00}with crossed{00}scythes or claws." },   /* TM81 X-SCISSOR */ \
    { TM_DOC + 31, "User must be{00}asleep. Uses{00}another known move." },   /* TM82 SLEEP TALK */ \
    { TM_DOC + 32, "Power and type{00}depends on the{00}user's Berry." },   /* TM83 NATURAL GIFT */ \
    { TM_DOC + 33, "30% chance to{00}poison the target." },   /* TM84 POISON JAB */ \
    { TM_DOC + 34, "User gains 1/2 HP{00}inflicted. Sleeping{00}target only." },   /* TM85 DREAM EATER */ \
    { TM_DOC + 35, "More power the{00}heavier the target." },   /* TM86 GRASS KNOT */ \
    { TM_DOC + 36, "Raises target{00}Attack by 2 and{00}confuses it." },   /* TM87 SWAGGER */ \
    { TM_DOC + 37, "User steals and{00}eats the target's{00}Berry." },   /* TM88 PLUCK */ \
    { TM_DOC + 38, "User switches out{00}after damaging the{00}target." },   /* TM89 U-TURN */ \
    { TM_DOC + 39, "Uses 1/4 max HP to{00}put up a{00}substitute." },   /* TM90 SUBSTITUTE */ \
    { TM_DOC + 40, "10% chance to lower{00}the target's Sp.{00}Def by 1." },   /* TM91 FLASH CANNON */ \
    { TM_DOC + 41, "Goes last. For 5{00}turns, turn order{00}is reversed." },   /* TM92 TRICK ROOM */ \
    { TM_DOC + 42, "Raises the user's{00}Attack and accuracy{00}by 1." },   /* TM93 HONE CLAWS */ \
    { TM_DOC + 43, "Damages target{00}based on Defense,{00}not Sp. Def." },   /* TM94 PSYSHOCK */ \
    { TM_DOC + 44, "Power doubles if{00}the target is{00}poisoned." },   /* TM95 VENOSHOCK */ \
    { TM_DOC + 45, "For 3 turns, target{00}floats but moves{00}can't miss it." },   /* TM96 TELEKINESIS */ \
    { TM_DOC + 46, "Removes the{00}target's Ground{00}immunity." },   /* TM97 SMACK DOWN */ \
    { TM_DOC + 47, "10% chance to{00}poison adjacent{00}Pokemon." },   /* TM98 SLUDGE WAVE */ \
    { TM_DOC + 48, "100% chance to{00}raise the user's{00}Speed by 1." },   /* TM99 FLAME CHARGE */ \
    { TM_DOC + 49, "100% chance to{00}lower the target's{00}Speed by 1." },   /* TM100 LOW SWEEP */ \
    { TM_DOC + 50, "Power doubles if{00}others used Round{00}this turn." },   /* TM101 ROUND */ \
    { TM_DOC + 51, "Power increases{00}when used on{00}consecutive turns." },   /* TM102 ECHOED VOICE */ \
    { TM_DOC + 52, "The user swaps{00}positions with its{00}ally." },   /* TM103 ALLY SWITCH */ \
    { TM_DOC + 53, "30% chance to burn{00}the target. Thaws{00}target." },   /* TM104 SCALD */ \
    { TM_DOC + 54, "User and foe fly up{00}turn 1. Damages on{00}turn 2." },   /* TM105 SKY DROP */ \
    { TM_DOC + 55, "Destroys the foe(s){00}Berry/Gem." },   /* TM106 INCINERATE */ \
    { TM_DOC + 56, "Forces the target{00}to move last this{00}turn." },   /* TM107 QUASH */ \
    { TM_DOC + 57, "Power doubles if{00}the user has no{00}held item." },   /* TM108 ACROBATICS */ \
    { TM_DOC + 58, "Power doubles if an{00}ally fainted last{00}turn." },   /* TM109 RETALIATE */ \
    { TM_DOC + 59, "User switches out{00}after damaging the{00}target." },   /* TM110 VOLT SWITCH */ \
    { TM_DOC + 60, "100% chance to{00}lower the foe(s){00}Sp. Atk by 1." },   /* TM111 STRUGGLE BUG */ \
    { TM_DOC + 61, "100% chance to{00}lower adjacent{00}foes' Speed." },   /* TM112 BULLDOZE */ \
    { TM_DOC + 62, "Always results in a{00}critical hit." },   /* TM113 FROST BREATH */ \
    { TM_DOC + 63, "Forces the target{00}to switch to a{00}random ally." },   /* TM114 DRAGON TAIL */ \
    { TM_DOC + 64, "Raises the user's{00}Attack and Sp. Atk{00}by 1." },   /* TM115 WORK UP */ \
    { TM_DOC + 65, "Has 1/4 recoil." },   /* TM116 WILD CHARGE */ \
    { TM_DOC + 66, "50% chance to lower{00}the target's{00}Defense by 1." },   /* TM117 ROCK SMASH */ \
    { TM_DOC + 67, "100% chance to{00}lower the foe(s){00}Sp. Atk by 1." },   /* TM118 SNARL */ \
    { TM_DOC + 68, "Traps and damages{00}the target for 4-5{00}turns." },   /* TM119 INFESTATION */ \
    { TM_DOC + 69, "Attack depends on{00}terrain (default{00}Tri Attack)." },   /* TM120 NATURE POWER */ \
    { TM_DOC + 70, "100% chance to{00}raise the user's{00}Attack by 1." },   /* TM121 POWER-UP-PUNCH */ \
    { TM_DOC + 71, "No additional{00}effect. Hits{00}adjacent foes." },   /* TM122 DAZZLING GLEAM */ \
    { TM_DOC + 72, "Lowers the target's{00}Sp. Atk by 1." },   /* TM123 CONFIDE */ \
    { TM_DOC + 73, "User recovers 50%{00}of the damage{00}dealt." },   /* TM124 LEECH LIFE */ \
    { TM_DOC + 74, "No additional{00}effect. Hits{00}adjacent Pokemon." },   /* TM125 BRUTAL SWING */ \
    { TM_DOC + 75, "This move does not{00}check accuracy." },   /* TM126 SMART STRIKE */ \
    { TM_DOC + 76, "For 5 turns, halves{00}damage to allies{00}(Hail)." },   /* TM127 AURORA VEIL */ \
    { TM_DOC + 77, "Flies up turn 1,{00}then strikes turn{00}2." },   /* TM128 FLY */ \
    { TM_DOC + 78, "Hits adjacent{00}Pokemon. Double{00}damage on Dive." },   /* TM129 SURF */ \
    { TM_DOC + 79, "20% chance to make{00}the target flinch." },   /* TM130 WATERFALL */ \
    { TM_DOC + 80, "30% chance to make{00}the target flinch." },   /* TM131 HEADBUTT */ \
    { TM_DOC + 81, "Boosts an ally's{00}move power by 1.5x." },   /* TM132 HELPING HAND */ \
    { TM_DOC + 82, "Fails when used." },   /* TM133 TELEPORT */ \
    { TM_DOC + 83, "Does damage equal{00}to the user's{00}level." },   /* TM134 SEISMIC TOSS */ \
    { TM_DOC + 84, "Uses target's{00}Attack stat for{00}damage." },   /* TM135 FOUL PLAY */ \
    { TM_DOC + 85, "10% chance to{00}paralyze the{00}target." },   /* TM136 THUNDER PUNCH */ \
    { TM_DOC + 86, "20% chance to burn,{00}paralyze, or{00}freeze." },   /* TM137 TRI ATTACK */ \
    { TM_DOC + 87, "10% chance to burn{00}the target." },   /* TM138 FIRE PUNCH */ \
    { TM_DOC + 88, "10% chance to{00}freeze the target." },   /* TM139 ICE PUNCH */ \
    { TM_DOC + 89, "Lasts 2-3 turns.{00}Confuses the user{00}afterwards." },   /* TM140 OUTRAGE */ \
    { TM_DOC + 90, "Hits adjacent{00}Pokemon. The user{00}faints." },   /* TM141 SELF-DESTRUCT */ \
    { TM_DOC + 91, "10% chance to lower{00}the target's Attack{00}by 1." },   /* TM142 PLAY ROUGH */ \
    { TM_DOC + 92, "Lowers the user's{00}Attack and Defense{00}by 1." },   /* TM143 SUPERPOWER */ \
    { TM_DOC + 93, "User recovers 50%{00}of the damage{00}dealt." },   /* TM144 MEGA DRAIN */ \
    { TM_DOC + 94, "Scatters coins." },   /* TM145 PAY DAY */ \
    { TM_DOC + 95, "High critical hit{00}ratio." },   /* TM146 DRILL RUN */ \
    { TM_DOC + 96, "A brutal ramming{00}attack using{00}out-thrust horns." },   /* TM147 MEGAHORN */ \
    { TM_DOC + 97, "A strong punch{00}thrown with{00}incredible power." },   /* TM148 MEGA PUNCH */ \
    { TM_DOC + 98, "Charges turn 1;{00}hits foes turn 2.{00}High crit." },   /* TM149 RAZOR WIND */ \
    { TM_DOC + 99, "Forces the target{00}to switch to a{00}random ally." },   /* TM150 WHIRLWIND */ \
    { TM_DOC + 100, "An extremely{00}powerful kick with{00}intense force." },   /* TM151 MEGA KICK */ \
    { TM_DOC + 101, "OHKOs target. Fails{00}if user is lower{00}level." },   /* TM152 HORN DRILL */ \
    { TM_DOC + 102, "30% chance to{00}paralyze the{00}target." },   /* TM153 BODY SLAM */ \
    { TM_DOC + 103, "Has 1/4 recoil." },   /* TM154 TAKE DOWN */ \
    { TM_DOC + 104, "Has 33% recoil." },   /* TM155 DOUBLE-EDGE */ \
    { TM_DOC + 105, "10% chance to lower{00}the target's Speed{00}by 1." },   /* TM156 BUBBLE BEAM */ \
    { TM_DOC + 106, "Squirts water to{00}attack the target." },   /* TM157 WATER GUN */ \
    { TM_DOC + 107, "Has 1/4 recoil." },   /* TM158 SUBMISSION */ \
    { TM_DOC + 108, "If hit by a{00}physical move,{00}deals 2x damage." },   /* TM159 COUNTER */ \
    { TM_DOC + 109, "Raises the user's{00}Attack by 1 if hit{00}during use." },   /* TM160 RAGE */ \
    { TM_DOC + 110, "Deals 40 HP of{00}damage to the{00}target." },   /* TM161 DRAGON RAGE */ \
    { TM_DOC + 111, "OHKOs target. Fails{00}if user is lower{00}level." },   /* TM162 FISSURE */ \
    { TM_DOC + 112, "The last move the{00}target used{00}replaces this one." },   /* TM163 MIMIC */ \
    { TM_DOC + 113, "Waits 2 turns;{00}deals double the{00}damage taken." },   /* TM164 BIDE */ \
    { TM_DOC + 114, "Picks a random{00}move." },   /* TM165 METRONOME */ \
    { TM_DOC + 115, "An egg is forcibly{00}hurled at the{00}target." },   /* TM166 EGG BOMB */ \
    { TM_DOC + 116, "This move does not{00}check accuracy.{00}Hits foes." },   /* TM167 SWIFT */ \
    { TM_DOC + 117, "Raises Def by 1 on{00}turn 1; hits on{00}turn 2." },   /* TM168 SKULL BASH */ \
    { TM_DOC + 118, "Heals the user by{00}50% of its max HP." },   /* TM169 SOFT-BOILED */ \
    { TM_DOC + 119, "Charges turn 1,{00}hits turn 2. 30%{00}flinch." },   /* TM170 SKY ATTACK */ \
    { TM_DOC + 120, "Deals random damage{00}of 0.5x-1.5x level." },   /* TM171 PSYWAVE */ \
    { TM_DOC + 121, "100% chance to{00}confuse the target." },   /* TM172 DYNAMIC PUNCH */ \
    { TM_DOC + 122, "Curses if Ghost,{00}else -1 Spe, +1{00}Atk, +1 Def." },   /* TM173 CURSE */ \
    { TM_DOC + 123, "Power doubles with{00}each hit. Repeats{00}for 5 turns." },   /* TM174 ROLLOUT */ \
    { TM_DOC + 124, "100% chance to{00}paralyze the{00}target." },   /* TM175 ZAP CANNON */ \
    { TM_DOC + 125, "Lowers the foe(s){00}evasiveness by 2." },   /* TM176 SWEET SCENT */ \
    { TM_DOC + 126, "User must be{00}asleep. 30% flinch{00}chance." },   /* TM177 SNORE */ \
    { TM_DOC + 127, "100% chance to{00}lower the foe(s){00}Speed by 1." },   /* TM178 ICY WIND */ \
    { TM_DOC + 128, "30% chance to{00}paralyze the{00}target." },   /* TM179 DRAGON BREATH */ \
    { TM_DOC + 129, "100% chance to{00}lower the target's{00}accuracy by 1." },   /* TM180 MUD-SLAP */ \
    { TM_DOC + 130, "Raises the user's{00}Defense by 1." },   /* TM181 DEFENSE CURL */ \
    { TM_DOC + 131, "Protects user from{00}moves this turn." },   /* TM182 DETECT */ \
    { TM_DOC + 132, "Power doubles with{00}each hit, up to{00}160." },   /* TM183 FURY CUTTER */ \
    { TM_DOC + 133, "Sleeping target{00}loses 1/4 max HP{00}each turn." }   /* TM184 NIGHTMARE */
