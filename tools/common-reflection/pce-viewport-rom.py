from pathlib import Path
p=bytearray([0xea]*8192);c=bytearray.fromhex('78 d4 a9 ff 53 01 a9 f8 53 02 a2 ff 9a')
def wr(a,v): c.extend(bytes([0xa9,v,0x8d,a&255,a>>8]))
def reg(i,v):wr(0,i);wr(2,v&255);wr(3,v>>8)
# Standard 5 MHz, 256-dot native mode; configure VDC and VCE palette.
wr(0x400,0)
reg(5,0);reg(9,0);reg(10,0x0202);reg(11,0x031f);reg(12,0x0f02);reg(13,0x00df);reg(14,3)
wr(0x402,0);wr(0x403,0);wr(0x404,0);wr(0x405,0);wr(0x404,0xff);wr(0x405,1)
# Tile map 32x32 points at tile index 0x100, located VRAM 0x1000.
reg(0,0);wr(0,2);c.extend(bytes.fromhex('a0 04 a2 00'))
loop=len(c);wr(2,0);wr(3,1);c.append(0xca);c.extend(bytes([0xd0,(loop-len(c)-2)&255]));c.append(0x88);c.extend(bytes([0xd0,(loop-len(c)-2)&255]))
reg(0,0x1000);wr(0,2)
for i in range(16):wr(2,0xaa if i<8 else 0);wr(3,0)
reg(5,0x0080);c.extend(bytes.fromhex('80 fe'))
p[:len(c)]=c;p[-2:]=bytes([0,0xe0])
Path('/tmp/test.pce').write_bytes(p)
