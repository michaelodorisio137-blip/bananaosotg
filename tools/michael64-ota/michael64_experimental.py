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
        mode = "--rgds-dd" if choice == 11 else "--rgds-fixture"
        print(f"Experimental mode {mode}; 8 MiB, DD attached, saves isolated", file=log, flush=True)
        return child([exe, mode, rom.resolve(), ipl.resolve(), package/"Michael64_Launcher.ndd", saves], log, env)

def select(rom, data, package=PACKAGE):
    """None means launch original mode. All other return values end selection."""
    exe = package / "michael64"
    if not exe.is_file():
        return None
    logs = data / "banana/launch-logs"
    logs.mkdir(parents=True, exist_ok=True)
    with (logs/"n64-experimental.log").open("w") as log:
        env = env_for_device()
        try:
            choice = child([exe, "--choose"], log, env)
        except OSError as e:
            print(f"Chooser unavailable: {e}; preserving existing emulator", file=log, flush=True)
            return None
        if choice == 10:
            return None
        if choice == 13:
            return 0
        if choice not in (11, 12):
            print(f"Chooser unavailable ({choice}); preserving existing emulator", file=log, flush=True)
            return None if choice == 1 else 128-choice if choice < 0 else choice
        return experimental(rom, choice, data, package, log, env)
