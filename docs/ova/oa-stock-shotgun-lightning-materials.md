# OpenArena shotgun and lightning gun materials

The classic weapon variants retain all three stock OpenArena 0.8.8 body LODs. The bake reads their actual 2048×2048 UV charts and changes only one opaque body shader pointer in each MD3. The shotgun retains its laser surface and original laser material. The lightning gun retains its original muzzle and beam behavior.

The shotgun mixes matte olive firearm paint, steel barrel surfaces and directional wear for its stock layout. The lightning gun separates cobalt panels and graphite metal from the small cyan transmitters and conductive strips in the original UVs. Only the cyan mask contributes to the lightning gun's emissive layer. Both use 1024×1024 runtime albedo, tangent-space normal, legacy specular, and packed PBR smoothness, metallic and cavity. GL1 uses the baked diffuse appearance and the existing stock effects.

The original OpenArena credits and licence are included under `LICENSES/OpenArena`. The derived material and authoring tool retain these notices and GPL-2.0-or-later terms.

```text
python tools/ova/author_oa_weapon_material.py <approved-baseoa-pak0.pk3> gamecode/assets/models/ova/oa/shotgun <shotgun-master-directory> --weapon shotgun
python tools/ova/author_oa_weapon_material.py <approved-baseoa-pak0.pk3> gamecode/assets/models/ova/oa/lightning <lightning-master-directory> --weapon lightning
```

The shared classic route selects these models for first person, third person and world pickups. Native rendering and Pure qualification follow the asset and module checks.
