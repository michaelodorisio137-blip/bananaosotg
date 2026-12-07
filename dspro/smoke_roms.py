#!/usr/bin/env python3
"""Original minimal ARM loops, not commercial ROMs."""
from pathlib import Path
import struct
p=Path("smoke");p.mkdir(exist_ok=True)
gba=bytearray(0x1000)
struct.pack_into("<I",gba,0,0xeafffffe) # branch to self
(p/"loop.gba").write_bytes(gba)
nds=bytearray(0x6000)
nds[:12]=b"DSPRO SMOKE "
nds[12:16]=b"DSPR"
struct.pack_into("<IIII",nds,0x20,0x4000,0x02000000,0x02000000,4)
struct.pack_into("<IIII",nds,0x30,0x5000,0x03800000,0x03800000,4)
struct.pack_into("<I",nds,0x4000,0xeafffffe)
struct.pack_into("<I",nds,0x5000,0xeafffffe)
(p/"loop.nds").write_bytes(nds)
