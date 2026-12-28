// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace azyoshi {
inline unsigned u16(const uint8_t* p){return unsigned(p[0])|(unsigned(p[1])<<8);}
inline unsigned u32(const uint8_t* p){return u16(p)|(u16(p+2)<<16);}
inline bool tag(const uint8_t* p,const char* t){return !std::memcmp(p,t,4);}
inline bool decompress(const uint8_t* p,size_t n,std::vector<uint8_t>& out,size_t limit){
    if(n<4||p[0]!=0x10)return false;
    size_t target=u32(p)>>8,pos=4;
    if(!target||target>limit)return false;
    out.clear();out.reserve(target);
    while(out.size()<target){
        if(pos>=n)return false;
        unsigned flags=p[pos++];
        for(unsigned b=0;b<8&&out.size()<target;++b){
            if(!(flags&(128>>b))){if(pos>=n)return false;out.push_back(p[pos++]);continue;}
            if(n-pos<2)return false;
            unsigned a=p[pos++],z=p[pos++],count=(a>>4)+3,dist=((a&15)<<8)+z+1;
            if(dist>out.size()||count>target-out.size())return false;
            while(count--)out.push_back(out[out.size()-dist]);
        }
    }
    return true;
}
struct Map {
    int w=0,h=0,top=0,bottom=0;
    unsigned layer=0;
    std::vector<uint16_t> cells;
    bool get(int x,int y,uint16_t& t)const{
        if(x<0||y<0||x>=w||y>=h)return false;
        if(y<top||y>=h-bottom){t=0;return true;}
        t=cells[(y-top)*w+x];return true;
    }
};
struct Scene {
    Map map[4];
    unsigned offset=~0u,size=0;
    unsigned chunkAt[4]{},chunkLen[4]{};
    uint64_t stamp=0;
    void clear(){for(auto& m:map)m=Map{};offset=~0u;size=0;stamp=0;std::fill_n(chunkAt,4,0);std::fill_n(chunkLen,4,0);}
    static uint64_t signature(const uint8_t* p,unsigned len){
        uint64_t h=1469598103934665603ull;
        // Check every compressed byte: performed only on candidate load or
        // periodically; every rendering frame revalidates the live tilemap.
        for(unsigned i=0;i<len;++i)h=(h^p[i])*1099511628211ull;
        return h;
    }
    uint64_t mapSignature(const uint8_t* ram)const{uint64_t h=0;for(unsigned i=1;i<=3;++i)h=(h*1099511628211ull)^signature(ram+chunkAt[i],chunkLen[i]);return h;}
    bool load(const uint8_t* ram,unsigned bytes,unsigned at){
        if(at>bytes || bytes-at<16 || !tag(ram+at,"SET\0"))return false;
        unsigned len=u32(ram+at+4);
        if(len<32 || len>1024*1024 || len>bytes-at-8)return false;
        Scene s;
        unsigned p=at+8,end=p+len;
        while(p+8<=end){
            unsigned n=u32(ram+p+4);
            if(n>end-p-8)return false;
            unsigned next=p+8+n;
            if(tag(ram+p,"SCEN")){
                int w=0,h=0;unsigned layer=0;const uint8_t* comp=nullptr;unsigned cn=0;
                for(unsigned q=p+8;q+8<=next;){
                    unsigned z=u32(ram+q+4);if(z>next-q-8)return false;
                    if(tag(ram+q,"INFO")&&z>=24){
                        w=u16(ram+q+8);h=u16(ram+q+10);layer=ram[q+24];
                    }else if(tag(ram+q,"MPBZ")){comp=ram+q+8;cn=z;}
                    q+=8+z;
                }
                if(w>0&&h>0&&w<=512&&h<=512&&layer>=1&&layer<=3&&comp){
                    std::vector<uint8_t> raw;
                    if(!decompress(comp,cn,raw,2u*512*512+6))return false;
                    Map m;m.w=w;m.h=h;m.layer=layer;
                    unsigned start=0;
                    if(raw.size()!=size_t(w*h)*2){
                        if(raw.size()<6||u16(raw.data())!=0xffff)return false;
                        m.top=u16(raw.data()+2);m.bottom=u16(raw.data()+4);start=6;
                        if(m.top+m.bottom>=h || raw.size()!=start+size_t(w*(h-m.top-m.bottom))*2)return false;
                    }
                    for(size_t i=start;i<raw.size();i+=2)m.cells.push_back(u16(raw.data()+i));
                    if(!s.map[layer].cells.empty())return false;
                    s.map[layer]=std::move(m);s.chunkAt[layer]=unsigned(comp-ram);s.chunkLen[layer]=cn;
                }
            }
            p=next;
            if(!s.map[1].cells.empty()&&!s.map[2].cells.empty()&&!s.map[3].cells.empty())break;
        }
        // A playable scene has the two foreground planes and a third plane.
        if(s.map[1].cells.empty()||s.map[2].cells.empty()||s.map[3].cells.empty())return false;
        s.offset=at;s.size=len+8;s.stamp=s.mapSignature(ram);
        *this=std::move(s);return true;
    }
};
struct Camera {
    bool valid=false;
    int x=0,y=0;
    unsigned sx=0,sy=0,bc=0,dc=0;
};
inline int signedDelta(int x,int old,int period){int d=x-old;return ((d+period+period/2)%period)-period/2;}
inline int paletteOffset(unsigned l){return l==1?0xf000:l==2?0x1000:0;}
inline uint16_t convert(unsigned l,uint16_t t){return uint16_t(t+paletteOffset(l));}
template<class Read>
bool proof(const Map& m,int x,int y,int sx,int sy,int mw,int mh,Read read,unsigned& real){
    real=0;unsigned bad=0,seen=0,distinct=0;
    uint16_t first=0;
    // Exact nonzero cells, and nearly all zero cells (the native engine
    // may choose a different transparent palette or clear slot).
    for(int j=0;j<=(191+(sy&7))/8;++j)for(int i=0;i<=(255+(sx&7))/8;++i){
        uint16_t t=0;
        if(!m.get(x+i,y+j,t))continue;
        uint16_t v=read((sx/8+i)&(mw-1),(sy/8+j)&(mh-1));
        ++seen;
        if(t){
            if(v!=convert(m.layer,t))return false;
            if(!real)first=t;
            else if(t!=first)++distinct;
            ++real;
        }else if(v&0x0fff)++bad;
    }
    if(real&&distinct<4)real=0;
    return seen>=500 && bad<=12;
}
template<class Read>
Camera qualify(const Map& m,int sx,int sy,int mw,int mh,unsigned bc,unsigned dc,const Camera& prev,Read read){
    Camera out{};const int xp=mw*8,yp=mh*8;sx&=xp-1;sy&=yp-1;
    auto tryAt=[&](int x,int y,unsigned& real){
        if(x<0||y<0||x>=m.w||y>=m.h)return false;
        return proof(m,x,y,sx,sy,mw,mh,read,real);
    };
    auto assign=[&](int x,int y){out={true,x*8+(sx&7),y*8+(sy&7),unsigned(sx),unsigned(sy),bc,dc};};
    if(prev.valid&&prev.bc==bc&&prev.dc==dc){
        int x=prev.x+signedDelta(sx,prev.sx,xp),y=prev.y+signedDelta(sy,prev.sy,yp);
        unsigned real=0;
        if(x>=0&&y>=0&&tryAt(x/8,y/8,real)&&real>=16){assign(x/8,y/8);return out;}
    }
    unsigned best=0;bool ambiguous=false;
    for(int y=sy/8;y<m.h;y+=mh)for(int x=sx/8;x<m.w;x+=mw){
        unsigned real=0;if(!tryAt(x,y,real)||real<16)continue;
        if(real>best){best=real;ambiguous=false;assign(x,y);}
        else if(real==best)ambiguous=true;
    }
    if(ambiguous)out.valid=false;
    return out;
}
}
