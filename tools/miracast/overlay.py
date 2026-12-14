#!/usr/bin/env python3
"""Overlay only native Miracast source, DHCP hook, menu and verified WPA binaries."""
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
    a=set(leaves(o))
    fixed={'usr/bin/banana-ui','usr/libexec/banana/miracast-source','usr/libexec/banana/miracast-dhcp','usr/libexec/banana/miracast-python'}
    assert fixed<=a
    rest=a-fixed
    assert sorted(Path(s).name for s in rest)==['wpa_cli','wpa_supplicant'],rest
    assert all(s.startswith(('usr/sbin/','usr/bin/','sbin/','bin/')) for s in rest),rest
    return a
if sys.argv[1]=='--verify':
    old,new,o=map(Path,sys.argv[2:]);a,b=manifest(old),manifest(new)
    permitted=allowed(o)
    changed={s for s in a.keys()|b.keys() if a.get(s)!=b.get(s)}
    assert changed<=permitted|{'etc/banana/version'},changed-permitted
    assert {'usr/bin/banana-ui','usr/libexec/banana/miracast-source'}<=changed
    for s,p in leaves(o).items():assert (new/s).read_bytes()==p.read_bytes(),s
    print('PASS: DS/GBA Vulkan, UDP casting and all other firmware files preserved')
    sys.exit(0)
r,o=map(Path,sys.argv[1:]);allowed(o)
assert any((r/s).is_file() for s in ('usr/bin/python3','usr/bin/python3.13','usr/bin/python3.12','usr/bin/python3.14'))
for s,p in leaves(o).items():
    q=r/s
    assert p.is_file() and not p.is_symlink()
    if s.endswith('/miracast-python'):assert not os.path.lexists(q),s
    else:assert q.is_file() and not q.is_symlink(),s
    q.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(p,q);os.chmod(q,0o755);os.chown(q,0,0)
    if 'miracast-' not in s:
        assert 'AArch64' in subprocess.check_output(['readelf','-h',q],text=True)
        libs=re.findall(r'Shared library: \[([^\]]+)\]',subprocess.check_output(['readelf','-d',q],text=True))
        for lib in libs:assert any(os.path.lexists(r/d/lib) for d in ('lib','usr/lib','lib64','usr/lib64')),(s,lib)
print('PASS: Miracast runtime and WPA dependencies')
