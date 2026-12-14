"""Verify the diagnostic OTA replaced only the selected standalone components."""
import importlib.util
from pathlib import Path
import sys

src = Path(__file__).resolve().parents[1] / "gb-top-screen" / "overlay.py"
spec = importlib.util.spec_from_file_location("manifest", src)
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
base, image = (Path(arg) for arg in sys.argv[1:])
before, after = m.manifest(base), m.manifest(image)
diff = {p for p in before.keys() | after.keys() if before.get(p) != after.get(p)}
expected = {
    "usr/libexec/banana/run-n64-standalone",
    "usr/libexec/banana/rom_geometry.py",
    "usr/bin/banana-ui",
    "usr/lib/azeez-n64/lib/mupen64plus-video-GLideN64.so",
    "usr/lib/azeez-n64/lib/mupen64plus-video-parallel.so",
    "usr/lib/azeez-n64/lib/rgds-vulkan-display.so",
    "usr/lib/azeez-n64/lib/rgds-n64-companion.so",
    "etc/banana/version",
}
assert diff == expected, (sorted(diff - expected), sorted(expected - diff))
print("PASS: no changes outside standalone N64 renderers, menu, launcher and version")
