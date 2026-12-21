#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Four authored gestures for the locally installed Xaero."""

from author_oa_taunt_model import IDENTITY, rotate, rotation, smooth


MODEL = "xaero"
STOCK_DIGESTS = {
    "": "60cf397e3b08a0cbcc8e68ef73b6779a3c633902f79be5f2546e233edab6ed83",
    "_1": "d953d8b36ad5b9713f494f7898a4f7b9bf12313313fc6acb2a083ba516b73254",
    "_2": "b9eeb1042062c6853427cf2537d91ba8819c97171a469b7bf75da68d61125d29",
}

# Torso, weapon arm and free arm angles, in roll/pitch/yaw order.
KEYS = {
    # Pivot the rear shoulder, then thrust the free arm into a long challenge.
    "offensive": [
        (0, IDENTITY),
        (10, (13, -9, -28, -5, 3, 14, 15, -13, 21)),
        (17, (16, -12, -31, -7, 4, 18, 30, -21, 38)),
        (22, (-14, 13, 30, 9, -7, -18, 36, -15, -59)),
        (32, (-13, 12, 24, 8, -6, -15, 34, -13, -47)),
        (40, (-5, 2, 9, 4, -2, -6, 14, -7, -16)),
        (45, IDENTITY),
    ],
    # Bring the forearm across the chest, then turn out under the guard.
    "defensive": [
        (0, IDENTITY),
        (7, (-9, -12, 13, 4, -6, -8, 26, -9, -30)),
        (16, (-18, -15, 23, 9, -11, -11, 52, -26, -47)),
        (25, (-14, -8, 21, 7, -15, -10, 49, -24, -41)),
        (32, (10, 15, -14, -5, 10, 11, 10, 18, 21)),
        (39, (4, 7, -7, -3, 4, 5, 8, 8, 10)),
        (46, IDENTITY),
    ],
    # Raise the free hand in a slow circle, then break into two sharp beats.
    "dance": [
        (0, IDENTITY),
        (7, (-14, -7, -13, 6, 9, 11, 26, -26, 32)),
        (14, (11, -16, 12, -12, 12, -8, 45, -36, 30)),
        (21, (18, 13, 25, -14, 6, -16, 29, 17, -30)),
        (27, (-21, 5, -22, 18, -9, 21, -22, 13, 42)),
        (33, (19, 7, 18, -17, 9, -14, 28, -15, -32)),
        (40, (6, 3, 7, -5, 3, -8, 14, -4, -13)),
        (47, IDENTITY),
    ],
    # Give a slow, formal bow, then turn aside as the free arm falls.
    "mockery": [
        (0, IDENTITY),
        (10, (4, 20, 14, -4, 9, -9, 19, -14, 22)),
        (19, (7, 32, 17, -7, 12, -11, 30, -20, 28)),
        (27, (8, 30, 23, -8, 14, -15, 19, -9, 39)),
        (33, (-13, 4, 32, 12, -6, -21, -22, 12, 19)),
        (40, (-6, 2, 13, 5, -3, -9, -14, 6, 8)),
        (45, IDENTITY),
    ],
}


def pose(point, angles, attachment=None):
    x, y, z = point
    weapon_side = y < -0.6
    pivot = (-3.0, -6.6 if weapon_side else 7.0, 15.5)
    reach = max(abs(y + 0.6) - 5.1, (x - 4.0) * 0.67)
    weight = smooth(reach / 6.3) * smooth((19.8 - z) / 9.0)
    if attachment:
        weight = 1.0 if attachment == b"tag_weapon" else 0.0
    limb = rotation(angles[3:6] if weapon_side else angles[6:9], weight)
    body_weight = 0.79 if attachment == b"tag_weapon" else smooth(z / 16.3)
    body = rotation(angles[:3], body_weight)
    relative = tuple(value - center for value, center in zip(point, pivot))
    displaced = tuple(value + center for value, center in zip(rotate(relative, limb), pivot))
    return rotate(displaced, body), limb, body


def offensive_reference(source, *, native_keys=None, defer_final_audit=False):
    """Native-pose Come Here reference; original Standard stays unchanged.

    Two beckons reuse the original artist's shoulder, elbow and hand poses.
    This is an offline review candidate, not an activated runtime bank.
    """
    import math
    from hashlib import sha256
    from author_oa_taunt_model import VERTEX, TAG, FRAME, decode_normal, encode_normal, compose_surface
    from prepare_hq_models import HEADER, load_model, require, read_entry
    from prepare_taunt_model import surface_sections
    from md3_articulation import read_character, tag_transform
    from rigid_motion import matrixq, qslerp, qmatrix, add, scale, unit
    from author_local_come_here import exact_endpoints
    from audit_md3_motion import audit

    original = read_entry(source, source.getinfo('models/players/xaero/upper.md3'))
    require(sha256(original).hexdigest() == STOCK_DIGESTS[''], 'Unsupported original Xaero')
    stock = load_model(original)
    character = read_character(source, 'xaero', stance=11)
    rest = character.parts[1].frame
    first, count = int(character.rows[6][0]), abs(int(character.rows[6][1]))
    require(count == 33, 'Changed original Xaero gesture')
    keys = ((0,rest),(6,first),(18,first+15),(26,first+19),(32,first+25),
            (38,first+19),(44,first+25),(50,first+19),(57,first+count-1),(69,rest))
    if native_keys is not None:
        require(native_keys[0][0] == 0 and native_keys[-1][0] == 69, 'Invalid native reference range')
        require(all(0 <= value < stock.header[4] for _,value in native_keys), 'Invalid native source pose')
        require(all(a[0] < b[0] for a,b in zip(native_keys,native_keys[1:])), 'Unordered native pose keys')
        keys = tuple(native_keys)
    streams = [[] for _ in stock.surfaces]
    frames, tags, samples = [], [], []
    names = [value[0] for value in TAG.iter_unpack(
        stock.tags[rest*stock.header[5]*TAG.size:(rest+1)*stock.header[5]*TAG.size])]
    for n in range(70):
        for left, right in zip(keys, keys[1:]):
            if left[0] <= n <= right[0]:
                t = smooth((n-left[0])/(right[0]-left[0]))
                if left[1] == rest or right[1] == rest:
                    a, b, amount = left[1], right[1], t
                else:
                    position = left[1]+(right[1]-left[1])*t
                    a = int(math.floor(position))
                    b, amount = min(a+1,first+count-1), position-a
                break
        samples.append((a,b,amount))
        positions = []
        for surface, output in zip(stock.surfaces, streams):
            stride = surface[0][5]*VERTEX.size
            stream = surface_sections(surface)[3]
            A, B = stream[a*stride:(a+1)*stride], stream[b*stride:(b+1)*stride]
            if amount < 1e-9:
                raw = A
            elif amount > 1-1e-9:
                raw = B
            else:
                data = bytearray()
                for va, vb in zip(VERTEX.iter_unpack(A),VERTEX.iter_unpack(B)):
                    point = [round(x+(y-x)*amount) for x,y in zip(va[:3],vb[:3])]
                    normal = unit(add(scale(decode_normal(va[3]),1-amount),
                                      scale(decode_normal(vb[3]),amount)))
                    data.extend(VERTEX.pack(*point,encode_normal(normal)))
                raw = bytes(data)
            output.append(raw)
            positions.extend(tuple(v/64 for v in row[:3]) for row in VERTEX.iter_unpack(raw))
        low = [min(p[i] for p in positions) for i in range(3)]
        high = [max(p[i] for p in positions) for i in range(3)]
        frames.append(FRAME.pack(*low,*high,0,0,0,max(math.hypot(*p) for p in positions),b'offensive'))
        for index, label in enumerate(names):
            if amount < 1e-9:
                offset = (a*stock.header[5]+index)*TAG.size
                tags.append(stock.tags[offset:offset+TAG.size])
                continue
            name = label.split(b'\0')[0].decode('ascii')
            ra, pa = tag_transform(stock,a,name)
            rb, pb = tag_transform(stock,b,name)
            rotation = qmatrix(qslerp(matrixq(ra),matrixq(rb),amount))
            position = add(scale(pa,1-amount),scale(pb,amount))
            tags.append(TAG.pack(label,*position,
                *(rotation[row][col] for col in range(3) for row in range(3))))
    geometry = b''.join(compose_surface(s,rows) for s,rows in zip(stock.surfaces,streams))
    fs, ts = b''.join(frames), b''.join(tags)
    header = list(stock.header)
    header[4], header[8] = 70, HEADER.size
    header[9] = header[8]+len(fs)
    header[10] = header[9]+len(ts)
    header[11] = header[10]+len(geometry)
    model = exact_endpoints(stock,load_model(HEADER.pack(*header)+fs+ts+geometry),rest)
    report = audit(stock,model,0,stock.header[4])
    # A model-specific caller may first restore the independent rigid
    # appendage and author the explicit hand morph. It must audit that final
    # mesh; the raw intermediate FAIL report is retained, never relabelled.
    require(not defer_final_audit or native_keys is not None, 'Deferred audit requires explicit native keys')
    if not defer_final_audit:
        require(report['mechanical_deformation'] == 'PASS','Xaero native-pose interpolation deformed mesh')
    return model, dict(profile='XaeroNativeComeHereReference',frames=70,frame_msec=50,
        source_upper_sha256=sha256(original).hexdigest(),source_keys=keys,samples=samples,
        mechanical=report,visual_quality='OPEN - requires Owner review',
        scope='Private offline native-pose reference. Standard unchanged; all LOD, runtime, cache and MVP qualification OPEN.')