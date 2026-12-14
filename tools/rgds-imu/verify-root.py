#!/usr/bin/env python3
from pathlib import Path
import hashlib
import os
import stat
import sys

def manifest(root):
    result = {}
    for p in root.rglob('*'):
        st = p.lstat()
        if stat.S_ISDIR(st.st_mode):
            continue
        if stat.S_ISLNK(st.st_mode):
            content = os.readlink(p)
        elif stat.S_ISREG(st.st_mode):
            with p.open('rb') as f:
                content = hashlib.file_digest(f, 'sha256').hexdigest()
        else:
            content = st.st_rdev
        result[p.relative_to(root).as_posix()] = (st.st_mode, st.st_uid, st.st_gid, content)
    return result

before, after, overlay = map(Path, sys.argv[1:])
a, b, o = map(manifest, (before, after, overlay))
modules = 'lib/modules/7.2.7-banana/'
fixed = {'etc/banana/version', 'usr/bin/t2mgba', 'usr/libexec/banana/run-mgba-vulkan'}
changed = {s for s in a.keys() | b.keys() if a.get(s) != b.get(s)}
assert changed and changed <= (fixed | {s for s in changed if s.startswith(modules)}), changed - fixed
assert fixed <= changed, fixed - changed
assert set(o) == fixed - {'etc/banana/version'}
assert all(b[s][3] == o[s][3] for s in o)
assert {s for s in a if s.startswith(modules) and s.endswith('.ko')} == {s for s in b if s.startswith(modules) and s.endswith('.ko')}
print('PASS: no unrelated rootfs changes and no kernel modules dropped')
