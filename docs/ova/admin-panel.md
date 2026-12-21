# Server administration

Open the admin panel with M. Type !myperm in game chat, team chat or the console to see your current permission privately.

| Permission | Scope |
| --- | --- |
| 0 | Player |
| 2 | Gameplay. Inspect players, move or kick an unprotected player, mute for up to an hour, unmute, control rounds and teams, cancel votes and switch to approved maps. |
| 1 | Full game administration. Includes permissions, ranking, settings, sanctions and configured actions. Server policies and match integrity checks still apply. |

## Pair a client

1. Connect over a protected connection. On a dedicated machine a local IPv4 loopback client can be paired by the server operator. Remote full access requires the protected peer described below.
2. Run **ova_permissions** on the server console. Confirm the intended player and connection with that person. Names and GUIDs are not reliable credentials.
3. Use **ova_permission SLOT EPOCH:SERIAL 1** with the exact values from that row. Replace the last number with 2 for gameplay or 0 to revoke. The game rejects stale rows. Do not share an operator password.
4. Open or reopen the panel. Under **9  Permissions & ranking**, inspect a player, grant gameplay or full control, or revoke it. Choose the player and confirm. Full admins cannot change themselves or displace the local host or an authenticated password operator.
5. Disconnect to end the grant. A reused slot starts without permission. To revoke independent password access, change the operator password and revoke the protected peer where applicable.

The panel never provides a shell or release authority. A gameplay admin cannot delegate, force a vote, issue a ban, configure the server, run custom actions or change a rank. Gameplay is a session role over the game connection. Use a trusted network for moderation.

## Archive a ranking

During arena warm-up, select **Inspect arena ranking**. Check the pool and record count in the console. For a nonempty, ready pool the same connection has 30 seconds to open **Archive & reset arena ranking** and press **7**. This affects every rated player in the current ruleset. Other pools and Race records remain separate. An active match, pending commit, unavailable index or different connection prevents the operation.

The server moves the old directory to ova_rank/v1/POOL.reset-SUFFIX and reloads the index. It retains the bank files, commit receipts and match history. To recover, stop that instance, save its full profile, move any new pool aside and restore the archived directory to the original pool name. Retain the associated receipts. Never merge two pools. An external archive reports historical results unless its administrator starts a separate season namespace.

# Protected Dedicated administration

The M panel uses OVA's existing server-side administration operations. An in-process
Create Game host can open it as usual. A Linux Dedicated server can opt in to
a separate IPv4 game endpoint bound to a kernel WireGuard interface. A Windows
or Linux client connects to this endpoint using its OS tunnel. The game does not save a VPN key.

Provision a dedicated WireGuard interface using the host's normal service
configuration. Give each peer a unique key. Assign the admin an exact /32
using AllowedIPs on the server and reserve that address exclusively for
the admin key. Give the client a tunnel route to the server's private address.
Keep the public game address and port for ordinary clients. See the
[WireGuard cryptokey routing documentation](https://www.wireguard.com/#cryptokey-routing).

Set net_adminInterface to the interface name, net_adminIp to the local IPv4 address, net_adminPort to the protected game port and net_adminPeer to the authorized IPv4 address. Use startup-only settings on the operator machine. Never put real values in a package.

The game accepts one configured admin peer per Linux Dedicated instance. It
requires private IPv4 addresses, checks the kernel interface type and binds
the protected socket to that interface. A missing address, unusable interface
or failure to bind disables the protected endpoint. Public game joins continue
over the ordinary socket. Replies to protected connections use the bound
socket. Changes to the protected socket require a networking or server
restart. If changing or revoking the operator, remove the peer from WireGuard
and restart the Dedicated instance to discard its game session.

Join the protected address and port and open the panel with the configured
Admin Panel binding. The masked prompt appears whenever the connection needs
authorization. With no server password, the panel refuses sign-in. The matching
engine produces a one-use proof with BearSSL HMAC-SHA-256.
Sign-in stays valid for the connection until the password changes. The
password entered in the panel is kept in memory only and wiped after use.
Three failed attempts lock that connection for 30 seconds. Server logs report
whether the protected socket opened. Local RCON logs the authenticated source
without command arguments.
Every action checks the active connection independently of the panel display.
In Vamp and Classic, **Start Match** starts an unranked game from warm-up when both teams have connected players. **Force Warm-up** resets the game through the existing map restart and returns both teams to the regular Ready flow. Both actions are unavailable during an active ranked match. Permission 1 includes permanent sanctions. A successful protected remote password sign-in grants gameplay access by default. Enable sv_adminPermanent at server startup only for an operator authorized for full control. A server-console grant of 1 is explicit full control. Never share a remote console password as a way to grant permission 2.

**Cancel Vote** closes an open ballot or stops an accepted vote before its
scheduled execution. **Pass Vote** is available to a local Create Game host
and to the protected Dedicated operator only after the operator policy is
enabled at startup with `+set sv_adminPassVote 1`. The server refuses forced
results during an active ranked match. Successful panel actions are recorded
in the existing admin log.

**Votes & Rules > Custom actions** lists the identifiers from the server's
existing custom vote configuration. Choosing and confirming an entry runs
the server's configured action immediately. The server reloads the current
definition by name, requires the custom vote flag and records the operator
and action. Ranked matches and pending final-scoreboard review block direct
custom actions. Normal vote permissions remain mode-specific.

**Weapons** has separate Lightning, Rocket and Grenade knockback percentages
from 0 to 200. The default of 100 keeps the standard weapon impulse. Zero
disables knockback for that weapon. The existing Lightning on/off control
still applies. The Rocket and Grenade settings apply to direct hits and
splash, including self-knockback. Health damage and the recovery timer
for a nonzero impulse retain their existing rules.

Panel changes apply to the running server and enter the admin log.
For a persistent custom profile, set `g_lgKnockbackPercent`,
`g_rocketKnockbackPercent` and `g_grenadeKnockbackPercent` in the server's
configuration. Custom values make the match unranked and select a separate
Race record bank. Active ranked matches lock all three CVARs.

**Server Settings > Download policy** edits the existing sv_allowDownload
mask for this server session. Add 1 to enable, 2 to disallow redirect,
4 to disallow UDP, and 8 to keep clients connected during a redirect.
Use 0 to disable downloads, 3 for UDP only, or 5 for redirect only.
A redirect-only configuration requires a valid sv_dlURL. For persistence,
use the same mask in the instance configuration.

The engine and Dedicated installation default to `1`. A fleet profile
requiring Steam App 282440 disables redirects, so its default effective value is
`3`. An explicit value without bit `1` keeps downloads disabled. Private
Steam App 282440 map packs are rejected by the download policy regardless of the mask.
Use HTTP only with a document root containing approved downloadable content.

The client has an independent `cl_allowDownload` mask, default `1`. The
client menu changes its enable bit while keeping transport preferences.
It cannot enable downloads on a server whose operator disabled them.

**Server Settings > Bot skill** changes the existing server difficulty value
used when the server creates practice and auto-fill bots. **Administration >
Remove all bots** clears the auto-fill minimum and disconnects the current bots
through the existing server operation. Confirm the action in the panel. It is
unavailable while ranked play or final-scoreboard review protects the match.

**Server Settings** includes match replay recording, the per-file MiB
limit and the profile MiB limit. A profile limit of zero disables the
profile budget. You can enter a proposed value while the panel reads
the current server value. Press Enter to review it once the reply
arrives, then press 1 to confirm. The confirmed change is queued for
the next full map load. The existing protection for active ranked
matches applies.

Legacy password RCON is restricted to local connections because its UDP
transport sends credentials and command text in cleartext. For deployment
automation, run the local console tool on the host through the operator's
authenticated SSH session. Preserve the production service configuration
until the protected path and replacement automation have been qualified.

The Windows Dedicated build accepts ordinary clients and local-console
administration. A protected Windows Dedicated endpoint requires a corresponding
Windows transport implementation.

