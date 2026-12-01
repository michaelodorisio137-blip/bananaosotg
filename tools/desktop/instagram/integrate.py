#!/usr/bin/env python3
"""Install the Instagram entry only in a firmware with a verified Firefox runtime."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1])
if not any((root / p).is_file() for p in ("usr/bin/firefox", "usr/local/bin/firefox")):
    raise SystemExit("Instagram unavailable: Firefox runtime is absent")
src = pathlib.Path(__file__).parent / "run-instagram"
dest = root / "usr/libexec/banana/run-instagram"
dest.parent.mkdir(parents=True, exist_ok=True)
shutil.copyfile(src, dest)
dest.chmod(0o755)
app = root / "usr/share/banana/apps/instagram"
app.mkdir(parents=True, exist_ok=True)
(app / "Instagram.app").touch()
conf = root / "etc/banana/systems.conf"
s = conf.read_text()
if "[instagram]" not in s:
    conf.write_text(s.rstrip() + "\n\n[instagram]\nname = Instagram\nmaker = AzeezOS\nfolder = /usr/share/banana/apps/instagram\next = app\nrun = /usr/libexec/banana/run-instagram\nperf = balanced\nalways = yes\n")
