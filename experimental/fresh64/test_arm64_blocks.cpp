#define main michael64_main_for_test
#include "fresh64.cpp"
#undef main

static u64 randomWord(u64& seed){
    seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;
}
int main(int argc,char** argv){
    using namespace fresh64::arm64;
    constexpr u32 at=0x3000, start=0x80003000;
    const bool vectors=argc==2&&std::strcmp(argv[1],"--vectors")==0;
    Machine m;
    std::vector<W> code;
    u64 seed=0xb90287a342fb3191ull;
    constexpr unsigned immOp[]={0x09,0x19,0x0c,0x0d,0x0e,0x0f};
    constexpr unsigned regOp[]={0,2,3,0x21,0x23,0x24,0x25,0x26,0x27,0x2d,0x2f};
    unsigned nativeRuns=0;
    m.bootStage=fresh64::dd::Stage::CartridgeApplication;
    m.setArmBlocks(true);
    for(unsigned trial=0;trial<2048;++trial){
        const unsigned n=4+unsigned(randomWord(seed)%21);
        std::array<u64,32> initial{};
        for(unsigned i=1;i<32;++i)initial[i]=randomWord(seed);
        for(unsigned i=0;i<n;++i){
            const auto f=randomWord(seed);
            const auto src=unsigned(f>>11)&31,other=unsigned(f>>21)&31,d=unsigned(f>>34)&31;
            const unsigned imm=unsigned(f>>42)&65535,fn=regOp[(f>>55)%std::size(regOp)];
            const W ins=f&1?(immOp[(f>>2)%std::size(immOp)]<<26)|(src<<21)|(other<<16)|imm:
                (src<<21)|(other<<16)|(d<<11)|((unsigned(f>>48)&31)<<6)|fn;
            put(m.ram,at+4*i,ins,4);
        }
        put(m.ram,at+n*4,0x1000ffffu,4); // do not translate the next branch
        demand(translate(m.ram.data()+at,n+1,code)==n&&code.back()==0xd65f03c0u,"Unexpected block boundary");
        m.r=initial;m.pc=start;m.next=start+4;m.delaySlot=false;
        for(unsigned i=0;i<n;++i)m.executeCpu();
        const auto expected=m.r;
        if(vectors){
            // Machine's interpreter provides the expected result. The emitted
            // A64 words are then executed by an independent ARM64 emulator.
            const u32 words=unsigned(code.size());
            std::cout.write(reinterpret_cast<const char*>(&words),4);
            std::cout.write(reinterpret_cast<const char*>(code.data()),words*4);
            std::cout.write(reinterpret_cast<const char*>(initial.data()),256);
            std::cout.write(reinterpret_cast<const char*>(expected.data()),256);
        }
        if(m.armBlocksEnabled()){
            unsigned ran=0;
            m.r=initial;m.pc=start;m.next=start+4;m.delaySlot=false;
            m.guestSteps=64;m.rspClockPhase=1;m.quietThrough=64+n-1;
            demand(!m.runArmBlock(3),"Compiled beyond the dispatch budget");
            m.quietThrough=64+n;
            for(unsigned tries=0;tries<33&&!ran;++tries)ran=m.runArmBlock(n);
            if(!(ran==n&&m.r==expected&&m.pc==start+4*n&&m.next==start+4*n+4&&
                m.guestSteps==64+n&&m.rspClockPhase==(1+2*n)%3)){
                std::cerr<<"trial "<<trial<<" expected ops "<<n<<" ran "<<ran<<" regs "<<(m.r==expected)
                         <<" guest steps "<<m.guestSteps<<" RSP phase "<<m.rspClockPhase<<'\n';
                demand(false,"Native block disagrees with interpreter or scheduler");
            }
            ++nativeRuns;
        }
    }
    put(m.ram,at,0x8c220000u,4); // ordinary memory op: interpreter until supported
    demand(!translate(m.ram.data()+at,24,code),"Compiled a load that can touch a device");
    if(m.armBlocksEnabled())demand(nativeRuns==2048&&m.recompiledOps(),"No ARM64 native runs");
    if(!vectors)std::cout<<"PASS: 2048 block boundaries, "<<nativeRuns<<" native blocks compared\n";
}
