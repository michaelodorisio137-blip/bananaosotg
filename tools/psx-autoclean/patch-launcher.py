#!/usr/bin/env python3
from pathlib import Path
import sys
p=Path(sys.argv[1])
s=p.read_text()
a='exec /usr/libexec/banana/run-retroarch pcsx_rearmed "$1"'
assert s.count(a)==1
s=s.replace(a,'''# MikeOS native PS1 texture filtering: pass only an explicit, validated menu choice.
# The in-core option remains live and per-game RA options still work when no
# MikeOS preference was supplied. No write or replacement of core options files.
unset MIKEOS_PSX_FILTER_DEFAULT
T=$(sed -n '/^ *rgds_psx_texfilter *= */{s///;h};${x;p}' /data/banana/settings.conf 2>/dev/null)
[ -n "$T" ] || T=$(sed -n '/^ *rgds_psx_texfilter *= */{s///;h};${x;p}' /etc/banana/settings.conf 2>/dev/null)
case "$T" in nearest|bilinear) export MIKEOS_PSX_FILTER_DEFAULT="$T" ;; esac
'''+a)
p.write_text(s)
