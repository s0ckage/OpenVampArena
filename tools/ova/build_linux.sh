#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 || -e "$1" ]]; then
    printf '%s\n' 'Usage: build_linux.sh NEW_OUTPUT_DIRECTORY' >&2
    exit 2
fi
if [[ $(uname -sm) != 'Linux x86_64' ]]; then
    printf '%s\n' 'This recipe targets native Linux x86_64.' >&2
    exit 2
fi
source_dir=$(cd -- "$(dirname -- "$0")/../.." && pwd)
header="$source_dir/code/qcommon/ova_net_profile.h"
netcode_profile=${OVA_NETCODE_PROFILE:-}
if [[ -z "$netcode_profile" ]]; then
    tick=$(awk '$1 == "#define" && $2 == "OVA_NET_TICK_HZ" {print $3}' "$header")
    snapshots=$(awk '$1 == "#define" && $2 == "OVA_NET_SNAPSHOT_HZ" {print $3}' "$header")
    netcode_profile="$tick/$snapshots"
fi
case "$netcode_profile" in
    20/40|40/40|50/40|50/50|60/60|100/50|100/100|125/125) ;;
    *) printf 'Unsupported OVA network profile: %s\n' "$netcode_profile" >&2; exit 2 ;;
esac

mkdir -p -- "$1"
output=$(cd -- "$1" && pwd)
mkdir -- "$output/bin"

options=(USE_SDL=1 USE_OPENGL=1 USE_OPENGL2=1 USE_VULKAN=1 USE_RENDERER_DLOPEN=1
    USE_CURL=1 USE_CURL_DLOPEN=1 BUILD_CLIENT=1 BUILD_SERVER=1)
net_rate=${OVA_NET_RATE:-$(awk '$1 == "#define" && $2 == "OVA_NET_RATE" {print $3}' "$header")}
net_packets=${OVA_NET_CLIENT_PACKETS:-$(awk '$1 == "#define" && $2 == "OVA_NET_CLIENT_PACKETS" {print $3}' "$header")}
net_dup=${OVA_NET_PACKET_DUP:-$(awk '$1 == "#define" && $2 == "OVA_NET_PACKET_DUP" {print $3}' "$header")}
case "$net_rate" in 25000|50000|75000|100000) ;; *) printf '%s\n' 'Unsupported OVA rate limit.' >&2; exit 2 ;; esac
case "$net_packets" in 100|125|150) ;; *) printf '%s\n' 'Unsupported OVA client packet limit.' >&2; exit 2 ;; esac
case "$net_dup" in 1|2) ;; *) printf '%s\n' 'Unsupported OVA usercmd redundancy.' >&2; exit 2 ;; esac
compiler="gcc -DOVA_NET_TICK_HZ=${netcode_profile%/*} -DOVA_NET_SNAPSHOT_HZ=${netcode_profile#*/}"
compiler+=" -DOVA_NET_RATE=$net_rate -DOVA_NET_CLIENT_PACKETS=$net_packets -DOVA_NET_PACKET_DUP=$net_dup"
if [[ -n ${OVA_CURL_INCLUDE:-} ]]; then
    test -r "$OVA_CURL_INCLUDE/curl/curl.h"
    compiler+=" -I$OVA_CURL_INCLUDE"
fi
case ${OVA_QL_OWNER_TEST:-0} in
    0) ;;
    1) compiler+=" -DOVA_QL_OWNER_TEST=1" ;;
    *) printf '%s\n' 'Invalid OVA_QL_OWNER_TEST value.' >&2; exit 2 ;;
esac
case ${OVA_DISABLE_LOCAL_QL:-0} in
    0) ;;
    1)
        if [[ ${OVA_QL_OWNER_TEST:-0} != 0 ]]; then
            printf '%s\n' 'The local Steam provider is disabled for this build.' >&2
            exit 2
        fi
        compiler+=" -DOVA_DISABLE_LOCAL_QL=1"
        ;;
    *) printf '%s\n' 'Invalid OVA_DISABLE_LOCAL_QL value.' >&2; exit 2 ;;
esac
printf '%s\n' "${OVA_QL_OWNER_TEST:-0}" > "$output/QL_OWNER_TEST"
printf '%s\n' "${OVA_DISABLE_LOCAL_QL:-0}" > "$output/LOCAL_QL_DISABLED"
options+=("CC=$compiler")
printf '%s\n' "$netcode_profile" > "$output/NETCODE_PROFILE"
printf 'rate=%s\nclient_packets=%s\npacketdup=%s\n' "$net_rate" "$net_packets" "$net_dup" > "$output/NETCODE_PARAMETERS"
make -C "$source_dir" -j "${OVA_BUILD_JOBS:-4}" "${options[@]}" \
    BUILD_DIR="$output/engine" 2>&1 | tee "$output/engine.log"
make -C "$source_dir/gamecode" -j "${OVA_BUILD_JOBS:-4}" \
    BUILD_DIR="$output/gamecode" 2>&1 | tee "$output/gamecode.log"

engine="$output/engine/release-linux-x86_64"
cp "$engine"/openvamparena{,.ded}.x64 "$engine"/openvamparena_{opengl,opengl2,vulkan}_x86_64.so "$output/bin/"
cp -r "$output/gamecode/vm" "$output/bin/vm"
install -D -m 644 -- "$source_dir/code/thirdparty/bearssl/LICENSE.txt" "$output/bin/LICENSES/BearSSL.txt"
tools="$source_dir/tools/ova"
if [[ -f "$tools/launcher/build_linux.sh" ]]; then
    sh "$tools/launcher/build_linux.sh" "$output/launcher"
    install -m 755 -- "$output/launcher/openvamparena-launcher.x64" "$output/bin/"
    cp -R -- "$output/launcher/launcher-assets" "$output/bin/"
    install -D -m 644 -- "$tools/launcher/copy_legacy_profile.py" "$output/bin/tools/ova/copy_legacy_profile.py"
fi
install -m 755 -- "$tools/run_linux_client.sh" "$output/play.sh"
install -m 755 -- "$tools/run_linux_dedicated.sh" "$output/run-server.sh"
if [[ ${OVA_DISABLE_LOCAL_QL:-0} == 0 ]]; then
    install -D -m 644 -- "$tools/references/torso-motion-reference.md3" "$output/bin/tools/ova/references/torso-motion-reference.md3"
    cp -- "$tools"/author_motion_profile_*.py "$tools/author_local_taunts.py" "$tools/prepare_local_maps.py" "$tools/local_map_layout.json" \
        "$tools/prepare_local_assets.py" "$tools/prepare_local_hq.py" "$tools/prepare_hq_models.py" \
        "$tools/prepare_ql_weapon_materials.py" "$tools/audit_map_resources.py" \
        "$tools/local_asset_cache.py" "$tools/local_finger_taunts.py" "$tools/prepare_taunt_model.py" "$tools/author_oa_taunt_model.py" \
        "$tools/author_major_taunts.py" "$tools/md3_clips.py" "$tools/reduce_player_md3.py" \
        "$tools/author_local_articulated.py" "$tools/author_local_offensive.py" "$tools/approved_come_here.py" "$tools/bake_articulated_motion.py" "$tools"/retarget_*.json "$tools/torso_motion.py" "$tools/torso_motion_reference.json" "$tools/repair_taunt_edges.py" "$tools/come_here_controls.json" "$tools/taunt_lod_transfer.py" "$tools/author_local_come_here.py" \
        "$tools/md3_articulation.py" \
        "$tools/md3_motion_bind.py" \
        "$tools/rigid_motion.py" \
        "$tools/taunt_choreography.py" \
        "$tools/audit_md3_motion.py" \
        "$tools/approved_articulated_motion.py" \
        "$tools/articulated_offensive_motion.py" \
        "$tools/ARTICULATED_MOTION_PROVENANCE.md" \
        "$output/bin/tools/ova/"
fi
(
    cd -- "$output/bin"
    files=(openvamparena* vm/*.qvm LICENSES/BearSSL.txt)
    if [[ -d launcher-assets ]]; then
        files+=(launcher-assets/*.bmp launcher-assets/NotoSans-OFL.txt)
    fi
    if [[ ${OVA_DISABLE_LOCAL_QL:-0} == 0 ]]; then
        files+=(tools/ova/*.py tools/ova/ARTICULATED_MOTION_PROVENANCE.md)
    elif [[ -f tools/ova/copy_legacy_profile.py ]]; then
        files+=(tools/ova/copy_legacy_profile.py)
    fi
    sha256sum "${files[@]}" > SHA256SUMS
    for file in openvamparena*; do
        printf '\n%s\n' "$file"
        ldd "$file"
    done > DEPENDENCIES.txt
    if grep -q 'not found' DEPENDENCIES.txt; then
        exit 1
    fi
)

