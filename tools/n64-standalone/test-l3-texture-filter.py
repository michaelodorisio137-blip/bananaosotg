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
    log=c.create_string_buffer(4096)
    g("GetShaderInfoLog",None,U,I,P,P)(s,4096,None,log)
    assert ok.value, log.value.decode()
    return s

import ast, re
from pathlib import Path
root=Path(sys.argv[1])/"src/Graphics/OpenGLContext/GLSL"
vert=b"#version 300 es\nvoid main(){vec2 v[3]=vec2[3](vec2(-1,-1),vec2(3,-1),vec2(-1,3));gl_Position=vec4(v[gl_VertexID],0,1);}"
tex=g("GenTextures",None,I,P)
handle=U()
tex(1,c.byref(handle))
g("BindTexture",None,U,U)(0x0DE1,handle)
for p in [0x2800,0x2801]:
    g("TexParameteri",None,U,U,I)(0x0DE1,p,0x2600)
px=bytes([0,0,0,255,128,128,128,255,64,64,64,255,255,255,255,255])
g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0x8058,2,2,0,0x1908,0x1401,px)
def macros(src,case,name):
    i=src.index("case "+case+":")
    i=src.index("shaderPart +=",i)
    seg=src[i:src.index("\n\t\t\t\tbreak;",i)]
    s="".join(ast.literal_eval(x) for x in re.findall(r'"(?:\\.|[^"\\])*"',seg))
    return s.replace("MIKE_DEFAULT",name)
for name in ("Fast","Accurate"):
    src=(root/f"glsl_CombinerProgramBuilder{name}.cpp").read_text()
    focus=src[src.index("switch (config.texture.bilinearMode + config.texture.enableHalosRemoval * 2)"):]
    default=macros(focus,"BILINEAR_STANDARD","MIKE_DEFAULT")
    helpers=focus[focus.index("shaderPart +=",focus.index("break;",focus.index("case BILINEAR_STANDARD_WITH_COLOR_BLEEDING_AND_PREMULTIPLIED_ALPHA:"))):]
    first=helpers.index("#define MIKE_THREE")
    begin=helpers.rindex('"',0,first)
    end=helpers.index('shaderPart += R"mike(')
    helper_text="".join(ast.literal_eval(x) for x in re.findall(r'"(?:\\.|[^"\\])*"',helpers[begin:end]))
    runtime=helpers[end:].split('R"mike(',1)[1].split(')mike"',1)[0]
    if name=="Fast":
        setup="vec2 tc=vec2(.4,.45);"
    else:
        setup="vec2 tc[5]=vec2[5](vec2(0,0),vec2(0,1),vec2(1,0),vec2(1,1),vec2(.3,.4));"
    frag=("#version 300 es\nprecision highp float; precision highp int;\nuniform sampler2D tex; out vec4 col;\n"+default+helper_text+runtime+
          "\nvoid main(){"+setup+" TEX_FILTER(col,tex,tc); }").encode()
    program=g("CreateProgram",U)()
    for stage,code in [(0x8B31,vert),(0x8B30,frag)]:
        g("AttachShader",None,U,U)(program,shader(stage,code))
    g("LinkProgram",None,U)(program)
    ok=I()
    g("GetProgramiv",None,U,U,P)(program,0x8B82,c.byref(ok))
    assert ok.value
    g("UseProgram",None,U)(program)
    u=g("GetUniformLocation",I,U,S)(program,b"uMikeFilter")
    assert u>=0
    g("Viewport",None,I,I,I,I)(0,0,1,1)
    out=[]
    for mode in (1,2,3,0):
        g("Uniform1i",None,I,I)(u,mode)
        g("DrawArrays",None,U,I,I)(4,0,3)
        pixel=(c.c_ubyte*4)()
        g("ReadPixels",None,I,I,I,I,U,U,P)(0,0,1,1,0x1908,0x1401,pixel)
        out.append(pixel[0])
    assert out[0]==0 and 60<=out[2]<=67 and 69<=out[1]<=75 and out[3]==out[1],(name,out)
    print(name,"GLES3 point/bilinear/three-point/default pixels",out)
