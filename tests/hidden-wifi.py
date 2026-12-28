"""Check nmcli orchestration with no radio, system bus or stored credentials."""
from pathlib import Path
import runpy

join=runpy.run_path(str(Path(__file__).parents[1]/'session/dana-hidden-wifi'))['join']
data=dict(name='Dana:Test',security='wpa-psk',password='fixture-message')
for failed in (None, 'add', 'up','modify'):
    calls=[]
    def run(args,data_in=b''):
        calls.append((args,data_in))
        assert data['password'] not in ' '.join(args)
        return args[1] != failed
    ok=join(data,run)
    operations=[args[1] for args,raw in calls]
    assert (ok == 0) == (failed is None)
    assert ('delete' in operations) == (failed == 'up')
    assert 'wifi.hidden' in calls[0][0]
    assert 'no' in calls[0][0]
    if failed != 'add':
        assert calls[1][1]==b'802-11-wireless-security.psk:fixture-message\n'
        assert calls[1][0][-1]=='/dev/stdin'
        assert calls[1][0][3] in calls[0][0]
for change in [dict(name=''),dict(password='short'),dict(password='a\nbcdefgh'),dict(name='ع'*17),
               dict(security='wep'),dict(security='open'),dict(name='x\x00y')]:
    assert join(dict(data,**change),lambda *args: 1/0)==2
print('PASS hidden profile validation, private password pipe, activation and cleanup')
