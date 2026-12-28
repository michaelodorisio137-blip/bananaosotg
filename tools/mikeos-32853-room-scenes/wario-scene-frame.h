#ifndef MIKEOS_WARIO_SCENE_FRAME_H
#define MIKEOS_WARIO_SCENE_FRAME_H
/* Frame-atomic, read-only level scene, not an extrapolated VRAM ring.
 * The Wario room provider already verified live map/table against the LCD.
 * Reframe into true map bounds so the original 1:1 world moves as a unit.
 * Retire the native bottom HUD band only when it is a verified Window. */
struct w13_frame_state {
 bool valid,hud_seen; int x,y,nx,ny,hud,world_rows; uint8_t kind,sx,sy,ctrl,bgp;
 uint32_t palette[32];
 uint32_t pixels[320*240];
};
static struct w13_frame_state w13_frame;
static int w13_clamp(int n,int a,int b){return b<a?a:n<a?a:n>b?b:n;}
static void w13_frame_build(GB_gameboy_t*g,const struct w13_live*s){
 w13_frame.valid=false;w13_frame.hud_seen=false;
 if(!s->valid||!w13_memory(g,s->kind))return;
 /* WL1 surface levels anchor their actual visible world at Y=240.
  * The hidden upper sector contains a different, non-scene area.
  * Use the real map below the camera, not recycled top border cells. */
 int x=w13_clamp(s->x-80,s->left,s->right-320);
 int y=w13_clamp(s->y-48,s->top,s->bottom-240);
 if(s->kind==1){
  /* Keep the surface anchor continuous while the camera moves; never
   * switch between 48-pixel and zero-offset modes at Y=240. */
  y=w13_clamp(240,s->top,s->bottom-240);
  if(y>s->y)y=s->y;
  if(y<s->y-96)y=s->y-96;
 }
 int nx=s->x-x,ny=s->y-y;
 unsigned wy=g->io_registers[GB_IO_WY];
 int hud=(s->kind==1&&(s->ctrl&0x20)&&((s->ctrl&0x40)!=((s->ctrl&8)<<3))&&(wy==128||wy==136)&&g->io_registers[GB_IO_WX]==7)?144-wy:0;
 int rows=144-hud;
 if(nx<0||nx+160>320||ny<0||ny+144>240)return;
 const uint32_t back=azgb_backdrop(g).rgb;
 for(int yy=0;yy<240;yy++){
  int wy=y+yy;
  for(int xx=0;xx<320;){
   int wx=x+xx;
   unsigned span=8-(wx&7);if(span>(unsigned)(320-xx))span=320-xx;
   uint32_t *dst=w13_frame.pixels+yy*320+xx;
   if(wx<s->left||wx>=s->right||wy<s->top||wy>=s->bottom){
    for(unsigned q=0;q<span;q++)dst[q]=back;xx+=span;continue;
   }
   unsigned k;
   if(!w13_key(g,s->kind,wx,wy,&k,NULL))return;
   unsigned tile=w13_tile(g,s->kind,s->table,k),at=0;
   if(tile!=s->signature[k])return;
   if(s->kind==3){at=g->ram[0x3300+k];if(at!=s->attr[k])return;}
   else if(g->cgb_mode){if(s->votes[k]<3||!s->other[k]||s->conflict[k])return;at=s->attr[k];}
   unsigned addr=((s->ctrl&0x10)?tile*16:0x1000+(int8_t)tile*16)+((at&8)?0x2000:0)+2*((wy&7)^((at&0x40)?7:0));
   if(addr+1>=g->vram_size)return;
   unsigned lo=g->vram[addr],hi=g->vram[addr+1],bgp=g->io_registers[GB_IO_BGP];
   for(unsigned q=0;q<span;q++){unsigned bit=((wx+q)&7)^((at&0x20)?0:7),raw=((lo>>bit)&1)|(((hi>>bit)&1)<<1);
    unsigned col=g->cgb_mode?raw:(bgp>>(raw*2))&3;dst[q]=g->background_palettes_rgb[col+4*(at&7)];}
   xx+=span;
  }
 }
 w13_frame.x=x;w13_frame.y=y;w13_frame.nx=nx;w13_frame.ny=ny;w13_frame.hud=hud;w13_frame.world_rows=rows;w13_frame.kind=s->kind;w13_frame.sx=s->sx;w13_frame.sy=s->sy;w13_frame.ctrl=s->ctrl;w13_frame.bgp=g->io_registers[GB_IO_BGP];memcpy(w13_frame.palette,g->background_palettes_rgb,sizeof w13_frame.palette);w13_frame.valid=true;
}
static void w13_frame_observe(GB_gameboy_t*g,unsigned y){
 if(!w13_frame.valid)return;
 unsigned ctrl=g->io_registers[GB_IO_LCDC];
 if(y<(unsigned)w13_frame.world_rows){
  if(g->io_registers[GB_IO_SCX]!=w13_frame.sx||g->io_registers[GB_IO_SCY]!=w13_frame.sy||
     ((ctrl^w13_frame.ctrl)&0x99)||(!g->cgb_mode&&g->io_registers[GB_IO_BGP]!=w13_frame.bgp)||
     (g->cgb_mode&&y%8==0&&memcmp(w13_frame.palette,g->background_palettes_rgb,sizeof w13_frame.palette)))w13_frame.valid=false;
 }else if(w13_frame.hud){
  bool yes=(ctrl&0x20)&&g->wy_triggered&&g->io_registers[GB_IO_WX]==7&&g->io_registers[GB_IO_WY]==w13_frame.world_rows;
  if(!yes)w13_frame.valid=false;else if(y==143)w13_frame.hud_seen=true;
 }
}
static bool w13_frame_compose(struct gb_layers l,uint32_t*out,const uint32_t*lcd,const uint8_t mask[144][320],const bool valid[144]){
 if(!w13_frame.valid||(w13_frame.hud&&!w13_frame.hud_seen)||!l.layout||l.state[LAYER_BG]<LAYER_EXTEND)return false;
 for(int y=0;y<144;y++)if(!valid[y])return false;
 const int nx=w13_frame.nx,ny=w13_frame.ny,rows=w13_frame.world_rows,hud=w13_frame.hud;
 /* Keep real side OAM pixels from the native scanline compositor; do not
  * promote guessed offscreen objects. Shift the actual raster coordinates
  * by the same amount as the original world plane. */
 if(l.state[LAYER_OBJ]==LAYER_EXTEND)for(int y=0;y<rows;y++)for(int x=0;x<320;x++){
  int dx=x+nx-80,dy=y+ny;
  if((x>=80&&x<240)||dx<0||dx>=320||!mask[y][x])continue;
  w13_frame.pixels[dy*320+dx]=out[(y+48)*320+x];
 }
 memcpy(out,w13_frame.pixels,sizeof w13_frame.pixels);
 for(int y=0;y<rows;y++)memcpy(out+(ny+y)*320+nx,lcd+y*160,160*sizeof(uint32_t));
 /* Exact original 16-row status band, relocated to the bottom of the
  * expanded viewport. The reclaimed native band is real decoded terrain. */
 if(hud&&l.state[LAYER_WIN]!=LAYER_OFF)for(int y=0;y<hud;y++)
  memcpy(out+(240-hud+y)*320+80,lcd+(rows+y)*160,160*sizeof(uint32_t));
 return true;
}
#endif
