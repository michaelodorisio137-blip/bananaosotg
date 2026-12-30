#ifndef DKC_OVERWORLD_H
#define DKC_OVERWORLD_H
/* DKC GBC's live regional map loader: bank 5 pointer table 4aa9,
 * bank 0f map columns, 18 tile + 18 attr bytes per column. The guest
 * copies those planes into alternating 32-byte WRAM spans, and loads
 * four 2KiB signed-index tile blocks. Compare the entire authored map
 * and atlas against the running guest before expanding, not the stale
 * 32x32 VRAM ring. No retail art bytes are built into this module. */
enum { DKOW_N=7,DKOW_H=30,DKOW_MAXW=48 };
struct dkc_ow_map {size_t map,art,pal;unsigned cols;};
struct dkc_ow_tile {uint8_t t,a;};
static unsigned dkc_ow_id,dkc_ow_last;
static struct dkc_ow_map dkc_ow_maps[DKOW_N];
static uint8_t dkc_ow_indices[DKOW_N][240][384];
static uint8_t dkc_ow_source_index[144][384];
static bool dkc_ow_prepared;
static uint32_t dkc_ow_cached_palette[144][32],dkc_ow_scanpal[144][32],dkc_ow_cached_scene[384*240];
static unsigned dkc_ow_scanlines;
/* Captured immediately before SameBoy renders each physical LCD row. */
static void dkc_ow_capture_palette(GB_gameboy_t*g,unsigned y){
 if(y==0)dkc_ow_scanlines=0;
 if(y>=144||!dkc_family(g)||dkc_ow_scanlines!=y)return;
 memcpy(dkc_ow_scanpal[y],g->background_palettes_rgb,sizeof dkc_ow_scanpal[y]);dkc_ow_scanlines++;
}
static unsigned dkc_ow_cached_id;
static bool dkc_ow_bounds(const GB_gameboy_t*g,size_t o,size_t n){return o<=g->rom_size&&n<=g->rom_size-o;}
static unsigned dkc_ow_le16(const uint8_t*p){return p[0]|((unsigned)p[1]<<8);}
static bool dkc_ow_meta(const GB_gameboy_t*g,unsigned i,struct dkc_ow_map*m){
 const size_t bank5=5*0x4000,bankf=15*0x4000;
 if(i>=DKOW_N||!dkc_ow_bounds(g,bank5+0xaa9+2*i,2))return false;
 unsigned p=dkc_ow_le16(g->rom+bank5+0xaa9+2*i);
 if(p<0x4000||p>0x7ff3)return false;
 const uint8_t*d=g->rom+bank5+p-0x4000;
 unsigned mp=dkc_ow_le16(d+4),pp=dkc_ow_le16(d+8),ap=dkc_ow_le16(d+10);
 if(mp<0x4000||mp>=0x8000||pp<0x4000||pp>0x7f80||ap<0x4000||ap>=0x8000)return false;
 m->map=bankf+mp-0x4000;m->pal=bankf+pp-0x4000;m->art=(size_t)d[12]*0x4000+ap-0x4000;
 if(!dkc_ow_bounds(g,m->map,1))return false;
 m->cols=g->rom[m->map];
 /* These are the actual widths in the cartridge's table. Restrict to
  * the supported geometry and complete source range; do not infer
  * arbitrary map dimensions from a stale ring. */
 static const uint8_t widths[DKOW_N]={36,44,48,44,44,44,40};
 return m->cols==widths[i]&&dkc_ow_bounds(g,m->map+1,m->cols*36)&&dkc_ow_bounds(g,m->art,8192)&&dkc_ow_bounds(g,m->pal,128);
}
static inline struct dkc_ow_tile dkc_ow_source(const GB_gameboy_t*g,const struct dkc_ow_map*m,unsigned x,unsigned y){
 size_t p=m->map+1+x*36+y;return(struct dkc_ow_tile){g->rom[p],g->rom[p+18]};
}
static bool dkc_ow_prove(GB_gameboy_t*g,const struct dkc_ow_map*m){
 unsigned sx=g->io_registers[GB_IO_SCX],sy=g->io_registers[GB_IO_SCY],ctrl=g->io_registers[GB_IO_LCDC];
 if(!m->cols||g->ram_size<0x3000||g->vram_size<16384||sy!=0||(ctrl&0x98)!=0x80||sx+160>m->cols*8)return false;
 const uint8_t*live=g->ram+0x1000,*src=g->rom+m->map+1;
 for(unsigned j=0;j<2*m->cols;j++)if(memcmp(live+32*j,src+18*j,18))return false;
 const uint8_t*art=g->rom+m->art;
 for(unsigned b=0;b<2;b++){
  const uint8_t*v=g->vram+b*8192,*a=art+b*4096;
  if(memcmp(v+4096,a,2048)||memcmp(v+2048,a+2048,2048))return false;
 }
 /* Unique absolute camera: maximum source width is 384, hence a
  * 160px native aperture cannot start at or beyond x=256. */
 for(unsigned y=0;y<18;y++)for(unsigned x=sx/8;x<=(sx+159)/8;x++){
  const struct dkc_ow_tile t=dkc_ow_source(g,m,x,y);
  unsigned off=0x1800+y*32+(x&31);
  if(g->vram[off]!=t.t||g->vram[off+8192]!=t.a)return false;
 }
 return true;
}
static inline unsigned dkc_ow_index(const GB_gameboy_t*g,const struct dkc_ow_map*m,struct dkc_ow_tile t,unsigned x,unsigned y){
 size_t p=m->art+(t.a&8?4096:0)+t.t*16+2*(y^((t.a&64)?7:0));
 unsigned bit=x^((t.a&32)?0:7);
 return ((g->rom[p]>>bit)&1)|(((g->rom[p+1]>>bit)&1)<<1);
}
static inline unsigned dkc_ow_color(const GB_gameboy_t*g,const struct dkc_ow_map*m,struct dkc_ow_tile t,unsigned x,unsigned y){
 unsigned z=dkc_ow_index(g,m,t,x,y);
 return dkc_ow_le16(g->rom+m->pal+2*((t.a&7)*4+z));
}
static unsigned dkc_ow_dist(unsigned a,unsigned b){
 int r=(int)(a&31)-(int)(b&31),c=(int)((a>>5)&31)-(int)((b>>5)&31),v=(int)((a>>10)&31)-(int)((b>>10)&31);
 return r*r+c*c+v*v;
}
static unsigned dkc_ow_vertical(const GB_gameboy_t*g,const struct dkc_ow_map*m,struct dkc_ow_tile up,struct dkc_ow_tile t){
 unsigned score=0;for(unsigned x=0;x<8;x++)score+=dkc_ow_dist(dkc_ow_color(g,m,up,x,7),dkc_ow_color(g,m,t,x,0));
 return score;
}
static unsigned dkc_ow_horizontal(const GB_gameboy_t*g,const struct dkc_ow_map*m,struct dkc_ow_tile l,struct dkc_ow_tile t){
 unsigned score=0;for(unsigned y=0;y<8;y++)score+=dkc_ow_dist(dkc_ow_color(g,m,l,7,y),dkc_ow_color(g,m,t,0,y));
 return score;
}
/* World-specific, source-authenticated material pools. Coordinates
 * select 16x16 texture clusters that were reviewed against the actual
 * loaded map; no doors, labels, bridges, structures or map nodes.
 * Values are coordinates only, never game artwork. */
enum dkow_material {DOW_SEA0,DOW_FOL1,DOW_ROCK1,DOW_SEA1,DOW_GREEN2,DOW_ROCK2,DOW_GAP2,DOW_FOL3,DOW_SEA3,DOW_ICE4,DOW_SNOW4,DOW_SEA4,DOW_ROCK5,DOW_SEA5,DOW_ROCK6,DOW_SEA6,DOW_SKY0,DOW_PEAK0,DOW_FALL1,DOW_SKY2,DOW_CLIFF2,DOW_SKY3,DOW_SKY4,DOW_PEAK4,DOW_SKY5,DOW_TOP6,DOW_VOID6};
#define POOL(name,...) static const uint16_t name[]={__VA_ARGS__}
#define XY(x,y) ((x)/8|(((y)/8)<<8))
POOL(dow_sea0,XY(0,80),XY(96,80),XY(96,96),XY(64,128),XY(256,128),XY(272,128));
POOL(dow_fol1,XY(0,48),XY(16,48),XY(0,112),XY(48,112),XY(80,32),XY(128,0),XY(216,32),XY(208,48),XY(224,48));
POOL(dow_rock1,XY(128,96),XY(144,96),XY(128,112),XY(144,112),XY(128,128),XY(144,128),XY(160,128),XY(176,128));
POOL(dow_sea1,XY(224,112),XY(240,112),XY(240,128),XY(256,128),XY(272,128));
POOL(dow_green2,XY(0,112),XY(0,120),XY(0,128),XY(16,128),XY(48,120),XY(48,128),XY(64,128),XY(80,128),XY(144,128),XY(160,128),XY(176,128),XY(256,128));
POOL(dow_rock2,XY(96,112),XY(112,96),XY(112,112),XY(112,120),XY(112,128),XY(128,96),XY(128,112),XY(128,120));
POOL(dow_gap2,XY(16,0),XY(48,16),XY(32,16),XY(0,16));
POOL(dow_fol3,XY(0,96),XY(16,96),XY(32,96),XY(48,96),XY(64,96),XY(0,112),XY(16,112),XY(32,112),XY(48,112),XY(64,112),XY(80,112),XY(0,128),XY(16,128),XY(32,128),XY(48,128),XY(64,128),XY(80,128),XY(112,128),XY(128,128));
POOL(dow_sea3,XY(176,128),XY(192,128),XY(208,128),XY(224,128),XY(240,128),XY(208,112),XY(224,112),XY(240,112));
POOL(dow_ice4,XY(0,128),XY(16,128),XY(32,128),XY(48,128),XY(208,96),XY(224,96));
POOL(dow_snow4,XY(80,128),XY(96,128),XY(112,128),XY(128,128),XY(80,112),XY(272,128),XY(280,128));
POOL(dow_sea4,XY(160,128),XY(168,128),XY(192,128),XY(200,128),XY(208,128),XY(216,128),XY(224,128),XY(232,128));
POOL(dow_rock5,XY(16,80),XY(32,80),XY(48,80),XY(96,80),XY(112,80),XY(128,80),XY(176,96),XY(208,96),XY(224,96),XY(240,96),XY(272,80));
POOL(dow_sea5,XY(112,120),XY(120,120),XY(128,120),XY(136,120),XY(144,120),XY(152,120),XY(160,120),XY(168,120),XY(176,120));
POOL(dow_rock6,XY(0,0),XY(16,0),XY(32,0),XY(48,0),XY(64,0),XY(80,0),XY(96,0),XY(0,80),XY(16,80),XY(32,80),XY(208,80),XY(224,80),XY(240,96),XY(288,112));
POOL(dow_sea6,XY(144,128),XY(152,128),XY(160,128),XY(168,128),XY(176,128),XY(184,128),XY(192,128));
POOL(dow_sky0,XY(0,0),XY(16,0),XY(32,0),XY(80,0),XY(96,0),XY(112,0),XY(0,16),XY(16,16),XY(80,16),XY(96,16),XY(112,16),XY(240,0),XY(256,0),XY(272,0));
POOL(dow_peak0,XY(192,0),XY(208,0),XY(224,0),XY(208,32),XY(224,32));
POOL(dow_fall1,XY(272,0),XY(288,0),XY(272,16),XY(288,16),XY(272,32),XY(288,32));
POOL(dow_sky2,XY(0,0),XY(16,0),XY(32,0),XY(48,0),XY(64,0),XY(80,0),XY(96,0),XY(112,0),XY(336,0),XY(352,0),XY(0,16),XY(16,16),XY(32,16),XY(48,16));
POOL(dow_cliff2,XY(192,0),XY(208,0),XY(224,0),XY(240,0),XY(256,0),XY(272,0),XY(288,0),XY(304,0),XY(192,16),XY(208,16),XY(224,16),XY(240,16),XY(256,16));
POOL(dow_sky3,XY(16,0),XY(32,0),XY(48,0),XY(64,0),XY(96,0),XY(112,0),XY(128,0),XY(144,0),XY(160,0),XY(176,0),XY(192,0),XY(208,0),XY(224,0),XY(240,0),XY(256,0),XY(272,0),XY(288,0),XY(304,0));
POOL(dow_sky4,XY(32,0),XY(48,0),XY(64,0),XY(112,0),XY(128,0),XY(144,0),XY(208,0),XY(224,0),XY(240,0),XY(256,0),XY(272,0),XY(288,0),XY(32,8),XY(112,8),XY(224,8),XY(256,8));
POOL(dow_peak4,XY(176,0),XY(184,0),XY(192,0),XY(176,16),XY(192,16));
POOL(dow_sky5,XY(0,0),XY(16,0),XY(48,0),XY(64,0),XY(80,0),XY(96,0),XY(112,0),XY(128,0),XY(144,0),XY(160,0),XY(176,0),XY(192,0),XY(208,0),XY(224,0),XY(240,0),XY(256,0),XY(288,0),XY(304,0),XY(320,0));
POOL(dow_top6,XY(0,0),XY(16,0),XY(32,0),XY(48,0),XY(64,0),XY(80,0),XY(96,0),XY(224,0),XY(240,0),XY(256,0),XY(288,0));
POOL(dow_void6,XY(128,0),XY(144,0),XY(160,0),XY(176,0),XY(192,0),XY(208,0));
#undef XY
#undef POOL
struct dkow_pool {const uint16_t*p;unsigned n;};
#define P(a) {a,sizeof(a)/sizeof(*a)}
static const struct dkow_pool dkc_ow_pools[]={P(dow_sea0),P(dow_fol1),P(dow_rock1),P(dow_sea1),P(dow_green2),P(dow_rock2),P(dow_gap2),P(dow_fol3),P(dow_sea3),P(dow_ice4),P(dow_snow4),P(dow_sea4),P(dow_rock5),P(dow_sea5),P(dow_rock6),P(dow_sea6),P(dow_sky0),P(dow_peak0),P(dow_fall1),P(dow_sky2),P(dow_cliff2),P(dow_sky3),P(dow_sky4),P(dow_peak4),P(dow_sky5),P(dow_top6),P(dow_void6)};
#undef P
static unsigned dkc_ow_material_for(unsigned id,int x,int depth){
 switch(id){
 case 0:return DOW_SEA0;
 case 1:if(x<80+(depth&16))return DOW_FOL1;return x>=208-depth/4&&x<320+depth/4?DOW_SEA1:DOW_ROCK1;
 case 2:if(x>=32-depth/8&&x<48+depth/8)return DOW_GAP2;return x>=112-(depth&16)&&x<160+depth/8?DOW_ROCK2:DOW_GREEN2;
 case 3:return x>=160-depth/4&&x<288+depth/4?DOW_SEA3:DOW_FOL3;
 case 4:if(x>=160-depth/4&&x<240+depth/4)return DOW_SEA4;return x<80-depth/6?DOW_ICE4:DOW_SNOW4;
 case 5:return x>=96-depth/6&&x<192+depth/4?DOW_SEA5:DOW_ROCK5;
 default:return x>=112-depth/4&&x<256+depth/4?DOW_SEA6:DOW_ROCK6;
 }
}
static unsigned dkc_ow_upper_material(unsigned id,int x,int depth){
 switch(id){
 case 0:return DOW_SKY0;
 case 1:return DOW_FOL1;
 case 2:return x>=144+depth/2&&x<336-depth/2?DOW_CLIFF2:DOW_SKY2;
 case 3:return DOW_SKY3;
 case 4:return DOW_SKY4;
 case 5:return DOW_SKY5;
 default:return x<96+depth/4||x>=224-depth/4?DOW_TOP6:DOW_VOID6;
 }
}
static unsigned dkc_ow_hashxy(unsigned x,unsigned y,unsigned id){
 unsigned z=x*0x45d9f3bu^y*0x119de1f3u^id*0x9e3779b9u;return(z^(z>>16))*0x45d9f3bu;
}
/* Palette-index texture quilting. Each candidate is a 14px crop
 * from a reviewed native 16x16 texture cluster. Fractional placement
 * offsets are integer pixels, never resampling. Overlapping native
 * patches are selected by real edge colors, then joined with a
 * minimum-error seam. All original artwork is excluded from writes.
 * Computed once per ROM at startup; no frame-time synthesis. */
enum {DOW_PATCH=14,DOW_OVER=6,DOW_MATERIALS=27};
static inline unsigned dkc_ow_src_index(const GB_gameboy_t*g,const struct dkc_ow_map*m,unsigned x,unsigned y){
 struct dkc_ow_tile t=dkc_ow_source(g,m,x/8,y/8);
 return (t.a&7)*4+dkc_ow_index(g,m,t,x&7,y&7);
}
static inline int dkc_ow_dest_y(bool top,unsigned d){return top?47-(int)d:192+(int)d;}
static inline unsigned dkc_ow_qsample(unsigned px,unsigned py,unsigned i,unsigned j,bool top){
 return dkc_ow_source_index[py+(top?DOW_PATCH-1-j:j)][px+i];
}
static inline unsigned dkc_ow_qclass(unsigned id,int x,int d,bool top){
 return top?dkc_ow_upper_material(id,x,d):dkc_ow_material_for(id,x,d);
}
static void dkc_ow_quilt_half(GB_gameboy_t*g,const struct dkc_ow_map*m,unsigned id,unsigned width,unsigned pad,bool top,uint16_t dist[32][32]){
 uint8_t (*dst)[384]=dkc_ow_indices[id];
 uint8_t used[48][384]={0},material[48][384];
 unsigned last_used[DOW_MATERIALS][32]={0},serial=0;
 unsigned sky_index[DOW_MATERIALS]={0};
 if(top)for(unsigned mat=0;mat<DOW_MATERIALS;mat++){
  if(mat!=DOW_SKY2&&mat!=DOW_SKY4&&mat!=DOW_SKY5)continue;
  const struct dkow_pool*p=&dkc_ow_pools[mat];unsigned hist[32]={0};
  for(unsigned k=0;k<p->n;k++){unsigned px=(p->p[k]&255)*8,py=(p->p[k]>>8)*8;if(px+16>m->cols*8||py+16>144)continue;for(unsigned j=0;j<16;j++)for(unsigned i=0;i<16;i++)hist[dkc_ow_source_index[py+j][px+i]]++;}
  for(unsigned j=1;j<32;j++)if(hist[j]>hist[sky_index[mat]])sky_index[mat]=j;
 }
 for(unsigned d=0;d<48;d++)for(unsigned x=0;x<width;x++)
  material[d][x]=dkc_ow_qclass(id,(int)x-(int)pad*8,(int)d,top);
 for(unsigned d0=0;d0<48;d0+=9){
  int shift=d0?-(int)(dkc_ow_hashxy(d0,top?1:0,id)%6):0;
  for(int x0=shift;x0<(int)width;x0+=9){
   /* Each class has its own candidate and seam. A coast or cliff
    * contour is not forced onto a square patch boundary. */
   uint32_t classes=0;
   for(unsigned j=0;j<DOW_PATCH&&d0+j<48;j++)for(unsigned i=0;i<DOW_PATCH;i++){
    int x=x0+(int)i;if(x<0||x>=(int)width)continue;
    classes|=UINT32_C(1)<<material[d0+j][x];
   }
   for(unsigned mat=0;mat<DOW_MATERIALS;mat++){
    if(!(classes&(UINT32_C(1)<<mat)))continue;
    const struct dkow_pool*p=&dkc_ow_pools[mat];
    unsigned variants=p->n*4,start=dkc_ow_hashxy((unsigned)x0,d0,id+mat+(top?31:0))%variants;
    unsigned best=UINT32_MAX,bpx=0,bpy=0,base=0;
    for(unsigned n=0;n<variants;n++){
     unsigned k=(start+n)%variants,k0=k/4,px=(p->p[k0]&255)*8+((k&1)?2:0),py=(p->p[k0]>>8)*8+((k&2)?2:0);
     if(px+DOW_PATCH>m->cols*8||py+DOW_PATCH>144)continue;
     unsigned score=0,count=0,non_sky=0;
     for(unsigned j=0;j<DOW_PATCH&&d0+j<48;j++)for(unsigned i=0;i<DOW_PATCH;i++){
      int x=x0+(int)i;if(x<0||x>=(int)width||material[d0+j][x]!=mat)continue;
      unsigned v=dkc_ow_qsample(px,py,i,j,top);
      if(top&&d0>=12&&(mat==DOW_SKY2||mat==DOW_SKY4||mat==DOW_SKY5))non_sky+=(dist[v][sky_index[mat]]>100);
      if(used[d0+j][x]){score+=dist[v][dst[dkc_ow_dest_y(top,d0+j)][x]];count++;}
      else if(d0+j==0){unsigned by=top?48:191;score+=2*dist[v][dst[by][x]];count+=2;}
     }
     score=count?score/count:0;
     if(non_sky)score+=non_sky*(mat==DOW_SKY5?5:2);
     if(last_used[mat][k0]){unsigned ago=serial-last_used[mat][k0];if(ago<12)score+=(12-ago)*35;}
     score+=n%7;
     if(score<best){best=score;bpx=px;bpy=py;base=k0;}
    }
    if(best==UINT32_MAX)continue;
    last_used[mat][base]=++serial;
    /* Seam paths through the existing overlap. Cost is native RGB555
     * difference, not interpolation; a selected pixel remains exact. */
    unsigned left[DOW_PATCH]={0},upper[DOW_PATCH]={0};
    unsigned dp[DOW_PATCH][DOW_OVER],prev[DOW_PATCH][DOW_OVER];
    bool left_overlap=x0>0,depth_overlap=d0>0;
    if(left_overlap){
     for(unsigned j=0;j<DOW_PATCH;j++)for(unsigned i=0;i<DOW_OVER;i++){
      int x=x0+(int)i;unsigned cost=0;
      if(x>=0&&x<(int)width&&d0+j<48&&used[d0+j][x]&&material[d0+j][x]==mat)
       cost=dist[dkc_ow_qsample(bpx,bpy,i,j,top)][dst[dkc_ow_dest_y(top,d0+j)][x]];
      unsigned q=i,v=0;
      if(j){v=dp[j-1][i];if(i&&dp[j-1][i-1]<v){v=dp[j-1][i-1];q=i-1;}if(i+1<DOW_OVER&&dp[j-1][i+1]<v){v=dp[j-1][i+1];q=i+1;}}
      dp[j][i]=v+cost;prev[j][i]=q;
     }
     unsigned q=0;for(unsigned i=1;i<DOW_OVER;i++)if(dp[DOW_PATCH-1][i]<dp[DOW_PATCH-1][q])q=i;
     for(int j=DOW_PATCH-1;j>=0;j--){left[j]=q;q=prev[j][q];}
    }
    if(depth_overlap){
     for(unsigned i=0;i<DOW_PATCH;i++)for(unsigned j=0;j<DOW_OVER;j++){
      int x=x0+(int)i;unsigned cost=0;
      if(x>=0&&x<(int)width&&d0+j<48&&used[d0+j][x]&&material[d0+j][x]==mat)
       cost=dist[dkc_ow_qsample(bpx,bpy,i,j,top)][dst[dkc_ow_dest_y(top,d0+j)][x]];
      unsigned q=j,v=0;
      if(i){v=dp[i-1][j];if(j&&dp[i-1][j-1]<v){v=dp[i-1][j-1];q=j-1;}if(j+1<DOW_OVER&&dp[i-1][j+1]<v){v=dp[i-1][j+1];q=j+1;}}
      dp[i][j]=v+cost;prev[i][j]=q;
     }
     unsigned q=0;for(unsigned j=1;j<DOW_OVER;j++)if(dp[DOW_PATCH-1][j]<dp[DOW_PATCH-1][q])q=j;
     for(int i=DOW_PATCH-1;i>=0;i--){upper[i]=q;q=prev[i][q];}
    }
    for(unsigned j=0;j<DOW_PATCH&&d0+j<48;j++)for(unsigned i=0;i<DOW_PATCH;i++){
     int x=x0+(int)i;if(x<0||x>=(int)width||material[d0+j][x]!=mat)continue;
     if(used[d0+j][x]&&((left_overlap&&i<=left[j])||(depth_overlap&&j<=upper[i])))continue;
     dst[dkc_ow_dest_y(top,d0+j)][x]=dkc_ow_qsample(bpx,bpy,i,j,top);used[d0+j][x]=1;
    }
   }
  }
 }
 /* Clear sky grows outward from real cloud edges. The upper
  * extension has one contiguous clear-sky material, not a field of
  * isolated square cloud fragments. Cut through the quilt along the
  * least-error continuous path in a 16-pixel-high band, preserving
  * every pixel near the authored edge and the exact native sky index.
  * This is a binary source-material seam, not a color gradient. */
 if(top&&(id==2||id==4||id==5)){
  const unsigned sm=id==2?DOW_SKY2:id==4?DOW_SKY4:DOW_SKY5;
  const unsigned clear=id==2?16:id==4?8:8; /* observed authentic sky color indices */
  enum{LO=14,HI=30,BAND=HI-LO+1};
  uint32_t prior[BAND]={0},cur[BAND];uint8_t trace[384][BAND];
  for(unsigned x=0;x<width;x++){
   for(unsigned i=0;i<BAND;i++){
    unsigned d=LO+i,idx=dst[dkc_ow_dest_y(true,d)][x],q=i,v=0;
    unsigned cost=material[d][x]==sm?dist[idx][clear]:0;
    unsigned mid=22;cost+=(d>mid?d-mid:mid-d)*5;
    if(x){v=prior[i];if(i&&prior[i-1]<v){v=prior[i-1];q=i-1;}if(i+1<BAND&&prior[i+1]<v){v=prior[i+1];q=i+1;}}
    cur[i]=v+cost;trace[x][i]=q;
   }
   memcpy(prior,cur,sizeof prior);
  }
  unsigned q=0;for(unsigned i=1;i<BAND;i++)if(prior[i]<prior[q])q=i;
  for(int x=(int)width-1;x>=0;x--){
   unsigned cut=LO+q;
   for(unsigned d=cut+1;d<48;d++)if(material[d][x]==sm){dst[dkc_ow_dest_y(true,d)][x]=clear;used[d][x]=1;}
   q=trace[x][q];
  }
 }
 /* Coverage is guaranteed by the overlapping grid. A defensive
  * boundary-only fallback remains source-owned if a pool is malformed. */
 for(unsigned d=0;d<48;d++)for(unsigned x=0;x<width;x++)if(!used[d][x])
  dst[dkc_ow_dest_y(top,d)][x]=dst[top?48:191][x];
}
static void dkc_ow_build_grid(GB_gameboy_t*g,const struct dkc_ow_map*m,unsigned id,unsigned gridw,unsigned pad){
 uint8_t (*dst)[384]=dkc_ow_indices[id];unsigned width=gridw*8,srcw=m->cols*8;
 for(unsigned y=0;y<144;y++)for(unsigned x=0;x<srcw;x++)dkc_ow_source_index[y][x]=dkc_ow_src_index(g,m,x,y);
 for(unsigned y=0;y<144;y++)for(unsigned x=0;x<width;x++){
  int sx=(int)x-(int)pad*8;if(sx<0)sx=(x&7);if(sx>=(int)srcw)sx=(int)srcw-8+(x&7);
  dst[y+48][x]=dkc_ow_source_index[y][sx];
 }
 uint16_t dist[32][32];for(unsigned i=0;i<32;i++)for(unsigned j=0;j<32;j++)
  dist[i][j]=dkc_ow_dist(dkc_ow_le16(g->rom+m->pal+2*i),dkc_ow_le16(g->rom+m->pal+2*j));
 dkc_ow_quilt_half(g,m,id,width,pad,true,dist);
 dkc_ow_quilt_half(g,m,id,width,pad,false,dist);
}
static void dkc_ow_prepare(GB_gameboy_t*g){
 if(dkc_ow_prepared||!dkc_family(g))return;
 for(unsigned i=0;i<DKOW_N;i++){
  struct dkc_ow_map m;if(!dkc_ow_meta(g,i,&m))continue;
  dkc_ow_maps[i]=m;unsigned pad=m.cols<40?(40-m.cols)/2:0;dkc_ow_build_grid(g,&m,i,m.cols+2*pad,pad);
 }
 dkc_ow_prepared=true;
}
static void dkc_ow_render_cache(GB_gameboy_t*g,const struct dkc_ow_map*m,unsigned id,unsigned gridw){
 const uint8_t (*ix)[384]=dkc_ow_indices[id];unsigned stride=gridw*8;
 for(unsigned y=0;y<240;y++){
  int ly=(int)y-48;if(ly<0)ly=0;else if(ly>143)ly=143;
  const uint32_t*pal=dkc_ow_scanpal[ly];
  for(unsigned x=0;x<stride;x++)dkc_ow_cached_scene[y*stride+x]=pal[ix[y][x]];
 }
 memcpy(dkc_ow_cached_palette,dkc_ow_scanpal,sizeof dkc_ow_cached_palette);
}
static bool dkc_overworld_compose(GB_gameboy_t*g,struct gb_layers layers,uint32_t*out,const uint32_t*lcd){
 dkc_ow_id=0;
 if(!layers.layout||layers.state[LAYER_BG]<LAYER_EXTEND||dkc_valid||!dkc_family(g)||dkc_ow_scanlines!=144)return false;
 unsigned id=DKOW_N;struct dkc_ow_map m;
 for(unsigned step=0;step<DKOW_N;step++){
  unsigned j=(dkc_ow_last+step)%DKOW_N;
  if(dkc_ow_meta(g,j,&m)&&dkc_ow_prove(g,&m)){id=j;break;}
 }
 if(id==DKOW_N)return false;
 dkc_ow_prepare(g);
 dkc_ow_maps[id]=m;dkc_ow_last=id;
 unsigned pad=m.cols<40?(40-m.cols)/2:0,gridw=m.cols+2*pad;
 if(dkc_ow_cached_id!=id+1){
  dkc_ow_cached_id=id+1;dkc_ow_render_cache(g,&m,id,gridw);
 }else if(memcmp(dkc_ow_cached_palette,dkc_ow_scanpal,sizeof dkc_ow_cached_palette))dkc_ow_render_cache(g,&m,id,gridw);
 unsigned stride=gridw*8,sx=g->io_registers[GB_IO_SCX]+pad*8;
 unsigned view=sx>80?sx-80:0,max=stride-320;if(view>max)view=max;
 for(unsigned y=0;y<240;y++)memcpy(out+y*320,dkc_ow_cached_scene+y*stride+view,320*sizeof(*out));
 /* Source raster occupies the complete authentic world width. Native
  * HUD and map markers remain the exact guest overlay at the correct
  * source camera, not stretched or redrawn from a previous frame. */
 unsigned left=sx-view;
 for(unsigned y=0;y<144;y++)memcpy(out+(y+48)*320+left,lcd+y*160,160*sizeof(*lcd));
 dkc_ow_id=id+1;return true;
}
#endif
