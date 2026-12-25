#!/usr/bin/env python3
"""Actual libretro renderer fixtures, original synthetic hardware programs only."""
import ctypes as C, os, pathlib, struct, sys, subprocess, tempfile, hashlib
P=pathlib.Path(__file__).resolve().parent
class Info(C.Structure):
    _fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
class Variable(C.Structure):
    _fields_=[('key',C.c_char_p),('value',C.c_char_p)]
def run_core(so,rom,out):
    core=C.CDLL(so); core.retro_load_game.argtypes=[C.POINTER(Info)]; core.retro_load_game.restype=C.c_bool
    root=str(pathlib.Path(rom).parent).encode()
    opts={b'genesis_plus_gx_wide_'+k:v for k,v in {b'system_hw':b'auto',b'cart_size':b'512k',b'add_on':b'auto',b'h40_extra_columns':b'0',b'aspect_ratio':b'4:3'}.items()}
    last=None; audio=hashlib.sha256(); frames=0
    @C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p)
    def env(cmd,data):
        if cmd in (9,31): C.cast(data,C.POINTER(C.c_char_p))[0]=root;return True
        if cmd==10: return C.cast(data,C.POINTER(C.c_uint))[0]==2
        if cmd==15:
            v=C.cast(data,C.POINTER(Variable)).contents;v.value=opts.get(v.key);return bool(v.value)
        if cmd==17: C.cast(data,C.POINTER(C.c_bool))[0]=False;return True
        if cmd==52: C.cast(data,C.POINTER(C.c_uint))[0]=2;return True
        if cmd in (32,37):return True
        return False
    @C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
    def video(ptr,w,h,pitch):
        nonlocal last,frames
        frames+=1
        if ptr:
            last=(w,h,b''.join(C.string_at(ptr+y*pitch,w*2) for y in range(h)))
    @C.CFUNCTYPE(C.c_size_t,C.POINTER(C.c_int16),C.c_size_t)
    def aud(ptr,frames):
        audio.update(C.string_at(ptr,4*frames));return frames
    @C.CFUNCTYPE(None)
    def poll():pass
    @C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
    def inp(*args):return 0
    core.retro_set_environment(env);core.retro_set_video_refresh(video);core.retro_set_audio_sample_batch(aud);core.retro_set_input_poll(poll);core.retro_set_input_state(inp)
    core.retro_init()
    data=pathlib.Path(rom).read_bytes()
    raw=C.create_string_buffer(data)
    assert core.retro_load_game(C.byref(Info(rom.encode(),C.cast(raw,C.c_void_p),len(data),None)))
    for i in range(60):core.retro_run()
    assert frames>=59 and last
    w,h,pix=last
    pathlib.Path(out).write_bytes(struct.pack('<II',w,h)+audio.digest()+pix)
    core.retro_unload_game();core.retro_deinit()
def make_md(path,hp,hf,vert,scroll,vs=0,h40=0):
    image=bytearray(0x20000)
    struct.pack_into('>II',image,0,0xfffe00,0x200)
    image[0x100:0x110]=b'SEGA MEGA DRIVE '
    image[0x120:0x130]=b'MIKEOS WINDOW   '
    image[0x150:0x160]=b'MIKEOS WINDOW   '
    image[0x180:0x182]=b'GM';struct.pack_into('>II',image,0x1a0,0,len(image)-1)
    image[0x1f0:0x1f1]=b'U'
    code=bytearray()
    def w(v,a=0xc00000):code.extend(struct.pack('>HHI',0x33fc,v,a))
    def l(v,a=0xc00004):code.extend(struct.pack('>HII',0x23fc,v,a))
    def r(n,v):w(0x8000|n<<8|v,0xc00004)
    def vram(a):l(0x40000000 | ((a&0x3fff)<<16) | ((a>>14)&3))
    def fill(a,num,wv):vram(a); [w(wv(i)) for i in range(num)]
    r(0,4);r(1,4);r(2,0x30);r(3,0x28);r(4,7);r(5,0x68);r(7,0)
    r(10,0xff);r(11,vs);r(12,h40);r(13,0x3c);r(15,2);r(16,1);r(17,hp|(hf<<7));r(18,vert)
    l(0xc0000000);[w(c) for c in (0,0xe,0xe0,0xe00,0xee,0xeee)]
    for i in range(1,6):fill(i*32,16,lambda _:i*0x1111)
    fill(0xc000,64*28,lambda i:1+((i//2)%2))
    fill(0xe000,64*28,lambda i:3)
    fill(0xa000,(64 if h40 else 32)*28,lambda i:4+((i//2)%2))
    fill(0xf000,2,lambda i:scroll)
    r(1,0x44);code+=bytes.fromhex('60fe')
    image[0x200:0x200+len(code)]=code
    path.write_bytes(image)
def make_s8(path,locked,gg):
    rom=bytearray(0x8000);code=bytearray((0xf3,)) # DI
    def out(port,value):code.extend((0x3e,value,0xd3,port))
    def r(n,v):out(0xbf,v);out(0xbf,0x80|n)
    def vram(a):
        out(0xbf,a&255);out(0xbf,0x40|(a>>8))
    r(0,4|locked);r(1,0);r(2,0x0e);r(5,0x7e);r(7,0);r(8,7);r(9,3)
    out(0xbf,0);out(0xbf,0xc0)
    if gg:
        for v in (0,0,15,0,0xf0,0,0,15):out(0xbe,v)
    else:
        for v in (0,3,12,48):out(0xbe,v)
    vram(32)
    for i in range(8):
        for v in (255,0,0,0):out(0xbe,v)
    for i in range(8):
        for v in (0,255,0,0):out(0xbe,v)
    vram(0x3800)
    for i in range(32*28):
        out(0xbe,1+((i//4)&1));out(0xbe,0)
    r(1,0x40);code+=bytes((0x18,0xfe))
    rom[:len(code)]=code
    rom[0x7ff0:0x7ff8]=b'TMR SEGA';rom[0x7fff]=(0x60 if gg else 0x40)|0x0c
    path.write_bytes(rom)
def make_snes(path,window,math,dc=False):
    image=bytearray([0xff])*0x8000
    code=bytearray((0x78,))
    def w(a,v):code.extend((0xa9,v,0x8d,a&255,a>>8))
    def vram(a,data):
        w(0x2115,0x80);w(0x2116,a&255);w(0x2117,a>>8)
        for i in range(0,len(data),2):w(0x2118,data[i]);w(0x2119,data[i+1])
    w(0x2100,0x80)
    w(0x2105,3 if dc else 0);w(0x2107,0x04);w(0x2108,0x08);w(0x210b,0x30)
    # Palette 0 backdrop blue, first main tile red, second BG palette green.
    for index,c in [(0,0x7c00),(1,0x001f),(33,0x03e0)]:
        w(0x2121,index);w(0x2122,c&255);w(0x2122,c>>8)
    # Make actual tile pattern at BG1 NameBase=0, BG2 NameBase=0x3000 words.
    vram(0,bytes([255,0])* (32 if dc else 8))
    vram(0x3000,bytes([255,0])*8)
    # Entire map tile 0. Default map memory already zero, explicitly first rows.
    # clip BG1 inside/outside: game sets window intent, not inferred from color.
    w(0x2123,2 if window else 0);w(0x2126,0);w(0x2127,31);w(0x212e,1 if window else 0)
    w(0x212c,3 if not dc else 1)
    w(0x212d,0)
    w(0x2130,1 if dc else (0x80 if window==2 else 0))
    if window==2:w(0x2125,0x20)
    w(0x2131,math);w(0x2132,0x80|7);w(0x2100,0x0f)
    code+=bytes((0x80,0xfe))
    image[:len(code)]=code
    image[0x7fc0:0x7fc0+21]=b'MIKEOS CLEAN FIXTURE '.ljust(21)[:21]
    image[0x7fd5:0x7fdc]=bytes((0x20,0,5,0,0,0,0))
    image[0x7fdc:0x7fe0]=bytes.fromhex('aa5555aa'); image[0x7fe0:]=b'\x00\x80'*16
    path.write_bytes(image)
def run(so,rom,dest,expanded):
    env=os.environ.copy();env.pop('AZEEZ_EXPANDED_VIEWPORT',None)
    if expanded:env['AZEEZ_EXPANDED_VIEWPORT']='1'
    p=subprocess.run([sys.executable,__file__,'run',str(so),str(rom),str(dest)],env=env,capture_output=True,text=True)
    assert not p.returncode,p.stderr+p.stdout
    data=dest.read_bytes();w,h=struct.unpack('<II',data[:8]);return w,h,data[8:40],data[40:]
def crop(f,w,h):
    W,H,_,p=f;x=(W-w)//2;y=(H-h)//2
    return b''.join(p[((y+i)*W+x)*2:((y+i)*W+x+w)*2] for i in range(h))
def colors(f):
    return len(set(struct.unpack('<'+'H'*(f[0]*f[1]),f[3])))
def compare(a,b):
    assert a[2]==b[2], 'audio'
    return crop(a,a[0],a[1])==crop(b,a[0],a[1])
if __name__=='__main__':
    if sys.argv[1:2]==['run']:
        run_core(*sys.argv[2:]);sys.exit()
    gx=P/'gx/genesis_plus_gx_wide_libretro.so'; gb=pathlib.Path(os.environ.get('GX_BASELINE',str(P.parent/'segacd-boot-audit/baseline.so')))
    sn=P/'snes/libretro/snes9x_libretro.so'; sb=pathlib.Path(os.environ.get('SNES_BASELINE',str(P.parent/'bsx-boot-audit/libretro/snes9x_libretro.so')))
    with tempfile.TemporaryDirectory() as d:
        root=pathlib.Path(d)
        for i,(hp,hf,vert,scroll) in enumerate((h,f,v,s) for h in (0,1,4,15,16,31) for f in (0,1) for v in (0,0x80) for s in (0,7)):
            if os.environ.get('SKIP_MD'):continue
            rom=root/f'gx-{i}.md';make_md(rom,hp,hf,vert,scroll)
            native=run(gb,rom,root/'n',False);wide=run(gx,rom,root/'w',True);old=run(gb,rom,root/'o',True)
            ok=compare(native,wide);oldok=compare(native,old)
            print('GX',hp,hf,vert,scroll,native[:2],wide[:2],colors(native),'new',ok,'old',oldok,flush=True)
            assert colors(native)>1
            if not ok:
                p=struct.unpack('<'+'H'*(native[0]*native[1]),native[3]);q=struct.unpack('<'+'H'*(native[0]*native[1]),crop(wide,native[0],native[1]))
                diffs=[j for j,(a,b) in enumerate(zip(p,q)) if a!=b]
                print('error',len(diffs),'first',[(j%native[0],j//native[0],hex(p[j]),hex(q[j])) for j in diffs[:16]],flush=True)
                raise AssertionError((hp,hf,vert,scroll))
        for i,(hp,hf,vs,h40,scroll) in enumerate((h,f,v,m,s) for h in (0,4) for f in (0,1) for v in (0,4) for m in (0,1) for s in (0,7)):
            if os.environ.get('SKIP_MD'):continue
            rom=root/f'gx-extra-{i}.md';make_md(rom,hp,hf,0,scroll,vs,h40)
            n=run(gb,rom,root/'n',False);w=run(gx,rom,root/'w',True)
            print('GX columns',hp,hf,vs,h40,scroll,n[:2],w[:2],colors(n),'new',compare(n,w),flush=True)
            assert colors(n)>1 and compare(n,w),(hp,hf,vs,h40,scroll)
        for gg in (False,True):
            for lock in (0,0x40,0x80,0xc0):
                rom=root/f's8-{gg}-{lock}.{"gg" if gg else "sms"}';make_s8(rom,lock,gg)
                n=run(gb,rom,root/'n',False);w=run(gx,rom,root/'w',True);o=run(gb,rom,root/'o',True)
                print('S8',gg,hex(lock),n[:2],w[:2],colors(n),'center',compare(n,w),flush=True)
                assert colors(n)>1 and compare(n,w), (gg,lock)
                if lock:
                    W,H=w[:2];p=w[3];old=o[3]
                    # The VDP's right/top scrolling locks are a fixed-HUD cue.
                    # Only side fringes change, never the native raster.
                    assert p!=old,(gg,lock)
        for i,(window,math,dc) in enumerate([(0,0,False),(1,0,False),(2,0,False),(0,0x21,False),(0,0x61,False),(0,0xa1,False),(0,0,True)]):
            rom=root/f'snes-{i}.sfc';make_snes(rom,window,math,dc)
            native=run(sb,rom,root/'n',False);wide=run(sn,rom,root/'w',True);old=run(sb,rom,root/'o',True)
            assert compare(native,wide), (window,math,dc)
            # First external pixel uses genuine clipped adjacent layer when background uniform.
            W,H,_,p=wide;y=(H-native[1])//2+112
            vals=struct.unpack('<'+'H'*W,p[y*W*2:(y+1)*W*2])
            print('SNES',window,hex(math),dc,native[:2],wide[:2],hex(vals[0]),hex(vals[32]),hex(vals[287]),hex(vals[319]),flush=True)
            assert vals[0]==vals[32] and vals[-1]==vals[287],(window,math,dc)
        # Existing per-ROM manual control protocol: mode On keeps native
        # layer and Off intentionally removes it; automatic never replaces it.
        control=root/'control';os.environ['MIKEOS_LAYER_CONTROL']=str(control)
        smd=root/'manual.md';make_md(smd,4,0,0,7)
        rss=root/'manual.sfc';make_snes(rss,0,0)
        for kind,rom,old,new,default,layers in ((2,rss,sb,sn,0x2aa,(0,1)),(3,smd,gb,gx,0xaa,(0,1,2))):
            for layer in layers:
                for mode in (0,1,2):
                    value=(default&~(3<<(2*layer)))|(mode<<(2*layer))
                    control.write_bytes(struct.pack('<IIII',0x52594c4d,1,kind,value));control.chmod(0o600)
                    n=run(old,rom,root/'n',False);w=run(new,rom,root/'w',True)
                    assert compare(n,w),(kind,layer,mode)
                    print('Manual',kind,layer,mode,'native exact',flush=True)
        os.environ.pop('MIKEOS_LAYER_CONTROL',None)
        print('PASS native center/audio and real window/color math fixtures')
