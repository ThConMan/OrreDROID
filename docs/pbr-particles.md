# Battle Revolution's particle effects

Battle Revolution models made by `tools/pbr2pkx` carry their emitter nodes' particle files in a 'PBRX' section of the
.pkx (`tools/pbr2pkx/pbrfx.py`), and the port plays them as Battle Revolution does: `port_src/pbrfx_core.inc`, with
each game's glue in `port_src/pbrfx.c` (Colosseum, `patches/series/280-pbr-particles.patch`) and
`port_src/xd/pbrfx.c` (XD, `patches/series-xd/420-xd-pbr-particles.patch`). What follows is the format and the engine
as Battle Revolution's main.dol (Wii, NTSC-U) has them, with the address that proves each part.


Source: PBR `main.dol` (`pbr-models-work/extracted/sys/main.dol`). Addresses are PBR virtual addresses. r2 = 0x806308E0,
r13 = 0x8062D600 (set at 0x8000630C). PBR's engine is Genius Sonority's GS library, as in Colosseum and XD; the particle
system is its "pe" module (vtables and class names at 0x80412C38..0x80412E28).

**Proven** = read in the disassembly at the address given. **Inferred** = from data or from the GX values only.
Parser: `pbrptcl.py` (same directory). All 112 emitter files of the 18 species parse.

## 1. Units and the frame step

- **Time is seconds.** Every update gets `dt` = the average frame time of the last 5 frames, in seconds
  (0x80208E68). It starts as 1/refresh, where refresh is the video byte at `*(0x80627A78)+0x59`: 60, or 50 on PAL
  (0x80243C84, 0x80208DA0). Rates are per second, lifetimes in seconds, spins in radians per second.
- **Angles are radians.** Euler angles become `q = qZ·qY·qX`, so X is applied first (0x80228248, derived from its
  products).
- **RNG** (0x802283B8 returns a pointer to the seed, and every user inlines the step): `seed = seed*0x343FD + 0x269EC3`,
  `rand = (seed >> 16) / 65536` in [0, 1). Every "base + random" field below means `base + random*rand` with a fresh
  rand, unless it says one rand is shared.
- Float to integer conversions use paired-single quantised stores (GQR2 is u8, GQR3 is u16; 0x80228750). They
  truncate, so the code adds 0.5 where it wants rounding.

## 2. File layout (relocator 0x8020A4DC, checked at 0x8020A500)

| off | type | meaning |
|---|---|---|
| 0x00 | u32 | magic 0x01F056DA |
| 0x04 | u32 | version 0x00030009 (0x8020A514 accepts only this one) |
| 0x08 | u16 | entry count |
| 0x0A | u16 | resource count |
| 0x0C | u8 | runtime: relocated / use count (nonzero means already relocated, 0x8020A528; incremented per effect at 0x8020BAA4) |
| 0x10 | 12 × res | resources |
| … | 16 × entry | entry records |

**Resource** (12 bytes): `u8 id` (the particle's +0x54 refers to this id, 0x8020ABD8), `u8 flags` (0x40 = loaded),
`u16` (unknown), `u32 type`, `u32 offset from file start`. Type 0 is a texture (loaded by 0x8024222C), type 2 is a
texture list (`u32 n` and n texture offsets, 0x8020A5D8), type 1 is a model (0x801E8AD0, inferred) and type 3 an
external index (0x80221060, inferred). All 116 resources in the data are type 0 textures.

**Entry record** (16 bytes): `u32 tag` (not read by the runtime; an editor id, inferred), `s32 type`,
`u32 def offset`, `u32 next` (the offset of the next sibling's *record*, 0 for none). The relocator turns def and next
into pointers. Record 0's def is the **root emitter** (the effect handle keeps the table pointer at +0x110 and updates
`*(table+8)`, 0x8020C04C).

Entry types follow the container constructor switch at 0x8020F27C:

| type | class (vtable) | instance size | in data |
|---|---|---|---|
| 0 emitter | peEmitterContainer (0x80412CB0) | 0x108 | 263 |
| 1 particle quad | peParticleContainer (0x80412D40) | 0x68 | 151 |
| 2 model | peModelContainer (0x80412CF8) | 0x98 | 0 |
| 3 strip | peParticleStripContainer (0x80412D88) | n/a | 0 |
| 4 shape | peShapeContainer (0x80412DF8) | 0x98 | 0 |

Only types 0 and 1 occur. Container vtable slots: +0x0C activate, +0x10 spawn(n) (returns the number actually made),
+0x14 update(dt), +0x18 draw, +0x1C kill all.

**Pointer fields** are file offsets, relocated only when they are below 0x80000000. Proven by the relocator, which
also gives each def's size:

- emitter: +0x14, +0xBC..+0xC4, +0xD4..+0xDC, +0xEC..+0xF4, +0x110..+0x118, +0x128..+0x130, +0x134, +0x138, +0x13C,
  +0x140, +0x144..+0x154
- particle: +0x14, +0x18, +0x3C, +0x40, +0x44, +0x48. The resource id at +0x54 becomes a texture pointer.

An emitter def is 0x158 bytes and a particle def 0x5C.

## 3. The tree

Each emitter def has a child list: the record at +0x13C and then its siblings by the records' `next`
(0x8020F268..0x8020F480). Every emitter **instance** owns one container per child def, of capacity `pool`
(that emitter's +0x04 low 16 bits, 0x8020F260). It also owns an optional collision container for +0x140
(peRecoilContainer). A child that is an emitter emits again; a particle child is a camera-facing quad. Typical fire
(Ponyta ef_fireNeck):

```
#0 root emitter (loop)  --20/s-->  #1 emitter (line + velocity)  --3..6/s-->  #2 particles (alpha blend, flame)
                         \-20/s--> #3 emitter (same shape)        --1.5/s-->   #4 particles (additive glow)
```

The root sits at the emitter node, with a zero-radius disc and speed 0. #1 and #3 instances all start at the node and
differ only in when they were born and in their random rolls. The visible particles come from #1 and #3.

**Death cascades.** When an emitter instance dies (update returns 0), all of its child containers are killed at once
(0x8020F81C → 0x8020F1C8 → slot +0x1C), so its particles vanish. When the root returns 0 the effect stops
(0x8020C07C).

## 4. Emitter def (type 0), 0x158 bytes

| off | field | meaning (evidence) |
|---|---|---|
| +0x00 | u32 flags | see the flag table |
| +0x04 | u32 pool | low 16 bits: capacity of each child container (0x8020F270) |
| +0x08 | f32 phase_step | spawn phase per child, used only as `t` for the shape and speed curves: phase = step·(emitted so far + n − k) for the k-th child of a frame (0x8020D5F4..0x8020D610, 0x8020DAD4) |
| +0x0C, +0x10 | f32 rate, rate_random | **children per second**; rand re-rolled every frame (0x8020DC40..0x8020DC9C) |
| +0x14 | curve* | rate multiplier over the emitter's normalised age (0x8020DCA0) |
| +0x18 | f32 emit_start | seconds before the first emission (0x8020DBD8) |
| +0x1C, +0x20 | f32 emit_duration (+rand) | emission window, rolled once at init into inst+0x30 (0x8020DFE4..0x8020E038). If it is under 1e‑5 the emitter fires one **burst** of trunc(rate·curve) children (0x8020DD00) |
| +0x24, +0x28 | f32 child_life (+rand) | children's lifetime in seconds (0x8020D704). An emitter child replaces it with its own +0x2C |
| +0x2C | f32 life | this emitter's own lifetime (0x8020E058, 0x8020E094) |
| +0x30, +0x34 | f32 child_force_weight (+rand) | each child's multiplier for this emitter's force (record +4 → child +0x24, 0x8020D774, 0x80211604) |
| +0x38 | shape block (0x40 bytes) | where children start (§4.2) |
| +0x78 | velocity block (0x2C bytes) | children's start velocity (§4.3) |
| +0xA4 | f32 drag | `vel *= 1 − drag·dt·refresh` each step (0x8021192C) |
| +0xA8 | f32 bounce | restitution on floor collision (0x80211BD4) |
| +0xAC | f32 attract_strength | with the force_is_attractor flag (0x802118CC) |
| +0xB0 | vec3 force | ×curves +0xBC/C0/C4 → inst+0xA0, the acceleration applied to children (0x8020EE04..0x8020EF3C, 0x80211754) |
| +0xC8 | vec3 translation | ×curves +0xD4/D8/DC → inst+0x78, added to the emitter's local position (0x8020ECCC, 0x8020DE6C) |
| +0xE0 | vec3 rotation (Euler) | ×curves +0xEC/F0/F4, used only with rotation_from_curves (0x8020E8EC) |
| +0xF8, +0x104 | vec3 spin (+vec3 rand) | rad/s, separate rand per axis, rolled at init into inst+0x94 (0x8020E3F0) |
| +0x110..+0x118 | curve* ×3 | spin multipliers over age (0x8020EA34) |
| +0x11C | vec3 scale | ×curves +0x128/12C/130 → the emitter's local scale (0x8020E4D8, 0x8020EB94) |
| +0x134 | colour curve* | **tint**: inst+0x3C..0x44 = RGB/256 at the emitter's age (0x8020E6C0) |
| +0x138 | curve* | **alpha** multiplier (inst+0x48, 0x8020E70C) |
| +0x13C | record* | first child |
| +0x140 | record* | collision child (peRecoil, for spawn_on_collision) |
| +0x144..+0x154 | curve* ×5 | shape and speed curves, indexed by phase: [0] along-line, [1] radius, [2] elevation, [3] azimuth, [4] speed |

### 4.1 Emitter instance timeline (init 0x8020DFA4, update 0x8020E554, count 0x8020DB88)

- **Init.** `life = +0x2C` (zero is nudged to ±1e‑5). Remaining life is also `+0x2C`. The exception is a root with
  `loop`, whose remaining life is `emit_start + emit_duration`. State starts at 0x20.
- **Per frame:**
  1. Step physics and life (0x802116B0, §6). A root does not move.
  2. If life ran out:
     - a looping root goes on: remaining += emit_duration, age −= (life − emit_start), emitted count = 0, state 0x20
       cleared (0x8020E5C4). In effect **a looping root emits without a break forever**.
     - anything else dies.
  3. Normalised age `t = 1 − remaining/life` while state 0x20 is set, else 1 (0x8020E698).
  4. Tint and alpha from the curves at t. With a parent: `tint = tint·(1 − parentTint) + parentTint` and
     `alpha *= parentAlpha` (0x8020E768).
  5. Rotation (§4.4), then scale, translation and force through their curves.
  6. World transform (0x8020DD8C). The previous one is saved first, for sub-frame spawns.
  7. **Count** (0x8020DB88). Returns 0 before `emit_start` (checked until the first emission). It stops for good once
     `age > emit_start + window`, but a looping root never gets there.
     - Burst window: `n = trunc(rate·curve)`.
     - Otherwise `acc += rate·curve·dt`, `n = trunc(acc)`, `acc −= n`. If n = 0 and nothing has been emitted yet,
       n = 1: **every emitter emits at least one child on its first frame**.
     - n is capped by a global per-frame buffer size, and the spawn by the pool's free slots (0x8020C630).
  8. Spawn n records (0x8020D54C, §5), then call spawn(n) on every child container, adding the counts to inst+0x4E.
  9. Update all child containers with dt. Particles made this frame get a step in the same frame.
  10. age += dt.

### 4.2 Shape block (+0x38; 0x8020C7D4). Positions are in the emitter's local space.

`u16 flags`: `flags & 3` is the kind. 0x10 takes the position along the line from curve[0], 0x20 the radius from
curve[1], 0x40 the elevation from curve[2], 0x80 the azimuth from curve[3]. 0x100 means the shape is in world space and
the point is converted into the emitter's frame (0x8020D840/0x8020D9B0). Without a "from curve" flag the value is rand.
With one, it is curve(phase); a **null or kind-0 shape curve gives phase itself**, not 1 (0x8020C924, 0x8020CEA8). The
block also returns a direction `dir` for radial velocity.

| kind | layout (offsets inside the block) | point | dir |
|---|---|---|---|
| 0 line (cylinder) | +04 start, +10 delta, +1C axis (unit), +28 radial (unit, ⟂ axis), +34 radius, +38 radius_random, +3C azimuth curve scale | `start + delta·u` (u = rand or curve). If radius or radius_random is nonzero, also add `radius' · rotate(radial, axis, 2π·a)` | normalize(point), or 0 if the point is the origin |
| 1 sphere / cone | +04 direction, +10 tilt axis, +1C radius, +20 radius_random, +24 elevation, +28 elevation_random, +2C elevation curve scale, +30 azimuth curve scale | `d = rotate(direction, tilt, elev)`, then rotate d about direction by 2π·a; point = d·radius' | d |
| 2 point | none | origin | 0 |
| 3 disc / ring | +04 centre, +10 axis, +1C radial, +28 radius, +2C radius_random, +30 azimuth curve scale | `centre + rotate(radial, axis, 2π·a)·radius'` | axis |

**Ponyta's emitter words** (from the start of the def; block offset in brackets):

- [15..17] = +0x3C [+04] is the line **start**.
- [18..20] = +0x48 [+10] is the line **delta**: start→end. The spawn point is uniform on the segment from
  (0.2, 0.2, 1.8) to (−0.2, −0.2, −1.8), which is centred on the node.
- [21..23] = +0x54 [+1C] is the unit **axis** (= normalised delta). [24..26] = +0x60 [+28] is the **radial** reference
  ⟂ to it. Both are used only for the cylinder radius, which is 0 for every fire.

The spawn line is not a velocity.

Data: 240 lines (most are the editor default, (0.1, 0.1, 0.1) + (−0.2, −0.2, −0.2)), 22 discs (all roots, radius 0)
and 1 sphere (Vaporeon, radius 6, elevation 0..π).

### 4.3 Velocity block (+0x78; 0x8020D1D8). In the emitter's local space.

`u16 flags`: 0x02 = radial mode. 0x10 means the velocity is in world space and is rotated into the emitter's frame
(0x8020D940). 0x20 takes the speed from curve[4] (null gives phase).

- **Cone** (all 263 in the data): +04 direction, +10 tilt axis, +1C speed, +20 speed_random, +24 angle,
  +28 angle_random. `v = rotate(rotate(direction, tilt, angle + angle_random·rand), direction, 2π·rand) ·
  (speed + speed_random·rand)`. This is a cone of half-angle up to angle + angle_random, uniform in angle (not in solid
  angle).
- **Radial**: +04 speed, +08 speed_random. `v = dir · speed'`.

All fires use direction (0, 1, 0), i.e. **local +Y**. Ponyta: 5..8 units/s, angle 0. Rapidash: 10..15 units/s, angle
up to 10°.

### 4.4 Emitter rotation and transform

- **Initial random rotation**: flags 0x08/0x10/0x20 give rand·2π about X/Y/Z, and 0x100000/0x200000/0x400000 a random
  sign for each. The result is a quaternion q_rand (inst+0x84, 0x8020E184).
- **Per frame** (q_rot = inst+0x68):
  - with rotation_from_curves: Euler(rotation·curves).
  - with the parent's align_to_velocity: Euler(x = atan2(−vy, √(vx²+vz²)), y = atan2(vx, vz)).
  - with face_camera: none.
  - otherwise integrated spin: `q_rot = q_rot · Euler(spin·curve·dt)` (0x8020EA34..0x8020EB90).
- Rapidash and Moltres #1 spin about local X at a rate rolled once per instance, e.g. −50..+10 °/s. So each emitter
  instance's +Y velocity sweeps differently over its life, which **fans the flames**.
- **Local TRS**: T = position + translation, R = q_rand·q_rot (random sign bits negate x/y/z of q_rot), S = scale·curves.
  **World** = parent ∘ local with `T = Tp + Rp·(Sp⊙T)`, `R = Rp·R`, `S = Sp⊙S` (0x80211CB8). Non-uniform scale is kept
  per frame, not as a matrix.
- The **root's parent** is the effect handle's T/Q/S (+0x114/+0x120/+0x130). The owner decomposes the emitter node's
  world matrix into it every frame (T from the last column, S from the column lengths, Q from the matrix with scale
  removed; 0x801FE840..0x801FEA80). The root's velocity is handle +0x13C, rotated into the root's frame (0x8020BF18).
  It matters only for inherit_velocity; that the owner fills it with the node's motion is inferred.
- face_camera emitters also have the camera's rotation multiplied into their frame while their children are drawn
  (0x8020F0A4).

### 4.5 Emitter flags (proven bit tests)

| bit | name | evidence |
|---|---|---|
| 0x1 | loop (root) | 0x8020E5BC, 0x8020DFE0 |
| 0x2 | face_camera: no own rotation, camera rotation at draw | 0x8020E0B4, 0x8020E7E8, 0x8020F0A4 |
| 0x4 | children inherit velocity + spin×offset | 0x8020D964 |
| 0x8/0x10/0x20 | random initial rotation X/Y/Z | 0x8020E190..0x8020E248 |
| **0x40** | **children_world_space**: each child copies this emitter's transform at spawn (lerp/slerp between last and this frame for sub-frame spawns) and never follows it again. Clear: children point at the emitter's live transform and follow it | 0x8020C4A0, 0x80211648, 0x8020D778 |
| 0x80 | rotation from curves (else spin) | 0x8020E8E4 |
| 0x100 | force in local axes (clear: world axes, rotated into the child's frame) | 0x8021176C |
| 0x200 | floor collision (ray test 0x801FFE18, reflect, ×bounce) | 0x802119B0 |
| 0x400 | children aligned to velocity | 0x8020E800, 0x802129E8 |
| 0x800 | spawn the collision child | 0x80211BF0 |
| 0x2000 / 0x4000 / 0x8000 / 0x800000 / 0x1000000 | draw passes 5 / 8 / 10 / 6 / 9 (pass names unknown) | 0x8020F860, 0x8020BD0C |
| 0x10000 | force is an attractor point | 0x80211884 |
| 0x20000 | with 0x100: divide the force by scale | 0x80211798 |
| 0x40000 | depth-sort child emitters | 0x8020FA08 |
| 0x80000000 | hidden | 0x8020F890 |

The data has 0x4001 (looping roots), 0x4000 (non-looping roots: Koffing/Weezing's short puffs) and 0x4040 (every
emitter whose children are particles, so **every visible particle is world-space**). All draw in pass 8.

## 5. Spawning children (0x8020D54C)

For the k-th of n children in a frame (k = 0 is the newest), a 0x48-byte record is built:

| rec | value |
|---|---|
| +0x00 | life = child_life + child_life_random·rand − k·dt/n |
| +0x04 | force weight = +0x30 + +0x34·rand |
| +0x08 | position = shape point + velocity·(k·dt/n) |
| +0x14 | velocity (+ the emitter's velocity and spin×(p−T) if inherit_velocity) |
| +0x20/+0x2C/+0x3C | emitter world T / Q / S, interpolated at 1 − k/n between last frame and this one (only with children_world_space) |

The child copies it (0x802115C0): life, weight, local position and velocity. If the parent is world-space, the child
also keeps its own copy of T/Q/S; otherwise its frame pointer is the emitter's live world transform (0x8020C4F8). An
emitter child then sets its own life from its +0x2C. New instances go to the head of the container list, so
**particles are drawn newest first**.

## 6. Motion of every child (0x802116B0)

Positions and velocities stay in the child's frame (local).
`world position = T + Q·(S ⊙ p)` (0x80211E0C, using the frozen frame for world-space children and the live one
otherwise). Each step:

1. `remaining −= dt`. At ≤ 0 the child dies (returns 0).
2. If |weight| > 1e‑5:
   - `a = parent.force`, rotated into the child's frame unless force_local.
   - `vel += a·weight·dt`. With an attractor: `vel += normalize(a − p)·strength·weight·dt`.
   - If drag ≠ 0: `vel *= 1 − drag·dt·refresh`. **Drag only applies when the weight is nonzero.**
3. `p += vel·dt` (semi-implicit Euler).
4. Optional floor collision.

In the data every force, weight and drag is 0, so **all fire, gas and sparkle particles move in a straight line at
constant speed**. With velocity local +Y and the frozen frame, world velocity = `Q·(S⊙v)`, which includes the emitter's
own scale (Ponyta #1: (0.5, 0.8, 1), so +Y is ×0.8) and the node's scale.

## 7. Particle def (type 1), 0x5C bytes

| off | field | meaning (evidence) |
|---|---|---|
| +0x00 | u32 flags | see below; `& 7` is the blend mode |
| +0x04, +0x08 | f32 half_size x, y | **half extents**: the quad runs from −R to +R and −U to +U (0x80212D6C..0x80212F50) |
| +0x0C, +0x10 | f32 half_size_random x, y | **one rand shared** by x and y (0x8021221C..0x80212254) |
| +0x14, +0x18 | curve* | size x / y multiplier over normalised age (0x80211EC8, 0x80211F30) |
| +0x1C, +0x20 | f32 pivot | with pivot_offset, the centre moves by pivot·(R, U) after sizing (0x80212CFC) |
| +0x24 | f32 angle0 | billboard: a fixed screen angle added to the rotation (0x80211E6C). Plane: rotation about Y (0x80212928) |
| +0x28 | f32 angle1 | plane only: rotation about Z, so q = qZ(angle1)·qY(angle0) |
| +0x2C | f32 rotation | start angle, or the curve's scale with rotation_from_curve (0x80212308, 0x80212514) |
| +0x30, +0x34 | f32 spin (+rand) | rad/s, rolled once (0x80212348) |
| +0x38 | f32 frame_rate | texture animation: cycles per life, or seconds per cycle with frame_rate_in_seconds (0x802126C0) |
| +0x3C | curve* | rotation curve |
| +0x40 | colour curve* | colour0 RGB over age |
| +0x44 | colour curve* | colour1 RGB (two_colours only; the loader clears the flag when this is null, 0x8020AD4C) |
| +0x48 | curve* | alpha over age (null = 1) |
| +0x4C..+0x52 | s16 s0, t0, s1, t1 | UVs with 10 fractional bits (vertex format TEX0 S16 frac 10, 0x80208C5C). (s0, t0) is the top-left corner, at +U−R. Data: 0x0400 = 1.0, i.e. 0..1 |
| +0x54 | u32 texture | resource id → pointer |
| +0x58 | f32 forward_chance | texture lists: rand > this plays the frames backwards (0x802123A0) |

**Instance init** (0x8021219C):
- half sizes = base + random·r (one r for both axes).
- angle offset = rand·2π if random_rotation, else 0.
- spin sign flips with probability 0.5 if random_spin_sign.
- angle = +0x2C, spin rate = +0x30 + +0x34·rand.

**Per frame** (0x8021244C, then 0x80211DD8):
- t = 1 − remaining/life.
- angle += spin·dt.
- World centre as in §6.
- Drawn angle = (billboard ? +0x24 : 0) ± (random offset + angle).
- Half size = base·curve(t).
- **colour0** = curve RGB, then `c += trunc((255 − c)·emitterTint + 0.5)`.
- **alpha** = trunc(255·alphaCurve(t)·emitterAlpha + 0.5).
- colour1 gets the same tint and alpha.

### 7.1 Drawing (container 0x80213190, quad 0x80212578)

- **Billboard** (0x200): normal = −camera forward, right = forward × up, and up is the camera's up vector. The camera
  re-orthonormalises it at 0x801E30CC, so **quads are screen-aligned** (inferred that it is always orthonormal). With
  0x400 the up is world Y instead.
- Without 0x200 the quad is a plane: right = X and up = Y rotated by q(angle0, angle1), then by the velocity alignment,
  then by the child frame's Q.
- **Rotation**: right and up turn about the normal by the drawn angle. A positive angle is counter-clockwise as seen by
  the viewer.
- **Frame scale on size**: `R *= R·(Q·(S⊙(Q⁻¹·R)))`, the frame's scale projected on R, and likewise U. Then
  `R *= half_size_x·curve` and `U *= half_size_y·curve`. With rotate_before_scale (0x10) the rotation comes before this
  projection, else after (0x80212ACC, 0x80212C88). With uniform scale s this simply multiplies the size by s; Ponyta's
  (0.5, 0.8, 1) makes it depend on the view.
- **Vertices** (GX_QUADS, 4 vertices written straight to the FIFO):
  - `c−R+U (s0,t0)`, `c+R+U (s1,t0)`, `c+R−U (s1,t1)`, `c−R−U (s0,t1)`.
  - Format (0x80208C80): POS f32×3, NRM f32×3, CLR0 RGBA8 (+CLR1 with two colours), TEX0 s16 /1024.
  - **Quad width = 2·half_size·curve·frame scale.**
- **Blend** (`flags & 7`, 0x80209B40; GS fields +0xA24.. go to GXSetBlendMode at 0x8023E3DC, checked against the
  GX register bit layout at 0x80289088):

  | value | mode |
  |---|---|
  | 0 | **additive** (BLEND, SRCALPHA, ONE) |
  | 1 | subtract |
  | 2 | **alpha** (BLEND, SRCALPHA, INVSRCALPHA) |
  | 3 | opaque (ONE, ZERO) |
  | 4–7 | logic ops INVAND/OR/AND/XOR |

  Fire uses 2 for the flame and 0 for the glow.
- **Depth**: the per-pass reset (0x80209E00, called at 0x802092FC before every effect) sets **compare on, func LESS,
  update off**. no_depth_test (0x04000000) turns compare off (0x8021330C → GXSetZMode at 0x80289130). The reset also
  sets alpha compare ALWAYS/ALWAYS, colour update on and alpha update off. The port's player draws so too, then puts
  the game's alpha update and Z mode back at the end of its pass (port_src/pbrfx_core.inc draw_done): the game's own
  particles change neither, and a copy's clear writes only the alpha and depth they let through. Left off, a menu that
  draws its Pokemon into a texture and copies it out with a clear (Colosseum's PC and summary) kept the alpha of every
  frame before, drawn black: a Shadow Pokemon's smoke left black streaks, Weezing's own puffs black edges.
- **Cull** (GS +0x184 → GXSetCullMode 0x80285E88): billboard is BACK, plane is NONE. Clip is disabled for billboards
  (GS +0x188 → XF 0x1005).
- **TEV** (0x8020939C; GS +0x344 → GXSetTevColorIn order a,b,c,d proven at 0x802885C0; alpha-in by analogy):
  - one colour: `rgb = vtx.rgb·tex.rgb`, `a = vtx.a·tex.a`.
  - two_colours: `rgb = c0·tex + c1·(1 − tex)`, `a = vtx.a·tex.a` (stage 1 uses channel COLOR1A1).
  - I4/I8 textures feed intensity to both rgb and a. So **alpha-blended flames weight colour by I·a·I**, and additive
    glows add `c·a·I²`.
  - Texture-list frame blending uses 3–4 stages and a konst colour; it is not decoded, since no file uses it.
- **Lighting**: off unless flag 0x80000000. That bit reaches the channel control (0x802131CC → 0x8020939C); inferred.
- **Texture**: wrap from flags bits 12–13 (S) and 14–15 (T): 0 clamp, 1 repeat (power-of-two only), 2 mirror
  (0x80241F80). min/mag linear from 0x80/0x100. All files: clamp, linear, 1 mip.
- **Sorting**: back-to-front by distance along the view (0x80213480) only with depth_sort; no data sets it. Otherwise
  newest first (§5).
- **Draw passes**: drawn only in the pass whose bit is set: 0x08000000 = 5, 0x20000000 = 6, 0x10000000 = 8,
  0x40000000 = 9, 0x800 = 10 (0x802130DC). Every particle in the data is pass 8.
- **Texture animation** (resource type 2): frame = trunc(fmod(x, N′)) mod N, where N′ = N, or N−1 with
  blend_frames, and x is either age·N′/rate (frame_rate_in_seconds) or t·N′·rate, plus the random start frame
  (0x802126A0..0x8021282C). It is unused.

### 7.2 Particle flags (data: 0x100003D2, 0x100003C0, 0x120003C2, 0x100003C2, 0x10000380)

0x7 blend · 0x10 rotate_before_scale · 0x20 random_spin_sign · 0x40 random_rotation · 0x80 min linear ·
0x100 mag linear · 0x200 billboard · 0x400 billboard Y-up · 0x800 pass 10 · 0x3000 wrap S · 0xC000 wrap T ·
0x10000 rotation_from_curve · 0x40000 pivot_offset · 0x80000 depth_sort · 0x100000 texture list (set by the loader)
· 0x200000 random start frame · 0x400000 animate frames · 0x800000 blend frames · 0x1000000 frame rate in seconds
· 0x2000000 two colours · 0x4000000 no depth test · 0x8000000/0x10000000/0x20000000/0x40000000 passes 5/8/6/9 ·
0x80000000 lit.

## 8. Curves

**Scalar** (evaluator 0x802160EC):

| off | field |
|---|---|
| +0 | u8 kind: `&3` gives 0 none, 1 linear, 2 step, 3 hermite; 0x4 = hermite clamps to [−1, 1] instead of [0, 1] |
| +1 | u8 key count N |
| +2 | u8 channel id (not read) |
| +4, +8 | runtime cache: value, t |
| +0x0C | f32 values[N], durations[N−1] (they sum to 1), 1/durations[N−1], tangent_out[N−1], tangent_in[N−1] |

Evaluation:
- t ≤ 0 gives values[0]; t ≥ 1 gives values[N−1].
- N = 2 gives `v0 + t·tangent_out0` (step: v1).
- Otherwise find the segment, take u = local·1/duration, and give `v_i + u·tangent_out_i` (linear; the data stores
  tangent_out = v_{i+1} − v_i).
- Hermite: `h00·v_i + h01·v_{i+1} + dur_i·(h10·tout_i + h11·tin_i)`, then clamp.
- A null curve or kind 0 gives 1.0. The shape and speed curves give t instead (§4.2).

Every curve in the data is linear (kinds 1 and 5) with 2–5 keys.

**Colour** (evaluator 0x802162E8):

| off | field |
|---|---|
| +0 | u8 N |
| +1 | u8 cached segment |
| +4 | cached RGB |
| +8 | cached t |
| +0x0C | RGBA8 keys[N] (**alpha byte unused**), f32 times[N], f32 1/(t_{i+1} − t_i)[N−1] (garbage when N = 2, which does not use it) |

Evaluation is a byte lerp of RGB, truncated. With N < 2 nothing is written.

## 9. Textures

A resource points at a GS texture header, the same as in models (`sdr.read_texture`):

| off | field |
|---|---|
| +0 | u16 width |
| +2 | u16 height |
| +4 | u8 bpp |
| +5 | u8 mips |
| +8 | u32 GS format |
| +0x0C | palette format |
| +0x10/+0x14 | wrap |
| +0x18/+0x1C | filter (the particle overrides these four) |
| +0x28 | image offset from the header |
| +0x48 | palette |

The data uses 0x42 = GX I8 (32×32 ×110, Gastly's 64×64) and 0x40 = GX I4 (16×16 ×5, Vaporeon's sparkle cross).
`pbrptcl.decode_texture` decodes all GX formats to RGBA, with I formats giving grey with alpha = intensity.

## 10. Worked example: Ponyta ef_fireNeck

- **Root**: loops and emits 20 #1 and 20 #3 emitters per second at the node; pool 41.
- **Each #1**: lives 1.2 s; for 1 s it emits 3..6 particles/s (at least 1 at birth; pool 2).
- **Each flame particle**:
  - lives 0.2 s and starts uniformly on the line (±0.2, ±0.2, ±1.8) in the frame (node × scale (0.5, 0.8, 1)), frozen
    at spawn.
  - flies along local +Y at 5..8 (×0.8 → 4..6.4 world units/s × node scale).
  - half-size 1.2 → 0.24 linear (times the projected frame scale).
  - colour (255,128,0) → (255,0,0); alpha 0 → 1 at 9.9% → 0 at the end.
  - random angle, spin −200..+200 °/s, alpha blended, depth-tested with no z-write.
- **Each #3**: emits glows at 1.5/s (1 at birth, pool 1).
- **Each glow**: lives 0.2 s, half-size 1.5 → 0.59, colour black → orange at 10% → black, additive.

About 100 flames/s and 40 glows/s per node: each #3 makes one glow at birth and a second about 0.67 s later.

## 11. Not proven / open

- Names of draw passes 5/6/8/9/10.
- The meaning of the record tag and of the resource's u16.
- Resource types 1/3 and entry types 2/3/4: classes are known, layouts not decoded (unused).
- That the camera's up vector is always orthonormal.
- The TEV alpha-in, channel and texgen wrappers (decoded by analogy with the proven colour-in).
- Lighting (flag 0x80000000).
- The texture-list frame blend stages.
- `sdr.py` notes XD reads version 0x30002 of this format; not examined here.

## 12. Effect lifecycle on models

All addresses are in PBR `main.dol`. The class is **GSparticle**: vtable 0x80412AD0 with name, destructor 0x801FE644,
update 0x801FE6C4. Its instance fields:

| offset | field |
|---|---|
| +0x104 | pending bits |
| +0x108 / +0x10C / +0x110 | start / stop / kill delay timers |
| +0x114 | previous T |
| +0x120 | velocity |
| +0x130 | node |
| +0x134 | file |
| +0x138 | effect handle |

`python3 pbrptcl.py --actions NNN` prints each kind-7 node's visibility tracks and every action's start/stop lists.

### 12.1 Creation: once, when the model is built
- The model constructor (0x801F9300..) builds node objects by kind (switch table 0x80412A90 for the root, 0x80412A58
  for children in 0x801F6750). **Kind 7 → 0x801FE51C.**
- 0x801FE51C creates the effect handle at once with 0x8020B9F8 (pools allocated, handle +0x148 = 8). It does **not**
  start it. The particle file was relocated and validated when the model file loaded (0x801E7910: node +0x34 offset →
  pointer; node +0x38 = 0x8020B914(file), the pointer that the constructor reads).
- The node's name is never read. Node +0x30 bits go to obj +0x14, but attaching to the parent (0x801F6F00 from
  0x801F6A50) overwrites +0x14 with 7 = full parent inheritance. So the node's world matrix is parent·local, like any
  joint child.

### 12.2 Start / stop: per-action lists, not loops or timers
An action (0x30 bytes in the skeleton's table) has these fields:

| offset | field |
|---|---|
| +0x0C | length |
| +0x1C | start list |
| +0x24 | u16 start count |
| +0x20 | stop list |
| +0x26 | u16 stop count |
| +0x29 | u8 has-animation |

List entries are 8 bytes: f32 delay in seconds, u16 node index, u16 unused.

When are the lists applied?
- **Only** when an action is played: 0x801F997C (set action; 0x801F9D0C..) or 0x801F9EEC (play/blend; 0x801FA1BC..).
  These are the only readers of +0x1C/+0x20 in the DOL.
- The model constructor plays **action 0** at 0x801F9654, which applies its lists even if it has no animation
  (Ponyta's action 0 is tx_wink).
- A transition finishing calls 0x801F997C with r8 = 1, which skips the lists (0x801F9D04).
- An action that loops (time wraps in 0x801FA878 and in the node animations) does **not** re-apply them.

A **start entry** for a kind-7 node:
- If the effect is active (or start-pending) and its root loops (0x8020C3EC: handle active && root flags & 1): only
  pending stop/kill is cancelled, so it keeps running.
- Otherwise a start is set pending with the delay (bit 0, +0x108; bits 1 and 2 cleared).
- After the delay the node update calls 0x8020BC6C (0x801FE7C0..0x801FE810). That **kills the old instance tree**
  (0x8020C1D4), sets handle +0x148 = (old & 0x38) | 5 and re-initialises the root.

So a one-shot root (flags 0x4000) **restarts every time an action listing it is played**. In the data every action
lists every kind-7 node, with delay 0 unless the node has a visibility "on" edge in that action.

A **stop entry** (only if the effect is active or start-pending):
- Looping root: stop is set pending with the delay. 0x8020C360 → 0x8020DF54 then stops emission; existing particles
  finish.
- Otherwise: kill is set pending. 0x8020C1D4 destroys everything at once.

Delays count down by the effect dt (0 while paused) in the node update, not by animation time (0x801FE758..0x801FE7E4).

Results:
- **Fires** (looping roots; every action starts every fire at 0, no stops): they start with the model's first action
  and never stop.
- **Koffing/Weezing ef_ana\*** (109/110, one-shot roots, emit 0.2 s, life 1.2–2.2 s) are puffs restarted on each
  action play at the listed delay, e.g. wait: ef_ana19 at 1.433 s, killed by its stop entry at 1.933 s.
- **Torkoal** (324, all one-shot): ef_rdmge/ef_ldmge start at 3.667 s and are killed at 5.0 s in damage; kime starts
  ef_rl_rts/ef_ll_lts at 2.233 s and ef_shell at 2.167 s; down starts most of them at 1.15–1.48 s and kills four at
  3.983 s. Nodes with no channels (ef_rdmge1, cnst_ldmge) are always visible and puff at the start of every action.

The node's name, flags or channels do not choose the situation; only the per-action lists do. Which action the
battle code plays is outside this module.

### 12.3 Visibility, hiding, pause, scale
- **Node channels.** The ids are those of `sdr.read_channels`, and 0x801F88CC switches on them: 0 translate,
  1 rotate, 2 scale, **3 visibility** (u8 0/1, constant keys). Component 3 sets or clears obj +0x10 bit 0x2
  (0x801F8BD4..0x801F8C2C). It starts set (0x801F67A8 stores 3).
  - Every 109 node has only component 3. Torkoal's ef_rdmge/ef_ldmge also have component 0 (axes 1–3).
  - In the data the visibility "on" edges equal the start-list delays and the "off" edges equal the stops.
- **Draw gate.** Each frame 0x801F8868 sets handle +0x148 bit 0x4 only if the model is shown (model +0xDC bit 0) and
  this node and every ancestor up to one with +0x14 bit 0x400 have visible bit 0x2 (0x801FEB78). The effect is drawn
  only with that bit (0x8020C0E8).
- The **simulation does not check visibility** (0x8020BED0 tests only active and not paused). So a hidden node or model
  keeps emitting and ageing invisibly, and its existing particles are hidden with it. Example: Koffing's ef_ana37 is
  started at 0 in wait but invisible all of wait, so nothing shows.
- **Pause**: model +0xDC bit 0x10, or a node in the chain with +0x10 bit 0x200 (0x801F8804). This sets handle bit 0x2:
  the update is skipped (frozen but still drawn) and the delay timers get dt = 0 (0x801FE6E8).
- **Zero scale** does not stop emission. The handle's scale is clamped to ±1e‑5 (0x8020BF48), and particles whose
  frame has any scale axis under 1e‑5 are not drawn (0x802125EC). World-space particles keep the frame they spawned
  with, so only those born at zero scale disappear.
- No mesh visibility is involved: a kind-7 node has no mesh.

### 12.4 Frame order
Per frame, 0x802059A0 does the following in order:
1. Each model updates (0x80205A28 → 0x801FB3D0: action time, then the node tree through vtable +0x0C).
2. For a GSparticle node: animation, then its world matrix (0x801F8318; 0x801F7298 first brings the parent up to
   date), then children (0x801F84E8).
3. Only then does it start any pending effect and decompose **this frame's** obj +0xD0 matrix into handle
   T/Q/S (+0x114/+0x120/+0x130; 0x801FE840..0x801FEA80). This is done only when the node matrix was dirty this frame
   (obj +0x10 bit 0, sampled at 0x801FE738).
4. All effects are simulated after every model (0x80205A5C → 0x80208E68 → 0x8020BEA4).
5. Drawing comes later, per pass (0x802092FC).

**The root uses the current frame's node matrix.**

### 12.5 What the owner passes
- T/Q/S of the node's world matrix: scale = column lengths, rotation from the unscaled matrix.
- Velocity handle +0x13C = (T − previous T)/dt (0x801FEACC..0x801FEB6C). It is 0 on the start frame because
  previous T is reset at start (0x801FE804), and it is not updated while paused or when dt ≤ 1e‑5.
- Flags +0x148: 0x1 active, 0x2 paused, 0x4 drawn, 0x8 a view filter set at creation. With 0x8 the effect draws only
  when `*(*0x80627A20)` = 2; 0x10 would need 4 (0x8020C130).
- **There is no scale multiplier, speed or time scale.** dt is the global smoothed frame time (§1), not the action's
  playback speed.

### 12.6 Not settled
- How often battle code re-plays an action, e.g. whether idle "wait" is re-played each cycle. The model code never
  re-applies the lists on its own.
- The meaning of view value 2 vs 4.
