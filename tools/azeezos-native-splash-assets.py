#!/usr/bin/env python3
"""Rasterize original SVG and its original clipped tile layer; never alter source."""
from pathlib import Path
import sys, subprocess, tempfile, shutil
import xml.etree.ElementTree as E
svg=Path(__file__).resolve().parent.parent/"assets/dungeon_o_badge_preview.svg"
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
ns="{http://www.w3.org/2000/svg}"
E.register_namespace("",ns[1:-1])
original=E.parse(svg)
root=original.getroot()
badge=root.find(ns+"svg")
tiles=next(g for g in badge.findall(ns+"g") if g.get("clip-path")=="url(#badge)")
for e in list(root):
    if e is not badge:root.remove(e)
for e in list(badge):
    if e is not tiles and e.tag!=ns+"defs":badge.remove(e)
for e in list(tiles):
    if e.tag!=ns+"rect":tiles.remove(e)
assert len(tiles)>100
def render(src,dst):
    if shutil.which("rsvg-convert"):
        subprocess.run(["rsvg-convert","-o",str(dst),str(src)],check=True)
    else:
        import cairosvg
        cairosvg.svg2png(url=str(src),write_to=str(dst))
with tempfile.TemporaryDirectory() as d:
    layer=Path(d)/"tiles.svg"
    original.write(layer,encoding="utf-8",xml_declaration=True)
    render(svg,out/"dungeon-o-final.png")
    render(layer,out/"dungeon-o-tiles.png")
for p in out.glob("dungeon-o-*.png"):
    assert p.read_bytes()[16:24]==bytes.fromhex("00000280000001e0"),p
print("Native 640x480 canonical logo and clipped tile layer generated.")
