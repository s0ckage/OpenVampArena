# OpenVampArena credits and distribution

The engine derives from id Software Quake III Arena and community engine work.
See LICENSE and COPYING.txt in source and LICENSES/COPYING.txt in each package for the
GNU GPL v2 text. Retain individual file headers and any later-version options.
Game code includes OpenArena and related contributors. See gamecode/LICENSE
(in packages, LICENSES/OVA/Gamecode.txt) and the original file notices.

The [Quake Zero project](https://github.com/foressssst/quakezero) (GPL v2)
is a technical reference for player outline widths and distance scaling.
OpenVampArena uses its own player and weapon settings, colour handling and
outline passes in gamecode/code/cgame/cg_players.c. Quake Live data is not
covered by the game code license and is not included.

Media has separate terms. Consult ASSET-PROVENANCE.json and LICENSES in the
binary packages, and tools/ova/release_asset_origins.json in source. The owner
grant in docs/ova/owner-weapon-distribution-grant-0.9.8.7.json covers the eight
weapon models within OpenVampArena. See the associated third-party audit in
docs/ova. This version retains the original grant and records the new MG export
in docs/ova/machinegun-0.9.8.8.json. No separate weapon collection is licensed here.
OpenArena, audio, fonts and runtime components retain their respective terms
in the package LICENSES directory. Optional third-party game data is excluded.

Source and build instructions for OpenVampArena 0.9.9.1 are tracked at
https://github.com/s0ckage/OpenVampArena/tree/v0.9.9.1.
See RELEASE-OPERATIONS.md in the source tree for release procedures.
See LICENSES/MINO-CREDITS.txt for the minqlx acknowledgement.

The splash textures and the eight matching contact masks are generated from
mathematical shapes. Their source is in tools/ova/procedural_blood.py and
tools/assets/build_blood_contact.py. The core archive records the hashes in
licenses/ova_gore/PROCEDURAL_MASKS.json. The user_blood directory is a legacy
asset path. This build contains no earlier user-supplied splash artwork.

See media/release-masters/README.md for the editable interface, muzzle flash and sound masters, the menu confirm cue replacement and the current build inputs.
