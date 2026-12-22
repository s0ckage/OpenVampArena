# OpenVampArena 0.9.9.6

Standalone multiplayer FPS for Windows and Linux. Play Vamp Arena, Classic Arena or Race.

## Website

[OpenVampArena website](https://openvamparena.95-156-225-8.sslip.io/) · [Downloads](https://github.com/s0ckage/OpenVampArena/releases)

## Install the game

1. Under **Assets**, choose **Windows-x64-Update.zip** or **Linux-x64-Update.tar.gz**. Match the archive's SHA-256 with `SHA256SUMS.txt` and extract the entire archive to a writable folder.
2. On Windows run `OpenVampArena.exe`. On Linux install SDL2, OpenAL, libcurl and Python 3.11 or later, then run `./play.sh`. Use a Vulkan or OpenGL driver. For the Linux desktop editors also install Tk and Pillow with ImageTk support.
3. Select **OpenArena** for the included assets and click **Play**. Join a server or select **Create Game** for local play.

Use the **Update** archive for a new installation. For later releases, close the game and choose **Update** in the launcher. It downloads and verifies the matching package, preserves personal data and restarts the launcher. The download is a full package. The same archive supports automatic migration from the previous launcher. Do not unpack it over an existing installation. Private drafts are excluded from automatic updates.

## Host a dedicated server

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
- **Race** uses `.\run-server.cmd race --port 27970` or `./run-server.sh race --port 27970`. For an installed course add `--map NAME`. For generated courses, [install q3map2](https://github.com/s0ckage/OpenVampArena/blob/v0.9.9.6/tools/ova/mapgen/RANDOM-MAPS.md) on the host first. Players joining a Race server need no compiler.
- **Network**. Allow inbound UDP on the chosen port and forward it if behind NAT. The default is `27960`. Players can use `connect HOST:27960` in the console.
- **Settings**. For additional Arena instances add `+set net_port PORT +set fs_homepath PATH` before `+map`. For Race use `--port PORT --profile PATH`. Give each instance a separate writable profile outside the installation. Put `server.cfg` under `openvamparena/` in the profile and add `+exec server.cfg` before `+map` for Arena. Edit `race/votemaps.cfg` and `vamp-classic/votemaps.cfg` under `openvamparena/` to control voting.
- **Updates**. Back up profiles, records and replays. Install into a new folder and start with the existing profile.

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

### Optional Steam assets

For servers using these maps, append `--pak00 "PATH/TO/baseq3/pak00.pk3"` to the installer command using your own local copy from Steam App 282440. Keep the resulting `-private-ql` directory beside the server and private. Use `+map campgrounds` in place of `+map slimefac`. Each player selects **Steam** in the launcher and prepares their own installation locally.

[Build instructions](https://github.com/s0ckage/OpenVampArena/blob/v0.9.9.6/BUILD.md) | [GPL v2](https://github.com/s0ckage/OpenVampArena/blob/v0.9.9.6/COPYING.txt) | [Credits and asset licenses](https://github.com/s0ckage/OpenVampArena/blob/v0.9.9.6/THIRD-PARTY.md)

[Architecture and release procedure](ARCHITECTURE.md)

## Administration and community statistics

Use [server permissions](docs/ova/admin-panel.md) for pairing, gameplay moderation and recoverable arena rank resets. Players can check their role with !myperm. Create [community scoreboards](services/ovastats/EXTENSIONS.md) from the optional read-only export. See the [acknowledgement](LICENSES/MINO-CREDITS.txt).
