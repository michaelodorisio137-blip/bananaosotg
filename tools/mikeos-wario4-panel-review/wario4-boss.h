#ifndef MIKEOS_WARIO4_BOSS_H
#define MIKEOS_WARIO4_BOSS_H
/* Ruby passage/Cuckoo Condor arena: room 1 is an interior 15-metatile
 * wide room padded by metatile 08 (collision/editor markers) on three
 * sides. The unpadded scenery is never touched. The rail and floor
 * repeat in 64/48-pixel cycles; continue these cycles using the actual
 * guest map and graphics, not a raw VRAM ring or a new texture. */
static bool azW4BossRuby;
static uint8_t azW4BossRowGlow[160];
static int azW4BossStoneRead(struct GBA*g,const AZW4Layer*l,int x,int y){
 int wx=l->cx+x,wy=l->cy+y,word=azW4Word(g,l,wx/8,wy/8);
 if(word<0||(word>>12)!=0||!azW4GfxWord(l->bc,word))return -1;
 unsigned px=wx&7,py=wy&7;
 if(word&0x400)px^=7;if(word&0x800)py^=7;
 unsigned pos=((l->bc>>2)&3)*0x4000+(word&1023)*32;
 return (((uint8_t*)g->video.vram)[pos+py*4+px/2]>>(4*(px&1)))&15;
}
static int azW4BossCell(struct GBA*g,const AZW4Layer*l,int x,int y){
 int wx=l->cx+x,wy=l->cy+y;if(wx<0||wy<0||wx>=l->w*16||wy>=l->h*16)return -1;
 return azW416((uint8_t*)g->memory.wram+l->map+2*((wy/16)*l->w+wx/16))&0x3fff;
}
static void azW4BossPrepare(struct GBA*g){
 azW4BossRuby=false;const uint8_t*i=(uint8_t*)g->memory.iwram,*r=(uint8_t*)g->memory.rom;
 if(g->memory.romSize!=0x800000||memcmp(r+0xac,"AWAE",4)||azW416(i+0xc3a)!=2||i[4]!=11||i[0x24]!=1)return;
 for(unsigned j=0;j<3;j++){AZW4Layer*l=&azW4L[j];if(!l->valid||l->empty||l->complete||l->table!=0x58033c||l->w!=39||l->h!=28||l->cx!=(j==2?184:192)||l->cy!=256)return;}
 const uint8_t*p=r+0x58033c+8*8;
 if(azW416(p)!=0x41||azW416(p+2)!=0x441||azW416(p+4)!=0x841||azW416(p+6)!=0xc41)return;
 /* The actual tile map must still contain the repeating rail and floor
  * at these locations. Do not extend a changing room on title ID alone. */
 for(int x=0;x<240;x+=16){
  if(azW4BossCell(g,&azW4L[0],x,-8)!=4+(x/16)%4||
     azW4BossCell(g,&azW4L[0],x,8)!=12+(x/16)%4||
     azW4BossCell(g,&azW4L[1],x,152)!=1+(x/16)%3||
     azW4BossCell(g,&azW4L[1],x,168)!=9+(x/16)%3)return;
 }
 azW4BossRuby=azW4BossCell(g,&azW4L[1],-8,40)==8&&azW4BossCell(g,&azW4L[1],248,40)==8;
 if(azW4BossRuby){
  /* Measure actual lantern-lit pixels in each native sidewall row,
   * rather than applying one uniform shade to the complete wall. */
  for(int y=0;y<160;y++){
   unsigned glow=0;for(int x=0;x<24;x++){int n=azW4BossStoneRead(g,&azW4L[2],x,y);glow+=n>=8&&n<=13;}
   azW4BossRowGlow[y]=glow;
  }
 }
}
static int azW4BossMod(int v,int n){int m=v%n;return m<0?m+n:m;}
/* Retain every authored exterior tile except the proven marker.
 * Coordinates are source-local, not copies of composited sprite pixels.
 * Return 1 when remapped, -1 when an editor marker should be transparent. */
static int azW4BossExterior(struct GBA*g,unsigned bg,int*x,int*y){
 if(!azW4BossRuby||bg>=3||(*x>=0&&*x<240&&*y>=0&&*y<160))return 0;
 int xx=*x,yy=*y,id=azW4BossCell(g,&azW4L[bg],xx,yy);
 if(bg==0){
  if((xx<0||xx>=240)&&yy>=-16&&yy<8&&id==0){*x=azW4BossMod(xx,64);return 1;}
  if(id==8)return -1;
 }else if(bg==1){
  /* Extend the floor's existing red masonry body below the last
   * opaque pixel row. Source x0..7 and 16..23 are the two clean
   * red stone courses, y162..173 excludes the white cap and
   * transparent bottom. Alternate the source phase every course;
   * keep the original metal fixtures only in the authored ledge. */
  if(yy>=174&&(id==8||id==-1||yy<176)){
   int phase=azW4BossMod(xx+8*((yy-174)/12),16);
   *x=phase<8?phase:phase+8;*y=162+azW4BossMod(yy-174,12);return 1;
  }
  if(id==8){
   if(yy>=144&&yy<176){*x=azW4BossMod(xx,48);return 1;}
   return -1;
  }
 }else if(bg==2&&id==0){
  /* Use the existing repeating, unlit brickwork below the ornamental
   * wall: a 32x16 repeating course at native x40..71,y136..151.
   * This avoids copying lamps, cogs, pipes and shaded column stripes.
   * The lower brick foundation continues beneath the single floor
   * ledge rather than repeating the ornate ledge vertically. */
  *x=40+azW4BossMod(xx-40,32);
  *y=136+azW4BossMod(yy-136,16);
  return 1;
 }
 return 0;
}
/* The gold stone texture is part of the actual BG2 lantern side wall,
 * not the purple rear wall. Continue its perspective course outwards
 * (mirrored on the opposite side), avoiding the flame and brazier.
 * All shadows and highlights use existing palette-zero colors:
 * the gold-lit stone shades are mapped to the corresponding purple
 * stone shades as distance from the actual lantern increases. */
static int azW4BossSidePixel(struct GBA*g,unsigned bg,int x,int y){
 if(!azW4BossRuby||bg!=2||y<0||y>=158||(x>=0&&x<240))return -1;
 AZW4Layer*l=&azW4L[2];int id=azW4BossCell(g,l,x,y);
 /* Original screen starts at x=0. The 8px gray strips lie entirely
  * outside that LCD: exact known map cells in the lantern-side room.
  * Continue stone over those gutters only; native pillars remain. */
 if(x>=-8&&x<0){if(id!=(y>=144?0xc7:0x58+(y/16)*8))return -1;}
 else if(x>=240&&x<248){if(id!=(y>=144?0xc7:0x5f+(y/16)*8))return -1;}
 else if(id!=0)return -1;
 int near=x<0?x+40:279-x;
 if(near<0||near>=40)return -1;
 /* Straight, vertical brick courses as requested. */
 int xx=azW4BossMod(near,16);
 static const uint8_t shadow[16]={0,1,2,3,4,5,6,7,2,5,5,6,3,7,14,15};
 static const uint8_t dark[16]={0,1,2,3,4,5,6,7,7,1,5,5,6,5,14,15};
 static const uint8_t penumbra[16]={0,1,2,3,4,5,6,7,3,5,5,6,4,7,14,15};
 /* The native wall itself contains a dark crown, bright middle
  * with the lantern, a lower ornamental masonry band and a dark
  * foot. Continue the actual source row for crown, band and foot
  * at its original tile phase. In the lamp/fixture region, use the
  * clean brick course instead of cloning the brazier. */
 if(y<20||y>=112){
  int n=azW4BossStoneRead(g,l,xx,y);if(n<=0)return -1;
  if(n>=8&&n<=13)n=near>=28?shadow[n]:dark[n];
  return n;
 }
 int yy=24+azW4BossMod(y-24,16);
 int n=azW4BossStoneRead(g,l,xx,yy);if(n<=0||n>=14)return -1;
 int dx=46-near,dy=(y-48)/2,dist=dx*dx+dy*dy;
 unsigned glow=azW4BossRowGlow[y];int radius=13+glow/2;
 if(n>=8&&n<=13){
  if(dist>radius*radius)n=glow<3?dark[n]:shadow[n];
  else if(dist>(radius-5)*(radius-5))n=penumbra[n];
 }
 return n;
}
#endif
