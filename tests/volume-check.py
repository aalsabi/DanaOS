"""In-memory format fixtures only. No mounts, host devices or privileges."""
from binascii import crc_hqx
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

def crc(data, seed):
    return zlib.crc32(data, seed ^ 0xffffffff) ^ 0xffffffff

def nilfs():
    disk = bytearray(2097152)
    segment = bytearray(8192)
    seed = 721
    struct.pack_into('<IHHQ', segment, 8, 0x1eaffa11, 64, 7, 42)
    struct.pack_into('<III', segment, 40, 2, 0, 64)
    struct.pack_into('<H', segment, 4100, 400)
    struct.pack_into('<I', segment, 4096, crc(segment[4100:4496], seed))
    struct.pack_into('<I', segment, 4, crc(segment[8:64], seed))
    struct.pack_into('<I', segment, 0, crc(segment[4:], seed))
    disk[8192:16384] = segment
    sb = bytearray(1024)
    struct.pack_into('<IHHHHIII', sb, 0, 2, 0, 0x3434, 280, 0, seed, 0, 2)
    struct.pack_into('<QQI', sb, 32, len(disk), 1, 32)
    struct.pack_into('<QQ', sb, 64, 2, 42)
    sb[116] = 1
    struct.pack_into('<I', sb, 16, crc(sb[:280], seed))
    disk[1024:2048] = disk[-4096:-3072] = sb
    return disk

def udf(bs):
    disk = bytearray(1024 * bs)
    def write(sector, ident, values=()):
        desc = bytearray(bs)
        for pos, val in values:
            struct.pack_into('<I', desc, pos, val)
        struct.pack_into('<HHBBHHHI', desc, 0, ident, 3, 0, 0, 1,
                         crc_hqx(desc[16:512], 0), 496, sector)
        desc[4] = sum(desc[:16]) % 256
        disk[sector*bs:(sector+1)*bs] = desc
    for anchor in [256, 1023]:
        write(anchor, 2, [(16, 4*bs), (20, 260), (24, 4*bs), (28, 950)])
    for pos in [260, 950]:
        write(pos, 1)
        write(pos+1, 5, [(188, 300), (192, 600)])
        write(pos+2, 6, [(212, bs), (432, bs), (436, 275)])
        write(pos+3, 8)
    write(275, 9, [(28, 1)])
    return disk

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / 'fixture'
    def check(fs, data, expect):
        path.write_bytes(data)
        actual = subprocess.check_output([sys.argv[1], fs, path], text=True).strip()
        assert actual == expect, (fs, expect, actual)
        assert path.read_bytes() == data
    sample = nilfs()
    check('nilfs2', sample, 'valid')
    for offset in [1040, 8300, 12400, len(sample)-4080]:
        copy = sample.copy()
        copy[offset] ^= 1
        check('nilfs2', copy, 'invalid')
    for bs in [512, 1024, 2048, 4096]:
        sample = udf(bs)
        if len(sample) < 1048576:
            sample.extend(bytearray(1048576-len(sample)))
            sample[-bs:] = sample[1023*bs:1024*bs]
            struct.pack_into('<I', sample, len(sample)-bs+12, len(sample)//bs-1)
            sample[-bs+4] = 0
            sample[-bs+4] = sum(sample[-bs:-bs+16]) % 256
        check('udf', sample, 'valid')
        for sector in [256, 261, 275, 950]:
            copy = sample.copy()
            copy[sector*bs+64] ^= 1
            check('udf', copy, 'invalid')
    for fs in ['udf', 'nilfs2']:
        check(fs, b'short', 'incomplete')
    print('Metadata tests passed for NILFS2 and four UDF sector sizes')
