# Pokémon Colosseum — native PC port (bring-up)

<p align="center">
  <a href="https://github.com/chasem-dev/colosseum-launcher/releases/latest"><img src="download-button.svg" width="248" height="60" alt="Download Colosseum Launcher from the latest release"></a>&nbsp;&nbsp;<a href="https://discord.gg/pkVwBrSwsZ"><img src="discord-button.svg" width="248" height="60" alt="Join the Pokémon Colosseum Port Discord server"></a>
</p>

A native 64-bit x86-64 build of Pokémon Colosseum (GC6E01, NTSC-U), compiled from the
[pkmn-colosseum](https://github.com/dougchansan/pkmn-colosseum) decompilation's C sources,
rendering through sms_gx (`ext/sms_gx`, from [sms-pc-port](https://github.com/chasem-dev/sms-pc-port)) on
Vulkan, at 4x internal resolution and 60 fps by default. It builds and runs on **Linux**,
**Windows** (64-bit) and **macOS** (native on Apple silicon, and on Intel).

No game data is included: the port reads the DOL's data, the REL modules and every asset
from your own disc image at run time.

Status: boots with its movies (THP) and music and sound (MusyX) through the title screen
and menus; saves to a memory card kept as files; story mode reaches **Outskirt Stand**,
where Wes can be walked around; Battle Mode ("Battle Now") battles are played to their end
(team selection, turns, switching after a faint, the result) and go on to the next. Reverb (MusyX's aux effects) is not mixed.

## How it works

The decomp is a byte-matching one: much of its data is untyped big-endian word blobs, it
reads structures through raw pointer offsets, and it leans on retail memory layout. Rather
than rewrite all of that, the port keeps the console's memory model and compiles the C
natively:

* **Code**: every game unit is compiled by clang for x86-64 with 32-bit pointers (the x32
  data model), to LLVM IR. `tools/befix.py` then rewrites the IR: every load and store of
  a multi-byte value is byte-swapped (game memory stays big-endian), globals are mapped to
  their retail addresses, function pointers use retail addresses (indirect calls go through
  `colo_fn`, a table generated at link time), and hardware-register stores become calls.
  The result is assembled as an ordinary ELF64 object and linked into a 64-bit executable.
* **Memory**: MEM1 is mapped at 0x80000000 and the DOL's sections are loaded there from the
  disc, so every global the code names has its retail address and initial value. REL
  modules get fixed homes above 24 MiB (`tools/rels.py`, `host/rel.c`); modules the decomp
  does not configure (most map modules) run their tiny prolog/epilog through a small
  PowerPC interpreter (`host/ppcint.c`).
* **Host layer** (`host/`): the Dolphin OS (threads with GameCube priority scheduling,
  interrupts, alarms, message queues), DVD from the disc image, PAD (keyboard and SDL game
  controllers), VI, ARAM/ARQ, the memory card (`card.c`), the GS engine's coroutine
  threads (`gsthread.c`), the MTX library, and GX via sms_gx with wrappers for big-endian
  arguments (`gx_wrap.cpp`).
* **Audio**: the decomp's MusyX runs as game code; the DSP microcode's mixing is done by
  `port_src/musyx_dsp.c` (ADPCM/PCM voices from ARAM, the DSP's polyphase resampling, envelopes, volume
  ramps, depop fades) and `host/audio.c` plays the AI's 5 ms blocks through SDL, converted from 32 kHz to the
  output device's own rate by `host/resample.c`.
* **Movies**: the decomp's THP player runs as game code, with the SDK's JPEG/ADPCM
  decoders from the Super Mario Sunshine decomp as host code (`ext/sms_thp`).
* **120 fps** (`COLO_FPS=120`): the timer ticks twice a retrace and the frame loop runs on every tick, but the
  retrace itself stays at 59.94 Hz (`host/vi.c`), so `GSgetFrameStep` reads 0, 1, 0, 1 and the game's whole-retrace
  timers, script waits, text and pads keep their timing. What moves takes `GSgetFrameStepF` instead, which reads what
  has passed since that caller last ran: 0.5 for code on every frame, 1 for code on the retrace. Between retraces the
  frame buffers still turn over, and HSD leaves out the game's own callbacks (`colo_vi_half_tick`). Per-frame logic
  with no step keeps its 60 fps rate through `colo_whole_frame` or `colo_frame_share`, and the hero, a script native,
  takes two half steps to a script tick. Particles, effects and window slides stay on whole steps: the right speed,
  at 60 Hz. Each place keeps its step for each GS thread, so a function a script calls on the retrace and the frame
  calls on every frame gets 1 in one and 0.5 in the other; fast-forward's cap while steering holds the half step as it
  holds the whole one; and a frame that runs past its tick starts the next at once instead of waiting a tick more.
  XD (`patches/series-xd/402-xd-fps-120.patch`) paces itself: its triple buffer flips on the ticks between retraces too,
  its frame time comes in half retraces, `timeGetLastFrameTime` counts the whole retraces each frame completes
  (0, 1, 0, 1) while what moves takes the frame's own time, and its sums of whole retraces (battle messages, the HP
  bars) take whole retraces.
* **Source fixes**: `patches/pkmn-colosseum-port.patch`, on the decomp's pinned commit, makes a
  copy of it clang can compile (`build/mirror`; the decomp itself is untouched):
  CodeWarrior address-bound variables, conflicting prototypes, PowerPC bit-field order,
  MSL varargs, the 11 assembly functions in C (`tools/asm_c/`), and a set of AI-decomp
  idioms that only worked on PowerPC because of what CodeWarrior or the registers did.
  The patch is the only copy of these fixes: edit the file in `build/mirror`, then
  `tools/decomp_patch.py save`, with `DECOMP` set. `tools/prep.py`, `tools/fixconf.py` and
  `tools/manual_fixes.py` made the patch (each fix says why) and only run through
  `tools/remirror.sh`, for moving the decomp's pin: a build doesn't use them.
* **CodeWarrior/PowerPC semantics**: the decomp often leaves an argument or a result in a register, as the console's
  compiler allowed. Those are written out in `patches/series`, and `tools/check_calls.py` compares every call with every
  definition across units and fails the build on one that disagrees (`tools/check_calls_allow.txt` lists what has been
  looked at and left). `befix.py` makes integer division by zero yield a value instead of trapping, and empty busy-wait
  loops call `colo_spin()`.

## Testing

`tools/regress/regress.py` plays scripted runs headless, through the real movies, into a battle and an item used in one, and compares
them with `tools/regress/baseline.txt`: what the game drew and played, drawn by Mesa's software renderer so that any Linux machine agrees.
It takes about 35 minutes, or a minute as a quick look with `--no-frames`, and needs the disc image, so it runs on a machine that has one:
CI has none and stops at the disc check. See [docs/DEVELOPMENT.md](DEVELOPMENT.md) for where a fix goes and how it is proven.

`tools/oracle/oracle.py` plays a route into the retail game in Dolphin too, and compares game memory with the port's word for word.

## Build and run

The same `./build.sh` and `./run.sh` on every platform (Windows: in an MSYS2 MINGW64 shell, or
`build.cmd` and `run.cmd`); the sections below cover what Windows and macOS need first.

```sh
DECOMP=/path/to/pkmn-colosseum ./build.sh      # decomp with orig/GC6E01 extracted, `ninja build.ninja` run once
./run.sh /path/to/GC6E01.iso                   # or put it at rom/GC6E01.iso
```

The decomp defaults to `../pkmn-colosseum`. The renderer, the THP decoders and the SDK headers
they build with are in `ext/`.

`COLO_UNIT_CACHE=/some/folder ./build.sh` keeps what the game's units compile to, so a build in
another worktree, or after deleting `build/`, reuses it (`tools/unit_cache.py`). It is off unless set,
and nothing trims the folder: each change to what compiles the units adds about 180 MB, so delete it now
and then. Keep the variable out of your shell's profile if you use the launcher on the same machine:
the launcher treats it as your own setting and then uses neither of its compiler caches.


### CI (GitLab)

`.gitlab-ci.yml` builds the Linux port on each merge to master (Ubuntu 24.04, so it runs on glibc 2.39 and
newer) and keeps `build/colosseum-linux-x86_64.tar.gz` as the job's artifact: the executable,
`run.sh` and `bindings.txt` (it needs SDL2 and EGL from the system, and your own disc image to
run). `tools/ci/linux-build.sh` does the same from any clean checkout: it fetches the decomp at a
fixed commit and the compilers (ninja, zig's clang) into `build/ci-deps`, and keeps
the unit cache there too (entries unused for two weeks are removed). It needs no game files: the REL layout comes from `tools/rel_headers.json` and the decomp's link
lists from `tools/decomp_manifest.json.gz` (`tools/rels.py --save-table` and
`tools/colo-tools/manifest.py DECOMP manifest.json --save` write them again from a decomp that has
the game's files, as when its pinned commit changes).

### Windows (64-bit)

The same scripts, in an [MSYS2](https://www.msys2.org) MINGW64 shell or from PowerShell/cmd with
`build.cmd` / `run.cmd`. One-time setup:

```sh
pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja \
    mingw-w64-x86_64-python mingw-w64-x86_64-SDL2 rsync patch unzip
```

`build.sh` downloads [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) into `build/deps` for its
clang 19 (the game's x32 code; set `COLO_CLANG` and `COLO_CLANG_INC` to use another clang 19+) and writes `build/colosseum.exe` with `SDL2.dll` beside it.
Its icon (and the window's) is the game's memory card icon, Espeon and Umbreon, taken from the
decomp's `main.dol` at link time (`tools/make_icon.py`; nothing of the game is in the repository).
`run.cmd [image]` runs it with run.sh's settings; saves go to `%APPDATA%\colo-port\card-a` and crash
reports to `%LOCALAPPDATA%\colo-port\crashes`.

What differs from the Linux build: the host is Microsoft x64, so `befix.py --win64` gives game code
that convention (`win64cc`) and `tools/coffasm.py` turns its ELF-flavoured x32 assembly into COFF
objects; the image is linked at 0x20000000 without ASLR; MEM1 is a section mapped at its three
addresses; game threads and GS coroutines run on stacks below 4 GiB (`host/win32.c`); a vectored
exception handler writes the crash report. The Microsoft convention numbers registers by position, so a call must pass
integers and floats in the definition's order: `tools/check_calls.py` holds every call to that, on every system.

### macOS

The same `build.sh` and `run.sh`. The executable is **native**: arm64 on Apple silicon and x86_64 on
an Intel Mac (`COLO_ARCH=x86_64 ./build.sh` builds the Intel one on Apple silicon, to run under
Rosetta 2; start from an empty `build/`). One-time setup:

```sh
brew install cmake ninja llvm lld                    # llvm: llvm-objcopy and llvm-nm; lld: ld.lld
```

Xcode's command line tools give the host compiler. `build.sh` downloads zig 0.14.1 (its clang 19
compiles the game, as on Windows), a universal `SDL2.framework` and MoltenVK into `build/deps`
(`tools/macos_deps.sh`), and copies both beside `build/colosseum`. On Apple silicon rendering is
Metal by default (`ext/sms_gx/src/mtl`, the renderer's GL calls on Metal with nothing between; the
GLSL goes through glslang and SPIRV-Cross to Metal's shading language). When Metal cannot start it
falls back to Vulkan through MoltenVK, the default on an Intel Mac, and then OpenGL;
`SMS_GX_BACKEND=metal`, `vulkan` or `opengl` chooses. Metal is built on Apple silicon only.

The decomp needs its REL modules extracted from their FSYS archives as well as the disc:

```sh
cd ../pkmn-colosseum
git checkout $(cat ../pokemon-colosseum/patches/pkmn-colosseum-base.txt)
git apply ../pokemon-colosseum/patches/pkmn-colosseum-config.patch
python3 ../pokemon-colosseum/tools/colo-tools/gcm_extract.py /path/to/GC6E01.iso orig/GC6E01
python3 configure.py
ninja $(grep -oE '^build orig/GC6E01/files/[A-Za-z0-9_]+\.rel' build.ninja | cut -d' ' -f2)
```

What differs from the Linux build (`host/macos.c`, `tools/link_macos.py`), and on Apple silicon
what comes on top of it (see below):

* Mach-O cannot hold the game objects' 32-bit absolute relocations, so ld.lld links the game into an
  ELF image at 0x20000000 (`build/link/game.elf`, map in `game.map`). The executable carries it in
  its `__COLO,__game` section and maps it at startup. The image calls host and C library functions
  through `jmp *slot` stubs the host fills (`imports.s`, `host_imports.s`). The host names the
  game's symbols as absolute symbols (`game_exports.s`). `--wrap` is done on the objects, as GNU ld
  does it.
* The executable is linked at 0x10000000 with a 64 KiB `__PAGEZERO`, so it is below 4 GiB too.
  MEM1 is a shared memory object mapped at its three addresses, never over anything already
  mapped. The physical view starts at 4 MiB: the system needs the first few MiB above
  `__PAGEZERO`.
* The game's boot thread runs on the process's main thread (on a stack below 4 GiB), since AppKit
  wants the window and its events there. Other game threads don't pump events. The GS engine's
  coroutines switch with a small System V context switch instead of the deprecated ucontext.

On **Apple silicon** game code is x32 too at heart: its pointers are 32 bits, but an arm64 process can
map nothing below 4 GiB (the kernel reserves it, and an executable cannot choose its address).
So game address `x` lives at `COLO_BASE + x` (1 TiB, `host/colo.h`), in a 4 GiB window that holds
MEM1, the game image, the stacks and `colo_low_alloc`'s pool; only the executable is outside it, and
`G` and `GA` go between the two. `tools/befix.py --arm64` lowers the same IR for arm64 with Apple's
calling convention (ELF objects: `arm64-apple-macos11.0-elf`):

* a pointer in a register is the host address, so pointers go to the host and the C library as they are.
  An integer that becomes a pointer gets the base (null stays null), one that becomes an integer
  loses it by truncation, and in memory a pointer stays a big-endian word: `ptr` in a type is `i32`;
* host code passes guest addresses in 32-bit arguments and returns them, so `ptr` parameters and call
  results are rebased from their low 32 bits; pointer comparisons are of the low 32 bits;
* on the console a pointer wraps at 4 GiB and here it does not, so MEM1 is mapped again around the
  window, where a file offset plus a base or a physical address plus `0x80000000` can land;
* variadic arguments go on the stack in 8-byte slots, which are the slots of x32's overflow area:
  clang's x32 `va_arg` code stays, with a `va_list` whose register areas are used up. A function
  called with `...` must really be variadic, so calls the decomp's missing prototypes make look
  variadic are given their fixed types, and a call to a real one (`ARM64_VARIADIC`) gets its named
  arguments by register class, as the console passes them;
* float to integer conversions out of range give x86's results, multiply-adds are not fused, and locals
  start as zero (`-ftrivial-auto-var-init=zero`): some of the decomp reads locals it never set, and
  arm64's frames hold other things there than x86's.

Game code leaves the executable through `adrp`/`ldr`/`br` stubs and comes back through absolute jumps
(a call cannot reach the image), and the image's code is mapped read-only and executable.

Saves and crash reports go to the same places as on Linux (`~/.local/share/colo-port/card-a`,
`~/.local/state/colo-port/crashes`), and a save moves between the builds as it is.

`run.sh` uses the HD settings by default: Vulkan, 4x internal resolution, 60 fps, widescreen as wide as the window,
16x anisotropic filtering, texture packs from `mods/textures/` (with 3000 MB of video memory for
them) and HD text (fonts drawn from Inter, see below). Set any variable below before it to change one
(`COLO_WIDESCREEN=4:3 ./run.sh` for the original shape).

Keys: arrows/WASD move, Space/X = A, Shift/C = B, Enter = Start, V/F = X/Y, 1-4 = D-pad
(up/down/left/right), Q/E = L/R, Z = Z, IJKL = C-stick. All of it, and the controllers'
buttons, can be rebound in `bindings.txt` (its comments list the controls and the defaults).

Shortcuts: **A** skips a movie; holding **L + R** fast-forwards (Q + E on the keyboard; the
game runs 4x and skips movies; it presses no buttons for you, and the game sees neither L nor
R). `COLO_FAST_FORWARD=toggle` makes a press turn it on and the next turn it off, and
`COLO_FAST_FORWARD_SPEED=2` (1.5 to 10, default 4) sets how fast it runs. With
`COLO_FAST_FORWARD_SOUND=1` sound effects and cries speed up with it (faster and higher, as a
tape does), so they end with what they go with; music plays as it does.
The window does not take the mouse (the game has no use for it).

### Controllers

- **Any SDL controller**: Xbox, PlayStation 3/4/5, Switch Pro and Joy-Cons, 8BitDo, Stadia,
  Steam and more (XInput, SDL's HIDAPI drivers and its controller database). A
  `gamecontrollerdb.txt` ([SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB))
  next to the game, or at `COLO_CONTROLLER_DB`, adds mappings for anything else.
  Layout: A/B/X/Y in the Xbox positions, RB = Z, the analog triggers = L/R.
- **GameCube controllers on a USB adapter** (Nintendo WUP-028, Mayflash in Wii U mode, other
  copies), read by the port itself: on Windows through WinUSB (as installed by Zadig or
  Dolphin) or the stock HID driver; on Linux through libusb or hidraw. Each adapter port is the
  game's controller of the same number. `COLO_NO_GC_ADAPTER=1` leaves it to SDL. On Windows,
  WinUSB is the way that has been seen to work: when the log says the adapter is plugged in but
  not readable, it also says what Device Manager shows for it, and Zadig's WinUSB for WUP-028
  fixes it.
- **Several players** (Battle Mode): each controller gets the game's next free controller
  (1-4) as it is plugged in, and keeps it; its player light shows which. The keyboard is
  controller 1. `COLO_PADS=single` makes every controller controller 1;
  `COLO_PAD_PORTS="xbox=1,dualsense=2"` pins controllers by (part of) their name.
- **Rumble** on controllers that have it and on the adapter's ports (with its second cable
  plugged in): `COLO_RUMBLE=0` turns it off, `COLO_RUMBLE_STRENGTH=percent` weakens it.
- `COLO_STICK_DEADZONE=percent` (default 10, the game's own) for sticks that drift;
  `COLO_TRIGGER_CLICK=percent` (default 85) how far an analog trigger goes before it counts as
  L/R pressed. Input is ignored while the window is in the background
  (`COLO_BACKGROUND_INPUT=1` keeps it). `COLO_DEBUG_PAD=1` logs what each controller reads.

| Variable | Effect |
| --- | --- |
| `SMS_GX_BACKEND=vulkan` / `opengl` | renderer (run.sh: vulkan) |
| `SMS_GX_SCALE=n` | internal resolution multiple (run.sh: 4) |
| `COLO_FPS=60` / `30` / `120` / `unlimited` | frame rate (run.sh: 60; 30 is the console's; 120 and unlimited are optional, at the game's normal speed) |
| `COLO_BATTLE_SPEED=1.5` / `4` / `skip` | a battle's animations (moves, send-outs, HP and EXP bars) run that many times faster, to a tenth, or play through unseen and silent; menus stay at normal speed and a message stays up at least a second (`host/battlespeed.c`) |
| `COLO_BATTLE_LIGHT=0` | the battle's own lights; unset, in a battle the lights behind the Pokémon come from the front and every light is 15% brighter, so faces and fronts aren't left dark (`host/battlelight.c`) |
| `COLO_MEGA_EFFECT=FILE` | the 3DS games' Mega Evolution effect, which the launcher makes from the player's 3DS ROM with its 3DS models (`scripts/3ds2pkx/megafx.py`): a Pokémon that Mega Evolves is wrapped in its aura, ribbons and ball of light, the shell breaks open on its Mega form and the Mega Evolution mark shows, and Groudon and Kyogre's Primal Reversion shows the Red or Blue Orb's jewel breaking under the Omega or Alpha mark, with the battle's camera on it, in both games (`host/gen6_mega.inc`, `port_src/megafx_core.inc`, `port_src/megafx.c`, `port_src/xd/megafx.c`, `patches/series-xd/550-xd-mega-camera.patch`); unset, the Pokémon changes as Castform does |
| `COLO_POKEMON_SIZES=1` | in both games, every Pokémon is drawn in battle at one of seven sizes, worked out from its personality: Microscopic (0.3x, 1%), Tiny (0.53x, 10%), Small (0.77x, 24%), Normal (30%), Big (1.33x, 24%), Humongous (1.67x, 10%) or Gigantic (2x, 1%), falling off from Normal as a bell curve does, held through every animation, coming out of the ball, fainting and changing form included. Outside battle (the summary screen, evolution, purification) Pokémon keep their species' size. Nothing is rolled or saved: a Pokémon always has the same size, the ones already in a save and traded ones included, and the personality's bits are mixed first so the size says nothing about its nature, gender, ability or shininess. Unset (the launcher's Pokémon sizes switch off), every Pokémon is drawn at its species' size (`host/pokemonsize.c`, `patches/series/701-pokemon-size.patch`, `patches/series-xd/701-xd-pokemon-size.patch`) |
| `COLO_SHADOW_AURA=1` | in both games a Shadow Pokémon's aura stays on it for the whole battle once the player knows it's a Shadow Pokémon, with random numbers of its own so the battle rolls the same (`host/shadowaura.c`, `port_src/shadowaura.c`, `port_src/xd/shadowaura.c`); unset, the aura shows only as the games show it, when the Pokémon is first spotted and in Hyper Mode. `COLO_SHADOW_AURA_LOG=1` logs it |
| `COLO_QUICK_MOVES=1` | in a battle's command menu Z (the right bumper, R1/RB, on other controllers) opens the moves, and A, B, X or Y uses the first to fourth at once; Z again goes back. FIGHT works as before. The command menu shows Z's button beside FIGHT, and each move shows its button: `SMS_BUTTON_PROMPTS` (`auto`, the default the launcher sets, follows the last device used; or `gamecube`, `xbox`, `playstation`, `steamdeck`, `nintendo`, `keyboard`), `SMS_BUTTON_PROMPT_PAD` (with `auto`: `match` or one controller style) and the launcher's pictures in `SMS_BUTTON_PROMPT_DIR` (`<style>.png`, eight 64x64 cells, A B X Y Z L R C), as the Super Mario Sunshine port has them; with no pictures the moves show no buttons. `COLO_QUICK_MOVES_LOG=1` logs each pick (`host/quickmoves.c`) |
| `COLO_FAST_STATUS=1` | a status condition or stat change shows over the move that caused it, with no camera of its own, and the battle goes on once its message closes; a status move's hit doesn't hold on its target after its effect has played (`host/battlespeed.c`) |
| `COLO_WIDESCREEN=auto` | a wider picture, as wide as the window (or a fixed `W:H`, such as `16:9`): the 3D view widens, menu backgrounds reach the sides, menus and movies keep their shape (the field menu at the right edge), and the two logo movies fill the sides with their background colour (the game itself has no widescreen option) |
| `COLO_HD_MODELS=0` | people keep the disc's field models, not the detailed ones made from their battle models |
| `COLO_TM_NAMES=0` | the bag's and shops' lists name TMs as the disc does (TM24, No24 THUNDERBOLT). By default a TM is listed by its move alone, THUNDERBOLT, and its number is in a tab on top of the description box (`host/tmnames.c`) |
| `COLO_ITEM_SPRITES=DIR` | the folder of item pictures (unset or `0`: none). The bag's and shops' description boxes show the item under the cursor in a box on top, from `DIR/<name>.png`, the item's name in lower case with hyphens (`hyper-potion.png`, `exp-share.png`, `poke-ball.png`; a TM or HM first by its move's type, `tm-electric.png`), or else `DIR/<number>.png`, the game's own item number. Any size is fitted; an item with no picture has no box. The discs have none: the launcher makes them from the player's own 3DS Pokémon ROM, or they are the player's own PNGs (`host/itemsprites.c`). `COLO_ITEM_SPRITES_LOG=1` logs each item's file name |
| `COLO_INFINITE_TMS=1` | Infinite TMs, both games: teaching a TM leaves it in the bag, as an HM is. In XD, Agate Village's Move Tutor also teaches each move any number of times, without saying a move is taught only once; which moves she offers still follows the story (`host/gameplay.c`, `patches/series-xd/403-xd-tutor-repeat.patch`) |
| `COLO_SKIP_MT_BATTLE_QUESTION=1` | Colosseum: Mt. Battle's "Advance to the next ZONE?" is answered Yes without being shown, so the player walks on to the next trainer. Yes only lets the player on (No is a way to quit the challenge there, by ABRA's TELEPORT to the registration counter); walking back across a bridge still asks about the TELEPORT, and each BREAK ROOM's attendant still asks whether to go on, suspend or stop. XD has no such question (`host/mtbattle.c`) |
| `COLO_EXP_ALL=1` | Exp All, both games: the Pokémon that battled get their EXP just as in the original game, and the rest of the party a share of what one of them gets, as a fraction: `0.50` is half and `1.00` all of it, from the launcher's slider (`1` is half). A held EXP. SHARE still gives its holder its share from the original game, on top. The EXP shows in one panel for the party, as in Pokémon Scarlet and Violet (`host/exppanel.c`): each row's bar fills and its level goes up, and whenever a Pokémon levels up a modern stat-increase card opens beside its highlighted row showing the level jump and all six stats (old → new and `+gain`), advancing on A or B; any move to learn is still offered after it. The game's multipliers, effort values and Shadow Pokémon's stored EXP stay its own (`host/gameplay.c`); `COLO_EXP_LOG=1` logs each award and stat difference |
| `COLO_HIDDEN_POWER_TYPE=0` | Hidden Power shows as Normal on the menus, as on the disc. Unset, both games show Hidden Power's own type, the one the Pokémon's IVs give it and the battle uses (the game's `pokemonGetMezamerupower`), wherever a Pokémon's moves show their types: the battle's move window (and its category tag), the summary, the versus battles' and Battle Mode's Pokémon screens. Only what's drawn changes (`host/hiddenpower.c`, `patches/series/665-hidden-power-type.patch`, `patches/series-xd/665-xd-hidden-power-type.patch`); `COLO_HIDDEN_POWER_LOG=1` logs the type shown and the IVs |
| `COLO_SKIP_MOVE_PROMPT=1` | Skip the level-up move prompt, both games: a Pokémon that knows four moves isn't asked to forget one for a move it would learn at its new level (in battle, after a Rare Candy, purification's stored EXP or an evolution), and doesn't learn it; one with a free slot learns its moves as before, and TMs, tutors and the relearner still ask (`host/levelmoves.c`, `patches/series/666-skip-move-prompt.patch`, `patches/series-xd/666-xd-skip-move-prompt.patch`); `COLO_SKIP_MOVE_PROMPT_LOG=1` logs each move passed over |
| `COLO_HEAL_AFTER_BATTLE=1` | Heal after each battle, both games: after a battle the player wins, of the ones a loss of sends the player to a Pokémon Center (the story's trainers; XD's wild and Poké Spot Pokémon), the party is healed with the game's own Pokémon Center healing. Not after Mt. Battle's, the Colosseums', Battle Mode's, XD's Orre Colosseum, Battle CD and Bingo battles, nor online ones (`host/healafter.c`, from `host/coop.c`'s and `host/xd/coop.c`'s battle wraps); `COLO_HEAL_AFTER_BATTLE_LOG=1` logs each battle and the party's HP and PP before and after |
| `COLO_ECARD=<file or folder>` | Colosseum: Pokémon Colosseum-e cards without an e-Reader. Phenac Stadium's left door (A at the door) opens to the e-Reader reception, and each card scan there takes a card dump (`.raw`, a long strip) from this file or, for a folder, the card with the easiest level still to win (a lost or skipped fight comes back after the others), or the card named in the file `COLO_ECARD_NEXT` (the launcher's pick). Battles, Poké Coupons, items and the VR TRAINERS with their Shadow Pokémon are the game's own. `COLO_ECARD_LOG=1` logs each card given (`host/ecard.c`) |
| `COLO_CSTICK_MOVE=1` | Colosseum: the C-Stick walks and moves menu cursors as the Control Stick does while that is still, as in XD, except where the game uses the C-Stick itself (`host/gameplay.c`) |
| `COLO_LANGUAGE=fr` | the game in another language from a language pack: a code read from `mods/languages/<code>`, or a pack's folder (see Language packs below) |
| `COLO_RANDOMIZER=SEED:OPTIONS:GENERATIONS` | a new save is a randomized run (`host/randomizer.c`): the seed in hex, then the sum of 1 starters, 2 Shadow Pokémon, 4 trainers, 8 gifts, 16 similar strength, 32 no legendaries, 64 Pokémon packs' own Pokémon too, 128 no evolution family twice among the starters and Shadow Pokémon or in a trainer's team, 256 starters and Shadow Pokémon only of first forms, then of 1 Gen 1, 2 Gen 2, 4 Gen 3, 8 Gen 4 (when its Pokémon are loaded). The seed is kept in the save, so a save keeps its run whatever this is set to, and a save made without it is the normal game |
| `COLO_RANDOMIZER_LOG=file` | writes what a run's seed chose there |
| `COLO_SOUNDTRACK=folder` | the player's own music in place of the game's songs, both games (see Custom soundtrack below). Unset, the folder is `colo-port/music` (XD: `colo-port/xd/music`) beside the memory card. `COLO_SOUNDTRACK_GAIN=dB` turns every file up or down (`-6` halves it), on top of a file's own ReplayGain; `COLO_SOUNDTRACK_LOG=1` logs each replaced song as it starts and stops (`host/music.c`) |
| `COLO_STORY_EDITS=file` | the launcher's Story editor (`host/storyedits.c`): trainers' Pokémon rows, XD team slots and Shadow Pokémon, and shops' lists, as the launcher works them out from the disc; a row may have a later generation's or a pack's Pokémon (left as it was when that isn't loaded), and `addshadow` lines make a trainer's Pokémon a Shadow Pokémon with an extra Shadow id (as More Shadow Pokémon's: saved, snagged, counted, on the Snag List / Shadow Monitor). They take the place of a randomized run's choices. Without it the story is the disc's |
| `COLO_STORY_TEAMS=file`, `COLO_STORY_TEAMS_KEY=text` | the launcher's Story editor's Your run (`host/randomizer.c` `write_story_teams`): each time the game applies a randomized run or Difficulty to the save in use it writes the trainers' Pokémon as it battles them, the rows that differ from the disc's (Colosseum's table to `file`; XD's story, Mt. Battle and Orre Colosseum decks to `file-deck1`, `-deck2`, `-deck6`, each read in the field once if the game hasn't it), headed by the save's run and the key, which the launcher uses to tell an old file. Nothing is written for a save that isn't a run with Difficulty off |
| `COLO_POKEMON_PACKS=file` | adds the Pokémon of Pokémon packs, as the launcher writes them to that file (see Pokémon packs below). `COLO_POKEMON_PACKS_SHINY=1` shows their models as shiny ones' (testing) |
| `COLO_SAVE_ANYWHERE=0` | leaves the field menu as it was. Otherwise it has SAVE above EXIT, which saves where Wes stands, and Continue puts him back there. The save's own floor stays the last PC's, so a lost battle goes back there and Dolphin loads it there. SAVE says no while a story scene is between two of its parts (the story's flags have changed since the floor loaded), as Continue couldn't come back to it; a save made at such a moment by an earlier build is mended on Continue where the moment is known (Phenac City after Folly and Trudly's battle). XD's SAVE is the game's own, which keeps the floor's state and has the story's own switch (flag 0x3DE) for when saving is allowed (`host/saveanywhere.c`) |
| `COLO_SETTINGS_MENU=0` | leaves SETTINGS out of the field menu (both games). Otherwise it sits above EXIT and opens the Settings screen (below) |
| `COLO_VOLUME=80` | the volume in percent, 100 as the game plays; `COLO_MUSIC_VOLUME` and `COLO_SFX_VOLUME` the music's and the sound effects' alone (both games; `host/settings.c`) |
| `COLO_CRY_VOLUME=100` | Pokémon cries at a volume of their own, in percent, whatever the music and sound effects are at; unset, a cry keeps its group's volume as before: the sound effects' in Colosseum, the music's in XD, which streams its cries as it streams its songs (both games, disc and pack cries; `port_src/musyx_dsp.c`, `port_src/xd/musyx_dsp.c`, `patches/series/671-cry-volume.patch`, `patches/series-xd/671-xd-cry-volume.patch`) |
| `COLO_SETTINGS_SAVE=file` | where the Settings screen writes each change, as JSON of the launcher's setting names and the values' names, for the launcher to keep |
| `COLO_SHINY_SHADOW=0` | leaves a Shadow Pokémon's shininess in battle as retail has it. Otherwise one that isn't yet the player's looks in battle as it will once snagged: shininess is against the original trainer's id, which snagging makes the player's, and retail tests it against the enemy's random one (`host/shiny.c`). In XD, which locks a Shadow Pokémon against the player's own id so none can be shiny once snagged, it also rolls one met for the first time with no lock (1 in 8192) |
| `COLO_CHOOSE_STARTERS=0` | a New Game asks nothing after the name, as retail. Otherwise it asks whether to begin with Espeon and Umbreon, and NO opens a picker of every Pokémon (later generations' and Pokémon packs' too when they are loaded) for the two starters, at Umbreon's and Espeon's levels with their own moves. A randomizer run that chooses the starters asks nothing. In XD it asks whether to begin with Eevee, and NO picks one Pokémon, at Eevee's level 10 with its own moves. `COLO_STARTERS_LOG=1` logs the picker (`host/starters.c`) |
| `COLO_PURIFY_ALL=0` | Both games purify one Shadow Pokémon at a time, as retail. Otherwise, in XD, when its hologram opens with two or more ready (their bars fully white) and the PC has room for them all, it asks whether to purify them all at once, saying their nicknames can be given later at the Day-Care in Agate Village; YES darkens the screen, plays the purification jingle once and purifies them all (without the ceremony's scene or messages; a new move goes in a free place unsaid, and with four moves the chamber shows while the game asks which to forget; an evolution is still shown), sends them to the PC, then names them ("A, B, and C have been purified! They were sent to BOX 2."): the box by name if all went to one, otherwise the PC's boxes; the message stays up until a button is pressed. The text is in the language pack's language (English for Japanese). XD-001 keeps its own ceremony (`host/xd/purifyall.c`, `patches/series-xd/672-xd-purify-all.patch`). In Colosseum, when two or more Pokémon of the party have opened the door to their hearts, the Relic Stone asks the same question first; YES purifies them all in the ceremony's room in the dark, with the jingle once (a new move goes in a free place unsaid; with four moves the Pokémon's scene shows while the game asks which to forget; an evolution is still shown), then, back at the stone, names them ("URSARING, PIKACHU, and BAYLEEF have been purified!"); NO goes straight to the party, to purify one as retail does (`host/purifyall.c`, `patches/series/860-purify-all.patch`; test aid `COLO_TEST_RELIVE=read:slot=id[/exp],...`: those party Pokémon Shadow Pokémon with their hearts open, then the Relic Stone) |
| `COLO_EAGUN_CELEBI=0` | Colosseum: EAGUN keeps his own lines. Otherwise, once every Shadow Pokémon of the story is purified, talking to him in his house in Agate Village gives CELEBI (level 10, OT AGATE), as the Japanese extra disc did: its event and text are on the US disc, unused. With a full party he asks for room and gives it next time; once given, never again. `COLO_EAGUN_CELEBI_LOG=1` logs why each of his lines was kept (`host/celebigift.c`) |
| `COLO_CHOOSE_HERO=0` | a New Game asks nothing before the name, as retail, and the save is Wes's. Otherwise it asks who to play as: Wes, or Brendan, May, Red or Leaf (the Game Boy Advance heroes Mt. Battle shows), as their models turning on a picker; the save keeps the choice (a stamp at save body 0x1DFC0, which the original game ignores) and the hero stands in Wes's place in the field, in battle and on the name, Continue and PC save screens. `COLO_PLAYER=brendan`, `may`, `red`, `leaf` or `wes` plays as that hero whatever the save says, a test aid; `COLO_PLAYER_LOG=1` logs the choice (`host/player.c`). Colosseum only |
| `COLO_COOP=1` | split-screen co-op: in the field, START on the second controller brings in player 2, a person of their own with their own camera, drawn into their half of the frame; held START leaves, Z brings them back behind the hero, X changes their hero. Player 2 plays the story too: A talks to people, opens treasures and checks things, and the doors and story triggers they walk into go off as the hero's do; while a talk or a scene they began runs, their controller moves the text on and picks the answers. In a double battle, on the one screen, player 1 chooses for the first Pokémon and player 2 for the second, on their own controller (`host/coopbattle.c`). They come along through doors and back from battles; scenes, battles and the 2D fill the frame. `COLO_COOP_HERO=wes`, `brendan`, `may`, `red` or `leaf` is player 2's hero (unset: Red, or Wes when the save's hero is someone else), `COLO_COOP_SPLIT=stacked` puts the views one above the other, `COLO_COOP_PADS=keyboard` keeps the keyboard player 1 and numbers the controllers from player 2; `COLO_COOP_DEBUG=1` logs (`host/coop.c`; XD's `host/xd/coop.c`, where player 2 can also be Michael, `COLO_COOP_HERO=michael`, and the heroes come from the launcher's field models). In XD each layer's recorded drawing runs again for player 2's half, the renderer moving it to their camera (`GXPC_SetViewFix`) |
| `COLO_MULTIPLAYER=host` or `join` | online co-op (`host/netcoop.c`, both games): two players play one story over the network, each on their own screen. The host plays their own save and hosts on UDP `COLO_MULTIPLAYER_PORT` (24300); a joining game (`COLO_MULTIPLAYER_ADDRESS=host[:port]`) shows no title, takes the host's save in use and starts beside the host. The other player is drawn where their game has them; a floor either goes to, the other follows; what either game changes in the save (the story's flags, the bag, the party) goes to the other; a battle either starts, both play, the host choosing for the first Pokémon and the other player for the second, with the battle's random numbers from one seed. The joining game saves to a card of its own (`card-a-multiplayer-guest`). Through the launcher the games talk via the room server's co-op room: the host listens on this computer only (`COLO_MULTIPLAYER_LOCAL=1`) and shows `COLO_MULTIPLAYER_CODE`. `COLO_MULTIPLAYER_NAME`, `COLO_MULTIPLAYER_TIMEOUT` (seconds), `COLO_GAME_VERSION` (both games must have the same, as the launcher sets it); `COLO_MULTIPLAYER_TEST_DIFFS=1` logs the save's changes. The network is the SMS port's (`host/mp_net.cpp`, `host/mp_socket.cpp`) |
| `COLO_SHINY_STARTERS=0` | keeps Espeon and Umbreon from being shiny, as retail does. Otherwise they are shiny at the shiny odds, as other Pokémon are. XD's Eevee is already rolled with no lock in retail, so this changes nothing there. `COLO_SHINY_LOG=1` logs both (`host/shiny.c`) |
| `COLO_SHINY_ODDS=N` | 1 in N (1 to 8192) of the Pokémon that can be shiny for the player are: the starters, Shadow Pokémon (decided when first met; in XD with `COLO_SHINY_SHADOW` on) and XD's Poké Spot visitors (Munchlax and Bonsly stay locked). Unset is the games' 1 in 8192, with no extra random numbers drawn. A changed personality keeps its nature, gender and ability (`host/shiny.c`) |
| `COLO_POKESPOT_POOL=0` | XD: turns off the larger Poké Spot pool, which is on by default: normally each Poké Spot draws from every first-form or non-evolving Pokémon the game has (later generations' and Pokémon packs' too when they are loaded; no legendaries), sorted between the three spots by type, instead of its own three. Easy-to-catch Pokémon come more often and the spot's own three most of all; Munchlax and Bonsly keep their chances. A visitor the disc has no field model of is shown at the snack with one made from its battle model. `=0` keeps the disc's three per spot, as retail. `COLO_POKESPOT_LOG=1` logs each draw and field model (`host/xd/pokespot.c`) |
| `COLO_PC_BOXES=3` | the original game's 3 PC boxes. Otherwise the PC has 32, room for one of every Pokémon: boxes 4 to 10 are kept in `pokemon_colosseum.boxes` beside the save as builds with 10 boxes keep them, and boxes 11 to 32 in `pokemon_colosseum.boxes2`, each named from the save by a stamp in it, so a save stays one the original game and Dolphin read, with boxes 1 to 3, and builds with 10 boxes keep boxes 4 to 10 (`host/pcboxes.c`). With 3, boxes 4 to 32 are neither shown nor changed. XD's PC has 32 too (`COLO_PC_BOXES=8` is its original 8): boxes 9 to 32 are kept in `PokemonXD.boxes` beside the save, named by a stamp in the save body's reserve (`host/xd/pcboxes.c`) |
| `COLO_PRESENCE=1` | prints a `[presence] {...}` line to stdout whenever what the player is doing changes (the place, a battle and who it's against, the lead Pokémon), for the launcher's Discord activity. `COLO_PRESENCE_FLOORS=1` also prints the floor table (`host/presence.c`) |
| `SMS_HEADLESS=1` | no window (testing) |

Saves go to a memory card in slot A kept as files in
`$XDG_DATA_HOME/colo-port/card-a` (default `~/.local/share/colo-port/card-a`):
`pokemon_colosseum.dat` holds the game's save file and `.stat` its directory entry. XD has a card of its own,
`colo-port/xd/card-a` (`PokemonXD.dat`), as the two saves don't fit on one 59-block card; an XD save on the shared card
from an earlier build moves there the first time XD opens its card.

Each game can keep more than one save, each on a card of its own (save slots, `host/card.c` and `host/saveslots.c`): slot 1
is `card-a`, slot N `card-a-N` beside it, and `card-slot` beside them names the one in use (a number; without it, slot 1),
which the launcher's Saves tab reads and writes too. The title's **New Game** first asks where the new game goes: a new save
of its own (a slot no folder has yet, or the one in use while it has no save) or over one of the saves there are, and the
game then asks as always. **Continue** lists the saves when there is more than one, newest first with the one in use
chosen. A save picked that isn't the one loaded is read as pressing START at the title reads one (memory card task 1); a
new save's card isn't read, and gets its file at the game's first save. The list shows `save-info.txt` (`trainer=` and
`detail=` lines the launcher writes) and when each was saved. It is the port's own screen, worked with controller 1: up
and down, A, B to go back. `COLO_SAVE_SLOTS=0` leaves the title as the game's own (one save); online co-op's joining game
and `COLO_NOCARD` never ask. Test aid: `COLO_SAVES_PICK=ROW,ROW,...` takes that row of each list in turn by itself (`b`
goes back).

Test aids: `COLO_INPUT` scripted pad input, a comma list of `READ:BUTTONS[:X:Y]` (press at
pad read READ), `FROM-TO:BUTTONS` (hold; `FROM-TO:BUTTONS:X:Y` with the main stick) and `wID:DELAY:BUTTONS` (press DELAY reads after
menu window ID opens), buttons as GC pad bits in hex (`COLO_INPUT_HOLD` reads per press), `COLO_INPUT2` the same for the second controller (no window entries), `COLO_SPEED=n` faster clock, `COLO_GSLOG=1` the game's debug log,
`COLO_TRACE_NATIVES=1` script VM natives, `COLO_DEBUG_MENU=1`, `COLO_SKIP_MEMCARD=1`,
`COLO_NOCARD=1` (no memory card), `COLO_SKIP_MOVIES=1`, `COLO_BATTLE_SPEED_LOG=1`, `COLO_AUDIO=0` (no sound device),
`COLO_AUDIO_WAV=file.wav` (record the output, at the game's 32 kHz), `COLO_AUDIO_RATE=hz` (ask the sound device for that rate; with
`SDL_AUDIODRIVER=disk` it writes what the port's rate converter sends it),
`COLO_BOOT_FLOOR=id@retrace[,id@retrace...]`, `COLO_TEST_BATTLE=read:encounter[:script]` (start that battle; `:script` through the std call a floor's script uses; `COLO_LIST_ENCOUNTERS=1` lists them, with the music each plays),
`COLO_STOP_AFTER=s` (SIGTRAP for gdb), `COLO_FPS_LOG=1`,
`COLO_DETERMINISTIC=1` (no wall clock: a run with the same input does the same thing every time, so two builds can be compared
frame by frame, as `tools/compare_builds.py` does; `COLO_DETERMINISTIC_PACE=1` holds it to the console's 60 retraces a second, for
recordings at real speed),
`COLO_DUMP_MEM=dir` with `COLO_DUMP_MEM_AT=retrace,...` (MEM1 to files, to compare game state), `COLO_STATE_HASH=n,n,...` (log
retraces), `COLO_STATE_DUMP=dir` (and write it there), `COLO_EXIT_AT=n` (end the run at that retrace),
`COLO_TEST_CRASH=retrace` (fault there), `COLO_HALF_WRITES=file` (120 fps: the words of game memory the frames between retraces
change, against the frames on them, to find per-frame logic that runs twice as fast; host/vi.c, read by tools/half_writes.py), `COLO_STEP_LOG=1` (each frame's
step and whether it began between retraces, numbered as frame dumps are),
`COLO_XD_POS_LOG=1` (XD: the player's place once a retrace, for walking speed at any frame rate; XD's `COLO_BATTLE_LOG`
lines end with the retrace),
`SMS_GX_DUMP_EVERY=n SMS_GX_DUMP_DIR=dir` frame dumps (`SMS_GX_DUMP_FROM/TO` limit them to
a frame range), `COLO_PTRACE=1` (let gdb attach). A crash (or a game panic, OSPanic or fatal
error) prints a report and saves it to `~/.local/state/colo-port/crashes/crash-<time>.log`: the fault
explained, the registers, the stack with each game function's retail address, the floor and frame, and
the last 200 log lines (the game's GSlog and OSReport included, even when not printed).

## Game Boy Advance

The game links with a Game Boy Advance on controller socket 2 (or 3 and 4) as it did through the GCN-GBA
cable: registering a team from Ruby, Sapphire, Emerald, FireRed or LeafGreen for Colosseum Battle, trading
in the Pokémon Center's basement, and the Poké Coupon exchange. The game's own GBA library does all of it
(`host/gba.c` answers SITransfer's JOY Bus commands, timed as on the cable). There are two kinds of GBA:

- **A save alone** (`COLO_GBA2_SAVE=path` with no `COLO_GBA2`): `host/gba_virtual.c` answers from the Gen 3
  `.sav`, with no BIOS or Game Pak. It takes the program the game sends as the Game Pak would, then serves
  it the way that program does: the trainer and party, the coupons and the PC's items, and it writes back
  coupons, prizes and trades as the game would save them (registration, a coupon prize and a trade were
  each checked byte for byte against a real Emerald). In a trade the GBA's player is the one at the
  GameCube: controller 1 also works the GBA's side.
- **The GBA itself**, the way Dolphin's Integrated GBA does it: [mGBA](https://mgba.io) (`ext/mgba`,
  MPL-2.0) runs a dump of your Game Pak (`COLO_GBA2=path`; its save beside it with `.sav`, or at
  `COLO_GBA2_SAVE`) on a thread of its own, in step with the game's clock, with mGBA's own BIOS or a dump
  of yours (`COLO_GBA_BIOS=path`). Its screen is at the bottom right of the picture. **G** (a controller's
  **Back**) switches controller 1 and the keyboard to the GBA, big in the middle, and back; held for a
  second it turns the GBA on or off (`GBA` and `GBA_POWER` in `bindings.txt`). A, B, Start, L, R and the
  D-pad or stick are the GBA's own, Z (or X or Y) its Select. Its sound is mixed in
  (`COLO_GBA_VOLUME=percent`). An e-Reader card's `.raw` file dropped on the window goes to a GBA with an
  e-Reader in it.

Either way, before a GBA first starts in a session its save is copied to `gba-backups` in the data folder
(or `COLO_GBA_BACKUPS`). The GBA is off until the game looks for one ("turn on the power"), and switches
off and on again when the game waits for it to be switched (`COLO_GBA_POWER=manual`: only when the player
does it; `on`: on from the start). `COLO_DEBUG_GBA=1` logs every command and reply.

## Online battles

Two players battle each other from the [launcher](https://github.com/chasem-dev/colosseum-launcher)'s Online page. It starts the game with `COLO_ONLINE=port`, and from then on this is the game's versus battle with none of Battle Mode's menus before it: the two trainers, their parties, the level and how many Pokémon each come from the launcher, and each turn the two games swap what the players chose. Battle Mode's own screens are around the battle: both trainers and their Pokémon before it, the screen where each player picks which Pokémon to bring when the room has team preview, and the results after it. A host waits in the stadium until someone joins. `host/online.c` says how it works, and `docs/DEVELOPMENT.md` how to try it.

## Standalone executable (personal use only)

`tools/bundle.py` writes `build/colosseum-standalone.exe`: the port with your disc image (trimmed
to the files its file system uses, about 630 MiB), `mods/hdtext.bin` and everything under
`mods/textures/` appended to it, then an index (`host/bundle.c` reads them in place; nothing is
extracted). It needs nothing beside it, as the Windows build links SDL2 and the C/C++ runtimes
in, and it starts with run.sh's HD settings. About 2.6 GiB with the 4x pack.

```sh
python3 tools/bundle.py [--disc GAME.iso] [--mods mods] [--out build/colosseum-standalone.exe]
```

It contains your own game data and packs made from it: keep it to yourself, never upload or
share it (it is written under `build/`, which git ignores).

## HD text and texture packs

Text: the game draws every glyph from its fonts into a 512x512 cache; the port keeps a 4x copy of
that cache (`host/hdtext.c`). Its five main fonts (dialogue, menus, PC box names, battle numbers and
names) are drawn at 4x from the Inter typeface, built into the executable (`host/hdfont.c`,
`ext/inter`), sized and placed as the Colosseum HD Font Patcher does it, with the original glyph
spacing; nothing to make or download. The other glyphs (other fonts, and symbols such as the
Pokédollar sign) come from `mods/hdtext.bin` when it exists, made from your own disc (it is not
distributed): `python3 ../colo-texall/scripts/hdfont.py rom/GC6E01.iso mods/hdtext.bin` (Real-ESRGAN
from the Sunshine HD texture extras; about a minute); without it they are enlarged smoothly.
`COLO_HD_TEXT=upscaled` upscales the main fonts too instead of drawing them, `COLO_HD_TEXT=0` turns
HD text off, `COLO_HD_TEXT_LOG=1` logs where glyphs come from.

Texture packs in Dolphin's format work unchanged in `mods/textures/` (or `SMS_TEXTURE_PACKS=dir`).
`../colo-texall/scripts/texall.py` makes a 4x pack of every texture on the disc.

F12 writes a trace of the next frame (every draw with its state) to `~/.local/state/sms_gx/traces/`.

F9 opens the cheat menu, in Colosseum and XD alike (`host/cheats.c`; each game's hooks in `host/cheathooks.c` and
`host/xd/cheathooks.c`, `patches/series/180-cheats.patch` and `patches/series-xd/270-xd-cheats.patch`): Infinite HP,
One-Hit KO, Infinite PP, an EXP multiplier, Always Snag, Snag Any Pokémon, Shiny Shadow Pokémon, Fast Purification, a
money multiplier, Heal Party and Walk Speed. Each starts off in every session, none is saved, and all of them are off
in online battles. F8 opens the warp menu: every field place, grouped by area, and a warp to one (`floorLink` to its
first position) once the player can walk. Warping past the story can leave it stuck, so save first.
Test aids: `COLO_CHEATS=hp=1,exp=3,...` sets cheats at start (a row's name and its value's index; `heal` presses Heal
Party), `COLO_CHEATS_HEAL_AT=retrace`, `COLO_CHEATS_LOG=1` (what each cheat changes), `COLO_WARP_LOG=1` (the warp list),
and `SMS_TEST_KEYS=frame:key,...` (key presses, such as `2900:F9,2920:Down`, for checking the menus with
`SMS_WINDOW_SHOTS`; `SDL_VIDEODRIVER=offscreen` shows the window nowhere).

The field menu's SETTINGS (Colosseum: START, X or Y in the field; XD: START or X) opens the port's Settings screen
(`host/settingsmenu.c`, `host/settings.c`; added to the menus by `host/saveanywhere.c` and `host/xd/settingsitem.c`):
the launcher's Display and Graphics options that can change while the game runs (`ext/sms_gx`'s `port_settings.h`
tables, each applied at once or from the next area, plus Frame rate for 30, 60 and 120 fps or Unlimited), and Sound: Master volume, Music and Sound effects. MusyX keeps a
song's voices apart from a sound effect's, so `port_src/musyx_dsp.c` scales each voice by its own volume as it mixes
it, and `host/audio.c` scales the whole. It is drawn in Inter at the window's resolution and shown over the dimmed game
by the renderer (`GXPC_GamePanel`), and worked with controller 1 as the game sees it: up and down, left and right, A, L
and R for the pages, B or START to close. The game waits in the field menu meanwhile. Test aid: `COLO_SETTINGS_OPEN_AT=retrace`
opens it anywhere (a window is needed to see it: `SDL_VIDEODRIVER=offscreen`, `SMS_HEADLESS=0` and `SMS_WINDOW_SHOTS`).

## HD models

Retail has two models of most people: a low one for the field and a detailed one for battles, with about twice the triangles and four
times the texture area. The port draws the detailed one in the field too, for Wes, Rui and 70 others (`host/hdmodels.c`). A battle
model can't just take a field model's place: it has no walking clips, and its joints are arranged differently, so the field animations
wouldn't reach its body. So its mesh moves to the field skeleton instead, and the joints, clips and everything the game knows about
them stay as they are.

Each detailed joint goes to the field joint that moves the same part of the body, by a vote of the vertices it drives, so no model
needs a hand-made map. The list in `HD_MODELS` leaves out what would change who someone is: people whose detailed model has other
clothes or hair, and any whose look depends on the story, such as the mayor. A hidden mesh, or one a clip switches, stays as retail has
it, so the game can still show and hide it.

The models are made from your disc, the first time the game opens an archive that holds one, and `colo_disc_overlay()` serves the
archive with those entries replaced, so the game loads them as it would the originals. If a model isn't as expected it stays as it is.
`COLO_HD_MODELS=0` turns this off.

## Pokémon packs

Pokémon of the player's own making (`host/pokemonpacks.c`). The launcher reads each pack's folder (`mods/pokemon/<pack>/<pokemon>/`:
a `pokemon.json`, and a model, sprites and a cry if it has its own; its `docs/pokemon-packs.md` is the guide), checks it against the
disc, and writes them all to the one file `COLO_POKEMON_PACKS` names: each Pokémon's whole species row, made from the one it's based
on, its name, its models (the game's own `.pkx`), its sprites (the game's own texture files, made from PNGs) and its cry (16-bit
samples, from a WAV).

Each is a species of its own, in one of the 25 rows of common_rel's species table that retail leaves empty (252-276, the gap the GBA
games have between Celebi and Treecko), so nothing about the table's size changes. The launcher keeps which row each has, beside the
saves. The port fills in the rest:

- its name: a message group of its own, added to the game's list of groups;
- its model: an archive of its own (`pkx_pack_N.fsys`), added to the disc's file table and to gsfsys.toc, and the species' row of
  main.dol's model table pointing at it. A shiny model of its own goes through `fn_801DE190`, as retail's list of shiny models is a
  fixed array; without one the game tints the model, as it does most of its own. A Pokémon with no model has its base's model id;
- its sprites: entries added to `poke_body.fsys` and `poke_face.fsys` (a face texture holds the normal and shiny faces, 42x42 each,
  one above the other, as retail's do), and rows for its faces in a bigger copy of the face table;
- its cry (`host/packcries.c`, the `CRYS` chunk): a sound of its own, a row after retail's in a bigger copy of the sound table that
  copies its base's, which its species row's voice names. The row's FX id is one of the port's, which `synthFXStart` turns into
  the base's FX, noting the voice it started; when that voice's macro starts its sample, the cry's PCM16 plays instead
  (`patches/series/71-pack-cries.patch`), from one of 8 places in ARAM past the game's 16 MiB. The rest is the base's sound:
  volume, panning, reverb, how it stops, and its key, so it plays at its own rate. Without a cry it has its base's.

The tables are put right each frame when common_rel has been linked again. The starter picker offers pack Pokémon, and a randomizer run chooses them when its options have 64; nothing else hands them out. A save holding one
hides it wherever the pack isn't loaded: the original game sees an empty species row and treats the Pokémon as missing.

## Later generations

A later generation's battle rules and Pokémon, which the player opts into in the launcher, come in the same file as Pokémon
packs (`COLO_POKEMON_PACKS`), in chunks: `SPEC` Pokémon, `MOVE` new moves, `MECH` rules, `ROWS` the game's own Pokémon as
the generation has them and `CRYS` Pokémon's own cries. A chunk the port doesn't know is passed over, so a later generation can add kinds.

- **Rules** (`host/mechanics.c`): the generation, a bit for each of its rules, every move's category and the moves it
  renumbered. Generation 4's are the physical/special split, which the battle code asks `colo_move_category` for wherever
  it asked a move's type (`patches/series/60-generation-mechanics.patch`: damage, the type-boosting items, Hustle, Counter
  and Mirror Coat, the trainers' AI), and Rock types' Special Defense in a sandstorm. `COLO_MECHANICS_LOG=1` logs each
  category asked for. With the split, a battle's move window shows the cursor move's category, PHYSICAL, SPECIAL or
  STATUS, in a tag above its MOVE TYPE, and in XD the summary's moves page shows the same tag, with a symbol for the
  category, left of the move's description (`host/movecategory.c`, `patches/series-xd/631-xd-summary-move-category.patch`;
  `COLO_MOVE_CATEGORY=0` hides both).
- **New moves** go after the game's 358 in a bigger copy of the move table (common_rel publishes it through a pointer and a
  count), each a row the launcher makes from a move the game has (its effect, animation and messages) with the new
  move's numbers. Their names join the packs' message group, in the font of the group Bulbasaur's name is in, and their
  descriptions a group of their own (`0x7CF`), in the font of the group Pound's description is in, so they match the
  game's own descriptions and fit their box (`colo_msg_group_join`, `host/movedocs.c`).
- **New Pokémon** past the 25 empty rows go in a bigger copy of the species table; the model loader asks `colo_pack_model`
  first (`patches/series/61-pack-models.patch`), so a species past the model table's 417 rows has a model.
- **The game's own Pokémon** (`host/evolutions.c`), with the generation's Pokémon: their level-up moves and evolutions as
  Pokémon Platinum has them, written into their rows (Yanma into Yanmega by knowing Ancient Power). The evolutions the game
  has no way for are the port's kinds 16 to 19, which a wrapped `pokemonEvolutionCheck` looks for on a level-up: knowing a
  move, a species in the party, and a level for a male or a female. The Move Deleter in Mt. Battle's Pokémon Center also
  makes a Pokémon remember a move (`patches/series/65-move-relearner.patch`). Test aids: `COLO_TEST_PARTY`,
  `COLO_TEST_DELETER`, `COLO_TEST_EVOLVE`, and `COLO_EVOLUTIONS_LOG=1`.

## Language packs

The game in another language on the US disc, from a pack the launcher installs (`host/language.c`). The packs for French,
German, Spanish and Italian are made from the European disc (GC6P01) by `tools/languages/make_language_packs.py` in
[pokemon-colosseum-extras](https://github.com/chasem-dev/pokemon-colosseum-extras); its `README.txt` describes the files:

* `text.txt`: the text, a line per message key, in UTF-8 with the game's control codes written as `{xx}`. The game finds a message
  by walking its message groups and taking the first that has the key, so the pack's lines, as one group per font, go at the front
  of that list each time the game opens a group. A key the pack leaves out keeps the English, so a pack can be partial, and one made
  by hand (a fan translation) needs only `pack.json` and `text.txt`.
* `font.bin`: glyph banks put first in the chains of the fonts they name (° ♪ γ, and the European drawings of some accented
  capitals); HD text draws them from Inter as it does the fonts' own.
* `sprites.txt`: menu pictures cut from the translated sheets, which are laid out differently in each language: the sprite table's
  rectangles and textures (`menuSpriteBiosGetPtr`), changed once, each line checking the original first.
* `files/<archive>.fsys/<member>.<type>`: archive members used in place of the disc's (the menu and battle HUD sheets, the
  colosseum and round title cards), served through `colo_disc_overlay()` as HD models are.

XD reads packs too, its own (its message keys are its own; `pack.json`'s `game` is `GXXE01`): `text.txt`, `font.bin` and
`files/`. Its message groups and fonts are laid out as Colosseum's, at other offsets; it looks a key up only in the groups whose id
is the key's top 12 bits and whose region tag is the game's language (`US`), so a pack's groups carry those; it opens a floor's
fonts with the floor, so a pack's bank goes first in its font's chain whenever the game opens that font. Its archive members are
served stored as they are (`colo_language_open`, from `host/xd/online.c`'s `colo_hd_models_open`). `sprites.txt` is Colosseum's
menu table and XD leaves it out. There are no official XD packs yet (they need XD's European disc, GXXP01); the extras tool's
`make_language_packs.py XD_US.iso - OUT --template` writes every English line of XD for a fan translation.

`COLO_LANGUAGE` unset (or `en`) changes nothing.

## Custom soundtrack

A music file of the player's plays in place of one of the game's songs, in both games (`host/music.c`). The files go in one
folder, `COLO_SOUNDTRACK` (the launcher's), else `colo-port/music` for Colosseum and `colo-port/xd/music` for XD beside the
memory card (`~/.local/share`, or `%APPDATA%` on Windows). Each is named for the song it replaces, as the disc names it and as
the launcher's Jukebox lists it, in any case:

* Colosseum: the song's file, without `_song` (`bgm_archive.fsys`'s `battle2_song` is `battle2.ogg`, the title screen's
  `title.ogg`).
* XD: the song's stream, without `stm_bgm_` (`stm_bgm_pokecen.fsys` is `pokecen.mp3`), and a jingle's without `stm_` and its
  doubled `me_` (`stm_me_me_win.fsys` is `me_win.mp3`, `stm_me_fanfare00.fsys` `me_fanfare00.mp3`).
* Either game: the song's sound id, the number the Jukebox's tracks go by (`1130.flac`).

Ogg Vorbis, MP3, FLAC and WAV, at any rate (the decoders are in `ext/audio_decoders` and `ext/stb`). A file loops where it says: Ogg or FLAC
comments `LOOPSTART` with `LOOPLENGTH` or `LOOPEND`, in samples, or a WAV's `smpl` loop. Without one it plays from its end to
its start again when the game's song loops (XD's stream says so; in Colosseum every song but a `me_` jingle), else once. An MP3
is cut to the samples its encoder was given (its LAME tag says how many it added), so it loops without a gap. A file plays at
its ReplayGain (`REPLAYGAIN_TRACK_GAIN`: an Ogg or FLAC comment, or an MP3's ID3v2 tag), so a loud modern master can play as
loud as the game's music, and `COLO_SOUNDTRACK_GAIN` (in dB) turns them all up or down.

The game still plays its own song, unheard, so it starts, fades, pauses and stops as it did, and whatever waits for a jingle
waits as long. The file starts each time the game starts the song (not when the song loops) and stops with it. In Colosseum the
song's sequence plays silently and the file is mixed in at that sequence's volume; in XD the stream's voices play the file in
place of the stream, through the stream's own volume, fades, panning and reverb (`port_src/musyx_dsp.c`, and XD's play of a
stream in `patches/series-xd/571-xd-custom-music.patch`). The Settings screen's Music volume applies to both. A file is read
ahead on a thread of its own; one that can't be read, or that names no song, is logged at the start. The folder is read as the
game starts, so a file added or changed while it runs plays from the next start.

## Known gaps

MusyX's surround sends are not mixed. Pass-through arguments are filled by
rule, so a call whose retail register held something else (CodeWarrior evaluated an
operand first, say) needs a hand fix in the patch; battles have been run to
their end with scripted input, not by hand.
