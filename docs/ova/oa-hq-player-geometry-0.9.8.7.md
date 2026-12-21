# OpenArena HQ player geometry qualification

The OA geometry pack checked in the 0.9.8.7 takeover stage is
`zzz_ova_oa_player_hq.pk3`, SHA-256
`15174d5068e2c661b0679d796b3d87e6f68fe685219b3cfe595d89040303a8f0`.
The audit indexed the effective PK3 entries in `baseoa` and `openvamparena`
of the pinned `Race-Finish-Timing-Stage` and read the MD3 headers, surfaces,
frame tables and attachment tags. The shared renderer selects HQ companions
at `r_lodbias -3`.

Each cell shows the surface counts for stock primary, stock LOD 1, stock
LOD 2 and the HQ companion, in that order. A dash marks an absent file.
Surface counts can grow when a refined surface must be split to meet renderer
limits.

| Character | Head | Upper | Lower |
| --- | --- | --- | --- |
| Sarge | 1 / 1 / 1 / 1 | 1 / 1 / 1 / 2 | 1 / 1 / 1 / 2 |
| SMarine | 1 / – / – / 2 | 1 / – / – / 4 | 1 / – / – / 2 |
| Angelyss | 3 / 3 / 3 / 3 | 0 / 0 / 0 / – | 3 / 3 / 3 / 4 |
| Arachna | 3 / – / – / 3 | 4 / 4 / 4 / 7 | 1 / 1 / 1 / 4 |
| Assassin | 1 / – / – / 1 | 1 / – / – / 3 | 1 / – / – / 2 |
| Ayumi | 3 / – / – / 3 | 1 / – / – / 3 | 4 / – / – / 5 |
| Beret | 2 / – / – / 2 | 2 / – / – / 3 | 2 / – / – / 3 |
| Gargoyle | 1 / 1 / 1 / 2 | 3 / 3 / 3 / 6 | 1 / 1 / 1 / 3 |
| Kyonshi | 4 / 4 / 4 / 4 | 3 / 3 / 3 / 5 | 3 / 3 / 3 / 3 |
| Liz | 1 / – / – / 1 | 1 / – / – / 2 | 1 / – / – / 2 |
| Major | 1 / – / – / 1 | 1 / – / – / 2 | 1 / – / – / 2 |
| Merman | 2 / 2 / 2 / 2 | 3 / 3 / 3 / 6 | 2 / 2 / 2 / 2 |
| Neko | 2 / – / – / 2 | 0 / – / – / – | 5 / – / – / 5 |
| Penguin | 1 / – / – / 2 | 1 / – / – / 2 | 1 / – / – / 2 |
| Sergei | 2 / 2 / 2 / 2 | 1 / 1 / 1 / 4 | 1 / 1 / 1 / 2 |
| Skelebot | 1 / – / – / 1 | 2 / – / – / 4 | 1 / – / – / 3 |
| Tony | 1 / – / – / 1 | 2 / – / – / 2 | 2 / – / – / 1 |

Angelyss has an integrated visible body. The three stock upper slots in
`pak2-players-mature.pk3` each contain 278 animation frames and two attachment
tags with zero draw surfaces. The visible geometry is in
`pak6-patch088.pk3` under `lower.md3`, in `l_clothes`, `l_hair` and
`l_body`. Its renderable body and head have HQ companions, and the pack
manifest explicitly assigns the attachment-only upper to stock. Neko uses
the same integrated-body arrangement. All 49 HQ head, upper and lower
companions preserve stock frame and tag tables byte-for-byte.

The takeover-stage package check covered 51 stock primary parts, 40 stock
lower-detail files and another 60 tiers in the existing reduced LOD package.
The Arachna and Gargoyle stock body and torso LODs have different frame counts
from their primary models. For those eight slots the gamecode package now
contains reduced geometry generated from the primary models. The baker
preserves the full frame, tag and material tables. Coarse tiers retain fewer
triangles than intermediate tiers. All renderers load the OA primary first
and try the compatible reduced asset when a stock tier does not match its
animation length. Missing replacements fall back to the remaining valid
tiers. The stock packages are kept intact.

Sergei's original head LODs have an extra tag and the same frame count. The
renderers resolve attachments from the primary model. Angelyss and Neko's tag-only
fallbacks still use the stock upper. The extra Sorceress folder in the stock
data has no default skins and is outside the existing 17-character menu roster.
[Exact stage and replacement hashes](D:/OVA-release-work/ova0987-takeover-weapon-pbr/compatible-lods-report.json)

The roster-wide visual, normal-skin material, animated attachment and
renderer checks remain open on the consolidated build.
