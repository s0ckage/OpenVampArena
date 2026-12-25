# OpenVampArena development rules

Read ARCHITECTURE.md and RELEASE-OPERATIONS.md before development. Check the affected module, packaging rules and existing tests. Update those documents and regression tests with each change to behaviour or dependencies. Fundamental architecture changes require explicit prior approval by the project owner.

Preserve input timing, frame pacing, prediction, compatibility, renderer selection and personal profiles. Use isolated test profiles. Never bundle locally imported game content. Preserve source, license and attribution for every component. Unclear rights block delivery.

Keep private infrastructure strictly separate. Never commit private endpoints, host configuration, operator names, credentials, remote access details, internal paths, logs, personal data or local deployment procedures. Review the entire proposed history, generated files, binaries and nested archives before release. Investigate and rotate any exposed credentials privately. Obtain owner approval before altering history.

Build jobs may prepare unsigned artifacts only. Test with disposable keys and isolated metadata. The owner alone authorizes official signatures, releases and production delivery. Never move a released tag or overwrite a published artifact.

## Client archive names

Ship one full client archive per platform named PROJECT-vVERSION-PLATFORM-x64.zip (Windows) or PROJECT-vVERSION-PLATFORM-x64.tar.gz (Linux). Never append -Update, even with a shorter display label. Keep the internal Update role and legacy filename recognition. Run test_release.py and test_update_client.py before signing.

Before delivery, test the first start, key input, tooltip expiry and modal windows in isolated profiles. Block input only during actual work. Match the UI, startup UI, cgame and qagame display versions to the signed client version. Preserve protocol and ruleset identifiers. Vulkan Cinema uses 4x MSAA with resolved depth. Check ambient occlusion, reflections, depth of field and the sun at several angles. Require final owner approval after QA before public delivery.


Check Vulkan Cinema with r_lodbias -3 and SSR 94 on Campgrounds and Overkill and Slimefac. Check both sides and the first-person view of the stock rocket. Keep the vent backing local, preserving animation and material groups. Verify saved server searches on restart and preserve personal profiles. Keep the modern fireball anchored to solid contact independently of billboard clearance. Clip visible lightning to the world without changing hits. Reflect only visible weapon sources within the spare light budget.

Check reflected bolts against the direct beam from both player perspectives. Reduce energy with reflected footprint, using area falloff for point sources. Keep opaque grenade SSR separate.

Keep the neutral title key and cool rim separate from preview lights. Check the running, turning and taunt frames on Keel in Cinema and Normal. After importing QL controls, verify mouse settings and binds survive an explicit graphics choice.

Competitive uses picmip 16 and automatic Vulkan lightmap smoothing. Verify the effective values on Campgrounds after a controls import. Preserve all other presets.

Check both rocket recesses against the adjacent barrel UVs. Apply Vulkan map chroma correction at final colour upload for cached and ordinary walls, excluding protected textures. Preserve texture alpha and separate model materials.

Verify Campgrounds roof pitch changes in motion and both sides of the local rocket vent. Keep detached sky glare out of the diffuse fallback. Keep Classic and Modern FX independent from Off, Classic and Modern lighting. Preserve existing overrides. New profiles use normal gibs and flame and explosion size 100. Check opacity at zero, half and full, wet drops and simultaneous weapons in first person and spectator views.

Keep cg_modernBlood, cg_gibStyle and cg_rocketHeat independently selectable. Preserve the thin lightning core, projectile opacity, existing trail settings, and a strictly classic OverQuake client.

Keep modern projectile smoke in the existing batched depth-tested path. Exercise both visual modes and the disabled case before publishing.

Measure frame intervals and hardware load separately from simulation, transport and input. Keep diagnostic builds, telemetry and fixture content outside distributions.
