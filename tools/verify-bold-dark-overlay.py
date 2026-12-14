#!/usr/bin/env python3
"""Verify the repacked RG DS OTA changed only the approved Arcade theme assets."""
from pathlib import Path
import importlib.util
import sys

here = Path(__file__).resolve().parent
def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod

manifest = load("base_overlay", here / "gb-top-screen/overlay.py").manifest
theme = load("arcade_theme", here / "install-bold-dark-themes.py")
old, new = map(Path, sys.argv[1:])
a, b = manifest(old), manifest(new)
base = "usr/share/banana/themes/"
names = {base + name for name, _ in theme.presets()}
names |= {base + "bold-dark/" + n for n in ("PressStart2P-Regular.ttf", "OFL.txt")}
allowed = names | {base + "bold-dark", "etc/banana/version", "usr/bin/banana-ui"}
assert "usr/bin/banana-ui" in a and "usr/bin/banana-ui" in b
changed = {p for p in set(a) | set(b) if a.get(p) != b.get(p)}
assert names <= changed <= allowed, sorted(changed ^ names)
for rel in names:
    path = new / rel
    assert path.is_file() and not path.is_symlink() and path.stat().st_size > 0, rel
print("PASS: theme UI and exact new theme assets only; GB/GBC launcher, firmware and user settings remain untouched")
