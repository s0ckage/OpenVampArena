#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Install at the root of the Linux Dedicated package as run-server.sh.
set -eu
package_dir=$(CDPATH='' cd -P -- "$(dirname -- "$0")" && pwd)
server="$package_dir/bin/openvamparena.ded.x64"
if [ "$#" -eq 1 ]; then
    case "$1" in
        -v|--version) exec "$server" "$1" ;;
    esac
fi

# The engine joins argv before parsing +set commands. Preserve path boundaries
# through that second parse, including literal + characters in directory names.
cr=$(printf '\r')
quote_path() {
    case "$1" in
        *'"'*|*"$cr"*|*'
'*)
            printf '%s\n' 'Cannot pass a path containing double quotes or line breaks to the Dedicated engine.' >&2
            return 2 ;;
    esac
    printf '"%s"' "$1"
}

basepath=$(quote_path "$package_dir")
private_dir="$package_dir-private-ql"
if [ "${1:-}" = race ] || { [ "$#" -eq 0 ] && [ ! -f "$private_dir/private-ql-maps.json" ]; }; then
    if [ "$#" -gt 0 ]; then shift; fi
    exec python3 -I -B "$package_dir/runtime/mapgen/src/start_server.py" race --dedicated --port 27960 "$@"
fi
if [ -f "$private_dir/private-ql-maps.json" ]; then
    if [ "$#" -eq 0 ]; then set -- +map campgrounds; fi
    set -- +set sv_ovaAssetPolicy ql +set fs_ovaPrivateQLPath "$private_dir" "$@"
fi
remaining=$#
while [ "$remaining" -gt 0 ]; do
    if [ "$remaining" -ge 3 ] && [ "$1" = +set ]; then
        case "$2" in
            fs_ovaPrivateQLPath|fs_basepath|fs_homepath|fs_homeconfigpath|fs_homedatapath|fs_homestatepath)
                case "$3" in
                    \"*\") value=$3 ;;
                    *) value=$(quote_path "$3") ;;
                esac
                set -- "$@" "$1" "$2" "$value"
                shift 3
                remaining=$((remaining - 3))
                continue ;;
        esac
    fi
    set -- "$@" "$1"
    shift
    remaining=$((remaining - 1))
done
exec "$server" +set fs_basepath "$basepath" +set fs_basegame baseoa +set fs_game openvamparena +set dedicated 1 +set sv_pure 1 +exec modules/server.cfg "$@"
