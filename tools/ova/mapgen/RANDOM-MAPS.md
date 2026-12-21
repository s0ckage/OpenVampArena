# Race map generation

Use Call Vote > Random map in Race. Use "callvote map" followed by the 14-digit
ID from openvamparena/race/map-history.txt to recreate a course.
Vamp and Classic use installed maps only.

## Compiler

Generation runs locally with Python 3.11 or later. On Windows, place the original
netradiant-custom-20260114-windows-x86_64.zip in tools/ova/mapgen/tools/.
Its size and SHA-256 must match config/q3map2.json. On Linux install q3map2
at /usr/bin/q3map2. The server wrapper also accepts --compiler PATH to select
a trusted local executable. No automatic web download is performed.

## Server

Run ./run-server.sh race or run-server.cmd race from the installed package.
Select an individual instance with --profile PATH and --port NUMBER.
Use --map NAME to choose an installed course. With no starting map the worker
compiles a fresh course before starting the server.
Use python3 -I -B tools/ova/mapgen/src/start_server.py race for loopback play.
