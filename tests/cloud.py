"""Exercise the real encrypted rclone config, with two offline, temporary alias remotes."""
import fcntl, json, os, pathlib, shutil, subprocess, sys, tempfile
P = pathlib.Path
tool = P(sys.argv[1]) if len(sys.argv) > 1 else P(__file__).resolve().parents[1]/"session/dana-cloud"
if not shutil.which("rclone") or "iclouddrive" not in subprocess.check_output(
        ["rclone", "help", "backends"], text=True):
    print("Requires rclone with iclouddrive")
    sys.exit(77)
with tempfile.TemporaryDirectory() as home:
    os.umask(0o077)
    root = P(home)
    env = dict(HOME=home, XDG_CONFIG_HOME=home, XDG_RUNTIME_DIR=home, PATH=os.environ["PATH"])
    base = root/"danaos/cloud"
    base.mkdir(parents=True)
    runtime = root/"dana-cloud"
    runtime.mkdir()
    key = runtime/"unlock"
    key.write_text("temporary-test-key\n")
    cfg = base/"pair.conf"
    sides = [root/"a", root/"b"]
    cfg.write_text("".join(f"[{r}]\ntype = alias\nremote = {s}\n"
                           for r, s in zip(("apple","google"), sides)))
    subprocess.run(["rclone","--password-command",f"cat {key}","--config",cfg,
                    "config","encryption","set"], check=True, env=env)
    assert b"RCLONE_ENCRYPT_V0" in cfg.read_bytes()
    def call(action, ok=True):
        p = subprocess.run([sys.executable, tool, action],env=env,stdin=subprocess.DEVNULL,capture_output=True,timeout=90)
        assert (p.returncode == 0) == ok, (action,p.returncode,p.stdout,p.stderr)
        assert b"temporary-test-key" not in p.stdout+p.stderr
    def result():
        return json.loads((base/"status.json").read_text())
    a,b = [x/"DanaOS/Sync" for x in sides]
    call("tick")
    assert not a.exists()
    for d in (a,b):
        (d/"عربي").mkdir(parents=True)
    (a/"عربي/hello.txt").write_text("test1")
    (b/"second").write_bytes(b"")
    call("enable")
    call("tick")
    assert (a/"second").read_bytes()==b"" and (b/"عربي/hello.txt").read_text()=="test1",result()
    assert result()["copied"]==2
    call("tick")
    assert result()["copied"]==0
    (b/"عربي/hello.txt").write_text("test2")
    call("tick")
    assert (a/"عربي/hello.txt").read_text()=="test2", result()
    assert any(f.read_text()=="test1" for f in (sides[0]/"DanaOS/Versions").rglob("hello.txt"))
    print("PASS both directions, Arabic nested files, empty files, versioned edits and idempotence")
    (a/"second").write_text("apple")
    (b/"second").write_text("google")
    (a/"عربي/hello.txt").unlink()
    call("tick")
    assert (a/"second").read_text()=="apple" and (b/"second").read_text()=="google"
    assert not (a/"عربي/hello.txt").exists() and (b/"عربي/hello.txt").exists()
    assert result()["conflicts"]==["second"] and len(result()["missing"])==1, result()
    print("PASS double edits retained, no deletion or restoration propagated")
    (a/"new").write_text("local")
    with (base/"lock").open("a") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX)
        call("tick",False)
        call("pause")
    call("tick")
    assert not (b/"new").exists()
    call("enable")
    key.unlink()
    call("tick")
    assert not (b/"new").exists()
    key.write_text("wrong\n")
    call("tick",False)
    assert not (b/"new").exists()
    key.write_text("temporary-test-key\n")
    call("tick")
    assert (b/"new").read_text()=="local"
    (b/"new").write_text("updated")
    b.rename(b.with_name("offline"))
    call("tick",False)
    assert result()["state"]=="error" and (a/"new").read_text()=="local"
    b.with_name("offline").rename(b)
    (b/"NEW").write_text("ambiguous")
    call("tick",False)
    assert (a/"new").read_text()=="local"
    (b/"NEW").unlink()
    call("tick")
    assert (a/"new").read_text()=="updated"
    print("PASS missing root, case collision, fail closed and retry")
    (base/"pair.conf.old").write_bytes(cfg.read_bytes())
    call("forget")
    assert not (base/"pair.conf.old").exists()
    assert not cfg.exists() and not key.exists() and not (base/"enabled").exists()
    assert (b/"new").read_text()=="updated"
    print("PASS mutual exclusion, pause, locked session, wrong passphrase, retry and unlink")
    # A single Google remote should pair with a separate folder under HOME.
    key.write_text("temporary-test-key\n")
    cloud = root/"test drive"
    cfg.write_text(f"[google]\ntype = alias\nremote = {cloud}\n")
    subprocess.run(["rclone","--password-command",f"cat {key}","--config",cfg,
                    "config","encryption","set"],check=True,env=env)
    local = root/"DanaOS-Google/Sync"
    remote = cloud/"DanaOS-Google/Sync"
    local.mkdir(parents=True)
    remote.mkdir(parents=True)
    (local/"one").write_text("initial")
    (remote/"two").write_text("from google")
    call("once")
    assert (remote/"one").read_text()=="initial" and (local/"two").read_text()=="from google"
    (remote/"one").write_text("changed")
    call("once")
    assert (local/"one").read_text()=="changed"
    assert any(f.read_text()=="initial" for f in (local.parent/"Versions").rglob("one"))
    # An editor or import can preserve both byte length and modification time.
    before = (local/"one").stat()
    (local/"one").write_text("updated")
    os.utime(local/"one", ns=(before.st_atime_ns, before.st_mtime_ns))
    call("enable")
    call("tick")
    assert (remote/"one").read_text()=="updated" and result()["copied"]==1
    call("tick")
    assert result()["copied"]==0
    before = (remote/"one").stat()
    (remote/"one").write_text("reverse")
    os.utime(remote/"one", ns=(before.st_atime_ns, before.st_mtime_ns))
    call("tick")
    assert (local/"one").read_text()=="reverse" and result()["copied"]==1
    print("PASS automatic Google-only copies after same-length edits with restored timestamps")
    (local/"sensitive").symlink_to(root)
    (remote/"sensitive").mkdir()
    (remote/"sensitive/do-not-create").write_text("outside")
    call("once",False)
    assert not (root/"do-not-create").exists()
    print("PASS Google-only layout, both directions, local history and symlink refusal")
    (local/"sensitive").unlink()
    (remote/"sensitive/do-not-create").unlink()
    (remote/"sensitive").rmdir()
    (local/"one").write_text("computer")
    (remote/"one").write_text("online")
    (local/"two").unlink()
    call("once")
    report=result()
    assert report["conflicts"]==["one"] and report["missing"]==["two"]
    def resolve(name,ok=True):
        request={"name":name,"review":report.get("review","")}
        p=subprocess.run([sys.executable,tool,"resolve"],env=env,input=json.dumps(request).encode(),
                         capture_output=True,timeout=90)
        assert (p.returncode==0)==ok, (name,p.returncode,p.stderr)
    resolve("../one",False)
    (remote/"two").write_text("updated during review")
    resolve("two",False)
    assert not (local/"two").exists()
    call("once")
    resolve("one",False)  # stale dialog from the previous run
    report=result()
    resolve("one")
    assert (local/"one").read_text()==(remote/"one").read_text()=="computer"
    for side in (local,remote):
        extra=[f for f in side.iterdir() if f.is_file() and f.name not in ("one","two")]
        assert len(extra)==1 and extra[0].read_text()=="online"
    assert result()["missing"]==["two"] and not (local/"two").exists()
    resolve("two")
    assert (local/"two").read_text()=="updated during review"
    call("once")
    assert not result()["missing"] and not result()["conflicts"] and result()["copied"]==0
    print("PASS selective restore, preserve both revisions, reject stale consent and changed files")
