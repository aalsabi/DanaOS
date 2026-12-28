"""Exercise the unprivileged checker on disposable regular files only."""
import importlib.util, pathlib, subprocess, sys, tempfile, struct
P=pathlib.Path
sys.dont_write_bytecode=True
exe=sys.argv[1]
spec=importlib.util.spec_from_file_location("fixtures", P(__file__).with_name("volume-check.py"))
f=importlib.util.module_from_spec(spec)
spec.loader.exec_module(f)
def exercise(path, fs, image, offsets, data):
    def expect(mode, result):
        before=path.read_bytes()
        out=subprocess.run([exe,fs,path,mode],text=True,capture_output=True)
        assert out.returncode==0 and out.stdout.strip()==result,(mode,result,out.stdout,out.stderr)
        if result!='repaired':
            assert before==path.read_bytes()
    path.write_bytes(image)
    expect("scan","clean")
    expect("repair","clean")
    expect("cancel","cancelled")
    for pos in offsets:
        bad=image.copy()
        bad[pos]^=1
        path.write_bytes(bad)
        expect("scan","repairable")
        expect("stale","changed")
        expect("repair","repaired")
        assert image==path.read_bytes()
        bad[offsets[1] if pos==offsets[0] else offsets[0]]^=1
        path.write_bytes(bad)
        expect("repair","unsafe")
    bad=image.copy()
    bad[data]^=1
    path.write_bytes(bad)
    expect("repair","unsafe")
    bad[offsets[0]]^=1
    path.write_bytes(bad)
    expect("repair","unsafe")
    path.write_bytes(image[:len(image)//2])
    expect("repair","unsafe")

def simulated_nilfs():
    image=f.nilfs()
    bs=4096
    seg=bytearray(bs*5)
    struct.pack_into('<IHHQ',seg,8,0x1eaffa11,64,7,42)
    struct.pack_into('<III',seg,40,5,0,64)
    struct.pack_into('<Q',seg,56,1)
    struct.pack_into('<Q',seg,bs+32,4)
    struct.pack_into('<Q',seg,bs+64,5)
    struct.pack_into('<Q',seg,2*bs+192+24,1)
    struct.pack_into('<QQ',seg,3*bs,14,1)
    struct.pack_into('<II',seg,3*bs+40,5,2)
    root=bs*4
    struct.pack_into('<H',seg,root+4,400)
    for i,k,p in [(0,2,3),(1,0,1),(2,0,2)]:
        struct.pack_into('<Q',seg,root+16+128*i+64+k*8,p)
    seed=721
    struct.pack_into('<I',seg,root,f.crc(seg[root+4:root+400],seed))
    struct.pack_into('<I',seg,4,f.crc(seg[8:64],seed))
    struct.pack_into('<I',seg,0,f.crc(seg[4:],seed))
    image[8192:8192+len(seg)]=seg
    for pos in [1024,len(image)-4096]:
        struct.pack_into('<Q',image,pos+24,15)
        struct.pack_into('<Q',image,pos+40,2)
        struct.pack_into('<Q',image,pos+56,1)
        struct.pack_into('<HHHH',image,pos+144,128,32,192,16)
        struct.pack_into('<I',image,pos+16,0)
        struct.pack_into('<I',image,pos+16,f.crc(image[pos:pos+280],seed))
    return image

def simulated_udf(bs):
    disk=f.udf(bs)
    def desc(p,tag,location,values=(),size=512):
        block=bytearray(size)
        for pos,val in values:
            if isinstance(val,(bytes,bytearray)):block[pos:pos+len(val)]=val
            else:struct.pack_into('<I',block,pos,val)
        struct.pack_into('<HHBBHHHI',block,0,tag,3,0,0,1,f.crc_hqx(block[16:],0),size-16,location)
        block[4]=sum(block[:16])%256
        disk[p*bs:p*bs+size]=block
        return block
    for pos in [260,950]:
        desc(pos+1,5,pos+1,[(64,bs),(188,300),(192,600)])
        desc(pos+2,6,pos+2,[(212,bs),(248,bs),(252,1),(264,6),(268,1),(432,bs),(436,275),(440,0x10601)])
    desc(275,9,275,[(28,1),(72,1),(80,597),(84,600),(124,1)])
    desc(300,264,0,[(16,600),(20,75)],24)
    disk[300*bs+24:300*bs+99]=b'\xf8'+b'\xff'*74
    desc(301,256,1,[(400,bs),(404,2)])
    fid=desc(302,257,2,[(18,10),(20,bs),(24,2)],40)
    desc(302,266,2,[(27,4),(34,3),(56,40),(212,40),(216,fid)],256)
    return disk

with tempfile.TemporaryDirectory() as td:
    path=P(td)/'image'
    if len(sys.argv)>2:
        for fs,raw in zip(('nilfs2','udf'),sys.argv[2:]):
            image=bytearray(P(raw).read_bytes())
            if fs=='nilfs2':
                offsets=[1024+140, len(image)-4096+140]
                data=image.index(b'DANA-CHECK-FILE-2026')
            else:
                a,b=struct.unpack_from('<I4xI',image,256*512+20)
                offsets=[a*512+128,b*512+128]
                data=struct.unpack_from('<I',image,(a+2)*512+188)[0]*512
            exercise(path,fs,image,offsets,data)
    else:
        image=f.nilfs()
        path.write_bytes(image)
        out=subprocess.run([exe,'nilfs2',path,'scan'],capture_output=True)
        assert out.returncode==0 and out.stdout==b'unsafe\n', 'A master record without a segment usage file is not a full check'

        exercise(path,'nilfs2',simulated_nilfs(),[1164,-4096+140],12500)
        for bs in [1024,2048,4096]:
            exercise(path,'udf',simulated_udf(bs),[260*bs+128,950*bs+128],302*bs+160)
    print('PASS: full scan, cancel, both copies, stale approval, exact repair, multi-fault refusal and truncation')
