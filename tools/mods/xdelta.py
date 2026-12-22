"""Decode a bounded VCDIFF patch with the platform's xdelta3."""
import os
from pathlib import Path
import resource
import subprocess
import tempfile
from plaza import ROM_LIMIT, PATCH_LIMIT, identity

def _limits():
    resource.setrlimit(resource.RLIMIT_FSIZE, (ROM_LIMIT, ROM_LIMIT))
    resource.setrlimit(resource.RLIMIT_AS, (384*1024*1024, 384*1024*1024))
    resource.setrlimit(resource.RLIMIT_CPU, (15,15))

def decode(original, delta, expected_sha1, workspace, executable="/usr/bin/xdelta3"):
    if len(delta)>PATCH_LIMIT or not delta.startswith(b"\xd6\xc3\xc4\x00"):
        raise ValueError("Invalid or oversized VCDIFF patch")
    with tempfile.TemporaryDirectory(prefix="mikeos-xdelta-",dir=workspace) as directory:
        base=Path(directory)
        source=base/"source"
        patch=base/"patch"
        result=base/"result"
        with open(original,"rb") as f:
            raw=f.read(ROM_LIMIT+1)
        if not 0<len(raw)<=ROM_LIMIT:
            raise ValueError("Invalid source ROM size")
        source.write_bytes(raw)
        if identity(source)!=expected_sha1:
            raise ValueError("ROM revision does not match catalog")
        patch.write_bytes(delta)
        try:
            subprocess.run([executable,"-d","-q","-D","-R","-s",str(source),
                            str(patch),str(result)],stdin=subprocess.DEVNULL,
                           stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,
                           preexec_fn=_limits,timeout=20,check=True,env={"PATH":"/usr/bin:/bin"})
        except (subprocess.SubprocessError,OSError):
            raise ValueError("xdelta3 could not decode this patch") from None
        if not 0<result.stat().st_size<=ROM_LIMIT:
            raise ValueError("Invalid patched ROM size")
        return result.read_bytes()
