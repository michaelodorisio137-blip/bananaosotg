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
static struct dkc_ow_tile dkc_ow_grids[DKOW_N][DKOW_H][DKOW_MAXW];
static bool dkc_ow_prepared;
static uint32_t dkc_ow_cached_palette[32],dkc_ow_cached_scene[384*240];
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
enum dkow_material {DOW_SEA0,DOW_FOL1,DOW_ROCK1,DOW_SEA1,DOW_GREEN2,DOW_ROCK2,DOW_GAP2,DOW_FOL3,DOW_SEA3,DOW_ICE4,DOW_SNOW4,DOW_SEA4,DOW_ROCK5,DOW_SEA5,DOW_ROCK6,DOW_SEA6};
#define POOL(name,...) static const uint16_t name[]={__VA_ARGS__}
#define XY(x,y) ((x)/8|(((y)/8)<<8))
POOL(dow_sea0,XY(0,80),XY(96,80),XY(96,96),XY(64,128),XY(256,128),XY(272,128));
POOL(dow_fol1,XY(0,48),XY(16,48),XY(0,112),XY(48,112),XY(48,0),XY(64,0),XY(128,0),XY(208,48));
POOL(dow_rock1,XY(128,96),XY(144,96),XY(128,112),XY(144,112),XY(128,128),XY(144,128),XY(160,128),XY(176,128));
POOL(dow_sea1,XY(224,112),XY(240,112),XY(240,128),XY(256,128),XY(272,128));
POOL(dow_green2,XY(0,112),XY(0,120),XY(0,128),XY(16,128),XY(48,120),XY(48,128),XY(64,128),XY(80,128),XY(144,128),XY(160,128),XY(176,128),XY(256,128));
POOL(dow_rock2,XY(96,112),XY(112,96),XY(112,112),XY(112,120),XY(112,128),XY(128,96),XY(128,112),XY(128,120));
POOL(dow_gap2,XY(16,0),XY(48,16),XY(32,16),XY(0,16));
POOL(dow_fol3,XY(0,112),XY(16,112),XY(32,112),XY(48,112),XY(80,112),XY(96,128),XY(112,112),XY(128,128));
POOL(dow_sea3,XY(176,128),XY(192,128),XY(208,128),XY(224,128),XY(240,128),XY(208,112),XY(224,112),XY(240,112));
POOL(dow_ice4,XY(0,128),XY(16,128),XY(32,128),XY(48,128),XY(208,96),XY(224,96));
POOL(dow_snow4,XY(80,128),XY(96,128),XY(112,128),XY(128,128),XY(80,112),XY(272,128),XY(280,128));
POOL(dow_sea4,XY(160,128),XY(176,128),XY(192,128),XY(208,128),XY(224,128));
POOL(dow_rock5,XY(16,80),XY(32,80),XY(48,80),XY(96,80),XY(112,80),XY(128,80),XY(176,96),XY(208,96),XY(224,96),XY(240,96),XY(272,80));
POOL(dow_sea5,XY(112,120),XY(128,120),XY(144,120),XY(160,120),XY(176,120));
POOL(dow_rock6,XY(0,0),XY(16,0),XY(0,80),XY(16,80),XY(32,80),XY(208,80),XY(224,80),XY(240,96),XY(0,128));
POOL(dow_sea6,XY(128,128),XY(144,128),XY(160,128),XY(176,128),XY(192,128),XY(208,128),XY(224,128));
#undef XY
#undef POOL
struct dkow_pool {const uint16_t*p;unsigned n;};
#define P(a) {a,sizeof(a)/sizeof(*a)}
static const struct dkow_pool dkc_ow_pools[]={P(dow_sea0),P(dow_fol1),P(dow_rock1),P(dow_sea1),P(dow_green2),P(dow_rock2),P(dow_gap2),P(dow_fol3),P(dow_sea3),P(dow_ice4),P(dow_snow4),P(dow_sea4),P(dow_rock5),P(dow_sea5),P(dow_rock6),P(dow_sea6)};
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
static unsigned dkc_ow_hashxy(unsigned x,unsigned y,unsigned id){
 unsigned z=x*0x45d9f3bu^y*0x119de1f3u^id*0x9e3779b9u;return(z^(z>>16))*0x45d9f3bu;
}
static void dkc_ow_build_grid(GB_gameboy_t*g,const struct dkc_ow_map*m,unsigned id,unsigned gridw,unsigned pad){
 struct dkc_ow_tile (*grid)[DKOW_MAXW]=dkc_ow_grids[id];
 for(unsigned y=0;y<18;y++)for(unsigned x=0;x<gridw;x++){
  unsigned sx=x<pad?0:x-pad>=m->cols?m->cols-1:x-pad;
  /* Island side padding uses actual sky/ocean boundary texture. */
  if(pad&&x<pad&&y>=10)sx=(x&1);
  if(pad&&x>=pad+m->cols&&y>=10)sx=32+(x&1);
  grid[y][x]=dkc_ow_source(g,m,sx,y);
 }
 for(unsigned y=18;y<DKOW_H;y+=2)for(unsigned x=0;x<gridw;x+=2){
  int worldx=((int)x-(int)pad)*8+8,depth=(int)(y-18)*8;
  const struct dkow_pool*p=&dkc_ow_pools[dkc_ow_material_for(id,worldx,depth)];
  unsigned start=dkc_ow_hashxy(x,y,id)%p->n,best=start,bestscore=UINT32_MAX;
  for(unsigned n=0;n<p->n;n++){
   unsigned k=(start+n)%p->n,px=p->p[k]&255,py=p->p[k]>>8;
   if(px+1>=m->cols||py+1>=18)continue;
   struct dkc_ow_tile a=dkc_ow_source(g,m,px,py),b=dkc_ow_source(g,m,px+1,py),c=dkc_ow_source(g,m,px,py+1);
   unsigned score=dkc_ow_vertical(g,m,grid[y-1][x],a)+dkc_ow_vertical(g,m,grid[y-1][x+1],b);
   if(x)score+=dkc_ow_horizontal(g,m,grid[y][x-1],a)+dkc_ow_horizontal(g,m,grid[y+1][x-1],c);
   /* Prioritize genuine material diversity rather than vertical strip
    * recurrence. Avoid repeating the same patch in adjoining rows. */
   if(a.t==grid[y-2][x].t&&a.a==grid[y-2][x].a)score+=2400;
   if(x>=2&&a.t==grid[y][x-2].t&&a.a==grid[y][x-2].a)score+=1200;
   score+=n*24;if(score<bestscore){bestscore=score;best=k;}
  }
  unsigned px=p->p[best]&255,py=p->p[best]>>8;
  for(unsigned j=0;j<2;j++)for(unsigned i=0;i<2;i++)grid[y+j][x+i]=dkc_ow_source(g,m,px+i,py+j);
 }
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
 const struct dkc_ow_tile (*grid)[DKOW_MAXW]=dkc_ow_grids[id];
 unsigned stride=gridw*8;
 for(unsigned ty=0;ty<DKOW_H;ty++)for(unsigned tx=0;tx<gridw;tx++){
  struct dkc_ow_tile t=grid[ty][tx];
  const uint32_t*pal=g->background_palettes_rgb+(t.a&7)*4;
  for(unsigned y=0;y<8;y++)for(unsigned x=0;x<8;x++)
   dkc_ow_cached_scene[(ty*8+y)*stride+tx*8+x]=pal[dkc_ow_index(g,m,t,x,y)];
 }
 memcpy(dkc_ow_cached_palette,g->background_palettes_rgb,sizeof dkc_ow_cached_palette);
}
static bool dkc_overworld_compose(GB_gameboy_t*g,struct gb_layers layers,uint32_t*out,const uint32_t*lcd){
 dkc_ow_id=0;
 if(!layers.layout||layers.state[LAYER_BG]<LAYER_EXTEND||dkc_valid||!dkc_family(g))return false;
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
 }else if(memcmp(dkc_ow_cached_palette,g->background_palettes_rgb,sizeof dkc_ow_cached_palette))dkc_ow_render_cache(g,&m,id,gridw);
 unsigned stride=gridw*8,sx=g->io_registers[GB_IO_SCX]+pad*8;
 unsigned view=sx>80?sx-80:0,max=stride-320;if(view>max)view=max;
 for(unsigned y=0;y<240;y++)memcpy(out+y*320,dkc_ow_cached_scene+y*stride+view,320*sizeof(*out));
 /* Source raster occupies the complete authentic world width. Native
  * HUD and map markers remain the exact guest overlay at the correct
  * source camera, not stretched or redrawn from a previous frame. */
 unsigned left=sx-view;
 for(unsigned y=0;y<144;y++)memcpy(out+y*320+left,lcd+y*160,160*sizeof(*lcd));
 dkc_ow_id=id+1;return true;
}
#endif
