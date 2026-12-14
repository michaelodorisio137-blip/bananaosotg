#!/usr/bin/env python3
"""Overlay only the standalone GBA frontend and Vulkan recovery launcher."""
import sys,os,stat,hashlib,shutil,subprocess,re
from pathlib import Path
def leaves(r):return {str(p.relative_to(r)):p for p in r.rglob('*') if p.is_symlink() or not p.is_dir()}
def manifest(r):
    result={}
    for s,p in leaves(r).items():
        st=p.lstat()
        if p.is_symlink():d=os.readlink(p)
        elif stat.S_ISREG(st.st_mode):
            with p.open('rb') as f:d=hashlib.file_digest(f,'sha256').hexdigest()
        else:d=st.st_rdev
        result[s]=(st.st_mode,st.st_uid,st.st_gid,d)
    return result
def allowed(o):
    files=set(leaves(o))
    assert files=={'usr/bin/t2mgba','usr/libexec/banana/run-mgba-vulkan'},files
    return files
if sys.argv[1]=='--verify':
    old,new,o=map(Path,sys.argv[2:]);a,b=manifest(old),manifest(new)
    permitted=allowed(o)
    changed={s for s in a.keys()|b.keys() if a.get(s)!=b.get(s)}
    assert changed<=permitted|{'etc/banana/version'},changed-permitted
    assert permitted<=changed
    for s,p in leaves(o).items():assert (new/s).read_bytes()==p.read_bytes(),s
    print('PASS: All non-GBA firmware files preserved')
    sys.exit(0)
r,o=map(Path,sys.argv[1:]);allowed(o)
for s,p in leaves(o).items():
    q=r/s
    assert p.is_file() and not p.is_symlink()
    assert q.is_file() and not q.is_symlink(),s
    q.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(p,q);os.chmod(q,0o755);os.chown(q,0,0)
    if s.startswith('usr/bin/'):
        assert 'AArch64' in subprocess.check_output(['readelf','-h',q],text=True)
        libs=re.findall(r'Shared library: \[([^\]]+)\]',subprocess.check_output(['readelf','-d',q],text=True))
        for lib in libs:assert any(os.path.lexists(r/d/lib) for d in ('lib','usr/lib','lib64','usr/lib64')),(s,lib)
print('PASS: Standalone GBA runtime and dependency checks')
