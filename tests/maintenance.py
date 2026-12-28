"""Exercise the maintenance boundary without accessing a real device or APT."""
from pathlib import Path
import runpy, unittest
from unittest.mock import patch, Mock

root = Path(__file__).resolve().parents[1]
api = runpy.run_path(str(root/'session/dana-admin'))
disk = dict(name='vda', type='disk', ro=False, rm=False, size=24*1024**3, serial='EXAMPLE',
            model='Test disk', mountpoints=[None], fstype=None, pttype=None, **{'maj:min':'254:0','disk-seq':7})

class Maintenance(unittest.TestCase):
    def test_inventory(self):
        target = api['candidate'](disk)
        self.assertIsNotNone(target)
        for changes in [dict(rm=True),dict(ro=True),dict(size=512),dict(serial=None),
                        dict(children=[{}]),dict(pttype='gpt'),dict(fstype='ext4'),
                        dict(name='../vda'),dict(mountpoints=['/']),dict(type='part')]:
            self.assertIsNone(api['candidate']({**disk,**changes}))
        self.assertNotEqual(target['token'],api['candidate']({**disk,'disk-seq':9})['token'])

    def test_replacement_needs_an_idle_internal_disk(self):
        part=dict(name="nvme0n1p1",type="part",mountpoints=[None],ro=False,
                  fstype="crypto_LUKS",uuid="lab",size=22*1024**3)
        used=dict(disk,name="nvme0n1",pttype="gpt",tran="nvme",children=[part])
        self.assertIsNone(api["candidate"](used))
        replacement=api["replacement"]
        choice=replacement(used)
        self.assertTrue(choice["erase"])
        self.assertEqual(choice["confirm"],"erase nvme0n1")
        self.assertEqual(choice["partitions"],1)
        self.assertNotEqual(choice["token"],replacement(dict(used,children=[dict(part,uuid="other")]))["token"])
        for changes in (dict(ro=True),dict(rm=True),dict(tran='usb'),dict(serial=""),
                        dict(size=1024),dict(name='../disk'),dict(mountpoints=['/run/live/medium'])):
            self.assertIsNone(replacement(dict(used,**changes)))
        for changes in (dict(ro=True),dict(type='crypt'),dict(children=[{}]),dict(name='sda1'),
                        dict(mountpoints=['[SWAP]']),dict(mountpoints=['/boot'])):
            self.assertIsNone(replacement(dict(used,children=[dict(part,**changes)])))

    def test_erase_selection(self):
        target=api['replacement'](dict(disk,tran="virtio"))
        request=dict(erase=True,backedUp=True,token=target['token'],confirm=target['confirm'])
        choose=api['install_target']
        with patch.dict(choose.__globals__,dict(replacements=lambda:[target])):
            self.assertEqual(choose(request),target)
            for changes in [dict(erase=False),dict(erase=1),dict(backedUp=False),dict(backedUp=1),
                            dict(reserve=16),dict(confirm='vda'),dict(token='stale')]:
                with self.assertRaises(ValueError):
                    choose(dict(request,**changes))

    def test_layout(self):
        plan = api['layout']
        automatic=plan(disk['size'],{},'')
        self.assertFalse(automatic['manual'])
        args=dict(manual=True,esp=512,boot=1536,root=12,home=5,swap=1)
        layout=plan(disk['size'],args,'independent phrase 123')
        self.assertTrue(layout['manual'])
        self.assertEqual(layout['home'],5)
        for field,value in [('root',9),('root',True),('home',-1),('home',11),
                            ('swap',888),('boot',22),('esp',0),('manual','yes'),('shell',1)]:
            with self.assertRaises(ValueError):
                plan(disk['size'],{**args,field:value},'')
        for invalid in ['1234','a'*11+'\n','ع'*20, None]:
            with self.assertRaises(ValueError):
                plan(disk['size'],{},invalid)
        with self.assertRaises(ValueError):
            plan(disk['size'],dict(manual=False,root=12),'')
        with self.assertRaises(ValueError):
            plan(8*1024**3,{},'')

    def test_no_unreviewed_install(self):
        old='Inst bash [1] (2 Debian:13 [amd64])\nConf bash (2 Debian:13 [amd64])\n'
        plan=api['review'](old)
        self.assertEqual(plan['count'],1)
        self.assertNotEqual(plan['token'],api['review'](old.replace('(2 ', '(3 '))['token'])
        with self.assertRaises(ValueError):
            api['review'](old+'Remv important\n')
        with patch.dict(api['upgrade'].__globals__,{'simulate':lambda: api['review'](old),'run':lambda *a,**k:self.fail('unreviewed install')}):
            with self.assertRaises(ValueError):
                api['upgrade']('bad')

    def test_pair_agent(self):
        try:
            module=runpy.run_path(str(root/'session/dana-pair'))
        except ImportError as err:
            self.skipTest(str(err))
        Agent=module['Agent']
        agent=Agent.__new__(Agent)
        agent.device='/only'
        agent.bluez=':1.8'
        agent.ask=Mock(return_value='yes')
        for path,sender in [('/other',agent.bluez),(agent.device,':1.2')]:
            with self.assertRaises(module['Rejected']):
                agent.RequestConfirmation(path,12,sender=sender)
        agent.ask.assert_not_called()
        agent.RequestConfirmation(agent.device,12,sender=agent.bluez)
        agent.ask.assert_called_once_with('confirm 000012')
        agent.ask.return_value='no'
        with self.assertRaises(module['Rejected']):
            agent.RequestConfirmation(agent.device,12,sender=agent.bluez)
        with self.assertRaises(module['Rejected']):
            agent.RequestPasskey(agent.device,sender=agent.bluez)
        self.assertFalse(module['pair']('bad address'))

    def test_wake(self):
        schedule = api['wake']
        execute = Mock()
        with patch.dict(schedule.__globals__, dict(run=execute, wake_supported=lambda: True, prepare_wake=Mock())):
            for args in ([], ['0'], ['-1'], ['1441'], ['10', 'extra'], ['1\n'], ['stop'], ['01'], ['--foo']):
                with self.assertRaises(ValueError):
                    schedule(args, 1000)
            execute.assert_not_called()
            schedule(['1'], 1000)
            call = execute.call_args.args
            self.assertIn('--on-calendar=@1060', call)
            self.assertIn('--timer-property=WakeSystem=yes',call)
            self.assertIn('--timer-property=RemainAfterElapse=no',call)
            self.assertEqual(call[-1], '/usr/bin/true')
            schedule(['1440'], 1000)
            self.assertIn('--on-calendar=@87400', execute.call_args.args)
            schedule(['cancel'], 1000)
            execute.assert_called_with('systemctl','stop','dana-wake.timer')
        with patch.dict(schedule.__globals__, dict(run=Mock(), wake_supported=lambda: False)):
            with self.assertRaisesRegex(ValueError, 'noclock'):
                schedule(['1'], 1000)

    def test_permission_prompts(self):
        import xml.etree.ElementTree as xml
        actions=xml.parse(root/'session/org.danaos.maintenance.policy').findall('action')
        self.assertEqual({a.attrib['id'].split('.')[-1] for a in actions},
                         {'create','install','upgrade','refresh','wake','firmware','dana-update','restore','auto-on','auto-off'})
        for a in actions:
            self.assertEqual([x.text for x in a.find('defaults')],['auth_admin']*3)
            self.assertEqual([x.text for x in a.findall('annotate')],
                             ['/usr/libexec/danaos/dana-admin',a.attrib['id'].split('.')[-1]])
            self.assertIn('المسؤول',a.findtext('message'))

    def test_accounts(self):
        for name in ['-a','root','admin:foo','a/b','lab\n','a b','1account']:
            with self.assertRaises(ValueError):
                api['validate'](name,'VeryLongExample1')
        for secret in ['tiny','longpass\nnew:pw','verylong\0value']:
            with self.assertRaises(ValueError):
                api['validate']('sample',secret)

if __name__=='__main__':
    unittest.main()
