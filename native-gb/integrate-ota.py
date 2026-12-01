#!/usr/bin/env python3
from pathlib import Path
import re, sys
p = Path(sys.argv[1]) / "etc/banana/systems.conf"
s = p.read_text()
for system in ("gb", "gbc"):
    pattern = r"(?m)(^\[" + system + r"\]\n(?:[^\n]*\n)*?^run = )/usr/libexec/banana/(?:run-retroarch|run-bananafront)( [^\n]+)$"
    s, n = re.subn(pattern, r"\g<1>/usr/libexec/banana/run-gameman\g<2>", s, count=1)
    if n != 1:
        raise SystemExit("GameMan launcher mismatch: " + system)
p.write_text(s)
