#ifndef MIKEOS_WARIO4_PANEL_H
#define MIKEOS_WARIO4_PANEL_H
/* Presentation candidate, US/EU retail layout. No bundled game assets.
 * Source anchors: lilDavid/warioland4 abb7800a8d8fa6d7f7f003627893e06bc2879329
 * func_807AEF0 pyramid map, func_80846F4 passage map, file-select init.
 * All admitted planes must exactly match the complete ROM-authored map
 * loaded by the game; modified UI cells are not copied to the exterior.
 * Native renderer retains all sprites, windows, effects and input.
 */
typedef struct { const uint8_t* data; const uint8_t* coverage; unsigned bc,w,h; bool valid; } AZW4PanelPlane;
static AZW4PanelPlane azW4Panel[4];
static unsigned azW4PanelKind;
static bool azW4Wallpaper,azW4PyramidWall,azW4PassageHall;
static uint16_t azW4PauseRow[2][20][2];
typedef struct {uint8_t left[64],right[64],top[64],bottom[64],corner[4];} AZW4PanelEdges;
static AZW4PanelEdges azW4Edges[4];
static uint16_t azW4PanelDecoded[3][AZW4_WORDS];
static struct GBA* azW4PanelRomOwner;
static const void* azW4PanelRomPtr;
static unsigned azW4PanelDecodedWords[3];
static unsigned azW4PanelWord(const AZW4PanelPlane*l,int tx,int ty){return azW416(l->data+2*azW4TileOffset(l->bc,tx,ty));}
static bool azW4PanelAdmit(struct GBA*g,unsigned bg,unsigned bc,unsigned pos,unsigned count,const uint8_t* decoded){
 const uint8_t*r=(const uint8_t*)g->memory.rom,*v=(const uint8_t*)g->video.vram;
 if(!(g->memory.io[0]&(0x100<<bg))||g->memory.io[4+bg]!=bc||(bc&0xc0))return false;
 unsigned w=azW4TileWidth(bc),h=azW4TileHeight(bc),base=((bc>>8)&31)*2048;
 if(count!=w*h||!azW4Bounds(0x10000,base,count*2))return false;
 if(!decoded&&!azW4Bounds(g->memory.romSize,pos,count*2))return false;
 const uint8_t*d=decoded?decoded:r+pos;
 if(memcmp(d,v+base,count*2))return false;
 for(unsigned k=0;k<count;k++)if(!azW4GfxWord(bc,azW416(d+2*k)))return false;
 azW4Panel[bg]=(AZW4PanelPlane){d,NULL,bc,w,h,true};return true;
}
/* Minigame foyer: exact first cartridge screenblock; the
 * second screenblock is mutable scratch, never sampled. */
static uint8_t azW4MiniCoverage[2048];
static bool azW4MiniAdmit(struct GBA*g){
 const uint8_t*r=(const uint8_t*)g->memory.rom,*v=(const uint8_t*)g->video.vram;
 if(g->memory.io[6]!=0x5c02||!(g->memory.io[0]&0x400)||!azW4Bounds(g->memory.romSize,0x6f301c,2048)||
    memcmp(r+0x6f301c,v+0xe000,2048))return false;
 for(unsigned k=0;k<1024;k++)if(!azW4GfxWord(0x5c02,azW416(v+0xe000+k*2)))return false;
 memset(azW4MiniCoverage,0,sizeof azW4MiniCoverage);memset(azW4MiniCoverage,1,1024);
 azW4Panel[2]=(AZW4PanelPlane){r+0x6f301c,azW4MiniCoverage,0x5c02,64,32,true};
 return true;
}
static bool azW4PanelRLE(struct GBA*g,unsigned bg,unsigned bc,unsigned slot,unsigned pos){
 if(azW4PanelRomOwner!=g||azW4PanelRomPtr!=g->memory.rom){
  azW4PanelRomOwner=g;azW4PanelRomPtr=g->memory.rom;memset(azW4PanelDecodedWords,0,sizeof azW4PanelDecodedWords);
 }
 if(slot>=3)return false;
 if(!azW4PanelDecodedWords[slot]&&!azW4RLEWords((const uint8_t*)g->memory.rom,g->memory.romSize,pos,azW4PanelDecoded[slot],AZW4_WORDS,&azW4PanelDecodedWords[slot]))return false;
 return azW4PanelAdmit(g,bg,bc,0,azW4PanelDecodedWords[slot],(const uint8_t*)azW4PanelDecoded[slot]);
}
/* Title func_800B734 writes runs of consecutive/equal words to
 * explicitly addressed cells in one 32x32 screen block. Preserve the
 * write mask: omitted cells were not authored by this stream.
 */
static uint16_t azW4TitleWords[3][2048];
static uint8_t azW4TitleCoverage[3][2048];
static bool azW4TitleRun(const uint8_t*r,size_t n,unsigned pos,uint16_t*out,uint8_t*seen){
 for(unsigned k=0;k<1025;k++){
  if(!azW4Bounds(n,pos,2))return false;
  unsigned cmd=azW416(r+pos);pos+=2;if(!cmd)return true;
  unsigned start=(cmd>>5)&1023,count=(cmd&31)+1;
  if(start+count>1024||!azW4Bounds(n,pos,2))return false;
  unsigned value=azW416(r+pos);pos+=2;
  for(unsigned j=0;j<count;j++){out[start+j]=(uint16_t)(value+((cmd&0x8000)?0:j));seen[start+j]=1;}
 }
 return false;
}
static bool azW4TitlePlane(struct GBA*g,unsigned bg,unsigned bc,unsigned p0,unsigned p1){
 const uint8_t*r=(const uint8_t*)g->memory.rom,*v=(const uint8_t*)g->video.vram;
 unsigned w=azW4TileWidth(bc),h=azW4TileHeight(bc),base=((bc>>8)&31)*2048,words=w*h;
 if(!(g->memory.io[0]&(0x100<<bg))||g->memory.io[4+bg]!=bc||bg<1||bg>3||
    words>2048||!azW4Bounds(0x10000,base,words*2))return false;
 uint16_t*out=azW4TitleWords[bg-1];uint8_t*seen=azW4TitleCoverage[bg-1];
 memset(seen,0,2048);memset(out,0,2048*sizeof(*out));
 if(!azW4TitleRun(r,g->memory.romSize,p0,out,seen))return false;
 if(words==2048&&!azW4TitleRun(r,g->memory.romSize,p1,out+1024,seen+1024))return false;
 unsigned matched=0;
 for(unsigned k=0;k<words;k++)if(seen[k]){
   if(out[k]!=azW416(v+base+2*k)||!azW4GfxWord(bc,out[k]))return false;
   matched++;
 }
 if(matched<64)return false;
 azW4Panel[bg]=(AZW4PanelPlane){(const uint8_t*)out,seen,bc,w,h,true};return true;
}
/* Cinematic sparse maps are bounded presentations rather than repeating
 * gameplay rings. Decode the actual cartridge's authored writes into
 * an independent cache; never sample omitted cells or stale screenblocks.
 * A blank opaque tile provides the same dark matte used by the cutscene,
 * following the current live palette during fades. */
static uint16_t azW4CinemaWords[4][4096];
static uint8_t azW4CinemaCoverage[4][4096];
static bool azW4CinemaPlane(struct GBA*g,unsigned bg,unsigned bc,unsigned pos){
 const uint8_t*r=(const uint8_t*)g->memory.rom,*v=(const uint8_t*)g->video.vram;
 unsigned w=azW4TileWidth(bc),h=azW4TileHeight(bc),base=((bc>>8)&31)*2048;
 if(bg>=4||g->memory.io[4+bg]!=bc||w*h>4096||!azW4Bounds(0x10000,base,w*h*2))return false;
 uint16_t*out=azW4CinemaWords[bg];uint8_t*seen=azW4CinemaCoverage[bg];
 memset(seen,0,4096);memset(out,0,4096*sizeof(*out));
 if(!azW4TitleRun(r,g->memory.romSize,pos,out,seen))return false;
 unsigned matched=0;
 for(unsigned k=0;k<1024;k++)if(seen[k]){
  if(out[k]!=azW416(v+base+2*k)||!azW4GfxWord(bc,out[k]))return false;
  matched++;
 }
 if(matched<64)return false;
 azW4Panel[bg]=(AZW4PanelPlane){(const uint8_t*)out,seen,bc,w,h,true};return true;
}
static bool azW4CinemaFlat(struct GBA*g,unsigned bg,unsigned tile,unsigned byte){
 const uint8_t*v=(const uint8_t*)g->video.vram;
 unsigned p=((g->memory.io[4+bg]>>2)&3)*0x4000+tile*32;
 if(!azW4Bounds(0x10000,p,32))return false;
 for(unsigned k=0;k<32;k++)if(v[p+k]!=byte)return false;
 return true;
}
static bool azW4PanelCovered(const AZW4PanelPlane*l,int x,int y){
 return !l->coverage||l->coverage[azW4TileOffset(l->bc,x,y)];
}
static bool azW4PanelSame(const AZW4PanelPlane*l,int x,int y,unsigned word){
 return azW4PanelCovered(l,x,y)&&azW4PanelWord(l,x,y)==word;
}
static void azW4PanelEdgesPrepare(unsigned bg){
 AZW4PanelPlane*l=&azW4Panel[bg];AZW4PanelEdges*e=&azW4Edges[bg];
 memset(e,0,sizeof(*e));if(!l->valid)return;
 for(int side=0;side<2;side++){
  int x=side?(int)l->w-1:0,dx=side?-1:1;
  int y=side?(int)l->h-1:0,dy=side?-1:1;
  for(int row=0;row<(int)l->h;row++){
   unsigned word=azW4PanelWord(l,x,row);bool ok=true;
   for(int k=0;k<4;k++)ok&=azW4PanelSame(l,x+k*dx,row,word);
   (side?e->right:e->left)[row]=ok;
  }
  for(int col=0;col<(int)l->w;col++){
   unsigned word=azW4PanelWord(l,col,y);bool ok=true;
   for(int k=0;k<4;k++)ok&=azW4PanelSame(l,col,y+k*dy,word);
   (side?e->bottom:e->top)[col]=ok;
  }
 }
 for(int c=0;c<4;c++){
  int x=(c&1)?(int)l->w-1:0,y=(c&2)?(int)l->h-1:0,dx=(c&1)?-1:1,dy=(c&2)?-1:1;
  unsigned word=azW4PanelWord(l,x,y);bool ok=true;
  for(int j=0;j<4;j++)for(int k=0;k<4;k++)ok&=azW4PanelSame(l,x+k*dx,y+j*dy,word);
  e->corner[c]=ok;
 }
}
/* func_807CADC: stage-entry card strip has two 32x32 screen blocks
 * for BG0/1; the cartridge streams them as the selection scrolls.
 * Prove each loaded block against current passage's seven authored
 * entries; never display an unloaded neighboring card.
 */
static uint16_t azW4EntryWords[2][2048];
static uint8_t azW4EntryCoverage[2][2048];
static bool azW4EntryPlane(struct GBA*g,unsigned bg,unsigned bc,unsigned passage){
 const uint8_t*r=(const uint8_t*)g->memory.rom,*v=(const uint8_t*)g->video.vram;
 unsigned base=((bc>>8)&31)*2048,table=bg?0x63a184:0x63a0dc;
 if(bg>=2||passage>=6||!(g->memory.io[0]&(0x100<<bg))||!azW4Bounds(0x10000,base,4096))return false;
 uint16_t*out=azW4EntryWords[bg];uint8_t*seen=azW4EntryCoverage[bg];memset(out,0,4096);memset(seen,0,2048);
 bool any=false;
 for(unsigned block=0;block<2;block++){
  const uint8_t*hw=v+base+2048*block;
  for(unsigned stage=0;stage<7;stage++){
   unsigned p,a=azW432(r+table+4*(passage*7+stage));
   if(!azW4Ptr(a,0x08000000,g->memory.romSize,2048,&p)||memcmp(r+p,hw,2048))continue;
   bool ok=true;for(unsigned j=0;j<1024;j++)if(!azW4GfxWord(bc,azW416(r+p+2*j))){ok=false;break;}
   if(!ok)continue;
   memcpy(out+1024*block,r+p,2048);memset(seen+1024*block,1,1024);any=true;break;
  }
 }
 if(any)azW4Panel[bg]=(AZW4PanelPlane){(const uint8_t*)out,seen,bc,64,32,true};
 return any;
}
static unsigned azW4PanelPrepare(struct GBA*g){
 memset(azW4Panel,0,sizeof azW4Panel);azW4PanelKind=0;azW4Wallpaper=false;azW4PyramidWall=false;azW4PassageHall=false;
 if(!g||!g->memory.rom||g->memory.romSize!=0x800000||!g->memory.iwram||!g->video.vram)return 0;
 const uint8_t*r=(const uint8_t*)g->memory.rom,*i=(const uint8_t*)g->memory.iwram;
 const uint16_t*io=g->memory.io;
 if(memcmp(r+0xac,"AWAE",4)||r[0xbc]||((io[0]&0x87)!=0))return 0;
 unsigned mode=azW416(i+0xc3a),mask=0;
 static const unsigned mbc[]={0x1801,0x1a02,0x1c03,0x1e00},mp[]={0x64a558,0x64ad58,0x64b558,0x64bf58};
 static const unsigned pbc[]={0x1800,0x1a01,0x5c02,0x1e03};
 if(mode==1){ /* actual register tuples, not a title alone */
  if(io[4]==0x1800&&io[5]==0x1a01&&io[6]==0x1c02&&io[7]==0x1e00&&
     azW4PanelAdmit(g,2,0x1c02,0x6b3888,1024,NULL)){
   /* Sound Room: full cartridge-owned wall/floor map is separate
    * from the disc rack, monitors, cursor and scrolling song text.
    * Only that background is eligible for exterior sampling. */
   mask|=4;
   if(azW4PanelAdmit(g,1,0x1a01,0x6b3088,1024,NULL))mask|=2;
   azW4PanelKind=7;
  }
  /* Boss clear panel: exact cartridge gradient map; logo and flowers
   * remain confined to the native frame. */
  if(azW416(i+0xc3c)==31&&io[4]==0x1800&&io[5]==0x1a01&&io[6]==0x1c02&&
     azW4PanelAdmit(g,2,0x1c02,0x69ad28,1024,NULL)){
   mask|=4;azW4PanelKind=22;
  }
  bool map=true,pass=true;
  for(unsigned b=0;b<4;b++){map&=io[4+b]==mbc[b];pass&=io[4+b]==pbc[b];}
  if(map){for(unsigned b=0;b<4;b++)if(azW4PanelAdmit(g,b,mbc[b],mp[b],1024,NULL))mask|=1u<<b;azW4PanelKind=1;}
  else if(pass&&i[2]<6){
   for(unsigned b=0;b<4;b++){
    unsigned a=azW432(r+0x63c434+i[2]*16+b*4),p;
    if(azW4Ptr(a,0x08000000,g->memory.romSize,2,&p)&&azW4PanelAdmit(g,b,pbc[b],p,b==2?2048:1024,NULL))mask|=1u<<b;
   }
   azW4PanelKind=2;
  }else if(io[4]==0x5802&&io[5]==0x5a01&&i[2]<6){
   if(azW4EntryPlane(g,0,0x5802,i[2]))mask|=1;
   if(azW4EntryPlane(g,1,0x5a01,i[2]))mask|=2;
   azW4PanelKind=6;
  }
 }else if(mode==0&&azW416(i+0xc3c)==5&&io[4]==0x1000&&io[5]==0x1100&&io[6]==0x5180&&
    azW4CinemaPlane(g,0,0x1000,0x28566c)&&
    (azW4CinemaPlane(g,1,0x1100,0x2856de)||azW4CinemaPlane(g,1,0x1100,0x28588c))){
  mask=3;azW4PanelKind=30; /* opening alley, sparse vertical image */
 }else if(mode==0&&azW416(i+0xc3c)==7&&io[4]==0x1000&&io[5]==0x1100&&io[6]==0x1200&&
    azW4CinemaPlane(g,2,0x1200,0x28759c)){
  mask=4;azW4PanelKind=31; /* projected shadow; do not duplicate actor */
 }else if(mode==0&&azW416(i+0xc3c)==9&&io[4]==0x5000&&io[5]==0x5200&&io[6]==0x1400&&
    azW4CinemaFlat(g,2,21,0xee)){
  /* The game fills the car cutscene BG2 with tile 21 (palette 14),
   * leaving palette[0] white. Verify the source sparse foregrounds
   * independently and continue the known opaque matte. */
  mask=4;azW4PanelKind=32;
  if(azW4CinemaPlane(g,0,0x5000,0x288d2e))mask|=1;
  if(azW4CinemaPlane(g,1,0x5200,0x288c48))mask|=2;
  azW4Panel[2]=(AZW4PanelPlane){NULL,NULL,0x1400,32,32,false};
 }else if(mode==0&&azW416(i+0xc3c)==11&&io[4]==0xd000&&io[5]==0xd401&&io[6]==0xd802&&
    azW4CinemaPlane(g,0,0xd000,0x28ae70)&&azW4CinemaPlane(g,2,0xd802,0x28acd8)){
  mask=5;azW4PanelKind=34; /* car spotlight, foreground/real background */
 }else if(mode==0&&azW416(i+0xc3c)==15&&io[4]==0xd000&&io[5]==0x9101&&io[6]==0x1302&&
    azW4CinemaPlane(g,0,0xd000,0x293fac)&&azW4CinemaPlane(g,1,0x9101,0x2940c8)&&azW4CinemaPlane(g,2,0x1302,0x293fbe)){
  mask=7;azW4PanelKind=35; /* newspaper: no duplicate headline or paper */
 }else if(mode==0&&azW416(i+0xc3c)==29&&io[4]==0x1000&&io[5]==0x1101&&io[6]==0x1202&&io[7]==0x1303&&
    azW4CinemaFlat(g,0,0x220,0xff)&&azW4CinemaPlane(g,0,0x1000,0x2aa07c)&&
    azW4CinemaPlane(g,1,0x1101,0x29d212)&&azW4CinemaPlane(g,2,0x1202,0x29d270)&&
    azW4CinemaPlane(g,3,0x1303,0x2aa2b0)){
  mask=15;azW4PanelKind=33; /* ending forest, bounded authored camera */
 }else if(mode==0&&io[4]==0x5000&&io[5]==0x1201&&io[6]==0x5402&&io[7]==0x5603){
  /* func_8005CC0: BG0 carries changing title overlays. BG1..3
   * are explicitly written sparse maps. Do not extend the logo
   * overlay or sample unwritten cells.
   */
  if(azW4TitlePlane(g,1,0x1201,0x2955a6,0))mask|=2;
  if(azW4TitlePlane(g,2,0x5402,0x295604,0x29571e))mask|=4;
  if(azW4TitlePlane(g,3,0x5603,0x295864,0x2958f2))mask|=8;
  azW4PanelKind=4;
 }else if(mode==4&&io[4]==0x1800&&io[5]==0x1a01&&io[6]==0x1c02){
  if(azW4PanelAdmit(g,0,0x1800,0x6dce38,1024,NULL)||azW4PanelAdmit(g,0,0x1800,0x6e29f8,1024,NULL))mask|=1;
  if(azW4PanelAdmit(g,2,0x1c02,0x6de638,1024,NULL))mask|=4;
  azW4PanelKind=5;
 }else if(mode==6&&io[4]==0x5800&&io[5]==0x5a01&&io[6]==0x5c02&&!(io[0]&0x0800)&&azW4MiniAdmit(g)){
  mask|=4;azW4PanelKind=8;
 }else if(mode==6&&io[4]==0xda00&&io[5]==0x1901&&io[6]==0x1e02&&io[7]==0x1803&&
    azW4PanelAdmit(g,3,0x1803,0x71e6e4,1024,NULL)){
  /* Homerun Derby actual field. UI and sprites are separate planes. */
  mask|=8;azW4PanelKind=9;
 }else if(mode==6&&io[4]==0x1801&&io[5]==0x5a02&&io[6]==0x5c03&&io[7]==0x1e00){
  if(azW4PanelAdmit(g,0,0x1801,0x71a4f8,1024,NULL))mask|=1;
  if(azW4PanelAdmit(g,1,0x5a02,0x71acf8,2048,NULL))mask|=2;
  if(azW4PanelAdmit(g,2,0x5c03,0x71bcf8,2048,NULL))mask|=4;
  if((mask&7)==7)azW4PanelKind=10;else mask=0;
 }else if(mode==6&&io[4]==0x1800&&io[5]==0x1a01&&io[6]==0x5c02&&io[7]==0x1e03&&
    azW4PanelAdmit(g,1,0x1a01,0x70c228,1024,NULL)){
  /* Roulette's static, actual barber shop and cape image. */
  mask|=2;azW4PanelKind=11;
  /* Score/HUD cells may change. Prove both fixed pole strips
   * independently and never use the score map for extension. */
  const uint8_t*v=(const uint8_t*)g->video.vram;bool poles=true;
  for(unsigned row=17;row<20;row++)for(unsigned side=0;side<2;side++)for(unsigned col=0;col<2;col++){
   unsigned k=row*32+(side?27:1)+col;
   poles&=azW416(v+0xc000+k*2)==azW416(r+0x70ba28+k*2);
  }
  if(poles)mask|=1,azW4Panel[0]=(AZW4PanelPlane){r+0x70ba28,NULL,0x1800,32,32,true};
 }else if(mode==7&&io[4]==0x1800&&io[5]==0x1a01&&io[6]==0x1c02&&io[7]==0x1e03&&
    azW4PanelAdmit(g,3,0x1e03,0x732058,1024,NULL)){
  /* Item Shop: admit only the static shop wall, never the merchandise
   * overlay, speech bubble, menu text or sprites. */
  mask|=8;azW4PanelKind=21;
 }else if(mode==9&&(io[4]&0xdfff)==0x5801&&(io[5]&0xdfff)==0x1a06&&(io[6]&0xdfff)==0x1c07){
  if(azW4PanelRLE(g,1,io[5],0,0x7429ec))mask|=2;
  unsigned style=i[0x15]!=0;
  if(azW4PanelRLE(g,2,io[6],1+style,style?0x742e00:0x742b2c))mask|=4;
  azW4PanelKind=3;
 }
 if(!mask)azW4PanelKind=0;else for(unsigned b=0;b<4;b++)azW4PanelEdgesPrepare(b);
 if(azW4PanelKind==2&&azW4Panel[1].valid&&azW4Panel[3].valid){
  AZW4PanelPlane*f=&azW4Panel[1],*b=&azW4Panel[3];
  /* Shared passage hallway: verify stair crest, foundation, and
   * the final door jamb on the exact authored layer maps. */
  azW4PassageHall=(azW4PanelWord(f,0,8)&0xfff)==0x024&&
   (azW4PanelWord(f,0,9)&0xfff)==0x022&&
   (azW4PanelWord(f,1,9)&0xfff)==0x023&&
   (azW4PanelWord(b,29,6)&0xfff)==0x02a;
 }
 if(azW4PanelKind==1&&azW4Panel[0].valid&&azW4Panel[1].valid&&azW4Panel[2].valid){
  AZW4PanelPlane*l=&azW4Panel[2];
  azW4PyramidWall=azW4PanelWord(l,0,0)==0&&azW4PanelWord(l,29,0)==0x400&&
   azW4PanelWord(l,0,4)==0x5d&&azW4PanelWord(l,29,4)==0x45d&&
   azW4PanelWord(l,0,12)==0x124&&azW4PanelWord(l,29,12)==0x524;
 }
 /* Verified decorative wallpaper strips in the actual AWAE menu maps.
  * Full map equality already proved above; validate the repeat phases
  * rather than replicating text, stats, icons or selection boxes.
  */
 if(azW4PanelKind==3&&azW4Panel[2].valid){
  AZW4PanelPlane*l=&azW4Panel[2];azW4Wallpaper=true;
  for(int y=0;y<4;y++)for(int x=0;x<32;x++)
   if(azW4PanelWord(l,x,20+y)!=(unsigned)(0x1010+32*y+(x&7)))azW4Wallpaper=false;
 }else if(azW4PanelKind==5&&azW4Panel[2].valid){
  AZW4PanelPlane*l=&azW4Panel[2];azW4Wallpaper=true;
  for(int y=0;y<2;y++)for(int x=0;x<30;x++)
   if(azW4PanelWord(l,x,15+y)!=(unsigned)(0xb0e3+((x+y+1)&1)))azW4Wallpaper=false;
  if(azW4Wallpaper){
   /* Original pause map includes a row-specific gradient from dark
    * brick through brighter pink/red to dark again. Capture authentic
    * left/right edge variants, pair by texture phase; UI frame tiles
    * are excluded. 16x16 wallpaper is no longer uniformly bright.
    */
   const unsigned first[]={0xb11d,0xb121,0xb103,0xb083,0xb0a3,0xb0c3,0xb0e3};
   for(unsigned side=0;side<2;side++)for(unsigned y=0;y<20;y++){
    unsigned x=side?29:0,word=azW4PanelWord(l,x,y),pair=0;
    for(unsigned k=0;k<sizeof first/sizeof *first;k++)if(word==first[k]||word==first[k]+1)pair=first[k];
    if(!pair){
     /* Button-frame rows 3..5: use actual dark masonry row 2,
        with row 6 as the final highlighted brick before icons. */
     unsigned safe=y==5?6:2;word=azW4PanelWord(l,x,safe);
     for(unsigned k=0;k<sizeof first/sizeof *first;k++)if(word==first[k]||word==first[k]+1)pair=first[k];
     if(pair)word=pair+((word-pair)^((y-safe)&1));
    }
    if(!pair){azW4Wallpaper=false;continue;}
    azW4PauseRow[side][y][x&1]=word;
    azW4PauseRow[side][y][(x&1)^1]=pair+(word==pair);
   }
  }
 }
 return mask;
}
/* Respect physical map bounds. Only a locally repeated 4-tile strip
 * permits edge continuation. This avoids wrapping the opposite edge,
 * duplicating labels, or inventing new rooms. No non-native sprites. */
static int azW4PanelPixel(struct GBA*g,unsigned bg,int x,int y,int sx,int sy){
 if(!azW4PanelKind||bg>=4||!g)return -1;
 if(x>=0&&x<240&&y>=0&&y<160)return -1;
 AZW4PanelPlane*l=&azW4Panel[bg];
 if(azW4PanelKind==32&&bg==2){
  if(y>=120&&y<136&&(x<0||x>=240)){
   int edge=x<0?0:239,step=x<0?8:-8,ty=(sy+y)/8;
   unsigned bx=g->memory.io[0x14/2],by=g->memory.io[0x16/2];
   int road=azW4HW(g,0x5200,(bx+edge)/8,(by+136)/8);
   bool stripe=road==0x2109||road==0x20c7;
   /* The original white highlight is the backdrop revealed as BG2
    * scrolls; preserve it only on a verified continuous road edge. */
   for(int k=0;k<4;k++){
    stripe&=azW4HW(g,0x5200,(bx+edge+k*step)/8,(by+136)/8)==road;
    stripe&=azW4HW(g,0x1400,(sx+edge+k*step)/8,ty)==0x3ff;
   }
   if(stripe)return 0;
  }
  return 14;
 }
 if(azW4PanelKind==32&&bg==1&&y>=136&&y<144&&(x<0||x>=240)){
  /* The original moving road stripe has long runs of identical
   * cartridge tiles on the native edge (before/after its flash).
   * Continue only a proven uniform run, at its original tile phase. */
  int edge=x<0?0:239,step=x<0?8:-8,ty=(sy+y)/8;
  int word=azW4HW(g,0x5200,(sx+edge)/8,ty);
  if(word==0x2109||word==0x20c7){
   bool same=true;
   for(int k=1;k<4;k++)same&=azW4HW(g,0x5200,(sx+edge+k*step)/8,ty)==word;
   if(same){
    unsigned px=(sx+x)&7,py=(sy+y)&7,pos=(word&1023)*32;
    unsigned n=(((const uint8_t*)g->video.vram)[pos+py*4+px/2]>>(4*(px&1)))&15;
    return n?n+(word>>12)*16:0;
   }
  }
 }
 if(azW4PanelKind==33&&bg==3)return 15;
 if(!l->valid)return 0;
 if(g->memory.io[4+bg]!=l->bc)return 0;
 int w=l->w*8,h=l->h*8,wx=(sx&(w-1))+x,wy=(sy&(h-1))+y;
 int litWord=-1;bool unlitFloor=false;
 if(azW4PanelKind>=30&&azW4PanelKind<=35){
  /* A 9-bit scroll above half the map represents a negative camera
   * origin in these finite scenes. Match authored positions once. */
  if(sx&(w/2))wx-=w;
  if(sy&(h/2))wy-=h;
  /* Cinematic extensions are horizontal only. These three cartridge
   * maps carry rectangular letterboxes over their actual drawings.
   * Never expose the masked upper/lower areas in either side gutter. */
  if(azW4PanelKind==34&&bg==2&&y>=0&&y<160&&(y<16||y>=144)&&azW4CinemaFlat(g,2,0xb,0xee))return 14;
  if((azW4PanelKind==31||azW4PanelKind==34||azW4PanelKind==35)&&(y<16||y>=144))return 0;
  if(azW4PanelKind==31&&bg==2&&(x<0||x>=240)){
   /* Continue the two projected light rays along their measured
    * diagonal direction, sampling their existing blue/dither colors
    * at the original pixel phase. Never repeat a standing silhouette.
    * Beyond the last genuine ray section, retain the dark matte. */
   if(y<118)return 0;
   if(x<0){int step=(-wx+15)/16;wx+=step*16;wy-=step*12;}
   else{int step=(wx-224)/16;wx-=step*16;wy-=step*14;}
   if(wy<105||wy>=144||wx<0||wx>=240)return 0;
  }
  if(azW4PanelKind==34&&bg==2&&(x<0||x>=240)){
   /* The source backdrop is one diagonal spotlight, with cyan and
    * black fields on its sides. Continue the gradient along its own
    * 1:1 diagonal, retaining the exact original 8-pixel dither phase. */
   if(wx<0){int step=(-wx+7)/8;wx+=step*8;wy+=step*8;
     if(wy>=144)wy=136+(wy&7);
   }else if(wx>=240){int step=(wx-232)/8;wx-=step*8;wy-=step*8;
     if(wy<16)return 0;
   }
  }
  if(azW4PanelKind==35&&bg==2&&(wx<0||wx>=256)){
   /* The actual newspaper map is 256px wide. Its authentic blank
    * margin tiles remain paper, not a second copy of the headline,
    * photos or tiny text. Match each row with the blank margin from
    * the same printed sheet: right for rows 0..6, left thereafter. */
   if(wy<0||wy>=160)return 0;
   int phase=wx&7,row=wy/8;
   /* Select adjacent blank border tiles at the same grain scale to
    * avoid an obvious repeated 8px texture strip. */
   unsigned variation=((unsigned)azW4Floor8(wx)*3u+(unsigned)row)&3u;
   if(row<7){wx=248+phase;wy=((row+variation)%12)*8+(wy&7);}
   else{wx=phase;wy=(7+(row-7+variation)%13)*8+(wy&7);}
  }
  if(wx<0||wy<0||wx>=w||wy>=h)return 0;
  if(!azW4PanelCovered(l,wx/8,wy/8))return 0;
  /* The intro shadow and ending actors are confined to the actual
   * recorded cinematic frame. Never duplicate them above/below it. */
  if(y<0||y>=160)return 0;
 }
 if(azW4PanelKind==21){
  if(bg!=3)return 0;
  if(wy<0){
   /* Continue dark ceiling above the original steel rail. */
   wx=wx&7;wy=0;
  }else if(wy>=160){
   /* Two alternating authored 8px brick phases; preserve mortar. */
   wx=wx&15;wy=144+(wy&15);
  }else if(wx<0||wx>=240){
   if(wy<32)wx=wx&7; /* uninterrupted steel rail */
   else if(wy>=128)wx=wx&15; /* exact brick staggering */
   else if(wy>=120)wx=wx&7; /* floor rim */
   else if(wx<0){
    /* Left wall bay and the original shelf sequence, no UI data. */
    wx=wy<72?48+(wx&7):48+(wx&31);
   }else{
    /* The rightmost cabinet reaches the edge; use only its
     * unobstructed wall panels, not the shop's item controls. */
    wx=(wy>=72&&wy<80)?224+(wx&15):239;
   }
  }
 }
 if(azW4PanelKind==22){
  if(bg!=2)return 0;
  wx=wx&7;
  /* Continue the actual row gradient to both sides; keep the end
   * colors at top and bottom, without repeating the CLEAR logo. */
  if(wy<0)wy=0;
  else if(wy>=160)wy=159;
 }
 if(azW4PanelKind==10){
  if(bg>2)return 0;
  wx&=w-1;
  if(wy<0){if(bg!=2)return 0;wy=0;}
  if(wy>=160){if(bg!=0)return 0;wy=152+(wy&7);}
 }
 if(azW4PanelKind==11){
  if(bg==0){
   if(wy<160||!((wx>=12&&wx<20)||(wx>=220&&wx<228)))return 0;
   wy=156+(wy&3);
  }else if(bg==1){
   if(wy<0){
    /* Large wall panels in the original olive and gold pigments.
     * Broad frames rather than densely repeating the tiny trim. */
    int col=(wx+40)&31,row=wy+40;
    if(row==39||col==31)return 0x7a;
    if(row==0||col==0)return 0x76;
    if(row==1||col==1)return 0x78;
    if(row==38||col==30)return 0x78;
    unsigned grain=(unsigned)(wx+40)*UINT32_C(0x9e3779b1)^(unsigned)row*UINT32_C(0x85ebca6b);
    grain^=grain>>16;
    return (grain&31u)==0?0x78:0x79;
   }else if(wy>=160){
    /* The cape widens into the foreground. Sample its original
     * lower hem and neighbouring shop surfaces, not a copied head. */
    int depth=wy-159;
    if(wx>=0&&wx<240)wx=120+(wx-120)*140/(140+depth);
    wy=156+(wy&3);
   }
   if(wx<0){
    /* Continue the edge surface, rather than horizontal repetitions
     * of an eight-pixel fragment of a window or a chair. */
    if(wy<84){
     int col=(wx+40)&31,row=wy&31;
     if(col==31||row==31)return 0x7a;
     if(col==0||row==0)return 0x76;
     if(col==1||row==1)return 0x78;
     return 0x79;
    }
    wx=0;
   }else if(wx>=240){
    if(wy<46&&wx>=270)return wx==270?0x76:wx==271?0x7a:0x79;
    wx=239;
   }
  }else return 0;
 }
 if(azW4PanelKind==9){
  if(bg!=3)return 0;
  if(wy<0)return wx==144+wy?2:1;
  if(wy>=160)return wx==303-wy?2:1;
  if(wx>=240){int dx=wx-216,dy=wy-80;return dx*dx+dy*dy<40*40?5:1;}
  return 1;
 }
 if(azW4PanelKind==8){
  if(bg!=2||wx< -40||wx>=280||wy< -40||wy>=200)return 0;
  /* The lunar foyer opens/closes an authenticated WIN0 aperture between
   * the arcade games and its menu. While narrow, extend vertically
   * only inside the native aperture: never leave a bright exterior
   * ring around the darkened native center. At the final symmetric
   * 5-pixel inset (or less), the presentation helper fills the
   * decorative BG2 margin, permitting the full canvas. */
  if((g->memory.io[0]&0x2000)&&g->memory.io[0x44/2]==0x00a0&&
     g->memory.io[0x48/2]==0x003f&&g->memory.io[0x4a/2]==0){
   unsigned h=g->memory.io[0x40/2],left=h>>8,right=h&255;
   if(left>=right)return 0;
   if(!(left<=5&&right==240-left)&&(x<(int)left||x>=(int)right))return 0;
  }
  if(wy>=160){
   /* One coherent forty-pixel-deep lunar patch, different lateral
    * phase: no repeated tile rows or isolated mirrored craters. */
   wx=(wx+104+240)%240;wy=120+(wy-160);
  }else if(wy<0){
   int stripe=(wx+40)/64,phase=(wx+40)&63;
   wx=(stripe&1)?176+phase:phase;
   wy=(wy+40+stripe*13)&63;
  }else if(wx<0)wx=-wx-1;
  else if(wx>=240)wx=479-wx;
 }
 if(azW4PanelKind==7){
  if(bg==1){
   /* Upper pipe shafts are the only foreground art touching the
    * top boundary. Source-verified stripes, no duplicated screens. */
   if(wy>=0||!((wx>=124&&wx<132)||(wx>=180&&wx<188)))return 0;
   wy&=3;
   goto sound_sample;
  }
  if(bg!=2)return 0;
  /* The nearest floor and ceiling are large continuous surfaces.
   * Extend the perspective, not the tiny fragment of original
   * edge rows: no repeated crack columns or molding stripes.
   * All shades are from the verified retail room palette 6.
   */
  if(wy>=160){
   int depth=wy-159;
   int left=32-(depth*3)/4,right=239-left;
   int dl=wx-left,dr=right-wx;
   if(dl==0||dr==0)return 0x65;
   if(dl==1||dr==1)return 0x64;
   if(dl==2||dr==2)return 0x63;
   /* Very subtle broad stone grain, not repeated native cracks. */
   unsigned dust=(unsigned)(wx+4096)*UINT32_C(0x9e3779b1)^(unsigned)(wy+4096)*UINT32_C(0x85ebca6b);
   dust^=dust>>16;
   return (dust&127u)==0?0x63:0x62;
  }
  if(wy<0){
   int inward=wx<0?wx:wx>=240?239-wx:0;
   if((wx>=0&&wx<240)||wy<4+inward/4){
    /* Ceiling face: extend the original broad warm wood plane.
     * Sparse, short grain marks reuse its original darker swatch. */
    unsigned grain=(unsigned)((wx+4096)/3)*UINT32_C(0x9e3779b1)^(unsigned)(wy+4096)*UINT32_C(0x85ebca6b);
    grain^=grain>>16;
    return (grain&127u)==0?0x65:0x64;
   }
  }
  if(wx<0||wx>=240){
   bool right=wx>=240;int inward=right?239-wx:wx;
   /* Unobstructed side-wall bay, between speaker and corner.
    * Extend panel seams using their measured perspective instead
    * of cloning the speaker, switch, or the UI layers. */
   int phase=((inward%24)+24)%24,sample=24+phase;
   int from[]={4+inward/4,32+inward/4,64+inward/16,90+inward/32,116+inward/32,144-inward/16};
   int to[]={4+sample/4,32+sample/4,64+sample/16,90+sample/32,116+sample/32,144-sample/16};
   if(wy<from[0]){
    /* Continuous wood ceiling: use the uninterrupted outer
     * surface instead of repeating the front molding band. */
    sample=inward&7;wy&=3;
   }
   else if(wy>=from[5])wy=wy>=160?152+(wy&7):to[5]+(wy-from[5]);
   else for(unsigned b=0;b<5;b++)if(wy>=from[b]&&wy<from[b+1]){
    wy=to[b]+(wy-from[b])*(to[b+1]-to[b])/(from[b+1]-from[b]);break;
   }
   wx=right?239-sample:sample;
  }
  if(wy<0)wy&=3;
  if(wy>=160)wy=152+(wy&3);
 }
 sound_sample:
 if(azW4PassageHall&&(wx<0||wx>=240)){
  if(bg!=1&&bg!=3)return 0;
  if(wx<0){
   if(wx < -40)return 0;
   int phase=wx&7,delta=phase-wx,rise=delta/2;
   if(rise>20)rise=20;
   if(bg==1){
    /* Actual stair tread: eight pixels along, four pixels rise.
     * Fill the supporting masonry down to the original baseline. */
    if(wy>=88||wy+rise<64)return 0;
    int stair=wy+rise;
    wx=phase;wy=stair<72?stair:80+(wy&7);
   }else{
    if(wy<24||wy>=80)return 0;
    wx=phase; /* seam-matched, unobstructed entrance wall */
   }
  }else{
   /* Complete the far wall as a blank brick bay. The original
    * jamb stays as a support column, not a repeated doorway; the
    * farther jamb and continuous floor finish the new frame. */
   if(bg!=3||wx>=280||wy<24||wy>=88)return 0;
   if(wx>=272)wx=232+(wx&7);
   else if(wy>=48&&wy<80){wx=24+(wx&7);wy=72+(wy&7);}
   else wx=32+(wx&7);
  }
 }
 /* The pyramid is a three-quarter-view room. Reuse complete 16px
  * brick courses, not half-bricks, with the opposing 2:1 slopes
  * of the rear and translucent foreground walls. Keep BG0/BG1/BG2
  * separate so the original GBA alpha coefficients still apply.
  * Floor continuation terminates at the real front wall boundary;
  * stairs, doors, lamps and the pyramid never repeat.
  */
 if(azW4PyramidWall&&(wx<0||wx>=240)){
  if(bg>2||wx < -40||wx>=280)return 0;
  bool right=wx>=240;
  int inward=right?239-wx:wx,phase=inward&15;
  int delta=phase-inward;
  /* Side staircases take an eight-pixel horizontal and vertical
   * step in the outward direction. Continue their real tread,
   * shadow and railing pixels on the separate floor plane. */
  if(bg==1){
   int sp=inward&7,sd=sp-inward,stairY=wy-sd;
   if(stairY+sp>=185&&stairY+sp<=218){
    wx=right?239-sp:sp;wy=stairY;
    goto pyramid_sample;
   }
  }
  int sampleX=right?239-phase:phase;
  if(bg==2){
   int sampleY=wy-delta/2;
   int course=sampleY+phase/2;
   /* Flat coping course: upper face uses the original purple,
    * light bevel and dark mortar palette. Its far edge is straight
    * in wall coordinates and its joints follow the other 2:1 axis.
    * No repeated chunks of the irregular native roofline. */
   if(course<28){
    if(course<10)return 0;
    int joint=(phase-(course-10))&15;
    if(course==10||course==27||joint==15)return 15;
    if(course==11||joint==14)return 13;
    if(course==26)return 6;
    return 5;
   }
   if(course>=28&&course<=91)
    sampleY=28+((course-28)&15)-phase/2;
   if(sampleY<0||sampleY>=120)return 0;
   unlitFloor=course>=92;
   wx=sampleX;wy=sampleY;
  }else{
   int sampleY=wy+delta/2;
   int course=sampleY-phase/2;
   if(bg==0){
    if(course<100||course>156)return 0;
    /* Clean cap from the same wall's uninterrupted section;
     * retain the actual alternating 16x9 masonry below it. */
    if(course<109){sampleX=right?239-64-phase:64+phase;sampleY+=32;}
   }else{
    if(course<120||course>163||wy<92+(-inward)/2)return 0;
    unlitFloor=course<146;
   }
   wx=sampleX;wy=sampleY;
  }
 }

 if(azW4PyramidWall&&bg==1&&wx>=108&&wx<132&&wy>=240)
  wy=226+(wy-226)%11;
 pyramid_sample:
 if(azW4Wallpaper&&(azW4PanelKind==3||azW4PanelKind==5)){
  if(bg!=2)return 0;
  if(azW4PanelKind==3){wx&=63;wy=160+(wy&31);}
  else {
   int row=wy<0?0:wy>=160?19:wy/8;
   unsigned side=x>=240?1:x<0?0:x>=120;
   unsigned phase=(unsigned)azW4Floor8(wx)&1;
   /* Outside the original wall vertically, keep its dark edge
    * palette but stagger successive 8-pixel brick courses by half
    * a brick (8px). Anchor to native row 0 / row 19.
    */
   if(wy<0)phase^=(unsigned)azW4Floor8(wy)&1;
   else if(wy>=160)phase^=(unsigned)(azW4Floor8(wy)-19)&1;
   litWord=azW4PauseRow[side][row][phase];
   wx&=15;wy=120+(wy&7);
  }
 }
 if(azW4PanelKind==6){wx&=w-1;if(y<0||y>=160)return 0;}
 if(azW4PanelKind==4){
  /* Real AWAE title capture proves BG1 dirt, BG2 mesas, BG3 sky.
   * The game continuously scrolls the complete horizontal ring.
   * Only the sky and soil are deliberately extended vertically.
   * Never extend the logo, caption, car, or other overlay.
   */
  wx&=w-1;
  if(y<0){if(bg!=3)return 0;wy=sy&(h-1);}
  else if(y>=160){if(bg!=1)return 0;wy=(sy+152+(y&7))&(h-1);}
 }
 int tx=azW4Floor8(wx),ty=azW4Floor8(wy),px=wx&7,py=wy&7;
 /* Pyramid and passage maps are finite layouts. Never continue
  * decorative borders beyond their verified map rectangle.
  */
 if((azW4PanelKind==1||azW4PanelKind==2)&&(tx<0||ty<0||tx>=(int)l->w||ty>=(int)l->h))return 0;
 int qx=tx<0?0:tx>=(int)l->w?(int)l->w-1:tx;
 int qy=ty<0?0:ty>=(int)l->h?(int)l->h-1:ty;
 if(!azW4PanelCovered(l,qx,qy))return 0;
 unsigned word=litWord>=0?(unsigned)litWord:azW4PanelWord(l,qx,qy);
 AZW4PanelEdges*e=&azW4Edges[bg];
 if(tx!=qx&&!(tx<0?e->left[qy]:e->right[qy]))return 0;
 if(ty!=qy&&!(ty<0?e->top[qx]:e->bottom[qx]))return 0;
 if(tx!=qx&&ty!=qy&&!e->corner[(tx>=0)+2*(ty>=0)])return 0;
 unsigned ch=((l->bc>>2)&3)*0x4000,pos=ch+(word&1023)*32;
 if(!azW4Bounds(0x10000,pos,32))return 0;
 if(word&0x400)px^=7;if(word&0x800)py^=7;
 unsigned n=(((const uint8_t*)g->video.vram)[pos+py*4+px/2]>>(4*(px&1)))&15;
 /* The lamps are localized to the original doorway floor. In the
  * extrapolated floor only, suppress their light shades, preserving
  * the dark paver joints and lower platform rim. */
 if(unlitFloor&&(n==5||n==6||n==13))n=7;
 return n?n+(word>>12)*16:0;
}
/* The opening has a narrow painted alley in an intentional matte,
 * including black areas INSIDE the original LCD. For the wider
 * composition, continue only shadowed decorative masonry into that
 * matte. Original actors, moon, sky, cat, architectural edges and all
 * non-matte pixels stay exactly where the guest rendered them.
 * The 16x16 material is sampled from authenticated original wall tiles
 * at (56,176); the dark grades are already in the scene's palette. */
static bool azW4CinemaBlack(mColor c){
#ifdef COLOR_16_BIT
 return c==0;
#else
 return (c&0xffffffu)==0;
#endif
}
static unsigned azW4CinemaAlley(struct GBA*g,mColor*dst,unsigned stride,int ox,int oy){
 if(!g||!dst||azW4PanelKind!=30||!azW4Panel[1].valid||ox!=40||stride<320||
    g->memory.io[4]!=0x1000||g->memory.io[5]!=0x1100||
    azW416((uint8_t*)g->memory.iwram+0xc3c)!=5||g->video.palette[0]!=0)return 0;
 const AZW4PanelPlane*l=&azW4Panel[1];const uint8_t*v=(const uint8_t*)g->video.vram;
 const mColor black=mColorFrom555(0);
 mColor shade=mColorFrom555(g->video.palette[5]),mid=mColorFrom555(g->video.palette[14]);
 const unsigned blend=g->memory.io[0x50/2],d=g->memory.io[0x54/2]&31;
 if((blend&0xc2)==0xc2){unsigned f=d>16?16:d;shade=mColorMix5Bit(16-f,shade,f,black);mid=mColorMix5Bit(16-f,mid,f,black);}
 unsigned changed=0;const int scroll=g->memory.io[0x16/2]&255;
 uint8_t material[16][16];
 for(int py=0;py<16;py++)for(int px=0;px<16;px++){
  int wx=56+px,wy=176+py;
  if(!azW4PanelCovered(l,wx/8,wy/8))return 0;
  unsigned word=azW4PanelWord(l,wx/8,wy/8),tx=wx&7,ty=wy&7;
  if(word&0x400)tx^=7;if(word&0x800)ty^=7;
  material[py][px]=(v[(word&1023)*32+ty*4+(tx/2)]>>(4*(tx&1)))&15;
 }
 for(int y=16;y<144;y++){
  mColor*line=dst+(oy+y)*stride;int left=40,right=279;
  while(left<=right&&azW4CinemaBlack(line[left]))left++;
  while(right>=left&&azW4CinemaBlack(line[right]))right--;
  if(right-left<16||left<48||right>271)continue;
  int worldY=y+scroll;
  for(int side=0;side<2;side++){
   int edge=side?right:left,a=side?right+1:0,b=side?320:left;
   for(int x=a;x<b;x++){
    if(!azW4CinemaBlack(line[x]))continue;
    int dist=side?x-edge:edge-x; mColor c=shade;
    if(!side){
     /* Preserve the actual brick pattern and stagger courses in
      * shadow, never reusing the cat/sky/window tiles. */
     unsigned n=material[worldY&15][(x+(worldY/16)*8)&15];
     if(n==14)c=black;else if(n==1||n==2)c=dist>72?shade:mid;
    }else{
     /* Right-hand facade is the tall, broad angled wall, not the
      * smaller left bricks. Preserve its perspective joint slope.
      * Source palette supplies all three dark stone grades. */
     int phase=(x-(worldY/4))&31;
     if(phase==0)c=black;else if(phase==1&&dist<72)c=mid;
    }
    if(c!=black){line[x]=c;changed++;}
   }
  }
 }
 return changed;
}
static unsigned azW4MiniFillWindow(struct GBA*g,mColor*dst,unsigned stride,int ox,int oy){
 if(azW4PanelKind==30)return azW4CinemaAlley(g,dst,stride,ox,oy);
 if(azW4PanelKind==34&&g&&dst&&ox==40&&stride>=320&&azW4Panel[2].valid&&
    g->memory.io[6]==0xd802&&azW4CinemaFlat(g,2,0xb,0xee)){
  /* Copy only the actual opaque letterbox in the native camera;
   * the host exterior brightness blend must not brighten its matte. */
  unsigned changed=0;
  for(int y=0;y<160;y++)if(y<16||y>=144){
   mColor*line=dst+(oy+y)*stride;bool left=true,right=true;
   for(int k=0;k<8;k++){left&=azW4CinemaBlack(line[40+k]);right&=azW4CinemaBlack(line[279-k]);}
   if(left)for(int x=0;x<40;x++)line[x]=line[40],changed++;
   if(right)for(int x=280;x<320;x++)line[x]=line[279],changed++;
  }
  return changed;
 }
 if(azW4PanelKind!=8||!azW4Panel[2].valid||!g||!(g->memory.io[0]&0x2000)||
    g->memory.io[0x44/2]!=0x00a0||g->memory.io[0x48/2]!=0x003f||
    g->memory.io[0x4a/2]!=0)return 0;
 unsigned h=g->memory.io[0x40/2],margin=h>>8;
 if(margin>5||(h&255)!=240-margin||!margin)return 0;
 const uint8_t*v=(const uint8_t*)g->video.vram;const AZW4PanelPlane*l=&azW4Panel[2];
 const mColor blank=mColorFrom555(g->video.palette[0]);unsigned changed=0;
 for(unsigned y=0;y<160;y++)for(unsigned side=0;side<2;side++)for(unsigned k=0;k<margin;k++){
  unsigned x=side?240-margin+k:k,w=azW4PanelWord(l,x/8,y/8),px=x&7,py=y&7;
  if(w&0x400)px^=7;if(w&0x800)py^=7;
  unsigned n=(v[(w&1023)*32+py*4+(px>>1)]>>(4*(px&1)))&15;
  mColor*d=&dst[(oy+y)*stride+ox+x];
  if(n&&*d==blank){*d=mColorFrom555(g->video.palette[(w>>12)*16+n]);changed++;}
 }
 return changed;
}
#endif
