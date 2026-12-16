#!/usr/bin/env python3
"""Retire the six named shelves without migrating or touching the data partition."""
from pathlib import Path
import re
import sys

root = Path(sys.argv[1])
conf = root / "etc/banana/systems.conf"
retired = {"museum", "azdesktop_firefox", "azdesktop_archive", "azdesktop_files",
           "azdesktop_editor", "azdesktop_instagram", "instagram"}
before = conf.read_bytes()
sections = re.split(rb"(?m)(?=^\[[^\]\n]+\][ \t]*\r?$)", before)
seen = set()
keep = []
for section in sections:
    h = re.match(rb"\[([^\]]+)\]", section)
    key = h[1].decode("ascii").lower() if h else ""
    if key in retired:
        seen.add(key)
    else:
        keep.append(section)
assert seen >= retired - {"instagram"}, seen
after = b"".join(keep)
assert b"[files]\n" in after
conf.write_bytes(after)

session = root / "usr/bin/banana-ui-session"
s = session.read_bytes()
hook = (b"# Import the local collection before library scanning.\n"
        b"/usr/libexec/banana/museum-auto-import || :\n")
assert s.count(hook) == 1
session.write_bytes(s.replace(hook, b"", 1))
print("PASS: removed six stock shelves and disabled Museum auto-import; native Files retained")
