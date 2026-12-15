// Actual gameplay compute adapter, with software GL permitted ONLY in this CI binary.
#define AZ_MALI_HOST_TEST 1
#include "azeez-ds-gpu-live.h"
#include <iostream>
using namespace melonDS;
static void rect(Polygon& p,Vertex (&v)[4],int x0,int y0,int x1,int y1,unsigned rgb,unsigned z){
    const int xy[4][2]={{x0,y0},{x0,y1},{x1,y1},{x1,y0}};
    p={};p.NumVertices=4;p.Attr=31u<<16;p.FacingView=true;p.VTop=0;p.VBottom=1;
    for(int i=0;i<4;i++){
        v[i]={};v[i].HiresPosition[0]=xy[i][0]*16;v[i].HiresPosition[1]=xy[i][1]*16;
        v[i].FinalColor[0]=(rgb&63)<<3;v[i].FinalColor[1]=((rgb>>8)&63)<<3;v[i].FinalColor[2]=((rgb>>16)&63)<<3;
        p.Vertices[i]=&v[i];p.FinalW[i]=0x1000;p.FinalZ[i]=z;
    }
}
int main(){
    for(int scale=1;scale<=2;scale++){
        azlive::Renderer gpu;azlive::Meta meta;meta.ClearDepth=0xffffff;
        Polygon a{},b{};Vertex va[4]{},vb[4]{};
        rect(a,va,32,24,144,112,63,0x2000);rect(b,vb,80,56,192,144,63u<<8,0x1000);
        Polygon* list[]={&a,&b};std::vector<uint32_t> out;
        if(!gpu.render(list,2,meta,scale,out))return 1;
        const int w=320*scale,h=240*scale;
        if(out.size()!=size_t(w)*h)return 2;
        size_t bad=0;
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            uint32_t expected=0;
            if(x>=32*scale&&x<144*scale&&y>=24*scale&&y<112*scale)expected=0x1f00003f;
            if(x>=80*scale&&x<192*scale&&y>=56*scale&&y<144*scale)expected=0x1f003f00;
            size_t ix=size_t(y)*w+(scale==2?x/2+(x&1)*(w/2):x);
            if(out[ix]!=expected){if(bad<6)std::cerr<<"mismatch "<<x<<","<<y<<" "<<std::hex<<out[ix]<<" != "<<expected<<std::dec<<"\n";++bad;}
        }
        std::cout<<w<<"x"<<h<<" actual compute polygon/depth/native resolve: "<<bad<<" mismatches\n";
        if(bad)return 3;
        a.Attr|=1u<<24;b.Attr|=2u<<24;
        std::vector<uint32_t> raw;
        if(!gpu.render(list,2,meta,scale,raw))return 30;
        if(!gpu.submit(list,2,meta,scale,{},0,true)||!gpu.finish(out))return 31;
        unsigned changed=0;
        for(size_t i=0;i<raw.size();++i)if(raw[i]!=out[i])++changed;
        if(!changed || changed>unsigned(h*5))return 32;
        const auto ix=[&](int x,int y){return y*w+(scale==2?x/2+(x&1)*w/2:x);};
        if(raw[ix(40*scale,40*scale)]!=out[ix(40*scale,40*scale)])return 33;
        std::cout<<"Polygon AA changed "<<changed<<" edge pixels at "<<w<<"x"<<h<<"\n";
        a.Attr&=~(63u<<24);b.Attr&=~(63u<<24);

        meta.DispCnt=1;a.TexParam=1u<<26;
        if(gpu.render(list,2,meta,scale,out))return 4;
        // Real textured raster pipeline: test packed native and paletted input,
        // all three filtering paths, and deferred submit/finish at both scales.
        std::array<uint32_t,64> tex{};tex.fill(0x1f3f3f3f);
        std::array<uint8_t,64> idx{};std::array<uint32_t,256> pal{};pal[0]=0x1f3f3f3f;
        for(unsigned filter:{0u,1u,3u})for(bool paletted:{false,true}){
            azlive::TextureLookup lookup=[&](uint32_t,uint32_t){
                return azlive::TextureView{paletted?static_cast<const void*>(idx.data()):static_cast<const void*>(tex.data()),pal.data(),8,8,paletted};
            };
            if(!gpu.submit(list,2,meta,scale,lookup,filter))return 6;
            if(!gpu.finish(out))return 7;
            for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                uint32_t expected=0;
                if(x>=32*scale&&x<144*scale&&y>=24*scale&&y<112*scale)expected=0x1f00003f;
                if(x>=80*scale&&x<192*scale&&y>=56*scale&&y<144*scale)expected=0x1f003f00;
                size_t ix=size_t(y)*w+(scale==2?x/2+(x&1)*(w/2):x);
                if(out[ix]!=expected){std::cerr<<"texture mismatch "<<x<<","<<y<<" "<<std::hex<<out[ix]<<" != "<<expected<<"\n";return 8;}
            }
        }
        std::cout<<"PASS: textured native/paletted inputs, filter modes and deferred readback\n";
        meta.DispCnt=1u<<14;a.TexParam=0;if(gpu.render(list,2,meta,scale,out))return 5;
        std::cout<<"PASS: missing texture lookup and bitmap clear use CPU fallback\n";
    }
}
