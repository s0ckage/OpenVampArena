# Community extensions

The optional service in runtime/ovastats reads a separate copy of the server archive. Keep your code, credentials, databases, receipts and generated pages outside the installation. Configure one private writer per server and a separate authenticated reader. See README.md before connecting a site.

From this directory run

    python3 -B community.py PATH_TO_STATS_DB SERVER_ID --count 25

The command opens a read-only transaction and writes JSON to standard output. Use one export per server. The schema is ova-community-v1. Treat extra fields as optional and reject unfamiliar schema versions. Publish only a reviewed export, never a database or writer token. Treat names as untrusted text. Use textContent in browser widgets. The export contains display names. It leaves out GUIDs, identity hashes and addresses.

| Field | Examples |
| --- | --- |
| matches | Post-match cards, damage leaders, shared support awards and most damaging weapon |
| swapAfterRound | Round timeline for a commentator or a balance review |
| rankPools | Separate ladders per mode, profile and ruleset |
| raceCourses | Route-specific podiums, independent of other movement settings |

Combine periodic snapshots into a season recap or weekly challenges. Keep distinct server IDs and rule hashes separate. After a rank reset use a new server ID or a separate archive for a new season. Historical cards stay historical. Never send third-party scores back to the game. A profile identifier is pseudonymous and changeable. For tournaments validate entrants separately.

Before upgrading, back up the database with the service backup command. Keep the old reader and test a copy with the new version. Compare counts and a known scoreboard before switching the collector.
