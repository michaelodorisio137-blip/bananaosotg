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

with TemporaryDirectory() as d:
    root=Path(d)
    romdir=root/"n64"
    artdir=romdir/"media/box"
    artdir.mkdir(parents=True)
    rom=romdir/"Exact Game.z64"
    rom.write_bytes(b"fake fixture ROM")
    assert n64.local_box_art(rom) is None
    wrong=artdir/"Other Game.png"
    wrong.write_bytes(b"wrong")
    assert n64.local_box_art(rom) is None
    art=artdir/"exact game.JPG"
    art.write_bytes(b"file identification fixture")
    assert n64.local_box_art(rom)==art
    catalog=romdir/"gamelist.xml"
    catalog.write_text("<gameList><game><path>./Exact Game.z64</path><thumbnail>./custom.png</thumbnail></game></gameList>")
    custom=romdir/"custom.png"
    custom.write_bytes(b"explicit association fixture")
    assert n64.local_box_art(rom)==custom
    conf=root/"pause-settings.conf"
    conf.write_text("fxaa=1\nshader_cache=0\ntexture_lod=wat\nCore[R4300Emulator]=0\nMultiSampling=32\n")
    assert n64.pause_preferences(root)==["--set","Video-GLideN64[FXAA]=True","--set","Video-GLideN64[EnableShadersStorage]=False"]
    conf.write_text("fxaa=1\n"+"#"*4096)
    assert n64.pause_preferences(root)==[]
print("PASS: local artwork follows exact ROM match and next-launch changes are allowlisted")
