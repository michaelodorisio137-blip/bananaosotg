// Replay a user-supplied 64DD IPL from reset to authentic Insert Disk readiness.
// Fix only the test's host RTC so paired builds receive the same input.
#include <ctime>
extern "C" std::time_t __wrap_time(std::time_t* p){
    constexpr std::time_t testTime=1797696000;
    if(p)*p=testTime;
    return testTime;
}
#define main fresh64_fixture_main
#include "fresh64.cpp"
#undef main

int main(int argc,char** argv){
    if(argc!=2){std::cerr<<"Usage: bench_dd_boot IPL\n";return 1;}
    Machine m;
#ifdef FRESH64_COMPUTE
    fresh64::rdp::ComputeRdp gpu;
    if(gpu.start()){gpu.enableWorker();m.compute=&gpu;}
#endif
    m.startDdMenu({},fileBytes(argv[1]));
    m.joybus.ports[0].connected=true;
    m.setArmBlocks(true);
    OutputDigest image,pcm,memory,cpu;
    m.audioContext=&pcm;
    m.audioSink=[](michael64::AiPcmFrame f,void* p){
        static_cast<OutputDigest*>(p)->add((u32(uint16_t(f.left))<<16)|uint16_t(f.right));
    };
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    Clock::duration digestTime{};
    u64 fields=0;
    constexpr u64 limit=900000000;
    while(m.guestSteps<limit&&!m.canLaunchFromDdMenu()){
        for(unsigned i=0;i<8192&&m.guestSteps<limit&&!m.canLaunchFromDdMenu();++i){
            const auto budget=unsigned(std::min<u64>(8192-i,limit-m.guestSteps));
            if(m.delaySlot&&m.next+4==m.pc){
                if(const auto n=m.skipIdle(budget)){i+=n-1;continue;}
            }
            if(const auto n=m.runArmBlock(budget)){i+=n-1;continue;}
            m.stepScheduled();
            if(m.lcdFrame.generation()!=fields){
                const auto before=Clock::now();
                fields=m.lcdFrame.generation();
                image.add(m.guestSteps);image.bytes(*m.lcdFrame.current());
                digestTime+=Clock::now()-before;
            }
        }
    }
    m.retireRdp();
    const double sec=std::chrono::duration<double>(Clock::now()-start-digestTime).count();
    memory.bytes(m.ram);
    for(auto v:m.r)cpu.add(v);
    for(auto v:m.fpr)cpu.add(v);
    for(auto v:m.cp0)cpu.add(v);
    cpu.add(m.pc);cpu.add(m.next);cpu.add(m.status);cpu.add(m.readCause());
    std::cout<<"steps="<<m.guestSteps<<" frames="<<fields<<" rsp="<<m.rsp.instructions
             <<" ready="<<m.canLaunchFromDdMenu()<<std::hex<<" image="<<image.value
             <<" audio="<<pcm.value<<" ram="<<memory.value<<" cpu="<<cpu.value<<std::dec<<"\n"
             <<"boot_seconds="<<sec<<" nominal_seconds="<<m.guestSteps/93750000.0
             <<" native_ops="<<m.recompiledOps()<<" linked_ops="<<m.linkedArmOps()<<'\n';
#ifdef FRESH64_COMPUTE
    if(m.compute)gpu.report();
#endif
    return m.canLaunchFromDdMenu()?0:2;
}
