# OpenArena multipart stock weapon materials

The classic Machinegun, Gauntlet, BFG and Grappling Hook preserve their original separate body and barrel or blade meshes. Each moving part receives independent 2048×2048 UV masters and 1024×1024 runtime albedo, normal, legacy specular and packed PBR maps. Retargeting the selected opaque shader and reversing that substitution reproduces the original MD3. The Machinegun's stock sight surface and the BFG's scrolling translucent tube keep their original shaders. The classic Machinegun uses a separate asset from the custom octagonal OVA Machinegun.

Machinegun uses dark steel and slate paint. Gauntlet uses dark housing with a brighter knurled blade. BFG uses a dark armored receiver and olive coating around the stock tube. Grappling Hook uses worn blue-gray cast metal. GL1 uses diffuse bakes with surface relief and the original sight or tube effects where appropriate.

Use tools/ova/author_oa_weapon_material.py with the approved OpenArena 0.8.8 baseoa/pak0.pk3 for machinegun, gauntlet and bfg. Use the approved baseoa/pak6-patch088.pk3 for grapple. Each invocation takes the runtime output and 2K master directories, then --weapon followed by the stock model name. OpenArena credits and licensing are under LICENSES/OpenArena. The derived material and tool are GPL-2.0-or-later with those notices.

Native renderer, assembly and Pure runtime qualification remain to be completed for this set.
