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
    if(argc!=2&&argc!=3){std::cerr<<"Usage: bench_dd_boot IPL [CARTRIDGE]\n";return 1;}
    Machine m;
#ifdef FRESH64_COMPUTE
    fresh64::rdp::ComputeRdp gpu;
    if(gpu.start()){gpu.enableWorker();m.compute=&gpu;}
#endif
    m.startDdMenu(argc==3?fileBytes(argv[2]):Bytes{},fileBytes(argv[1]));
    if(argc==3&&(m.resetToSelectedCart()||m.cartVisible)){
        std::cerr<<"Selected cartridge bypassed the IPL readiness gate\n";return 3;
    }
    m.joybus.ports[0].connected=true;
    m.setArmBlocks(true);
    if(std::getenv("MICHAEL64_PROFILE_SPLIT"))m.rspTiming.enable();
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
            if(const auto n=m.runQuietBoot(budget)){i+=n-1;continue;}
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
             <<" native_ops="<<m.recompiledOps()<<" linked_ops="<<m.linkedArmOps()
             <<" quiet_ops="<<m.quietBootOps<<" concurrent_native_ops="<<m.concurrentArmOps<<'\n';
#ifdef FRESH64_COMPUTE
    if(m.compute)gpu.report();
#endif
    const auto reportRsp=[&](const char* stage,double wallMs){
        if(!m.rspTiming.enabled)return;
        std::cout<<"[rsp probe] stage="<<stage<<" wall_ms="<<wallMs
                 <<" rsp_est_ms="<<(m.rspTiming.estimateAvailable()?m.rspTiming.estimatedMs():-1)
                 <<" idle_rsp_ms="<<m.rspTiming.idleMs<<" samples="<<m.rspTiming.samples
                 <<" eligible="<<m.rspTiming.eligible<<" clock_ns="<<m.rspTiming.clockMs*1e6<<'\n';
        m.rspTiming.resetInterval();
    };
    reportRsp("64dd_boot",sec*1000);
    if(!m.canLaunchFromDdMenu())return 2;
    if(argc==3){
        const auto generation=m.lcdFrame.generation();
        const auto retained=m.lcdFrame.current();
        if(m.cartVisible||!retained||!m.resetToSelectedCart()||!m.cartVisible||
           !m.ddDrive.attached||m.lcdFrame.generation()!=generation||
           m.lcdFrame.current()!=retained){
            std::cerr<<"64DD Start handoff did not retain the completed IPL image\n";return 3;
        }
#ifdef FRESH64_COMPUTE
        if(m.compute&&gpu.ddIntroProfile()){
            std::cerr<<"64DD startup rendering policy leaked into game\n";return 3;
        }
#endif
        const auto launch=m.guestSteps;
        const auto launchTime=Clock::now();
        // Some retail games perform lengthy startup work before emitting
        // their first nonblack frame (e.g. Conker). Use the same long
        // cycle bound as the retail regression, not a short menu budget.
        constexpr u64 titleLimit=4400000000ull;
        while(m.guestSteps-launch<titleLimit&&m.lcdFrame.generation()==generation){
            const auto budget=unsigned(std::min<u64>(8192,titleLimit-(m.guestSteps-launch)));
            if(m.delaySlot&&m.next+4==m.pc&&m.skipIdle(budget))continue;
            if(m.runArmBlock(budget))continue;
            m.stepScheduled();
        }
        m.retireRdp();
        if(m.lcdFrame.generation()==generation){
            std::cerr<<"No completed cartridge frame after Start within "<<titleLimit<<" guest cycles\n";return 4;
        }
        std::cout<<"PASS: authentic empty-drive IPL waits for Start, retains completed image across reset,"
                    " and produces a new cartridge frame at +"<<m.guestSteps-launch<<" guest cycles\n";
        reportRsp("first_cartridge_frame",RspSplitTiming::elapsed(launchTime));
        // Optional deterministic title replay: start at the first visible
        // cartridge frame and advance a fixed count of further guest ticks.
        if(std::getenv("MICHAEL64_PROFILE_TITLE")){
            constexpr u64 ticks=180000000;
            const auto end=m.guestSteps+ticks;
            const auto began=Clock::now();
            const auto from=m.lcdFrame.generation();
            auto frame=from;
            OutputDigest titleImage,titlePcm,titleRam;
            m.audioContext=&titlePcm;
            Clock::duration digestTime{};
            while(m.guestSteps<end){
                const unsigned budget=unsigned(std::min<u64>(8192,end-m.guestSteps));
                if(m.delaySlot&&m.next+4==m.pc&&m.skipIdle(budget))continue;
                if(m.runArmBlock(budget))continue;
                m.stepScheduled();
                if(m.lcdFrame.generation()!=frame){
                    const auto before=Clock::now();
                    frame=m.lcdFrame.generation();
                    titleImage.add(m.guestSteps);titleImage.bytes(*m.lcdFrame.current());
                    digestTime+=Clock::now()-before;
                }
            }
            m.retireRdp();
            const auto titleElapsed=std::chrono::duration<double,std::milli>(Clock::now()-began-digestTime).count();
            titleRam.bytes(m.ram);
            std::cout<<"title_steps="<<ticks<<" title_frames="<<frame-from<<std::hex
                     <<" image="<<titleImage.value<<" audio="<<titlePcm.value
                     <<" ram="<<titleRam.value<<std::dec<<'\n';
            reportRsp("cartridge_title",titleElapsed);
            if(frame==from)return 5;
        }
    }
    return 0;
}
