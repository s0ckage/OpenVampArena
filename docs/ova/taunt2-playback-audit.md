# Taunt 2 geometry audit for OpenVampArena 0.9.8.6

## Measurement

The baseline is the `ddc07fd7` owner-test client, its OpenArena packages and the locally installed Steam App 282440 provider's existing cache. The [offline audit](../../tools/ova/audit_taunt_playback.py) reads the clip ranges, weapon and gauntlet banks, mesh vertices, triangles and companion bindings. It evaluates triangle areas at each integer playback millisecond and calculates the exact minimum edge length over each linear blend. Meshes with a closed, consistently wound surface also receive a signed-volume measurement. An open surface such as a split arm is assessed by its local geometry and its fit at the adjacent segment.

The baseline covered 172 MD3 clip variants across 41 provider/model pairs, including the generated Bones LOD 2. It also found that the shipped OpenArena Major HQ torso companion has an incompatible binding with the current primary clip. The renderer continues with a compatible lower detail model in that case. The eight Angelyss and Neko atlas variants add 928 stored gait poses. The audit evaluated the gesture at five-millisecond steps and sampled 108 numerically consecutive pose pairs per variant at 25%, 50% and 75% blending. The minimum measured intermediate area in these gait blends was 0.0715% for Angelyss LOD 1. The isolated Vulkan client confirmed that both characters actually played Taunt 2 with different gait frames 114 and 115. End-to-start loop pairs, transitions between different animation ranges and final visual qualification still need coverage.

## Doom's shoulder and sleeve

The previous edge solver fixed each keyframe independently. An edge could satisfy the measured length envelope in both frames while a triangle folded to opposite sides of the sleeve. Doom's primary mesh, surface `u_larm`, triangle vertices 87, 84 and 86, demonstrates the failure. At the blend between frames 35 and 36 it retained roughly 0.4% of the smaller adjacent area.

The revised Doom recipe carries the previous correction forward and constrains the orientation and area of triangles at the seam. The shoulder plate, wrist ring and hand use the exact authored positions for all 45 primary keyframes. The same anchors are transferred into the simplified variants. Animation cadence, clip endpoints, textures and attachment tracks are preserved. The HQ generator checks the winding of each introduced triangle against the original triangle throughout the linear blend via a polynomial bound. The work is performed when preparing assets.

| Doom detail | Minimum edge during a blend, before → after | Minimum triangle area during a blend, before → after |
| --- | ---: | ---: |
| Primary | 11.3% → 89.4% | 0.4% → 85.4% |
| LOD 1 | 9.5% → 89.5% | 0.5% → 85.5% |
| LOD 2 | 20.2% → 87.4% | 7.7% → 89.7% |
| HQ | 4.1% → 86.4% | 0.4% → 65.3% |

Each percentage is relative to the smaller corresponding value at the two ends of its blend. The two measurements apply to individual edges and triangles. Doom's least preserved LOD 2 keyframe edge against neutral increased from 60.4% to 61.3%. The worst LOD 2 triangle at a keyframe improved from 51.0% to 60.1% against neutral. The comparisons include the active local cache and a fresh bake of the corrected recipe from the same pinned local installation.

The Windows RX 5700 client mounted the exact corrected cache and played Doom's real animation through frame 44 with Vulkan, OpenGL 1 and OpenGL 2 on `oa_dm1`. Vulkan reported loading the HQ taunt companion. A pixel alignment matched the project owner's annotated screenshot to the earlier capture of the faulty shoulder. The affected blend was captured again in the real avatar playback with the same camera and 5 ms time steps. The viewport shows the shoulder plate over the arm and the hand at the throat. The two traces match around frames 35 and 36. The OpenGL 2 model-viewer fixture also renders that frame pair at a fixed fraction with each tested detail tier.

Both build scripts now stage `ql_finger_taunts.py`. The module is required when a user prepares the local Anarki and Slash animations. A fresh isolated preparation from the current recipes generated all 26 models, with the Anarki and Slash HQ companions present and Keel's lower HQ geometry byte-identical to its previous version. Windows and Linux CI both passed the staged recipe comparison. [Build run](https://github.com/s0ckage/OpenVampArena/actions/runs/48108963988)

### Local profile and fresh recipe comparison

On 11 December, the locally installed Steam App 282440 source produced a fresh Doom cache from the current recipe. The existing user-profile cache was last written on 3 December. The continuous area audit evaluated the entire 45-key Offensive clip for the three torso surfaces at each of the four detail levels. Each value below is relative to the smaller area of the same triangle at adjacent keys.

| Detail | Free arm, existing profile → fresh bake | Weapon arm, fresh bake | Adjacent torso, fresh bake |
| --- | ---: | ---: | ---: |
| Primary | 0.205% → 85.376% | 99.888% | 98.079% |
| LOD 1 | 0.307% → 85.456% | 99.873% | 99.482% |
| LOD 2 | 7.636% → 89.657% | 99.896% | 99.960% |
| HQ | 0.017% → 65.306% | 99.892% | 96.013% |

The weapon-arm minimum and its neutral-volume ratio are identical in these two caches. The lowest fresh signed volume on the closed weapon-arm surfaces is 99.757% of neutral. The weakest fresh HQ torso triangle at a keyframe is 47.972% of its neutral area. The aggregate surface results cover the arm and torso triangles. Plate-to-torso gaps, local winding against the plate's rigid transform, and the model switch at gesture boundaries need separate checks. The engine continues to animate the legs independently and changes the separate torso model at the taunt boundary.

Local evidence under `BETA_0986_WORK` is `doom-local-active-continuous-20261211.json`, `doom-source-rebake-continuous-20261211.json` and `doom-source-rebake-20261211.log`. The existing user-profile cache was preserved.

### Rigid HQ surface points

The [armour audit](../../tools/ova/audit_doom_armour.py) tracks every pair of distinct points on the identified free-arm plate and on the complete rigid weapon-side shell. It measures all 45 Offensive keys and the analytic minimum over each linear blend. The 2-unit torso proximity scan uses the nearest neutral triangle and barycentric coordinates, then tracks that material point throughout the gesture.

| HQ region | Minimum pair length against neutral, before → after | Minimum pair length through a blend, before → after |
| --- | ---: | ---: |
| Free shoulder plate | 83.67% → 98.52% | 98.72% → 99.71% |
| Weapon arm and shoulder | 96.45% → 97.07% | 99.93% → 99.93% |

The HQ recipe transports the original curvature offsets in the moving rigid surface frame. The existing continuous triangle winding guard evaluates those same generated positions. Primary and both native LOD clip files, the clip configuration and the original art hashes match the baseline. The new local cache ran through frame 44 in Windows Vulkan, GL1 and GL2. Matched Vulkan captures span both shoulders. The largest measured separation among the selected matching points on the HQ weapon seam is still 4.74 units. The moving closest surface at that key is about 2.68 units away. A separate surface sweep sampled every key and eight intervals per key pair at neutral shoulder attachments and adjacent edge midpoints. The maximum nearest distance of the new HQ free plate is 2.495 units with a conservative 2.524-unit upper bound between samples. The weapon-side maximum is 2.687 units with a 2.715-unit upper bound. LOD 1 reaches 3.390 units at the weapon side, with an upper bound of 3.417 units. These are geometric measurements on the selected seam points. A dedicated transition comparison with the different stock HQ tessellation and a full seam fit remain open. See `doom-seam-surface-sweep-a1b991fd.json`.

Local evidence in `BETA_0986_WORK` includes `doom-armour-baseline-81ee5518.json`, `doom-armour-rigid-hq-20261211.json`, `doom-rigid-hq-surface-20261211.json` and `beta-p0-qualification/doom-rigid-armour-hq/captures/results.json`.

### Local torso fit on 26f31e75

A QA fit moved only welded torso vertices close to either attachment. The fit pinned shared arm coordinates and the first and last key, so the two rigid plates kept their exact positions. It measured both seams at all 45 keys and eight intervals per key pair. Torso area and orientation were compared with the current cache at sixteen intervals per pair.

| Detail | Free side, original → trial (units) | Weapon side, original → trial (units) | Minimum retained triangle-area ratio |
| --- | ---: | ---: | ---: |
| Primary | 2.573 → 2.301 | 2.516 → 2.279 | 93.51% |
| HQ | 2.495 → 2.271 | 2.687 → 2.423 | 91.12% |
| LOD 1 | 2.617 → 2.505 | 3.390 → 3.175 | 93.92% |
| LOD 2 | 2.851 → 2.600 | 1.909 → 1.715 | 99.06% |

The area ratios compare the minimum sampled triangle area before and after the trial. All compared normals remained on the same side, with minimum cosine 0.973. Remaining gaps and stock-HQ transitions require correction and actual playback verification. The fit was staged only in a private test cache. Windows Vulkan loaded the unchanged baseline and the candidate, completed both angles through frame 44 and produced 50 captures at each of the four requested detail levels per version. The fixture validates the exact cache hash before and after playback. One earlier candidate run had been rebuilt by the normal verifier and was discarded. Evidence `doom-torso-seam-fit-26f31e75.json` and `beta-p0-qualification/doom-torso-fit-live-26f31e75/captures-v3`.

At both Offensive endpoints the primary and both reduced tiers coincide with the stock standing surfaces. The independently tessellated stock HQ and taunt HQ surfaces differ by up to 0.974 world units on the torso, 0.509 on the free arm and 0.798 on the weapon arm in the two directional vertex-to-surface probes. Seeding the current continuous winding guard with the complete stock HQ topology retains 120 of 122 torso edges, 75 of 100 free-arm edges and all 91 weapon-arm edges. Forcing all stock splits would reintroduce orientation failures. Evidence `stock-idle-endpoint-distance.json` and `stock-hq-topology-guard.json` beside the private fit. The published baking recipe remains unchanged.

### Torso fit in the local Doom recipe

The validated fit is applied during optional Steam App 282440 asset preparation, including all four detail tiers. It solves for adjacent torso displacement using the observed neutral bindings and checks continuous winding before retaining the result. It expands existing culling bounds only on changed interior frames. Both rigid sections, the attachments, the endpoint poses and other clips matched the previous outputs. The local provider reproduced all five Doom output entries. Its 132 other taunt payloads were unchanged.

Windows native Vulkan, GL1 and GL2 played the corrected sequence through frame 44 for each requested detail tier during idle, walk and run. The largest sampled residual is 3.175 units on the weapon-side LOD 1 seam. The independent stock-HQ tessellation still differs at the endpoint. See `beta-p0-qualification/doom-torso-fit-production-a81bdca4` for the numerical measurements, the precise before-and-after cross sections and the runtime recordings.

### Shared Doom HQ topology

The local preparation on `a4bc9bfb` uses the same subdivision edges for stock and taunt HQ meshes. Candidate edges pass the continuous orientation and projected-area guard in both motion sequences. Where the curved subdivision fails during stock animation, a linear position is used away from the two original standing frames. The final common plan omits four edges of the preceding taunt HQ mesh. All original stock positions, vertex normals and attachments are preserved across its 153 frames. For Offensive, the complete positions and normals on all three surfaces are byte-identical at both endpoints to the ordinary HQ standing frame 151. The stock HQ mesh adds 288 subdivision vertices to the 347 original vertices. Its surface vertex counts are 214, 206 and 215.

The local package verification rewrote two geometry files, ordinary Doom upper HQ and the Doom HQ taunt. The 77 other player-HQ entries, ten weapon entries and 136 other taunt entries retained their payload hashes. A separate verify-only run accepted the resulting archives byte for byte. Three native Windows renderers each tested idle, walk and run with both HQ assets registered, through all 45 keys. See `beta-p0-qualification/doom-matched-stock-hq-8483e5db-v3/{preparation,armour,results}.json` and `doom-hq-join-*.png`.

The HQ seam comparison still measures 2.420 units from the weapon-side witness to the closest torso at the worst paired location. A separate LOD 1 weight trial measured 19 settings. The tested higher stiffness slightly improved the weapon-side sample while increasing the free-side distance. Stronger fits reduced adjacent triangle area. The LOD 1 residual and the Neko and Angelyss transitions remain open. The trial measurements are in `lod1-seam-controls.json` in the same QA folder.

The next LOD 1 pass follows the closest cloth triangle when the plate crosses a face boundary. It keeps both plates, the stock joins, clip endpoints and all attachment tags intact. Across 45 keys and eight intervals between keys, the largest free-side gap falls from 2.505 to 2.240 units. The weapon-side gap falls from 3.175 to 2.843 units. The lowest sampled torso area remains 98.09% of the previous minimum for that face. The continuous winding guard passes. The primary, HQ and LOD 2 files are byte-identical. A fresh local QL preparation supplied the tested cache and kept the 132 entries of the other characters byte-identical. Windows Vulkan, GL1 and GL2 ran idle, walk and run with the remapped LOD 1 through frame 44. The measured weapon-side residual remains. Evidence `beta-p0-qualification/doom-torso-contact-remap-v2`.

## Lucy and Xaero local Steam App 282440 companions

The aligned seam constraints also improve the keyframe geometry of Lucy and Xaero while preserving their 70-frame timing and the original attachment tracks. The strongest difference is Xaero's HQ seam with a minimum triangle at a keyframe of 3.7% of its neutral area in the existing cache and 38.6% in the regenerated cache. His weakest measured triangle during a blend rose from 53.0% to 90.8% relative to adjacent keys. Lucy's smallest HQ triangle at a keyframe increased from 33.0% to 51.4%. The weakest between-key area across her four details stayed above 95% in the regenerated cache. Their local Windows runs reached frame 69 with the corrected models under GL1, GL2 and Vulkan.

## Steam App 282440 retarget comparisons

All 19 retargets were measured with the same optional seam constraints. The qualified set uses the correction for 14 models. A full isolated preparation reproduced the 70 MD3 and clip configuration entries byte for byte. In Grunt's four tiers, the smallest between-key triangle area rose from 0.3% to 73.5% of the smaller adjacent key. In Anarki's four tiers, it rose from 0.6% to 96.0%. The retained candidates resolve their original torso time ranges and weapon attachments. The Windows client played each corrected gesture through its final frame at the tested quality settings.

The local preparation now uses model-specific fits for Mynx, Sorlag, Uriel and Visor. The HQ tessellator runs the continuous guard. Mynx, Uriel and Visor use adaptive subdivision so that their new edges follow the original geometry more closely. The reduced triangle counts for the four HQ companions are 421, 818, 421 and 466 respectively, compared with 749, 846, 889 and 750 before. The installed stock assets, animation cadence and attachment tracks stay byte-identical. The 12 primary and simplified models preserve their original geometry at the gesture endpoints and outside the Offensive bank. The regenerated cache reproduced unchanged members for every previously corrected model.

| Local model | Worst triangle during blending across all four tiers | Worst keyframe triangle against neutral across all four tiers |
| --- | ---: | ---: |
| Mynx | 80.94% → 92.66% | 15.36% → 31.42% |
| Sorlag | 8.43% → 88.49% | 3.94% → 35.88% |
| Uriel | 1.38% → 80.24% | 6.99% → 59.00% |
| Visor | 11.20% → 91.83% | 9.36% → 55.58% |

The shortest relative edge during any blend fell by 1.4 percentage points in Mynx LOD 1 and by up to 0.5 points in Visor LOD 1. Mynx LOD 1's least preserved keyframe edge relative to neutral fell from 66.53% to 64.89%, with its least preserved triangle improving from 24.59% to 40.90%. Slash retains the existing recipe, which already preserved at least 93% of the smaller adjacent triangle during interpolation.

The isolated Windows client ran each corrected model to its last frame with Vulkan, GL1 and GL2 at the four requested detail settings. Logs confirmed actual submission of the HQ mesh for all four models in each renderer. The other tiers were audited from the bound MD3s. Forty-eight model playbacks yielded 432 in-game captures. The runs used the existing native test binary and the newly prepared local cache.

## Liz OpenArena integration

The [release repair recipe](../../tools/ova/repair_oa_offensive.py) applies the seam solver to the released 70-frame clip with a separate calibration for each detail tier. It verifies the exact released input MD3s and configuration. The original start and end geometry, attachment tracks, topology, texture coordinates and all frames outside Taunt 2 match the baseline. Integrated staging uses the usual Liz, shared LOD and shared HQ PK3s.

| Liz detail | Minimum edge during a blend, before → after | Minimum triangle area during a blend, before → after |
| --- | ---: | ---: |
| Primary | 17.5% → 77.5% | 0.9% → 65.6% |
| LOD 1 | 17.3% → 87.6% | 0.3% → 79.5% |
| LOD 2 | 12.3% → 83.8% | 1.2% → 80.3% |
| HQ | 21.1% → 77.2% | 0.9% → 74.7% |

The primary and LOD 1 minimum keyframe edge relative to neutral decreased by 2.6 and 6.9 percentage points. Their minimum triangle areas at keyframes and during blending improved. Visual comparison in the isolated Windows client shows the corrected shoulder seam at the original pose, with the lower body and weapon attachment intact. The Windows client played the candidate through frame 69 with GL1, GL2 and Vulkan, and the logs show stock, HQ and reduced-detail asset registration as applicable. Full product acceptance remains open.

## Major OpenArena integration

Major's old HQ taunt had 178 frames while the primary companion had 223 and different attachment data. The release package generator rebuilds HQ from the corrected primary clip and applies the measured seam corrections to both simplified tiers. The primary minimum triangle during interpolation increased from 8.7% to 71.9% of the smaller adjacent key. The new HQ reaches 71.3%. The Vulkan client reported loading the rebuilt HQ companion and played the original 90-frame Taunt 2 through frame 89.

The integrated Liz and Major stage was checked in 24 Windows client executions, covering three renderers and four requested settings per model. The runtime mounted the regular PK3 paths and reached Liz frame 69 and Major frame 89 in every run. The eight corrected bindings matched the previous qualified local fixtures byte for byte. Independent archive validation confirmed CRC integrity, the same member order and unchanged bytes for unrelated members.

## Ayumi, Beret and Sergei

Eight candidate calibrations per tier were evaluated against the original MD3s. The selected parameters improve both the keyframe triangle minimum and the interpolated triangle minimum in every tier.

| OpenArena model | Worst triangle during blending across all four tiers |
| --- | ---: |
| Ayumi | 0.12% → 22.47% |
| Beret | 0.42% → 10.80% |
| Sergei | 1.94% → 49.55% |

The exact seven rebuilt archives passed CRC, member-order and unrelated-member byte checks across the five OpenArena models. Their changed members and provenance are in the [archive receipt](oa-offensive-release-provenance.json). Ayumi, Beret and Sergei reached their final gesture frames in 36 Windows client runs with Vulkan, GL1 and GL2. The HQ taunt mesh was submitted in all nine corresponding runs. Beret's HQ shoulder remains a detailed visual review item. The capture runs used the staged packages with a matching isolated client profile.

An additional offline check solved for triangle-area minima across the continuous linear blend of every adjacent gesture key on all 20 OpenArena variants. The worst ratios relative to the smaller adjacent key were 22.47% for Ayumi, 10.73% for Beret, 65.63% for Liz, 71.31% for Major and 49.53% for Sergei. The check evaluates both endpoints and the stationary points. An independent NumPy polynomial-root comparison over 2,048 synthetic cases agreed within 8.10 × 10⁻¹³ in absolute doubled area. These values describe individual triangle areas. The integrated gait axis, silhouette and perceived motion still require their own checks.

## Remaining qualification

The extended audit reads `animation.cfg`, applies the same leg frame remap as CGAME and identifies the start of the loop suffix, including reverse crouch-walk and reverse walk. It found nine supported loop pairs for each of the eight detail variants. Neko's body triangle at the blend of run poses 111 and 126 retained 0.92% of the corresponding neutral area's size across all tiers. Angelyss LOD 1 showed a 0.73% triangle in the crouch-walk loop between 93 and 100. Switch results use a conservative model of old pose to new animation entry. The gait fractions are samples.

The paired correction experiment on Neko HQ at 207–208 raised the least midpoint triangle relative to neutral from 19.88% to 40.97%. A fit of Angelyss at 143–144 improved the midpoint but worsened the between-key area at other gait fractions. A second fit of all 106 sequence and nine loop pairs improved several worst body triangles in both models but also reduced other stock-pose and clothing minima. Those versions are unsuitable for integration. Further qualification needs the neighbouring gaits, loop closures and the actual client.

The existing Angelyss and Neko atlases ran in 24 isolated Windows sessions covering both models, all three renderers and four requested detail settings per combination. Every run started the gesture with two distinct gait frames, released movement during playback and recorded 23 screenshots through recovery. These captures qualify the tested renderer paths and provide reference material for the arm and shoulder poses. The slow-motion and loop-seam corrections remain open.

The 5ea72eec package was audited with seven interior weights per gait pair, at 5 ms intervals through the Taunt 2 gesture. For each reported worst triangle the audit also measures the same untaunted gait blend, relative to the smaller area of its two stock keyframes. Neko's body triangle at the 111–126 seam retains 99.754% in the untaunted blend and 0.922% of its blended neutral area during the gesture, consistently across all four detail variants. The worst Angelyss LOD 1 clothing triangle at the 93–100 seam retains 101.191% in the same stock comparison and 0.731% during the gesture. Other triangles do collapse in stock gait blends. The strongest failures identified here require correction of the gesture across gait poses.

On the exact Neko HQ atlas, a bounded local correction raised the worst midpoint body area at 111–126 from 0.922% to 6.60%. It worsened other sampled edge or area minima, so the trial stays out of the asset packages. Raw measurements are in `D:/OpenVampArena_NEXT/BETA_0986_WORK/taunts-loop-triangle-5ea72eec.json` and `neko-hq-111-126-targeted-exact-5ea72eec.log`.

### All integrated gesture banks

The exact `db897266` Windows media were checked with three interior weights for each of nine `animation.cfg` loop pairs per variant, sampling gesture time every 5 ms. Each gesture covered the primary, HQ, LOD 1 and LOD 2 atlases for each player. The audit uses the active block cadence. It resolves Mockery to Defensive for atlases with three stored gesture banks, as the renderer does for older recordings.

| Gesture | Angelyss minimum area vs blended neutral | Neko minimum area vs blended neutral |
| --- | --- | --- |
| Offensive | 0.731%, LOD 1 clothing, 93–100 | 0.922%, LOD 1 body, 111–126 |
| Defensive | 0.482%, LOD 1 body, 197–209 | 0.209%, LOD 1 body, 128–135 |
| Dance | 0.584%, HQ body, 197–209 | 7.334%, LOD 1 body, 111–126 |
| Mockery | 0.390%, HQ body, 101–109 | 0.209%, LOD 1 Defensive alias, 128–135 |

These sampled minima identify where to inspect the exported source-rig poses and their neighbours. Correcting the previously identified Offensive seam alone would leave other deformations. The motion and silhouettes still need visual verification after editing. The four reports are stored as `D:/OpenVampArena_NEXT/BETA_0986_WORK/taunts-db897266-<gesture>-loops.json`.

### Original-rig trials on Neko and Angelyss

The original Blender rigs reproduced the shipped Defensive minima at the measured primary seams. Blender's volume-preserving armature option reduced Neko's body minimum at 128–135 from 0.209% to 0.101%. Narrower source-rig arm targets for those eight gait frames raised the minimum over Neko's nine primary gait loops to 1.690%. The sequence minimum stayed at 0.074%. The analogous Angelyss trial reduced a hair-area minimum from 94.050% to 93.419%. These Defensive experiments are kept in the private QA directory.

For Neko's live Offensive gesture, a source-rig trial scaled the free arm's parent-relative motion in the 16 original running poses. The export maintained the shoulder, elbow and wrist chain. The primary seam at 111–126 retained 33.14% of its blended neutral triangle area at the lowest tested sample, compared with 0.92% in the shipped atlas. The lowest running-loop geometry across the four detail variants subsequently moved to an unchanged pose pair at 93–100. The new poses retain the exact source stock positions, normals and attachment at the start and end of the gesture. Regenerating frames 111 and 126 from the authoring code reproduced the live comparison files byte for byte. Idle frame 181 reproduces its shipped atlas block.

All three Windows renderers played the Neko variant and the shipped reference on `oa_dm1`, starting from gait frames 113 and 114. Each produced 22 frames of the Offensive playback. The variant shows a continuous shoulder contour at the captured pose. These are staging runs of the new media. See `beta-p0-qualification/neko-offensive-bounded-arm-live-v2` and `taunts-neko-offense-constrained-all-tiers.json` under the local QA directory.

The additional qualification checked 15 sequence pairs, one loop closure and 295 candidate animation-entry pairs touching the changed Neko frames, across all four detail variants. The body area between keys fell from 0.174% to 0.101% at 114–128. HQ hand edge length between keys fell from 6.425% to 4.011% at 106–111. Constraining only the last running pose also weakened other minima around 125–126 or 111–126 in the sampled variants. The candidate remains in private QA. The authoring patch and the pair results are stored as `neko-offensive-bounded-arm-authoring.patch` and `neko-constrained-affected-gaits-comparison.log`.

The Angelyss Offensive trial tested three original-rig arm ranges at 93–100 and 181–195. On LOD 1, the most restricted range raised the lowest body triangle at 181–195 from 7.08% to 43.96%. On 93–100 the clothing minimum stayed at 0.731% for all three ranges. Continue at the original clothing weights and poses for those two gait frames. Raw measurements are in `explore-angelyss-offensive-chain-analysis-lod1.log`.

Doom's local visual captures use original in-game assets from the owner's Steam App 282440 installation. The captures and locally generated caches stay in local QA storage. The owner grant covers OVA's animation work. The underlying Steam App 282440 assets remain subject to the rights and packaging boundaries in the [licence report](license-clearance-0.9.8.6.md).

### Angelyss LOD 1 coat weights

The lowest-area Offensive triangle at crouch-walk frame pair 93–100 sits in the coat seam near the right thigh. The transferred source weights on its four neighbouring vertices range from 0.4% to 33.3% right-thigh influence. The [coat repair](../../tools/ova/repair_angelyss_coat.py) averages the source weights across this local seam and blends them back into the surrounding face ring. It bakes the result from the original OpenArena rig and writes only the 16 selected vertex trajectories in the eight affected Offensive atlas blocks. The original gait endpoints, stock mesh, attachment data and all other compressed gesture blocks remain byte-identical.

| Affected LOD 1 coat transitions | Pair count | Lowest area against blended neutral | Lowest area between gesture keys |
| --- | ---: | ---: | ---: |
| Consecutive crouch-walk poses | 7 | 1.95% → 76.36% | 4.95% → 99.08% |
| Crouch-walk loop 93–100 | 1 | 0.73% → 80.66% | 23.36% → 98.97% |
| Animation entry switches | 301 | 0.69% → 1.39% | 1.70% → 12.19% |

The comparison covers the faces incident to the patched vertices, with three gait fractions and 5 ms gesture sampling. The entry-switch minima remain low, and the results describe aggregate extrema for the tested region. The Windows client registered the repaired LOD 1 atlas in the local candidate fixture. On `oa_dm1`, baseline and candidate started crouch-walking Offensive at frames 96 and 97 under Vulkan, GL1 and GL2. Each run captured 22 frames through the release of crouch and the change of movement direction. The visual sequence covers that transition. The exact 93–100 closure is covered by the geometry audit. The staging evidence is under `D:/OpenVampArena_NEXT/BETA_0986_WORK/beta-p0-qualification/angelyss-lod1-coat-live`.

Neko's running- and animation-entry defects and Angelyss's other gesture banks remain qualification work.

The rebuilt PK3 passes CRC and member-by-member comparison. Only the specified LOD 1 atlas differs in the isolated Angelyss archive, and each decoded block matches the visual fixture. The combined release media contains that same Angelyss atlas alongside the verified Neko correction. The released bounds are retained. [Rebuild receipt](angelyss-lod1-coat-provenance.json)

The follow-up Neko trial confined motion changes to the body vertices adjacent to the running seam and the two loop endpoint poses. In the primary mesh the 35% blend raised the loop area minimum from 0.92% to 15.79%, but the minimum between gesture keys in 113 animation-entry switches fell from 0.371% to 0.083%. The local trial remains outside the media packages. The next source fit should constrain the residual at 111–151 along with the run loop and its immediate neighbors before rebaking all four variants.

At the Neko 111–126 running seam the worst shipped triangle has approximately 3.2 square units of doubled area at each gesture key, but the two pose normals have a dot product near −0.93 at keys 10–13. During the untaunted gait blend the normal dot product is 0.992. The collapse is caused by opposing deformed orientations across the gait poses. The earlier full arm trial aligns the normals, but has documented neighbouring gait regressions. A new bake that smooths the source weights in the same shoulder region brought the loop minimum down from 0.922% to 0.529%. The three source vertices already carry 98.96–100% influence from the same deform bone, so the next fit needs a shared shoulder orientation constraint across the running poses and their feasible animation-entry neighbours.

### Shared Neko shoulder orientation trial

A private retargeting trial carried the reference arm rotations through the torso and kept the shoulder, elbow and wrist chain connected in each gait. A second trial applied a bounded part of that motion to the 15 vertices around the shoulder triangle across eight Offensive gait poses. The local blend raised the lowest tested loop triangle area from 0.922% to 7.451% of the blended neutral area in primary, HQ, LOD 1 and LOD 2. On the primary mesh, the seven-fraction audit covered 11 consecutive transitions, two loops and 278 affected animation-entry pairs. The 100–112 switch fell from 2.885% to 0.124%. This candidate stays in the private QA directory. The next experiment can keep the verified gait keys and add a corrective interpolation sample specific to the running loop.

Vulkan, GL1 and GL2 on Windows each captured 24 frames for the staged candidate and the shipped reference, including running Offensive and a later direction change. Gesture starts differed by one gait frame in some runs. The exact loop and animation-entry comparisons use matching geometry samples. The staged clips and model audit are under `D:/OpenVampArena_NEXT/BETA_0986_WORK/beta-p0-qualification/neko-shared-shoulder-local-024-live` and `neko-shared-shoulder-local-024-all-primary.json`.

### Neko running blend with unchanged keys

A private interpolation probe kept every shipped position at the gait and gesture endpoints. The probe aligned the two shoulder triangle frames by their local orientations and calculated a smooth quadratic offset that vanishes at gait poses 126 and 111. It applied the strongest weight to the three affected vertex positions, including their duplicated vertices at the seam, and a smaller weight to their neighbours.

The primary-mesh comparison sampled 67 gait weights and nine substeps between each pair of adjacent gesture keys. Over the affected triangle ring, the released minimum was 0.219% of the blended neutral area. The best sampled quadratic trial reached 0.475% and the minimum edge remained below 3% of its blended neutral length. Some nearby calibrations reduced the edge minimum. The trial stays out of the media packages. The offline evidence is in `explore-neko-quadratic-midpoint-primary.log`. The next fit needs source joint rotation through the entire shoulder region and acceptance checks across the adjacent gait poses and detail tiers.

A second probe kept the quaternion signs continuous across the gesture and tested a wider shoulder neighbourhood. The local pose rotation reaches 256.22° along that continuous path. The best setting that improved both neighbouring minima still retained only 0.603% minimum triangle area and 3.718% minimum edge length. It remains a diagnostic candidate. Evidence is in `explore-neko-quadratic-continuous-midpoint.log` and `explore-neko-quadratic-shoulder-radius.log`.

The phase-local rotation interpolation evaluated the original shoulder triangles at each sampled gesture fraction and aligned their live local bases before blending between gait poses. With two rings of neighbouring vertices, the identified triangle improved from 0.735% to 4.863% of its blended neutral area and the weakest adjacent triangle from 0.219% to 0.785%. Wider rings reintroduced weaker edges or folds. The correction remains inadequate for asset integration. See `explore-neko-phase-local-orientation.log`.

### Source skinning before edge constraints

The original Blender rig reproduces the defect only after the edge projection. At authored keys 10–13 the directly skinned shoulder-face normals for 111 and 126 have dot products from 0.99827 to 0.99859. Applying the existing edge solver to the same positions changes them to −0.93262 through −0.92854. The solver preserves the lengths of individual edges and can reverse the face orientation. The same bake changes that face's orientation in several other poses.

An isolated source trial pins the three affected shoulder positions to their original skinned trajectories while solving the surrounding edges. At 111–126 the weakest area for the identified face increases from 0.735% to 98.79% of its blended neutral area. The sampled 114–128 entry area for that face decreases from 1.376% to 0.356% when both poses receive the same pinning. The trial remains outside the media packages pending the full neighbouring-pose and LOD check. Evidence is in `probe-neko-shoulder-before-edge-constraint-v2.log` and `audit-neko-source-anchors-core.log`.

A later gait-envelope trial passed the mechanical single-pose audit for all 116 authored poses in the primary, HQ and both projected LOD tiers. Its 111–126 shoulder area reached 99.09% of the blended neutral area. Native Vulkan, GL1 and GL2 drove the actual 126→111 running loop in both versions and recorded 576 frames across four LOD settings. The separate comparison of 106 consecutive pairs, nine loop seams and 1,433 cross-gait entries in each tier found other folds, including 128–129 and 13 cross-gait entries under the severity threshold. The candidate therefore remains outside the media packages. The original and candidate recordings are in `neko-gait-envelope-live/results.json`. The area comparison is in `neko-native-gait-edge-envelope-comparison.json`. The separate authoring diff is `neko-native-gait-envelope-authoring-research.patch`.

### Neko Offensive running loop correction

The localized correction adjusts three welded shoulder positions and their neighbouring vertex normals in the two existing Offensive running poses, 111 and 126. It applies to stored samples 9–14 and leaves all other gait blocks, stock positions, tags and gesture endpoints intact. The authoring utility rejects an unexpected input atlas, a different MD3 binding, out-of-range position deltas and poses outside the original atlas bounds.

Across all four detail tiers the minimum area at the identified shoulder face rises from 0.922% to 40.870% of its blended neutral area. The shortest relative edge on that face changes from 47.560% to 44.692%. The sampled minima across 106 consecutive pairs, nine loop seams and 1,433 cross-gait entries per tier are unchanged. No area decline exceeded the comparison tolerance, and existing degeneracies elsewhere remain visible to the audit. The earlier gait-envelope trial remains available for comparison.

The current combined packages retain the Offensive repairs. At Neko's untargeted Defensive 128–135 pose blend, the minimum remains 0.209% of the blended neutral triangle area. A new rigid-fit trial measured the 124 sequence, loop and entry pairs touching those two poses. The lowest-penalty trial raised the target to 6.35% and worsened the affected area minima in 71 pairs beyond the comparison tolerance. The trial stays in private QA. This establishes a remaining deformation and rules out this correction as a media replacement. See `neko-defensive-shared-anchor-trial-20261211.json`.

The pinned Blender source reproduced all Body positions exactly at the seven audited Defensive gait poses, including 128 and 135. The exporter does not apply its shoulder projection to Defensive. The target face normals at both ends remain within 48 degrees of each other. At gesture phase 13.125 the individual triangles retain 95.68% and 96.75% of their own neutral area, while the interpolated face falls to 0.164% of its neutral blend at a gait weight of 49.375%. The shortest edge at that sample is 0.0565 world units. This identifies opposing in-plane point motion during the gait blend. A localized intermediate-shape trial retained the original authoring anchors outside the affected gesture phase. Its lowest-penalty variant raised the target area from 0.209% to 1.342% on the seven-fraction audit, with 23 nearby transition area regressions and 15 edge regressions. The media stay at the previous validated revision. The 135 to 128 gait loop belongs to backward movement. A trial kept both endpoints intact and applied a correction only inside that loop. The lowest-penalty variant raised the target minimum from 0.186% to 1.220% on a 65 by 93 gait/gesture grid and reduced the minimum edge of a neighbouring face. Other variants raised the target higher and introduced additional damage. The next authoring trial needs to include the adjacent vertices in the loop correction. Evidence in `neko-defensive-single-pair-curve-91ca8a1e.json`. See `neko-defensive-source-comparison-91ca8a1e.json` and `neko-defensive-phase-local-91ca8a1e.json`.

The windowed correction ran in twelve native Windows sessions on the Radeon RX 5700. Vulkan, GL1 and GL2 each confirmed the actual 126→111 run seam at all four tested LOD settings. The captures contain 24 frames per session. The audited and recorded atlas bytes match the corrected media inputs. See `neko-window-gait-candidate-comparison.json`, `beta-p0-qualification/neko-window-gait-live` and the [package provenance](neko-offensive-seam-provenance.json).
The two-ring Defensive trial welded identical positions, moved eleven points and audited all 29 adjacent faces at 129 gait fractions and 185 gesture fractions. Its lowest-penalty shortlist entry raised the target minimum from 0.159% to 8.201% of its reference area and the shortest relative edge from 2.877% to 25.673%. Nine neighbouring face minima and 21 edge minima declined beyond the comparison tolerances. The measured profile remains a private trial. The next fit should constrain those edges independently of the shoulder correction. Evidence is in `neko-defensive-two-ring-232ec64f.json`.

A subsequent trial fitted all three axes of each welded point and independently constrained adjoining edges. At 129 gait by 185 gesture samples, the best candidate reached 8.900% minimum target area and 28.366% minimum target edge. The remaining worst declines beyond tolerance were 0.080 area percentage points and 0.762 edge percentage points. Two adjoining face minima still declined. Repeat with a larger anchor ring and a fixed, explicit target shape before testing the other detail levels and the in-engine path. The media were not changed. Evidence is in `neko-defensive-constrained-63aaa5e6-v2.json`.

The second shape basis improved the normal shoulder face to 12.995% minimum area on a 257 by 369 grid. The direct geometric transfer to HQ and both reduced LODs reached 10.775% at the nearest matching face. On the normal mesh, a neighbouring face still fell to 0.054% of its reference area. The separately fitted dense trial raised the target to 11.990% on its gesture window and retained smaller neighbouring declines. Neither trial is a media replacement. Evidence and the consistent-view mesh plot are in `neko-defensive-dense-63aaa5e6.json`, `neko-defensive-dense-63aaa5e6.png` and `neko-defensive-constrained-63aaa5e6-v4.json`.

A further Neko Defensive 128–135 fit added a separate mid-stride skew term across 257 gait fractions and 147 gesture phases. The 2.4-key candidate lifted the target area to 11.26% of its blended source area, with a concurrent 1.82 percentage point deficit against the neighbour area bound and a 5.70 point deficit against a neighbour edge bound. The fit remains outside the shipped media. Evidence: `neko-defensive-constrained-gait-skew-e0e45b15.json`.

The Neko Defensive 128–135 trial adds a third displacement control tied to gait interpolation. At 513 gait fractions and 369 gesture samples the selected primary triangle retains 6.499% of its neutral area, up from 0.157%, and the shortest relative edge rises from 2.729% to 15.535%. The dense pass finds another local triangle reaching 0.052% and a highest HQ neighbour area loss of 4.000 percentage points beyond tolerance. Primary, HQ, LOD 1 and LOD 2 all use the exact shared rest-vertex binding in this measurement. Retain the tested media and isolate the newly identified neighbour minima before extending this approach. Evidence `neko-defensive-gait-time-dense-152ba000.json` in the QA directory.

A new local fit adds the welded HQ-specific anchor. Across 1,025 gait weights and 737 gesture phases the primary target retains 3.500% of its neutral area instead of 0.156%. The minimum area among the affected HQ faces rises from 0.094% to 1.745%. The largest decline beyond the neighbouring area tolerance is 0.0051 percentage points. The private renderer build ran 12 candidate and 12 reference sessions across Vulkan, GL1, GL2 and the four detail levels. A test switch selected the historical Defensive gesture while the player ran backwards in the real game; logging confirmed that the correction reached the renderer in each candidate session. Sampled shading and a comparable replay with the original Defensive gesture remain to be checked. The source branch uses the previously qualified atlases. Evidence `neko-defensive-extra-hq-anchor-dense-da1adc11.json`, `neko-defensive-extra-hq-anchor-dense-da1adc11.png`, `beta-p0-qualification/neko-defensive-renderer-f57b1bf9-matrix/results.json` and `neko-defensive-renderer-preview-f57b1bf9.patch`.

The Neko Defensive candidate was measured again across 1,025 gait weights and 737 gesture phases in all four detail tiers. For affected neighbouring faces above 0.5% of their same-gait neutral area, the worst cosine between successive gesture positions improved from 0.2270 to 0.9935 in primary, LOD 1 and LOD 2 and to 0.9805 in HQ. The minimum along adjacent gait positions also improved. A neighbour close to the reference collapse points in a nearly opposite direction compared with that reference pose. The corrected trajectory passed the sampled neighbour-continuity comparison. Exact normal transport and visual comparison of the recorded Defensive gesture remain open. Evidence `neko-defensive-continuity-f8b3d1ea.json`.

The same recorded Defensive gesture has now been replayed in Vulkan, GL1 and GL2. The fixture captured gesture 1 from an isolated test server. During playback the standard QVMs read the snapshots and the experimental renderer selected the correction from those states. At all four detail levels, the reference and candidate report the same 18 game-side blend poses. The corrected run reports 45 renderer applications. Five of 108 captured frames per run show a local shoulder image difference. The deformation candidate still uses the original interpolated vertex normals. Validate how the normals follow the shape before integrating the correction. [Replay evidence](../../TESTS.md#neko-defensive-im-aufgezeichneten-replay)

The shading audit reads the stored OVAT vertex normals and the corrected local face geometry directly. A hard transition into the local normal rotation reduced the minimum cosine of successive gait samples from 0.9854 to 0.8947. A smooth confidence weight yielded 0.9862 for gait and 0.8623 for gesture, with a 0.8536 gesture baseline. The half-strength variant reduced the maximum rotation while preserving endpoint normals. Some vertices still have opposite directions to the area-weighted surface normal. The preview applies transport only at the corrected shoulder, using the local incident triangle areas and the authored vertex normal. The native comparison and production integration remain separate. Evidence `neko-defensive-shading-5cb92b98.json` and `neko-defensive-shading-continuous-5cb92b98.json`.

The integrated correction selects the four measured Neko atlases by model name, file size and full atlas fingerprint. It applies only during a Defensive gesture in the backwards gait blend between stock frames 128 and 135. The blend window preserves each stored gait endpoint and falls smoothly to zero away from the shoulder deformation. Vertex normals follow the local incident triangles with bounded rotation around thin faces. OpenGL 2 also re-orthogonalizes the affected tangents. The draw path carries unaffected geometry and the normal authoring values through the existing atlas. On `92acd8c4`, the Windows production build matched the qualified preview across the 1,296 captured images from three renderers and four detail tiers. Affected frames differ from the position-only comparison within the shoulder crop. The remaining Neko and Angelyss transitions need their own geometric and visual checks. [Production playback](../../TESTS.md#integrierte-neko-defensive-korrektur-auf-92acd8c4)

### Current Doom LOD 1 contact fit

The fitted cloth passes the continuous winding guard. The largest sampled distances on the free and weapon sides decreased to 2.152 and 2.712 units, compared with 2.240 and 2.843 in the previous fit. Across the paired verification the smallest triangle area ratio was 98.32%. Both shoulder plates, all tags, the clip endpoints and the remaining detail tiers are byte-identical. The standard installed-provider pipeline reproduced the new Doom package and left 132 other entries byte-identical. Native Vulkan, GL1 and GL2 each reached frame 44 in Idle, Walk and Run. Gap-free completion remains open. [Runtime and geometry receipt](../../TESTS.md#doom-lod-1-naht-mit-gewichteter-kontaktkorrektur)

The follow-up evaluates the remaining edge midpoints as cloth contacts in LOD 1. At 33 linear samples per key interval, the maximum distance decreased from 2.152 to 2.061 units on the free side and from 2.712 to 2.527 on the weapon side. The smallest measured area ratio was 0.97697. The continuous winding guard runs before accepting the displacement. The rigid parts, endpoints and all other detail tiers remained byte-identical. Native Windows Vulkan, GL1 and GL2 confirmed the complete Taunt 2 range in Idle, Walk and Run. The remaining measured separation stays open. [Geometry and playback evidence](../../TESTS.md#doom-schulterkanten-und-health-hud)

The second contact pass in `ddaf8cc2` reduces the measured LOD 1 edge separation from 2.061 to 1.844 units on the free side and from 2.527 to 2.138 on the weapon side. The smallest measured cloth triangle area remained 93.99% of the previous area. The continuous winding guard, rigid armour, clip endpoints and attachment tracks all passed. The private local cache changed one MD3 member. Vulkan, GL1 and GL2 recorded idle, walk and run to frame 44. Remaining separation and the independent Angelyss and Neko cases stay in the geometry audit. [Current evidence](../../TESTS.md#weir-5v5-doom-lod-1-kontakt-und-steam-offline-prüfung)

### Angelyss Defensive loop and entry transitions

The primary and HQ exports share a body face whose area falls to 0.0256% of neutral on the 181–195 gait loop. The two gesture poses at the worst sampled phase have nearly opposite normals (cosine −0.993). A continuous local rotation trial improved the target minimum to 1.291% over 129 gait and 185 gesture samples, with 33 neighbouring faces inside the comparison tolerance. The stored MD3 trajectories blend linearly and require separate verification. See `angelyss-defensive-shortest-rotation-f0ce4d6e.json`.

On the four shipped atlases at `210a27ed`, the exact primary face has the same motion in the HQ surface split. Defensive reached 0.02555% of the blended neutral area in 257 gait fractions and 369 gesture phases. The same face in Mockery stayed above 90.51%. The matched lower-detail faces stayed above 100% for Defensive and 84.69% for Mockery. These figures describe the matched face and leave the other Mockery faces open. A continuous primary/HQ fit preserved the aggregate area and edge minima of the 11 immediate neighbours within the comparison tolerances. It raised the target to 1.072% but increased sampled orientation reversals above the 0.5% area cutoff from 34 to 48. A separate one-vertex fit lowered the minimum to 0.0110%. Both trials remain excluded from the runtime and asset packages. Evidence `angelyss-geometry-four-tiers-210a27ed.json`, `angelyss-defensive-window-orientation-210a27ed.json` and `angelyss-defensive-continuity-fit-210a27ed.json`.

The subsequent quantized trial changed two stored gesture samples in the two affected gait frames, moving coincident points together. It raised the sampled target to 1.652% without a decline among the 11 adjoining faces in that loop. The wider guard includes adjacent sequence and 114 entry pairs. Those checks exposed substantial shortening of nearby edges. The active atlases remain on the previous version. A correction confined to this gait pair needs verification of normals, the HQ surface split, neighbouring loops and all LODs. See `angelyss-defensive-quantized-23a18d29.json`.

The original Angelyss armature reproduced the two current primary Defensive tracks byte for byte. The affected right-shoulder face binds to the thorax, the shoulder and the adjacent arm bone. Reweighting that seam in the original rig increased the minimum area on the 181–195 loop from 0.0256% to 1.854% or 3.277% of neutral, with zero sampled orientation reversals in the target loop. Applied across the Defensive bank, those two candidates added reversals on other transitions in 106 sequential pairs, eight other gait loops and 1,433 modelled entry switches. The pair-only experiments also left sampled reversals in the target loop. The production atlas remains on its previous geometry. Evidence `angelyss-defensive-rig-global-3635b45f.json`, `angelyss-defensive-rig-wide-8e7ef56a.json` and `angelyss-defensive-pair-rig-sampled-8e7ef56a.json`.

A local fit sampled the same Defensive fold at 385 gait weights and 737 gesture positions. The lowest-reversal trial raised the target minimum from 0.0196% to 0.2509% of the blended neutral triangle's area. It preserved the adjoining area minima and reduced the worst adjoining edge minimum by 0.036 percentage points. Orientation reversals still occurred at thinner samples, below the 0.5% reporting threshold used in the previous comparison. Two other trials retained more area but still reversed at larger samples. The trials were excluded from the active atlases. Evidence `angelyss-local-area-weighted-2467f9ce.json`.

A near-key trial changes the local welded positions near the first gait endpoint. On the 385 by 737 grid, the primary target triangle retains 1.641% of its neutral area, with zero gait-direction reversals and two gesture-direction reversals. The worst successive gesture cosine remains negative at −0.0213. This fit remains in private QA. The other transitions through the modified endpoint and the corresponding LOD bindings require separate verification. Evidence `angelyss-near-key-fit-fed20a6a.json`.

A directed plane projection raises the target area to 1.991% on the sampled transition but leaves two gesture reversals. A separate gait-endpoint ramp preserves the endpoint and gives zero gesture reversals with two gait reversals. Both remain scratch fits. The next comparison needs a continuous normal path in both parameters and the full neighbouring-face and LOD check. Evidence `angelyss-directed-plane-projection-56fdb538.json` and `angelyss-pinned-ramp-fit-2384132c.json`.

The Defensive 181–195 patch has one measured normal-orientation singularity in the sampled shoulder region. The stock triangle localizes it near gait weight 0.514 and gesture phase 17.51. The two earlier local fits move it near gait weight 0.004 and phase 18.17. An additional displacement between the two relevant gesture keys moves it away from this gait interval. The raw variant still costs up to 8.88 percentage points on a neighbouring edge.

A constrained reconstruction keeps the continuity of the corrected face while favouring the source edge lengths and source centroid. On 1,025 gait weights by 1,473 gesture samples, the target area stays above 1.975% of neutral instead of 0.0072% on this grid. The successive cosine minima are 0.9077 and 0.9764. Eleven neighbouring faces keep their measured edge minima. The largest neighbouring area minimum loss is 0.0112 percentage points. The largest point displacement is 1.520 units. Stored gesture keys are unchanged at both gait endpoints. The interpolated pose at source gait frame 181 moves by up to 0.095 units and needs a matching continuation in other gait transitions. The production media remains unchanged pending that check and native playback. Evidence `angelyss-dense-preserved-edge-d2d2821e.json` and `angelyss-dense-preserved-edge-endpoints-d2d2821e.json`.

The exact packaged primary and HQ atlases have matching trajectories for all three control points. The HQ mesh splits copies across two body surfaces. Each reduced LOD matches only one point and retains its independent geometry. The local bindings file records both full atlas fingerprints and all coincident vertices. The adjoining HQ surfaces and live and replay normal transport remain to be validated. Evidence `angelyss-exact-atlas-bindings-d2d2821e.json`.

## Angelyss Defensive 181–195

Die Korrektur bindet einen Kontaktbereich in der primären und HQ-Detailstufe an die exakten OA-Atlanten. Sie hält die Position der geteilten Texturkanten zusammen und überträgt die geänderten Flächen auf Normalen und GL2-Tangenten. Die geometrischen Werte stammen aus dem ausgelieferten OA-Modell. In der Seitenkamera lagen alle Pixel mit mehr als zehn Farbwertstufen Unterschied in einem kleinen Ausschnitt der problematischen Pose. Die korrigierten Standbilder zeigen keine zusätzlichen Veränderungen an der Neko-Kontrolle oder beim Angelyss-Gang 195 ohne Übergang. Die 345 angrenzenden Übergangsproben bleiben geometrische Messungen. Reduzierte LODs besitzen eigene Scheitelverläufe. Weitere beobachtete Übergänge und die Produktabnahme bleiben offen. [Mess- und Bildnachweise](../../TESTS.md#angelyss-defensive-181195)
