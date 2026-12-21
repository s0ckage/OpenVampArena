# Source-rigged Grism/Sarge companions

Use Blender3.6.23 for authoring, then the existing Python3.11+ asset-tool
interpreter for packaging. Both destinations must be new. The original free
OpenArena Grism rig and six original MD3 meshes are pinned by SHA-256.

```
blender --background --factory-startup --disable-autoexec --python-exit-code 2 --python tools/ova/author_grism_cabbage.py -- reanimate6.blend OA_ASSET_ROOT NEW_DIRECTORY
python -I -B tools/ova/package_grism_cabbage.py NEW_DIRECTORY NEW_PACKAGE.pk3
```

The model directory is `sarge`. All three original lower/upper LOD meshes are
processed, using the primary arm choreography for consistent joint movement.
HQ companions use the existing HQ generator. Standard model files, skins,
UVs, materials and original gameplay animation ranges remain untouched.

The new four-second Dance has160 frames at25ms: horizontal bent-arm circles,
lateral weight transfer and alternating small steps. The shoulder line defines
the chest frame so the native twisted weapon stance does not aim the arm path
into the torso. Head counterrotation keeps the gaze coordinated. It follows
the privately reviewed Howcast Cabbage Patch example; no video frames or motion
samples are embedded or redistributed. The keys are independently authored.
The Offensive uses the existing independently authored fist/palm provocation.

Lower skin weights come from the original rig at the matching idle pose.
The posed UV binder resolves mirrored UVs using evaluated positions without
editing the source mesh. Planted sole contact is solved through the existing
fixed-length leg IK. No vertex translation is substituted for animation.
The upper uses the existing connected-shell anatomical binder and DQ skinning.
Only adjacent soft joint tissue is refined by the existing offline constraints;
rigid armour and distal hands stay fixed. The original linear skinning default
remains available and unchanged for existing producers, including SMarineV11.

The existing OVA_TAUNT_7 manifest carries two weapon banks and a shared Dance
lower. The visible Standard/Offensive/Dance choices and wire IDs do not change.
Hidden legacy clips are reproduced with the original authoring path, preserving
old replay selections; compare their bytes to the existing companions in QA.
Export metadata, all nine input hashes per LOD, deformation checks, actual sole
contacts and fixed limb lengths are required before atomic archive publication.
No QL assets are read or packaged by these tools.

Technical export and reproducible package bytes do not establish artistic,
renderer, multiplayer, MVP, platform or performance acceptance. Keep those
separate and record the exact source/model/QVM hashes. Failed trial outputs
remain private QA evidence and must never be selected as release inputs.
