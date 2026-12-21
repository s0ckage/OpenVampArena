# Humanoid and mechanical taunt authoring

The Owner requires recognizable, individual gestures. Shared gestures are
allowed; motion personality must not collapse into one generic template.
SMarine Offensive V11 remains the immutable approved asset.

## Joint constraints in the existing pipeline

- Move the hand through a shoulder ball joint, an elbow hinge and a separate
  forearm rotation channel. Do not rotate the hand freely around the wrist.
- During Keel's inward transition, shoulder horizontal adduction and elbow
  flexion occur together. The intermediate elbow angle is 90 degrees.
- Keep segment lengths and elbow/wrist attachments fixed. Latest Owner
  clarification: with the arm already turned and extended, bend the hand
  slightly inward toward the torso midline, not toward the world floor.
  Preserve the shoulder/elbow/wrist path. The latest rotation instruction
  uses one reference, the original weapon grip: clockwise90 degrees at the
  point,135 during the inward fold,180 at the throat. Hold180 through the
  sweep and recover zero only on the return to the weapon. Use the carried
  two-channel wrist frame to acquire the slight eight-degree inward bend
  at the point, then carry that posture with the staged forearm rotation.
- The wrist audit defaults to the original flexion-only constraint. Local
  deviation must be enabled explicitly with a small authored bound. The
  two-channel check still rejects an independent axial wrist swivel and
  excessive deviation; passing it does not establish visual acceptance.
- Check recovery between every pair of frames, not only key poses. Keep
  source armour islands rigid and confine hand skin weights to the hand.
- Humanlike robots share joint/attachment constraints. Their rhythm may use
  uniform segments, abrupt changes and held poses. Organic figures ease into
  and out of gestures. This changes offline samples, not engine timing.
- Every model needs its own local joint/skin fit. A successful Keel fit is not
  approval to apply Keel landmarks to other characters. Eyes, flippers,
  hoverboards and unusual lower/upper layouts need explicit handling.

`audit_md3_motion.audit_humanoid_joints` checks lengths, attachments, carried
hinge planes, backward elbow bending, wrist axes and optional planted feet.
It is an offline authoring check and remains separate from mesh edge checks.
It does not prove anatomy, collision freedom, mass balance or visual quality.
Unavailable joint axes must remain UNTESTED. All original/reduced/HQ LODs,
weapon stances and runtime playback still need their relevant checks.

## Character direction, subject to actual preview review

Keel: deliberate target acquisition, inward fold, throat sweep, hard stop;
no shoulder orbit. SMarine: retain V11 military provocation. Ranger: loose,
confident challenge with a grounded Running Man rhythm. Grunt: heavy chest-
led strength gesture and broad Cabbage Patch steps. Crash: compact, sharp
challenge and coordinated hip-hop footwork. James: preserve the recognizable
headbutt, then an economical House step. Orbb: eye-led challenge and deliberate
Robot accents, adapted to its actual nonhuman support and limb structure.
These are authoring directions, not completed or accepted animations.

The aim is contrast in silhouette, pauses, weight and rhythm; changing speed
or reusing identical arm rotations is not a new choreography. Robot motion
may be funny and mechanical while keeping joints and body parts coherent.

## References actually read for joint mechanics

- [NCBI / StatPearls: shoulder anatomy](https://www.ncbi.nlm.nih.gov/sites/books/NBK536933/):
  shoulder internal rotation and horizontal adduction are distinct motions.
- [Pronation and supination of the hand: Anatomy and biomechanics](https://pubmed.ncbi.nlm.nih.gov/28137437/):
  forearm and shoulder rotation contribute to hand orientation; do not invent
  an independent axial wrist joint.
- [OpenStax, Types of Body Movements](https://openstax.org/books/anatomy-and-physiology-2e/pages/9-5-types-of-body-movements):
  distinguish hinge flexion, adduction and forearm pronation/supination.
- [ASES patient exercise descriptions](https://ases-assn.org/foundation/patient-exercise-programs/)
  and [AAOS shoulder exercise descriptions](https://www.orthoinfo.org/globalassets/pdfs/2024-rotator-cuff-and-shoulder-conditioning-program.pdf):
  examples of controlled shoulder/elbow motion and stable posture.

Read on 2026-11-19. These sources inform animation mechanics, not clinical
range-of-motion certification. No source illustrations, text passages, model
landmarks or proprietary geometry are embedded here. QL-generated assets
and their previews remain local/private; only independent algorithms ship.

## Wrist-axis correction references, 2026-11-19

- [NCBI radiocarpal joint anatomy](https://www.ncbi.nlm.nih.gov/sites/books/NBK539744/?report=reader):
  flexion/extension and sideways deviation are separate wrist motions;
  pronation/supination belongs to the forearm rather than a free wrist roll.
- [Primary wrist-mechanics study](https://pmc.ncbi.nlm.nih.gov/articles/PMC3016043/):
  documents the distinct anatomical movement planes and their combinations.
- [University wrist axes](https://www.ouhsc.edu/bserdac/dthompso/web/namics/wrist.htm)
  and [Neumann's wrist kinesiology teaching material](https://bpb-us-w2.wpmucdn.com/sites.uwm.edu/dist/d/806/files/2024/04/01-Thursday-Neumann-Anatomy-and-Kinesiology-of-the-Wrist-Reviewing-the-Essentials-9647c935db580609.pdf):
  descriptions reviewed to distinguish lateral flexion axes from deviation.

These references inform a simplified offline authoring frame. The eight-degree
choice is an artistic parameter, not a claimed medical range. No source
illustrations or proprietary model landmarks are distributed.
