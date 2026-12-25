#!/usr/bin/env python3
"""Synthetic GBA ROM: writes actual Mode 3 LCD and a separately rendered 320x240
framebuffer packet through real ARM instructions and DMA3. No game data.
"""
import os, pathlib, struct, subprocess, sys,tempfile,runpy
r=runpy.run_path(str(pathlib.Path(__file__).with_name('test-fb3d-core.py')))
W,H=320,240;NX,NY,NW,NH=40,40,240,160
def make(path,publish,bad=False,mismatch=False):
    image=bytearray(0x40000)
    struct.pack_into('<I',image,0,0xea00002e) # branch to 0xC0
    image[0xa0:0xac]=b'MIKEA3DFIX  '
    image[0xac:0xb0]=b'MF3E';image[0xb2]=0x96
    image[0xbd]=(-sum(image[0xa0:0xbd])-0x19)&255
    code=[];lits=[]
    def ldr(reg,value):
        lits.append((len(code),value));code.append(0xe59f0000|(reg<<12))
    def wr32(a,v):
        ldr(0,a);ldr(1,v);code.append(0xe5801000)
    def wr16(a,v):
        ldr(0,a);ldr(1,v);code.append(0xe1c010b0)
    def dma(a,b,n):
        assert n%4==0 and 0<n//4<65536
        wr32(0x040000d4,a);wr32(0x040000d8,b);wr32(0x040000dc,0x84000000|n//4)
    native=b''.join(struct.pack('<H',(0,0x1f,0x3e0,0x7c00)[r['ray'](NX+x,NY+y)]) for y in range(NH) for x in range(NW))
    image[0x1000:0x1000+len(native)]=native
    dma(0x08001000,0x06000000,len(native))
    if publish:
        h=bytearray(r['header'](bad));struct.pack_into('<4H',h,32,NX,NY,NW,NH)
        packet=bytearray(r['packed'])
        if mismatch:packet[(NY*W+NX)//2]^=1 # one protected pixel mismatch
        pal=b''.join(struct.pack('<H',c) for c in [0,0xf800,0x07c0,0x001f]+[0]*12)
        source=0x15000
        image[source:source+len(packet)]=packet
        image[source+len(packet):source+len(packet)+len(pal)]=pal
        image[source+len(packet)+len(pal):source+len(packet)+len(pal)+len(h)]=h
        dma(0x08000000+source,0x02001000,len(packet))
        dma(0x08000000+source+len(packet),0x02000200,len(pal))
        dma(0x08000000+source+len(packet)+len(pal),0x0203ffc0,len(h))
    wr32(0x04000020,0x100);wr32(0x04000024,0x01000000)
    wr32(0x04000028,0);wr32(0x0400002c,0);wr16(0x04000000,0x0403)
    code.append(0xeafffffe) # branch forever
    for at,val in lits:
        off=4*(len(code)-at)-8
        assert 0<=off<4096
        code[at]|=off;code.append(val)
    assert 0xc0+4*len(code)<0x1000
    struct.pack_into('<'+'I'*len(code),image,0xc0,*code)
    path.write_bytes(image)
if __name__=='__main__':
    with tempfile.TemporaryDirectory() as d:
        root=pathlib.Path(d)
        for name,pub,bad,mismatch,expected in [('good',True,False,False,38400),('missing',False,False,False,0),('incomplete',True,True,False,0),('mismatch',True,False,True,0)]:
            f=root/(name+'.gba');make(f,pub,bad,mismatch)
            subprocess.run([*sys.argv[1:],'--fb3d-selftest',str(f),str(expected)],check=True)
        print('PASS: actual GBA ARM/DMA Mode3, complete scene, unmodified center, incomplete/mismatched packets fail closed')
