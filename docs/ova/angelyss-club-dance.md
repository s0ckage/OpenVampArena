# Angelyss ClubSideStep source export

This is an offline original-skin-weight producer for the existing MD3 taunt
pipeline. It is not a completed all-character release or a new animation
backend. The separate original-rig Offensive producer now supplies a qualified
mechanical candidate for every original gait; complete artistic and final
platform acceptance remain open. The lossless atlas updater retains every
unmodified compressed legacy gesture block.

## Inputs and motion

Run `tools/ova/author_angelyss_club_dance.py` in Blender3.6 background mode
with `--disable-autoexec`, passing `--rig`, `--assets`, a fresh `--output`, and
optionally `--lods`. The original free rig is `angelyss-088-reanim.blend`
(SHA2560e5c4dc43d25a25a9e00c4cf730b06a132983e7dafa04a8a40bbd15ab27e8617).
The original OA088 patch PK3 and tag-only upper are hash-pinned by the tool.
Original files are read-only. The legacy Blender action-count warning is kept
in QA logs; the file hash and actual source-pose correspondence are checked.

The independent4second choreography uses source-rig arm/leg chains, an
alternating supported side step, chest turn and coordinated arm motion. The
private Howcast BartSimpson reference was examined for knee/support transfer;
no video, mocap frames, proprietary geometry or rig data are embedded here.
The original effective deform-bone weights are retained. Non-bone/control
selection groups are excluded exactly as the source Armature modifier does.

Each leg retains its original segment lengths. A conservative smooth pelvis
support envelope keeps both foot targets reachable; no limb is lengthened.
The source bend plane is transported continuously with the limb direction.
Original vertex topology, UVs, materials, attachment names and endpoint
vertices/normals/tags are retained. Quantized planted-sole error is zero in
the qualified export. Mechanical checks do not certify artistic quality.

The native upper genuinely contains no surfaces. Head attachment transforms
are counterposed against the actual lower hand attachment. The existing
paired-body compiler validates real animated geometry before any tag-only
upper bank can be packaged; no invisible test triangles are added.

## LODs and compatibility

The primary export has160frames at25ms. Original reduced LODs use their own original Armature meshes and skin
weights; hidden authoring collections are temporarily made evaluable and then
restored. Earlier posed-vertex-delta and nearest-face HQ transfers caused real
deformation failures; their FAIL outputs are retained. HQ now uses the exact
existing sparse topology plan, after its full-stock source is byte-verified.
All four outputs pass the unchanged mechanical audit against all217original
frames. The original rest mesh is skinned once by its actual Armature; native
MD3 endpoint positions, normals, UVs and tags remain intact.

The existing LOD exporter preserves its old torso/foot-fixed behaviour by
default. Full-body foot motion and4000ms timing are explicit options; other
clips retain their2294ms limit. Asset-free tests include a pre-change golden
MD3 hash, actual lower-vertex motion and timing rejection controls. The new
weight-transfer helper is additive; existing skinning behaviour is unchanged.

Private QA retains source-fit reports, failed trials, exact regeneration
hashes, zero-contact measurements, all-frame edge checks and actual native
screenshots. A hard minimum in the first support curve caused a knee-speed
cusp; the conservative smooth envelope reduced the maximum quantized vertex
second difference from0.926103 to0.352516units without smoothing or deleting
output frames. These are model-space diagnostics, not FPS or latency data.

Current original-rig Offensive/Dance candidates have scoped Windows
three-renderer, MVP recording/restart and isolated Pure actor/spectator
evidence. Before complete acceptance still require full-motion artistic
review, final Linux/platform coverage and the remaining release gates.
No QuakeLive assets are involved. Existing QL generator input closures remain
unchanged. Keel's approved motion and SMarineV11 are not modified.
