"""Apply the validated N64 artifact without touching user data or old cores."""
from pathlib import Path
import hashlib
import importlib.util
import shutil
import subprocess
import sys
here = Path(__file__).resolve().parent
pkg = Path("usr/lib/azeez-n64")
launcher = Path("usr/libexec/banana/run-n64-standalone")
ui = Path("usr/bin/banana-ui")
version = Path("etc/banana/version")
approved = {str(launcher), str(ui), str(version)}
source = "9e6714b67f8d91a933abbe61923f54264ad95497"
elf = ["bin/mupen64plus", "lib/libmupen64plus.so.2.0.0", *[
    f"lib/mupen64plus-{name}.so" for name in
    ("video-parallel", "video-GLideN64", "audio-sdl", "input-sdl", "rsp-cxd4")
], "lib/rgds-vulkan-display.so"]

def out(*args):
    return subprocess.check_output(args, text=True)

def install(root, archive, output):
    assert (archive / "SOURCE-COMMIT").read_text().strip() == source
    assert not (root / pkg).exists() and not (root / launcher).exists()
    subprocess.run(["sha256sum", "-c", "SHA256SUMS"], cwd=archive, check=True)
    subprocess.run([sys.executable, here.parent / "verify-bold-dark-ui-abi.py", root / ui, output / "banana-ui"], check=True)
    shutil.copytree(archive, root / pkg, symlinks=True)
    bundle = root / pkg
    dst = bundle / "lib/libmupen64plus.so.2"
    assert dst.is_file() or dst.is_symlink()
    dst.unlink()
    dst.symlink_to("libmupen64plus.so.2.0.0")
    shutil.copyfile(output / "rgds-vulkan-display.so", bundle / "lib/rgds-vulkan-display.so")
    shutil.copyfile(here / "rgds-input.cfg", bundle / "rgds-input.cfg")
    shutil.copyfile(here / launcher.name, root / launcher)
    (root / launcher).chmod(0o755)
    (bundle / "bin/mupen64plus").chmod(0o755)
    shutil.copyfile(output / "banana-ui", root / ui)
    check_runtime(root)

def check_runtime(root):
    import re
    bundle = root / pkg
    assert (root / launcher).stat().st_mode & 0o111
    assert (bundle / "bin/mupen64plus").stat().st_mode & 0o111
    assert "AArch64" in out("readelf", "-h", root / ui)
    data = out("strings", root / ui)
    for s in ("n64_native_graphics", "Vulkan 240p (2x)", "OpenGL ES 480p", "/" + str(launcher),
              "settingsAccentInk", "mGBA Vulkan (bitmap test)", "Start casting"):
        assert s in data, s
    for name in elf:
        target = bundle / name
        assert "AArch64" in out("readelf", "-h", target), name
        for needed in re.findall(r"Shared library: \[(.*?)\]", out("readelf", "-dW", target)):
            assert any((p / needed).exists() or (p / needed).is_symlink() for p in
                       (root / "lib", root / "usr/lib", bundle / "lib")), (name, needed)
    assert (bundle / "lib/libmupen64plus.so.2").readlink() == Path("libmupen64plus.so.2.0.0")
    assert "640x480" in out("strings", bundle / "lib/rgds-vulkan-display.so")

def verify(before, after):
    spec = importlib.util.spec_from_file_location("baseline", here.parent / "gb-top-screen/overlay.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    a, b = mod.manifest(before), mod.manifest(after)
    changed = {n for n in a.keys() | b.keys() if a.get(n) != b.get(n)}
    added = {n for n in changed if n not in a and (n == str(pkg) or n.startswith(str(pkg) + "/"))}
    assert approved <= changed and changed == added | approved, changed - added - approved
    check_runtime(after)
    print("PASS: OTA retains untouched kernel-independent root filesystem and older emulators")

if sys.argv[1] == "--verify":
    verify(*map(Path, sys.argv[2:]))
else:
    install(*map(Path, sys.argv[1:]))
