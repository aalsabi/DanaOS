#!/bin/bash
# Only for the fresh, isolated DanaOS QEMU lab. No real accounts.
set -euo pipefail
test "$(hostname)" = dana-lab
test "$(systemd-detect-virt)" = kvm
test "$HOME" = /home/lab
test "$(id -un)" = lab
test "${DANA_TEST_GUEST:-}" = yes
test "$(lsblk -nd -o SERIAL /dev/sda)" = DANA-QA-USB
bin=$(realpath "${1:?dana-vm-operations path}")
test -x "$bin"
umask 077
systemctl --user is-active dana-cloud-session.service dana-cloud.timer
cfg="$HOME/.config/danaos/cloud"
key="$XDG_RUNTIME_DIR/dana-cloud/unlock"
test ! -e "$cfg/pair.conf"
test ! -e "$cfg/enabled"
test ! -e "$key"
mkdir /tmp/dana-cloud-fixture
mkdir -p "$cfg"
a=/tmp/dana-cloud-fixture/apple/DanaOS/Sync
g=/tmp/dana-cloud-fixture/google/DanaOS/Sync
mkdir -p "$a" "$g"
printf 'من آي كلاود\n' >"$a/one"
printf 'from drive\n' >"$g/two"
head -c 32 /dev/urandom |base64 >"$key"
printf '[apple]\ntype = alias\nremote = /tmp/dana-cloud-fixture/apple\n[google]\ntype = alias\nremote = /tmp/dana-cloud-fixture/google\n' >"$cfg/pair.conf"
rclone --config "$cfg/pair.conf" --password-command "cat $key" config encryption set
grep -q RCLONE_ENCRYPT "$cfg/pair.conf"
"$bin" cloud enable
for n in {1..30};do grep -sq '"done"' "$cfg/status.json" && break; sleep 1;done
cmp "$a/one" "$g/one"
cmp "$a/two" "$g/two"
echo 'PASS initial service transfer both ways'
systemctl --user restart dana-cloud.timer
systemctl --user list-timers dana-cloud.timer --no-pager
echo 'scheduled transfer' >"$g/new"
for n in {1..80};do test ! -e "$a/new" || break;sleep 1;done
cmp "$g/new" "$a/new"
systemctl --user start dana-cloud.service
echo 'PASS real timer activation'
"$bin" cloud pause
echo 'manual transfer' >"$a/manual"
systemctl --user start dana-cloud.service
test ! -e "$g/manual"
"$bin" cloud once
for n in {1..15};do test ! -e "$g/manual" || break;sleep 1;done
cmp "$a/manual" "$g/manual"
systemctl --user start dana-cloud-once.service
test ! -e "$cfg/enabled"
echo 'PASS manual service while paused'
systemctl --user restart dana-cloud-session.service
test ! -e "$key"
echo 'PASS session key removed by systemd'
