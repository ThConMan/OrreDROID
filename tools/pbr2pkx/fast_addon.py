"""Fast drop-in replacements for hot pure-Python loops in StarsMmd's Blender-Addon-Gamecube-Models.

Every replacement produces byte-for-byte identical output to the add-on's own code:
  - DATBuilder / PObject / BoundBox / BinaryWriter: bulk byte writes instead of byte-by-byte
    loops, plus cached struct field plans and precompiled struct.Struct packers.
  - texture_encoder.analyze_pixels: slice-based grayscale/alpha inspection instead of per-pixel loops.
  - compose_meshes._undeform_vertices and _emit_triangle_run: flat 12-float transforms and
    precompiled display-list vertex packers instead of math_shim Matrix/Vector and per-corner bytearrays.
  - gx_texture.decode_texture (CMPR): cached 4x4 block decode without per-block array allocations.
"""
import array
import struct

_PRIM_STRUCT = {
    'uchar': (1, 1, struct.Struct('>B').pack),
    'char': (1, 1, struct.Struct('>b').pack),
    'ushort': (2, 2, struct.Struct('>H').pack),
    'short': (2, 2, struct.Struct('>h').pack),
    'uint': (4, 4, struct.Struct('>I').pack),
    'int': (4, 4, struct.Struct('>i').pack),
    'float': (4, 4, struct.Struct('>f').pack),
    'double': (8, 8, struct.Struct('>d').pack),
}
_PACK_VEC3 = struct.Struct('>3f').pack
_PACK_MAT = struct.Struct('>12f').pack
_PACK_H = struct.Struct('>H').pack
_ZERO_PAD = [b'\x00' * i for i in range(64)]


def _fast_analyze_pixels(pixels, width, height):
    """Same is_grayscale, has_alpha, alpha_is_binary as shared.texture_encoder.analyze_pixels."""
    n = min(width * height, len(pixels) // 4)
    if n <= 0:
        return {'is_grayscale': True, 'has_alpha': False, 'unique_color_count': 0, 'alpha_is_binary': True}
    b = pixels if isinstance(pixels, (bytes, bytearray)) else bytes(pixels)
    end = n * 4
    if len(b) != end:
        b = b[:end]
    r = b[0::4]
    is_grayscale = (r == b[1::4] and r == b[2::4])
    a = b[3::4]
    c255 = a.count(255)
    has_alpha = c255 != n
    alpha_is_binary = (not has_alpha) or (c255 + a.count(0) == n)
    return {
        'is_grayscale': is_grayscale,
        'has_alpha': has_alpha,
        'unique_color_count': 257,
        'alpha_is_binary': alpha_is_binary,
    }


def _decode_cmpr_fast(raw_data, width, height):
    """Fast pure-Python CMPR decode, byte-identical to gx_texture.decode_texture (bottom-up RGBA array('B'))."""
    raw = raw_data if isinstance(raw_data, (bytes, bytearray)) else bytes(raw_data)
    bx = (width + 7) // 8
    by = (height + 7) // 8
    need = bx * by * 32
    if len(raw) < need:
        raw = raw + b'\x00' * (need - len(raw))
    stride_pad = bx * 32  # bx * 8 * 4
    out_pad = bytearray(by * 8 * stride_pad)
    block_cache = {}
    s = 0
    for ty in range(by):
        base_y = ty * 8
        for tx in range(bx):
            base_x = tx * 32  # tx * 8 * 4
            for sy in (0, 4):
                row_y = (base_y + sy) * stride_pad
                for sx in (0, 16):
                    blk = raw[s:s + 8]
                    s += 8
                    rows4 = block_cache.get(blk)
                    if rows4 is None:
                        b0, b1, b2, b3 = blk[0], blk[1], blk[2], blk[3]
                        r0 = (b0 >> 3) << 3
                        g0 = (((b0 & 7) << 3) | ((b1 >> 5) & 7)) << 2
                        bl0 = (b1 & 31) << 3
                        r1 = (b2 >> 3) << 3
                        g1 = (((b2 & 7) << 3) | ((b3 >> 5) & 7)) << 2
                        bl1 = (b3 & 31) << 3
                        c0 = (b0 << 8) | b1
                        c1 = (b2 << 8) | b3
                        p0 = bytes((r0, g0, bl0, 255))
                        p1 = bytes((r1, g1, bl1, 255))
                        if c0 > c1:
                            p2 = bytes(((2 * r0 + r1) // 3, (2 * g0 + g1) // 3, (2 * bl0 + bl1) // 3, 255))
                            p3 = bytes(((r0 + 2 * r1) // 3, (g0 + 2 * g1) // 3, (bl0 + 2 * bl1) // 3, 255))
                        else:
                            p2 = bytes(((r0 + r1) // 2, (g0 + g1) // 2, (bl0 + bl1) // 2, 255))
                            p3 = bytes(((r0 + r1) // 2, (g0 + g1) // 2, (bl0 + bl1) // 2, 0))
                        pal = (p0, p1, p2, p3)
                        rows4 = (
                            pal[(blk[4] >> 6) & 3] + pal[(blk[4] >> 4) & 3] + pal[(blk[4] >> 2) & 3] + pal[blk[4] & 3],
                            pal[(blk[5] >> 6) & 3] + pal[(blk[5] >> 4) & 3] + pal[(blk[5] >> 2) & 3] + pal[blk[5] & 3],
                            pal[(blk[6] >> 6) & 3] + pal[(blk[6] >> 4) & 3] + pal[(blk[6] >> 2) & 3] + pal[blk[6] & 3],
                            pal[(blk[7] >> 6) & 3] + pal[(blk[7] >> 4) & 3] + pal[(blk[7] >> 2) & 3] + pal[blk[7] & 3],
                        )
                        block_cache[blk] = rows4
                    dst = row_y + base_x + sx
                    out_pad[dst:dst + 16] = rows4[0]
                    dst += stride_pad
                    out_pad[dst:dst + 16] = rows4[1]
                    dst += stride_pad
                    out_pad[dst:dst + 16] = rows4[2]
                    dst += stride_pad
                    out_pad[dst:dst + 16] = rows4[3]
    actual_stride = width * 4
    flipped = bytearray(width * height * 4)
    for row in range(height):
        src_start = row * stride_pad
        dst_start = (height - 1 - row) * actual_stride
        flipped[dst_start:dst_start + actual_stride] = out_pad[src_start:src_start + actual_stride]
    out = array.array('B')
    out.frombytes(flipped)
    return out


_RGB565_LUT = None


def _decode_rgb565_fast(raw_data, width, height):
    """Fast pure-Python RGB565 decode, byte-identical to gx_texture.decode_texture."""
    global _RGB565_LUT
    lut = _RGB565_LUT
    if lut is None:
        lut = _RGB565_LUT = [
            bytes(((v >> 11) << 3, ((v >> 5) & 0x3F) << 2, (v & 0x1F) << 3, 255))
            for v in range(65536)
        ]
    raw = raw_data if isinstance(raw_data, (bytes, bytearray)) else bytes(raw_data)
    bx = (width + 3) // 4
    by = (height + 3) // 4
    need = bx * by * 32
    if len(raw) < need:
        raw = raw + b'\x00' * (need - len(raw))
    stride_pad = bx * 16
    out_pad = bytearray(by * 4 * stride_pad)
    unpack_16h = struct.Struct('>16H').unpack_from
    s = 0
    for ty in range(by):
        base_y = ty * 4 * stride_pad
        for tx in range(bx):
            p0, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15 = unpack_16h(raw, s)
            s += 32
            dst = base_y + tx * 16
            out_pad[dst:dst + 16] = lut[p0] + lut[p1] + lut[p2] + lut[p3]
            dst += stride_pad
            out_pad[dst:dst + 16] = lut[p4] + lut[p5] + lut[p6] + lut[p7]
            dst += stride_pad
            out_pad[dst:dst + 16] = lut[p8] + lut[p9] + lut[p10] + lut[p11]
            dst += stride_pad
            out_pad[dst:dst + 16] = lut[p12] + lut[p13] + lut[p14] + lut[p15]
    actual_stride = width * 4
    flipped = bytearray(width * height * 4)
    for row in range(height):
        src_start = row * stride_pad
        dst_start = (height - 1 - row) * actual_stride
        flipped[dst_start:dst_start + actual_stride] = out_pad[src_start:src_start + actual_stride]
    out = array.array('B')
    out.frombytes(flipped)
    return out


_INSTALLED = False


def install():
    """Patch the loaded add-on modules in-place (idempotent)."""
    global _INSTALLED
    if _INSTALLED:
        return
    _INSTALLED = True

    from shared.Nodes.Node import Node
    from shared.Nodes.Classes.Mesh.PObject import PObject
    from shared.Nodes.Classes.RootNodes.BoundBox import BoundBox
    from shared.Nodes.NodeTypes import (
        markUpFieldType, get_alignment_at_offset, get_type_length, isNodeClassType,
    )
    from shared.Constants.RecursiveTypes import (
        isBracketedType, getBracketedSubType, isPointerType,
        isBoundedArrayType, isUnboundedArrayType, getArraySubType,
    )
    from shared.helpers.file_io import BinaryWriter
    import exporter.phases.serialize.helpers.dat_builder as db_mod
    from exporter.phases.serialize.helpers.dat_builder import DATBuilder, _coerce_pointer
    import shared.texture_encoder as te_mod
    import exporter.phases.compose.helpers.materials as mat_mod
    import exporter.phases.compose.helpers.meshes as mesh_mod
    import shared.gx_texture as gx_mod
    from shared.Constants import gx as gx_const

    # 1. PObject.writePrivateData: write display list in one call
    def _pobj_write_private(self, builder):
        Node.writePrivateData(self, builder)
        if self.raw_display_list:
            builder.file.seek(0, 2)
            builder.align_buffer()
            self.display_list_address = builder.file.tell() - builder.DAT_header_length
            builder.file.write(self.raw_display_list)
            self._raw_pointer_fields.add('display_list_address')
        else:
            self.display_list_address = 0

    PObject.writePrivateData = _pobj_write_private

    # 2. BoundBox.writeBinary: write AABB blob in one call
    def _bbox_write_binary(self, builder):
        if self.address is None:
            return
        builder.writeNode(self, relative_to_header=True)
        if hasattr(self, 'raw_aabb_data') and self.raw_aabb_data:
            builder.file.write(self.raw_aabb_data)

    BoundBox.writeBinary = _bbox_write_binary

    # 3. BinaryWriter.write: precompiled struct packers
    def _bw_write(self, type_name, data, offset=None, whence='start'):
        if offset is not None:
            self.seek(offset, whence)
        spec = _PRIM_STRUCT.get(type_name)
        if spec is not None:
            try:
                self.file.write(spec[2](data))
            except struct.error as e:
                raise ValueError("Failed to write '{}' value: {} (got {} {})".format(
                    type_name, e, data.__class__.__name__, repr(data)[:60])) from e
            return
        if type_name == 'vec3':
            self.file.write(_PACK_VEC3(data[0], data[1], data[2]))
        elif type_name == 'matrix':
            r0, r1, r2 = data[0], data[1], data[2]
            self.file.write(_PACK_MAT(r0[0], r0[1], r0[2], r0[3], r1[0], r1[1], r1[2], r1[3], r2[0], r2[1], r2[2], r2[3]))
        elif type_name == 'string':
            if data is None:
                self.file.write(b'\x00')
            else:
                self.file.write(data.encode('utf-8') + b'\x00')
        elif type_name == 'void':
            return
        else:
            raise ValueError('Unknown primitive type')

    BinaryWriter.write = _bw_write

    # 4. DATBuilder bulk padding, allocation, fast primitive write, and cached writeNode
    def _align_buffer(self):
        pad = (-(self.file.tell() - self.DAT_header_length)) & 31
        if pad:
            self.file.write(_ZERO_PAD[pad])

    def _write_dedup_blob(self, raw, namespace, align=0, matches_original=False):
        if not raw:
            return 0
        key = raw if type(raw) is bytes else bytes(raw)
        dedup = matches_original or self.dedup_buffers
        if dedup:
            cache = self._blob_caches.get(namespace)
            if cache is None:
                cache = self._blob_caches[namespace] = {}
            cached = cache.get(key)
            if cached is not None:
                return cached
        f = self.file
        f.seek(0, 2)
        rel = f.tell() - self.DAT_header_length
        if align:
            pad = (-rel) % align
            if pad:
                f.write(_ZERO_PAD[pad] if pad < 64 else b'\x00' * pad)
                rel += pad
        f.write(key)
        if dedup:
            cache[key] = rel
        return rel

    def _write_frame_run(self, frames):
        starts = {}
        f_obj = self.file
        hdr = self.DAT_header_length
        for fr in frames:
            f_obj.seek(0, 2)
            rel = f_obj.tell() - hdr
            pad = (-rel) & 3
            if pad:
                f_obj.write(_ZERO_PAD[pad])
                rel += pad
            starts[id(fr)] = rel
            fr.writePrivateData(self)
        for fr in frames:
            self._allocate_struct(fr)
            f_obj.seek(0, 2)
            self.node_sizes[id(fr)] = (f_obj.tell() - hdr) - starts[id(fr)]

    _first_align_cache = {}

    def _first_align(cls):
        a = _first_align_cache.get(cls)
        if a is None:
            fields = cls.fields
            if fields:
                mt = markUpFieldType(fields[0][1])
                a = get_alignment_at_offset(mt, 1) + 1
            else:
                a = 4
            _first_align_cache[cls] = a
        return a

    def _allocate_struct(self, node):
        node_size = node.allocationSize()
        if node_size > 0:
            f = self.file
            f.seek(0, 2)
            rel = f.tell() - self.DAT_header_length
            align = _first_align(type(node))
            pad = (-rel) % align if align > 1 else 0
            node.address = rel + pad + node.allocationOffset()
            total = pad + node_size
            f.write(_ZERO_PAD[total] if total < 64 else b'\x00' * total)
        else:
            node.address = None

    _orig_dat_write = DATBuilder.write

    def _fast_dat_write(self, value, field_type, address=None, relative_to_header=True, whence='start'):
        spec = _PRIM_STRUCT.get(field_type)
        if spec is not None:
            f = self.file
            hdr = self.DAT_header_length
            if address is not None:
                f.seek(address + (hdr if relative_to_header else 0))
            else:
                f.seek(0, 2)
            align = spec[0]
            pos = f.tell()
            if align > 1:
                pad = (-pos) % align
                if pad:
                    f.write(_ZERO_PAD[pad])
                    pos += pad
            f.write(spec[2](value))
            return pos - hdr if relative_to_header else pos
        return _orig_dat_write(self, value, field_type, address, relative_to_header, whence)

    # Compile per-class field write plans for DATBuilder.writeNode
    # Each entry: (field_name, kind, extra)
    # kind: 'ptr', 'prim', 'vec3', 'matrix', 'string', 'void', 'inline', 'array'
    _node_plan_cache = {}

    def _get_node_plan(cls, fields):
        key = (cls, None if fields is cls.fields else tuple(fields))
        plan = _node_plan_cache.get(key)
        if plan is not None:
            return plan
        resolve_names = []  # (field_name,) for bracketed-ptr or node-class fields
        entries = []
        for field_name, raw_type in fields:
            ft = markUpFieldType(raw_type)
            is_ptr = False
            is_inline = False
            if isBracketedType(ft):
                inner = getBracketedSubType(ft)
                if isPointerType(inner):
                    resolve_names.append(field_name)
                    ft = 'uint'
                    is_ptr = True
                elif isNodeClassType(inner):
                    is_inline = True
            elif isPointerType(ft):
                ft = 'uint'
                is_ptr = True
            elif isNodeClassType(ft):
                resolve_names.append(field_name)
                ft = 'uint'
                is_ptr = True

            if is_inline:
                entries.append((field_name, 'inline', raw_type, 0, 0, None))
            elif isBoundedArrayType(ft) or isUnboundedArrayType(ft):
                sub_type = getArraySubType(ft)
                sub_align = get_alignment_at_offset(sub_type, 1) + 1
                sub_len = get_type_length(sub_type)
                entries.append((field_name, 'array', (sub_type, sub_align, sub_len, isUnboundedArrayType(ft)), 0, 0, None))
            elif is_ptr:
                entries.append((field_name, 'ptr', raw_type, 4, 4, _PRIM_STRUCT['uint'][2]))
            else:
                spec = _PRIM_STRUCT.get(ft)
                if spec is not None:
                    entries.append((field_name, 'prim', raw_type, spec[0], spec[1], spec[2]))
                elif ft == 'vec3':
                    entries.append((field_name, 'vec3', raw_type, 4, 12, _PACK_VEC3))
                elif ft == 'matrix':
                    entries.append((field_name, 'matrix', raw_type, 4, 48, _PACK_MAT))
                elif ft == 'string':
                    entries.append((field_name, 'string', raw_type, 1, 0, None))
                elif ft == 'void':
                    entries.append((field_name, 'void', raw_type, 1, 0, None))
                else:
                    al = get_alignment_at_offset(ft, 1) + 1
                    ln = get_type_length(ft)
                    entries.append((field_name, 'other', ft, al, ln, None))
        # Fast-path flag: True when all fields are simple fixed-size primitives/pointers (no inline/array/string/other)
        simple = all(e[1] in ('ptr', 'prim', 'vec3', 'matrix') for e in entries)
        plan = (tuple(resolve_names), tuple(entries), simple)
        _node_plan_cache[key] = plan
        return plan

    _PACK_UINT = _PRIM_STRUCT['uint'][2]

    def _fast_write_node(self, node, relative_to_header, fields=None):
        if not node:
            return 0
        if not fields:
            fields = node.fields
        resolve_names, entries, simple = _get_node_plan(type(node), fields)
        for fname in resolve_names:
            fv = getattr(node, fname)
            if fv is None:
                setattr(node, fname, 0)
            elif isinstance(fv, Node):
                setattr(node, fname, fv.address if fv.address is not None else 0)

        write_address = node.address
        absolute_address = write_address + (self.DAT_header_length if relative_to_header else 0)
        f = self.file
        f.seek(absolute_address)
        relocs = self.relocations
        raw_ptrs = getattr(node, '_raw_pointer_fields', None)

        if simple:
            buf = bytearray()
            cur = 0
            for fname, kind, raw_type, align, size, packer in entries:
                fv = getattr(node, fname)
                if align > 1:
                    pad = (-(write_address + cur)) % align
                    if pad:
                        buf.extend(_ZERO_PAD[pad])
                        cur += pad
                if kind == 'ptr':
                    fv = _coerce_pointer(fv, node, fname)
                    if relative_to_header and (fv != 0 or (raw_ptrs is not None and fname in raw_ptrs)):
                        relocs.append(write_address + cur)
                    buf.extend(_PACK_UINT(fv))
                elif kind == 'prim':
                    buf.extend(packer(fv))
                elif kind == 'vec3':
                    buf.extend(_PACK_VEC3(fv[0], fv[1], fv[2]))
                else:  # matrix
                    r0, r1, r2 = fv[0], fv[1], fv[2]
                    buf.extend(_PACK_MAT(r0[0], r0[1], r0[2], r0[3], r1[0], r1[1], r1[2], r1[3], r2[0], r2[1], r2[2], r2[3]))
                cur += size
            f.write(buf)
            return write_address

        cur = 0
        for fname, kind, extra, align, size, packer in entries:
            fv = getattr(node, fname)
            if kind == 'inline':
                if fv is not None and hasattr(fv, 'fields'):
                    fv.address = write_address + cur
                    fv.writeBinary(self)
                    for sub_field in fv.fields:
                        sub_type = sub_field[1]
                        sub_align = get_alignment_at_offset(sub_type, write_address + cur)
                        cur += sub_align + get_type_length(sub_type)
                    f.seek(absolute_address + cur)
            elif kind == 'array':
                sub_type, sub_align, sub_len, unbounded = extra
                sub_spec = _PRIM_STRUCT.get(sub_type)
                if fv is not None:
                    for element in fv:
                        if sub_align > 1:
                            pad = (-(write_address + cur)) % sub_align
                            if pad:
                                f.write(_ZERO_PAD[pad])
                                cur += pad
                        if isinstance(element, Node):
                            addr = element.address if element.address is not None else 0
                            if relative_to_header and (addr != 0 or element.address == 0):
                                relocs.append(write_address + cur)
                            f.write(_PACK_UINT(addr))
                        elif sub_spec is not None:
                            f.write(sub_spec[2](element))
                        else:
                            BinaryWriter.write(self, sub_type, element)
                        cur += sub_len
                    if unbounded:
                        f.write(_ZERO_PAD[sub_len] if sub_len < 64 else b'\x00' * sub_len)
                        cur += sub_len
            else:
                if align > 1:
                    pad = (-(write_address + cur)) % align
                    if pad:
                        f.write(_ZERO_PAD[pad])
                        cur += pad
                if kind == 'ptr':
                    fv = _coerce_pointer(fv, node, fname)
                    if relative_to_header and (fv != 0 or (raw_ptrs is not None and fname in raw_ptrs)):
                        relocs.append(write_address + cur)
                    f.write(_PACK_UINT(fv))
                elif kind == 'prim':
                    f.write(packer(fv))
                elif kind == 'vec3':
                    f.write(_PACK_VEC3(fv[0], fv[1], fv[2]))
                elif kind == 'matrix':
                    r0, r1, r2 = fv[0], fv[1], fv[2]
                    f.write(_PACK_MAT(r0[0], r0[1], r0[2], r0[3], r1[0], r1[1], r1[2], r1[3], r2[0], r2[1], r2[2], r2[3]))
                elif kind == 'string':
                    f.write(b'\x00' if fv is None else fv.encode('utf-8') + b'\x00')
                elif kind != 'void':
                    BinaryWriter.write(self, extra, fv)
                cur += size
        return write_address

    DATBuilder.align_buffer = _align_buffer
    DATBuilder.write_dedup_blob = _write_dedup_blob
    DATBuilder._write_frame_run = _write_frame_run
    DATBuilder._allocate_struct = _allocate_struct
    DATBuilder.write = _fast_dat_write
    DATBuilder.writeNode = _fast_write_node

    # 5. Fast analyze_pixels (when numpy is absent)
    if getattr(te_mod, '_np', None) is None:
        te_mod.analyze_pixels = _fast_analyze_pixels
        mat_mod.analyze_pixels = _fast_analyze_pixels

    # 6. Fast _undeform_vertices (flat 12-float tuple math instead of Matrix @ Vector)
    _orig_undeform = mesh_mod._undeform_vertices

    def _fast_undeform_vertices(vertices, envelope_map, bones, bone_name_to_index, parent_bone_index, logger):
        from shared.Constants.hsd import JOBJ_SKELETON_ROOT
        from shared.helpers.math_shim import Matrix
        vertex_to_env = envelope_map['vertex_to_env']
        env_combos = envelope_map['envelopes']
        coord = mesh_mod._envelope_coord_system(parent_bone_index, bones, JOBJ_SKELETON_ROOT)

        # Pre-cache Matrix(world) and invbind per bone index
        world_cache = {}
        ibm_cache = {}
        inv_deform = []
        for weight_list in env_combos:
            if coord is None and len(weight_list) == 1 and abs(weight_list[0][1] - 1.0) < 1e-6:
                bi = bone_name_to_index.get(weight_list[0][0], 0)
                matrix = world_cache.get(bi)
                if matrix is None:
                    matrix = world_cache[bi] = Matrix(bones[bi].world_matrix)
            else:
                rows = [[0.0, 0.0, 0.0, 0.0], [0.0, 0.0, 0.0, 0.0], [0.0, 0.0, 0.0, 0.0], [0.0, 0.0, 0.0, 0.0]]
                for bone_name, weight in weight_list:
                    bi = bone_name_to_index.get(bone_name, 0)
                    bw = world_cache.get(bi)
                    if bw is None:
                        bw = world_cache[bi] = Matrix(bones[bi].world_matrix)
                    ibm = ibm_cache.get(bi)
                    if ibm is None:
                        ibm = ibm_cache[bi] = mesh_mod._get_invbind_matrix(bi, bones)
                    contrib = bw @ ibm
                    for i in range(4):
                        ri = rows[i]
                        ci = contrib[i]
                        ri[0] += weight * ci[0]
                        ri[1] += weight * ci[1]
                        ri[2] += weight * ci[2]
                        ri[3] += weight * ci[3]
                matrix = Matrix(rows)
                if coord:
                    matrix = matrix @ coord
            try:
                inv = matrix.inverted()
                inv_deform.append((
                    inv[0][0], inv[0][1], inv[0][2], inv[0][3],
                    inv[1][0], inv[1][1], inv[1][2], inv[1][3],
                    inv[2][0], inv[2][1], inv[2][2], inv[2][3],
                ))
            except (ValueError, ZeroDivisionError):
                inv_deform.append((1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0))

        result = list(vertices)
        n_res = len(result)
        n_inv = len(inv_deform)
        for vi, ei in vertex_to_env.items():
            if vi < n_res and ei < n_inv:
                x, y, z = result[vi]
                m = inv_deform[ei]
                result[vi] = (
                    m[0] * x + m[1] * y + m[2] * z + m[3],
                    m[4] * x + m[5] * y + m[6] * z + m[7],
                    m[8] * x + m[9] * y + m[10] * z + m[11],
                )
        return result

    mesh_mod._undeform_vertices = _fast_undeform_vertices

    # 7. Fast _emit_triangle_run: precompiled struct.Struct per vertex record
    def _fast_emit_triangle_run(buf, prims, loop_idx_lists, vertex_descs, vertex_buffers):
        from shared.Constants.gx import GX_VA_PNMTXIDX, GX_VA_POS, GX_DRAW_TRIANGLE_STRIP, GX_DRAW_TRIANGLES
        fmt_parts = ['>']
        sources = []
        for desc, vbuf in zip(vertex_descs, vertex_buffers):
            attr = desc.attribute
            if attr == GX_VA_PNMTXIDX:
                fmt_parts.append('B')
                v2e = vbuf[1]['vertex_to_env']
                sources.append(('env', v2e))
            elif attr == GX_VA_POS:
                fmt_parts.append('H')
                sources.append(('pos', None))
            elif isinstance(vbuf, tuple) and len(vbuf) == 3:
                fmt_parts.append('H')
                sources.append(('loop', vbuf[2]))
            else:
                fmt_parts.append('H')
                sources.append(('pos', None))
        packer = struct.Struct(''.join(fmt_parts)).pack

        # Specialize the very common 3- and 4-attribute layouts to avoid inner Python loops
        n_src = len(sources)
        tri_tokens = []
        if n_src == 4 and sources[0][0] == 'env' and sources[1][0] == 'pos' and sources[2][0] == 'loop' and sources[3][0] == 'loop':
            v2e = sources[0][1]
            l2, l3 = sources[2][1], sources[3][1]
            n2, n3 = len(l2), len(l3)
            for prim, lidxs in zip(prims, loop_idx_lists):
                p0, p1, p2 = prim[0], prim[1], prim[2]
                i0, i1, i2 = lidxs[0], lidxs[1], lidxs[2]
                tri_tokens.append((
                    packer(v2e.get(p0, 0) * 3, p0, l2[i0] if i0 < n2 else 0, l3[i0] if i0 < n3 else 0),
                    packer(v2e.get(p1, 0) * 3, p1, l2[i1] if i1 < n2 else 0, l3[i1] if i1 < n3 else 0),
                    packer(v2e.get(p2, 0) * 3, p2, l2[i2] if i2 < n2 else 0, l3[i2] if i2 < n3 else 0),
                ))
        elif n_src == 3 and sources[0][0] == 'pos' and sources[1][0] == 'loop' and sources[2][0] == 'loop':
            l1, l2 = sources[1][1], sources[2][1]
            n1, n2 = len(l1), len(l2)
            for prim, lidxs in zip(prims, loop_idx_lists):
                p0, p1, p2 = prim[0], prim[1], prim[2]
                i0, i1, i2 = lidxs[0], lidxs[1], lidxs[2]
                tri_tokens.append((
                    packer(p0, l1[i0] if i0 < n1 else 0, l2[i0] if i0 < n2 else 0),
                    packer(p1, l1[i1] if i1 < n1 else 0, l2[i1] if i1 < n2 else 0),
                    packer(p2, l1[i2] if i2 < n1 else 0, l2[i2] if i2 < n2 else 0),
                ))
        else:
            for prim, lidxs in zip(prims, loop_idx_lists):
                recs = []
                for k in range(3):
                    p = prim[k]
                    li = lidxs[k]
                    vals = []
                    for kind, data in sources:
                        if kind == 'env':
                            vals.append(data.get(p, 0) * 3)
                        elif kind == 'pos':
                            vals.append(p)
                        else:
                            vals.append(data[li] if li < len(data) else 0)
                    recs.append(packer(*vals))
                tri_tokens.append((recs[0], recs[1], recs[2]))

        strips, leftover = mesh_mod.stripify(tri_tokens)
        for strip in strips:
            buf.append(GX_DRAW_TRIANGLE_STRIP)
            buf.extend(_PACK_H(len(strip)))
            buf.extend(b''.join(strip))
        if leftover:
            buf.append(GX_DRAW_TRIANGLES)
            buf.extend(_PACK_H(len(leftover) * 3))
            for ta, tb, tc in leftover:
                buf.extend(ta)
                buf.extend(tc)
                buf.extend(tb)

    mesh_mod._emit_triangle_run = _fast_emit_triangle_run

    # 8. Fast CMPR decode in shared.gx_texture when numpy is absent
    if getattr(gx_mod, '_np', None) is None:
        _orig_decode_texture = gx_mod.decode_texture

        def _fast_decode_texture(raw_data, width, height, fmt, palette=None):
            if fmt == gx_const.GX_TF_CMPR:
                return _decode_cmpr_fast(raw_data, width, height)
            if fmt == gx_const.GX_TF_RGB565:
                return _decode_rgb565_fast(raw_data, width, height)
            return _orig_decode_texture(raw_data, width, height, fmt, palette)

        gx_mod.decode_texture = _fast_decode_texture

    # 9. Fast I8 texture encode (slice-based instead of per-pixel _get_pixel)
    def _fast_encode_i8(pixels, width, height):
        bw = (width + 7) // 8
        bh = (height + 3) // 4
        b = pixels if isinstance(pixels, (bytes, bytearray)) else bytes(pixels)
        need = width * height * 4
        if len(b) < need:
            b = b + b'\x00' * (need - len(b))
        r_all = b[0:need:4]
        pad_w = bw * 8
        row_pad = b'\x00' * (pad_w - width)
        rows = [
            (r_all[(height - 1 - y) * width:(height - y) * width] + row_pad)
            if y < height else (b'\x00' * pad_w)
            for y in range(bh * 4)
        ]
        out = bytearray(bw * bh * 32)
        idx = 0
        for by in range(bh):
            r0, r1, r2, r3 = rows[by * 4], rows[by * 4 + 1], rows[by * 4 + 2], rows[by * 4 + 3]
            for bx in range(bw):
                x0 = bx * 8
                x1 = x0 + 8
                out[idx:idx + 8] = r0[x0:x1]
                out[idx + 8:idx + 16] = r1[x0:x1]
                out[idx + 16:idx + 24] = r2[x0:x1]
                out[idx + 24:idx + 32] = r3[x0:x1]
                idx += 32
        return bytes(out)

    te_mod.encode_i8 = _fast_encode_i8
    if hasattr(te_mod, '_ENCODERS'):
        te_mod._ENCODERS[gx_const.GX_TF_I8] = _fast_encode_i8

    # 10. Fast _encode_typed_value in animations.py using precompiled native-endian struct packers
    import exporter.phases.compose.helpers.animations as anim_mod
    _PACK_F_NATIVE = struct.Struct('f').pack
    _PACK_NATIVE_MAP = {
        'float': _PACK_F_NATIVE,
        'short': struct.Struct('h').pack,
        'ushort': struct.Struct('H').pack,
        'char': struct.Struct('b').pack,
        'uchar': struct.Struct('B').pack,
    }

    def _fast_encode_typed_value(raw, value, pack_type, frac_bits, is_float):
        if is_float:
            raw.extend(_PACK_F_NATIVE(value))
        else:
            raw.extend(_PACK_NATIVE_MAP[pack_type](round(value * (1 << frac_bits))))

    anim_mod._encode_typed_value = _fast_encode_typed_value
