#!/usr/bin/env python3
"""Install the standalone 64DD library entry into an unpacked MikeOS rootfs."""
from pathlib import Path
import shutil
import sys

SECTION = """[michael64dd]
name = Nintendo 64DD
maker = Nintendo
folder = /usr/share/banana/apps/michael64dd
ext = app
run = /usr/libexec/banana/run-64dd-library %ROM%
perf = performance

"""
TITLE_XML = """<?xml version="1.0" encoding="utf-8"?>
<gameList><game><path>./64DD Library.app</path><name>64DD Library</name>
<desc>Open the original 64DD menu above a list of local NDD disks.</desc>
<developer>MikeOS</developer><genre>Tool</genre></game></gameList>
"""


def install(root):
    systems = root / "etc/banana/systems.conf"
    text = systems.read_text()
    if "[michael64dd]" not in text:
        if "[n64]" not in text:
            raise ValueError("Missing Nintendo 64 section in MikeOS systems.conf")
        systems.write_text(text.rstrip() + "\n\n" + SECTION)
    elif SECTION.rstrip() not in text:
        raise ValueError("Existing Michael64DD section differs")
    src = Path(__file__).resolve().parent
    launch = root / "usr/libexec/banana"
    package = root / "usr/share/banana/apps/michael64dd"
    launch.mkdir(parents=True, exist_ok=True)
    package.mkdir(parents=True, exist_ok=True)
    for name, perms in (("run-64dd-library", 0o755), ("michael64_experimental.py", 0o644)):
        path = launch / name
        shutil.copyfile(src / name, path)
        path.chmod(perms)
    (package / "64DD Library.app").touch()
    (package / "gamelist.xml").write_text(TITLE_XML)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: install-64dd-library.py MIKEOS_ROOTFS")
    install(Path(sys.argv[1]))
