#!/usr/bin/env python3
from pathlib import Path
import sys
root=Path(sys.argv[1])
def rep(path, old, new):
 p=root/path
 s=p.read_text()
 assert s.count(old)==1,(path,old,s.count(old))
 p.write_text(s.replace(old,new,1))
p='plugins/gpulib/vout_pl.c'
s=(root/p).read_text()
a=s.index('static int az_psx_rect('); b=s.index('\nint vout_update(',a)
s=s[:a]+'''/* Expand only 16-bit, unscaled, active draw surfaces. A visible area inside
 * a larger VRAM texture atlas is not evidence that the atlas is scenery.
 * Preserve the original low-resolution contract. For new high modes insist
 * that the draw rectangle is tight around the display-compatible canvas. */
static int az_psx_rect(struct psx_gpu *g,int sx,int sy,int w,int h,
    int *left,int *top,int *out_w,int *out_h)
{
  int tw=w<=320 ? 320 : 640;
  int th=h<=240 ? 240 : (g->status & PSX_GPU_STATUS_DHEIGHT) ? 480 : h;
  int x=sx-(tw-w)/2,y=sy-(th-h)/2;
  unsigned a=g->ex_regs[3], b=g->ex_regs[4];
  int ax=a&1023,ay=(a>>10)&511,bx=b&1023,by=(b>>10)&511;
  if (!getenv("AZEEZ_EXPANDED_VIEWPORT") || (g->status & PSX_GPU_STATUS_RGB24)
      || g->state.enhancement_enable || g->state.downscale_enable
      || w<240 || w>640 || h<192 || h>480 || h>th || x<0 || y<0
      || x+tw>1024 || y+th>512) return 0;
  if (x<ax || y<ay || x+tw-1>bx || y+th-1>by) return 0;
  if ((w>320 || h>240) &&
      (x-ax>16 || y-ay>16 || bx-(x+tw-1)>16 || by-(y+th-1)>16)) return 0;
  *left=x; *top=y; *out_w=tw; *out_h=th; return 1;
}
'''+s[b:]
s=s.replace('    int left,top;\n    if (az_psx_rect(gpu,src_x,src_y,&left,&top)) {','    int left,top,ow,oh;\n    if (az_psx_rect(gpu,src_x+src_x2,src_y,w,h,&left,&top,&ow,&oh)) {')
s=s.replace('gpu->state.w_out_old!=320 || gpu->state.h_out_old!=240','gpu->state.w_out_old!=ow || gpu->state.h_out_old!=oh').replace('cbs->pl_vout_set_mode(320,240,320,240,16);','cbs->pl_vout_set_mode(ow,oh,ow,oh,16);').replace('gpu->state.w_out_old=320; gpu->state.h_out_old=240;','gpu->state.w_out_old=ow; gpu->state.h_out_old=oh;').replace('0,0,0,320,240,gpu->state.dims_changed','0,0,0,ow,oh,gpu->state.dims_changed')
(root/p).write_text(s)
# Shared presenter: integer factors per hardware raster axis; no fractions and
# no discard/crop for unusual over-480-line PAL/overscan modes.
p='frontend/libretro.c'
s=(root/p).read_text()
a=s.index('   if (getenv("AZEEZ_EXPANDED_VIEWPORT") && vout_width > 0 && vout_height > 0 &&',s.index('void retro_run'))
b=s.index('\n   vout_fb_dirty = 0;',a)
s=s[:a]+'''   if (getenv("AZEEZ_EXPANDED_VIEWPORT") && vout_width > 0 && vout_height > 0 &&
       vout_width <= 640 && vout_height <= 480) {
      static uint32_t az_frame[640*480];
      const int bpp = current_fmt == RETRO_PIXEL_FORMAT_XRGB8888 ? 4 : 2;
      const int sx=vout_width<=320 ? 2 : 1, sy=vout_height<=240 ? 2 : 1;
      const int width=vout_width*sx, height=vout_height*sy;
      const int left=(640-width)/2, top=(480-height)/2;
      unsigned char *dst=(unsigned char*)az_frame;
      if (vout_buf_ptr && vout_pitch_b >= vout_width*bpp) {
         if (top) memset(dst,0,(size_t)640*top*bpp);
         if (top+height<480) memset(dst+(size_t)(top+height)*640*bpp,0,(size_t)(480-top-height)*640*bpp);
         for (int y=0;y<vout_height;y++) {
            const unsigned char *src=(const unsigned char*)vout_buf_ptr+(size_t)y*vout_pitch_b;
            unsigned char *row=dst+((size_t)(top+y*sy)*640)*bpp;
            if (left) memset(row,0,left*bpp);
            if (left+width<640) memset(row+(left+width)*bpp,0,(640-left-width)*bpp);
            if(sx==1) memcpy(row+left*bpp,src,vout_width*bpp);
            else if(bpp==2) {
               const uint16_t *in=(const uint16_t*)src;
               uint16_t *out=(uint16_t*)row+left;
               for(int x=0;x<vout_width;x++) out[2*x]=out[2*x+1]=in[x];
            } else {
               const uint32_t *in=(const uint32_t*)src;
               uint32_t *out=(uint32_t*)row+left;
               for(int x=0;x<vout_width;x++) out[2*x]=out[2*x+1]=in[x];
            }
            if(sy==2) memcpy(row+640*bpp,row,640*bpp);
         }
         video_cb(dst,640,480,640*bpp);
      } else video_cb(NULL,640,480,640*bpp);
   } else video_cb((vout_fb_dirty || !vout_can_dupe) ? vout_buf_ptr : NULL,
       vout_width, vout_height, vout_pitch_b);'''+s[b:]
# Own the intermediate native buffer: a frontend framebuffer may be a different
# geometry from the 640x480 canvas advertised by this route.
s=s.replace('   ret = environ_cb(RETRO_ENVIRONMENT_GET_CURRENT_SOFTWARE_FRAMEBUFFER, &fb);','   ret = !getenv("AZEEZ_EXPANDED_VIEWPORT") && environ_cb(RETRO_ENVIRONMENT_GET_CURRENT_SOFTWARE_FRAMEBUFFER, &fb);')
(root/p).write_text(s)
# Config through existing callback synchronization (drains async GPU work).
rep('frontend/plugin_lib.h','\t\tint   enhancement_tex_adj;','\t\tint   enhancement_tex_adj;\n\t\tint   mikeos_texture_filter;')
rep('plugins/gpu_neon/psx_gpu/psx_gpu.h','  u8 texture_8bpp_odd_cache[16][256 * 256];','''  u8 texture_8bpp_odd_cache[16][256 * 256];
  /* Appended: do not alter the existing SIMD/assembly layout. */
  u32 mikeos_texture_filter;
  u8 mikeos_u_min, mikeos_u_max, mikeos_v_min, mikeos_v_max;
  s8 mikeos_filter_weights[MAX_BLOCKS_PER_ROW][8][2];''')
rep('plugins/gpu_neon/psx_gpu_if.c','  egpu.hack_texture_adj = cbs->gpu_neon.enhancement_tex_adj;','''  egpu.hack_texture_adj = cbs->gpu_neon.enhancement_tex_adj;
#ifdef SIMD_BUILD
  egpu.mikeos_texture_filter = !!cbs->gpu_neon.mikeos_texture_filter;
#endif''')
rep('plugins/gpu_neon/psx_gpu/psx_gpu.c','  psx_gpu->primitive_type = PRIMITIVE_TYPE_TRIANGLE;','''  psx_gpu->primitive_type = PRIMITIVE_TYPE_TRIANGLE;
  if (psx_gpu->mikeos_texture_filter && (flags & RENDER_FLAGS_TEXTURE_MAP)) {
    psx_gpu->mikeos_u_min = a->u < b->u ? (a->u < c->u ? a->u : c->u) : (b->u < c->u ? b->u : c->u);
    psx_gpu->mikeos_u_max = a->u > b->u ? (a->u > c->u ? a->u : c->u) : (b->u > c->u ? b->u : c->u);
    psx_gpu->mikeos_v_min = a->v < b->v ? (a->v < c->v ? a->v : c->v) : (b->v < c->v ? b->v : c->v);
    psx_gpu->mikeos_v_max = a->v > b->v ? (a->v > c->v ? a->v : c->v) : (b->v > c->v ? b->v : c->v);
  }''')
p='plugins/gpu_neon/psx_gpu/psx_gpu_simd.c'
s=(root/p).read_text()
a=s.index('#define setup_blocks_store_shaded_textured(')
s=s[:a]+'''/* NEON block setup retains sub-texel weights separately. Native point
 * rounding adds 0.5 first; use signed offsets relative to the actual nearest
 * texel so exact integer UVs are not blurred. Clip to primitive UV bounds,
 * hardware texture window, and 16-bit physical VRAM edge. */
static inline int az_weight(u32 q,u8 lo,u8 hi,u8 mask)
{
  unsigned base=q>>16, index=base&mask;
  int frac=(int)((q>>8)&255)-128;
  int neighbour=(int)base+(frac>0 ? 1 : -1);
  if (!frac || base>255 || base<lo || base>hi ||
      neighbour<lo || neighbour>hi ||
      ((neighbour&mask)-(int)index)!=(frac>0?1:-1)) return 0;
  return frac;
}
static inline void az_capture_weights(psx_gpu_struct *g,block_struct *block,
                                      vec_4x32u u,vec_4x32u v,u32 du4,u32 dv4)
{
  if (!g->mikeos_texture_filter) return;
  s8 (*weights)[2]=g->mikeos_filter_weights[block-g->blocks];
  if (g->hacks_active & (AHACK_TEXTURE_ADJ_U|AHACK_TEXTURE_ADJ_V)) {
    memset(weights,0,16); return;
  }
  for(int i=0;i<8;i++) {
    u32 us=u.u32[i&3]+(i>=4?du4:0),vs=v.u32[i&3]+(i>=4?dv4:0);
    int fx=az_weight(us,g->mikeos_u_min,g->mikeos_u_max,g->texture_mask_width);
    int fy=az_weight(vs,g->mikeos_v_min,g->mikeos_v_max,g->texture_mask_height);
    if (((g->texture_settings>>7)&3)>=TEXTURE_MODE_16BPP) {
      int x=(g->current_texture_page&15)*64+g->texture_window_x+((us>>16)&g->texture_mask_width);
      int y=(g->current_texture_page>>4)*256+g->texture_window_y+((vs>>16)&g->texture_mask_height);
      if((fx<0&&x<=0)||(fx>0&&x>=1023))fx=0;
      if((fy<0&&y<=0)||(fy>0&&y>=511))fy=0;
    }
    weights[i][0]=fx;weights[i][1]=fy;
  }
}

'''+s[a:]
# capture current coordinates before block advancement
a='  gvdupq_l_u32(dx8, gvlo(uvrg_dx8), 0);'
assert s.count(a)==1,s.count(a)
s=s.replace(a,'  az_capture_weights(psx_gpu,block,u_block,v_block,uvrg_dx4.u32[0],uvrg_dx4.u32[1]); \\\n'+a,1)
a='  gvdupq_l_u32(dx8, uv_dx8, 0);'
assert s.count(a)==1
s=s.replace(a,'  az_capture_weights(psx_gpu,block,u_block,v_block,uv_dx4.u32[0],uv_dx4.u32[1]); \\\n'+a,1)
a=s.index('void texture_blocks_4bpp(')
s=s[:a]+'''static inline unsigned az_swizzle(unsigned u,unsigned v)
{
  return (u&15)|((v&15)<<4)|((u&240)<<4)|((v&240)<<8);
}
static inline u16 az_texel(psx_gpu_struct *g,unsigned mode,unsigned u,unsigned v)
{
  if(mode==TEXTURE_MODE_16BPP) return ((const u16*)g->texture_page_ptr)[v*1024+u];
  return g->clut_ptr[((const u8*)g->texture_page_ptr)[az_swizzle(u,v)]];
}
static inline u16 az_same_coverage(u16 center,u16 other)
{
  /* PSX zero is transparent; bit15 controls semi-transparency/mask. */
  return !other || ((other^center)&0x8000) ? center : other;
}
static inline u16 az_bilinear(u16 c,u16 cx,u16 cy,u16 cxy,int fx,int fy)
{
  if (!c || (!fx&&!fy)) return c;
  cx=az_same_coverage(c,cx);cy=az_same_coverage(c,cy);cxy=az_same_coverage(c,cxy);
  unsigned x=fx<0?-fx:fx,y=fy<0?-fy:fy;
  unsigned w0=(256-x)*(256-y),w1=x*(256-y),w2=(256-x)*y,w3=x*y;
  u16 out=c&0x8000;
  for(int sh=0;sh<15;sh+=5)
    out|=(((w0*((c>>sh)&31)+w1*((cx>>sh)&31)+w2*((cy>>sh)&31)+w3*((cxy>>sh)&31)+32768)>>16)&31)<<sh;
  return out ? out : c;
}
static void az_filtered_blocks(psx_gpu_struct *g,unsigned mode)
{
  for(unsigned b=0;b<g->num_blocks;b++) {
    block_struct *block=&g->blocks[b];
    for(int i=0;i<8;i++) {
      unsigned uv=block->uv.e[i];
      unsigned u=mode==TEXTURE_MODE_16BPP ? uv&255 : (uv&15)|((uv>>4)&240);
      unsigned v=mode==TEXTURE_MODE_16BPP ? uv>>8 : ((uv>>4)&15)|((uv>>8)&240);
      u16 c=az_texel(g,mode,u,v);
      int fx=g->mikeos_filter_weights[b][i][0],fy=g->mikeos_filter_weights[b][i][1];
      if(c&&(fx||fy)) {
        unsigned nx=u+(fx>0)-(fx<0),ny=v+(fy>0)-(fy<0);
        c=az_bilinear(c,az_texel(g,mode,nx,v),az_texel(g,mode,u,ny),az_texel(g,mode,nx,ny),fx,fy);
      }
      block->texels.e[i]=c;
    }
  }
}

'''+s[a:]
a='  if(psx_gpu->current_texture_mask & psx_gpu->dirty_textures_4bpp_mask)\n    update_texture_4bpp_cache(psx_gpu);\n\n  while(num_blocks)'
assert s.count(a)==1
s=s.replace(a,a.replace('\n\n  while','\n  if(psx_gpu->mikeos_texture_filter && psx_gpu->primitive_type==PRIMITIVE_TYPE_TRIANGLE) { az_filtered_blocks(psx_gpu,TEXTURE_MODE_4BPP); return; }\n\n  while'),1)
a='  const u8 * __restrict__ texture_ptr_8bpp = psx_gpu->texture_page_ptr;'
assert s.count(a)==1
s=s.replace(a,'  if(psx_gpu->mikeos_texture_filter && psx_gpu->primitive_type==PRIMITIVE_TYPE_TRIANGLE) { az_filtered_blocks(psx_gpu,TEXTURE_MODE_8BPP); return; }\n\n'+a,1)
a='  const u16 * __restrict__ texture_ptr_16bpp = psx_gpu->texture_page_ptr;'
assert s.count(a)==1
s=s.replace(a,'  if(psx_gpu->mikeos_texture_filter && psx_gpu->primitive_type==PRIMITIVE_TYPE_TRIANGLE) { az_filtered_blocks(psx_gpu,TEXTURE_MODE_16BPP); return; }\n  '+a,1)
(root/p).write_text(s)
# Libretro option, and L3 release-triggered single press. Original game input
# always passed. Waiting for release avoids firing if an L3+R3 chord forms.
p='frontend/libretro_core_options.h'
rep(p,'   {\n      "pcsx_rearmed_neon_enhancement_enable",','''   {
      "pcsx_rearmed_mikeos_texture_filter",
      "(GPU) Texture Filtering",
      "Texture Filtering",
      "True affine polygon texture sampling, not screen scaling. Bilinear filters opaque triangle texels; sprites, transparency and mask bits are preserved. L3 also cycles; filtered guest VRAM is a visual enhancement, so use Nearest for strict accuracy.",
      NULL,
      "gpu_neon",
      {
         { "nearest", "Nearest / Point" },
         { "bilinear", "Bilinear" },
         { NULL, NULL },
      },
      "nearest",
   },
   {
      "pcsx_rearmed_neon_enhancement_enable",''')
p='frontend/libretro.c'
rep(p,'static int in_dualshock_analog_combo = 0;','''static int in_dualshock_analog_combo = 0;
#ifdef GPU_NEON
static bool az_l3_down,az_l3_chord;
static bool az_l3_pending;
static void az_psx_filter_input(int buttons)
{
   const int l3=1<<RETRO_DEVICE_ID_JOYPAD_L3;
   if(buttons&l3) {
      if(!az_l3_down) az_l3_chord=false;
      if(buttons&~l3) az_l3_chord=true;
      az_l3_down=true;
   } else if(az_l3_down) {
      az_l3_pending=!az_l3_chord && buttons==0;
      az_l3_down=az_l3_chord=false;
   }
}
#endif''')
rep(p,'   update_variables(false);\n\n   if (plugins_opened)','''#ifdef GPU_NEON
   az_l3_down=az_l3_chord=az_l3_pending=false;
#endif
   update_variables(false);

   if (plugins_opened)''')
rep(p,'   var.key = "pcsx_rearmed_neon_enhancement_enable";','''   var.key = "pcsx_rearmed_mikeos_texture_filter";
   var.value = NULL;
   if(environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE,&var) && var.value)
      pl_rearmed_cbs.gpu_neon.mikeos_texture_filter=!strcmp(var.value,"bilinear");
   else if(!in_flight) pl_rearmed_cbs.gpu_neon.mikeos_texture_filter=0;
   if(!in_flight) {
      const char *initial=getenv("MIKEOS_PSX_FILTER_DEFAULT");
      if(initial&&(!strcmp(initial,"nearest")||!strcmp(initial,"bilinear"))) {
         struct retro_variable f={"pcsx_rearmed_mikeos_texture_filter",initial};
         pl_rearmed_cbs.gpu_neon.mikeos_texture_filter=!strcmp(initial,"bilinear");
         environ_cb(RETRO_ENVIRONMENT_SET_VARIABLE,&f);
      }
   }
   var.value = NULL;
   var.key = "pcsx_rearmed_neon_enhancement_enable";''')
rep(p,'      switch (type)\n      {\n      case PSE_PAD_TYPE_GUNCON:', '''#ifdef GPU_NEON
      if(i==0 && (type==PSE_PAD_TYPE_STANDARD || type==PSE_PAD_TYPE_ANALOGPAD || type==PSE_PAD_TYPE_ANALOGJOY))
         az_psx_filter_input(ret);
#endif
      switch (type)
      {
      case PSE_PAD_TYPE_GUNCON:''')
rep(p,'   psxRegs.stop = 0;\n   psxCpu->Execute(&psxRegs);','''#ifdef GPU_NEON
   if(az_l3_pending) {
      az_l3_pending=false;
      const bool next=!pl_rearmed_cbs.gpu_neon.mikeos_texture_filter;
      struct retro_variable f={"pcsx_rearmed_mikeos_texture_filter",next?"bilinear":"nearest"};
      environ_cb(RETRO_ENVIRONMENT_SET_VARIABLE,&f);
      pl_rearmed_cbs.gpu_neon.mikeos_texture_filter=next;
      /* The callback drains pending GPU work before applying renderer config. */
      plugin_call_rearmed_cbs();
   }
#endif
   psxRegs.stop = 0;
   psxCpu->Execute(&psxRegs);''')
