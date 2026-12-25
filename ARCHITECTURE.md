# OpenVampArena architecture

Quake3e is the native engine. `code/qcommon` provides the filesystem, command and network foundations. `code/client` owns input, usercmds, presentation and OpenAL. `code/server` owns simulation scheduling, snapshots, Pure checks and downloads. The Linux and Windows dedicated binaries build without client renderers. The listen server uses the same simulation path.

`code/renderervk`, `code/renderer` and `code/renderer2` implement Vulkan, OpenGL 1 and OpenGL 2. The native client and its renderer modules are a matched set. Predictions, the shared movement and weapon rules, the authoritative game and the UI live under `gamecode` and build as CGAME, GAME and UI QVMs. Treat all three QVMs and their content package as a paired artifact for Pure.


## Input, networking and presentation

Sample input and create user commands before transmission. Preserve frame scheduling, prediction, snapshot handling and server timing when changing presentation. Compare frame intervals separately from input processing and server arrival. Use short, reproducible checks for the affected path. Never use a visual or network effect to change hit detection, player movement or Pure validation.

Vulkan is the default. OpenGL 2 and OpenGL 1 are explicit compatibility options. Profile values must agree with the active renderer and supported effects. Test the live renderer after restart. Model quality and weapon enhancement have separate controls. Gun mode 1 applies weapon motion, mode 2 holds it steady. Keep camera motion and user input independent.

## Content and configuration

The engine searches baseoa first and gives openvamparena higher precedence. Keeping those roots avoids changing the game identity, config path and Pure lookup. Official base packs ova00 through ova09 contain interface art, map previews, characters, world objects, textures, weapons, sound, bots, shaders and courses respectively. The game layer adds ova10 (arena resources), ova11 (game, UI and weapons) and ova12 (player materials and animations). Never infer load order from filesystem enumeration. The packer records winning source entries, hashes, exclusions and retained original notices. A client and server serving the same rules must agree on the required packages.

Start with bundled media. Optional provider assets are prepared locally in a separate cache. The launcher imports selected settings into a user profile. An explicit renderer choice takes precedence over old automatic settings. The startup UI uses the active provider, a focus-aware animation clock, a single sound cue and a separate title scene. Reloading the UI after the cue must not repeat it. Keep the startup VM identical to the packaged UI.

The dedicated and local game use the same game rules. Only Race accepts numbered generated courses. Keep map lists, generated caches, history, server records and operator profiles separate. The server decides results. Never use a client file as proof of a record. Restrict replay retrieval to the selected replay and keep administrative services separate from public discovery.

See [engine details](docs/ova/architecture.md), [HUD](docs/ova/hud-editor.md) and [replay flow](docs/ova/replay.md).

## Release boundary

OpenVampArena 0.9.9.1 uses runtime for the updater, launcher resources and content-preparation helpers. Platform libraries that must be adjacent to their binary stay with it. Keep README next to the start file and original notices in LICENSES. Only signed inventory members belong to an update. Never stage profiles, caches, personal recordings, histories or imported assets. Do not add telemetry or private infrastructure to production.

The launcher delegates installation to an isolated helper so it can exit before a file is replaced. tools/ova/launcher/update_client.py pins this project's Ed25519 root. A separate release key can be certified for one repository, product, version and platform. An authenticated inventory binds paths to bytes. An authenticated record in SHA256SUMS.txt binds a release to a specific artifact and inventory. Verify both before installation. Advancing versions and an authenticated high-water record reject rollback. A journal stores both signed inventories and backups of replaced files for recovery. The compatibility envelope is for the legacy launchers only.

The signing tools reject common credential, vault, local configuration and debug paths in staged content. Names alone cannot establish provenance. Review bytes and nested archives independently.

Private infrastructure stays outside distribution, Git history and build requirements. Inspect source, generated code, configuration, debug strings, embedded resources and nested archives. Keep only the intended public services and user-configured destinations. Exposure, unclear provenance or incomplete tests block release. Follow [release operations](RELEASE-OPERATIONS.md). The owner alone may approve changes to these boundaries.

## Session permissions and statistics

The server owns connection roles. Userinfo, local profile keys, names and GUIDs are never admin credentials. Check the active transport and authority again inside the engine for delegation and rank resets. GAME validates the roster epoch, connection serial and team and allows gameplay admins only explicitly listed actions. The UI hides unavailable entries. Keep direct commands, the legacy admin path and UI checks aligned. The protocol access constants are distinct from the visible numbers, where 1 is full and 2 is gameplay. Archive an entire ruleset directory atomically during warm-up before clearing live state. Never delete match history or Race records on a rank reset.

Community services operate outside the simulation. Keep stable versioned read contracts, separate credentials and disjoint ranking pools. Never import third-party scores into balancing. See docs/ova/admin-panel.md and services/ovastats/EXTENSIONS.md. Run tests/ova/permissions_balance.py with a C compiler and services/ovastats/test_community.py before changing these paths.

## Presentation and local content

The UI and game modules require the selected local provider and a ready preparation state before using imported models, maps or weapon options. The filesystem reserves the original external archive for the provider and detaches it on failure. The title selects the local Keel model only when prepared, with bundled sMarine as fallback. Its animation uses elapsed foreground time and a shared fitted viewport. The flash is baked by tools/assets/build_intro_liquid.py. This keeps rendering costs bounded and preserves the blood and gib opt-outs. The wet deposits share the lights and material of the 49-frame transparent Cycles pass from tools/assets/render_title.py. A multiply pass clips attached stains to the original title. The runner and invisible wet contact plane share one foot position independent of aspect ratio. Only the current frame is requested, up to 24.5 MiB of texture data before renderer compression. No title film is requested when gore is off. Check 4:3 and widescreen playback through the final pause.

Player and weapon outlines keep separate widths and colors. The menu preview uses a projected silhouette to avoid gaps at split normals. In-game materials stay depth tested. Check default and bright textures against both light and dark surfaces.

Dedicated updates share the client download and owner trust routines but require a Dedicated name, an increasing version and an owner signature. Staging in a new sibling directory lets administrators test Pure compatibility and schedule a switch without interrupting matches or replacing profiles.

## Distribution and diagnostics

Record only file names in audio conversion arguments. The release check validates JSON after decoding, including the notice inside the game archive. This preserves the recipe without disclosing workstation paths. Windows device names remain reserved for package validation on every OS.

One Client per platform handles both initial extraction and authenticated legacy migration. Keep the compatibility filenames until the first local layout pass has verified the expected files. SHA256SUMS.txt pairs each archive digest with one signature-v2 record in a comment. The installer checks the selected record against the pinned root and the package inventory. A missing public release feed is an unavailable check. Never fall back to a private token or a draft.

The title uses one screen-space scale and a fixed foot plane. The character enters from outside the physical viewport and turns on the last step. The shot, impact and owner-supplied music start on one timeline. The audio mixer owns the ramp. Blood and impact audio honor the gore controls.

The Vulkan latency overlay reads completed driver reports at most four times per second when enabled. Its PC interval runs from the input marker to the GPU end. It excludes display scanout. Missing measurements show as N/A. A delayed Reflex signal is polled without another blocking wait before falling back to native pacing. Check startup, map transition and focus changes with sampling both enabled and disabled.

## Initial release renewal

The initial Client archive migrates older installations. Its root-signed policy has no active update delegation. Renewal authenticates the existing policy and preserves its version, empty authorization and revocation history. A newer delegation cannot be overwritten by the initial release tools.

## Spectator input and surface effects

During live spectating, the client handles the first two mouse buttons before weapon bindings. It verifies local team membership and spectator state, sends one follow command per press and consumes the matching release. Menus, active players and demo controls keep their bindings. Live follow uses first person. The server still decides which targets are eligible.

Wall blood is attached to the connected render surface under the impact. On curved patches the collision mesh can differ from the rendered mesh. Only if the ordinary projection fails, a nearly parallel fragment covering the impact may be considered out to the collision subdivision distance plus a small tolerance. Require a matching thin contact, permitted material and a clear segment. Never extend this fallback to floors, pools or general impact marks. This is client-side presentation only.

## Discovery, local assets and startup audio

The browser requests empty and full servers in the supported game types (2 and 8) from public master services. Split the requests by type to keep unrelated results from exhausting the ping budget. Validate returned game information and deduplicate addresses. Do not ship a fallback list of individual hosts. Public servers must advertise to masters, and operators control this through their private configuration.

Provider changes are allowed in the disconnected menu. Require a local installation and successful preparation before enabling its content. Rebuild provider state on change and remove access when switching back. The startup UI can run before connecting. The in-game modules in the content package must match the server's Pure set.

The title track starts at the impact or on early dismissal. The process remembers playback across UI recreation. The audio backend owns a single non-looping stream with a bounded compressed copy across filesystem changes. The intro slider controls its mix independently of ordinary background music. Master mute and explicit stops remain effective.

## Map selection and missing materials

The All tab includes the bundled arenas. The game checks the mode, vote
pool and Race entities. The HUD preview is never playable. Use distinct
per-instance vote lists for different provider policies.

On servers requiring the optional local provider, Pure-approved add-on maps
may resolve missing world images and shader definitions locally. Existing
map resources take precedence. Stock BSP checks remain separate. Missing
images never authorize another BSP, game module or download. Clear the
supplement on map changes and disconnect. OpenArena sessions must work
without the optional provider. Vote thumbnails come from local assets.

## 0.9.9.2 client settings

The Windows launcher and the in-game picker resolve an explicit drive, library,
game or base folder through the same local archive check. Keep discovery separate
from manual selection so that another library cannot replace a chosen path.
Only the resolved game directory is stored. External game assets stay local.

The player menu and cgame use independent width, tint and rim values for each
player and weapon role. Hide inactive controls from keyboard navigation. Keep
the existing enemy variable names for old profiles. Balanced uses preset ID 5
so moving it between Competitive and Visibility does not renumber saved values.
Chat uses pixel-aligned advances with the existing Unicode atlas.

## 0.9.9.3

Flare visibility transitions start at the current intensity in all three renderers. Weapon support edges are generated locally before material baking. Keep model tags, texture seams and collision data independent of visual refinement.

## 0.9.9.4

Vulkan muzzle spray coverage follows model position across adjacent faces. Face normals affect lighting only. Rebuild both fog variants with compile_finish.py. Keep gameplay and PK3 content unchanged for pure client compatibility.

The third local rocket launcher spray stage uses 191/255 maximum alpha across renderers. Only the renderer copy changes. The first two stages and the gameplay modules are unchanged.

## Cumulative launcher updates

Ship a full installable Update archive for each platform on every stable release.
The launcher chooses the highest stable matching version and downloads only
that payload after checking the signed channel policy. Never require intermediate
archives. Preserve migration support from the first signed client. Manual checks
show progress, including downloaded bytes and verification and installation phases.

## View weapon timing and materials

For drawGun 1, cgame advances a cosmetic phase from elapsed game time once per view. The 8 ms reference increments are three units for running, two for walking and four for crouching. The clock retains fractional steps, pauses in midair and resynchronizes after a teleport, respawn, camera switch or time discontinuity. Do not derive view sway by rounding each input command. Prediction, hit detection, footsteps and player movement keep their original clocks.

The Vulkan muzzle layer blends in a third projection on faces perpendicular to the barrel. Coverage and wet finish must agree in model space to prevent stretched deposits in recesses. Sharp weapon textures apply a bounded filter at upload on all backends, independent of world picmip. Rebuild the embedded shader binaries when changing shader sources.

## Launcher editors and input

The SDL launcher starts desktop_editor.py as a separate process. Player, name, HUD and weapon editors work without a running game. Read local providers only after selection and validation. A model preview uses local MD3 geometry and neutral lighting. Never distribute the resulting private cache. The editor parses settings as data, checks the original profile again before saving and preserves other binds. Import selects Custom, with a bounded set of graphics values. Escape unwinds settings without leaving the match.

Mouse acceleration style zero uses radial input speed and the QL-compatible curve. Keep command generation and rendering separate. Held movement must survive repeated samples with the same millisecond timestamp. The client input tests cover short command intervals and accelerated input.

The title scene uses Gargoyle with OpenArena and Keel with the local Quake Live provider. Keel uses 80% of the original approach speed, with matching leg and footstep timing. The turn, taunt, impact and player profile are independent of this change.

### Factory and prediction contract

Both VMs share the 500 ms decaying jump window. Classic re-arms after 100 ms. Vamp and Race use 50 ms and the same PQL steering, ramp and floor rocket rules. Keep the measured time-scaled air acceleration, server rewind, client prediction and command timing independent. Reject a vertical-wall deflection unless a real upward detour has walkable support at the intended step. Crouch also requires an unsupported inset hull. A ledge replaces the vertical takeoff once and cannot stack a second ramp impulse. Preserve existing records under their prior rule fingerprints.

Only official point weapon traces select the cylindrical body with a separate head volume. Both use existing player dimensions and crouch height. The server uses the pose already chosen by lag compensation. World collisions, movement hulls and radial exposure retain their own rules. Client presentation uses the same geometry. The QVM and native server must be upgraded together.

The community Vamp rules use 300 initial health including the 50 bonus, 0 armor, 75% healing up to 500, unlimited primary ammunition except 10 grenades, LG 7, gauntlet 100, GL 800, rail 1250 ms and shotgun 950 ms. The PG, RL and LG knockback factors are 1.25, 1.10 and 1.50. Vertical splash bias is 40 for opponents and 24 for self. Keep the cap of 160. Classic uses 200/100, finite ammo, regular reloads and CA knockback. Both modes retain the OVA weapon roster, 135 second round and 8.1 second active countdown. Race has no vampiric healing.

Style zero evaluates the radial curve described by injx on [ESReality](https://www.esreality.com/post/1370847/high-accel-low-accel-and-real-accel/). The independent implementation uses native counts per millisecond by default. With CPI enabled it uses centimetres per second and sensitivity in degrees per centimetre at default yaw and pitch. Axis style remains available for older configs.

Shared audio is the default. A legacy automatic selection maps to Shared. Exclusive output requires an explicit request and device support. The launcher consumes native OVA preset IDs. Explicit choices survive closing before launch.

The UI indexes arena numbers at catalogue creation and on late provider append. Cache small local shots per renderer lifetime and connection state. Preload one entry per menu frame. Resolve visible cards immediately. No polling for unavailable remote images. Keep provider and Pure checks in the filesystem. A third-party server map still needs a local levelshot to display a photo. The loose startup UI must be byte-identical to the packaged UI module.

## Desktop header

The SDL desktop samples the owner's existing launcher art at the display scale. Keep the wordmark outside the crop, leave the barrel visible to the right edge and draw the menu and server panel over it. Cache the filtered texture until the output scale changes. The optional banner must never block startup.

The desktop waits for events when idle. Active work and interaction resume normal polling. These desktop policies do not control game frame pacing.

## Mesh surface lookup

The three native renderers retain a small table of surface indices per skin. Its lifetime is the zero-initialized skin allocation. Skin lists stay immutable. Each hit requires an exact name match, because another model or detail level can reuse an ordinal. A miss follows the original first-match order and default shader fallback.

## Desktop language and preferences

The flag menu and F9 select System, English, German, French, Italian or Spanish.
System reads the Windows display language or the Linux message locale, with
English as fallback. The SDL launcher stores the preference in launcher.toml.
An unfinished first run retains setup_pending so that a language change cannot
accept an asset choice. Renderer and graphics preset selections survive closing
the launcher before Play. Preset identifiers, server data, user input and file
paths stay independent of the display language.

## Title playback and proportional text

The first local map load or a resolved connection consumes the one-shot title
and stops its stream. A failed address parse leaves playback alone. Returning
to the menu preserves unrelated music and keeps the title stopped.
The console, chat, votes and announcements use the OVA Noto Sans Regular
source under the SIL Open Font License from ova10.pk3. The offline generator
checks its digest and licence. It builds shared advances, a hinted atlas for
screen text and a padded atlas for mipmapped arena boards. Preserve colour
spans, fallback glyphs and independent HUD styling.

## Elimination practice

Use bot_enable 1, bot_minplayers 0 and bot_practiceOpponent 1 on a map with
working bot navigation. A lone team player gets an opponent on the other side.
Two human team players remove it. A successful Kick Player vote for a bot is
bound to its connection serial. The lone player's dismissal expires when
they leave active play or a second player joins. No map file or player profile
is changed.

During open warmup exactly three connected humans on teams enter 1v1 rotation.
An existing voluntary spectator stays a spectator. Initial seating follows
connection order. The latest arrival waits. A round respawns both players and
uses the current Elimination equipment, preparation duration and time limit.
At timeout compare remaining team health. A draw repeats the pairing.
The loser observes and the winner faces the waiting player. No match start,
match points, rating update or change to the live match clock occurs.

Allow normalwarmup in g_voteNames to enable rotation. The two active players
can vote through Call Vote > Normal Warmup. An accepted ballot suppresses
rotation until the population falls below three. Leaving the trio ends the
duel, including on a fourth arrival. Validate connection serials and duel
generation before applying delayed votes. Team and vote authority stay on the
server. Race, match play and ordinary spectator voting rules are unchanged.

## Race courses and memory

The course generator and server agree on revision 75. Preserve older map IDs
for existing installations. Test each player's finish segment separately and
reject teleports. The client reserves 320 MiB by default to cover map and
renderer peaks. A map change must release transient data before the next load.
A server uses its own limit. Asset selection belongs to the launcher. Offer
Quake Live models only when the local asset set is active and validated.

## Graphics profile round trip

Keep named values in code/qcommon/graphics_profile.inc. Launchers select a
profile by identifier. Competitive minimises optional passes. Balanced keeps
weapon detail with a simplified world. Visibility reduces distracting effects.
Normal retains materials without cinematic focus blur. Cinema selects the
supported high-quality passes on the active backend. Preserve depth access
on Vulkan when choosing antialiasing. Keep input, movement, prediction, hit
registration, networking and display resolution independent.

A changed managed value selects Custom. Capture current or latched values at
configuration save and before leaving Custom. Each renderer has a separate
archive slot. Avoid snapshots of intermediate presets during startup.
An import is consumed once. A later explicit preset wins for display while
the imported Custom values remain available. Read the game choice back after
a session. A launcher selection made before play survives unrelated edits.

The MIT desktop editor is shared as a standalone file. Synchronise the
reviewed source at packaging time. The rotating preview uses model surfaces,
skins and model-specific weapon framing. It approximates lighting. Use the
separate local engine preview for renderer effects. Keep preview configuration,
captures and imported assets outside distributed files.

## Pixel crosshairs and lighting

The launcher and the game store a global crosshair and optional weapon slots.
The P format carries twenty bounded fixed-point fields in table order. Each
optional 28 by 28 mask uses 196 hex characters in a separate local variable.
Only the launcher reads PNGs. The game decodes at most 280 nonoverlapping
horizontal spans and caches the last valid pair. It falls back to the pixel
cross for invalid masks. The menu and HUD share the same whole-pixel drawing
code. Update the field table, editor and contract tests together.

Rocket light intensity follows elapsed time and distance from the eye.
The Vulkan material generator limits abrupt height changes while preserving
continuous grooves. Keep these operations independent of movement, aiming,
network timing and damage.

## Desktop profiles and previews

The launcher and the game share the active profile. Input changes replace only affected bindings. Local exports use an allowlist of profile files and restore through temporary files with a prior backup. Profile data never belongs in release archives. Graphics preset IDs follow the engine's enumeration. Keys and renderer changes are independent.

The desktop preview uses an isolated SDL context and a GLSL 1.20 lighting pass with normal, roughness and specular channels. Diffuse-only models use locally derived channels. The fixed lighting fallback remains available. Preview bounds are cached by package identity, size and modification time. No model data is cached in the bounds file. The preview uses studio lighting and does not run the map's postprocessing pipeline.

## Launcher controls

- In **Input**, switch acceleration on or off and adjust strength, power, offset and the sensitivity cap. A cap of zero removes the limit. **Chat binds** adds coloured messages for public or team chat. Apply each message, then save Input.
- Open **Weapons** > **Weapon CFG**. Select a row and insert commands using the mouse, zoom or weapon menus. For example, put `cg_fov 105; sensitivity 3` in the Railgun row. The common row runs first. The weapon row overrides it. Mouse, FOV and weapon position settings return to their previous values when no longer specified. Other console commands can have lasting effects. Only run scripts you trust.
- **Crosshair** stores per-weapon designs independently. Weapon CFG shows the saved design. No extra script is needed.
- Playing, joining or opening a recording can cancel the update check. Installations you approved must finish before you play.

**Demos** shows recordings from your active profile. Double-click a recording to play it or import a local `.dm_68` or `.dm_71` file. Select the matching game assets first. Playback needs the original map. The Unicode picker in **Player Name** works with the existing colour and animation controls.

## Cinema and material controls

Keep the positional Custom slots stable. The empty map greyscale entry reserves its old index. Named profiles leave manual greyscale unchanged. Cinema uses a 780 unit focus distance, a 1280 unit transition and strength 26. Its screen reflection strength is 56. Normal keeps the scene in focus. Screen reflections depend on visible ray hits. Material response and weapon highlights can remain visible even when no reflected object is on screen.

The Vulkan HUD must resolve a fresh texture binding when switching from the scene to a solid drawing primitive. First person model parts share a camera light sample. Keep the analytic shoulder normals continuous across the barrel seam when regenerating local weapon caches. Gameplay and view offsets remain independent.

The Vulkan Cinema profile requests LOD bias -3, normal mapping, specular mapping, material roughness, occlusion and bloom. The renderer negotiates depth resolve for multisampling. Depth haze stays off. Defocused pixels keep their blur during camera motion. Menu shortcuts and launcher profiles resolve through the same settings table.

Global reticle edits affect inheriting weapons. Selecting a weapon alone makes no change. Its first edit creates a local override. Returning it to Global removes that override. Dark edge adds an outer rim to an enabled outline. The HUD editor and replay controls fit their labels separately from the gameplay text. Arena screen content uses its own replay and match state.

OVA model offsets are added in the view basis before personal offsets. Compare each model with its QL counterpart at zero user offsets. Railgun emitter RGB follows the existing fire and recharge clock, including modified fire rates. Keep the housing independent. Missile trails fade after impact. Preview lighting uses native companion channels when present and a diffuse-derived fallback otherwise.

## Vulkan light continuity and local weapon detail

Clear sky visibility once at the start of each view. A dynamic lighting pass for a projectile must preserve it for the final scene pass. The lamp selector projects up to 14 candidates and uses the next score for a gradual cutoff under load. Vertex shading measures visibility around each source and sends compact position, radiance and coverage to the fragment stage. Keep the CPU count, shader arrays and solar varying location in sync.

The private HQ generator shares normals at the root, outer ridge and front of both stock rocket fins across UV splits. It keeps the front cap and vents separate. The recipe changes the local cache identity. A replacement weapon with different surfaces keeps its own mesh.

## Local client aliases

The native client expands alias bodies in the existing command buffer. A button alias preserves key identity and event time across waits, including nested aliases. Command and variable names take precedence. Recursion checks track unconsumed bytes across frames. The limits are 256 definitions, 16 nested aliases and 256 expansions per root call.

The local profile stores quoted alias definitions. In the default game, startup additionally reads alias declarations and direct binds to known aliases from the home autoexec.cfg, subject to the existing configuration filter and safe mode. Other scripts still require explicit execution. Use one declaration per line. The alias command lists or queries definitions, unalias removes one and unaliasall clears the table.

The client remembers the previous valid CGAME weapon selection within the current life. The weapon toggle command passes the previous number to CGAME for the usual availability checks. This requires no server, protocol or game module change.

## Player boot effects

Ayumi's l_jet and Slash's l_skatel and l_skater are light effects on transparent quads. The three renderers share one MD3 override rule. Only the body colour pass may reuse a valid blended skin material for these surfaces. Hull, rim and other overlays skip them. The launcher adds their light after compositing the two solid silhouettes and retains the depth buffer. The launcher uses a fixed stretch phase for the jet preview.

## Parallax depth

Vulkan and OpenGL 2 register r_baseParallax at 0.002. The video menu reads
this value for Reset. Normal and Visibility use 0.002, Cinema uses 0.003,
and Balanced and Competitive disable displacement. The Vulkan slot order
is unchanged. Older OpenGL 2 Custom slots omit depth before the lens settings.
Read those slots using their original signature and retain the separately
archived value. Keep both launcher tables and the offline guide in sync.

## Derived Vulkan relief on older maps

The fallback generator filters luminance in two separable passes with periodic borders before measuring slopes. The normal and height use the same signal. Metal has a lower tilt limit. High-frequency residuals reduce gloss within a small bounded range. The fallback preserves the original packing for each renderer and the unfiltered model path.

During material loading, small opaque JPEG metal floors with dense single-pixel contrast receive a wrapped grain filter on the upload copy. There is no per-frame pass. The original files and separately authored material channels stay intact.

The renderer cache uses revision 4. The Quake Live weapon finish keeps the atlas bevel and limits additional normal perturbation and polish, particularly along shotgun barrels.

## 1.0.0 Windows test

The Vulkan Cinema preset requests PBR, normal and specular inputs and model
LOD bias -3. The PBR path supplies its own reflectance. The standalone specular
pass need not report active at the same time. The owner-authored mesh pipeline
runs align_ova_weapon_normals.py on the detail levels, followed by the finish
bake and author_ova_weapon_channels.py. The emitter stays below the plasma
cover. The gauntlet uses a camera-space grip correction of (6, 2, -5.25)
before applying user offsets, only for its own first-person model. The QL
variant uses (3.5, 0, 0.5) in this client. Both leave contact traces alone.

Cinema uses a 780 unit focus distance. The Vulkan scene pass projects up to 28
lamp candidates and allocates up to 14 visible lights after the visibility test.
Depth and edge coverage soften the glow. This is a bounded approximation.
The cg_weaponLight control scales projectile and muzzle illumination from 0 to
100, with a default of 70. The renderer dynamic light switch remains the master.

Local weapon preparation merges normals on matching planar UV cuts, preserves
the radial normal field and separates vents and end caps. The stock rocket fin
joins the barrel on a shared field. The launcher omits the QL shotgun laser
from turntable views. In-game firing and the stock laser remain independent.
Rebuild the local material cache on recipe changes. Never ship its contents.

In the desktop and in-game player editors the model control opens a grid of
installed main portraits for the current role. Selecting a tile closes the
grid. Skin controls and arrow navigation remain separate. Desktop server
headings reverse the sort direction and compare population and ping numerically.
The offline Cvar Guide uses a static index of built-in names and short help.
Names defined later by scripts, servers or mods are outside the index.

The weapon table reports saved assignments for the eight supported slots.
Selection and edits update the preview until Save commits the changes.
The Effects editor and game share cg_plasmaSize, cg_explosionSize, cg_railSize,
cg_lightningSize and cg_decalSize with their Opacity partners. Size 50 is
native. Zero on either axis suppresses the corresponding visual. Damage traces,
projectile simulation and independently enabled effects remain separate.
Keep LG and plasma contact rules. Round cleanup and warmup or Race expiry
remain automatic. Desktop previews use representative sprites from local data.

A local shot changes one arena display. Its selected page survives ordinary
frames until another hit or a map reset. No network event is added. Replay
availability still depends on the game and renderer. Isolate the highlight
target from the main view when resolving multisampled tile contents.

GAME and CGAME set pmove_t.ovaArenaSteps for official Elimination (Vamp and
Classic). A small downward velocity alone must not suppress a verified step
onto a ledge. Require actual collision and support. Walking off into free fall
does not grant an extra jump. Preserve tangential motion on ramps. Race and
custom physics keep the previous path. The field is local to movement and
is absent from the wire format. Keep both VMs together for online testing.

## Local podium and desktop preview

GAME reports combat candidates. The server clips to one life and round and
keeps the best verified range plus two distinct alternatives. A finish (19)
has a separate score below 100. It requires movement, an unobstructed target
and the recorded obituary. Round end (18) is never a podium substitute.
Independent fights can share a tick. No filler is generated for missing ranks.
The two additional clips reuse the existing arena transfer ranges. A top3
offer uses participant tickets and cl_ovaLiveHighlights independently of the
map display toggle. An earlier server can still offer its single highlight.
Playback is third, second, first. Only completed clips become export choices.

The native Windows dialog shares the UI button edge treatment. The cgame reticle path
reads the film style only during preview and isolated rendering. A separate
local process consumes an explicit selection, renders through an isolated home,
and writes each MP4 to videos/Highlights under the game profile. The original
client never records its console or transient menu overlays into that process.
A new map or match can dismiss the dialog without cancelling an active worker.
Current HUD and reticle preview uses the local scene. The export renderer
applies the selected graphics profile. Renderer availability and local map data
are still required. No clips or settings are sent to an external service.

Desktop asset loading and sound decoding are asynchronous. Only the Tk thread
updates controls. Editor wrappers receive application icons on creation and
mapping, including transient portrait selectors. Cvar help stores the English
description and optional German translation on separate lines. Both are searchable.

### Personal settings and launcher navigation

My profiles stores renderer-specific snapshots in graphics/{VK,GL1,GL2}.
Loading previews a snapshot. Applying it writes the Custom slot using the
engine table order and signature. Keep the editor tables in sync with the
renderer options. The HUD editor keeps its file chooser in the File menu.
Named profile selection and deletion are separate from Load and Save.

Input owns named scripts and chat binds. The editor queues changes until
Input is saved. launcher-binds.json associates names, definitions and the
previous binding. Switching off a binding only restores the previous action
when the managed action is still present. The editor checks obvious errors
and warns about unknowns without executing user commands. Weapon CFG uses
the engine's per-weapon allowlist. Cvar help and hover hints use cvars.json.

The launcher import filters CFG commands and leaves graphics profiles in
place. Direct console exec keeps native semantics. exportuserconfig writes
binds, aliases and portable archived values to a new CFG. Treat scripts
in an export as user data and review them before sharing.

For the Windows highlight dialog the cgame reads preview HUD values through
the VM interface. The preview and the export use their own crosshair selection.
The dialog does not persist preview edits in the playing profile. Planned
map votes send an absolute change time. The final three seconds of a known
deadline are shown while Save is still available. Forced transitions may
provide no warning. Only a compatible game and server send the vote deadline.

The launcher passes the resolved language to the editor and updater. The
offline guide stores the English line followed by DE, FR, IT and ES lines.
Display and hover select one line. Search accepts all languages. The editor
keeps the original command strings, file names and HUD keys across languages.
Older help text includes local machine translations prepared using OPUS-MT.
No translation model, online translator or new runtime dependency is required.

## Windows display and local assets

The launcher keeps the user's chosen resolution and refresh. At native resolution the client preserves desktop timing when refresh is automatic or matches the active display. A failed mode request goes to the existing windowed recovery path. The engine does not write a replacement preference.

The renderer file callback treats the 2019 pack 13 aggregate shader as a compatibility case. For that exact filename and length the temporary renderer buffer drops conflicting definitions for core effects, ammo and the flag material. Package bytes, search rules and other callers are unchanged. All three renderers omit the QL shotgun laser mesh before applying skins or outlines. Local weapon preparation v10 changes barrel normals, the plasma rim and surface response. Source assets stay local.

Vulkan samples the sky around the sun separately for broad scattering and the small lens source. Directional coverage is shared across the view. Thin occluders can block the lens without switching off all scattering. Plasma projectiles carry cyan dynamic light under the weapon light control.

Update startup reports recovery failures separately from ordinary background check failures. Update checks ignore out-of-range version components before integer conversion.

The Win32 backend restores display settings only after its own successful mode change. Vulkan material usage includes bound reflectivity textures in PBR passes. Dynamic world normals are scene dependent. Rocket impact light loses intensity over its lifetime while keeping a broad footprint.

Standard network demos use a client-side control bar independent of the game HUD. The replay controls keep local time and speed state separate from normal play. The settings UI reads row defaults when opening a menu and routes reset actions through the row callback. The highlight selection buffer has a compile-time capacity check.

The match selector retains 24 bounded candidate records and their archive ranges. At intermission it evaluates both lower podium positions together. Distinct eligible cuts take priority over an overlapping exchange. Scores determine order, with player and action variety as tie breakers. This adds no per-frame video buffers.

## Graphics and previews in 1.0.1

Keep effect switches independent of their intensities. A disabled effect may
retain a positive strength. Selecting an effect from an older zero-strength
profile restores the renderer default on the staged control. Explicit Graphics
Apply requests a full restart even immediately after cgame initialization.
The vote menu loads one visible card per frame before adjacent cards. Renderer
handles live in the UI VM. A connection transition retries missing thumbnails.
The intro initializes interpolation from the run and standing poses.

## Vulkan sky rendering

The draw list can defer a leading group of up to 64 sky surfaces until
immediately after the adjacent single-pass, depth-writing opaque world
surfaces. This allows early depth rejection behind walls and beams. The
rotation preserves order within both groups and stops at fog, remaps,
entities or incompatible materials. Portal views, debug drawing and
disabled sky rendering retain the previous order.

The scene vertex shader groups independent sky depth reads in batches of
eight. The solar aperture, flare and upper sky retain 384, 96 and 1152
samples respectively, in their original spiral order. Offscreen taps
contribute zero to both sums. No profile or network setting changes.

## Competitive client hot paths

The Vulkan front end keeps draw order stable for equal keys. It returns on
ordered lists, uses insertion sort through 16 items and counts all radix
digits in one pass for larger lists. Uniform digits require no scatter.
Scratch storage belongs to the same single front end as the draw list.
Snapshot export copies the validated ring in at most two spans after the
existing entity limit. No wire layout, interpolation or tick rate changes.

After a driver wait of at least 250 microseconds, focused remote play
performs a nonblocking network drain before sampling input. Early input
service wakes, local games, demos and capture bypass this extra poll.

## Vulkan frame slot scheduling

Interactive frames query the current slot without blocking in the backend.
Only after a rejected draw can the next uncapped input pass request a
150 microsecond fence wait for this same slot. It is a driver timeout,
not a wall clock guarantee. Capped, VSync, synchronous and captured draws
bypass the retry. Only a successful backend fence check permits retirement
and reset. The last remote service poll now falls on the deadline, including
when a Windows message arrives at that boundary. Earlier input wakes
retain their existing clock and do not incur the final poll.

## Frame deadlines and queue servicing

The Windows clock uses an exact divide by ten for a 10 MHz counter.
Other frequencies retain the split integer conversion. The focused hybrid
limiter leaves the final sub-100 microsecond remainder above its guard
to the existing polling loop. This avoids a second timer when the adaptive
margin contracts. Regular capped frames now drain UDP on the deadline
as input service frames do. Input wakes still return early. A packet that
arrives before the deadline invalidates the local server's idle estimate.

The server send queue computes a rate delay only for clients with unsent
fragments or queued messages. Ordinary clients cannot schedule an empty
fragment wake. The download scheduler remains independent.

## Console, profiles and match tools

Console reflow storage is allocated only when the column count changes.
A failed allocation preserves the old ring. Height changes update paging.
The notification pass computes glyph advances once per visible row and
leaves the renderer untouched for an empty history. The input field
reserves space for the default center status HUD. Its character count
adapts to resolution and text size without changing saved settings.

The launcher reads back the active renderer. An explicit launcher choice
remains pending until a successful start. The editor indexes configuration
keys per file, preserves the UTF-8 signature and batches new assignments.
Highlight export uses a unique temporary file beside the chosen destination.
An existing movie wins a filename collision, including concurrent completion.

Vamp healing caps the positive gain. A hit preserves excess health that the
attacker already had. A Race server with an installed course can start
without a compiler. Only a missing compiler disables generation. An invalid
explicit compiler or a damaged archive still fails validation.

Race records and ghosts
-----------------------

The engine sets the validated map's cheat policy after the previous game
shuts down and before GAME captures the record rules. Normal and generated
maps start with cheats off. A full restart preserves the active policy.
Race loads the two existing ghost banks per route at map initialization
and on movement rule changes. A supported engine exposes the optional
sv_ovaRaceGhostIO capability. GAME reads pending banks across map changes
and submits complete poses to eight bounded slots on the archive worker.
The worker publishes each bank atomically and retries storage failures.
A full queue retains the new ghost in the session and logs the missed
submission. Personal records and rankings use their own journal. Older
engines retain the original synchronous ghost writer.

The generator and recovery tool share compiler arguments. Pinned builds
retain the explicit base game parameter. Other local compilers use the
Quake III game definition's baseq3 path, including older NetRadiant builds
that misinterpret an unsupported base game parameter during VIS.

## Map-scoped server policy and ordered events

The dedicated launchers load modules/server.cfg explicitly before map startup. The core PK3 also contains a default.cfg and can shadow a loose default file. Each of the ten module files documents the registered defaults. Operators uncomment only overrides in their writable instance profiles. Existing cvars, command-line options and the private data directory remain authoritative.

GAME snapshots the new options once at map initialization. The synchronous dispatcher in ova_module_events.inc connects existing match, stats, skill, team, replay, voting, administration and persistence routines at defined boundaries. It opens the ruleset before the round and freezes score before rank updates and balance reservation. Identity checks still run at the moment a move is applied. Race board publication no longer depends on replay recording. Damage, movement, prediction and the hit path remain direct. Existing archive workers report completion on the simulation thread. The event dispatcher itself does no file I/O.

CS_OVA_MODULES immediately follows the private replay range. Version 1 carries the active feature bits, five bounded display durations and two visibility masks. The client decodes complete records on initial state, change and replay resynchronization. Legacy live records with no valid policy select presentation defaults. Server replay keyframes record a non-default policy in a separate validated slot. Delta frames inherit it. The player and inspector reject malformed replay records or an attempt to change policy between keyframes. Standard recordings omit the extension. Presentation switches never change stored match counters. Suppressing ranking prevents rated persistence while preserving session skill when balancing is enabled. Stock pool identities and data formats are retained. Nonstandard swap thresholds keep their own unranked rule identity.

Scoreboard and accuracy data are filtered at the server and rendered using the same column masks. These are presentation controls, not access controls on engine-level public playerstate. The state check still runs every 250 ms. A stable state refreshes every 750 ms, inside the two-second display timeout. The live clock uses the original deadline. Accuracy subscribers retain their separate update path. The rendering, input, local audio and HUD settings never come from this wire record.

## OVA map layouts and local HUD ownership

GAME loads fixed files under layouts at map initialization. Both VMs use
qcommon/ova_layout.h. The 16 configstrings following CS_OVA_MODULES hold
public, mode-filtered definitions. The normalized total including terminators
is bounded to 4096 bytes with a separate gamestate reserve. V1 uses typed
fields per event and restricted colours, resources, coordinates and times.
Live1, chat1 and arena1 carry bounded defaults in dedicated slots. Invalid
input selects local defaults. Slot changes invalidate cached data. The server
publishes match and round deadlines. The client renders a subinterval and
never prolongs the match. Native award cards and two-team boards remain
available via original. Local board, history and accuracy commands coexist.
The summary collapses unused rows and supports a full 8v8 roster.

The HUD editor owns personal layout values. Chat uses OVA Sans advances,
cached hanging indents and leading rounded to physical pixels. Board and
final use prepared name effects by default. Other v1 views opt in explicitly.
Unidentified archive records, chat and arena surfaces remain plain. Award
bars are rectangular. The teammate V uses mip filtering and the existing
marker-size cvar. The preferences menu exposes five steps without rewriting
existing profiles on load. The live replay bridge exposes clip type, epoch
and public display name to CGAME. The OVA replay file omits map layouts.
Neither the OQ wire protocol nor QL HUD handling depends on these slots.

The Race Top 8 cache primes route zero on activation and invalidates each
finished route after the archive accepts its update. A bounded queue merges
duplicate route requests and polls the existing asynchronous read interface
at most once per 50 ms. It retires each route on completion or after 40
pending polls. Later scoreboard requests can still retry. Map and ruleset
resets clear both rows and pending work. Only decoded records are displayed.

## Vulkan skylight continuity and first-person steel

The fullscreen vertex shader fades both solar apertures before the view cutoffs. The fragment stage uses the same ray aperture to share energy between direct sunlight and skylight. For indirect shafts each stratum samples a finite aperture, including openings inside a grating. Sub-white peak bloom responds more strongly to saturated emitters with no extra texture fetch.

The local weapon fallback derives brushed steel from existing albedo, metal and smoothness. A wide indirect reflection follows the dominant light, respects contact shadows and keeps dark machined returns reflective. The view-weapon flag still excludes active probes. No texture, mesh, profile, content cache or interface changes are needed.

## Registration, profile selection and fragment continuity

Keep graphics_profiles.def authoritative for the six presets. High uses ID 6, leaving Custom and existing slots in place. Balanced, High and Cinema enable r_legacyMaterials and r_legacyParticles in Vulkan. Both can be turned off in Custom. For opaque map colour with high picmip, reduce in linear light. Keep the atlas and lightmap path independent. Competitive and Visibility request picmip 5 and 3. OpenArena data works independently of any optional local import.

During registration legacy_surface.inc filters by shader, image path, opacity and image statistics. The existing relief bake supplies surface detail from bilateral depressions supported at two scales. Lighting ramps, chroma boundaries, isolated highlights and UV padding are unreliable height cues. Unknown surfaces use a rough dielectric response. Exposed metal requires a material hint and local confirmation. Model colours stay unchanged in the generated albedo. A high pigment contrast, transparency or an emission stage suppresses reconstruction. Eligible 16 to 1024 pixel inputs share a budget of 384 images and 40 MiB, with a 32 MiB world threshold and a separate combined relief cap. The private lm3 cache binds content, dimensions and material group to the algorithm version. Rebuild an invalid entry from authorized input. Fall back to ordinary rendering if the input or budget is unsuitable. The weapon-rims-v11 key scopes the local rocket vent UV correction. No original storage is modified.

OVA packs smoothness, metal fraction and occlusion. The fallback relief cache uses v6. Generated displacement requires tiled stone or concrete and a bounded fraction of supported valleys. An alpha value of 255 means no offset. Entity surfaces use normals without generated parallax. The weapon shader blends the ambient and brushed lobe according to exposed steel and suppresses the paint lobe there.

The local weapon preparation job uses mesh roles and a diffuse-derived coverage mask. Dark padding, strong pigments and bright uncorroborated lines cannot promote material to metal. The tool digest invalidates earlier bakes, including the former non-rocket reuse shortcut. Weapon jobs run in the existing process pool. Vulkan map registration still builds missing surface maps synchronously during loading. No file processing is added to drawing. Keep authored maps and the original image fallback.

The renderer uses the existing particle submission and depth test for near droplet meshes and layered mist, with a 128-detail budget per frame and a distance fallback. No second simulation or depth readback. gamecode/code/cgame/gib_pose.inc snapshots the interpolated legs, torso, head and velocity of living players. cg_gibTransition is sampled at local entity initialization. An eligible event consumes one pose, at most 150 ms old and 48 units away, on the same side of a teleport. Model bounds, axes and tag_weapon approximate the body regions. The displacement follows the side of the physical launch point projected onto the animated lateral axis. A short solid trace limits the visual displacement. Generation-checked slots hold at most 256 bindings. A smooth 96 ms envelope blends offset, relative drift, scale and a small vertex tint into the simulated transform. Collision ends the fragment adjustment. Invalidation, time reversal and slot reuse fall back to ordinary drawing. The render copy never updates physical trajectories, rotation, hit detection, event payloads or the death camera.

The software Doppler mixer advances aligned stereo frames. Leave the existing volume and output timing path intact.

### Vulkan visibility and surface continuity

The sky mask compares each depth sample to the clear value before filtering. The direct path uses fractional texel coverage. The skylight path integrates 24 staggered depth gathers over a triangular aperture. Adjacent fragments exchange only the scalar scattering estimate with a depth-dependent weight. The phase remains fixed across frames. The angular footprint grows with path length and receiver distance. The direct aperture and its complement share one off-screen fade. Only the scattering estimate changes. No temporal history, colour blur or additional pass is required.

The material path checks UV area relative to the squared footprint. Mirroring preserves the quality test. A collapsed chart cannot define tangent relief. The existing first-person metal lobe retains a bounded, skin-coloured ambient return on dark conductors with weak directional reflection. It uses the existing occlusion and material channels. No new texture, asset conversion, profile setting or network state is involved.

The shaft integrator smooths its residual transmission to zero at the same optical depth that stops the row loop. This avoids a contour whenever one more row would otherwise be evaluated. The rim uses four contiguous 2x2 depth footprints. The 32 direct samples span the projected aperture in a stationary order. They converge at the receiving pixel. No frame history is needed.

On prepared first-person materials a resolved metallic channel reduces the dependence of the finish classification on baked brightness. The chroma, smoothness and black rejection gates remain active. Both world lighting paths and the entity path scale relief with UV conditioning. Height offsets fade with the same factor as the normal perturbation before a chart collapses.

### Cinema lighting and display transfer

The Cinema transfer folds post-gamma overbright into exposure before applying the peak shoulder and gamma once. Scalar lightmaps guide an in-plane relief response bounded to 0.83 through 1.17 on eligible surfaces. Prepared weapon materials retain local grid light in the indirect lobe.

The existing material shader centres the broad first-person highlight on the dominant light. A bounded mip comparison only adjusts moderate dark dips on recognised steel. Colour discontinuities, deep cuts and black texels suppress the return. The reference supplies a scalar gain only. The cache format and imported files stay unchanged.

The scene shader reuses the four neighbouring depths for contact normals and interleaves two sets of four contact samples across each quad. The bilateral filter shares the linear sum before the occlusion cap. It runs in uniform control flow and drops neighbour contributions at depth discontinuities. The independent solar visibility estimate is unchanged. Haze extinction still applies when the far focus makes the additional colour filter redundant. These changes add no pass or new texture binding.

### Vulkan focus and receiver filtering

The far-focus gather grows a single disk continuously with the circle of confusion. The fractional outer sample enters with its own area weight. Existing near-field rejection, lens controls and the 32-sample limit stay in place. Unclassified reflection receivers use a rough dielectric fallback with a view-dependent lobe and a wider depth-tested footprint. Explicit material channels still take precedence.

Scalar lightmaps can consume a prepared surface normal using the existing world material pipeline. A zero displacement preserves the original UV. The parallax specialization bit is separate from the presence of the normal. Reflectance uses the lightmap gradient, smoothness and metal fraction. Missing directions reserve no descriptor. A lightmap-only debug draw bypasses the response.

## Projectile visuals and launcher input ownership

The effects panel, launcher and console share cg_rocketFlameSize and cg_rocketFlameOpacity (0–100, size 100 and opacity 50). Either zero suppresses the plume before submission. Both prediction and snapshot rendering attach it to the interpolated missile axis. Classic size and opacity 50 retain the native local exhaust where present. RF_OVA_SEPARATE_EXHAUST suppresses just the two duplicate exhaust surfaces when the client supplies its own. Neither motion nor impact logic uses this flag.

r_weaponEffects is the final Vulkan profile field. Competitive, Visibility and Normal select 0. Balanced, High and Cinema select 1. The previous 81-option prefix remains readable. Changing only a slider never changes the chosen profile. Explicit style overrides use the existing Custom slot. OpenGL, picmip and views without the required depth composite use the original path.

The Vulkan renderer queues up to 32 effects per eligible main view. The existing composite reads scene colour and depth. The instanced shader draws eight plume particles, twenty blast instances or 51 bolt segments and contact instances per submission. Time is derived from the replay clock. The auxiliary views and overflow retain ordinary draws. The scene depth comparison estimates contact lighting and never participates in hit detection.

SDL shows a blocking progress card while the updater, preparation, copy, import, directory or editor owns the launcher. The final event batch is discarded before controls become active. Window and installer lifecycle events still run. Hover queries are background work.

## 1.0.4 release scope

The existing renderer, material preparation, fragment simulation and sound mixer remain in place. A new material pipeline, GPU particle simulation and spatial audio redesign are deferred. A general layout language and independent server modules are also deferred. Map policies are read on full map load. Preserve ranking, archive and replay data across upgrades.

## Client archive names

Ship one full client archive per platform named PROJECT-vVERSION-PLATFORM-x64.zip (Windows) or PROJECT-vVERSION-PLATFORM-x64.tar.gz (Linux). Never append -Update, even with a shorter display label. Keep the internal Update role and legacy filename recognition. Run test_release.py and test_update_client.py before signing.

The launcher keeps modal editors separate from progress indication. Hints expire after four seconds. Startup allows a brief focus handoff, accepts a visible game window without stealing focus, bounds the hidden-window wait at six seconds and ignores activation input before the first frame except Escape. Match the UI, startup UI, cgame and qagame display versions to the signed client version. Preserve protocol and ruleset identifiers.

The graphics profile table supplies Vulkan Cinema with 4x MSAA with resolved depth. Sky shafts use four stable sampling phases across each pixel quad. Locally generated rocket tube normals are shared across the lower UV split after beveling. The v12 cache key only invalidates the affected weapon.


Check Vulkan Cinema with r_lodbias -3 and SSR 94 on Campgrounds and Overkill and Slimefac. Check both sides and the first-person view of the stock rocket. Keep the vent backing local, preserving animation and material groups. Verify saved server searches on restart and preserve personal profiles. Keep the modern fireball anchored to solid contact independently of billboard clearance. Clip visible lightning to the world without changing hits. Reflect only visible weapon sources within the spare light budget.

Check reflected bolts against the direct beam from both player perspectives. Reduce energy with reflected footprint, using area falloff for point sources. Keep opaque grenade SSR separate.

Keep the neutral title key and cool rim separate from preview lights. Check the running, turning and taunt frames on Keel in Cinema and Normal. After importing QL controls, verify mouse settings and binds survive an explicit graphics choice.

Competitive uses picmip 16 and automatic Vulkan lightmap smoothing. Verify the effective values on Campgrounds after a controls import. Preserve all other presets.

Check both rocket recesses against the adjacent barrel UVs. Apply Vulkan map chroma correction at final colour upload for cached and ordinary walls, excluding protected textures. Preserve texture alpha and separate model materials.

Diffuse sky shafts follow projected world up, with soft aperture attenuation. Vent liners sample the solid barrel chart away from dark atlas cuts. Keep Classic and Modern FX independent from Off, Classic and Modern lighting. Preserve existing overrides. New profiles use normal gibs and flame and explosion size 100. Check opacity at zero, half and full, wet drops and simultaneous weapons in first person and spectator views.

The Vulkan pass reuses up to six pairs of projected light slots for additive sources. Eight nearby lamp candidates retain priority. Visible beam lighting uses scene depth independently of the specular surface response. Off is 0, Classic 1 and Modern 2. The modern blood option uses the existing droplet pool with up to 16 close mesh submissions per client frame. Wet surfaces, collisions and sleeping fragments remain in their original systems.

The client marks modern missile smoke for the weapon batch. The fragment shader shapes each puff against scene depth. Classic sprites remain the fallback. Adhering fragments may shed timed drops through the existing pool.

The fire trail pool skips idle frames, rearming on the first new trajectory. Identical packed emitter endpoints skip segment projection. Squared-distance rejection retains the same light and reflection radii.
