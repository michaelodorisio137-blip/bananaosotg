"""Add a standalone Mac 68k library entry to a staged firmware root."""
from pathlib import Path
import shutil
import sys

root = Path(sys.argv[1])
component = Path(sys.argv[2])
cfg = root / "etc/banana/systems.conf"
s = cfg.read_text()
if "[mac68k]" in s:
    raise SystemExit("Mac 68k system already exists")
for subpath, source in [
    ("usr/bin/BasiliskII", component / "BasiliskII"),
    ("usr/libexec/banana/run-mac68k", Path(__file__).with_name("run-mac68k")),
]:
    target = root / subpath
    if target.exists() or target.is_symlink():
        raise SystemExit(f"Refusing to replace {subpath}")
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)
    target.chmod(0o755)
cfg.write_text(s.rstrip() + """
[mac68k]
name = Mac 68k
maker = Apple
folder = mac68k
ext = hfv dsk img
run = /usr/libexec/banana/run-mac68k %ROM%
perf = balanced
""")
