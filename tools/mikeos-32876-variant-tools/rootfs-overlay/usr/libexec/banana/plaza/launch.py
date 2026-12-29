"""Scoped launch transaction for a launcher that can isolate modded saves."""
import os
import stat
import hashlib
from pathlib import Path
import subprocess
import tempfile
from plaza import cached_verified, identity, request, ROM_LIMIT
from xdelta import decode

def launch(original, title, key_fn, entry, uuid, state_dir, runtime, emulator,
           make_invocation, request_fn=request, decoder="/usr/libexec/banana/decode-rom-patch", profile=""):
    original=Path(original)
    identity_before=identity(original)
    with tempfile.TemporaryDirectory(dir=runtime,prefix="mikeos-mod-") as run:
        run=Path(run)
        base=run/"source"
        patched=run/"patched"
        base.mkdir(mode=0o700)
        patched.mkdir(mode=0o700)
        src=base/original.name
        dst=patched/original.name
        with original.open("rb") as f:
            data=f.read(ROM_LIMIT+1)
        if not 0<len(data)<=ROM_LIMIT:
            raise ValueError("Invalid source ROM size")
        src.write_bytes(data)
        del data
        if identity(src)!=identity_before:
            raise ValueError("ROM changed during patch setup")
        state_dir=Path(state_dir)
        cache=state_dir/"patches"
        cache.mkdir(mode=0o700,parents=True,exist_ok=True)
        # exFAT exposes every file as world-accessible, regardless of chmod.
        # Keep verified patch bytes in the private launch directory rather
        # than reusing a cache another LAN client could alter.
        st=cache.lstat()
        if not stat.S_ISDIR(st.st_mode) or st.st_uid!=os.geteuid() or st.st_mode&0o077:
            cache=run/"patches"; cache.mkdir(mode=0o700)
        ext,delta=cached_verified(cache,key_fn,entry,uuid,identity_before,request_fn)
        if ext in {".xdelta",".vcdiff"}:
            dst.write_bytes(decode(src,delta,identity_before,run))
        else:
            delta_path=run/("patch"+ext)
            delta_path.write_bytes(delta)
            subprocess.run([decoder,str(src),str(delta_path),str(dst)],check=True,timeout=20)
        suffix="-"+hashlib.sha256(profile.encode("ascii")).hexdigest()[:12] if profile.startswith(("ra:","bf:")) else ""
        target_hash=hashlib.sha256(dst.read_bytes()).hexdigest()
        # Never reuse old unverified progress for different output bytes.
        tag="-"+target_hash if profile in {"gb","gbc","gba"} else ""
        saves=state_dir/"saves"/f"{identity_before}-{entry}-{uuid}{suffix}{tag}"
        saves.mkdir(mode=0o700,parents=True,exist_ok=True)
        args=make_invocation(emulator,dst,saves)
        if not isinstance(args,(list,tuple)) or not args or args[0]!=emulator or str(dst) not in args or str(saves) not in args:
            raise ValueError("Emulator route cannot preserve and isolate saves")
        env=dict(os.environ)
        if profile in {"gb","gbc","gba"}:env["MIKEOS_MOD_ORIGINAL"]=str(original)
        return subprocess.run(args,check=False,env=env).returncode
