#!/usr/bin/env python3
"""Stage the real Browser app through the stock external-app launch lifecycle."""
import argparse
import os
import re
from pathlib import Path

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("root", type=Path)
p.add_argument("kernel_config", type=Path)
a = p.parse_args()
root = a.root.resolve(strict=True)

def under(relative):
    n = root / relative
    if not n.resolve().is_relative_to(root):
        raise SystemExit(f"Unsafe stage path: {relative}")
    return n

config = set(a.kernel_config.read_text().splitlines())
for flag in ("USER_NS","PID_NS","NET_NS","SECCOMP_FILTER"):
    if f"CONFIG_{flag}=y" not in config:
        raise SystemExit(f"Missing necessary browser sandbox option: {flag}")
for name in ("usr/bin/rgds-browser","usr/libexec/banana/run-rgds-browser","usr/bin/bwrap"):
    if not os.access(under(name),os.X_OK):
        raise SystemExit(f"Not an executable: {name}")
if not under("etc/ssl/certs/ca-certificates.crt").stat().st_size:
    raise SystemExit("Missing TLS trust")

passwd = under("etc/passwd")
group = under("etc/group")
shadow = under("etc/shadow")
systems = under("etc/banana/systems.conf")
accounts, groups, locked, conf = [q.read_text() for q in (passwd,group,shadow,systems)]
if re.search(r"(?m)^mikeweb:",accounts + "\n" + groups + "\n" + locked):
    raise SystemExit("Existing browser account needs explicit reconciliation")
ids = {int(row.split(":")[2]) for s in (accounts,groups) for row in s.splitlines()
       if len(row.split(":")) >= 3 and row.split(":")[2].isdigit()}
identity = next(n for n in range(490,590) if n not in ids)
# Existing device groups only; do not change modes or grant access to all of /dev.
entries = []
for row in groups.splitlines():
    fields = row.split(":")
    if len(fields) == 4 and fields[0] in ("video","render","input"):
        fields[3] = ",".join(filter(None,[fields[3],"mikeweb"]))
    entries.append(":".join(fields))
if re.search(r"(?mi)^\[mikeweb\]$", conf):
    raise SystemExit("Browser already configured")
marker = under("usr/share/banana/apps/mikeweb/Browser.app")
if marker.exists():
    raise SystemExit("Browser marker already exists")
passwd.write_text(accounts.rstrip() + f"\nmikeweb:x:{identity}:{identity}:MikeOS Browser:/data/mikeweb:/bin/false\n")
group.write_text("\n".join(entries) + f"\nmikeweb:x:{identity}:\n")
shadow.write_text(locked.rstrip() + "\nmikeweb:!:0:0:99999:7:::\n")
# An external .app system (same route as Activity) releases both panels/input
# and waits for the child before the menu opens them again. No private ROM path
# passed and no modifications to the C++ launcher, mod picker or emulator.
systems.write_text(conf.rstrip() + """
 
[mikeweb]
name = Browser
maker = MikeOS
folder = /usr/share/banana/apps/mikeweb
ext = app
run = /usr/libexec/banana/run-rgds-browser
perf = balanced
""".replace("\n \n","\n\n") + "\n")
marker.parent.mkdir(parents=True,exist_ok=True)
marker.write_text("MikeOS Browser\n")
print("Browser app and locked account staged. No hardware validation or publication.")
