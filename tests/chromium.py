"""Exercise Debian browser startup rules with disposable profiles only."""
from pathlib import Path
import json,os,subprocess,tempfile

src=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as t:
    home=Path(t)
    root=home/'.config/chromium'
    env=dict(HOME=t,XDG_CURRENT_DESKTOP='DanaOS',XDG_SESSION_TYPE='wayland',PATH='/usr/bin:/bin')
    hook=home/'test-hook'
    hook.write_text((src/'session/chromium-frame').read_text().replace('/usr/libexec/danaos/dana-chromium',str(src/'session/dana-chromium')))
    def start(*args,**values):
        subprocess.run(['/bin/sh',hook,*args],env={**env,**values},check=True)
    start(XDG_CURRENT_DESKTOP='Other')
    start(XDG_SESSION_TYPE='x11')
    start('--user-data-dir=/tmp/ignored')
    assert not root.exists()
    start()
    p=root/'Default/Preferences'
    assert json.loads(p.read_text())=={'browser':{'custom_chrome_frame':False}}
    assert p.stat().st_mode & 0o077==0
    p.write_text('{"browser":{"custom_chrome_frame":true}}')
    p2=root/'Profile 1/Preferences'
    p2.parent.mkdir()
    original='{"browser":{"show_home_button":true},"locale":"ar"}'
    p2.write_text(original)
    lock=root/'SingletonLock'
    lock.symlink_to('host-123')
    start()
    assert p2.read_text()==original
    lock.unlink()
    start()
    assert json.loads(p.read_text())['browser']['custom_chrome_frame'] is True
    changed=json.loads(p2.read_text())
    assert changed=={'browser':{'show_home_button':True,'custom_chrome_frame':False},'locale':'ar'}
    before=p2.stat()
    start()
    assert p2.stat().st_ino==before.st_ino
    p2.write_text('{')
    start()
    assert p2.read_text()=='{'
    p2.unlink()
    dst=home/'safe'
    dst.write_text('{}')
    p2.symlink_to(dst)
    start()
    assert dst.read_text()=='{}' and p2.is_symlink()
    (root/'Profile 2').symlink_to(home)
    start()
    assert not (home/'Preferences').exists()
print('PASS native Chromium frames, custom paths, explicit choices, active profiles, corruption and symlinks')
