#include "rdp_compute.hpp"
#include <iostream>
using namespace fresh64::rdp;
static void require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
static void test(unsigned format,bool threaded,bool persistent=true){
    unsetenv("MICHAEL64_CART_DEFERRED");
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
int main(){
    test(2,false);test(3,true);test(2,false,false);
    deferredTest(2,false);deferredTest(3,true);
    std::cout<<"PASS: one shader output resolves native and expanded cartridge planes without per-fragment readback\n";
}
