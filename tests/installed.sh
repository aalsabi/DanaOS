#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
(cd artifacts/debs;sha256sum --check SHA256SUMS)
for path in artifacts/debs/*_1.0.0~rebuild1_amd64.deb;do dpkg-deb -x "$path" "$tmp";done
export QT_QPA_PLATFORM=offscreen HOME="$tmp" XDG_RUNTIME_DIR="$tmp" XDG_CONFIG_HOME="$tmp/.config" DBUS_SESSION_BUS_ADDRESS=unix:path="$tmp/absent"
export LD_LIBRARY_PATH="$tmp/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
unset DANA_VIRTUAL_DISPLAY
test -x "$tmp/usr/libexec/danaos/dana-admin"
grep -q 'timer-property=WakeSystem=yes' "$tmp/usr/libexec/danaos/dana-admin"
test -x "$tmp/usr/libexec/danaos/dana-hidden-wifi"
test -x "$tmp/usr/libexec/danaos/dana-idle"
test -x "$tmp/usr/libexec/danaos/dana-lock-monitor"
grep -Fxq 'Type=notify' "$tmp/usr/lib/systemd/user/dana-lock@.service"
sh -n "$tmp/usr/libexec/danaos/dana-idle"
sh -n "$tmp/usr/bin/dana-lock"
test -x "$tmp/usr/libexec/danaos/dana-pair"
cmp session/org.danaos.maintenance.policy "$tmp/usr/share/polkit-1/actions/org.danaos.maintenance.policy"
cmp session/updates.sources "$tmp/usr/share/danaos/updates.sources"
mkdir "$HOME/Documents"
# Use only the extracted template, never the host's session configuration.
mkdir -p "$XDG_CONFIG_HOME/danaos"
sed "s@/usr/share/danaos/@$tmp/usr/share/danaos/@" "$tmp/usr/bin/dana-keymap" >"$tmp/keymap"
printf 'us,fr\n' > "$XDG_CONFIG_HOME/danaos/keyboard"
env -u WAYLAND_DISPLAY sh "$tmp/keymap"
sed 's/^xkb_layout = .*/xkb_layout = us,fr/' "$tmp/usr/share/danaos/wayfire.ini" | cmp - "$tmp/dana-wayfire.ini"
printf 'invalid\nplugins = autostart\n' > "$XDG_CONFIG_HOME/danaos/keyboard"
env -u WAYLAND_DISPLAY sh "$tmp/keymap"
cmp "$tmp/usr/share/danaos/wayfire.ini" "$tmp/dana-wayfire.ini"
printf 'true false -0.5\n' > "$XDG_CONFIG_HOME/danaos/mouse"
printf 'false true 0.2\n' > "$XDG_CONFIG_HOME/danaos/touch"
env -u WAYLAND_DISPLAY sh "$tmp/keymap"
for line in 'mouse_cursor_speed = -0.5' 'touchpad_cursor_speed = 0.2' 'tap_to_click = false' 'natural_scroll = true' 'left_handed_mode = true'; do
    grep -Fxq "$line" "$tmp/dana-wayfire.ini"
done
printf 'false true 0.1;bad\n' > "$XDG_CONFIG_HOME/danaos/mouse"
printf 'false true nonnumeric\n' > "$XDG_CONFIG_HOME/danaos/touch"
env -u WAYLAND_DISPLAY sh "$tmp/keymap"
cmp "$tmp/usr/share/danaos/wayfire.ini" "$tmp/dana-wayfire.ini"
echo 'PASS: bounded mouse and trackpad settings, invalid values retain system template'
test "$(stat -c %a "$tmp/dana-wayfire.ini")" = 600
env -u WAYLAND_DISPLAY DANA_VIRTUAL_DISPLAY=1 sh "$tmp/keymap"
sed '/^plugins = /s/ blur / /' "$tmp/usr/share/danaos/wayfire.ini" | cmp - "$tmp/dana-wayfire.ini"
grep -q 'plugins = .*dana-session .*session-lock' "$tmp/dana-wayfire.ini"
test -x "$tmp/usr/libexec/danaos/dana-cloud"
test -x "$tmp/usr/libexec/danaos/dana-display"
test -x "$tmp/usr/libexec/danaos/dana-menus"
test -x "$tmp/usr/libexec/danaos/dana-flat-style"
test -x "$tmp/usr/libexec/danaos/dana-chromium"
test -r "$tmp/usr/libexec/danaos/dana_waymenu.py"
test -r "$tmp/usr/share/danaos/sdk/dana-menu.cjs"
sh -n "$tmp/etc/chromium.d/dana-frame"
test -r "$tmp/usr/lib/x86_64-linux-gnu/wayfire/libdana-frame.so"
grep -q "Exec=dana-settings sync" "$tmp/usr/share/applications/org.danaos.Settings.desktop"
grep -q "Exec=dana-settings wallet" "$tmp/usr/share/applications/org.danaos.Settings.desktop"
# Check actual package assets and the isolated GIO launcher catalog.
python3 - "$tmp" <<'PY'
import pathlib,sys
root=pathlib.Path(sys.argv[1])
names=dict(Delver="الملفات", Apps="التطبيقات", Notes="الملاحظات", Capture="التقاط الشاشة", Preview="المعاينة", Software="متجر البرامج", Settings="إعدادات النظام", Disks="أداة الأقراص")
for id,ar in names.items():
    n="org.danaos."+id
    desktop=(root/f'usr/share/applications/{n}.desktop').read_text().splitlines()
    assert 'Name[ar]='+ar in desktop,(id,ar,desktop)
    for size,folder in [(128,'icons'),(512,'icons-hidpi')]:
        path=f'usr/share/icons/hicolor/{size}x{size}/apps/{n}.png'
        assert (root/path).read_bytes()==pathlib.Path(f'packaging/{folder}/{n}.png').read_bytes()
import subprocess,os
env=dict(os.environ,XDG_DATA_HOME=str(root/'usr/share'),XDG_DATA_DIRS=str(root/'usr/share'),PATH=str(root/'usr/bin')+':'+os.environ['PATH'])
out=subprocess.check_output([root/'usr/bin/dana-apps','--list-ar'],env=env,text=True,timeout=12)
for id,ar in names.items():
    if id!='Apps':assert 'org.danaos.'+id+'.desktop\t'+ar in out,(id,out)
print('PASS: 8 Arabic desktop names, 16 packaged PNG files and DanaKit launcher')
PY
for helper in dana-agent dana-share;do
    test -x "$tmp/usr/libexec/danaos/$helper"
    LD_LIBRARY_PATH="$tmp/usr/lib/dana-apps:$LD_LIBRARY_PATH" ldd "$tmp/usr/lib/dana-apps/$helper" >"$tmp/linked"
    grep -F "$tmp/usr/lib/dana-apps/libDanaKit.so.1" "$tmp/linked"
    if grep -F 'not found' "$tmp/linked";then exit 1;fi
done
ldd "$tmp/usr/bin/dana-shell" | grep -F "$tmp/usr/lib/x86_64-linux-gnu/libDanaKitDesktop.so.1"
for file in "$tmp"/usr/bin/*;do
 if [[ $(head -c 4 "$file") == $'\x7fELF' ]];then
  if [[ ${file##*/} == dana-apps ]]; then
   readelf -d "$file" | grep -F '[$ORIGIN/../lib/dana-apps]'
   env -u LD_LIBRARY_PATH ldd "$file" | grep -F '/lib/dana-apps/libDanaKit.so.1'
   continue
  fi
  if readelf -d "$file" | grep -E 'RPATH|RUNPATH';then echo "Unexpected rpath: $file";exit 1;fi
  if ldd "$file"|grep 'not found';then exit 1;fi
 fi
done
"$tmp/usr/bin/dana-shell" --snapshot "$tmp/desktop.png" desktop
test -s "$tmp/desktop.png"
cmake -S examples/Editor -B "$tmp/sdk" -G Ninja -DCMAKE_PREFIX_PATH="$tmp/usr"
cmake --build "$tmp/sdk"
