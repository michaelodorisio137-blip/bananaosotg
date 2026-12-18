"""Validate both original and distinct test renderer routing using the real wrapper."""
import importlib.machinery
import importlib.util
from pathlib import Path
from tempfile import TemporaryDirectory
import sys
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parents[0]/"n64-ota"))
loader=importlib.machinery.SourceFileLoader("n64",str(here/"run-n64-standalone"))
spec=importlib.util.spec_from_loader("n64",loader)
n64=importlib.util.module_from_spec(spec);loader.exec_module(n64)
with TemporaryDirectory() as d:
    root=Path(d);pkg=root/"package"
    (pkg/"bin").mkdir(parents=True);(pkg/"lib").mkdir()
    (pkg/"rgds-input.cfg").write_text("existing controls")
    exe=pkg/"bin/mupen64plus"
    exe.write_text('#!/bin/sh\nprintf "%s\\n" "$@"\nprintf "external=%s\\n" "$AZEEZ_N64_EXTERNAL_P1"\n')
    exe.chmod(0o755)
    rom=root/"fixture.z64";rom.write_bytes(bytes.fromhex("80371240")+bytes(4092))
    for mode,filename in (("opengl240","mupen64plus-video-GLideN64.so"),("opengl240test","mupen64plus-video-GLideN64-test.so")):
        with (root/"log").open("w+") as log:
            assert n64.execute(mode,rom,root/"data",pkg,log)==0
            log.seek(0);out=log.read().splitlines()
            assert filename in out and "external=1" in out
print("PASS: original GLideN64 and distinct test plugin, both with external input enabled")
