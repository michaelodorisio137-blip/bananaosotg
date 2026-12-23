#!/usr/bin/env python3
"""Generate original Michael64 launcher NDD, no firmware/game source data.
Logical retail type-6 NDD; the disk's custom doorbell is Michael64-only.
"""
from pathlib import Path
import argparse, struct, hashlib
SIZE=0x3dec800
BLOCK=232*85
TRACKS=(158,158,149,149,149,149,149,114)
ENTRY=0x80000400
def create():
    disk=bytearray(b'\xff')*SIZE
    disk[:24*BLOCK]=b'\0'*(24*BLOCK)
    system=bytearray(232)
    # Replicate formatting type in the disk-type byte (retail format 0x10
    # plus type 6). The original IPL rejects type-only 0x06 metadata.
    struct.pack_into('>IBB H',system,0,0x2263ee56,0x10,0x16,1)
    for i in range(16):
        system[8+i]=(i+1)*12
        n=TRACKS[i%8]
        system[0x20+12*i:0x20+12*(i+1)]=bytes(range(n-12,n))
    struct.pack_into('>II',system,0x18,0xffffffff,ENTRY)
    struct.pack_into('>HHHH',system,0xe0,4316-24-1,0xffff,0xffff,0xffff)
    for lba in (0,1,4,5,8,9):
        disk[lba*BLOCK:(lba+1)*BLOCK]=system*85
    ident=bytearray(232);ident[:4]=b'M64B'
    ident[0x18:0x1a]=b'M6'
    for lba in (14,15):disk[lba*BLOCK:(lba+1)*BLOCK]=ident*85
    # Original guest code: request controlled virtual cartridge insertion.
    # No copied IPL3, commercial assets, or title-specific instructions.
    program=(0x3c08a5ff,0x3c094d36,0x35293442,0xad090000,0x1000ffff,0)
    struct.pack_into('>6I',disk,24*BLOCK,*program)
    assert len(disk)==SIZE
    return disk
def main():
    parser=argparse.ArgumentParser();parser.add_argument('output',type=Path);a=parser.parse_args()
    data=create();a.output.write_bytes(data)
    print(f'{a.output}: {len(data)} bytes; SHA256 {hashlib.sha256(data).hexdigest()}')
if __name__=='__main__':main()
