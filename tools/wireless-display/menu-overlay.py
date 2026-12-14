#!/usr/bin/env python3
"""Preserve the published DS/GBA Vulkan OTA. Add only the top cast control and UI."""
import sys, os, stat, hashlib, shutil, subprocess, re
from pathlib import Path
allowed={'usr/bin/banana-ui','usr/libexec/banana/cast-top'}
def leaves(r): return {str(p.relative_to(r)):p for p in r.rglob('*') if p.is_symlink() or not p.is_dir()}
def manifest(r):
    result={}
    for s,p in leaves(r).items():
        st=p.lstat()
        with p.open('rb') if stat.S_ISREG(st.st_mode) else open(os.devnull,'rb') as f:
            d=os.readlink(p) if p.is_symlink() else hashlib.file_digest(f,'sha256').hexdigest() if stat.S_ISREG(st.st_mode) else st.st_rdev
        result[s]=(st.st_mode,st.st_uid,st.st_gid,d)
    return result
if sys.argv[1]=='--verify':
    old,new,o=map(Path,sys.argv[2:])
    a,b=manifest(old),manifest(new)
    changed={s for s in a.keys()|b.keys() if a.get(s)!=b.get(s)}
    assert changed<=allowed|{'etc/banana/version'},changed-allowed
    assert allowed<=changed,allowed-changed
    for s,p in leaves(o).items(): assert (new/s).read_bytes()==p.read_bytes(),s
    print('PASS: only wireless menu, control and version changed; all DS/GBA Vulkan and wireless binaries preserved')
    sys.exit(0)
r,o=map(Path,sys.argv[1:])
assert set(leaves(o))==allowed
for s in ['usr/bin/bananads-vulkan','usr/bin/rgds-mgba-vulkan','usr/bin/azeez-cast','usr/libexec/banana/cast/display-list']:
    assert (r/s).is_file(),s
for s,p in leaves(o).items():
    q=r/s
    assert p.is_file() and not p.is_symlink()
    if s.endswith('banana-ui'): assert q.is_file() and not q.is_symlink()
    else: assert not os.path.lexists(q)
    q.parent.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(p,q);os.chmod(q,0o755);os.chown(q,0,0)
    if s.endswith('banana-ui'):
        assert 'AArch64' in subprocess.check_output(['readelf','-h',q],text=True)
        deps=re.findall(r'Shared library: \[([^\]]+)\]',subprocess.check_output(['readelf','-d',q],text=True))
        for lib in deps: assert any(os.path.lexists(r/d/lib) for d in ('lib','usr/lib','lib64','usr/lib64')),(s,lib)
    else: subprocess.run(['sh','-n',str(q)],check=True)
print('PASS: new menu and top-only controller dependency checks')
