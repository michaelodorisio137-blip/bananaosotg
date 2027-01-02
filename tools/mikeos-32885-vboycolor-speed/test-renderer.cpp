// Only generated tiles, world registers and shades: no game assets.
#include <array>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cassert>
#include <chrono>
#include <algorithm>
#define private public
#include "emu/TileColorPack.h"
#undef private
#include "emu/ColorPackRenderer.h"
#include "emu/vbgo_tiletrack.h"
constexpr unsigned W=384,H=224, SW=W*2;
static uint16_t chr[2048*8], dram[65536];
static uint8_t drawing[8192], jplt[16];
static uint32_t hashOf[32];
static uint64_t digest=1469598103934665603ULL;
static void hashBytes(const void* p,size_t n) {
  auto *b=static_cast<const uint8_t*>(p);
  while(n--) digest=(digest^*b++)*1099511628211ULL;
}
static void seedChr(){
  for(unsigned c=0;c<32;c++)
    for(unsigned y=0;y<8;y++){
      uint16_t v=0;
      for(unsigned x=0;x<8;x++)v|=uint16_t(((x*3+y*5+c+(x*y)%7)%4)<<(x*2));
      chr[c*8+y]=v;
    }
}
static TileColorPack pack;
static void seedPack(){
  for(unsigned c=0;c<32;c++){
    hashOf[c]=vbgo_tiletrack_hash_rows(chr+c*8);
    for(unsigned i=0;i<64;i++)
      pack.Set(hashOf[c],i,uint8_t(45+c*5),uint8_t(160-i),uint8_t(20+(i*3)%180));
  }
  pack.m_contextGroups={{hashOf[2]},{hashOf[3]}};
  pack.m_contextLayerBound.Set(1);
  for(unsigned g=0;g<2;g++){
    TileColorPack::ContextTile t{};
    t.hash=hashOf[1];t.group=g;t.tile.mask=~0ull;
    for(auto &p:t.tile.rgb){p[0]=20+g*200;p[1]=110;p[2]=200-g*150;}
    pack.m_contextTiles.push_back(t);
  }
  pack.m_ambiguous.insert(hashOf[5]);
  TileColorPack::CellTile cell{};
  cell.cell=5;cell.palette=1;cell.hash=hashOf[1];cell.mask=~0ull;
  for(auto &p:cell.rgb){p[0]=243;p[1]=54;p[2]=198;}
  pack.m_cellTiles.push_back(cell);
}
static void attributes(unsigned f) {
  std::memset(dram,0,sizeof dram);
  auto* w=dram+(0x1D800>>1);
  w[31*16]=0x8000; w[30*16]=0x4000;
  w[29*16]=0xC000; w[28*16]=0xF000;
  w[27*16]=0x0040;
  // Some frames jointly scroll; others change one world's position. Both
  // the broad and local disparity searches must preserve exact tie order.
  w[31*16+1]=f; w[30*16+1]=f+(f%11==0?2:0);
  w[29*16+2]=4+(f%3);
  auto* oam=dram+(0x1E000>>1);
  for(unsigned i=0;i<1024;i++)oam[i*4+1]=uint16_t(0xC000|(i%5));
}
static uint64_t tag(unsigned c,unsigned sx,unsigned sy,unsigned pal,unsigned pv,unsigned world,bool obj,unsigned cell){
  return vbgo_tt_stamp_bits | (obj?VBGO_TT_OBJ_BITS(cell):VBGO_TT_CELL_BITS(cell)) |
    (uint64_t)c|((uint64_t)sx<<11)|((uint64_t)sy<<14)|((uint64_t)pal<<17)|
    ((uint64_t)obj<<19)|((uint64_t)pv<<20)|((uint64_t)world<<22);
}
static void scene(unsigned f,std::vector<uint32_t>&raw){
  attributes(f);
  // A handful of changing 16-byte slots, lots of reused slots and blank tiles.
  if(f%3==0)chr[33*8+(f%8)]^=uint16_t(0x35A3U<<(f%4));
  const unsigned fb=f&1;
  for(unsigned by=0;by<H/8;by++){
    vbgo_tiletrack_begin_block(drawing,chr,dram,by,fb,jplt);
    for(unsigned eye=0;eye<2;eye++)
      for(unsigned x=0;x<W;x++)
        for(unsigned yy=0;yy<8;yy++){
          const unsigned y=by*8+yy;
          const int ix=static_cast<int>(x)+(eye?-static_cast<int>(5+(f%5)):0);
          const unsigned sx=static_cast<unsigned>(ix)&7;
          const unsigned sy=y&7;
          const unsigned tx=(static_cast<unsigned>(ix)&511)/8;
          const bool obj=(x>80&&x<280&&y>70&&y<115);
          const unsigned world=obj?28:(y<150?(eye?30:31):29);
          unsigned c=(tx+by*3+(obj?2:0))%13;
          if((tx+by)%37==0)c=33; // changed/unknown tile
          if(x>150&&x<180&&y>92&&y<116)c=1;
          if(x>181&&x<190&&y>92&&y<116)c=2;
          if(x>100&&x<120&&y>30&&y<50)c=3;
          const unsigned pv=(chr[c*8+sy]>>(sx*2))&3;
          const unsigned pal=(tx+by)%4;
          const unsigned cell=(x/8+by*48)%65536;
          uint64_t* slot=vbgo_tt_dst[eye]+x*VBGO_TT_COLUMN+yy;
          *slot=tag(c,sx,sy,pal,pv,world,obj,cell);
          const unsigned shade=(pv && (f%13!=0||pv!=2))?pv:0;
          const unsigned value=shade?shade*70:0;
          const unsigned fade=55-(f%9)*4;
          raw[y*SW+x+eye*W]=value*0x010101U | ((fade*4+shade)<<24);
        }
  }
  for(unsigned eye=0;eye<2;eye++)
    for(unsigned x=0;x<W;x++)vbgo_tiletrack_display_column(fb,eye,eye,x,true);
  // Exercise CPU-framebuffer depth inference and the next frame's history,
  // rather than only comparing ideal VIP-tracked frames.
  if(f==10||f==11||f==65)
    for(unsigned eye=0;eye<2;eye++)
      for(unsigned x=15;x<45;x++)vbgo_tiletrack_cpu_fb_write(fb,eye,x*64+20,2);
  for(unsigned eye=0;eye<2;eye++){
    vbgo_tt_eye_view v{};
    assert(vbgo_tiletrack_eye_view(eye,&v));
    bool all=true;
    for(unsigned c=0;c<2048;c++){
      all &= v.hashes[c]==vbgo_tiletrack_hash_rows(chr+c*8);
      uint16_t any=0;for(unsigned y=0;y<8;y++)any|=chr[c*8+y];
      all &= bool(v.blank[c])==!any;
    }
    assert(all&&std::memcmp(v.chr,chr,sizeof chr)==0);
  }
}
int main(int argc,char**argv){
  const std::string mode=argc>1?argv[1]:"mixed";
  const unsigned count=argc>2?std::atoi(argv[2]):80;
  const bool bench=argc>3;
  vbgo_tiletrack_set_enabled(true);vbgo_tiletrack_reset();
  seedChr();seedPack();
  ColorPackRenderer renderer;
  renderer.SetPack(&pack);renderer.SetPackShown(true);renderer.SetAutoColors(true);
  ShadeColorizer shades;std::array<ShadeRgb,4> palette={ShadeRgb{.02f,.06f,.04f},ShadeRgb{.5f,.3f,.2f},ShadeRgb{.4f,.8f,.5f},ShadeRgb{1,.8f,.7f}};
  shades.SetPalette(palette);
  std::vector<uint32_t> raw(SW*H), color(SW*H), base(SW*H);
  const uint32_t eyeOffset[2]={0,W};
  double secs=0;
  unsigned stereoFrames=0;size_t painted=0;
  for(unsigned f=0;f<count;f++){
    scene(f,raw);
    const bool showRight=mode=="stereo"||(mode=="mixed"&&(f>=40&&f<=44||f>=70));
    stereoFrames+=showRight;
    shades.Colorize(reinterpret_cast<const uint8_t*>(raw.data()),reinterpret_cast<uint8_t*>(base.data()),base.size());
    color=base;
#ifdef CANDIDATE
    if(!showRight)
      for(unsigned y=0;y<H;y++)std::fill(color.begin()+y*SW+W,color.begin()+y*SW+SW,0xDEADBEEFU);
#endif
    const auto t0=std::chrono::steady_clock::now();
#ifdef CANDIDATE
    renderer.Paint(reinterpret_cast<uint8_t*>(color.data()),reinterpret_cast<const uint8_t*>(raw.data()),SW,eyeOffset,palette[0],showRight);
#else
    renderer.Paint(reinterpret_cast<uint8_t*>(color.data()),reinterpret_cast<const uint8_t*>(raw.data()),SW,eyeOffset,palette[0]);
#endif
    secs+=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();
    if(!bench){
      for(unsigned y=0;y<H;y++){
        hashBytes(color.data()+y*SW,(showRight?SW:W)*4);
        for(unsigned x=0;x<W;x++)painted+=color[y*SW+x]!=base[y*SW+x];
      }
      for(unsigned world=28;world<32;world++)
        for(unsigned band=0;band<28;band++){
          const int v=renderer.PairDisparity(world,band);
          hashBytes(&v,sizeof v);
        }
      for(unsigned world=28;world<32;world++)
        for(unsigned by=0;by<28;by+=3)
          for(unsigned bx=0;bx<48;bx+=3){
            const int v=renderer.PairBlockDisparity(world,bx,by,world==28);
            hashBytes(&v,sizeof v);
          }
    }
  }
  if(!bench){assert(painted>W*H);std::printf("PROOF %s frames=%u stereo=%u painted=%zu digest=%016llx\n",mode.c_str(),count,stereoFrames,painted,(unsigned long long)digest);}
  else std::printf("BENCH %s frames=%u time=%.6f fps=%.2f\n",mode.c_str(),count,secs,count/secs);
}
