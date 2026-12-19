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
    disks=data/"roms"/"64dd";disks.mkdir(parents=True)
    disk=disks/"User Disk.ndd";disk.write_bytes(b"test list entry")
    for mode, expected in [("experimental_dd","--rgds-dd-menu"),("experimental_cart","--rgds-fixture")]:
        calls=[]
        def child(args, log, env):
            calls.append(args)
            assert env["MICHAEL64_CPU"]=="arm64-blocks"
            assert args[1]==expected
            assert args[2].read_bytes()==b"original fixture"
            assert args[3].stat().st_size==m.IPL_SIZE
            if expected=="--rgds-dd-menu":
                assert args[4]==data/"saves/michael64-experimental"
                assert disk.resolve() in args[5:]
                assert pkg/"Michael64_Launcher.ndd" not in args
            else:
                assert args[4]==pkg/"Michael64_Launcher.ndd"
                assert args[5]==data/"saves/michael64-experimental"
            return 0
        with patch.dict(m.os.environ,{},clear=True), patch.object(m,"child",side_effect=child):
            assert m.launch_selected(rom,mode,data,pkg)==0
        assert len(calls)==1
    external=root/"custom ROMs"
    nested=external/"n64dd"/"Imports";nested.mkdir(parents=True)
    second=nested/"Another Disk.NDD";second.write_bytes(b"another list entry")
    (nested/"Michael64_Launcher.ndd").write_bytes(b"must not show")
    (nested/"empty.ndd").touch()
    (nested/"Not a disk.z64").write_bytes(b"cart")
    (nested/"alias.ndd").symlink_to(disk)
    assert m.find_disks(data,external,())==[second.resolve(),disk.resolve()]
    def browser(args, log, env):
        assert env["MICHAEL64_CPU"]=="arm64-blocks"
        assert args[0:2]==[pkg/"michael64","--rgds-disks"]
        assert args[2].stat().st_size==m.IPL_SIZE
        assert args[3]==data/"saves/michael64-experimental"
        assert args[4:]==[second.resolve(),disk.resolve()]
        return 0
    with patch.dict(m.os.environ,{},clear=True), patch.object(m,"child",side_effect=browser):
        assert m.launch_disk_library(data,pkg,roms=external,extra_roots=())==0
    disk.unlink()
    with patch.dict(m.os.environ,{},clear=True), patch.object(m,"child",side_effect=lambda args,*_: int(not (args[1]=="--rgds-disks" and len(args)==4))):
        assert m.launch_disk_library(data,pkg,extra_roots=())==0
    (bios/"64DD_IPL_US_region-free.zip").unlink()
    calls=[]
    def missing(args,log,env):calls.append(args[1]);return 0
    with patch.dict(m.os.environ,{},clear=True), patch.object(m,"child",side_effect=missing):
        assert m.launch_selected(rom,"experimental_dd",data,pkg)==2
    assert calls==["--rgds-notice"]
    (pkg/"michael64").unlink()
    assert m.launch_selected(rom,"experimental_dd",data,pkg)==2
    assert not (data/"saves/n64-standalone").exists()
print("PASS: direct selections, separate saves, invalid/missing BIOS and binary stop without fallback")
