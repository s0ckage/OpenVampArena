#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Read-only audit of the host and OVA or Vampire Slayer service candidates.
set -eu
export LC_ALL=C

printf '\nSystem and resources\n'
date -Is
uname -srmo
cat /etc/os-release
uptime
systemctl is-system-running || :
df -hT / /home/codex /dev/shm
free -m
getconf _NPROCESSORS_ONLN

printf '\nPackage health and restart markers\n'
dpkg --audit
apt-mark showhold
for marker in /run/reboot-required /run/reboot-required.pkgs; do
    if [ -r "$marker" ]; then cat "$marker"; fi
done
dpkg-query -W -f='${db:Status-Abbrev} ${Package} ${Version}\n' 'linux-image*' | awk '$1=="ii"'
find /var/lib/apt/lists -maxdepth 1 -name '*InRelease' -printf '%TY-%Tm-%Td %TH:%TM %f\n'
apt-get -s upgrade | awk '/^Inst / || /^Conf / || /upgraded, .* newly installed/'

printf '\nSSH, network and log rotation\n'
id -un
id -Gn
loginctl show-user codex -p Linger
ip -br addr show
ip route show default
for unit in ssh.service sshd.service nftables.service ufw.service firewalld.service fail2ban.service logrotate.timer; do
    systemctl show "$unit" -p Id -p LoadState -p UnitFileState -p ActiveState -p Result || :
done
systemctl list-timers --all --no-legend logrotate.timer
ss -H -ltn 'sport = :22'

printf '\nOpenVampArena and Vampire Slayer candidate units\n'
for scope in system user; do
    list=$(systemctl "--$scope" list-units --all --type=service --no-legend --plain || :)
    registered=$(systemctl "--$scope" list-unit-files --type=service --no-legend || :)
    printf '%s\n%s\n' "$list" "$registered" |
        awk 'tolower($1) !~ /overboom/ && tolower($1) ~ /(^|[_.@-])(ova|openvamparena|vamp|vampire|slayer)([_.@-]|$)/ {print $1}' |
        sort -u | while IFS= read -r unit; do
        printf '\n%s %s\n' "$scope" "$unit"
        systemctl "--$scope" show "$unit" -p Id -p LoadState -p UnitFileState -p ActiveState -p Result \
            -p Restart -p NRestarts -p MainPID -p User -p WorkingDirectory -p FragmentPath
        pid=$(systemctl "--$scope" show "$unit" -p MainPID --value)
        if [ "$pid" -gt 0 ]; then
            ps -o pid,user,comm,etimes,%cpu,%mem -p "$pid"
            ss -H -lunp | awk -v marker="pid=$pid," 'index($0,marker)'
        fi
    done
done

printf '\nOVA delivery archives\n'
find /home/codex -maxdepth 2 -type f \( -name 'OpenVampArena-*.zip' -o -name 'OpenVampArena-*.tar.gz' \) -printf '%p %s\n'
