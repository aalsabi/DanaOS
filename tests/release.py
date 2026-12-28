"""Run an offline APT simulation with its own package lists and dpkg status."""
import hashlib
import os
from pathlib import Path
import runpy
import subprocess
import tempfile
import unittest
from unittest.mock import patch,Mock

root=Path(__file__).resolve().parents[1]
api=runpy.run_path(str(root/'session/dana-admin'))

class Release(unittest.TestCase):
    def test_kernel_dependency(self):
        with tempfile.TemporaryDirectory() as temp:
            d=Path(temp)
            for name in ['lists/partial','archives/partial','repo','log']:
                (d/name).mkdir(parents=True)
            (d/'config').write_text('Dir::Etc::parts "-"; Dir::Etc::main "-";\n')
            opts=['apt-get','-o',f'Dir={d}/','-o',f'Dir::State={d}/','-o',f'Dir::State::status={d}/status',
                  '-o',f'Dir::Cache={d}/','-o',f'Dir::Etc={d}/','-o','Dir::Etc::sourcelist=sources.list',
                  '-o','Dir::Etc::sourceparts=-','-o',f'Dir::Log={d}/log','-o','APT::Architecture=amd64',
                  '-o','Acquire::Languages=none','--no-remove']
            (d/'sources.list').write_text(f'deb [trusted=yes] file:{d}/repo ./\n')
            def entry(name,version,extra):
                return f'Package: {name}\nVersion: {version}\nArchitecture: amd64\nMaintainer: Lab <qa@example.invalid>\n{extra}Description: test fixture\n\n'
            old='Status: install ok installed\n'
            (d/'status').write_text(entry('linux-image-amd64','7.3~bpo13+1',old+'Depends: linux-image-old\n')+
                                    entry('linux-image-old','7.3',old))
            file='Filename: ./dummy.deb\nSize: 10\nSHA256: '+64*'0'+'\n'
            (d/'repo/Packages').write_text(entry('linux-image-amd64','7.4~bpo13+1',file+'Depends: linux-image-new\n')+
                                          entry('linux-image-new','7.4',file))
            fn=api['simulate']
            with patch.dict(os.environ,APT_CONFIG=str(d/'config'),LC_ALL='C'),patch.dict(fn.__globals__,APT=opts):
                subprocess.run([*opts,'update'],check=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
                self.assertEqual(api['review'](api['run'](*opts,'-s','upgrade'))['count'],0)
                plan=fn()
                self.assertEqual({line.split()[0] for line in plan['items']},{'linux-image-amd64','linux-image-new'})

    def test_reuse_kernel_plan(self):
        up=api['upgrade']
        run=Mock(side_effect=lambda *args:'Inst linux-image-new (1 Debian)\n' if '-s' in args else '')
        with patch.dict(up.__globals__,run=run,power_check=Mock(),phase=Mock()):
            up(api['review']('Inst linux-image-new (1 Debian)')['token'])
        steps=[a.args for a in run.call_args_list if 'upgrade' in a.args]
        self.assertEqual(len(steps),4)
        for step in steps:
            self.assertIn('--with-new-pkgs',step)
            self.assertIn('--no-remove',step)
        self.assertIn('trixie-backports',(root/'session/updates.sources').read_text())

    def test_factory_version(self):
        with tempfile.TemporaryDirectory() as temp:
            d=Path(temp)
            for v in ('1.0.0~rebuild1','1.0.0~rebuild12'):
                lines=[]
                for name in api['files_for'](v):
                    (d/name).write_bytes(b'fixture')
                    lines.append(hashlib.sha256(b'fixture').hexdigest()+'  ./'+name)
                (d/'SHA256SUMS').write_text('\n'.join(lines)+'\n')
                self.assertEqual(api['factory_version'](d),v)
                with patch.dict(api['set_path'].__globals__,FACTORY=d):
                    self.assertEqual(api['set_path'](v),d)
                (d/'SHA256SUMS').write_text('\n'.join(lines[:-1]))
                with self.assertRaises(ValueError):
                    api['factory_version'](d)

    def test_older_channel_is_current(self):
        old='1.0.0~rebuild11'
        current='1.0.0~rebuild12'
        rows='\n\n'.join(f'Package: {name}\nArchitecture: amd64\nVersion: {old}\nSHA256: '+64*'0'
                         for name in api['PACKAGES'])
        def fake(*args):
            if args[0]=='apt-cache':
                return rows
            if args[0]=='dpkg':
                return api['run'](*args)
            self.assertEqual(args[-1],'update')
        fetch=api['fetch_set']
        with tempfile.TemporaryDirectory() as temp,patch.dict(fetch.__globals__,STATE=Path(temp),run=fake):
            self.assertEqual(fetch(current),current)
            self.assertEqual(fetch(old),old)

    def test_version_floor(self):
        for bad in ('1.0.0~rebuild1','1.0.0~rebuild11','1.0.0~rebuild12','1.0.0~rebuild012','../bad'):
            p=subprocess.run([root/'tools/release-version'],env=dict(os.environ,DANA_PACKAGE_VERSION=bad),
                             capture_output=True)
            self.assertNotEqual(p.returncode,0,bad)

    def test_security_defaults(self):
        hook=(root/'image/0900-dana.hook.chroot').read_text()
        policy=hook.split("<<'SECURITY'\n",1)[1].split('\nSECURITY',1)[0]
        with tempfile.TemporaryDirectory() as temp:
            config=Path(temp)/'apt.conf'
            config.write_text(policy+'\n')
            parsed=subprocess.check_output(['apt-config','-c',str(config),'dump'],text=True)
        origins=[line for line in parsed.splitlines() if line.startswith('Unattended-Upgrade::Origins-Pattern:: ')]
        self.assertEqual(origins,['Unattended-Upgrade::Origins-Pattern:: "origin=Debian,codename=trixie-security,label=Debian-Security";'])
        self.assertIn('Unattended-Upgrade::Automatic-Reboot "false";',parsed)
        self.assertIn('ConditionPathExists=!/run/live/medium',hook)
        self.assertIn('ConditionPathExists=!/var/lib/dana-updates/pending',hook)

    def test_clock(self):
        with tempfile.TemporaryDirectory() as temp:
            target=Path(temp)
            (target/'etc').mkdir()
            zones=target/'usr/share/zoneinfo/Asia'
            zones.mkdir(parents=True)
            (zones/'Riyadh').write_bytes(b'TZif2')
            (target/'etc/localtime').symlink_to('/etc/localtime')
            for bad in ('../etc/passwd','/etc/shadow','Asia/../UTC','localtime','Asia/Fake',True):
                with self.assertRaises(ValueError):
                    api['check_zone'](bad,target)
            api['install_zone'](target,'Asia/Riyadh')
            self.assertEqual(os.readlink(target/'etc/localtime'),'/usr/share/zoneinfo/Asia/Riyadh')
            self.assertEqual((target/'etc/timezone').read_text().strip(),'Asia/Riyadh')

if __name__=='__main__':
    unittest.main()
