# Source-rigged Beret companions

Use the original free OpenArena `19-3f-anim.blend` and original OA packages.
The generator pins both mesh hashes and the original rig hash. It creates an
upper-body palm challenge and a four-second Twist with coordinated side steps.
Standard remains in the original model. Hidden Defensive/Mockery clips are
reproduced byte-for-byte and remain unselected legacy data.

```sh
blender --background --factory-startup --disable-autoexec --python-exit-code 2 --python tools/ova/author_beret_articulated.py -- /local/19-3f-anim.blend /local/oa-assets /new/beret-export
python -B tools/ova/package_beret_articulated.py /new/beret-export /new/zzz_ova_beret_taunts.pk3
```

Blender 3.6.23 performs authoring; Python 3.11+ performs packaging through the
existing clip/HQ exporters. The original rig and input packages are never saved
or changed. No rig or generator runs during a match.

The original split rig stores its lower armature in REST. Lower frame132 is
sampled with its original Action in POSE at Blender133. Upper frame153 uses
Blender154 with the lower armature in the original REST/tag-local reference.
Enabling every armature indiscriminately changes that upper reference.
Measured correspondence is within the original MD3 quantization; no body scale
or source proportion adjustment is applied.

Original leg weights feed the existing fixed-length IK solver. Planted foot
contact is solved through its joints. The upper Dance retains the original
weights and uses the existing soft joint refiner around the elbow. A DQ trial
increased the observed compression and was rejected. Audit tolerances remain
unchanged. The original skin, UVs, topology and weapon tag are retained.

The existing format6 contains292 upper frames and160 shared Dance lower frames.
Primary and HQ are generated; original reduced Beret meshes are absent, so the
normal highest-available fallback remains. Movement interrupts only the Dance
lower body through the existing shared latch. No second animation system is used.

Original Beret tags contain exporter scale. Temporary rig/preview composition
normalizes each basis vector exactly as renderer `R_LerpTag` does; original tag
bytes are preserved. Otherwise offline pictures misleadingly enlarge the torso.

Packaging rejects changed source hashes, stale authoring dependencies, invalid
limb/sole evidence, failed deformation audits, altered MD3 inputs and overwrites.
It validates actual runtime manifest newlines and archive CRC before atomic
publication. No Steam App 282440 source, geometry or cache is accepted.

Offline checks and sampled pictures are separate from native rendering,
multiplayer, MVP, Linux, performance and full visual acceptance. Keep these
scopes explicit in the existing character matrix; no blanket PASS is implied.
