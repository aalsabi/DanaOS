#!/usr/bin/env python3
"""Stage the pinned CPU-only cli and its private libraries in a disposable image tree."""
import hashlib
from pathlib import Path
import sys
import zipfile

source = Path(sys.argv[1])
dest = Path(sys.argv[2]).resolve()
if dest == Path("/") or not dest.is_dir():
    raise SystemExit("Provide the root of a disposable staging directory")
if hashlib.sha256(source.read_bytes()).hexdigest() != "d4ea6a1a1e3d98ae55efb136ea62c1e86406547896766fc14dd75cc75e9393dd":
    raise SystemExit("Wrong upstream build")
library = dest / "opt/dana-studio"
library.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(source) as z:
    for item in z.namelist():
        if Path(item).name != item or not (item == "sd-cli" or item.endswith(".txt") or
                                           (item.startswith("lib") and ".so" in item)):
            continue
        (library / item).write_bytes(z.read(item))
        (library / item).chmod(0o755 if item == "sd-cli" else 0o644)
launcher = dest / "usr/bin/sd-cli"
launcher.parent.mkdir(parents=True, exist_ok=True)
launcher.write_text("""#!/bin/sh
export LD_LIBRARY_PATH=/opt/dana-studio
exec /opt/dana-studio/sd-cli "$@"
""")
launcher.chmod(0o755)
