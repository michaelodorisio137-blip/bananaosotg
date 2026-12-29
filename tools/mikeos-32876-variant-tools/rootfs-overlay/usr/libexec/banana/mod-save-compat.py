#!/usr/bin/env python3
"""Only certified base/target battery pairs. No state or enabled-code copying."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys

# Identical completed batteries, validated on each exact base and target.
PROVEN = {
    "1dd604a91b9ee99ef381cc795da3ae28c72d04ba9de78b355df829e56ce49c46":
        ("5450dce1bd0c073964c374b5b5b5729dce8d00f2e807892c34af32b8bce1392e", 8192, 524288, "d5ec24e4"),
    "9322bb17319fdd8df713557fac4ba560caf4048b45aef76f81ee6aef805571ab":
        ("ac1682f17abcf590311a233289ee325214c2d71ab3a5aa175004002d85075e56", 8192, 524288, "40be3889"),
}

def sha(data): return hashlib.sha256(data).hexdigest()

def safe(path):
    path=Path(path)
    return path.resolve()==path.absolute() and not path.is_symlink()

def normal_battery(data_root, original):
    result=subprocess.run(["cksum"], input=os.fsencode(original), stdout=subprocess.PIPE, check=True)
    prefix=result.stdout.split()[0].decode("ascii")
    return data_root/"saves/gameman"/(prefix+"-"+original.name+".sav")

def inherit(target, destination, data_root, original=None, roots=()):
    from color_hacks import iter_roms, read_rom, install_new
    destination=Path(destination)
    if destination.exists() or destination.is_symlink(): return False
    proof=PROVEN.get(target)
    if proof is None:return False
    source_hash, length, rom_size, crc=proof
    data_root=Path(data_root)
    candidates=[]
    if original:
        original=Path(original)
        if safe(original) and original.is_file() and original.stat().st_size==rom_size:
            candidates.append((original,None))
    for root in roots:
        root=Path(root)
        if safe(root):
            candidates.extend((p,m) for p,_,m in iter_roms(root,{"gb":{rom_size}},{("gb",rom_size,crc)}))
    matches=set()
    for path,member in candidates:
        try:
            if sha(read_rom(path,member))!=source_hash: continue
            save=normal_battery(data_root,path)
            if not safe(save) or not save.is_file() or save.stat().st_size!=length:continue
            payload=save.read_bytes()
            if len(payload)==length and len(set(payload))>1:matches.add(payload)
        except (ValueError,OSError):continue
    if len(matches)!=1 or not safe(destination.parent):return False
    try:
        return install_new(destination,matches.pop())
    except (OSError,ValueError): return False

if __name__=="__main__":
    # original == '-' for installed color hacks, otherwise original raw Plaza ROM.
    if len(sys.argv)!=5:sys.exit(2)
    digest, destination, base, gamepath=sys.argv[1:]
    path=Path(gamepath)
    root=next((p.parent for p in path.parents if p.name in {"gb","gbc","gba"}),None)
    # Discover ordinary base saves by exact base ROM identity. No other file trees.
    roots=tuple(dict.fromkeys(p for p in (root,Path("/data/roms")) if p))
    try:
        seeded=inherit(digest,Path(destination),Path("/data"),None if base=="-" else base,roots)
        if seeded: print("Verified compatible base battery copied into separate variant save.",file=sys.stderr)
    except (ValueError,OSError): pass
