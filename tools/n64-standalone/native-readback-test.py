"""Compare native RG DS readback with and without the intermediate blit."""
import ctypes as c
import os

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

W, H = 320, 240
READ, DRAW, FRAME = 0x8CA8, 0x8CA9, 0x8D40
COLOR, TEX, RGBA, UBYTE = 0x4000, 0x0DE1, 0x1908, 0x1401
def fbo():
    fid, tid = U(), U()
    g("GenFramebuffers", None, I,P)(1,c.byref(fid))
    g("GenTextures", None, I,P)(1,c.byref(tid))
    g("BindTexture", None, U,U)(TEX,tid)
    g("TexStorage2D", None, U,I,U,I,I)(TEX,1,0x8058,W,H)
    g("BindFramebuffer", None,U,U)(FRAME,fid)
    g("FramebufferTexture2D", None,U,U,U,U,I)(FRAME,0x8CE0,TEX,tid,0)
    assert g("CheckFramebufferStatus", U,U)(FRAME) == 0x8CD5
    return fid
def read(fid, y, h):
    result = (c.c_ubyte * (W*h*4))()
    g("BindFramebuffer", None,U,U)(READ,fid)
    g("ReadPixels", None,I,I,I,I,U,U,P)(0,y,W,h,RGBA,UBYTE,result)
    assert g("GetError", U)() == 0
    return bytes(result)

source, staging = fbo(), fbo()
g("BindFramebuffer", None,U,U)(FRAME,source)
g("ClearColor", None,F,F,F,F)(0.87,0.41,0.13,0.67)
g("Clear", None,U)(COLOR)
g("Enable", None,U)(0x0C11)
for i in range(H):
    x = (i * 67) % W
    g("Scissor", None,I,I,I,I)(x,i,W-x,1)
    g("ClearColor", None,F,F,F,F)(i/255,(239-i)/255,((i*11)%256)/255,(i%7)/6)
    g("Clear", None,U)(COLOR)
g("Disable", None,U)(0x0C11)
g("BindFramebuffer", None,U,U)(READ,source)
g("BindFramebuffer", None,U,U)(DRAW,staging)
g("BlitFramebuffer", None,I,I,I,I,I,I,I,I,U,U)(0,0,W,H,0,0,W,H,COLOR,0x2600)
assert g("GetError", U)() == 0
for y,h in [(0,H),(1,1),(32,19),(111,64),(237,3)]:
    assert read(source,y,h) == read(staging,y,h)
assert len(set(read(source,0,H))) > 200
print("Native 240p readback: full and partial RGBA reads byte-identical to staging blit")

