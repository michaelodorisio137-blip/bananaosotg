#include "expand.hpp"
#include <cassert>
#include <cstdio>
using namespace azn64;
static Words rect(unsigned op,unsigned x0,unsigned y0,unsigned x1,unsigned y1) {
    return {(op<<24)|(x1*4<<12)|y1*4,(x0*4<<12)|y0*4};
}
int main(){
    Geometry g{Mode::Progressive,256,224,256,false};
    const uint32_t color=0x40000,depth=0x80000;
    Words tri{(0x08u<<24)|uint32_t(210*4), (uint32_t(100*4)<<16)|4,
              250u<<16,0,0x0fff0000,0,128u<<16,0};
    // Includes a triangle edge outside the native screen, not an invented fill.
    std::vector<Words> source{
       {0x3e000000,depth},
       {0x3f1000ff,depth},
       {0x2d000000,(256u*4<<12)|224u*4},
       {0x2f300000,0}, {0x37000000,0xfffcfffc},
       rect(0x36,0,0,255,223),
       {0x3f1000ff,color},
       {0x37000000,0x00010001},
       rect(0x36,0,0,255,223),
       {0x2f000000,0x30},
       tri
    };
    auto replay=expand(source,g,color);
    assert(replay.valid);
    unsigned targets=0,clears=0,triangles=0;
    for(const auto& w:replay.commands){
       if(opcode(w)==0x3f){assert((w[0]&1023)==319);assert((w[1]&0xffffff)==(targets?shadow_color:shadow_depth));targets++;}
       if(opcode(w)==0x36){assert(((w[0]>>12)&4095)==319*4);assert((w[0]&4095)==239*4);clears++;}
       if(opcode(w)==8){assert(sign_extend(w[4],28)==31*65536);assert(w[2]==282u*65536);assert((w[1]&0x3fff)==36);assert(w[3]==tri[3]);triangles++;}
       if(opcode(w)==0x2f&&w[0]==0x2f000000)assert(w[1]==0x30);
    }
    assert(targets==2&&clears==2&&triangles==1);
    assert(source.back()==tri);
    auto bad=source;bad.push_back({0x3d100000,0x40000});assert(!expand(bad,g,color).valid);
    bad=source;bad[6][1]=0x90000;assert(!expand(bad,g,color).valid);
    bad=source;bad.pop_back();assert(!expand(bad,g,color).valid);
    auto sd=presentation(plan(g),240),hd=presentation(plan(g),480);
    assert(sd.valid&&sd.output_w==320&&sd.output_h==240&&sd.panel_scale==2&&sd.renderer_factor==1);
    assert(hd.valid&&hd.output_w==640&&hd.output_h==480&&hd.panel_scale==1&&hd.renderer_factor==2);
    auto high=plan(512,240);
    assert(!presentation(high,240).valid);
    assert(presentation(high,480).output_w==640&&presentation(high,480).renderer_factor==1);
    assert(!presentation(plan(g),720).valid);

    std::vector<uint8_t> ram(0x100000,0x6a);
    Words ti{0x3d10001f,0x10000},load{0x33000000,31<<12};
    TextureLoad t;
    assert(capture_texture(ti,load,ram.data(),unsigned(ram.size()),t));
    std::vector<TextureLoad> snapshots{t};
    assert(snapshots[0].bytes[0]==0x6a);
    ram[0x10000]=4; assert(snapshots[0].bytes[0]==0x6a);
    auto textured=source;
    textured.insert(textured.end()-1,{ti,load});
    textured.back().resize(24);
    textured.back()[0]=(textured.back()[0]&0xffffffu)|0x0a000000;
    textured.back()[9]=0x12345678;
    Words hud=rect(0x24,6,7,32,42);hud.insert(hud.end(),{0x1234,0xabcd});
    textured.push_back(hud);
    auto tr=expand(textured,g,color,&snapshots);
    assert(tr.valid&&tr.uploads.size()==1&&tr.uploads[0].destination==shadow_texture);
    assert(tr.uploads[0].load->bytes[0]==0x6a);
    bool seen_tri=false,seen_hud=false;
    for(const auto &w:tr.commands){
        if(opcode(w)==0x3d)assert((w[1]&0xffffff)==shadow_texture);
        if(opcode(w)==0x0a){assert(w[9]==0x12345678);seen_tri=true;}
        if(opcode(w)==0x24){assert(w[2]==hud[2]&&w[3]==hud[3]);assert(((w[1]>>12)&4095)==(6+32)*4);seen_hud=true;}
    }
    assert(seen_tri&&seen_hud);
    assert(!expand(textured,g,color).valid);
    const std::vector<uint32_t> feedback_targets{0x10000};
    assert(!expand(textured,g,color,&snapshots,&feedback_targets).valid);
    assert(!capture_texture({ti[0],0xffffc},load,ram.data(),unsigned(ram.size()),t));
    std::puts("PASS: real triangle edge translation, expanded clears, separate color/depth targets, unchanged Z and UV, protected texture DMA, exact 240p and 480p plans");
}
