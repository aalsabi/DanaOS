"""Drive the actual guard with a disposable wlr-randr replacement. No outputs are changed."""
import json, subprocess, sys, tempfile, time
from pathlib import Path
helper=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[1]/"session/dana-display"
assert helper.is_file(), "No display watchdog is installed"
with tempfile.TemporaryDirectory() as name:
    root=Path(name)
    tool=root/"wlr-randr"
    tool.write_text("""#!/usr/bin/python3
import sys, json
from pathlib import Path
f=Path('display.json')
a=sys.argv[1:]
if a==['--json']:
    print(f.read_text())
else:
    row=json.loads(f.read_text())[0]
    assert a[a.index('--output')+1]==row['name']
    row['transform']=a[a.index('--transform')+1]
    row['scale']=float(a[a.index('--scale')+1])
    x,y=a[a.index('--pos')+1].split(',')
    row['position']=dict(x=int(x), y=int(y))
    f.write_text(json.dumps([row]))
""")
    tool.chmod(0o700)
    state=root/'display.json'
    env=dict(PATH=str(root)+':/usr/bin',XDG_RUNTIME_DIR=name)
    old=dict(name='Test-1',serial='a',enabled=True,scale=1,position=dict(x=-800,y=0),transform='normal',
             modes=[dict(width=800,height=600,refresh=60,current=True)])
    new=dict(mode='800x600@60.000Hz',scale=1.25,x=0,y=12,transform='90')
    def start():
        state.write_text(json.dumps([old]))
        p=subprocess.Popen([sys.executable,helper,json.dumps(old),json.dumps(new)],cwd=root,
                           stdin=subprocess.PIPE,stdout=subprocess.PIPE,env=env)
        assert p.stdout.readline()==b'APPLIED\n'
        assert json.loads(state.read_text())[0]['transform']=='90'
        return p
    for choice in (b'K',b'R',b'',b'?'):
        with start() as p:
            p.stdin.write(choice)
            p.stdin.close()
            assert p.wait(timeout=5)==0
            end=json.loads(state.read_text())[0]
            if choice==b'K':
                assert end['scale']==1.25 and end['position']==dict(x=0,y=12)
            else:
                assert end==old
    print('PASS keep, revert, lost settings process and invalid reply')
    with start() as p:
        replacement=dict(old,serial='b',scale=2)
        state.write_text(json.dumps([replacement]))
        p.stdin.close()
        assert p.wait(timeout=5)!=0 and json.loads(state.read_text())==[replacement]
    print('PASS hot-plug replacement left untouched')
    with start() as p:
        begin=time.monotonic()
        assert p.wait(timeout=21)==0
        assert 14<time.monotonic()-begin<21 and json.loads(state.read_text())==[old]
    print('PASS automatic rollback with no input')
