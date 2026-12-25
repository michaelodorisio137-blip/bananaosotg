#!/usr/bin/env python3
from pathlib import Path
import sys,shutil
p=Path(sys.argv[1])/'yabause/src'
here=Path(__file__).resolve().parent
shutil.copyfile(here/'mikeos-saturn-contract.h',p/'mikeos-saturn-contract.h')
def edit(s,a,b,count=1):
    assert s.count(a)==count,(a,s.count(a),count)
    return s.replace(a,b)
def onefile(name,fn):
    f=p/name; s=f.read_text(); f.write_text(fn(s))
def libretro(s):
    s=edit(s,'#include "ygl.h"','#include "ygl.h"\n#include "../mikeos-saturn-contract.h"')
    s=edit(s,'static int max_width;\nstatic int max_height;', '''static int max_width=640;
static int max_height=480;
static MikeSaturnFilterState mike_filter={0,-1,0};
/* Read by the VDP2 renderer on the emulation/render thread. */
int mikeos_saturn_texfilter=0;''')
    s=edit(s,'{ "yabasanshiro_rbg_resolution_mode",','{ "yabasanshiro_texture_filter", "VDP2 texture filtering; point|bilinear" },\n      { "yabasanshiro_rbg_resolution_mode",')
    s=edit(s,'         libretro_input_bitmask[i] = -1;','''         libretro_input_bitmask[i] = -1;
         if (i == 0) {
            int l3 = input_state_cb_wrapper(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L3);
            int r3 = input_state_cb_wrapper(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R3);
            if (mike_saturn_filter_button(&mike_filter,l3,r3)) {
               mikeos_saturn_texfilter=mike_filter.mode;
               if(log_cb) log_cb(RETRO_LOG_INFO,"MikeOS Saturn VDP2 texture filtering: %s\\n", mike_filter.mode ? "bilinear" : "point");
            }
         }''')
    # Core option updates are live; unrelated options must not reset L3.
    s=edit(s,'   var.key = "yabasanshiro_polygon_mode";','''   var.key = "yabasanshiro_texture_filter";
   var.value = NULL;
   if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value) {
      mike_saturn_filter_option(&mike_filter,strcmp(var.value,"bilinear")==0);
      mikeos_saturn_texfilter=mike_filter.mode;
   }

   var.key = "yabasanshiro_polygon_mode";''')
    s=edit(s,'   check_variables();\n   resolution_mode = g_resolution_mode;', '''   mike_filter=(MikeSaturnFilterState){0,-1,0};
   mikeos_saturn_texfilter=0;
   check_variables();
   resolution_mode = g_resolution_mode;''')
    # Preserve render target/explicit internal resolution selection, normalize
    # only panel output rectangle and callback. No new FBO, copy or resize.
    a=s.index('void retro_set_resolution()')
    b=s.index('\nvoid YuiSwapBuffers(void)',a)
    orig=s[a:b]
    changed=orig.replace('void retro_set_resolution()\n{','void retro_set_resolution()\n{\n   int render_width=game_width, render_height=game_height;')
    # Replace assignments to internal target; not logs.
    changed=changed.replace('current_width =','render_width =').replace('current_height =','render_height =')
    changed=edit(changed,'VIDCore->Resize(0, 0, current_width, current_height, 0, FULL);\n   retro_reinit_av_info();','VIDCore->Resize(0, 0, render_width, render_height, 0, FULL);\n   mikeos_saturn_prepare_frame(NULL);')
    helper='''/* Called before the existing final GPU pass, so mode switches advertise
 * the correct canvas before the very first frame (not one frame late).
 * Internal VDP render targets, guest clock and state are untouched. */
void mikeos_saturn_prepare_frame(MikeSaturnCanvas *rect)
{
    int w=game_width,h=game_height, interlace=game_interlace;
    if (VIDCore && VIDCore->GetNativeResolution)
        VIDCore->GetNativeResolution(&w,&h,&interlace);
    MikeSaturnCanvas c = mike_saturn_canvas(w,h,resolution_mode != RES_ORIGINAL);
    if (c.w != current_width || c.h != current_height) {
        current_width=c.w; current_height=c.h;
        retro_reinit_av_info();
    }
    if(rect) *rect=c;
}
'''
    s=s[:a]+helper+changed+s[b:]
    s=edit(s,'    environ_cb(RETRO_ENVIRONMENT_SET_GEOMETRY, &av_info);','    environ_cb(RETRO_ENVIRONMENT_SET_GEOMETRY, &av_info.geometry);')
    # Output always exact supported maxima, internal explicit modes preserved.
    s=edit(s,'   snprintf(full_path, sizeof(full_path), "%s", info->path);','''   max_width = 640;
   max_height = 480;
   snprintf(full_path, sizeof(full_path), "%s", info->path);''')
    return s
onefile('libretro/libretro.c',libretro)
def vid(s):
    s=edit(s,'static int vdp2height;','#include "mikeos-saturn-contract.h"\nstatic int vdp2height;')
    s=edit(s,'''  if (width == 320 && height == 224 && !vdp2_interlace) {
    azeez_saturn_extra_rows = 16;
    height = 240;
  } else if (!(width == 320 && height == 240 && azeez_saturn_extra_rows)) {''','''  int extended_height=mike_saturn_extended_height(width,height,vdp2_interlace);
  if (extended_height != height) {
    azeez_saturn_extra_rows = extended_height-height;
    height=extended_height;
  } else if (!(height == 240 && azeez_saturn_extra_rows)) {''')
    return s
onefile('vidogl.c',vid)
def ygles(s):
    s=edit(s,'extern int YuiGetFB(void);','''extern int YuiGetFB(void);
#include "mikeos-saturn-contract.h"
extern void mikeos_saturn_prepare_frame(MikeSaturnCanvas *rect);
extern int mikeos_saturn_texfilter;''')
    s=edit(s,'   FrameProfileAdd("YglRender start");','''   MikeSaturnCanvas mike_canvas;
   mikeos_saturn_prepare_frame(&mike_canvas);
   FrameProfileAdd("YglRender start");''')
    s=edit(s,'''   if ((Vdp2Regs->TVMD & 0x8000) == 0){
     glClearColor''','''   if ((Vdp2Regs->TVMD & 0x8000) == 0){
     glBindFramebuffer(GL_FRAMEBUFFER, _Ygl->default_fbo);
     glDisable(GL_SCISSOR_TEST);
     glClearColor''')
    # All ordinary output uses existing final draw.  The source render target
    # is still native resolution, not a 640x480 software framebuffer.
    s=edit(s,'''    glViewport(_Ygl->originx, _Ygl->originy, GlWidth, GlHeight);
    glScissor(_Ygl->originx, _Ygl->originy, GlWidth, GlHeight);
    YglBlitFramebuffer(_Ygl->fxaa_fbotex, _Ygl->default_fbo, GlWidth, GlHeight);''','''    glViewport(mike_canvas.x,mike_canvas.y,mike_canvas.dw,mike_canvas.dh);
    glScissor(mike_canvas.x,mike_canvas.y,mike_canvas.dw,mike_canvas.dh);
    YglBlitFramebuffer(_Ygl->fxaa_fbotex, _Ygl->default_fbo, mike_canvas.dw, mike_canvas.dh);''')
    # Native non-RES_NATIVE route is the deployed 240p/480p route. If migrated
    # legacy option selects FXAA/scanlines, normalize their final pass too.
    s=edit(s,'''    glViewport(_Ygl->originx, _Ygl->originy, GlWidth, GlHeight);
    glScissor(_Ygl->originx, _Ygl->originy, GlWidth, GlHeight);
    _Ygl->targetfbo = 0;
    YglBlitFXAA(_Ygl->fxaa_fbotex, GlWidth, GlHeight);''','''    glViewport(mike_canvas.x,mike_canvas.y,mike_canvas.dw,mike_canvas.dh);
    glScissor(mike_canvas.x,mike_canvas.y,mike_canvas.dw,mike_canvas.dh);
    _Ygl->targetfbo = 0;
    YglBlitFXAA(_Ygl->fxaa_fbotex, mike_canvas.dw, mike_canvas.dh);''')
    s=edit(s,'''    glViewport(_Ygl->originx, _Ygl->originy, GlWidth, GlHeight);
    glScissor(_Ygl->originx, _Ygl->originy, GlWidth, GlHeight);
    YglBlitScanlineFilter(_Ygl->fxaa_fbotex, GlHeight, _Ygl->rheight);''','''    glViewport(mike_canvas.x,mike_canvas.y,mike_canvas.dw,mike_canvas.dh);
    glScissor(mike_canvas.x,mike_canvas.y,mike_canvas.dw,mike_canvas.dh);
    YglBlitScanlineFilter(_Ygl->fxaa_fbotex, mike_canvas.dh, _Ygl->rheight);''')
    # Inset UVs only for real VDP2 normal RGB/CRAM paths, keeping all other
    # shaders (mosaic, hardware special priority, line effects, VDP1) exact.
    for name,end in [('void YglQuadOffset_in(', 'static int YglQuad_in('),('int YglQuad_in(', 'int YglQuadRbg0('),('int YglQuadRbg0(', 'void YglEraseWriteVDP1(')]:
        starts=[i for i in range(len(s)) if s.startswith(name,i)]
        # actual implementation not forward declaration
        st=next(i for i in starts if '{' in s[i:s.find('\n',i)])
        if name=='int YglQuadRbg0(':
            # exact end: function finishes immediately before following top-level function
            # only modify segment around atlas coordinate generation, not subsequent functions.
            en=s.index('\n  if (prg == PG_VDP2_NORMAL_CRAM_SPECIAL_PRIORITY_COLOROFFSET)',st)
            rest_start=en
        else:
            en=s.index(end,st+1)
            rest_start=en
        t=s[st:en]
        assert t.count('ATLAS_BIAS')==(4 if name=='int YglQuadRbg0(' else 8),(name,t.count('ATLAS_BIAS'))
        # Predicate plus negative marker in unused VDP2 normal texcoord.z.
        marker='''const int mike_filter = mikeos_saturn_texfilter &&
        (prg == PG_NORMAL || prg == PG_VDP2_NORMAL_CRAM);
    const float mike_bias = mike_filter ? 0.5f : ATLAS_BIAS;'''
        # put marker after YglGetProgram null guard, before UV use. RBG compute
        # can fetch rotated direct or palette data too; clamp at exact texel centers.
        target='  program->colornumber = input->colornumber;'
        assert t.count(target)==1
        t=t.replace(target,'  '+marker+'\n'+target,1)
        # replace original 8 atlas uses only; don't alter declaration's ATLAS_BIAS
        t=t.replace('ATLAS_BIAS','mike_bias').replace('0.5f : mike_bias','0.5f : ATLAS_BIAS')
        if name != 'int YglQuadRbg0(':
            a='tmp[0].r = tmp[1].r = tmp[2].r = tmp[3].r = tmp[4].r = tmp[5].r = 0;'
            assert t.count(a)==1
            t=t.replace(a,'tmp[0].r = tmp[1].r = tmp[2].r = tmp[3].r = tmp[4].r = tmp[5].r = mike_filter ? -12345.0f : 0;')
        else:
            # Compute RBG is a dedicated texture, sample inside its allocated
            # view rect exactly rather than adjacent scratch contents.
            for a,b in [
                ('tmp[0].s = tmp[3].s = tmp[5].s = 0;', 'tmp[0].s = tmp[3].s = tmp[5].s = mike_filter ? 0.5f : 0;'),
                ('tmp[1].s = tmp[2].s = tmp[4].s = (float)(input->cellw);','tmp[1].s = tmp[2].s = tmp[4].s = (float)(input->cellw) - (mike_filter ? 0.5f : 0);'),
                ('tmp[0].t = tmp[1].t = tmp[3].t = 0;', 'tmp[0].t = tmp[1].t = tmp[3].t = mike_filter ? 0.5f : 0;'),
                ('tmp[2].t = tmp[4].t = tmp[5].t = (float)(input->cellh);','tmp[2].t = tmp[4].t = tmp[5].t = (float)(input->cellh) - (mike_filter ? 0.5f : 0);')]:
                t=edit(t,a,b)
        s=s[:st]+t+s[en:]
        if name == 'int YglQuadRbg0(':
            # Marker must be written after existing line coordinate generation,
            # only normal shaders don't use it. Locate next return.
            st=s.index('int YglQuadRbg0(')
            en=s.index('  return 0;',st)
            s=s[:en]+'''  if (mike_filter)
    tmp[0].r = tmp[1].r = tmp[2].r = tmp[3].r = tmp[4].r = tmp[5].r = -12345.0f;
'''+s[en:]
    return s
onefile('ygles.c',ygles)
def shaders(s):
    # Inject actual per-texel sampling only on eligible VDP2 fragments.
    # Alpha/priority remain nearest hardware data; never blend palette indexes.
    a=s.index('const GLchar Yglprg_normal_f[]')
    b=s.index('const GLchar * pYglprg_normal_f[]',a)
    f=s[a:b]
    anchor='"void main()'
    pos=f.index(anchor)
    fn='''vec3 mikeRGB(ivec2 p,vec4 n) {
  vec4 t=texelFetch(s_texture,clamp(p,ivec2(0),textureSize(s_texture,0)-ivec2(1)),0);
  return t.a==n.a ? t.rgb : n.rgb;
}
vec3 mikeRGBFilter(vec2 xy,vec4 n) {
  vec2 u=xy-vec2(0.5); ivec2 p=ivec2(floor(u)); vec2 f=fract(u);
  return mix(mix(mikeRGB(p,n),mikeRGB(p+ivec2(1,0),n),f.x),
             mix(mikeRGB(p+ivec2(0,1),n),mikeRGB(p+ivec2(1,1),n),f.x),f.y);
}
'''
    def literals(t):
        import json
        return '\n'.join(json.dumps(line+'\n') for line in t.splitlines())+'\n'
    f=f[:pos]+literals(fn)+f[pos:]
    f=edit(f,'"  if(txcol.a > 0.0)\\n', '"  if(v_texcoord.z < -12000.0 && txcol.a > 0.0) txcol.rgb=mikeRGBFilter(v_texcoord.xy,txcol);\\n"\n"  if(txcol.a > 0.0)\\n')
    s=s[:a]+f+s[b:]
    a=s.index('const GLchar Yglprg_normal_cram_f[]')
    b=s.index('const GLchar Yglprg_normal_cram_special_priority_f[]',a)
    f=s[a:b];pos=f.index('"void main()')
    fn='''vec3 mikeCRAM(ivec2 p,vec4 nearestIndex,vec3 nearestColor) {
  vec4 t=texelFetch(s_texture,clamp(p,ivec2(0),textureSize(s_texture,0)-ivec2(1)),0);
  if (t.a != nearestIndex.a || t.b != nearestIndex.b) return nearestColor;
  int index=(int(t.g*65280.0)|int(t.r*255.0));
  return texelFetch(s_color,ivec2(index,0),0).rgb;
}
vec3 mikeCRAMFilter(vec2 xy,vec4 n,vec3 c) {
  vec2 u=xy-vec2(0.5); ivec2 p=ivec2(floor(u)); vec2 f=fract(u);
  return mix(mix(mikeCRAM(p,n,c),mikeCRAM(p+ivec2(1,0),n,c),f.x),
             mix(mikeCRAM(p+ivec2(0,1),n,c),mikeCRAM(p+ivec2(1,1),n,c),f.x),f.y);
}
'''
    f=f[:pos]+literals(fn)+f[pos:]
    f=edit(f,'"  fragColor = clamp(txcol+u_color_offset,vec4(0.0),vec4(1.0));\\n"', '"  if(v_texcoord.z < -12000.0) txcol.rgb=mikeCRAMFilter(v_texcoord.xy,txindex,txcol.rgb);\\n"\n"  fragColor = clamp(txcol+u_color_offset,vec4(0.0),vec4(1.0));\\n"')
    return s[:a]+f+s[b:]
onefile('yglshaderes.c',shaders)

# The historical patch skipped the actual RG DS preset because an unrelated
# board had the same A55 flags. Correct only the exact A53 preset.
def tuning(s):
    return edit(s,'-march=armv8-a+crc+fp+simd -mcpu=cortex-a53 -mtune=cortex-a53',
        '-march=armv8-a+crc+fp+simd -mcpu=cortex-a55 -mtune=cortex-a55')
onefile('libretro/Makefile',tuning)
