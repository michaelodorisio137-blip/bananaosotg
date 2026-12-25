#!/usr/bin/env python3
# Executes the actual exterior vertex/fragment shader using GLES3, no mocked pixels.
import ast,ctypes as C,os,sys
from pathlib import Path
os.environ.setdefault("EGL_PLATFORM","surfaceless")
os.environ.setdefault("LIBGL_ALWAYS_SOFTWARE","1")
e=C.CDLL("libEGL.so.1");g=C.CDLL("libGLESv2.so.2")
I=C.c_int;U=C.c_uint;P=C.c_void_p;F=C.c_float;B=C.c_ubyte
def fn(lib,name,ret,*args):
 f=getattr(lib,name);f.restype=ret;f.argtypes=args;return f
def ef(n,r,*a):return fn(e,"egl"+n,r,*a)
def gf(n,r,*a):return fn(g,"gl"+n,r,*a)
def arr(*x):return (I*len(x))(*x)
d=ef("GetDisplay",P,P)(None);a=I();b=I();assert d and ef("Initialize",U,P,C.POINTER(I),C.POINTER(I))(d,C.byref(a),C.byref(b))
assert ef("BindAPI",U,U)(0x30a0)
cfg=P();n=I();assert ef("ChooseConfig",U,P,C.POINTER(I),C.POINTER(P),I,C.POINTER(I))(d,arr(0x3033,1,0x3040,0x40,0x3024,8,0x3023,8,0x3022,8,0x3021,8,0x3038),C.byref(cfg),1,C.byref(n)) and n.value
surf=ef("CreatePbufferSurface",P,P,P,C.POINTER(I))(d,cfg,arr(0x3057,320,0x3056,240,0x3038));ctx=ef("CreateContext",P,P,P,P,C.POINTER(I))(d,cfg,None,arr(0x3098,3,0x3038))
assert surf and ctx and ef("MakeCurrent",U,P,P,P,P)(d,surf,surf,ctx)
source=Path(sys.argv[1]).read_text()
shaders={n.targets[0].id:n.value.value for n in ast.parse(source).body if isinstance(n,ast.Assign) and isinstance(n.targets[0],ast.Name) and n.targets[0].id in {"vertex","fragment"}}
def compile_shader(kind,s):
 sh=gf("CreateShader",U,U)(kind);p=C.c_char_p(s.encode());gf("ShaderSource",None,U,I,C.POINTER(C.c_char_p),C.POINTER(I))(sh,1,C.byref(p),None);gf("CompileShader",None,U)(sh)
 ok=I();gf("GetShaderiv",None,U,U,C.POINTER(I))(sh,0x8b81,C.byref(ok))
 if not ok.value:
  info=C.create_string_buffer(8192);gf("GetShaderInfoLog",None,U,I,C.POINTER(I),P)(sh,len(info),None,info);raise RuntimeError(info.value.decode())
 return sh
program=gf("CreateProgram",U)()
for kind,name in [(0x8b31,"vertex"),(0x8b30,"fragment")]:gf("AttachShader",None,U,U)(program,compile_shader(kind,shaders[name]))
gf("LinkProgram",None,U)(program);ok=I();gf("GetProgramiv",None,U,U,C.POINTER(I))(program,0x8b82,C.byref(ok));assert ok.value
gf("UseProgram",None,U)(program)
def loc(n):return gf("GetUniformLocation",I,U,C.c_char_p)(program,n.encode())
def ui(n,v):gf("Uniform1i",None,I,I)(loc(n),v)
def uf(n,v):gf("Uniform1f",None,I,F)(loc(n),v)
def iv(n,arity,*v):gf("Uniform"+str(arity)+"iv",None,I,I,C.POINTER(I))(loc(n),len(v)//arity,arr(*v))
vao=U();gf("GenVertexArrays",None,I,C.POINTER(U))(1,C.byref(vao));gf("BindVertexArray",None,U)(vao)
textures=(U*5)();gf("GenTextures",None,I,C.POINTER(U))(5,textures)
def bind_tex(unit,internal,w,h,format,typ,data):
 gf("ActiveTexture",None,U)(0x84c0+unit);gf("BindTexture",None,U,U)(0xde1,textures[unit]);gf("TexParameteri",None,U,U,I)(0xde1,0x2801,0x2600);gf("TexParameteri",None,U,U,I)(0xde1,0x2800,0x2600)
 gf("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0xde1,0,internal,w,h,0,format,typ,C.cast(data,P))
 assert gf("GetError",U)()==0
vram=(C.c_uint16*(256*192))()
for i in range(32,64):vram[i]=0x101
for i in range(64,96):vram[i]=0x202
for i in range(1024):vram[0x8000//2+i]=1;vram[0x8800//2+i]=2
bind_tex(0,0x8234,256,192,0x8d94,0x1403,vram)
pal=(B*(512*160*3))()
for y in range(160):
 for n,r,b,g_ in [(0,0,255,0),(1,255,0,0),(2,0,0,255)]:
  i=(y*512+n)*3;pal[i:i+3]=[r,g_,b]
bind_tex(1,0x8051,512,160,0x1907,0x1401,pal)
lines=(I*(4*160*4))();bind_tex(2,0x8d82,4,160,0x8d99,0x1404,lines)
obj=(C.c_uint16*(320*240))();bind_tex(3,0x8234,320,240,0x8d94,0x1403,obj)
window=(C.c_byte*(240*160*4))()
for y in range(160):
 for x in range(240):
  # BG1 only along left edge; BG0 only along right; top center none.
  window[(y*240+x)*4]=2 if x<3 else 1 if x>236 else 0 if y<3 else 63
bind_tex(4,0x8d8e,240,160,0x8d99,0x1400,window)
for n,u in [('vr',0),('pal',1),('lines',2),('objRows',3),('azWindow',4)]:ui(n,u)
ui("azDualPanels",0);ui("azPrimaryPanel",0);ui("objFlags",-1);ui("azAffineFilter",0);uf("azRasterScale",1)
iv("cfg[0]",4,0,0x8000,0,1|2|32,0,0x8800,0,1|2|8|64,0,0,0,0,0,0,0,0)
iv("extra[0]",4,*([0]*16));iv("azAffineRise[0]",4,*([0]*16));iv("azOrder",4,0,1,-1,-1)
iv("disp",4,0,0,0,0);iv("batch",2,0,159);iv("mosaicSize",2,1,1)
gf("Viewport",None,I,I,I,I)(0,0,320,240)
def draw(enabled,effect=0):
 ui("azUseWindow",enabled);iv("blend",4,effect,8,8,16)
 gf("ClearColor",None,F,F,F,F)(1,0,1,1);gf("Clear",None,U)(0x4000);gf("DrawArrays",None,U,I,I)(4,0,24);assert gf("GetError",U)()==0
def pixel(x,y):
 out=(B*4)();gf("ReadPixels",None,I,I,I,I,U,U,P)(x,y,1,1,0x1908,0x1401,out);return tuple(out)
draw(0);assert pixel(5,120)==(255,0,0,255);assert pixel(315,120)==(255,0,0,255);assert pixel(160,120)==(255,0,255,255)
draw(1);assert pixel(5,120)==(0,255,0,255),pixel(5,120);assert pixel(315,120)==(255,0,0,255);assert pixel(160,5)==(0,0,255,255);assert pixel(160,120)==(255,0,255,255)
# Native edge's window effect bit is clear; exterior BG0 remains red despite BLDY max.
draw(1,2);assert pixel(315,120)==(255,0,0,255)
draw(0,2);assert pixel(315,120)==(255,255,255,255)
print("PASS GLES3 actual exterior shader: valid scenery extended, adjacent hardware visibility and effect bits respected; native center untouched")
