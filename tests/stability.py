"""No test opens a block device, loads modules, contacts a server or writes host state."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch, Mock
import unittest, runpy, hashlib, subprocess, json

root=Path(__file__).resolve().parents[1]
admin=runpy.run_path(str(root/'session/dana-admin'))

class Stability(unittest.TestCase):
    def setUp(self):
        tmp=TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base=Path(tmp.name)
    def write(self, name, text):
        p=self.base/name
        p.parent.mkdir(parents=True,exist_ok=True)
        p.write_text(text)
    def test_windows_handoff(self):
        self.write('usr/share/grub/unicode.pf2','font')
        (self.base/"usr/lib").mkdir()
        self.write('usr/share/danaos/boot-ar/theme.txt','theme')
        (self.base/'etc/default').mkdir(parents=True)
        (self.base/'etc/grub.d').mkdir()
        loader='/EFI/Microsoft/Boot/bootmgfw.efi'
        entry=dict(previous='Windows',reserve=16,espID='AAAA-1111',loader=loader)
        vga=[dict(type='graphics',id='1234:1111')]
        for arabic in (False, True):
            self.assertFalse(admin['setup_menu'](self.base,Mock(),arabic,entry,vga))
            cfg=(self.base/'etc/default/grub').read_text()
            self.assertIn('GRUB_TERMINAL_OUTPUT=console\n',cfg)
            self.assertNotIn('GRUB_THEME=',cfg)
            chain=(self.base/'etc/grub.d/11_dana_previous').read_text()
            self.assertIn("menuentry 'Windows'",chain)
            self.assertIn('chainloader '+loader,chain)
            self.assertIn('search --no-floppy --fs-uuid --set=root AAAA-1111',chain)
        admin['setup_menu'](self.base,Mock(),False,{},vga)
        self.assertNotIn('GRUB_TERMINAL_OUTPUT=',(self.base/'etc/default/grub').read_text())
        self.assertTrue(admin['setup_menu'](self.base,Mock(),True,entry,
                                           [dict(type='graphics',id='8086:1234')]))
        self.assertIn('GRUB_THEME=',(self.base/'etc/default/grub').read_text())
    def test_inventory(self):
        for slot,category,vendor,driver in [('a','03','8086','i915'),('b','03','1002','amdgpu'),
                 ('c','03','10de','nouveau'),('d','02','8086','iwlwifi'),('e','04','8086','snd_hda_intel')]:
            base='bus/pci/devices/'+slot+'/'
            for f,v in [('vendor','0x'+vendor),('device','0x1234'),('class','0x'+category+'8000')]:
                self.write(base+f,v)
            (self.base/base/'driver').symlink_to('/driver/'+driver)
        self.write('bus/usb/devices/1:1.0/bInterfaceClass','e0')
        self.write('bus/usb/devices/1:1.0/bInterfaceSubClass','01')
        self.write('bus/usb/devices/1/idVendor','8087')
        items=admin['hardware'](self.base)
        self.assertEqual(len(items),6)
        self.assertIn('firmware-amd-graphics',{i['package'] for i in items})
        self.assertTrue(any(i['type']=='bluetooth' and not i['driver'] for i in items))
        self.assertFalse(any(i['package'] for i in items if i['driver']=='snd_hda_intel'))
    def test_low_power(self):
        self.write('BAT0/type','Battery')
        self.write('BAT0/capacity','12')
        self.write('BAT0/status','Discharging')
        with self.assertRaisesRegex(ValueError,'power'):
            admin['power_check'](self.base)
        self.write('AC/type','Mains')
        self.write('AC/online','1')
        admin['power_check'](self.base)
    def test_path_and_versions(self):
        for v in ('../../s','1.0~rebuild9','1.0.0~rebuild0\n','-r',''):
            with self.assertRaises(ValueError):
                admin['release_id'](v)
        self.assertEqual(admin['release_id']('1.0.0~rebuild10'),'1.0.0~rebuild10')
    def test_no_partial_archives(self):
        with self.assertRaises(ValueError):
            admin['verified_set'](self.base,'1.0.0~rebuild1')
    def test_failure_restores_checkpoint(self):
        fn=admin['apply_set']
        old='1.0.0~rebuild1'
        new='1.0.0~rebuild10'
        install=Mock(side_effect=[subprocess.CalledProcessError(1,'dpkg'),None])
        with patch.dict(fn.__globals__,dict(STATE=self.base,install_set=install,verified_set=Mock(),
                        set_path=lambda v:self.base/v, set_auto=Mock())):
            with self.assertRaisesRegex(ValueError,'rolledback'):
                fn(old,new)
            self.assertEqual([c.args[0] for c in install.call_args_list],[new,old])
            self.assertFalse((self.base/'pending').exists())
    def test_double_failure_keeps_marker(self):
        fn=admin['apply_set']
        old='1.0.0~rebuild1'
        with patch.dict(fn.__globals__,dict(STATE=self.base,install_set=Mock(side_effect=OSError),
                        verified_set=Mock(),set_path=lambda v:self.base/v,set_auto=Mock())):
            with self.assertRaises(OSError):
                fn(old,'1.0.0~rebuild10')
            self.assertEqual((self.base/'pending').read_text().strip(),old)
    def test_no_unlisted_firmware(self):
        for plan in ('Inst bash (2 deb)','Remv bash','Inst firmware-iwlwifi (1 deb)\nInst curl (2 deb)'):
            with self.assertRaises(ValueError):
                admin['firmware_plan'](plan,{'firmware-iwlwifi'})
    def test_media_before_partitioning(self):
        self.write('live/filesystem.squashfs','test')
        checksum=hashlib.sha256(b'test').hexdigest()
        self.write('sha256sum.txt',checksum+'  ./live/filesystem.squashfs\n')
        admin['check_medium'](self.base)
        self.write('live/filesystem.squashfs','Test')
        with self.assertRaisesRegex(ValueError,'medium'):
            admin['check_medium'](self.base)
    def test_corrupt_restore_payload(self):
        v='1.0.0~rebuild1'
        sums=''
        for name in admin['files_for'](v):
            self.write(name,name)
            sums+=hashlib.sha256(name.encode()).hexdigest()+'  ./'+name+'\n'
        self.write('SHA256SUMS',sums)
        self.assertEqual(len(admin['verified_set'](self.base,v)),9)
        self.write(name,'tampered')
        with self.assertRaisesRegex(ValueError,'checkpoint'):
            admin['verified_set'](self.base,v)
    def test_recovery_does_not_accept_a_path(self):
        self.write('pending','../../tmp')
        fn=admin['recover']
        with patch.dict(fn.__globals__,dict(STATE=self.base,install_set=Mock())):
            with self.assertRaises(ValueError):
                fn()
            fn.__globals__['install_set'].assert_not_called()
    def test_signature(self):
        for path in (root/'artifacts/rtc').glob('*/dana_rtc.ko'):
            self.assertTrue(path.read_bytes().endswith(b'~Module signature appended~\n'))
            self.assertTrue(path.with_suffix('.der').is_file())

if __name__=='__main__':
    unittest.main()
