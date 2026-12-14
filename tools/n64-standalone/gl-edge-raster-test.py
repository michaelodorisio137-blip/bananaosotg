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

program = g("CreateProgram", U)()
for stage, source in [
    (0x8B31, b"#version 300 es\nvoid main(){vec2 v[3]=vec2[3](vec2(-1,-1),vec2(3,-1),vec2(-1,3));gl_Position=vec4(v[gl_VertexID],0,1);}"),
    (0x8B30, b"#version 300 es\nprecision highp float;out vec4 col;uniform int factor;void main(){ivec2 p=ivec2(gl_FragCoord.xy)/factor;col=vec4(1.,float(p.x%256)/255.,float(p.y%256)/255.,1.);}")]:
    g("AttachShader", None, U, U)(program, shader(stage, source))
g("LinkProgram", None, U)(program)
ok = I()
g("GetProgramiv", None, U, U, P)(program, 0x8B82, c.byref(ok))
assert ok.value
g("UseProgram", None, U)(program)
location = g("GetUniformLocation", I, U, S)(program, b"factor")

rects = [list(map(int, r.split())) for r in subprocess.check_output([sys.argv[1]], text=True).splitlines()]
def frame(rect, scale):
    width, height = 320 * scale, 240 * scale
    g("Viewport", None, I,I,I,I)(0,0,width,height)
    g("Disable", None,U)(0x0C11)
    g("ClearColor", None,F,F,F,F)(0,0,0,1)
    g("Clear", None,U)(0x4000)
    x,y,r,b = rect
    g("Enable", None,U)(0x0C11)
    g("Scissor", None,I,I,I,I)(x*scale,y*scale,(r-x)*scale,(b-y)*scale)
    g("Uniform1i", None,I,I)(location,scale)
    g("DrawArrays", None,U,I,I)(4,0,3)
    pixels = (c.c_ubyte * (width*height*4))()
    g("ReadPixels", None,I,I,I,I,U,U,P)(0,0,width,height,0x1908,0x1401,pixels)
    assert g("GetError", U)() == 0
    return bytes(pixels)

a, b = [frame(r,1) for r in rects]
x,y,r,bottom = rects[0]
for row in range(240):
    for col in range(320):
        i = 4*(row*320+col)
        if x <= col < r and y <= row < bottom:
            assert a[i:i+4] == b[i:i+4]
        else:
            assert a[i:i+3] == b"\x00\x00\x00" and b[i:i+3] == bytes([255,col%256,row%256])
native = frame(rects[1],2)
# Compare every native output pixel against the required 2x grid. Both
# rendering modes retain the same center and reveal the same logical extent.
for row in range(480):
    s = b[(row//2)*320*4:(row//2+1)*320*4]
    assert native[row*640*4:(row+1)*640*4] == b"".join(s[j:j+4]*2 for j in range(0,len(s),4))
print("OpenGL ES raster test passed: unchanged interior, new edge fragments, exact 640x480 registration")
