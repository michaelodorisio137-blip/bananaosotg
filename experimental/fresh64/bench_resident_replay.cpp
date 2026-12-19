// Authentic user-supplied IPL, optionally followed by a cartridge. This
// correctness probe still runs OTA22's renderer; never use its wall time.
#define FRESH64_RESIDENT_PROBE
#include <ctime>
extern "C" std::time_t __wrap_time(std::time_t* time){
    constexpr std::time_t fixed=1797696000;if(time)*time=fixed;return fixed;
}
#define main fresh64_fixture_main
#include "fresh64.cpp"
#undef main

int main(int argc,char** argv){
    if(argc==2&&std::string(argv[1])=="--display"){
        rgds::Sdl api;rgds::Display display(api);
        display.show(rgds::card("GPU framebuffer verification",""));
        fresh64::rdp::ResidentTarget surface;surface.start(320,240,2,2,true,true);
        surface.clear(31u<<1,65535);
        // An actual shade packet, not pre-shaded pixels. Render one red
        // draw over the blue resident target, then present from the GPU.
        std::vector<u32> packet(49);
        packet[1]=1024u|16384u;packet[2]=0xff0000ffu; // constant rectangle, no depth
        packet.insert(packet.end(),{1,0,0,0});
        packet[0]=unsigned(packet.size());packet.insert(packet.end(),{49,0});
        surface.shadeDirect(packet,1,2,false);
        surface.composeShaded({{0,0,1,0,0,0}});
        surface.renderScanout();display.showResidentProbe(surface,true);
        if(surface.guestReadbackBytes()||surface.precisionReadbackBytes()||surface.verifyLinkedStatus())
            throw std::runtime_error("SDL scanout mapped guest pixels or required a repair");
        fresh64::rdp::ResidentTarget native;native.start(320,240,2,1,true,true,true);
        fresh64::vi::Geometry vi;
        vi.origin=0x1000;vi.stride=320;vi.pixel=fresh64::vi::Pixel::Rgba5551;
        vi.xVideo={0,640};vi.yVideo={0,480};vi.x={512,0};vi.y={1024,0};
        native.clear(0xf800,65535);
        demand(native.renderNativeVi(vi,vi.origin),"First native scanout");
        const unsigned first=native.passes();
        const auto red=native.verifyTexture();
        demand(red[0]==255&&red[1]==0&&red[2]==0,"First native field color");
        display.showResidentProbe(native,false);
        demand(native.renderNativeVi(vi,vi.origin)&&native.passes()==first&&native.reusedViFrames()==1,
               "Repeated VI with unchanged pixels must not dispatch again");
        display.showResidentProbe(native,false); // Blit again without a new producer fence.
        native.clear(0x003e,65535);
        demand(native.renderNativeVi(vi,vi.origin)&&native.passes()==first+2,"Draw invalidates the existing native field");
        const auto blue=native.verifyTexture();
        demand(blue[0]==0&&blue[2]==255,"Updated native field color");
        display.showResidentProbe(native,false);
        vi.xVideo.end=638;
        demand(native.renderNativeVi(vi,vi.origin)&&native.passes()==first+3,"VI register change invalidates the field");
        demand(native.verifyTexture()[2]==0,"Centered native field keeps the new left blanking");
        display.showResidentProbe(native,false);
        // An odd active-field centering starts row pairs at y=1 and
        // still leaves both edge lines black, including the wrapped pair.
        vi.xVideo.end=640;vi.yVideo.end=478;
        demand(native.renderNativeVi(vi,vi.origin),"Odd centered native field");
        const auto odd=native.verifyTexture();
        demand(odd[2]==0&&odd[640*4+2]==255&&odd[478*640*4+2]==255&&odd[479*640*4+2]==0,
               "Odd centered VI row pairing or blanking differs");
        display.showResidentProbe(native,false);
        // Test the actual cartridge path, including the SDL HUD, immutable
        // ready snapshot and repeat presentation after the pause screen.
        setenv("MICHAEL64_CART_RESIDENT","1",1);
        setenv("MICHAEL64_CART_DEFERRED","1",1);
        setenv("MICHAEL64_CART_DIRECT","1",1);
        setenv("MICHAEL64_CART_MIN_FRAGMENTS","4096",1);
        Machine m;fresh64::rdp::ComputeRdp gpu;
        demand(gpu.start("gles")&&gpu.enableCartridgeDisplay(),"Shared cartridge GLES context");
        gpu.enableWorker();m.compute=&gpu;m.autoExpanded=true;
        m.vi={2,0x1000,320,0,0,0,525,3093,0,640,480,0,512,1024};
        auto& r=m.renderer;
        r.color={0,2,320,0x1000};r.scissor={0,0,320,240};
        m.prepareExpanded();demand(r.expandedActive,"Expanded cartridge surface");
        for(int y=0;y<240;++y)for(int x=0;x<320;++x)
            r.expanded.drawLogical(x,y,{0,0,255,255},false,false,0,false,0,true,true);
        auto reference=r;
        const u64 rect[]={u64(0x244fc3bc)<<32,0};
        for(auto* p:{&r,&reference}){
            p->primitive=0xf80000ff;p->modes=0;p->combineSet=true;p->combine=(u64(3)<<6)|3;
        }
        auto ram=m.ram;reference.execute(ram,0x24,rect);reference.expanded.seal(1);
        demand(gpu.submit(r,m.ram,0x24,rect)&&gpu.queueFrame(r,m.ram,1),"Deferred cartridge list queued");
        m.retireRdp();m.presentExpanded();
        demand(m.lastFrameOnGpu&&m.lastFrameCartridgeGpu&&m.cartridgeLcdFrames==1&&
               gpu.cartridgeMetrics().readyReads==0&&gpu.cartridgeMetrics().workingReads==0,"Direct cartridge VI mapped pixels");
        fresh64::presentation::Latch latch;
        demand(latch.submit(reference.expanded.readyRgb,320,240,true),"Reference latch");
        auto expected=*latch.current();Bytes hud(640*20*3,57);
        for(unsigned y=0;y<20;++y)std::copy_n(hud.data()+y*640*3,176*3,expected.data()+((y+4)*640+4)*3);
        display.showCartridgeResident(gpu,hud,&expected);
        display.show(rgds::card("Paused",""));
        display.showCartridgeResident(gpu,hud,&expected);
        m.presentExpanded();demand(m.cartridgeLcdFrames==1,"Duplicated cartridge VI");
        m.vi[1]=r.color.base=0x50000;m.prepareExpanded();
        for(int y=0;y<240;++y)for(int x=0;x<320;++x)
            r.expanded.drawLogical(x,y,{0,0,255,255},false,false,0,false,0,true,true);
        r.primitive=0x00f800ff;
        demand(gpu.submit(r,m.ram,0x24,rect)&&gpu.queueFrame(r,m.ram,2),"Second GPU snapshot");
        m.retireRdp();m.presentExpanded();
        demand(m.cartridgeLcdFrames==2,"Second GPU snapshot not presented");
        m.vi[1]=0x1000;m.presentExpanded();
        demand(m.cartridgeLcdFrames==3&&gpu.cartridgeMetrics().readyReads==0&&gpu.cartridgeMetrics().workingReads==0,"Cached GPU working plane or snapshot mapped/evicted");
        display.showCartridgeResident(gpu,hud,&expected);
        std::cout<<"PASS: shared cartridge scanout and HUD match software, including resume; no expanded readback\n";
        std::cout<<"PASS: real GPU shader to compositor to SDL EGL window without intermediate readback\n";
        return 0;
    }
    if(argc==6&&std::string(argv[1])=="--cart-display"){
        rgds::Sdl api;rgds::Display display(api);
        const Bytes hud(640*20*3,57);
        setenv("MICHAEL64_RENDERER","gles",1);
        setenv("MICHAEL64_CART_RESIDENT","1",1);
        setenv("MICHAEL64_CART_DEFERRED","1",1);
        setenv("MICHAEL64_CART_DIRECT","1",1);
        setenv("MICHAEL64_CART_MIN_FRAGMENTS","4096",1);
        const auto setup=[](auto& gpu){demand(gpu.enableCartridgeDisplay(),"Require shared cartridge context");};
        u64 directFrames=0;
        const auto scan=[&](Machine& m,auto& gpu){
            if(!m.lastFrameCartridgeGpu||!m.lastFrameOnGpu){
                display.showGame(m.lcdFrame,&hud);return *m.lcdFrame.current();
            }
            ++directFrames;const auto raw=gpu.verifyCartridgeOutput();Bytes rgb(640*480*3);
            for(unsigned i=0;i<640*480;++i)std::copy_n(raw.data()+4*i,3,rgb.data()+3*i);
            display.showCartridgeResident(gpu,hud);
            return rgb;
        };
        const auto result=checkDdPad(argv[2],argv[3],argv[4],std::stoull(argv[5]),setup,scan);
        std::cout<<"Direct cartridge frames="<<directFrames<<'\n';return result;
    }
    if(argc<2||argc>4){std::cerr<<"Usage: bench_resident_replay IPL [cart [cart-frames-before-probe]]\n";return 1;}
    const unsigned skip=argc==4?std::stoul(argv[3]):30;
    Machine m;fresh64::rdp::ComputeRdp gpu;
    if(!gpu.start("gles"))throw std::runtime_error("Test requires GLES");
    m.compute=&gpu; // Keep diagnostic enabled only on this thread.
    const bool cart=argc>=3;
    m.startDdMenu(cart?fileBytes(argv[2]):Bytes{},fileBytes(argv[1]));
    m.joybus.ports[0].connected=true;m.setArmBlocks(true);
    bool inserted=false,armed=false;
    const auto limit=cart?2400000000ull:900000000ull;
    while(m.guestSteps<limit&&gpu.residentProbeCount()<6){
        const auto next=std::min<u64>(limit,m.guestSteps+8192);
        while(m.guestSteps<next){
            const unsigned budget=unsigned(next-m.guestSteps);
            if(m.delaySlot&&m.next+4==m.pc&&m.skipIdle(budget))continue;
            if(m.runArmBlock(budget))continue;
            m.stepScheduled();
            if(!inserted&&cart&&m.canLaunchFromDdMenu()){
                inserted=m.resetToSelectedCart();
                if(!inserted)throw std::runtime_error("Original Start handoff refused");
            }
        }
        if(!armed&&(!cart?m.canLaunchFromDdMenu():inserted&&m.expandedFrames>=skip)){
            gpu.probeResident(6);armed=true;
            std::cerr<<"Armed RDP probe at guest cycle "<<m.guestSteps<<", cartridge frames "<<m.expandedFrames<<'\n';
        }
    }
    m.retireRdp();
    std::cout<<"verified="<<gpu.residentProbeCount()<<" frame="<<m.expandedFrames<<'\n';
    return gpu.residentProbeCount()==6?0:2;
}
