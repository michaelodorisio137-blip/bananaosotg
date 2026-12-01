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

# GB/GBC only: enable the existing per-system A/B swap for the legacy
# RetroArch and BananaFront launchers; their X/Y swap has no GB/GBC action.
root = Path(sys.argv[1])
cfg = root / "etc/banana/settings.conf"
settings = cfg.read_text()
settings = re.sub(r"(?m)^[ \t]*ra_swap_ab\.(gb|gbc)[ \t]*=.*\n?", "", settings)
cfg.write_text(settings.rstrip() + "\nra_swap_ab.gb = on\nra_swap_ab.gbc = on\n")

# Existing installs retain /data settings across OTA; migrate once, allowing
# later user changes. Do not alter GBA, DS, or any other system's settings.
session = root / "usr/bin/banana-ui-session"
body = session.read_text()
marker = "# AzeezOS GB/GBC A/B default migration v1"
if marker not in body:
    assert body.startswith("#!")
    first, rest = body.split("\n", 1)
    migration = r'''# AzeezOS GB/GBC A/B default migration v1
if [ -f /data/banana/settings.conf ] && [ ! -e /data/banana/.gb-ab-swap-v1 ]; then
    AZ_GB_CFG=/data/banana/settings.conf
    if sed -i -e '/^[[:space:]]*ra_swap_ab\.gb[[:space:]]*=/d' -e '/^[[:space:]]*ra_swap_ab\.gbc[[:space:]]*=/d' "$AZ_GB_CFG" &&
       printf '%s\n' 'ra_swap_ab.gb = on' 'ra_swap_ab.gbc = on' >> "$AZ_GB_CFG"; then
        touch /data/banana/.gb-ab-swap-v1
    fi
fi
'''
    session.write_text(first + "\n" + migration + rest)
