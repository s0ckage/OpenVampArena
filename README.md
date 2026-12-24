# OpenVampArena 1.0.4

Standalone multiplayer FPS for Windows and Linux. Play Vamp Arena, Classic Arena or Race.

## Website

[OpenVampArena website](https://openvamparena.95-156-225-8.sslip.io/) | [Downloads](https://github.com/s0ckage/OpenVampArena/releases) | [OverQuake](https://github.com/s0ckage/OverQuake) for Quake Live

Optional Steam Workshop items for Quake Live include [Weapons](https://steamcommunity.com/sharedfiles/filedetails/?id=3860461630) and [Two Tone Gibs](https://steamcommunity.com/sharedfiles/filedetails/?id=3860993420).

## Install the game

1. Under **Assets**, choose **Windows-x64.zip** or **Linux-x64.tar.gz**. Match the archive's SHA-256 with `SHA256SUMS.txt` and extract the entire archive to a writable folder.
2. On Windows run `OpenVampArena.exe`. On Linux install SDL2, OpenAL, libcurl and Python 3.11 or later, then run `./play.sh`. Use a Vulkan or OpenGL driver. For the Linux desktop editors also install Tk and Pillow with ImageTk support.
3. Select **OpenArena** for the included assets and click **Play**. Join a server or select **Create Game** for local play.

For a new installation, choose the Windows or Linux client. If a legacy launcher cannot find the client, extract it into a new folder and keep your existing profile. For later releases, close the game and choose **Update** in the launcher. It downloads and verifies the matching package, preserves personal data and restarts the launcher. The download is a full package. The same archive supports automatic migration from the previous launcher. Do not unpack it over an existing installation. Private drafts are excluded from automatic updates.

## Crosshair

Open **Crosshair** in the launcher. Edit **Global** or select a weapon to override its settings. **Use global** removes that weapon's override. Save before starting the game.

- Choose **Pixel cross** for length, thickness, gap, center dot and T shape. Set fill and outline colors, opacity and border width. Integer scale 1 to 4 keeps edges sharp.
- Choose **Save PNG template** and edit the transparent image on its 28 by 28 grid. Paint the fill white and the border red. Leave out red for an automatic border. **Import PNG** reads a square image locally. The mask replaces the arm and dot geometry. Adjust color, opacity and scale in the editor. No image is uploaded.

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
- **Race** uses `.\run-server.cmd race --port 27970` or `./run-server.sh race --port 27970`. For an installed course add `--map NAME`. For generated courses, [install q3map2](https://github.com/s0ckage/OpenVampArena/blob/main/tools/ova/mapgen/RANDOM-MAPS.md) on the host first. Players joining a Race server need no compiler.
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

[Build instructions](https://github.com/s0ckage/OpenVampArena/blob/main/BUILD.md) | [GPL v2](https://github.com/s0ckage/OpenVampArena/blob/main/COPYING.txt) | [Credits and asset licenses](https://github.com/s0ckage/OpenVampArena/blob/main/THIRD-PARTY.md)

[Architecture and release procedure](ARCHITECTURE.md)

## Administration and community statistics

Use [server permissions](docs/ova/admin-panel.md) for pairing, gameplay moderation and recoverable arena rank resets. Players can check their role with !myperm. Create [community scoreboards](services/ovastats/EXTENSIONS.md) from the optional read-only export. See the [acknowledgement](LICENSES/MINO-CREDITS.txt).

## Controls and profiles

Use **Input** to bind movement, weapons and mouse buttons. Choose **CFG** to open the active game configuration or **Autoexec** to open or create your startup commands. Save edits in the text editor before making changes in the launcher.

**Save as...** exports launcher preferences, local configuration, bindings, HUD settings and autoexec to a private `.ovaprofile` file. **Load...** backs up your current settings before restoring. Only load your own trusted files. They can contain personal paths, commands and passwords from your CFG. Keep them private.

Project author and maintainer — **s0cke**

## Launcher controls

- In **Input**, switch acceleration on or off and adjust strength, power, offset and the sensitivity cap. A cap of zero removes the limit. **Chat binds** adds coloured messages for public or team chat. Apply each message, then save Input.
- Open **Weapons** > **Weapon CFG**. Select a row and insert commands using the mouse, zoom or weapon menus. For example, put `cg_fov 105; sensitivity 3` in the Railgun row. The common row runs first. The weapon row overrides it. Mouse, FOV and weapon position settings return to their previous values when no longer specified. Other console commands can have lasting effects. Only run scripts you trust.
- **Crosshair** stores per-weapon designs independently. Weapon CFG shows the saved design. No extra script is needed.
- Playing, joining or opening a recording can cancel the update check. Installations you approved must finish before you play.

**Demos** shows recordings from your active profile. Double-click a recording to play it or import a local `.dm_68` or `.dm_71` file. Select the matching game assets first. Playback needs the original map. The Unicode picker in **Player Name** works with the existing colour and animation controls.
