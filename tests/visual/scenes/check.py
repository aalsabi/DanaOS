import os,sys,tempfile,subprocess,pathlib,struct
from pathlib import Path
with tempfile.TemporaryDirectory() as t:
    root=Path(t)
    for d in ['Desktop','Documents','Music','Downloads','Pictures']:
        (root/d).mkdir()
    (root/'ملاحظة.md').write_text("الحمد لله\n",encoding="utf-8")
    env={**os.environ,"QT_QPA_PLATFORM":"offscreen","HOME":t,"XDG_CONFIG_HOME":t+"/.config","XDG_RUNTIME_DIR":t,"DBUS_SESSION_BUS_ADDRESS":"unix:path="+t+"/none"}
    hashes=set()
    for mode in ("desktop","search","control","wallpaper","menu","notifications","overview"):
        out=root/(mode+".png")
        subprocess.run([sys.argv[1],"--snapshot",str(out),mode],check=True,env=env,timeout=20)
        data=out.read_bytes()
        assert data.startswith(b"\x89PNG") and struct.unpack(">II",data[16:24])==(1920,1080)
        assert data not in hashes
        hashes.add(data)
        print(mode,len(data))
    prefs = root/'.config/DanaOS/Desktop.ini'
    prefs.parent.mkdir(parents=True,exist_ok=True)
    # The search fixture enters a math expression. Disabling calculations
    # removes its answer, leaving the rest of the scene untouched.
    prefs.write_text('[General]\nsearchMath=false\n')
    filtered=root/'filtered.png'
    subprocess.run([sys.argv[1],"--snapshot",str(filtered),"search"],check=True,env=env,timeout=20)
    assert filtered.read_bytes() != (root/'search.png').read_bytes()
    for style in ('default','dark','clear','tinted'):
        prefs.write_text('[General]\niconStyle='+style+'\naccent=violet\n')
        folder=root/('icons-'+style)
        subprocess.run([sys.argv[1],"--icons",str(folder),"512"],check=True,env=env,timeout=20)
        icons=list(folder.glob("org.danaos.*.png"))
        expected = {"Apps", "Camera", "Capture", "Delver", "Disks", "Notes", "Preview", "Settings", "Software"}
        assert {icon.name for icon in icons} == {f"org.danaos.{app}.png" for app in expected}
        for icon in icons:
            data=icon.read_bytes()
            assert struct.unpack(">II",data[16:24])==(512,512)
            assert data not in hashes, (style,icon)
            hashes.add(data)
    for edge in ('bottom','left','right'):
        prefs.write_text('[General]\narabic=true\ndark=true\ndockEdge='+edge+'\ndockOrder=Apps, Delver, Notes\n')
        out=root/(edge+'.png')
        subprocess.run([sys.argv[1],"--snapshot",str(out),"wallpaper"],check=True,env=env,timeout=20)
        data=out.read_bytes()
        assert data not in hashes,edge
        hashes.add(data)
        print('Arabic dark',edge,len(data))
