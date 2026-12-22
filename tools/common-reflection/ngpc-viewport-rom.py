from pathlib import Path
import struct
p=bytearray(64*1024);p[:28]=b'COPYRIGHT BY SNK CORPORATION';struct.pack_into('<I',p,0x1c,0x200040);p[0x23]=0x10;p[0x24:0x30]=b'VIEWPORTTEST'
c=bytearray()
def wr(a,v): c.extend(bytes([0xf1,a&255,a>>8,0,v]))
def ww(a,v): c.extend(bytes([0xf1,a&255,a>>8,2,v&255,v>>8]))
wr(0x87e2,0);wr(0x8002,0);wr(0x8003,0);wr(0x8004,160);wr(0x8005,152)
ww(0x83e0,0);ww(0x8282,0x0fff);ww(0x8302,0x0fff)
for a in range(0xa000,0xa010,2):ww(a,0x4444)
addr=0x200040+len(c);c.extend(bytes([0x1b,addr&255,(addr>>8)&255,(addr>>16)&255]))
p[0x40:0x40+len(c)]=c
Path('/tmp/test.ngc').write_bytes(p)
