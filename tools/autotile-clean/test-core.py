#!/usr/bin/env python3
"""Exercise real libretro callbacks, synthetic original NROM, no game assets."""
import ctypes as C, os, sys, tempfile, struct, subprocess, json, hashlib, time
from pathlib import Path
def rom(vertical):
    p=bytearray();labels={};fix=[]
    def asm(*xs):p.extend(xs)
    def mark(n):labels[n]=0x8000+len(p)
    def branch(op,n):asm(op,0);fix.append((len(p)-1,n,'rel'))
    def ref(op,n):asm(op,0,0);fix.append((len(p)-2,n,'abs'))
    def lda(v):asm(0xa9,v)
    def sta(a):asm(0x8d,a&255,a>>8)
    def addr(a):
        lda(a>>8);sta(0x2006);lda(a&255);sta(0x2006)
    asm(0x78,0xd8,0xa2,0xff,0x9a)
    lda(0);sta(0x2000);sta(0x2001)
    for w in ['wait1','wait2']:
        mark(w);asm(0x2c,0x02,0x20);branch(0x10,w)
    addr(0x3f00);asm(0xa2,0);mark('palette');ref(0xbd,'pals');sta(0x2007);asm(0xe8,0xe0,32);branch(0xd0,'palette')
    # Two distinct maps for vertical mirroring; opposite logical page aliases
    # with horizontal mirroring, as on genuine PPU hardware.
    for pg in [0,1]:
        addr(0x2000+pg*0x400)
        for k in range(4):
            asm(0xa2,0);n=f't{pg}{k}';mark(n);asm(0x8a,0x29,3)
            if pg:asm(0x49,2)
            sta(0x2007);asm(0xe8);branch(0xd0,n)
        addr(0x23c0+pg*0x400);asm(0xa2,64);lda(0);n=f'a{pg}';mark(n);sta(0x2007);asm(0xca);branch(0xd0,n)
    lda(0);asm(0x85,0);sta(0x2000);sta(0x2005);sta(0x2005)
    lda(0x0a);sta(0x2001)
    mark('frame');asm(0x2c,0x02,0x20);branch(0x10,'frame')
    asm(0xa5,0,0x18,0x69,8,0x85,0);sta(0x2005)
    lda(0);sta(0x2005);ref(0x4c,'frame')
    mark('pals');asm(*([0x0f,0x11,0x21,0x31]*8))
    for off,n,kind in fix:
        if kind=='rel':
            d=labels[n]-(0x8000+off+1);assert -128<=d<128;p[off]=d&255
        else:p[off:off+2]=struct.pack('<H',labels[n])
    p.extend(b'\xea'*(16384-len(p)))
    p[-6:]=struct.pack('<HHH',0x8000,0x8000,0x8000)
    chr=bytearray(8192)
    for t,(lo,hi) in enumerate([(0xff,0),(0,0xff),(0xff,0xff),(0x55,0xaa)]):
        chr[t*16:t*16+16]=bytes([lo]*8+[hi]*8)
    return b'NES\x1a'+bytes([1,1,int(vertical),0])+bytes(8)+p+chr
def run_core(core,mode,vertical,out):
    with tempfile.TemporaryDirectory(prefix='mikeos-nes-auto-') as td:
        os.environ['AZEEZ_EXPANDED_VIEWPORT']='1'
        control=Path(td)/'control';control.write_bytes(struct.pack('<IIII',0x52594c4d,1,1,mode));control.chmod(0o600)
        os.environ['MIKEOS_LAYER_CONTROL']=str(control);os.environ['MIKEOS_LAYER_SESSION_DIR']=td
        lib=C.CDLL(core)
        ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p)
        VIDEO=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
        AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16)
        BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t)
        POLL=C.CFUNCTYPE(None)
        INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
        class Game(C.Structure):_fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
        frames=[];directory=td.encode();pixfmt=2
        @ENV
        def env(cmd,data):
            nonlocal pixfmt
            if cmd in (9,31):C.cast(data,C.POINTER(C.c_char_p))[0]=directory;return True
            if cmd==10:pixfmt=C.cast(data,C.POINTER(C.c_int))[0];return True
            if cmd==17:C.cast(data,C.POINTER(C.c_bool))[0]=False;return True
            if cmd in (11,16,18,32,37):return True
            return False
        @VIDEO
        def video(data,w,h,pitch):
            if data:
                assert w==320 and h==240,(w,h)
                bpp=4 if pixfmt==1 else 2
                pixels=C.string_at(data,pitch*h)
                frames.append(b''.join(pixels[y*pitch:y*pitch+w*bpp] for y in range(h)))
        @AUDIO
        def audio(l,r):pass
        @BATCH
        def batch(p,n):return n
        @POLL
        def poll():pass
        @INPUT
        def inp(a,b,c,d):return 0
        lib.retro_set_environment(env);lib.retro_set_video_refresh(video);lib.retro_set_audio_sample(audio)
        lib.retro_set_audio_sample_batch(batch);lib.retro_set_input_poll(poll);lib.retro_set_input_state(inp)
        lib.retro_init()
        data=rom(vertical);buf=C.create_string_buffer(data)
        path=Path(td)/'fixture.nes';path.write_bytes(data)
        g=Game(str(path).encode(),C.cast(buf,C.c_void_p),len(data),None)
        lib.retro_load_game.restype=C.c_bool;assert lib.retro_load_game(C.byref(g))
        start=time.perf_counter()
        for _ in range(30):lib.retro_run()
        elapsed=time.perf_counter()-start
        assert Path(td,'ready').read_bytes()==struct.pack('<II',0x52594c4d,1)
        lib.retro_unload_game();lib.retro_deinit()
        bpp=len(frames[-1])//(320*240)
        Path(out).write_bytes(b''.join(frames)); print(json.dumps({'frames':len(frames),'bpp':bpp,'seconds':elapsed}))
def main():
    if len(sys.argv)>2:return run_core(sys.argv[1],int(sys.argv[2]),bool(int(sys.argv[3])),sys.argv[4])
    core=str(Path(sys.argv[1]).resolve())
    def invoke(mode,vertical,out,so=core):
        r=subprocess.run([sys.executable,__file__,so,str(mode),str(int(vertical)),str(out)],capture_output=True,text=True)
        if r.returncode:raise RuntimeError(r.stdout+r.stderr)
        j=json.loads(r.stdout.strip().splitlines()[-1]);b=Path(out).read_bytes();n=320*240*j['bpp']
        return [b[i:i+n] for i in range(0,len(b),n)],j
    with tempfile.TemporaryDirectory() as td:
        results={}
        for vertical in [False,True]:
            a,aj=invoke(0xb,vertical,Path(td)/'a')
            b,bj=invoke(0xa,vertical,Path(td)/'b')
            p=aj['bpp'];assert p==bj['bpp']
            if os.getenv('NES_BASELINE'):
                baseline,basej=invoke(0xa,vertical,Path(td)/'baseline',os.environ['NES_BASELINE'])
                assert baseline==b and basej['bpp']==p,'manual Extend regressed from exact source baseline' 
            assert len(a)==len(b)==30
            center=lambda f,y:f[(y*320+32)*p:(y*320+288)*p]
            ext=lambda f,y:f[(y*320)*p:(y*320+32)*p]+f[(y*320+288)*p:((y+1)*320)*p]
            for aa,bb in zip(a,b):
                assert all(center(aa,y)==center(bb,y) for y in range(240)),'native center changed'
            differences=sum(ext(aa,y)!=ext(bb,y) for aa,bb in zip(a[10:],b[10:]) for y in range(1,240))
            results[str(vertical)]={'auto_seconds':aj['seconds'],'manual_seconds':bj['seconds'],'changed_fringe_rows':differences}
            if not vertical:
                assert differences>0,'mirrored fringe not repaired'
                # 8 pixels of exact previous native content on left while camera moves.
                hits=0
                for old,new in zip(a[10:-1],a[11:]):
                    for y in range(1,240):
                        lo=(y*320+24)*p;hi=(y*320+32)*p
                        if new[lo:hi]==center(old,y)[:8*p] and new[lo:hi]!=bytes(p*8):hits+=1
                assert hits>0,'no observed content recovered'
                results[str(vertical)]['recovered_previous_edge_rows']=hits
            else: assert differences==0,'valid distinct live nametable was changed'
        print('PASS: 3,686,400 exact native center pixels; unique live maps unchanged, mirrored maps repaired',results)
if __name__=='__main__':main()
