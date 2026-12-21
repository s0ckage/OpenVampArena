# OpenVampArena in public server lists

The engine already supports opt-in master-server registration using sv_master1 through sv_master5 on a public Dedicated instance. It sends Quake3e heartbeat packets and answers the directory's ordinary getinfo query. OpenVampArena's getinfo response identifies the game, version, mode and required client with game, ova_version, ova_mode and ova_client. The hostname, map, player count, protocol and Pure state use the existing fields. This metadata leaves the connection protocol and the 100 Hz profile intact.

QuakeHub documents its own master for Quake 4. Its Quake III page points to directory.ioquake3.org. The public API documents server data retrieval but exposes no OpenVampArena registration endpoint. An OVA listing requires the directory or QuakeHub operator to confirm a separate game entry. Avoid listing it as compatible with stock Quake III clients.

On 9 December 2026 at 21:36 CET, the public Vamp, Classic and Race ports returned direct `getinfo` responses with protocol 68, the `openvamparena` game key and Pure enabled. Their hostnames reported 0.9.8.5. For the same three endpoints, QuakeHub returned `404 unknown_server` under both `q3` and `ql`. This measures visibility in that API snapshot. The queries left the running servers and master registrations untouched. Evidence is in `BETA_0986_WORK/quakehub-visibility-20261209.json`.

Use an isolated server if a provider supplies an intake address. Check the published result and client label from outside the host before enabling that master on any public OVA instance. The provider needs the existing getinfo protocol, OVA game key, the exact query port and the instruction to use an OVA client.

[QuakeHub API](https://quakehub.net/api) · [QuakeHub Quake III directory](https://quakehub.net/quake-3-servers) · [QuakeHub service scope](https://quakehub.net/terms)
