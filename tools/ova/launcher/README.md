# Native OpenVampArena launcher

The launcher provides the game asset, renderer and optional first-run name
choices. Existing game configuration remains in its current operating system
profile. An explicit `--portable` uses the package `userdata` directory.
The launcher exits after its child reports that game UI initialization has
completed. Steam game files are opened read-only.

## Build and layout

- Windows. Run `pwsh -File tools/ova/launcher/build_windows.ps1 -OutputDirectory PATH`.
  The compiled launcher is installed as `OpenVampArena.exe` at the package
  root beside launcher-assets. The game executable and SDL264.dll are in bin.
- Linux. Install the SDL2 development package and pkg-config, then run
  `sh tools/ova/launcher/build_linux.sh PATH`. Install the launcher and
  launcher-assets in bin, next to the game executable.

The Windows launcher uses the existing OVA icon from
`code/win32/openvamparena.ico`. To regenerate the bitmap files, run
`python tools/ova/launcher/build_artwork.py PATH/TO/openvamparena.pk3` with
Pillow and the approved local OVA artwork package. This uses the existing
`gfx/openvamparena/ui/final/header-logo.png` brand mark and the distributed
Noto Sans Regular font. The included NotoSans-OFL.txt accompanies both
bitmap font atlases.

## HUD files and graphics preview

Save both Match and Race layouts as a single `.ovahud` file. Loading and saving copies both layouts into the local game profile. Deleting the exported file leaves that profile intact.

Graphics preview renders a fresh local scene with the selected renderer, preset, HUD and shotgun. The shotgun crosshair takes priority over the global one. Arbitrary scripts and network connections are excluded from the scene. In the server browser, enter multiple terms and press Enter or select Filter.
