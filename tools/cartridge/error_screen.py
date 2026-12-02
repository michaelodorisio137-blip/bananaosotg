#!/usr/bin/env python3
"""Best-effort full-screen readable error, even when SDL message boxes lack a KMS backend."""
import ctypes as C, os, sys, tempfile, textwrap
from PIL import Image, ImageDraw, ImageFont
os.environ.setdefault("SDL_VIDEODRIVER","kmsdrm")
s=C.CDLL("libSDL2-2.0.so.0")
P=C.c_void_p; I=C.c_int; U=C.c_uint32
def fn(n,ret,args):
    f=getattr(s,n);f.restype=ret;f.argtypes=args;return f
init=fn("SDL_Init",I,[U]);quit=fn("SDL_Quit",None,[])
window=fn("SDL_CreateWindow",P,[C.c_char_p,I,I,I,I,U])
render=fn("SDL_CreateRenderer",P,[P,I,U])
rw=fn("SDL_RWFromFile",P,[C.c_char_p,C.c_char_p])
bmp=fn("SDL_LoadBMP_RW",P,[P,I])
tex=fn("SDL_CreateTextureFromSurface",P,[P,P])
free=fn("SDL_FreeSurface",None,[P])
copy=fn("SDL_RenderCopy",I,[P,P,P,P]);present=fn("SDL_RenderPresent",None,[P])
poll=fn("SDL_PollEvent",I,[P]);delay=fn("SDL_Delay",None,[U])
num=fn("SDL_GetNumVideoDisplays",I,[]);name=fn("SDL_GetDisplayName",C.c_char_p,[I])
if init(0x20|0x2000):raise RuntimeError("SDL display unavailable")
try:
    im=Image.new("RGB",(640,480),(15,32,65));d=ImageDraw.Draw(im)
    font=ImageFont.load_default(size=22)
    d.text((25,25),"AZEEZ OS DS / CARTRIDGE",font=ImageFont.load_default(size=27),fill="#ffffff")
    d.rectangle((20,76,620,375),fill="#162640",outline="#e2b34b",width=3)
    for k,line in enumerate(textwrap.wrap(sys.argv[1],42)[:9]):
        d.text((36,94+k*28),line,font=font,fill="white")
    d.text((30,390),"Log: /data/banana/launch-logs/cartridge.log",font=ImageFont.load_default(size=18),fill="white")
    d.text((30,428),"Press a button or wait to return.",font=font,fill="#b4d5ff")
    display=0
    for k in range(max(0,num())):
        if b"DSI-2" in (name(k) or b""):display=k;break
    pos=0x2fff0000|display
    w=window(b"Cartridge",pos,pos,640,480,1)
    if not w:raise RuntimeError("SDL window unavailable")
    r=render(w,-1,2) or render(w,-1,1)
    if not r:raise RuntimeError("SDL renderer unavailable")
    with tempfile.NamedTemporaryFile(suffix=".bmp") as f:
        im.save(f.name);sur=bmp(rw(os.fsencode(f.name),b"rb"),1)
        if not sur:raise RuntimeError("SDL BMP load failed")
        t=tex(r,sur);free(sur)
        if not t:raise RuntimeError("SDL texture failed")
        copy(r,t,None,None);present(r)
    event=C.create_string_buffer(128)
    for tick in range(150):
        while poll(event):
            typ=U.from_buffer(event).value
            if tick>5 and typ in (0x100,0x300,0x603,0x651,0x700):sys.exit(0)
        delay(100)
finally:quit()
