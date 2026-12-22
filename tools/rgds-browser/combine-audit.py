#!/usr/bin/env python3
"""Verify an offline combined OTA24 root without altering the baseline or publishing."""
import hashlib
import os
import re
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

staged, gba, browser_tar, squash, output = map(lambda p: Path(p).resolve(), sys.argv[1:])
output.mkdir()
def sha(p):
    with p.open("rb") as f:
        return hashlib.file_digest(f,"sha256").hexdigest()

def manifest(root):
    out={}
    for parent, dirs, files in os.walk(root, followlinks=False):
        for name in dirs + files:
            q=Path(parent)/name
            x=q.lstat()
            if stat.S_ISDIR(x.st_mode):
                continue
            value=("link",q.readlink().as_posix()) if q.is_symlink() else (
                ("file",sha(q)) if stat.S_ISREG(x.st_mode) else ("device",x.st_rdev))
            out[q.relative_to(root).as_posix()]=(x.st_mode,x.st_uid,x.st_gid,value)
    return out

with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp)
    baseline=tmp/"baseline"
    subprocess.run(["unsquashfs","-no-progress","-d",baseline,squash],check=True)
    before=manifest(baseline)
    uis=[k for k,v in before.items() if re.fullmatch(r"usr/(?:[^/]+/)*banana-ui",k) and v[3][0]=="file"]
    assert len(uis)==1, uis
    b="usr/libexec/banana/"
    expected={uis[0],"usr/bin/t2mgba","usr/bin/xdelta3",*(b+n for n in (
        "decode-rom-patch","run-t2mgba","run-mod-retroarch","run-mod-bananafront","run-bananads",
        "plaza/launch.py","plaza/plaza.py","plaza/plaza_cli.py","plaza/xdelta.py"))}
    sums=list(gba.rglob("SHA256SUMS"))
    assert len(sums)==1,sums
    package=sums[0].parent
    entries={}
    for line in sums[0].read_text().splitlines():
        m=re.fullmatch(r"([0-9a-f]{64})  ([A-Za-z0-9_./-]+)",line)
        assert m,line
        digest,rel=m.groups()
        assert rel in expected and rel not in entries,rel
        entries[rel]=digest
    assert set(entries)==expected,(set(entries),expected)
    for rel,digest in entries.items():
        src,dst=package/rel,staged/rel
        assert src.resolve().is_relative_to(package) and src.is_file() and not src.is_symlink(),rel
        assert sha(src)==digest,rel
        assert dst.resolve().is_relative_to(staged) and not dst.is_symlink(),rel
        assert stat.S_ISREG(dst.stat().st_mode) if dst.exists() else True,rel
        assert not src.stat().st_mode & 0o6000,rel
        dst.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(src,dst)
        dst.chmod(0o644 if rel.endswith(".py") else 0o755)
    allowed=set(entries)|{"etc/passwd","etc/group","etc/shadow","etc/banana/systems.conf",
                           "usr/share/banana/apps/mikeweb/Browser.app"}
    with tarfile.open(browser_tar) as t:
        for e in t.getmembers():
            if not e.isdir():
                rel=Path(e.name).as_posix()
                assert e.isfile() and rel not in before and rel not in allowed,rel
                allowed.add(rel)
    after=manifest(staged)
    changed={k for k in before.keys()|after.keys() if before.get(k)!=after.get(k)}
    assert changed<=allowed, changed-allowed
    assert not (before.keys()-after.keys()), before.keys()-after.keys()
    for rel,digest in entries.items():
        assert sha(staged/rel)==digest,rel
    (output/"changed-paths.txt").write_text("".join(x+"\n" for x in sorted(changed)))
    combined=output/"combined-rootfs-verification-only.squashfs"
    subprocess.run(["mksquashfs",staged,combined,"-comp","xz","-b","131072","-noappend","-processors","4","-no-progress"],check=True)
    repacked=tmp/"repacked"
    subprocess.run(["unsquashfs","-no-progress","-d",repacked,combined],check=True)
    assert manifest(repacked)==after, "Filesystem drift during squashfs round-trip"
    board=tmp/squash.parent.name
    shutil.copytree(squash.parent,board,symlinks=True)
    shutil.copyfile(combined,board/squash.name)
    candidate=tmp/"size-only-not-an-update.tar"
    subprocess.run(["tar","-cf",candidate,"-C",tmp,board.name],check=True)
    size=candidate.stat().st_size
    (output/"archive-size.txt").write_text(
        f"Exact standard tar size with combined rootfs and unchanged OTA24 boot files: {size} bytes\n"
        "256 MiB cap: 268435456 bytes\nCandidate sandbox kernel and modules not included in this measurement.\n")
    (output/"SHA256SUMS").write_text(f"{sha(combined)}  {combined.name}\n")
    print((output/"archive-size.txt").read_text())
    if size>268435456:
        raise SystemExit("Combined rootfs already exceeds the OTA cap before kernel/module integration")
