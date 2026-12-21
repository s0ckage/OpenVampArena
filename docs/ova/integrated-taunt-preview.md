# Integrated-body taunt presentation

Angelyss and Neko have visible whole-body geometry in the original lower
MD3 and tag-only upper MD3s. The existing renderer gait atlas remains their
body animation provider. Segmented models and full-body Dance companions
continue to use their existing MD3 paths.

## Correction

The former UI required a torso companion before selecting an advanced taunt,
so these two models silently previewed Standard. UI and the recorded in-game
MVP card now query the same existing renderer atlas as gameplay. The exact
preview/recorded animation ID and elapsed milliseconds are passed through;
no alternate network ID or second saved selection was added.

UI import607 is optional and guarded by the engine-owned, protected ROM CVAR
`ova_integratedTauntUiApi`. Old clients without it keep their prior preview
without calling an unknown trap. Existing import numbers are unchanged.
The VM output buffer is bounded, negative frame/gesture/time inputs rejected,
and the UI call is limited to the OVA game directory.

A null output tag queries registered atlas availability without decoding or
queueing a block. Capability must not be inferred from a pose lookup: the
existing asynchronous cache legitimately returns not-ready on a cold block.
The former one-shot registration probe incorrectly made that temporary result
permanent. Both CGAME and UI store actual availability with the appearance
cache. Normal non-null tag queries retain their existing validation/decoder.

UI registration also requests the two idle gesture blocks using the bounded
existing worker. No synchronous decompression or wait was added. A standing
integrated preview anchors to its native idle frame while an advanced taunt
runs, preventing breathing-gait cache churn. Moving/jumping previews,
Standard and dedicated lower Dance companions keep their original frames.
The actual cosmetic idle anchor is captured in the existing MVP pose codec.

The presence of a Dance companion no longer disables Offensive gait atlases.
It still disables the Dance atlas, including after locomotion has interrupted
the companion, preventing an unintended mid-gesture restart.

## Validation and limits

`tests/ova/integrated_taunt_submission.c` checks all2294 exact one-shot phases,
toggled IDs, composed local-to-parent attachment, unchanged gait frames,
Dance companion precedence, unavailable query/atlas and inactive boundaries.
The existing taunt companion and MVP codec fixtures also remain required.

Private native menu probes cover actual Angelyss/Neko renderer submissions
under GL1, GL2 and Vulkan and old-client capability fallback. These are menu
callback probes, not physical mouse/keyboard or artistic acceptance. Original
failed cold-cache runs and their frame logs are retained in private QA.

An original24-frame atlas at90ms has a2070ms authored one-shot range.
After that range it correctly returns to its neutral endpoint, although the
unchanged torso timer runs to2294ms. That deliberate tail is distinct from
missing decoded blocks inside the authored range. Looping Dance uses the
existing4000ms timeline.

This correction does not certify the quality of old choreography. New source
rigs, tag-only paired exports, all-frame/LOD visual checks, actual in-match
MVP presentation, Linux and final network/release gates remain separate.
No model, skin, gameplay, weapon, movement or tickrate data are changed here.

## OA offline paired export

`tools/ova/tag_only_taunt_pair.py` adapts a real tag-only upper part to the
existing `prepare_taunt_model.compile_clips` body validator. Every paired lower
clip must have real moving geometry, identical source topology/materials and
the same frame counts and weapon banks. Static/duplicate motion, invalid tags
and unpaired empty parts remain errors. The resulting upper contains no
fabricated surfaces; original upper tags and clip order are preserved.

Ten asset-free format tests include negative controls and a byte-for-byte
golden reference for the unchanged ordinary compiler. These tests certify
format guards, not human anatomy or artistic quality. The adapter is outside
the existing QL recipe input closures, so this OA-only addition does not
regenerate unaffected local QL assets.

## Interrupted full-body attachments

An actual Pure-game probe confirmed that a new tag-only Dance upper kept its
head counter-transform after walking had already cancelled the full-body
lower. Across73 interrupted frames, the head differed from the original
native stance by up to2.285566model units. This was a presentation error, not
a changed movement state.

The shared presentation helper now restores the native upper attachment
stance whenever an integrated Dance companion is not applied. Gameplay, menu
recording/playback and the in-game MVP card use the same rule. It leaves active
full-body clips, segmented characters, Offensive, saved IDs, timers, input,
physics and cooldowns intact. The identical native Pure-game after-probe
measured zero head-origin error across73 interrupted frames.

Private probe packs must be verified at runtime. Earlier probes used a name
that lost case-insensitive PK3 ordering to the normal VM pack; they ran the
normal CGAME and produced no valid measurement. Their FAIL evidence is kept.
The successful before/after probes include an unconditional execution marker,
actual compiled-code identity, virtual source-path output and private-QVM
hashes. Only the later validated probes support this correction.
