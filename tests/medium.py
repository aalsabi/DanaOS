#!/usr/bin/python3
"""Inspect a rebuilt DanaOS ISO in userspace without mounting or executing it."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import tempfile
import tomllib

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("image", type=Path)
parser.add_argument("--hardware", action="store_true", help="verify the optional multi-display image")
parser.add_argument("--against-debs", type=Path,
                    help="compare installed executable and library bytes with a local package set")
args = parser.parse_args()
if not args.image.is_file():
    parser.error("expected a regular ISO file")


def require(condition, reason):
    if not condition:
        raise SystemExit("FAIL: " + reason)


with tempfile.TemporaryDirectory() as tmp:
    medium = Path(tmp) / "disc"
    iso = ["xorriso", "-report_about", "WARNING", "-indev", args.image.absolute()]
    report = subprocess.check_output([*iso, "-report_el_torito", "plain"], text=True)
    for platform in ("BIOS", "UEFI"):
        require(re.search(r"El Torito boot img.*" + platform, report), platform + " boot entry")
    subprocess.run(["xorriso", "-osirrox", "on", *iso[1:], "-extract", "/", medium], check=True)
    checks = list(medium.glob("*sum.txt"))
    require(checks, "missing medium checksum list")
    for f in checks:
        program = f.stem
        require(program in ("md5sum", "sha1sum", "sha256sum", "sha512sum"), "unknown manifest")
        subprocess.run([program, "--quiet", "-c", f.name], cwd=medium, check=True)
    print("PASS: BIOS and UEFI boot entries and media checksums")
    grub = "\n".join(f.read_text() for f in (medium / "boot/grub").glob("*.cfg"))
    legacy = "\n".join(f.read_text() for f in (medium / "isolinux").rglob("*.cfg"))
    for config in (grub, legacy):
        require("boot=live" in config and "/install" in config, "missing live or installer option")
    require("rescue/enable=true" in grub, "missing rescue option")
    require(list(medium.glob("install*/initrd.gz")), "missing Debian Installer initrd")
    image = medium / "live/filesystem.squashfs"

    def read(path):
        return subprocess.check_output(["unsquashfs", "-processors", "2", "-cat", image, path])

    resolver = subprocess.check_output(
        ["unsquashfs", "-ll", image, "etc/resolv.conf"], text=True)
    require("etc/resolv.conf -> ../run/systemd/resolve/stub-resolv.conf" in resolver,
            "image must follow systemd-resolved instead of an empty build-time resolv.conf")
    require(re.search(rb"^hosts:.*\bresolve\b", read("etc/nsswitch.conf"), re.M),
            "NSS must resolve names when the installer replaces resolv.conf")
    require(b'set -- "$@" DISPLAY' in read("usr/bin/dana-shell-supervisor"),
            "Xwayland display missing in the activation environment")
    login = tomllib.loads(read("etc/greetd/config.toml").decode())
    require("initial_session" not in login and login["default_session"]["user"] == "_greetd",
            "installed login must use greetd")
    script = read("usr/local/sbin/dana-greeter-config")
    for token in [b"/run/live/medium", b"boot=live", b"/run/dana-greetd.toml"]:
        require(token in script, "live session guard")
    status = read("var/lib/dpkg/status").decode().split("\n\n")
    installed = {block.splitlines()[0][9:] for block in status
                 if block.startswith("Package: ") and "\nStatus: install ok installed\n" in block}
    require(hashlib.sha256(read("usr/bin/rclone")).hexdigest() == "61cf690cecc327eb3d9cfa0fcb2555f1a068c580ab59ae2bbd87f15ddd9c2192",
            "wrong cloud connector")
    require(b"dana-cloud.timer" in read("usr/lib/systemd/user/dana-session.target"), "sync timer")
    require(read("usr/libexec/danaos/dana-display").startswith(b"#!/usr/bin/python3"), "display rollback helper")
    require(read("usr/libexec/danaos/dana-menus").startswith(b"#!/usr/bin/python3"), "external menu importer")
    require(b"dana-frame" in read("usr/share/danaos/wayfire.ini"), "frame plugin enabled")
    require(b"MOZ_GTK_TITLEBAR_DECORATION" in read("usr/bin/dana-session"), "Firefox titlebar")
    require(read("usr/libexec/danaos/dana-flat-style").startswith(b"#!/usr/bin/python3"), "Flatpak GTK style")
    require(b"SO_PEERCRED" in read("usr/libexec/danaos/dana_waymenu.py"), "Wayland application menu transport")
    require(b"getApplicationMenu" in read("usr/share/danaos/sdk/dana-menu.cjs"), "optional application adapter")
    require(b"custom_chrome_frame" in read("usr/libexec/danaos/dana-chromium") and b"dana-chromium" in read("etc/chromium.d/dana-frame"), "Chromium system frame")
    require(read("usr/lib/x86_64-linux-gnu/wayfire/libdana-frame.so").startswith(b"\x7fELF"), "frame module")
    require(b"headerbar" in read("usr/share/themes/DanaOS/gtk-3.0/shell.css"), "GTK 3 appearance")
    cloud = read("usr/libexec/danaos/dana-cloud")
    require(b"RCLONE_ENCRYPT_V0" in cloud, "cloud profile guard")
    require(all(phrase in cloud for phrase in (b"setup-google", b"DanaOS-Google/Sync",
                                               b"apple:DanaOS/Sync", b"checked_local")),
            "single and paired cloud sync profiles")
    require(read("usr/libexec/danaos/dana-translate").startswith(b"#!/usr/bin/python3 -I"), "translation helper")
    for direction in ("ar_en","en_ar"):
        require(len(read(f"usr/lib/danaos/text/{direction}/sentencepiece.model"))>10000,"tokenizer")
    for lang in ("ara","eng"):
        require(len(read(f"usr/share/tesseract-ocr/5/tessdata/{lang}.traineddata"))>100000,"OCR data")
    for pkg in ("dana-text-data","python3-sentencepiece","tesseract-ocr","firefox-esr-l10n-ar","gparted", "gparted-common", "firmware-iwlwifi", 'firmware-amd-graphics', 'firmware-atheros', 'firmware-brcm80211', 'firmware-intel-graphics', 'firmware-intel-sound', 'firmware-mediatek', 'firmware-nvidia-graphics', 'firmware-realtek', 'firmware-sof-signed', "iw", "rfkill", "wpasupplicant", "mtools", "libdbusmenu-glib4", "python3", "firefox-esr","rclone","xdg-utils","dana-apps", "dana-lock", "dana-shell", "dana-session", "dana-login",
                "dana-desktop", "dana-compat", "libdanakit1", "libdanakit-dev",
                "live-boot", "live-config", "user-setup", "greetd", "swaylock", "pkexec",
                "libnss-resolve", "xfonts-base", "at-spi2-core", "dosfstools", "exfatprogs",
                "ntfs-3g", "xfsprogs", "btrfs-progs", "f2fs-tools", "nilfs-tools", "udftools",
                "bluez", "pipewire-audio", "libspa-0.2-bluetooth"):
        require(pkg in installed, "missing installed package " + pkg)
    require(b"resume-update" in read("usr/lib/systemd/system/dana-recover.service"),"boot recovery")
    require(b"ConditionACPower=true" in read("usr/lib/systemd/system/dana-update.service"),"battery guard")
    require(b"OnCalendar=daily" in read("usr/lib/systemd/system/dana-update.timer"),"daily updates")
    require(b"Restart=on-failure" in read("usr/lib/systemd/user/dana-lock@.service"),"lock recovery")
    require(b"--timer-property=WakeSystem=yes" in read("usr/libexec/danaos/dana-admin"), "system wake timer")
    require(b"org.danaos.maintenance.wake" in read("usr/share/polkit-1/actions/org.danaos.maintenance.policy"), "wake authorization")
    require(b"wifi.hidden" in read("usr/libexec/danaos/dana-hidden-wifi"), "hidden Wi-Fi helper")
    require(b'--ready-fd' in read("usr/libexec/danaos/dana-lock-monitor"), "swaylock readiness")
    require(b'Type=notify' in read("usr/lib/systemd/user/dana-lock@.service"), "supervised lock unit")
    require(b'after-resume' in read("usr/libexec/danaos/dana-idle"), "wake lock")
    require(read("usr/libexec/gpartedbin").startswith(b"\x7fELF"), "graphical partition editor")
    require(b"def replacement(" in read("usr/libexec/danaos/dana-admin"), "replacement installer")
    require(read("usr/sbin/wpa_supplicant").startswith(b"\x7fELF"), "Wi-Fi authentication")
    for firmware in ("iwlwifi-9000-pu-b0-jf-b0-46.ucode","iwlwifi-9260-th-b0-jf-b0-46.ucode"):
        require(len(read("usr/lib/firmware/"+firmware))>100000, firmware)
    if args.hardware:
        require(b"DanaOS-QEMU-Dual" in script, "dual display lab marker missing")
        require(b"DanaOS-QEMU-Triple" in script, "triple-display lab marker missing")
        require(b"LP_NUM_THREADS=0" in read("usr/lib/danaos/display-env"), "software render setup")
        for launcher in ("usr/bin/dana-session", "usr/lib/danaos/greeter-session"):
            require(b"/usr/lib/danaos/display-env" in read(launcher), launcher)
        require(read("usr/lib/danaos/virtio/libwlroots-0.18.so").startswith(b"\x7fELF"),
                "missing private multi-GPU renderer")
        source = read("etc/apt/sources.list.d/dana-kernel.list")
        require(b"trixie-backports" in source and b"signed-by=" in source, "kernel updates")
        match = re.search(r"^\s*linux\s+/live/vmlinuz-([\w.+-]+)\s", grub, re.M)
        require(match, "missing versioned live boot kernel")
        version = match[1]
        require(b"restored DRM scanout" in read("usr/lib/x86_64-linux-gnu/wayfire/libdana-session.so"),
                "DRM resume recovery")
        require(read(f"usr/lib/danaos/rtc/{version}/dana_rtc.ko").endswith(b'~Module signature appended~\n'),"module signature")
        require(len(read(f"usr/lib/danaos/rtc/{version}/dana_rtc.der"))>500,"public certificate")
        require(b"vermagic=" + version.encode() + b" " in read(f"usr/lib/danaos/rtc/{version}/dana_rtc.ko"),
                "matching QEMU RTC driver")
        theme = (medium / "boot/grub/live-theme/theme.txt").read_text()
        require(version in theme and "Live Linux " + version in legacy, "boot menu versions")
        for entry in ("live","safe","setup","more","tools","text","dark","install","expert","auto","rescue","verify","firmware"):
            icon="dana-"+entry
            require("--class "+icon in grub and
                    (medium/"boot/grub/boot-ar/icons"/(icon+".png")).read_bytes().startswith(b"\x89PNG"),
                    "localized menu entry "+entry)
        for name in ("start","advanced","kernel","recover","other"):
            require(read("usr/share/danaos/boot-ar/icons/dana-"+name+".png").startswith(b"\x89PNG"), name)
        require("default dana-ar" in legacy and (medium/"isolinux/dana-grub").stat().st_size>65536,
                "shared BIOS and EFI menu")
        require(read("usr/share/danaos/unlock-ar.png").startswith(b"\x89PNG"),"disk unlock caption")
        require(b"luksAddKey" in read("usr/libexec/danaos/dana-admin"),"recovery slot helper")
        require((medium / "boot/grub/live-theme/dana.png").is_file(), "boot mark")
        sky = medium / "boot/grub/live-theme/sky.png"
        require('desktop-image: "sky.png"' in theme and sky.is_file() and
                hashlib.sha256(sky.read_bytes()).hexdigest() == "c21512a49bba1b254055f4d5988ee10b1597bd9005aae88218c07489ff12f7ba",
                "GRUB needs a real background bitmap for scaling")
        require("linux-image-" + version in installed, "missing live kernel package")
        subprocess.run(["dpkg", "--compare-versions", version, "ge", "7.3"], check=True)
        require(any(p.startswith("linux-image-6.12.") for p in installed), "missing fallback kernel")
        for kind in ("vmlinuz", "initrd.img"):
            name = kind + "-" + version
            content = read("boot/" + name)
            for file in (kind, name):
                require(content and content == (medium / "live" / file).read_bytes(), file + " mismatch")
        print("PASS: live kernel and initrd", version, "and installed fallback kernel")
    require(b"session-lock" in read("usr/share/danaos/wayfire.ini"), "session lock plugin")
    require(b"dana-keymap" in read("usr/bin/dana-session"), "session keyboard support")
    sources = medium / "source"
    subprocess.run(["sha256sum", "--check", "SHA256SUMS"], cwd=sources, check=True)
    archive = next(sources.glob("*-rebuild-project.tar.gz"))
    require(hashlib.sha256(archive.read_bytes()).digest() ==
            hashlib.sha256(read("usr/src/" + archive.name)).digest(), "source copies differ")
    print("PASS: live, install, rescue, login guard, packages and matching project archives")
    if args.against_debs:
        root = Path(tmp) / "packages"
        debs = [args.against_debs / line.split('  ./',1)[1]
                for line in (args.against_debs / "SHA256SUMS").read_text().splitlines()
                if re.fullmatch(r'[0-9a-f]{64}  \./[a-z0-9-]+_[0-9.]+~rebuild[0-9]+_amd64\.deb',line)]
        require(len({p.name.split('_')[1] for p in debs}) == 1, "mixed factory versions")
        require(len(debs) == 9, "expected nine rebuilt packages")
        subprocess.run(["sha256sum", "--check", "--quiet", "SHA256SUMS"],
                       cwd=args.against_debs, check=True)
        for deb in debs:
            require(read("usr/share/danaos/factory/"+deb.name)==deb.read_bytes(), "mismatched factory "+deb.name)
            subprocess.run(["dpkg-deb", "-x", deb, root], check=True)
        count = 0
        for path in sorted(root.rglob("*")):
            if path.is_symlink() or not path.is_file():
                continue
            name = path.relative_to(root).as_posix()
            if name.startswith(("etc/chromium.d/", "usr/bin/", "usr/lib/", "usr/libexec/", "usr/share/danaos/", "usr/share/themes/DanaOS/", "usr/share/icons/hicolor/")):
                require(read(name) == path.read_bytes(), "image differs from local package at " + name)
                count += 1
        require(count >= 15, "incomplete binary comparison")
        print("PASS:", count, "executables, libraries, service and configuration files match local packages")
