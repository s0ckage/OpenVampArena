#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail

[[ ${OVA_BUILD_RUN:-} =~ ^[0-9]+$ ]]
work=$(mktemp -d "${RUNNER_TEMP:?}/ova-runtime.XXXXXXXX")
out="$RUNNER_TEMP/ova-runtime-evidence"
mkdir -- "$out" "$work/assets" "$work/native" "$work/inputs"
cd "$work/inputs"

baseline='OpenVampArena-0.9.8.5-e5a6dd5d-Linux-x64-Client.tar.gz'
gh release download v0.9.8.5-test-e5a6dd5d --repo "$GITHUB_REPOSITORY" --pattern "$baseline"
printf '%s  %s\n' 'a7550d8955e2fefe4b78406430023c023e9b8182d9935171dfa096304c8bac62' "$baseline" | sha256sum --check
tar -xf "$baseline" -C "$work/assets"

read -r artifact digest < <(gh api "repos/$GITHUB_REPOSITORY/actions/runs/$OVA_BUILD_RUN/artifacts" \
    --jq '.artifacts[] | select(.name == "OpenVampArena-Linux-x64-build" and .expired == false) | [.id,.digest] | @tsv')
gh api "repos/$GITHUB_REPOSITORY/actions/artifacts/$artifact/zip" > native.zip
printf '%s  %s\n' "${digest#sha256:}" native.zip | sha256sum --check
unzip -q native.zip
tar -xf ova-linux-x64.tar.gz -C "$work/native"
gh api "repos/$GITHUB_REPOSITORY/actions/runs/$OVA_BUILD_RUN" --jq '.head_sha' > "$out/source-commit.txt"

python3 - "$work" <<'PYTHON'
from pathlib import Path
import sys
from zipfile import ZipFile

root = Path(sys.argv[1])
archive = root / "assets/openvamparena/pak_ova_gamecode.pk3"
patch = archive.with_suffix(".replacement")
native = root / "native/bin"
with ZipFile(archive) as old, ZipFile(patch, "w") as new:
    for member in old.infolist():
        if member.filename in ("vm/qagame.qvm", "vm/cgame.qvm", "vm/ui.qvm"):
            content = (native / member.filename).read_bytes()
        else:
            content = old.read(member)
        new.writestr(member, content)
patch.replace(archive)
PYTHON

unset GH_TOKEN
export LIBGL_ALWAYS_SOFTWARE=1 SDL_AUDIODRIVER=dummy ALSOFT_DRIVERS=null
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.x86_64.json
modes=(0 1 2)
renderers=(vulkan opengl opengl2)

for i in "${!renderers[@]}"; do
    renderer=${renderers[i]}
    profile="$out/$renderer"
    game="$profile/openvamparena"
    mkdir -p -- "$game"
    cat > "$game/q3config.cfg" <<'CFG'
seta ova_assetSetupDone 1
seta ova_namePromptDone 1
seta ova_titleIntroDone 1
CFG
    cat > "$game/runtime-qa.cfg" <<'CFG'
set activeAction ""
wait 30
frameTrace 250
wait 270
frameTrace save
screenshotJPEG runtime
wait 5
quit
CFG
    (
        cd "$work/native/bin"
        timeout -k 5 100 xvfb-run -a -s '-screen 0 800x600x24' ./openvamparena.x64 \
            +set fs_basepath "$work/assets" +set fs_homepath "$profile" \
            +set fs_game openvamparena +set fs_basegame baseoa +set ova_assetMode oa \
            +set cl_renderer "$renderer" +set r_allowSoftwareGL 1 +set r_mode 4 +set r_fullscreen 0 \
            +set net_enabled 0 +set s_initsound 0 +set developer 1 +set logfile 2 +set com_maxfps 125 \
            +set com_busyWait "${modes[i]}" +set activeAction 'exec runtime-qa.cfg' +map oa_dm1
    ) >"$profile/stdout.log" 2>&1
    grep -F "Active renderer: $renderer" "$game/qconsole.log"
    test -s "$game/screenshots/runtime.jpg"
    python3 - "$game" "${modes[i]}" <<'PYTHON'
import csv
from pathlib import Path
import sys
from statistics import median

(trace,) = (Path(sys.argv[1]) / "qa").glob("frame-trace-*.csv")
with trace.open() as stream:
    rows = list(csv.DictReader(stream))
assert len(rows) == 250
assert all(row["limiter_precise"] == "1" and row["limiter_wait_mode"] == sys.argv[2] for row in rows)
print("Median interval (microseconds):", median(int(row["interval_us"]) for row in rows[1:]))
PYTHON
done
