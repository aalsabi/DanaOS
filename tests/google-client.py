"""Non-interactive test of a desktop OAuth client. No browser or network request."""
from pathlib import Path
import json, os, runpy, shutil, sys, tempfile

if not shutil.which("rclone"):
    sys.exit(77)
os.umask(0o077)
with tempfile.TemporaryDirectory() as test:
    os.environ.update(HOME=test, XDG_CONFIG_HOME=test, XDG_RUNTIME_DIR=test)
    cloud = runpy.run_path(str(Path(__file__).resolve().parents[1]/"session/dana-cloud"))
    key = cloud["key"]
    key.parent.mkdir()
    key.write_text("disposable test passphrase\n")
    cfg = cloud["config"]
    cfg.parent.mkdir(parents=True)
    client_id = "1234-nonfunctional.apps.googleusercontent.com"
    secret = "GOCSPX-TEST_only_not_a_credential"
    for name, value in [("invalid", secret), (client_id, ""), (client_id, secret+"\nscope = drive"),
                        (client_id+"\n[other]", secret)]:
        try:
            cloud["prepare_google"](cfg, name, value)
        except ValueError:
            continue
        raise AssertionError("Invalid fields accepted")
    cloud["prepare_google"](cfg, client_id, secret)
    assert cloud["encrypted"](cfg)
    assert all(secret.encode() not in p.read_bytes() for p in cfg.parent.iterdir())
    # Stop at the first OAuth configuration question, before any provider request.
    answer = json.loads(cloud["rclone"]("config","update","google","scope","drive.file",
                                         "--non-interactive",timeout=8))
    assert answer.get("State") and not answer.get("Error")
    stored = json.loads(cloud["rclone"]("config","dump"))["google"]
    assert stored["client_id"] == client_id and stored["client_secret"] == secret
    assert stored["scope"] == "drive.file" and not stored.get("token")
    print("PASS private Google desktop client configuration and restricted scope before authorization")
