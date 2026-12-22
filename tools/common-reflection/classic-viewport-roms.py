from pathlib import Path
import struct
prg=bytearray([0xea]*32768)
c=bytearray.fromhex('78 a9 80 8d 00 21 a9 00 8d 05 21 8d 07 21 a9 01 8d 0b 21 a9 00 8d 21 21 8d 22 21 8d 22 21 a9 ff 8d 22 21 a9 7f 8d 22 21 a9 80 8d 15 21 a9 00 8d 16 21 a9 10 8d 17 21')
for _ in range(8): c+=bytes.fromhex('a9 aa 8d 18 21 a9 00 8d 19 21')
c+=bytes.fromhex('a9 01 8d 2c 21 a9 0f 8d 00 21 80 fe')
prg[:len(c)]=c
prg[0x7fc0:0x7fd5]=b'VIEWPORT TILE TEST'.ljust(21,b' ')
prg[0x7fd5:0x7fdb]=bytes([0x20,0,5,0,1,0])
prg[0x7ffc:0x7ffe]=bytes([0,0x80]);prg[0x7fdc:0x7fe0]=b'\x00\x00\xff\xff'
Path('/tmp/stripes.sfc').write_bytes(prg)
md=bytearray(0x10000)
be32=lambda n:struct.pack('>I',n)
be16=lambda n:struct.pack('>H',n)
md[:8]=be32(0xfff000)+be32(0x200);md[0x100:0x110]=b'SEGA MEGA DRIVE '
md[0x120:0x150]=b'REAL PIXEL VIEWPORT TEST'.ljust(48,b' ');md[0x150:0x180]=b'REAL PIXEL VIEWPORT TEST'.ljust(48,b' ')
md[0x180:0x18e]=b'GM 00000000-00';md[0x190:0x1a0]=b'J'.ljust(16,b' ');md[0x1a0:0x1a8]=be32(0)+be32(len(md)-1);md[0x1a8:0x1b0]=be32(0xff0000)+be32(0xffffff);md[0x1f0:0x200]=b'U'.ljust(16,b' ')
code=bytearray()
def movw(n,a): code.extend(be16(0x33fc)+be16(n)+be32(a))
def movl(n,a): code.extend(be16(0x23fc)+be32(n)+be32(a))
ctl=0xc00004;data=0xc00000
for reg in [0x8004,0x8104,0x8230,0x8407,0x8570,0x8700,0x8c00,0x8f02,0x9000]:movw(reg,ctl)
movl(0xc0000000,ctl);movw(0,data);movw(0x0eee,data);movl(0x40000000,ctl)
for _ in range(8):movl(0x10101010,data)
movw(0x8144,ctl);code.extend(be16(0x60fe));md[0x200:0x200+len(code)]=code
Path('/tmp/stripes.md').write_bytes(md)
