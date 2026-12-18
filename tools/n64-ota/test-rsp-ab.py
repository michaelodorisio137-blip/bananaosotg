import importlib.machinery
import importlib.util
import os
from pathlib import Path
import tempfile
import zipfile

from test_rom_geometry import header

here = Path(__file__).resolve().parent
source = importlib.machinery.SourceFileLoader('n64', str(here / 'run-n64-standalone'))
spec = importlib.util.spec_from_loader('n64', source)
n64 = importlib.util.module_from_spec(spec)
source.exec_module(n64)

with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    packaging = root / "package"
    (packaging / "bin").mkdir(parents=True)
    (packaging / "rgds-input.cfg").write_text("original\n")
    bin = packaging / "bin/mupen64plus"
    bin.write_text('#!/bin/sh\nprintf "%s %s\\n" "$SDL_VIDEODRIVER" "${LD_PRELOAD:-none}"\nprintf "%s\\n" "$@"\n')
    bin.write_text(bin.read_text() + 'printf "%s %s %s\\n" "${AZEEZ_N64_FRAME_STATS:-off}" "${AZEEZ_N64_LIVE_GEOMETRY:-off}" "${AZEEZ_N64_GEOMETRY_TRACE:+trace}"\n')
    bin.chmod(0o755)
    (packaging/"lib").mkdir()
    for f in ("mupen64plus-rsp-cxd4.so","mupen64plus-rsp-hle.so"):
        (packaging/"lib"/f).touch()
    game = root / "Games with punctuation ' .z64"
    game.write_bytes(header("NWRE", 1, "492F4B61", "04E5146A"))
    with (root / "log").open("w+") as f:
        for mode in n64.MODES:
            assert n64.execute(mode, game, root / "data", packaging, f) == 0
        z = root / "packed game.zip"
        with zipfile.ZipFile(z, 'w') as a:
            a.writestr("../../ROM.v64", b"test")
        assert n64.execute("vulkan240", z, root / "data", packaging, f) == 0
        with zipfile.ZipFile(z, "a") as a:
            a.writestr("another.z64", b"test")
        try:
            n64.execute("vulkan480", z, root / "data", packaging, f)
            raise AssertionError("accepted multiple ROMs")
        except ValueError as e:
            assert "exactly one" in str(e)
        f.seek(0)
        log = f.read()
    for s in ("UseNativeResolutionFactor]=1", "UseNativeResolutionFactor]=2", "opengl 240p", "kmsdrm none", "dummy ", "Video-Parallel[OutputLines]=240", "Video-Parallel[OutputLines]=480",
              "mupen64plus-video-GLideN64.so", "packed game.v64", str(game), "states/n64-standalone", "saves/n64-standalone"):
        assert s in log, s
    assert log.count("--emumode\n2\n") == 2
    assert log.count("off 1 \n") == 2
    assert "1 1 trace" not in log
    os.environ["AZEEZ_N64_FRAME_STATS"] = "1"
    try:
        with (root / "profile").open("w+") as f:
            assert n64.execute("opengl240", game, root / "data", packaging, f) == 0
            f.seek(0)
            assert "1 1 trace" in f.read()
    finally:
        del os.environ["AZEEZ_N64_FRAME_STATS"]
    assert '"content_size": [303, 199]' in log
    assert log.count("AZN64 OpenGL profile: title_attract_single_player 8,20,311,219") == 2
    assert '"status": "invalid_header"' in log
    assert "mupen64plus-rsp-hle.so" not in log
    os.environ["AZEEZ_N64_RSP_AB"]="hle"
    try:
        with (root/"ab-log").open("w+") as f:
            assert n64.execute("opengl240",game,root/"data",packaging,f)==0
            assert n64.execute("vulkan240",game,root/"data",packaging,f)==0
            f.seek(0)
            ab=f.read()
        assert ab.count("mupen64plus-rsp-hle.so")==1
        assert "Rsp-HLE[RspFallback]=" + str(packaging/"lib/mupen64plus-rsp-cxd4.so") in ab
        assert ab.count("--nosaveoptions")==1 and "UseNativeResolutionFactor]=1" in ab
    finally:
        del os.environ["AZEEZ_N64_RSP_AB"]
    settings = root / "data/banana/n64-standalone"
    for subdir in ("xdg-data", "xdg-cache", "xdg-config"):
        assert (settings / subdir / "mupen64plus").is_dir()
    assert not list((root / "data/banana/n64-standalone").glob("n64-*"))
print("PASS: 4 native settings, paths with punctuation, ZIP safety and save isolation")
