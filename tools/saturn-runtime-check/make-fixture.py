"""Original synthetic Saturn reset ROM and blank data disc (no retail ROM bytes)."""
from pathlib import Path
import struct,sys
d=Path(sys.argv[1]);d.mkdir(parents=True,exist_ok=True)
bios=bytearray(512*1024)
def word(a,v):struct.pack_into('>H',bios,a,v)
def long(a,v):struct.pack_into('>I',bios,a,v)
long(0,0x100);long(4,0x06004000)
for a in range(8,0x100,4):long(a,0x3f0)
word(0x3f0,0xaffe);word(0x3f2,0x0009)
pc=0x100;pool=0x300
def emit(v):
 global pc
 word(pc,v);pc+=2
def movl(r,v):
 global pool
 disp=(pool-((pc+4)&~3))//4
 assert 0<=disp<256
 emit(0xd000 | r<<8 | disp);long(pool,v);pool+=4
def writew(addr,val):
 movl(1,addr);movl(0,val);emit(0x2101)
for mode,color in [(0x8000,0x001f),(0x8001,0x03e0),(0x8012,0x7c00),(0x80c3,0x03ff),(0x8010,0x7fff)]:
 writew(0x05e00000,color);writew(0x05f80000,mode)
 movl(2,1000000);emit(0x4210);emit(0x8bfd)
emit(0xaffe);emit(0x0009)
assert pc<0x300 and pool<0x3f0
(d/'saturn_bios.bin').write_bytes(bios)
iso=bytearray(2048*32);iso[:16]=b'SEGA SEGASATURN ';iso[16:32]=b'MIKEOS TEST     ';iso[32:42]=b'FIXTURE001';iso[48:56]=b'20261225';iso[64:80]=b'JUE             ';iso[96:112]=b'MIKEOS FIXTURE  '
(d/'fixture.iso').write_bytes(iso)
