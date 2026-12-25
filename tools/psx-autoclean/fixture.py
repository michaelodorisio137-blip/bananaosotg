from pathlib import Path
import struct,sys
out=Path(sys.argv[1]);out.mkdir(exist_ok=True)
def rom(name,w,h,wide=True,texture=None):
    high=h>256
    tw=320 if w<=320 else 640
    th=480 if high else h if h>240 else 240
    if not wide:tw=w;th=h
    sx=(tw-w)//2;sy=(th-h)//2
    # GP0 fill needs X aligned to 16; our widths and origins satisfy it
    ps=bytearray(6144);ps[:8]=b'PS-X EXE'
    struct.pack_into('<IIIIIIII',ps,0x10,0x80010000,0,0x80010000,4096,0,0,0x801fff00,0)
    m=[]
    def emit(word):m.append(word)
    def li(reg,val):
        emit(0x3c000000|(reg<<16)|(val>>16));emit(0x34000000|(reg<<21)|(reg<<16)|(val&65535))
    def wr(reg,val):
        li(9,val);emit(0xad090000|reg)
    def xyz(x,y):return (y<<16)|x
    li(8,0x1f801810)
    mode={256:0,320:1,368:0x40,512:2,640:3}[w]|(0x24 if high else 0)|(8 if h==256 else 0)
    div={256:10,320:8,368:7,512:5,640:4}[w]
    x1=656 if h==256 else 608;x2=x1+w*div
    y1=39 if h==256 else 16;y2=y1+h//(2 if high else 1)
    for val in [0,0x08000000|mode,0x06000000|(x2<<12)|x1,0x07000000|(y2<<10)|y1,0x05000000|(sy<<10)|sx,0x03000000]:wr(4,val)
    for val in [0xe3000000,0xe4000000|((th-1)<<10)|(tw-1)]:wr(0,val)
    for val in [0x0200ff00,0,xyz(tw,th),0x020000ff,xyz(sx,sy),xyz(w,h)]:wr(0,val)
    # exact region-dependent marker in the true display. Rectangle (not GP0 fill) preserves any x.
    for val in [0x60ff0000,xyz(sx+16,sy+8),xyz(16,8),
                0x6000ffff,xyz(sx+32,sy+40),xyz(8,16)]:wr(0,val)
    if texture is not None:
        # Upload genuine 16x16 15bpp texture into x640,y256 (separate from display).
        # 4- and 8-bit modes use a small CLUT at x896,y64.
        tx=640;ty=256
        txw={4:4,8:8,16:16}[texture]
        tex=[]
        for y in range(16):
            for x in range(txw):
                if texture==16: tex.append([31,992,31744,0x4210][(x^y)&3])
                elif texture==8: tex.append(((2*x+y)%3+1)|(((2*x+1+y)%3+1)<<8))
                else:tex.append(sum((((4*x+k+y)%3)+1)<<(4*k) for k in range(4)))
        for val in [0xa0000000,xyz(tx,ty),xyz(txw,16)]:wr(0,val)
        for k in range(0,len(tex),2):wr(0,tex[k]|(tex[k+1]<<16))
        clut=0
        if texture!=16:
            clut=(64<<6)|(896//16)
            for val in [0xa0000000,xyz(896,64),xyz(16,1),0x001f0000,0x7c0003e0,0,0,0,0,0,0]:wr(0,val)
        # Draw textured polygon many times without modifying texture data, one noninteger affine sample per pixel.
        texpage=((ty//256)<<4)|(tx//64)|({4:0,8:1,16:2}[texture]<<7)
        # raw textured triangle
        here=0x80010000+len(m)*4
        for val in [0x25000000,xyz(40,40),clut<<16,xyz(152,40),(texpage<<16)|15,xyz(40,152),15<<8]:wr(0,val)
        # same texture rendered via native sprite command; must remain point-filtered.
        for val in [0xe1000000|texpage,0x65000000,xyz(200,40),clut<<16,xyz(16,16)]:wr(0,val)
        # Wait ~10000 instructions then repeat, avoids drawing thousands of triangles per VI.
        li(10,10000)
        loop=len(m)
        emit(0x254affff) # addiu t2,t2,-1
        emit(0x1540fffe) # bne t2,zero,-2
        emit(0)
    else:here=0x80010000+len(m)*4
    emit(0x08000000|((here>>2)&0x03ffffff));emit(0)
    assert len(m)*4<=4096,(name,len(m))
    for i,v in enumerate(m):struct.pack_into('<I',ps,2048+i*4,v)
    (out/(name+'.exe')).write_bytes(ps)
for w,h in [(256,240),(320,240),(368,240),(512,240),(640,240),(320,480),(512,480),(640,480),(320,256),(512,256)]:
    for wide in (False,True):rom(f'mode-{w}-{h}-{int(wide)}',w,h,wide)
for tex in (4,8,16):rom(f'texture-{tex}',320,240,True,tex)
