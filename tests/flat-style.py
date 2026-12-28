import os, pathlib, subprocess, sys, tempfile
helper = pathlib.Path(__file__).resolve().parents[1]/'session/dana-flat-style'
with tempfile.TemporaryDirectory() as temp:
    home = pathlib.Path(temp)
    app = 'org.example.Calc'
    def call(verb, name=app, success=True):
        result = subprocess.run([sys.executable,helper,verb,name],
            env=dict(os.environ,HOME=temp,XDG_CONFIG_HOME=str(home/'.config')),capture_output=True)
        assert (result.returncode==0)==success, (name,result.stderr)
    path=home/'.var/app'/app/'config'
    path.mkdir(parents=True)
    call('apply','../../other',False)
    call('apply')
    call('apply')
    three=path/'gtk-3.0/gtk.css'
    four=path/'gtk-4.0/gtk.css'
    assert 'windowcontrols' in four.read_text() and 'titlebutton' in three.read_text()
    assert 'searchentry' in four.read_text() and 'headerbar' in four.read_text()
    assert 'entry' in three.read_text()
    call('restore')
    assert not three.exists() and not four.exists()
    # Previously managed v1 styles remain removable.
    call('apply')
    for sheet in (three,four):
        sheet.write_bytes(sheet.read_bytes().split(b'\n/* DanaOS window chrome v2 */')[0])
    call('restore')
    assert not three.exists() and not four.exists()
    four.write_text('/* private styles */')
    call('apply',success=False)
    assert not three.exists() and four.read_text()=='/* private styles */'
    four.unlink()
    call('apply')
    four.write_text(four.read_text()+'/* custom */')
    call('restore',success=False)
    assert four.read_text().endswith('/* custom */')
    (path/'gtk-4.0').rename(path/'hold')
    (path/'gtk-4.0').symlink_to(home)
    call('apply',success=False)
    assert not (home/'gtk.css').exists()
    print("PASS reversible per-application GTK style, conflicts, changed files, invalid IDs and symlinks")
    qtapp='org.kde.kcalc'
    config=home/'.var/app'/qtapp/'config'
    call('apply',qtapp)
    dark=config/'danaos-dark.qss'
    light=config/'danaos-light.qss'
    assert dark.is_file() and light.is_file() and dark.read_bytes()!=light.read_bytes()
    assert 'QPushButton' in light.read_text() and 'QMenu' in dark.read_text()
    for sheet in (light,dark):
        assert 'QPushButton#pbEqual' in sheet.read_text() and '#ffa32f' in sheet.read_text()
    assert '#bcc5d1' in dark.read_text() and '#171b23' in dark.read_text()
    writer = 'org.kde.kwrite'
    call('apply',writer)
    assert 'pbEqual' not in (home/'.var/app'/writer/'config/danaos-dark.qss').read_text()
    call('restore',writer)
    assert not (config/'gtk-3.0/gtk.css').exists()
    call('restore',qtapp)
    assert not dark.exists() and not light.exists()
    call('apply',qtapp)
    for sheet in (dark,light):
        sheet.write_bytes(sheet.read_bytes().split(b'/* DanaOS KCalc keys */')[0])
    call('restore',qtapp)
    assert not dark.exists() and not light.exists()
    dark.write_text("custom")
    call('apply',qtapp,False)
    assert dark.read_text()=='custom' and not light.exists()
    dark.unlink()
    dark.symlink_to(home/'outside')
    call('apply',qtapp,False)
    assert not (home/'outside').exists() and not light.exists()
    print("PASS reversible Qt controls, palettes and profile ownership")
