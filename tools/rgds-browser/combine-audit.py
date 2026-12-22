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

staged, gba, browser_tar, squash, output, kernel = map(lambda p: Path(p).resolve(), sys.argv[1:])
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

    # The kernel artifact pairs Image and modules, so they must be replaced together.
    config=next(kernel.rglob("kernel.config"))
    kdir=config.parent
    sums={}
    for line in (kdir/"SHA256SUMS").read_text().splitlines():
        m=re.fullmatch(r"([0-9a-f]{64})  (Image|modules.tar.gz)",line)
        assert m,line
        sums[m[2]]=m[1]
    assert set(sums)=={"Image","modules.tar.gz"}
    for name,digest in sums.items():
        assert sha(kdir/name)==digest,name
    candidate_config=set(config.read_text().splitlines())
    for flag in ("USER_NS","PID_NS","NET_NS","SECCOMP_FILTER","MODULES","ARM64"):
        assert f"CONFIG_{flag}=y" in candidate_config,flag
    unpacked=tmp/"kernel-artifact"
    unpacked.mkdir()
    with tarfile.open(kdir/"modules.tar.gz") as archive:
        for member in archive.getmembers():
            rel=Path(member.name)
            assert (member.isdir() or member.isfile()) and rel.parts[:2]==("lib","modules"),member.name
            assert ".." not in rel.parts and not member.mode & 0o6000,member.name
            archive.extract(member,unpacked,filter="data")
    original_modules=baseline/"lib/modules"
    module_root=unpacked/"lib/modules"
    versions=[p.name for p in module_root.iterdir() if p.is_dir()]
    assert len(versions)==1,versions
    version=versions[0]
    assert version=="7.2.7-banana"
    previous=(original_modules/version)
    proposed=(module_root/version)
    assert previous.is_dir() and proposed.is_dir()
    old_image=squash.parent/"Image"
    image=kdir/"Image"
    for p in (old_image,image):
        assert p.open("rb").read(4)==b"\x04\x22\x4d\x18",f"Not board LZ4 frame: {p}"
        raw=subprocess.check_output(["lz4","-dc",p])
        assert raw[56:60]==b"ARM\x64",f"Not an ARM64 kernel Image: {p}"
        assert ("Linux version "+version+" ").encode() in raw,f"Kernel release mismatch: {p}"
    def module_info(root):
        entries={}
        for q in sorted(root.rglob("*.ko*")):
            if not q.is_file():
                continue
            abi=subprocess.check_output(["modinfo","-F","vermagic",q],text=True).strip()
            assert abi.split()[0]==version,(q,abi)
            name=subprocess.check_output(["modinfo","-F","name",q],text=True).strip()
            deps=subprocess.check_output(["modinfo","-F","depends",q],text=True).strip()
            assert name and name not in entries,name
            entries[name]=(q.relative_to(root).as_posix(),abi,deps)
        assert entries, root
        return entries
    old_info,new_info=module_info(previous),module_info(proposed)
    assert old_info.keys()<=new_info.keys(), f"Missing prior board modules: {old_info.keys()-new_info.keys()}"
    for module in old_info:
        assert old_info[module][1:]==new_info[module][1:],(module,old_info[module],new_info[module])
    dest=(staged/"lib/modules"/version).resolve(strict=True)
    assert dest.is_relative_to(staged) and dest.is_dir()
    shutil.rmtree(dest)
    shutil.copytree(proposed,dest)
    subprocess.run(["depmod","-b",staged,version],check=True)
    pending=manifest(staged)
    def is_module(rel):
        return rel.startswith(f"lib/modules/{version}/") or rel.startswith(f"usr/lib/modules/{version}/")
    assert all(is_module(k) for k in after.keys()|pending.keys() if after.get(k)!=pending.get(k)), "Non-module drift"
    changed |= {k for k in after.keys()|pending.keys() if after.get(k)!=pending.get(k)}
    after=pending
    (output/"kernel-verification.txt").write_text(
        f"Kernel: {version}\nImage sha256: {sums['Image']}\n"
        f"Modules zip member sha256: {sums['modules.tar.gz']}\n"
        f"{len(old_info)} prior board modules preserved by module name, dependency list and vermagic; "
        f"{len(new_info)} candidate modules checked.\nPhysical boot and driver usability unverified.\n")

    (output/"changed-paths.txt").write_text("".join(x+"\n" for x in sorted(changed)))
    combined=output/"combined-rootfs-verification-only.squashfs"
    subprocess.run(["mksquashfs",staged,combined,"-comp","xz","-b","131072","-noappend","-processors","4","-no-progress"],check=True)
    repacked=tmp/"repacked"
    subprocess.run(["unsquashfs","-no-progress","-d",repacked,combined],check=True)
    assert manifest(repacked)==after, "Filesystem drift during squashfs round-trip"
    board=tmp/squash.parent.name
    shutil.copytree(squash.parent,board,symlinks=True)
    shutil.copyfile(combined,board/squash.name)
    shutil.copyfile(image,board/"Image")
    integrity=board/"sha256sums"
    assert integrity.is_file()
    rewritten=[]
    updated=set()
    for line in integrity.read_text().splitlines():
        m=re.fullmatch(r"([0-9a-f]{64})  (.+)",line)
        assert m,line
        name=m[2]
        assert (board/name).resolve().is_relative_to(board), name
        if name in ("Image",squash.name):
            rewritten.append(f"{sha(board/name)}  {name}")
            updated.add(name)
        else:
            rewritten.append(line)
    assert updated=={"Image",squash.name}
    integrity.write_text("\n".join(rewritten)+"\n")
    subprocess.run(["sha256sum","-c",integrity.name],cwd=board,check=True)
    candidate=output/"combined-board-verification-only.tar"
    subprocess.run(["tar","-cf",candidate,"-C",tmp,board.name],check=True)
    size=candidate.stat().st_size
    (output/"archive-size.txt").write_text(
        f"Exact standard tar size with combined rootfs, paired kernel and modules: {size} bytes\n"
        "256 MiB cap: 268435456 bytes\nBoard identity, current version marker and device tree preserved. Verification-only.\n")
    (output/"SHA256SUMS").write_text(f"{sha(combined)}  {combined.name}\n{sha(candidate)}  {candidate.name}\n")
    print((output/"archive-size.txt").read_text())
    if size>268435456:
        raise SystemExit("Combined board verification archive exceeds the OTA cap")
