# OpenArena plasma gun materials

The OA classic plasma gun uses a namespaced copy of the OpenArena 0.8.8 MD3. Its shader name is the only binary field changed. The original UV layout, vertex data, silhouette, animation frame, triangles and two tags are byte-identical. The normal world model registration path serves the first-person view, other players and world pickups. Steam App 282440 provider selection and the existing OVA replacement retain their previous paths.

The source is `models/weapons2/plasma/plasma.md3` and `skin.tga` from the approved OpenArena `baseoa/pak0.pk3`. The original UV triangles are rasterized at 2048×2048. The original skin guides the copper, dark grip and blue power-cell regions. The bake evaluates new procedural finish gradients in object space and stores them in the actual tangent-space charts. The separately baked albedo, normals, legacy reflectance, packed smoothness/metal/cavity and emission have 1024×1024 runtime copies. Filter margins follow the same chart coverage on every layer.

The original OpenArena credits and licence are included in `LICENSES/OpenArena` and the stock archive. The new authoring tool and derived materials are distributed under GPL-2.0-or-later with those notices. The bake requires Python 3.11 or later, NumPy and Pillow.

```text
python tools/ova/author_oa_plasma_material.py <approved-baseoa-pak0.pk3> gamecode/assets/models/ova/oa/plasma <master-output-directory>
```

Vulkan and GL2 can use the optional maps alongside the base texture. GL1 uses the baked albedo, including its blue cell color and relief shading. The existing QL and OVA replacement plasma models, sound routing and muzzle effect remain independent. Runtime checks are still needed for renderer A/B, world pickups, third person, reflections, graphics toggles and the Pure asset path.
