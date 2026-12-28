#!/usr/bin/env python3
"""Run the production exterior GLSL via EGL/Mesa, with synthetic palette/map data."""
import ctypes as C, re, ast, sys, os
os.environ.setdefault('EGL_PLATFORM','surfaceless')
E=C.CDLL('libEGL.so.1'); G=C.CDLL('libGLESv2.so.2')
I=C.c_int; U=C.c_uint; P=C.c_void_p; F=C.c_float; S=C.c_char_p
def fn(lib,name,ret,*args):
 f=getattr(lib,name); f.restype=ret; f.argtypes=args; return f
eglGetDisplay=fn(E,'eglGetDisplay',P,P); init=fn(E,'eglInitialize',U,P,P,P); choose=fn(E,'eglChooseConfig',U,P,P,P,I,P); bind=fn(E,'eglBindAPI',U,U); surf=fn(E,'eglCreatePbufferSurface',P,P,P,P); ctx=fn(E,'eglCreateContext',P,P,P,P,P); current=fn(E,'eglMakeCurrent',U,P,P,P,P)
d=eglGetDisplay(None); assert d and init(d,None,None)
assert bind(0x30a0)
cfg=P(); n=I(); attrs=(I*9)(0x3033,1,0x3040,0x40,0x3024,8,0x3023,8,0x3038)
assert choose(d,attrs,C.byref(cfg),1,C.byref(n)) and n.value
surface=surf(d,cfg,(I*5)(0x3057,640,0x3056,480,0x3038)); context=ctx(d,cfg,None,(I*3)(0x3098,3,0x3038));assert surface and context and current(d,surface,surface,context)
def g(name,restype=None,*argtypes):return fn(G,'gl'+name,restype,*argtypes)
create=g('CreateShader',U,U); src=g('ShaderSource',None,U,I,P,P); comp=g('CompileShader',None,U); shiv=g('GetShaderiv',None,U,U,P); shlog=g('GetShaderInfoLog',None,U,I,P,P)
def shader(kind,s):
 h=create(kind); b=S(s.encode());src(h,1,C.byref(b),None);comp(h);ok=I();shiv(h,0x8b81,C.byref(ok))
 if not ok.value:
  msg=C.create_string_buffer(4096);shlog(h,4096,None,msg);raise RuntimeError(msg.value)
 return h
raw=open(sys.argv[1]).read()
def extract(which):
 t=raw.split('const char* '+which+'=')[1].split(';\n',1)[0]
 return ''.join(ast.literal_eval(x) for x in re.findall(r'"(?:[^"\\]|\\.)*"',t))
p=g('CreateProgram',U)()
attach=g('AttachShader',None,U,U)
attach(p,shader(0x8b31,extract('vsSource')));attach(p,shader(0x8b30,extract('fsSource')))
g('LinkProgram',None,U)(p);ok=I();g('GetProgramiv',None,U,U,P)(p,0x8b82,C.byref(ok));assert ok.value
g('UseProgram',None,U)(p)
loc=g('GetUniformLocation',I,U,S)
def seti(name,*v):
 l=loc(p,name.encode());assert l>=0,name
 g('Uniform'+str(len(v))+'i',None,I,*([I]*len(v)))(l,*v)
def setv(name,vals):
 l=loc(p,name.encode());assert l>=0,name
 g('Uniform4iv',None,I,I,P)(l,len(vals)//4,(I*len(vals))(*vals))
def setf(name,v):g('Uniform1f',None,I,F)(loc(p,name.encode()),v)
gen=g('GenTextures',None,I,P); act=g('ActiveTexture',None,U); bt=g('BindTexture',None,U,U); ti=g('TexImage2D',None,U,I,I,I,I,I,U,U,P); param=g('TexParameteri',None,U,U,I)
def texture(unit,name,internal,w,h,fmt,typ,data):
 o=U();gen(1,C.byref(o));act(0x84c0+unit);bt(0xde1,o);param(0xde1,0x2801,0x2600);param(0xde1,0x2800,0x2600)
 ti(0xde1,0,internal,w,h,0,fmt,typ,data);seti(name,unit)
 return o
# VRAM words: tile 0 color 3 everywhere; tilemap 0 uses tile 0.
v=(C.c_uint16*(256*192))()
for k in range(16):v[k]=0x3333
texture(0,'vr',0x8234,256,192,0x8d94,0x1403,v)
pal=(C.c_ubyte*(512*160*4))()
for y in range(160):
 for n,col in enumerate(((0,0,0),(255,0,0),(0,255,0),(0,0,255))):
  o=(y*512+n)*4;pal[o:o+4]=(*col,255)
texture(1,'pal',0x8058,512,160,0x1908,0x1401,pal)
texture(2,'lines',0x8d82,4,160,0x8d99,0x1404,(I*(4*160*4))())
texture(3,'objRows',0x8234,320,240,0x8d94,0x1403,(C.c_uint16*(320*240))())
texture(4,'azWindow',0x8233,1,1,0x8d94,0x1402,(C.c_int16*1)(63))
texture(5,'azDkcMap',0x8232,320,240,0x8d94,0x1401,(C.c_ubyte*(320*240))())
tm=(C.c_uint16*(320*240*4))(*([65535]*(320*240*4)))
for y in range(240):
 for x in range(320):
  o=4*(y*320+x)
  if x<12:tm[o]=1
  elif x<24:tm[o]=0;tm[o+1]=2
texture(6,'azTitleMap',0x8d76,320,240,0x8d99,0x1403,tm)
# GL_RGBA16UI is 0x8D76; both worlds share existing palette/priority compositor.
seti('azNativeY',40);seti('azDualPanels',0);seti('azPrimaryPanel',0);seti('disp',0,0,0,0);seti('blend',0,0,0,0);seti('batch',0,159);seti('mosaicSize',1,1);seti('azAffineFilter',0);seti('azSceneHudMask',0);seti('azDkcMapValid',0);seti('azTitleAffine',0);seti('azUseWindow',0);seti('objFlags',-1);setv('cfg[0]',[0,2048,0,1,0,2048,0,9,0,0,0,0,0,0,0,0]);setv('extra[0]',[0,0,0,1,0,0,0,1,0,0,0,0,0,0,0,0]);setv('azAffineRise[0]',[0]*16);setv('azOrder',[0,1,-1,-1]);setf('azRasterScale',2)
vao=U();g('GenVertexArrays',None,I,P)(1,C.byref(vao));g('BindVertexArray',None,U)(vao)
g('Viewport',None,I,I,I,I)(0,0,640,480)
clearcolor=g('ClearColor',None,F,F,F,F);clear=g('Clear',None,U);draw=g('DrawArrays',None,U,I,I);read=g('ReadPixels',None,I,I,I,I,U,U,P)
def render(enabled):
 seti('azTitleMapValid',enabled);clearcolor(1,1,1,1);clear(0x4000);draw(4,0,24);out=(C.c_ubyte*(640*480*4))();read(0,0,640,480,0x1908,0x1401,out);return bytes(out)
def px(img,x,y):return img[(y*640+x)*4:(y*640+x)*4+3]
on=render(15);off=render(0)
for y in range(480):
 for x in range(640):
  center=80<=x<560 and 80<=y<400
  e=bytes((255,255,255) if center else (255,0,0) if x<24 else (0,255,0) if x<48 else (0,0,255))
  assert px(on,x,y)==e,(x,y,px(on,x,y),e)
  e2=bytes((255,255,255) if center else (0,0,255))
  assert px(off,x,y)==e2,(x,y,px(off,x,y),e2)
# Disabled title layer must take ordinary VRAM path, even with nonzero stale atlas data.
only0=render(1);only1=render(2)
for yy in range(480):
 for xx in range(640):
  center=80<=xx<560 and 80<=yy<400
  assert px(only0,xx,yy)==bytes((255,255,255) if center else (255,0,0) if xx<24 else (0,0,255))
  assert px(only1,xx,yy)==bytes((255,255,255) if center else (0,0,255))
assert g('GetError',U)()==0
print('PASS: layer-mask shader gate, stale atlas ignored on unselected layers.')
print('PASS: production GLES exterior shader, 307,200 exact pixels each on/off; per-layer priority, transparency, fallback and untouched center at 480p.')
# Identity affine foreground (BG2) route as used by Klonoa. Use a title
# palette index for left 24 pixels and transparent next 24. Remaining
# exterior must equal the ordinary affine sampling path.
for y in range(240):
 for x in range(320):
  o=4*(y*320+x);tm[o:o+4]=(65535,65535,1 if x<12 else 0 if x<24 else 65535,65535)
act(0x84c0+6);g('TexSubImage2D',None,U,I,I,I,I,I,U,U,P)(0xde1,0,0,0,320,240,0x8d99,0x1403,tm)
seti('disp',1,0,0,0);setv('azOrder',[2,-1,-1,-1]);setv('cfg[0]',[0,0,0,0,0,0,0,0,0,2048,1,5,0,0,0,0]);seti('azTitleAffine',1)
on=render(4);off=render(0)
for y in range(480):
 for x in range(640):
  e=bytes((255,0,0) if x<24 else (0,0,0) if x<48 else px(off,x,y))
  assert px(on,x,y)==e,(x,y,px(on,x,y),e)
assert g('GetError',U)()==0
print('PASS: identity affine BG2 title map; 307,200 exact pixels, non-title fallback unchanged.')
# Reproduce SMA2 WINOUT: backdrop is an authored color and BLDCNT targets
# backdrop for complete blackening, while WINOUT disables color effects.
for y in range(160):
 o=y*512*4;pal[o:o+4]=(104,144,216,255)
act(0x84c0+1);g('TexSubImage2D',None,U,I,I,I,I,I,U,U,P)(0xde1,0,0,0,512,160,0x1908,0x1401,pal)
seti('disp',0,0,0,1);seti('blend',3,0,0,16);seti('azTitleAffine',0);setv('azOrder',[-1,-1,-1,-1])
seti('azUseWindow',1);old=render(0)
seti('azUseWindow',64|31);new=render(0)
for y in range(480):
 for x in range(640):
  center=80<=x<560 and 80<=y<400
  assert px(old,x,y)==bytes((255,255,255) if center else (0,0,0)),(x,y,px(old,x,y))
  assert px(new,x,y)==bytes((255,255,255) if center else (104,144,216)),(x,y,px(new,x,y))
assert g('GetError',U)()==0
print('PASS: SMA2 WINOUT mask preserves hardware backdrop and native center on GPU, 307,200 pixels.')

# Actual native-origin rule: 80 top logical rows, 0 bottom margin.
seti('azNativeY',80);seti('azUseWindow',64|31);anchored=render(0)
for y in range(480):
 for x in range(640):
  center=80<=x<560 and 160<=y<480
  assert px(anchored,x,y)==bytes((255,255,255) if center else (104,144,216)),(x,y,px(anchored,x,y))
print('PASS: variable native Y=80 with 240x160 native center preserved.')
