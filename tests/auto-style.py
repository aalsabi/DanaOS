"""Exercise the actual user profile writer with isolated Flatpak inventories."""
from pathlib import Path
import json, os, subprocess, tempfile

helper = Path(__file__).resolve().parents[1]/'session/dana-flat-style'
with tempfile.TemporaryDirectory() as tmp:
    home = Path(tmp)
    db = home/'installed'
    db.write_text('org.example.Clock\torg.gnome.Platform/x86_64/51\n'
                  'org.kde.kcalc\torg.kde.Platform/x86_64/6.11\n'
                  'org.example.Other\torg.freedesktop.Platform/x86_64/26.08\n'
                  'org.chromium.Chromium\torg.freedesktop.Platform/x86_64/26.08\n'
                  'com.visualstudio.code\torg.freedesktop.Platform/x86_64/26.08\n')
    tool = home/'flatpak'
    tool.write_text('''#!/bin/sh
test "$*" = "list --user --app --columns=application,runtime" || exit 9
exec /bin/cat "$HOME/installed"
''')
    tool.chmod(0o700)
    env = dict(HOME=tmp, PATH=tmp+':/usr/bin:/bin', XDG_CURRENT_DESKTOP='DanaOS',
               XDG_SESSION_TYPE='wayland', XDG_CONFIG_HOME=str(home/'.config'))
    def invoke(*args, desktop='DanaOS'):
        subprocess.run([helper, *args], env={**env,'XDG_CURRENT_DESKTOP':desktop}, check=True)
    apps=home/'.var/app'
    def conf(app):
        return apps/app/'config'
    gtk=conf('org.example.Clock')/'gtk-4.0/gtk.css'
    qt=conf('org.kde.kcalc')/'danaos-light.qss'
    pref=conf('org.chromium.Chromium')/'chromium/Default/Preferences'
    code=conf('com.visualstudio.code')/'Code/User/settings.json'
    invoke('auto','org.example.Clock')
    assert gtk.exists() and 'windowcontrols' in gtk.read_text()
    assert not qt.exists()
    invoke('auto','org.example.Missing')
    assert not conf('org.example.Missing').exists()
    invoke('restore','org.example.Clock')
    assert not gtk.exists()
    invoke('--sync',desktop='Other')
    assert not qt.exists()
    ui=home/'.config/DanaOS/Desktop.ini'
    ui.parent.mkdir(exist_ok=True, parents=True)
    for key in ('autoWindowStyle=false','increaseContrast=true'):
        ui.write_text('[General]\n'+key+'\n')
        invoke('--sync')
        assert not qt.exists() and not pref.exists() and not code.exists()
    ui.unlink()
    invoke('--sync')
    assert not gtk.exists() and qt.is_file()
    assert not conf('org.example.Other').exists()
    assert json.loads(pref.read_text())['browser']['custom_chrome_frame'] is False
    settings=json.loads(code.read_text())
    assert settings['window.titleBarStyle']=='native' and settings['window.menuStyle']=='native'
    assert settings.get('window.menuBarVisibility')=='toggle'
    assert settings.get('window.autoDetectColorScheme') is True
    old=qt.stat().st_ino
    invoke('apply','org.example.Clock')
    assert gtk.exists()
    gtk.write_text('/* user changes */')
    pref.write_text('{"browser":{"custom_chrome_frame":true}}')
    code.write_text('// preferences\n{"window.titleBarStyle": "custom"}')
    invoke('--sync')
    assert not (home/'gtk.css').exists()
    assert qt.stat().st_ino==old and gtk.read_text()=='/* user changes */'
    assert json.loads(pref.read_text())['browser']['custom_chrome_frame'] is True
    assert code.read_text().startswith('// preferences')
    db.write_text('org.kde.kwrite\torg.kde.Platform/x86_64/6.11\ncom.vscodium.codium\tother\n')
    link=conf('org.kde.kwrite')
    link.parent.mkdir()
    link.symlink_to(home)
    invoke('--sync')
    assert not (home/'danaos-light.qss').exists()
    assert (conf('com.vscodium.codium')/'VSCodium/User/settings.json').exists()
    # An existing user file may have exactly the same bytes as our default.
    own = conf('com.vscodium.codium')/'VSCodium/User/settings.json'
    assert json.loads(own.read_text())==settings
    identical = own.read_bytes()
    invoke('restore', 'com.vscodium.codium')
    assert not own.exists()
    own.write_bytes(identical)
    invoke('restore', 'com.vscodium.codium')
    assert own.read_bytes() == identical
    print('PASS automatic Qt, GTK, Chromium, Code, Codium, user overrides, opt-out, contrast and isolation')

# Check the native path independently of which editors happen to be installed.
import runpy
from unittest.mock import patch
with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)/'.config'
    write = runpy.run_path(str(helper))['style']
    with patch.dict(os.environ, HOME=tmp, XDG_CONFIG_HOME=str(folder)):
        for key, name in [('com.visualstudio.code','Code'), ('com.vscodium.codium','VSCodium')]:
            write('apply', key, native=True, automatic=True)
            user = folder/name/'User/settings.json'
            assert json.loads(user.read_bytes())['window.titleBarStyle']=='native'
            assert json.loads(user.read_bytes())==settings
            user.write_text('// user\n{"window.titleBarStyle":"custom"}')
            try:
                write('apply', key, native=True, automatic=True)
            except ValueError:
                pass
            assert user.read_text()=='// user\n{"window.titleBarStyle":"custom"}'
        for app, path in [('com.google.Chrome','google-chrome'),
                          ('com.brave.Browser','BraveSoftware/Brave-Browser'),
                          ('com.microsoft.Edge','microsoft-edge')]:
            write('apply', app, native=True, automatic=True)
            pref=folder/path/'Default/Preferences'
            assert json.loads(pref.read_bytes())['browser']['custom_chrome_frame'] is False
    print('PASS native Code, Codium, Chrome, Brave and Edge profile defaults and JSONC preservation')

with tempfile.TemporaryDirectory() as tmp:
    home=Path(tmp)
    flags=home/'.var/app/com.microsoft.Edge/config/edge-flags.conf'
    version=home/'version'
    version.write_text('159.0.4402.72-1')
    fake=home/'flatpak'
    fake.write_text("""#!/bin/sh
if [ "$4" = '--columns=application,version' ]; then
    printf 'com.microsoft.Edge\\t%s\\n' "$(cat "$HOME/version")"
else
    printf 'com.microsoft.Edge\\torg.freedesktop.Platform/x86_64/25.08\\n'
fi
""")
    fake.chmod(0o700)
    env=dict(HOME=tmp, PATH=tmp+':/usr/bin:/bin',XDG_CURRENT_DESKTOP='DanaOS',XDG_SESSION_TYPE='wayland')
    def sync():
        subprocess.run([helper,'--sync'],env=env,check=True)
    sync()
    assert flags.read_text().strip()=='--no-first-run'
    version.write_text('160.0')
    sync()
    assert not flags.exists()
    version.write_text('159.0.4402.72-1')
    flags.write_text('--my-choice\n')
    sync()
    assert flags.read_text()=='--my-choice\n'
    print('PASS Edge scoped first launch, update and custom flags')
