#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace fresh64::rdp {
using U32=std::uint32_t;using U64=std::uint64_t;using Byte=std::uint8_t;
using Memory=std::vector<Byte>;
using Color=std::array<int,4>;
inline constexpr unsigned commandWords(unsigned op){
    if(op>=8&&op<=15)return 4+((op&4)?8:0)+((op&2)?8:0)+((op&1)?2:0);
    return (op==0x24||op==0x25)?2:1;
}
inline int sign(unsigned x,unsigned bits){return int(x&((1u<<bits)-1)) - ((x&(1u<<(bits-1)))?int(1u<<bits):0);}
inline double fixed(U32 x){return (x&0x80000000u?double(x)-4294967296.0:double(x))/65536.0;}
inline int clamp8(double x){return int(std::clamp(x,0.0,255.0));}
inline Color rgba(U32 w){return {int(w>>24),int((w>>16)&255),int((w>>8)&255),int(w&255)};}
inline Color rgba16(U32 w){return {int(((w>>11)&31)<<3|((w>>13)&7)),int(((w>>6)&31)<<3|((w>>8)&7)),int(((w>>1)&31)<<3|((w>>3)&7)),(w&1)?255:0};}
inline U32 encode16(Color c){return (U32(c[0]>>3)<<11)|(U32(c[1]>>3)<<6)|(U32(c[2]>>3)<<1)|(c[3]>=128);}
inline U32 encode32(Color c){return (U32(c[0])<<24)|(U32(c[1])<<16)|(U32(c[2])<<8)|U32(c[3]);}
inline bool load(const Memory& ram,std::size_t address,unsigned n,U32& out){
    if(address>ram.size()||n>ram.size()-address)return false;
    out=0;for(unsigned k=0;k<n;++k)out=out*256+ram[address+k];return true;
}
inline bool store(Memory& ram,std::size_t address,unsigned n,U32 value){
    if(address>ram.size()||n>ram.size()-address)return false;
    for(unsigned k=0;k<n;++k)ram[address+k]=Byte(value>>(8*(n-1-k)));
    return true;
}
struct Bounds {int left=0,top=0,right=0,bottom=0;bool has(int x,int y)const{return x>=left&&x<right&&y>=top&&y<bottom;}};
struct Image {unsigned format=0,size=2,width=0;U32 base=0;};
struct Tile {
    unsigned format=0,size=0,line=0,tmem=0,palette=0,cmS=0,maskS=0,shiftS=0,cmT=0,maskT=0,shiftT=0;
    unsigned sl=0,tl=0,sh=0,th=0;bool configured=false;
};
// An independently sized presentation surface. It never modifies guest RAM.
// Coverage is explicit: unset pixels cannot be passed to the LCD latch.
class ExpandedSurface {
public:
    unsigned width=0,height=0;int offsetX=0,offsetY=0;
    bool projected=false;double projectionScale=1,projectionX=0,projectionY=0;
    double sourceX(double x)const{return (x-projectionX)/projectionScale;}
    double sourceY(double y)const{return (y-projectionY)/projectionScale;}
    double screenX(double x)const{return x*projectionScale+projectionX;}
    double screenY(double y)const{return y*projectionScale+projectionY;}
    U32 base=0;unsigned sourceWidth=0,sourceHeight=0,sourceSize=2;
    Memory rgb,coverage,readyRgb;std::vector<U32> depth;
    std::size_t covered=0;
    bool sealed=false,dirty=false,onlyClear=true,readyClearOnly=false,readyBlack=false;
    unsigned fieldMask=0;
    U64 serial=0,readySerial=0,presentedSerial=0;
    // A deferred owner supplies CPU data only at a software dependency or VI.
    // The sealed snapshot and mutable working surface have independent lifetimes.
    std::function<void(ExpandedSurface&)> workingRead,readyCapture,readyRead;
    std::function<void()> readyDisplay;
    std::function<void(ExpandedSurface&,Color,unsigned,unsigned)> workingClear;
    using EdgeRestore=std::function<void(ExpandedSurface&)>;
    std::function<EdgeRestore(unsigned)> captureEdges;
    std::shared_ptr<unsigned> workingToken;
    U64 readyWorkingRevision=0;
    std::size_t nonblack=0;
    void ensureWorking(){
        if(workingRead){auto read=workingRead;read(*this);workingRead={};readyCapture={};workingClear={};captureEdges={};workingToken.reset();}
    }
    void ensureReady(){
        if(readyRead){auto read=readyRead;read(*this);readyRead={};}
        readyDisplay={};
    }
    bool hasReady()const{return readyRead||readyRgb.size()==std::size_t(width)*height*3;}
    void markPresented(U64 id){presentedSerial=id;}
    void seal(U64 id=1){
        if(dirty){
            sealed=true;dirty=false;serial=id;
            if(complete()){
                if(readyCapture){readyCapture(*this);readyBlack=nonblack==0;}
                else{
                    readyRead={};readyDisplay={};readyWorkingRevision=0;readyRgb=rgb;
                    readyBlack=std::all_of(rgb.begin(),rgb.end(),[](Byte x){return x==0;});
                }
                readySerial=id;
                // A partial raw black clear can leave valid, nonblack pixels from
                // earlier display lists. Only reject a genuinely black snapshot.
                readyClearOnly=onlyClear&&readyBlack;
            }
        }
    }
    void nextFrame(){
        ensureWorking();
        std::fill(coverage.begin(),coverage.end(),0);
        std::fill(depth.begin(),depth.end(),0xffffffffu);
        covered=0;sealed=false;dirty=false;fieldMask=0;onlyClear=true;
    }
    void begin(U32 colorBase,unsigned guestWidth,unsigned guestHeight,bool high=false,unsigned pixelSize=2){
        if(!guestWidth||!guestHeight||(pixelSize!=2&&pixelSize!=3))throw std::runtime_error("Invalid expanded viewport");
        width=high?640:320;height=high?480:240;
        if(guestWidth>1024||guestHeight>1024||(high&&(guestWidth>width||guestHeight>height)))
            throw std::runtime_error("Unsupported guest canvas");
        base=colorBase;sourceWidth=guestWidth;sourceHeight=guestHeight;sourceSize=pixelSize;
        projected=guestWidth>width||guestHeight>height;
        projectionScale=projected?std::min(double(width)/guestWidth,double(height)/guestHeight):1.0;
        projectionX=(double(width)-guestWidth*projectionScale)/2;
        projectionY=(double(height)-guestHeight*projectionScale)/2;
        offsetX=int(projectionX);offsetY=int(projectionY);
        workingRead={};readyCapture={};workingClear={};captureEdges={};workingToken.reset();readyWorkingRevision=0;readyRead={};readyDisplay={};nonblack=0;
        rgb.assign(std::size_t(width)*height*3,0);readyRgb.clear();serial=readySerial=presentedSerial=0;readyClearOnly=readyBlack=false;
        coverage.assign(std::size_t(width)*height,0);depth.assign(coverage.size(),0xffffffffu);covered=0;sealed=false;dirty=false;fieldMask=0;onlyClear=true;
    }
    bool matches(const Image& i) const {return width&&base==i.base&&sourceWidth==i.width&&i.format==0&&sourceSize==i.size;}
    bool matchesLayout(const Image& i,unsigned guestHeight,bool high) const {
        return matches(i)&&sourceHeight==guestHeight&&width==(high?640u:320u)&&height==(high?480u:240u);
    }
    Bounds bounds() const {return {-offsetX,-offsetY,int(width)-offsetX,int(height)-offsetY};}
    bool complete()const{return width&&covered==coverage.size();}
    void draw(int x,int y,Color color,bool zCompare,bool zUpdate,U32 z,bool blend,unsigned field=0,bool color16=false,bool rawFill=false){
        drawLogical(x+offsetX,y+offsetY,color,zCompare,zUpdate,z,blend,field,color16,rawFill);
    }
    void drawLogical(int x,int y,Color color,bool zCompare,bool zUpdate,U32 z,bool blend,unsigned field=0,bool color16=false,bool rawFill=false){
        if(x<0||y<0||x>=int(width)||y>=int(height))return;
        ensureWorking();
        const unsigned mask=(field&2)?1u<<(field&1):3u;
        if(sealed){
            // FullSync is a display-list completion, not a VI frame boundary.
            // Accumulate genuine pixels across lists until the VI consumes the
            // complete snapshot. A held bare clear is never marked presented.
            if(complete()&&presentedSerial==serial)nextFrame();
            else {sealed=false;onlyClear=true;}
        }
        fieldMask|=mask;
        const auto i=std::size_t(y)*width+unsigned(x);
        if(zCompare&&z>depth[i])return;
        if(zUpdate)depth[i]=z;
        if(blend&&color[3]<255&&coverage[i])
            for(unsigned j=0;j<3;++j)color[j]=(color[j]*color[3]+rgb[3*i+j]*(255-color[3]))/255;
        // A fully transparent new pixel cannot establish coverage.
        if(blend&&!coverage[i]&&color[3]<255)return;
        if(!coverage[i]){coverage[i]=1;++covered;}
        dirty=true;
        // A black raw fill is a clear, not evidence of a finished scene.
        // True black drawn by texture/shading is allowed, and stays measurable.
        if(!rawFill||color[0]||color[1]||color[2])onlyClear=false;
        if(color16)color=rgba16(encode16(color));
        for(unsigned j=0;j<3;++j)rgb[3*i+j]=Byte(color[j]);
    }
};
class HiddenRdram {
    // Each byte of guest RDRAM has one additional hardware bit. Two bits
    // belong to each aligned halfword, packed into one host byte per 8 bytes.
    Memory data_;
public:
    HiddenRdram(std::size_t bytes=8u<<20):data_((bytes+7)/8,0){}
    unsigned get(std::size_t address)const{
        if(address/8>=data_.size())throw std::runtime_error("RDP hidden read outside RDRAM");
        return (data_[address/8]>>(address&6))&3;
    }
    bool clearAligned(std::size_t address,std::size_t bytes,bool setBits){
        if((address|bytes)&7||address/8>data_.size()||bytes/8>data_.size()-address/8)return false;
        std::fill_n(data_.begin()+address/8,bytes/8,setBits?255:0);
        return true;
    }
    void set(std::size_t address,unsigned value){
        if(address/8>=data_.size())throw std::runtime_error("RDP hidden write outside RDRAM");
        const auto sh=address&6;auto& cell=data_[address/8];
        cell=Byte((cell&~(3u<<sh))|((value&3)<<sh));
    }
};
// Optional scanline consumer for the compute backend. The reference and
// accelerated paths share bounds, clipping, and native/projected sample centers.
struct SpanSink {
    virtual void row(int x,int y,int end,bool projected,double dx,double dy,double step,double anchor,
                     const double* left,const double* right)=0;
};
class Pipeline {
    static constexpr unsigned bits(unsigned size){return 4u<<size;}
    static unsigned texel(const Memory& buf,std::size_t bitAddr,unsigned count){
        unsigned n=0;
        if(bitAddr>buf.size()*8||count>buf.size()*8-bitAddr)throw std::runtime_error("RDP texture source outside memory");
        if(!(bitAddr&7)&&!(count&7)){for(unsigned i=0;i<count/8;++i)n=(n<<8)|buf[bitAddr/8+i];return n;}
        if(count==4)return (buf[bitAddr/8]>>((bitAddr&4)?0:4))&15;
        for(unsigned i=0;i<count;++i)n=(n<<1)|((buf[(bitAddr+i)/8]>>(7-((bitAddr+i)&7)))&1);
        return n;
    }
    static unsigned sampleBits(const std::array<Byte,4096>& buf,std::size_t bitAddr,unsigned count){
        unsigned n=0;
        if(!(bitAddr&7)&&!(count&7)){for(unsigned i=0;i<count/8;++i)n=(n<<8)|buf[(bitAddr/8+i)&4095];return n;}
        if(count==4)return (buf[(bitAddr/8)&4095]>>((bitAddr&4)?0:4))&15;
        for(unsigned i=0;i<count;++i){const auto p=(bitAddr+i)%(4096*8);n=(n<<1)|((buf[p/8]>>(7-(p&7)))&1);}
        return n;
    }
    void writeTmem(std::size_t bitAddr,unsigned count,U32 value){
#ifndef FRESH64_REFERENCE_RDP
        if(!(bitAddr&7)&&!(count&7)){
            for(unsigned i=0;i<count/8;++i)tmem[(bitAddr/8+i)&4095]=Byte(value>>(count-8*(i+1)));
            return;
        }
        if(count==4&&!(bitAddr&3)){
            auto& cell=tmem[(bitAddr/8)&4095];const unsigned shift=(bitAddr&4)?0:4;
            cell=Byte((cell&~(15u<<shift))|((value&15u)<<shift));return;
        }
#endif
        for(unsigned i=0;i<count;++i){const auto p=(bitAddr+i)%(4096*8);const auto mask=Byte(1u<<(7-(p&7)));
            tmem[p/8]=Byte((tmem[p/8]&~mask)|(((value>>(count-1-i))&1)?mask:0));}
    }
    static int axis(double c,unsigned low,unsigned high,unsigned cm,unsigned mask,unsigned shift){
        c=shift<=10?c/double(1u<<shift):c*double(1u<<(16-shift));
        // Bound conversion before rounding: malformed coefficients cannot overflow int.
        int i=int(std::clamp(std::floor(c-double(low)/4),-1000000.0,1000000.0));
        return wrapAxis(i,low,high,cm,mask);
    }
    static int wrapAxis(int i,unsigned low,unsigned high,unsigned cm,unsigned mask){
        if((cm&2)||!mask)i=std::clamp(i,0,std::max(0,int(high/4)-int(low/4)));
        if(mask){
            const unsigned period=1u<<mask,wrapped=unsigned(i)&(period-1);
            i=int((cm&1)&&(unsigned(i)&period)?period-1-wrapped:wrapped);
        }
        return i;
    }
    // Adjacent filter taps share the same axis transform. Fast integer
    // path requires unshifted, integral inputs in the bounded range.
    static std::array<int,2> taps(double c,unsigned low,unsigned high,unsigned cm,unsigned mask,unsigned shift){
        if(!shift&&c>=-998000&&c<=998000){
            const int i=int(c)-int((low+3)/4);
            return {wrapAxis(i,low,high,cm,mask),wrapAxis(i+1,low,high,cm,mask)};
        }
        return {axis(c,low,high,cm,mask,shift),axis(c+1,low,high,cm,mask,shift)};
    }
    // Texture memory exchanges the two 32-bit lanes on odd scanlines.
    // RGBA32 stores RG and BA at corresponding addresses in separate halves.
    static unsigned rowBits(unsigned n){return n==32?16:n;}
    void putTexel(std::size_t bit,unsigned n,unsigned row,U32 value){
        bit^=(row&1)*32;
        if(n==32){
            writeTmem(bit&16383,16,value>>16);
            writeTmem((bit&16383)+16384,16,value);
        }else writeTmem(bit,n,value);
    }
    Color point(unsigned idx,double s,double t)const{
        const auto& tile=tiles[idx&7];
        const auto x=axis(s,tile.sl,tile.sh,tile.cmS,tile.maskS,tile.shiftS);
        const auto y=axis(t,tile.tl,tile.th,tile.cmT,tile.maskT,tile.shiftT);
        return fetch(tile,x,y);
    }
    Color fetch5551(const Tile& tile,int x,int y)const{
        // TMEM is 2048 halfwords. Its 32-bit lanes reverse on odd lines.
        const unsigned row=4u*(tile.tmem+unsigned(y)*tile.line);
        const unsigned slot=((row+unsigned(x))^((unsigned(y)&1)*2))&2047;
        return rgba16((unsigned(tmem[slot*2])<<8)|tmem[slot*2+1]);
    }
    Color fetch(const Tile& tile,int x,int y)const{
#ifndef FRESH64_REFERENCE_RDP
        if(tile.format==0&&tile.size==2&&tile.line)return fetch5551(tile,x,y);
#endif
        const auto n=bits(tile.size);
        const unsigned line=tile.line?tile.line*64:std::max(64u,((unsigned(std::max(0,int(tile.sh/4)-int(tile.sl/4)))+1)*rowBits(n)+63)&~63u);
        const auto at=(std::size_t(tile.tmem)*64+std::size_t(y)*line+std::size_t(x)*rowBits(n))^((y&1)*32);
        const unsigned raw=n==32?(sampleBits(tmem,at&16383,16)<<16)|sampleBits(tmem,(at&16383)+16384,16):sampleBits(tmem,at,n);
        if(tile.format==0&&tile.size==2)return rgba16(raw);
        if(tile.format==0&&tile.size==3)return rgba(raw);
        if((tile.format==2||(modes&(U64(1)<<47)))&&tile.size<2){
            const auto pi=tile.size==0?(tile.palette*16+raw):raw;
            const auto val=tlut[pi&255];if((modes>>46)&1){int a=val&255,v=val>>8;return {v,v,v,a};}
            return rgba16(val);
        }
        if(tile.format==3){
            if(tile.size==0){int v=int(raw>>1)*255/7;return {v,v,v,(raw&1)?255:0};}
            if(tile.size==1){int v=int(raw>>4)*17;return {v,v,v,int(raw&15)*17};}
            if(tile.size==2){int v=raw>>8;return {v,v,v,int(raw&255)};}
        }
        if((tile.format==4||tile.format==0)&&tile.size<2){int v=tile.size==0?int(raw)*17:int(raw);return {v,v,v,v};}
        throw std::runtime_error("Unsupported RDP texture format "+std::to_string(tile.format)+"/"+std::to_string(tile.size));
    }
    friend class ComputeRdp;
    static double coeff(const U64* p,unsigned high,unsigned low,unsigned c){
        const unsigned sh=48-16*c;
        return fixed(U32(((p[high]>>sh)&65535)<<16)|U32((p[low]>>sh)&65535));
    }
    static std::array<double,4> vectorCoeff(const U64* p,double dx,double dy){
        std::array<double,4> out{};
        for(unsigned c=0;c<4;++c)out[c]=coeff(p,0,2,c)+coeff(p,1,3,c)*dx+coeff(p,4,6,c)*dy;
        return out;
    }
    // Set up interpolation planes once per command. Preserve the summation
    // order of the scalar path at both native and projected sample centers.
    struct Plane {
        std::array<double,4> origin,ddx,dde;
        void decode(const U64* p){
            for(unsigned c=0;c<4;++c){
                origin[c]=coeff(p,0,2,c);ddx[c]=coeff(p,1,3,c);dde[c]=coeff(p,4,6,c);
            }
        }
        std::array<double,4> at(double dx,double dy)const{
            std::array<double,4> out;
            for(unsigned c=0;c<4;++c)out[c]=origin[c]+ddx[c]*dx+dde[c]*dy;
            return out;
        }
    };
    static int mix(int a,int b,int c,int d){
#ifdef FRESH64_REFERENCE_RDP
        return clamp8((a-b)*c/255.0+d);
#else
        // All four inputs are bytes. Truncate after the sum, including
        // negative products, just as the scalar double implementation does.
        return std::clamp((a-b)*c+d*255,0,255*255)/255;
#endif
    }
    Color combiner(Color shade,Color tex,Color tex1)const{
        if(cycle()==2)return tex;
        const auto prim=rgba(primitive),env=rgba(environment);
        const U32 a=U32(combine>>32),b=U32(combine);
        Color combined{};
#ifdef FRESH64_REFERENCE_RDP
        const auto source=[&](unsigned k,unsigned c)->int{
            switch(k){case 0:return combined[c];case 1:return tex[c];case 2:return tex1[c];case 3:return prim[c];case 4:return shade[c];case 5:return env[c];case 6:return 255;default:return 0;}
        };
#else
        const Color white{255,255,255,255},zero{};
        const Color* const sources[]={&combined,&tex,&tex1,&prim,&shade,&env,&white,&zero};
        const auto source=[&](unsigned k,unsigned c){return (*sources[std::min(k,7u)])[c];};
#endif
        for(unsigned cy=cycle()==1?0u:1u;cy<2;++cy){
            const unsigned sa=cy?(a>>5)&15:(a>>20)&15,sb=cy?(b>>24)&15:(b>>28)&15,
                mult=cy?a&31:(a>>15)&31,add=cy?(b>>6)&7:(b>>15)&7,
                aa=cy?(b>>21)&7:(a>>12)&7,ab=cy?(b>>3)&7:(b>>12)&7,
                ac=cy?(b>>18)&7:(a>>9)&7,ad=cy?b&7:(b>>9)&7;
            Color result{};
            for(unsigned c=0;c<3;++c){
                int m=mult<6?source(mult,c):mult>=7&&mult<=12?source(mult-7,3):mult==14?int(primitiveLod):0;
                result[c]=mix(source(sa,c),source(sb,c),m,source(add,c));
            }
            const int am=ac>=1&&ac<=5?source(ac,3):ac==6?int(primitiveLod):0;
            result[3]=mix(source(aa,3),source(ab,3),am,source(ad,3));
            combined=result;
        }
        return combined;
    }
public:
    Image color,texture;U32 zBase=0,fill=0,primitive=0xffffffffu,environment=0xffffffffu,blend=0,fog=0,primitiveDepth=0;
    unsigned primitiveLod=0;
    bool zSet=false,combineSet=false;
    U64 modes=0,combine=0;
    std::array<Tile,8> tiles{};
    std::array<Byte,4096> tmem{};
    std::array<unsigned,256> tlut{};
    Bounds scissor{};unsigned scissorField=0;
    ExpandedSurface expanded;
    bool expandedActive=true; // direct renderer fixtures opt in; Machine selects per draw
    HiddenRdram hidden;
    // One exact row-fill command may be handled by a native GPU owner.
    std::function<bool(U32,unsigned,unsigned,U32)> nativeClearRows;
    std::uint64_t triangles=0,rectangles=0,textureLoads=0,fullSyncs=0;
    unsigned cycle()const{return unsigned((modes>>52)&3);}
    Bounds drawingBounds()const{
        Bounds b=scissor;
        b.left=std::max(0,b.left);b.top=std::max(0,b.top);b.right=std::min(int(color.width),b.right);
        if(expandedActive&&expanded.matches(color)&&!expanded.projected){const auto e=expanded.bounds();
            b={std::min(b.left,e.left),std::min(b.top,e.top),std::max(b.right,e.right),std::max(b.bottom,e.bottom)};}
        return b;
    }
    void setImage(Image& i,U32 a,U32 b){i={unsigned((a>>21)&7),unsigned((a>>19)&3),unsigned((a&1023)+1),b&0xffffffu};}
    void setTile(U32 a,U32 b){
        auto& t=tiles[(b>>24)&7];
        t.configured=true;t.format=(a>>21)&7;t.size=(a>>19)&3;t.line=(a>>9)&511;t.tmem=a&511;
        t.palette=(b>>20)&15;t.cmT=(b>>18)&3;t.maskT=(b>>14)&15;t.shiftT=(b>>10)&15;
        t.cmS=(b>>8)&3;t.maskS=(b>>4)&15;t.shiftS=b&15;
    }
    void tileSize(Tile& t,U32 a,U32 b){t.sl=(a>>12)&4095;t.tl=a&4095;t.sh=(b>>12)&4095;t.th=b&4095;}
    void loadTexture(const Memory& ram,unsigned op,U32 a,U32 b){
        auto& t=tiles[(b>>24)&7];tileSize(t,a,b);
        if(!texture.width)throw std::runtime_error("RDP texture image not set");
        const unsigned n=bits(texture.size);
        const unsigned x=t.sl/4,y=t.tl/4;
        const auto source=[&](std::size_t idx){return texel(ram,std::size_t(texture.base)*8+idx*n,n);};
        if(op==0x30){
            const unsigned len=t.sh>=t.sl?(t.sh-t.sl)/4+1:0;
            for(unsigned i=0;i<len&&i<256;++i){const unsigned idx=((t.tmem>=256?t.tmem-256:0)+i)&255;tlut[idx]=source(std::size_t(y)*texture.width+x+i)&65535;}
        }else if(op==0x33){
            const unsigned len=t.sh>=t.sl?t.sh-t.sl+1:0;
            for(unsigned i=0;i<len;++i){
                // DXT advances once per 64-bit transfer, including pre-swapped
                // blocks with zero DXT. The source stays linear in RDRAM.
                const auto row=((i*n/64)*t.th)>>11;
                putTexel(std::size_t(t.tmem)*64+std::size_t(i)*rowBits(n),n,row,source(std::size_t(t.tl)*texture.width+t.sl+i));
            }
        }else {
            if(t.sh<t.sl||t.th<t.tl)return;
            const unsigned w=(t.sh-t.sl)/4+1,h=(t.th-t.tl)/4+1,line=t.line?t.line*64:((w*rowBits(n)+63)&~63u);
            for(unsigned j=0;j<h;++j)for(unsigned i=0;i<w;++i)
                putTexel(std::size_t(t.tmem)*64+std::size_t(j)*line+std::size_t(i)*rowBits(n),n,j,source(std::size_t(y+j)*texture.width+x+i));
        }
        ++textureLoads;
    }
    bool prepareColor(Color& c,unsigned& coverage,bool rawFill,bool& blending)const{
        blending=false;
        if(!coverage)return false;
        if(rawFill||cycle()==3)return true;
        if(cycle()==2)return !(modes&1)||c[3]!=0;
        const unsigned alpha=c[3]==255?256u:unsigned(c[3]);
        const unsigned product=(modes&0x1000)?alpha*coverage:256*coverage;
        if(modes&0x1000)coverage=(product+128)>>8;
        if(!coverage)return false;
        if(modes&0x2000)c[3]=int(std::min(255u,product>>3));
        if((modes&1)&&c[3]<int(blend&255))return false;
        if(modes&0x4000){
            const unsigned mux=unsigned(modes)>>(cycle()?16:18);
            const unsigned first=(mux>>12)&3,weight=(mux>>8)&3,second=(mux>>4)&3;
            // Fog / shade-alpha equations still use the reference approximation.
            // A zero first weight selects the second color unconditionally.
            // Memory-only passes (e.g. text masks) must preserve destination RGB.
            if(weight==3&&second==1)return false;
            if(weight==3&&second==0)return true;
            if(first==0&&second==0&&(mux&3)==0)return true;
            blending=true;
        }
        return true;
    }
    void pixel(Memory& ram,int x,int y,Color c,bool hasZ,U32 z,bool rawFill=false,unsigned coverage=8){
        bool blending;
        if(!prepareColor(c,coverage,rawFill,blending))return;
        const bool zCompare=hasZ&&(modes&16),zUpdate=hasZ&&(modes&32);
        if(expandedActive&&expanded.matches(color)&&!expanded.projected&&(!(scissorField&2)||unsigned(y&1)==(scissorField&1)))expanded.draw(x,y,c,zCompare,zUpdate,z,blending,scissorField,color.size==2,rawFill);
        if(!scissor.has(x,y)||x<0||y<0||x>=int(color.width)||(scissorField&2&&unsigned(y&1)!=(scissorField&1)))return;
        if(color.size!=1&&(color.format!=0||(color.size!=2&&color.size!=3)))
            throw std::runtime_error("Unsupported RDP color image format "+std::to_string(color.format)+"/"+std::to_string(color.size));
        const unsigned sz=1u<<(color.size-1);
        const auto i=std::size_t(y)*color.width+unsigned(x);
        const auto at=std::size_t(color.base)+i*sz;
        U32 old=0;
        if(hasZ&&zSet&&(zCompare||zUpdate)){
            const auto za=std::size_t(zBase)+2*i;
            U32 oldZ=0;
            if(!load(ram,za,2,oldZ))throw std::runtime_error("RDP depth outside RDRAM");
            // Approximate depth storage; native compressed Z/dz not implemented.
            const U32 dz=std::min(65535u,z>>2);
            if(zCompare&&dz>oldZ)return;
            if(zUpdate&&!store(ram,za,2,dz))throw std::runtime_error("RDP depth write outside RDRAM");
        }
        if(blending&&c[3]<255&&load(ram,at,sz,old)){
            const auto bg=sz==1?Color{int(old),int(old),int(old),255}:sz==2?rgba16(old):rgba(old);
            for(unsigned k=0;k<3;++k)c[k]=(c[k]*c[3]+bg[k]*(255-c[3]))/255;
        }
        if(sz==1){
            // Byte render targets are used for offscreen masks. Their red
            // channel (or the addressed byte of the fill word) feeds TMEM.
            const U32 byte=rawFill?(fill>>(24-(at&3)*8))&255:U32(c[0]);
            if(!store(ram,at,1,byte))throw std::runtime_error("RDP byte target outside RDRAM");
            if(at&1)hidden.set(at,(byte&1)?3:0);
            return;
        }
        U32 value=sz==2?encode16(c):encode32(c);
        if(rawFill)value=sz==2?((i&1)?fill&65535:fill>>16):fill;
        if(!rawFill&&sz==2){
            // Approximate clamp coverage destination; preserve the separate
            // hardware bits instead of treating the framebuffer as 16-bit alpha.
            const unsigned cv=std::min(coverage,8u)-1;
            value=(value&~1u)|(cv>>2);hidden.set(at,cv&3);
        }
        if(!store(ram,at,sz,value))throw std::runtime_error("RDP color write outside RDRAM");
        if(rawFill){hidden.set(at,(value&1)?3:0);if(sz==4)hidden.set(at+2,(value&1)?3:0);}
    }
    bool projecting()const{return expandedActive&&expanded.matches(color)&&expanded.projected;}
    void projectedPixel(int x,int y,Color c,bool hasZ,U32 z,bool rawFill,unsigned coverage=8){
        bool blending;
        if(!prepareColor(c,coverage,rawFill,blending))return;
        expanded.drawLogical(x,y,c,hasZ&&(modes&16),hasZ&&(modes&32),z,blending,0,color.size==2,rawFill);
    }
    enum class Filter { Guest, Point, Bilinear, ThreePoint };
    Filter filter=Filter::Guest;
    Color sample(unsigned tile,double s,double t)const{
        const bool guest=filter==Filter::Guest;
        if(cycle()==2||filter==Filter::Point||(guest&&!(modes&(U64(1)<<45))))return point(tile,s,t);
        const auto x=std::floor(s),y=std::floor(t),fx=s-x,fy=t-y;
        if(!fx&&!fy)return point(tile,x,y);
#ifdef FRESH64_REFERENCE_RDP
        const auto tap=[&](unsigned i,unsigned j){return point(tile,x+i,y+j);};
#else
        const auto& dsc=tiles[tile&7];
        const auto xs=taps(x,dsc.sl,dsc.sh,dsc.cmS,dsc.maskS,dsc.shiftS);
        const auto ys=taps(y,dsc.tl,dsc.th,dsc.cmT,dsc.maskT,dsc.shiftT);
        if(dsc.format==0&&dsc.size==2&&dsc.line){
            return filtered(fx,fy,[&](unsigned i,unsigned j){return fetch5551(dsc,xs[i],ys[j]);});
        }
        const auto tap=[&](unsigned i,unsigned j){return fetch(dsc,xs[i],ys[j]);};
#endif
        return filtered(fx,fy,tap);
    }
    template<class Tap>
    Color filtered(double fx,double fy,const Tap& tap)const{
        const auto b=tap(1,0),c=tap(0,1);
        Color out{};
        if(filter==Filter::Bilinear){
            const auto a=tap(0,0),d=tap(1,1);
            for(unsigned k=0;k<4;++k)out[k]=clamp8((a[k]*(1-fx)+b[k]*fx)*(1-fy)+(c[k]*(1-fx)+d[k]*fx)*fy);
        }else if(fx+fy<=1.0){
            const auto a=tap(0,0);
            for(unsigned k=0;k<4;++k)out[k]=clamp8(a[k]+(b[k]-a[k])*fx+(c[k]-a[k])*fy);
        }else{
            const auto d=tap(1,1);
            for(unsigned k=0;k<4;++k)out[k]=clamp8(d[k]+(c[k]-d[k])*(1-fx)+(b[k]-d[k])*(1-fy));
        }
        return out;
    }
    unsigned textureInputs(bool textured)const{
        if(!textured)return 0;
        const auto uses=[&](unsigned which){
            if(cycle()==2)return which==1;
            if(!combineSet)return which==1;
            const U32 a=U32(combine>>32),b=U32(combine);
            for(unsigned cy=cycle()==1?0u:1u;cy<2;++cy){
                const unsigned sa=cy?(a>>5)&15:(a>>20)&15,sb=cy?(b>>24)&15:(b>>28)&15,
                    mult=cy?a&31:(a>>15)&31,add=cy?(b>>6)&7:(b>>15)&7,
                    aa=cy?(b>>21)&7:(a>>12)&7,ab=cy?(b>>3)&7:(b>>12)&7,
                    ac=cy?(b>>18)&7:(a>>9)&7,ad=cy?b&7:(b>>9)&7;
                if(sa==which||sb==which||mult==which||mult==which+7||add==which||aa==which||ab==which||ac==which||ad==which)return true;
            }
            return false;
        };
        return unsigned(uses(1))|(unsigned(uses(2))<<1);
    }
    Color fragment(Color shade,unsigned inputs,unsigned tile,double s,double t)const{
        // A texture rectangle can be used as a plain-color primitive when
        // the programmed combiner doesn't select texture data.
        const auto tx=inputs&1?sample(tile,s,t):Color{255,255,255,255};
        const auto tx1=inputs&2?sample((tile+1)&7,s,t):tx;
        if(!combineSet)return inputs?tx:shade;
        return combiner(shade,tx,tx1);
    }
#ifndef FRESH64_REFERENCE_RDP
    // Common 16-bit color/depth clear. Only touch a contiguous, uniformly
    // filled, unclipped rectangle. Other primitives keep the scalar path.
    bool clearRows(Memory& ram,int x0,int y0,int x1,int y1){
        if(color.format||color.size!=2||scissorField||x0||y0<0||x1!=int(color.width)||y1<=y0||
           scissor.left>0||scissor.top>y0||scissor.right<x1||scissor.bottom<y1||
           (fill>>16)!=(fill&65535)||(modes&0x30))return false;
        const bool shadow=expandedActive&&expanded.matches(color);
        if(shadow&&(expanded.width!=color.width||expanded.projected||expanded.offsetY||
                   int(expanded.height)<y1||expanded.sourceHeight!=expanded.height))return false;
        const auto first=std::size_t(y0)*color.width;
        const auto base=std::size_t(color.base)+first*2;
        const auto n=std::size_t(y1-y0)*color.width*2;
        if(base>ram.size()||n>ram.size()-base||!hidden.clearAligned(base,n,fill&1))return false;
        const auto hi=Byte(fill>>8),lo=Byte(fill);
        auto native=std::move(nativeClearRows);nativeClearRows={};
        if(!native||!native(color.base,unsigned(first),unsigned(n/2),fill&65535u)){
            auto* dst=ram.data()+base;
            for(std::size_t i=0;i<n;i+=2){dst[i]=hi;dst[i+1]=lo;}
        }
        if(shadow){
            // Use the normal first write for seal, VI consumption, depth
            // lifetime, field tracking and black-clear classification.
            const auto c=rgba16(fill);
            if(expanded.workingClear){
                expanded.workingClear(expanded,c,unsigned(y0),unsigned(y1));return true;
            }
            expanded.drawLogical(0,y0,c,false,false,0,false,0,true,true);
            const auto pixels=n/2;
            if(!expanded.complete()){
                auto begin=expanded.coverage.begin()+first;
                if(pixels==expanded.coverage.size())expanded.covered=pixels;
                else expanded.covered+=std::count(begin,begin+pixels,0);
                std::fill_n(begin,pixels,1);
            }
            auto* rgb=expanded.rgb.data()+first*3;
            if(c[0]==c[1]&&c[1]==c[2])std::fill_n(rgb,pixels*3,Byte(c[0]));
            else for(std::size_t i=0;i<pixels*3;i+=3){
                rgb[i]=Byte(c[0]);rgb[i+1]=Byte(c[1]);rgb[i+2]=Byte(c[2]);
            }
        }
        return true;
    }
#endif
    void rectangle(Memory& ram,unsigned op,const U64* p,SpanSink* spans=nullptr){
        if(!color.width)return;
        U32 a=U32(p[0]>>32),b=U32(p[0]);
        const bool tex=op!=0x36;const bool raw=!tex&&cycle()==3;
        const double left=double((b>>12)&4095)/4,top=double(b&4095)/4;
        const double right=double((a>>12)&4095)/4+(cycle()>=2?1:0),bottom=double(a&4095)/4+(cycle()>=2?1:0);
        auto bound=drawingBounds();
        const int x0=std::max(bound.left,int(std::ceil(left))),y0=std::max(bound.top,int(std::ceil(top)));
        const int x1=std::min(bound.right,int(std::ceil(right))),y1=std::min(bound.bottom,int(std::ceil(bottom)));
#ifndef FRESH64_REFERENCE_RDP
        if(raw&&clearRows(ram,x0,y0,x1,y1)){++rectangles;return;}
#endif
        double s=0,t=0,ds=0,dt=0;
        if(tex){s=sign(unsigned(p[1]>>48),16)/32.0;t=sign(unsigned(p[1]>>32),16)/32.0;
            ds=sign(unsigned(p[1]>>16),16)/1024.0;dt=sign(unsigned(p[1]),16)/1024.0;if(cycle()==2)ds/=4;}
        const auto inputs=textureInputs(tex);
        const auto shadeAt=[&](double x,double y){
            if(raw)return color.size==2?rgba16(((std::int64_t(std::floor(y))*color.width+std::int64_t(std::floor(x)))&1)?fill&65535:fill>>16):rgba(fill);
            return fragment(rgba(primitive),inputs,(b>>24)&7,s+(op==0x25?y-top:x-left)*ds,t+(op==0x25?x-left:y-top)*dt);
        };
        // Extend a viewport-wide, flat background primitive on the independent
        // display surface only. Keep native scissor, smaller panels, textured
        // rectangles, alternating fills, field writes and depth passes intact.
        const auto& viewport=expanded;
        const bool fullBackground=!tex&&expandedActive&&viewport.matches(color)&&!viewport.projected&&
            (viewport.sourceWidth<viewport.width||viewport.sourceHeight<viewport.height)&&
            !scissorField&&!(modes&0x30)&&(!raw||color.size==3||(fill>>16)==(fill&65535))&&
            scissor.left>=0&&scissor.top>=0&&scissor.left<=4&&scissor.top<=4&&
            scissor.right>=int(color.width)-4&&scissor.bottom>=int(viewport.sourceHeight)-4&&
            x0<=scissor.left&&y0<=scissor.top&&x1>=scissor.right&&y1>=scissor.bottom;
        const auto constant=!tex?shadeAt(x0,y0):Color{};
        if(fullBackground){
            const auto ext=viewport.bounds();
            for(int y=ext.top;y<ext.bottom;++y)for(int x=ext.left;x<ext.right;++x)
                if(y<y0||y>=y1||x<x0||x>=x1)
                    projectedPixel(x+viewport.offsetX,y+viewport.offsetY,constant,false,0,raw);
        }
        if(spans){
            for(int y=y0;y<y1&&x0<x1;++y)spans->row(x0,y,x1,false,x0-left,y-top,1,left,nullptr,nullptr);
        }
        const bool solid=!tex&&(!raw||color.size==3||(fill>>16)==(fill&65535));
        if(!spans)for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x)
            pixel(ram,x,y,solid?constant:shadeAt(x,y),modes&4,primitiveDepth,raw);
        if(projecting()){
            const auto& e=expanded;
            // Rerasterize primitive directly at output pixel centers. The
            // source framebuffer is never resampled, stretched or cropped.
            const int l=std::max(0,int(std::ceil(e.screenX(left+0.5)-0.5)));
            const int r=std::min(int(e.width),int(std::ceil(e.screenX(right+0.5)-0.5)));
            const int t0=std::max(0,int(std::ceil(e.screenY(top+0.5)-0.5)));
            const int b0=std::min(int(e.height),int(std::ceil(e.screenY(bottom+0.5)-0.5)));
            if(spans){
                for(int y=t0;y<b0&&l<r;++y)spans->row(l,y,r,true,e.sourceX(l+0.5)-0.5-left,
                    e.sourceY(y+0.5)-0.5-top,1/e.projectionScale,left,nullptr,nullptr);
            }else for(int y=t0;y<b0;++y)for(int x=l;x<r;++x)
                projectedPixel(x,y,shadeAt(e.sourceX(x+0.5)-0.5,e.sourceY(y+0.5)-0.5),modes&4,primitiveDepth,raw);
        }
        ++rectangles;
    }
    void triangle(Memory& ram,unsigned op,const U64* p,SpanSink* spans=nullptr){
        if(!color.width)return;
        const U32 a=U32(p[0]>>32),b=U32(p[0]);
        const double yl=sign(a&0x3fff,14)/4.0,ym=sign(b>>16,14)/4.0,yh=sign(b,14)/4.0;
        if(yl<=yh||ym<yh||ym>yl)return;
        const double xl=fixed(U32(p[1]>>32)),dl=fixed(U32(p[1])),xh=fixed(U32(p[2]>>32)),dh=fixed(U32(p[2])),xm=fixed(U32(p[3]>>32)),dm=fixed(U32(p[3]));
        const bool sh=op&4,tx=op&2,zz=op&1;
        const U64* shade=p+4;const U64* textureCoeff=shade+(sh?8:0);const U64* zcoeff=textureCoeff+(tx?8:0);
        const auto bound=drawingBounds();const double originY=std::floor(yh);
        const auto inputs=textureInputs(tx);
#ifndef FRESH64_REFERENCE_RDP
        Plane shadePlane{},texturePlane{};
        if(sh)shadePlane.decode(shade);
        if(tx)texturePlane.decode(textureCoeff);
        const double z0=zz?fixed(U32(zcoeff[0]>>32)):0,zx=zz?fixed(U32(zcoeff[0])):0,
                     ze=zz?fixed(U32(zcoeff[1]>>32)):0;
#endif
        const auto shadeAt=[&](double x,double y,double dx,double dy){
            auto c=rgba(primitive);
            if(sh){
#ifdef FRESH64_REFERENCE_RDP
                const auto v=vectorCoeff(shade,dx,dy);
#else
                const auto v=shadePlane.at(dx,dy);
#endif
                for(unsigned k=0;k<4;++k)c[k]=clamp8(v[k]);
            }
            double s=0,t=0;
            if(tx){
#ifdef FRESH64_REFERENCE_RDP
                const auto v=vectorCoeff(textureCoeff,dx,dy);
#else
                const auto v=texturePlane.at(dx,dy);
#endif
                s=v[0]/32.0;t=v[1]/32.0;
                if((modes&(U64(1)<<51))&&std::abs(v[2])>0.00001){s=v[0]/v[2]*1024.0;t=v[1]/v[2]*1024.0;}}
            U32 z=primitiveDepth;
            if(zz){
#ifdef FRESH64_REFERENCE_RDP
                const double d=fixed(U32(zcoeff[0]>>32))+fixed(U32(zcoeff[0]))*dx+fixed(U32(zcoeff[1]>>32))*dy;
#else
                const double d=z0+zx*dx+ze*dy;
#endif
                z=U32(std::clamp(d*8.0,0.0,262143.0));
            }
            const auto output=cycle()==3?(color.size==2?rgba16(((std::int64_t(std::floor(y))*color.width+std::int64_t(std::floor(x)))&1)?fill&65535:fill>>16):rgba(fill)):fragment(c,inputs,(a>>16)&7,s,t);
            return std::make_pair(output,z);
        };
        for(int y=std::max(bound.top,int(std::ceil(yh-0.5)));y<std::min(bound.bottom,int(std::ceil(yl-0.5)));++y){
            const double fy=y+0.5;
            const double major=xh+dh*(fy-originY),minor=fy<ym?xm+dm*(fy-originY):xl+dl*(fy-ym);
            const double l=std::min(major,minor),r=std::max(major,minor);
            const int left=std::max(bound.left,int(std::floor(l))-1),right=std::min(bound.right,int(std::ceil(r))+1);
#ifndef FRESH64_REFERENCE_RDP
            std::array<double,4> coverageLeft{},coverageRight{};
            double innerLeft=left,innerRight=right;
            for(unsigned row=0;row<4;++row){
                const double qy=y+(row+0.5)/4.0;
                if(qy<yh||qy>=yl){innerRight=left;continue;}
                const double eh=xh+dh*(qy-originY),em=qy<ym?xm+dm*(qy-originY):xl+dl*(qy-ym);
                coverageLeft[row]=std::min(eh,em);coverageRight[row]=std::max(eh,em);
                innerLeft=std::max(innerLeft,coverageLeft[row]);
                innerRight=std::min(innerRight,coverageRight[row]);
            }
            if(spans){
                if(left<right)spans->row(left,y,right,false,left+0.5-major,fy-originY,1,major,
                                         coverageLeft.data(),coverageRight.data());
                continue;
            }
#endif
            for(int x=left;x<right;++x){
                unsigned coverage=0;
#ifndef FRESH64_REFERENCE_RDP
                // Pixels wholly inside every quarter-row have all eight samples.
                if(x>=innerLeft&&x+1<=innerRight)coverage=8;
                else
#endif
                // Four quarter-line rows, two staggered samples per row.
                // Reference sampling; not bit-exact RDP edge quantization.
                for(unsigned row=0;row<4;++row){
#ifdef FRESH64_REFERENCE_RDP
                    const double qy=y+(row+0.5)/4.0;
                    if(qy<yh||qy>=yl)continue;
                    const double eh=xh+dh*(qy-originY),em=qy<ym?xm+dm*(qy-originY):xl+dl*(qy-ym);
                    const double lower=std::min(eh,em),upper=std::max(eh,em);
#else
                    const double lower=coverageLeft[row],upper=coverageRight[row];
#endif
                    for(unsigned j=0;j<2;++j){const double qx=x+(j*0.5)+(row&1?0.375:0.125);
                        coverage+=qx>=lower&&qx<upper;}
                }
                if(!coverage)continue;
                const double dx=x+0.5-major,dy=fy-originY;
                const auto frag=shadeAt(x,y,dx,dy);
                pixel(ram,x,y,frag.first,zz||(modes&4),frag.second,cycle()==3,coverage);
            }
        }
        if(projecting()){
            const auto& e=expanded;
            const int top=std::max(0,int(std::ceil(e.screenY(yh)-0.5)));
            const int bottom=std::min(int(e.height),int(std::ceil(e.screenY(yl)-0.5)));
            for(int y=top;y<bottom;++y){
                const double fy=e.sourceY(y+0.5);
                const double major=xh+dh*(fy-originY),minor=fy<ym?xm+dm*(fy-originY):xl+dl*(fy-ym);
                const int left=std::max(0,int(std::floor(e.screenX(std::min(major,minor))))-1);
                const int right=std::min(int(e.width),int(std::ceil(e.screenX(std::max(major,minor))))+1);
                std::array<double,4> lower{},upper{};
                for(unsigned row=0;row<4;++row){
                    const double qy=e.sourceY(y+(row+0.5)/4.0);
                    if(qy<yh||qy>=yl)continue;
                    const double eh=xh+dh*(qy-originY),em=qy<ym?xm+dm*(qy-originY):xl+dl*(qy-ym);
                    lower[row]=std::min(eh,em);upper[row]=std::max(eh,em);
                }
                if(spans){
                    if(left<right)spans->row(left,y,right,true,e.sourceX(left+0.5)-major,fy-originY,
                                             1/e.projectionScale,major,lower.data(),upper.data());
                    continue;
                }
                for(int x=left;x<right;++x){
                    unsigned cv=0;
                    for(unsigned row=0;row<4;++row)for(unsigned j=0;j<2;++j){
                        const double qx=e.sourceX(x+j*0.5+(row&1?0.375:0.125));
                        cv+=qx>=lower[row]&&qx<upper[row];
                    }
                    if(!cv)continue;
                    const double fx=e.sourceX(x+0.5);
                    const auto frag=shadeAt(fx,fy,fx-major,fy-originY);
                    projectedPixel(x,y,frag.first,zz||(modes&4),frag.second,cycle()==3,cv);
                }
            }
        }
        ++triangles;
    }
private:
    // Some display lists restore full scissor and then blank both edges
    // immediately before FullSync. Keep the exact pixels already drawn
    // outside the narrower scissor, only on the presentation surface.
    struct EdgeMask {
        unsigned rows=0,phase=0;
        U32 base=0;
        Memory saved;
        ExpandedSurface::EdgeRestore gpuRestore;
    } mask;
    void trackEdges(unsigned op,U32 a,U32 b){
        auto& e=expanded;
        if(op==0x2d){
            mask.phase=0;mask.gpuRestore={};
            if(!expandedActive||!e.matches(color)||e.projected||e.width!=320||e.height!=240||
               e.sourceWidth!=320||e.sourceHeight!=240||color.size!=2||scissorField||
               !e.complete()||!e.dirty||e.onlyClear||e.sealed)return;
            if(scissor.left||scissor.right!=320||scissor.top<=0||scissor.top>16||
               scissor.bottom!=240-scissor.top||(a&0xffffff)||b!=((320u*4<<12)|240u*4))return;
            mask.rows=unsigned(scissor.top);mask.base=color.base;mask.phase=1;
            return;
        }
        if(!mask.phase)return;
        if(!expandedActive||!e.matches(color)||color.base!=mask.base||!e.complete()||
           !e.dirty||e.sealed||e.width!=320||e.height!=240){mask.phase=0;return;}
        const auto bytes=mask.rows*320*3;
        if(op==0x29&&mask.phase==3){
            if(mask.gpuRestore){mask.gpuRestore(e);mask.gpuRestore={};}
            else{
                e.ensureWorking();
                std::copy_n(mask.saved.begin(),bytes,e.rgb.begin());
                std::copy_n(mask.saved.begin()+bytes,bytes,e.rgb.end()-bytes);
            }
            mask.phase=0;return;
        }
        if(op==0x27||op==0x2f||op==0x37)return;
        if(op==0x36&&cycle()==3&&!(modes&0x30)&&!fill&&mask.phase<=2){
            const unsigned start=mask.phase==1?0:240-mask.rows;
            if(b==4*start&&(a&0xffffff)==((319u*4<<12)|4*(start+mask.rows-1))){
                if(mask.phase==1&&e.captureEdges)mask.gpuRestore=e.captureEdges(mask.rows);
                if(!mask.gpuRestore){
                    e.ensureWorking();
                    if(mask.phase==1)mask.saved.resize(bytes*2);
                    std::copy_n(e.rgb.begin()+start*320*3,bytes,mask.saved.begin()+(mask.phase-1)*bytes);
                }
                ++mask.phase;return;
            }
        }
        mask.phase=0;
    }
public:
    void execute(Memory& ram,unsigned op,const U64* p){
        const U32 a=U32(p[0]>>32),b=U32(p[0]);
#ifndef FRESH64_KEEP_EDGE_MASKS
        if(mask.phase||op==0x2d)trackEdges(op,a,b);
#endif
        if(op>=8&&op<=15){triangle(ram,op,p);return;}
        switch(op){
        case 0x00:case 0x26:case 0x27:case 0x28:break;
        case 0x29:++fullSyncs;break;
        case 0x24:case 0x25:case 0x36:rectangle(ram,op,p);break;
        case 0x2a:case 0x2b:case 0x2c:break; // key/convert registers preserved by Machine; not applied
        case 0x2d:scissor={int((a>>12)&4095)/4,int(a&4095)/4,int(((b>>12)&4095)+3)/4,int((b&4095)+3)/4};scissorField=(b>>24)&3;break;
        case 0x2e:primitiveDepth=(b>>16)*8;break;
        case 0x2f:modes=p[0]&0x00ffffffffffffffull;break;
        case 0x30:case 0x33:case 0x34:loadTexture(ram,op,a,b);break;
        case 0x32:tileSize(tiles[(b>>24)&7],a,b);break;
        case 0x35:setTile(a,b);break;
        case 0x37:fill=b;break;
        case 0x38:fog=b;break;
        case 0x39:blend=b;break;
        case 0x3a:primitive=b;primitiveLod=a&255;break;
        case 0x3b:environment=b;break;
        case 0x3c:combine=p[0]&0x00ffffffffffffffull;combineSet=true;break;
        case 0x3d:setImage(texture,a,b);break;
        case 0x3e:zBase=b&0xffffff;zSet=true;break;
        case 0x3f:setImage(color,a,b);break;
        default:throw std::runtime_error("Unsupported RDP command "+std::to_string(op));
        }
    }
};
}
