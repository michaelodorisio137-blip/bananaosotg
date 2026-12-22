#!/usr/bin/env python3
"""Audit staged ELF dependencies for the native browser and WebKit subprocesses."""
import argparse
import re
import subprocess
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("rootfs", type=Path)
parser.add_argument("elf", nargs="+", help="ELF paths relative to the rootfs")
args = parser.parse_args()
root = args.rootfs.resolve(strict=True)

def resolve(relative):
    unresolved = list(relative.parts)
    parts = []
    for _ in range(128):
        if not unresolved:
            return root.joinpath(*parts)
        component = unresolved.pop(0)
        if component in ("/", "."):
            continue
        if component == "..":
            if not parts:
                raise SystemExit(f"Path escapes staged root: {relative}")
            parts.pop()
            continue
        candidate = root.joinpath(*parts, component)
        if candidate.is_symlink():
            target = candidate.readlink()
            if target.is_absolute():
                parts.clear()
            unresolved = list(target.parts) + unresolved
        else:
            parts.append(component)
    raise SystemExit(f"Too many symlink steps: {relative}")

todo = list(map(Path, args.elf))
checked = set()
while todo:
    item = todo.pop()
    file = resolve(item)
    if file in checked:
        continue
    if not file.is_file():
        raise SystemExit(f"Missing runtime file: {item}")
    checked.add(file)
    info = subprocess.check_output(["readelf", "-h", "-l", "-d", str(file)], text=True)
    if not re.search(r"Machine:\s+AArch64\b", info):
        raise SystemExit(f"Wrong ELF architecture: {item}")
    for interpreter in re.findall(r"Requesting program interpreter: ([^\]]+)", info):
        todo.append(Path(interpreter))
    for so in re.findall(r"\(NEEDED\).*?\[([^\]]+)\]", info):
        if "/" in so:
            raise SystemExit(f"Unsafe DT_NEEDED path: {so}")
        matches = [Path(directory, so) for directory in ("lib", "usr/lib")
                   if resolve(Path(directory, so)).is_file()]
        if not matches:
            raise SystemExit(f"Missing {so} required by {item}")
        if len({resolve(match) for match in matches}) != 1:
            raise SystemExit(f"Ambiguous library: {so}")
        todo.append(matches[0])

for file in sorted(checked):
    print(file.relative_to(root))
