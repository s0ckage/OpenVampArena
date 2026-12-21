# OpenVampArena weapon model sources

The OpenVampArena project owner created the eight models in `OVA_WEAPONS.zip`
and authorised their public redistribution as components of OpenVampArena on
13 December 2026. The separate OpenArena runtime media keep their existing
notices. The exporter reads the supplied Blender scenes and their packed
textures. [Owner grant](../../docs/ova/owner-weapon-distribution-grant-0.9.8.7.json)
and [embedded asset audit](../../docs/ova/weapon-model-third-party-audit-0.9.8.7.md).

From the repository root, use Blender 3.6.23:

```text
blender -b --factory-startup --disable-autoexec --python-exit-code 1 --python tools/ova/export_ova_weapon_models.py -- media/ova-weapon-models gamecode/assets weapon-export-report.json
```

The exporter omits the presentation-stage floor, cameras and lighting. It
writes the eight weapon models, two distance LODs per model, material textures
and an engine shader file. The models use the animated OpenArena hand pivots.
Each has a model-local muzzle tag shared across LODs. Exported media and the
native scenes are pinned in `tools/ova/release_asset_origins.json`.

The Machinegun scene contains the octagonal fore-end and recessed muzzle.
Use `--only machinegun` with the exporter to stage just that weapon.
Run `tools/ova/author_ova_weapon_channels.py` on the exported MD3 directory
with `--only machinegun` to bake the normal, legacy specular and packed
smoothness/metallic maps from the same UVs.
