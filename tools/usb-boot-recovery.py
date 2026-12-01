#!/usr/bin/env python3
"""Ensure every original RG DS OTA carries the USB boot and scan hooks."""
from pathlib import Path
import re, subprocess, sys
root = Path(sys.argv[1])
source = Path(__file__).resolve().parents[1] / "usb-sd2"
helper = root / "usr/libexec/banana/usb-sd2"
helper.write_bytes(source.read_bytes())
helper.chmod(0o755)
sd2 = root / "usr/libexec/banana/sd2"
rcs = root / "etc/init.d/rcS"
# Replace old hooks, including historical Python-escaped NULs, rather than duplicate them.
def install(path, marker, anchor, block, before):
    old = path.read_text()
    start = old.find(marker)
    if start >= 0:
        end = old.find("\nesac\n", start)
        if end < 0:
            raise SystemExit("Incomplete old USB hook: " + str(path))
        old = old[:start] + old[end + len("\nesac\n"):]
    if old.count(anchor) != 1:
        raise SystemExit("USB hook anchor mismatch: " + str(path))
    new = old.replace(anchor, block + anchor if before else anchor + block, 1)
    if "\x00" in new:
        raise SystemExit("NUL in generated boot script: " + str(path))
    path.write_text(new)
    subprocess.run(["sh", "-n", str(path)], check=True)
install(sd2, "# BananaOS original RG DS OTG adapter", "M=/run/sd2\n", r'''# BananaOS original RG DS OTG adapter (boot and resume)
case "$(tr -d '\000' </proc/device-tree/model 2>/dev/null)" in
    *"RG DS Plus"*) ;;
    *"RG DS"*) exec /usr/libexec/banana/usb-sd2 "$@" ;;
esac
''', True)
install(rcs, "# BananaOS RG DS USB removable-storage watcher", "bananad &\n", r'''# BananaOS RG DS USB removable-storage watcher
case "$(tr -d '\000' </proc/device-tree/model 2>/dev/null)" in
    *"RG DS Plus"*) ;;
    *"RG DS"*)
        mkdir -p /run/banana/sd2
        : > /run/banana/sd2/slot
        : > /run/banana/sd2/usb
        /usr/libexec/banana/usb-sd2 watch </dev/null >/dev/null 2>&1 &
        ;;
esac
''', True)
subprocess.run(["sh", "-n", str(helper)], check=True)
print("USB boot hooks, automatic resume scan and original RG DS guard verified.")
