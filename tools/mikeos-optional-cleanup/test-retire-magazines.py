#!/usr/bin/env python3
from pathlib import Path
import hashlib
import shutil
import subprocess
import sys
import tempfile

original=Path(sys.argv[1]).resolve()
script=Path(__file__).with_name("retire-magazines.py").resolve()
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()
with tempfile.TemporaryDirectory() as tmp:
    t=Path(tmp); root=t/"root";shutil.copytree(original,root,symlinks=True)
    orig=root/"etc/banana/systems.conf";old=orig.read_bytes()
    subprocess.run([sys.executable,str(script),str(root)],check=True)
    new=orig.read_bytes()
    assert b"[magazines]" not in new
    assert new.replace(b"\n\n",b"\n").count(b"[") == old.replace(b"\n\n",b"\n").count(b"[")-1
    assert not (root/"usr/share/banana/magazines").exists()
    merge=root/"usr/libexec/banana/systems-merge";history=root/"etc/banana/systems.history"
    card=t/"card.conf";out=t/"merged.conf"
    stale=old+b"\n[ Magazines ]\nname = Old custom Nintendo Power\nfolder = my-private-pdfs\n[customtest]\nname = Keep me\nfolder = customtest\next = rom\n"
    for payload in (None,stale,b"[magazines]\nfolder = private\n",b"broken line\n"):
        if card.exists():card.unlink()
        if payload is not None:card.write_bytes(payload)
        b=digest(card) if card.exists() else None
        subprocess.run(["sh",str(merge),str(orig),str(card),str(out),str(history)],check=True)
        merged=out.read_bytes().lower()
        assert b"[magazines]" not in merged and b"[files]" in merged and b"[gba]" in merged
        if payload==stale:assert b"[customtest]" in merged and b"name = keep me" in merged
        if b is not None:assert digest(card)==b
    print("PASS no-card, stale customized card, retired-only card and malformed card; custom system and data preserved")
