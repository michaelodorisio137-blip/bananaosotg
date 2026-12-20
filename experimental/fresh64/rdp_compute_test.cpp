// Headless regression: EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 ./rdp-compute-test
#include "rdp_compute.hpp"
using namespace fresh64::rdp;
static void require(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
static U64 pair32(U32 hi,U32 lo){return (U64(hi)<<32)|lo;}
static void compare(const Pipeline& cpu,const Pipeline& gpu,const Memory& a,const Memory& b){
    require(a==b,"Color or Z differs");
    const auto& l=cpu.expanded;const auto& r=gpu.expanded;
    require(l.rgb==r.rgb&&l.coverage==r.coverage&&l.depth==r.depth&&l.covered==r.covered&&l.fieldMask==r.fieldMask,"Expanded surface differs");
    for(unsigned i=cpu.color.base;i<cpu.color.base+cpu.color.width*128*2;i+=2)
        require(cpu.hidden.get(i)==gpu.hidden.get(i),"Hidden coverage differs");
}
static void testWorker(ComputeRdp& gl){
    gl.enableWorker();
    const auto initial=gl.metrics();
    for(unsigned pass=0;pass<3;++pass){
        Pipeline cpu,gpu;Memory a(1<<20,0xff),b;
        cpu.color={0,2,320,0x1000};cpu.zBase=0x80000;cpu.zSet=true;
        cpu.scissor={0,8,320,232};cpu.expanded.begin(cpu.color.base,320,240);
        cpu.primitive=pass==2?0xff0030ff:0x1090ffff;
        cpu.modes=0x34;cpu.primitiveDepth=1024;
        cpu.combineSet=true;cpu.combine=(U64(3)<<6)|3;
        for(int y=0;y<240;++y)for(int x=0;x<320;++x)
            cpu.expanded.draw(x,y,{24,24,24,255},false,false,0,false);
        if(pass==1)std::fill_n(a.begin()+cpu.zBase,320*240*2,0);
        gpu=cpu;b=a;
        const U64 rect[]={pair32(0x24100100,0),0};
        cpu.execute(a,0x24,rect);
        require(gl.submit(gpu,b,0x24,rect),"Worker draw rejected");
        const auto defer=[&](unsigned op,U64 cmd){
            cpu.execute(a,op,&cmd);
            require(gl.submit(gpu,b,op,&cmd),"Terminal fill not deferred");
        };
        defer(0x2d,pair32(0x2d000000,(1280u<<12)|960u));
        defer(0x27,pair32(0x27000000,0));
        defer(0x2f,pair32(0x2f300000,0));
        defer(0x37,pair32(0x37000000,0));
        defer(0x36,pair32(0x364fc01c,0));
        defer(0x36,pair32(0x364fc3bc,0x3a0));
        const auto end=pair32(0x29000000,0);
        cpu.execute(a,0x29,&end);cpu.expanded.seal(12);
        require(gl.queueFrame(gpu,b,12),"Frame not sent to worker");
        gpu.execute(b,0x29,&end);
        require(gl.pending()&&gl.inFlight()&&gl.touches(0x1000+239*640,2)&&
                gl.touches(0x80000,4)&&!gl.touches(0,4),"Worker hazard boundaries");
        require(gl.needsFrame(0x1000)&&gl.needsFrame(0x1000+640)&&!gl.needsFrame(0x80000),
                "VI must wait for exact and one-line aliases only");
        a[0]=b[0]=0xa5; // independent CPU write while GPU owns the targets
        gl.flush(gpu,b);
        require(gl.active()&&!gl.inFlight()&&!gl.pending(),"Worker failed to retire");
        compare(cpu,gpu,a,b);
        require(cpu.expanded.readyRgb==gpu.expanded.readyRgb&&cpu.expanded.readySerial==12&&
                gpu.expanded.readySerial==12&&cpu.rectangles==gpu.rectangles&&
                cpu.modes==gpu.modes&&cpu.scissor.top==gpu.scissor.top,"Worker FullSync state");
        require(gl.metrics().hits==initial.hits+(pass?1:0),"Shader packet identity mismatch");
    }
    require(gl.metrics().background==initial.background+3&&gl.metrics().avoided>initial.avoided,
            "Worker did not skip an identical transfer");
    std::cout<<"PASS: threaded targets, hidden bits, edge fills, independent writes, shader reuse with changed depth and invalidation\n";
}
int main(){
    using Kind=ComputeDevice::Renderer;
    require(ComputeDevice::classify("Mali-G52 (Panfrost)")==Kind::Board,"Mali GPU identification");
    require(ComputeDevice::classify("llvmpipe (LLVM)")==Kind::Software,"CPU GL identification");
    require(ComputeDevice::classify("Mali SwiftShader")==Kind::Software,"Software must take precedence");
    if(std::getenv("LIBGL_ALWAYS_SOFTWARE")&&std::string(std::getenv("LIBGL_ALWAYS_SOFTWARE"))=="1"){
        ComputeRdp hw;
        require(!hw.start("hardware")&&!hw.reason().empty()&&std::string(hw.label(0))=="CPU","Software claimed as hardware");
    }
    ComputeRdp gl;require(gl.start("gles"),"Need OpenGL ES 3.1");
    require(std::string(gl.label(0))=="CPU","Idle GL context counted as GPU work");
    Pipeline cpu,gpu;Memory a(1<<20,0xff),b=a;
    cpu.color={0,2,320,0x1000};cpu.scissor={3,2,315,240};cpu.zBase=0x80000;cpu.zSet=true;
    cpu.expanded.begin(cpu.color.base,320,240);
    gpu=cpu;
    auto draw=[&](unsigned op,const U64* command){
        cpu.execute(a,op,command);
        require(gl.submit(gpu,b,op,command),"Draw not submitted");
    };
    auto retire=[&](){
        const auto before=gl.batches();
        gl.flush(gpu,b);
        require(gl.active()&&gl.batches()==before+1,"Compute dispatch missing");
        require(std::string(gl.label(before))!="CPU"&&std::string(gl.label(gl.batches()))=="CPU","Batch activity indicator");
        compare(cpu,gpu,a,b);
    };
    const U64 rect[]={pair32(0x241000fc,0),pair32(0x00080010,0x02000300)};
    for(unsigned format:{0u,2u,3u,4u})for(unsigned size=0;size<4;++size){
        if((format==3&&size==3)||((format==2||format==4)&&size>=2))continue;
        for(unsigned filter=0;filter<4;++filter){
            const auto op=filter&1?0x24:0x25;
            for(auto* r:{&cpu,&gpu}){
                r->filter=Pipeline::Filter(filter);
                r->modes=(U64(1)<<45)|(filter==1?U64(1)<<46:0);
                auto& t=r->tiles[0];t.format=format;t.size=size;t.tmem=507;t.line=2;t.palette=3;
                t.maskS=4;t.maskT=3;t.cmT=1;t.sh=60;t.th=28;
                for(unsigned i=0;i<4096;++i)r->tmem[i]=Byte(i*71+format*31+size*11+filter*137);
                for(unsigned i=0;i<256;++i)r->tlut[i]=i*257;
                ++r->textureLoads;
            }
            const auto before=gl.metrics();
            draw(op,rect);
            retire();
            require(gl.metrics().readback-before.readback==64u*63*4,"Expected one word per no-depth pixel");
        }
    }
    // Two draws in one batch with a texture reload, changed alpha and Z.
    const auto beforeDepth=gl.metrics();
    for(unsigned i=0;i<2;++i){
        for(auto* r:{&cpu,&gpu}){
            r->modes=(U64(1)<<52)|0x34;
            r->primitiveDepth=18000-i*1000;
            r->tiles[1]=r->tiles[0];
            r->combineSet=true;
            r->combine=(U64(1)<<52)|(U64(3)<<47)|(U64(1)<<37)|(U64(3)<<32)|
                       (U64(7)<<28)|(U64(7)<<24)|(2<<6)|1;
            r->primitive=0x443333aau+i*0x11000000;
            r->tmem.fill(Byte(17+i));++r->textureLoads;
        }
        draw(0x24,rect);
    }
    retire();
    require(gl.metrics().readback-beforeDepth.readback==2u*64*63*8,"Expected color and depth words");
    // Shaded, textured perspective triangle with gradients, staggered edge
    // samples, clipped native pixels, a separate expanded pass and depth.
    U64 tri[22]={pair32(0x0f000180,0x00200020),pair32(140u<<16,0xffff0000),
                 pair32(0xfffc0000,0x00008000),pair32(140u<<16,0xffff0000)};
    tri[4]=0x00640050007800ffull;tri[5]=0x0001000000000000ull;tri[8]=0x00000001ffff0000ull;
    tri[12]=0x0000000004000000ull;tri[13]=0x0001000000000000ull;tri[16]=0x0000000100000000ull;
    tri[20]=pair32(1000u<<16,1u<<16);tri[21]=pair32(2u<<16,0);
    for(auto width:{320u,640u}){
        for(auto* r:{&cpu,&gpu}){
            r->color.width=width;r->scissor.right=int(width)-3;
            r->expanded.begin(r->color.base,width,width*3/4);
            r->modes=(U64(1)<<51)|0x30;r->combineSet=false;
        }
        draw(15,tri);retire();
        for(auto* r:{&cpu,&gpu})r->combineSet=true,r->combine=0x104;
        tri[20]=pair32(700u<<16,1u<<16);
        draw(15,tri);retire();
    }
    require(cpu.expanded.covered>500,"No covered samples");
    draw(15,tri);
    require(gl.touches(0x1000,4)&&gl.touches(0x80000,4)&&!gl.touches(0,4),"Dependency range");
    // This single texel ends before the pending native color target.
    // The old maximum-size LOADBLOCK envelope overlapped it anyway.
    gpu.texture={0,2,320,0x0ffe};
    U64 shortLoad=pair32(0x33000000,0);
    require(!gl.submit(gpu,b,0x33,&shortLoad)&&gl.pending(),"Unrelated one-texel LOADBLOCK flushed draws");
    gpu.texture={0,2,320,0x1000};
    U64 load=pair32(0x34000000,0x0000c004);
    require(!gl.submit(gpu,b,0x34,&load)&&!gl.pending(),"Framebuffer texture dependency");
    compare(cpu,gpu,a,b);
    // A 16.16 low bit puts t just above 33.5, but a single precision
    // interpolation can lose it. The opposite half of the filter has a
    // different third tap. CPU truncation must still produce 127, not 128.
    for(auto* r:{&cpu,&gpu}){
        r->color={0,3,320,0x1000};r->scissor={0,0,320,240};
        r->expanded.begin(r->color.base,320,240,false,3);
        r->modes=U64(1)<<51;r->combineSet=false;r->filter=Pipeline::Filter::ThreePoint;
        auto& t=r->tiles[0];t={};t.format=4;t.size=1;t.line=1;t.maskS=t.maskT=1;
        r->tmem.fill(128);r->tmem[1]=0;++r->textureLoads;
    }
    U64 diagonal[12]={pair32(0x0a000080,0x00000000),pair32(32u<<16,0xffff0000u),0,0,
                      (U64(520)<<48)|(U64(536)<<32)|(U64(16384)<<16),0,U64(1)<<32};
    draw(10,diagonal);retire();
    require(a[0x1000]==127,"Diagonal filter precision fixture");
    // Real RGBA values with the no-depth escape prefix must survive,
    // including when mixed with depth-enabled draws in the same batch.
    for(auto* r:{&cpu,&gpu}){
        r->modes=0;r->combineSet=false;
        r->color={0,3,1024,0x1000};r->scissor={0,0,1024,128};
        r->expanded.begin(r->color.base,1024,128,false,3);
    }
    U64 flat[4]={pair32(0x08000020,0),pair32(1024u<<16,0),0,pair32(1024u<<16,0)};
    for(unsigned k=0;k<16;++k){
        flat[0]=pair32(0x08000000u+(k+1)*4,(k*4)*65537u);
        for(auto* r:{&cpu,&gpu}){
            r->primitive=0x0d17eba0u+k;
            r->modes=(k&1)?0x24:0;
        }
        draw(8,flat);
    }
    retire();
    for(unsigned k=0;k<16;++k){
        U32 last=0;
        require(fresh64::rdp::load(b,0x1000+(k*1024+1023)*4,4,last)&&last==0x0d17eba0u+k,"Max width or reserved color collision");
    }
    // Fractional triangle edges affect both hidden coverage and blending.
    // Exercise no-depth native and separately projected rows.
    for(auto width:{320u,640u}){
        for(auto* r:{&cpu,&gpu}){
            r->modes=0x5045d8;r->color={0,2,width,0x1000};
            r->scissor={0,0,int(width),128};
            r->expanded.begin(r->color.base,width,width*3/4);
        }
        for(unsigned k=0;k<8;++k){
            flat[0]=pair32(0x08000181,0x00050005);
            flat[1]=pair32((154u<<16)+(k<<13),0xffff4000u);
            flat[2]=pair32((1u<<16)+(k<<13),0x6000u);
            for(auto* r:{&cpu,&gpu})r->primitive=0xa0c01137u+k;
            draw(8,flat);
        }
        retire();
    }
    // Ordinary clip changes and repeated target commands must share a
    // readback. Real attachment changes and edge-mask capture remain ordered.
    for(auto* r:{&cpu,&gpu}){
        r->modes=0;r->combineSet=false;r->color={0,2,320,0x1000};
        r->scissor={0,0,320,128};r->scissorField=0;
        r->expanded.begin(r->color.base,320,240);
    }
    const auto state=[&](unsigned op,U64 cmd){
        cpu.execute(a,op,&cmd);
        require(!gl.submit(gpu,b,op,&cmd),"State was consumed");
        gpu.execute(b,op,&cmd);
    };
    flat[0]=pair32(0x08000040,0);
    flat[1]=flat[3]=pair32(128u<<16,0);
    flat[2]=0;
    const auto glBefore=gl.batches();
    for(unsigned k=0;k<12;++k){
        for(auto* r:{&cpu,&gpu})r->primitive=0x406080ffu+k*0x08040000u;
        draw(8,flat);
        state(0x3f,pair32(0x3f10013f,0x1000));
        state(0x3e,pair32(0x3e000000,0x80000));
        state(0x2d,pair32(0x2d000000,(((k&1)?1280u:320u)<<12)|((128u+k)*4)|((k%3?0u:2u+(k&1))<<24)));
        require(gl.pending()&&gl.batches()==glBefore,"Redundant target state forced a readback");
    }
    require(gl.touches(0x1000+137*320*2,4)&&gl.touches(0x80000+137*320*2,4),
            "Widened scissor must extend pending memory hazards");
    retire();
    require(gl.batches()==glBefore+1,"Mixed scissor draws did not share a single readback");
    const U64 rs=pair32(0x2d000004,(1280u<<12)|956u);
    state(0x2d,rs);
    draw(8,flat);
    state(0x2d,pair32(0x2d000000,(1280u<<12)|960u));
    require(!gl.pending()&&gl.batches()==glBefore+2,"Edge-mask scissor transition did not retire");
    compare(cpu,gpu,a,b);
    draw(8,flat);
    state(0x3e,pair32(0x3e000000,0x90000));
    require(!gl.pending()&&gl.batches()==glBefore+3,"Real depth target change failed to retire");
    compare(cpu,gpu,a,b);
    draw(8,flat);
    state(0x3f,pair32(0x3f10013f,0x30000));
    require(!gl.pending()&&gl.batches()==glBefore+4,"Real color target change failed to retire");
    compare(cpu,gpu,a,b);
    std::cout<<"PASS: 12 draws with redundant target state share one GPU readback\n";
    const auto totals=gl.metrics();
    require(totals.upload>0&&totals.readback>0&&totals.dispatchMs>=0&&totals.resolveMs>=0,"Batch accounting");
    testWorker(gl);
    gl.report();
    std::cout<<"PASS: OpenGL ES RDP compute matches CPU textures, triangles, hidden coverage, color, expanded pixels and depth\n";
}
