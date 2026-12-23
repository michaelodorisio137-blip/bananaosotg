"""Headless Mesa/OpenGL ES fixture. Real rasterization, not ROM replay."""
import ctypes as c
import os
import subprocess
import sys

os.environ.setdefault("EGL_PLATFORM", "surfaceless")
os.environ.setdefault("LIBGL_ALWAYS_SOFTWARE", "1")
os.environ.setdefault("MESA_SHADER_CACHE_DISABLE", "true")
E, G = c.CDLL("libEGL.so.1"), c.CDLL("libGLESv2.so.2")
I, U, P, F, S = c.c_int, c.c_uint, c.c_void_p, c.c_float, c.c_char_p
def fn(lib, name, result, *args):
    f = getattr(lib, name)
    f.restype, f.argtypes = result, list(args)
    return f
def arr(*a): return (I * len(a))(*a)

d = fn(E, "eglGetDisplay", P, P)(None)
assert d and fn(E, "eglInitialize", U, P, P, P)(d, None, None)
assert fn(E, "eglBindAPI", U, U)(0x30A0)
cfg, count = P(), I()
assert fn(E, "eglChooseConfig", U, P, P, P, I, P)(
    d, arr(0x3033, 1, 0x3040, 0x40, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3038),
    c.byref(cfg), 1, c.byref(count)) and count.value
ctx = fn(E, "eglCreateContext", P, P, P, P, P)(d, cfg, None, arr(0x3098, 3, 0x3038))
surf = fn(E, "eglCreatePbufferSurface", P, P, P, P)(d, cfg, arr(0x3057, 640, 0x3056, 480, 0x3038))
assert ctx and surf and fn(E, "eglMakeCurrent", U, P, P, P, P)(d, surf, surf, ctx)

def g(name, result, *a): return fn(G, "gl"+name, result, *a)
def shader(stage, source):
    s = g("CreateShader", U, U)(stage)
    p = S(source)
    g("ShaderSource", None, U, I, P, P)(s, 1, c.byref(p), None)
    g("CompileShader", None, U)(s)
    ok = I()
    g("GetShaderiv", None, U, U, P)(s, 0x8B81, c.byref(ok))
    assert ok.value
    return s

program=g("CreateProgram",U)()
for stage, source in [
  (0x8B31,b"#version 300 es\nvoid main(){vec2 v[3]=vec2[3](vec2(-3,-3),vec2(5,-3),vec2(-3,5));gl_Position=vec4(v[gl_VertexID],0,1);}"),
  (0x8B30,b"#version 300 es\nprecision highp float;uniform ivec2 origin;out vec4 col;void main(){ivec2 p=ivec2(gl_FragCoord.xy)-origin;col=vec4(float((p.x+768)%251+1)/255.,float((p.y+768)%251+1)/255.,0.75,1.);}")]:
    g("AttachShader",None,U,U)(program,shader(stage,source))
g("LinkProgram",None,U)(program)
ok=I();g("GetProgramiv",None,U,U,P)(program,0x8B82,c.byref(ok));assert ok.value
g("UseProgram",None,U)(program)
loc=g("GetUniformLocation",I,U,S)(program,b"origin")
def fb(w,h):
    t=U();g("GenTextures",None,I,P)(1,c.byref(t))
    g("BindTexture",None,U,U)(0x0DE1,t.value)
    g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0x8058,w,h,0,0x1908,0x1401,None)
    for k in (0x2801,0x2800):g("TexParameteri",None,U,U,I)(0x0DE1,k,0x2600)
    f=U();g("GenFramebuffers",None,I,P)(1,c.byref(f))
    g("BindFramebuffer",None,U,U)(0x8D40,f.value)
    g("FramebufferTexture2D",None,U,U,U,U,I)(0x8D40,0x8CE0,0x0DE1,t.value,0)
    assert g("CheckFramebufferStatus",U,U)(0x8D40)==0x8CD5
    return f,t
def bind(f):g("BindFramebuffer",None,U,U)(0x8D40,f.value)
def draw(f,x,y,w,h,tw=None,th=None):
    bind(f);g("Viewport",None,I,I,I,I)((0 if tw else x),(0 if th else y),tw or w,th or h)
    g("ClearColor",None,F,F,F,F)(0,0,0,1);g("Clear",None,U)(0x4000)
    g("Uniform2i",None,I,I,I)(loc,x,y);g("DrawArrays",None,U,I,I)(4,0,3)
def read(f,w,h):
    bind(f);a=(c.c_ubyte*(w*h*4))();g("ReadPixels",None,I,I,I,I,U,U,P)(0,0,w,h,0x1908,0x1401,a)
    assert not g("GetError",U)()
    return bytes(a)
def blit(src,dst,s,d):
    g("BindFramebuffer",None,U,U)(0x8CA8,src.value)
    g("BindFramebuffer",None,U,U)(0x8CA9,dst.value)
    g("BlitFramebuffer",None,*([I]*8),U,U)(*s,*d,0x4000,0x2600)
    assert not g("GetError",U)()
for line in subprocess.check_output([sys.argv[1]],text=True).splitlines():
    w,h,x,y,tw,th,scale=map(int,line.split())
    nf,nt=fb(w,h);pf,pt=fb(tw,th);of,ot=fb(640,480)
    draw(nf,0,0,w,h);native=read(nf,w,h)
    # Rasterize synthetic geometry using the same fixed viewport translation:
    # native shader coords plus halo origin, not stretching the center texture.
    draw(pf,x,y,w,h,tw,th);surround=read(pf,tw,th)
    blit(pf,of,(0,0,tw,th),(0,480,640,0))
    blit(nf,of,(0,0,w,h),(scale*x,480-scale*y,scale*(x+w),480-scale*(y+h)))
    output=read(of,640,480)
    center=outside=0
    for r in range(th):
        for col in range(tw):
            inside=x<=col<x+w and y<=r<y+h
            off=4*((r-y)*w+col-x) if inside else 4*(r*tw+col)
            expected=(native if inside else surround)[off:off+4]
            assert expected[:3]!=b"\0\0\0",(w,h,col,r)
            if inside:center+=1
            else:outside+=1
            for dy in range(scale):
              for dx in range(scale):
                i=4*((479-scale*r-dy)*640+scale*col+dx)
                assert output[i:i+4]==expected,(w,h,col,r,output[i:i+4],expected)
    assert native==read(nf,w,h)
    print(f"{w}x{h}: {center}/{w*h} center pixels identical, {outside} genuine rendered surround pixels, {scale}x blocks exact; native FBO unchanged")
    for f,t in ((nf,nt),(pf,pt),(of,ot)):
        g("DeleteFramebuffers",None,I,P)(1,c.byref(f));g("DeleteTextures",None,I,P)(1,c.byref(t))
