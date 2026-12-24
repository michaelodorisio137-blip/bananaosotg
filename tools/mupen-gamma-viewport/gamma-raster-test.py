"""Live Buck Bumble bounds regression with actual gamma and copy shader source."""
import pathlib,sys,re,ast,ctypes as c
root=pathlib.Path(sys.argv[1])
fixture=pathlib.Path(__file__).parent.parent/'mupen-adaptive-viewport/disjoint-atlas-raster-test.py'
exec(fixture.read_text().split('# Attach matching depth texture')[0])
src=(root/'GLideN64/src/Graphics/OpenGLContext/GLSL/glsl_SpecialShadersFactory.cpp').read_text()
def body(section):
 return ''.join(ast.literal_eval(m) for m in re.findall(r'"(?:\\.|[^"\\])*"',section))
gamma=body(src.split('class GammaCorrection : public ShaderPart',1)[1].split('class TextDraw',1)[0])
copy=body(src.split('class TexrectUpscaleCopy : public ShaderPart',1)[1].split('} else {',1)[1].split('class ',1)[0])
assert 'fragColor.rgb *= uMikePresentationGain;' in gamma and 'fragColor.rgb *= uMikePresentationGain;' in copy
vert=b'''#version 300 es
out mediump vec2 vTexCoord0;uniform vec4 texRect;
void main(){vec2 p[4]=vec2[4](vec2(0,0),vec2(1,0),vec2(0,1),vec2(1,1));vec2 q=p[gl_VertexID];gl_Position=vec4(q*2.-1.,0.,1.);vTexCoord0=mix(texRect.xy,texRect.zw,q);}'''
def compile_prog(body):
 frag=('#version 300 es\nprecision mediump float;\n#define IN in\n#define OUT out\n#define texture2D texture\n'+body+'}\n').encode()
 p=g('CreateProgram',U)()
 for st,shader_src in [(0x8B31,vert),(0x8B30,frag)]:g('AttachShader',None,U,U)(p,shader(st,shader_src))
 g('LinkProgram',None,U)(p)
 ok=I();g('GetProgramiv',None,U,U,P)(p,0x8B82,c.byref(ok));assert ok.value
 return p
pg,pc=compile_prog(gamma),compile_prog(copy)
def upload(t,w,h,data):
 g('BindTexture',None,U,U)(0x0DE1,t.value)
 pixels=(c.c_ubyte*len(data)).from_buffer_copy(data)
 g('TexSubImage2D',None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0,0,w,h,0x1908,0x1401,pixels)
def pass_rect(prog,tex,target,ts,ss,ds,gain):
 bind(target);g('UseProgram',None,U)(prog)
 g('ActiveTexture',None,U)(0x84C0);g('BindTexture',None,U,U)(0x0DE1,tex.value)
 for k in (0x2801,0x2800):g('TexParameteri',None,U,U,I)(0x0DE1,k,0x2600)
 loc=lambda n:g('GetUniformLocation',I,U,S)(prog,n.encode())
 g('Uniform1i',None,I,I)(loc('uTex0'),0)
 g('Uniform1f',None,I,F)(loc('uMikePresentationGain'),gain)
 if prog==pg:g('Uniform1f',None,I,F)(loc('uGammaCorrectionLevel'),2.0)
 g('Uniform4f',None,I,F,F,F,F)(loc('texRect'),ss[0]/ts[0],ss[1]/ts[1],ss[2]/ts[0],ss[3]/ts[1])
 g('Viewport',None,I,I,I,I)(*ds);g('DrawArrays',None,U,I,I)(5,0,4)
 assert not g('GetError',U)()
w,h=320,240
# Actual disjoint atlas offset: native storage at 0; presentation canvas at 640.
af,at=fb(960,240);nf,nt=fb(w,h);gf,gt=fb(w,h);ref,rt=fb(640,480);out,ot=fb(640,480)
native=bytes(v for y in range(h) for x in range(w) for v in ((x*3+y)%256,(x+y*5)%256,(x+2*y)%256,255))
atlas=bytes(v for y in range(h) for x in range(960) for v in (((x+7)%253)+1,((y+21)%253)+1,127,255))
upload(nt,w,h,native);upload(at,960,240,atlas)
pass_rect(pg,nt,gf,(w,h),(0,0,w,h),(0,0,w,h),1)
native_gamma=read(gf,w,h)
for gain in (1.,.5,0.):
 pass_rect(pg,at,ref,(960,240),(640,0,960,240),(0,0,640,480),gain)
 expected_exterior=read(ref,640,480)
 pass_rect(pg,at,out,(960,240),(640,0,960,240),(0,0,640,480),gain)
 pass_rect(pc,gt,out,(w,h),(10,16,310,224),(20,32,600,416),gain)
 image=read(out,640,480)
 ext=central=0
 for y in range(480):
  for x in range(640):
   ix=4*(y*640+x);rgb=image[ix:ix+3]
   if 20<=x<620 and 32<=y<448:
    c0=4*((y//2)*w+x//2)
    # Compare to the existing pointwise gamma framebuffer and 2x copy.
    for i in range(3):
     assert abs(rgb[i]-round(native_gamma[c0+i]*gain))<=1,(x,y,rgb,native_gamma[c0:c0+3],gain)
    central+=1
   else:
    assert rgb==expected_exterior[ix:ix+3]
    ext+=1
 assert central==249600 and ext==57600
 if gain==0:assert all(image[i]==0 for i in range(len(image)) if i%4!=3)
 print(f'PASS gain={gain} native center 300x208 exact 2x; {ext} real exterior output pixels; gamma and fade preserved')
