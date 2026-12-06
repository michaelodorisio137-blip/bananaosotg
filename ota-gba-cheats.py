#!/usr/bin/env python3
"""Bundle exact ROM CRC matches, no region/revision guessing."""
import pathlib,re,sys,shutil,collections
src,root=map(pathlib.Path,sys.argv[1:])
system="Nintendo - Game Boy Advance"
raw=root/"usr/share/libretro/cheats"/system
native=root/"usr/share/azeez-gba-cheats"
raw.mkdir(parents=True,exist_ok=True)
native.mkdir(parents=True,exist_ok=True)
def norm(name):
    name=re.sub(r" \((?:Code ?Breaker|Game ?Shark|Action Replay|PAR)\)$","",name,flags=re.I)
    name=re.sub(r" \((?:[A-Z][a-z](?:,[A-Z][a-z])+)\)","",name)
    return name.casefold()
dat=(src/"metadat/no-intro"/(system+".dat")).read_text()
names=collections.defaultdict(set)
for block in re.split(r"(?m)^game \(",dat)[1:]:
    m=re.search(r'(?m)^\s*name "([^"]+)"',block)
    if not m:continue
    for crc in re.findall(r'\bcrc ([0-9A-Fa-f]{8})\b',block):
        names[norm(m[1])].add(crc.upper())
paths=sorted((src/"cht"/system).glob("*.cht"))
assert len(paths)>=500
matches=collections.defaultdict(list)
for p in paths:
    shutil.copyfile(p,raw/p.name)
    ids=names.get(norm(p.stem),set())
    if len(ids)==1:matches[next(iter(ids))].append(p)
n=0
for crc,files in sorted(matches.items()):
    if len(files)!=1:continue
    content=files[0].read_text(encoding="utf-8-sig",errors="replace")
    if not re.match(r"^cheats\s*=\s*\d+",content):continue
    content=re.sub(r"(?m)^(\s*cheat\d+_enable\s*=\s*).*$",r"\g<1>false",content)
    (native/(crc+".cht")).write_text(content)
    n+=1
assert n>=100,n
for p in src.glob("LICENSE*"):
    if p.is_file():shutil.copyfile(p,native/p.name)
(native/"SOURCE").write_text("libretro/libretro-database f89f09cbe13f9f7863ecf20d0ebf2c5ce53be029\n")
print(f"GBA: {len(paths)} original files; {n} unambiguous CRC-specific native files")
