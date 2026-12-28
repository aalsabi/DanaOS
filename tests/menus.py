"""Integration tests on a private bus. Use an independent GUI only inside the disposable guest."""
import json, os, pathlib, select, subprocess, sys, time, threading
import dbus, dbus.service, dbus.mainloop.glib
from gi.repository import GLib, Gio
assert os.getenv('DANA_MENU_TEST') == 'isolated'
dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus=dbus.SessionBus()
reg='com.canonical.AppMenu.Registrar'
rp='/com/canonical/AppMenu/Registrar'
iface='com.canonical.dbusmenu'
called=[]
class Example(dbus.service.Object):
    enabled=True
    shown=False
    @dbus.service.method(iface,in_signature='i',out_signature='b')
    def AboutToShow(self,idx):
        assert idx==1
        self.shown=True
        return False
    @dbus.service.method(iface, in_signature='iias',out_signature='u(ia{sv}av)')
    def GetLayout(self, root, depth, keys):
        def node(idx,label,*children,**props):
            return dbus.Struct((idx,dbus.Dictionary(dict(label=label,**props),signature='sv'),
                                dbus.Array(children,signature='v')),signature='ia{sv}av')
        if not self.shown:
            return 1,node(0,'',node(1,'_Edit',**{'children-display':'submenu'}))
        item=node(3,'_Paste',enabled=self.enabled,shortcut=dbus.Array([['Control','V']],signature='as'))
        return 1,node(0,'',node(1,'_Edit',node(2,'_Clipboard',item),
                         node(4,'_Invisible',visible=False),node(5,'',type='separator'),
                         node(6,'_Wrap',**{'toggle-type':'checkmark','toggle-state':1})))
    @dbus.service.method(iface, in_signature='isvu',out_signature='')
    def Event(self, idx, event, data, timestamp):
        called.append((int(idx),str(event)))
    @dbus.service.signal(iface,signature='ui')
    def LayoutUpdated(self,rev,idx):
        pass
class State(dbus.service.Object):
    locked=False
    @dbus.service.method("org.danaos.Compat",in_signature="",out_signature="s")
    def Snapshot(self):
        return json.dumps({"inhibited":self.locked})
stateBus=dbus.SessionBus(private=True)
assert stateBus.request_name("org.danaos.Compat")==dbus.bus.REQUEST_NAME_REPLY_PRIMARY_OWNER
state=State(stateBus,"/Compat")
fixture=Example(bus,'/Demo')
loop=GLib.MainLoop()
thread=threading.Thread(target=loop.run,daemon=True)
thread.start()
import tempfile
runtime=tempfile.TemporaryDirectory()
os.environ.update(XDG_RUNTIME_DIR=runtime.name, WAYLAND_DISPLAY="wayland-test")
p=subprocess.Popen([sys.executable,sys.argv[1]],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
def send(**data):
    print(json.dumps(data),file=p.stdin,flush=True)
def read(epoch,kind):
    until=time.monotonic()+5
    while time.monotonic()<until and select.select([p.stdout],[],[],5)[0]:
        line=p.stdout.readline()
        assert line,'menu process ended'
        row=json.loads(line)
        if row['epoch']==epoch and row['kind']==kind:
            return row
    raise AssertionError((epoch,kind))
def focus(epoch,pid=os.getpid(),key='org.example.Editor',xid=0):
    send(epoch=epoch,app=key,pid=pid,id=9,xid=xid)
try:
    for _ in range(80):
        if bus.name_has_owner(reg):break
        assert p.poll() is None, 'no registrar'
        time.sleep(.04)
    registrar=dbus.Interface(bus.get_object(reg,rp),reg)
    registrar.RegisterWindow(551,'/Demo')
    assert str(registrar.GetMenuForWindow(551)[0])==bus.get_unique_name()
    focus(1,pid=os.getpid()+90000,xid=551)
    assert not read(1,'none')['items']
    focus(2,xid=552)
    assert not read(2,'none')['items']
    focus(3,xid=551)
    menu=read(3,'dbusmenu')
    assert fixture.shown, "The application deferred its submenu until AboutToShow"
    print("PASS lazy submenu despite AboutToShow returning false")
    items=menu['items'][0]['children']
    assert len(items)==3 and items[1]['separator'] and items[2]['checked']
    entry=items[0]['children'][0]
    assert entry['label']=='Paste' and entry['shortcut']=='Ctrl+V'
    send(epoch=3,invoke=entry['token'])
    time.sleep(.25)
    assert called==[(3,'clicked')], called
    fixture.enabled=False
    send(epoch=3,invoke=entry['token'])
    time.sleep(.2)
    fixture.LayoutUpdated(2,0)
    assert not read(3,'dbusmenu')['items'][0]['children'][0]['children'][0]['enabled']
    send(epoch=4,app='',pid=0,id=0)
    send(epoch=3,invoke=entry['token'])
    time.sleep(.2)
    assert len(called)==1
    print('PASS DBusMenu registration, PID/XID checks, nested activation, disabled, hidden, toggles, stale focus')
    state.locked=True
    assert not registrar.GetMenus() and not registrar.GetMenuForWindow(551)[0]
    state.locked=False
    assert len(registrar.GetMenus())==1
    print('PASS registrar redacts menu paths during lock')
    registrar.UnregisterWindow(551)
    app=Gio.Application(application_id='org.example.Menus')
    action=Gio.SimpleAction.new('save',None)
    action.connect('activate',lambda *_:called.append('save'))
    app.add_action(action)
    assert app.register(None)
    root=Gio.Menu()
    sub=Gio.Menu()
    sub.append('_Save','app.save')
    sub.append('No endpoint','win.unknown')
    root.append_submenu('_File',sub)
    conn=app.get_dbus_connection()
    export=conn.export_menu_model('/org/example/Menus/menus/menubar',root)
    focus(5,key=app.get_application_id())
    menu=read(5,'gmenu')
    child=menu['items'][0]['children']
    assert child[0]['enabled'] and not child[1]['enabled']
    send(epoch=5,invoke=child[0]['token'])
    time.sleep(.3)
    assert called[-1]=='save',called
    print('PASS GMenu import, missing action disabled, GAction invoked')
    # Qt's exported path is not necessarily /MenuBar/1.
    qt=Example(bus,'/MenuBar/2')
    focus(6)
    row=read(6,'dbusmenu')['items'][0]['children'][0]['children'][0]
    assert '/MenuBar/2' in row['token']
    send(epoch=6,invoke=row['token'])
    time.sleep(.3)
    assert called[-1]==(3,'clicked')
    ambiguous=Example(bus,'/MenuBar/3')
    focus(7)
    assert not read(7,'none')['items']
    ambiguous.remove_from_connection()
    qt.remove_from_connection()
    print("PASS discovery of numbered Qt menus and rejection of ambiguous exports")

    import socket
    client=socket.socket(socket.AF_UNIX,socket.SOCK_STREAM)
    client.settimeout(2)
    client.connect(os.path.join(runtime.name,'dana-menu-wayland-test'))
    def publish(revision,enabled=True):
        msg=dict(revision=revision,items=[dict(label='File',children=[
            dict(label='Next\u202e Story',id=11,enabled=enabled,shortcut='Ctrl+T'),
            dict(label='Repeat',id=12,checked=True)])])
        client.sendall(json.dumps(msg).encode()+b'\n')
    publish(1)
    focus(8,pid=os.getpid()+1)
    assert not read(8,'none')['items']
    focus(9)
    items=read(9,'waymenu')['items'][0]['children']
    assert items[0]['label']=='Next Story' and items[1]['checked']
    assert json.loads(client.recv(128))=={'accepted':1}
    send(epoch=9,invoke=items[0]['token'])
    assert json.loads(client.recv(128))=={'revision':1,'invoke':11}
    publish(2,False)
    assert not read(9,'waymenu')['items'][0]['children'][0]['enabled']
    assert json.loads(client.recv(128))=={'accepted':2}
    send(epoch=9,invoke=items[0]['token'])
    state.locked=True
    send(epoch=9,invoke=items[1]['token'])
    assert not select.select([client],[],[],.24)[0]
    state.locked=False
    client.sendall(b'{"revision":3,"items":[{"label":"X","children":"bad"}]}\n')
    assert not read(9,'none')['items']
    client.close()
    print("PASS Wayland peer PID, menu updates, click delivery, stale actions, lock and malformed data")
finally:
    p.stdin.close()
    p.wait(timeout=5)
    loop.quit()
    thread.join(2)
    runtime.cleanup()
