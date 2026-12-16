#!/usr/bin/env python3
from pathlib import Path
from collections import defaultdict
import re,sys
native,dat,dest=map(Path,sys.argv[1:]);dest.mkdir(parents=True,exist_ok=True)
crc=defaultdict(set); groups=defaultdict(list)
for name,h in re.findall(r'(?m)^\s*rom\s*\(\s*name "([^"\n]+)\.gba"[^\n]*?\bcrc\s+([A-Fa-f0-9]{8})\b',dat.read_text(encoding='utf-8-sig')):
    crc[name].add(h.upper())
for p in sorted(native.rglob('*.cht')):
    name=re.sub(r' \((?:code ?breaker|game ?shark|action replay)(?: v[0-9]+)?\)$','',p.stem,flags=re.I)
    if len(crc.get(name,()))==1:
        groups[next(iter(crc[name]))].append((name,p))
count=0
for h,candidates in groups.items():
    if len({n for n,_ in candidates})!=1:continue
    direct=[p for name,p in candidates if p.stem==name]
    cb=[p for _,p in candidates if re.search(r' \(code ?breaker\)$',p.stem,re.I)]
    chosen=direct or cb or [p for _,p in candidates]
    if len(chosen)!=1:continue
    data=chosen[0].read_bytes()
    assert data.startswith(b'!disabled\n# ') and len(data)<1048576
    (dest/f'{h}.cht').write_bytes(data)
    count+=1
assert count>=100
print(f'Indexed {count} exact ROM checksums for bundled GBA cheats')
