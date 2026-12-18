import importlib.util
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
    with zipfile.ZipFile(bios/"64DD_IPL_US_region-free.zip","w") as z:z.writestr("folder/ipl.n64",b"\0"*m.IPL_SIZE)
    for mode, expected in [("experimental_dd","--rgds-dd"),("experimental_cart","--rgds-fixture")]:
        calls=[]
        def child(args, log, env):
            calls.append(args)
            assert args[1]==expected
            assert args[2].read_bytes()==b"original fixture"
            assert args[3].stat().st_size==m.IPL_SIZE
            assert args[5]==data/"saves/michael64-experimental"
            return 0
        with patch.object(m,"child",side_effect=child):
            assert m.launch_selected(rom,mode,data,pkg)==0
        assert len(calls)==1
    (bios/"64DD_IPL_US_region-free.zip").unlink()
    calls=[]
    def missing(args,log,env):calls.append(args[1]);return 0
    with patch.object(m,"child",side_effect=missing):
        assert m.launch_selected(rom,"experimental_dd",data,pkg)==2
    assert calls==["--rgds-notice"]
    (pkg/"michael64").unlink()
    assert m.launch_selected(rom,"experimental_dd",data,pkg)==2
    assert not (data/"saves/n64-standalone").exists()
print("PASS: direct selections, separate saves, invalid/missing BIOS and binary stop without fallback")
