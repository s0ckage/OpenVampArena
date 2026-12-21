# Building the clean rebuild

The engine and gamecode builds produce development artifacts in a fresh output directory. The package fixtures use separate installation and profile directories.

- Windows x64 engine and renderers require Visual Studio 2022 C++ Build Tools, toolset v143, and Windows SDK 10.0.26100.0. From PowerShell 7 at the repository root, build the 0.9.8.3 Windows test client with `tools/ova/build_windows.ps1 -OutputDirectory ../build/windows -NetcodeProfile 100/100`. This selects the same 10 ms simulation step as the 0.9.8.3 dedicated server.
- Windows GAME, CGAME and UI use GNU Make and the MinGW GCC host tools in MSYS2. From an MSYS2 MinGW shell, run `make -C gamecode -j4 BUILD_DIR=../../build/gamecode-windows`. The build emits `vm/qagame.qvm`, `vm/cgame.qvm` and `vm/ui.qvm` under the chosen output.
- A Windows client-only startup update can ship the rebuilt UI as loose `openvamparena/vm/ova_startup.qvm`. Copy it from the `vm/ui.qvm` build output and keep the deployed gamecode PK3 byte-identical. The client loads the separate UI while disconnected and the server-matched UI on a Pure join.
- Linux x64 uses GCC, GNU Make, SDL2 headers and libcurl headers. Run `bash tools/ova/build_linux.sh ../build/linux` on a native Linux x64 environment. If libcurl headers are provided by a separate SDK, set `OVA_CURL_INCLUDE` to the directory containing `curl/curl.h`.
- The QVM host tools and game modules are under `gamecode/`. Client and dedicated use the same QVM build.
- For an isolated compatibility check, run `tools/ova/check_reference_game.py` with the dedicated binary, the private reference package and a fresh QA output directory. Run `tools/ova/check_reference_client.py` with the matching binary directory, the staged reference data and the selected renderers.

The engine starts from ec-/Quake3e commit `96a2e53075070f9afe077f3c106c9aac418e0cbb`. Upstream licenses and the gamecode notices are included in their respective source trees. Release data and independently qualified packages have their own provenance.


## Linux package launchers

The Linux build stages executable play.sh and run-server.sh alongside bin.
Include the launcher for each role at the root of its package and record
its executable mode and SHA-256 in the release manifest.

Use play.sh for the client. Run the Dedicated through run-server.sh from
any working directory. It defaults the game base path to the directory
that contains the launcher. Pass the instance profile and other engine
arguments directly. An explicit fs_basepath still overrides the default.

```sh
./run-server.sh +set dedicated 1 +set net_ip 127.0.0.1 \
    +set fs_homepath "$PWD/owner-classic" +set sv_pure 1 \
    +set g_gametype 8 +set g_gameplayProfile QL_VANILLA +map oacmpdm1
```

Stage `tools/ova/dedicated_default.cfg` at `openvamparena/default.cfg`
and include its hash in both Dedicated manifests. This file lets the engine
initialize its search paths before starting a server with the supplied instance
configuration.

When staging a Dedicated directory from a client archive, copy the three files from
`gamecode/assets/geoip/` into `openvamparena/geoip/` in the server release.
Check the installed table against `outputSha256` in `SOURCE.json`. The join
announcement reads this table on the server. A missing table is cached until
the game VM reloads. After deployment, verify the country in an external
IPv4 client's join announcement.

## Network profile

The v0.9.8.2 build uses the defaults registered by pinned Quake3e
commit 96a2e53075070f9afe077f3c106c9aac418e0cbb. The simulation target is
20 Hz. The client requests 40 snapshots/s and 25,000 bytes/s, uses a
125 packets/s ceiling and one packet of command redundancy. Server rate
limits default to zero. The server caps snapshot requests at its tick
rate and rate choking can lower actual delivery further.

Simulation ticks still come from the server build profile.
The Windows -NetcodeProfile argument and Linux OVA_NETCODE_PROFILE
variable retain the explicit QA alternatives. Build Dedicated and
client with the same profile for each test. In-process loopback follows
the simulation tick without the UDP bandwidth limit.

Ordinary client configuration and import retain explicit network
preferences. Older builds locked these CVARs and omitted the locked
settings from export. The LAN rate and packet bypass defaults follow
Quake3e. The OVA rules retain delta snapshots, normal prediction,
zero time nudge, the 200 ms attack rewind bound, true ping reporting
and player smoothing.

`!playerconfig` prints private measurements for up to 30 completed
one-second buckets in the current gamestate. The quality line reports
a current snapshot gap over 100 ms, or after 30 completed seconds reports
observed long snapshot gaps and downstream sequence gaps. The sequence
counter can include reordering and is not a transport loss diagnosis.
The time-control section reports the signed mean of newest accepted
snapshot time minus the client clock, the share of sampled frames at
or after that snapshot and the largest positive clock lead. These
measurements use the same completed live window. They describe the
client clock, separate from per-entity extrapolation and physical
display latency. The diagnostics leave the current TimeNudge unchanged.

The current Windows 26-client comparison measured 24/132 player
gaps over 100 ms in mixed/stress conditions at 100/100, versus 40/163
at 40/40 and 26/163 at 125/125. Stress downstream was 11.59 Mbit/s at
100/100 and 13.53 Mbit/s at 125/125. A follow-up compared 100/50 and
100/100 at the same 100 Hz simulation rate. The 100/100 build recorded
25 versus 31 player gaps over 100 ms in mixed conditions and 104
versus 175 in stress. Stress downstream rose from 10.11 to 12.62 Mbit/s.
The rate, command redundancy and time-nudge values were fixed across
these runs. GAME retains a 200 ms rewind policy
and 260 ms of nominal position history at 100 Hz. Competitive rockets use the same launch lead in prediction and on the server.
Collision checks follow the simulation tick. Weapon, movement, separate-host WAN and full rated
match qualification are required before production rollout.

## Engine frame trace

For a diagnostic run, start the engine with +set developer 1. The frameTrace command takes a sample count from 1 to 60000. Add cpu after the sample count to disable GPU queries for an overhead comparison. It records from the next full engine frame. After the capture completes, run frameTrace save. Export after disconnecting or otherwise leaving the measured scene. The CSV is written to the active profile under openvamparena/qa. A dropped frame aborts an in-progress capture.
On a running server, `frameTrace 2800 commands` captures CPU frames and writes a second CSV beside the frame trace. It records network commands dispatched to GAME, including during socket waits. It records up to 262144 dispatches per capture and reports truncation. Export after the measured window. The command CSV contains the server's monotonic dispatch timestamp, the GAME call duration, client slot, packet sequence, wire command time, server simulation clock and the player-state command clock before and after the call. The first dispatch can precede the first complete frame in the paired frame CSV. A player clock advance indicates command processing by GAME; the wire command timestamp and the server simulation clock do not themselves measure one-way latency. To measure elapsed time from client command creation on Windows, align the process clocks from QPC metadata and join command times within each client's slot and gamestate.

The start and interval columns use microseconds at the boundary immediately after the frame limiter and before input polling. The first interval is zero. Work is elapsed time from that boundary to the end of the frame work. Client is elapsed time inside CL_Frame and is part of work. The focused column records the engine window state.

Phase marks are in microseconds relative to each frame start. The poll marks enclose the first and last SDL or native Windows event-pump calls in that frame. Poll calls and queued mouse events are counted separately. The usercmd mark records command creation and usercmd_server_ms records the command's server time.
The cmd_packet columns record the time immediately before transmission
or queuing, its sequence, newest command timestamp, encoded command
count and message bytes before netchan headers. Frames without a
command message have -1 for its time, sequence and server timestamp.
These columns measure command preparation and submission on the client.
The event-loop marks bracket the first event dispatch in the engine
frame. Server-frame marks surround the server update. Server-send
marks bracket snapshot construction, serialization and submission
inside that update. The existing tick timings measure GAME and replay
capture. Unreached marks are exported as -1.

OpenGL records the platform buffer-swap call. Vulkan also records the existing fence wait, image acquisition and queue submission. GPU spans are measured in nanoseconds with hardware timestamp pairs. OpenGL reads available queries from a bounded ring. Vulkan reads results on reuse of a completed command-buffer slot. Allow several rendered frames to drain pending queries before export. A value of -1 denotes an unavailable mark or result.

Vulkan exports `gpu_vk_scene_ns`, `gpu_vk_scene_copy_ns`, `gpu_vk_bloom_ns` and `gpu_vk_output_ns`. These spans measure graphics queue progress across the combined scene-effects draw, its attachment copy and transitions, the bloom chain, and the final offscreen-to-display draw. Queue dependencies can contribute to the elapsed times. For a cost estimate of one effect in the combined scene shader, replay an identical view with the effect on and off. An unused phase is reported as -1. Capture-only color correction is included in the frame span. The query read uses Vulkan's per-query availability values. [Vulkan query rules](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetQueryPoolResults.html)

GL2 additionally marks the span from the first backend command batch through the last backend command batch, including swap. Dedicated and listen servers report the number of ticks per engine frame, their total elapsed time and the longest tick. A tick covers GAME_RUN_FRAME and replay capture. Zero ticks means the engine frame did not execute the simulation.

On Windows the CSV includes the QPC epoch tick and its frequency. For
a frame-relative phase in microseconds, add `host_us` and that phase,
multiply by `qpc_frequency_hz / 1000000`, and add `qpc_epoch_ticks`.
This aligns CPU phases to an external QPC trace at microsecond resolution.
Both QPC columns are -1 on other platforms or when QPC is unavailable.
On Linux `host_us` uses CLOCK_MONOTONIC when available. An aligned swap
or present call still measures the client call, with display timing
supplied by the external trace.

The CPU markers share the engine clock. The renderer backend marks span the first to the last executed command list in the frame, including any swap or Present call inside that span on GL1, GL2 and Vulkan. Start Vulkan with +set r_frameTraceCalibrate 1 to request optional device-to-host clock calibration. On supported Windows and Linux drivers this maps GPU start and end to the engine frame clock and exports the driver's calibration deviation and sample age. The trace keeps the calibration call timings and all frame outliers. GPU spans remain available on a supported device without calibration. Displayed-frame timing and physical input-to-display latency require separate evidence. The renderer DLLs and the client must be rebuilt together after changes to REF_API_VERSION.

For OpenGL 1 and 2 scoreboard diagnostics, set r_frameTraceScoreboard to 1 before
starting a normal GPU-enabled frameTrace. The additional
gpu_scoreboard_portraits_ns column measures one contiguous block of
scoreboard portrait render commands, including its depth setup.
It uses GPU timestamps from the same query ring as gpu_ns. Compare with
r_frameTraceScoreboard 0 to check measurement overhead. A value of -1
means the frame has no valid measured portrait span. Mode 2 also exports
gpu_pre_portrait_2d_ns, from the first 2D draw after the preceding 3D
view or post-process pass to the submission boundary before the scoreboard
portraits. This includes any other HUD artwork in that command range.
Both GPU spans can include idle time between submissions.

Mode 3 adds GPU spans for a single primary mono view. GL1 exports the
main world view and, when enabled, framebuffer post-processing before swap.
GL2 exports depth, world, scene post-processing, final 2D and swap blit spans.
The depth span includes depth setup and any resolve or depth-based filters.
The world span covers the color draw and its sun, stencil and flare work.
The post span covers the scene post-processing command, including any
multisample color resolve. The final 2D span starts at the first picture
after the last 3D view or scene post-process command and ends after the
last HUD batch is flushed. The swap blit span covers an offscreen-to-window
copy made during swap preparation when the scene was not already presented
by post-processing. Portal, shadow and cubemap views have separate work. A value of -1 means the pass
was absent or a single unambiguous span could not be measured.


## Private HQ model preparation

For Steam App 282440 players, prepare HQ geometry directly from the local Steam
installation. Run the tools with the client closed. The HQ generator refines
the stock MD3 surfaces offline and preserves the frame and tag tables. Its
cache is reusable when the local archive, roster and generator are unchanged.

~~~text
python tools/ova/prepare_local_ql_hq.py "<local Steam App 282440>" "<fs_homepath>"
~~~

This command manages the private hq-models-v1.pk3 cache. The separate Taunt
2.0 exporter below builds the corresponding HQ torso for the four live
gestures inside the private taunts-v1.pk3 cache. Neither cache belongs in a
release package.

Run the existing MD3 preparation tool against the stock installation used by the client. OpenArena is the default provider. To use a local Steam App 282440 installation, point the first argument at its installation directory and select its provider.

```text
python tools/ova/prepare_hq_models.py "<local Steam App 282440>" "<fs_homepath>/cache/ova/ql/hq-models-v1.pk3" --provider quake-live --players "<owner HQ player PK3>" --weapons "<owner HQ weapon PK3>"
```

Keel's local exporter binds the free arm to connected armour segments.
The v3 taunt manifest stores four live clip ranges. Its upper companion
appends the same ranges baked from the original gauntlet stance.
CGAME selects the appropriate range for the current weapon. Movement
continues to animate the stock legs during all four gestures.


Create the cache directory before running the tool. The Steam App 282440 provider reads stock models directly from the local Steam baseq3/pak00.pk3. At renderer startup it accepts HQ cache entries only when their stock CRC and size match the mounted models. The renderer also checks animation frame counts and tag tables when it registers each companion. Use r_lodbias -3 to select HQ. To regenerate the cache, produce a new file and replace the installed cache while the client is closed. Keep the cache out of release packages, HTTP downloads and replay storage.

### OpenArena player materials

Add the OpenArena player material PK3 to the client and Dedicated staging
roots. Keep it in `openvamparena/` so the existing shader loader resolves
the corrected scripts before the base OpenArena copies. Use the same
generated file on both sides for Pure.

~~~text
python tools/ova/prepare_oa_materials.py "<staging root>/baseoa/pak6-patch088.pk3" "<staging root>/openvamparena/zzz_ova_oa_player_materials.pk3"
~~~

This offline step repairs two Angelyss references to the bundled hair
environment map and removes four Beret detail stages whose specular maps
are absent. Beret's original diffuse textures remain in use. The PK3 records
the input archive and the original and patched shader hashes. Include the
PK3 and its OpenArena provenance in the approved content manifest.

### OpenArena player HQ staging

Build the OpenArena LOD companions from the staged free roster with its
existing Taunt 2.0 packs. Supply the verified Angelyss and Neko gait atlases
from the integrated-body export described below.

~~~text
python tools/ova/prepare_oa_hq.py "<OA staging root>" "<new OA HQ output.pk3>" --gait-atlas "<gait build directory>"
~~~

The gait directory contains gait-angelyss-final and gait-neko-final, each
with its export verification.json. The output records the stock archive
and MD3 hashes for each refined part. Angelyss and Neko keep their
attachment-only upper model and carry the visible body and gesture atlas
in the lower part. The stock MD3s and gesture packs are still required.
Copy the HQ PK3 into the same Pure staging tree on client and server.

CGAME uses the normal lower-model animation and tag_torso for split
models throughout each gesture. Generate the upper-body gesture pack
before rebuilding the OA HQ PK3.


### Missing OpenArena player LODs

Build reduced detail levels for the free roster after generating the upper
taunts and OVAT gait atlases.

~~~text
python tools/ova/prepare_player_lods.py "<OA staging root>" "<new zzz_ova_player_reduced_lods.pk3>"
~~~

Stage the PK3 alongside the original model and gesture packs on both client
and server for Pure. The generator retains stock animation frames, tags,
UVs and normals in the reduced meshes. The renderer uses these assets to
fill missing levels below the highest original detail. The default
r_lodbias -2 uses the original geometry, and -3 selects HQ when available.
The video menu reloads the renderer when entering or leaving the reduced
detail range. Use vid_restart after changing that range through the console.

## Local Steam App 282440 presentation

The standard build leaves Steam App 282440 disabled. This release has no Steam
entitlement provider. Installation records, local files and caches cannot
grant access. For a private Owner Test build only, pass
`-OwnerTest` to `build_windows.ps1` or set `OVA_QL_OWNER_TEST=1` when calling
`build_linux.sh`. The menu labels this mode as Steam entitlement unverified.

On a fresh profile, pick OpenArena or Steam App 282440 in the launcher. You can
change the choice in Settings > Game > General > Asset Provider. The private
build looks for a local Steam installation for app 282440. For another Steam library, launch
with `+set fs_qlPath "<Steam App 282440 installation directory>"`.
OpenArena is the default and the fallback if preparation fails.

Preparation runs in a separate Python process before a match or replay
starts. The menu displays the actual work stage and completed asset count.
A valid cache is checked and reused silently at startup. If a previously
selected Steam App 282440 cache is missing, incomplete or out of date, the launcher
offers setup again and OpenArena remains available.
On Windows the cache is under `%LOCALAPPDATA%\OpenVampArena\Cache\QuakeLive`.
On Linux it is under `$XDG_CACHE_HOME/openvamparena/quake-live`, with
`$HOME/.cache/openvamparena/quake-live` as the default. The progress file and
diagnostic `preparation.log` live alongside the private PK3s.

Cache format 2 tracks model and weapon inputs, the hashes of the generators
and choreography used, and SHA-256 for each generated member. Unchanged
entries are reused. An interrupted job can reuse completed, validated entries.
Compatible local weapon companions are retained. Missing optional torso
LODs or corrupted individual source models use the existing fallbacks.
The stock files and private cache must stay out of distributed packages,
Pure downloads and replays.

Linux uses `/usr/bin/python3`. Windows checks for
`tools/ova/python/python.exe` next to the client. When packaging a private
Windows Owner Test, pass `-QLPythonRuntime` with the extracted `tools`
directory of the official x64 CPython NuGet package to `build_windows.ps1`.
This bundles the isolated runtime and its license.
For a trusted local
Python 3.11+ executable, launch with `+set fs_qlPython "<absolute path>"`.
The client continues with OpenArena if the worker or interpreter is unavailable.

The client reads supported presentation entries in place from baseq3/pak00.pk3.
The archive must contain the animation table and three primary model parts
for at least one character. Missing parts of other characters or individual
weapons use their normal OpenArena fallbacks.

The standalone player list contains 17 OpenArena selections. Enabling the
local extension appends the available Steam App 282440 selections, including
distinct entries for names shared by both games. The menu records QL
selections as ql-<character>/<skin> in the existing model field. Older
unqualified names shared by both libraries resolve to OpenArena. Older
QL-only character names resolve to QL when the extension is active.
With the extension off, Keel and Tank Jr. use OpenArena's SMarine.
Shared names use their OA counterpart. Other QL names use the OA
default. The network and authoritative animation identifiers are unchanged.

Player geometry, skin definitions, animations, materials and voices use a
provider-specific path when they are registered. The runtime reads local
geometry and sounds directly. Texture and shader names from models and
skins pass through the provider-specific material lookup. Existing private
HQ and Taunt 2.0 cache bindings continue to refer to the local stock file.

The renderer indexes local player shader definitions from models_players.shader
and resolves their image stages through the private ova/ql/materials namespace.
GL1, GL2 and Vulkan share the local material index and use their existing shader parsers. Unsupported
definitions or missing textures fall back to the ordinary OVA shader and
image lookup. Local definitions use player surface and image-stage commands.
The mount stays outside the ordinary map shader index, Pure package list
and server downloads. The Dedicated build has no local QL provider.
Optional QL map support and full material parity require additional qualification.

The release verifier checks approved package contents and provenance,
reads nested PK3s and rejects private-cache member bindings. Before release,
build the SHA-256 exclusion list locally from the installed Steam App 282440 PK3s
and all private HQ and taunt caches used for authoring. For example

~~~text
python tools/ova/hash_private_ql_content.py "<Steam App 282440 installation>" "<private output>/ql-excluded.txt" --private-cache "<private profile>/cache/ova/ql/taunts-v1.pk3"
python tools/ova/verify_release.py "<returned release archive>" "<approved manifest>" "<original SHA-256>" --excluded-sha256 "<private output>/ql-excluded.txt" --ql-stock-sha256 "<private output>/ql-stock.txt" --report "<new verification receipt>"
~~~

Repeat the cache argument for each local cache. Include the HQ cache if
generated. The matching hashes detect original and known generated
content even when renamed or repacked. The approved manifest and
provenance records establish which files can be distributed. Keep the
local source archives and all derived QL files outside release staging.
The local exporter reads the TORSO_STAND frame from each installed
animation.cfg and learns the stable attachment order from that MD3.
The source carries neutral authored angle and timing keys, model
compatibility hashes and procedural weighting parameters. The runtime
and the released tools need no precomputed QL tags or animation frames.
Record the origin of the angle keys and verify the remaining procedural
calibration and local-use rights before enabling QL in a public build.

## Offline Taunt 2.0 companions

Export four authored upper-body clips at the stock mesh topology. Run the
following command for the base upper model in a staging directory.

```text
python tools/ova/prepare_taunt_model.py upper.md3 upper_taunt.md3 --compact --offensive offensive.md3 --defensive defensive.md3 --dance dance.md3 --mockery mockery.md3 --frame-msec 50 50 50 50 --manifest upper_taunt.cfg
```

Compact exports contain the four authored clips. The renderer uses the
stock torso for ordinary animation and the companion for Taunt 2.0.
The runtime also reads older appended-frame companions.

The interval values in the example are in milliseconds. Use the authored
interval for each clip. Repeat the export for any supported stock LOD
and name the companion `upper_taunt_1.md3` or `upper_taunt_2.md3`.
Every LOD needs the same frame ranges and tag order. The base companion
and manifest sit beside the resolved stock upper model. The original
stock asset remains the default model.

CGAME registers valid companions during model registration. The replay
decoder can read torso indices 37 through 40. A missing or incompatible model
uses the stock stance. Live admission and distribution of the authored
roster require their own integration and qualification. Keep all original
and derived Steam App 282440 model data in the approved private local provider.

Taunt 2.0 live sessions use `sv_ovaTaunts 1` and `sv_pure 1` with
the matched OVA client and QVM package. A new map load applies the
setting. Vamp and Classic can advertise the `baseoa-1-taunt2` game
version. An older CGAME will reject that session during initialization.
Bind `ova_standardtaunt` for Standard and `taunt2` for Offensive.
Earlier animation IDs remain readable in
recordings. Compact four-gesture manifests use version 2 for one stance
and version 3 for a second gauntlet stance. Legacy three-gesture versions 4
and 5 show Defensive for the Mockery ID. The server accepts a single pulse from the usercmd
and selects the torso state. The lower five bits of the weapon byte
still carry weapon selection. The matched VM package and prepared
model clips are distinct requirements. A client missing a model clip
uses the stock pose.
Dance runs for two 2-second torso cycles in taunt2. GAME and CGAME
derive the same start from the existing torso timer and snapshot fields.
The normal leg animation still follows locomotion. The current client
also accepts legacy taunt1 sessions and plays their original single
cycle, including when reading existing recordings.

A versioned Taunt 2.0 player snapshot carries the clip start in the
existing player entity timestamp. CGAME uses this time for live
spectators and replay seeks. Playerstate supplies the same phase through
the existing command time and torso timer. Earlier recordings without
the timestamp use the previous transition-based playback.

## Merman Taunt 2.0 source

The Merman choreography and torso weights are editable in
`tools/ova/author_merman_taunts.py`. Export against the pinned OpenArena
`pak2-players.pk3` into a new staging package.

```text
python tools/ova/author_merman_taunts.py pak2-players.pk3 zzz_ova_merman_taunts.pk3
```

The package contains the three stock-LOD companions, shared frame ranges,
input and output hashes, and the original Merman COPYING notice. Stage it
in the local Pure client and Dedicated installations for the clip tests.

## Penguin Taunt 2.0 source

Penguin has independent flipper choreography and pose weights. It uses the
same offline exporter and the single upper LOD from the pinned OA package.

~~~text
python tools/ova/author_penguin_taunts.py pak2-players.pk3 zzz_ova_penguin_taunts.pk3
~~~

Keep the generated QA archive in the matching test fixture until it
completes the release asset manifest and roster qualification.

## Skelebot Taunt 2.0 source

The Skelebot recipe provides independently keyed mechanical gestures for
the torso and arm surfaces, with the original head and weapon tag order.

~~~text
python tools/ova/author_skelebot_taunts.py pak2-players.pk3 zzz_ova_skelebot_taunts.pk3
~~~

The package is for local roster QA pending the release asset checks.

## Assassin Taunt 2.0 source

Export the four Assassin clips against the pinned OA archive. The source
keys describe the feint and sweep, guard, shoulder-roll dance and mockery.

~~~text
python tools/ova/author_assassin_taunts.py pak2-players.pk3 zzz_ova_assassin_taunts.pk3
~~~

## Local Steam App 282440 Taunt 2.0

Run the authoring tool with the game closed. It reads the stock torso LODs
for all 26 supported characters in the local Steam App 282440 installation.
Biker and Santa share choreography and torso geometry. Major and Sarge
each share their OpenArena choreography with a pose adapted to the Quake
Live mesh. James retains his primary flag attachment, and Janet retains
hers on all three LODs. The tool writes four clips per character to the
OVA profile's private cache. An unchanged source archive, generator and
choreography reuse the validated cache. Changed inputs trigger a new
export and preserve the previous cache by its SHA-256.
Repeat `--model` to select individual models.

The private taunt cache contains upper-body animations with matching timing
tables and LOD companions. Its input fingerprint includes the source
archive and the exporter code. An exporter change regenerates the cache
on the next preparation. The previous cache remains available by hash.


~~~text
python tools/ova/author_ql_taunts.py "<local Steam App 282440>" "<fs_homepath>"
~~~

The private taunt cache fills missing low-detail Bones meshes from the installed
Bones LOD 1, including the taunt torso. The renderer loads them when model
detail can select the missing tier. The original game files remain read-only.

Select Steam App 282440 in the private test build. The client loads the prepared
taunts-v1.pk3 from the platform cache and checks source sizes and CRCs against
the mounted installation. A missing or incompatible clip uses stock
animation. The server sends the same authoritative taunt and phase to
every client. Keep this cache in the user's local profile, outside all
release, HTTP, Dedicated and replay data.

### OpenArena Gargoyle taunts

Export all three stock torso LODs using the pinned OA package.

```bash
python tools/ova/author_gargoyle_taunts.py pak2-players.pk3 zzz_ova_gargoyle_taunts.pk3
```

### OpenArena Beret taunts

Use Blender 3.6.23 with `19-3f-anim.blend` from the
[OpenArena Beret source directory](https://openarena.ws/svn/source/assets/models/beret/).
The exporter checks the rig and stock PK3 hashes. Its Dance uses the
original upper-body skin weights. The stock legs continue their current
locomotion animation.

```bash
blender --background --factory-startup --disable-autoexec 19-3f-anim.blend --python-exit-code 1 --python tools/ova/author_beret_taunts.py -- pak2-players.pk3 zzz_ova_beret_taunts.pk3
```

### OpenArena Kyonshi taunts

Export the four Kyonshi gestures at all three original torso LODs.

~~~text
python tools/ova/author_kyonshi_taunts.py pak2-players.pk3 zzz_ova_kyonshi_taunts.pk3
~~~

### OpenArena Liz taunts

Export the four Liz gestures for the original torso model.

```sh
python tools/ova/author_liz_taunts.py pak2-players.pk3 zzz_ova_liz_taunts.pk3
```

The pinned player package supplies one Liz torso LOD. The companion keeps
the original head and weapon tag order and retains the standard gesture
in the stock model.

### OpenArena Major taunts

Export the four Major torso animations from the pinned OpenArena player
package. The package supplies one original torso LOD.

~~~sh
python tools/ova/author_major_taunts.py pak2-players.pk3 zzz_ova_major_taunts.pk3
~~~


### OpenArena Sergei taunts

Export the four Sergei torso animations across all three stock LODs.
Each companion retains the stock tag order for its own LOD.

~~~sh
python tools/ova/author_sergei_taunts.py pak2-players.pk3 zzz_ova_sergei_taunts.pk3
~~~


Use the [release archive verification procedure](release-verification.md) on returned client, Dedicated, map and source archives.

Tony has four authored clips for the single original torso LOD. Its empty
vest surface is preserved for stock skin compatibility.

```sh
python tools/ova/author_tony_taunts.py pak2-players.pk3 zzz_ova_tony_taunts.pk3
```

The OpenArena character Grism uses the engine model directory `sarge`.
The exporter needs the original OpenArena rig `reanimate6.blend` and pinned
`pak0.pk3`. It bakes the same four torso clips for both stock weapon stances. Rebuild
the OA HQ PK3 after staging the new companion.

```sh
blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python tools/ova/author_sarge_taunts.py -- reanimate6.blend pak0.pk3 zzz_ova_sarge_taunts.pk3
```

Ayumi uses the single original torso LOD from the pinned
`pak2-players-mature.pk3` and retains the stock animation configuration.
Dance uses the free arm, wrist, head and chest to pose and turn through
a voguing-inspired loop. The weighted arm chain preserves segment
lengths, with a separate wrist rotation for the free hand. Stock locomotion
animates the legs independently, including idle hovering. Stage the new
gesture pack before rebuilding the OpenArena HQ pack.

```sh
blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python tools/ova/author_ayumi_taunts.py -- pak2-players-mature.pk3 zzz_ova_ayumi_taunts.pk3
```

Arachna uses all three stock torso LODs from `pak2-players-mature.pk3`.
Its lower-detail LODs retain their original weapon-only tags. Attachments
continue to use the primary LOD.

```sh
python tools/ova/author_arachna_taunts.py pak2-players-mature.pk3 zzz_ova_arachna_taunts.pk3
```

For each new or revised gesture, record an online reference showing real
human movement before posing the rig. Compare the shoulder, torso, elbow
and head through the preparation, hold and release. Use the reference to
guide the character's movement, then review the exported animation in-game.
Choose the strongest existing takes for each character. For adult female
characters, use confident, flirtatious dance references. Cheeky or vulgar
gestures are an option where they fit the choreography.

### Weighted SMarine bake

Obtain `space maween9.blend` from the [OpenArena source directory](https://openarena.ws/svn/source/assets/models/spacemrn/).
Run Blender 3.6.23 with the pinned OpenArena `pak6-patch085.pk3` and
a new output path.

```sh
blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python tools/ova/author_smarine_taunts.py -- "space maween9.blend" pak6-patch085.pk3 zzz_ova_smarine_taunts.pk3
```

The exporter reuses the rig weights through the released MD3 UVs. The
free arm follows an authored wrist path and elbow direction with fixed
arm lengths. The bake corrects joint stretch offline and writes 45
upper-body samples per gesture with a 50 ms interval. Each clip ends in
its original starting pose. The receipt records the stock and rig hashes,
the canonical weight hash and each clip's geometry hash. Put the companion
into the OA staging tree before running prepare_oa_hq.py.

### Integrated OpenArena rigs

Angelyss and Neko carry the visible arms and torso on the same MD3 mesh as
the legs. To inspect new gestures against the original weighted rigs, use
Blender 3.6.23 in background mode. Obtain the files named below from the
[Angelyss source directory](https://openarena.ws/svn/source/assets/models/angelyss/)
and the [Neko source directory](https://openarena.ws/svn/source/assets/models/neko/).
The script pins their SHA-256 digests and the approved OpenArena 0.8.8
asset package.

    blender --background --factory-startup --disable-autoexec --threads 3 --python-exit-code 1 --python tools/ova/author_oa_integrated_taunts.py -- angelyss angelyss-088-reanim.blend pak6-patch088.pk3 out-angelyss
    blender --background --factory-startup --disable-autoexec --threads 3 --python-exit-code 1 --python tools/ova/author_oa_integrated_taunts.py -- neko Neko.blend pak6-patch088.pk3 out-neko

Each output includes Offensive, Defensive, Dance and Mockery on one idle,
running and crouched stock pose, plus a geometry and attachment receipt.
The offline exporter retains the source UVs, material order and topology,
and checks that the gestures preserve the stock ankle and foot positions.
Both of Angelyss's lower stock LODs receive the same gesture motion through
the corresponding primary mesh surfaces. The LOD exports retain their own
topology and return to their exact stock poses. Neko has one stock body LOD.
Neko Dance uses a slow twist and a free-paw sweep. It uses the original
wrist weights to bind hands and shared cuff points, then transforms the
stock MD3 positions rigidly at the wrists. This keeps the finger shapes
from stretching in legacy poses. Ankle vertices retain their stock
positions during the standing weight transfer. The export also corrects
strain across the clavicle and upper-arm transition along connected mesh
edges. The correction preserves welded seams and rejects corrections that
turn or collapse a previously valid triangle.
Gameplay use still requires composition with continuously animated
locomotion and the normal snapshot and replay checks.

Use the same command with `--gait-atlas` after the output directory to bake
every stock leg animation frame, including transition sources for animations
that cancel taunts. The exporter writes four 24-frame MD3s per stock frame
and body LOD, plus a receipt that maps the original animation ranges to
the resulting samples. Each clip uses 90 ms per frame. The first and last
geometry and attachment transforms match the corresponding stock frames.
These files are offline inputs for runtime interpolation of both phases.

Angelyss Dance adds a planted weight transfer on the LEGS_IDLE frames.
The pelvis controller leaves the stock ankle IK targets attached to the gait.
The exporter keeps the weighted support vertices at the shipped positions.
The gesture eases toward the stock pose in crouch, jump, land and swim
transition frames. The other gestures use the same stock bindings and timing.


### Lossless integrated-body companions

Run the packer for each stock lower-body LOD with the original lower MD3
and the output from the gait-atlas bake. The basename and suffix match
the stock LOD. For example:

    python tools/ova/prepare_integrated_taunts.py lower.md3 out-angelyss lower.ovat
    python tools/ova/prepare_integrated_taunts.py lower_1.md3 out-angelyss lower_1.ovat --lod 1

The OVAT format stores a 64-byte little-endian header, a vertex count
per stock surface and a sorted index of gesture blocks per source frame.
The exporter writes version 1 with four blocks. Renderers still load
three-block version 2 companions and use their Defensive block for Mockery.
Each index entry contains the stock frame, gesture, absolute offset and
compressed byte count. The header binds to the exact stock MD3 through file
size and a content fingerprint. Pure asset validation still applies.

Each raw DEFLATE block contains the inner gesture samples for one stock frame
and gesture. It carries tag transforms and per-surface MD3 coordinate
deltas and packed normal differences. The two neutral samples come directly
from stock. The renderer decoder bounds both input and output, and the pose
interpolator preserves independent stock and gesture fractions. The largest
current block expands to 338,448 bytes.
The game supplies the authoritative gesture start time and the current pair
of locomotion frames. The client keeps compressed assets within a 160 MiB
budget and uses 32 decoded slots of 512 KiB each, with up to eight requests
in flight. Cache misses fall back to the stock pose until the worker has
both frames. Registration and shutdown stay on the renderer lifecycle.
For the two integrated-body characters, active taunts use the matching
stock or HQ LOD. Representative 8v8 profiling remains open.
