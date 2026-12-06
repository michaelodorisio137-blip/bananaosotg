#!/usr/bin/env python3
"""Preserve original GBA databases and create disabled native mGBA lists."""
from pathlib import Path
import re, shutil, sys
src, root = map(Path, sys.argv[1:])
orig = root/"usr/share/libretro/cheats/Nintendo - Game Boy Advance"
native = root/"usr/share/banana/gba-cheats/native"
orig.mkdir(parents=True,exist_ok=True)
native.mkdir(parents=True,exist_ok=True)
def code_lines(code):
    out=[]
    pending=None
    for token in code.split("+"):
        token=token.strip().upper()
        if not token: continue
        if pending:
            if re.fullmatch(r"[0-9A-F]{4}|[0-9A-F]{8}",token):
                out.append(pending+" "+token)
                pending=None
                continue
            return None
        if re.fullmatch(r"[0-9A-F]{8}",token): pending=token
        elif re.fullmatch(r"[0-9A-F]{12}|[0-9A-F]{16}",token): out.append(token[:8]+" "+token[8:])
        elif re.fullmatch(r"[0-9A-F]{8}\s+(?:[0-9A-F]{4}|[0-9A-F]{8})",token): out.append(token)
        elif re.fullmatch(r"[0-9A-F]{8}:[0-9A-F]{2,8}",token): out.append(token)
        else: return None
    return out if pending is None and out else None
assert code_lines("0000317D+000A+1006C9E4+0007")==["0000317D 000A","1006C9E4 0007"]
assert code_lines("12345678+12345678")==["12345678 12345678"]
assert code_lines("12345678") is None
files=list(sorted((src/"cht/Nintendo - Game Boy Advance").rglob("*.cht")))
assert len(files)==514,len(files)
converted=0
skipped=0
for p in files:
    rel=p.relative_to(src/"cht/Nintendo - Game Boy Advance")
    dest=orig/rel
    dest.parent.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(p,dest)
    records={}
    for line in p.read_text(encoding="utf-8-sig",errors="replace").splitlines():
        m=re.fullmatch(r'\s*cheat(\d+)_(desc|code)\s*=\s*"(.*)"\s*',line)
        if m: records.setdefault(int(m[1]),{})[m[2]]=m[3]
    lines=[]
    for _,r in sorted(records.items()):
        codes=code_lines(r.get("code",""))
        if not codes:
            skipped+=1
            continue
        label=r.get("desc","Cheat").replace("\r"," ").replace("\n"," ")
        lines.extend(["!disabled","# "+label,*codes])
    if lines:
        dest=native/rel
        dest.parent.mkdir(parents=True,exist_ok=True)
        dest.write_text("\n".join(lines)+"\n",encoding="utf-8")
        converted+=1
assert converted>=400,converted
for p in src.glob("LICENSE*"):
    if p.is_file(): shutil.copyfile(p,native.parent/p.name)
(native.parent/"SOURCE").write_text("libretro/libretro-database f89f09cbe13f9f7863ecf20d0ebf2c5ce53be029\n")
print(f"PASS: {len(files)} original GBA cheat files; {converted} native lists; {skipped} unsupported records retained only in originals")
