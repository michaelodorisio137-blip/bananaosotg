#!/usr/bin/env python3
"""Fail closed: install only the previously compiled casting runtime."""
import sys, os, stat, hashlib, shutil, subprocess, re
from pathlib import Path
def leaves(r): return {str(p.relative_to(r)):p for p in r.rglob('*') if p.is_symlink() or not p.is_dir()}
def manifest(r):
    result={}
    for s,p in leaves(r).items():
        st=p.lstat()
        d=os.readlink(p) if p.is_symlink() else hashlib.file_digest(p.open('rb'),'sha256').hexdigest() if stat.S_ISREG(st.st_mode) else st.st_rdev
        result[s]=(st.st_mode,st.st_uid,st.st_gid,d)
    return result
def inputs(o):
    f=leaves(o)
    required={'usr/bin/azeez-cast','usr/libexec/banana/cast/ffmpeg','usr/libexec/banana/cast/display-list'}
    assert required<=f.keys()
    for s,p in f.items():
        assert s in required or re.fullmatch(r'usr/libexec/banana/cast/lib/[A-Za-z0-9_.+-]+',s),s
        assert p.is_file() and not p.is_symlink(),s
    return f
if sys.argv[1]=='--verify':
    old,new,o=map(Path,sys.argv[2:]); f=inputs(o); a,b=manifest(old),manifest(new)
    assert {s for s in a.keys()|b.keys() if a.get(s)!=b.get(s)} <= set(f)|{'etc/banana/version'}
    for s,p in f.items(): assert (new/s).read_bytes()==p.read_bytes(),s
    print('PASS: baseline preserved; only cast component and version changed');sys.exit(0)
r,o=map(Path,sys.argv[1:]); f=inputs(o)
for s,p in f.items():
    q=r/s
    assert not os.path.lexists(q),s
    q.parent.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(p,q);os.chmod(q,0o755 if s.endswith(('azeez-cast','ffmpeg','display-list')) else 0o644);os.chown(q,0,0)
for s in f:
    q=r/s
    if q.open('rb').read(4)!=b'\x7fELF': continue
    assert 'AArch64' in subprocess.check_output(['readelf','-h',q],text=True),s
    for lib in re.findall(r'Shared library: \[([^\]]+)\]',subprocess.check_output(['readelf','-d',q],text=True)):
        assert any(os.path.lexists(r/d/lib) for d in ('lib','usr/lib','lib64','usr/lib64','usr/libexec/banana/cast/lib')),(s,lib)
subprocess.run(['sh','-n',str(r/'usr/bin/azeez-cast')],check=True)
print('PASS: isolated ARM64 cast runtime and dependencies')
