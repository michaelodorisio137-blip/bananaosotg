from pathlib import Path
import struct
# PS-X EXE homebrew GPU command fixture, zero copyrighted bytes, HLE BIOS.
ps=bytearray(4096);ps[:8]=b'PS-X EXE'
struct.pack_into('<IIIIIIII',ps,0x10,0x80010000,0,0x80010000,2048,0,0,0x801fff00,0)
m=[]
def emit(word):m.append(word)
def li(reg,val):
    emit(0x3c000000|(reg<<16)|(val>>16));emit(0x34000000|(reg<<21)|(reg<<16)|(val&65535))
def wr(reg,val):
    li(9,val);emit(0xad090000|reg)
li(8,0x1f801810)
# GP1 reset, 256x240 mode, VRAM display origin (32,0), display on.
for val in [0,0x08000000,0x05000020,0x03000000]:wr(4,val)
# Drawing rectangle covers 320x240; fill all green; native center red.
for val in [0xe3000000,0xe403bd3f,0x0200ff00,0,0x00f00140,0x020000ff,32,0x00f00100]:wr(0,val)
emit(0x08000000|(((0x80010000+len(m)*4)>>2)&0x03ffffff));emit(0)
for i,w in enumerate(m):struct.pack_into('<I',ps,2048+i*4,w)
Path('/tmp/test.exe').write_bytes(ps)
