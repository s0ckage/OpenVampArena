#!/bin/sh
set -eu
if [ "$#" -ne 1 ]; then
    echo 'Usage: build_linux.sh OUTPUT_DIRECTORY' >&2
    exit 2
fi
source_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
mkdir -- "$1"
${CC:-cc} -std=c11 -D_POSIX_C_SOURCE=200809L -O2 -Wall -Wextra \
    $(pkg-config --cflags sdl2) "$source_dir/launcher.c" "$source_dir/server_browser.c" "$source_dir/master_browser.c" "$source_dir/ql_worker.c" \
    -o "$1/openvamparena-launcher.x64" $(pkg-config --libs sdl2)
${CC:-cc} -std=c11 -O2 -Wall -Wextra -fPIC -shared \
    $(pkg-config --cflags sdl2 vorbisfile) "$source_dir/weapon_audio.c" \
    -o "$1/ova-audition.x64.so" $(pkg-config --libs sdl2 vorbisfile)
cp -R -- "$source_dir/assets" "$1/launcher-assets"
