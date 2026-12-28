#!/usr/bin/env python3
"""Exercise the private broker on a fresh, isolated D-Bus, never the login bus."""
import os
import socket
import subprocess
import sys
import time

def run(binary):
    try:
        import dbus
    except ImportError:
        print('python3-dbus is required for this test')
        return 77
    os.environ['DBUS_SYSTEM_BUS_ADDRESS'] = os.environ['DBUS_SESSION_BUS_ADDRESS']
    bus = dbus.SessionBus(private=True)
    fake = dbus.SessionBus(private=True)
    assert bus.request_name('org.freedesktop.login1') == 1

    def emit(connection, sleeping):
        signal = dbus.lowlevel.SignalMessage('/org/freedesktop/login1',
                                            'org.freedesktop.login1.Manager', 'PrepareForSleep')
        signal.append(sleeping, signature='b')
        connection.send_message(signal)
        connection.flush()

    parent, child = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
    with parent, child:
        fd = child.fileno()
        proc = subprocess.Popen(['sh', '-c', f'exec 3<&{fd}; exec "$1" --session-fd=3',
                                 'test', binary], pass_fds=(fd,))
        try:
            for _ in range(100):
                if bus.name_has_owner('org.danaos.Compat'):
                    break
                time.sleep(.025)
            else:
                raise AssertionError('broker did not start')
            child.close()
            parent.send(b'{"version":1,"inhibited":true,"windows":[]}')
            api = dbus.Interface(bus.get_object('org.danaos.Compat','/Compat'), 'org.danaos.Compat')
            assert not api.Request('repaint', dbus.UInt32(0))
            emit(bus, True)
            emit(fake, False)
            parent.settimeout(.35)
            try:
                unexpected = parent.recv(96)
            except TimeoutError:
                pass
            else:
                raise AssertionError(f'unexpected request {unexpected!r}')
            emit(bus, False)
            parent.settimeout(2)
            assert parent.recv(96) == b'1 repaint 0'
            assert '"inhibited":true' in api.Snapshot()
            assert not api.Request('focus', dbus.UInt32(1))
            print('PASS: repaint on authenticated resume only, lock state preserved')
        finally:
            proc.terminate()
            proc.wait(timeout=3)
    return 0

if __name__ == '__main__':
    if len(sys.argv) == 2:
        sys.exit(subprocess.call(['dbus-run-session', '--', sys.executable,
                                  __file__, '--isolated', sys.argv[1]]))
    if len(sys.argv) == 3 and sys.argv[1] == '--isolated':
        sys.exit(run(sys.argv[2]))
    sys.exit(2)
