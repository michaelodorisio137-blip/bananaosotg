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
case "${1:-}" in transfer|slot2) ;; *) 
    case "${*}" in *"Play GB or GBC.app"*) set -- dmg ;; *"Play GBA.app"*) set -- agb ;; *) set -- ;; esac ;;
esac
exec /usr/lib/azeez-cart/python/bin/python3 /usr/share/azeez-cart/cartridge.py "$@" >>/data/banana/launch-logs/cartridge.log 2>&1
""")
p.chmod(0o755)
share=root/"usr/share/azeez-cart";share.mkdir(parents=True,exist_ok=True)
for n in ("cartridge.py","camera.py","flash_cli.py","error_screen.py","ch340_usb.py"):
    shutil.copyfile(here/n,share/n)
app=root/"usr/share/banana/apps/cartridge";app.mkdir(parents=True,exist_ok=True)
for label in ("Play inserted cartridge.app","Play GB or GBC.app","Play GBA.app"):(app/label).touch()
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

# Link real cartridges only in supported game sessions. Existing ROM/saves
# stay at the original paths. Guard recursion when the wrapper relaunches.
for name,hook in (
("run-retroarch",'''if [ "\${AZ_CART_ACTIVE:-}" != 1 ] && [ "$BANANA_SYSTEM" = n64 ]; then
    case "$(basename "$2" | tr '[:upper:]' '[:lower:]')" in
        *pokemon*stadium*|*pokémon*stadium*) exec /usr/libexec/banana/run-cartridge transfer /usr/libexec/banana/run-retroarch "$@" ;;
    esac
fi
'''),
("run-bananads",'''if [ "\${AZ_CART_ACTIVE:-}" != 1 ]; then
    slot=$(sed -n 's/^ *slot2\\.device *= *//p' /data/bananads/bananads.conf 2>/dev/null | tail -n 1)
    if [ "$slot" = physical ]; then
        exec /usr/libexec/banana/run-cartridge slot2 /usr/libexec/banana/run-bananads "$@"
    fi
fi
''')):
    launcher=root/"usr/libexec/banana"/name
    first,rest=launcher.read_text().split("\n",1)
    launcher.write_text(first+"\n"+hook.replace("\\$","$")+rest)
    subprocess.run(["sh","-n",str(launcher)],check=True)
