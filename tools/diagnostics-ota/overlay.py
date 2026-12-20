#!/usr/bin/env python3
"""Install only known launcher shims and a background worker into OTA 23."""
from pathlib import Path
import shutil
import sys
from diagnostics import APPS

def install(root):
    here = Path(__file__).resolve().parent
    base = root / "usr/libexec/banana"
    rc = root / "etc/init.d/rcS"
    old = rc.read_text()
    anchor = "# the boot, to read on a computer"
    assert old.count(anchor) == 1 and "mikeos-diagnostics" not in old
    found = {f.name[4:] for f in base.glob("run-*")}
    assert found == APPS, (sorted(found - APPS), sorted(APPS - found))
    shutil.copyfile(here / "diagnostics.py", base / "mikeos-diagnostics")
    (base / "mikeos-diagnostics").chmod(0o755)
    for app in sorted(APPS):
        f = base / ("run-" + app)
        assert f.is_file() and not f.is_symlink()
        saved = f.with_suffix(".diagnostics-original")
        assert not saved.exists()
        f.rename(saved)
        f.write_text(f"""#!/bin/sh
original=/usr/libexec/banana/{saved.name}
if [ ! -f /data/banana/diagnostics/pair.json ] || [ "${{MIKEOS_DIAGNOSTICS_CHILD:-}}" = 1 ]; then
    exec "$original" "$@"
fi
exec /usr/libexec/banana/mikeos-diagnostics run {app} "$original" "$@"
""")
        f.chmod(0o755)
    rc.write_text(old.replace(anchor, """/usr/libexec/banana/mikeos-diagnostics worker </dev/null >/dev/null 2>&1 &
""" + anchor))
    assert rc.stat().st_mode & 0o111

if __name__ == "__main__":
    install(Path(sys.argv[1]))
