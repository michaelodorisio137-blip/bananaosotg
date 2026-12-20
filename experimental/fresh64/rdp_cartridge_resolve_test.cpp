#include "rdp_compute.hpp"
#include <iostream>
using namespace fresh64::rdp;
static void require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
static void test(unsigned format,bool threaded,bool persistent=true){
    unsetenv("MICHAEL64_CART_DEFERRED");
    unsetenv("MICHAEL64_CART_NATIVE");
    setenv("MICHAEL64_CART_RESIDENT","1",1);
    setenv("MICHAEL64_CART_PERSISTENT",persistent?"1":"0",1);
    ComputeRdp gl;require(gl.start("gles"),"Need GLES");
    if(threaded)gl.enableWorker();
    Pipeline cpu,gpu;Memory a(2<<20,0xff),b;
    cpu.color={0,format,320,0x1000};cpu.zBase=0x90000;cpu.zSet=true;
    cpu.scissor={0,0,320,240};cpu.expanded.begin(cpu.color.base,320,240,false,format);
    // An open, complete, black clear with full field metadata.
    for(int y=0;y<240;++y)for(int x=0;x<320;++x)
        cpu.expanded.draw(x,y,{0,0,0,255},false,false,0,false,0,format==2,true);
    if(threaded){cpu.expanded.seal(7);cpu.expanded.markPresented(7);}
    gpu=cpu;b=a;
    const U64 rect[]={U64(0x244fc3bc)<<32,0};
    const auto run=[&](unsigned serial,unsigned bias=0){
    for(unsigned i=0;i<6;++i){
        for(auto* r:{&cpu,&gpu}){
            r->primitive=0x305070ffu+i*0x03020100u+bias*0x20000000u;
            r->primitiveDepth=18000-i*300;
            r->modes=0x34;
            r->combineSet=true;r->combine=(U64(3)<<6)|3;
        }
        cpu.execute(a,0x24,rect);
        require(gl.submit(gpu,b,0x24,rect),"Cartridge batch not submitted");
    }
    if(threaded)require(gl.queueFrame(gpu,b,serial),"Could not queue cartridge resolve");
    gl.flush(gpu,b);
    if(threaded)cpu.expanded.seal(serial);
    require(gl.cartridgeGpuBatches()==serial,"Dual-plane GPU resolve did not execute");
    require(a==b,"Native color or depth mismatch");
    const auto& l=cpu.expanded;const auto& r=gpu.expanded;
    require(l.rgb==r.rgb&&l.coverage==r.coverage&&l.depth==r.depth&&l.covered==r.covered&&
            l.onlyClear==r.onlyClear&&l.fieldMask==r.fieldMask&&l.readyRgb==r.readyRgb,"Expanded lifecycle mismatch");
    if(format==2)for(unsigned i=cpu.color.base;i<cpu.color.base+320*240*2;i+=2)
        require(cpu.hidden.get(i)==gpu.hidden.get(i),"Hidden coverage mismatch");
    require(gl.metrics().readback==0,"Fragment buffer read back");
    };
    run(1);
    const auto initial=gl.cartridgeMetrics();
    if(persistent){
        run(2);
        const auto repeated=gl.cartridgeMetrics();
        require(repeated.reused>=initial.reused+2&&repeated.shadeReuse>initial.shadeReuse,
                "Unmodified plane or shader re-uploaded");
        require(repeated.uploads==initial.uploads&&repeated.downloads-initial.downloads==24,
                "Identical frame transferred unchanged tiles");
        // Alter guest bytes and expanded state outside the rectangle. The
        // exact mirror must detect external changes and patch both caches.
        const unsigned i=320*240-1,at=cpu.color.base+i*(format==2?2:4);
        store(a,at,format==2?2:4,0x1234u);store(b,at,format==2?2:4,0x1234u);
        store(a,cpu.zBase+i*2,2,1);store(b,gpu.zBase+i*2,2,1);
        if(format==2){cpu.hidden.set(at,1);gpu.hidden.set(at,1);}
        for(auto* r:{&cpu,&gpu})r->expanded.drawLogical(319,239,{12,34,56,255},false,true,3,false,0,format==2);
        run(3);
        const auto patched=gl.cartridgeMetrics();
        require(patched.patchTiles>=repeated.patchTiles+2,"External tile edits not uploaded");
        if(threaded){
            // The already-presented latch starts a new shadow frame. RGB
            // is retained but coverage and full depth must reset on GPU.
            // The rectangle leaves the right/bottom edge uncovered. Fill
            // those pixels with their existing RGB before presenting the
            // complete frame, without changing the cached color values.
            for(auto* r:{&cpu,&gpu}){
                auto& e=r->expanded;
                for(unsigned i=0;i<e.coverage.size();++i)if(!e.coverage[i])
                    e.drawLogical(int(i%320),int(i/320),
                                  {e.rgb[3*i],e.rgb[3*i+1],e.rgb[3*i+2],255},false,false,0,false);
                e.seal(3);require(e.complete(),"Frame not complete");
                e.markPresented(3);
            }
            run(4);
            require(gl.cartridgeMetrics().resets>patched.resets,"Shadow frame reset required CPU import");
        }
        const unsigned serial=threaded?5:4;
        run(serial,1);
        const auto changed=gl.cartridgeMetrics();
        run(serial+1,2);
        require(gl.cartridgeMetrics().denseReads>changed.denseReads,"Dense plane did not bypass compaction");
        const auto beforeFill=gl.cartridgeMetrics();
        // Simulated full native depth clear: colors and hidden bits are
        // intentionally left heterogeneous, so a uniform whole-plane
        // upload cannot substitute for the selective GPU field fill.
        for(unsigned i=0;i<320*240;++i){
            store(a,cpu.zBase+2*i,2,60000);store(b,gpu.zBase+2*i,2,60000);
        }
        run(serial+2,2);
        require(gl.cartridgeMetrics().fieldFills>beforeFill.fieldFills,"Uniform Z field was not filled on GPU");
        const auto beforeReuse=gl.cartridgeMetrics();
        run(serial+3,1);
        require(gl.cartridgeMetrics().shadeReuse>beforeReuse.shadeReuse,"Alternating exact shade packet not cached on GPU");
    }
    gl.report();
}
static void deferredTest(unsigned format,bool threaded){
    setenv("MICHAEL64_CART_RESIDENT","1",1);
    setenv("MICHAEL64_CART_PERSISTENT","1",1);
    setenv("MICHAEL64_CART_DEFERRED","1",1);
    setenv("MICHAEL64_CART_MIN_FRAGMENTS","4096",1);
    ComputeRdp gl;require(gl.start("gles"),"Need deferred GLES");
    if(threaded)gl.enableWorker();
    Pipeline cpu,gpu;Memory a(2<<20,0xff),b=a;
    cpu.color={0,format,320,0x1000};cpu.zBase=0x90000;cpu.zSet=true;
    cpu.scissor={0,0,320,240};cpu.expanded.begin(cpu.color.base,320,240,false,format);
    const U64 rect[]={U64(0x244fc3bc)<<32,0};
    auto& l=cpu.expanded;auto& r=gpu.expanded;
    // Make the edge pixels complete without altering native memory.
    for(int y=0;y<240;++y)for(int x=0;x<320;++x)
        l.drawLogical(x,y,{0,0,0,255},false,false,0,false,0,format==2,true);
    gpu=cpu;
    auto run=[&](U32 color,unsigned serial,bool seal){
        for(auto* p:{&cpu,&gpu}){
            p->primitive=color;p->primitiveDepth=18000;p->modes=0x34;
            p->combineSet=true;p->combine=(U64(3)<<6)|3;
        }
        cpu.execute(a,0x24,rect);
        require(gl.submit(gpu,b,0x24,rect),"Deferred draw not submitted");
        if(threaded&&seal)require(gl.queueFrame(gpu,b,serial),"Deferred queue");
        gl.flush(gpu,b);
        if(seal){l.seal(serial);if(!threaded)r.seal(serial);}
        require(a==b&&r.workingRead&&l.covered==r.covered&&l.sealed==r.sealed&&
                l.fieldMask==r.fieldMask&&l.dirty==r.dirty&&l.onlyClear==r.onlyClear&&
                l.readySerial==r.readySerial&&l.readyBlack==r.readyBlack,"Deferred metadata mismatch");
    };
    run(0x305070ff,1,true);
    require(r.readyRead&&r.readyRgb.empty(),"Snapshot was mapped before VI");
    run(0x702030ff,2,false);
    require(gl.cartridgeMetrics().metadataReads==2&&gl.cartridgeMetrics().workingReads==0&&
            gl.cartridgeMetrics().readyReads==0,"Working plane was eagerly mapped");
    r.ensureReady();require(r.readyRgb==l.readyRgb,"Immutable snapshot altered by a later list");
    r.seal(2);l.seal(2);r.ensureReady();
    require(r.readyRgb==l.readyRgb,"Second snapshot mismatch");
    r.markPresented(2);l.markPresented(2);
    run(0x405060ff,3,true);
    require(gl.cartridgeMetrics().metadataReads==3&&gl.cartridgeMetrics().workingReads==0,
            "Consumed frame reset mapped the working plane");
    if(format==2){
        for(auto* p:{&cpu,&gpu}){p->modes=U64(3)<<52;p->fill=0x003f003fu;}
        const U64 clear[]={U64(0x364fc3bc)<<32};
        cpu.execute(a,0x36,clear);gpu.execute(b,0x36,clear);
        require(gl.cartridgeMetrics().gpuClears==1&&gl.cartridgeMetrics().workingReads==0&&
                r.covered==l.covered&&r.dirty==l.dirty&&r.onlyClear==l.onlyClear,"Raw fill left GPU ownership");
        l.seal(4);r.seal(4);r.ensureReady();
        require(r.readyRgb==l.readyRgb,"Raw GPU fill differs");
    }
    // Force software fallback and compare every pixel, depth and coverage.
    for(auto* p:{&cpu,&gpu})p->expanded.drawLogical(319,239,{12,34,56,255},false,true,3,false,0,format==2);
    require(gl.cartridgeMetrics().workingReads==1&&!r.workingRead,"Software dependency did not retire GPU owner");
    require(l.rgb==r.rgb&&l.coverage==r.coverage&&l.depth==r.depth&&l.covered==r.covered&&
            l.fieldMask==r.fieldMask&&l.onlyClear==r.onlyClear,"Deferred working state mismatch");
    if(format==2)for(unsigned i=cpu.color.base;i<cpu.color.base+320*240*2;i+=2)
        require(cpu.hidden.get(i)==gpu.hidden.get(i),"Deferred hidden coverage mismatch");
    gl.report();
}
static void nativeOwnershipTest(unsigned fmt){
    setenv("MICHAEL64_CART_NATIVE","1",1);
    setenv("MICHAEL64_CART_RESIDENT","1",1);
    setenv("MICHAEL64_CART_DEFERRED","1",1);
    setenv("MICHAEL64_CART_PERSISTENT","1",1);
    setenv("MICHAEL64_CART_MIN_FRAGMENTS","4096",1);
    ComputeRdp gl;require(gl.start("gles"),"Need native GLES");
    Pipeline cpu,gpu;Memory a(2<<20,0xff),b=a;
    constexpr U32 c0=0x1000,c1=0x50000,z=0xc0000;
    cpu.color={0,fmt,320,c0};cpu.zBase=z;cpu.zSet=true;cpu.scissor={0,0,320,240};
    cpu.expanded.begin(c0,320,240,false,fmt);
    for(int y=0;y<240;++y)for(int x=0;x<320;++x)
        cpu.expanded.drawLogical(x,y,{0,0,255,255},false,false,0,false,0,fmt==2,true);
    gpu=cpu;
    const U64 rect[]={U64(0x244fc3bc)<<32,0};
    auto draw=[&](U32 color,unsigned depth){
        for(auto* p:{&cpu,&gpu}){
            p->primitive=color;p->primitiveDepth=depth;p->modes=0x34;p->combineSet=true;p->combine=(U64(3)<<6)|3;
        }
        cpu.execute(a,0x24,rect);require(gl.submit(gpu,b,0x24,rect),"Native draw");
        gl.flush(gpu,b);
    };
    draw(0xf80000ff,18000);
    require(a!=b&&gl.cartridgeMetrics().nativeGuestBytes==0&&gl.nativeTouches(c0,1),"Native draw eagerly mapped");
    gl.accessNative(gpu,b,c0,1);
    require(a[c0]==b[c0]&&gl.cartridgeMetrics().nativeGuestReads==1,"Exact native read failed");
    // An unaligned CPU byte write must preserve the other byte and hidden bits.
    gl.accessNative(gpu,b,c0+3,1,true);a[c0+3]=b[c0+3]=0x73;
    const auto before=gl.cartridgeMetrics();
    draw(0x00f800ff,16000);
    require(gl.cartridgeMetrics().nativeReuses>before.nativeReuses&&gl.cartridgeMetrics().nativeCpuPatches>before.nativeCpuPatches,
            "CPU byte edit was not patched");
    // Alternate color targets sharing Z. Only the packed depth field copies
    // device-to-device. The old color remains resident and untouched.
    for(auto* p:{&cpu,&gpu}){p->expanded.ensureWorking();p->color.base=c1;p->expanded.begin(c1,320,240,false,fmt);}
    const auto beforeSwitch=gl.cartridgeMetrics();
    draw(0x0040f8ff,15000);
    require(gl.cartridgeMetrics().nativeDepthCopies==beforeSwitch.nativeDepthCopies+1&&
            gl.cartridgeMetrics().nativeGuestBytes==beforeSwitch.nativeGuestBytes,"Shared depth mapped through host");
    // Raw Z clear target uses the same address as the resident depth plane.
    for(auto* p:{&cpu,&gpu}){p->expandedActive=false;p->color={0,2,320,z};p->modes=U64(3)<<52;p->fill=0xfffcfffcu;}
    const U64 clear[]={U64(0x364fc3bc)<<32};
    cpu.execute(a,0x36,clear);gl.softwareDraw(gpu,b,0x36,clear);gpu.execute(b,0x36,clear);
    require(gl.cartridgeMetrics().nativeGpuFills==1,"Native Z raw clear was not GPU resident");
    for(auto* p:{&cpu,&gpu}){p->color={0,fmt,320,c0};p->expandedActive=false;}
    draw(0x808080ff,14000);
    require(gl.cartridgeMetrics().nativeDepthCopies>=beforeSwitch.nativeDepthCopies+2,"Native Z did not return to first color");
    gl.finishCartridge(gpu,b);
    require(a==b,"Lazy native color/Z and CPU patches differ");
    if(fmt==2)for(unsigned at=c0;at<z+320*240*2;at+=2)
        require(cpu.hidden.get(at)==gpu.hidden.get(at),"Lazy native hidden bits differ");
    std::cout<<"PASS: native GPU ownership, exact guest reads, CPU patches, shared Z copies and raw GPU clear\n";
}
static void edgeTest(){
    unsetenv("MICHAEL64_CART_NATIVE");
    setenv("MICHAEL64_CART_RESIDENT","1",1);setenv("MICHAEL64_CART_DEFERRED","1",1);
    setenv("MICHAEL64_CART_MIN_FRAGMENTS","4096",1);
    ComputeRdp gl;require(gl.start("gles"),"Need edge GLES");
    Pipeline cpu,gpu;Memory a(2<<20,0xff),b=a;
    cpu.color={0,2,320,0x1000};cpu.scissor={0,4,320,236};cpu.expanded.begin(cpu.color.base,320,240);
    for(int y=0;y<240;++y)for(int x=0;x<320;++x)
        cpu.expanded.drawLogical(x,y,{0,0,255,255},false,false,0,false,0,true,true);
    gpu=cpu;
    const U64 rect[]={U64(0x244fc3bc)<<32,0};
    for(auto* p:{&cpu,&gpu}){p->primitive=0xf80000ff;p->modes=0;p->combineSet=true;p->combine=(U64(3)<<6)|3;}
    cpu.execute(a,0x24,rect);require(gl.submit(gpu,b,0x24,rect),"Edge draw");gl.flush(gpu,b);
    const U64 change[]={U64(0x2d000000)<<32|((320u*4<<12)|240u*4)};
    const U64 top[]={U64(0x364fc00c)<<32};
    const U64 bottom[]={U64(0x364fc3bc)<<32|4u*236};
    const U64 sync[]={U64(0x29000000)<<32};
    cpu.execute(a,0x2d,change);gpu.execute(b,0x2d,change);
    for(auto* p:{&cpu,&gpu}){p->modes=U64(3)<<52;p->fill=0;}
    for(auto cmd:{top,bottom}){cpu.execute(a,0x36,cmd);gpu.execute(b,0x36,cmd);}
    cpu.execute(a,0x29,sync);gpu.execute(b,0x29,sync);
    cpu.expanded.seal(1);gpu.expanded.seal(1);
    require(gpu.expanded.workingRead&&gl.cartridgeMetrics().gpuRowFills==2&&gl.cartridgeMetrics().gpuEdgeRestores==1&&
            gl.cartridgeMetrics().workingReads==0,"Edge pair mapped expanded color");
    gpu.expanded.ensureReady();require(cpu.expanded.readyRgb==gpu.expanded.readyRgb&&a==b,"GPU paired edge fill restore differs");
    std::cout<<"PASS: GPU row fills and paired scissor edge restore without working readback\n";
}
static void solidAndField(){
    setenv("MICHAEL64_CART_RESIDENT","1",1);
    setenv("MICHAEL64_CART_DEFERRED","1",1);
    setenv("MICHAEL64_CART_NATIVE","1",1);
    setenv("MICHAEL64_CART_MIN_FRAGMENTS","64",1);
    ComputeRdp gl;require(gl.start("gles"),"Need GLES");
    for(bool shadow:{false,true}){
        Pipeline cpu,gpu;Memory a(2<<20,0xff),b=a;
        cpu.color={0,2,320,0x1000};cpu.zBase=0x90000;cpu.zSet=true;
        cpu.scissor={0,0,320,240};cpu.scissorField=shadow?0:3;
        cpu.expandedActive=shadow;cpu.expanded.begin(cpu.color.base,320,240);
        cpu.primitive=0xfa1020ff;cpu.primitiveDepth=8000;cpu.modes=0x34;
        gpu=cpu;
        const U64 rect=(U64(0x3608040c)<<32)|0x00040004u;
        const auto before=gl.cartridgeGpuBatches();
        cpu.execute(a,0x36,&rect);
        require(gl.submit(gpu,b,0x36,&rect),"Solid rectangle still on software path");
        gl.flush(gpu,b);
        require(gl.cartridgeGpuBatches()==before+1,"Small solid / native field batch fell back");
        if(!shadow){
            for(auto* r:{&cpu,&gpu}){r->scissorField=0;r->modes=U64(3)<<52;r->fill=0x7c01f800;}
            const U64 raw=(U64(0x3601501c)<<32)|0x00005004u;
            const auto before=gl.cartridgeMetrics().nativeGpuRects;
            cpu.execute(a,0x36,&raw);
            require(gl.submit(gpu,b,0x36,&raw)&&gl.cartridgeMetrics().nativeGpuRects==before+1,
                "Partial alternating raw fill did not stay on GPU");
        }
        gl.finishCartridge(gpu,b);gpu.expanded.ensureWorking();
        require(a==b,"Solid/field native pixels or depth differ");
        for(unsigned i=cpu.color.base;i<cpu.color.base+320*240*2;i+=2)
            require(cpu.hidden.get(i)==gpu.hidden.get(i),"Solid native hidden mismatch");
        require(cpu.expanded.rgb==gpu.expanded.rgb&&cpu.expanded.coverage==gpu.expanded.coverage&&
            cpu.expanded.depth==gpu.expanded.depth&&cpu.expanded.fieldMask==gpu.expanded.fieldMask,
            "Solid expanded viewport mismatch");
    }
    std::cout<<"PASS: small untextured fill rectangles and native-only field draw remain GPU-resident\n";
}
static void adaptiveBurst(){
    setenv("MICHAEL64_CART_RESIDENT","1",1);
    setenv("MICHAEL64_CART_DEFERRED","1",1);
    setenv("MICHAEL64_CART_NATIVE","auto",1);
    setenv("MICHAEL64_CART_MIN_FRAGMENTS","4096",1);
    ComputeRdp gl;require(gl.start("gles"),"Need GLES");
    gl.beginDdIntro();
    Pipeline cpu,gpu;Memory a(2<<20,0xff),b=a;
    cpu.color={0,2,320,0x1000};cpu.scissor={0,0,320,240};
    cpu.expandedActive=false;cpu.primitive=0x20b0f0ff;gpu=cpu;
    const U64 rect=(U64(0x364fc3bc)<<32); // non-fill cycle, full-screen-ish
    cpu.execute(a,0x36,&rect);require(gl.submit(gpu,b,0x36,&rect),"Burst fixture draw");
    gl.flush(gpu,b);require(gl.nativeTouches(cpu.color.base,1),"No native owner for burst");
    for(unsigned i=0;i<320*236;i+=128)
        gl.accessNative(gpu,b,cpu.color.base+2*i,1);
    require(!gl.nativeTouches(cpu.color.base,1),"Native ownership failed to retreat during guest burst");
    require(gl.cartridgeMetrics().nativeGuestReads<=540,"Adaptive guard allowed excess readback");
    require(a==b,"Burst retreat lost native color");
    for(unsigned i=cpu.color.base;i<cpu.color.base+320*240*2;i+=2)
        require(cpu.hidden.get(i)==gpu.hidden.get(i),"Burst retreat lost hidden bits");
    gl.finishCartridge(gpu,b);
    gl.endDdIntro();
    cpu.execute(a,0x36,&rect);require(gl.submit(gpu,b,0x36,&rect),"Game draw after adaptive DD retreat");
    gl.flush(gpu,b);require(gl.nativeTouches(cpu.color.base,1),"DD adaptive retreat leaked into cartridge");
    gl.finishCartridge(gpu,b);require(a==b,"Adaptive DD handoff changed native pixels");
    std::cout<<"PASS: auto resident ownership caps frequent guest readbacks and resets on DD handoff\n";
}
static void bootProfileHandoff(){
    setenv("MICHAEL64_CART_RESIDENT","1",1);
    setenv("MICHAEL64_CART_DEFERRED","1",1);
    setenv("MICHAEL64_CART_NATIVE","1",1);
    setenv("MICHAEL64_CART_MIN_FRAGMENTS","64",1);
    setenv("MICHAEL64_DD_THREADED","1",1);
    ComputeRdp gl;require(gl.start("gles"),"Need GLES");
    gl.beginDdIntro();require(gl.ddIntroProfile(),"No DD startup profile");
    Pipeline cpu,gpu;Memory a(2<<20,0xff),b=a;
    cpu.color={0,2,320,0x1000};cpu.scissor={0,0,320,240};
    cpu.expandedActive=false;cpu.primitive=0x20b0f0ff;gpu=cpu;
    const U64 rect=(U64(0x364fc3bc)<<32);
    cpu.execute(a,0x36,&rect);
    if(!gl.submit(gpu,b,0x36,&rect))gpu.execute(b,0x36,&rect);
    gl.flush(gpu,b);
    require(a==b&&!gl.cartridgeGpuBatches(),"DD intro diverged or retained native ownership");
    gl.finishCartridge(gpu,b);
    gl.endDdIntro();require(!gl.ddIntroProfile(),"DD renderer leaked into game");
    cpu.primitive=gpu.primitive=0x80a030ff;
    cpu.execute(a,0x36,&rect);
    require(gl.submit(gpu,b,0x36,&rect),"Cartridge GPU not restored");
    gl.flush(gpu,b);
    require(gl.cartridgeGpuBatches()==1&&gl.nativeTouches(cpu.color.base,1),"Native owner not restored on Start");
    gl.finishCartridge(gpu,b);
    require(a==b,"Renderer handoff corrupted game pixels");
    unsetenv("MICHAEL64_DD_THREADED");
    std::cout<<"PASS: DD startup profile restores native cartridge ownership without pixel changes\n";
}
int main(){
    bootProfileHandoff();
    solidAndField();
    adaptiveBurst();
    unsetenv("MICHAEL64_CART_MIN_FRAGMENTS");
    test(2,false);test(3,true);test(2,false,false);
    deferredTest(2,false);deferredTest(3,true);
    nativeOwnershipTest(2);nativeOwnershipTest(3);edgeTest();
    // Both transactions can be live simultaneously; shadow rollback must
    // never overwrite the independent native backup.
    ResidentTarget transaction;transaction.start(320,240,2,2,true);
    transaction.clear(0xf800,3000,2);transaction.backup(false,1);
    transaction.clear(0x003e,4000,1);
    transaction.selectPlane(3,4);transaction.clear(0x12345601,77);transaction.backup();
    transaction.clear(0x98765401,99);transaction.backup(true);
    require(transaction.readGuest(0,1)==std::vector<U32>{0x12345601,77},"Shadow rollback lost its backup");
    transaction.captureReady(0);
    transaction.selectPlane(0,2);transaction.backup(true,1);
    // A native memory dependency may select RGBA5551 just before VI.
    // Ready snapshots always use packed RGB regardless of active plane.
    transaction.renderReady(0);const auto ready=transaction.verifyTexture();
    require(ready[0]==0x12&&ready[1]==0x34&&ready[2]==0x56,"Ready snapshot decoded using native format");
    require(transaction.readGuest(0,1)==std::vector<U32>{0xf800,3000u|(2u<<16)},"Native rollback lost its backup");
    std::cout<<"PASS: one shader output resolves native and expanded cartridge planes without per-fragment readback\n";
}
