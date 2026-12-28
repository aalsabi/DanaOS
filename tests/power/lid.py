#!/usr/bin/python3 -I
"""Create only an EV_SW/SW_LID switch in a disposable DanaOS QEMU guest."""
import fcntl
import os
from pathlib import Path
import struct
import subprocess
import time

model = Path('/sys/class/dmi/id/product_name').read_text().strip()
if (os.geteuid() or model not in ('DanaOS-Power-Lab', 'DanaOS-StoreTest', 'DanaOS-QEMU-Triple')
        or subprocess.check_output(['systemd-detect-virt'], text=True).strip() not in ('qemu', 'kvm')
        or (model != 'DanaOS-Power-Lab' and 'dana.storetest' not in Path('/proc/cmdline').read_text().split())
        or not Path('/sys/class/power_supply/BAT0/model_name').read_text().startswith('Dana QA')):
    raise SystemExit('Use only inside the DanaOS power test guest')
subprocess.run(['/usr/sbin/modprobe', 'uinput'], check=True)
with open('/dev/uinput', 'wb', buffering=0) as device:
    fcntl.ioctl(device, 0x40045564, 5)  # UI_SET_EVBIT, EV_SW
    fcntl.ioctl(device, 0x4004556d, 0)  # UI_SET_SWBIT, SW_LID
    fcntl.ioctl(device, 0x405c5503, struct.pack('HHHH80sI', 6, 1, 1, 1, b'Lid Switch', 0))
    fcntl.ioctl(device, 0x5501)  # UI_DEV_CREATE
    try:
        subprocess.run(['udevadm', 'settle', '--timeout=8'], check=True)
        time.sleep(3)
        for state in [1, 0]:
            print('closed' if state else 'open', time.time(), flush=True)
            device.write(struct.pack('llHHi', 0, 0, 5, 0, state))
            device.write(struct.pack('llHHi', 0, 0, 0, 0, 0))
            time.sleep(3)
    finally:
        fcntl.ioctl(device, 0x5502)
