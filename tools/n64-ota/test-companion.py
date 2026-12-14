#!/usr/bin/env python3
"""Exercise companion setup through the production N64 launcher."""
import importlib.machinery
import importlib.util

from pathlib import Path
import tempfile
import zipfile

here = Path(__file__).resolve().parent
loader = importlib.machinery.SourceFileLoader("n64comp", str(here / "run-n64-standalone"))
spec = importlib.util.spec_from_loader(loader.name, loader)
n64 = importlib.util.module_from_spec(spec)
loader.exec_module(n64)

with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    for sub in ["pkg/bin", "pkg/lib", "data"]:
        (root / sub).mkdir(parents=True)
    pkg = root / "pkg"
    (pkg / "rgds-input.cfg").write_text("")
    (pkg / "lib/rgds-n64-companion.so").touch()
    (pkg / "lib/rgds-vulkan-display.so").touch()
    exe = pkg / "bin/mupen64plus"
    exe.write_text("#!/bin/sh\nprintf 'CARD=%s|%s\n' \"${AZEEZ_N64_CARD_TITLE-}\" \"${AZEEZ_N64_CARD_MODE-}\"\nprintf 'PRE=%s\n' \"$LD_PRELOAD\"\n")
    exe.chmod(0o755)
    rom = root / "Wave Race 64 (USA).zip"
    with zipfile.ZipFile(rom, 'w') as z:
        z.writestr("x.z64", b'x')
    assert not n64.companion_enabled(root / "data")
    (root / "data" / "banana").mkdir()
    (root / "data" / "banana/settings.conf").write_text("n64_native_companion = off\nn64_native_companion = on\n")
    assert n64.companion_enabled(root / "data")
    for mode, expect, shim in (("opengl240", "Wave Race 64 (USA)|240P / EXACT 2X", "rgds-n64-companion"),
                               ("opengl480", "Wave Race 64 (USA)|480P", "rgds-n64-companion"),
                               ("vulkan240", "|", "rgds-vulkan-display")):
        with tempfile.TemporaryFile("w+") as log:
            assert n64.execute(mode, rom, root / "data", pkg, log) == 0
            log.seek(0)
            out = log.read()
        assert f"CARD={expect}\n" in out, out
        assert f"PRE={pkg}/lib/{shim}.so\n" in out, out
print("PASS: standalone launcher shows archive title and real OpenGL mode; Vulkan shim unchanged")
