# Developer guide

How the port is put together and where changes go. To build and play, see the [README](../README.md).

## Where a fix goes

Decide this first: it says where the fix lives, and how it is proven.

- **Decompilation bugs go in the decomp.**
  Source that does not do what retail does (a wrong member, a swapped argument, a wrong constant, a wrong prototype) is fixed there, on the port's branch of [our fork](https://github.com/chasem-dev/pkmn-colosseum), and proven by the decomp's own build: `ninja` still reproduces all 26 original binaries.
  A decomp bug can show up only on PC (the original compiler and clang read the same wrong source differently), and it is still a decomp bug.
- **The decomp stays byte-matching.**
  A change lands in the fork only when `build/GC6E01/main.dol` and every REL keep their hashes.
  When the only correct form changes the bytes, the fork keeps its matching form and the PC form goes in a patch (below), which says why.
- **PC-only changes go in `patches/series/`**: forms clang needs that the original compiler does not, and adaptations to a 64-bit host.
  Each patch has one purpose, is named for it, and opens with a comment saying why it exists.
  **A patch never changes what the game does.** It adapts retail's behaviour to the PC. If a patch would make the game behave differently from retail, it is either a decomp bug (above) or a feature (below).
- **Emulation of the hardware and the SDK goes in `host/`** (OS, DVD, VI, audio, pads), never in game source.
- **Graphics emulation goes in `ext/sms_gx`**, which the Super Mario Sunshine port shares.
- **Features retail does not have** (widescreen, battle speed, HD text) keep their code in `host/`, with the game calling them at a few chosen points.
  Each call into the game's code is one named patch, so what a feature touches can be read in one place.
- **`tools/befix.py` is a compiler pass, and it does not guess.**
  It rewrites what every unit needs alike: byte order, retail addresses, function pointers, hardware registers.
  It must not depend on what a particular function does. A fix for one function, or a heuristic about what a register held, belongs in the source.

An example: `fn_801E1924` calls `THPPlayerSetBuffer()` with no arguments, because on the console the buffer is still in `r3` from `GSmemLock`.
Worked out at build time, that once put a memory handle where the pointer should be, and every movie crashed.
It is now an explicit argument, which anyone can read.

## How a change is proven

| What changed | Proof |
| --- | --- |
| The decomp fork | `ninja` in the decomp: every binary keeps its hash |
| A patch, `befix.py`, or anything else that changes game code | Every unit's IR compared with the last build, on Linux and `--win64`, with each difference explained |
| `host/`, `ext/` | A check of what changed, and the launcher's Game build |

`tools/regress/regress.py` isn't run for every change: it is for one that could reach far, such as the game's timing or something many scenes share.
Nothing is proven by a hash of something the change did not touch, and no check is weakened to make a change pass.
Comparing objects covers the game's units, not the program: nothing here links `host/` for Windows or macOS. The launcher's Game build does, on every system, and stops at the disc check. It runs on any pull request there, so a test branch that changes only `src/game-release.json` proves a commit builds. It once caught `gmtime_r` taken by address, which MinGW can't link.
If a difference can't be explained, the change waits.

## The regression suite

`tools/regress/regress.py` plays the runs in `tools/regress/routes.py` and compares them with `tools/regress/baseline.txt`.

- `COLO_DETERMINISTIC=1` takes the wall clock out of the game: a retrace happens only when no game thread can run, the clock follows the retraces, and the AI interrupt follows them too.
  A run with the same input then does the same thing every time. Each run is made twice, and the two must agree in everything, game memory included.
- A run passes on what it showed and played: `frame:` is a hash of a drawn frame, `audio` of all the sound, and `log:` how often a line the run must reach appears.
- Frames are drawn by Mesa's software renderer (llvmpipe), whatever GPU the machine has. A new Mesa can change them: record again if every frame differs from the first one on, and nothing else does. That is slow: `all` takes about 35 minutes on four cores, or 20 with `--once`.
- `--no-frames` leaves frames out and draws on the GPU, for about a minute, and is what a machine without llvmpipe uses. It is a quick look, not a pass: with the blink fix of `43-rolls-at-the-consoles-rate.patch` turned off, `story-item`'s sound differs but `battle-now` passes. A change that could reach far is run with frames.
- `state@N`, a hash of game memory at retrace N, is not in the baseline. It only checks a run against itself. Stale bytes in that memory change with code size and stack layout when nothing the game does has, so the baseline had to be recorded again for changes that changed nothing, and a real difference looked the same as a false one. To see where two builds' memory differs, use `tools/regress/memdiff.py`.
- Game code copies structs it only partly filled, as on the console, so a change to a function's stack layout can change stale bytes in game memory without changing what the game does. `COLO_STATE_DUMP` writes the memory, and `memdiff.py` compares two builds' dumps, so that a difference can be looked at and explained.
- A run that fails after a change to what the game does may only need its route redone: a press now lands on something else. Look at the frames before recording.
- `--record` replaces the baseline. Only record a difference you can explain.
- Every run but `story-hd` sets `COLO_HD_MODELS=0`, so it plays retail's models: the HD ones change what is in game memory and on screen, and `story-hd` is the run that has them.
- Game memory holds addresses of the executable. The hash leaves them out, but not a piece of one: the byte at `0x80473755`, stale from the host's stack, moves when `host/` changes size. `fightTrainerSortFightTrainerDataIdToHeroTemotiPokemon` copies it into the party from a stack array `pokemonInit` only partly filled, and nothing reads it. That alone changes `state@` from a battle on, with no change in what the game does.
- Stale bytes also hold addresses in the game's stacks, which the hash counts. `colo_low_alloc` gives each block at least `0x20000`, so a new call before a thread starts moves that thread's stack, and every `state@` after it changes, from `boot` on if it is early. Two builds' dumps then differ by a multiple of `0x20000` in words of `0x7xxxxxxx`.

The suite was checked against the bugs it exists for: with the argument fill of `d19f35b` every run crashes, and with the one before `2d75143` the Super Potion in `story-item` fails.
It was checked the other way too: a build 64 KiB larger with a thread stack moved, whose memory hash differs from retrace 300, passes every run, and turning the blink fix off fails `battle-now` from its first battle.

## The shader warm-up's lists

Each game hands sms_gx the shader programs it is known to draw with, so they are compiled before they are drawn instead of stuttering a place's first seconds (`ext/sms_gx/README.md`, Shader warm-up): `host/shader_keys.inc` for Colosseum, `host/xd/shader_keys.inc` for XD, made by `tools/gx/shader_keys.py`. A program the lists miss is still compiled when first drawn, so a missing one costs a hitch, never a wrong picture.

- `SMS_GX_SHADER_KEYS=file` records each program under the floor it was drawn on (65534: before the first floor). Run hidden and fast with `SMS_HEADLESS=1 COLO_DETERMINISTIC=1`, and players' defaults otherwise: `COLO_HD_MODELS=1` for Colosseum, whose HD models draw with programs of their own.
- Colosseum's floors: `COLO_BOOT_FLOOR=id@retrace,id@retrace,...` changes floor at each, from boot (`COLO_PRESENCE_FLOORS=1` lists them). A few event floors crash when entered without their story (`0x81`, `0x82`, `0x89`, `0x397`, `0x39e`): leave them out. Its battles: the routes in `tools/regress/routes.py`.
- XD's floors: `COLO_XD_WARP=all` (`COLO_XD_WARP_START=2`: the first two wait for a press), once the player can walk, from a save on the card: `600:1000,900:0100,1100:0100,1300:0100,1500:0100,w35:90:0008,w35:120:0100` continues it, and a B press every 300 reads clears what a warp opens.
- `--cache` adds a program cache's keys (the launcher's `game-cache/gx-programs*.bin`, any renderer) under no floor, and `--keep` adds to the list instead of replacing it, so a player's cache from a long game is a good source.
- Changing `ShaderKey` or `ProgramKey` means bumping `kShaderKeyLayout` and recording both lists again; until then the warm-up stays off and the log says so.

## What is left to review

`COLO_NO_VALUE` marks an argument the decomp leaves to a register, and passes 0. Each site has been read against its callee and retail's code: the callee never reads the argument, so nothing depends on it. The sites where retail passes a real value are gone: `patches/series/41-fix-lost-arguments.patch` passes it.

## Against the real game

`tools/oracle/oracle.py RUN` plays a route into the retail game in Dolphin and into the port, and compares game memory at checkpoints.
Nothing else here can say the port is right: `tools/regress` only says what changed. It needs [a Dolphin built for it](https://github.com/dolphin-emu/dolphin) with a memory trace (`DOLPHIN_ORACLE`, default `~/dolphin-oracle`), and takes about a minute.

It works because the port keeps the console's memory: its sections at their retail addresses, in the console's byte order, so two runs compare word for word. Both follow a route's inputs to the same screens at nearly the same field, a Dolphin movie polling twice a field.

Read a difference; don't assume it. On `battle-now`, through the menus to the team screen, `.init`, `.text`, `.rodata` and `.sdata2` are the same and `.data` differs in about 47 words, every one explained:

| Where | Why |
| --- | --- |
| heap pointers, `0x809d…` against `0x809c…` | the port's arena starts 64 KiB lower |
| `ResetFunctionInfo`, `GXResetFuncInfo`, `Si`, `__files`, `__OSArenaLo` | SDK and C library state `host/` replaces |
| `lbl_803156E0`, `lbl_803254E0`, `lbl_803357E0` | 64 KiB read buffers holding stale file bytes |
| `lbl_80478C90` | the random number state: the clocks differ, so the same screen can have another opponent |

`.bss` differs far more, being the game's working state at two slightly different moments. `0x801CFC2C` and `0x801CFC7C` are Dolphin's own patches of this game, and are left out.

## Online battles

`host/online.c` says how they work. The point to keep in mind: both games run the whole battle, and only the players' choices cross the network, so anything that changes what a battle does must do it the same in both. Each choice carries the battle's random state (`CHECK`) and a digest of what the battle shows (`d=`: HP, status, items, stat stages, conditions, weather, `host/onlinedigest.c`), and a difference in either ends the battle as out of sync.

Two games battle when their battle version matches (`host/battleversion.h`), not only on the very same build: the launcher puts the number in the room's build, so a player on an older game can still battle a newer one until a battle change comes. Bump `COLO_BATTLE_VERSION` in the same commit as any change that could make a battle go otherwise, in either game: effects, damage, turn order, random draws, Generation 4's rules and tables, the crossplay set, the online lines, picks, timers, spectating and replays, or a decomp or compiler change that reaches battle code. The header lists what counts. When unsure, bump it. A missed bump shows up as a battle that stops out of sync.

Try two games on one machine, headless, with `tools/online_relay.py` in place of the launcher and the room:

```sh
tools/online_relay.py 47123 &
COLO_ONLINE=47123 COLO_INPUT=... ./build/colosseum rom/GC6E01.iso &   # the host
COLO_ONLINE=47123 COLO_INPUT=... ./build/colosseum rom/GC6E01.iso     # the joiner
```

`COLO_INPUT` works as ever (window entries are the steady way through a battle: `w4b` the fight menu, `w4c` its moves, `w6a` and `w63` the party after a faint). Give the two different `COLO_BATTLE_SPEED`s: the games must agree however far apart they run. A run is good when every `act` and `irekae` line carries the same check on both sides, and both print the same `end`.

A third game started on the same port is a spectator's (`config 2`): it plays the battle from both players' lines, which the relay passes it as `from SIDE LINE`, all of them so far and then each as it comes. Start it late to see it catch up (its log says `catching up`, then `caught up`). It is good when its log has `CHECK agrees` and `state agrees` for every line, no `have parted`, and it prints the players' `end`.

The game's versus battle (fight kind `0x10`) keeps moves secret from the player beside you, with its own menus and a choice timer, so an online battle is set up as a versus battle and then played as a Battle Now (kind `0xC`), which has neither. The battle timers' threads were never reached before this (`patches/series/43-timer-thread-args.patch`).

A room's timers come back through the rules line (`turn=SECONDS battle=MINUTES`) as Battle Mode's own rule record, so the game's own choice countdown and battle clock show. A player's choice time is their own game's, and its pick when time runs out is an ordinary `act`. The battle's time is not: `act` lines end with their game's clock, and both games end the battle at the top of the first turn after the later of the two clocks passes the limit (`patches/series/63-online-timers.patch`). To try them, put `rules turn=10 battle=1` before `config`, give one side no `COLO_INPUT` so its choices run out, and check both sides log `the battle's time is up` after the same number of `act` lines and print the same `end`.

## The decomp

The port builds [our fork](https://github.com/chasem-dev/pkmn-colosseum) at the commit in `patches/pkmn-colosseum-base.txt`, which `tools/ci/linux-build.sh` pins too.
Changes that keep the original bytes go there, proven by its own build: `python configure.py && ninja`, then `build/tools/dtk shasum -c config/GC6E01/build.sha1` lists all 26 binaries `OK`. `ninja` rewrites `config/GC6E01`: leave those out of a commit.
`include/game/bios_records.h` began that way: 412 accessors of 29 records now read named fields instead of raw offsets, with every object the same. So do the battle move effects (`battle_waza_types.h`), the visual effects (`effect/effect_work.h`), the PDA (`pda_state.h`), `MSG_TASK_WORK` and `GSgfxState`. `include/game/records/` has generated records of single globals, named by offset until someone works out what each field is.

Three things leave a raw cast in place, and each is deliberate:

- A line the frozen patch needs as context stays as it was, until that patch is regenerated.
- The original compiler can allocate registers differently for a field than for a cast, mostly in functions with inlined helpers. Then `ninja` fails its hashes, and that function stays raw.
- Not everything is a record: `lbl_8047B610` is the battle script's program counter, and the locals of `gba_conv.c` are named for registers and hold different things in turn, so they need a rewrite rather than fields.

A field can also change what clang makes, though the original compiler's bytes stay the same: `GSgfxState` changed five objects and one stale stack byte, so its memory hashes were recorded again. Compare the objects as well as the hashes.

Moving a change from `patches/series` into the fork can stop `patches/pkmn-colosseum-port.patch` applying, as it is frozen and needs its context. `void` functions given their results keep the bytes, but they change declaration lines that patch depends on (151 hunks), so they stay in the series until it is regenerated.
The series has context too. `tools/rebase_series.py OLD NEW` carries it over to a new decomp commit, three-way, and stops at a conflict it can't settle.
