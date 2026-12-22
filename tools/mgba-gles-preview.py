#!/usr/bin/env python3
"""Experimental Switch-style mGBA GLES3 libretro bridge, separate from stock."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
def rep(rel,a,b):
    p=root/rel
    s=p.read_text()
    if s.count(a)!=1: raise SystemExit("GPU anchor mismatch: "+rel+" "+repr(a))
    p.write_text(s.replace(a,b,1))

rep("CMakeLists.txt",
    'target_link_libraries(${BINARY_NAME}_libretro ${OS_LIB})'.replace('\\',''),
    '''target_link_libraries(${BINARY_NAME}_libretro ${OS_LIB})
    find_library(AZ_GLES_LIBRARY NAMES GLESv2 REQUIRED)
    target_compile_definitions(${BINARY_NAME}_libretro PRIVATE BUILD_GLES3)
    target_link_libraries(${BINARY_NAME}_libretro ${AZ_GLES_LIBRARY})'''.replace('\\',''))
p="src/platform/libretro/libretro.c"
rep(p,'#include "libretro.h"','#include "libretro.h"\n#include <GLES3/gl3.h>')
rep(p,"static struct mCore* core;\n","static struct mCore* core;\n"+r'''
/* A distinct opt-in hardware core. The existing software viewport core is
 * untouched. GPU texture is owned by this bridge, never read back per frame.
 * The expanded exterior is rendered from live VRAM on the GPU. */
extern GLuint azGbaExteriorFramebuffer(void);
static struct retro_hw_render_callback azHW;
static GLuint azTex, azReadFbo;
static bool azRequested, azActive, azStarted;
int azGbaAffineFilter;
static bool azL3Held;
static void azContextDestroy(void) {
    if (azActive && core) {
        mCoreConfigSetIntValue(&core->config,"hwaccelVideo",0);
        if (azStarted) core->reloadConfigOption(core,"hwaccelVideo",NULL);
        core->setVideoGLTex(core,(unsigned)-1);
    }
    if (azReadFbo) glDeleteFramebuffers(1,&azReadFbo);
    if (azTex) glDeleteTextures(1,&azTex);
    azReadFbo=azTex=0;
    azActive=false;
}
static void azContextReset(void) {
    if (!core || !azRequested) return;
    glGenTextures(1,&azTex);
    glGenFramebuffers(1,&azReadFbo);
    if (!azTex || !azReadFbo) { azContextDestroy(); return; }
    core->setVideoGLTex(core,azTex);
    mCoreConfigSetIntValue(&core->config,"videoScale",2);
    mCoreConfigSetIntValue(&core->config,"hwaccelVideo",1);
    azActive=true;
    if (azStarted) {
        core->reloadConfigOption(core,"hwaccelVideo",&core->config);
        core->reloadConfigOption(core,"videoScale",&core->config);
    }
}
static void azPresent(void) {
    GLuint target=(GLuint)azHW.get_current_framebuffer();
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,target);
    glViewport(0,0,640,480);
    GLuint exterior=azGbaExteriorFramebuffer();
    if (exterior) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER,exterior);
        glBlitFramebuffer(0,0,640,480,0,480,640,0,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    } else {
        glClearColor(0,0,0,1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER,azReadFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,azTex,0);
    if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE) {
        /* mGBA output has row zero at GL y=0. Flip for the libretro FBO. */
        glBlitFramebuffer(0,0,480,320,80,400,560,80,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    }
    /* The GL2 frontend binds its frame texture before restoring render state.
     * mGBA's finalizer leaves unit 8 active; hand back unit 0 and clean state
     * to avoid the normal gameplay shader sampling an unrelated texture. */
    glBindFramebuffer(GL_FRAMEBUFFER,target);
    glActiveTexture(GL_TEXTURE0);
    glBindSampler(0,0);
    glBindTexture(GL_TEXTURE_2D,0);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER,0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_RASTERIZER_DISCARD);
    glUseProgram(0);
    videoCallback(RETRO_HW_FRAME_BUFFER_VALID,640,480,0);
}
''')
rep(p,'\tinfo->library_name = projectName;','\tinfo->library_name = "mGBA GLES3 RGDS (experimental)";')
rep(p,'\tinfo->geometry.max_height = height;','''\tinfo->geometry.max_height = height;
    if (azRequested) {
        info->geometry.base_width=info->geometry.max_width=640;
        info->geometry.base_height=info->geometry.max_height=480;
        info->geometry.aspect_ratio=4.0/3.0;
    }''')
rep(p,'    core->reset(core);\n\t_setupMaps(core);','    core->reset(core);\n    azStarted=true;\n\t_setupMaps(core);')
rep(p,'\tcore->runFrame(core);\n\tunsigned width, height;','\tcore->runFrame(core);\n\tunsigned width, height;')
rep(p,'\tif (!skipFrame) {\n#if defined(COLOR_16_BIT) && defined(COLOR_5_6_5)','''    if (azActive) {
        if (!skipFrame) azPresent();
        else videoCallback(NULL,640,480,0);
    } else if (!skipFrame) {
#if defined(COLOR_16_BIT) && defined(COLOR_5_6_5)''')
rep(p,'\tcore->loadROM(core, rom);\n\tdeferredSetup = true;','''\tcore->loadROM(core, rom);
    azRequested=azActive=azStarted=false;
    if (core->platform(core)==mPLATFORM_GBA && core->supportsFeature(core,mCORE_FEATURE_OPENGL)) {
        memset(&azHW,0,sizeof(azHW));
        azHW.context_type=RETRO_HW_CONTEXT_OPENGLES3;
        azHW.version_major=3;
        azHW.version_minor=0;
        azHW.context_reset=azContextReset;
        azHW.context_destroy=azContextDestroy;
        azHW.bottom_left_origin=true;
        azRequested=true;
        if (!environCallback(RETRO_ENVIRONMENT_SET_HW_RENDER,&azHW)) azRequested=false;
    }
\tdeferredSetup = true;''')
rep(p,'\tmCoreConfigDeinit(&core->config);\n\tcore->deinit(core);','''    azContextDestroy();
    azRequested=azStarted=false;
\tmCoreConfigDeinit(&core->config);
\tcore->deinit(core);
    core=NULL;''')


# A dedicated background-only extension pass runs at the same batch boundary as
# upstream's renderer, sharing its VRAM and scanline palette textures. Never
# enlarge the emulated LCD, VRAM stride, sprite budget or timing.
import json
vertex=r"""#version 300 es
uniform int azDualPanels;
uniform int azPrimaryPanel;
void main() {
    const vec4 rects[4]=vec4[4](vec4(0,0,320,40),vec4(0,200,320,240),vec4(0,40,40,200),vec4(280,40,320,200));
    const vec2 corners[6]=vec2[6](vec2(0,0),vec2(1,0),vec2(0,1),vec2(0,1),vec2(1,0),vec2(1,1));
    int i=gl_VertexID/6;
    float primaryY=float(azPrimaryPanel*240);
    vec4 r;
    if(i<4) r=rects[i]+vec4(0,primaryY,0,primaryY);
    else {
        float secondY=float((1-azPrimaryPanel)*240);
        r=vec4(0,secondY,320,secondY+240.0);
    }
    vec2 p=mix(r.xy,r.zw,corners[gl_VertexID%6]);
    gl_Position=vec4(p/vec2(160.0,120.0*float(1+azDualPanels))-1.0,0,1);
}
"""
fragment=r"""#version 300 es
precision highp float;
precision highp int;
precision highp usampler2D;
precision highp isampler2D;
uniform usampler2D vr;
uniform sampler2D pal;
uniform isampler2D lines;
uniform usampler2D objRows;
uniform int objFlags; // -1 off, otherwise target bits
uniform ivec4 cfg[4]; // char base in bytes, map base in bytes, size, flags
uniform ivec4 extra[4]; // enabledAtY, dmx, dmy, mosaic
uniform ivec4 azAffineRise[4]; // 8-row delta: dx, dy, sx, sy
uniform ivec4 azOrder; // front-to-back eligible backgrounds
uniform ivec4 disp; // mode, frame select, forced blank, backdrop blend flags
uniform ivec4 blend; // effect, a, b, brightness
uniform ivec2 batch;
uniform ivec2 mosaicSize;
uniform int azAffineFilter;
uniform float azRasterScale;
uniform int azPrimaryPanel;
out vec4 color;
int rd16(int a) {
    if(a<0 || a>=98304) return 0;
    int h=a>>1;
    return int(texelFetch(vr,ivec2(h&255,h>>8),0).r);
}
int rd8(int a) { return (rd16(a) >> (8*(a&1))) & 255; }
vec3 palette(int p,int y) { return texelFetch(pal,ivec2(p,y),0).rgb; }
bool azAffineTexel(ivec4 b,int mode,ivec2 q,int y,out vec3 c) {
    if(mode<=2) {
        int sz=128<<b.z;
        if((b.w&4)!=0)q &= ivec2(sz-1);
        if(any(lessThan(q,ivec2(0))) || any(greaterThanEqual(q,ivec2(sz))))return false;
        int m=(b.y+(q.y>>3)*(sz>>3)+(q.x>>3))&65535;
        int a=b.x+rd8(m)*64+(q.y&7)*8+(q.x&7);
        if(a>=65536)return false;
        int n=rd8(a);if(n==0)return false;
        c=palette(n,y);return true;
    }
    ivec2 sz=mode==5?ivec2(160,128):ivec2(240,160);
    if(any(lessThan(q,ivec2(0)))||any(greaterThanEqual(q,sz)))return false;
    int a=(mode!=3 && disp.y!=0?40960:0)+ (q.y*sz.x+q.x)*(mode==4?1:2);
    if(mode==4) {c=palette(rd8(a),y);return true;}
    int n=rd16(a);
    c=vec3(float(n&31),float((n>>5)&31),float((n>>10)&31))/31.0;
    return true;
}
bool sampleBg(int i,vec2 pos,int y,out vec3 c) {
    ivec4 b=cfg[i], e=extra[i];
    int mode=disp.x;
    if ((b.w&1)==0 || y<e.x) return false;
    bool text=mode==0 || (mode==1 && i<2);
    if (!text && (i<2 || (i==3 && mode!=2))) return false;
    if(mode>5) return false;
    ivec4 l=texelFetch(lines,ivec2(i,y),0);
    if(e.w!=0) {
        pos=floor(pos/vec2(mosaicSize))*vec2(mosaicSize);
    }
    if(text) {
        ivec2 q=ivec2(floor(pos))+ivec2(l.x&511,(l.x>>12)&511);
        q &= ivec2((b.z&1)!=0?511:255,(b.z&2)!=0?511:255);
        int page=(q.x>>8)+(q.y>>8)*((b.z&1)!=0?2:1);
        int m=(b.y+page*2048+2*(((q.y&255)>>3)*32+((q.x&255)>>3)))&65535;
        int t=rd16(m);
        int x=q.x&7, yy=q.y&7;
        if((t&1024)!=0)x=7-x;
        if((t&2048)!=0)yy=7-yy;
        int a=b.x+(t&1023)*((b.w&2)!=0?64:32)+yy*((b.w&2)!=0?8:4)+((b.w&2)!=0?x:x/2);
        if(a>=65536)return false;
        int n=rd8(a);
        if((b.w&2)==0) { n=(n>>((x&1)*4))&15; if(n!=0)n+=((t>>12)&15)*16; }
        if(n==0)return false;
        c=palette(n,y);return true;
    }
    // Each line uses the original live 8.8 origin and horizontal coefficients.
    // The vertical component extrapolates only outside the original LCD.
    float beyond = pos.y-float(y);
    vec4 rise=vec4(0.0);
    if(y==159 && pos.y>=160.0 && e.w==0)
        rise=vec4(azAffineRise[i])*(min(beyond,40.0)/8.0);
    vec2 advance=(rise.z!=0.0 || rise.w!=0.0 || rise.x!=0.0 || rise.y!=0.0)
        ? rise.zw+max(0.0,beyond-40.0)*vec2(e.yz) : beyond*vec2(e.yz);
    vec2 uv=(vec2(l.zw)+pos.x*(vec2(l.xy)+rise.xy)+advance)/256.0;
    ivec2 q=ivec2(floor(uv));
    if(!azAffineTexel(b,mode,q,y,c))return false;
    if(azAffineFilter!=0 && e.w==0) {
        vec3 c10=c,c01=c,c11=c,t;
        if(azAffineTexel(b,mode,q+ivec2(1,0),y,t))c10=t;
        if(azAffineTexel(b,mode,q+ivec2(0,1),y,t))c01=t;
        if(azAffineTexel(b,mode,q+ivec2(1,1),y,t))c11=t;
        vec2 f=fract(uv);
        c=mix(mix(c,c10,f.x),mix(c01,c11,f.x),f.y);
    }
    return true;
}
void main() {
    // Native coordinates: the 240x160 image starts at (40,40).
    // Full 480p sampling: four independent subpixels per logical pixel.
    // Text maps retain integer sampling; affine maps use fractional coordinates.
    vec2 p=gl_FragCoord.xy/azRasterScale-vec2(40.0,40.0+240.0*float(azPrimaryPanel));
    int y=clamp(int(floor(p.y)),0,159);
    if(y<batch.x || y>batch.y)discard;
    if(p.x>=0.0 && p.x<240.0 && p.y>=0.0 && p.y<160.0)discard;
    if(disp.z!=0){color=vec4(1.0);return;}
    vec3 top=palette(0,y), second=top;
    int flags=disp.w, flags2=disp.w;
    bool found=false;
    int obj=0;
    ivec2 q=ivec2(floor(p))+ivec2(40);
    if(objFlags>=0 && q.y>=0 && q.y<240)obj=int(texelFetch(objRows,q,0).r);
    for(int k=0;k<=4;++k) {
        int i=k<4?azOrder[k]:-1;
        vec3 c;
        int t;
        if(obj!=0 && (i<0 || ((obj>>9)&3)<=((cfg[i].w>>3)&3))){
            c=palette(obj&511,y);
            t=objFlags|((obj&2048)!=0?5:0);
            obj=0;
            --k; // OBJ is between backgrounds; don't consume this BG.
        }else{
            if(i<0)break;
            if(!sampleBg(i,p,y,c))continue;
            t=(cfg[i].w>>5)&3;
        }
        if(!found) {
            top=c;flags=t;found=true;
            // A second layer matters only for alpha blending with a first target.
            if((blend.x!=1 && (flags&4)==0) || (flags&1)==0)break;
        } else {
            second=c;flags2=t;break;
        }
    }
    if((flags&1)!=0) {
        if((blend.x==1||(flags&4)!=0) && (flags2&2)!=0)top=min(vec3(1),top*float(min(blend.y,16))/16.0+second*float(min(blend.z,16))/16.0);
        else if(blend.x==2)top=mix(top,vec3(1),float(min(blend.w,16))/16.0);
        else if(blend.x==3)top=mix(top,vec3(0),float(min(blend.w,16))/16.0);
    }
    color=vec4(top,1.0);
}
"""
def cstr(src):
    return "\n".join(json.dumps(l) for l in src.splitlines(keepends=True))
obj_row=r'''
/* One isolated logical OBJ row. Bits 0..8 palette index, 9..10 priority,
 * bit 11 semitransparent. Zero is transparent; equal priority keeps lower OAM.
 * Only extend sprites whose bounding box intersects the real LCD. */
static void azObjRow(uint16_t *dst, const struct GBAVideoRenderer *r,
                     GBARegisterDISPCNT dc, GBAMosaicControl mosaic, int y,
                     int offsetX, int offsetY) {
    memset(dst, 0, 320 * sizeof(*dst));
    if (r->disableOBJ || !GBARegisterDISPCNTIsObjEnable(dc) ||
        GBARegisterDISPCNTIsForcedBlank(dc)) return;
    const int one = GBARegisterDISPCNTIsObjCharacterMapping(dc);
    const int bitmap = GBARegisterDISPCNTGetMode(dc) >= 3;
    const uint8_t *v = (const uint8_t *)r->vram + 0x10000;
    for (int i=0;i<128;++i) {
        struct GBAObj o;
        LOAD_16(o.a,0,&r->oam->obj[i].a);
        LOAD_16(o.b,0,&r->oam->obj[i].b);
        LOAD_16(o.c,0,&r->oam->obj[i].c);
        int shape=GBAObjAttributesAGetShape(o.a), mode=GBAObjAttributesAGetMode(o.a);
        int affine=GBAObjAttributesAIsTransformed(o.a);
        if (shape==3 || mode>=2 || (!affine && GBAObjAttributesAIsDisable(o.a))) continue;
        int size=shape*4+GBAObjAttributesBGetSize(o.b);
        int w=GBAVideoObjSizes[size][0],h=GBAVideoObjSizes[size][1];
        int dbl=affine && GBAObjAttributesAIsDoubleSize(o.a);
        int bw=w<<dbl,bh=h<<dbl;
        int sx=(GBAObjAttributesBGetX(o.b)+offsetX)&511;
        int sy=(GBAObjAttributesAGetY(o.a)+offsetY)&255;
        if(sx>=256)sx-=512;
        if(sy+bh>256)sy-=256;
        if(sx>=240 || sx+bw<=0 || sy>=160 || sy+bh<=0 || y<sy || y>=sy+bh)continue;
        int left=sx < -40 ? -40:sx, right=sx+bw > 280 ? 280:sx+bw;
        if(y>=0 && y<160 && left>=0 && right<=240)continue;
        int tile=GBAObjAttributesCGetTile(o.c), priority=GBAObjAttributesCGetPriority(o.c);
        int deep=GBAObjAttributesAIs256Color(o.a);
        if (bitmap && tile<512)continue;
        int bank=GBAObjAttributesCGetPalette(o.c)<<4;
        int base=(tile&~(deep&&!one))*32, stride=one?w>>(1-deep):128;
        int mask=one?0x7fff:0x3ff, upper=one?0:base&0x7c00;
        int mx=1,my=1, ty=y-sy;
        if(GBAObjAttributesAIsMosaic(o.a)){
            mx=GBAMosaicControlGetObjH(mosaic)+1;my=GBAMosaicControlGetObjV(mosaic)+1;
            ty-=ty%my;
        }
        int16_t a=0,b=0,c=0,d=0;
        if(affine){
            int mi=GBAObjAttributesBGetMatIndex(o.b);
            LOAD_16(a,0,&r->oam->mat[mi].a); LOAD_16(b,0,&r->oam->mat[mi].b);
            LOAD_16(c,0,&r->oam->mat[mi].c); LOAD_16(d,0,&r->oam->mat[mi].d);
        }
        for(int x=left;x<right;++x){
            if(y>=0 && y<160 && x>=0 && x<240)continue;
            uint16_t *p=&dst[x+40];
            if(*p && ((*p>>9)&3)<=priority)continue;
            int tx=x-sx, u=tx-tx%mx, t=ty;
            if(affine){
                int px=u-bw/2, py=t-bh/2;
                u=(a*px+b*py+(w<<7))>>8;
                t=(c*px+d*py+(h<<7))>>8;
                if((unsigned)u>=(unsigned)w || (unsigned)t>=(unsigned)h)continue;
            }else{
                if(GBAObjAttributesBIsHFlip(o.b))u=w-1-u;
                if(GBAObjAttributesBIsVFlip(o.b))t=h-1-t;
            }
            int xb=(u&~7)*(deep?8:4)+(deep?(u&7):((u&7)>>1));
            int yb=(t&~7)*stride+(t&7)*(deep?8:4)+upper;
            int ix=v[(yb+((xb+base)&mask))&0x7fff];
            if(!deep)ix=(ix>>((u&1)*4))&15;
            if(ix)*p=(256+(deep?ix:bank+ix))|(priority<<9)|((mode==1)<<11);
        }
    }
}
'''
ext=r'''
/* RG DS experimental exterior GPU pass. The native compositor is untouched. */
extern unsigned azGbaExtendedLayers;
static GLuint azExtFbo,azExtTex,azExtProgram,azExtVao,azExtLines,azExtObjTex;
static GLint azExtObjFlags;
static int azRasterScale=2,azDualPanels=0,azPrimaryPanel=0;
void azGbaSetRasterScale(int scale) { azRasterScale=scale==1?1:2; }
void azGbaSetDualPanels(int enabled) { azDualPanels=!!enabled; }
void azGbaSetPrimaryPanel(int panel) { azPrimaryPanel=azDualPanels&&panel?1:0; }
static GLint azCfg,azExtra,azDisp,azBlend,azBatch,azMosaic,azFilter,azOrderLoc,azPrimaryLoc,azRiseLoc;
extern int azGbaAffineFilter;
GLuint azGbaExteriorFramebuffer(void) { return azExtProgram ? azExtFbo : 0; }
GLuint azGbaExteriorTexture(void) { return azExtProgram ? azExtTex : 0; }
static GLuint azCompile(GLenum type,const char* source) {
    GLuint id=glCreateShader(type);
    GLint ok=0;
    glShaderSource(id,1,&source,NULL);
    glCompileShader(id);
    glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
    if(!ok) {
        char log[2048]={0};
        glGetShaderInfoLog(id,sizeof(log),NULL,log);
        fprintf(stderr,"Azeez GBA exterior shader: %s\n",log);
        glDeleteShader(id);return 0;
    }
    return id;
}
static void azExteriorDeinit(void) {
    if(azExtProgram)glDeleteProgram(azExtProgram);
    if(azExtVao)glDeleteVertexArrays(1,&azExtVao);
    if(azExtFbo)glDeleteFramebuffers(1,&azExtFbo);
    if(azExtTex)glDeleteTextures(1,&azExtTex);
    if(azExtLines)glDeleteTextures(1,&azExtLines);
    if(azExtObjTex)glDeleteTextures(1,&azExtObjTex);
    azExtObjTex=0;
    azExtProgram=azExtVao=azExtFbo=azExtTex=azExtLines=0;
}
static void azExteriorInit(void) {
    const char* vsSource=
@VERT@;
    const char* fsSource=
@FRAG@;
    GLuint vs=azCompile(GL_VERTEX_SHADER,vsSource);
    GLuint fs=azCompile(GL_FRAGMENT_SHADER,fsSource);
    if(!vs||!fs){if(vs)glDeleteShader(vs);if(fs)glDeleteShader(fs);return;}
    azExtProgram=glCreateProgram();
    glAttachShader(azExtProgram,vs);glAttachShader(azExtProgram,fs);
    glLinkProgram(azExtProgram);
    glDeleteShader(vs);glDeleteShader(fs);
    GLint ok=0;
    glGetProgramiv(azExtProgram,GL_LINK_STATUS,&ok);
    if(!ok){azExteriorDeinit();return;}
    glUseProgram(azExtProgram);
    glUniform1i(glGetUniformLocation(azExtProgram,"vr"),0);
    glUniform1i(glGetUniformLocation(azExtProgram,"pal"),1);
    glUniform1i(glGetUniformLocation(azExtProgram,"lines"),2);
    glUniform1i(glGetUniformLocation(azExtProgram,"objRows"),3);
    azExtObjFlags=glGetUniformLocation(azExtProgram,"objFlags");
    glUniform1f(glGetUniformLocation(azExtProgram,"azRasterScale"),(float)azRasterScale);
    glUniform1i(glGetUniformLocation(azExtProgram,"azDualPanels"),azDualPanels);
    azPrimaryLoc=glGetUniformLocation(azExtProgram,"azPrimaryPanel");
    azCfg=glGetUniformLocation(azExtProgram,"cfg[0]");
    azExtra=glGetUniformLocation(azExtProgram,"extra[0]");
    azRiseLoc=glGetUniformLocation(azExtProgram,"azAffineRise[0]");
    azOrderLoc=glGetUniformLocation(azExtProgram,"azOrder");
    azDisp=glGetUniformLocation(azExtProgram,"disp");
    azBlend=glGetUniformLocation(azExtProgram,"blend");
    azBatch=glGetUniformLocation(azExtProgram,"batch");
    azMosaic=glGetUniformLocation(azExtProgram,"mosaicSize");
    azFilter=glGetUniformLocation(azExtProgram,"azAffineFilter");
    glGenVertexArrays(1,&azExtVao);
    glGenTextures(1,&azExtLines);
    glBindTexture(GL_TEXTURE_2D,azExtLines);
    glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA32I,4,160);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glGenTextures(1,&azExtObjTex);
    glBindTexture(GL_TEXTURE_2D,azExtObjTex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D,0,GL_R16UI,320,240,0,GL_RED_INTEGER,GL_UNSIGNED_SHORT,NULL);
    glGenTextures(1,&azExtTex);
    glBindTexture(GL_TEXTURE_2D,azExtTex);
    glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,320*azRasterScale,240*azRasterScale*(1+azDualPanels));
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glGenFramebuffers(1,&azExtFbo);
    glBindFramebuffer(GL_FRAMEBUFFER,azExtFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,azExtTex,0);
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)azExteriorDeinit();
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glUseProgram(0);
}

static void azAffineEdgeRise(int out[4],const int a[4],const int b[4],const int c[4]){
    int diff[4], changed=0;
    for(int i=0;i<4;++i){
        int64_t near=(int64_t)c[i]-b[i], far=(int64_t)b[i]-a[i];
        int tolerance=i<2?12:256;
        int bound=i<2?384:8192;
        if(near-far>tolerance||far-near>tolerance ||
           near>bound || near< -bound || far>bound || far< -bound)return;
        diff[i]=(int)(near+far);
        if(i<2 && diff[i])changed=1;
    }
    /* Fixed affine backgrounds already have exact PB/PD continuation. */
    if(changed)memcpy(out,diff,sizeof diff);
}

static void azExteriorBatch(struct GBAVideoGLRenderer* r,int last) {
    int first=r->firstY;
    if(!azExtProgram||first<0||last<first||last>=160)return;
    GLint cfg[4][4], extra[4][4], rows[160][4][4], rise[4][4]={{0}};
    int mode=GBARegisterDISPCNTGetMode(r->dispcnt);
    for(int i=0;i<4;i++) {
        struct GBAVideoGLBackground* b=&r->bg[i];
        cfg[i][0]=b->charBase*2;cfg[i][1]=b->screenBase*2;cfg[i][2]=b->size;
        cfg[i][3]=(b->enabledAtY<=last && !r->d.disableBG[i] && (azGbaExtendedLayers&(1u<<i))?1:0)|
            (b->multipalette?2:0)|(b->overflow?4:0)|(b->priority<<3)|(b->target1<<5)|(b->target2<<6);
        extra[i][0]=b->enabledAtY;extra[i][1]=b->affine.dmx;
        extra[i][2]=b->affine.dmy;extra[i][3]=b->mosaic;
        if(last==159 && i>=2 && (mode==1||mode==2) && b->enabledAtY<=151)
            azAffineEdgeRise(rise[i],&b->scanlineAffine[151*4],
                &b->scanlineAffine[155*4],&b->scanlineAffine[159*4]);
        for(int y=first;y<=last;y++) {
            GLint* l=rows[y][i];
            if(mode==0 || (mode==1 && i<2)) {l[0]=b->scanlineOffset[y];l[1]=l[2]=l[3]=0;}
            else if(i>=2)memcpy(l,&b->scanlineAffine[y*4],sizeof(rows[0][0]));
            else l[0]=l[1]=l[2]=l[3]=0;
        }
    }
    GLint order[4]={-1,-1,-1,-1};
    int count=0;
    for(int priority=0;priority<4;++priority) {
        for(int i=0;i<4;++i) {
            if(!(cfg[i][3]&1) || ((cfg[i][3]>>3)&3)!=priority)continue;
            if(mode>5 || (mode==1 && i==3) ||
               (mode==2 && i<2) || (mode>=3 && i!=2))continue;
            order[count++]=i;
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER,azExtFbo);
    glDrawBuffers(1,(GLenum[]){GL_COLOR_ATTACHMENT0});
    glViewport(0,0,320*azRasterScale,240*azRasterScale*(1+azDualPanels));
    glEnable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_BLEND);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    int origin=40+240*azPrimaryPanel;
    int bottom=first==0?0:origin+first;
    int end=last==159?240*(1+azDualPanels):origin+last+1;
    glScissor(0,bottom*azRasterScale,320*azRasterScale,(end-bottom)*azRasterScale);
    glUseProgram(azExtProgram);glBindVertexArray(azExtVao);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,r->vramTex);
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,r->paletteTex);
    glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,azExtLines);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,first,4,last-first+1,GL_RGBA_INTEGER,GL_INT,rows[first]);
    glUniform4iv(azCfg,4,&cfg[0][0]);glUniform4iv(azExtra,4,&extra[0][0]);
    glUniform4iv(azRiseLoc,4,&rise[0][0]);
    glUniform4iv(azOrderLoc,1,order);
    glUniform4i(azDisp,mode,GBARegisterDISPCNTIsFrameSelect(r->dispcnt),GBARegisterDISPCNTIsForcedBlank(r->dispcnt),r->target1Bd|(r->target2Bd<<1));
    glUniform4i(azBlend,r->blendEffect,r->blda,r->bldb,r->bldy);
    glUniform2i(azBatch,first,last);
    glUniform1i(azPrimaryLoc,azPrimaryPanel);
    glUniform1i(azFilter,azGbaAffineFilter);
    glUniform2i(azMosaic,GBAMosaicControlGetBgH(r->mosaic)+1,GBAMosaicControlGetBgV(r->mosaic)+1);
    glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,azExtObjTex);
    int objFlags=-1;
    if((azGbaExtendedLayers&16u) && !r->d.disableOBJ && GBARegisterDISPCNTIsObjEnable(r->dispcnt)){
        static uint16_t objRows[240][320];
        const int lo=first==0?0:40+first, hi=last==159?240:41+last;
        for(int row=lo;row<hi;++row)
            azObjRow(objRows[row],&r->d,r->dispcnt,r->mosaic,row-40,r->objOffsetX,r->objOffsetY);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,lo,320,hi-lo,GL_RED_INTEGER,GL_UNSIGNED_SHORT,objRows[lo]);
        objFlags=r->target1Obj|(r->target2Obj<<1);
    }
    glUniform1i(azExtObjFlags,objFlags);
    glDrawArrays(GL_TRIANGLES,0,azDualPanels?30:24);
    glBindVertexArray(0);glActiveTexture(GL_TEXTURE0);
}
'''.replace("@VERT@",cstr(vertex)).replace("@FRAG@",cstr(fragment))
p="src/gba/renderers/gl.c"
rep(p,"void GBAVideoGLRendererInit(struct GBAVideoRenderer* renderer) {",obj_row+ext+"\nvoid GBAVideoGLRendererInit(struct GBAVideoRenderer* renderer) {")
rep(p,"\tglDeleteShader(vs);\n\n\tGBAVideoGLRendererReset(renderer);","\tglDeleteShader(vs);\n\tazExteriorInit();\n\n\tGBAVideoGLRendererReset(renderer);")
rep(p,"void GBAVideoGLRendererDeinit(struct GBAVideoRenderer* renderer) {\n","void GBAVideoGLRendererDeinit(struct GBAVideoRenderer* renderer) {\n\tazExteriorDeinit();\n")
# Run before the next batch can upload changed VRAM. Preserve native rendering.
rep(p,"\tglRenderer->firstY = -1;\n}\n\nvoid GBAVideoGLRendererFinishFrame","\tazExteriorBatch(glRenderer,y);\n\tglRenderer->firstY = -1;\n}\n\nvoid GBAVideoGLRendererFinishFrame")
print("GPU exterior source applied: native 640x480 affine raster, 480x320 LCD compositor, modes 0-5; original LCD and timing preserved")

# Live L3 toggle (edge triggered); SELECT+L3 preserves the solar-sensor decrease.
p="src/platform/libretro/libretro.c"
rep(p,"\tinputPollCallback();", """\tinputPollCallback();
    bool azL3=inputCallback(0,RETRO_DEVICE_JOYPAD,0,RETRO_DEVICE_ID_JOYPAD_L3);
    bool azSelect=inputCallback(0,RETRO_DEVICE_JOYPAD,0,RETRO_DEVICE_ID_JOYPAD_SELECT);
    if (azActive && azL3 && !azL3Held && !azSelect) {
        azGbaAffineFilter ^= 1;
        struct retro_message msg={azGbaAffineFilter?"Affine filtering: bilinear":"Affine filtering: nearest",90};
        environCallback(RETRO_ENVIRONMENT_SET_MESSAGE,&msg);
    }
    azL3Held=azL3;""")
rep(p,'} else if (inputCallback(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L3)) {',
    '} else if (inputCallback(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L3) && (!azActive || azSelect)) {')
rep(p,'RETRO_DEVICE_ID_JOYPAD_L3, "Darken Solar Sensor"','RETRO_DEVICE_ID_JOYPAD_L3, "Affine filter (Select+L3: solar sensor down)"')
rep(p,'    azRequested=azActive=azStarted=false;','    azRequested=azActive=azStarted=false;\n    azL3Held=false; azGbaAffineFilter=0;')

# Native affine tile/bitmap shaders: filter RGB before layer compositing.
# A transparent base still discards; transparent neighbors use the base color.
# Sprite, text BG and final compositor shaders are not modified.
p=root/"src/gba/renderers/gl.c"
t=p.read_text()
def edit_shader(name, fn):
    global t
    start=t.index("static const char* const "+name+" =")
    end=t.index('";',start)+2
    chunk=t[start:end]
    # Decode C string lines individually. Upstream includes literal tabs.
    literals=[]
    for line in chunk.splitlines():
        line=line.strip()
        if line.endswith(";"):
            line=line[:-1]
        if line.startswith('"') and line.endswith('"'):
            literals.append(json.loads(line, strict=False))
    if not literals:
        raise SystemExit("No shader literals: "+name)
    shader="".join(literals)
    shader=fn(shader)
    prefix="static const char* const "+name+" =\n"
    if "\n\tMOSAIC" in chunk: prefix+="\tMOSAIC\n"
    t=t[:start]+prefix+cstr(shader)+";"+t[end:]
def one(src,a,b):
    if src.count(a)!=1: raise SystemExit("Affine shader anchor mismatch: "+repr(a))
    return src.replace(a,b,1)
def fast_affine(src):
    # Preserve the 8.8 hardware row origin. Interpolate within the same live
    # batch, never across a palette/VRAM change. At the batch edge keep the
    # current row (no speculative transform from a future scanline).
    return """ivec2 affineInterpolate() {
    vec2 p=texCoord;
    if(mosaic.x>1)p.x=float(MOSAIC(p.x,mosaic.x));
    if(mosaic.y>1)p.y=float(MOSAIC(p.y,mosaic.y));
    int y=clamp(int(p.y),0,159);
    ivec4 a=transform[y];
    ivec4 b=transform[min(y+1,clamp(range.y,y,159))];
    vec4 v=mix(vec4(a),vec4(b),fract(p.y));
    return ivec2(floor(v.xy*p.x+v.zw));
}
"""
edit_shader("_interpolate",fast_affine)
def tile_fetch(src):
    return src.replace("discard;", "return 0;")
edit_shader("_fetchTileNoOverflow",tile_fetch)
def tile_shader(src):
    src=one(src,"uniform ivec2 mosaic;\n","uniform ivec2 mosaic;\nuniform int azAffineFilter;\n")
    src=one(src,"discard;","return 0;")
    start=src.index("void main() {")
    return src[:start]+"""vec4 azColor(int e) { return texelFetch(palette,ivec2(e,int(texCoord.y)),0); }
void main() {
    ivec2 q=affineInterpolate();
    int e=fetchTile(q);
    if(e==0)discard;
    color=azColor(e);
    if(azAffineFilter==0 || mosaic.x>1 || mosaic.y>1)return;
    int e10=fetchTile(q+ivec2(256,0)),e01=fetchTile(q+ivec2(0,256)),e11=fetchTile(q+ivec2(256,256));
    vec2 f=vec2(q&ivec2(255))/256.0;
    vec3 c10=e10==0?color.rgb:azColor(e10).rgb;
    vec3 c01=e01==0?color.rgb:azColor(e01).rgb;
    vec3 c11=e11==0?color.rgb:azColor(e11).rgb;
    color.rgb=mix(mix(color.rgb,c10,f.x),mix(c01,c11,f.x),f.y);
}
"""
edit_shader("_renderMode2",tile_shader)
def bitmap_shader(src):
    src=one(src,"uniform ivec2 mosaic;\n","uniform ivec2 mosaic;\nuniform int azAffineFilter;\n")
    src=one(src,"void main() {\n\tivec2 coord = affineInterpolate();","vec4 azBitmap(ivec2 coord) {")
    src=src.replace("discard;","return vec4(0.0);").replace("color = ","return ")
    return src+"""
void main() {
    ivec2 q=affineInterpolate();
    color=azBitmap(q);
    if(color.a==0.0)discard;
    if(azAffineFilter==0 || mosaic.x>1 || mosaic.y>1)return;
    vec4 c10=azBitmap(q+ivec2(256,0)),c01=azBitmap(q+ivec2(0,256)),c11=azBitmap(q+ivec2(256,256));
    vec2 f=vec2(q&ivec2(255))/256.0;
    color.rgb=mix(mix(color.rgb,c10.a==0.0?color.rgb:c10.rgb,f.x),mix(c01.a==0.0?color.rgb:c01.rgb,c11.a==0.0?color.rgb:c11.rgb,f.x),f.y);
}
"""
edit_shader("_renderMode35",bitmap_shader)
edit_shader("_renderMode4",bitmap_shader)
# Only affine draw calls invoke _prepareTransform; set its current program's toggle.
anchor="\t_prepareTransform(renderer, background, uniforms, y);"
assert t.count(anchor)==4
t=t.replace(anchor,"\tglUniform1i(glGetUniformLocation(shader->program,\"azAffineFilter\"),azGbaAffineFilter);\n"+anchor)
p.write_text(t)
print("PASS: L3 affine-only bilinear toggle; 2x affine raster; two-row interpolation; priority-ordered exterior")

# Panfrost: avoid reallocating a 160-row texture for each dirty scanline
# batch. Every native/exterior shader samples the palette row of its own
# scanline; the upstream final full refresh when dirty clears is preserved.
p=root/"src/gba/renderers/gl.c"
t=p.read_text()
old="\tglTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 512, GBA_VIDEO_VERTICAL_PIXELS, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, glRenderer->shadowPalette);"
assert t.count(old)==2
t=t.replace(old,"\tglTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 512, GBA_VIDEO_VERTICAL_PIXELS, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, glRenderer->shadowPalette);",1)
t=t.replace(old,"\tglTexSubImage2D(GL_TEXTURE_2D, 0, 0, glRenderer->firstY, 512, y - glRenderer->firstY + 1, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, glRenderer->shadowPalette[glRenderer->firstY]);",1)
# GL texture unit must be explicit after a palette upload or draw batch.
a="\tif (_needsVramUpload(glRenderer, y)) {\n\t\tint first = -1;\n\t\tglBindTexture(GL_TEXTURE_2D, glRenderer->vramTex);"
assert t.count(a)==1
t=t.replace(a,a.replace("\t\tglBindTexture","\t\tglActiveTexture(GL_TEXTURE0);\n\t\tglBindTexture"),1)
# Count actual batches, uploaded palette rows and VRAM updates without GPU waits.
a="static void azExteriorBatch(struct GBAVideoGLRenderer* r,int last) {"
assert t.count(a)==1
t=t.replace(a,"unsigned azGbaBatches,azGbaPaletteRows,azGbaVramUploads;\n"+a,1)
a="\tif (glRenderer->paletteDirty) {\n\t\tglActiveTexture(GL_TEXTURE0);"
assert t.count(a)==1
t=t.replace(a,a.replace("\n\t\tglActiveTexture","\n\t\tazGbaPaletteRows += y - glRenderer->firstY + 1;\n\t\tglActiveTexture"),1)
a="\t\t\tglTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 512, GBA_VIDEO_VERTICAL_PIXELS, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, glRenderer->shadowPalette);"
assert t.count(a)==1
t=t.replace(a,"\t\t\tazGbaPaletteRows += GBA_VIDEO_VERTICAL_PIXELS;\n"+a,1)
a="\tif (_needsVramUpload(glRenderer, y)) {\n\t\tint first = -1;"
assert t.count(a)==1
t=t.replace(a,"\tif (_needsVramUpload(glRenderer, y)) {\n\t\t++azGbaVramUploads;\n\t\tint first = -1;",1)
a="void _drawScanlines(struct GBAVideoGLRenderer* glRenderer, int y) {\n"
assert t.count(a)==1
t=t.replace(a,a+"\tif (glRenderer->firstY < 0 || y < glRenderer->firstY) return;\n\t++azGbaBatches;\n",1)
p.write_text(t)
# Low-rate wall-clock instrumentation: 120-frame aggregates, no readback or
# glFinish. runFrame is CPU plus driver submission; present includes frontend
# callback/blocking. Values are not independent GPU execution timings.
p="src/platform/libretro/libretro.c"
rep(p,'#include <GLES3/gl3.h>','#include <GLES3/gl3.h>\n#include <time.h>\n#include <stdio.h>')
rep(p,"int azGbaAffineFilter;",r"""int azGbaAffineFilter;
extern unsigned azGbaBatches,azGbaPaletteRows,azGbaVramUploads;
static unsigned azPerfFrames;
static double azPerfRun,azPerfPresent,azPerfStart;
static double azPerfNow(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
static void azPerfReset(void) {
    azPerfFrames=azGbaBatches=azGbaPaletteRows=azGbaVramUploads=0;
    azPerfRun=azPerfPresent=0;azPerfStart=0;
}
static void azPerfTick(double run,double present) {
    azPerfRun+=run;azPerfPresent+=present;
    if(++azPerfFrames<120)return;
    double elapsed=azPerfNow()-azPerfStart;
    fprintf(stderr,"Azeez GBA perf: fps=%.2f run_ms=%.2f present_ms=%.2f batches/frame=%.2f palette_rows/frame=%.2f vram_updates/frame=%.2f\n",
        elapsed>0?azPerfFrames/elapsed:0,1000*azPerfRun/azPerfFrames,
        1000*azPerfPresent/azPerfFrames,(double)azGbaBatches/azPerfFrames,
        (double)azGbaPaletteRows/azPerfFrames,(double)azGbaVramUploads/azPerfFrames);
    azPerfReset();
}""")
rep(p,"\tcore->runFrame(core);\n\tunsigned width, height;",r"""    double azBegin=azActive?azPerfNow():0;
    if(azActive && !azPerfFrames)azPerfStart=azBegin;
	core->runFrame(core);
    double azAfter=azActive?azPerfNow():0;
	unsigned width, height;""")
rep(p,"        if (!skipFrame) azPresent();\n        else videoCallback(NULL,640,480,0);","        if (!skipFrame) azPresent();\n        else videoCallback(NULL,640,480,0);\n        azPerfTick(azAfter-azBegin,azPerfNow()-azAfter);")
rep(p,"    azL3Held=false; azGbaAffineFilter=0;","    azL3Held=false; azGbaAffineFilter=0; azPerfReset();")
print("PASS: in-place dirty palette updates, explicit VRAM texture unit, empty-batch guard and 120-frame timing counters")


# Native 240p: software LCD raster, plus actual scanline-time VRAM background extension.
# The libretro and 480p renderers retain their existing paths.
p="src/gba/renderers/video-software.c"
az_sw=r'''
static mColor azSwScene[320*480];
static int azSwEnabled,azSwDual,azSwPrimary,azSwLastFilter;
extern int azGbaAffineFilter;
int azGbaSoftwareFilterActive(void) { return azSwEnabled && azGbaAffineFilter; }
extern int azGbaAffineFilter;
void azGbaSoftwareEnable(int enable,int dual) { azSwEnabled=enable;azSwDual=dual;azSwPrimary=0; }
void azGbaSoftwarePrimary(int panel) { azSwPrimary=azSwDual&&panel?1:0; }
mColor* azGbaSoftwareScene(void) { return azSwScene; }
static inline int azMin(int a,int b){return a<b?a:b;}
static inline int azFloorMultiple(int v,int n){return v>=0?v/n*n:-((-v+n-1)/n*n);}
static inline uint16_t azRead16(const uint8_t* v,unsigned a){return v[a]|((uint16_t)v[a+1]<<8);}
static inline bool azSampleAffine(const struct GBAVideoSoftwareRenderer* r,const struct GBAVideoSoftwareBackground* b,int mode,int x,int y,mColor* color){
    const uint8_t* v=(const uint8_t*)r->d.vram;
    if(mode<=2){
        int size=128<<b->size;
        if(b->overflow){x&=size-1;y&=size-1;}
        if((unsigned)x>=(unsigned)size||(unsigned)y>=(unsigned)size)return false;
        unsigned a=(b->screenBase+(y>>3)*(size>>3)+(x>>3))&65535;
        a=b->charBase+v[a]*64+(y&7)*8+(x&7);
        if(a>=65536||!v[a])return false;
        *color=r->normalPalette[v[a]];return true;
    }
    unsigned w=mode==5?160:240,h=mode==5?128:160;
    if((unsigned)x>=w||(unsigned)y>=h)return false;
    unsigned base=mode!=3&&GBARegisterDISPCNTIsFrameSelect(r->dispcnt)?0xA000:0;
    unsigned a=base+(y*w+x)*(mode==4?1:2);
    *color=mode==4?r->normalPalette[v[a]]:mColorFrom555(azRead16(v,a));return true;
}

static void azAffineEdgeRise(int out[4],const int a[4],const int b[4],const int c[4]){
    int diff[4], changed=0;
    for(int i=0;i<4;++i){
        int64_t near=(int64_t)c[i]-b[i], far=(int64_t)b[i]-a[i];
        int tolerance=i<2?12:256;
        int bound=i<2?384:8192;
        if(near-far>tolerance||far-near>tolerance ||
           near>bound || near< -bound || far>bound || far< -bound)return;
        diff[i]=(int)(near+far);
        if(i<2 && diff[i])changed=1;
    }
    /* Fixed affine backgrounds already have exact PB/PD continuation. */
    if(changed)memcpy(out,diff,sizeof diff);
}

static int azSwAffineHistory[4][2][4],azSwAffineRise[4][4];
static unsigned azSwAffineValid[4];
static inline bool azSampleBg(const struct GBAVideoSoftwareRenderer* r,const struct GBAVideoSoftwareBackground* b,int mode,int x,int y,int live,mColor* color){
    const uint8_t* v=(const uint8_t*)r->d.vram;
    if(b->mosaic){
        x=azFloorMultiple(x,GBAMosaicControlGetBgH(r->mosaic)+1);
        y=azFloorMultiple(y,GBAMosaicControlGetBgV(r->mosaic)+1);
    }
    if(mode==0||(mode==1&&b->index<2)){
        int qx=(x+b->x-b->offsetX)&((b->size&1)?511:255);
        int qy=(y+b->y-b->offsetY)&((b->size&2)?511:255);
        unsigned page=(qx>>8)+(qy>>8)*((b->size&1)?2:1);
        unsigned a=(b->screenBase+page*2048+2*(((qy&255)>>3)*32+((qx&255)>>3)))&65535;
        unsigned t=azRead16(v,a),px=qx&7,py=qy&7;
        if(t&1024)px=7-px;if(t&2048)py=7-py;
        a=b->charBase+(t&1023)*(b->multipalette?64:32)+py*(b->multipalette?8:4)+(b->multipalette?px:px/2);
        if(a>=65536)return false;
        unsigned n=v[a];
        if(!b->multipalette){n=(n>>((px&1)*4))&15;if(n)n+=((t>>12)&15)*16;}
        if(!n)return false;*color=r->normalPalette[n];return true;
    }
    int u=b->sx+x*b->dx+(y-live)*b->dmx;
    int vcoord=b->sy+x*b->dy+(y-live)*b->dmy;
    if(live==159 && y>=160 && !b->mosaic){
        const int* rise=azSwAffineRise[b->index];
        if(rise[0]||rise[1]||rise[2]||rise[3]){
            int span=azMin(y-live,40);
            u=b->sx+x*b->dx+(y-live-span)*b->dmx+
                ((rise[2]+x*rise[0])*span)/8;
            vcoord=b->sy+x*b->dy+(y-live-span)*b->dmy+
                ((rise[3]+x*rise[1])*span)/8;
        }
    }
    int qx=u>>8,qy=vcoord>>8;
    if(!azSampleAffine(r,b,mode,qx,qy,color))return false;
    if(azGbaAffineFilter&&!b->mosaic){
        mColor c10=*color,c01=*color,c11=*color;
        azSampleAffine(r,b,mode,qx+1,qy,&c10);azSampleAffine(r,b,mode,qx,qy+1,&c01);azSampleAffine(r,b,mode,qx+1,qy+1,&c11);
        int fx=(u&255)>>4,fy=(vcoord&255)>>4;
        *color=mColorMix5Bit(16-fy,mColorMix5Bit(16-fx,*color,fx,c10),fy,mColorMix5Bit(16-fx,c01,fx,c11));
    }
    return true;
}
unsigned azGbaExtendedLayers=31u; /* Default: BG0–BG3 and OBJ all extend; per-ROM choices override. */
static void azSoftwareExterior(const struct GBAVideoSoftwareRenderer* r,int live){
    if(!azSwEnabled)return;
    int mode=GBARegisterDISPCNTGetMode(r->dispcnt);
    if(live==0){
        memset(azSwAffineValid,0,sizeof azSwAffineValid);
        memset(azSwAffineRise,0,sizeof azSwAffineRise);
    }
    const struct GBAVideoSoftwareBackground* order[4];int count=0;
    for(int priority=0;priority<4;++priority)for(int i=0;i<4;++i){
        const struct GBAVideoSoftwareBackground* b=&r->bg[i];
        if(b->enabled!=ENABLED_MAX||r->d.disableBG[i]||!(azGbaExtendedLayers&(1u<<i))||b->priority!=(unsigned)priority)continue;
        if(mode>5||(mode==1&&i==3)||(mode==2&&i<2)||(mode>=3&&i!=2))continue;
        order[count++]=b;
        if((mode==1||mode==2)&&i>=2 && (live==151||live==155||live==159)){
            int line[4]={b->dx,b->dy,b->sx,b->sy};
            if(live<159){
                int slot=(live-151)/4;
                memcpy(azSwAffineHistory[i][slot],line,sizeof line);
                azSwAffineValid[i]|=1u<<slot;
            }else if(azSwAffineValid[i]==3){
                azAffineEdgeRise(azSwAffineRise[i],azSwAffineHistory[i][0],
                    azSwAffineHistory[i][1],line);
            }
        }
    }
    const int origin=40+240*azSwPrimary;
    const int first=live==0?0:origin+live,last=live==159?240*(1+azSwDual):origin+live+1;
    const bool blank=GBARegisterDISPCNTIsForcedBlank(r->dispcnt);
    const int bdflags=(r->target1Bd?1:0)|(r->target2Bd?2:0);
    const int a=azMin(r->blda,16),b=azMin(r->bldb,16),d=azMin(r->bldy,16);
    for(int row=first;row<last;++row){
        int y=row-origin;
        uint16_t objLine[320];
        bool drawObj=(azGbaExtendedLayers&16u) && y>=-40 && y<200 &&
            !blank && !r->d.disableOBJ && GBARegisterDISPCNTIsObjEnable(r->dispcnt);
        if(drawObj)azObjRow(objLine,&r->d,r->dispcnt,r->mosaic,y,r->objOffsetX,r->objOffsetY);
        for(int x=0;x<320;){
            if(y>=0&&y<160&&x==40){x=280;continue;}
            if(blank){azSwScene[row*320+x++]=M_COLOR_WHITE;continue;}
            mColor top=r->normalPalette[0],second=top;int flags=bdflags,flags2=bdflags;bool found=false;
            int obj=drawObj?objLine[x]:0;
            for(int k=0;k<=count;++k){
                mColor c;int f;
                if(obj && (k==count || (unsigned)((obj>>9)&3)<=order[k]->priority)){
                    c=r->normalPalette[obj&511];
                    f=(r->target1Obj?1:0)|(r->target2Obj?2:0)|((obj&2048)?5:0);
                    obj=0;--k;
                }else{
                    if(k==count)break;
                    if(!azSampleBg(r,order[k],mode,x-40,y,live,&c))continue;
                    f=(order[k]->target1?1:0)|(order[k]->target2?2:0);
                }
                if(!found){top=c;flags=f;found=true;if((r->blendEffect!=1&&!(flags&4))||!(flags&1))break;}
                else{second=c;flags2=f;break;}
            }
            if(flags&1){
                if((r->blendEffect==1||(flags&4))&&(flags2&2))top=mColorMix5Bit(a,top,b,second);
                else if(r->blendEffect==2)top=mColorMix5Bit(16-d,top,d,M_COLOR_WHITE);
                else if(r->blendEffect==3)top=mColorMix5Bit(16-d,top,d,0);
            }
            azSwScene[row*320+x++]=top;
        }
    }
}
'''
a="static void GBAVideoSoftwareRendererDrawScanline(struct GBAVideoRenderer* renderer, int y) {\n\tstruct GBAVideoSoftwareRenderer* softwareRenderer = (struct GBAVideoSoftwareRenderer*) renderer;"
rep(p,a,obj_row+az_sw+"\n"+a+"\n\tif(azSwEnabled && azSwLastFilter != azGbaAffineFilter) { memset(softwareRenderer->scanlineDirty,0xFF,sizeof(softwareRenderer->scanlineDirty)); azSwLastFilter=azGbaAffineFilter; }\n\tazSoftwareExterior(softwareRenderer,y);")
print("Native 240p software LCD and live VRAM exterior capture integrated")


# Native 240p bilinear filtering of affine backgrounds only, before composition.
# Keep the original palette/window/priority/alpha path and leave text and OBJ untouched.
p="src/gba/renderers/software-bg.c"
az_filter=r'''
extern int azGbaSoftwareFilterActive(void);
static inline unsigned azAffineIndex(const struct GBAVideoSoftwareRenderer* r,const struct GBAVideoSoftwareBackground* b,int mode,int x,int y,unsigned fallback){
    const uint8_t* v=(const uint8_t*)r->d.vram;
    if(mode==2){
        int size=128<<b->size;
        if(b->overflow){x&=size-1;y&=size-1;}
        if((unsigned)x>=(unsigned)size||(unsigned)y>=(unsigned)size)return fallback;
        unsigned map=(b->screenBase+(y>>3)*(size>>3)+(x>>3))&65535;
        unsigned addr=b->charBase+v[map]*64+(y&7)*8+(x&7);
        if(addr>=65536||!v[addr])return fallback;
        return v[addr];
    }
    if((unsigned)x>=240||(unsigned)y>=160)return fallback;
    unsigned idx=v[(GBARegisterDISPCNTIsFrameSelect(r->dispcnt)?0xA000:0)+y*240+x];
    return idx?idx:fallback;
}
static inline mColor azBilinearMix(mColor c00,mColor c10,mColor c01,mColor c11,int x,int y){
    unsigned fx=(x&255)>>4,fy=(y&255)>>4;
    return mColorMix5Bit(16-fy,mColorMix5Bit(16-fx,c00,fx,c10),fy,mColorMix5Bit(16-fx,c01,fx,c11));
}
static inline mColor azFilterIndexed(const struct GBAVideoSoftwareRenderer* r,const struct GBAVideoSoftwareBackground* b,int mode,const mColor* palette,unsigned idx,int x,int y){
    mColor c=palette[idx];
    if(!azGbaSoftwareFilterActive()||b->mosaic||!((x|y)&255))return c;
    int qx=x>>8,qy=y>>8;
    return azBilinearMix(c,palette[azAffineIndex(r,b,mode,qx+1,qy,idx)],palette[azAffineIndex(r,b,mode,qx,qy+1,idx)],palette[azAffineIndex(r,b,mode,qx+1,qy+1,idx)],x,y);
}
static inline mColor azDirectSample(const struct GBAVideoSoftwareRenderer* r,int mode,int x,int y,mColor fallback){
    unsigned w=mode==5?160:240,h=mode==5?128:160;
    if((unsigned)x>=w||(unsigned)y>=h)return fallback;
    unsigned a=(mode==5&&GBARegisterDISPCNTIsFrameSelect(r->dispcnt)?0xA000:0)+(y*w+x)*2;
    uint16_t c;LOAD_16(c,a,r->d.vram);return mColorFrom555(c);
}
static inline mColor azFilterDirect(const struct GBAVideoSoftwareRenderer* r,const struct GBAVideoSoftwareBackground* b,int mode,int x,int y,mColor c){
    if(!azGbaSoftwareFilterActive()||b->mosaic||!((x|y)&255))return c;
    int qx=x>>8,qy=y>>8;
    return azBilinearMix(c,azDirectSample(r,mode,qx+1,qy,c),azDirectSample(r,mode,qx,qy+1,c),azDirectSample(r,mode,qx+1,qy+1,c),x,y);
}
/* These overrides apply only to software-bg.c's affine tile loop. */
#undef COMPOSITE_256_NO_OBJWIN
#define COMPOSITE_256_NO_OBJWIN(BLEND, IDX) \
    { \
        const mColor* azp=((current & (FLAG_IS_BACKGROUND | FLAG_REBLEND)) == FLAG_REBLEND)?renderer->normalPalette:palette; \
        unsigned azc=azFilterIndexed(renderer,background,2,azp,pixelData,localX,localY); \
        _composite ## BLEND ## NoObjwin(renderer,&pixel[IDX],azc|flags,current); \
    }
#undef COMPOSITE_256_OBJWIN
#define COMPOSITE_256_OBJWIN(BLEND, IDX) \
    if(background->objwinForceEnable || (!(current & FLAG_OBJWIN)) == background->objwinOnly) { \
        unsigned mergedFlags=(current & FLAG_OBJWIN)?objwinFlags:flags; \
        const mColor* azp=(current & FLAG_OBJWIN)?objwinPalette:((current & (FLAG_IS_BACKGROUND|FLAG_REBLEND))==FLAG_REBLEND?renderer->normalPalette:palette); \
        unsigned azc=azFilterIndexed(renderer,background,2,azp,pixelData,localX,localY); \
        _composite ## BLEND ## Objwin(renderer,&pixel[IDX],azc|mergedFlags,current); \
    }
'''
rep(p,'#include <mgba/internal/gba/gba.h>','#include <mgba/internal/gba/gba.h>\n'+az_filter)
# Filter each direct-color mode at the source, before variant/priority blending.
sp=root/p
ss=sp.read_text()
for mode,nextmode in [(3,4),(5,None)]:
    a=ss.index('void GBAVideoSoftwareRendererDrawBackgroundMode%d('%mode)
    z=ss.index('void GBAVideoSoftwareRendererDrawBackgroundMode%d('%nextmode,a) if nextmode else len(ss)
    block=ss[a:z]
    needle='\t\tuint32_t current = *pixel;'
    assert block.count(needle)==1
    block=block.replace(needle,'\t\tcolor = azFilterDirect(renderer, background, %d, localX, localY, color);\n'%mode+needle)
    ss=ss[:a]+block+ss[z:]
ss=ss.replace('palette[color] | flags, current);','azFilterIndexed(renderer, background, 4, palette, color, localX, localY) | flags, current);',1)
ss=ss.replace('currentPalette[color] | mergedFlags, current);','azFilterIndexed(renderer, background, 4, currentPalette, color, localX, localY) | mergedFlags, current);',1)
sp.write_text(ss)
print("Native 240p affine-only bilinear filtering integrated (modes 1-5)")
