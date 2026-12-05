#!/usr/bin/env python3
"""DKC native tile reconstruction / correspondence. Requires numpy and Pillow.
Read the user's original SNES Rev2 ROM and a native AZDKC001 capture.
No ROM content or extracted graphics shipped. This is an offline research tool."""
import argparse, collections, pathlib, struct, zlib, zipfile
import numpy as np
from PIL import Image, ImageDraw
def rom(path):
    p=pathlib.Path(path)
    if p.suffix.lower()==".zip":
        with zipfile.ZipFile(p) as z:
            names=[n for n in z.namelist() if n.lower().endswith((".sfc",".smc"))]
            if len(names)!=1: raise ValueError("Expected one SNES ROM")
            return z.read(names[0])
    return p.read_bytes()
def snes_chr(d):
    p=128;out=bytearray()
    while p<len(d):
        op=d[p];p+=1
        if not op:return bytes(out),p
        mode,n=op>>6,op&63
        if mode==0:
            if p+n>len(d):raise ValueError("truncated CHR")
            out+=d[p:p+n];p+=n
        elif mode==1:
            out+=bytes([d[p]])*n;p+=1
        elif mode==2:
            q=int.from_bytes(d[p:p+2],"little");p+=2
            for i in range(n):out.append(out[q+i])
        else:out+=d[2*n:2*n+2]
        if len(out)>65536:raise ValueError("invalid CHR")
    raise ValueError("missing CHR terminator")
def snes_tiles(d):
    t=np.frombuffer(d,dtype="u1").reshape(-1,32)
    a=np.zeros((len(t),8,8),np.uint8)
    for y in range(8):
        for bit,j in enumerate((2*y,2*y+1,16+2*y,17+2*y)):
            a[:,y,:]|=((t[:,j,None]>>np.arange(7,-1,-1,dtype=np.uint8))&1)<<bit
    return a
def rgb555(a):
    a=np.asarray(a,dtype=np.uint16)
    return np.stack(((a&31)*255//31,((a>>5)&31)*255//31,((a>>10)&31)*255//31),axis=-1).astype("u1")
def orient(t,f):return t[::-1 if f&2 else 1,::-1 if f&1 else 1]
def canonical(t):
    seen={};return bytes(seen.setdefault(int(x),len(seen)) for x in t.ravel())
def tile_sheet(out,imgs,labels,cols=16,sz=32):
    rows=(len(imgs)+cols-1)//cols
    canvas=Image.new("RGB",(cols*(sz+6),max(1,rows)*(sz+18)),(28,30,36))
    draw=ImageDraw.Draw(canvas)
    for i,t in enumerate(imgs):
        x=(i%cols)*(sz+6);y=(i//cols)*(sz+18)
        canvas.paste(Image.fromarray(t).resize((sz,sz),Image.Resampling.NEAREST),(x,y))
        draw.text((x,y+sz+1),labels[i],fill="white")
    canvas.save(out)
def main():
    p=argparse.ArgumentParser();p.add_argument("snes");p.add_argument("capture",nargs="?");p.add_argument("--out",default="dkc-reference");a=p.parse_args()
    o=pathlib.Path(a.out);o.mkdir(parents=True,exist_ok=True)
    s=rom(a.snes)
    if zlib.crc32(s)!=0x762af827:raise ValueError("SNES Rev2 CRC mismatch")
    chr,used=snes_chr(s[0x158fc0:0x15e6d1])
    assert len(chr)==27968 and used==0x15e6d1-0x158fc0
    st=snes_tiles(chr);sp=rgb555(np.frombuffer(s[0x39a1dc:0x39a2dc],"<u2")).reshape(8,16,3)
    maps=np.frombuffer(s[0x19a3c0:0x19ed00],"<u2").reshape(-1,4,4)
    assert np.all((maps&1023)<len(st))
    meta=[]
    for m in maps:
        img=np.zeros((32,32,3),np.uint8)
        for y in range(4):
            for x in range(4):
                v=int(m[y,x]);t=orient(st[v&1023],v>>14);color=sp[(v>>10)&7][t].copy()
                color[t==0]=(22,24,30)
                img[y*8:y*8+8,x*8:x*8+8]=color
        meta.append(img)
    tile_sheet(o/"snes-jungle-metatiles.png",meta,[f"{i:03X}" for i in range(len(meta))],sz=64)
    print(f"SNES: {len(st)} CHR tiles, {len(meta)} metatiles")
    if not a.capture:return
    raw=pathlib.Path(a.capture).read_bytes()
    if len(raw)!=16+0x400+0x18000+0x400+0x400+0x40000+0x8000 or raw[:8]!=b"AZDKC001":raise ValueError("Invalid capture")
    crc,frame=struct.unpack_from("<II",raw,8)
    if crc!=0x12f7a968:raise ValueError("GBA revision mismatch")
    io=np.frombuffer(raw[16:16+0x400],"<u2")
    v=np.frombuffer(raw[16+0x400:16+0x400+0x18000],"u1")
    gp=rgb555(np.frombuffer(raw[16+0x400+0x18000:16+0x400+0x18000+0x400],"<u2"))
    lookup=collections.defaultdict(list)
    for i,t in enumerate(st):
        if len(np.unique(t))<5 or np.count_nonzero(t==0)>48:continue
        for f in range(4):lookup[canonical(orient(t,f))].append((i,f))
    report=["layer,map_x,map_y,gba_tile,gba_palette,snes_tile,snes_flip"]
    mode=int(io[0])&7
    for bg in range(4):
        if not int(io[0])&(1<<(8+bg)):continue
        if mode>1 or (mode==1 and bg>=2):continue # text BG only
        cnt=int(io[4+bg]);base=((cnt>>2)&3)*0x4000;screen=((cnt>>8)&31)*0x800
        eight=bool(cnt&128);size=cnt>>14;w=64 if size&1 else 32;h=64 if size&2 else 32
        scene=np.zeros((h*8,w*8,3),np.uint8)
        matches=0
        for y in range(h):
            for x in range(w):
                page=(x//32)+(y//32)*(w//32)
                addr=screen+page*0x800+2*((y&31)*32+(x&31))
                if addr+2>0x10000:continue
                entry=int(v[addr])|int(v[addr+1])<<8
                idx=entry&1023;bank=entry>>12;at=base+idx*(64 if eight else 32)
                if at+(64 if eight else 32)>0x10000:continue
                if eight:t=v[at:at+64].reshape(8,8)
                else:
                    b=v[at:at+32];t=np.empty(64,np.uint8);t[::2]=b&15;t[1::2]=b>>4;t=t.reshape(8,8)
                t=orient(t,(entry>>10)&3);color=gp[t if eight else bank*16+t].copy()
                color[t==0]=(22,24,30);scene[y*8:y*8+8,x*8:x*8+8]=color
                candidates=lookup.get(canonical(t),())
                if len(candidates)==1:
                    si,f=candidates[0];matches+=1
                    report.append(f"{bg},{x},{y},{idx},{bank},{si},{f}")
        Image.fromarray(scene).save(o/f"gba-frame{frame}-bg{bg}.png")
        print(f"BG{bg}: {w}x{h} tiles, {matches} unique exact palette-index-independent matches")
    (o/"matches.csv").write_text("\n".join(report)+"\n")
    print("Unmatched tiles are not replaced. Match counts are tilemap occurrences, not unique assets.")
if __name__=="__main__":main()
