#!/usr/bin/env python3
"""Install tested standalone binaries, menu and launchers. Verify every other
file in the published Vulkan + wireless baseline remains unchanged."""
import sys, os, stat, hashlib, shutil, subprocess, re
from pathlib import Path
allowed={'usr/bin/bananads-vulkan','usr/bin/rgds-mgba-vulkan','usr/bin/banana-ui','usr/libexec/banana/run-mgba-vulkan','usr/libexec/banana/run-bananads'}
newonly=allowed-{'usr/bin/banana-ui','usr/libexec/banana/run-bananads'}
def leaves(r):return {str(p.relative_to(r)):p for p in r.rglob('*') if p.is_symlink() or not p.is_dir()}
def manifest(r):
    result={}
    for s,p in leaves(r).items():
        st=p.lstat(); d=os.readlink(p) if p.is_symlink() else hashlib.file_digest(p.open('rb'),'sha256').hexdigest() if stat.S_ISREG(st.st_mode) else st.st_rdev
        result[s]=(st.st_mode,st.st_uid,st.st_gid,d)
    return result
def launcher(s):
    anchor='exec /usr/bin/bananads "$ROM"'
    assert s.count(anchor)==1
    return s.replace(anchor,'''if [ "$(az_ds_setting azeez_ds_vulkan)" = on ]; then
    export PAN_I_WANT_A_BROKEN_VULKAN_DRIVER=1
    export BANANADS_RENDER_AZEEZ_MALI=on
    echo "AzeezOS: standalone DS native Vulkan selected" >&2
    exec /usr/bin/bananads-vulkan "$ROM"
fi
'''+anchor)
if sys.argv[1]=='--verify':
    old,new,o=map(Path,sys.argv[2:]);a,b=manifest(old),manifest(new)
    changed={s for s in a.keys()|b.keys() if a.get(s)!=b.get(s)}
    assert changed<=allowed|{'etc/banana/version'},changed-allowed
    assert allowed<=changed,allowed-changed
    for s,p in leaves(o).items():assert (new/s).read_bytes()==p.read_bytes(),s
    s='usr/libexec/banana/run-bananads'
    assert (new/s).read_text()==launcher((old/s).read_text())
    print('PASS: only DS/GBA binaries, menu, launchers and version changed');sys.exit(0)
r,o=map(Path,sys.argv[1:]);files=leaves(o);assert set(files)==allowed-{'usr/libexec/banana/run-bananads'},files.keys()
for s,p in files.items():
    q=r/s
    assert p.is_file() and not p.is_symlink()
    if s in newonly:assert not os.path.lexists(q),s
    else:assert q.is_file() and not q.is_symlink(),s
    q.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(p,q);os.chmod(q,0o755);os.chown(q,0,0)
    if s.startswith('usr/bin/'):
        assert 'AArch64' in subprocess.check_output(['readelf','-h',q],text=True)
        deps=re.findall(r'Shared library: \[([^\]]+)\]',subprocess.check_output(['readelf','-d',q],text=True))
        if s.endswith('-vulkan'):assert 'libvulkan.so.1' in deps
        for lib in deps:assert any(os.path.lexists(r/d/lib) for d in ('lib','usr/lib','lib64','usr/lib64')),(s,lib)
p=r/'usr/libexec/banana/run-bananads';s=p.read_text();assert 'az_ds_setting()' in s;p.write_text(launcher(s))
for p in (p,r/'usr/libexec/banana/run-mgba-vulkan'):subprocess.run(['sh','-n',str(p)],check=True)
print('PASS: native Vulkan binaries, direct launch routes and dependency checks')
