# OpenVampArena 1.0.4

Standalone multiplayer FPS with Vamp Arena, Classic Arena and Race.

Run OpenVampArena.exe on Windows or ./play.sh on Linux. Install SDL2, OpenAL, libcurl and Python 3.11 or later on Linux. Choose the bundled assets or prepare your own Quake Live assets locally. Select Vulkan for the full range of effects. For the Linux launcher editors install Tk and Pillow with ImageTk support.

For a new installation, choose the Windows or Linux client. If a legacy launcher cannot find the client, extract it into a new folder and keep your existing profile. For later releases, close the game and choose **Update** in the launcher. It downloads and verifies the matching package, preserves personal data and restarts the launcher. The download is a full package. The same archive supports automatic migration from the previous launcher. Do not unpack it over an existing installation. Private drafts are excluded from automatic updates. Keep runtime and LICENSES with the application. Keep a backup of your profiles and recordings before moving the game.

[Source and installation](https://github.com/s0ckage/OpenVampArena)

[OpenVampArena website](https://openvamparena.95-156-225-8.sslip.io/) | [Downloads](https://github.com/s0ckage/OpenVampArena/releases) | [OverQuake](https://github.com/s0ckage/OverQuake) for Quake Live

Optional Steam Workshop items for Quake Live include [Weapons](https://steamcommunity.com/sharedfiles/filedetails/?id=3860461630) and [Two Tone Gibs](https://steamcommunity.com/sharedfiles/filedetails/?id=3860993420).

## Crosshair

Open **Crosshair** in the launcher. Edit **Global** or select a weapon to override its settings. **Use global** removes that weapon's override. Save before starting the game.

- Choose **Pixel cross** for length, thickness, gap, center dot and T shape. Set fill and outline colors, opacity and border width. Integer scale 1 to 4 keeps edges sharp.
- Choose **Save PNG template** and edit the transparent image on its 28 by 28 grid. Paint the fill white and the border red. Leave out red for an automatic border. **Import PNG** reads a square image locally. The mask replaces the arm and dot geometry. Adjust color, opacity and scale in the editor. No image is uploaded.

## Controls and profiles

Use **Input** to bind movement, weapons and mouse buttons. Choose **CFG** to open the active game configuration or **Autoexec** to open or create your startup commands. Save edits in the text editor before making changes in the launcher.

**Save as...** exports launcher preferences, local configuration, bindings, HUD settings and autoexec to a private `.ovaprofile` file. **Load...** backs up your current settings before restoring. Only load your own trusted files. They can contain personal paths, commands and passwords from your CFG. Keep them private.

Project author and maintainer — **s0cke**
