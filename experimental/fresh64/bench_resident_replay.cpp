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
        std::cout<<"PASS: real GPU shader to compositor to SDL EGL window without intermediate readback\n";
        return 0;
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
