#include "rdp_reference.hpp"
#include "presentation_latch.hpp"
#include <cassert>
#include <iostream>
using namespace fresh64::rdp;
static U64 packet(unsigned op,U32 a=0,U32 b=0){return (U64((op<<24)|a)<<32)|b;}
static U64 rect(unsigned op,unsigned l,unsigned t,unsigned r,unsigned b){return packet(op,(r*4<<12)|b*4,(l*4<<12)|t*4);}
static U32 fx(int x){return U32(std::int64_t(x)*65536);}
static U64 pair(U32 a,U32 b){return (U64(a)<<32)|b;}
static void send(Pipeline& p,Memory& ram,U64 w){p.execute(ram,unsigned(w>>56)&63,&w);}
static Color at(const ExpandedSurface& e,unsigned x,unsigned y){
    auto i=3*(y*e.width+x);return {e.rgb[i],e.rgb[i+1],e.rgb[i+2],255};
}
static void testTextureMemory(){
    Memory ram(8u<<20);
    Pipeline p;
    // One qword per row. Legal DXT and already-swapped zero-DXT sources
    // must produce identical data when sampled from an odd line.
    send(p,ram,packet(0x3d,(2u<<19)|3,0));
    send(p,ram,packet(0x35,(2u<<19)|(1u<<9),0));
    send(p,ram,packet(0x32,0,(12u<<12)|4));
    for(unsigned n=0;n<8;++n)assert(store(ram,n*2,2,(n<<11)|1));
    send(p,ram,packet(0x33,0,(7u<<24)|(7u<<12)|2048));
    assert(p.tmem[8]==48&&p.tmem[12]==32);
    for(int n=0;n<8;++n)assert(p.sample(0,n%4,n/4)==rgba16((n<<11)|1));
    std::swap_ranges(ram.begin()+8,ram.begin()+12,ram.begin()+12);
    send(p,ram,packet(0x33,0,(7u<<24)|(7u<<12)));
    for(int n=0;n<8;++n)assert(p.sample(0,n%4,n/4)==rgba16((n<<11)|1));
    send(p,ram,packet(0x3d,(3u<<19)|3,0));
    send(p,ram,packet(0x35,(3u<<19)|(1u<<9),0));
    for(unsigned n=0;n<8;++n)assert(store(ram,n*4,4,0x11223344+n*0x01000100));
    send(p,ram,packet(0x34,0,(12u<<12)|4));
    assert(p.tmem[0]==0x11&&p.tmem[2048]==0x33&&p.tmem[12]==0x15&&p.tmem[2060]==0x37);
    for(int n=0;n<8;++n)assert(p.sample(0,n%4,n/4)==rgba(0x11223344+n*0x01000100));
    send(p,ram,packet(0x35,(1u<<19)|(1u<<9),0));
    p.tmem[0]=31;p.tlut[31]=0xf801;
    assert((p.sample(0,0,0)==Color{31,31,31,31}));
    p.modes=U64(1)<<47;
    assert(p.sample(0,0,0)==rgba16(0xf801));
}
static void testBackgroundAndMasks(){
    Memory ram(8u<<20,0x55);Pipeline p;
    p.color={0,2,292,0};p.scissor={2,0,290,216};
    p.expanded.begin(0,292,213);
    p.modes=U64(3)<<52;p.fill=0x003f003f;
    send(p,ram,rect(0x36,2,0,288,216));
    assert(!p.expanded.complete()); // one pixel short of the scissor
    send(p,ram,rect(0x36,2,0,289,216));
    assert(p.expanded.complete()&&p.expanded.offsetX==14&&p.expanded.offsetY==13);
    assert(at(p.expanded,0,0)==rgba16(0x003f)&&at(p.expanded,319,239)==rgba16(0x003f));
    assert(ram[0]==0x55&&ram[4]==0&&ram[5]==0x3f&&ram[580]==0x55);
    const Color red{255,0,0,255};
    p.modes=0x0f5a4240;
    p.pixel(ram,2,0,red,false,0); // memory-only blender
    assert(ram[4]==0&&at(p.expanded,16,13)==rgba16(0x003f));
    p.modes=0x3000;
    p.pixel(ram,2,0,{255,255,0,0},false,0);
    assert(ram[4]==0&&at(p.expanded,16,13)==rgba16(0x003f));
    p.pixel(ram,2,0,{255,0,0,128},false,0);
    assert(ram[4]==0xf8&&ram[5]==0&&p.hidden.get(4)==3);
    p.modes=(U64(2)<<52)|1;
    p.pixel(ram,2,0,{0,255,0,0},false,0);
    assert(at(p.expanded,16,13)==red);
    p.expanded.begin(0,440,330);p.color.width=440;
    p.modes=0x3000;
    p.projectedPixel(42,42,{255,255,255,0},false,0,false);
    assert(p.expanded.covered==0);
    p.color={4,1,64,0x400000};p.scissor={0,0,64,64};
    p.modes=U64(3)<<52;p.fill=0x12345679;
    send(p,ram,rect(0x36,0,0,3,0));
    U32 v;assert(load(ram,p.color.base,4,v)&&v==p.fill);
    p.modes=0;p.pixel(ram,1,0,{129,9,7,255},false,0);
    assert(ram[p.color.base+1]==129&&p.hidden.get(p.color.base)==3);
    assert(p.expanded.covered==0);
}
static void testClearRows(){
    constexpr U32 base=0x400000;
    Memory ram(8u<<20,0x55);Pipeline p;
    p.color={0,2,320,base};p.scissor={0,0,320,240};
    p.expanded.begin(base,320,240);p.modes=U64(3)<<52;
    constexpr auto bytes=320u*240u*2u;
    for(unsigned cycle=0;cycle<3;++cycle){
        p.fill=cycle==0?0xf801f801:cycle==1?0x00000000:0x003f003f;
        send(p,ram,rect(0x36,0,0,319,239));
        p.expanded.seal(cycle+1);
        const auto& e=p.expanded;
        assert(e.complete()&&e.sealed&&e.readySerial==cycle+1&&e.fieldMask==3);
        assert(e.readyClearOnly==(cycle==1)&&e.readyBlack==(cycle==1)&&e.readyRgb==e.rgb);
        for(unsigned offset=0;offset<bytes;offset+=2){
            const auto i=base+offset;
            assert(ram[i]==Byte(p.fill>>8)&&ram[i+1]==Byte(p.fill));
            assert(p.hidden.get(i)==((p.fill&1)?3u:0u));
            const auto index=offset/2;
            assert(e.coverage[index]&&e.depth[index]==0xffffffffu);
            const auto c=rgba16(p.fill);
            for(unsigned k=0;k<3;++k)assert(e.rgb[index*3+k]==c[k]);
        }
        assert(ram[base-1]==0x55&&ram[base+bytes]==0x55&&p.hidden.get(base+bytes)==0);
        p.expanded.markPresented(cycle+1);
    }
    p.scissor={1,0,320,240};p.fill=0xf80107c1;
    send(p,ram,rect(0x36,0,0,319,239));
    assert(ram[base]==0&&ram[base+1]==0x3f&&ram[base+2]==7&&ram[base+3]==0xc1);
    assert(at(p.expanded,0,0)==rgba16(0xf801)&&at(p.expanded,1,0)==rgba16(0x07c1));
}
static void textureCorpus(){
    // Test exact eighth-texel fractions on both sides of TMEM wrap.
    Pipeline p;
    for(unsigned i=0;i<p.tmem.size();++i)p.tmem[i]=Byte((i*101)^(i>>3));
    uint64_t hash=14695981039346656037ull;
    for(unsigned shift:{0u,2u,13u})for(unsigned cm=0;cm<4;++cm){
        auto& tile=p.tiles[0];tile.format=0;tile.size=2;tile.line=4;tile.tmem=503;
        tile.sl=3;tile.tl=6;tile.sh=63;tile.th=62;
        tile.cmS=cm;tile.cmT=cm^1;tile.shiftS=shift;tile.maskS=4;tile.maskT=3;
        for(auto f:{Pipeline::Filter::Point,Pipeline::Filter::Bilinear,Pipeline::Filter::ThreePoint}){
            p.filter=f;
            for(int y=-18;y<80;++y)for(int x=-20;x<120;++x){
                const auto c=p.sample(0,x/8.0,y/8.0);
                hash=(hash^encode32(c))*1099511628211ull;
            }
        }
    }
    assert(hash==0x1c9e098aa32e8b19ull);
}
static void edgeMasks(){
    constexpr U32 base=0x40000;
    for(unsigned mode=0;mode<7;++mode){
        Memory ram(1<<20,0x55);Pipeline p;
        p.color={0,2,320,base};p.scissor={0,0,320,240};p.expanded.begin(base,320,240);
        p.modes=U64(3)<<52;p.fill=0xf801f801;
        // One frame has no underlying pixels at the edges. Never invent them.
        send(p,ram,mode==3?rect(0x36,0,8,319,231):rect(0x36,0,0,319,239));
        assert(p.expanded.covered==(mode==3?320u*224u:320u*240u));
        if(mode!=4)send(p,ram,packet(0x2d,8*4,(320*4<<12)|232*4));
        send(p,ram,packet(0x2d,0,(320*4<<12)|240*4));
        send(p,ram,packet(0x37,0,mode==5?0x003f003fu:0));
        send(p,ram,rect(0x36,0,0,319,7));
        if(mode!=1)send(p,ram,rect(0x36,0,mode==2?233:232,319,239));
        if(mode==6)send(p,ram,rect(0x36,4,100,6,102));
        send(p,ram,packet(0x29));
        p.expanded.seal();
        assert(p.expanded.complete());
        assert(p.expanded.readyRgb==p.expanded.rgb);
        U32 word=0;
        assert(load(ram,base,2,word)&&word==(mode==5?0x003fu:0u));
        assert(p.hidden.get(base)==(mode==5?3u:0u));
        assert(load(ram,base+320*239*2,2,word)&&word==(mode==1?0xf801u:mode==5?0x003fu:0u));
        assert(load(ram,base+320*8*2,2,word)&&word==0xf801);
        const auto red=rgba16(0xf801);
        assert((at(p.expanded,0,0)==red)==(mode==0));
        assert((at(p.expanded,319,239)==red)==(mode==0||mode==1));
        assert(at(p.expanded,30,80)==red);
    }
    std::cout<<"PASS: matched terminal masks expose existing pixels only, guest color and hidden bits preserved\n";
}
int main(){
    edgeMasks();
    textureCorpus();
    testClearRows();
    testTextureMemory();testBackgroundAndMasks();
    static_assert(commandWords(8)==4&&commandWords(9)==6&&commandWords(10)==12&&commandWords(11)==14);
    static_assert(commandWords(12)==12&&commandWords(13)==14&&commandWords(14)==20&&commandWords(15)==22);
    static_assert(commandWords(0x24)==2&&commandWords(0x25)==2);
    Pipeline p;Memory ram(8u<<20,0x5a);
    constexpr U32 tex=0x400000,color=0x500000;
    // 2x2 texture, red/green/blue/white, with real texels in Expansion Pak.
    assert(store(ram,tex,2,0xf801));assert(store(ram,tex+2,2,0x07c1));
    assert(store(ram,tex+4,2,0x003f));assert(store(ram,tex+6,2,0xffff));
    send(p,ram,packet(0x3d,(2u<<19)|1,tex));
    send(p,ram,packet(0x35,(2u<<19)|(1<<9),(1<<14)|(1<<4)));
    send(p,ram,packet(0x34,0,(4u<<12)|4));
    send(p,ram,packet(0x32,0,(4u<<12)|4));
    p.filter=Pipeline::Filter::ThreePoint;
    assert((p.sample(0,0.25,0.25)==Color{127,63,63,255}));
    assert((p.sample(0,0.75,0.75)==Color{127,191,191,255}));
    p.filter=Pipeline::Filter::Bilinear;
    assert((p.sample(0,0.25,0.25)==Color{159,63,63,255}));
    p.filter=Pipeline::Filter::Point;
    assert((p.sample(0,0.75,0.75)==Color{255,0,0,255}));
    p.filter=Pipeline::Filter::Guest;
    send(p,ram,packet(0x3f,(2u<<19)|319,color));
    send(p,ram,packet(0x2d,(32*4<<12)|8*4,(288*4<<12)|232*4));
    p.expanded.begin(color,320,240);
    send(p,ram,packet(0x2f,2<<20,0)); // Copy mode: positive texture rectangle.
    U64 r[2]={rect(0x24,0,0,319,239),pair(0,(4096u<<16)|1024u)};
    p.execute(ram,0x24,r);
    assert(p.expanded.complete());
    assert((at(p.expanded,0,0)==Color{255,0,0,255}));
    assert((at(p.expanded,319,239)==Color{255,255,255,255}));
    assert((at(p.expanded,0,239)==Color{0,0,255,255}));
    // Outside native guest scissor was genuinely drawn only on the shadow.
    U32 v=0;assert(load(ram,color,2,v)&&v==0x5a5a);
    assert(load(ram,color+2*(10*320+32),2,v)&&v==0xf801);
    // Draw an original shaded triangle spanning the native left clip.
    send(p,ram,packet(0x2f,0,0));
    send(p,ram,packet(0x3c,0,(4<<6)|4)); // combiner output = shade
    U64 tr[12]={};
    tr[0]=packet(0x0c,60*4,(10*4<<16)|10*4);
    tr[1]=pair(fx(50),fx(-1));tr[2]=pair(fx(-10),0);tr[3]=pair(fx(50),fx(-1));
    tr[4]=(U64(255)<<32)|(U64(255)<<16)|255; // green/blue/alpha = 255, red 0
    p.execute(ram,0x0c,tr);
    assert((at(p.expanded,1,20)==Color{0,255,255,255})); // outside native scissor
    assert((at(p.expanded,33,12)==Color{0,255,255,255}));
    assert(load(ram,color+2*(20*320+1),2,v)&&v==0x5a5a);
    assert(load(ram,color+2*(12*320+33),2,v)&&v==0x07ff);
    assert(p.hidden.get(color+2*(12*320+33))==3);
    // Exact progressive 2x; incomplete next frame may not replace the latch.
    p.expanded.seal(1);
    fresh64::presentation::Latch lcd;
    assert(lcd.submit(p.expanded.rgb,320,240,p.expanded.complete()&&p.expanded.sealed));
    const auto old=*lcd.current();p.expanded.markPresented(1);p.execute(ram,0x0c,tr);p.expanded.seal(2);
    assert(!p.expanded.complete()&&!lcd.submit(p.expanded.rgb,320,240,p.expanded.complete()));
    assert(*lcd.current()==old&&p.expanded.readySerial==1&&!p.expanded.readyRgb.empty());
    // Center an originally narrower guest target without stretching, and
    // prove that negative original coordinates reach the exposed left/top.
    ExpandedSurface narrower;narrower.begin(color,256,224);
    narrower.draw(-32,-8,{17,42,99,255},false,false,0,false);
    assert((at(narrower,0,0)==Color{17,42,99,255}));
    assert(narrower.offsetX==32&&narrower.offsetY==8&&!narrower.complete());
    // Two actual complementary 480i field draws assemble without fabricated rows.
    ExpandedSurface fields;fields.begin(color,640,480,true);
    for(int y=0;y<480;y+=2)for(int x=0;x<640;++x)fields.draw(x,y,{255,0,0,255},false,false,0,false,2);
    fields.seal(3);assert(!fields.complete());
    for(int y=1;y<480;y+=2)for(int x=0;x<640;++x)fields.draw(x,y,{0,255,0,255},false,false,0,false,3);
    fields.seal(4);assert(fields.complete()&&fields.sealed);
    assert((at(fields,639,478)==Color{255,0,0,255})&&(at(fields,639,479)==Color{0,255,0,255}));
    assert(lcd.submit(fields.rgb,640,480,true)&&*lcd.current()==fields.rgb);
    // Two display lists complete one progressive scene before VI presentation.
    ExpandedSurface multipass;multipass.begin(color,320,240);
    for(int y=0;y<120;++y)for(int x=0;x<320;++x)multipass.draw(x,y,{255,0,0,255},false,false,0,false);
    multipass.seal(7);assert(!multipass.complete());
    for(int y=120;y<240;++y)for(int x=0;x<320;++x)multipass.draw(x,y,{0,255,0,255},false,false,0,false);
    multipass.seal(8);assert(multipass.complete()&&!multipass.readyClearOnly);
    assert((at(multipass,0,0)==Color{255,0,0,255})&&(at(multipass,319,239)==Color{0,255,0,255}));
    multipass.markPresented(8);multipass.draw(0,0,{0,0,255,255},false,false,0,false);
    assert(!multipass.complete());
    // Full black RDP clear followed by a tiny real draw must not discard other
    // coverage before the VI can accept the complete scene.
    ExpandedSurface clearThenDraw;clearThenDraw.begin(color,320,240);
    for(int y=0;y<240;++y)for(int x=0;x<320;++x)clearThenDraw.draw(x,y,{0,0,0,255},false,false,0,false,0,true,true);
    clearThenDraw.seal(9);assert(clearThenDraw.readyClearOnly);
    clearThenDraw.draw(100,100,{255,0,0,255},false,false,0,false);
    clearThenDraw.seal(10);assert(clearThenDraw.complete()&&!clearThenDraw.readyClearOnly);
    // Bare clears and black guest-authored primitives are distinguished.
    ExpandedSurface cleared;cleared.begin(color,320,240);
    for(int y=0;y<240;++y)for(int x=0;x<320;++x)cleared.draw(x,y,{0,0,0,255},false,false,0,false,0,true,true);
    cleared.seal(5);assert(cleared.complete()&&cleared.readyClearOnly);
    for(int y=0;y<240;++y)for(int x=0;x<320;++x)cleared.draw(x,y,{0,0,0,255},false,false,0,false,0,true,false);
    cleared.seal(6);assert(cleared.complete()&&!cleared.readyClearOnly);
    // 440x330 progressive source (real wider-mode layout) is rerasterized
    // uniformly into 320x240, never resized from the native framebuffer.
    Pipeline wide;Memory wideRam(8u<<20,0x5a);
    send(wide,wideRam,packet(0x3f,(2u<<19)|439,color));
    send(wide,wideRam,packet(0x2d,(44*4<<12)|33*4,(396*4<<12)|297*4));
    wide.expanded.begin(color,440,330);
    assert(wide.expanded.projected&&wide.expanded.width==320&&wide.expanded.height==240);
    assert(wide.expanded.screenX(110)==80&&wide.expanded.screenY(110)==80);
    send(wide,wideRam,packet(0x2f,3<<20,0));send(wide,wideRam,packet(0x37,0,0x003f003f));
    send(wide,wideRam,rect(0x36,0,0,439,329));
    assert(wide.expanded.complete()&&(at(wide.expanded,319,239)==Color{0,0,255,255}));
    assert(load(wideRam,color,2,v)&&v==0x5a5a);
    assert(load(wideRam,color+2*(44*440+55),2,v)&&v==0x003f);
    // Original cyan triangle spans left native scissor; read actual primitive
    // at projected coordinate not a scaled crop of the native framebuffer.
    send(wide,wideRam,packet(0x2f,0,0));send(wide,wideRam,packet(0x3c,0,(4<<6)|4));
    U64 big[12]={};big[0]=packet(0x0c,132*4,(44*4<<16)|44*4);
    big[1]=pair(fx(110),fx(-1));big[2]=pair(fx(-11),0);big[3]=pair(fx(110),fx(-1));
    big[4]=(U64(255)<<32)|(U64(255)<<16)|255;
    wide.execute(wideRam,0x0c,big);
    assert((at(wide.expanded,10,40)==Color{0,255,255,255}));
    assert(load(wideRam,color+2*(55*440+14),2,v)&&v==0x5a5a);
    // Textured rect re-evaluates the texture coordinates on the projected
    // lattice; a 110x110 source rectangle maps to an 80x80 square.
    assert(store(wideRam,tex,2,0xf801));assert(store(wideRam,tex+2,2,0x07c1));
    assert(store(wideRam,tex+4,2,0x003f));assert(store(wideRam,tex+6,2,0xffff));
    send(wide,wideRam,packet(0x3d,(2u<<19)|1,tex));
    send(wide,wideRam,packet(0x35,(2u<<19)|(1<<9),0));
    send(wide,wideRam,packet(0x34,0,(4u<<12)|4));send(wide,wideRam,packet(0x32,0,(4u<<12)|4));
    send(wide,wideRam,packet(0x2f,2<<20,0));
    U64 scaledRect[2]={rect(0x24,220,110,329,219),pair(0,(1024u<<16)|256u)};
    wide.execute(wideRam,0x24,scaledRect);
    assert((at(wide.expanded,160,80)==Color{255,0,0,255}));
    assert((at(wide.expanded,239,159)==Color{255,255,255,255}));
    assert((at(wide.expanded,240,160)==Color{0,0,255,255}));
    std::cout<<"PASS: independently projected 440x330 2D/3D primitives, native memory unchanged outside scissor\n";
    std::cout<<"PASS: actual 2D textured and 3D shaded primitives expose clipped pixels; original RDRAM scissor retained; 480-field pairing and latch\n";
}
