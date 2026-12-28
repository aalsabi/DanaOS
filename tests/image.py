#!/usr/bin/python3
"""Stage the rebuilt image, check its boot files and simulate dependency resolution."""
import argparse
import configparser
from pathlib import Path
import subprocess
import tempfile
import tarfile
import tomllib

base = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--simulate', action='store_true', help='Use Debian 13 amd64 APT metadata')
args = parser.parse_args()
log = subprocess.check_output([base/'tools/build-iso', '--prepare-only'], text=True)
config = Path(log.split('New live-build tree at ')[1].splitlines()[0])/'config'
debs = sorted((config/'packages.chroot').glob('*.deb'))
assert len(debs) == 11
assert (config/"packages.chroot/dana-text-data_1.0_amd64.deb").is_file()
assert (config/"packages.chroot/rclone-v1.76.1-linux-amd64.deb").is_file()
assert {"systemd-timesyncd", "tzdata", "unattended-upgrades", "cups", "cups-client",
        "system-config-printer", "orca", "speech-dispatcher-espeak-ng", "tesseract-ocr-ara","tesseract-ocr-eng","python3-sentencepiece","firefox-esr-l10n-ar","gparted", "mtools", "wpasupplicant", "iw", "rfkill", "firmware-iwlwifi", 'firmware-amd-graphics', 'firmware-atheros', 'firmware-brcm80211', 'firmware-intel-graphics', 'firmware-intel-sound', 'firmware-mediatek', 'firmware-nvidia-graphics', 'firmware-realtek', 'firmware-sof-signed', "user-setup", "systemd-resolved", "libnss-resolve", "xfonts-base", "at-spi2-core",
        "dosfstools", "exfatprogs", "ntfs-3g", "xfsprogs", "btrfs-progs", "f2fs-tools",
        "libdbusmenu-glib4","firefox-esr","python3","xdg-utils","nilfs-tools", "udftools", "pipewire-audio", "libspa-0.2-bluetooth", "bluez"} <= set(
    (config/"package-lists/live.list.chroot").read_text().split())
overlay = config/'includes.chroot'
if (base/'artifacts/repository').is_dir():
    assert 'URIs: copy:/usr/share/danaos/repository' in (base/'session/danaos.sources').read_text()
    assert (overlay/'usr/share/danaos/repository/dists/stable/InRelease').is_file()
    assert (overlay/'usr/share/keyrings/danaos-archive-keyring.gpg').is_file()
    assert (overlay/'usr/share/danaos/updates.d/danaos.sources').readlink() == Path('/etc/apt/sources.list.d/danaos.sources')
    assert (base/'session/danaos.sources').read_bytes()==(overlay/'etc/apt/sources.list.d/danaos.sources').read_bytes()
    online = subprocess.check_output([base/'tools/build-iso','--github','--prepare-only'],text=True)
    tree = Path(online.split('New live-build tree at ')[1].splitlines()[0])/'config/includes.chroot'
    expected=(base/'session/danaos.sources').read_text().replace('copy:/usr/share/danaos/repository',
        'https://raw.githubusercontent.com/aalsabi/DanaOS/dana-updates')
    assert (tree/'etc/apt/sources.list.d/danaos.sources').read_text()==expected
    for path in ['usr/share/keyrings/danaos-archive-keyring.gpg','usr/share/danaos/repository/dists/stable/InRelease']:
        assert (tree/path).read_bytes()==(overlay/path).read_bytes()
assert (overlay/'etc/grub.d/06_danaos').is_file()
assert (overlay/'usr/share/plymouth/themes/danaos/danaos.script').is_file()
assert 'ID=danaos' in (overlay/'usr/lib/os-release').read_text()
assert not (overlay/'etc/greetd/config.toml').exists()
assert not (overlay/'var/lib/danaos/setup-needed').exists()
hook = config/'hooks/live/0900-dana.hook.chroot'
subprocess.run(['sh','-n',hook],check=True)
assert all(x in hook.read_text() for x in ('/run/live/medium','boot=live','/run/dana-greetd.toml'))
assert 'DanaOS-QEMU-Dual' in hook.read_text()
kernel = Path('hooks/live/0890-dana-kernel.hook.chroot')
assert not (config/kernel).exists()
hardware = subprocess.check_output([base/'tools/build-iso', '--hardware', '--prepare-only'], text=True)
opt = Path(hardware.split('New live-build tree at ')[1].splitlines()[0])/'config'/kernel
subprocess.run(['sh', '-n', opt], check=True)
assert 'trixie-backports' in opt.read_text() and 'signed-by=' in opt.read_text()
subprocess.run(["sh", "-n", opt.with_name("0950-dana-menu.hook.binary")], check=True)
with tarfile.open(next((overlay/'usr/src').glob('*.tar.gz'))) as archive:
    for path in ('integrations/dana-menu.cjs', 'compat/dana_waymenu.py', 'session/chromium-frame',
                 'kit/backend/qt/disks.cpp','session/services/dana-agent.service',
                 'recovery/packages/dana-session/usr/libexec/danaos/dana-share'):
        assert archive.getmember(path).isfile()
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    for deb in debs:
        subprocess.run(['dpkg-deb','-x',deb,root],check=True)
    helper = root/'usr/libexec/danaos/dana-translate'
    assert helper.is_file() and helper.stat().st_mode & 0o111
    for language in ('ar_en', 'en_ar'):
        model = root/'usr/lib/danaos/text'/language
        assert (model/'model/model.bin').stat().st_size > 10_000_000
        assert (model/'sentencepiece.model').is_file()
    entries = list((root/'usr/share/applications').glob('*.desktop'))
    assert len(entries)==8
    for f in entries:
        config_file = configparser.ConfigParser(interpolation=None,strict=True)
        config_file.read(f)
        app = config_file['Desktop Entry']
        assert (root/'usr/bin'/app['Exec'].split()[0]).is_file(),f
        assert app['Name[ar]'] and app['Icon']==f.stem
        for size in (128, 512):
            icon = root / 'usr/share/icons/hicolor' / f'{size}x{size}' / 'apps' / (f.stem+'.png')
            raw = icon.read_bytes()
            assert raw.startswith(b'\x89PNG\r\n\x1a\n'), icon
            assert raw[16:24] == size.to_bytes(4, 'big') * 2, icon
    for helper in ('dana-share','dana-agent'):
        path = root/'usr/libexec/danaos'/helper
        assert '/usr/lib/dana-apps/'+helper in path.read_text()
        assert (root/'usr/lib/dana-apps'/helper).is_file()
    assert 'chooser_cmd=/usr/libexec/danaos/dana-share' in (root/'etc/xdg/xdg-desktop-portal-wlr/DanaOS').read_text()
    for unit in ("dana-cloud.timer","dana-cloud-session.service","dana-cloud.service","dana-cloud-once.service",'dana-session.target','dana-idle.service','dana-agent.service'):
        assert (root/'usr/lib/systemd/user'/unit).is_file()
    login = tomllib.loads((root/'usr/share/danaos/greetd.toml').read_text())
    assert 'initial_session' not in login
    assert (root/login['default_session']['command'].lstrip('/')).is_file()
    assert 'session-lock' in (root/'usr/share/danaos/wayfire.ini').read_text().splitlines()[1]
    assert not (root/'etc/pam.d').exists()
    print('PASS: rebuilt image, eight entries, helper paths, installed login and boot assets')
    if args.simulate:
        empty = root/'empty-status'
        empty.touch()
        packages = (config/'package-lists/live.list.chroot').read_text().split()
        result = subprocess.check_output(['apt-get','-s','--no-install-recommends','-o',
            'Dir::State::status='+str(empty),'install',*debs,*packages],text=True)
        print('PASS: APT simulation with empty status,',sum(line.startswith('Inst ') for line in result.splitlines()),'packages')
