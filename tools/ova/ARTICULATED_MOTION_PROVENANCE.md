# OVA-authored Keel movement provenance

The rotation-only motion definition in `articulated_offensive_motion.py` records the
new choreography authored for OpenVampArena from the Owner's point/collar
movement instructions and iterative visual corrections. Its approval is the
Owner directive of 20 November 2026. It is OVA-authored work under
GPL-2.0-or-later, like its exporter.

The definition contains newly authored movement deltas in neutral local bone axes and timing only. It
contains no original character mesh, texture, vertex index list, fitted joint
positions, skin weights, source tags, original animation frames, original rig axes or extracted
rig definition. Human-motion/anatomy references informed authoring; no CMU or
third-party motion samples are embedded in the rotation definition.

`approved_articulated_motion.py` derives the required fitted joints and bindings from
the user's local original model. All such source-derived data and resulting
MD3 files remain in the private local cache. The normal OVA MD3 exporter and
existing cache/provider are used. There is no separate runtime animation path.

The technical fitting data and source-specific visual proof are private QA
artifacts, excluded from distributable source and game packages. Original QL
models and derived model files remain excluded from OVA distributions.
