OpenVampArena - Dedicated
Server defaults are in openvamparena/modules/server.cfg. Keep overrides in
the instance profile or use +exec after the defaults and before +map.
When invoking the binary directly, pass +exec modules/server.cfg before +map.
Reload a map after changing the policy. Preserve the complete instance
profile on update. Never edit an installed package in place.

Extract the matching **Dedicated** archive. Open a terminal in the extracted folder and install into a new directory.

**Windows PowerShell**

```powershell
.\runtime\python\python.exe .\install-server.py ..\OVA-Server
cd ..\OVA-Server
.\run-server.cmd +set g_gametype 8 +set g_gameplayProfile OVA_COMPETITIVE +map slimefac
```

**Linux with Python 3.11 or later**

```sh
python3 ./install-server.py ../OVA-Server
cd ../OVA-Server
./run-server.sh +set g_gametype 8 +set g_gameplayProfile OVA_COMPETITIVE +map slimefac
```

- **Vamp Arena** starts with the commands above. For **Classic Arena**, change `OVA_COMPETITIVE` to `QL_VANILLA`.
- **Race** uses `.\run-server.cmd race --port 27970` or `./run-server.sh race --port 27970`. For an installed course add `--map NAME`. For generated courses, install q3map2 as described in runtime/mapgen/RANDOM-MAPS.md on the host first. Players joining a Race server need no compiler.
- **Network**. Allow inbound UDP on the chosen port and forward it if behind NAT. The default is `27960`. Players can use `connect HOST:27960` in the console.
- **Settings**. For additional Arena instances add `+set net_port PORT +set fs_homepath PATH` before `+map`. For Race use `--port PORT --profile PATH`. Give each instance a separate writable profile outside the installation. Put `server.cfg` under `openvamparena/` in the profile and add `+exec server.cfg` before `+map` for Arena. Edit `race/votemaps.cfg` and `vamp-classic/votemaps.cfg` under `openvamparena/` to control voting.
- **Updates**. Back up profiles, records and replays. Install into a new folder and start with the existing profile.

Use a separate writable data path per instance. Keep server data outside bin and runtime.

Administration

Run ova_permissions on the server, verify the intended connection and use ova_permission SLOT EPOCH:SERIAL 1 for a protected full administrator or 2 for gameplay only. Use 0 to revoke. Grants end at disconnect. Players can check !myperm privately. Read runtime/admin-panel.md before enabling remote access or resetting an arena ranking. Find optional scoreboard and Race exports in runtime/ovastats/EXTENSIONS.md.

### Update a dedicated server

From the running installation, check for an update. To download and verify it, choose a new, unused directory beside the current installation.

**Windows PowerShell**

```powershell
.\runtime\python\python.exe -I -B .\runtime\server_update.py . --check
.\runtime\python\python.exe -I -B .\runtime\server_update.py . --latest ..\OVA-next
```

**Linux with Python 3.11 or later**

```sh
python3 -I -B runtime/server_update.py . --check
python3 -I -B runtime/server_update.py . --latest ../OVA-next
```

The updater accepts newer signed Dedicated builds from stable, immutable releases. A private draft will be skipped. Older installations without this helper need the matching Dedicated package once.

Back up profiles, vote lists, rankings, replays and service settings. Keep writable data outside the program folder. Test the new server on a separate port with a copy of your profile and a matching client. If using private maps, prepare them locally for the new directory with the installer. Wait for the match to end, stop the old service, point it to the new folder and restart with the original external profile. Check map votes and a Pure connection. Keep the previous folder and backup for rollback. The updater never switches or restarts a running service.

Optional layouts

See LAYOUTS.md and openvamparena/layouts. Layouts load by default. Set g_ovaLayouts 0 before a full map load for the built-in fallback.
