#!/usr/bin/env python3
"""Stock OPP performance governor for memory controller; preserve thermal limits."""
from pathlib import Path
import subprocess,sys
root=Path(sys.argv[1])
p=root/"usr/bin/banana-perf"
s=p.read_text()
anchor="case $1 in\n"
assert s.count(anchor)==1
s=s.replace(anchor,r'''# AzeezOS Pro: use only kernel-supported DMC governors.
# Never write frequency or voltage limits. Restore pre-game governor on exit.
az_dmc() {
    for d in /sys/class/devfreq/*; do
        [ -r "$d/governor" ] || continue
        read -r nm < "$d/name" 2>/dev/null || nm=
        case "$d:$nm" in *dmc*|*ddr*|*DMC*|*DDR*) ;; *) continue;; esac
        mark=/run/banana/az-dmc-$(basename "$d")
        if [ "$1" = performance ] || [ "$1" = superdrastic ]; then
            read -r av < "$d/available_governors" 2>/dev/null || continue
            case " $av " in *" performance "*) ;; *) continue;; esac
            mkdir -p /run/banana
            if [ ! -s "$mark" ]; then
                read -r old < "$d/governor" || continue
                case " $av " in *" $old "*) printf '%s\n' "$old" > "$mark";; *) continue;; esac
            fi
            printf '%s\n' performance > "$d/governor" 2>/dev/null || :
        elif [ -s "$mark" ]; then
            read -r old < "$mark" || continue
            if printf '%s\n' "$old" > "$d/governor" 2>/dev/null; then rm -f "$mark"; fi
        fi
    done
}
az_dmc "$1"
'''+anchor,1)
p.write_text(s)
subprocess.run(["sh","-n",str(p)],check=True)
snap=root/"usr/libexec/banana/azeez-perf-snapshot"
s=snap.read_text().replace("/sys/class/devfreq/*.gpu","/sys/class/devfreq/*").replace(" governor min_freq max_freq cur_freq;"," governor min_freq max_freq cur_freq available_frequencies available_governors;")
snap.write_text(s)
subprocess.run(["sh","-n",str(snap)],check=True)
for name in ("run-drastic","run-gameman"):
    p=root/"usr/libexec/banana"/name
    if p.exists():
        s=p.read_text()
        if "/usr/bin/banana-perf performance" not in s:
            assert s.startswith("#!/bin/sh\n")
            s=s.replace("#!/bin/sh\n","#!/bin/sh\n/usr/bin/banana-perf performance\n",1)
            p.write_text(s)
        subprocess.run(["sh","-n",str(p)],check=True)
print("PASS: stock-only DMC performance governor with idle restore; read-only clock snapshots")
