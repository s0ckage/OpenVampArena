# OVA 0.9.8.7 weapon model provenance

The OpenVampArena project owner declared authorship of the eight models in the
development conversation on 13 December 2026 and granted public redistribution
as components of OpenVampArena. The grant applies to the Gauntlet, Shotgun,
Rocket Launcher, Machine Gun, Grenade Launcher, Plasma Gun, Lightning Gun and
Railgun. [Owner distribution grant](owner-weapon-distribution-grant-0.9.8.7.json)

## Embedded assets and runtime dependencies

The eight Blender inputs examined in this audit match the originals in the
supplied OVA_WEAPONS.zip. They contain 32 packed image entries representing
23 unique PNGs by SHA-256. The tracked editable Gauntlet includes the later
flank and watertight rotor revisions from `4f0d4d63` and `f01764b0`. The release
catalog pins the updated scene under the existing owner grant.
Eight color images are read by the existing game material exporter. The
remaining packed images are part of the editable sources. The scenes contain
no linked Blender libraries, external fonts, sounds or text blocks. The
embedded PNGs contain no inspected author, attribution or licensing fields.

The byte-level audit compared these PNGs against nine bundled OpenArena stock
PK3s and the local Steam App 282440 original. It found no exact match. The
same-named stock plasma.png was compared separately after decoding. The
supplied image is 2048 by 2048 and the stock image is 256 by 256. Their
decoded pixels differ, including after resizing to a common size. The
files examined yielded no identifiable additional texture licensor. This
comparison cannot establish the origin of every image or rule out modified
material from unexamined sources.

The game can reuse existing OpenArena animated weapon-hand models and
attachment tags at runtime. The OpenArena media retain their GNU GPL v2
notices, credits and corresponding sources. This is separate from the
owner's grant for the eight OVA models. Locally selected Steam App 282440 models or
sounds remain separate from the official distribution.
[OpenArena 0.8.8 upstream notice](https://sources.debian.org/src/openarena-088-data/0.8.8-14/readme_088.txt/)

The license review changed only source documentation and catalog terms.
It did not re-export or change the Blender scenes, MD3 models, textures,
shaders or existing installation archives.
