#!/usr/bin/env python3
"""Install standalone cartridge launcher without changing other emulators."""
from pathlib import Path
import shutil, subprocess, sys
root=Path(sys.argv[1]); here=Path(__file__).parent
p=root/"usr/libexec/banana/run-cartridge"
p.write_text("""#!/bin/sh
set -eu
mkdir -p /data/banana/launch-logs /data/banana/cartridges
export PYTHONPATH=/usr/lib/azeez-cart/site
export PYTHONDONTWRITEBYTECODE=1
exec /usr/lib/azeez-cart/python/bin/python3 /usr/share/azeez-cart/cartridge.py >>/data/banana/launch-logs/cartridge.log 2>&1
""")
p.chmod(0o755)
share=root/"usr/share/azeez-cart";share.mkdir(parents=True,exist_ok=True)
for n in ("cartridge.py","camera.py"):
    shutil.copyfile(here/n,share/n)
app=root/"usr/share/banana/apps/cartridge";app.mkdir(parents=True,exist_ok=True)
(app/"Play inserted cartridge.app").touch()
conf=root/"etc/banana/systems.conf"
body=conf.read_text()
if "[azcartridge]" not in body:
    conf.write_text(body.rstrip()+"""
    
[azcartridge]
name = Cartridge
maker = GB / GBC / GBA
folder = /usr/share/banana/apps/cartridge
ext = app
run = /usr/libexec/banana/run-cartridge
perf = performance
always = yes
""".replace("    \n","\n"))
subprocess.run(["sh","-n",str(p)],check=True)
