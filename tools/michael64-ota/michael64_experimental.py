"""Opt-in experimental N64 launch. Old emulator remains the first choice."""
import os
from pathlib import Path
import shutil
import signal
import subprocess
import tempfile
import zipfile

PACKAGE = Path("/usr/lib/michael64-experimental")
MAX_ROM = 64 * 1024 * 1024
ROM_SUFFIXES = {".z64", ".n64", ".v64"}
IPL_NAMES = ("64DD_IPL_US_ALLREGION_HARDWARE.n64", "64DD_IPL.n64",
             "64DD_IPL_US_region-free.n64", "64DD_IPL_US.n64",
             "64DD_IPL_US_region-free.zip")
IPL_SIZE = 4 * 1024 * 1024
DISK_FOLDERS = ("64dd", "n64dd", "n64")
LAUNCHER_DISK = "michael64_launcher.ndd"

def find_disks(data, roms=None, extra_roots=None):
    """Return read-only disk paths, deduplicated across ROM mount aliases."""
    roots = (roms, data / "roms")
    if extra_roots is None:
        extra_roots = (Path("/roms"), Path("/storage/roms"), Path("/run/sd2/roms"))
    found = set()
    scanned = set()
    for root in (*roots, *extra_roots):
        if root is None:
            continue
        for name in DISK_FOLDERS:
            try:
                folder = (root / name).resolve(strict=True)
            except (OSError, RuntimeError):
                continue
            if folder in scanned or not folder.is_dir():
                continue
            scanned.add(folder)
            for directory, dirs, files in os.walk(folder, followlinks=False):
                dirs[:] = [name for name in dirs if not name.startswith(".")]
                for name in files:
                    p = Path(directory) / name
                    if name.startswith(".") or p.suffix.lower() != ".ndd" or name.casefold() == LAUNCHER_DISK:
                        continue
                    try:
                        target = p.resolve(strict=True)
                        if target.name.casefold() != LAUNCHER_DISK and target.is_file() and target.stat().st_size:
                            found.add(target)
                    except (OSError, RuntimeError):
                        continue
    return sorted(found, key=lambda path: (path.name.casefold(), str(path)))

def launch_disk_library(data, package=PACKAGE, roms=None, extra_roots=None):
    """Open 64DD without selecting a cartridge, even with no disks available."""
    logs = data / "banana/launch-logs"
    settings = data / "banana/michael64-experimental"
    saves = data / "saves/michael64-experimental"
    for directory in (logs, settings, saves):
        directory.mkdir(parents=True, exist_ok=True)
    exe = package / "michael64"
    with (logs / "n64-64dd.log").open("w") as log:
        if not exe.is_file():
            print("Michael64 binary is missing; refusing fallback", file=log, flush=True)
            return 2
        env = env_for_device()
        with tempfile.TemporaryDirectory(prefix="library-", dir=settings) as name:
            try:
                ipl = find_ipl(data, Path(name))
                disks = find_disks(data, roms, extra_roots)
            except (OSError, ValueError, zipfile.BadZipFile) as e:
                print(f"Michael64 64DD library: {e}", file=log, flush=True)
                child([exe, "--rgds-notice"], log, env)
                return 2
            print(f"64DD library: found {len(disks)} local NDD image(s)", file=log, flush=True)
            return child([exe, "--rgds-disks", ipl.resolve(), saves, *disks], log, env)

def env_for_device():
    env = dict(os.environ)
    for key in ("LD_PRELOAD", "LD_LIBRARY_PATH", "BANANA_DRM_LEASE_FD"):
        env.pop(key, None)
    env["SDL_VIDEODRIVER"] = "kmsdrm"
    env["SDL_KMSDRM_FIRST"] = env.get("BANANA_TOP") or "DSI-2"
    env["SDL_AUDIODRIVER"] = "alsa"
    return env

def child(args, log, env):
    p = subprocess.Popen([str(a) for a in args], stdout=log, stderr=log, env=env)
    handlers = {}
    def forward(sig, _):
        if p.poll() is None:
            p.send_signal(sig)
    try:
        for sig in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
            handlers[sig] = signal.signal(sig, forward)
        return p.wait()
    finally:
        for sig, handler in handlers.items():
            signal.signal(sig, handler)

def extract_one(archive, dest, suffixes, max_size, exact=None):
    with zipfile.ZipFile(archive) as z:
        entries = [e for e in z.infolist() if not e.is_dir() and Path(e.filename).suffix.lower() in suffixes]
        if len(entries) != 1 or not 0 < entries[0].file_size <= max_size or (exact and entries[0].file_size != exact):
            raise ValueError("Expected exactly one appropriately sized image in ZIP")
        with z.open(entries[0]) as source, dest.open("xb") as output:
            shutil.copyfileobj(source, output)
    return dest

def find_ipl(data, temp):
    override = os.environ.get("MICHAEL64_IPL")
    candidates = [Path(override)] if override else []
    for folder in (data/"bios", data/"roms/bios", Path("/roms/bios"), Path("/storage/roms/bios")):
        candidates.extend(folder / name for name in IPL_NAMES)
    for p in candidates:
        if not p.is_file():
            continue
        if p.suffix.lower() == ".zip":
            return extract_one(p, temp/"ipl.n64", ROM_SUFFIXES, IPL_SIZE, IPL_SIZE)
        if p.stat().st_size != IPL_SIZE:
            raise ValueError("64DD IPL must be exactly 4 MiB")
        return p
    raise FileNotFoundError("Place 64DD_IPL_US_region-free.zip or 64DD_IPL.n64 in /data/bios")

def experimental(rom, choice, data, package, log, env):
    exe = package / "michael64"
    # OTA 19 enables the validated prototype only inside experimental
    # Michael64 cartridge sessions. Existing frontend choices stay intact.
    env = dict(env)
    env.setdefault("MICHAEL64_CPU", "arm64-blocks")
    env.setdefault("MICHAEL64_PROFILE", "1")
    settings = data / "banana/michael64-experimental"
    saves = data / "saves/michael64-experimental"
    settings.mkdir(parents=True, exist_ok=True)
    saves.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="launch-", dir=settings) as name:
        temp = Path(name)
        try:
            if rom.suffix.lower() == ".zip":
                rom = extract_one(rom, temp/"cart.z64", ROM_SUFFIXES, MAX_ROM)
            elif rom.suffix.lower() not in ROM_SUFFIXES or not 0 < rom.stat().st_size <= MAX_ROM:
                raise ValueError("Unsupported or oversized N64 image")
            ipl = find_ipl(data, temp)
        except (OSError, ValueError, zipfile.BadZipFile) as e:
            print(f"Michael64 experimental: {e}", file=log, flush=True)
            child([exe, "--rgds-notice"], log, env)
            return 2
        if choice == 11:
            configured_roms = env.get("BANANA_ROMS")
            disks = find_disks(data, Path(configured_roms) if configured_roms else None)
            print(f"Experimental 64DD menu: {len(disks)} local NDD image(s)", file=log, flush=True)
            return child([exe, "--rgds-dd-menu", rom.resolve(), ipl.resolve(), saves, *disks], log, env)
        print("Experimental fixture; 8 MiB, DD attached, saves isolated", file=log, flush=True)
        return child([exe, "--rgds-fixture", rom.resolve(), ipl.resolve(),
                      package / "Michael64_Launcher.ndd", saves], log, env)

def launch_selected(rom, mode, data, package=PACKAGE):
    """Explicit selection never invokes or falls back to the existing emulator."""
    if mode not in ("experimental_dd", "experimental_cart"):
        raise ValueError("Invalid experimental mode")
    logs = data / "banana/launch-logs"
    logs.mkdir(parents=True, exist_ok=True)
    with (logs/"n64-experimental.log").open("w") as log:
        exe = package / "michael64"
        if not exe.is_file():
            print("Experimental binary is missing; refusing fallback", file=log, flush=True)
            return 2
        return experimental(rom, 11 if mode == "experimental_dd" else 12,
                            data, package, log, env_for_device())
