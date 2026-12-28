"""Wayland application menus. Only the kernel supplies the client PID."""
import fcntl
import json
import os
from pathlib import Path
import re
import socket
import stat
import struct

from gi.repository import GLib

SIZE = 128 * 1024
MAX_ITEMS = 512
WATCH = GLib.IO_IN | GLib.IO_HUP | GLib.IO_ERR


def same_instance(client, proxy):
    """Match Flatpak's host proxy to the exact systemd scope of the Wayland client."""
    try:
        if not os.path.samefile(f'/proc/{proxy}/exe', '/usr/bin/xdg-dbus-proxy'):
            return False
        scope = Path(f'/proc/{client}/cgroup').read_text().strip()
        if not re.fullmatch(r'0::/[^\n]*/app-flatpak-[^/\n]+-[0-9]+\.scope', scope):
            return False
        return Path(f'/proc/{proxy}/cgroup').read_text().strip() == scope
    except (OSError, ValueError):
        return False


def menu_paths(xml):
    if not isinstance(xml, str) or len(xml) > 32768:
        return []
    names = re.findall(r"""<node\s+name\s*=\s*["']([1-9][0-9]{0,8})["']\s*/>""", xml)
    return ['/MenuBar/' + name for name in names]


def validate(data, clean):
    if not isinstance(data, dict):
        raise ValueError
    rev = data.get('revision')
    if type(rev) is not int or not 0 < rev < 2**31:
        raise ValueError
    count = 0
    ids = set()

    def rows(items, depth, enabled):
        nonlocal count
        if not isinstance(items, list) or depth > 5:
            raise ValueError
        result = []
        for src in items:
            count += 1
            if count > MAX_ITEMS or not isinstance(src, dict):
                raise ValueError
            if depth and src.get('separator') is True:
                result.append(dict(separator=True))
                continue
            label = src.get('label')
            if not isinstance(label, str) or not (label := clean(label, False).strip()):
                raise ValueError
            allowed = enabled and src.get('enabled', True) is True
            row = dict(label=label, enabled=allowed)
            if 'children' in src:
                row['children'] = rows(src['children'], depth + 1, allowed)
                row['enabled'] &= bool(row['children'])
            else:
                key = src.get('id')
                if not depth or type(key) is not int or not 0 < key <= MAX_ITEMS or key in ids:
                    raise ValueError
                ids.add(key)
                row['id'] = key
                if isinstance(src.get('checked'), bool):
                    row['checked'] = src['checked']
                if isinstance(src.get('shortcut'), str):
                    row['shortcut'] = clean(src['shortcut'], False)[:32]
            result.append(row)
        return result
    return rev, rows(data.get('items'), 0, True)


class Peer:
    def __init__(self, server, conn, pid):
        self.server, self.conn, self.pid = server, conn, pid
        self.serial = server.serial
        self.revision = self.accepted = 0
        self.items = []
        self.buffer = bytearray()
        GLib.io_add_watch(conn.fileno(), GLib.PRIORITY_DEFAULT, WATCH, self.receive)

    def send(self, **data):
        try:
            self.conn.sendall(json.dumps(data, separators=(',', ':')).encode() + b'\n')
            return True
        except OSError:
            return False

    def receive(self, fd, condition):
        try:
            chunk = self.conn.recv(16384)
            if not chunk:
                raise EOFError
            self.buffer.extend(chunk)
            while b'\n' in self.buffer:
                raw, _, self.buffer = self.buffer.partition(b'\n')
                if len(raw) > SIZE:
                    raise ValueError
                rev, rows = validate(json.loads(raw.decode()), self.server.clean)
                if rev <= self.revision:
                    raise ValueError
                self.revision, self.items = rev, rows
                self.server.changed(self.pid)
            if len(self.buffer) > SIZE:
                raise ValueError
            return True
        except (ValueError, OSError, EOFError, RecursionError):
            self.conn.close()
            del self.server.peers[self.pid]
            self.server.changed(self.pid)
            return False


class Server:
    def __init__(self, clean, changed):
        self.peers, self.serial = {}, 0
        self.clean, self.changed = clean, changed
        display = os.getenv('WAYLAND_DISPLAY', '')
        runtime = os.getenv('XDG_RUNTIME_DIR', '')
        if not runtime.startswith('/') or not re.fullmatch('[a-zA-Z0-9_.-]{1,48}', display):
            return
        path = Path(runtime) / ('dana-menu-' + display)
        try:
            info = path.parent.stat()
            if info.st_uid != os.getuid() or info.st_mode & 0o077:
                return
            self.lock = path.with_name(path.name + '.lock').open('a')
            fcntl.flock(self.lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            if path.exists():
                if not stat.S_ISSOCK(path.lstat().st_mode):
                    return
                path.unlink()
            self.listener = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            self.listener.setblocking(False)
            self.listener.bind(str(path))
            path.chmod(0o600)
            self.listener.listen(16)
            GLib.io_add_watch(self.listener.fileno(), GLib.PRIORITY_DEFAULT, GLib.IO_IN, self.accept)
        except OSError:
            return  # Other menu protocols are independent.

    def accept(self, fd, condition):
        try:
            conn, _ = self.listener.accept()
            pid, uid, _ = struct.unpack('iII', conn.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))
            if uid != os.getuid() or pid <= 0 or pid in self.peers or len(self.peers) >= 64:
                conn.close()
            else:
                conn.setblocking(False)
                self.serial += 1
                self.peers[pid] = Peer(self, conn, pid)
        except OSError:
            pass
        return True
