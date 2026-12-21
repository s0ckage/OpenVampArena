# SPDX-License-Identifier: GPL-2.0-or-later
"""Raytrace original OpenArena player geometry and UV maps with Blender Cycles CPU."""

import argparse
from hashlib import sha256
import json
import math
from pathlib import Path
import struct
import sys
from zipfile import ZipFile

import bpy
from mathutils import Matrix, Vector
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from prepare_hq_models import load_model
from prepare_taunt_model import surface_sections


MD3_TAG = struct.Struct("<64s12f")
SCALE = .0254
MODELS = {
    "sarge": ("5bf50ed038fe8098f32e2e9bec7184a763ae2030c8feccef1e8448f6bd7d027f",
              dict(lower=171, upper=151, head=0)),
    "major": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
              dict(lower=180, upper=165, head=0)),
    "angelyss": ("b54e8e6cefdad8b7d3ceb4d10669e6393f205e007116538bd45c19bfdcb80bd8",
                 dict(lower=181, upper=166, head=0)),
    "arachna": ("b54e8e6cefdad8b7d3ceb4d10669e6393f205e007116538bd45c19bfdcb80bd8",
                dict(lower=181, upper=165, head=0)),
    "gargoyle": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
                 dict(lower=175, upper=165, head=0)),
    "penguin": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
                dict(lower=171, upper=151, head=0)),
    "skelebot": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
                 dict(lower=117, upper=155, head=0)),
    "assassin": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
                 dict(lower=153, upper=155, head=0)),
    "liz": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
            dict(lower=150, upper=141, head=0)),
    "tony": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
             dict(lower=185, upper=165, head=0)),
    "smarine": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
                dict(lower=173, upper=82, head=0)),
    "beret": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
              dict(lower=132, upper=153, head=0)),
    "kyonshi": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
              dict(lower=180, upper=165, head=0)),
    "sergei": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
              dict(lower=194, upper=155, head=0)),
    "merman": ("5021d10cc90ff29158c1750120b8fe0f036c1f20f030a86803313367ca6e3757",
              dict(lower=174, upper=166, head=0)),
    "ayumi": ("b54e8e6cefdad8b7d3ceb4d10669e6393f205e007116538bd45c19bfdcb80bd8",
              dict(lower=180, upper=165, head=0)),
    "neko": ("a4c3827c7e7e0d7572240d67026e6045db9263bc6c2ca31a704ae96d8516419c",
              dict(lower=181, upper=166, head=0)),
}


def tag_transform(model, frame, name):
    count = model.header[5]
    for index in range(count):
        tag, *values = MD3_TAG.unpack_from(model.tags, (frame * count + index) * MD3_TAG.size)
        if tag.split(b"\0", 1)[0].decode("ascii") == name:
            rotation = Matrix((values[3:6], values[6:9], values[9:12])).transposed()
            result = rotation.to_4x4()
            result.translation = Vector(values[:3]) * SCALE
            return result
    raise ValueError(f"Missing attachment {name} in frame {frame}")


def vertex_data(point):
    x, y, z, encoded = point
    latitude = (encoded >> 8) * math.tau / 255
    longitude = (encoded & 255) * math.tau / 255
    return (Vector((x, y, z)) * (SCALE / 64),
            Vector((math.cos(latitude) * math.sin(longitude),
                    math.sin(latitude) * math.sin(longitude), math.cos(longitude))))


def create_part(part, surfaces, frame, transform, size):
    vertices, uv, faces = [], [], []
    for surface in surfaces:
        _, _, texcoords, points, triangles = surface_sections(surface)
        coordinates = list(struct.iter_unpack("<2f", texcoords))
        count = len(coordinates)
        position = frame * count * 8
        samples = [vertex_data(point) for point in struct.iter_unpack("<3hH", points[position:position + count * 8])]
        reverse = 0
        for a, b, c in triangles:
            normal = (samples[b][0] - samples[a][0]).cross(samples[c][0] - samples[a][0])
            reverse += normal.dot(samples[a][1] + samples[b][1] + samples[c][1]) < 0
        base = len(vertices)
        for a, b, c in triangles:
            faces.append((base + a, base + c, base + b) if reverse * 2 > len(triangles) else (base + a, base + b, base + c))
        vertices.extend(tuple(position) for position, _ in samples)
        uv.extend((u, 1 - v) for u, v in coordinates)
    mesh = bpy.data.meshes.new(part)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    uvmap = mesh.uv_layers.new(name="Original MD3")
    for loop in mesh.loops:
        uvmap.data[loop.index].uv = uv[loop.vertex_index]
    for face in mesh.polygons:
        face.use_smooth = True
    obj = bpy.data.objects.new(part, mesh)
    bpy.context.collection.objects.link(obj)
    obj.matrix_world = transform
    material = bpy.data.materials.new("AO " + part)
    material.use_nodes = True
    image = bpy.data.images.new(part, size, size, alpha=True, float_buffer=True)
    image.colorspace_settings.name = "Non-Color"
    node = material.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = image
    material.node_tree.nodes.active = node
    mesh.materials.append(material)
    return obj, image


def uv_coverage(mesh, size):
    """Rasterize the actual UV charts independently of Cycles' image alpha."""
    mask = np.zeros((size, size), dtype=bool)
    uvmap = mesh.uv_layers.active.data
    for face in mesh.polygons:
        uv = np.array([uvmap[loop].uv[:] for loop in face.loop_indices]) * size - .5
        first, second = uv[1:] - uv[0]
        area = first[0] * second[1] - first[1] * second[0]
        if abs(area) < 1e-6:
            continue
        x0, y0 = np.maximum(0, np.floor(uv.min(axis=0))).astype(int)
        x1, y1 = np.minimum(size, np.ceil(uv.max(axis=0) + 1)).astype(int)
        y, x = np.ogrid[y0:y1, x0:x1]
        dx, dy = x - uv[0, 0], y - uv[0, 1]
        u = (dx * second[1] - dy * second[0]) / area
        v = (first[0] * dy - first[1] * dx) / area
        mask[y0:y1, x0:x1] |= (u >= 0) & (v >= 0) & (u + v <= 1)
    return mask


def bake(obj, image, output, size):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.bake(type="AO")
    pixels = np.empty(size * size * 4, dtype=np.float32)
    image.pixels.foreach_get(pixels)
    pixels = pixels.reshape((-1, 4))
    coverage = uv_coverage(obj.data, size)
    covered = coverage.reshape(-1)
    ao = pixels[:, 0].copy()
    if not covered.any() or not np.isfinite(ao[covered]).all() or not ao[covered].any():
        raise ValueError(f"Bake has no usable covered grayscale pixels: {obj.name}")
    if np.ptp(ao[covered]) < .02:
        print(f"Low AO contrast on {obj.name}; retaining its actual raytraced values", flush=True)
    # Keep identification colors legible even inside the darkest recess.
    padded = coverage
    for _ in range(bpy.context.scene.render.bake.margin):
        padded = padded | np.roll(padded, 1, 0) | np.roll(padded, -1, 0) | np.roll(padded, 1, 1) | np.roll(padded, -1, 1)
    pixels[:, :3] = np.where(padded.reshape(-1), .56 + .44 * ao, .88)[:, None]
    pixels[:, 3] = 1
    image.pixels.foreach_set(pixels.reshape(-1))
    image.filepath_raw = str(output)
    image.file_format = "PNG"
    image.save()
    return dict(coveredPixels=int(covered.sum()), aoMin=float(ao[covered].min()),
                aoMax=float(ao[covered].max()), sha256=sha256(output.read_bytes()).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("--model", choices=MODELS, default="sarge")
    parser.add_argument("--patch", type=Path, help="Required OpenArena 0.8.8 patch for Angelyss, Gargoyle and Liz")
    parser.add_argument("output", type=Path)
    parser.add_argument("--size", type=int, default=2048)
    parser.add_argument("--samples", type=int, default=16)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    if args.size not in (512, 1024, 2048, 4096) or args.samples < 1:
        raise ValueError("Use a supported bake size and at least one sample")
    package_hash, parts = MODELS[args.model]
    def digest(path):
        result = sha256()
        with path.open("rb") as stream:
            for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                result.update(chunk)
        return result.hexdigest()

    if digest(args.package) != package_hash:
        raise ValueError("Expected the approved stock OpenArena archive for this model")
    stem = f"models/players/{args.model}"
    with ZipFile(args.package) as pk3:
        raw = {part: pk3.read(f"{stem}/{part}.md3") for part in parts}
    patch_hash = None
    if args.model in ("angelyss", "gargoyle", "liz"):
        patch_hash = "a4c3827c7e7e0d7572240d67026e6045db9263bc6c2ca31a704ae96d8516419c"
        if not args.patch or digest(args.patch) != patch_hash:
            raise ValueError("This model needs the approved OpenArena 0.8.8 patch archive")
        with ZipFile(args.patch) as patch:
            patch_parts = parts if args.model == "gargoyle" else ("lower",)
            raw.update({part: patch.read(f"{stem}/{part}.md3") for part in patch_parts})
    elif args.patch:
        raise ValueError("This model does not need a patch archive")
    models = {part: load_model(data) for part, data in raw.items()}
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = args.samples
    scene.render.bake.margin = max(8, args.size // 128)
    lower = Matrix.Identity(4)
    upper = tag_transform(models["lower"], parts["lower"], "tag_torso")
    head = upper @ tag_transform(models["upper"], parts["upper"], "tag_head")
    transforms = dict(lower=lower, upper=upper, head=head)
    assets = {}
    for part, frame in parts.items():
        surfaces = [surface for surface in models[part].surfaces if surface[2]]
        if not surfaces:
            continue  # Attachment-only MD3s are used by transforms above.
        if len(surfaces) == 1:
            groups = [(part, surfaces)]
        else:
            named_surfaces = {}
            for surface in surfaces:
                surface_name = surface_sections(surface)[0].decode("ascii").lower()
                named_surfaces.setdefault(f"{part}_{surface_name}", []).append(surface)
            groups = named_surfaces.items()
        for name, members in groups:
            if name in assets:
                raise ValueError(f"Non-unique stock surface {name}")
            obj, image = create_part(name, members, frame, transforms[part], args.size)
            assets[name] = (obj, image, part)
    args.output.mkdir(parents=True, exist_ok=False)
    results = {}
    for name, (obj, image, part) in assets.items():
        # The Beret belt clips into adjacent body meshes at the stock idle pose.
        # Its own geometry provides occlusion without trapping every ray.
        isolated = args.model == "beret" and name == "lower_l_belt"
        if isolated:
            for other, _, _ in assets.values():
                other.hide_render = other != obj
        results[name] = bake(obj, image, args.output / f"{name}.png", args.size)
        if isolated:
            for other, _, _ in assets.values():
                other.hide_render = False
            results[name]["occluders"] = "self"
        results[name].update(stockMd3Sha256=sha256(raw[part]).hexdigest(), poseFrame=parts[part])
    (args.output / "receipt.json").write_text(json.dumps(
        dict(model=args.model, packageSha256=package_hash, patchSha256=patch_hash, bake="Cycles CPU geometric ambient occlusion",
             blender=bpy.app.version_string, resolution=args.size, samples=args.samples, images=results),
        indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    main()
