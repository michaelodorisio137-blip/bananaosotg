import importlib.util
import io
from pathlib import Path
import tempfile
from unittest.mock import patch
import zipfile

spec=importlib.util.spec_from_file_location("experimental",Path(__file__).with_name("michael64_experimental.py"))
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);data=root/"data";pkg=root/"package";pkg.mkdir();(pkg/"michael64").touch()
    rom=root/"game.zip"
    with zipfile.ZipFile(rom,"w") as z:z.writestr("inner/test.z64",b"original fixture")
    bios=data/"bios";bios.mkdir(parents=True)
    with zipfile.ZipFile(bios/"64DD_IPL_US_region-free.zip","w") as z:
        z.writestr("folder/ipl.n64",b"\0"*m.IPL_SIZE)
    for choice,expected in [(10,None),(13,0),(11,0),(12,0),(1,None)]:
        calls=[]
        def child(args,log,env):
            calls.append(args)
            if args[1]=="--choose":return choice
            assert args[1]==("--rgds-dd" if choice==11 else "--rgds-fixture")
            assert args[2].read_bytes()==b"original fixture"
            assert args[3].stat().st_size==m.IPL_SIZE
            assert args[4]==pkg/"Michael64_Launcher.ndd"
            assert args[5]==data/"saves/michael64-experimental"
            assert env["SDL_KMSDRM_FIRST"]=="DSI-2"
            return 0
        with patch.object(m,"child",side_effect=child),patch.dict("os.environ",{"BANANA_TOP":"DSI-2"},clear=True):
            assert m.select(rom,data,pkg)==expected
        assert len(calls)==(2 if choice in (11,12) else 1)
    assert not (data/"saves/n64-standalone").exists()
    (bios/"64DD_IPL_US_region-free.zip").unlink()
    calls=[]
    def missing(args,log,env):
        calls.append(args[1]);return 11 if args[1]=="--choose" else 0
    with patch.object(m,"child",side_effect=missing):
        assert m.select(rom,data,pkg)==2
    assert calls==["--choose","--rgds-notice"]
print("PASS: existing/default, cancel, authentic IPL, isolated cart, missing BIOS and separate saves")
