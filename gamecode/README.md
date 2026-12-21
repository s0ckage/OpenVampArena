# OpenVampArena gamecode

The starting GAME, CGAME, UI and shared movement source comes from the corresponding source of published OpenVampArena 0.9.7.6 Beta `13fa64d0c65528760508114d77c53a8f9896ba69` (OpenArena / RatArena lineage). Only the translation units, include closure, syscall tables and QVM host tools used by the product build are included. The exact build graph before OVA 0.9.8 menu changes reproduced the three released module SHA-256 values.

| QVM | 0.9.7.6 published beta SHA-256 |
| --- | --- |
| GAME | `9ac8794f8141943d3109230b79d20515af35a1c1f980a17f9ebabbd23d2a3949` |
| CGAME | `edd87175d244aa90657f67404838a6c4673bd1da2e65f1067210dee82e824229` |
| UI | `44c0b9228b0c1cd04ceeaabdbbbe2c78eabb05d9a862758c8cd0b6d68718a1b5` |

Game modules run through the engine's QVM host. Shared Pmove builds from one source for GAME and CGAME. The engine changes required for the OVA presentation syscalls live in the Quake3e client and the shared renderer interface. The host build tools retain the notices in `code/tools/lcc/COPYRIGHT` and the source files. See [build instructions](../docs/ova/build.md).

