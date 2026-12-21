# OpenArena rocket and grenade launcher materials

These classic variants retarget the opaque body shaders of the original OpenArena 0.8.8 weapon models. The rocket launcher uses its supplied body mesh. The grenade launcher uses all three supplied detail levels. The export verifies the complete original MD3 by reversing the shader-name substitution. The two launchers keep their silhouettes, tags, geometry, UVs and frames.

Both 2048×2048 bakes use the original UV charts. Object-space material textures distinguish dark steel, brown or yellow lacquer, matte recessed surfaces and worn metal. Runtime 1024×1024 layers provide a baked diffuse fallback, tangent-space normal, legacy specular reflectance and packed PBR smoothness, metallic and cavity. Each launcher retains the original shader-driven muzzle effects. The stock launcher bodies contain no luminous stage.

The approved OpenArena stock archive supplies the original models and the UV/layout palette guides. OpenArena credits and licensing are included under `LICENSES/OpenArena`. The derived material and bake tool are GPL-2.0-or-later with the same notices.

```text
python tools/ova/author_oa_weapon_material.py <approved-baseoa-pak0.pk3> gamecode/assets/models/ova/oa/rocketl <rocket-master-directory> --weapon rocketl
python tools/ova/author_oa_weapon_material.py <approved-baseoa-pak0.pk3> gamecode/assets/models/ova/oa/grenadel <grenade-master-directory> --weapon grenadel
```

The shared classic asset path selects the new models for first-person weapon registration, third-person players and pickups. The optional OVA weapon replacements and private Steam App 282440 paths retain their existing precedence. Native visual and Pure qualification follow the asset and module checks.
