#!/usr/bin/env python3
"""Host-only EGL/Mesa test. Pass the exact three GPU fragment sources."""
import os,sys,ast,re,ctypes as C
os.environ.setdefault("EGL_PLATFORM","surfaceless")
os.environ.setdefault("LIBGL_ALWAYS_SOFTWARE","1")
E=C.CDLL("libEGL.so.1")
G=C.CDLL("libGLESv2.so.2")
P=C.c_void_p; I=C.c_int; U=C.c_uint; F=C.c_float
def fn(lib,name,restype,*args):
    f=getattr(lib,name); f.restype=restype; f.argtypes=list(args); return f
def arr(*items): return (I*len(items))(*items)
d=fn(E,"eglGetDisplay",P,P)(None)
assert d and fn(E,"eglInitialize",U,P,P,P)(d,None,None)
assert fn(E,"eglBindAPI",U,U)(0x30a0)
cfg=P();n=I()
assert fn(E,"eglChooseConfig",U,P,P,P,I,P)(d,arr(0x3033,1,0x3040,0x40,0x3024,8,0x3023,8,0x3022,8,0x3021,8,0x3038),C.byref(cfg),1,C.byref(n)) and n.value
surface=fn(E,"eglCreatePbufferSurface",P,P,P,P)(d,cfg,arr(0x3057,640,0x3056,480,0x3038))
ctx=fn(E,"eglCreateContext",P,P,P,P,P)(d,cfg,None,arr(0x3098,3,0x3038))
assert surface and ctx and fn(E,"eglMakeCurrent",U,P,P,P,P)(d,surface,surface,ctx)
def gl(name,t,*args): return fn(G,"gl"+name,t,*args)
gl("Viewport",None,I,I,I,I)(0,0,640,480)
vao=U();gl("GenVertexArrays",None,I,P)(1,C.byref(vao));gl("BindVertexArray",None,U)(vao)
def shader(kind,code):
    s=gl("CreateShader",U,U)(kind);src=C.c_char_p(code.encode());gl("ShaderSource",None,U,I,P,P)(s,1,C.byref(src),None)
    gl("CompileShader",None,U)(s);status=I();gl("GetShaderiv",None,U,U,P)(s,0x8b81,C.byref(status))
    if not status.value:
        b=C.create_string_buffer(4096);gl("GetShaderInfoLog",None,U,I,P,P)(s,4096,None,b);raise RuntimeError(b.value)
    return s
vs=shader(0x8b31,"#version 300 es\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.-1.,0.,1.);}")
def texture(unit,w,h,pix):
    tex=U();gl("GenTextures",None,I,P)(1,C.byref(tex));gl("ActiveTexture",None,U)(0x84c0+unit);gl("BindTexture",None,U,U)(0xde1,tex)
    for par,v in [(0x2801,0x2601),(0x2800,0x2601),(0x2802,0x812f),(0x2803,0x812f)]:
        gl("TexParameteri",None,U,U,I)(0xde1,par,v)
    gl("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0xde1,0,0x8058,w,h,0,0x1908,0x1401,pix)
# Asymmetric vertical bands on each half make wave displacement measurable,
# and keep hue sentinel near the physical hinge and fade endpoint distinct.
data=(C.c_ubyte*(160*120*4))()
for y in range(120):
    for x in range(160):
        c=240 if (x//5)%2 else 0
        k=(y*160+x)*4
        data[k:k+4]=(c,240 if y>=60 else 0,240 if y<60 else 0,255)
texture(0,160,120,data)
hud=(C.c_ubyte*(640*480*4))()
for y in (31,448):
    k=(y*640+125)*4;hud[k:k+4]=(255,90,170,255)
    hud[k+4:k+8]=(255,0,255,255)
    hud[k+8:k+12]=(0,0,0,255)
texture(1,640,480,hud)
pix=(C.c_ubyte*(640*480*4))()
def frame(program,phase,overlay,shared):
    gl("UseProgram",None,U)(program)
    loc=lambda name:gl("GetUniformLocation",I,U,C.c_char_p)(program,name.encode())
    gl("Uniform1i",None,I,I)(loc("game" if shared else "frame"),0)
    gl("Uniform1i",None,I,I)(loc("hud"),1)
    gl("Uniform1i",None,I,I)(loc("show_hud" if shared else "overlay"),overlay)
    if shared:gl("Uniform2f",None,I,F,F)(loc("output_size"),640,480)
    gl("Uniform3f",None,I,F,F,F)(loc("ripple"),0,0,-1)
    l=loc("ambient_phase");assert l>=0
    gl("Uniform1f",None,I,F)(l,phase)
    gl("DrawArrays",None,U,I,I)(4,0,3)
    gl("ReadPixels",None,I,I,I,I,U,U,P)(0,0,640,480,0x1908,0x1401,pix)
    assert gl("GetError",U)()==0
    return bytes(pix)
def rgb(f,x,y): i=(y*640+x)*4;return tuple(f[i:i+3])
for path in sys.argv[1:]:
    src=open(path).read()
    if path.endswith((".c",".h")):
        name="water_fast_fs" if path.endswith(".c") else "water_bottom_fs"
        m=re.search(r'static const char\* '+name+r'\s*=((?:"(?:[^"\\]|\\.)*"\s*)+);',src)
        assert m,path
        src=''.join(ast.literal_eval(v) for v in re.findall(r'"(?:[^"\\]|\\.)*"',m[1]))
    shared="uniform bool show_hud" in src
    fs=shader(0x8b30,src)
    prog=gl("CreateProgram",U)();gl("AttachShader",None,U,U)(prog,vs);gl("AttachShader",None,U,U)(prog,fs);gl("LinkProgram",None,U)(prog);ok=I()
    gl("GetProgramiv",None,U,U,P)(prog,0x8b82,C.byref(ok));assert ok.value
    a=frame(prog,0.,0,shared);b=frame(prog,.5,0,shared);c=frame(prog,1.,0,shared)
    assert a==c, "period wrap"
    assert a!=b, "ambient wave does not move"
    assert max(abs(x-y) for x,y in zip(a,b))<145, "excessive displacement"
    # Top and bottom color dominance same for every phase, fade polarity untouched.
    for f in (a,b):
        if shared: assert rgb(f,20,0)[1]>200 and max(rgb(f,20,479))<2
        else: assert rgb(f,20,479)[2]>200 and max(rgb(f,20,0))<2
    h0=frame(prog,0,1,shared);h1=frame(prog,.5,1,shared)
    for f in (h0,h1):
        assert rgb(f,125,31)==(255,90,170) and rgb(f,125,448)==(255,90,170), "HUD moved with wave"
    h2=frame(prog,1,1,shared)
    assert h0==h2,"rainbow wrap must be continuous"
    for y in (31,448):
        assert rgb(h0,126,y)!=rgb(h1,126,y)
        assert rgb(h0,127,y)==rgb(h1,127,y)==(0,0,0)
        assert max(rgb(h0,126,y))>=160
    print(path,": PASS actual shader moves, exact period wrap, existing fade & reflection orientation, independent fixed HUD")
