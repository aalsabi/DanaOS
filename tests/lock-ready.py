"""Isolated tests for the lock acknowledgement. No live bus or login session."""
from pathlib import Path
import os
import runpy
import sys

monitor = runpy.run_path(str(Path(__file__).parents[1]/'lock/dana-lock-monitor'))
for data, code, events in [('', 1, []), ('x', 0, []), ('\\n', 0, [True,'ready',False]),
                           ('\\n', 7, [True,'ready'])]:
    log = []
    # Simulate the FD protocol, including a locker that dies after readiness.
    def command(fd):
        body = f'import os,time;os.write({fd},b"{data}");time.sleep(.12);exit({code})'
        return [sys.executable, '-c', body]
    result = monitor['supervise'](command, log.append, lambda: log.append('ready'))
    assert log == events, (log, events)
    assert (result == 0) == (len(events) == 3)
print('PASS lock readiness, invalid data, clean unlock and failure without false unlock')
