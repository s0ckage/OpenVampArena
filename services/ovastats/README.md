# OVAStats archive service

The API ingests the authoritative GAME `ova_matches/v1` records. The collector is a separate process. It reads the dedicated instance's archive and keeps delivery receipts in its own SQLite database. The dedicated server queues archive records for a bounded storage worker. The collector owns HTTP and database operations. Ratings in the API are the recorded GAME results. The leaderboard is scoped by server, rule profile and rule hash so ratings from different pools stay independent.

## Run the service

Use Python 3.10 or newer and SQLite with JSON functions. Prepare a private credentials JSON from `credentials.example.json`. Generate a distinct bearer with `secrets.token_urlsafe(32)` for each writer and one for the website reader. Set each JSON value to the lowercase SHA-256 digest of the ASCII token. Keep raw tokens in the collector or website service credentials. The example contains placeholders.

```sh
python3 -B api.py --db "$STATE/stats.db" --credentials "$PRIVATE/credentials.json" --port "$PORT"
```

The listener binds to `127.0.0.1`. Run it as an unprivileged account with write access to its database directory. The site can query the listener over loopback. For remote access, put the listener behind a TLS reverse proxy with request buffering, timeouts and per-source rate limits. The service enforces a 64-record body limit and 300 requests per minute for each authenticated writer. Without a reader token, reading is disabled unless the administrator explicitly sets public_read to true.

For a public replay catalog, the HTTPS site's existing Node server can mount
`createPublicReplayRoutes` from `public_replays.mjs`. Pass the loopback API as
`apiRoot`, the collector's verified publication directory as `mediaRoot`, and
the site's `streamLargeFile` function. The API reader token stays
in the site process. Await the returned handler before ordinary site routing
and return when it handles a request. The catalog is for website visitors.
The game retrieves replays directly from the game host using participant tickets.

Set `OVA_STATS_TOKEN` for the collector and run it periodically as an unprivileged process. It needs read access to the dedicated instance's spool and write access to the collector receipts directory.

```sh
python3 -B import_archive.py \
  --spool "$INSTANCE/ova_matches/v1" \
  --endpoint "$STATS_ENDPOINT" \
  --server arena --receipts "$STATE/receipts"
```

An interrupted upload resumes at the last committed event. A lost acknowledgement can be retried with the same event bytes. A different event at an existing ID is rejected. The collector reports gaps in the local event sequence. For each archive still present in the spool it also checks the last local receipt, even if the API has restarted from an older backup. If the acknowledged record is missing or different, the collector keeps the receipt and defers that archive. Restore the original records in the spool to resume delivery. An archive or replay that returns HTTP 409 is also reported for that match and retried on the next collector run. The collector continues delivering other matches and returns a failed exit status so the conflict stays visible. Transport failures and other HTTP errors end the run and leave undelivered files for the next poll. Only completed archives appear in match history. Aborted archives retain their delivery state. The collector leaves source files in place. Stop the API before restoring an older central database, then restart it at the same URL. The collector binds acknowledgements to the API instance and reconciles the retained archives and replay associations on subsequent polls. An unchanged archive is checked against the central acknowledgement. When central replay metadata and the local verified publication still match, the collector keeps the existing copy without resending its metadata. The older v1 API remains usable with direct acknowledgements instead of instance-scoped receipt caching. Use `--match ID` to force a single archive and replay to be checked again.

The worker reserves match IDs in two counter banks and normally transfers up to
16 queued archive and rating records at a time into the sealed local
`ova_matches/writer.wal`. The simulation does not wait for disk I/O. The
worker flushes the journal before applying its records in order. If the final
output is blocked, it can seal an extended generation with up to 512 queued
records. Each archive
event still becomes a separate immutable v1 file. A ranked finish stores its
intent before publishing the rank marker and terminal event. The collector
only reads the v1 event files.

Classic ranked matches use the shipped QL_VANILLA gameplay preset,
canonical Classic movement, the existing competitive server restrictions,
and g_ranked 1. Their archive metadata identifies mode classic and profile
CLASSIC. OVA_COMPETITIVE continues to identify the Vamp rules. Rating banks
are keyed by the effective rules hash and use the same rating calculation.
A mixed gameplay or movement configuration remains unranked. The server
console reports an effective numeric mismatch at match start when ranked
is requested for a supported preset.

On startup the worker first restores publishable per-record partials,
then reapplies the retained journal and validates any complete successor.
It resolves standalone rating-finalization intents after the journal has
had a chance to restore their predecessors. A sealed finalization whose
predecessor is missing, unreadable or mismatched stays pending in the
worker. The original digest and rating marker are checked again on retry.
A finalization with malformed content or inconsistent IDs is ineligible
for publication. Records already applied are safe to repeat. A torn
successor is retained as a
`writer-*.interrupted` file. A damaged active journal or a conflicting
published record requires storage repair before writing can resume. Back up
the archive and rating directories together while the dedicated server is
stopped.

The worker retries transient storage failures. The 512-entry in-memory
queue reserves its last entry for an abort receipt. Normal entries use
at most 511 slots. If an accepted match loses an event, GAME first tries
to append an abort to its intact prefix. A rejected event cannot be
reported as a completed rated match. Ranked admission waits for local
archive storage to be ready. The OVAStats service remains independent.
An abrupt stop or extended storage outage can still lose events that have not
reached the durable journal. A match with missing events receives no complete
receipt. Existing per-record partials can be recovered if they have a valid
seal and an existing predecessor. Other partials remain available for diagnosis.

Run the collector from the source distribution with `--replays "$STATE/replays"` to associate finalized replay metadata. It verifies the complete replay and SHA-256 locally before sending its metadata. Match details expose the digest, format, map checksum, frame count, duration and size. Late replays can be associated on a later poll.

Pass `--publish-replays "$STATE/replays"` to the same collector to publish
verified media before sending the association. Point a static HTTPS
location such as `/replays/` at that directory. The URL path for a match
with replay metadata is `/replays/<server>/<sha256>.ovareplay`.
The [download tool](../../docs/ova/replay.md) verifies and installs it
under a short name supported by the replay browser. Give the
collector write access and the web server read access. Disable directory
listings and restrict that location to finalized `.ovareplay` files.
Use a local filesystem with atomic rename support for the publication directory.
The collector keeps a separate receipt for each verified public copy.
If that copy goes missing or its filesystem identity changes, the next poll
checks its SHA-256 and atomically restores damaged bytes from the validated
authoritative replay. An existing metadata receipt remains usable across
the upgrade. Pass `--match ID` with the same publication options to force
revalidation even when file metadata is unchanged. Replay downloads still
verify the declared SHA-256 independently.

The collector copies only validated completed match recordings. An
existing identical file is reused, and a missing file is restored on
the next successful collection. Keep the replay directory and the
stats database under the same retention policy.

## Back up and recover the statistics database

Use SQLite's online snapshot instead of copying the main file while the
service is running. Run as an account that can read the live database and
write to a private backup directory. The command returns success after
SQLite integrity and foreign-key checks and never overwrites a backup.

    python3 -B api.py --db "$STATE/stats.db" \
      --backup "$BACKUPS/snapshot.db"

Keep the snapshot checksum and retain the GAME archive spool and replay
files separately. To recover, stop the API, copy the snapshot to a new
database path in the service's private directory, and start the API on
that path and the same endpoint. Keep the previous database and its WAL
together for rollback. The collector replays the retained authoritative
records and reconciles published replay associations after the restart.

## API v1

| Method and route | Result |
| --- | --- |
| `GET /v1/ingest/{server}/instance` | Authenticated identity that changes when the API starts |
| `GET /v1/ingest/{server}/{match}` | Last committed sequence, digest, status and associated replay digest if present |
| `POST /v1/ingest/{server}/{match}` | One to 64 contiguous `application/x-ndjson` archive records including final newlines |
| `POST /v1/ingest/{server}/{match}/replay` | Authenticated `application/json` replay metadata for a completed match. Identical retries are idempotent. |
| `GET /v1/servers` | Completed match counts and latest match clocks by server |
| `GET /v1/matches?limit=20&mode=vamp` | Latest complete matches with optional mode filter |
| `GET /v1/matches/{server}/{match}?after=0` | Match metadata and the next event page |
| `GET /v1/matches/{server}/{match}/scoreboard?after=0&limit=24` | Completed match score, replay metadata and a page of player totals, weapon stats and ratings |
| `GET /v1/matches/{server}/{match}/replay` | Verified replay metadata for a completed match. Returns 404 if unavailable. |
| `GET /v1/players/{server}/{identity}?limit=10&mode=classic` | Recent matches, totals, accuracy as a ratio, rating and per-weapon stats, optionally filtered by mode |
| GET /v1/leaderboard?server=SERVER&profile=PROFILE&ruleHash=HASH&mode=vamp | Ratings for one server, ruleset and game mode. |

Use the scoreboard endpoint for a match page. It returns up to 32
participants per request, ordered by archive participant ID. Pass the
returned `nextAfter` as `after` for the next page. `null` means the
list is complete. The result includes final red and blue scores and any
associated replay. The participant ID is independent of client slot
reuse. Only durable identities have a public history reference.
Accuracy is the ratio of summed hits to summed shots and is `null`
without shots. Ratings come from GAME, and `raceAttempts` counts
recorded finishes for the participant. Use the existing Race course
routes for time comparisons by ruleset.

Use `view=summary` on the player history route for a compact list of
match totals, weapon statistics, ratings and Race attempt counts.
The default detailed view includes the individual score phases and
Race finishes. Both views use the same authoritative event aggregation.

New match records carry a `mode` captured by GAME at match start. Use
`mode=vamp`, `mode=classic`, `mode=race` or `mode=other` on match lists,
player histories and leaderboards. The leaderboard still requires the
server, profile and rule hash. Existing archives and databases keep their
recorded ratings and events. Older archives without the field report
`"mode": null` and appear in unfiltered results. The mode filter only
covers matches with an explicit mode; recording statistics in additional
game modes depends on their existing GAME archive coverage.

Race records use the same archive queue and collector. Each finish includes
the authoritative elapsed time, route index, signed map checksum, and movement
rules hash. A completed Race session shares its match ID with its replay.
List available course and movement keys with `GET /v1/race/{server}/courses`.
Add `?match=ID&limit=128` to list the course keys recorded in one
completed Race session. The server-wide catalog includes attempts
from active and interrupted sessions.
Read `GET /v1/race/{server}?mapChecksum=SIGNED_DECIMAL&movementHash=HEX&route=0&limit=20`
for each durable player's fastest finish on that course and ruleset. If a
server uses an entity override, supply the SHA-256 from its event as
`entityOverrideHash`. The default query returns only courses using the BSP's
original entities. The leaderboard includes finalized attempts from ongoing
and interrupted sessions. Completed Race sessions in player history include
their individual attempts in `raceFinishes`.
Race results carry no Elo/S-Elo. Local records for the original BSP keep
their existing filenames and format. Entity overrides have their own personal
best and Top 8 records. Install the updated stats service and collector before
enabling ingestion from servers that emit the new `race_finish` event.

Score phase records carry the previous team, transition reason, phase start and
end in server time, and the authoritative scoreboard counters. Match detail and
player history expose these records. Player history uses round_player records for
its match totals, so it counts each player's performance once. GAME continues to
produce the rating receipts. Player history sums `assists` and `damageReceived`
from the disjoint score phases. Both fields are `null` for archives without
phase records. Warm-up does not contribute to these totals.

Match and event IDs use the writer's stable server ID, archive match number and event sequence. `started` and `latest_match` are the archive's seconds since 2000-01-01 UTC. The loopback integration test consumes records emitted by the native GAME archive fixture.

```sh
python3 -B tests/ova/ovastats_http.py GAME_ARCHIVE_FIXTURE_STDOUT NEW_QA_DIRECTORY
```

Coverage follows the local archive's mode and event coverage. Production website integration remains open.
