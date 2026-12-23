"""The add-on's per-frame bound box, the same numbers made much faster.

A .pkx holds an axis-aligned box for every frame of every animation, around the model as skinned on that frame. The
add-on's compose phase (exporter/phases/compose/compose.py, _compose_bound_box) works them out by skinning every
vertex on every frame with its pure-Python Matrix and Vector stand-ins. This computes the exact same skinned AABBs
using flat 12-float affine matrices, closed-form SRT construction, O(frames + keys) channel pre-sampling, fast
skin-sample preparation, and exact 3D extreme-point pruning for rigid single-bone vertex groups.
"""
import math
import struct
from types import SimpleNamespace


def _multiply(a, b):
    """a @ b for two 3x4 affine matrices (last row 0 0 0 1)."""
    b0, b1, b2, b3, b4, b5, b6, b7, b8, b9, b10, b11 = b
    a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11 = a
    return (
        a0 * b0 + a1 * b4 + a2 * b8,  a0 * b1 + a1 * b5 + a2 * b9,  a0 * b2 + a1 * b6 + a2 * b10,  a0 * b3 + a1 * b7 + a2 * b11 + a3,
        a4 * b0 + a5 * b4 + a6 * b8,  a4 * b1 + a5 * b5 + a6 * b9,  a4 * b2 + a5 * b6 + a6 * b10,  a4 * b3 + a5 * b7 + a6 * b11 + a7,
        a8 * b0 + a9 * b4 + a10 * b8, a8 * b1 + a9 * b5 + a10 * b9, a8 * b2 + a9 * b6 + a10 * b10, a8 * b3 + a9 * b7 + a10 * b11 + a11,
    )


def _srt(scale, rotation, position):
    """Closed-form Translation @ RotZ @ RotY @ RotX @ ScaleZ @ ScaleY @ ScaleX as 12 floats."""
    sx, sy, sz = scale
    rx, ry, rz = rotation
    cx, sxr = math.cos(rx), math.sin(rx)
    cy, syr = math.cos(ry), math.sin(ry)
    cz, szr = math.cos(rz), math.sin(rz)
    return (
        cy * cz * sx, (cz * syr * sxr - szr * cx) * sy, (cz * syr * cx + szr * sxr) * sz, position[0],
        cy * szr * sx, (szr * syr * sxr + cz * cx) * sy, (szr * syr * cx - cz * sxr) * sz, position[1],
        -syr * sx, cy * sxr * sy, cy * cx * sz, position[2],
    )


def _flat(matrix):
    return (
        float(matrix[0][0]), float(matrix[0][1]), float(matrix[0][2]), float(matrix[0][3]),
        float(matrix[1][0]), float(matrix[1][1]), float(matrix[1][2]), float(matrix[1][3]),
        float(matrix[2][0]), float(matrix[2][1]), float(matrix[2][2]), float(matrix[2][3]),
    )


def _inv12(m):
    """Invert a 3x4 affine matrix, returning 12 floats (or identity if singular)."""
    m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11 = m
    c00 = m5 * m10 - m6 * m9
    c01 = -(m4 * m10 - m6 * m8)
    c02 = m4 * m9 - m5 * m8
    det = m0 * c00 + m1 * c01 + m2 * c02
    if abs(det) < 1e-20:
        return (1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0)
    inv_d = 1.0 / det
    a0 = c00 * inv_d
    a1 = -(m1 * m10 - m2 * m9) * inv_d
    a2 = (m1 * m6 - m2 * m5) * inv_d
    a4 = c01 * inv_d
    a5 = (m0 * m10 - m2 * m8) * inv_d
    a6 = -(m0 * m6 - m2 * m4) * inv_d
    a8 = c02 * inv_d
    a9 = -(m0 * m9 - m1 * m8) * inv_d
    a10 = (m0 * m5 - m1 * m4) * inv_d
    return (
        a0, a1, a2, -(a0 * m3 + a1 * m7 + a2 * m11),
        a4, a5, a6, -(a4 * m3 + a5 * m7 + a6 * m11),
        a8, a9, a10, -(a8 * m3 + a9 * m7 + a10 * m11),
    )


def _sample_channel(keyframes, count, default):
    """Sample an IRKeyframe list for integer frames 0..count-1 in O(count + len(keyframes))."""
    if not keyframes:
        return [default] * count
    nk = len(keyframes)
    if nk == 1:
        return [keyframes[0].value] * count
    f_first = keyframes[0].frame
    v_first = keyframes[0].value
    f_last = keyframes[-1].frame
    v_last = keyframes[-1].value
    out = [0.0] * count
    ki = 0
    k_a = keyframes[0]
    k_b = keyframes[1]
    fa, va = k_a.frame, k_a.value
    fb, vb = k_b.frame, k_b.value
    span = fb - fa
    for f in range(count):
        if f <= f_first:
            out[f] = v_first
        elif f >= f_last:
            out[f] = v_last
        else:
            while ki + 1 < nk - 1 and f > fb:
                ki += 1
                k_a = k_b
                k_b = keyframes[ki + 1]
                fa, va = k_a.frame, k_a.value
                fb, vb = k_b.frame, k_b.value
                span = fb - fa
            out[f] = va if span <= 0 else va + ((f - fa) / span) * (vb - va)
    return out


def _convex_hull_points(pts):
    """Exact 3D convex hull vertices via incremental Quickhull (returns subset of `pts`).
    Any linear functional M*v attains its exact min and max on these vertices.
    Falls back to returning `pts` unchanged if degenerate or if pruning doesn't help.
    """
    n = len(pts)
    if n <= 32:
        return pts

    # Build initial tetrahedron from extreme points along X, then farthest from line, then farthest from plane
    i_min = min(range(n), key=lambda i: pts[i][0])
    i_max = max(range(n), key=lambda i: pts[i][0])
    if i_min == i_max:
        return pts
    p0, p1 = pts[i_min], pts[i_max]
    dx, dy, dz = p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]
    d2 = dx * dx + dy * dy + dz * dz
    if d2 < 1e-18:
        return pts

    # Farthest point from line p0-p1
    best_i, best_d = -1, 0.0
    for i, p in enumerate(pts):
        qx, qy, qz = p[0] - p0[0], p[1] - p0[1], p[2] - p0[2]
        cx = dy * qz - dz * qy
        cy = dz * qx - dx * qz
        cz = dx * qy - dy * qx
        dist = cx * cx + cy * cy + cz * cz
        if dist > best_d:
            best_d, best_i = dist, i
    if best_i < 0 or best_d < 1e-18 * d2:
        return pts
    p2 = pts[best_i]

    # Plane normal of (p0, p1, p2)
    ex, ey, ez = p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]
    nx = dy * ez - dz * ey
    ny = dz * ex - dx * ez
    nz = dx * ey - dy * ex
    nlen = math.sqrt(nx * nx + ny * ny + nz * nz)
    if nlen < 1e-12:
        return pts
    nx /= nlen; ny /= nlen; nz /= nlen
    nd = nx * p0[0] + ny * p0[1] + nz * p0[2]

    # Farthest point from plane (p0, p1, p2)
    best_j, best_h = -1, 0.0
    best_s = 0.0
    for i, p in enumerate(pts):
        s = nx * p[0] + ny * p[1] + nz * p[2] - nd
        ab = abs(s)
        if ab > best_h:
            best_h, best_j, best_s = ab, i, s
    if best_j < 0 or best_h < 1e-7:
        return pts

    if best_s > 0:
        a, b, c, d = i_min, best_i, i_max, best_j
    else:
        a, b, c, d = i_min, i_max, best_i, best_j

    # Represent each face as (v0, v1, v2, nx, ny, nz, offset, outside_list)
    scale = max(math.sqrt(d2), best_h, 1.0)
    eps = 1e-7 * scale

    def make_face(v0, v1, v2):
        q0, q1, q2 = pts[v0], pts[v1], pts[v2]
        ux, uy, uz = q1[0] - q0[0], q1[1] - q0[1], q1[2] - q0[2]
        vx, vy, vz = q2[0] - q0[0], q2[1] - q0[1], q2[2] - q0[2]
        fnx = uy * vz - uz * vy
        fny = uz * vx - ux * vz
        fnz = ux * vy - uy * vx
        fl = math.sqrt(fnx * fnx + fny * fny + fnz * fnz)
        if fl < 1e-15:
            return None
        fnx /= fl; fny /= fl; fnz /= fl
        return [v0, v1, v2, fnx, fny, fnz, fnx * q0[0] + fny * q0[1] + fnz * q0[2], []]

    faces = [make_face(a, b, c), make_face(a, c, d), make_face(a, d, b), make_face(b, d, c)]
    if any(f is None for f in faces):
        return pts

    # Quick interior test: assign each remaining point to first face it's strictly outside of
    tet = {a, b, c, d}
    for i, p in enumerate(pts):
        if i in tet:
            continue
        px, py, pz = p
        for f in faces:
            if f[3] * px + f[4] * py + f[5] * pz - f[6] > eps:
                f[7].append(i)
                break

    active = [i for i, f in enumerate(faces) if f[7]]
    all_faces = set(range(len(faces)))
    face_list = list(faces)

    iters = 0
    max_iters = n * 2
    while active and iters < max_iters:
        iters += 1
        # Pick an active face that is still alive
        f_idx = None
        while active:
            cand = active.pop()
            if cand in all_faces and face_list[cand][7]:
                f_idx = cand
                break
        if f_idx is None:
            break
        f = face_list[f_idx]
        fnx, fny, fnz, foff = f[3], f[4], f[5], f[6]
        # Farthest outside point on this face
        apex = max(f[7], key=lambda i: fnx * pts[i][0] + fny * pts[i][1] + fnz * pts[i][2] - foff)
        ax, ay, az = pts[apex]

        # Find all visible faces
        visible = []
        for idx in list(all_faces):
            fl = face_list[idx]
            if fl[3] * ax + fl[4] * ay + fl[5] * az - fl[6] > eps:
                visible.append(idx)
        if not visible:
            f[7].clear()
            continue

        # Horizon edges: directed edges (u, v) of visible faces whose reverse (v, u) is not in visible faces
        vis_edges = set()
        reclaim = []
        for idx in visible:
            all_faces.remove(idx)
            fl = face_list[idx]
            vis_edges.add((fl[0], fl[1]))
            vis_edges.add((fl[1], fl[2]))
            vis_edges.add((fl[2], fl[0]))
            reclaim.extend(fl[7])
            fl[7].clear()

        horizon = [(u, v) for (u, v) in vis_edges if (v, u) not in vis_edges]
        new_indices = []
        for u, v in horizon:
            nf = make_face(u, v, apex)
            if nf is None:
                return pts
            ni = len(face_list)
            face_list.append(nf)
            all_faces.add(ni)
            new_indices.append(ni)

        # Reassign reclaimed outside points to new faces
        for i in reclaim:
            if i == apex:
                continue
            px, py, pz = pts[i]
            for ni in new_indices:
                nf = face_list[ni]
                if nf[3] * px + nf[4] * py + nf[5] * pz - nf[6] > eps:
                    nf[7].append(i)
                    break
        for ni in new_indices:
            if face_list[ni][7]:
                active.append(ni)

    if iters >= max_iters:
        return pts

    hull_verts = set()
    for idx in all_faces:
        fl = face_list[idx]
        hull_verts.add(fl[0])
        hull_verts.add(fl[1])
        hull_verts.add(fl[2])
    return [pts[i] for i in sorted(hull_verts)]


def _build_skin_samples_fast(model, SkinType):
    """Same skin samples as compose._build_skin_samples, computed with flat 12-float matrices.
    Returns (single_by_bone, multi) where:
      single_by_bone: list of (bone_idx, [(lx, ly, lz), ...]) (deduplicated & convex-hull pruned)
      multi: list of tuple((bone_idx, weight, lx, ly, lz), ...) (deduplicated)
    """
    n_bones = len(model.bones)
    if n_bones == 0:
        return [], []
    bone_name_to_index = {b.name: i for i, b in enumerate(model.bones)}
    ident = (1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0)
    rest_world = [_flat(b.world_matrix) if b.world_matrix else ident for b in model.bones]
    rest_inv = [_inv12(m) for m in rest_world]
    inv_bind = [_flat(b.inverse_bind_matrix) if b.inverse_bind_matrix else rest_inv[i] for i, b in enumerate(model.bones)]

    # Precompute rest_world[b] @ inv_bind[b] lazily per bone
    rw_ib = [None] * n_bones
    blend_inv_cache = {}

    def _blend_inv(combo):
        key = tuple(combo)
        cached = blend_inv_cache.get(key)
        if cached is None:
            r0 = r1 = r2 = r3 = r4 = r5 = r6 = r7 = r8 = r9 = r10 = r11 = 0.0
            for b_idx, w in combo:
                m = rw_ib[b_idx]
                if m is None:
                    m = rw_ib[b_idx] = _multiply(rest_world[b_idx], inv_bind[b_idx])
                r0 += w * m[0]; r1 += w * m[1]; r2 += w * m[2]; r3 += w * m[3]
                r4 += w * m[4]; r5 += w * m[5]; r6 += w * m[6]; r7 += w * m[7]
                r8 += w * m[8]; r9 += w * m[9]; r10 += w * m[10]; r11 += w * m[11]
            cached = blend_inv_cache[key] = _inv12((r0, r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11))
        return cached

    hidden_bones = {i for i, b in enumerate(model.bones) if getattr(b, 'is_hidden', False)}
    single_sets = {}  # bone_idx -> dict of (lx, ly, lz) -> None
    multi_sets = {}   # tuple((b, w), ...) -> dict of (ux, uy, uz) -> None

    for mesh in model.meshes:
        if mesh.parent_bone_index in hidden_bones:
            continue
        bw = mesh.bone_weights
        weighted_map = None
        if bw and bw.type == SkinType.WEIGHTED and bw.assignments:
            weighted_map = {}
            for v_idx, pairs in bw.assignments:
                resolved = []
                total_w = 0.0
                for bone_name, w in pairs:
                    b_idx = bone_name_to_index.get(bone_name)
                    if b_idx is not None and w > 0.0:
                        wf = float(w)
                        resolved.append((b_idx, wf))
                        total_w += wf
                if resolved and total_w > 0.0:
                    inv_tw = 1.0 / total_w
                    weighted_map[v_idx] = tuple((bi, w * inv_tw) for bi, w in resolved)

        default_bone = mesh.parent_bone_index if 0 <= mesh.parent_bone_index < n_bones else 0
        if bw and bw.type in (SkinType.SINGLE_BONE, SkinType.RIGID) and bw.bone_name:
            named = bone_name_to_index.get(bw.bone_name)
            if named is not None:
                default_bone = named

        if weighted_map is None:
            m = rest_inv[default_bone]
            m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11 = m
            sdict = single_sets.setdefault(default_bone, {})
            for v in mesh.vertices:
                x, y, z = float(v[0]), float(v[1]), float(v[2])
                sdict[(m0 * x + m1 * y + m2 * z + m3, m4 * x + m5 * y + m6 * z + m7, m8 * x + m9 * y + m10 * z + m11)] = None
        else:
            for v_idx, v in enumerate(mesh.vertices):
                x, y, z = float(v[0]), float(v[1]), float(v[2])
                assigned = weighted_map.get(v_idx)
                if not assigned:
                    b_idx = default_bone
                    m = rest_inv[b_idx]
                    single_sets.setdefault(b_idx, {})[(
                        m[0] * x + m[1] * y + m[2] * z + m[3],
                        m[4] * x + m[5] * y + m[6] * z + m[7],
                        m[8] * x + m[9] * y + m[10] * z + m[11],
                    )] = None
                elif len(assigned) == 1 and assigned[0][1] >= 0.999:
                    b_idx = assigned[0][0]
                    m = rest_inv[b_idx]
                    single_sets.setdefault(b_idx, {})[(
                        m[0] * x + m[1] * y + m[2] * z + m[3],
                        m[4] * x + m[5] * y + m[6] * z + m[7],
                        m[8] * x + m[9] * y + m[10] * z + m[11],
                    )] = None
                else:
                    bm = _blend_inv(assigned)
                    ux = bm[0] * x + bm[1] * y + bm[2] * z + bm[3]
                    uy = bm[4] * x + bm[5] * y + bm[6] * z + bm[7]
                    uz = bm[8] * x + bm[9] * y + bm[10] * z + bm[11]
                    multi_sets.setdefault(assigned, {})[(ux, uy, uz)] = None

    single_by_bone = [(b_idx, _convex_hull_points(list(pts.keys()))) for b_idx, pts in single_sets.items() if pts]
    multi_by_env = [(env, _convex_hull_points(list(pts.keys()))) for env, pts in multi_sets.items() if pts]
    return single_by_bone, multi_by_env, inv_bind


def _box_groups(single_groups, multi_groups, world, skin, init=None):
    """Compute skinned AABB (x0, y0, z0, x1, y1, z1) over rigid hull groups and multi-bone hull envelopes."""
    if init is None:
        inf = float('inf')
        x0 = y0 = z0 = inf
        x1 = y1 = z1 = -inf
    else:
        x0, y0, z0, x1, y1, z1 = init
    for b, pts in single_groups:
        m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11 = world[b]
        for x, y, z in pts:
            px = m0 * x + m1 * y + m2 * z + m3
            py = m4 * x + m5 * y + m6 * z + m7
            pz = m8 * x + m9 * y + m10 * z + m11
            if px < x0: x0 = px
            if px > x1: x1 = px
            if py < y0: y0 = py
            if py > y1: y1 = py
            if pz < z0: z0 = pz
            if pz > z1: z1 = pz
    for env, pts in multi_groups:
        n_env = len(env)
        if n_env == 2:
            (b0, w0), (b1, w1) = env
            s0 = skin[b0]; s1 = skin[b1]
            m0 = w0 * s0[0] + w1 * s1[0]; m1 = w0 * s0[1] + w1 * s1[1]
            m2 = w0 * s0[2] + w1 * s1[2]; m3 = w0 * s0[3] + w1 * s1[3]
            m4 = w0 * s0[4] + w1 * s1[4]; m5 = w0 * s0[5] + w1 * s1[5]
            m6 = w0 * s0[6] + w1 * s1[6]; m7 = w0 * s0[7] + w1 * s1[7]
            m8 = w0 * s0[8] + w1 * s1[8]; m9 = w0 * s0[9] + w1 * s1[9]
            m10 = w0 * s0[10] + w1 * s1[10]; m11 = w0 * s0[11] + w1 * s1[11]
        else:
            m0 = m1 = m2 = m3 = m4 = m5 = m6 = m7 = m8 = m9 = m10 = m11 = 0.0
            for b, w in env:
                s = skin[b]
                m0 += w * s[0]; m1 += w * s[1]; m2 += w * s[2]; m3 += w * s[3]
                m4 += w * s[4]; m5 += w * s[5]; m6 += w * s[6]; m7 += w * s[7]
                m8 += w * s[8]; m9 += w * s[9]; m10 += w * s[10]; m11 += w * s[11]
        for x, y, z in pts:
            px = m0 * x + m1 * y + m2 * z + m3
            py = m4 * x + m5 * y + m6 * z + m7
            pz = m8 * x + m9 * y + m10 * z + m11
            if px < x0: x0 = px
            if px > x1: x1 = px
            if py < y0: y0 = py
            if py > y1: y1 = py
            if pz < z0: z0 = pz
            if pz > z1: z1 = pz
    return x0, y0, z0, x1, y1, z1


def _union(a, b):
    return (min(a[0], b[0]), min(a[1], b[1]), min(a[2], b[2]), max(a[3], b[3]), max(a[4], b[4]), max(a[5], b[5]))


# convert.build's: the boxes of the model compose last made, as (its IR model, boxes), and boxes to use for the next
# model instead of working them out, as (that model, boxes): a shiny model of the same shape has its normal one's
given = None
last = None
_PACK_6F = struct.Struct('>ffffff').pack


def install(compose):
    """Put this in place of the add-on's compose._compose_bound_box."""
    def compose_bound_box(model, logger):
        from shared.IR.enums import SkinType
        global last
        if not model.meshes:
            return None
        if given and given[0] is model and given[1]:
            per_set = given[1]
            last = (model, per_set)
            return make(per_set)
        anim_sets = model.bone_animations or []
        # A mesh an animation hides (convert.visibility_tracks: its material's alpha, Honchkrow's spread wings in its
        # idle) is still drawn by the game's bound pass and was boxed on every frame, so the menus framed a Honchkrow
        # three times as wide as the one they showed. Each such mesh is boxed by itself and counts only on the frames
        # it shows on.
        hideable = sorted({t.material_mesh_name for s in anim_sets for t in (getattr(s, 'material_tracks', None) or [])
                           if getattr(t, 'alpha', None)})
        hideable = [h for h in hideable if any(getattr(m, 'id', None) == h for m in model.meshes)] if anim_sets else []
        part = lambda meshes: _build_skin_samples_fast(SimpleNamespace(bones=model.bones, meshes=meshes), SkinType)
        single_by_bone, multi_by_env, inv_bind = part([m for m in model.meshes if getattr(m, 'id', None) not in hideable])
        own = [(h, part([m for m in model.meshes if getattr(m, 'id', None) == h])) for h in hideable]
        if not single_by_bone and not multi_by_env and not any(o[1][0] or o[1][1] for o in own):
            return None
        bones = model.bones
        n_bones = len(bones)
        parents = [b.parent_index if (b.parent_index is not None and 0 <= b.parent_index < i) else -1 for i, b in enumerate(bones)]

        def set_boxes(single_by_bone, multi_by_env):
            """The box of these sample groups on every frame of every animation set (6 floats each)."""
            multi_bones_all = sorted({b for env, _ in multi_by_env for b, _ in env})
            per_set = []
            if not anim_sets:
                ident = (1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0)
                world = [_flat(b.world_matrix) if b.world_matrix else ident for b in bones]
                skin = [None] * n_bones
                for b in multi_bones_all:
                    skin[b] = _multiply(world[b], inv_bind[b])
                per_set.append([_box_groups(single_by_bone, multi_by_env, world, skin)])
            else:
                rest_locals = [_srt(b.scale, b.rotation, b.position) for b in bones]
                srt_cache = {}
                for anim_set in anim_sets:
                    count = max(1, max((int(t.end_frame) for t in anim_set.tracks), default=1) + 1)
                    tracks = {t.bone_index: t for t in anim_set.tracks}
                    # Pre-sample animated bone local channels for 0..count-1 in O(count + keys)
                    sampled_bone = [None] * n_bones
                    world_varies = [False] * n_bones
                    for i, b in enumerate(bones):
                        tr = tracks.get(i)
                        if tr is not None:
                            sampled_bone[i] = (
                                _sample_channel(tr.scale[0], count, b.scale[0]),
                                _sample_channel(tr.scale[1], count, b.scale[1]),
                                _sample_channel(tr.scale[2], count, b.scale[2]),
                                _sample_channel(tr.rotation[0], count, b.rotation[0]),
                                _sample_channel(tr.rotation[1], count, b.rotation[1]),
                                _sample_channel(tr.rotation[2], count, b.rotation[2]),
                                _sample_channel(tr.location[0], count, b.position[0]),
                                _sample_channel(tr.location[1], count, b.position[1]),
                                _sample_channel(tr.location[2], count, b.position[2]),
                            )
                            world_varies[i] = True
                        else:
                            p = parents[i]
                            if p >= 0 and world_varies[p]:
                                world_varies[i] = True

                    # Precompute static world & skin matrices for bones whose ancestors never move in this anim_set
                    world = [None] * n_bones
                    skin = [None] * n_bones
                    for i in range(n_bones):
                        if not world_varies[i]:
                            p = parents[i]
                            world[i] = _multiply(world[p], rest_locals[i]) if p >= 0 else rest_locals[i]
                    for b in multi_bones_all:
                        if not world_varies[b]:
                            skin[b] = _multiply(world[b], inv_bind[b])

                    # Split groups into static (constant over the whole anim_set) vs dynamic
                    static_single = [g for g in single_by_bone if not world_varies[g[0]]]
                    dyn_single = [g for g in single_by_bone if world_varies[g[0]]]
                    static_multi = [g for g in multi_by_env if not any(world_varies[b] for b, _ in g[0])]
                    dyn_multi = [g for g in multi_by_env if any(world_varies[b] for b, _ in g[0])]
                    static_box = _box_groups(static_single, static_multi, world, skin) if (static_single or static_multi) else None

                    if not dyn_single and not dyn_multi:
                        per_set.append([static_box] * count)
                        continue

                    dyn_skin_bones = sorted({b for env, _ in dyn_multi for b, _ in env if world_varies[b]})
                    moving_bones = [i for i in range(n_bones) if world_varies[i]]
                    frames_out = []
                    for f in range(count):
                        for i in moving_bones:
                            sb = sampled_bone[i]
                            if sb is not None:
                                key = (sb[0][f], sb[1][f], sb[2][f], sb[3][f], sb[4][f], sb[5][f], sb[6][f], sb[7][f], sb[8][f])
                                local = srt_cache.get(key)
                                if local is None:
                                    local = srt_cache[key] = _srt(key[:3], key[3:6], key[6:])
                            else:
                                local = rest_locals[i]
                            p = parents[i]
                            world[i] = _multiply(world[p], local) if p >= 0 else local
                        for b in dyn_skin_bones:
                            skin[b] = _multiply(world[b], inv_bind[b])
                        frames_out.append(_box_groups(dyn_single, dyn_multi, world, skin, static_box))
                    per_set.append(frames_out)
            return per_set

        per_set = set_boxes(single_by_bone, multi_by_env)
        if own:
            inf = float('inf')
            empty = (inf, inf, inf, -inf, -inf, -inf)
            shown = []
            for anim_set in anim_sets:
                count = max(1, max((int(t.end_frame) for t in anim_set.tracks), default=1) + 1)
                tracks = {t.material_mesh_name: t.alpha for t in (getattr(anim_set, 'material_tracks', None) or []) if getattr(t, 'alpha', None)}
                # (the game's alpha key is a transparency, written / 255: a shown mesh's is 0, a hidden one's 1 / 255)
                shown.append({h: [v * 255.0 < 0.5 for v in _sample_channel(tracks[h], count, 0.0)] if h in tracks else [True] * count
                              for h in hideable})
            parts = [(h, set_boxes(single, multi)) for h, (single, multi, _) in own if single or multi]
            merged = []
            for s, frames in enumerate(per_set):
                out = []
                for f, box in enumerate(frames):
                    every = box if box else empty
                    for h, boxes in parts:
                        b = boxes[s][f] if f < len(boxes[s]) else boxes[s][-1]
                        if shown[s][h][f]:
                            box = _union(box if box else empty, b)
                        every = _union(every, b)
                    # (a frame with nothing shown keeps the box of everything)
                    out.append(box if box and box[0] <= box[3] else every)
                merged.append(out)
            per_set = merged
        per_set = [[_PACK_6F(*box) for box in frames] for frames in per_set]
        last = (model, per_set)
        return make(per_set)

    def make(per_set):
        bb = compose.BoundBox(address=None, blender_obj=None)
        bb.anim_set_count = len(per_set)
        bb.first_anim_frame_count = len(per_set[0])
        bb.raw_aabb_data = compose.BoundBox.build_blob(per_set)
        return bb
    compose._compose_bound_box = compose_bound_box
