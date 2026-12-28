#!/usr/bin/python3
"""Exercise the DanaOS transfer engine with an ephemeral Drive authorization.

For a real run use tools/test-google-vm, not a personal desktop. The
--fixture path never invokes OAuth, uses aliases and is safe for CTest.
"""
import hashlib
import json
import os
from pathlib import Path
import runpy
import secrets
import shutil
import sys
import tempfile
import time
import uuid

os.umask(0o077)
fixture = sys.argv[1:] == ["--fixture"]
if not fixture:
    if (sys.argv[1:] or not sys.stdin.isatty() or Path.home()!=Path("/home/dana")
            or "boot=live" not in Path("/proc/cmdline").read_text().split()
            or "dana.google_test" not in Path("/proc/cmdline").read_text().split()
            or Path("/sys/class/dmi/id/product_name").read_text().strip()!="DanaOS-Google-Lab"):
        sys.exit("Only available in the dedicated live test VM")
elif not shutil.which("rclone"):
    sys.exit(77)


def note(code):
    # Constant diagnostics only. No input, credentials, provider output or URLs.
    print(code, flush=True)
    port = Path("/dev/virtio-ports/org.danaos.result")
    if not fixture and port.exists():
        with port.open("wb",buffering=0) as channel:
            channel.write((code+"\n").encode("ascii"))


def run():
    if not fixture:
        note("READY")
        print("DanaOS   |   Google Drive\n\n"
              "Use a desktop OAuth client or press Enter for the shared one.\n"
              "Allow rclone only the files it creates (drive.file).\n"
              "Two synthetic files will be checked and moved to Trash.\n"
              "No personal folders are synchronised. Close this VM to cancel.\n"
              "تستخدم التجربة ملفين مؤقتين فقط.")
    work = None if fixture else "/home/dana"
    with tempfile.TemporaryDirectory(dir=work, prefix=".drive-test-") as d:
        tmp = Path(d)
        if fixture:
            os.environ["HOME"] = d
        os.environ["XDG_CONFIG_HOME"] = d
        os.environ["XDG_RUNTIME_DIR"] = d if fixture else os.environ["XDG_RUNTIME_DIR"]
        tool = Path(__file__).resolve().parents[1]/"session/dana-cloud" if fixture and Path(__file__).name=="google-live.py" else Path("/usr/libexec/danaos/dana-cloud")
        cloud = runpy.run_path(str(tool))
        runner, cfg, key = cloud["rclone"], cloud["config"], cloud["key"]
        cfg.parent.mkdir(parents=True)
        key.parent.mkdir(mode=0o700,exist_ok=True)
        # Keep this trial independent of any active user service key.
        if key.exists() or key.is_symlink():
            raise ValueError
        key.write_text(secrets.token_urlsafe(40)+"\n")
        try:
            if fixture:
                cfg.write_text("[google]\ntype = alias\nremote = "+str(tmp/"fake")+"\n")
                runner("config","encryption","set")
                if not cloud["encrypted"](cfg):
                    raise ValueError
            else:
                client, secret = cloud["ask_google_client"]()
                cloud["prepare_google"](cfg,client,secret)
                print("Keep the VM open until GOOGLE_LIVE_OK appears.\n"
                      "ارجع إلى هذه النافذة وانتظر النتيجة قبل إغلاق المحاكي.", flush=True)
                note("OPENING_BROWSER")
                cloud["authorize_google"](client, "drive.file", timeout=900)
                note("AUTHORIZED_LIMITED")
            if set(runner("listremotes").splitlines()) != {b"google:"}:
                raise ValueError
            trial = uuid.uuid4().hex
            root = "google:DanaOS-Check-"+trial
            local = tmp/"Sync"
            local.mkdir()
            originals = {"one.txt": ("DanaOS out "+trial+"\n").encode(),
                         "two.txt": ("DanaOS in "+trial+"\n").encode()}
            expected = {n:hashlib.sha256(v).hexdigest() for n,v in originals.items()}
            (local/"one.txt").write_bytes(originals["one.txt"])
            (tmp/"two.txt").write_bytes(originals["two.txt"])
            runner("mkdir",root)
            if cloud["listing"](root):
                raise ValueError
            try:
                runner("copyto","--immutable",str(tmp/"two.txt"),root+"/two.txt")
                for cycle, count in enumerate((2,0)):
                    cloud["reconcile"](False, (str(local),root))
                    result=json.loads(cloud["status"].read_text())
                    if result["copied"]!=count or result["missing"] or result["conflicts"]:
                        raise ValueError
                    for name, value in originals.items():
                        if (local/name).read_bytes()!=value or cloud["digest"](root+"/"+name)!=expected[name]:
                            raise ValueError
                    note("VERIFIED_BOTH_DIRECTIONS" if cycle==0 else "VERIFIED_NO_REPEATS")
            finally:
                # Never purge a tree. Only remove the exact synthetic bytes with
                # the names created during this trial, even after interruption.
                files = cloud["listing"](root)
                for name, value in expected.items():
                    if name in files and cloud["digest"](root+"/"+name)==value:
                        runner("deletefile","--drive-use-trash=true",root+"/"+name)
                if cloud["listing"](root):
                    raise ValueError
                runner("rmdir","--drive-use-trash=true",root)
                note("TEST_FOLDER_CLEANED")
        finally:
            key.unlink(missing_ok=True)
    note("FIXTURE_OK" if fixture else "GOOGLE_LIVE_OK")


if fixture:
    run()
else:
    try:
        run()
    except (Exception,KeyboardInterrupt):
        note("CANCELLED_OR_FAILED")
        print("No success recorded. Review your connection or provider consent.\n"
              "If the network stopped, check the new DanaOS-Check folder in Drive.")
    print("Close this VM when finished. You may revoke rclone access in your Google account.")
    time.sleep(300)
