/* Draw a multiplicative mask on the exact panel back buffer, before swap.
 * Use the current SDL context's own symbols; never map or resample scanout. */
typedef unsigned AZU;
typedef int AZI;
typedef unsigned char AZB;
static struct {
 const unsigned char* (*GetString)(AZU);
 void (*GetIntegerv)(AZU,AZI*); void (*GetBooleanv)(AZU,AZB*);
 AZB (*IsEnabled)(AZU); void (*Enable)(AZU); void (*Disable)(AZU);
 void (*BindFramebuffer)(AZU,AZU); void (*Viewport)(AZI,AZI,AZI,AZI);
 void (*ColorMask)(AZB,AZB,AZB,AZB); void (*BlendEquationSeparate)(AZU,AZU);
 void (*BlendFuncSeparate)(AZU,AZU,AZU,AZU); void (*UseProgram)(AZU);
 void (*GenVertexArrays)(AZI,AZU*); void (*BindVertexArray)(AZU);
 void (*DrawArrays)(AZU,AZI,AZI);
 AZU (*CreateShader)(AZU); void (*ShaderSource)(AZU,AZI,const char* const*,const AZI*);
 void (*CompileShader)(AZU); void (*GetShaderiv)(AZU,AZU,AZI*);
 void (*DeleteShader)(AZU); AZU (*CreateProgram)(void); void (*AttachShader)(AZU,AZU);
 void (*LinkProgram)(AZU); void (*GetProgramiv)(AZU,AZU,AZI*); void (*DeleteProgram)(AZU);
} azgl;
static AZU mask_program,mask_vao;
static SDL_GLContext mask_context;
static int mask_style(void) {
    const char* s=getenv("AZEEZ_DISPLAY_SHADER");
    return s&&!strcmp(s,"lcd_grid")?1:s&&!strcmp(s,"scanlines")?2:0;
}
static int mask_init(int mode) {
#define GET(name) do {azgl.name=SDL_GL_GetProcAddress("gl" #name); if(!azgl.name)return 0;} while(0)
    GET(GetString);GET(GetIntegerv);GET(GetBooleanv);GET(IsEnabled);GET(Enable);GET(Disable);
    GET(BindFramebuffer);GET(Viewport);GET(ColorMask);GET(BlendEquationSeparate);GET(BlendFuncSeparate);
    GET(UseProgram);GET(GenVertexArrays);GET(BindVertexArray);GET(DrawArrays);
    GET(CreateShader);GET(ShaderSource);GET(CompileShader);GET(GetShaderiv);GET(DeleteShader);
    GET(CreateProgram);GET(AttachShader);GET(LinkProgram);GET(GetProgramiv);GET(DeleteProgram);
#undef GET
    const char* ver=(const char*)azgl.GetString(0x1F02);
    const int es=ver&&strstr(ver,"OpenGL ES")!=NULL;
    const char *vs="void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.0-1.0,0,1);}";
    const char *fs=mode==1
      ? "out vec4 c;void main(){ivec2 p=ivec2(gl_FragCoord.xy);c=vec4(vec3((p.x&1)!=0||(p.y&1)==0?0.875:1.0),1.0);}"
      : "out vec4 c;void main(){c=vec4(vec3((int(gl_FragCoord.y)&1)==0?0.75:1.0),1.0);}";
    AZU v=azgl.CreateShader(0x8B31),f=azgl.CreateShader(0x8B30);
    AZI ok1=0,ok2=0;
    const char *prefix=es?"#version 300 es\nprecision highp float;precision highp int;\n":"#version 330 core\n";
    const char *vv[]={prefix,vs},*ff[]={prefix,fs};
    azgl.ShaderSource(v,2,vv,NULL);azgl.CompileShader(v);azgl.GetShaderiv(v,0x8B81,&ok1);
    azgl.ShaderSource(f,2,ff,NULL);azgl.CompileShader(f);azgl.GetShaderiv(f,0x8B81,&ok2);
    AZU p=0;
    if(ok1&&ok2){
        p=azgl.CreateProgram();azgl.AttachShader(p,v);azgl.AttachShader(p,f);
        azgl.LinkProgram(p);azgl.GetProgramiv(p,0x8B82,&ok1);
        if(!ok1){azgl.DeleteProgram(p);p=0;}
    }
    azgl.DeleteShader(v);azgl.DeleteShader(f);
    if(!p)return 0;
    azgl.GenVertexArrays(1,&mask_vao);
    if(!mask_vao){azgl.DeleteProgram(p);return 0;}
    mask_program=p;
    return 1;
}
static void draw_mask(SDL_Window* w) {
    static int mode=-1;
    if(mode<0)mode=mask_style();
    if(!mode)return;
    int width=0,height=0;
    SDL_GL_GetDrawableSize(w,&width,&height);
    if(width!=640||height!=480)return;
    SDL_GLContext ctx=SDL_GL_GetCurrentContext();
    if(!ctx)return;
    if(ctx!=mask_context){
        mask_context=ctx;mask_program=mask_vao=0;
        if(!mask_init(mode)) fprintf(stderr,"AZN64 display style: GLES3 mask unavailable\n");
    }
    if(!mask_program)return;
    AZI prog,vao,fb,view[4],sf,df,sa,da,eq,ea;
    AZB color[4];
    const AZU caps[]={0x0BE2,0x0B71,0x0C11,0x0B90,0x0B44,0x8C89}; /* blend/depth/scissor/stencil/cull/discard */
    AZB on[sizeof caps/sizeof caps[0]];
    for(size_t i=0;i<sizeof on;++i){on[i]=azgl.IsEnabled(caps[i]);if(i&&on[i])azgl.Disable(caps[i]);}
    azgl.GetIntegerv(0x8B8D,&prog);azgl.GetIntegerv(0x85B5,&vao);azgl.GetIntegerv(0x8CA6,&fb);
    azgl.GetIntegerv(0x0BA2,view);azgl.GetBooleanv(0x0C23,color);
    azgl.GetIntegerv(0x80C9,&sf);azgl.GetIntegerv(0x80C8,&df);
    azgl.GetIntegerv(0x80CB,&sa);azgl.GetIntegerv(0x80CA,&da);
    azgl.GetIntegerv(0x8009,&eq);azgl.GetIntegerv(0x883D,&ea);
    azgl.BindFramebuffer(0x8CA9,0);azgl.Viewport(0,0,640,480);
    azgl.ColorMask(1,1,1,0);azgl.Enable(0x0BE2);
    azgl.BlendEquationSeparate(0x8006,0x8006);
    azgl.BlendFuncSeparate(0,0x0300,0,1); /* destination RGB *= mask */
    azgl.UseProgram(mask_program);azgl.BindVertexArray(mask_vao);azgl.DrawArrays(4,0,3);
    azgl.BindVertexArray(vao);azgl.UseProgram(prog);
    azgl.BlendFuncSeparate(sf,df,sa,da);azgl.BlendEquationSeparate(eq,ea);
    azgl.ColorMask(color[0],color[1],color[2],color[3]);
    azgl.Viewport(view[0],view[1],view[2],view[3]);azgl.BindFramebuffer(0x8CA9,fb);
    if(!on[0])azgl.Disable(caps[0]);
    for(size_t i=1;i<sizeof on;++i)if(on[i])azgl.Enable(caps[i]);
}
