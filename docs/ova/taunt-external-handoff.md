# Taunt production and companion integration

The later Owner directive assigns animation production to the existing OVA project. The former external-author hold is superseded. The historical CR3 release did not replace choreography. New content remains unapproved until its mechanical, visual and runtime checks pass.

Keep the existing standard animation, movement lower-body frames, frame ordering, UVs, surface topology and attachment tag names. Supply authored torso MD3 clips per character plus frame interval and complete loop range. Preserve the approved SMarine V11 until the Owner supplies and approves its replacement. Include the original source SHA-256, character/provider, rights/provenance and authored-file SHA-256 for every clip.

Use the existing tools/ova/prepare_taunt_model.py loader, frame/tag validator and compile_clips path. It checks finite bounds/transforms, compatible vertex streams and actual changing positions. Existing OVA_TAUNT manifest versions and gameplay IDs remain the runtime contract: Standard 0, Offensive 1, Dance 3. Existing unexposed legacy slots remain compatible; do not renumber snapshots or create new selection states. Preserve the shared server cooldown and MVP capture path.

An imported clip must be checked with its original and HQ LOD, skin, tags and weapon attachment, in menu preview, remote player/spectator and MVP recording/reload. A valid MD3 is not visual approval. Reject anatomical distortions and incomplete loops. Keep old source/clip hashes and visual comparisons for rollback.

QL originals and derivatives stay in the private local provider/cache. Accept only independent choreography/tool code or properly redistributable OA assets for public source/packages. Do not put supplied proprietary MD3s in Git or release staging.


The current offline tools read original local MD3s into a temporary Blender rig.
`md3_motion_bind.py` fits observed rigid motion and propagates weights only over
actual mesh edges. Fully observed rigid armour shells retain their anatomical
segment; a geometric elbow-plane split must not bind a shoulder plate to the
forearm. Pivot-fit residual and unobserved axes are evidence, not anatomical
approval. Any manually chosen pivot must be recorded as an authoring choice.
`blender_md3_clip.py` restores original topology, UVs, materials, normal winding
and attachment names when exporting companion frames.

Paired cosmetic clips use manifest 6 (one stance) or 7 (two weapon stances),
with `lower_dance.md3` in the existing local provider namespace. The lower
companion contains only the Dance frames, shared by both upper weapon banks;
offsets are validated and decoded centrally. Offensive chest motion lives in
the upper mesh and never substitutes native legs. Only an idle, grounded
character may display the authored lower part. Locomotion interrupts that lower
pose for the remainder of the gesture; prediction, usercmds, collision and
recorded gait frames remain unchanged. The original gameplay IDs, server
cooldown, Pure requirements and legacy manifests remain compatible.

Keel Offensive follows the Owner's clarified sequence: point at the opponent,
adduct the upper arm toward the middle while flexing the elbow about 90 degrees,
bring the hand beside the opposite side of the head, expose the throat with a
slight head tilt/chest lift, sweep across the throat with lateral shoulder
movement, then recover arm/head/chest together. The weapon arm relaxes outward
about 20 degrees with modest elbow flexion and returns. SMarine V11 is preserved;
retargeting must adapt anatomy without changing that approved source asset.

Keel's arm IK is solved at authored key poses only. Parent-local shoulder
rotation uses shortest-arc interpolation between those keys. Elbow hinge
flexion, forearm pronation and wrist flexion are separate scalar channels;
per-frame target/pole re-solving must not reintroduce recovery flips. The
pointing hand bends eight degrees inward toward the torso midline. The
latest Owner rotation sequence uses the original grip as its only reference:
90 degrees at the point,135 during the inward fold,180 at the throat, then
hold through the sweep and recover to zero on return to the weapon. Forearm
rotation uses an unwrapped scalar, separate from elbow flexion and the two
bounded wrist channels. The acquired inward hand bend is carried through the
gesture. The proximal arm path and original grip endpoints remain preserved. Hand weights are confined
to the actual local wrist seam, with the established upstream arm skin frozen.
Rigid armour, limb lengths and original rest geometry remain preserved. Check
all intermediate frames, including the return, rather than key poses alone.

Blender is an offline authoring dependency, not a client/runtime dependency.
Authoring rigs, original/derived QL meshes and private review media must remain
outside distributable source and packages. A private QA bank is not proof that
the install-time local generator has been completed.
