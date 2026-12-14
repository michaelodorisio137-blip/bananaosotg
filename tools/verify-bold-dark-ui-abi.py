#!/usr/bin/env python3
"""Reject a theme UI binary that changes the shipped RG DS loader or requires new libraries."""
from pathlib import Path
import re
import subprocess
import sys

old, new = (Path(p) for p in sys.argv[1:])
def out(path, *args):
    return subprocess.check_output(["readelf", *args, str(path)], text=True)
def needed(path):
    return set(re.findall(r"Shared library: \[(.*?)\]", out(path, "-dW")))
def versions(path):
    return set(re.findall(r"Name: ((?:GLIBCXX|GLIBC|CXXABI|GCC)_[\w.]+)", out(path, "-VW")))
def interpreter(path):
    return re.findall(r"Requesting program interpreter: ([^\]]+)", out(path, "-lW"))
assert "AArch64" in out(old, "-hW") and "AArch64" in out(new, "-hW")
assert interpreter(old) and interpreter(old) == interpreter(new)
assert needed(new) <= needed(old), sorted(needed(new) - needed(old))
assert versions(new) <= versions(old), sorted(versions(new) - versions(old))
print("PASS: theme UI targets the shipped loader and needs no additional libraries or symbol versions")
