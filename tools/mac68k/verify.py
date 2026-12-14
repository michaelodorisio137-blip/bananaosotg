from pathlib import Path
from hashlib import file_digest
import sys

def state(root):
    r = {}
    for p in root.rglob("*"):
        st = p.lstat()
        if p.is_symlink():
            data = p.readlink()
        elif p.is_file():
            with p.open("rb") as f:
                data = file_digest(f, "sha256").hexdigest()
        elif p.is_dir():
            continue
        else:
            data = st.st_rdev
        r[p.relative_to(root).as_posix()] = st.st_mode, st.st_uid, st.st_gid, data
    return r

before, after = map(Path, sys.argv[1:])
left, right = state(before), state(after)
assert {p for p in left.keys() | right.keys() if left.get(p) != right.get(p)} == {
    "usr/bin/BasiliskII", "usr/libexec/banana/run-mac68k", "etc/banana/systems.conf", "etc/banana/version"
}
old = (before / "etc/banana/systems.conf").read_text()
new = (after / "etc/banana/systems.conf").read_text()
assert new.startswith(old.rstrip() + "\n[mac68k]\n")
print("PASS: only the Mac 68k library entry, emulator, launcher and version changed")
