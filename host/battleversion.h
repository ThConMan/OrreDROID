/* The online battle version: which battles this game plays the same as another game.
 *
 * Both online games run the whole battle and only the players' choices cross the network (host/online.c), so two
 * games can battle only if they would play every turn alike. The launcher used to take that to mean the very same
 * build. Now it puts this number in the room's build instead (src/online.js in the launcher: "colosseum-battle-N",
 * "xd-battle-N", "cross-battle-N"), so games of different versions battle as long as their battles are alike.
 *
 * Bump COLO_BATTLE_VERSION in the same commit as anything that could make a battle go otherwise, in either game:
 * - a move's, ability's, item's or status's effect, damage, accuracy, speed or turn order, a battle message's timing
 *   that the battle waits on, or how a Pokemon is made from a member line;
 * - which random numbers a battle draws, how many, or in what order (host/online.c's CHECK counts them);
 * - Generation 4's rules, Pokemon, moves or items (host/gen4.c and its tables), or the shared set of a room for both
 *   games (host/crossplay.c);
 * - the online lines, the rules line and what the game reads from them (host/online.c, host/xd/online.c), the pick
 *   screen, timers, spectating or replays;
 * - a decomp pin or patch that changes battle code (patches/series*, the fight and waza files);
 * - a compiler or flag change that changes battle results (e.g. evaluation order, as patches/series/44's GSrand).
 * Not for: graphics, widescreen, sound, menus outside the battle, the story, the field, saves, texture packs, the
 * Pokedex, cheats or settings that don't reach a battle.
 *
 * One number for both games: a room for both games pairs a Colosseum game and an XD game by it too. When unsure, bump
 * it: a bump only asks players to update. A change that should have bumped it and didn't ends the battle on its first
 * different turn as out of sync (CHECK and the digest, host/onlinedigest.c), and the launcher's message names both
 * players' game versions, so the report says which change it was. */
#ifndef COLO_BATTLEVERSION_H
#define COLO_BATTLEVERSION_H

#define COLO_BATTLE_VERSION 18

#define COLO_BATTLE_VERSION_TEXT_(n) #n
#define COLO_BATTLE_VERSION_TEXT(n) COLO_BATTLE_VERSION_TEXT_(n)
/* The words the launcher finds in the game's executable (main.js onlineFeatures): one string, number included. */
#define COLO_BATTLE_VERSION_LINE "online: battle version " COLO_BATTLE_VERSION_TEXT(COLO_BATTLE_VERSION) ";\n"

#endif
