#!/usr/bin/env python3
"""Install private local GAMEYE import on menu startup; never upload collection."""
from pathlib import Path
import sys, subprocess
root=Path(sys.argv[1])
helper=root/"usr/libexec/banana/museum-auto-import"
helper.write_text(r'''#!/bin/sh
set -eu
D=/data
P=/usr/lib/azeez-cart/python/bin/python3
I=/usr/share/banana/museum/museum-import.py
M="$D/roms/museum"
[ -x "$P" ] || exit 0
mkdir -p "$D/banana/launch-logs" "$M"
exec >>"$D/banana/launch-logs/museum.log" 2>&1
exec 9>/run/banana/museum-import.lock
flock -n 9 || exit 0
# Exact known locations plus GAMEYE exports at the root of the data volume.
# Never search ROMs or other personal directories, never transmit CSV contents.
CSV=
for f in "$D/banana/gameye.csv" "$D/gameye.csv" "$D"/ge_collection_*.csv "$M"/ge_collection_*.csv; do
    [ -f "$f" ] || continue
    CSV=$f
    break
done
if [ -z "$CSV" ]; then
    echo "No local GAMEYE export: place CSV in the root of the data card."
    exit 0
fi
hash=$(sha256sum "$CSV" | cut -d ' ' -f1)
[ -s "$M/gamelist.xml" ] && [ "$(cat "$M/.gameye-import-sha" 2>/dev/null || :)" = "$hash" ] && exit 0
"$P" "$I" "$CSV" "$M"
printf '%s\n' "$hash" > "$M/.gameye-import-sha.new"
mv "$M/.gameye-import-sha.new" "$M/.gameye-import-sha"
''')
helper.chmod(0o755)
p=root/"usr/bin/banana-ui-session"
s=p.read_text()
a,b=s.split("\n",1)
p.write_text(a+"\n# Import the local collection before library scanning.\n/usr/libexec/banana/museum-auto-import || :\n"+b)
subprocess.run(["sh","-n",str(helper)],check=True)
subprocess.run(["sh","-n",str(p)],check=True)
