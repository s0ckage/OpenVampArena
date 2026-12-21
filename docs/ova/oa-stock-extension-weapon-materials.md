# OpenArena extension weapon materials

The Nailgun, Prox Launcher and Chaingun are authored from the free OpenArena 0.8.8 baseoa/pak5-TA.pk3. All original MD3 geometry, UVs, tags and frames are retained. Nailgun's two opaque surfaces use the same bake and keep the original animated glow stage. Prox Launcher uses weathered blue metal, brown protective trim and a red emissive indicator. Chaingun has individually baked dark receiver and brushed steel rotor surfaces on its two original meshes.

The bake tool produces 2048×2048 masters and 1024×1024 runtime diffuse, normal, specular and packed PBR maps. The proximity indicator adds an emissive layer. GL1 uses the baked diffuse materials and existing additive Nailgun stage. Existing firing, effects, item rules and availability use the same gameplay paths.

Run tools/ova/author_oa_weapon_material.py with the approved baseoa/pak5-TA.pk3, the runtime and 2K master output directories and --weapon followed by nailgun, proxmine or vulcan. OpenArena attribution and licensing are included under LICENSES/OpenArena. The derived assets and bake tool carry GPL-2.0-or-later terms with those notices. Native renderer and Pure runtime qualification remain open.
