#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Install at the root of the Linux client package as play.sh.
set -eu
case "$0" in
    */*) directory=${0%/*}; directory=${directory:-/} ;;
    *) directory=. ;;
esac
root=$(CDPATH='' cd -P -- "$directory" && printf '%s.' "$PWD")
root=${root%.}
cd -- "$root/bin"
launch_ui=0
case "${1-}" in
    ""|--portable) launch_ui=1 ;;
esac
if [ "$#" -eq 1 ]; then
    case "$1" in
        -v|--version) exec ./openvamparena.x64 "$1" ;;
    esac
fi
[ ! -r ../lib/libopenal.so.1 ] || set -- +set s_alDriver ../lib/libopenal.so.1 "$@"
if [ "$launch_ui" = 1 ] && [ -x ./openvamparena-launcher.x64 ]; then
    exec ./openvamparena-launcher.x64 "$@"
fi
cr=$(printf '\r')
case "$root" in
    *'"'*|*"$cr"*|*'
'*)
        printf '%s\n' 'Cannot pass the installation path to the engine: double quotes and line breaks are unsupported.' >&2
        exit 2 ;;
esac
exec ./openvamparena.x64 +set fs_basepath "\"$root\"" "$@"
