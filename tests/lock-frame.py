#!/usr/bin/env python3
"""Validate QEMU P6 screendumps of the idle Dana lock before any input."""
import argparse
from pathlib import Path

def check(path):
    with path.open('rb') as fp:
        if fp.readline().strip() != b'P6':
            raise ValueError('expected binary PPM')
        size = fp.readline()
        while size.startswith(b'#'):
            size = fp.readline()
        width, height = map(int, size.split())
        if min(width, height) < 64 or fp.readline().strip() != b'255':
            raise ValueError('unexpected size or color range')
        data = fp.read()
    count = width * height
    if len(data) != count * 3:
        raise ValueError('incomplete frame')
    expected = bytes.fromhex('202c50')
    filled = data.count(expected)
    black = sum(1 for n in range(0, len(data), 3) if data[n:n+3] == b'\0\0\0')
    corners = [data[n:n+3] for n in (0, 3*(width-1), 3*(count-width), 3*(count-1))]
    print(f'{path.name} {width}x{height} background={filled}/{count} black={black}')
    # Leave room for a hardware cursor, require every edge and a full background.
    return filled >= count - 4096 and all(c == expected for c in corners)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('frames', type=Path, nargs='+')
    args = parser.parse_args()
    raise SystemExit(0 if all([check(f) for f in args.frames]) else 1)
