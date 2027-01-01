#!/usr/bin/env python3
"""Retire the firmware's Nintendo Power/Magazines shelf, not user content.

Only run against a disposable extracted RG DS system image. Keep general
PDF/guide rendering (shared by game-linked guides) until separately approved.
"""
from pathlib import Path
import hashlib
import re
import sys

root = Path(sys.argv[1]).resolve(strict=True)
assert root.is_dir() and root != Path("/") and root != Path("/data")
expected = {
    "etc/banana/systems.conf": "40f3221be881b80a8dcdfffd0689154c26687e9bad268ec3da4f1cbb1b1d1813",
    "usr/libexec/banana/systems-merge": "604144bcd5dc103005cb2edebfec090019ff1b661872c0a5be138032a4d4ee01",
    "usr/share/banana/magazines/README.txt": "37b2627d934ee57fb5107b8c268b028b7b9f0ea6060e4432f0715e5bfc10ad93",
    "usr/share/banana/magazines/magazine-import.py": "68bec2d2ae4c78c0c18e006f967faa1b4f8c376679b4a40b02a42a2aabe0bb8a",
}
for name, digest in expected.items():
    p = root
    for part in Path(name).parts:
        p /= part
        assert not p.is_symlink(), name
    assert p.is_file() and hashlib.sha256(p.read_bytes()).hexdigest() == digest, name
folder = root / "usr/share/banana/magazines"
assert {p.name for p in folder.iterdir()} == {"README.txt", "magazine-import.py"}
conf = root / "etc/banana/systems.conf"
before = conf.read_bytes()
pattern = rb"(?m)^\[magazines\]\n(?:[^\n]*\n)*?(?=^\[|\Z)"
sections = list(re.finditer(pattern,before))
assert len(sections) == 1
assert b"maker = Nintendo Power / Player's Guides\n" in sections[0].group()
assert b"run = banana-guide\n" in sections[0].group()
after = before[:sections[0].start()] + before[sections[0].end():]
assert b"[magazines]" not in after and b"[files]" in after and b"[gba]" in after
merge = root / "usr/libexec/banana/systems-merge"
old = merge.read_bytes()
anchor = b"function emit(id,    i, k, v) {\n"
assert old.count(anchor) == 1
new = old.replace(anchor, anchor + b'    # Retired Nintendo Power shelf: never restore from an old card override.\n    if (id == "magazines") return\n', 1)
# Complete all identity/scope checks before any modification.
conf.write_bytes(after)
merge.write_bytes(new)
for name in ("README.txt", "magazine-import.py"):
    (folder / name).unlink()
folder.rmdir()
print("PASS removed firmware Magazines shelf and importer only; card files never touched")
