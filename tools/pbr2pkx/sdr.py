"""Battle Revolution's .sdr models (a Pokémon's skeleton, skinned meshes, textures and animations), read into plain
Python data. Big-endian; every pointer is an offset from the file's start.

The layout was learnt from bgsamm's pbr-models-import-export Blender add-on (its importer is the reference for which
field sits where); this reader is written separately from it.

File header: +0x08 skeleton list, +0x0C texture list, +0x14 material list, +0x18 u16 skeleton count,
+0x1A u16 texture count, +0x1E u16 material count.
Texture: +0x00 u16 width, +0x02 u16 height, +0x08 u32 format (the GS codes: 0x45 RGBA8, 0xB0 CMPR...), +0x0C palette
format, +0x10/+0x14 wrap S/T, +0x28 image offset from the texture, +0x48 palette address, +0x4C image size.
Material: +0x00 name, +0x18 its textures (four slots), +0x2C a texture coordinate block for each (+0 u8 GX texgen
type, +1 u8 its source: 4 the mesh's first UV set, 5 its second, 6 its third, 1 the normal, for a reflection),
+0x04/+0x08 f32 its U and V offsets and +0x10/+0x14 scales: read at UV x scale + offset), +0x40 its TEV stages (+0 u16
the stage's kind: 0 the texture as it is, 1 a decal laid over the stages before by its alpha; +4 u8 the texture, +5 u8
its coordinate block), +0x5C u8 how many stages, +0x5D u8 flags (0x01 lit, 0x02 adds the emission colour, 0x04 its second colour
channel: a specular highlight, or the reflection; not the culling, which is the part's; 0x40 drawn solid: the
see-through effects are 0x81 and 0x82), +0x6E u8 the texture coordinate and +0x6F u8 the slot of the texture the
emission is added through (0xFF at +0x6E: none, the colour alone; PBR's TEV, at 801ED1B0 in its main.dol, adds a stage
after the lighting: the colour before plus the emission times that texture), +0x76 u8 the texture slot it reflects
(0xFF none; that slot's texgen reads the normal), +0x78 the reflection's colour, or with no reflection the specular
colour, +0x7C f32 the shininess, +0x74 u8 the slot of a texture the highlight is masked by (0xFF none): main.dol at
801EF3D4 gives a 0x04 material with no reflection a second channel lit by the specular lights, its material colour
+0x78 and each light's shininess +0x7C, and 801ED3E0 adds it after the lighting (CPREV + RASC, times the mask's colour)
as HSD's RENDER_SPECULAR does; +0x60 ambient, +0x64 diffuse and +0x70 emission colours (RGBA8), +0x84 its animation
(channels as a node's: component 20 moves a texture, axis 1 U and
2 V, the channel its slot, and 22 scales it; the tx_* actions, and the others too, slide an eye or mouth over the
frames of its texture: the texture is read at the mesh's UV plus that). Learnt here from the models themselves
(bgsamm's importer reads only the first texture): Bonsly's face is its body's second and third textures, decals on its
second and third UV sets; Dusknoir's eyes and Infernape's fire have no texture, only their colours.
Skeleton: +0x00 name, +0x06 u16 bone count, +0x08 u16 action count, +0x0C actions (0x30 each: name, then three f32
times: start of the act, its hit, its end),
+0x10 root node.
Node: +0x00 kind (2 a joint with a bind pose, 3 a skin node holding a mesh, 7 a particle emitter: its particle file
at +0x34, read_effect_size), +0x04 name, +0x08 u16 index,
+0x0A u16 flags, +0x0C/+0x10/+0x14 pointers to translate / rotate (Euler XYZ radians) / scale, +0x18 pivots,
+0x20 animation, +0x24 first child, +0x28 next sibling. A joint: +0x34 its joint orient (Euler XYZ), +0x44 its 3x4
inverse bind matrix. A skin node: +0x30 its mesh.
Mesh: +0x00 u16 flags (PBR's main.dol, 801f55e4 and 801f8d58: 0x0200 drawn with its materials, 0x0800 casting a
shadow, and the rest of every mesh draws both, 0x0A00; 0x0040 or 0x0080 turned to the camera, read_billboard),
+0x02 u16 vertex count, +0x08 vertices (position then normal, floats, in the part's stride), +0x0C weights,
+0x04 u32 how many UV sets, +0x14 the UV sets (8 bytes each: +0 address, +4 u16 count), +0x18 first part. Part: +0x00 u32
1 for one drawn in PBR's default render state, 2 in its blended one (read_blended), 0 for one with its own at +0x04 (GX settings: +0 blend mode, source
and destination factors as GX's: 1 blends, 4 SRCALPHA, then 5 INVSRCALPHA or 1 ONE, read_additive; +4 depth test...,
+0x0F its cull mode, 0 none or 2 back faces; read_cull), +0x08 material,
+0x0C u16 primitive count, +0x10 vertex attributes (8 bytes each: attribute, ..., stride at +5; 0xFF ends them), +0x14 primitives (GX-style:
u8 opcode, u16 count, then one u16 index per attribute), +0x1C next part.
"""
import math
import struct

import pbrfx

GX_VA_POS, GX_VA_NRM, GX_VA_TEX0, GX_VA_NBT = 0x9, 0xA, 0xD, 0x19   # TEX1, TEX2 follow TEX0
QUADS, TRIANGLES, STRIP = 0x80, 0x90, 0x98
FORMATS = {0x00: 8, 0x01: 9, 0x30: 10, 0x40: 0, 0x41: 2, 0x42: 1, 0x43: 3, 0x44: 4, 0x45: 6, 0x90: 5, 0xB0: 14}   # GS code -> GX
PALETTES = {0: None, 1: 0, 2: 1, 3: 2}                                                                       # -> GX TLUT format
KEY_TYPES = {0: 'f32', 2: 'quat', 5: 'u8', 6: 's8', 7: 'u16', 8: 's16'}


class Reader:
    def __init__(self, data):
        self.d = data

    def u8(self, at): return self.d[at]
    def u16(self, at): return struct.unpack_from('>H', self.d, at)[0]
    def u32(self, at): return struct.unpack_from('>I', self.d, at)[0]
    def f32(self, at): return struct.unpack_from('>f', self.d, at)[0]
    def vec(self, at, n=3): return struct.unpack_from('>%df' % n, self.d, at)

    def string(self, at):
        end = self.d.index(0, at)
        return self.d[at:end].decode('latin1')


class Node:
    def __init__(self):
        self.children = []
        self.parent = None
        self.mesh = None
        self.channels = {}   # action index -> list of channel dicts
        self.effect_size = None   # an emitter's (kind 7) particles' size, read_effect_size
        self.effect_file = None   # and its particle file with what it refers to (pbrfx.copy), for the port to play


def read_effect_size(r, at):
    """The size of the first particles an emitter node's particle file makes, or None. The file (0x01F056DA, version
    0x30009 here; XD reads 0x30002): +0x08 u16 how many data entries, +0x0A u16 how many resources (12 bytes each
    from +0x10), then the entries (16 bytes: a tag, s32 its type, 0 an emitter and 1 particles, its offset, the next);
    particles have their size at +0x04 (Charmander's tail flame 0.4, Ponyta's mane 1.2)."""
    if r.u32(at) != 0x01F056DA:
        return None
    entries, resources = r.u16(at + 8), r.u16(at + 0x0A)
    base = at + 0x10 + resources * 12
    for i in range(entries):
        if r.u32(base + i * 16 + 4) == 1:
            size = r.f32(at + r.u32(base + i * 16 + 8) + 4)
            return size if 0 < size < 100 else None
    return None


def read_texture(r, at):
    width, height, fmt, pal_fmt = r.u16(at), r.u16(at + 2), r.u32(at + 8), r.u32(at + 0x0C)
    image = at + r.u32(at + 0x28)
    size = r.u32(at + 0x4C)
    palette_at = r.u32(at + 0x48)
    return {'width': width, 'height': height, 'format': fmt, 'gx_format': FORMATS.get(fmt), 'palette_format': PALETTES.get(pal_fmt),
            'wrap': (r.u32(at + 0x10), r.u32(at + 0x14)), 'data': r.d[image:image + size],
            'palette': r.d[palette_at:palette_at + 2 * 256] if palette_at else None, 'palette_at': palette_at}


_KEY_HDR = struct.Struct('>IIH6xIHH').unpack_from
_KEY_REC = struct.Struct('>HHHHf').unpack_from
_F32_UNPACK = struct.Struct('>f').unpack_from
_VEC4_UNPACK = struct.Struct('>4f').unpack_from
_VAL_FMT = {
    'f32': (4, _F32_UNPACK),
    'u8': (1, struct.Struct('>B').unpack_from),
    's8': (1, struct.Struct('>b').unpack_from),
    'u16': (2, struct.Struct('>H').unpack_from),
    's16': (2, struct.Struct('>h').unpack_from),
}
_INTERP_NAMES = ('constant', 'linear', 'bezier')


def read_keys(r, at, kind, exponent):
    """One channel's keyframes: (time in seconds, value, slope in, slope out, interpolation)."""
    d = r.d
    values, slopes, value_count, keys_at, key_count, rate_word = _KEY_HDR(d, at)
    scale = 1.0 if kind in ('f32', 'quat') else 1.0 / (1 << exponent)
    keys = []
    append = keys.append
    if kind == 'quat':
        v4 = _VEC4_UNPACK
        if key_count:
            k_unpack = _KEY_REC
            inames = _INTERP_NAMES
            k = keys_at
            for _ in range(key_count):
                interp, vi, left, right, time = k_unpack(d, k)
                k += 0xC
                sl = v4(d, slopes + left * 16) if slopes else (0, 0, 0, 0)
                sr = v4(d, slopes + right * 16) if slopes else (0, 0, 0, 0)
                append((time, v4(d, values + vi * 16), sl, sr, inames[interp if interp < 2 else 2]))
        elif value_count:
            rate = rate_word & 0xFF or 30
            inv_rate = 1.0 / rate
            for i in range(value_count):
                append(((i - 0.5) * inv_rate, v4(d, values + i * 16), 0.0, 0.0, 'constant'))
        return keys

    size, v_unpack = _VAL_FMT[kind]
    if key_count:
        k_unpack = _KEY_REC
        f32 = _F32_UNPACK
        inames = _INTERP_NAMES
        k = keys_at
        if slopes:
            for _ in range(key_count):
                interp, vi, left, right, time = k_unpack(d, k)
                k += 0xC
                append((time, v_unpack(d, values + vi * size)[0] * scale,
                        f32(d, slopes + left * 4)[0], f32(d, slopes + right * 4)[0],
                        inames[interp if interp < 2 else 2]))
        else:
            for _ in range(key_count):
                interp, vi, left, right, time = k_unpack(d, k)
                k += 0xC
                append((time, v_unpack(d, values + vi * size)[0] * scale,
                        0.0, 0.0, inames[interp if interp < 2 else 2]))
    elif value_count:
        rate = rate_word & 0xFF or 30
        off = values
        for i in range(value_count):
            append(((i - 0.5) / rate, v_unpack(d, off)[0] * scale, 0.0, 0.0, 'constant'))
            off += size
    return keys


def read_channels(r, at, node):
    while at:
        action, count, curves = r.u16(at), r.u16(at + 2), r.u32(at + 4)
        out = node.channels.setdefault(action, [])
        for i in range(count):
            c = curves + i * 0x10
            component, axis, channel, kind = r.u8(c + 1), r.u8(c + 2), r.u8(c + 3), r.u8(c + 6)
            out.append({'component': component, 'axis': axis, 'channel': channel, 'kind': KEY_TYPES.get(kind, kind),
                        'keys': read_keys(r, r.u32(c + 8), KEY_TYPES.get(kind), r.u8(c + 7)) if kind in KEY_TYPES else []})
        at = r.u32(at + 0x0C)


def read_weights(r, at, vertex_count):
    """Each vertex's bones and weights, as [(bone index, weight)], in vertex order."""
    weights = []
    n, runs = r.u16(at), r.u32(at + 4)
    for i in range(n):
        count, bone = r.u16(runs + i * 4), r.u16(runs + i * 4 + 2)
        weights += [[(bone, 1.0)] for _ in range(count)]
    n, pairs, amounts = r.u16(at + 8), r.u32(at + 0x0C), r.u32(at + 0x10)
    used = 0
    for i in range(n):
        count, a, b = r.u16(pairs + i * 6), r.u16(pairs + i * 6 + 2), r.u16(pairs + i * 6 + 4)
        for j in range(count):
            w = r.u16(amounts + (used + j) * 2) / 0xFFFF
            weights.append([(a, w), (b, 1.0 - w)])
        used += count
    n, extra = r.u16(at + 0x14), r.u32(at + 0x18)
    for i in range(n):
        e = extra + i * 10
        vertex, a, b, wa, wb = r.u16(e), r.u16(e + 2), r.u16(e + 4), r.u16(e + 6) / 0xFFFF, r.u16(e + 8) / 0xFFFF
        rest = 1.0 - wa - (wb if b != 0xFFFF else 0.0)
        merged = [(bone, w * rest) for bone, w in weights[vertex]] + [(a, wa)] + ([(b, wb)] if b != 0xFFFF else [])
        weights[vertex] = merged
    if len(weights) != vertex_count:
        raise ValueError('weights cover %d vertices of %d' % (len(weights), vertex_count))
    return weights


def read_cull(r, part):
    """Whether PBR culls a mesh part's back faces. A part with its own render state (part +0x00 is 0, the state at
    +0x04) says so at the state's +0x0F, GX's cull mode: 0 none (Ninjask's wings, sheets seen from both sides), 2 the
    back faces (299 and 55 parts of the game's own Pokémon); every other part is drawn in GX's default, back faces
    culled (Charizard's wings are two sheets back to back, and drawn from both sides the inside of the back one showed
    through the front one at the tips)."""
    state = r.u32(part + 4) if r.u32(part) == 0 else 0
    return r.u8(state + 0x0F) == 2 if state else True


def read_additive(r, part):
    """Whether PBR adds a mesh part to what's behind it: its own render state (read_cull) blends (+0, 1) with a
    destination factor of ONE (+2). Manaphy's glowing discs, Cresselia's rings and the light of Cyndaquil, Chinchou and
    Lanturn: drawn over them by their alpha, the black around a glow was a black ring."""
    state = r.u32(part + 4) if r.u32(part) == 0 else 0
    return bool(state) and r.u8(state) == 1 and r.u8(state + 2) == 1


def read_blended(r, part):
    """Whether PBR blends a mesh part by its alpha. A part's +0x00 picks its render state: 0 its own at +0x04, which
    blends where its +4 is set and its +0 is 1 (801efce8), and 1 or 2 one of two PBR fills in as it starts (801e6214,
    given to the parts as they load at 801e6e2c): 1 not blended, 2 blended (+0 1, SRCALPHA, INVSRCALPHA), drawn with
    the see-through parts (801f1fd0). Sableye's light round its eyes is 2, an I8 texture whose grey is its alpha:
    black but for the glow, so drawn solid it was a black mask over its face."""
    kind = r.u32(part)
    state = r.u32(part + 4) if kind == 0 else 0
    return kind == 2 or bool(state) and r.u8(state + 4) != 0 and r.u8(state) == 1


def read_billboard(r, at):
    """How PBR turns a mesh to the camera: its flags' 0x40 ('facing') or 0x80 ('upright'), or None. 801f55e4 makes
    them the object's flags 4 and 4 | 8, and 801f5468 draws such a mesh with 801e35c4's matrix: its own position and
    scale, turned as the camera is (4), or turned about one axis toward where the camera is (8). They are cards and
    domes, flat or facing +Z in the node's own space: Jumpluff's three cotton puffs (a card with a white sphere
    behind it, drawn too, whose front shows through the card's middle), Sceptile's and Breloom's seeds, Skitty's and
    Delcatty's tails, Grumpig's pearls, Ampharos's tail light, Spiritomb's souls, Anorith's eyes, Gastly's gas, Grimer's
    and Muk's drips, Magcargo's, the lights of Chinchou, Lanturn and Manaphy, and Stantler's orbs (0x80)."""
    flags = r.u8(at + 1)
    return 'upright' if flags & 0x80 else 'facing' if flags & 0x40 else None


def read_mesh(r, at, materials):
    parts = []
    p = r.u32(at + 0x18)
    while p:
        attrs, a = [], r.u32(p + 0x10)
        strides = {}
        while r.u8(a) != 0xFF:
            attrs.append(r.u8(a))
            strides[r.u8(a)] = r.u8(a + 5)
            a += 8
        prims, q = [], r.u32(p + 0x14)
        for _ in range(r.u16(p + 0x0C)):
            op, count = r.u8(q), r.u16(q + 1)
            q += 3
            verts = []
            for _ in range(count):
                idx = {}
                for attr in attrs:
                    idx[attr] = r.u16(q)
                    q += 2
                verts.append(idx)
            prims.append((op, verts))
        parts.append({'material': materials.get(r.u32(p + 8)), 'attrs': attrs, 'strides': strides, 'primitives': prims,
                      'cull_back': read_cull(r, p), 'additive': read_additive(r, p),
                      'blended': read_blended(r, p)})
        p = r.u32(p + 0x1C)
    count, base = r.u16(at + 2), r.u32(at + 8)
    stride = next((pt['strides'][GX_VA_POS] for pt in parts if GX_VA_POS in pt['strides']), 24)
    positions = [r.vec(base + i * stride) for i in range(count)]
    normals = [r.vec(base + i * stride + 0x0C) for i in range(count)] if stride >= 24 else None
    uv_sets = []   # the mesh's UV sets, each indexed by its own attribute (TEX0, TEX1...)
    uv_layer = r.u32(at + 0x14)
    for k in range(min(r.u32(at + 4), 8) if uv_layer else 0):
        tstride = next((pt['strides'][GX_VA_TEX0 + k] for pt in parts if GX_VA_TEX0 + k in pt['strides']), 0)
        if not tstride:
            break
        uv_at, uv_count = r.u32(uv_layer + k * 8), r.u16(uv_layer + k * 8 + 4)
        uv_sets.append([r.vec(uv_at + i * tstride, 2) for i in range(uv_count)])
    uvs = uv_sets[0] if uv_sets else None
    weights_at = r.u32(at + 0x0C)
    return {'positions': positions, 'normals': normals, 'uvs': uvs, 'uv_sets': uv_sets, 'parts': parts,
            'billboard': read_billboard(r, at), 'shadow': bool(r.u16(at) & 0x0800),
            'weights': read_weights(r, weights_at, count) if weights_at else None}


def read_node(r, at, nodes, meshes, materials):
    while at:
        node = Node()
        node.kind, node.name, node.index, node.flags = r.u32(at), r.string(r.u32(at + 4)), r.u16(at + 8), r.u16(at + 0x0A)
        node.bone_flags = r.u32(at + 0x30) if node.kind == 2 else 0   # a joint's own flags (a skin node has its mesh there)
        t, ro, s, pv = r.u32(at + 0x0C), r.u32(at + 0x10), r.u32(at + 0x14), r.u32(at + 0x18)
        node.translate = r.vec(t) if t else (0.0, 0.0, 0.0)
        node.rotate = r.vec(ro) if ro else (0.0, 0.0, 0.0)
        node.scale = r.vec(s) if s else (1.0, 1.0, 1.0)
        node.pivots = r.vec(pv, 12) if pv else None
        node.orient = r.vec(at + 0x34) if node.kind == 2 else (0.0, 0.0, 0.0)
        node.inverse_bind = [list(r.vec(at + 0x44 + row * 16, 4)) for row in range(3)] + [[0.0, 0.0, 0.0, 1.0]] if node.kind == 2 else None
        if node.kind == 7 and r.u32(at + 0x34):
            node.effect_size = read_effect_size(r, r.u32(at + 0x34))
            node.effect_file = pbrfx.copy(r.d, r.u32(at + 0x34))
        nodes[node.index] = node
        anim = r.u32(at + 0x20)
        if anim:
            read_channels(r, anim, node)
        if node.kind == 3:
            mesh_at = r.u32(at + 0x30)
            if mesh_at and r.u32(mesh_at + 0x18):
                if mesh_at not in meshes:
                    meshes[mesh_at] = read_mesh(r, mesh_at, materials)
                node.mesh = meshes[mesh_at]
        child = r.u32(at + 0x24)
        if child:
            first = len(nodes)
            for c in read_node(r, child, nodes, meshes, materials):
                c.parent = node
                node.children.append(c)
        yield node
        at = r.u32(at + 0x28)


def read_sdr(data):
    r = Reader(data)
    textures = {}
    tex_list, tex_count = r.u32(0x0C), r.u16(0x1A)
    for i in range(tex_count):
        t = r.u32(tex_list + i * 4)
        textures[t] = read_texture(r, t)
    materials = {}
    mat_list, mat_count = r.u32(0x14), r.u16(0x1E)
    for i in range(mat_count):
        m = r.u32(mat_list + i * 4)
        slots = [textures.get(r.u32(m + 0x18 + 4 * k)) for k in range(4)]
        # each texture's coordinates: its texgen (type, source); each TEV stage: (kind, texture, coordinate block)
        blocks = [r.u32(m + 0x2C + 4 * k) for k in range(4)]
        texgens = [(r.u8(g), r.u8(g + 1)) if g else None for g in blocks]
        # and where it puts the texture: read at UV x scale + offset (+0x04 U offset, +0x08 V, +0x0C a turn, always 0
        # in these models, +0x10 U scale, +0x14 V), (1, 1, 0, 0) for none. Maya's place2dTexture, V already down as
        # GX's: a V scale s comes with a V offset of 1 - s
        placements = [(r.f32(g + 0x10), r.f32(g + 0x14), r.f32(g + 4), r.f32(g + 8)) if g else (1.0, 1.0, 0.0, 0.0)
                      for g in blocks]
        stages = [(r.u16(t), r.u8(t + 4), r.u8(t + 5)) for t in (r.u32(m + 0x40 + 4 * k) for k in range(r.u8(m + 0x5C)))
                  if t]
        rgba = lambda at: tuple(r.u8(at + c) / 255 for c in range(4))
        materials[m] = {'name': r.string(r.u32(m)), 'texture': slots[0], 'textures': slots, 'texgens': texgens,
                        'placements': placements,
                        'stages': stages, 'flags': r.u8(m + 0x5D), 'ambient': rgba(m + 0x60), 'diffuse': rgba(m + 0x64),
                        # its TEV colour swap (+0x59 on; +0x0C the channel each of R, G, B, A reads), or None: how most
                        # shiny models change colour, the textures being the normal model's (Magikarp's 0, 0, 2, 3 gold)
                        'swap': tuple(r.u8(m + 0x0C + k) for k in range(4)) if r.u8(m + 0x59) & 1 else None,
                        'emission': rgba(m + 0x70),
                        # the texture the emission is added through: (coordinate, slot), or None for the colour alone
                        'glow': None if r.u8(m + 0x6E) == 0xFF else (r.u8(m + 0x6E), r.u8(m + 0x6F)),
                        # the texture slot PBR reflects (its texgen reads the normal: a sphere map), or None, and the
                        # colour that scales the reflection
                        'reflection': None if r.u8(m + 0x76) == 0xFF else r.u8(m + 0x76), 'reflection_color': rgba(m + 0x78),
                        # with flag 0x04 and no reflection, the colour above is a specular highlight's, this its
                        # shininess (GXInitLightShininess's), and the texture slot that masks it or None
                        'shininess': r.f32(m + 0x7C), 'specular_mask': None if r.u8(m + 0x74) == 0xFF else r.u8(m + 0x74),
                        'channels': {}}
        anim = r.u32(m + 0x84)
        if anim:
            holder = Node()
            read_channels(r, anim, holder)
            materials[m]['channels'] = holder.channels
    skeletons = []
    sk_list, sk_count = r.u32(0x08), r.u16(0x18)
    for i in range(sk_count):
        s = r.u32(sk_list + i * 4)
        # An action: +0x00 name, then three times in seconds (where it starts to act, where it hits, its end)
        # and its effect lists (pbrfx.keys): +0x1C the nodes whose particles it starts, +0x20 those it stops, +0x24 and
        # +0x26 u16 how many; 8 bytes each: f32 seconds into the action, u16 the node's index
        def effects(at, count):
            return [(r.f32(at + 8 * k), r.u16(at + 8 * k + 4)) for k in range(count)] if at else []
        actions = [{'name': r.string(r.u32(a)), 'times': r.vec(a + 4), 'starts': effects(r.u32(a + 0x1C), r.u16(a + 0x24)),
                    'stops': effects(r.u32(a + 0x20), r.u16(a + 0x26))}
                   for a in (r.u32(s + 0x0C) + j * 0x30 for j in range(r.u16(s + 8)))]
        nodes, meshes = {}, {}
        roots = list(read_node(r, r.u32(s + 0x10), nodes, meshes, materials))
        skeletons.append({'name': r.string(r.u32(s)), 'bone_count': r.u16(s + 6), 'actions': actions, 'nodes': nodes,
                          'roots': roots, 'meshes': list(meshes.values())})
    return {'textures': list(textures.values()), 'materials': list(materials.values()), 'skeletons': skeletons,
            'precomputed_pivots': r.u8(0) < 1 or r.u16(2) < 3 or r.u8(4) == 0}


if __name__ == '__main__':
    import sys
    from collections import Counter
    sdr = read_sdr(open(sys.argv[1], 'rb').read())
    print('textures', [(t['width'], t['height'], hex(t['format']), t['palette_format']) for t in sdr['textures']])
    print('materials', [(m['name'], m['texture'] and (m['texture']['width'], m['texture']['height'])) for m in sdr['materials']])
    print('precomputed pivots', sdr['precomputed_pivots'])
    for sk in sdr['skeletons']:
        nodes = sk['nodes']
        print('skeleton', sk['name'], 'bones', sk['bone_count'], 'nodes', len(nodes), 'roots', len(sk['roots']), 'meshes', len(sk['meshes']))
        print('  kinds', Counter(n.kind for n in nodes.values()), 'pivots on', sum(1 for n in nodes.values() if n.pivots))
        print('  actions', [(a['name'], tuple(round(x, 3) for x in a['times'])) for a in sk['actions']])
        kinds = Counter((c['component'], c['axis'], c['channel'], c['kind']) for n in nodes.values() for chans in n.channels.values() for c in chans)
        print('  channels (component, axis, channel, kind)', dict(kinds))
        for m in sk['meshes']:
            print('  mesh verts', len(m['positions']), 'uvs', m['uvs'] and len(m['uvs']), 'parts', len(m['parts']),
                  'attrs', m['parts'][0]['attrs'], 'weights', m['weights'] and Counter(len(w) for w in m['weights']))
        def walk(n, depth=0):
            if depth < 4 or n.kind == 3:
                print('   ' + '  ' * depth, n.index, n.kind, n.name, 'T', tuple(round(x, 2) for x in n.translate), 'R', tuple(round(x, 2) for x in n.rotate),
                      'O', tuple(round(x, 2) for x in n.orient), 'mesh' if n.mesh else '')
            for c in n.children:
                walk(c, depth + 1)
        for root in sk['roots']:
            walk(root)
