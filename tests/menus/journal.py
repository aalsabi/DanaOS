"""Small GTK 3 window with a real, exported Gio menu. No DanaKit support required."""
import ctypes as c
from gi.repository import Gio, GLib

lib=c.CDLL("libgtk-3.so.0")
def fn(name, result, *args):
    f=getattr(lib,name)
    f.argtypes=args
    f.restype=result
    return f
ptr, string, num=c.c_void_p, c.c_char_p, c.c_int
GLib.set_prgname("org.example.Journal")
fn('gtk_init',None,ptr,ptr)(None,None)
app=Gio.Application(application_id='org.example.Journal')
assert app.register(None) and not app.get_is_remote()
window=fn('gtk_window_new',ptr,num)(0)
fn('gtk_window_set_title',None,ptr,string)(window,b'Journal')
fn('gtk_window_set_default_size',None,ptr,num,num)(window,560,340)
label=fn('gtk_label_new',ptr,string)(b'Journal')
fn('gtk_container_add',None,ptr,ptr)(window,label)
menu=Gio.Menu()
file=Gio.Menu()
recent=Gio.Menu()
for key,caption in [('archive','Archive'),('ideas','Ideas')]:
    action=Gio.SimpleAction.new(key,None)
    def open_entry(action,args,title=caption):
        fn('gtk_label_set_text',None,ptr,string)(label,title.encode())
        print("JOURNAL_OPENED",title,flush=True)
    action.connect('activate',open_entry)
    app.add_action(action)
    recent.append(caption,'app.'+key)
file.append_submenu('Open _Recent',recent)
file.append('_Unavailable','win.unavailable')
menu.append_submenu('_File',file)
ident=app.get_dbus_connection().export_menu_model('/org/example/Journal/menus/menubar',menu)
fn('gtk_widget_show_all',None,ptr)(window)
tick=fn('gtk_main',None)
tick()
