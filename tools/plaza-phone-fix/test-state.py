#!/usr/bin/env python3
import contextlib,io,os,tempfile,unittest.mock as mock
from pathlib import Path
import plaza_cli, launch
from plaza import read_key
fixture="fixture-only-session"
with tempfile.TemporaryDirectory() as d:
    root=Path(d); data=root/"shared"; data.mkdir(mode=0o777); data.chmod(0o777)
    key_state=root/"private"; key_state.mkdir(mode=0o700)
    key=key_state/"plaza.key"; key.write_text(fixture); key.chmod(0o600)
    rom=root/"synthetic.gba"; rom.write_bytes(b"synthetic test material")
    def matches(token,title,digest):
        assert token==fixture and title=="Synthetic"
        return [{"id":1,"title":"Synthetic patch"}]
    argv=["--state",str(data),"--key-state",str(key_state),"search","Synthetic",str(rom)]
    with mock.patch.object(plaza_cli,"matches",matches):
        stdout=io.StringIO()
        with contextlib.redirect_stdout(stdout): assert plaza_cli.main(argv)==0
        assert "Synthetic patch" in stdout.getvalue() and fixture not in stdout.getvalue()
        try:
            plaza_cli.main(["--state",str(data),"--key-state",str(data),"search","Synthetic",str(rom)])
            raise AssertionError("allowed public directory")
        except ValueError: pass
    # Existing untrusted persistent cache must not be reused. A fresh owner-
    # only launch cache is selected while the isolated mod save stays on data.
    (data/"patches").mkdir(mode=0o755);(data/"patches").chmod(0o777)
    seen=[]
    def checked_cache(cache,key_fn,*args):
        assert cache.parent!=data and cache.stat().st_mode&0o077==0
        assert key_fn()==fixture;seen.append(cache)
        return ".ips",b"PATCHsynthetic"
    def invocation(exe,image,saves):
        assert str(saves).startswith(str(data/"saves"))
        return [exe,str(image),str(saves)]
    def fake_run(args,**kw):
        if args[0]=="decoder": Path(args[-1]).write_bytes(b"synthetic patched")
        else: assert Path(args[1]).read_bytes()==b"synthetic patched"
        return mock.Mock(returncode=0)
    with mock.patch.object(launch,"cached_verified",checked_cache),mock.patch.object(launch.subprocess,"run",fake_run):
        assert launch.launch(rom,"",lambda:read_key(key),1,"01234567-1234-1234-1234-0123456789ab",data,root,"emulator",invocation,decoder="decoder")==0
    assert len(seen)==1 and not seen[0].exists()
    assert rom.read_bytes()==b"synthetic test material"
    assert not (data/"plaza.key").exists()
    key.unlink()
    try:plaza_cli.main(argv);raise AssertionError("expected missing key")
    except ValueError: pass
print("PASS session-only API key lookup and safe per-launch cache; saves retained and synthetic original unchanged")
