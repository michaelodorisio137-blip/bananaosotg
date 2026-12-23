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
def install_margin_stencil(f,tw,th,x,y,w,h):
    bind(f)
    depth=U();g("GenTextures",None,I,P)(1,c.byref(depth))
    g("BindTexture",None,U,U)(0x0DE1,depth.value)
    # Packed depth+stencil, core GLES3 (GL_DEPTH24_STENCIL8)
    g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0x88F0,tw,th,0,0x84F9,0x84FA,None)
    for k in (0x2801,0x2800):g("TexParameteri",None,U,U,I)(0x0DE1,k,0x2600)
    g("FramebufferTexture2D",None,U,U,U,U,I)(0x8D40,0x821A,0x0DE1,depth.value,0)
    assert g("CheckFramebufferStatus",U,U)(0x8D40)==0x8CD5
    g("Disable",None,U)(0x0C11)
    g("StencilMask",None,U)(0xff);g("ClearStencil",None,I)(0)
    g("Clear",None,U)(0x0400)
    g("Enable",None,U)(0x0C11)
    g("Scissor",None,I,I,I,I)(x,y,w,h)
    g("ClearStencil",None,I)(1);g("Clear",None,U)(0x0400)
    g("Disable",None,U)(0x0C11)
    g("StencilMask",None,U)(0);g("StencilFunc",None,U,I,U)(0x0202,0,0xff)
    g("StencilOp",None,U,U,U)(0x1E00,0x1E00,0x1E00)
    g("Enable",None,U)(0x0B90)
    return depth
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

# Attach matching depth texture, then read it only via a shader in the fixture.
def attach_depth(f,w,h):
    bind(f); t=U();g("GenTextures",None,I,P)(1,c.byref(t));g("BindTexture",None,U,U)(0x0DE1,t.value)
    g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0x81A6,w,h,0,0x1902,0x1405,None)
    for k in (0x2801,0x2800):g("TexParameteri",None,U,U,I)(0x0DE1,k,0x2600)
    g("FramebufferTexture2D",None,U,U,U,U,I)(0x8D40,0x8D00,0x0DE1,t.value,0)
    assert g("CheckFramebufferStatus",U,U)(0x8D40)==0x8CD5
    return t
def both(src,dst,rect,mask):
    g("BindFramebuffer",None,U,U)(0x8CA8,src.value);g("BindFramebuffer",None,U,U)(0x8CA9,dst.value)
    g("BlitFramebuffer",None,*([I]*8),U,U)(*rect,*rect,mask,0x2600)
    assert not g("GetError",U)()
dprog=g("CreateProgram",U)()
for stage,source in [
 (0x8B31,b"#version 300 es\nvoid main(){vec2 v[3]=vec2[3](vec2(-1,-1),vec2(3,-1),vec2(-1,3));gl_Position=vec4(v[gl_VertexID],0,1);}"),
 (0x8B30,b"#version 300 es\nprecision highp float;precision highp int; uniform sampler2D d;out vec4 col;void main(){uint q=floatBitsToUint(texelFetch(d,ivec2(gl_FragCoord.xy),0).r);col=vec4(float(q&255u),float((q>>8u)&255u),float((q>>16u)&255u),float(q>>24u))/255.;}")]:
 g("AttachShader",None,U,U)(dprog,shader(stage,source))
g("LinkProgram",None,U)(dprog);ok=I();g("GetProgramiv",None,U,U,P)(dprog,0x8B82,c.byref(ok));assert ok.value
def depth_pixels(t,w,h):
 f,out=fb(w,h);bind(f);g("Viewport",None,I,I,I,I)(0,0,w,h)
 g("UseProgram",None,U)(dprog);g("ActiveTexture",None,U)(0x84C0);g("BindTexture",None,U,U)(0x0DE1,t.value)
 g("DrawArrays",None,U,I,I)(4,0,3);p=read(f,w,h)
 g("DeleteFramebuffers",None,I,P)(1,c.byref(f));g("DeleteTextures",None,I,P)(1,c.byref(out));return p

# Native framebuffer views use the same padded physical texture, never expose halo.
sampleprog=g("CreateProgram",U)()
for stage,source in [
 (0x8B31,b"#version 300 es\nvoid main(){vec2 v[3]=vec2[3](vec2(-1,-1),vec2(3,-1),vec2(-1,3));gl_Position=vec4(v[gl_VertexID],0,1);}"),
 (0x8B30,b"#version 300 es\nprecision highp float; uniform sampler2D src;uniform ivec2 origin;uniform ivec2 nativeSize;out vec4 col;void main(){ivec2 p=clamp(ivec2(gl_FragCoord.xy),ivec2(0),nativeSize-1);col=texelFetch(src,p+origin,0);}")]:
 g("AttachShader",None,U,U)(sampleprog,shader(stage,source))
g("LinkProgram",None,U)(sampleprog);ok=I();g("GetProgramiv",None,U,U,P)(sampleprog,0x8B82,c.byref(ok));assert ok.value
sampleOrigin=g("GetUniformLocation",I,U,S)(sampleprog,b"origin")
sampleSize=g("GetUniformLocation",I,U,S)(sampleprog,b"nativeSize")
def sample_native(tex,w,h,x,y,extra=0):
 f,out=fb(w+extra,h+extra);bind(f);g("Viewport",None,I,I,I,I)(0,0,w+extra,h+extra)
 g("UseProgram",None,U)(sampleprog);g("Uniform2i",None,I,I,I)(sampleOrigin,x,y);g("Uniform2i",None,I,I,I)(sampleSize,w,h)
 g("ActiveTexture",None,U)(0x84C0);g("BindTexture",None,U,U)(0x0DE1,tex.value)
 g("DrawArrays",None,U,I,I)(4,0,3);p=read(f,w+extra,h+extra)
 g("DeleteFramebuffers",None,I,P)(1,c.byref(f));g("DeleteTextures",None,I,P)(1,c.byref(out));return p
for line in subprocess.check_output([sys.argv[1]],text=True).splitlines():
 w,h,x,y,tw,th,scale=map(int,line.split())
 native,nt=fb(w,h);nd=attach_depth(native,w,h)
 ax=640;aw=ax+tw;ah=max(th,h);atlas,at=fb(aw,ah);ad=attach_depth(atlas,aw,ah)
 g("UseProgram",None,U)(program)
 draw(native,0,0,w,h);bind(native);g("DepthMask",None,U)(1);g("ClearDepthf",None,F)(0.65);g("Clear",None,U)(0x0100)
 expected=read(native,w,h);expectedDepth=depth_pixels(nd,w,h)
 # Native raster at unchanged origin, one shared attachment for disjoint fringe.
 bind(atlas);g("Disable",None,U)(0x0C11);g("ClearColor",None,F,F,F,F)(0,0,0,1);g("ClearDepthf",None,F)(0.2);g("Clear",None,U)(0x4000|0x0100)
 g("Enable",None,U)(0x0C11);g("Scissor",None,I,I,I,I)(0,0,w,h)
 g("Viewport",None,I,I,I,I)(0,0,w,h);g("UseProgram",None,U)(program);g("Uniform2i",None,I,I,I)(loc,0,0);g("DrawArrays",None,U,I,I)(4,0,3);g("ClearDepthf",None,F)(0.65);g("Clear",None,U)(0x0100)
 g("Viewport",None,I,I,I,I)(ax,0,tw,th);g("Uniform2i",None,I,I,I)(loc,ax+x,y)
 for sx,sy,sw,sh in [(0,0,tw,y),(0,y+h,tw,th-y-h),(0,y,x,h),(x+w,y,tw-x-w,h)]:
  if sw>0 and sh>0:
   g("Scissor",None,I,I,I,I)(ax+sx,sy,sw,sh);g("DrawArrays",None,U,I,I)(4,0,3)
 g("Disable",None,U)(0x0C11)
 actual=read(atlas,aw,ah);view=bytes(v for r in range(h) for v in actual[4*r*aw:4*(r*aw+w)])
 assert view==expected
 depth=depth_pixels(ad,aw,ah);depthView=bytes(v for r in range(h) for v in depth[4*r*aw:4*(r*aw+w)])
 assert depthView==expectedDepth
 assert sample_native(at,w,h,0,0,extra=2)==sample_native(nt,w,h,0,0,extra=2)
 # GPU copy only original active rectangle into native color+depth storage.
 both(atlas,native,(0,0,w,h),0x4000|0x0100)
 assert read(native,w,h)==expected and depth_pixels(nd,w,h)==expectedDepth
 # GPU compose real atlas fringe + original native exact center.
 final,ft=fb(640,480);blit(atlas,final,(ax,0,ax+tw,th),(0,0,640,480));blit(native,final,(0,0,w,h),(x*scale,y*scale,(x+w)*scale,(y+h)*scale))
 image=read(final,640,480)
 for j in range(480):
  for i in range(640):
   color=image[4*(j*640+i):4*(j*640+i)+4]
   assert color[:3]!=b"\0\0\0"
   if x*scale<=i<(x+w)*scale and y*scale<=j<(y+h)*scale:
    sx=(i-x*scale)//scale;sy=(j-y*scale)//scale;assert color==expected[4*(sy*w+sx):4*(sy*w+sx)+4]
 print(f"{w}x{h}: {w*h} native RGB/depth samples exact at origin, clamp/readback exact, genuine exterior and centered {scale}x final")
 for f,t,d in [(native,nt,nd),(atlas,at,ad)]:
  g("DeleteFramebuffers",None,I,P)(1,c.byref(f));g("DeleteTextures",None,I,P)(1,c.byref(t));g("DeleteTextures",None,I,P)(1,c.byref(d))
 g("DeleteFramebuffers",None,I,P)(1,c.byref(final));g("DeleteTextures",None,I,P)(1,c.byref(ft))
