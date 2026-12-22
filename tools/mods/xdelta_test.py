import os
from pathlib import Path
import subprocess
import sys
import tempfile
from xdelta import decode, identity
exe=os.path.abspath(sys.argv[1])
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)
    a,b,d=p/"a",p/"b",p/"d"
    a.write_bytes(b"original game data"*4096)
    b.write_bytes(b"modified game data"*4096)
    subprocess.run([exe,"-e","-D","-s",str(a),str(b),str(d)],check=True)
    assert decode(a,d.read_bytes(),identity(a),p,exe)==b.read_bytes()
    assert a.read_bytes()==b"original game data"*4096
    assert set(p.iterdir())=={a,b,d}
    try:
        decode(a,d.read_bytes(),"0"*40,p,exe)
    except ValueError as e:
        assert "revision" in str(e)
    else:
        raise AssertionError("wrong revision accepted")
print("PASS: actual xdelta3 encoder and decoder, SHA-1 mismatch refusal, temporary cleanup")
