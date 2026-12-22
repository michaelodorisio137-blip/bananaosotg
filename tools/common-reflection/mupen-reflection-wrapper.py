#!/usr/bin/env python3
"""Admit only the already-installed Mupen RA core to the existing GLES producer.
Preserve previous NES and future approved pairs, argv and stock fallback.
"""
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_text()
old='nes:/usr/lib/libretro/banananes_libretro.so|'
new=old+'n64:/usr/lib/libretro/mupen64plus_next_libretro.so|'
assert s.count(old)==1 and new not in s
p.write_text(s.replace(old,new,1))
