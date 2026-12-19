// Differential test through the production Machine, VI and SDL display paths.
#define FRESH64_RESIDENT_PROBE
#include <ctime>
extern "C" std::time_t __wrap_time(std::time_t* now){
    constexpr std::time_t fixed=1797696000;if(now)*now=fixed;return fixed;
}
#define main fresh64_fixture_main
#include "fresh64.cpp"
#undef main

int main(int argc,char** argv){
    if(argc!=4){std::cerr<<"Usage: bench_native_integration IPL resident=0|1 digest=0|1\n";return 1;}
    const bool native=argv[2][0]=='1',digest=argv[3][0]=='1';
    rgds::Sdl api;rgds::Display display(api);
    display.show(rgds::card("Michael64 native VI verification",""));
    Machine m;fresh64::rdp::ComputeRdp gpu;
    demand(gpu.start("gles"),"Need EGL in integration test");
    if(native)demand(gpu.enableNativeOwner(true),"Need a shared SDL EGL context");
    else gpu.enableWorker();
    m.compute=&gpu;m.startDdMenu({},fileBytes(argv[1]));m.setArmBlocks(true);
    m.joybus.ports[0].connected=true;
    OutputDigest video,audio,ram,cpu;
    m.audioContext=&audio;
    m.audioSink=[](michael64::AiPcmFrame f,void* a){
        static_cast<OutputDigest*>(a)->add(u32(uint16_t(f.left))<<16|uint16_t(f.right));
    };
    constexpr u64 limit=660000000ull;
    u64 gen=0;
    using Clock=std::chrono::steady_clock;
    const auto started=Clock::now();auto readyAt=started;
    while(m.guestSteps<limit){
        if(readyAt==started&&m.canLaunchFromDdMenu())readyAt=Clock::now();
        const u64 end=std::min(limit,m.guestSteps+8192);
        while(m.guestSteps<end){
            const auto left=unsigned(end-m.guestSteps);
            if(m.delaySlot&&m.next+4==m.pc&&m.skipIdle(left))continue;
            if(m.runArmBlock(left))continue;
            m.stepScheduled();
            if(m.displayGeneration()!=gen){
                gen=m.displayGeneration();
                if(m.lastFrameOnGpu){
                    if(digest){
                        const auto out=gpu.verifyNativeOutput();video.add(m.guestSteps);
                        for(unsigned i=0;i<out.size();i+=4){
                            video.add(out[i]);video.add(out[i+1]);video.add(out[i+2]);
                        }
                    }
                    display.showNativeResident(gpu);
                }else{
                    if(digest){
                        video.add(m.guestSteps);
                        for(auto b:*m.lcdFrame.current())video.add(b);
                    }
                    display.showGame(m.lcdFrame,nullptr);
                }
            }
        }
    }
    m.retireRdp();
    const auto sec=std::chrono::duration<double>(Clock::now()-started).count();
    ram.bytes(m.ram);
    for(auto v:m.r)cpu.add(v);
    for(auto v:m.fpr)cpu.add(v);
    for(auto v:m.cp0)cpu.add(v);
    cpu.add(m.pc);cpu.add(m.next);cpu.add(m.readCause());
    std::cout<<"steps="<<m.guestSteps<<" frames="<<gen<<" ready="<<m.canLaunchFromDdMenu()<<std::hex
             <<" video="<<video.value<<" audio="<<audio.value<<" ram="<<ram.value<<" cpu="<<cpu.value<<std::dec
             <<" native="<<m.nativeLcdFrames<<" sec="<<sec<<" ready_window_sec="
             <<std::chrono::duration<double>(Clock::now()-readyAt).count()<<'\n';
    gpu.report();
    return m.canLaunchFromDdMenu()&&(!native||m.nativeLcdFrames)?0:2;
}
