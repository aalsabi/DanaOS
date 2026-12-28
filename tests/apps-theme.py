"""Run DanaKit Apps against isolated applications and desktop preferences."""
import json, os, subprocess, tempfile
from pathlib import Path

base = Path(__file__).resolve().parents[1]
exe = base/'apps/Apps/dana-apps'
app_id = 'org.danaos.Apps'
entry = base / 'apps/Apps' / (app_id + '.desktop')
assert 'StartupWMClass=' + app_id in entry.read_text()
assert app_id in json.loads((entry.parent/'default-settings.json').read_text())['dock.pinned']
config = (base/'session/wayfire.ini').read_text()
assert 'blur' in config.split('plugins = ')[1].splitlines()[0].split()
assert 'app_id is "' + app_id + '"' in config
linked = subprocess.check_output(['ldd', exe], text=True)
assert 'libDanaKit.so.1' in linked and 'libgtk' not in linked and 'not found' not in linked
with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    env = dict(os.environ, HOME=d, XDG_CONFIG_HOME=d, XDG_CACHE_HOME=d, XDG_DATA_HOME=d, XDG_DATA_DIRS=d,
               XDG_RUNTIME_DIR=d, QT_QPA_PLATFORM='offscreen', DBUS_SESSION_BUS_ADDRESS='unix:path=/nonexistent',
               LD_LIBRARY_PATH=str(base/'recovery/packages/libdanakit1/usr/lib/x86_64-linux-gnu'))
    (root/'applications').mkdir()
    (root/'applications/org.danaos.Notes.desktop').write_text(
        '[Desktop Entry]\nType=Application\nName=DanaNotes\nName[ar]=ملاحظات دانة\nExec=/bin/true\nIcon=app:notes\n')
    (root/'danaos').mkdir()
    icons=root/'icons/hicolor/128x128/apps'
    icons.mkdir(parents=True)
    (icons/'external.png').write_bytes((base/'packaging/icons/org.danaos.Preview.png').read_bytes())
    entries = {'org.danaos.Delver':('Delver','الملفات'),'foot':('Foot','الطرفية'),
               'footclient':('Foot Client','عميل الطرفية'),'foot-server':('Foot Server','خادم الطرفية'),
               'firefox-esr':('Firefox','فايرفوكس'),'org.example.Foreign':('Foreign','عنوان عربي'),
               'org.gnome.clocks':('Clocks','الساعات')}
    for key,(title,translation) in entries.items():
        arabic = 'عنوان عربي' if key=='org.example.Foreign' else title
        (root/'applications'/(key+'.desktop')).write_text(
            f'[Desktop Entry]\nType=Application\nName={title}\nName[ar]={arabic}\nIcon=external\nExec=/bin/true\n')
    out=subprocess.check_output([exe,'--list-ar'],env=env,timeout=8,text=True)
    for key,(_,arabic) in entries.items():
        assert key+'.desktop\t'+arabic in out, (key,out)
    for mode,lang in [('dark','en'),('light','ar')]:
        (root/'danaos/settings.json').write_text(json.dumps(dict(language=lang,appearance=mode)))
        image = root/(mode+'.png')
        output = subprocess.check_output([exe,'--snapshot',image],env=env,timeout=8,text=True)
        assert 'search=1' in output and f'dark={int(mode=="dark")}' in output
        assert image.read_bytes().startswith(b'\x89PNG')
    (root/'DanaOS').mkdir(exist_ok=True)
    variants=set()
    for style,color in [('default','blue'), ('dark','blue'), ('clear','blue'), ('tinted','blue'), ('tinted','rose')]:
        (root/'DanaOS/Desktop.ini').write_text(f'[General]\niconStyle={style}\naccent={color}\n')
        subprocess.run([exe,'--snapshot',root/'external.png'],env=env,timeout=8,check=True)
        variants.add((root/'external.png').read_bytes())
    assert len(variants)==5, 'External icons did not follow style or accent'
    (root/'DanaOS/Desktop.ini').unlink()
    (root/'danaos/settings.json').write_text(json.dumps(dict(language='ar',appearance='light',
            arabicAppNames=['org.example.Foreign.desktop=محرر الصور','foot.desktop=طرفية مخصصة']),ensure_ascii=False))
    subprocess.run([exe,'--snapshot',root/'alias.png'],env=env,timeout=8,check=True)
    assert (root/'alias.png').read_bytes() != (root/'light.png').read_bytes(), 'Apps ignored Arabic aliases'
    (root/'danaos/settings.json').write_text(json.dumps(dict(language='en',appearance='dark',reduceTransparency=True)))
    subprocess.run([exe,'--snapshot',root/'solid.png'],env=env,timeout=8,check=True)
    (root/'danaos/settings.json').write_text(json.dumps(dict(language='en',appearance='dark',appsList=True)))
    subprocess.run([exe,'--snapshot',root/'list.png'],env=env,timeout=8,check=True)
    assert (root/'list.png').read_bytes() != (root/'dark.png').read_bytes(), "Apps ignored list mode"
    assert (root/'solid.png').read_bytes() != (root/'dark.png').read_bytes()
    assert (root/'light.png').read_bytes() != (root/'dark.png').read_bytes()
print('PASS: DanaKit, light/dark, Arabic/English, search, category and list controls')
