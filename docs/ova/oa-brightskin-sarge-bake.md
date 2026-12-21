# OpenArena Sarge Brightskin bake trial

`tools/ova/bake_oa_player_brightskin.py` raytraces three grayscale 2K masters
from the pinned OpenArena `baseoa/pak0.pk3` on Blender 3.6.23 Cycles CPU.
It uses the original Sarge MD3 triangles and UV charts. The lower idle pose,
standing torso and head are aligned with the original `tag_torso` and
`tag_head` transforms. The output limits AO darkness to retain a bright
base for the existing entity-color tint.

```powershell
& $blender --background -t 4 --python-exit-code 1 --python tools/ova/bake_oa_player_brightskin.py -- $oaPak0 $output --size 2048 --samples 16
```

The output contains separate head, upper and lower master textures plus a
JSON receipt with the source and output hashes. The runtime package uses 1024-pixel RGB PNGs downsampled from the checked
2K masters. The QVM looks up the new slots for OA Sarge's exact Brightskin
request. The materials retain the existing per-entity tint with one mipmapped
stage. Ordinary skins, other player models and the older Brightskin fallback
use their existing registration paths.

The Windows QVM build and packaged asset CRC checks passed. Brightskin
seams, normal-skin rendering and team/enemy color appearance on the three
native renderers remain qualification checks.

Major uses the same workflow with `--model major` and the approved
`baseoa/pak2-players.pk3` archive. Its standing pose uses the stock
player idle, standing torso and attachment frames. The original and HQ
models retain the same head, upper and lower surface names. The three
Major masters and runtime layers follow the same grayscale and mipmap
convention as Sarge. Major's native rendering check remains open.

Angelyss needs both stock `pak2-players-mature.pk3` and the OpenArena 0.8.8
`pak6-patch088.pk3` passed as `--patch`, with `--model angelyss`.
The patched lower model contains the visible body. Its attachment-only
upper remains in place, and its three head surfaces and three visible
body surfaces each use an independently baked texture. Stock and HQ
surface names and UV envelopes matched, including the split HQ body
surface. The hair stage retains two-sided rasterization. Native Angelyss
appearance and tint remain qualification checks.

Gargoyle uses `--model gargoyle` with stock `baseoa/pak2-players.pk3` and
the approved `baseoa/pak6-patch088.pk3` passed as `--patch`. The patched
head, lower and upper are the active source. The runtime exporter
`tools/ova/stage_oa_brightskin_runtime.py` preserves the original blended,
two-sided wing membrane's alpha channel. Its input arguments are the
master directory, stock PK3 and repository asset root.

Arachna uses `--model arachna` with stock `baseoa/pak2-players-mature.pk3`.
Its eight visible stock surfaces are baked separately to avoid overlapping
different material charts. The runtime exporter preserves the original
jewelry alpha test and two-sided hair. The Arachna and Gargoyle style
assignments cover the matching surface names in both HQ and stock LODs.
Their native appearance and color checks remain open.

Penguin, Skelebot and Assassin use the approved stock
`baseoa/pak2-players.pk3` with their matching `--model` parameter and the
same runtime exporter. Assassin retains the original lower alpha test and
two-sided surfaces. Skelebot's two upper UV charts have separate bakes.
Their stock and HQ MD3 animation and tag tables and UV envelopes matched.
Native appearance and palette checks remain open for all three.

Liz, Tony and SMarine use the approved stock `baseoa/pak2-players.pk3`
and their matching `--model` options. Liz additionally uses the pinned
`pak6-patch088.pk3` lower model and animation numbering. Tony's vest and
belt MD3 slots contain zero triangles, while its visible head, body and
lower surfaces use the baked maps with the original two-sided rendering.
Their original and HQ UV envelopes and frame/tag tables match. Native
appearance and palette checks remain open for this batch.

Beret, Kyonshi, Sergei, Merman, Ayumi and Neko use the same stock UV
workflow. Neko is baked from the 0.8.8 patch archive. Surfaces sharing an
MD3 shader name share the same bake, including both lower hair surfaces
on Neko. Its attachment-only upper part keeps the previous style skin.
Ayumi retains the existing jet shader and hidden accessory assignment.
Sergei hair and Merman fins carry the original cutout and blend masks.
Beret uses belt self-occlusion to avoid rays trapped in overlapping stock
geometry at this pose.
