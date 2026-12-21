# Watching a server replay

## Recording a local demo

Use `record <name>` during play and `stoprecord` to save a demo on your own computer under `openvamparena/demos` in the active profile (`fs_homepath`). Select **Local Demo** under **Auto Recording** to record matches automatically, or **Local Demo + Replay** to also request the full server replay. The local demo does not require the server replay service. Existing profiles set to **Full Replay Download** can select **Local Demo + Replay** to enable both.

## Playing a server replay

Put a completed `.ovareplay` in the active OpenVampArena profile's `openvamparena/replays` directory and select it under **Settings > Game > General > Replays**. The console command `replay <filename>` opens the same local file. The recording requires the matching map checksum and a client with the matching CGAME module. Legacy `.dm_71` and supported older demo files remain in the same menu.

| Control | Action |
| --- | --- |
| F6 | Pause or resume |
| F7 / F8 | Follow the previous or next recorded player |
| F9 | Toggle free camera. Use the usual movement keys and mouse. |
| F10 | Show or hide the timeline cursor. Click the timeline to jump. |
| Page Up / Page Down | Jump forward or backward ten seconds |
| Home / End | Jump to the start or end |
| Scoreboard binding | Show the recorded player scores |

The console also accepts `replay seek <seconds>`, `replay follow <slot>`, `replay speed <factor>` and `replay status`. Replay speed ranges from 0.25 to 4. Playback stays open at the end for further inspection.

Previous, next and direct follow select players from the current timeline position.
A reconnect becomes selectable on the first snapshot that contains it.

The native client builds a bounded index of the recording's keyframes and decodes snapshots into the standard CGAME snapshot path. Seeking clears transient effects and reconstructs state from the nearest preceding keyframe. A replay displays public game configuration, with no server command text from the file. When the renderer approaches the hunk memory limit, it reuses loaded models where possible to preserve playback. Snapshot capacity still applies in unusually dense scenes.

With replay publishing enabled, the OVAStats collector makes completed
recordings available from the server's configured HTTPS replay directory.
The download tool reads the completed match details, verifies the size
and SHA-256, and puts the file in the replay browser's directory.

~~~text
python -B services/ovastats/download_replay.py --stats https://stats.example.org --media https://media.example.org/replays --server vamp --match 42 --profile "<fs_homepath>"
~~~

Set `OVA_STATS_READ_TOKEN` when the statistics API requires reader
authentication. The media server uses its own configured public HTTPS
location. The local replay browser can open the downloaded file.

## Downloading a match in the client

The six OpenVampArena servers use the built-in HTTPS catalog and media
locations. Their offers must match the address, port and catalog ID of the
connected server. For another deployment, configure its trusted roots in
the console.

~~~text
set cl_replayStatsURL "https://stats.example.org"
set cl_replayMediaURL "https://media.example.org/replays"
~~~

Open Replays from Settings > Game > General, select **Download Match**
and enter the server ID and match ID from OVAStats, or use the prefilled
values from the latest in-game offer. The open list refreshes after the
client verifies and installs a new replay. You can
also use the console command below while disconnected.

~~~text
replayDownload vamp 42
~~~

The game reads the optional OVA_STATS_READ_TOKEN from its launch
environment. It sends the token to the configured API only. The media
request uses the separately configured replay root. The client follows
no redirects, preserves existing files, and cancels on a session change.
Plain HTTP is supported on 127.0.0.1 for local service testing.

## Post-match notification

Set `sv_replayStatsServer` on the Dedicated server to the same identifier
used by the collector's `--server` argument. Connected players and
spectators see the match number and server ID in chat once the server
has published both the replay and the completed match archive. The
OVAStats collector can make the
recording available on its next successful run. Players choose **Download
Match** in Replays when the match is listed in OVAStats. Keep the CVAR
empty on servers without an OVAStats collector.

The notification uses the existing game connection. With
`cl_replayAutoDownload 1`, the latest offer is downloaded after you
reach the match intermission or disconnect. Automatic downloads
default to enabled. The client needs trusted API and media roots to
accept the automatic offer. The manual option remains available. Automatic requests use the same size, hash and
transport checks as manual downloads. If the collector is still
publishing the metadata or the media, the client retries up to three
times after 5, 10 and 20 seconds. Temporary service errors and interrupted
transfers use the same retry limit. Each retry fetches the descriptor
again and starts with a fresh media file. Rejoining the same server
suspends the automatic request. It can continue after you disconnect again, using the remaining
retries. Joining a different server or choosing Cancel clears the request.

## Server recording space

Set sv_replayTotalMiB to cap the replay bytes in this server profile, for
example +set sv_replayTotalMiB 8192. The default 0 leaves the profile budget
disabled. sv_replayMaxMiB still limits each recording. The profile budget
takes effect on the next map load.

The replay worker checks the budget before creating each recording. Both
completed .ovareplay and recoverable .ovareplay.partial files count toward
the total. A recording that runs out of space remains a partial and the
server reports a writer failure. Completed and earlier partial files stay
available. The match and match statistics continue independently.

Use separate server profiles for different instances. The budget counts
regular files at recording start. Put shared publishing storage outside
the recording directory, and move files out after the collector has
finished with them to recover space for future recordings.

## Recovering a sealed server replay

The Dedicated replay worker retries publication when it has flushed and
closed a complete recording but the final name is temporarily unavailable.
Retries are bounded to 16 pending files. A file still awaiting publication
at shutdown retains its .partial suffix.

With the Dedicated server stopped, validate and publish an individual
sealed partial using its original server filename.

~~~text
python -B tools/ova/inspect_replay.py --recover-publication "<server home>/openvamparena/replays/<recording>.ovareplay.partial"
~~~

The command checks the complete snapshot stream, checksums, DONE marker and
match ID. It publishes a hard link beside the partial, preserving the
original and refusing to replace any existing destination. Run the
ordinary OVAStats collector afterwards to associate a replay with its
completed archive.
