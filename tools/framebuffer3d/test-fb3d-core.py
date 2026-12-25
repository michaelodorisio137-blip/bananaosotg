#!/usr/bin/env python3
"""Synthetic software ray-rendered frame, guest-published via actual WRAM buses.
No game ROM/assets. Real emulator native PPU/VDP & video callback.
"""
import pathlib, struct, ctypes as C, os, sys, tempfile, hashlib, subprocess
W,H=320,240; NX,NY,NW,NH=32,8,256,224
MAGIC=b'MIKEOS.FB3D.V1!\0'
assert len(MAGIC)==16
def ray(x,y):
    # Intersect rays with the four walls of a box and a textured back plane.
    # Sample the same projected 8x8 block at both raster extents, no resize.
    u=(x//8)*8+4-160;v=(y//8)*8+4-120
    f=130.; dx=u/f; dy=v/f
    surfaces=[(360.,0)]
    if dx:surfaces.append((160./abs(dx),1))
    if dy:surfaces.append((105./abs(dy),2))
    z,face=min(surfaces)
    xx,yy=dx*z,dy*z
    t=(int((xx+512)//32)+int((yy+512)//32)+int(z//32))&1
    return 1+((face+t)%3)
indices=bytes(ray(x,y) for y in range(H) for x in range(W))
native_map=[ray(NX+x*8,NY+y*8) for y in range(NH//8) for x in range(NW//8)]
packed=bytes(indices[i]|(indices[i+1]<<4) for i in range(0,len(indices),2))
def frame(pal): return b''.join(struct.pack('<H',pal[n]) for n in indices)
def header(bad=False):
    # Descriptor exists at the tail of the physical RAM bank; payload and palette are separate.
    b=bytearray(64);b[:16]=MAGIC
    struct.pack_into('<II',b,16,1,0xfffffffe)
    struct.pack_into('<8H',b,24,0,0,W,H,NX,NY,NW,NH)
    struct.pack_into('<2H2I2H',b,40,W//2,3,0x1000,0x200,0,0)
    if bad: struct.pack_into('<I',b,20,0) # incomplete publication
    return bytes(b)
def make_snes(path,publish,pal,bad=False):
    image=bytearray([0xff])*0x20000
    code=bytearray((0x78,)) # SEI
    def w(a,v):code.extend((0xa9,v&255,0x8d,a&255,a>>8)) # A 8-bit
    def vram(a,data):
        w(0x2115,0x80);w(0x2116,a&255);w(0x2117,a>>8)
        for i in range(0,len(data),2):w(0x2118,data[i]);w(0x2119,data[i+1])
    def wraddr(a):
        w(0x2181,a&255);w(0x2182,(a>>8)&255);w(0x2183,(a>>16)&1)
    def wrbytes(a,data):
        wraddr(a)
        for v in data:w(0x2180,v)
    def dma(a,bank,offset,n):
        wraddr(a);w(0x4300,0);w(0x4301,0x80)
        w(0x4302,offset&255);w(0x4303,offset>>8);w(0x4304,bank)
        w(0x4305,n&255);w(0x4306,n>>8);w(0x420b,1)
    w(0x2100,0x80);w(0x2105,0);w(0x2107,0x04);w(0x210b,0)
    # Correct the PPU's one-line latch offset to align the same projected pixels.
    w(0x210e,0xff);w(0x210e,0xff)
    for n,c in enumerate((0,0x001f,0x03e0,0x7c00)):
        w(0x2121,n);w(0x2122,c&255);w(0x2122,c>>8)
    tiles=bytearray()
    for n in range(4):
        for y in range(8):tiles.extend((0xff if n&1 else 0,0xff if n&2 else 0))
    vram(0,tiles)
    # Native tile map: last four rows unused, explicitly zero.
    vram(0x400,b''.join(struct.pack('<H',n) for n in native_map+[0]*(32*4)))
    w(0x212c,1);w(0x212d,0)
    if publish:
        image[0x8000:0x10000]=packed[:0x8000]
        image[0x10000:0x10000+len(packed)-0x8000]=packed[0x8000:]
        dma(0x1000,1,0x8000,0x8000)
        dma(0x1000+0x8000,2,0x8000,len(packed)-0x8000)
        wrbytes(0x200,b''.join(struct.pack('<H',c) for c in pal+[0]*12))
        wrbytes(0x1ffc0,header(bad))
    w(0x2100,0x0f);code+=bytes((0x80,0xfe))
    assert len(code)<0x7fc0
    image[:len(code)]=code
    image[0x7fc0:0x7fc0+21]=b'MIKEOS FB3D FIXTURE  '[:21]
    image[0x7fd5:0x7fdc]=bytes((0x20,0,7,0,0,0,0))
    image[0x7fdc:0x7fe0]=bytes.fromhex('aa5555aa');image[0x7fe0:0x8000]=b'\x00\x80'*16
    path.write_bytes(image)
def make_md(path,publish,pal,bad=False):
    image=bytearray(0x40000)
    struct.pack_into('>II',image,0,0xfffe00,0x200)
    image[0x100:0x110]=b'SEGA MEGA DRIVE '
    image[0x120:0x130]=b'MIKEOS FB3D     '
    image[0x150:0x160]=b'MIKEOS FB3D     '
    image[0x180:0x182]=b'GM';struct.pack_into('>II',image,0x1a0,0,len(image)-1)
    image[0x1f0:0x1f1]=b'U'
    code=bytearray()
    def w(v,a=0xc00000):code.extend(struct.pack('>HHI',0x33fc,v&0xffff,a))
    def l(v,a=0xc00004):code.extend(struct.pack('>HII',0x23fc,v,a))
    def r(n,v):w(0x8000|n<<8|v,0xc00004)
    def vram(a):l(0x40000000 | ((a&0x3fff)<<16) | ((a>>14)&3))
    def fill(a,values):vram(a);[w(v) for v in values]
    def wr(a,data):
        assert len(data)%4==0
        for i in range(0,len(data),4):l(int.from_bytes(data[i:i+4],'big'),0xff0000+a+i)
    r(0,4);r(1,4);r(2,0x30);r(3,0x28);r(4,7);r(5,0x68);r(7,0)
    r(10,0xff);r(11,0);r(12,0);r(13,0x3c);r(15,2);r(16,1);r(17,0);r(18,0)
    l(0xc0000000);[w(c) for c in (0,0x000e,0x00e0,0x0e00)]
    for i in range(1,4):fill(i*32,[i*0x1111]*16)
    # 64 columns in each hardware table row; 32 visible columns.
    fill(0xc000,[native_map[y*32+x] if x<32 and y<28 else 0 for y in range(32) for x in range(64)])
    fill(0xe000,[0]*2048);fill(0xf000,[0,0]);fill(0xd000,[0]*32)
    if publish:
        wr(0x1000,packed);wr(0x200,b''.join(struct.pack('<H',c) for c in pal+[0]*12));wr(0xffc0,header(bad))
    r(1,0x44);code+=bytes.fromhex('60fe')
    assert len(code)<len(image)-0x200
    image[0x200:0x200+len(code)]=code
    path.write_bytes(image)

class Info(C.Structure):
    _fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
class Variable(C.Structure):
    _fields_=[('key',C.c_char_p),('value',C.c_char_p)]
def run(so,rom,out):
    core=C.CDLL(so);core.retro_load_game.argtypes=[C.POINTER(Info)];core.retro_load_game.restype=C.c_bool
    root=str(pathlib.Path(rom).parent).encode()
    opts={b'genesis_plus_gx_wide_'+k:v for k,v in {b'system_hw':b'auto',b'cart_size':b'512k',b'add_on':b'auto',b'h40_extra_columns':b'0',b'aspect_ratio':b'4:3'}.items()}
    last=None
    @C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p)
    def env(cmd,data):
        if cmd in (9,31): C.cast(data,C.POINTER(C.c_char_p))[0]=root;return True
        if cmd==10:return C.cast(data,C.POINTER(C.c_uint))[0]==2
        if cmd==15:
            v=C.cast(data,C.POINTER(Variable)).contents;v.value=opts.get(v.key);return bool(v.value)
        if cmd==17:C.cast(data,C.POINTER(C.c_bool))[0]=False;return True
        if cmd==52:C.cast(data,C.POINTER(C.c_uint))[0]=2;return True
        if cmd in (32,37):return True
        return False
    @C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
    def video(ptr,w,h,pitch):
        nonlocal last
        if ptr:last=(w,h,b''.join(C.string_at(ptr+y*pitch,w*2) for y in range(h)))
    @C.CFUNCTYPE(C.c_size_t,C.POINTER(C.c_int16),C.c_size_t)
    def aud(ptr,frames):return frames
    @C.CFUNCTYPE(None)
    def poll():pass
    @C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
    def inp(*args):return 0
    core.retro_set_environment(env);core.retro_set_video_refresh(video);core.retro_set_audio_sample_batch(aud);core.retro_set_input_poll(poll);core.retro_set_input_state(inp)
    core.retro_init();data=pathlib.Path(rom).read_bytes();raw=C.create_string_buffer(data)
    assert core.retro_load_game(C.byref(Info(rom.encode(),C.cast(raw,C.c_void_p),len(data),None)))
    for i in range(60):core.retro_run()
    assert last
    w,h,pix=last
    pathlib.Path(out).write_bytes(struct.pack('<II',w,h)+pix)
    core.retro_unload_game();core.retro_deinit()

def get_frame(so,rom,expanded=True):
    dest=rom.with_suffix('.raw')
    env=os.environ.copy();env.pop('AZEEZ_EXPANDED_VIEWPORT',None)
    if expanded:env['AZEEZ_EXPANDED_VIEWPORT']='1'
    p=subprocess.run([sys.executable,__file__,'run',str(so),str(rom),str(dest)],env=env,capture_output=True,text=True)
    assert not p.returncode,p.stderr+p.stdout
    data=dest.read_bytes();w,h=struct.unpack('<II',data[:8]);return w,h,struct.unpack('<'+'H'*(w*h),data[8:])
def crop(f,w,h):
    W,H,p=f;x=(W-w)//2;y=(H-h)//2
    return [p[(y+i)*W+x+j] for i in range(h) for j in range(w)]
def inspect(f):
    native=crop(f,NW,NH)
    maps={i:set() for i in range(4)}
    for y in range(NH):
        for x in range(NW):maps[ray(NX+x,NY+y)].add(native[y*NW+x])
    print('native color maps', {i:[hex(c) for c in v] for i,v in maps.items()})
    return maps
def main(gx,snes):
    with tempfile.TemporaryDirectory() as d:
        tmp=pathlib.Path(d)
        # Determine palette conversion exactly from the actual native hardware path.
        for kind,so,make,ext in [('GX',gx,make_md,'md'),('SNES',snes,make_snes,'sfc')]:
            if so=='-':continue
            raw=tmp/f'base.{ext}';make(raw,False,[0,0xf800,0x07e0,0x001f])
            orig=get_frame(so,raw)
            print(kind,'base',orig[:2])
            maps=inspect(orig)
            assert all(len(maps[i])==1 for i in (1,2,3)), (kind,maps)
            pal=[0]+[next(iter(maps[i])) for i in (1,2,3)]
            rom=tmp/f'valid.{ext}';make(rom,True,pal)
            valid=get_frame(so,rom)
            assert valid[:2]==(320,240),(kind,valid[:2])
            expected=struct.unpack('<'+'H'*(W*H),frame(pal))
            if valid[2]!=expected:
                diffs=[i for i,(a,b) in enumerate(zip(valid[2],expected)) if a!=b]
                print('mismatch',len(diffs),[(i%W,i//W,hex(valid[2][i]),hex(expected[i])) for i in diffs[:12]])
                assert False,(kind,'packet failed')
            assert crop(valid,NW,NH)==crop(orig,NW,NH)
            assert len(set(valid[2]))>=3
            bad=tmp/f'incomplete.{ext}';make(bad,True,pal,True)
            assert get_frame(so,bad)==orig,(kind,'incomplete packet changed frame')
            # Valid packet must be ignored on non-expanded route.
            assert get_frame(so,rom,False)==get_frame(so,raw,False)
            print(kind,'PASS guest-published projected scene, full 320x240, native center unchanged, incomplete/no-extension unchanged')
if __name__=='__main__':
    if sys.argv[1]=='run':run(*sys.argv[2:])
    else:main(*sys.argv[1:])
