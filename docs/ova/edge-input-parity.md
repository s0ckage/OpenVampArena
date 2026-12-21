# Edge input and measured step parity

## Scope and references

GAME and CGAME use the same existing Pmove/StepSlide code. Neither the
legacy sensor nor the official contact path requires forward/right input.
Released movement keys are different from zero horizontal velocity.
The latest correction changes real step admission and support handling,
not the appearance of a taunt, animation or an HUD indication.

The private QA directory `qa/edge-input-parity-20261120` retains original
owned QL demos, read-only native observations, independently decoded states,
factory configurations and failed trials. The installed reference executable
SHA-256 is `c926fe9f6c851e00b3b9332e88903ad01f28fdd60454873891c0158f5ded1299`.
The original local game DLL SHA-256 is
`9bfad1b5df4cbbb3fcfb20781024fc5c0abe73ba8389c2f20be8c0a55552e83d`.
No original QL code, binary, model or animation is included in these tests.
The published minqlx native-state declarations help identify observation
fields; matching decoded demos, not the declaration alone, corroborates them.

## Measured conditions and correction

Actual vpql and stock CA pad/rocket captures show Jump and Duck with
forward=right=0. Contact follows the moving player hull; a nearby wall
alone does not prove support. The old12/13-unit reach values are retained
only for custom legacy physics, not treated as measured QL activation ranges.

A private isolated component adapter executes the owned QL StepSlide against
project-authored axial brushes. It records real trace parameters and outputs;
it does not inject into the game or change the installation. Its270 samples
include rising, neutral and falling input VZ, both actions, no input, and
closely spaced inside/outside contact samples. A separate504-case predicate
probe and the live factory capture corroborate the recovery conditions.
These component measurements supplement, rather than replace, actual Pmove,
QVM and multiplayer tests. All private adapters and original binaries remain
outside source and release packages.

The measured distinction explaining the previously inconsistent Duck runs is:

- An actual obstructed trajectory must complete an upward step.
- Jump and Duck are evaluated independently of horizontal movement keys.
- Jump does not require positive incoming VZ. A falling/neutral trajectory
  may reach step support; clipping alone must not create an impulse.
- Duck checks the current post-step VZ, which can be nonnegative after a
  real floor collision even when the incoming VZ was negative.
- Duck additionally traces64units down with the XY hull inset1unit on
  each side, unchanged vertical bounds. It catches the lip only when this
  narrower footprint is unsupported. A fully supported Duck step stays ordinary.
- The captured vpql configuration uses50ms jump admission and500ms crouch-step
  recovery since the last jump. These are qualified profile values, not guessed
  universal constants. The existing400ms ramp/ordinary-jump timer is unchanged.
- An actual upward obstructed detour with positive incoming VZ retains97percent
  XY speed. An especially close missed-support case also has this damping,
  but no jump impulse. The independent direct-path trace distinguishes it.

The existing22-unit official step cap predates this addendum and is also
present in the qualified QL configuration/component. It is a profile step
height, not a universal horizontal edge distance. Requested fixture gaps
are always distinguished from observed hull positions and actual contact.

Official Edge now uses the real completed step instead of a proximity
sensor or an incoming-ascent requirement. Walkable non-player support is
required before committing EV_JUMP, the existing airborne latch and the
unchanged Owner mode-specific output height. Failed support consumes no
new Edge impulse. The final previously unused slot in the existing16-stat
snapshot array carries bounded recovery, shared by authority and prediction;
no network layout, tickrate or new movement subsystem is introduced.
Only enabled Edge profiles use it. The changed official rule bank is
`ql-edge-support-footprint-step.4`; historical records remain in their original
banks. Custom legacy physics and disabled-Edge identities are unchanged.

## Deterministic tests

```
python -B tests/ova/edge_input_parity.py --compiler /path/to/gcc --output /new/qa/directory
```

- 14,400 legacy input permutations retain the pre-correction behavior.
- 270 independent QL functional observations produce4,050 same-state physical
 step comparisons across three descriptors and five horizontal key combinations.
 Positions, XY response and actual jump events are checked; output heights
 deliberately retain the approved OVA mode differences.
- 3,042 controls cover recovery boundaries, masks, walking, water, death,
 spent latch and vertical-only motion. Ordinary jump and Edge recovery are
 additionally exercised through303 real Pmove ticks.
- Actual physical Pmove trajectories cover2/4/6/8/10ms command steps, both
 actions and20 prediction rollback checkpoints. Fixture contact phase is
 deliberately controlled; not every arbitrary Duck approach must trigger.
- GAME/CGAME and repeated runs must be byte-identical. Source, fixture and
 executable hashes are recorded. Synthetic command duration is not achieved FPS.

The ordinary comparison retains25,200 rows: three descriptors, ten scenarios,
seven command durations and120ticks. Scenarios0-7 provide20,160 ordinary ticks;
the complete CSV and state hashes are compared, without removed columns.
Race in these tests inherits the selected Vamp descriptor, not every Race mode.
The500ms state does not alter the ordinary400ms jump/ramp timer.

## Acceptance boundaries

Post-correction qualification now includes the source-pinned physical traces,
separate Actor/Spectator Pure loopback UDP at100/100, reconnect/map restart,
seeded loss and actual Rocket Launcher fire/explosion controls with horizontal
commands zero. The clean/loss runs each contain nine real Edge catches. The
normal458a33aa GAME/CGAME Rocket cases separately identify their exact QVMs.
Private trace instrumentation and normal binaries retain separate identities;
previous FAILs and out-of-contact prediction warnings remain preserved.

The current movement files, all GAME sources and cg_predict.c remain unchanged
through0cbf020b; its normal GAME-QVM is still byte-identical to that qualified
Rocket authority. The later shared ova_taunt_pose.h change is included only by
CGAME/UI presentation and is separately documented, rather than claiming that
all qcommon bytes stayed unchanged. Current CGAME presentation binaries have
their own hashes. This is source continuity, not a fresh full-platform test.
No local simulator proves WAN or8v8+10-spectator acceptance.

The inherited Owner Vamp/Classic output-height exceptions remain distinct
from measured QL275/700UPS outputs. The ordinary no-input air-step cap is also
preserved; this targeted Edge comparison does not claim full QL AirSteps parity.
Broader corners/slopes/movers, final platform/network qualification and exact
whole-state QL mode parity remain open until separately demonstrated.
Original exact-touch vertical controls that never reached the lip remain
unqualified, not evidence of a universal zero-distance activation rule.
