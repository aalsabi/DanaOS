"""Run only with dbus-run-session on a private test bus without desktop services."""
import json, os, subprocess, sys, threading
from gi.repository import Gio, GLib
assert os.environ.get("DBUS_SESSION_BUS_PID") or os.environ.get("DANA_PRIVATE_BUS")=="yes"
app = Gio.Application(application_id="org.example.Actions")
for name,kind,enabled in [("copy",None,True), ("delete",None,False), ("open","s",True)]:
    action=Gio.SimpleAction.new(name,GLib.VariantType.new(kind) if kind else None)
    action.set_enabled(enabled)
    app.add_action(action)
assert app.register(None) and not app.get_is_remote()
bus=app.get_dbus_connection()
iface=Gio.DBusNodeInfo.new_for_xml("""
<node><interface name="org.danaos.Compat"><method name="Snapshot"><arg type="s" direction="out"/></method></interface></node>""")
state=dict(inhibited=False,windows=[dict(app=app.get_application_id(),pid=os.getpid(),active=True,id=10)])
def snapshot(conn,sender,path,interface,method,params,invocation):
    invocation.return_value(GLib.Variant("(s)",(json.dumps(state),)))
bus.register_object('/Compat',iface.interfaces[0],snapshot,None,None)
loop=GLib.MainLoop()
thread=threading.Thread(target=loop.run,daemon=True)
thread.start()
assert bus.call_sync("org.freedesktop.DBus","/org/freedesktop/DBus","org.freedesktop.DBus","RequestName",
                     GLib.Variant("(su)",("org.danaos.Compat",4)),None,0,2000,None).unpack()==(1,)
def caps():
    return json.loads(subprocess.check_output([sys.argv[1],"capabilities","--json"],timeout=4))
try:
    row=caps()[0]
    assert row["menu"]=="GAction" and row.get("enabledActions")==["copy"],row
    state["windows"][0]["pid"]=os.getpid()+100000
    assert caps()[0]["menu"]=="no verified application endpoint"
    state["inhibited"]=True
    assert caps()==[]
    print("PASS external GApplication actions, disabled and parameterized actions excluded, PID mismatch rejected, locked metadata hidden")
finally:
    loop.quit()
    thread.join(2)
