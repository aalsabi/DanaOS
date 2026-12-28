"""Synthetic disks only. The tests must never call storage tools on the build host."""
from pathlib import Path
import runpy
import unittest
from unittest.mock import Mock, patch

api = runpy.run_path(str(Path(__file__).resolve().parents[1]/'session/dana-admin'))
MiB = 2048


def fixture(last_type='ext4', free=0):
    size = 42*1024*MiB
    item = dict(name='nvme0n1', size=size*512, type='disk', serial='test', pttype='gpt',
                ro=False, rm=False, **{'disk-seq':7,'maj:min':'259:0'})
    item['children'] = [dict(type='part',name='nvme0n1p'+str(i+1),ro=False,fstype=fs)
                        for i,fs in enumerate(('vfat',last_type))]
    table = dict(label='gpt', device='/dev/nvme0n1', unit='sectors', sectorsize=512,
                 firstlba=MiB, lastlba=size-34, id='test', partitions=[
                     dict(node='/dev/nvme0n1p1',start=MiB,size=512*MiB,type=api['EFI']),
                     dict(node='/dev/nvme0n1p2',start=513*MiB,size=size-(514+free)*MiB,type=api['LINUX'])])
    for part,child in zip(table['partitions'],item['children']):
        child['size']=part['size']*512
    return item,table


class Alongside(unittest.TestCase):
    def test_untouched_tail(self):
        item,table=fixture('ntfs',17000)
        entry=api['geometry'](item,table,16)
        self.assertEqual(entry['confirm'],'nvme0n1')
        self.assertFalse(entry['shrink'])
        self.assertEqual(entry['size'],17000*1024**2)
        with self.assertRaises(ValueError):
            api['geometry'](item,table,20)

    def test_shrink(self):
        item,table=fixture()
        entry=api['geometry'](item,table,20)
        self.assertEqual(entry['confirm'],'nvme0n1p2')
        self.assertEqual(entry['size'],20*1024**3)
        self.assertEqual(entry['oldMiB']-entry['keepMiB'],20480)
        for size in [0,15,40,False,16.0,65537]:
            with self.assertRaises(ValueError):
                api['geometry'](item,table,size)

    def test_unsafe(self):
        for changes in [dict(ro=True),dict(mountpoints=['/']),dict(children=[{}]),
                        dict(type='crypt'),dict(name='../disk'),dict(size=1024),
                        dict(fstype='crypto_LUKS'),dict(fstype='ntfs')]:
            item,table=fixture()
            item['children'][-1].update(changes)
            with self.assertRaises(ValueError):
                api['geometry'](item,table,16)
        for field,value in [('start',512),('size',100*1024**3),('type','other'),('node','/dev/sda')]:
            item,table=fixture()
            table['partitions'][-1][field]=value
            with self.assertRaises(ValueError):
                api['geometry'](item,table,16)

    def test_recovery(self):
        phrase='temporary phrase'
        key='-'.join(['01234567']*5)
        api['check_keys'](phrase,key,'other password')
        api['check_keys']('','','other password')
        for invalid in [None,'',key[:-1],key+'\n',phrase]:
            with self.assertRaises(ValueError):
                api['check_keys'](phrase,invalid,'other password')
        with self.assertRaises(ValueError):
            api['check_keys']('',key,'other password')
        tool=Mock()
        api['add_recovery'](tool,'/dev/fake',phrase,key)
        self.assertEqual(tool.call_count,2)
        for call in tool.call_args_list:
            self.assertNotIn(phrase,str(call.args))
            self.assertNotIn(key,str(call.args))

if __name__=='__main__':
    unittest.main()
