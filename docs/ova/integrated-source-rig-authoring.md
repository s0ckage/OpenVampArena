# Integrated original-rig authoring

Angelyss and Neko keep their real integrated lower-body meshes and zero-surface
upper attachment parts. The existing OVAT locomotion atlas and ordinary Dance
companion remain the only runtime animation paths. No gameplay changes.

The shared offline binder reads the original free source rig, UVs, weights and
sampled pose. Non-deforming selection groups are excluded as by the original
Armature modifier. Reduced-LOD weights bind once in the qualified original
pose and then follow stable MD3 vertex indices. Rebinding a closed/overlapping
animated hand by nearest position had produced a21-unit finger separation;
the failing file and its audit are retained privately.

Fixed segment lengths alone did not preserve the elbow axis: independent
shortest-arc rotations gave a0.469654 difference between carried unit axes.
The explicit new hinge mode carries one joint plane through both segments;
the same source-pose diagnostic then measured1.46e-7. A near-straight source
pose also exposed float32 cancellation: re-orthogonalized segment/bend bases
retain rigid transforms without relaxing the1e-4 limb check. Earlier default
exports retain the existing helper behaviour.

Offensive hand targets are authored in the actual reference thorax frame and
transported into each current original gait frame. A75-degree whole-body
rotation test checks that the same local gesture rotates with the character.
Both separately parented IK hand groups must follow the chest; the free hand
then follows its forearm, and the weapon hand keeps the original grip.
Native legs retain their own locomotion. No isolated wrist swivel is added.

The actual rest mesh is now skinned by its original Blender Armature modifier
under the requested temporary FK matrices. Applying per-bone deltas to an
already skinned MD3 point had blended a shoulder twice; dual-quaternion mixing
did not repair that modelling error. The existing vertex-delta exporter now
uses the evaluated original rig directly, retaining the native MD3 geometry,
UVs and endpoint bytes. Parent matrices use Blender's actual local-to-pose
conversion; applied world matrices are checked before exporting.

Both original reduced Angelyss rigs are present in the free source file, with
their own complete skin weights. Their authoring collections are hidden, so
ordinary evaluated_get calls had returned stale geometry. A temporary visible
root link enables their actual Armature evaluation, then restores the original
collection memberships even after failure. All six critical poses match the
original reduced meshes within the existing binding tolerance. Their actual
skin export passes unchanged mechanical criteria. UV identity resolves the
remaining legacy idle-pose vertex ambiguity; nearest position alone had
selected a neighbouring joint vertex. HQ uses the existing sparse generator
at the Python packaging stage, with the original full-stock HQ first verified
byte-identical. Rebinding nearest primary faces independently for each posed
HQ frame was incorrect. The fixed topology plan preserves UVs, materials and
exact native vertex/normal/tag endpoints. New dances use the same explicit FK/full-body
path with native timing. Standard calls retain their old leg-fixed behaviour:
all36default MD3 outputs are byte-identical to the prior exporter.

The full gait export records every mechanical failure and refuses successful
completion if any are present. Neither this audit nor a successful renderer
run certifies artistic quality or self-intersection-free animation.

The lossless atlas update tool replaces only the requested gesture. Other
compressed gesture blocks remain byte-identical. It checks stock identity,
exact frame coverage, indices, bounded decompression, topology and endpoint
identity. Publication preserves original input files and writes the new file
atomically. No new atlas version, engine cache format or network IDs.

Angelyss uses ClubSideStep and a free-hand challenge; Neko has an independently
authored HouseSideTap profile. Their original standard animation remains
unchanged. Keel's approved movement and SMarineV11 are not edited. QL cache
recipe inputs and all gameplay/movement sources are outside these changes.
Full character/LOD/native/multiplayer/platform and visual acceptance remain
tracked separately in the private production matrix.

The Blender stage reports only the original LODs. `complete_integrated_hq.py`
completes the existing packaging step with the provided Python3.11+ runtime.
Its separate HQ result must pass before all four LODs can be called qualified.
The QL generator file and all26local QL recipe-input closures remain unchanged.


Neko also has a separate PawSwipe Offensive. Its first full gait run exposed
four actual shoulder-skin contractions during the original landing frames
171-174. Those FAIL outputs remain in private QA. The transfer now keeps that
arm in its actual gait and transports the authored displacement in the local
thorax frame, instead of forcing it toward the idle arm orientation. Fixed
segment lengths bound IK reach; a single MD3 coordinate quantum avoids the
straight-chain singularity. Original weights, geometry and all deformation
thresholds are unchanged. All116original poses and their exact sparse HQ
variants must pass separately. Angelyss retains its established transfer:
nine real before/after files across idle, landing and legacy idle and three
original LODs are byte-identical after this optional Neko profile was added.

`package_integrated_rig_pair.py` reuses the existing body compiler, tag-only
adapter, lossless atlas updater and HQ outputs. It accepts these two original
OA integrated rigs only. Hidden Defensive/Mockery body inputs must match the
actual existing atlas byte-for-byte; their compressed payloads are preserved.
The packager verifies generator receipts and per-file hashes, reads bounded
source entries and bounded legacy zlib blocks, writes deterministic archives,
checks CRCs and publishes to a new output atomically. A valid mechanical
receipt does not certify anatomical or artistic quality. This is an offline
asset preparation step, not a second runtime animation or cache system.

Native input-driven animation tests run one game window at a time. An inactive
window intentionally does not encode the advanced gesture request; screenshots
or loaded HQ models alone cannot prove that Offensive/Dance actually played.
A previous concurrent-window trial is retained as INVALID INPUT QUALIFICATION.
The sequential tests require the actual animation37/39 markers separately in
each tested quality section as well as real HQ draw submission. Physical
keyboard operation, subjective audio and complete artistic review remain
separate acceptance channels.


For original split rigs, `source_armature_clip.py` reuses the same UV binder,
temporary original-Armature FK evaluator and existing MD3 stream builder.
Unique original UV observations determine a rigid source-to-native export
frame. Scale, reflection, non-rigid pose matrices, bad timing and source-pose
mismatches are rejected. Native vertex/normal/tag endpoint bytes are retained.
The helper adds no runtime animation, gameplay, renderer or cache subsystem.
Five independent small-model Blender tests check real rest-skin deformation,
tag motion, endpoint bytes, source registration rejection and restoration after
a later non-rigid pose fails, plus actual skinning and collection restoration
for an entirely hidden original rig/mesh/tag graph. NumPy comes from the offline Blender application;
no numerical dependency is added to the client or local QL runtime.

Penguin's original `penguin11.blend` is hash-pinned and source-matched within
the unchanged0.04binding tolerance. Its right support hand starts crossed over
the weapon; the weapon tag is parented to the original left hand. Its true
shoulder includes the original Shoulder/Arm1 chain before the elbow. Treating
Arm1 alone as the shoulder had deformed the surrounding skin; pulling the
crossed support hand farther across the torso was also incorrect. Both FAIL
exports remain in private QA. The new FistChallenge releases that hand to its
own side, prepares a guarded fist and extends a controlled challenge. The
LittleRunningMan uses alternating knee lifts and backward support-foot slides
on half-second beats. Quantized sole contact is corrected by re-solving the
actual source leg/ankle target against evaluated original skinning. Exported
vertices are never flattened or translated to fake contact. All original
geometry, proportions, skins and Standard animations remain untouched.
Both weapon stances, mechanical audits and original/HQ source identity are
checked before packaging; hidden legacy clips remain byte-exact. Native,
multiplayer, platform and artistic acceptance are separate gates.


Original collection visibility must be established before reading a rig or
constructing choreography. Major's primary upper rig, mesh and tags live in
hidden authoring collections: ordinary evaluated_get calls returned a stale
pose and a19.528-unit apparent binding error. With the existing temporary
root-link helper active for the actual rig/mesh/tags, Blender166 matches native
upper165 within0.026920units, without changing weights, geometry or tolerance.
Original memberships are restored afterwards. Source preparation alone does not certify artistic acceptance. Earlier inactive
source-graph observations remain retained as diagnostic FAIL evidence.


Major uses its own `author_major_rig.py`: an open-palm challenge with two
quiet beckons and a four-second ClubBoxStep. The free left hand releases the
weapon while the original right-hand weapon tag stays attached. Finger
uncurling follows the actual original finger basis; the wrist is not forced
through an isolated rotation. Both native weapon stances retain exact vertex,
normal and tag endpoints. The original primary and full-HQ topology are
validated by `package_penguin_rig.py --model major`; its default Penguin
engine entries remain byte-identical.

Major's original boots cross the world centreline. Classifying soles by world
Y incorrectly assigned one toe to the opposite leg and prevented real contact
convergence. The author instead reads the original leg-subtree vertex weights
and rejects unclassified low shoe vertices. Skin weights and all existing
contact/deformation thresholds remain unchanged. Actual source skinning
determines the sole error, corrected by the ankle IK target. An independent
MD3 decoder checks all160quantized output frames against those original foot
regions. Earlier failed exports remain in private QA. This does not certify
whole-frame visual quality, Linux playback or final release acceptance.


Liz has a separate ClawChallenge and TailSideRock, using the genuine original
`liz2.blend` source. Its lower idle frame150 is source106, not151; upper
141/142 matches source142. Exhaustive original-action correspondence is
recorded privately, followed by the unchanged0.04UV/geometry gate. The first
upper export pulled the original hard-weight shoulder seam outside its native
range. That failed export remains retained. The correction controls the
upper arm and expresses the challenge through the original carried elbow
axis; no wrist-only rotation or weight modification is used. The real five
tail joints counterbalance alternating side steps. Both stances, native
vertex/normal/tag endpoints, original full-HQ topology and all160quantized
sole contacts are checked independently. The existing packager accepts
`--model liz`; Penguin and Major engine entries remain byte-identical.
Artistic, native platform, listening and final release gates remain separate.


Kyonshi has its own VampireBeckon and RobeSideStep using `md3me367.blend`.
Original lower idle180 matches source181. Normal upper165 matches source132;
the actual gauntlet stand is154 and matches source139. The gauntlet frame is
read from animation.cfg rather than assumed to follow the normal stand. A
previous private probe incorrectly tested166; it remains unqualified evidence.
All3originalLOD mesh sets are independently matched by actual UVs/positions
and retain the unchanged0.04binding gate. Surface order differs between LODs
and is explicitly preserved. Feet are identified by original leg weights
across the actual three lower meshes. Independent MD3 decoding checks all160
Dance frames separately in each originalLOD, without moving exported sole
vertices or changing weights. The true upper elbow and original finger basis
carry the beckon; garments and tags follow their actual source rig.

`package_penguin_rig.py --model kyonshi --lod primary|1|2` uses the existing
MD3 clip compiler for both weapon stances, retaining each originalLOD's legacy
clips. The shared animation manifest must agree before component archives are
merged. Only primary companions receive the existing full-HQ generation,
verified against original full-HQ source topology. Models without reduced
originalLODs reject those CLI options. Penguin/Major/Liz engine entries remain
byte-identical. Native renderer, multiplayer, artistic and final release
qualification remain separate from these mechanical export checks.


The first Kyonshi side steps were mechanically valid but visually hidden by
the long robe. That trial is retained, including its scoped runtime results;
it is not the final Dance candidate. VampireHopStep uses four slower hops
with explicit anticipation, knee flexion, flight and landing. Root and foot
curves are authored through the actual source rig; intended flight heights
are recorded rather than presented as planted contacts. All6Offensive source
MD3s across the three originalLODs remain byte-identical. The revised Dance
requires its own visible/native checks. Keel and SMarine are unchanged.

`verify_source_rig_sole.py ASSETS AUTHORED OUTPUT.json` independently decodes
the original and generated native MD3 vertices using explicit original-weight
foot-index receipts. It reports all actual per-frame errors and allows the
recorded deliberate flight offsets. The original contact threshold is1/64
modelunit. It does not certify the anatomical region selection or artistic
quality. A deliberately wrong flight target is rejected even when cached
author errors claim zero. Old receipts without explicit regions are rejected
instead of guessing feet from world-space halves.


Merman's genuine `merman-anim-final-LOD.blend` lower rig is one articulated
tail. AquaticClawChallenge uses its actual elbow and four original finger
chains. ArticulatedBodyWave follows the actual tail joints with phased
curves and original rest skinning. Connected finger descendants must follow
a changed finger base; leaving old child targets produced a real0.146778
FK error, retained in private QA. No FK tolerance was relaxed.

Separate perLOD root corrections initially differed by0.046662modelunits.
The revised tail keeps the real supporting distal joints' orientation and
uses one source support joint plus all3original skins to control one common
root curve. OriginalLOD root corrections are now byte-identical. The native
quantized support error is0 for primary and at most1/64 for both reduced
LODs. No exported vertex is flattened or shifted to fake contact. Both
weapon banks and15source companions retain original endpoints and strict
deformation checks. Earlier failed/obsolete trials remain private evidence.

The existing packager accepts `--model merman --lod primary|1|2`. The explicit
single support role is allowed only for this source-proven jointed-tail
model; bipedL/R regions remain required otherwise. The independent MD3
checker verifies the actual support trajectory. Previous Major/Liz/Kyonshi
checks retain their numerical results, and Kyonshi's engine entries are
byte-identical through the new optional packaging branch. Visual, native,
multiplayer, listening and final platform acceptance remain separate.


Sergei uses the genuine dmo-final.blend original rig, with the weapon in the
LEFT hand and the released RIGHT support hand. RightFistChallenge and a
slower HeavyRunningMan are authored on the actual shoulder/elbow and leg
chains. All three original LODs and the existing fullHQ retain native UVs,
materials, tags and exact original vertex/normal endpoints. Standard assets
and the approved Keel/SMarine gestures are unchanged.

The original hard elbow weights stretched several edges during the new
motion. Merely adding smoothing also compressed real elbow-cap edges; those
failed trials remain private QA evidence. The temporary rig instead uses
mesh-adjacency harmonic weights on the original two-bone elbow region and
the existing Blender Armature volume-preserving deformation. Original source
files remain unchanged. The modified weights are not claimed to be original.
Existing non-normalized influences are normalized before preserving other
influences; otherwise Blender's per-group clamp changes the original pose.

A per-vertex inverse bind is measured through the actual Blender modifier
with four affine probes and a separate holdout. The primary holdout error
is below0.000005modelunit and the corrected original displayed-pose error
is below0.000014modelunit. The existing stricter export endpoint and
per-edge deformation gates still apply; neither was relaxed. Only baked
MD3 vertex data are used at runtime, with no new renderer or animation system.
The independent quantized-MD3 sole check covers all3originalLODs. These
mechanical checks do not certify all-frame artistic quality or platforms.


Source registration additionally supports explicit `refine_uv=True` for old
quantized exports whose few unique UV anchors are biased. All UV-compatible
observations contribute to one proper rigid SVD transform; no scale or
nonrigid fit is allowed. The final unchanged0.04modelunit per-vertex gate
still rejects deformed or mismatched sources. The optional candidate is
adopted only if it improves the maximum vertex error. Defaults are unchanged:
all5Major MD3 outputs remain byte-identical. Eight independent Blender tests
cover rigid endpoints, deformation rejection, graph restoration and genuine
zero-vertex surfaces without synthetic UVs or vertices. Skelebot's genuine
lower source improves from0.044244 to0.026820 under the same final threshold.
Existing candidate package receipts retain their actual historical tool
hashes; this offline-only option does not replace passed runtime evidence.


Skelebot uses the genuine robodeath-armature1.blend split rigs, their actual
free-left shoulder/elbow/hand chain and original weighted leg regions.
PistonChallenge raises and deliberately advances the free hand, with short
mechanical holds. MechanicalLockStep alternates planted/lifted steps and
upper-body locks. Original native/source axes differ by about90degrees;
authored native offsets are transformed through the measured rigid source
registration rather than mistaken for bone-local axes. The right-hand
weapon chain is retained. EdgeSplit is disabled only during offline source
evaluation so original vertex indices stay stable; original normals, UVs,
source files and native endpoint bytes remain preserved.

The refined fullUV rigid fit retains the existing0.04source gate. Independent
quantized sole errors remain below0.0074modelunit. Both weapon banks and
the existing fullHQ pass the unchanged mechanical checks. The existing
packager accepts this primary-only source; no reduced original rig is
invented. All5Major engine entries remain byte-identical after the optional
Skelebot packaging branch. The old v1 author and review ZIP are preserved.
Full native/visual/multiplayer/platform acceptance is separate.


Tony is matched to the genuine gangter/28.blend original, not the Sergei
source. Normal upper165/source166, gauntlet154/source155 and lower185/source186
match through the same optional fullUV rigid fit and unchanged0.04gate.
The real empty belt and vest surfaces remain empty. PalmDismissal uses the
free LEFT arm, while the RIGHT original hand keeps the weapon tag. The
actual left clavicle participates in the arm swing; fixing it to the torso
stretched two inner-shoulder edges by up to0.700357modelunit outside the
original range. The coordinated original collar fixes that failure without
changing the requested hand target, verified below0.0001modelunit per pose.
Original finger-base relaxation carries connected descendants together.

ClubTwoStep uses authored lateral plant/gather and forward/back variations,
with original source-weight foot regions and fixed-length leg chains.
The genuine empty first lower surface requires explicit surface/vertex
receipts, not guessed surface0 indices. Invalid receipt trials are retained;
all5motion files remain byte-identical through that metadata correction.
Bothstances, exact native endpoints, primary/fullHQ and independent actual
sole errors at most0.007325pass their mechanical gates. All5Skelebot engine
entries remain byte-identical through the optional Tony packaging branch.
Native playback, full visual acceptance and platforms are separate gates.
