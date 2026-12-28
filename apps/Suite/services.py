#!/usr/bin/python3
"""Small, unprivileged workers for Dana Suite. All outputs are local unless a URL was requested."""
import ast
import base64
import datetime
import gzip
import hashlib
import io
import json
import math
import operator
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.parse
import urllib.request
import xml.etree.ElementTree as xml

Path = pathlib.Path
data = Path(os.environ.get("XDG_DATA_HOME") or Path.home()/".local/share")
base = data/"danaos/suite"


def command(*args):
    p = subprocess.run(args, capture_output=True, text=True, timeout=30, errors="replace")
    return p.stdout or p.stderr


def fetch(url, max_size=4000000):
    if urllib.parse.urlsplit(url).scheme != "https":
        raise ValueError("Use HTTPS")
    req = urllib.request.Request(url, headers={"User-Agent": "DanaOS/1.0 (+https://github.com/aalsabi/DanaOS)"})
    with urllib.request.urlopen(req, timeout=20) as res:
        if urllib.parse.urlsplit(res.geturl()).scheme != "https":
            raise ValueError("HTTPS required")
        body = res.read(max_size+1)
        if len(body)>max_size:
            raise ValueError("Download too large")
        return body


def location(place, lang="en"):
    query = urllib.parse.urlencode(dict(name=place, language=lang, count=1))
    r = json.loads(fetch("https://geocoding-api.open-meteo.com/v1/search?"+query))
    if not r.get("results"):
        raise ValueError("لم تُعثر على المدينة · Unknown city")
    item = r["results"][0]
    return item["latitude"], item["longitude"]


def weather(place, lang):
    lat, lon = location(place, lang)
    query = urllib.parse.urlencode(dict(latitude=lat, longitude=lon, current="temperature_2m",
        hourly="temperature_2m,precipitation_probability", daily="temperature_2m_max,temperature_2m_min",
        timezone="auto", forecast_days=7))
    reply = json.loads(fetch("https://api.open-meteo.com/v1/forecast?"+query))
    current, hourly, daily = [reply[k] for k in ("current", "hourly", "daily")]
    print(current["temperature_2m"])
    print("الحرارة وفرصة الهطول" if lang=="ar" else "Temperature and chance of precipitation")
    start=int(current["time"][11:13])
    for i in range(start,start+12):
        print(hourly["time"][i][11:],hourly["temperature_2m"][i],"°C",hourly["precipitation_probability"][i],"%")
    print("\n"+("الأسبوع" if lang=="ar" else "Week"))
    for i,day in enumerate(daily["time"]):
        print(day,daily["temperature_2m_min"][i],"–",daily["temperature_2m_max"][i],"°C")
    print("\nOpen-Meteo · CC BY 4.0")


def definition(word,lang):
    word=word.strip().casefold()
    if not word:
        return
    def unpack(s):
        return int.from_bytes(base64.b64decode("A"*(-len(s)%4)+s),"big")
    found=0
    for pair in ("ara-eng","eng-ara"):
        stem=Path("/usr/share/dictd")/("freedict-"+pair)
        with stem.with_suffix(".index").open() as entries:
            for entry in entries:
                key,offset,length,*_=entry.rstrip().split("\t")
                if key.casefold()==word or (pair=="ara-eng" and key=="ال"+word):
                    with gzip.open(stem.with_suffix(".dict.dz")) as f:
                        f.seek(unpack(offset))
                        print(f.read(unpack(length)).decode("utf-8",errors="replace"))
                    found+=1
                    if found>=12:
                        break
    if not found:
        print("لا توجد نتيجة مطابقة" if lang=="ar" else "No exact match")
    print("FreeDict · Arabic ↔ English")


def plot(expr, dim, radius, angle="0"):
    from PIL import Image,ImageDraw
    tree=ast.parse(expr.replace("^","**"), mode="eval")
    if len(expr)>160 or len(list(ast.walk(tree)))>80:
        raise ValueError("Expression too long")
    ops={ast.Add:operator.add,ast.Sub:operator.sub,ast.Mult:operator.mul,ast.Div:operator.truediv,ast.Pow:math.pow}
    funcs={k:getattr(math,k) for k in ("sin","cos","tan","sqrt","log","exp","fabs","log10","atan","asin","acos")}
    funcs["abs"]=abs
    def compile_node(n):
        if isinstance(n,ast.Constant) and type(n.value) in (float,int):
            value=float(n.value)
            return lambda x,y:value
        if isinstance(n,ast.Name) and n.id in ("x","y","pi","e"):
            return lambda x,y:{"x":x,"y":y,"pi":math.pi,"e":math.e}[n.id]
        if isinstance(n,ast.BinOp) and type(n.op) in ops:
            a,b=compile_node(n.left),compile_node(n.right)
            return lambda x,y:ops[type(n.op)](a(x,y),b(x,y))
        if isinstance(n,ast.UnaryOp) and isinstance(n.op,ast.USub):
            f=compile_node(n.operand)
            return lambda x,y:-f(x,y)
        if isinstance(n,ast.Call) and isinstance(n.func,ast.Name) and n.func.id in funcs and len(n.args)==1 and not n.keywords:
            f=compile_node(n.args[0])
            return lambda x,y:funcs[n.func.id](f(x,y))
        raise ValueError("Use x, y, pi, + - * / ^, sin(x), cos(x), sqrt(x)…")
    value=compile_node(tree.body)
    im=Image.new("RGB",(1200,580),"#f6fbff")
    d=ImageDraw.Draw(im)
    for x in range(0,1201,50):
        d.line((x,0,x,580),"#dce8ef")
    for y in range(40,580,50):
        d.line((0,y,1200,y),"#dce8ef")
    d.line((0,290,1200,290),"#71849b",2)
    d.line((600,0,600,580),"#71849b",2)
    rotation=math.radians(float(angle))
    co,si=math.cos(rotation),math.sin(rotation)
    scale=540/int(radius)
    for j in (range(-18,19) if dim=="3D" else (0,)):
        last=None
        for i in range(-540,541,3 if dim=="3D" else 1):
            try:
                z=value(i/scale,j*15/scale)*scale
                if not math.isfinite(z) or abs(z)>1200:
                    last=None
                    continue
                a,b=i*co-j*15*si,i*si+j*15*co
                dest=(600+.73*a+.5*b,290-z+.39*b) if dim=="3D" else (600+i,290-z)
                if last and abs(dest[1]-last[1])<250:
                    d.line([last,dest],(24,133+j*3,188),2 if dim=="3D" else 4)
                last=dest
            except ArithmeticError:
                last=None
            except ValueError:
                last=None
    im.save(base/"plot.png")
    print(base/"plot.png")


def copy(src,dest,prefix,mode):
    source,target=Path(src).resolve(strict=True),Path(dest).resolve()
    if not source.is_dir() or source==target or source in target.parents or "/" in prefix or prefix in (".",".."):
        raise ValueError("Choose a separate destination")
    names=json.load(sys.stdin)
    def transfer(item,out):
        if item.is_symlink() or out.is_symlink() or out.exists():
            raise FileExistsError(out)
        if item.is_dir():
            out.mkdir()
            for child in item.iterdir():
                if not child.is_symlink():
                    transfer(child,out/child.name)
        elif item.is_file():
            with item.open("rb") as original,out.open("xb") as f:
                shutil.copyfileobj(original,f)
    target.mkdir(parents=True,exist_ok=True)
    for name in names:
        if Path(name).name!=name or name in (".","..","") or (source/name).is_symlink():
            raise ValueError("Invalid input")
        original=source/name
        if mode=="copy":
            transfer(original,target/(prefix+name))
        else:
            from PIL import Image
            with Image.open(original) as im:
                with (target/(prefix+original.stem+"."+mode.lower())).open("xb") as f:
                    im.convert("RGB").save(f,format=mode)
    print("✓",len(names))


def journal(action):
    # Passwords and plaintext travel only on the worker's input/output pipes.
    from nacl import pwhash,secret,utils
    data=json.load(sys.stdin)
    when=datetime.date.fromisoformat(data['date']).isoformat()
    folder=base/"private"
    folder.mkdir(mode=0o700,exist_ok=True)
    dest=folder/(when+".dnj")
    password=data["password"].encode()
    if not password:
        raise ValueError("Empty password")
    if action=="unlock":
        raw=dest.read_bytes()
        if not raw.startswith(b"DNJ1") or len(raw)<60:
            raise ValueError("Invalid journal")
        salt=raw[4:20]
    else:
        salt=utils.random(pwhash.argon2id.SALTBYTES)
    key=pwhash.argon2id.kdf(secret.SecretBox.KEY_SIZE,password,salt,
        opslimit=pwhash.argon2id.OPSLIMIT_INTERACTIVE,memlimit=pwhash.argon2id.MEMLIMIT_INTERACTIVE)
    box=secret.SecretBox(key)
    if action=="unlock":
        clear=json.loads(box.decrypt(raw[20:]))
        if clear["date"]!=when:raise ValueError("Incorrect date")
        print(json.dumps({**clear,"revision":hashlib.sha256(raw).hexdigest()}))
    else:
        payload=json.dumps({k:data[k] for k in ("date","html","mood")},ensure_ascii=False).encode()
        if len(payload)>16777216:raise ValueError("Entry too large")
        blob=b"DNJ1"+salt+box.encrypt(payload)
        import fcntl
        with (folder/".lock").open("a") as lock:
            fcntl.flock(lock,fcntl.LOCK_EX)
            old=hashlib.sha256(dest.read_bytes()).hexdigest() if dest.exists() else ""
            if old!=data["revision"]:raise ValueError("Changed in another window")
            with tempfile.NamedTemporaryFile(dir=folder,delete=False) as f:
                f.write(blob)
                f.flush()
                os.fsync(f.fileno())
            os.replace(f.name,dest)
        print(json.dumps({"revision":hashlib.sha256(blob).hexdigest()}))

def dictate(lang,fixture=None):
    if lang not in ("ar","en"):raise ValueError("Unsupported language")
    with tempfile.TemporaryDirectory(prefix="dana-voice-") as tmp:
        name=Path(tmp)/"audio.wav"
        if fixture:
            subprocess.run(["ffmpeg","-loglevel","error","-nostdin","-i",str(Path(fixture).resolve(strict=True)),
              "-t","12","-ac","1","-ar","16000",str(name)],check=True,timeout=20)
        else:
            subprocess.run(["ffmpeg","-loglevel","error","-nostdin","-f","pulse","-i","default",
              "-t","6","-ac","1","-ar","16000",str(name)],check=True,timeout=16)
        rec=subprocess.run(["/usr/libexec/danaos/whisper-cli","-m","/usr/share/danaos/speech/ggml-tiny.bin",
             "-l",lang,"-t","3","-nt","-np","-f",str(name)],capture_output=True,text=True,check=True,timeout=64)
        print(rec.stdout.strip())

def font_move(filename,enable):
    active=data/"fonts"
    inactive=base/"disabled-fonts"
    src,dst=(inactive,active) if enable else (active,inactive)
    name=Path(filename)
    if name.name!=filename or name.suffix.lower() not in (".otf",".ttf"):
        raise ValueError("Invalid font")
    dst.mkdir(exist_ok=True,parents=True)
    if (src/name).is_symlink() or not (src/name).is_file():raise ValueError("Not a user font")
    os.link(src/name,dst/name)
    (src/name).unlink()
    subprocess.run(["fc-cache","-f",str(active)],check=True)
    print(filename)

def metadata():
    result={}
    for raw in json.load(sys.stdin)[:500]:
        p=Path(raw)
        if not p.is_absolute() or not p.is_file():continue
        try:
            rec=subprocess.run(["ffprobe","-v","error","-show_entries","format_tags=artist,album,title",
                "-of","json",str(p)],capture_output=True,timeout=4,check=True)
            tags=json.loads(rec.stdout).get("format",{}).get("tags",{})
            result[raw]={k.lower():str(v)[:180] for k,v in tags.items()}
        except (ValueError,subprocess.SubprocessError):continue
    print(json.dumps(result,ensure_ascii=False))

def relative_host(host):
    # Evaluate only a target explicitly selected by the user, using local state.
    if not host or len(host)>253 or not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9.-]*",host):
        raise ValueError("Invalid host")
    return host

def vcard(mode,filename):
    path=Path(filename)
    if not path.is_absolute() or path.suffix.lower()!=".vcf":raise ValueError("Select a vCard")
    if mode=="export":
        cards=json.load(sys.stdin)
        def clean(v):return str(v).replace("\\","\\\\").replace(";","\\;").replace(",","\\,").replace("\r","").replace("\n","\\n")
        with path.open("x",encoding="utf8",newline="") as f:
            for c in cards:
                f.write("BEGIN:VCARD\r\nVERSION:3.0\r\nFN:"+clean(c[0])+"\r\nTEL:"+clean(c[1])+"\r\nEMAIL:"+clean(c[2])+"\r\nEND:VCARD\r\n")
        print(path)
    else:
        if path.stat().st_size>8388608:raise ValueError("File too large")
        lines=re.sub(r"\n[ \t]","",path.read_text(encoding="utf-8-sig",errors="replace"))
        result=[]
        for block in re.findall("(?ims)^BEGIN:VCARD$(.*?)^END:VCARD$",lines):
            fields={}
            for line in block.splitlines():
                key,_,value=line.partition(":")
                fields.setdefault(key.split(";")[0].split(".")[-1].upper(),re.sub(r"\\([,;\\])",r"\1",value)[:400])
            if fields.get("FN"):result.append([fields.get(k,"") for k in ("FN","TEL","EMAIL")])
        print(json.dumps(result,ensure_ascii=False))

def location_data(place,lang):
    q=urllib.parse.urlencode(dict(name=place,language=lang,count=6))
    return json.loads(fetch("https://geocoding-api.open-meteo.com/v1/search?"+q)).get("results",[])


def service(task,*args):
    if task in ("seal","unlock"):return journal(task)
    if task=="dictate":return dictate(*args)
    if task=="ui-translate":
        terms={}
        for line in Path("/usr/share/danaos/actions-ar.tsv").read_text().splitlines():
            key,_,value=line.partition("\t")
            terms[key.casefold()]=value
        lines=json.load(sys.stdin)[:60]
        result=[terms.get(s.casefold().strip(" .…:")) for s in lines]
        missing=[i for i,v in enumerate(result) if not v]
        for offset in range(0,len(missing),18):
            batch=missing[offset:offset+18]
            proc=subprocess.run(["/usr/libexec/danaos/dana-translate","en_ar"],
                input="\n".join(lines[i][:250] for i in batch),text=True,capture_output=True,timeout=100,check=True)
            translated=proc.stdout.strip().splitlines()
            if len(translated)==len(batch):
                for idx,value in zip(batch,translated):result[idx]=value
        print(json.dumps([line or "—" for line in result],ensure_ascii=False))
        return
    if task=="metadata":return metadata()
    if task=="vcard":return vcard(*args)
    if task=="font-enable":return font_move(args[0],args[1]=="1")
    if task=="places":
        hits=location_data(*args)
        for hit in hits:
            print(hit["name"],hit.get("admin1",""),hit.get("country","")," · ",hit["latitude"],hit["longitude"])
        if not hits:raise ValueError("لا توجد نتائج · No results")
        return
    if task=="nearby":
        for service in ("_smb._tcp","_sftp-ssh._tcp"):
            for entry in command("avahi-browse","-rtp",service).splitlines():
                fields=entry.split(";")
                if len(fields)>8 and fields[0]=="=" and fields[2]=="IPv4":
                    print(("smb://" if service.startswith("_smb") else "sftp://")+fields[7]+":"+fields[8]+"/")
        return
    if task=="associate":
        dev,profile=args
        if not re.fullmatch(r"/org/freedesktop/ColorManager/devices/[a-zA-Z0-9_]+",dev) or not re.fullmatch(r"/org/freedesktop/ColorManager/profiles/[a-zA-Z0-9_]+",profile):
            raise ValueError("Choose device and profile object paths")
        subprocess.run(["colormgr","device-add-profile",dev,profile],check=True,timeout=15)
        subprocess.run(["colormgr","device-make-profile-default",dev,profile],check=True,timeout=15)
        print(profile)
        return
    if task=="hardware":
        for cmd in [("uname","-srmo"),("hostnamectl",),("lspci","-nnk"),("lsusb",),("pactl","info"),("lscpu",),("free","-h"),("lsblk","-o","NAME,TYPE,SIZE,FSTYPE"),("ip","-br","link"),("upower","-d"),("lsmod",),("dpkg-query","-W")]:
            if shutil.which(cmd[0]):
                print(command(*cmd))
        for f in Path("/sys/class/drm").glob("card[0-9]/device/driver"):
            print(f, f.resolve().name)
    elif task=="print":
        print(command("lpstat","-t"))
    elif task=="midi":
        for cmd in [("wpctl","status"),("aconnect","-l"),("pw-link","-l")]:
            print(command(*cmd))
    elif task=="profiles":
        print(command("colormgr","get-devices"),command("colormgr","get-profiles"))
    elif task=="directory":
        print(command("systemctl","is-active","sssd"))
        print(command("realm","list") or "No domain · لا يوجد نطاق")
    elif task=="font":
        p=Path(args[0])
        if not p.is_file() or p.suffix.lower() not in (".otf",".ttf"):
            raise ValueError("Invalid font")
        fonts=data/"fonts"
        fonts.mkdir(exist_ok=True,parents=True)
        digest=hashlib.sha256(p.read_bytes()).digest()
        for other in list(fonts.glob("*"))+list((base/"disabled-fonts").glob("*")):
            if other.is_file() and other.stat().st_size==p.stat().st_size and hashlib.sha256(other.read_bytes()).digest()==digest:
                raise ValueError("Duplicate · خط مكرّر")
        with (fonts/p.name).open("xb") as dest,p.open("rb") as src:
            shutil.copyfileobj(src,dest)
        subprocess.run(["fc-cache",str(fonts)],check=True)
    elif task=="plot":
        plot(*args)
    elif task=="copy":
        copy(*args)
    elif task=="dictionary":
        definition(*args)
    elif task=="weather":
        weather(*args)
    elif task=="route":
        pair=";".join(",".join(map(str,location(s))) for s in args)
        print("https://www.openstreetmap.org/directions?"+urllib.parse.urlencode(dict(engine="fossgis_osrm_car",route=pair)))
    elif task=="podcast":
        content=fetch(args[0])
        if b"<!ENTITY" in content.upper():
            raise ValueError("Unexpected data")
        root=xml.fromstring(content)
        episodes=[]
        for item in root.findall(".//item")[:150]:
            enc=item.find("enclosure")
            if enc is not None and enc.get("url","").startswith("https://"):
                episodes.append([item.findtext("title","Episode"),enc.get("url")])
        print(json.dumps(episodes))
    elif task=="download":
        u,path=args
        folder=Path(path)
        folder.mkdir(parents=True,exist_ok=True)
        if not u.startswith("https://"):
            raise ValueError("HTTPS required")
        media=Path(urllib.parse.unquote(urllib.parse.urlsplit(u).path)).name
        if Path(media).suffix.lower() not in (".mp3",".ogg",".m4a",".opus",".wav",".aac"):
            raise ValueError("Unsupported audio")
        with tempfile.NamedTemporaryFile(dir=folder) as tmp:
            subprocess.run(["curl","--proto","=https","--fail","--location","--silent","--max-filesize","512M","-o",tmp.name,u],check=True,timeout=245)
            os.link(tmp.name,folder/media)
    elif task=="studio-download":
        url=("https://huggingface.co/stable-diffusion-v1-5/stable-diffusion-v1-5/resolve/"
             "451f4fe16113bff5a5d2269ed5ad43b0592e9a14/v1-5-pruned-emaonly.safetensors")
        dest=base/"v1-5-pruned-emaonly.safetensors"
        expected="6ce0161689b3853acaa03779ec93eafe75a02f4ced659bee03f50797806fa2fa"
        size=4265146304
        def verified(p):
            if p.is_symlink() or p.stat().st_size!=size:
                return False
            with p.open("rb") as src:
                return hashlib.file_digest(src,"sha256").hexdigest()==expected
        if dest.exists():
            if not verified(dest):
                raise ValueError("A different file already exists")
        else:
            if shutil.disk_usage(base).free<size+256*1024**2:
                raise ValueError("Insufficient disk space")
            with tempfile.NamedTemporaryFile(dir=base) as temp:
                with urllib.request.urlopen(url,timeout=90) as response:
                    if not response.url.startswith("https://"):
                        raise ValueError("HTTPS required")
                    while chunk:=response.read(1024*1024):
                        if temp.tell()+len(chunk)>size:
                            raise ValueError("Invalid model size")
                        temp.write(chunk)
                    temp.flush()
                if not verified(Path(temp.name)):
                    raise ValueError("Model checksum mismatch")
                os.link(temp.name,dest)
        print(dest)
    elif task=="wave":
        p=subprocess.run(["ffmpeg","-v","error","-nostdin","-i",args[0],"-filter_complex","showwavespic=s=740x144:colors=0x1489aa","-frames:v","1","-f","image2pipe","-vcodec","png","-"],capture_output=True,check=True)
        print(base64.b64encode(p.stdout).decode())
    elif task in ("pdfpage", "pdfcopy", "pdfoverlay"):
        from pypdf import PdfReader, PdfWriter
        src=Path(args[0]).resolve(strict=True)
        reader=PdfReader(src)
        if reader.is_encrypted:
            raise ValueError("Unlock a copy first")
        page=int(args[1])
        count=len(reader.pages)
        if page < 1 or page > count:
            raise ValueError("Invalid page")
        if task=="pdfpage":
            with tempfile.TemporaryDirectory(dir=base) as tmp:
                name=Path(tmp)/"render"
                subprocess.run(["pdftoppm","-f",str(page),"-l",str(page),"-singlefile","-png",
                                "-scale-to","2000",str(src),str(name)],check=True,timeout=35)
                # Send the raster directly to the app. Never leave a signed page on disk.
                print(count,base64.b64encode(name.with_suffix(".png").read_bytes()).decode())
            return
        from PIL import Image
        dest=Path(args[2])
        if not dest.is_absolute() or dest.suffix.lower()!=".pdf" or dest.exists() or dest.is_symlink():
            raise ValueError("Choose a new PDF filename")
        original=reader.pages[page-1]
        width,height=float(original.mediabox.width),float(original.mediabox.height)
        if original.rotation % 180:
            width,height=height,width
        writer=PdfWriter(clone_from=reader)
        if task=="pdfoverlay":
            target=writer.pages[page-1]
            if target.rotation:
                target.transfer_rotation_to_content()
            stamp=PdfReader(io.BytesIO(sys.stdin.buffer.read(64*1024*1024))).pages[0]
            stamp.scale_to(width,height)
            target.merge_translated_page(stamp,float(target.mediabox.left),float(target.mediabox.bottom))
        else:
            img=Image.open(io.BytesIO(sys.stdin.buffer.read(64*1024*1024)),formats=["PNG"])
            if img.width*img.height>40000000:
                raise ValueError("Image too large")
            raster=io.BytesIO()
            img.convert("RGB").save(raster,format="PDF",quality=96)
            signed=PdfReader(raster).pages[0]
            signed.scale_to(width,height)
            writer.remove_page(page-1)
            writer.insert_page(signed,page-1)
        if len(writer.pages)!=count:
            raise ValueError("Page count changed")
        with tempfile.NamedTemporaryFile(dir=dest.parent) as out:
            writer.write(out)
            out.flush()
            if len(PdfReader(out.name).pages)!=count:
                raise ValueError("Could not verify export")
            os.link(out.name,dest)
        print(dest)
    elif task in ("scan","gphoto"):
        from PIL import Image
        folder=Path(args[0])
        if not folder.is_absolute():
            raise ValueError("Choose a folder")
        folder.mkdir(parents=True,exist_ok=True)
        if task=="scan":
            p=subprocess.run(["scanimage","--format=png"],capture_output=True,check=True)
            name=folder/("Scan-"+str(time.time_ns())+".pdf")
            Image.open(io.BytesIO(p.stdout)).convert("RGB").save(name)
            print(name)
        else:
            subprocess.run(["gphoto2","--skip-existing","--get-all-files"],cwd=folder,check=True)
    else:
        raise ValueError("Unsupported action")


if __name__=="__main__":
    os.umask(0o077)
    base.mkdir(parents=True,exist_ok=True)
    try:
        service(*sys.argv[1:])
    except Exception as e:
        print(str(e),file=sys.stderr)
        sys.exit(1)
