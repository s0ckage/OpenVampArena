# Reproduce the source-rigged SMarine StepDance

Use the existing Blender 3.6.23 authoring installation and Python 3.11 or newer
for the existing HQ/asset tools. Blender's embedded Python 3.10 authors the
motion; the same HQ exporter assembles the companion in the packaging step.
Both commands require fresh output paths and leave original files unchanged.

```
blender --background --factory-startup --disable-autoexec --python-exit-code 2 --python tools/ova/author_smarine_stepdance.py -- RIG.blend OA_ASSET_ROOT FRESH_DIRECTORY
python -I -B tools/ova/package_smarine_stepdance.py FRESH_DIRECTORY FRESH_DIRECTORY/zzz_ova_smarine_taunts.pk3
```

The original free SMarine rig and upper/lower meshes are pinned by SHA-256.
The four-second Dance has 160 frames at 25 ms: four deliberate step/weight
transfer phrases, fixed-length leg IK, source skin weights, rigid boot soles
and coordinated torso/arm movement. Exact native loop endpoints and the
actual quantized sole plane are validated. Model geometry, UVs, material
slots, standard animations and weapon attachments are preserved.

The canonical existing SMarine authoring source reproduces the approved V11
Offensive. Its complete 45-frame MD3 clip must hash to
`ce27c7a02d9b56abfcdfecadc89341a12b8b01c119be19dfc589360ce5751331`.
Hidden legacy replay clips remain available; visible choices stay Standard,
Offensive and Dance. The existing format 6 pairs the Dance lower companion
with its upper bank. The existing HQ generator supplies the extra quality
level. This pinned source has no original reduced files; normal fallback is
retained. Additional source LODs fail closed pending their own rig binding.

No QL input is read. Unchanged QL cache recipe dependencies remain byte-exact;
these OA authoring helpers are outside the client cache dependency closure.
The package contains model companions, a manifest and source provenance.
Its atomic final publication never overwrites an existing output.

Technical export, reproducible bytes and mechanical checks do not substitute
for visual, multiplayer, MVP, platform or performance qualification. Retain
those results with their actual model/QVM/source hashes.
