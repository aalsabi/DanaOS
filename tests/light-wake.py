#!/usr/bin/python3
"""QEMU wake routing must never modify a physical machine or relax signature policy."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import Mock, patch
import runpy, subprocess, unittest
api = runpy.run_path(str(Path(__file__).resolve().parents[1]/'session/dana-admin'))

class LightWake(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.files = {
            'class/dmi/id/sys_vendor':'QEMU',
            'power/mem_sleep':'[s2idle] deep',
            'class/rtc/rtc0/name':'rtc_cmos PNP0B00:00',
            'class/rtc/rtc0/device/power/wakeup':'enabled',
            'kernel/irq/8/actions':'rtc0',
            'kernel/security/lockdown':'[none] integrity confidentiality',
        }
        for key, value in self.files.items():
            self.write(key, value)
        self.execute = Mock()
        self.check = api['prepare_wake']
        self.module = self.root/'dana_rtc.ko'
        self.module.touch()

    def write(self, key, value):
        path = self.root/key
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_text(value+'\n')

    def invoke(self):
        with patch.dict(self.check.__globals__,dict(run=self.execute)):
            self.check(self.root, self.module)

    def test_vm(self):
        self.invoke()
        self.execute.assert_called_once_with('/usr/sbin/insmod',str(self.module))
        self.write('module/dana_rtc/initstate','live')
        self.invoke()
        self.assertEqual(self.execute.call_count, 1)

    def test_physical_and_deep(self):
        for vendor, mode in [('Dell Inc.','[s2idle]'), ('QEMU','s2idle [deep]'), ('','[s2idle]')]:
            self.write('class/dmi/id/sys_vendor',vendor)
            self.write('power/mem_sleep',mode)
            self.invoke()
        self.execute.assert_not_called()

    def test_reject_unavailable(self):
        for k,v in [('kernel/irq/8/actions','rtc0,other'), ('class/rtc/rtc0/name','rtc-efi'),
                    ('class/rtc/rtc0/device/power/wakeup','disabled'),
                    ('kernel/security/lockdown','none [integrity] confidentiality'),
                    ('firmware/acpi/tables/HPET','HPET')]:
            self.write(k,v)
            with self.assertRaisesRegex(ValueError,'lightwake'):
                self.invoke()
            (self.root/k).unlink()
            if k in self.files:
                self.write(k,self.files[k])
        self.module.unlink()
        with self.assertRaisesRegex(ValueError,'lightwake'):
            self.invoke()
        self.execute.assert_not_called()

    def test_kernel_refusal(self):
        self.execute.side_effect=subprocess.CalledProcessError(1, 'insmod')
        with self.assertRaisesRegex(ValueError,'lightwake'):
            self.invoke()
        self.execute.assert_called_once()

    def test_no_false_success(self):
        wake = api['wake']
        with patch.dict(wake.__globals__,dict(run=self.execute,wake_supported=lambda:True,
                        prepare_wake=Mock(side_effect=ValueError('lightwake')))):
            with self.assertRaisesRegex(ValueError,'lightwake'):
                wake(['1'], 1000)
            self.execute.assert_not_called()
            wake(['cancel'], 1000)
            self.execute.assert_called_once_with('systemctl','stop','dana-wake.timer')

if __name__ == '__main__':
    unittest.main()
