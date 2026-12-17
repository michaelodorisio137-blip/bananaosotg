"""The real library launcher must preload and arm the real OpenGL menu."""
import importlib.machinery
import importlib.util
import os
from pathlib import Path
from tempfile import TemporaryDirectory

here=Path(__file__).resolve().parent
source=importlib.machinery.SourceFileLoader("n64", str(here/"run-n64-standalone"))
spec=importlib.util.spec_from_loader("n64", source)
n64=importlib.util.module_from_spec(spec)
source.exec_module(n64)

with TemporaryDirectory() as d:
    root=Path(d)
    package=root/"package"
    (package/"bin").mkdir(parents=True)
    (package/"lib").mkdir()
    companion=package/"lib/rgds-n64-companion.so"
    (package/"rgds-input.cfg").write_text("existing controls")
    exe=package/"bin/mupen64plus"
    exe.write_text('#!/bin/sh\nprintf "mode=%s menu=%s preload=%s\\n" "$SDL_VIDEODRIVER" "${AZEEZ_N64_PAUSE_MENU:-off}" "${LD_PRELOAD##*/}"\n')
    exe.chmod(0o755)
    game=root/"mini.z64"
    game.write_bytes(bytes.fromhex("80371240")+bytes(4092))
    for renderer, enabled, preload in [
        ("opengl240", "off", ""),
        ("opengl240", "1", "rgds-n64-companion.so"),
        ("opengl480", "1", "rgds-n64-companion.so"),
        ("vulkan240", "off", "rgds-vulkan-display.so"),
    ]:
        with (root/"session.log").open("w+") as out:
            assert n64.execute(renderer, game, root/"data", package, out)==0
            out.seek(0)
            assert f"menu={enabled} preload={preload}" in out.read()
        companion.touch()
    base=root/"data"
    assert (base/"banana/n64-standalone/mupen64plus.cfg").read_text()=="existing controls"
    assert list((base/"saves/n64-standalone").iterdir())==[]
    assert list((base/"states/n64-standalone").iterdir())==[]
print("PASS: real launcher enables pause menu on both OpenGL modes only; existing controls preserved")
