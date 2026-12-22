#!/usr/bin/env python3
"""Export additions-only native browser payload against a checksum-verified OTA root."""
import hashlib
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

built, base, out, tools = (Path(p).resolve(strict=True) for p in sys.argv[1:])
overlay = out / "overlay"
overlay.mkdir()
added = {}

def inroot(root, rel):
    pending, parts = list(Path(rel).parts), []
    for _ in range(256):
        if not pending:
            return root.joinpath(*parts)
        part = pending.pop(0)
        if part in ("/", "."):
            if part == "/":
                parts.clear()
            continue
        if part == "..":
            if not parts:
                raise RuntimeError(f"path escapes {root}: {rel}")
            parts.pop()
            continue
        p = root.joinpath(*parts, part)
        if p.is_symlink():
            pending = list(p.readlink().parts) + pending
        else:
            parts.append(part)
    raise RuntimeError(f"symlink loop: {rel}")

def add(rel, src=None):
    rel = Path(rel)
    dst = inroot(base, rel)
    if dst.exists():
        if src is not None:
            raise RuntimeError(f"Refusing to replace OTA26 file: {rel}")
        return
    if src is None:
        source = inroot(built, rel)
        if not source.is_file():
            raise RuntimeError(f"Missing Buildroot runtime file: {rel}")
    else:
        source = src
    if not source.is_file() or source.stat().st_mode & 0o6000:
        raise RuntimeError(f"Invalid file or set-id bits: {source}")
    path = dst.relative_to(base)
    exported = overlay / path
    exported.parent.mkdir(parents=True, exist_ok=True)
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, exported)
    with exported.open("rb") as fp:
        if fp.read(4) == b"\x7fELF":
            subprocess.run(["aarch64-linux-gnu-strip","--strip-unneeded",exported],check=True)
    shutil.copy2(exported, dst)
    added[str(path)] = hashlib.sha256(exported.read_bytes()).hexdigest()

def pick(name, dirs=("usr/bin","usr/libexec","usr/lib")):
    candidates = [Path(d) / name for d in dirs]
    for rel in candidates:
        if inroot(base, rel).is_file() or inroot(built, rel).is_file():
            add(rel)
            return rel
    raise RuntimeError(f"Missing required runtime: {name}")

executables = [pick("rgds-browser")]
executables += [pick(n) for n in ("bwrap","xdg-dbus-proxy","dbus-run-session",
                                  "dbus-daemon")]
for name in ("setpriv","unshare"):
    src = next((inroot(built,d+"/"+name) for d in ("usr/bin","bin","usr/sbin","sbin")
                if inroot(built,d+"/"+name).is_file() and inroot(built,d+"/"+name).name == name),None)
    if not src:
        raise RuntimeError(f"Missing util-linux {name}")
    rel = Path("usr/libexec/banana/mikeweb-"+name)
    add(rel,src)
    executables.append(rel)
add("usr/share/dbus-1/session.conf")
add("etc/fonts/fonts.conf")
add("usr/libexec/banana/mikeweb-launch.py",tools/"mikeweb-launch.py")

processes = {p.relative_to(built) for p in built.glob("usr/**/WPE*Process") if p.is_file()}
if not any("WebProcess" in p.name for p in processes) or not any("NetworkProcess" in p.name for p in processes):
    raise RuntimeError("Missing WebKit web or network subprocess")
for p in sorted(processes):
    add(p)
    executables.append(p)

# Loaded by WebProcess through dlopen, so DT_NEEDED alone does not find it.
bundle = Path("usr/lib/wpe-webkit-2.0/injected-bundle/libWPEInjectedBundle.so")
add(bundle)
executables.append(bundle)

tls = [built / "usr/lib/gio/modules" / n for n in ("libgioopenssl.so","libgiognutls.so")
       if (built / "usr/lib/gio/modules" / n).is_file()]
if not tls:
    raise RuntimeError("Missing OpenSSL or GnuTLS GIO module")
for p in tls:
    rel = p.relative_to(built)
    add(rel)
    executables.append(rel)
add("etc/ssl/certs/ca-certificates.crt")
add("usr/share/fonts/dejavu/DejaVuSans.ttf")
launcher = "usr/libexec/banana/run-rgds-browser"
add(launcher, tools / "run-rgds-browser")
for root in (base,overlay):
    inroot(root,launcher).chmod(0o755)

# Never overwrite the target's existing GIO cache. Refuse stale cache if it would omit TLS.
cache = inroot(base, "usr/lib/gio/modules/giomodule.cache")
if cache.exists() and not any(p.name in cache.read_text(errors="replace") for p in tls):
    raise RuntimeError("Existing OTA GIO cache omits TLS; needs separate validated module-cache integration")

pending = list(executables)
seen = set()
while pending:
    rel = pending.pop()
    target = inroot(base, rel)
    if target in seen:
        continue
    seen.add(target)
    data = subprocess.check_output(["readelf","-h","-d","-l",target], text=True)
    if not re.search(r"Machine:\s+AArch64\b", data):
        raise RuntimeError(f"Wrong ELF architecture: {rel}")
    for interp in re.findall(r"Requesting program interpreter: ([^\]]+)", data):
        if not inroot(base, interp).is_file():
            raise RuntimeError(f"Cannot change OTA's ABI loader: {interp}")
        pending.append(interp)
    for needed in re.findall(r"\(NEEDED\).*?\[([^\]]+)\]", data):
        if "/" in needed:
            raise RuntimeError(f"Library path forbidden in DT_NEEDED: {needed}")
        pending.append(pick(needed, ("lib","usr/lib")))

subprocess.run(["python3", tools / "audit-runtime.py", base, *executables],check=True)
# Running the actual loader detects versioned-symbol incompatibility beyond SONAME closure.
loader = inroot(base, "lib/ld-linux-aarch64.so.1")
for executable in executables:
    subprocess.run(["qemu-aarch64","-L",base,loader,"--library-path",
                    f"{base}/lib:{base}/usr/lib","--list",inroot(base, executable)],check=True)

(out / "files.sha256").write_text("".join(f"{sha}  {path}\n" for path,sha in sorted(added.items())))
subprocess.run(["tar","--owner=0","--group=0","--numeric-owner","-C",overlay,
                "-cJf",out / "browser-runtime-additions.tar.xz","."],check=True)
print(f"{len(added)} additions; {os.stat(out / 'browser-runtime-additions.tar.xz').st_size} compressed bytes")
