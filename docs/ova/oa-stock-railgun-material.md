# OpenArena railgun materials

The OA classic railgun uses the three original MD3 detail levels from the approved OpenArena 0.8.8 `baseoa/pak0.pk3`. All geometry, tags, UV coordinates and frames remain byte-identical. Each copy retargets the opaque body shader. The original player-colored animated energy and reflective glass shaders retain their original names and data on all three detail levels.

The bake rasterizes the actual body UV islands at 2048×2048. Its procedural object-space relief and directional grain retain the original dark steel, oxidized sleeve, copper-toned latches, green indicators and caution markings as distinct finishes. It produces normal, legacy reflectance, packed smoothness/metal/cavity, emissive and baked diffuse layers. The 1024×1024 runtime copies preserve filtered borders. GL1 uses the baked base and the original legacy animated effects.

The original OpenArena credits and licence are included in `LICENSES/OpenArena` and the stock archive. The new authoring tool and derived material are distributed under GPL-2.0-or-later with those notices. The bake requires Python 3.11 or later, NumPy and Pillow.

```text
python tools/ova/author_oa_weapon_material.py <approved-baseoa-pak0.pk3> gamecode/assets/models/ova/oa/railgun <master-output-directory> --weapon railgun
```

The namespaced model is selected in the shared OA classic registration path used by first person, other players and world pickups. The OVA replacement and optional local Steam App 282440 assets use their existing paths. Native visual qualification and the Pure runtime check remain open.
