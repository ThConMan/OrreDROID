"""A Battle Revolution .sdr Pokémon model, as a Colosseum .pkx, without Blender.

The .sdr is read by sdr.py, turned into the IR of StarsMmd's Blender-Addon-Gamecube-Models (GPL-3.0), and written by
that add-on's compose, serialize and package phases, which need no Blender. What its PBR prep script does in Blender is
done here on the IR instead: units to a tenth, at most four bone weights a vertex in steps of 0.1, textures scaled
down where a model's are over its budget (texture_plan), PBR's actions to the 17 animation slots and its bones to the body map, by the same name lists.

The skeleton rests in its bind pose (each joint at the inverse of its inverse bind matrix, other nodes where their
transform puts them under it), so the mesh's vertices, which are in bind space, are its rest positions as they are.
Animations are sampled at the game's 30 frames a second from PBR's curves (Hermite, its keys' slopes), each node's
local matrix made as PBR makes it (a joint: translate, joint orient, rotate, scale; another node: Maya's pivots), taken
apart into HSD's translate, rotate (Rz Ry Rx) and scale, and thinned to the keys a straight line between can't stand
in for.
"""
import copy
import math
import os
import sys

import mat4

ADDON = os.environ.get('GAMECUBE_ADDON') or os.path.join(os.path.dirname(os.path.abspath(__file__)), 'addon')
sys.path.insert(0, ADDON)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'stubs'))
import sitecustomize  # noqa: E402,F401  stand-ins for Blender's modules, for the add-on's package imports
import fast_addon                                                                         # noqa: E402
fast_addon.install()   # bulk DAT writes, precompiled packers, slice analyze_pixels, fast CMPR decode

from shared.IR.scene import IRScene                                                       # noqa: E402
from shared.IR.skeleton import IRModel, IRBone                                            # noqa: E402
from shared.IR.geometry import IRMesh, IRUVLayer, IRBoneWeights                           # noqa: E402
from shared.IR.material import IRMaterial, IRTextureLayer, IRImage, FragmentBlending      # noqa: E402
from shared.IR.animation import IRKeyframe, IRBoneTrack, IRBoneAnimationSet, IRMaterialTrack, IRTextureUVTrack  # noqa: E402
from shared.IR.enums import (SkinType, ScaleInheritance, Interpolation, CoordType, WrapMode, LayerBlendMode,  # noqa: E402
                             LightmapChannel, ColorSource, LightingModel, OutputBlendEffect, BlendFactor,
                             CombinerInputSource, CombinerOp, CombinerBias, CombinerScale)
from shared.IR.material import GXTextureFormat                                           # noqa: E402
from shared.IR.material import ColorCombiner, CombinerStage, CombinerInput               # noqa: E402
from shared.gx_texture import decode_texture                                              # noqa: E402
from shared.helpers.pkx_header import PKXHeader, AnimMetadataEntry, SubAnim, BODY_MAP_KEYS  # noqa: E402
from shared.helpers.logger import StubLogger                                              # noqa: E402
from shared.Constants.hsd import JOBJ_XLU, JOBJ_ROOT_XLU, JOBJ_BILLBOARD, JOBJ_VBILLBOARD, JOBJ_PBILLBOARD  # noqa: E402
from exporter.phases.plan.helpers.scene import refine_bone_flags                          # noqa: E402
from exporter.phases.compose.compose import compose_scene                                 # noqa: E402
import exporter.phases.compose.compose as compose_phase                                    # noqa: E402
import exporter.phases.compose.helpers.materials as compose_materials                      # noqa: E402
import exporter.phases.compose.helpers.animations as compose_animations                    # noqa: E402
from shared.Nodes.Classes.Animation.Animation import Animation                            # noqa: E402
from shared.Nodes.Classes.Animation.Frame import Frame                                    # noqa: E402
from exporter.phases.serialize.serialize import serialize                                 # noqa: E402
from exporter.phases.package.package import package_output                                # noqa: E402

import boundbox                                                                           # noqa: E402
import particles                                                                          # noqa: E402
import pbrfx                                                                              # noqa: E402
import textures                                                                           # noqa: E402
import shared.texture_encoder                                                             # noqa: E402
import sdr as sdr_format                                                                  # noqa: E402

boundbox.install(compose_phase)   # the same boxes, much faster
textures.install(shared.texture_encoder)   # a CMPR encoder without its stray texels (textures.py)


def _pixel_engine(fragment_blending, build=compose_materials._build_pixel_engine):
    """The add-on's PE desc, with the flags the IR has no field for: its 0 turns off the colour update and the depth
    test, and the game takes them as they are (HSD_SetupPEMode). The PE descs this makes (material_of) are a
    cut-out's: colour update, depth test and update, depth after texturing (flag 0x08 clear) so the alpha test
    decides it; and an additive one's (its destination factor ONE): the same without the depth update, as a
    see-through material has none (_render_mode)."""
    pe = build(fragment_blending)
    if pe is not None:
        pe.flags = 0x01 | 0x10 | (0 if additive(fragment_blending) else 0x20)
    return pe


def additive(fragment_blending):
    return fragment_blending is not None and fragment_blending.dest_factor == BlendFactor.ONE


compose_materials._build_pixel_engine = _pixel_engine


RENDER_NO_ZUPDATE = 1 << 29   # HSD's render mode bit


def _render_mode(ir_mat, build=compose_materials._build_render_mode):
    """The add-on's render mode, without depth updates where the material's own alpha is under 1 (material_of), as
    Colosseum's own Venomoth's eyes, Flygon's lenses and Vibrava's wings have it (0x60000000): Venomoth's see-through
    eye shells, drawn before the pupils inside them, hid them by their depth."""
    mode = build(ir_mat)
    if no_depth_update(ir_mat):
        mode |= RENDER_NO_ZUPDATE
    return mode


def no_depth_update(ir_mat):
    """A see-through material drawn without updating the depth: its own alpha under 1, added (_pixel_engine), or one
    that casts no shadow (material_of's shadow)."""
    return ir_mat.is_translucent and (ir_mat.alpha < 1.0 or additive(ir_mat.fragment_blending)
                                      or getattr(ir_mat, 'casts_no_shadow', False))


def xlu_flags(bones, meshes):
    """The game draws a material without depth updates (RENDER_XLU | RENDER_NO_ZUPDATE) in the joints' XLU pass
    alone (HSD_DObjLoadDesc puts it in the DObj's XLU bits; HSD_JObjDispDObj draws a DObj in the passes its joint's
    flags have, and HSD_JObjDispAll goes down to a joint by its ancestors' ROOT bits). refine_bone_flags gives a
    joint with a see-through mesh TEXEDGE, the pass of one that updates the depth, and never XLU: Cresselia's rings,
    Manaphy's discs, Venomoth's eyes and the other parts with their own alpha were drawn in the Pokédex and never
    in a battle."""
    for m in meshes:
        if m.material is not None and no_depth_update(m.material):
            i = m.parent_bone_index
            bones[i].flags |= JOBJ_XLU
            while bones[i].parent_index is not None:
                i = bones[i].parent_index
                bones[i].flags |= JOBJ_ROOT_XLU


# A mesh PBR turns to the camera (sdr.read_billboard) as HSD's billboard joints: HSD_JObjMakePositionMtx draws the
# joint's own meshes with mkBillBoardMtx's matrix, its position and scale with its Z toward the viewer, as PBR's
# 'facing' (the camera's turn); 'upright' turns about the joint's Y toward where the camera is (PBR's own axis isn't in
# the file: a variable it sets as it runs). The mesh's node is a joint of its own, so nothing else turns with it. They
# kept the turn they were made in: Jumpluff's cotton puffs were flat cards, edge on from the side, with the white
# spheres behind them showing as disco balls.
BILLBOARDS = {'facing': JOBJ_BILLBOARD, 'upright': JOBJ_VBILLBOARD | JOBJ_PBILLBOARD}


def billboard_flags(bones, nodes, position):
    for n in nodes.values():
        if n.mesh and n.mesh.get('billboard'):
            bones[position[n.index]].flags |= BILLBOARDS[n.mesh['billboard']]


compose_materials._build_render_mode = _render_mode


def _anim_set(anim_set, joints, bones, logger, build=compose_animations._compose_anim_set):
    """The add-on's animation joints for a set, with its particle keys (particles.py: an IRBoneAnimationSet's
    particle_keys, {bone index: [(frame, value)]}) as a FObj of type 0x28 on each bone's animation, after its own."""
    root = build(anim_set, joints, bones, logger)
    wanted = getattr(anim_set, 'particle_keys', None)
    if root is None or not wanted:
        return root
    in_order = []   # the bones are parents first, depth first, as the tree's child-then-next walk visits them

    def visit(aj):
        while aj is not None:
            in_order.append(aj)
            visit(aj.child)
            aj = aj.next
    visit(root)
    end = max((t.end_frame for t in anim_set.tracks), default=0.0)
    for bone, keys in sorted(wanted.items()):
        aj = in_order[bone]
        if aj.animation is None:
            aj.animation = Animation(address=None, blender_obj=None)
            aj.animation.flags = compose_animations.AOBJ_ANIM_LOOP if anim_set.loop else 0
            aj.animation.end_frame = float(end)
            aj.animation.frame = None
            aj.animation.joint = None
        frame = Frame(address=None, blender_obj=None)
        frame.next = None
        frame.start_frame, frame.raw_ad = particles.encode(keys)
        frame.type, frame.frac_value, frame.frac_slope, frame.ad = particles.PTCL, 0, 0, 0
        frame.data_length = len(frame.raw_ad)
        last = aj.animation.frame
        if last is None:
            aj.animation.frame = frame
        else:
            while last.next is not None:
                last = last.next
            last.next = frame
    return root


compose_animations._compose_anim_set = _anim_set

UNIT = 0.1          # PBR's units to the IR's metres (GameCube units are metres x 10: PBR's units are those)
FPS = 30            # HSD animations advance 30 frames a second
USUAL_DIFFUSE = 0.8   # the diffuse of most PBR materials (3,134 of the 3,645 lit textured ones): drawn as white
USUAL_AMBIENT = 0.5   # the ambient of most PBR materials (6,764): a textured part's least, times its diffuse
TOLERANCE = {'location': 0.0005, 'rotation': 0.003, 'scale': 0.003, 'uv': 0.0005}

# Which bone each body map slot names. The lists are the PBR prep script's (StarsMmd, scripts/prepare_pbr_for_pkx_export.py),
# with PBR's own effect points (ef_*) put in before a bone that would be at the feet. PBR's center is the model's root
# mover, on the ground under the body, so a "chest" that fell back to it had the battle camera aiming at the ground when
# a move hit the Pokemon: the camera looks at the chest slot's joint (wazaSequenceCamera). ef_damage is where PBR puts a
# hit; in its models it sits where Colosseum's own chest joints do, about half to two thirds of the way up.
# The center slot is the body's middle too (retail XD's Horsea: a joint 5.4 up a 7.3-high skeleton; Fearow's at its
# chest), and cameras and effects aim at it: XD's Relic Stone purification looks at it (wzx_hiduki_look_f, part 14)
# for the whole time the purified Pokemon stands there. It took PBR's center, or failing that its origin, both on the
# ground under the body, so the camera looked at the ground with the Pokemon at the top of the picture, a floating one
# (Horsea) out of it. It takes ef_damage first, then a body bone: measured against XD's own models of 340 of the
# Pokemon (their idle pose), its joint is a median 8% of the model's height from theirs (the old list's: 35%).
BODY_MAP_PRIORITY = {
    "origin": ["origin", "center"],
    "mouth": ["mouth", "jaw", "head", "ef_mouth", "neck", "chest", "origin"],
    "chest": ["chest", "spine", "ef_damage", "center", "hips", "origin"],
    "tail": ["tail", "tail9", "tail8", "tail7", "tail6", "tail5", "tail4", "tail3", "tail2", "tail1", "origin"],
    "eye_left": ["eye_left", "left_eye", "head", "ef_leye", "origin"],
    "eye_right": ["eye_right", "right_eye", "head", "ef_reye", "origin"],
    "hand_left": ["left_hand", "left_fore", "left_arm", "left_foot", "left_calf", "left_leg", "ef_lhand", "ef_lfhand",
                  "origin"],
    "hand_right": ["right_hand", "right_fore", "right_arm", "right_foot", "right_calf", "right_leg", "ef_rhand",
                   "ef_rfhand", "origin"],
    "additional_1": ["origin"], "additional_2": ["origin"], "additional_3": ["origin"], "additional_4": ["origin"],
    "foot_left": ["left_foot", "left_calf", "left_leg", "left_hand", "left_fore", "left_arm", "ef_lffoot", "ef_lfoot",
                  "ef_lrfoot", "origin"],
    "foot_right": ["right_foot", "right_calf", "right_leg", "right_hand", "right_fore", "right_arm", "ef_rffoot",
                   "ef_rfoot", "ef_rrfoot", "origin"],
    "center": ["ef_damage", "hips", "spine", "chest", "ef_hip", "center", "origin"],
    "additional_5": ["origin"],
}
IDLE = ["wait", "wait_a"]
SPECIAL = ["kime", "kime_a", "punch", "kick", "wait", "wait_a"]
PHYSICAL = ["punch", "punch_a", "kick", "kick_a", "tackle", "tackle_a", "kime", "kime_a", "wait", "wait_a"]
# Colosseum's physical moves pick a slot by what they strike with, and its own models fill the slots to match (as
# seen in battle with the disc's Charizard, Snorlax and Machop): slot 2 the body or head
# (Tackle, Headbutt, Body Slam, Bite, Crunch, Steel Wing), and 5 most often the same; slot 3 the arms (Scratch, Slash,
# Wing Attack, Metal Claw, Dragon Claw and the punches), and 7 most often the same; slot 4 the legs (Double Kick, Mega
# Kick). So each takes Battle Revolution's action for that first: a tackle, a punch or a scratch (hikkaku, binta:
# a slap), a kick. All of them took PHYSICAL's first, so a Pokemon with a kick and no punch, as Charizard, kicked for
# all of them, Slash and Wing Attack too.
BODY = ["tackle", "tackle_a", "tackle_phy"] + PHYSICAL
ARMS = ["punch", "punch_a", "punch_phy", "hikkaku", "binta", "oufukubinta"] + PHYSICAL
LEGS = ["kick", "kick_a"] + PHYSICAL
# Seven PBR models (Luxio, Shellos, Riolu, Hippopotas, Tangrowth, Glaceon, Gallade) spell their hit reaction "damege"
DAMAGE = ["damage", "damege", "damage_a", "wait", "wait_a"]
FAINT = ["down", "down_a", "damage", "damege", "damage_a", "wait", "wait_a"]
# The eye animations the game plays by themselves (pkx header 0x18, 0x1C, 0x20: falling asleep, waking, a blink when
# idle), PBR's texture-only actions. Torterra spells its waking "tx_weakup".
EYES = [["tx_sleep"], ["tx_wakeup", "tx_weakup"], ["tx_wink"]]
# Colosseum's 17 slots: type (2 loop, 3 hit reaction, 4 action, 5 compound) and the action lists of its sub-animations.
SLOTS = [(2, [IDLE]), (4, [SPECIAL]), (4, [BODY]), (4, [ARMS]), (4, [LEGS]), (4, [BODY]), (4, [SPECIAL]),
         (4, [ARMS]), (3, [DAMAGE]), (5, [DAMAGE, FAINT]), (3, [FAINT]), (2, None), (4, [SPECIAL]), (4, [SPECIAL]),
         (4, None), (4, [PHYSICAL]), (2, None)]


# ---- matrices (column vectors, as HSD's) ----

translation, scaling, euler = mat4.translation, mat4.scaling, mat4.euler


def take_apart(m, near=None):
    """Translate, Euler XYZ (Rz Ry Rx) and scale of a matrix; near, a previous Euler to stay close to."""
    t = [m[0][3], m[1][3], m[2][3]]
    s = mat4.column_lengths(m)
    r = [[m[i][j] / (s[j] if s[j] > 1e-12 else 1.0) for j in range(3)] for i in range(3)]
    if mat4.det3(r) < 0:
        s[0] = -s[0]
        for i in range(3):
            r[i][0] = -r[i][0]
    sy = -r[2][0]
    if abs(sy) < 0.999999:
        a = (math.atan2(r[2][1], r[2][2]), math.asin(max(-1.0, min(1.0, sy))), math.atan2(r[1][0], r[0][0]))
        b = (a[0] + math.pi, math.pi - a[1], a[2] + math.pi)   # the same rotation, the other way round
        choices = [a, b]
    else:
        choices = [(math.atan2(-r[1][2], r[1][1]), math.copysign(math.pi / 2, sy), 0.0)]
    if near is None:
        e = choices[0]
    else:
        def closest(angles):
            return tuple(x + 2 * math.pi * round((p - x) / (2 * math.pi)) for x, p in zip(angles, near))
        choices = [closest(c) for c in choices]
        e = min(choices, key=lambda c: sum((x - p) ** 2 for x, p in zip(c, near)))
    return t, e, s


def compensates_scale(node):
    """Maya's segment scale compensate, which PBR's joints have (its flags as bgsamm's importer reads them): the joint
    takes its parent joint's scale for where it sits, not for its own size. In the game every joint passes its scale
    down, so the animation divides each such joint's scale by its parent's."""
    return node.kind == 2 and node.parent is not None and node.parent.kind == 2 and (node.flags >> 3) & 1 and node.bone_flags & 8


def node_local(node, t, r, s, precomputed):
    if node.kind == 2:
        return mat4.mul(translation(t), euler(node.orient), euler(r), scaling(s))
    if node.pivots:
        p = node.pivots
        sp, st, rp = p[0:3], p[3:6], p[6:9]
        if precomputed:
            t1, t2, t3 = sp, st, rp
        else:
            rt = p[9:12]
            t1 = [-x for x in sp]
            t2 = [a + b - c for a, b, c in zip(sp, st, rp)]
            t3 = [a + b for a, b in zip(rp, rt)]
        return mat4.mul(translation(t), translation(t3), euler(r), translation(t2), scaling(s), translation(t1))
    return mat4.mul(translation(t), euler(r), scaling(s))


def to_units(m):
    m = [row[:] for row in m]
    for i in range(3):
        m[i][3] *= UNIT
    return m


def as_list(m):
    return [[float(x) for x in row] for row in m]


# ---- animation curves ----

def evaluate(keys, time):
    """A channel at a time: Hermite between keys, with each key's slopes over its segment."""
    if time <= keys[0][0]:
        return keys[0][1]
    for (t0, v0, _, r0, kind), (t1, v1, l1, _, _) in zip(keys, keys[1:]):
        if time <= t1:
            if kind == 'constant' or t1 <= t0:
                return v0
            u = (time - t0) / (t1 - t0)
            if kind == 'linear':
                return v0 + (v1 - v0) * u
            u2, u3 = u * u, u * u * u
            return (2 * u3 - 3 * u2 + 1) * v0 + (u3 - 2 * u2 + u) * r0 + (-2 * u3 + 3 * u2) * v1 + (u3 - u2) * l1
    return keys[-1][1]


def evaluate_frames(keys, frames, fps=FPS):
    """Evaluate a channel at f / fps for f in range(frames) in O(frames + keys)."""
    nk = len(keys)
    if nk == 1:
        return [keys[0][1]] * frames
    t_first = keys[0][0]
    v_first = keys[0][1]
    t_last = keys[-1][0]
    v_last = keys[-1][1]
    out = [0.0] * frames
    idx = 0
    k0 = keys[0]
    k1 = keys[1]
    t0, v0, _, r0, kind = k0
    t1, v1, l1, _, _ = k1
    inv_dt = (1.0 / (t1 - t0)) if t1 > t0 else 0.0
    inv_fps = 1.0 / fps
    for f in range(frames):
        tm = f * inv_fps
        if tm <= t_first:
            out[f] = v_first
            continue
        if tm >= t_last:
            if tm == t_last:
                # Match evaluate(): if the final segment ends at tm, use segment end (which equals v_last unless constant)
                pass
            else:
                out[f] = v_last
                continue
        while tm > t1 and idx + 2 < nk:
            idx += 1
            k0 = k1
            k1 = keys[idx + 1]
            t0, v0, _, r0, kind = k0
            t1, v1, l1, _, _ = k1
            inv_dt = (1.0 / (t1 - t0)) if t1 > t0 else 0.0
        if tm <= t1:
            if kind == 'constant' or t1 <= t0:
                out[f] = v0
            else:
                u = (tm - t0) * inv_dt
                if kind == 'linear':
                    out[f] = v0 + (v1 - v0) * u
                else:
                    u2 = u * u
                    u3 = u2 * u
                    out[f] = (2.0 * u3 - 3.0 * u2 + 1.0) * v0 + (u3 - 2.0 * u2 + u) * r0 + (-2.0 * u3 + 3.0 * u2) * v1 + (u3 - u2) * l1
        else:
            out[f] = v_last
    return out


def thin(values, tolerance):
    """Frames to key so that straight lines between them stay within tolerance of every frame's value."""
    n = len(values)
    if n <= 2:
        return list(range(n))
    keep = [0]
    start = 0
    while start < n - 1:
        end = start + 1
        v_start = values[start]
        while end + 1 < n:
            nxt = end + 1
            slope = (values[nxt] - v_start) / (nxt - start)
            ok = True
            for i in range(start + 1, nxt):
                diff = v_start + slope * (i - start) - values[i]
                if diff > tolerance or diff < -tolerance:
                    ok = False
                    break
            if not ok:
                break
            end = nxt
        keep.append(end)
        start = end
    return keep


def channel_keys(values, tolerance, rest, needed=False):
    """A channel's keys, or none for one that holds its rest value throughout and isn't needed (another action of the
    model moves it). The game reads a channel of one key as nothing at all (a scale of zero, the whole model gone), so
    one that holds still gets two."""
    if max(values) - min(values) <= tolerance:
        if abs(values[0] - rest) <= tolerance and not needed:
            return []
        return [IRKeyframe(frame=0.0, value=float(values[0]), interpolation=Interpolation.LINEAR),
                IRKeyframe(frame=float(len(values) - 1), value=float(values[0]), interpolation=Interpolation.LINEAR)]
    return [IRKeyframe(frame=float(f), value=float(values[f]), interpolation=Interpolation.LINEAR) for f in thin(values, tolerance)]


# ---- the model ----

def pick(names, candidates):
    """The first candidate the model has a bone for, in any case and with no Maya namespace (Froslass's are all
    "yukimenoko2:...")."""
    lower = {}
    for n in names:
        lower[n.rsplit(':', 1)[-1].lower()] = n
    for c in candidates:
        if c.lower() in lower:
            return lower[c.lower()]
    return None


ALPHA_KIND = {}   # (image name, id): 'opaque', 'cut' or 'blend', as image_of finds its alpha
KEEP_RGB565 = 128 * 128   # the most texels an RGB565 image stays RGB565 with (image_of)


def image_of(texture, name, image_id, plan, swap=None, solid=False, scale=None, decal=False):
    gx = texture['gx_format']
    palette = None
    if gx in (8, 9, 10) and texture['palette']:
        palette = type('Palette', (), {'raw_data': texture['palette'], 'format': texture['palette_format']})()
    rgba = decode_texture(texture['data'], texture['width'], texture['height'], gx, palette)
    if rgba is None:
        raise ValueError('texture %s: format 0x%x can\'t be read' % (name, texture['format']))
    w, h = texture['width'], texture['height']
    px = bytes(rgba)
    if swap and swap != (0, 1, 2, 3):
        # the material's TEV colour swap, which HSD's materials haven't, made the texture's own: each texel's R, G, B
        # and A read from the channels the swap names (a shiny model's colours: material_of)
        out = bytearray(len(px))
        out[0::4] = px[swap[0]::4]
        out[1::4] = px[swap[1]::4]
        out[2::4] = px[swap[2]::4]
        out[3::4] = px[swap[3]::4]
        px = bytes(out)
    if solid:
        # an I8 texture on a material PBR draws solid (material_of): I8's alpha is only its grey again, so its dark
        # texels were see-through or cut away. Omanyte's pupils showed what was behind them, and the black of
        # Tentacool, Kabuto and Beldum wasn't drawn at all
        out = bytearray(px)
        out[3::4] = b'\xff' * (len(px) // 4)
        px = bytes(out)
    if scale is not None:
        # a glint added to the colour (material_of), times the material's reflection factor; or an emission's mask,
        # times its colour (one factor for each of R, G, B)
        scales = scale if isinstance(scale, tuple) else (scale,) * 3
        out = bytearray(px)
        for k in range(3):
            sk = scales[k]
            out[k::4] = px[k::4].translate(bytes(int(v * sk + 0.5) for v in range(256)))
        px = bytes(out)
    decal_cut = False
    if decal and gx == 14:
        # a decal (laid over the layers before by its alpha) from a CMPR image: its clear texels are black, and where
        # the decal is magnified, filtering blends that black into its edge, a grey line all round it, as a frame round
        # each of Castform's pupils (their decal is a white square with the pupil in it). Its clear texels take the
        # colours next to them instead, kept by RGB5A3 (CMPR keeps none under a clear texel)
        px = bleed(px, w, h)
        decal_cut = True
    alpha = px[3::4]
    if alpha.count(255) == len(alpha):
        kind = 'opaque'
    else:
        see_through = sum(1 for a in alpha if a < 240)
        # How its alpha is used (material_of): none, cut out (fully clear or not), or blended (partly clear, as wings)
        kind = 'opaque' if not see_through else 'blend' if sum(1 for a in alpha if 16 <= a < 240) > len(alpha) // 100 else 'cut'
    ALPHA_KIND[name, image_id] = kind
    # Halved, averaging 2x2 blocks, as many times as the model's texture budget says (texture_plan)
    for _ in range(plan.get(id(texture), 0)):
        px, w, h = textures.shrink(px, w, h), w // 2, h // 2
    # The format keeps what the alpha is. The add-on's own choice is CMPR, or I8 for a grey image with alpha, but CMPR
    # keeps one bit of alpha (texels under 128 clear, the rest solid) and I8 none (the game reads I8 as I, I, I, I):
    # Combee's wings (grey 240, alpha up to 96) were a solid grey sheet and Yanmega's (alpha up to 192, mostly under
    # 128) nearly all gone. Partly clear images are RGB5A3 (IA8 when grey), and a grey one with clear parts IA8.
    # (An I8 one whose alpha is its grey, as Spiritomb's gas, stays I8: that's what I8 is.)
    # An opaque RGB565 image up to 128x128 stays RGB565, as exact as the disc's: CMPR's 4x4 blocks of two colours
    # are a big part of a small image, and the Battle Revolution models of #1-386 are mostly small RGB565 images
    # (Tyranitar's belly, 32x64, had blocks and stray lines through its stripes). Bigger ones are CMPR, as they took
    # 4 bits a texel when texture_plan's budget was set. A solid I8 one stays I8.
    fmt = GXTextureFormat.CMPR if gx == 14 else GXTextureFormat.AUTO
    if decal_cut and kind != 'opaque':
        fmt = GXTextureFormat.RGB5A3
    if gx != 14:
        grey, alpha = px[0::4] == px[1::4] == px[2::4], px[3::4]
        if grey and alpha.count(255) != len(alpha) and alpha != px[0::4]:
            fmt = GXTextureFormat.IA8
        elif kind == 'blend' and not grey:
            fmt = GXTextureFormat.RGB5A3
        elif kind == 'opaque' and gx == 4 and w * h <= KEEP_RGB565:
            fmt = GXTextureFormat.RGB565
        elif kind == 'opaque' and gx in (0, 1) and grey:
            fmt = GXTextureFormat.I8
    # decode_texture's rows are bottom to top already, as the IR has them
    return IRImage(name=name, width=w, height=h, pixels=px, image_id=image_id, palette_id=0, gx_format_override=fmt)


GLINT = 40   # a reflection map darker than this on average (of 255) is a glint: mostly black, a highlight or two


def brightness(texture):
    """A texture's mean red, 0-255 (material_of's glints; reflection maps are small)."""
    palette = None
    if texture['gx_format'] in (8, 9, 10) and texture['palette']:
        palette = type('Palette', (), {'raw_data': texture['palette'], 'format': texture['palette_format']})()
    px = decode_texture(texture['data'], texture['width'], texture['height'], texture['gx_format'], palette)
    return sum(px[0::4]) / max(1, len(px) // 4) if px is not None else 255


def placed(scale_u, scale_v, offset_u, offset_v, mirror_t=False):
    """A texture PBR reads at UV x scale + offset (sdr's 'placements', V down as GX's) as the IR layer's scale and
    translation. The game reads a texture at (UV - translation) x repeat / scale (MakeTextureMtx), the add-on writes
    the IR's scale as it is, its U translation as it is and its V translation as 1 - scale - V: so the scale is
    1 / PBR's and the translation -offset / scale, V's 1 - 1 / scale + offset / scale. mirror_t: for an animation's
    V, which the add-on writes without taking away the extra the game adds when the texture mirrors in T (a layer's
    own translation has it taken away)."""
    scale_u, scale_v = scale_u or 1.0, scale_v or 1.0
    out = (1.0 / scale_u, 1.0 / scale_v, -offset_u / scale_u,
           1.0 - 1.0 / scale_v + offset_v / scale_v + (1.0 / scale_v if mirror_t else 0.0))
    return tuple(v + 0.0 for v in out)   # no -0.0: a texture that isn't moved is written as before


def first_block(material):
    """The coordinate block of a material's first texture: its first TEV stage's, or the first."""
    stages = material.get('stages') or []
    return stages[0][2] if stages and stages[0][2] < 4 else 0


def decals(material):
    """A material's textures laid over its first by their alpha, as (texture, UV set, coordinate block): PBR's TEV
    stages of kind 1, each naming its texture and the coordinate block that says which of the mesh's UV sets it takes.
    Bonsly's face is two: its eyes (an atlas of five, on the body's second UV set) and its mouth (the third) over the
    body's colour. Other kinds of later stage are left out: Combee's wings' second (kind 0x0A) is the first's image
    again."""
    out = []
    for kind, tex, coord in material.get('stages', [])[1:]:
        texture = material['textures'][tex] if tex < 4 else None
        gen = material['texgens'][coord] if coord < 4 else None
        if kind == 1 and texture and gen and gen[1] >= 4:
            out.append((texture, gen[1] - 4, coord))
    return out


def image(texture, name, images, plan, swap=None, solid=False, scale=None, decal=False):
    key = (id(texture), swap, solid, scale, decal)
    if key not in images:
        images[key] = image_of(texture, name, 0x7000 + len(images), plan, swap, solid, scale, decal)
    return images[key]


def bleed(px, w, h):
    """The texels' colours, with every clear one (alpha under 128) given its nearest solid neighbour's, spreading out a
    texel at a time until all have one (texture filtering reads a clear texel's colour where it meets a solid one)."""
    px = bytearray(px)
    solid = [px[i * 4 + 3] >= 128 for i in range(w * h)]
    if all(solid) or not any(solid):
        return bytes(px)
    while not all(solid):
        grown = []
        for i in range(w * h):
            if solid[i]:
                continue
            x, y = i % w, i // w
            near = [j for j in (i - 1 if x else -1, i + 1 if x < w - 1 else -1, i - w if y else -1, i + w if y < h - 1 else -1)
                    if j >= 0 and solid[j]]
            if near:
                grown.append((i, [sum(px[j * 4 + c] for j in near) // len(near) for c in range(3)]))
        if not grown:
            break
        for i, rgb in grown:
            px[i * 4:i * 4 + 3] = bytes(rgb)
            solid[i] = True
    return bytes(px)


TEXTURE_BUDGET = 512 << 10   # the most a model's textures take, in bytes (texture_plan)


def texture_bytes(texture, w, h):
    """About what a texture takes at w x h in the format image_of gives it."""
    fmt = texture['format']
    bits = 8 if fmt in (0x41, 0x42) else 16 if fmt in (0x43, 0x45, 0x90) or (fmt == 0x44 and w * h <= KEEP_RGB565) else 4
    return w * h * bits // 8


def texture_plan(model, budget):
    """How many times to halve each of a model's textures (by id): none, unless they'd take more than the budget, then
    the biggest halved until they don't. No model's textures take more than half what the largest took when every
    texture was halved to 256 texels on its longer side (992 KB), and 442 of the 493 keep every texture at its own
    size: halved, Jigglypuff's eyes had a ring of grey dashes that no CMPR block can leave out (pink skin, a white
    ring, its outline and teal in one 4x4 block), and Gengar's were grainy smudges. CMPR textures at their own size
    are written again nearly as the disc has them."""
    sizes = {id(t): [t, t['width'], t['height'], 0] for t in model['textures']}
    while sum(texture_bytes(t, w, h) for t, w, h, _ in sizes.values()) > budget:
        big = max(sizes.values(), key=lambda e: texture_bytes(e[0], e[1], e[2]))
        if big[1] < 8 or big[2] < 8:
            break
        big[1], big[2], big[3] = big[1] // 2, big[2] // 2, big[3] + 1
    return {k: e[3] for k, e in sizes.items()}


def material_of(material, images, plan, hideable=False, onto=False, blended=False, usual=USUAL_DIFFUSE, shadow=True):
    """hideable: its mesh is shown and hidden by the animations (visibility_tracks), by its alpha, which only a
    translucent material is drawn with. onto: its part is added onto what's behind it (sdr.read_additive). shadow:
    PBR casts the mesh's shadow (sdr's mesh 'shadow', its flag 0x0800)."""
    # Its reflection (sdr's 'reflection': a sphere map, blended in after the lighting) isn't its texture: a material
    # whose only texture is the reflection (Anorith's eyes, Magnemite, Steelix, Registeel) is its colour, lit, with
    # the reflection over it. Its texture was read by the mesh's UVs, and Anorith's eyes were the reflection's
    # white with no pupils
    reflection = material.get('reflection')
    texture = material['texture'] if reflection != 0 else None
    layers = []
    alpha = 'opaque'
    wrap = [WrapMode.CLAMP, WrapMode.REPEAT, WrapMode.MIRROR]
    diffuse, ambient, lighting = (1.0, 1.0, 1.0, 1.0), (0.5, 0.5, 0.5, 1.0), LightingModel.LIT
    flags = material.get('flags', 1)
    # Flag 0x02 adds the emission after the lighting, through a texture of its own where the material names one
    # (sdr's 'glow'), and that texture is a mask: black but for what glows. Dusknoir's is its yellow stripes and eye,
    # Kyogre's its lines, Lumineon's its patterns, Luxray's its eyes. That's a layer of its own (below), on the lit
    # texture. The emission alone, or through the material's own texture, is the colour it shows.
    emission = material['emission'][:3] if flags & 2 else (0.0, 0.0, 0.0)
    glow = glow_texture(material) if any(emission) else None
    emits = any(emission) and glow is None
    # The material's own colours. Flag 0x01 lights it (ambient + diffuse, as HSD's; unlit, its ambient is its colour); an emission that shows
    # everywhere, which HSD hasn't, draws it unlit in the colour it shows, its texture times that: Spiritomb's gas
    # (texture grey, emission purple) and swirl, Dusknoir's eyes (no texture, emission yellow and red), the eyes many
    # models light fully (emission white). Infernape's fire is unlit, its ambient red and yellow. They were all white,
    # or shaded as the body. A lit one that adds nothing, or adds through a mask, stays lit: Infernape's,
    # Electivire's, Heatran's and Cresselia's bodies (flag 0x02, emission black), Dusknoir's and Kyogre's (a mask)
    # were drawn unlit, flat in their textures' colours.
    # A lit textured material is its texture times its colours, as PBR draws it: most are diffuse 0.8 (3,134 of them),
    # some 0.7 or 1.0. They were left white, and so were drawn brighter than the untextured parts beside them, which
    # had their own colours: Natu's eyes are on patches of its body's green (texture 120,228,0 times 0.8, against a body
    # of 101,184,0), which stood out as brighter squares. A shiny model's colours are its own (Absol's horn and claws
    # gold).
    # PBR's usual diffuse, 0.8, is the white of the game's lights: Colosseum's and XD's lights, and the Pokédex's, are
    # set for the game's own models, and a model drawn at 0.8 of its textures was a fifth darker than before and than
    # the disc's model of the same Pokémon (Squirtle 0.65 of Colosseum's). Each diffuse is over 0.8, so parts keep
    # their brightness against each other and a usual textured part is its texture, as it was while left white. A
    # model PBR made darker all over is over its own usual diffuse instead (usual_diffuse: the Beldum line's 0.5).
    if (flags & 2 and not (flags & 1 and texture and not emits)) or not texture or flags & 1:
        if flags & 1 and not emits:
            diffuse = tuple(min(255, round(c / usual * 255)) / 255 for c in material['diffuse'][:3]) + (1.0,)
            ambient = material['ambient'][:3] + (1.0,)
            # A textured part's ambient is at least half its diffuse, as it was while left white (0.5) and as PBR's
            # usual one is (6,764 materials). Darkrai's body is ambient 0, Giratina's 0 and 0.2, Dialga's and Palkia's
            # 0.2, Groudon's 0.3: PBR's lights fill in their shaded sides, and the game's light only one side, so
            # Darkrai was black but for where the light fell. A brighter ambient stays, and a shiny's tint goes with
            # its diffuse.
            if texture:
                ambient = tuple(max(a, d * USUAL_AMBIENT) for a, d in zip(ambient[:3], diffuse[:3])) + (1.0,)
        else:
            base = material['diffuse'] if flags & 1 else material['ambient']
            add = emission if emits else (0.0, 0.0, 0.0)
            diffuse, lighting = tuple(min(1.0, b + g) for b, g in zip(base[:3], add)) + (1.0,), LightingModel.UNLIT
    swap = material.get('swap')
    tint = diffuse[:3] != (1.0, 1.0, 1.0)   # the texture times the colour (MIX would draw the texture in its place)
    if texture:
        # PBR draws a material solid unless its flags lack 0x40: its see-through effects (Gastly's gas, Chinchou's light,
        # Torkoal's smoke) are 0x81 and 0x82, the rest 0xE9, 0xED and the like. An I8 texture's alpha is its grey, so
        # on a solid material it's no alpha at all (image_of). The other formats' alpha is the artist's own: Combee's
        # and Beautifly's wings are RGB5A3 on 0xE9 materials, and see-through. One that adds its emission (0x02) is a
        # glow whose grey is how much it shows: Spiritomb's face (0xEA), drawn solid, was a square over its eyes. So is
        # one whose part PBR blends by its alpha (sdr.read_blended): Sableye's light round its eyes was a black mask
        solid = texture['format'] == 0x42 and bool(flags & 0x40) and not flags & 0x02 and not blended
        first = image(texture, material['name'], images, plan, swap, solid)
        alpha = ALPHA_KIND.get((first.name, first.image_id), 'opaque')
        # where the texture sits (sdr's 'placements'), which was left out: Cacturne's eyes and mouth are an atlas read
        # one to the left of the mesh's UVs, so its face was the atlas's clamped edge, all skin; Meditite's face
        # (mirrored, read at twice its U) and the tails and faces of about 100 more were stretched or cut
        su, sv, tu, tv = placements(material)[first_block(material)]
        place = placed(su, sv, tu, tv)
        layers.append(IRTextureLayer(image=first, coord_type=CoordType.UV, uv_index=0, rotation=(0.0, 0.0, 0.0),
                                     scale=(place[0], place[1], 1.0), translation=(place[2], place[3], 0.0),
                                     wrap_s=wrap[min(texture['wrap'][0], 2)], wrap_t=wrap[min(texture['wrap'][1], 2)],
                                     repeat_s=1, repeat_t=1, interpolation=None,
                                     color_blend=LayerBlendMode.MULTIPLY if tint else LayerBlendMode.MIX,
                                     # a texture with clear parts gives them: as Colosseum's own Feebas fins (cut out)
                                     # and Beautifly wings (blended, drawn with the see-through things). Times the
                                     # material's alpha (MODULATE), not in place of it (BLEND at 1): that alpha is
                                     # what visibility_tracks hide a mesh by, and Rotom's lightning arms and the
                                     # long trail behind it, textures with clear parts, could never be hidden.
                                     alpha_blend=LayerBlendMode.NONE if alpha == 'opaque' else LayerBlendMode.MULTIPLY, blend_factor=1.0,
                                     lightmap_channel=LightmapChannel.DIFFUSE, is_bump=False, combiner=None))
        for tex, uv, block in decals(material):
            # the decal's colour over the layers before, by its alpha (HSD's COLORMAP_ALPHA_MASK); the alpha left.
            # PBR's colour multiplies what its stages make, decals and all, and the game's multiplies only the first
            # layer: a tinted material's decal is its texture times the colour, by its own colour stage (TObj TEV),
            # or Whismur's lips sat on a patch brighter than its face
            place = placed(*placements(material)[block])
            times = ColorCombiner(color=CombinerStage(
                input_a=CombinerInput(source=CombinerInputSource.ZERO),
                input_b=CombinerInput(source=CombinerInputSource.CONSTANT, channel="RGB", value=tuple(diffuse[:3]) + (1.0,)),
                input_c=CombinerInput(source=CombinerInputSource.TEXTURE_COLOR),
                input_d=CombinerInput(source=CombinerInputSource.ZERO), operation=CombinerOp.ADD,
                bias=CombinerBias.ZERO, scale=CombinerScale.SCALE_1, clamp=True)) if tint else None
            layers.append(IRTextureLayer(image=image(tex, material['name'], images, plan, swap, decal=True), coord_type=CoordType.UV,
                                         uv_index=uv, rotation=(0.0, 0.0, 0.0), scale=(place[0], place[1], 1.0),
                                         translation=(place[2], place[3], 0.0), wrap_s=wrap[min(tex['wrap'][0], 2)],
                                         wrap_t=wrap[min(tex['wrap'][1], 2)], repeat_s=1, repeat_t=1, interpolation=None,
                                         color_blend=LayerBlendMode.ALPHA_MASK, alpha_blend=LayerBlendMode.NONE,
                                         blend_factor=1.0, lightmap_channel=LightmapChannel.DIFFUSE, is_bump=False,
                                         combiner=times))
    # The reflection, after the lighting (HSD's extension light map), by the material's reflection colour (+0x78):
    # PBR's TEV (main.dol, 801ED72C) adds every reflection over the lit colour (CPREV + TEX_REFL * reflection_color,
    # or times a mask texture when +0x74 names one; with no prior stage, only TEX_REFL * reflection_color). For a
    # material with a base texture, HSD's TEX_COLORMAP_ADD matches PBR directly, with the factor (and mask mean,
    # since HSD can't mask a layer) baked into the reflection texture: blending (MIX) darkened Skarmory, Forretress,
    # Ditto and Dialga wherever their sphere map was dark. A reflection-only material (reflection == 0, no base
    # texture: Magnemite, Steelix, Anorith, Unown) stays blended (MIX), as Colosseum's own models have theirs.
    shine = material['textures'][reflection] if reflection is not None and reflection < 4 else None
    factor = min(1.0, sum(material.get('reflection_color', (0.0, 0.0, 0.0, 1.0))[:3]) / 3)
    glint = bool(texture) and shine is not None and brightness(shine) < GLINT
    used = {0, reflection} | {tex for _, tex, _ in material.get('stages', [])}
    masks = [t for k, t in enumerate(material['textures']) if t and k not in used and material['texgens'][k]
             and material['texgens'][k][1] >= 4]
    added = bool(texture and shine)
    if added and masks and not glint:
        factor *= brightness(masks[0]) / 255
    if shine and factor > 0:
        scaled = factor if added else None
        layers.append(IRTextureLayer(image=image(shine, material['name'], images, plan, swap, True, scaled),
                                     coord_type=CoordType.REFLECTION, uv_index=0, rotation=(0.0, 0.0, 0.0),
                                     scale=(1.0, 1.0, 1.0), translation=(0.0, 0.0, 0.0), wrap_s=WrapMode.CLAMP,
                                     wrap_t=WrapMode.CLAMP, repeat_s=1, repeat_t=1, interpolation=None,
                                     color_blend=LayerBlendMode.ADD if added else LayerBlendMode.MIX,
                                     alpha_blend=LayerBlendMode.NONE, blend_factor=1.0 if added else round(factor, 4),
                                     lightmap_channel=LightmapChannel.EXTENSION, is_bump=False, combiner=None))
    if glow:
        # The emission through its mask, added after the lighting (HSD's extension light map), the colour baked in.
        # PBR's stage for it turns the colour swap off (GXSetTevSwapMode 0, 0), so a shiny model's swap isn't made
        mask, coord = glow
        gen = material['texgens'][coord] if coord < 4 else None
        place = placed(*placements(material)[coord if coord < 4 else 0])
        layers.append(IRTextureLayer(image=image(mask, material['name'], images, plan, None, True, tuple(emission)),
                                     coord_type=CoordType.UV, uv_index=gen[1] - 4 if gen and gen[1] >= 4 else 0,
                                     rotation=(0.0, 0.0, 0.0), scale=(place[0], place[1], 1.0),
                                     translation=(place[2], place[3], 0.0), wrap_s=wrap[min(mask['wrap'][0], 2)],
                                     wrap_t=wrap[min(mask['wrap'][1], 2)], repeat_s=1, repeat_t=1, interpolation=None,
                                     color_blend=LayerBlendMode.ADD, alpha_blend=LayerBlendMode.NONE, blend_factor=1.0,
                                     lightmap_channel=LightmapChannel.EXTENSION, is_bump=False, combiner=None))
    # The material's own alpha (its diffuse colour's, the ambient's the same), which was left out: Flygon's red lenses
    # (0.41) were solid over its pupils, and Venomoth's eyes (0.8), Vibrava's and Beedrill's wings, Starmie's jewel
    # and 36 more parts of 22 Pokémon see-through only where their textures were
    opacity = material_opacity(material)
    translucent = alpha == 'blend' or hideable or opacity < 1.0 or onto
    # A mesh PBR casts no shadow from (its flag 0x0800 unset) with clear texels is a card of gas, light or fluff:
    # Gastly's gas, Jumpluff's cotton, Raikou's belly fur, Anorith's eyes. The game's shadow pass (HSD_ShadowRender)
    # draws every mesh of the OPA and TEXEDGE passes as its plain shape, whatever its texture's alpha, so Gastly's gas
    # cast a square shadow. It's drawn see-through without updating the depth (no_depth_update), in the XLU pass
    # alone, which the shadow pass leaves out. A solid mesh (Gastly's body) still casts its own shape.
    unshadowed = not shadow and texture is not None and alpha != 'opaque'
    translucent = translucent or unshadowed
    # A cut-out (clear or solid texels) on an opaque material: an alpha test, as the game draws an opaque material's
    # texels whatever their alpha (HSD_SetupPEMode without a PE desc compares ALWAYS). Bonsly's tears were drawn
    # with the black of their clear texels around them. Translucent materials have their test already (alpha > 0).
    cut = None if translucent or alpha != 'cut' else FragmentBlending(
        effect=OutputBlendEffect.OPAQUE, source_factor=BlendFactor.ONE, dest_factor=BlendFactor.ZERO,
        alpha_test_threshold_0=4, alpha_test_threshold_1=7, alpha_test_op=0, depth_compare=3)   # GREATER 0, ALWAYS, AND; LEQUAL
    if onto:
        # added to what's behind it by its alpha (SRCALPHA, ONE), as PBR draws it: Manaphy's discs, a pink glow in
        # black inside a circle of alpha, were a black ring around the glow
        cut = FragmentBlending(effect=OutputBlendEffect.ADDITIVE_ALPHA, source_factor=BlendFactor.SRC_ALPHA,
                               dest_factor=BlendFactor.ONE, alpha_test_threshold_0=4, alpha_test_threshold_1=7,
                               alpha_test_op=0, depth_compare=3)
    specular, shininess = specular_of(material, lighting)
    made = IRMaterial(diffuse_color=diffuse, ambient_color=ambient, specular_color=specular or (1.0, 1.0, 1.0, 1.0),
                      alpha=opacity, shininess=shininess, color_source=ColorSource.MATERIAL,
                      alpha_source=ColorSource.MATERIAL, lighting=lighting, enable_specular=specular is not None,
                      is_translucent=translucent, texture_layers=layers, fragment_blending=cut)
    made.casts_no_shadow = unshadowed
    return made


def specular_of(material, lighting):
    """A lit material's specular highlight (HSD's RENDER_SPECULAR: its colour added after the lighting, by the lights'
    specular parts) and its shininess, or None and HSD's usual 50. PBR gives a flag 0x04 material with no reflection a
    second colour channel, lit by its lights' specular parts at the material's shininess (+0x7C), and adds it times
    the material's colour (+0x78), and times a mask texture where +0x74 names one (sdr). That's the shine of metal and
    of wet or glossy skin, and it was left out: the Beldum line's bodies are diffuse 0.5 with a grey highlight across
    them (shininess 10), and without it they were dull and dark. 312 materials of 82 Pokémon have one, and
    Colosseum's own models have highlights on the same parts (Metang's 8 of its 9 materials, Sharpedo's 12, Anorith's
    27, Armaldo's 21, Grimer's slime). HSD can't mask it, so a mask's mean scales the colour, as a masked
    reflection's (material_of)."""
    colour = material.get('reflection_color', (0.0, 0.0, 0.0, 1.0))[:3]
    if not material.get('flags', 0) & 4 or material.get('reflection') is not None or lighting != LightingModel.LIT \
            or not any(colour):
        return None, 50.0
    mask = material.get('specular_mask')
    tex = material['textures'][mask] if mask is not None and mask < 4 else None
    scale = brightness(tex) / 255 if tex else 1.0
    return tuple(round(c * scale, 4) for c in colour) + (1.0,), float(material.get('shininess') or 50.0)


def lit_textured(material):
    """Whether material_of draws a material lit, its texture times its diffuse (its lighting's first case), and with no
    reflection over it: the parts whose diffuse says how bright a model is."""
    if not material or not material.get('flags', 0) & 1 or material.get('reflection') is not None \
            or not material['texture']:
        return False
    return not (material['flags'] & 2 and any(material['emission'][:3]) and glow_texture(material) is None)


def usual_diffuse(model):
    """The diffuse a model's lit textured parts are drawn white at (material_of): PBR's usual 0.8, or the model's own
    where most of its surface is darker. PBR made a few Pokémon darker all over than the rest, and their textures are
    the GameCube games' own, which those games draw at full brightness: the Beldum line's bodies are 0.5 (with a
    highlight, specular_of), Bonsly, Mudkip, Combusken, Chimecho, Clamperl, Huntail, Gorebyss and a few more are 0.7,
    Dusclops 0.64. At 0.8 they came out an eighth to a third darker than the game's own models of them (Metang 0.68,
    Mudkip 0.89); now as bright as those, and their parts keep their brightness against each other. A model whose
    surface is mostly 0.8 or brighter is drawn as before. Parts with a reflection don't count: a metal's reflection is
    its shine (Dialga, Steelix, Registeel), so a low diffuse under one isn't a dark model."""
    area = {}
    for mesh in model['skeletons'][0]['meshes']:
        points = mesh['positions']
        for part in mesh['parts']:
            material = part['material']
            if not lit_textured(material):
                continue
            total = 0.0
            for op, verts in part['primitives']:
                ix = [v[sdr_format.GX_VA_POS] for v in verts]
                if op == sdr_format.TRIANGLES:
                    tris = [ix[i:i + 3] for i in range(0, len(ix) - 2, 3)]
                elif op == sdr_format.QUADS:
                    tris = [t for i in range(0, len(ix) - 3, 4)
                            for t in ((ix[i], ix[i + 1], ix[i + 2]), (ix[i], ix[i + 2], ix[i + 3]))]
                elif op == sdr_format.STRIP:
                    tris = [ix[i:i + 3] for i in range(len(ix) - 2)]
                else:
                    tris = []
                for a, b, c in tris:
                    u = [points[b][k] - points[a][k] for k in range(3)]
                    w = [points[c][k] - points[a][k] for k in range(3)]
                    total += math.sqrt((u[1] * w[2] - u[2] * w[1]) ** 2 + (u[2] * w[0] - u[0] * w[2]) ** 2
                                       + (u[0] * w[1] - u[1] * w[0]) ** 2) / 2
            key = round(max(material['diffuse'][:3]) * 255)
            area[key] = area.get(key, 0.0) + total
    if not area:
        return USUAL_DIFFUSE
    most = max(area, key=lambda k: (area[k], k))
    return USUAL_DIFFUSE if most == 0 or most / 255 >= USUAL_DIFFUSE else most / 255


def glow_texture(material):
    """The texture a material's emission is added through (sdr's 'glow') and its coordinate block, or None for none or
    the material's own texture (the colour then shows wherever the texture does: material_of)."""
    coord, slot = material.get('glow') or (0xFF, 0)
    mask = material['textures'][slot] if coord != 0xFF and slot < 4 else None
    return (mask, coord) if mask is not None and mask is not material['texture'] else None


def material_opacity(material):
    """A material's own alpha (+0x64's: its diffuse colour's), 1 where it's all but solid."""
    a = (material or {}).get('diffuse', (1.0, 1.0, 1.0, 1.0))[3]
    return 1.0 if a > 0.995 else a


def visibility_tracks(geometry, nodes, hideable, index, frames, loop):
    """An action's visibility channels as the alpha of its meshes' materials: the game's joints have no visibility, its
    materials have alpha. Every action gets a track for each such mesh (shown throughout where it says nothing), as
    the add-on lists only the actions with material tracks and the game pairs them with the joints' by position."""
    out = []
    for n_index, pi, fields in geometry:
        if n_index not in hideable:
            continue
        keys = next((c['keys'] for c in nodes[n_index].channels.get(index, []) if c['component'] == 3 and c['keys']), None)
        values = [1.0 if not keys or evaluate(keys, f / FPS) >= 0.5 else 0.0 for f in range(frames)]
        # The game's alpha channel is a transparency: HSD sets the material's alpha to 1 - the key (MObjUpdateFunc,
        # HSD_A_M_ALPHA; Colosseum's own Magcargo and Chinchou keep 0 on their opaque bodies, Gastly's gas fades by
        # 0 to 0.9). The add-on writes each IR colour key times 255. So a shown mesh's key is 0 and a hidden one's
        # 1 / 255 (the game reads 1). They were the visibility itself: each such mesh was hidden while it should
        # show and shown while it should hide (Honchkrow's wings, Rotom's hands, Drifblim's arms).
        # (a shown mesh keeps its material's own alpha: material_opacity)
        opacity = material_opacity(nodes[n_index].mesh['parts'][pi]['material'])
        alpha = [IRKeyframe(frame=float(f), value=(1.0 - opacity * values[f]) / 255.0, interpolation=Interpolation.LINEAR)
                 for f in thin(values, 0.01)]
        out.append(IRMaterialTrack(material_mesh_name=fields['id'], alpha=alpha, loop=loop))
    return out


def placements(material):
    """Each coordinate block's placement (sdr's 'placements': U scale, V scale, U offset, V offset)."""
    return material.get('placements') or [(1.0, 1.0, 0.0, 0.0)] * 4


def slot_blocks(material):
    """The coordinate block each of texture_slots' slots is read through: the first's, then each decal's."""
    out = {0: first_block(material)}
    for kind, tex, coord in material.get('stages', [])[1:]:
        texture = material['textures'][tex] if tex < 4 else None
        gen = material['texgens'][coord] if coord < 4 else None
        if kind == 1 and texture and gen and gen[1] >= 4:
            out.setdefault(tex, coord)
    return out


def texture_slots(material):
    """Which of the IR material's layers (material_of) each PBR texture slot became: the first, then the decals'."""
    if not material['texture'] or material.get('reflection') == 0:
        return {}
    out, layer = {0: 0}, 1
    for kind, tex, coord in material.get('stages', [])[1:]:   # as decals() finds them
        texture = material['textures'][tex] if tex < 4 else None
        gen = material['texgens'][coord] if coord < 4 else None
        if kind == 1 and texture and gen and gen[1] >= 4:
            out.setdefault(tex, layer)
            layer += 1
    return out


def eye_materials(geometry, nodes):
    """The meshes whose material's texture PBR slides or scales (its eyes, mouths), as (mesh id, material, {slot: layer})."""
    out = []
    for n_index, pi, fields in geometry:
        material = nodes[n_index].mesh['parts'][pi]['material']
        slots = texture_slots(material)
        if any(c['component'] in (20, 22) and c['keys'] and c['channel'] in slots
               for chs in material.get('channels', {}).values() for c in chs):
            out.append((fields['id'], material, slots))
    return out


def uv_tracks(eyes, index, frames, loop, moving_only=False):
    """An action's texture slides and scales (material channel components 20 and 22) as HSD texture translations and
    scales, for each mesh eye_materials found, in every action: the game keeps a texture animation going until the next
    one names that texture, so one with no slide of its own holds the texture still, where the material puts it (sdr's
    'placements'). moving_only (an eye action): only the textures it moves. PBR's eye actions also hold other textures
    where they aren't in the idle (Bonsly's tears, Shinx's mouth), and the game leaves an eye animation's last frame on
    until the body's next animation, so those would have stayed changed after a blink.

    PBR reads the texture at UV x scale + offset, the channels' values being the scale and the offset themselves (an
    axis no channel moves keeps the material's), V down as GX's (the mesh's V is passed as it is); placed() turns them
    into the TObj's. A slide held a texture at offset 0 where the material had one: Cacturne's eyes, read one to the
    left, were its skin while it blinked too. Constant keys, on the frames where an axis changes: these are an atlas's
    frames, not a slide between them.

    Only Whismur's mouth and Milotic's tail scale theirs (component 22). Whismur's mouth grows and shrinks about a point
    as it breathes, the offset moving with the scale, and with the slide alone its mouth wandered over its face. A
    texture that scales in any action is scaled in every one (the game would leave the last action's scale on), its
    four channels keyed together where straight lines between keys stay within TOLERANCE['uv'] of each frame: the
    add-on writes the V translation by the scale at the translation's own keys."""
    out = []
    for mesh_id, material, slots in eyes:
        chans = {(c['component'], c['channel'], c['axis']): c['keys'] for c in material['channels'].get(index, [])
                 if c['component'] in (20, 22) and c['keys'] and c['axis'] in (1, 2)}
        blocks = slot_blocks(material)
        tracks = []
        for slot, layer in sorted(slots.items(), key=lambda p: p[1]):
            moves = {c['component'] for chs in material['channels'].values() for c in chs if c['channel'] == slot and c['keys']}
            if not moves & {20, 22}:
                continue
            scales = 22 in moves
            rest = placements(material)[blocks.get(slot, slot)]   # U scale, V scale, U offset, V offset
            mirror_t = bool(material['textures'][slot]) and material['textures'][slot]['wrap'][1] == 2

            def at(component, axis, f, still):
                keys = chans.get((component, slot, axis))
                return evaluate(keys, f / FPS) if keys else still
            values = []
            for f in range(frames):
                place = placed(at(22, 1, f, rest[0]), at(22, 2, f, rest[1]), at(20, 1, f, rest[2]), at(20, 2, f, rest[3]), mirror_t)
                values.append(tuple(0.0 if abs(v) < 1e-6 else v for v in (place if scales else place[2:])))
            axes = []
            if scales:
                keyed = sorted(set().union(*(thin([v[i] for v in values], TOLERANCE['uv']) for i in range(4))))
                axes = [[IRKeyframe(frame=float(f), value=float(values[f][i]), interpolation=Interpolation.LINEAR)
                         for f in keyed] for i in (2, 3, 0, 1)]
            else:
                for i in range(2):   # each axis keyed where it changes
                    changes = sorted({0, frames - 1} | {f for f in range(1, frames) if abs(values[f][i] - values[f - 1][i]) > 1e-6})
                    axes.append([IRKeyframe(frame=float(f), value=float(values[f][i]), interpolation=Interpolation.CONSTANT)
                                 for f in changes])
            if moving_only and all(len({k.value for k in keys}) == 1 for keys in axes):
                continue
            tracks.append(IRTextureUVTrack(texture_index=layer, translation_u=axes[0], translation_v=axes[1],
                                           scale_u=axes[2] if scales else None, scale_v=axes[3] if scales else None))
        if tracks:
            out.append(IRMaterialTrack(material_mesh_name=mesh_id, texture_uv_tracks=tracks, loop=loop))
    return out


def merged(tracks):
    """Material tracks for the same mesh as one (its alpha and its texture slides)."""
    out = {}
    for t in tracks:
        if t.material_mesh_name in out:
            first = out[t.material_mesh_name]
            first.alpha = first.alpha or t.alpha
            first.texture_uv_tracks += t.texture_uv_tracks
        else:
            out[t.material_mesh_name] = t
    return list(out.values())


def unique_names(order):
    """Each node's bone name, none the same. The add-on finds a weight's bone by its name, the last of that name, so
    where two nodes share one (Burmy's head joint and its head mesh, Shieldon's two left_Foot joints), vertices were
    skinned to the wrong one. A joint keeps a name it shares, as the body map looks joints up by name; the others
    have their index added."""
    out, taken = {}, set()
    for n in sorted(order, key=lambda n: n.kind != 2):   # joints (kind 2) first, then the skeleton's order
        name = n.name
        if name in taken:
            name = '%s.%d' % (n.name, n.index)
            while name in taken:
                name += '_'
        taken.add(name)
        out[n.index] = name
    return out


def flat(vertices, faces):
    """Whether a mesh part is one flat sheet: every triangle in the same plane (Gastly's gas, Jumpluff's fluff).
    Culling such a sheet hides nothing of it from the front; it only takes it away from behind, where the game's
    camera often is (the player's own Pokémon), so it stays drawn from both sides."""
    first = None
    for a, b, c in faces:
        p, q, r = vertices[a], vertices[b], vertices[c]
        u = [q[i] - p[i] for i in range(3)]
        v = [r[i] - p[i] for i in range(3)]
        n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
        length = math.sqrt(sum(x * x for x in n))
        if length < 1e-9:
            continue
        n = [x / length for x in n]
        if first is None:
            first, point = n, p
        elif abs(sum(n[i] * first[i] for i in range(3))) < 0.999 or \
                abs(sum((p[i] - point[i]) * first[i] for i in range(3))) > 1e-3 * (1 + max(abs(x) for x in p)):
            return False
    return first is not None


def limit_weights(weights, names, most=4, step=0.1):
    w = sorted(((names[b], x) for b, x in weights if x > 0 and b in names), key=lambda p: -p[1])[:most]
    total = sum(x for _, x in w) or 1.0
    q = [(n, round(x / total / step) * step) for n, x in w]
    q = [(n, x) for n, x in q if x > 0] or [(w[0][0], 1.0)]
    q[0] = (q[0][0], q[0][1] + 1.0 - sum(x for _, x in q))
    merged = {}
    for n, x in q:
        merged[n] = merged.get(n, 0.0) + x
    return [(n, round(x, 6)) for n, x in merged.items()]


def convert(data, name, budget=TEXTURE_BUDGET, log=print, effects=None, shiny=False):
    model = sdr_format.read_sdr(data)
    return build(model, name, budget, log, effects=effects and (effects[0], effects[1], shiny),
                 usual=usual_diffuse(model))[0]


def convert_pair(normal, shiny, name, shiny_name, budget=TEXTURE_BUDGET, log=print, effects=None):
    """A Pokémon's model and its shiny one, as two .pkx files, and whether the shiny one took the normal one's work.

    Battle Revolution's shiny models are nearly all their normal ones with other textures: the same mesh, weights,
    skeleton and animations. When one is (shape() says), only its materials and textures are made again; its bones,
    meshes, animations and bound boxes are the normal one's, which is most of the work, and the file comes out as it
    would by itself. A shiny model that differs in more than that is made by itself."""
    a, b = sdr_format.read_sdr(normal), sdr_format.read_sdr(shiny)
    usual = usual_diffuse(a)   # the normal model's, for both: a shiny's colours are its tint
    first, made = build(a, name, budget, log, effects=effects and (effects[0], effects[1], False), usual=usual)
    same = shape(a) == shape(b)
    return first, build(b, shiny_name, budget, log, made if same else None, effects and (effects[0], effects[1], True),
                        usual)[0], same


def shape(model):
    """All of an .sdr model but its textures and its materials' own names and settings."""
    skeleton = model['skeletons'][0]
    material = {id(m): i for i, m in enumerate(model['materials'])}
    meshes = {}

    def mesh(m):
        if m is None:
            return None
        if id(m) not in meshes:
            meshes[id(m)] = (m['positions'], m['normals'], m['uvs'], m['weights'],
                             [(p['attrs'], p['strides'], p['primitives'], material.get(id(p['material']))) for p in m['parts']])
        return meshes[id(m)]
    nodes = [(n.index, n.kind, n.name, n.flags, n.translate, n.rotate, n.scale, n.pivots, n.orient, n.inverse_bind,
              n.parent.index if n.parent else None, [c.index for c in n.children], n.channels, mesh(n.mesh))
             for n in sorted(skeleton['nodes'].values(), key=lambda n: n.index)]
    return (model['precomputed_pivots'], skeleton['bone_count'], [(a['name'], a['times']) for a in skeleton['actions']],
            [r.index for r in skeleton['roots']], nodes)


def _clone_bone_fields(bone_fields):
    out = []
    for bf in bone_fields:
        c = dict(bf)
        for k in ('inverse_bind_matrix', 'world_matrix', 'local_matrix',
                  'normalized_world_matrix', 'normalized_local_matrix', 'scale_correction'):
            m = c.get(k)
            if m is not None:
                c[k] = [row[:] for row in m]
        out.append(c)
    return out


def _clone_tracks(sampled):
    out = {}
    for action, tracks in sampled.items():
        clones = []
        for tr in tracks:
            c = copy.copy(tr)
            if c.rest_local_matrix is not None:
                c.rest_local_matrix = [row[:] for row in c.rest_local_matrix]
            clones.append(c)
        out[action] = clones
    return out


def _euler_from_rot3(r00, r10, r11, r12, r20, r21, r22, near):
    """Extract Euler XYZ (Rz Ry Rx) from an orthonormal 3x3 rotation matrix (det=+1), continuous with `near`."""
    sy = -r20
    if abs(sy) < 0.999999:
        a0 = math.atan2(r21, r22)
        a1 = math.asin(-1.0 if sy < -1.0 else 1.0 if sy > 1.0 else sy)
        a2 = math.atan2(r10, r00)
        if near is None:
            return a0, a1, a2
        p0, p1, p2 = near
        two_pi = 2.0 * math.pi
        c0 = a0 + two_pi * round((p0 - a0) / two_pi)
        c1 = a1 + two_pi * round((p1 - a1) / two_pi)
        c2 = a2 + two_pi * round((p2 - a2) / two_pi)
        bx = a0 + math.pi; by = math.pi - a1; bz = a2 + math.pi
        d0 = bx + two_pi * round((p0 - bx) / two_pi)
        d1 = by + two_pi * round((p1 - by) / two_pi)
        d2 = bz + two_pi * round((p2 - bz) / two_pi)
        if (d0 - p0) ** 2 + (d1 - p1) ** 2 + (d2 - p2) ** 2 < (c0 - p0) ** 2 + (c1 - p1) ** 2 + (c2 - p2) ** 2:
            return d0, d1, d2
        return c0, c1, c2
    a0 = math.atan2(-r12, r11)
    a1 = math.copysign(math.pi * 0.5, sy)
    a2 = 0.0
    if near is None:
        return a0, a1, a2
    p0, p1, p2 = near
    two_pi = 2.0 * math.pi
    return (
        a0 + two_pi * round((p0 - a0) / two_pi),
        a1 + two_pi * round((p1 - a1) / two_pi),
        two_pi * round(p2 / two_pi),
    )


def build(model, name, budget, log, reuse=None, effects=None, usual=USUAL_DIFFUSE):
    """The .pkx, and what a shiny model of the same shape can take from it (convert_pair's reuse). effects: (the
    player's GameCube disc, the Pokémon's national number, shiny), which gave it the GameCube games' particles until
    version 18; its effects are now PBR's own (pbrfx.py), so it is taken and not used."""
    made = {}
    plan = texture_plan(model, budget)
    skeleton = model['skeletons'][0]
    nodes = skeleton['nodes']
    precomputed = model['precomputed_pivots']
    order = []                                        # parents before children: the IR's bone order

    def walk(n):
        order.append(n)
        for c in n.children:
            walk(c)
    for root in skeleton['roots']:
        walk(root)
    position = {n.index: i for i, n in enumerate(order)}

    # The bind pose: joints from their inverse bind matrices, other nodes from their transforms under their parents. A
    # node scaled to nothing at rest (Dugtrio's mounds of earth, which its animations grow when it digs, or Swinub's
    # hand and foot effect points, 0.00001 on feet of 0.001) is placed as if its scale there were 1: its mesh's points
    # can't be taken through so small a scale and back, and its animations give it the scale PBR's do.
    bind = {}
    for n in ([] if reuse else order):
        rest = node_local(n, n.translate, n.rotate, n.scale, precomputed)
        parent = bind[n.parent.index] if n.parent else mat4.eye()
        bind[n.index] = mat4.inv(n.inverse_bind) if n.inverse_bind else mat4.mul(parent, rest)
        if not n.inverse_bind and abs(mat4.det3(bind[n.index])) < 1e-20:
            bind[n.index] = mat4.mul(parent, node_local(n, n.translate, n.rotate, (1.0, 1.0, 1.0), precomputed))

    bones = []
    names = unique_names(order)
    made['bones'] = bone_fields = _clone_bone_fields(reuse['bones']) if reuse else []
    for n in ([] if reuse else order):
        world = to_units(bind[n.index])
        parent_world = to_units(bind[n.parent.index]) if n.parent else mat4.eye()
        local = mat4.mul(mat4.inv(parent_world), world)
        t, r, s = take_apart(local)
        bone_fields.append(dict(name=names[n.index], parent_index=position[n.parent.index] if n.parent else None,
                                position=tuple(float(x) for x in t), rotation=tuple(float(x) for x in r), scale=tuple(float(x) for x in s),
                                inverse_bind_matrix=as_list(mat4.inv(world)), flags=0, is_hidden=False,
                                inherit_scale=ScaleInheritance.ALIGNED, ik_shrink=False, world_matrix=as_list(world),
                                local_matrix=as_list(local), normalized_world_matrix=as_list(world), normalized_local_matrix=as_list(local),
                                scale_correction=as_list(mat4.eye()), accumulated_scale=(1.0, 1.0, 1.0)))
    bones = [IRBone(**fields) for fields in bone_fields]   # made anew each time: refine_bone_flags changes them

    # Meshes: one for each part (material), owned by the skin node that holds it
    images, meshes = {}, []
    # Meshes an animation shows and hides (visibility channels, component 3): Honchkrow's and the Starly line's
    # folded and open wings, Darkrai's legs and shell, Rotom's hands, Buneary's ears, Spiritomb's eyes
    hideable = {n.index for n in order if n.mesh and any(c['component'] == 3 and c['keys'] for chs in n.channels.values() for c in chs)}
    made['meshes'] = geometry = reuse['meshes'] if reuse else []
    for n_index, pi, fields in (reuse['meshes'] if reuse else []):
        part = nodes[n_index].mesh['parts'][pi]
        meshes.append(IRMesh(material=material_of(part['material'], images, plan, n_index in hideable,
                                                  part.get('additive', False), part.get('blended', False), usual,
                                                  nodes[n_index].mesh.get('shadow', True)),
                             **fields))
    for n in ([] if reuse else order):
        if not n.mesh or n.name.lower().startswith('col_'):
            # (col_*: plain untextured boxes on the face, eyes, hands and feet of 13 of the game's own Pokémon, such as
            # Flygon and Butterfree: PBR's points for aiming and contact, which it never draws)
            continue
        mesh = n.mesh
        to_model = None if mesh['weights'] else bind[n.index]
        # A mesh node scaled to its mirror image (Makuhita's, Vaporeon's and Nuzleaf's, -1 on X): its triangles are wound
        # for the mirror, so they go the other way round here, or a culled material showed the inside of its back
        mirrored = n.scale[0] * n.scale[1] * n.scale[2] < 0
        for pi, part in enumerate(mesh['parts']):
            used, vertices, faces, normals = {}, [], [], []
            # the UV sets its material's layers take: the first, and those its decals name
            uvs = [[] for _ in range(1 + max((uv for _, uv, _ in decals(part['material'])), default=0))]
            def vertex(idx):
                p = idx[sdr_format.GX_VA_POS]
                if p not in used:
                    used[p] = len(vertices)
                    position_ = mesh['positions'][p]
                    if to_model:   # a rigid mesh's points are in its skin node's space; the IR's are the model's
                        position_ = mat4.apply(to_model, position_)
                    vertices.append(tuple(float(x) * UNIT for x in position_))
                return used[p]
            for op, verts in part['primitives']:
                tris = []
                if op == sdr_format.TRIANGLES:
                    tris = [(verts[i], verts[i + 1], verts[i + 2]) for i in range(0, len(verts) - 2, 3)]
                elif op == sdr_format.QUADS:
                    for i in range(0, len(verts) - 3, 4):
                        tris += [(verts[i], verts[i + 1], verts[i + 2]), (verts[i], verts[i + 2], verts[i + 3])]
                elif op == sdr_format.STRIP:
                    tris = [(verts[i], verts[i + 1], verts[i + 2]) if i % 2 == 0 else (verts[i + 1], verts[i], verts[i + 2])
                            for i in range(len(verts) - 2)]
                for tri in tris:
                    if len({v[sdr_format.GX_VA_POS] for v in tri}) < 3:
                        continue
                    # GX winds triangles clockwise; the IR's faces go the other way
                    if not mirrored:
                        tri = (tri[0], tri[2], tri[1])
                    faces.append([vertex(v) for v in tri])
                    for v in tri:
                        ni = v.get(sdr_format.GX_VA_NRM, v.get(sdr_format.GX_VA_NBT))
                        normal_ = tuple(float(x) for x in mesh['normals'][ni]) if ni is not None and mesh['normals'] else (0.0, 1.0, 0.0)
                        if to_model:
                            normal_ = mat4.normalized(mat4.apply3(to_model, normal_))
                        normals.append(normal_)
                        for k, layer in enumerate(uvs):
                            ti = v.get(sdr_format.GX_VA_TEX0 + k)
                            sets = mesh['uv_sets']
                            u, vv = sets[k][ti] if ti is not None and k < len(sets) else (0.0, 0.0)
                            layer.append((float(u), 1.0 - float(vv)))   # the add-on writes 1 - V, so the game gets PBR's own V
            if not faces:
                continue
            if mesh['weights']:
                assignments = []
                for p, i in used.items():
                    assignments.append((i, limit_weights(mesh['weights'][p], names)))
                assignments.sort()
                weights = IRBoneWeights(type=SkinType.WEIGHTED, assignments=assignments)
            else:
                weights = IRBoneWeights(type=SkinType.RIGID, bone_name=names[n.index])
            fields = dict(name='%s_%d' % (names[n.index], pi), id='%s_%d' % (names[n.index], pi), vertices=vertices, faces=faces,
                          uv_layers=[IRUVLayer(name='UVMap' if k == 0 else 'UVMap.%d' % k, uvs=layer) for k, layer in enumerate(uvs)],
                          normals=normals, bone_weights=weights, parent_bone_index=position[n.index],
                          # back faces culled where PBR culls them (sdr.read_cull: most parts; not Ninjask's wings,
                          # one-sided sheets seen from both sides), except on a flat sheet (flat)
                          cull_back=part['cull_back'] and not flat(vertices, faces))
            geometry.append((n.index, pi, fields))
            meshes.append(IRMesh(material=material_of(part['material'], images, plan, n.index in hideable,
                                                      part.get('additive', False), part.get('blended', False), usual,
                                                      mesh.get('shadow', True)),
                             **fields))
    for mi, m in enumerate(meshes):
        bones[m.parent_bone_index].mesh_indices.append(mi)
    refine_bone_flags(bones, meshes, logger=StubLogger())
    xlu_flags(bones, meshes)
    billboard_flags(bones, nodes, position)

    # Animations: the slots' actions, each once, in the order the slots first name them
    actions = [a['name'] for a in skeleton['actions']]
    times = {a['name']: a['times'] for a in skeleton['actions']}
    slot_actions, used_actions = [], []
    for kind, lists in SLOTS:
        chosen = [pick(actions, candidates) for candidates in lists] if lists else None
        if chosen and None in chosen:
            chosen = None
        slot_actions.append((kind, chosen))
        for a in chosen or []:
            if a not in used_actions:
                used_actions.append(a)
    if not used_actions:
        raise ValueError('the model has no animation the game can use')
    body_actions = len(used_actions)

    def frame_count(action):
        """Its own end (its record's), not its last key: curves that hold still run past it."""
        index = actions.index(action)
        end = times[action][2] or max((k[0] for n in order for c in n.channels.get(index, []) for k in c['keys']), default=0.0)
        return max(2, int(math.ceil(end * FPS)) + 1)
    eyes = eye_materials(geometry, nodes)
    eye_actions = [pick(actions, candidates) if eyes else None for candidates in EYES]
    # one that moves none of them is left out (the add-on writes no material animation for a set without tracks, and
    # the game pairs material animations with the joints' by position)
    eye_actions = [a if a and uv_tracks(eyes, actions.index(a), frame_count(a), False, True)
                   else None for a in eye_actions]
    for a in eye_actions:
        if a and a not in used_actions:
            used_actions.append(a)
    animation_sets, durations, lengths, curves = [], {}, {}, []
    made['tracks'] = sampled = _clone_tracks(reuse['tracks']) if reuse else {}
    sin = math.sin
    cos = math.cos
    pi = math.pi
    two_pi = 2.0 * pi
    unit = UNIT
    for action in used_actions:
        index = actions.index(action)
        values = {}   # each node's scale on each frame, which its children undo
        eye_only = used_actions.index(action) >= body_actions
        frames = frame_count(action)
        durations[action] = (frames - 1) / FPS
        lengths[action] = frames
        # Every node, not only those this action moves: a node's rest is from its bind matrix, which isn't always
        # where its own transform puts it (Bonsly's IK chain roots are bound at the model's origin, so its legs hung
        # below it), and a joint whose parent is scaled undoes that scale. A channel left at its rest gets no keys,
        # unless another action moves it (below).
        # An eye action moves no joints: the game plays it as a texture animation only (GSmodelSetTexAnimIndex)
        for n in ([] if reuse or eye_only else order):
            chans = {}
            for c in n.channels.get(index, []):
                if c['component'] <= 2 and 1 <= c['axis'] <= 3 and c['keys'] and c['kind'] != 'quat':
                    chans[(c['component'], c['axis'] - 1)] = c['keys']
            comp = compensates_scale(n)
            parent_values = values.get(n.parent.index) if n.parent else None
            if not chans:
                # Constant node in this action: compute local transform and decomposition once
                ns = n.scale
                values[n.index] = [ns] * frames
                tt, rr, ss = take_apart(to_units(node_local(n, n.translate, n.rotate, ns, precomputed)), None)
                loc0 = [float(tt[0])] * frames
                loc1 = [float(tt[1])] * frames
                loc2 = [float(tt[2])] * frames
                rot0 = [float(rr[0])] * frames
                rot1 = [float(rr[1])] * frames
                rot2 = [float(rr[2])] * frames
                if comp:
                    s0, s1, s2 = float(ss[0]), float(ss[1]), float(ss[2])
                    if parent_values is not None:
                        scl0 = [s0 / ps[0] if abs(ps[0]) > 1e-6 else s0 for ps in parent_values]
                        scl1 = [s1 / ps[1] if abs(ps[1]) > 1e-6 else s1 for ps in parent_values]
                        scl2 = [s2 / ps[2] if abs(ps[2]) > 1e-6 else s2 for ps in parent_values]
                    else:
                        ps = n.parent.scale
                        scl0 = [s0 / ps[0] if abs(ps[0]) > 1e-6 else s0] * frames
                        scl1 = [s1 / ps[1] if abs(ps[1]) > 1e-6 else s1] * frames
                        scl2 = [s2 / ps[2] if abs(ps[2]) > 1e-6 else s2] * frames
                else:
                    scl0 = [float(ss[0])] * frames
                    scl1 = [float(ss[1])] * frames
                    scl2 = [float(ss[2])] * frames
                curves.append((action, n, {'location': [loc0, loc1, loc2], 'rotation': [rot0, rot1, rot2], 'scale': [scl0, scl1, scl2]}))
                continue

            txs = evaluate_frames(chans[(0, 0)], frames) if (0, 0) in chans else [n.translate[0]] * frames
            tys = evaluate_frames(chans[(0, 1)], frames) if (0, 1) in chans else [n.translate[1]] * frames
            tzs = evaluate_frames(chans[(0, 2)], frames) if (0, 2) in chans else [n.translate[2]] * frames
            rxs = evaluate_frames(chans[(1, 0)], frames) if (1, 0) in chans else [n.rotate[0]] * frames
            rys = evaluate_frames(chans[(1, 1)], frames) if (1, 1) in chans else [n.rotate[1]] * frames
            rzs = evaluate_frames(chans[(1, 2)], frames) if (1, 2) in chans else [n.rotate[2]] * frames
            sxs = evaluate_frames(chans[(2, 0)], frames) if (2, 0) in chans else [n.scale[0]] * frames
            sys_ = evaluate_frames(chans[(2, 1)], frames) if (2, 1) in chans else [n.scale[1]] * frames
            szs = evaluate_frames(chans[(2, 2)], frames) if (2, 2) in chans else [n.scale[2]] * frames
            values[n.index] = list(zip(sxs, sys_, szs))

            loc0 = []; loc1 = []; loc2 = []
            rot0 = []; rot1 = []; rot2 = []
            scl0 = []; scl1 = []; scl2 = []
            previous = None
            simple_trs = (n.kind == 2) or (not n.pivots)
            has_orient = (n.kind == 2) and (n.orient[0] != 0.0 or n.orient[1] != 0.0 or n.orient[2] != 0.0)
            if has_orient:
                om = euler(n.orient)
                o00, o01, o02 = om[0][0], om[0][1], om[0][2]
                o10, o11, o12 = om[1][0], om[1][1], om[1][2]
                o20, o21, o22 = om[2][0], om[2][1], om[2][2]
            for f in range(frames):
                tx = txs[f]; ty = tys[f]; tz = tzs[f]
                rx = rxs[f]; ry = rys[f]; rz = rzs[f]
                sx = sxs[f]; sy = sys_[f]; sz = szs[f]
                if simple_trs and sx > 1e-12 and sy > 1e-12 and sz > 1e-12:
                    tt0 = tx * unit; tt1 = ty * unit; tt2 = tz * unit
                    ss0 = float(sx); ss1 = float(sy); ss2 = float(sz)
                    if not has_orient:
                        if previous is not None and abs(sin(ry)) < 0.999:
                            p0, p1, p2 = previous
                            a0 = rx + two_pi * round((p0 - rx) / two_pi)
                            a1 = ry + two_pi * round((p1 - ry) / two_pi)
                            a2 = rz + two_pi * round((p2 - rz) / two_pi)
                            bx = rx + pi; by = pi - ry; bz = rz + pi
                            b0 = bx + two_pi * round((p0 - bx) / two_pi)
                            b1 = by + two_pi * round((p1 - by) / two_pi)
                            b2 = bz + two_pi * round((p2 - bz) / two_pi)
                            if (b0 - p0) ** 2 + (b1 - p1) ** 2 + (b2 - p2) ** 2 < (a0 - p0) ** 2 + (a1 - p1) ** 2 + (a2 - p2) ** 2:
                                rr = (b0, b1, b2)
                            else:
                                rr = (a0, a1, a2)
                        else:
                            cx, sx_ = cos(rx), sin(rx)
                            cy, sy_ = cos(ry), sin(ry)
                            cz, sz_ = cos(rz), sin(rz)
                            r00 = cz * cy
                            r10 = sz_ * cy
                            r11 = cz * cx + sz_ * sy_ * sx_
                            r12 = sz_ * sy_ * cx - cz * sx_
                            r20 = -sy_
                            r21 = cy * sx_
                            r22 = cy * cx
                            rr = _euler_from_rot3(r00, r10, r11, r12, r20, r21, r22, previous)
                    else:
                        cx, sx_ = cos(rx), sin(rx)
                        cy, sy_ = cos(ry), sin(ry)
                        cz, sz_ = cos(rz), sin(rz)
                        b00 = cz * cy
                        b01 = cz * sy_ * sx_ - sz_ * cx
                        b02 = cz * sy_ * cx + sz_ * sx_
                        b10 = sz_ * cy
                        b11 = sz_ * sy_ * sx_ + cz * cx
                        b12 = sz_ * sy_ * cx - cz * sx_
                        b20 = -sy_
                        b21 = cy * sx_
                        b22 = cy * cx
                        r00 = o00 * b00 + o01 * b10 + o02 * b20
                        r10 = o10 * b00 + o11 * b10 + o12 * b20
                        r11 = o10 * b01 + o11 * b11 + o12 * b21
                        r12 = o10 * b02 + o11 * b12 + o12 * b22
                        r20 = o20 * b00 + o21 * b10 + o22 * b20
                        r21 = o20 * b01 + o21 * b11 + o22 * b21
                        r22 = o20 * b02 + o21 * b12 + o22 * b22
                        rr = _euler_from_rot3(r00, r10, r11, r12, r20, r21, r22, previous)
                    previous = rr
                else:
                    tt, rr, ss = take_apart(to_units(node_local(n, (tx, ty, tz), (rx, ry, rz), (sx, sy, sz), precomputed)), previous)
                    tt0, tt1, tt2 = float(tt[0]), float(tt[1]), float(tt[2])
                    ss0, ss1, ss2 = float(ss[0]), float(ss[1]), float(ss[2])
                    previous = rr
                if comp:
                    # The game's joints pass their scale down, along each child's own axes; this one doesn't take
                    # its parent's, so its own is given over the parent's (whose scale in the game is then its own)
                    ps = parent_values[f] if parent_values else n.parent.scale
                    if abs(ps[0]) > 1e-6: ss0 = ss0 / ps[0]
                    if abs(ps[1]) > 1e-6: ss1 = ss1 / ps[1]
                    if abs(ps[2]) > 1e-6: ss2 = ss2 / ps[2]
                loc0.append(tt0); loc1.append(tt1); loc2.append(tt2)
                rot0.append(float(rr[0])); rot1.append(float(rr[1])); rot2.append(float(rr[2]))
                scl0.append(ss0); scl1.append(ss1); scl2.append(ss2)
            curves.append((action, n, {'location': [loc0, loc1, loc2], 'rotation': [rot0, rot1, rot2], 'scale': [scl0, scl1, scl2]}))
    # A channel one action keys is keyed in all of them. The game leaves a channel the new animation has no keys for
    # where the last one left it, and an action can end its rotation in the other Euler angles for the same turn:
    # Leafeon's hit reaction ends its hips at about (-90, -99, 90) degrees, the same turn as (90, -81, -90), and its
    # idle, which keys only the first two, then turned the hips upside down; Floatzel's tackle ends its root at
    # (180, -180, -180), no turn at all, and its kime, keying only the first, laid it on its back.
    rests = {'rotation': 'rotation', 'location': 'position', 'scale': 'scale'}
    keys = {(action, n.index, kind, i): channel_keys(series[kind][i], TOLERANCE[kind], getattr(bones[position[n.index]], rests[kind])[i])
            for action, n, series in curves for kind in rests for i in range(3)}
    needed = {(n_index, kind, i) for (_, n_index, kind, i), k in keys.items() if k}
    for action, n, series in curves:
        b = bones[position[n.index]]
        made_keys = {kind: [keys[(action, n.index, kind, i)] or
                            channel_keys(series[kind][i], TOLERANCE[kind], getattr(b, rests[kind])[i], (n.index, kind, i) in needed)
                            for i in range(3)] for kind in rests}
        if not any(made_keys['rotation'] + made_keys['location'] + made_keys['scale']):
            continue
        sampled.setdefault(action, []).append(IRBoneTrack(
            bone_name=names[n.index], bone_index=position[n.index], rotation=made_keys['rotation'], location=made_keys['location'],
            scale=made_keys['scale'], rest_local_matrix=b.local_matrix, rest_rotation=b.rotation, rest_position=b.position,
            rest_scale=b.scale, end_frame=float(lengths[action] - 1)))
    for action in used_actions:
        index, frames, tracks = actions.index(action), lengths[action], sampled.setdefault(action, [])
        # An eye action has no alpha tracks: the game sets its texture animation in place of the body's, so a mesh it
        # doesn't name keeps the alpha the body's animation gave it (shown or hidden), rather than all being shown
        eye_only = used_actions.index(action) >= body_actions
        if eye_only and not tracks:
            # Its joints hold still: the root at its rest, keyed over the action, as retail eye animations' joints are.
            # The game plays only its texture animation; the launcher's Pokédex takes an animation's length from its
            # joints, and would have shown a blink as one frame.
            root = bones[0]
            hold = lambda rest: [[IRKeyframe(frame=float(f), value=float(v), interpolation=Interpolation.LINEAR)
                                  for f in (0, frames - 1)] for v in rest]
            tracks.append(IRBoneTrack(bone_name=root.name, bone_index=0, rotation=hold(root.rotation),
                                      location=hold(root.position), scale=hold(root.scale), rest_local_matrix=root.local_matrix,
                                      rest_rotation=root.rotation, rest_position=root.position, rest_scale=root.scale,
                                      end_frame=float(frames - 1)))
        shown = [] if eye_only else visibility_tracks(geometry, nodes, hideable, index, frames, action in IDLE)
        animation_sets.append(IRBoneAnimationSet(name='%s_%s' % (name, action), tracks=tracks, loop=action in IDLE,
                                                 material_tracks=merged(shown + uv_tracks(eyes, index, frames, action in IDLE, eye_only))))
        log('  %-10s %3d frames, %d bones animated, %d keys' % (action, frames, len(tracks),
            sum(len(k) for tr in tracks for ch in (tr.rotation, tr.location, tr.scale) for k in ch)))

    # Its fire, gas and sparkles: PBR's own particle files on its emitter nodes (kind 7: Charmander's ef_o, Ponyta's
    # ef_fireNeck...), for the port to play as PBR does (pbrfx.py, port_src/pbrfx_core.inc), on the bones those nodes become
    gpt1 = pbrfx.blob([(position[n.index], n.effect_file) for n in order if n.kind == 7 and n.effect_file])
    if gpt1:
        emitters = {n.index: position[n.index] for n in order if n.kind == 7 and n.effect_file}
        for action, anim_set in zip(used_actions[:body_actions], animation_sets):
            index = actions.index(action)
            visible = {}
            for i in emitters:
                channel = next((c['keys'] for c in nodes[i].channels.get(index, []) if c['component'] == 3 and c['keys']), None)
                if channel:
                    visible[i] = [1 if evaluate(channel, f / FPS) >= 0.5 else 0 for f in range(lengths[action])]
            given = pbrfx.keys(skeleton['actions'][index], emitters, visible, lengths[action], FPS)
            if given:
                anim_set.particle_keys = given
        log('  particles: %d bytes on %s' % (len(gpt1), ', '.join(sorted(
            names[n.index] for n in order if n.kind == 7 and n.effect_file))))
    ir_model = IRModel(name=name, bones=bones, meshes=meshes, bone_animations=animation_sets)
    scene = IRScene(models=[ir_model], lights=[], cameras=[], fogs=[])

    # The PKX header (Colosseum's): slots, timing, body map, head bone
    bone_names = [b.name for b in bones]
    body = []
    for key in BODY_MAP_KEYS:
        chosen = pick(bone_names, BODY_MAP_PRIORITY[key]) or bone_names[0]
        body.append(bone_names.index(chosen))
    head = body[BODY_MAP_KEYS.index('mouth')]
    header = PKXHeader(is_xd=False)
    header.anim_section_count = len(SLOTS)
    header.particle_orientation = -1   # no particles, as retail models without them have
    header.head_bone_index = head
    # PBR's eye actions where it has them (the game blinks at random when idle, closes the eyes for sleep, opens them on
    # waking); -1, as retail models without them have, where not
    header.colo_part_anim_refs = [used_actions.index(a) if a else -1 for a in eye_actions]
    header.colo_unknown_10 = 5
    header.colo_unknown_14 = -1
    header.type_id = 12
    entries = []
    for kind, chosen in slot_actions:
        if chosen:
            subs = [SubAnim(motion_type=0, anim_index=used_actions.index(a)) for a in chosen]
            # PBR's own times for an action (start, hit, end) where the game wants them
            t = [times[a] for a in chosen]
            d = [durations[a] for a in chosen]
            hit = [x[1] if 0 < x[1] <= x[2] else x[2] / 2 for x in t]
            timing = {2: (d[0], 0.0, 0.0, 0.0), 4: (t[0][0] if 0 < t[0][0] < hit[0] else hit[0] / 2, hit[0], d[0], 0.0),
                      3: (hit[0], d[0], 0.0, 0.0), 5: (hit[0], d[0], hit[-1], d[-1])}[kind]
        else:
            subs, timing = [SubAnim(motion_type=1, anim_index=0)], (0.0, 0.0, 0.0, 0.0)
        entries.append(AnimMetadataEntry(anim_type=kind, sub_anim_count=len(subs), damage_flags=0, timing=timing,
                                         body_map_bones=list(body), sub_anims=subs, terminator=1))
    header.anim_entries = entries

    if os.environ.get('PBR2PKX_DUMP'):   # development aid: the IR and header, for variant.py
        import pickle
        pickle.dump({'ir': scene, 'header': header, 'shiny': None}, open(os.environ['PBR2PKX_DUMP'], 'wb'))
    log_ = StubLogger()
    if not reuse:   # as they are now: compose changes some of them where they are (units to GameCube units)
        made['bones'] = _clone_bone_fields(made['bones'])
        made['tracks'] = _clone_tracks(made['tracks'])
    boundbox.given = (ir_model, reuse['box']) if reuse else None
    roots, sections = compose_scene(scene, {}, log_)
    made['box'] = boundbox.last[1] if boundbox.last and boundbox.last[0] is ir_model else None
    boundbox.given = boundbox.last = None
    dat = serialize(roots, sections, log_)
    pkx = package_output(dat, name + '.pkx', {}, log_, shiny_params=None, pkx_header=header)
    if gpt1:
        pkx = particles.with_gpt1(pkx, gpt1)
    log('  %d bones, %d meshes (%d triangles), %d animations, %d textures: %d bytes' % (
        len(bones), len(meshes), sum(len(m.faces) for m in meshes), len(animation_sets), len(images), len(pkx)))
    return pkx, made


if __name__ == '__main__':
    src, out = sys.argv[1], sys.argv[2]
    open(out, 'wb').write(convert(open(src, 'rb').read(), os.path.splitext(os.path.basename(out))[0]))
