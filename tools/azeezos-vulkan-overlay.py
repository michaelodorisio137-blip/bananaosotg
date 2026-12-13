#!/usr/bin/env python3
"""Fail closed: only install the explicitly scoped Vulkan runtime and compatible emulator binaries."""
import sys,os,stat,hashlib,shutil,subprocess,re
from pathlib import Path
replace={'usr/bin/retroarch','usr/lib/libretro/mupen64plus_next_libretro.so'}
def allowed(s):
    return s in replace or s in {
        'usr/bin/azeez-vulkan','usr/libexec/banana/retroarch-vulkan-bin',
        'usr/libexec/banana/azeez-vulkan-probe','usr/share/azeez-vulkan/NOTICE',
        'usr/lib/libvulkan_panfrost.so'
    } or bool(re.fullmatch(r'usr/lib/libvulkan\.so(?:\.[0-9]+)*|usr/share/vulkan/icd\.d/panfrost_icd[^/]*\.json',s))
def leaves(r):
    return {str(p.relative_to(r)):p for p in r.rglob('*') if p.is_symlink() or not p.is_dir()}
def manifest(r):
    out={}
    for s,p in leaves(r).items():
        st=p.lstat()
        if p.is_symlink(): d=os.readlink(p)
        elif stat.S_ISREG(st.st_mode): d=hashlib.file_digest(p.open('rb'),'sha256').hexdigest()
        else: d=st.st_rdev
        out[s]=(st.st_mode,st.st_uid,st.st_gid,d)
    return out
def inputs(o):
    files=leaves(o)
    assert all(allowed(s) for s in files),set(s for s in files if not allowed(s))
    assert replace <= files.keys()
    for s,p in files.items():
        if p.is_symlink():
            assert s.startswith('usr/lib/libvulkan.so') and not '/' in os.readlink(p)
    return files
if sys.argv[1]=='--verify':
    old,new,o=map(Path,sys.argv[2:]); files=inputs(o)
    a,b=manifest(old),manifest(new)
    expected=set(files)|{'etc/banana/version'}
    changes={s for s in a.keys()|b.keys() if a.get(s)!=b.get(s)}
    assert changes<=expected,changes-expected
    for s,p in files.items():
        q=new/s
        if p.is_symlink(): assert q.is_symlink() and os.readlink(q)==os.readlink(p)
        else: assert q.read_bytes()==p.read_bytes()
    print("PASS: unchanged original GLES, DS, GBA, kernel, settings, and all other firmware file data; only Vulkan overlay plus version differs")
    sys.exit(0)
r,o=map(Path,sys.argv[1:]);files=inputs(o)
for s,p in files.items():
    dest=r/s
    exists=os.path.lexists(dest)
    if exists and s not in replace: raise SystemExit("Unexpected existing Vulkan path: "+s)
    if s in replace: assert exists and dest.is_file() and not dest.is_symlink()
    dest.parent.mkdir(parents=True,exist_ok=True)
    if p.is_symlink(): dest.symlink_to(os.readlink(p))
    else:
        mode=stat.S_IMODE(dest.stat().st_mode) if exists else stat.S_IMODE(p.stat().st_mode)
        shutil.copyfile(p,dest)
        os.chmod(dest,mode);os.chown(dest,0,0)
# Check all ELF dependencies against the actual previous rootfs + overlay, not the build host.
for s,p in files.items():
    q=r/s
    if q.is_symlink(): continue
    if q.open('rb').read(4)!=b'\x7fELF': continue
    hdr=subprocess.check_output(['readelf','-h',q],text=True)
    assert 'AArch64' in hdr,s
    deps=subprocess.check_output(['readelf','-d',q],text=True)
    for name in re.findall(r'Shared library: \[([^\]]+)\]',deps):
        assert any(os.path.lexists(r/d/name) for d in ('lib','usr/lib','lib64','usr/lib64')), (s,name)
print("PASS: Vulkan overlay scoped to loader, ICD, hardware probe, dual-backend RetroArch and N64; ELF dependencies present")
