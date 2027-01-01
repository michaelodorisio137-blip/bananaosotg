#!/usr/bin/env python3
"""Remove only owner-approved firmware packages from an extracted root.
Never access the persistent card. Keep DS cheat DB, shader assets, old
configuration and save migration helpers, plus updater and native Files."""
from pathlib import Path
import hashlib,json,os,re,shutil,sys
root=Path(sys.argv[1]).resolve(strict=True)
assert root.is_dir() and root != Path("/") and root != Path("/data")
manifest=json.loads(Path(__file__).with_name("approved-removal-manifest.json").read_text())
def path(rel):
    assert rel.startswith(("etc/banana/","usr/")) and not rel.startswith("/") and ".." not in Path(rel).parts
    p=root
    for part in Path(rel).parts[:-1]:
        p/=part;assert p.is_dir() and not p.is_symlink(),rel
    return p/Path(rel).name
def identity(p):
    if p.is_symlink():return ["symlink",os.readlink(p)]
    if p.is_dir():return ["directory"]
    if p.is_file():
        with p.open("rb") as f:return ["file",p.stat().st_size,hashlib.file_digest(f,"sha256").hexdigest()]
    raise ValueError(str(p))
# Validate every affected path, no arbitrary recursion into new files.
for rel,d in manifest["remove"].items():
    p=path(rel)
    actual={str(f.relative_to(root)):identity(f) for f in [p,*sorted(p.rglob("*"))]}
    assert actual==d,rel
for rel,i in manifest["guards"].items():assert identity(path(rel))==i,rel
retired={"magazines","museum","bshare","rocknixdsstore","ourappstore","storeapps","azdesktop_archive","azdesktop_editor","azdesktop_files","azdesktop_firefox","azdesktop_instagram","instagram"}
conf=path("etc/banana/systems.conf")
before=conf.read_bytes()
parts=re.split(rb"(?m)(?=^\[[^\]\n]+\][ \t]*\r?$)",before)
removed=set();keep=[]
for s in parts:
    h=re.match(rb"\[([^\]]+)\]",s)
    key=h[1].decode("ascii").lower().strip() if h else ""
    if key in retired:removed.add(key)
    else:keep.append(s)
assert {"magazines","bshare","rocknixdsstore","ourappstore","storeapps"}<=removed,removed
after=b"".join(keep)
assert b"[files]" in after and b"[nds]" in after and b"[gba]" in after
merge=path("usr/libexec/banana/systems-merge");old=merge.read_bytes()
anchor=b"function emit(id,    i, k, v) {\n"
assert old.count(anchor)==1
guard=" || ".join('id == "'+key+'"' for key in sorted(retired))
new=old.replace(anchor,anchor+("    # Do not resurrect retired firmware shelves from card overrides.\n    if ("+guard+") return\n").encode(),1)
nds=b'#!/bin/sh\n# MichaelDS is the sole DS emulator; old card choices are retained but ignored.\nexec /usr/libexec/banana/run-bananads "$@"\n'
conf.write_bytes(after);merge.write_bytes(new)
# Compatibility for stale per-game or explicit direct launcher paths, not DraStic executable.
path("usr/libexec/banana/run-nds").write_bytes(nds)
path("usr/libexec/banana/run-drastic").write_bytes(nds)
for rel in manifest["remove"]:
    p=path(rel)
    if p.is_symlink() or p.is_file():p.unlink()
    else:shutil.rmtree(p)
for rel,i in manifest["guards"].items():
    if rel not in {"etc/banana/systems.conf","usr/libexec/banana/systems-merge","usr/libexec/banana/run-nds","usr/libexec/banana/run-drastic"}:assert identity(path(rel))==i,rel
print("PASS approved optional packages removed; no data access; MichaelDS, shared cheats, migration, updater preserved")
