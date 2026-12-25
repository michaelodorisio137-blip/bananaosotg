import ctypes as C, os, sys, tempfile, struct, subprocess, json, hashlib, zipfile
from pathlib import Path
def digest(b):return hashlib.sha256(b).hexdigest()
def run(core, bios, wide):
    if wide:
        os.environ['AZEEZ_EXPANDED_VIEWPORT']='1';os.environ['MIKEOS_M8_NATIVE_CENTER']='1'
    else:
        os.environ.pop('AZEEZ_EXPANDED_VIEWPORT',None);os.environ.pop('MIKEOS_M8_NATIVE_CENTER',None)
    os.environ.pop('MIKEOS_LAYER_CONTROL',None)
    lib=C.CDLL(core)
    ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p)
    VIDEO=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
    AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16)
    BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t)
    POLL=C.CFUNCTYPE(None)
    INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
    class Game(C.Structure):_fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
    class Var(C.Structure):_fields_=[('key',C.c_char_p),('value',C.c_char_p)]
    frames=[];audio=hashlib.sha256();audio_frames=0;ext_nonzero=0;changed_rows=0;pixfmt=0;errors=[]
    with tempfile.TemporaryDirectory() as td:
        directory=td.encode()
        @ENV
        def env(cmd,data):
            nonlocal pixfmt
            if cmd in (9,31):C.cast(data,C.POINTER(C.c_char_p))[0]=directory;return True
            if cmd==10:pixfmt=C.cast(data,C.POINTER(C.c_int))[0];return True
            if cmd==15:
                v=C.cast(data,C.POINTER(Var));key=v[0].key
                if key==b'fceumm_aspect':v[0].value=b'4:3';return True
                if key==b'fceumm_region':v[0].value=b'NTSC';return True
                if key.startswith(b'fceumm_overscan_'):v[0].value=b'0';return True
                return False
            if cmd==17:C.cast(data,C.POINTER(C.c_bool))[0]=False;return True
            if cmd in (11,16,18,32,37):return True
            return False
        @VIDEO
        def video(data,w,h,pitch):
            nonlocal ext_nonzero,changed_rows
            if not data:return
            if (w,h)!=(320 if wide else 256,240):errors.append((w,h));return
            bpp=4 if pixfmt==1 else 2
            pixels=C.string_at(data,pitch*h)
            off=32 if wide else 0
            rows=[pixels[y*pitch:y*pitch+w*bpp] for y in range(h)]
            frames.append(digest(b''.join(row[off*bpp:(off+256)*bpp] for row in rows)))
            if wide:
                for row in rows:
                    fringes=row[:32*bpp]+row[288*bpp:]
                    ext_nonzero+=sum(any(fringes[i:i+bpp]) for i in range(0,len(fringes),bpp))
                    changed_rows+=int(any(fringes[i:i+bpp]!=fringes[:bpp] for i in range(0,len(fringes),bpp)))
        @AUDIO
        def sample(l,r):
            nonlocal audio_frames
            audio.update(struct.pack('<hh',l,r));audio_frames+=1
        @BATCH
        def batch(p,n):
            nonlocal audio_frames
            audio.update(C.string_at(p,n*4));audio_frames+=n;return n
        @POLL
        def poll():pass
        @INPUT
        def inp(a,b,c,d):return 0
        lib.retro_set_environment(env);lib.retro_set_video_refresh(video);lib.retro_set_audio_sample(sample)
        lib.retro_set_audio_sample_batch(batch);lib.retro_set_input_poll(poll);lib.retro_set_input_state(inp);lib.retro_init()
        with zipfile.ZipFile(bios) as z:
            name=next(n for n in z.namelist() if n.lower().endswith('.nes'));d=bytearray(z.read(name))
        d[:16]=b'NES\x1a'+bytes([1,1,1,8])+bytes(8)
        path=Path(td)/'M8.nes';path.write_bytes(d);buf=C.create_string_buffer(bytes(d));g=Game(str(path).encode(),C.cast(buf,C.c_void_p),len(d),None)
        lib.retro_load_game.restype=C.c_bool;assert lib.retro_load_game(C.byref(g))
        for _ in range(950):lib.retro_run()
        lib.retro_unload_game();lib.retro_deinit()
    assert not errors,errors[:10]
    print(json.dumps(dict(frames=frames,audio=digest(audio.digest()),audio_frames=audio_frames,ext_nonzero=ext_nonzero,changed_rows=changed_rows,pixfmt=pixfmt)))
if __name__=='__main__':
    if len(sys.argv)>3:run(sys.argv[1],sys.argv[2],int(sys.argv[3]));sys.exit()
    data=[]
    for wide in (0,1):
        r=subprocess.run([sys.executable,__file__,str(Path(sys.argv[1]).resolve()),str(Path(sys.argv[2]).resolve()),str(wide)],capture_output=True,text=True,check=True)
        data.append(json.loads(r.stdout.strip().splitlines()[-1]))
    a,b=data
    assert len(a['frames'])==len(b['frames'])==950
    diff=[i for i,(a0,b0) in enumerate(zip(a['frames'],b['frames'])) if a0!=b0]
    assert not diff,('native center frame mismatch',diff[:20])
    assert a['audio']==b['audio'] and a['audio_frames']==b['audio_frames']
    print('PASS',len(a['frames'])*256*240,'native center pixels;',a['audio_frames'],'identical stereo samples; exterior nonblack samples',b['ext_nonzero'],'nonuniform fringe rows',b['changed_rows'])
