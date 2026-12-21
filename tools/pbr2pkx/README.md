# pbr2pkx (concept)

Pokémon from the player's own Pokémon Battle Revolution disc, as a Pokémon pack for the Colosseum port, without
Blender: each one's models, its menu icons and its cry.

```sh
python3 make_models.py "Pokemon Battle Revolution (USA).rvz" WORK 387 388 389   # what the launcher runs: downloads, extracts, converts
python3 make_pack.py FILES packs/sinnoh-starters "Sinnoh Starters" 387 388 389   # a Pokémon pack from files already extracted
```

| File | What it does |
| --- | --- |
| `fsys.py` | Genius Sonority FSYS archives and their LZSS, as both games have them |
| `pbrdata.py` | PBR's species tables in `common.fsys` (stats, evolutions, level-up moves, TMs; layouts after StarsMmd's GoD Tool) and its MESG text |
| `sdr.py` | PBR's `.sdr` models: textures, materials, the node tree (joints with joint orient and inverse bind matrices, Maya-pivot nodes, skin nodes), skinned meshes, weights, animation curves and the actions' times. The layout was learnt from bgsamm's pbr-models-import-export; the code is separate from it |
| `convert.py` | An `.sdr` as the IR of StarsMmd's Blender-Addon-Gamecube-Models, then that add-on's compose, serialize and package phases (pure Python) write Colosseum's `.pkx`. Rests the skeleton in its bind pose, samples animations at 30 fps into HSD's Rz·Ry·Rx Euler and thins them, maps PBR's actions to the 17 slots and its bones to the body map with the add-on's PBR prep script's name lists, falling back to PBR's own effect points (`ef_damage`, `ef_mouth` and the rest) before a bone at the feet, since the battle camera aims at the chest slot's joint (and the center slot takes `ef_damage` first: XD's Relic Stone camera looks at it) |
| `boundbox.py` | The add-on's per-frame bound boxes (a box around the skinned model on every animation frame), the same bytes about ten times faster: it stands in for the add-on's own, which was nine tenths of a model's time |
| `textures.py` | The CMPR texture encoder, in place of the add-on's: each opaque 4x4 block's two colours from its colours' principal axis, refined by least squares, where the add-on's most distant pair put grey dashes and grain along the edges of halved textures (Jigglypuff's and Gengar's eyes); blocks with clear texels as the add-on does. Each distinct block is encoded once |
| `mat4.py` | The 4x4 matrices convert.py needs, in plain Python |
| `make_models.py` | The launcher's driver: downloads nodtool and the add-on (`downloads.json` pins both, with their SHA-256), extracts the disc and keeps the files it needs (each Pokémon's cry stream as `files/cries/N.brstm`), and runs make_pack.py for the numbers asked, into a folder for each |
| `cries.py` | PBR's cries: each Pokémon's is a stream of its own (`sound/sound/s387_naetoru.brstm`, by National Pokédex number), two channels of DSP-ADPCM at 32000 Hz, made a mono 16-bit WAV at that rate without the silence after it. Its first three generations' cries are the Colosseum disc's own: they correlate best with them at exactly the same speed |
| `particles.py` | The Pokémon's fire, gas and sparkles, from the player's Colosseum or XD disc (`PBR2PKX_GAMECUBE_DISC`): the GameCube model's GPT1 and its animations' particle keys, put on PBR's own emitter nodes; Charmander's GameCube flame, resized, on PBR fires the GameCube games have none for |
| `make_pack.py` | A pack folder for each species: `pokemon.json` from PBR's data, `model.pkx` and `model-shiny.pkx`, the face and body icons as PNGs, and `cry.wav` |
| `remade.json` | The converter's version, and which Pokémon each version's fixes changed: `make_pack.py --keep` makes those again where a folder's `models-version.txt` is older, and the launcher counts them as not made until then. Bump it, and list the Pokémon whose models change, whenever a fix changes the output |

It needs Python 3 (nothing more: the matrices are `mat4.py`'s) and the add-on at the commit `downloads.json` pins,
beside it as `addon/` (or where `GAMECUBE_ADDON` says). `stubs/sitecustomize.py` stands in for Blender's modules for the
add-on's package imports: none of the code it runs uses Blender. The launcher downloads both and runs it for the player
(its Battle Revolution models, under Settings → Gameplay).

A Pokémon, its model and its shiny one, takes about 5 seconds of one core (an i5-6600K). Battle Revolution's shiny
models are their normal ones with other textures in 98 of the 107 generation 4 Pokémon, so a shiny one takes the
normal one's bones, meshes, animations and bound boxes, and only its textures are made again (`convert_pair`; the
other 9 differ in their skeletons and are made by themselves). make_pack.py makes four Pokémon at once, each on a core
(`PBR2PKX_JOBS` sets how many), so all of generation 4 takes about 9 minutes on one core and under 3 on four, after
about 30 seconds for the downloads and the disc. It's made once: running it again only makes what's missing.

## What the game needed

Things that weren't obvious:

- A channel of one keyframe reads as a scale of zero in the game: the whole model collapses to a point (it's drawn,
  every matrix zero). Channels that hold still are left out, or given two keys.
- An `.sdr` action's length is its record's third time, not its last key: curves that hold still run long past it.
- PBR's units are GameCube units (a tenth of the IR's metres), its Euler order Rz·Ry·Rx as HSD's.
- A material's alpha track is a transparency: the game sets the alpha to 1 - the key. The add-on writes IR colour
  keys times 255, so a shown mesh's key is 0 and a hidden one's 1/255.
- An opaque material draws every texel whatever its alpha; a cut-out needs a PE desc with an alpha test (and its
  flags, which the IR hasn't: 0 there turns off the colour update and the depth test).
- I8 is read as I, I, I, I and CMPR keeps one bit of alpha: textures with partly clear texels need IA8 or RGB5A3.
- Eyes and mouths are an atlas of frames that PBR slides the texture over (the material's animation at +0x84,
  component 20, axis 1 U and 2 V, the channel its texture slot), read at UV + the value. HSD reads a texture at UV - its
  TObj translation, and the add-on writes the IR's V as -V. Its `tx_wink`, `tx_sleep` and `tx_wakeup` (Torterra's
  `tx_weakup`) are the pkx header's blink (0x20), sleep (0x18) and wake (0x1C), which the game plays as texture
  animations only, in place of the body's: an eye set names only the textures it moves, and every body set holds
  them, as the game leaves a texture animation on until another names that texture. HSD keyframe values are
  little-endian.
- Most of the game's own Pokémon's shiny models have the normal model's textures: the colours come from a TEV colour
  swap (material +0x59 bit 0 turns it on, +0x0C has the channel each of R, G, B and A reads: Magikarp's 0, 0, 2, 3 is
  gold) and sometimes the material's own colours (Absol's horn: diffuse 1, 0.8, 0.3). HSD has no swap, so each texture
  is made with it. 184 of the 386 came out as their normal models without this.
- A lit textured material is its texture times its own colours (most diffuse 0.8, ambient 0.5), as an untextured one
  is its colours: the first layer MODULATEs the material's diffuse (REPLACE drew the texture in its place), and a
  decal, which HSD lays over that, has a colour stage of its own (TObj TEV: texture x konst) with the same colour.
  Left white, textured parts were a quarter brighter than the untextured parts beside them: Natu's eyes sit on patches
  of its body's green, and Whismur's lips on a patch of its face. Shiny models' colours are their own (Whismur's
  0.55, 0.47, 0.52).
- A lit material's diffuse is over 0.8, PBR's usual one, which is drawn as white. The game's lights, and the launcher
  Pokédex's, are set for Colosseum's and XD's own models; at 0.8 of their textures, the models were a fifth darker
  than before and than the disc's own model of the same Pokémon. Parts keep their brightness against each other.
- A textured part's ambient is at least half its diffuse (0.5 for the usual one, as PBR's usual ambient and as it was
  while left white). Darkrai's body is ambient 0: with only the game's one light it was black on its shaded side.
- A model whose lit textured surface is mostly darker than 0.8 has its own usual diffuse drawn as white (most surface
  area; parts with a reflection don't count, as Dialga's and Steelix's metal shines by it). PBR made a few Pokémon
  darker all over, though their textures are the GameCube games' own, which those games draw at full brightness: the
  Beldum line is 0.5, Bonsly, Mudkip, Combusken, Chimecho, Clamperl, Huntail, Gorebyss and a few more 0.7, Dusclops
  0.64. At 0.8 they were an eighth to a third darker than the disc's own models (Metang 0.68 of Colosseum's).
- Material flag 0x04 without a reflection is a specular highlight. PBR (main.dol 801EF3D4) gives the material a second
  colour channel lit by its lights' specular parts, at its colour +0x78 and its shininess +0x7C (GXInitLightShininess,
  8023A418), and adds it after the lighting (801ED3E0: `CPREV + RASC`, times a mask texture where +0x74 names one).
  It is drawn as HSD's RENDER_SPECULAR, which Colosseum's own models use on the same parts (Metang's 8 of 9
  materials): 312 materials of 82 Pokémon, among them the Beldum line's metal (grey 0.5, shininess 10), dull without.
- Culling is a mesh part's, not its material's (flag 0x04 has nothing to do with it). A part whose +0x00 is 0 has its
  own GX render state at +0x04, whose +0x0F is the cull mode: 0 draws both sides (Ninjask's wings), 2 culls back faces.
  Every other part is drawn in GX's default, back faces culled: Charizard's wings are two sheets back to back, and drawn
  from both sides the inside of the back one showed through at the tips (so did Rotom's shell over its body,
  Spiritomb's vortex over its face, Gardevoir's dress). A flat sheet stays drawn from both sides (Gastly's gas,
  Jumpluff's fluff): culling it hides nothing from the front, and the game's camera is often behind the player's own
  Pokémon. Small one-sided domes, such as Sceptile's back seeds and Breloom's tail tip, are culled as PBR culls them,
  so they can't be seen from behind.
- `col_` meshes (on the face, eyes, hands and feet of 13 of the game's own Pokémon, Flygon's and Metagross's among them)
  are untextured boxes PBR never draws.
- A mesh whose flags lack 0x0800 casts no shadow in PBR. The game's shadow pass draws every mesh of the solid and
  cut-out passes as its plain shape, whatever its texture's alpha, so such a mesh with clear texels (Gastly's gas, a
  card) cast a square shadow. It's drawn see-through without depth updates, in the XLU pass the shadow pass leaves
  out (12 Pokémon: Muk, Gastly, Jumpluff, Espeon, Magcargo, Elekid, Raikou, Aron, Anorith, Gorebyss, Bonsly,
  Spiritomb). A solid one (Gastly's body) still casts its own shape.
- A mesh node scaled to its mirror image (-1 on X: Vaporeon, Nuzleaf, Makuhita) has its triangles wound for the mirror.
- Material flag 0x40 draws it solid. Only the see-through effects lack it (0x81 and 0x82: Gastly's gas, Chinchou's
  light, Torkoal's smoke). An I8 texture on a solid material has no alpha, though I8's alpha is its grey: 63 such
  textures had their dark parts see-through or cut away (Omanyte's pupils, the black of Tentacool, Kabuto and Beldum).
  One whose material adds its emission (flag 0x02) is a glow, its grey how much it shows: Spiritomb's face (0xEA),
  drawn solid, was a square over its eyes.
- A model's textures are kept at their own size unless they'd take more than 512 KB, when the biggest are halved
  until they don't (texture_plan): 442 of the 493 keep every texture whole. Every texture used to be halved to 256 on
  its longer side, which cut Gengar's 1024x128 strip of eye frames to 256x32, and halved Jigglypuff's eyes got a ring
  of grey dashes no CMPR block can avoid. The largest model then took 992 KB. An opaque RGB565 texture up to 128x128
  stays RGB565: the game's own Pokémon are mostly small RGB565 textures, and CMPR's 4x4 blocks put blocks and stray
  lines through them (Tyranitar's belly).
- The add-on's CMPR encoder takes each block's two most distant colours: on a halved texture, which is mostly blends,
  that leaves grey and dark texels along every edge (textures.py fits the block instead).
- Material +0x76 is the texture slot a material reflects (0xFF none; that slot's texgen reads the normal: a sphere map)
  and +0x78 its reflection colour. 846 of the 9,700 materials of #1-493 have one; in 35 it's the only texture
  (Anorith's eyes, Magnemite, Steelix, Registeel), and those are their lit colour blended toward the reflection
  (TEX_COLORMAP_BLEND on the extension light map). Over a base texture, PBR's TEV (main.dol, 801ED72C) adds the
  reflection times its colour instead (`CPREV + TEX_REFL * reflection_color`, or times a mask texture when +0x74 names
  one): those are added (TEX_COLORMAP_ADD) with the factor (and mask's mean, where masked) baked into the reflection
  texture, rather than blended, which darkened Skarmory, Forretress, Ditto and Dialga wherever their reflection map was
  dark. Opaque I4 grey textures (Skarmory's reflection map) stay I8 like I8 ones, instead of CMPR.
- A material's own alpha (+0x64's, the diffuse colour's; +0x60's the same) is its opacity, as the same parts of
  Colosseum's own models have it (Venomoth's eyes 0.8, Flygon's lenses 0.41, Vibrava's wings 0.4, Starmie's jewel
  0.65): 40 materials of 22 Pokémon. Those don't update the depth (render mode 0x20000000, as Colosseum's): Venomoth's
  eye shells, drawn before the pupils inside them, hid them. The game draws such a material in the XLU pass only, and
  only for a joint whose flags have JOBJ_XLU (and its ancestors JOBJ_ROOT_XLU): the add-on marks see-through meshes'
  joints TEXEDGE, the pass of materials that update the depth, so these were drawn in the Pokédex (which has no
  passes) and never in a battle: Cresselia's rings, Manaphy's discs, Venomoth's eyes.
- Material flag 0x02 adds the emission colour (+0x70) after the lighting, through the texture at +0x6E (its texture
  coordinate, 0xFF none) and +0x6F (its slot): PBR's main.dol, at 801ED1B0, adds a TEV stage of the colour before plus
  the emission times that texture, or the emission alone where there's none. Those textures are masks, black but for
  what glows: Dusknoir's yellow stripes and eye, Kyogre's lines, Lumineon's patterns, Luxray's eyes (34 materials of
  19 Pokémon). Each is an added layer on the extension light map, the colour baked in, over the lit texture. Drawn
  unlit at their emission, those bodies were flat in their textures' colours, and so were bodies whose flag 0x02 adds
  black (Infernape, Electivire, Heatran, Cresselia, Mewtwo, Moltres: 27 materials of 10 Pokémon), which stay lit.
  The emission alone, or through the material's own texture (Spiritomb's eyes), is drawn unlit in that colour.
- A part's own render state blends (+0, 1) with a source factor of SRCALPHA (+1, 4) and a destination factor of
  INVSRCALPHA (+2, 5), or ONE (1): added to what's behind it, Manaphy's glowing discs, Cresselia's rings and the light
  of Cyndaquil, Chinchou and Lanturn. Their PE desc adds them; blended by their alpha, the black around Manaphy's glow
  was a dark ring.
- A part's +0x00 picks its render state: 0 its own at +0x04, 1 and 2 two PBR fills in as it starts (801e6214, given
  to the parts as they load at 801e6e2c): 1 not blended, 2 blended by the alpha (SRCALPHA, INVSRCALPHA) and drawn
  with the see-through parts (801f1fd0). Ten parts of five Pokémon are 2. An I8 texture on a blended part keeps its
  grey as its alpha even on a solid material: Sableye's light round its eyes, black but for the glow, was a black
  mask over its face.
- A mesh's u16 flags (+0x00) say which of PBR's passes draw it: 0x0200 with its materials (801f5b60, through the
  material and TEV setup), 0x0800 casting a shadow (801f5ed4, its shape alone); every mesh but four has both. 0x0040
  turns a mesh to the camera (801f55e4, then 801e35c4's matrix: its position and scale, the camera's turn) and
  0x0080 about one axis toward the camera: 30 cards and domes of 17 Pokémon, flat or facing +Z in their nodes' own
  space. Each mesh node is a joint of its own, so it's HSD's billboard joint (JOBJ_BILLBOARD; 0x0080 JOBJ_VBILLBOARD
  with JOBJ_PBILLBOARD, Stantler's orbs only). They kept the turn they were made in: Jumpluff's cotton puffs were
  flat cards, edge on from the side, with the spheres behind them ("Shadow", 0x0200 alone: drawn, but casting no
  shadow; their fronts show through the cards' middles) round the cards' edges as disco balls.
- A texture's coordinate block (material +0x2C, one for each slot) places it: +0x04 and +0x08 the U and V offsets,
  +0x0C a turn (0 in every model), +0x10 and +0x14 the U and V scales, read at UV x scale + offset with V down as GX's
  (Maya's place2dTexture: a V scale s comes with an offset of 1 - s). 183 materials of 103 Pokémon have one: a mirrored
  half texture read at twice its U (Meditite's face, Nidoking, Tyranitar), Cacturne's eyes and mouth one to the left
  of their UVs (clamped, its face was the atlas's edge: all skin), and the eye frames of many Generation 4 Pokémon.
  The material animation's slides (component 20) are the offset itself, an axis they don't move keeping the block's;
  component 22 is the scale (Milotic's tail and Whismur's mouth only: Whismur's grows and shrinks about a point as it
  breathes, and with the slide alone it wandered over its face), made as the TObj's animated scale.
- Fire, gas and sparkles. PBR makes them with emitter nodes (kind 7, `ef_o`, `ef_fireHead`, `ef_ana20`...), each with
  a particle file at +0x34 (0x01F056DA, version 0x30009): 18 Pokémon have them. Neither GameCube game reads that
  format, so the model takes the files as they are (pbrfx.py) where a GameCube model has its particles (a GPT1 after
  the DAT, header +0x04 its size), in a 'PBRX' section that names each file's joint, and the port plays them as PBR
  does (port_src/pbrfx_core.inc, hooked into both games' particle banks, keys, steps and draws; the format and PBR's
  engine are in the port's docs/pbr-particles.md). A file is copied with what it refers to: its entries, their curves
  and its textures, whose images' size comes from their format (the header's size field is 0 in these files).
  PBR starts and stops the effects by lists in each action (+0x1C and +0x20: a delay in seconds and a node), applied
  when the action starts, and hides a node's particles while its visibility channel is off; these become particle
  keys on the emitters' joints (FObj type 0x28, the value 1 start, 2 stop, 4 hide, 8 show, shifted left 6), which the
  game hands to its particle hook. Fires start in every action and loop; Koffing's gas holes and Torkoal's smoke puff
  at their delays. Until version 18 these models had the GameCube games' own effects from the player's disc
  (particles.py), and Charmander's GameCube flame resized where those had none (Ponyta, Rapidash, Infernape...): an
  approximation that left Ponyta's and Rapidash's flames small balls. The disc isn't needed for them any more.
- The game's physical moves pick a battle motion slot by what they strike with, and its own models fill the slots to
  match (seen in battle with the disc's Charizard, Snorlax and Machop): 2 the body or head (Tackle, Headbutt, Body
  Slam, Bite, Crunch, Steel Wing), 5 most often the same; 3 the arms (Scratch, Slash, Wing Attack, the claws and the
  punches), 7 most often the same; 4 the legs (Double Kick, Mega Kick). So slot 2 takes PBR's `tackle` first, 3 its
  `punch` or `hikkaku` (a scratch), 4 its `kick`. Until version 24 every one took the first of punch, kick, tackle:
  Charizard, with no punch, kicked for every physical move.
- A decal (a stage laid over the ones before by its alpha) from a CMPR image has black under its clear texels, and
  filtering blends that black into the decal's edge where it's magnified: a grey frame round each of Castform's
  pupils, whose decal is a white square with the pupil in it. Its clear texels take their neighbours' colours, in
  RGB5A3 (CMPR can't keep a colour under a clear texel).

## Credits

- **[StarsMmd](https://github.com/StarsMmd)**: this tool is built on his work. Every `.pkx` it makes is written by his
  [Blender-Addon-Gamecube-Models](https://github.com/StarsMmd/Blender-Addon-Gamecube-Models) (its IR and its compose,
  serialize and package phases, with the slot and body-map name lists of its PBR prep script), and Battle
  Revolution's tables and text are read by the layouts his [GoD Tool](https://github.com/StarsMmd/GoD-Tool) documents.
- **[bgsamm](https://github.com/bgsamm)** (pjsamm): the `.sdr` model format, learnt from his
  [pbr-models-import-export](https://github.com/bgsamm/pbr-models-import-export) Blender add-on.
- **[encounter](https://github.com/encounter)**: [nod](https://github.com/encounter/nod), whose `nodtool` reads the disc.

Every pack it makes says so in its `pack.json` (`credits`), which the launcher's Pokédex shows with each Pokémon.

## Licence

GPL-3.0 (`LICENSE`), as it imports StarsMmd's add-on, which is GPL-3.0.
