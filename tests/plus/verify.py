# Inspect only the disposable VM recording. Extract the Opus track's simple blocks.
import ctypes as c
from pathlib import Path
data=next(Path('/tmp/plus-media').glob('*.webm')).read_bytes()
def vint(i,identifier=False):
    width=9-data[i].bit_length()
    assert 1<=width<=8
    n=int.from_bytes(data[i:i+width],'big')
    return (n if identifier else n & ((1<<(7*width))-1)),i+width
def elements(i,limit):
    while i<limit:
        tag,i=vint(i,True)
        size,i=vint(i)
        end=min(limit,i+size)
        yield tag,i,end
        i=end
tag,start,end=next(row for row in elements(0,len(data)) if row[0]==0x18538067)
track=None
decoder=None
values=[]
lib=c.CDLL('libopus.so.0')
lib.opus_decoder_create.restype=c.c_void_p
for tag,i,j in elements(start,end):
    if tag==0x1654ae6b:
        for kind,lo,hi in elements(i,j):
            if kind!=0xae: continue
            entry={k:data[a:b] for k,a,b in elements(lo,hi)}
            if entry.get(0x86)==b'A_OPUS':
                track=int.from_bytes(entry[0xd7],'big')
                head=entry[0x63a2]
                assert head.startswith(b'OpusHead')
                channels=head[9]
                assert channels in (1,2)
                err=c.c_int()
                decoder=c.c_void_p(lib.opus_decoder_create(48000,channels,c.byref(err)))
                assert decoder and err.value==0
    if tag==0x1f43b675:
        assert track
        for kind,lo,hi in elements(i,j):
            if kind==0xa0:
                lo,hi=next((a,b) for k,a,b in elements(lo,hi) if k==0xa1)
            elif kind!=0xa3: continue
            n,off=vint(lo)
            if n!=track: continue
            assert (data[off+2]&6)==0
            frame=data[off+3:hi]
            samples=(c.c_int16*(5760*channels))()
            size=lib.opus_decode(decoder,frame,len(frame),samples,5760,0)
            assert size>0
            values.extend(samples[:size*channels:channels])
assert len(values)>24000
peak=max(map(abs,values))
print('OPUS frames',len(values),'peak',peak)
assert peak>150
i=next(i for i,v in enumerate(values) if abs(v)>150)+2400
test=values[i:i+24000]
freq=round(sum(a<=0<b for a,b in zip(test,test[1:]))*48000/len(test))
print('OPUS decoded input Hz',freq)
assert len(test)>16000 and 978<=freq<=1016
print('PASS 997 Hz synthetic microphone signal recovered from recorded WebM')
