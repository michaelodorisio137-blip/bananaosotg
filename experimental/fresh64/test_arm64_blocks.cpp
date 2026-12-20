#define main michael64_main_for_test
#include "fresh64.cpp"
#undef main

static u64 randomWord(u64& seed){
    seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;
}
static void testCacheConflicts(){
    using namespace fresh64::arm64;
    Machine m;
    m.setArmBlocks(true);
    if(!m.armBlocksEnabled())return;
    Cache cache;
    // PCs 0x80001000 and 0x80001800 map to the same set. A probe at
    // 0x8000200c also aliases that set, but cannot be translated.
    constexpr u32 a=0x1000,b=0x1800,c=0x200c;
    for(auto pc:{a,b})for(unsigned j=0;j<4;++j)put(m.ram,pc+4*j,0x24210001u,4);
    put(m.ram,c,0x0000000du,4);
    auto run=[&](u32 at){
        return cache.run(0x80000000u+at,m.ram.data()+at,4,m.r.data(),m.ram.data(),true,4,true);
    };
    for(auto pc:{a,b}){
        for(unsigned n=0;n<7;++n)demand(!run(pc),"Cold block compiled early");
        demand(run(pc)==4,"Hot block not compiled");
    }
    for(unsigned j=0;j<40;++j)demand(!run(c),"BREAK must stay interpreted");
    demand(run(a)==4&&run(b)==4&&m.r[1]==16,"Cold probes evicted colliding hot blocks");
    put(m.ram,a,0x0000000du,4);
    demand(!run(a)&&run(b)==4&&m.r[1]==20,"Modified code reused or wrong block evicted");
    std::cout<<"PASS: ARM64 colliding hot blocks survive untranslatable probes and targeted invalidation\n";
}
static void testNativeLoop(){
    Machine fast,ref;
    fast.setArmBlocks(true);
    if(!fast.armBlocksEnabled())return;
    constexpr u32 start=0x80006000, at=0x6000;
    for(auto* m:{&fast,&ref}){
        m->bootStage=fresh64::dd::Stage::CartridgeApplication;
        m->pc=start;m->next=start+4;m->r[2]=7;m->guestSteps=128;
        m->quietThrough=200;m->rspClockPhase=0;
        // Branch reads r1 BEFORE the delay slot; its target is the block.
        const std::array<u32,5> loop={0x24210001u,0x24630002u,0x00000000u,0x1422fffcu,0x24840001u};
        for(unsigned i=0;i<loop.size();++i)put(m->ram,at+i*4,loop[i],4);
    }
    unsigned ran=0;
    for(unsigned i=0;i<33&&!ran;++i)ran=fast.runArmBlock(22);
    for(unsigned i=0;i<20;++i)ref.step();
    demand(ran==20&&fast.pc==start&&fast.r==ref.r&&!fast.delaySlot&&
        fast.guestSteps==ref.guestSteps&&fast.rspClockPhase==ref.rspClockPhase&&fast.linkedArmOps()==20,
        "Native back-edge did not honor its short cycle budget");
    ran=fast.runArmBlock(20);
    for(unsigned i=0;i<15;++i)ref.step();
    demand(ran==15&&fast.pc==start+20&&fast.pc==ref.pc&&fast.next==ref.next&&fast.r==ref.r&&
        fast.guestSteps==ref.guestSteps&&fast.rspClockPhase==ref.rspClockPhase&&fast.r[4]==7&&!fast.delaySlot,
        "Native loop exit did not execute its delay slot exactly once");
    // Change the delay slot; the validated guest bytes must invalidate the
    // cached emitter output before use (game writes or DMA may do this).
    put(fast.ram,at+16,0x24840002u,4);fast.pc=start;fast.next=start+4;
    fast.r[1]=0;fast.r[4]=0;
    ran=0;for(unsigned i=0;i<33&&!ran;++i)ran=fast.runArmBlock(6);
    demand(ran==5&&fast.r[4]==2&&fast.pc==start,"Linked block ignored rewritten code");
    std::cout<<"PASS: native loop links, exits and preserves cycle/delay-slot timing\n";
}
static void test64DdIntro(){
    using Stage=fresh64::dd::Stage;
    Machine m;
    m.setArmBlocks(true);
    m.bootStage=Stage::DiskIplApplication;
    m.nativeDiskBoot=true;m.ddDrive.attached=true;m.cartVisible=false;
    demand(m.canScheduleQuietCpu()&&!m.canLaunchFromDdMenu(),
           "CPU may batch before the original poll, but Start must still wait");
    m.ddDrive.emptyObserved=true;
    demand(m.canScheduleQuietCpu(),"Can schedule original empty-drive application");
    m.ddDrive.inserted=true;
    demand(!m.canScheduleQuietCpu(),"Do not batch across a mounted-media boot");
    m.ddDrive.inserted=false;
    m.ddDrive.emptyObserved=false; // Exercise native compilation before the first drive poll.
    if(!m.armBlocksEnabled())return;
    constexpr auto start=0x80261000u;
    for(unsigned i=0;i<8;++i)put(m.ram,0x261000+i*4,0x24210001u,4);
    m.pc=start;m.next=start+4;m.guestSteps=100;m.quietThrough=108;
    unsigned ran=0;
    for(unsigned i=0;i<33&&!ran;++i)ran=m.runArmBlock(8);
    demand(ran==8&&m.recompiledOps()==8&&m.r[1]==8&&m.bootStage==Stage::DiskIplApplication&&
        m.pc==start+32&&!m.diskVideoReady&&!m.cartVisible,
        "Original IPL application did not execute compiled CPU steps or changed stage");
    std::cout<<"PASS: empty-drive IPL app uses ARM64 CPU blocks with Start gate unchanged\n";
}
static void testNativeMemoryAndBranch(){
    Machine m;
    m.setArmBlocks(true);
    if(!m.armBlocksEnabled())return;
    using Stage=fresh64::dd::Stage;
    m.bootStage=Stage::CartridgeApplication;
    constexpr u32 pc=0x80005000,at=0x5000;
    const auto prepare=[&](std::initializer_list<u32> code){
        unsigned i=0;
        for(auto op:code){put(m.ram,at+i*4,op,4);++i;}
        m.r={};m.pc=pc;m.next=pc+4;m.delaySlot=false;
        m.guestSteps=128;m.quietThrough=128+i;m.rspClockPhase=1;m.llBit=false;
        return i;
    };
    const auto dispatch=[&](unsigned count){
        unsigned ran=0;
        for(unsigned i=0;i<40&&!ran;++i)ran=m.runArmBlock(count);
        return ran;
    };
    const auto count=prepare({0x3c018000,0x34216000,0x8c220000,0x94230002,0x8024ffff,0x10420002});
    put(m.ram,0x6000,0xfedcba98,4);
    put(m.ram,0x5fff,0x80,1);
    demand(dispatch(count)==count&&m.r[2]==0xfffffffffedcba98ull&&m.r[3]==0xba98&&
        m.r[4]==0xffffffffffffff80ull&&m.delaySlot&&m.pc==pc+24&&m.next==pc+32,
        "ARM64 aligned big-endian loads and taken branch");
    const auto notTaken=prepare({0x3c01a000,0x34216000,0x8c220000,0x00421825,0x14430002});
    demand(dispatch(notTaken)==notTaken&&m.delaySlot&&m.pc==pc+20&&m.next==pc+24,
        "ARM64 uncached alias and not-taken branch must retain delay slot");
    const auto jal=prepare({0x24210001,0x24020002,0xbc000000,0x0c001810,0x27e30000});
    demand(dispatch(jal)==4&&m.delaySlot&&m.pc==pc+16&&m.next==0x80006040u&&
        m.r[31]==0xffffffff80005014ull,"ARM64 JAL must expose link before its delay slot");
    m.step();demand(m.r[3]==m.r[31]&&m.pc==0x80006040u,"JAL delay slot lost link");
    const auto regimm=prepare({0x2401ffff,0x24020002,0xbc000000,0x04200002,0});
    demand(dispatch(regimm)==4&&m.delaySlot&&m.next==pc+24,"ARM64 BLTZ signed branch");
    const auto regimm2=prepare({0x2401ffff,0x24020002,0xbc000000,0x04210002,0});
    demand(dispatch(regimm2)==4&&m.delaySlot&&m.next==pc+20,"ARM64 BGEZ signed branch");
    const auto sw=prepare({0x3c018000,0x34216000,0x3c021234,0x34425678,0xac220000,0x2403aaaa});
    demand(dispatch(sw)==5&&word(m.ram,0x6000)==0x12345678u&&m.pc==pc+20&&m.r[3]==0,
        "ARM64 big-endian store must be terminal");
    const auto mmio=prepare({0x3c01a440,0x34210000,0x24020009,0x8c230000,0,0});
    demand(dispatch(mmio)==3&&m.pc==pc+12&&m.r[3]==0,
        "ARM64 must exit before MMIO");
    const auto unaligned=prepare({0x3c018000,0x34216001,0x24020009,0xac220000,0,0});
    demand(dispatch(unaligned)==3&&word(m.ram,0x6000)==0x12345678u,
        "ARM64 must exit before unaligned write");
    prepare({0x3c018000,0x34216000,0x24020009,0xac220000});
    m.llBit=true;m.llAddress=0x6000;
    demand(!dispatch(4)&&word(m.ram,0x6000)==0x12345678u&&m.llBit,
        "ARM64 must leave outstanding LL/SC reservation to interpreter");
    std::cout<<"PASS: direct big-endian loads and stores, branch delay slots, and precise fallbacks\n";
}
static void testLiveRdpGuard(){
    using namespace fresh64::arm64;
    Machine m;
    m.setArmBlocks(true);
    if(!m.armBlocksEnabled())return;
    Cache cache;
    constexpr u32 at=0x7000,pc=0x80007000;
    // Two ordinary instructions, LW through a cached alias, then
    // SW through an uncached alias. Both map the same physical RDRAM.
    const std::array<u32,4> ops{0x24840001u,0x24a50001u,0x8c220000u,0xace30000u};
    for(unsigned i=0;i<ops.size();++i)put(m.ram,at+i*4,ops[i],4);
    const auto run=[&](unsigned start,unsigned bytes){
        return cache.run(pc,m.ram.data()+at,4,m.r.data(),m.ram.data(),true,4,true,start,bytes);
    };
    m.r[1]=0x80008300;m.r[7]=0xa0008400;m.r[3]=0x12345678;
    put(m.ram,0x8300,0xfedcba98,4);
    put(m.ram,0x8400,0,4);
    for(unsigned i=0;i<7;++i)demand(run(0x8000,8)==0,"Guarded warmup executed before compilation");
    demand(run(0x8000,8)==4&&m.r[2]==0xfffffffffedcba98ull&&word(m.ram,0x8400)==0x12345678,
           "A pending graphics range blocked unrelated RAM instructions");
    m.r[2]=99;put(m.ram,0x8400,0,4);
    demand(run(0x8303,1)==2&&m.r[2]==99&&word(m.ram,0x8400)==0,
           "A byte at the right edge of a loaded word did not fence that load");
    demand(run(0x8401,2)==3&&m.r[2]==0xfffffffffedcba98ull&&word(m.ram,0x8400)==0,
           "Store touching GPU state was not left to the interpreter");
    demand(run(0x8304,0xfc)==4&&word(m.ram,0x8400)==0x12345678,
           "Two adjacent but disjoint accesses were blocked");
    put(m.ram,0x8400,0,4);
    demand(run(0x8400,4)==3&&!word(m.ram,0x8400),
           "Reused block failed to honor a new graphics range");
    std::cout<<"PASS: ARM64 memory operations retain native execution around live GPU ranges and exit precisely on aliases\n";
}
static void testWideMemory(){
    using namespace fresh64::arm64;
    Machine m;
    m.setArmBlocks(true);
    if(!m.armBlocksEnabled())return;
    Cache cache;
    constexpr u32 at=0x7000,pc=0x80007000;
    // LWU, LD, SD (terminal), with a register instruction to meet minOps.
    const std::array<u32,4> ops{0x24840001u,0x9c220000u,0xdc230000u,0xfce30000u};
    for(unsigned i=0;i<ops.size();++i)put(m.ram,at+i*4,ops[i],4);
    put(m.ram,0x8300,0xfedcba98,4);put(m.ram,0x8304,0x76543210,4);
    m.r[1]=0xffffffff80008300ull;m.r[7]=0xffffffffa0008400ull;
    const auto run=[&](unsigned start,unsigned bytes){
        return cache.run(pc,m.ram.data()+at,4,m.r.data(),m.ram.data(),true,4,true,start,bytes);
    };
    for(unsigned i=0;i<7;++i)demand(!run(0x8000,8),"Wide-memory warmup");
    demand(run(0x8000,8)==4&&m.r[2]==0xfedcba98ull&&m.r[3]==0xfedcba9876543210ull&&
           word(m.ram,0x8400)==0xfedcba98&&word(m.ram,0x8404)==0x76543210,
           "ARM64 LWU/LD/SD big-endian or zero extension mismatch");
    m.r[3]=99;
    demand(run(0x8307,1)==2&&m.r[3]==99,"Graphics guard missed second half of load");
    put(m.ram,0x8400,0,4);put(m.ram,0x8404,0,4);
    demand(run(0x8407,1)==3&&word(m.ram,0x8400)==0&&word(m.ram,0x8404)==0,
           "Graphics guard allowed partial doubleword store");
    m.r[1]=0x80008304;
    demand(run(0x8000,8)==2,"Misaligned doubleword load did not bail before guest instruction");
    std::cout<<"PASS: wide native RAM loads/stores, alignment and both halves of graphics hazards\n";
}
static void testLinkedLoadGuard(){
    using namespace fresh64::arm64;
    Machine m;
    m.setArmBlocks(true);
    if(!m.armBlocksEnabled())return;
    Cache cache;
    constexpr u32 at=0x9000,pc=0x80009000;
    // Increment an address, read a word, and branch back. The delay slot
    // tracks completed iterations. A renderer hazard on the third read
    // must exit before the load with 2*4+1 retired steps, not just 1.
    const std::array<u32,4> ops{0x24210004u,0x8c220000u,0x1000fffdu,0x24630001u};
    for(unsigned i=0;i<ops.size();++i)put(m.ram,at+i*4,ops[i],4);
    put(m.ram,0xa004,0x11,4);put(m.ram,0xa008,0x22,4);put(m.ram,0xa00c,0x33,4);
    m.r[1]=0x8000a000;
    const auto run=[&](unsigned start,unsigned bytes,unsigned max){
        return cache.run(pc,m.ram.data()+at,4,m.r.data(),m.ram.data(),true,max,true,start,bytes);
    };
    for(unsigned i=0;i<7;++i)demand(!run(0xa00c,4,32),"Cold linked load ran too early");
    const auto blocked=run(0xa00c,4,32);
    if(blocked!=0x10109u||m.r[1]!=0xffffffff8000a00cull||m.r[2]!=0x22||m.r[3]!=2)
        std::cerr<<std::hex<<"Guard result="<<blocked<<" address="<<m.r[1]<<" sample="<<m.r[2]
                 <<" iterations="<<m.r[3]<<std::dec<<'\n';
    demand(blocked==0x10109u&&m.r[1]==0xffffffff8000a00cull&&m.r[2]==0x22&&m.r[3]==2,
           "Guarded linked load did not recover exact resume position and cycle count");
    m.r[1]=0x8000a000;m.r[2]=0;m.r[3]=0;
    const auto result=run(0xb000,4,11);
    demand((result&255u)==8&&(result&0x700u)==0x700u&&m.r[1]==0xffffffff8000a008ull&&m.r[2]==0x22&&m.r[3]==2,
           "Guarded load loop exceeded its cycle window or missed a delay slot");
    Machine ref;
    for(auto* cpu:{&m,&ref}){
        cpu->bootStage=fresh64::dd::Stage::CartridgeApplication;
        cpu->r={};cpu->r[1]=0x807ffff4;cpu->pc=pc;cpu->next=pc+4;
        cpu->guestSteps=128;cpu->quietThrough=160;cpu->rspClockPhase=0;
        for(unsigned i=0;i<ops.size();++i)put(cpu->ram,at+i*4,ops[i],4);
        put(cpu->ram,0x7ffff8,0x51,4);put(cpu->ram,0x7ffffc,0x62,4);
    }
    unsigned ran=0;
    for(unsigned i=0;i<33&&!ran;++i)ran=m.runArmBlock(32);
    for(unsigned i=0;i<9;++i)ref.step();
    demand(ran==9&&m.pc==pc+4&&m.pc==ref.pc&&m.next==ref.next&&m.guestSteps==ref.guestSteps&&
           m.rspClockPhase==ref.rspClockPhase&&m.r==ref.r,
           "Linked bailout must restore the exact Machine PC, results and timing after multiple loops");
    std::cout<<"PASS: ARM64 links safe load loops and accounts for all retired work on graphics guards\n";
}
static void testDdStoreLoop(){
    Machine fast,ref;
    fast.setArmBlocks(true);
    if(!fast.armBlocksEnabled())return;
    constexpr u32 pc=0x80005000,at=0x5000;
    // Store, increment, bounded back edge, delay-slot increment.
    const std::array<u32,5> ops={0xac220000,0x24210004,0x24420001,0x1443fffcu,0x24840001};
    auto reset=[&](Machine& m,u32 dst){
        m.bootStage=fresh64::dd::Stage::DiskIplApplication;m.nativeDiskBoot=true;
        m.ddDrive.attached=true;m.ddDrive.inserted=false;
        m.r={};m.r[1]=0xffffffff00000000ull|dst;m.r[2]=1;m.r[3]=5;
        m.pc=pc;m.next=pc+4;m.delaySlot=false;m.guestSteps=128;m.quietThrough=200;m.rspClockPhase=0;
        for(unsigned i=0;i<ops.size();++i)put(m.ram,at+4*i,ops[i],4);
    };
    reset(fast,0x80006000);reset(ref,0x80006000);
    unsigned ran=0;for(unsigned i=0;i<33&&!ran;++i)ran=fast.runArmBlock(24);
    for(unsigned i=0;i<20;++i)ref.step();
    demand(ran==20&&fast.pc==ref.pc&&fast.next==ref.next&&fast.r==ref.r&&
        fast.guestSteps==ref.guestSteps&&fast.rspClockPhase==ref.rspClockPhase&&fast.ram==ref.ram,
        "64DD native guarded store loop differs from interpreted execution");
    // First iteration writes the next guest instruction via an uncached
    // alias. Its store retires, but the newly written opcode must not run
    // from the translated block.
    reset(fast,0xa0005004);reset(ref,0xa0005004);
    ran=fast.runArmBlock(24);ref.step();
    demand(ran==1&&fast.pc==ref.pc&&fast.r==ref.r&&word(fast.ram,at+4)==1&&
        fast.guestSteps==ref.guestSteps&&fast.rspClockPhase==ref.rspClockPhase,
        "64DD guarded store executed stale guest code");
    std::cout<<"PASS: guarded 64DD store chains and exact self-modifying code exit\n";
}
static void testConcurrentNativeDd(){
    Machine fast,ref;
    fast.setArmBlocks(true);
    if(!fast.armBlocksEnabled())return;
    constexpr u32 pc=0x80005000,at=0x5000;
    const std::array<u32,4> ops={0x24420001,0x24840001,0x1443fffdu,0};
    for(auto* m:{&fast,&ref}){
        m->bootStage=fresh64::dd::Stage::DiskIplApplication;m->nativeDiskBoot=true;
        m->ddDrive.attached=true;m->pc=pc;m->next=pc+4;m->r[3]=100;
        m->guestSteps=128;m->quietThrough=200;m->quietRspActive=true;m->rspClockPhase=0;
        for(unsigned i=0;i<ops.size();++i)put(m->ram,at+4*i,ops[i],4);
        for(unsigned i=0;i<8;++i)m->sp.writeMem(4096+i*4,0x24210001,4);
        m->sp.writeMem(4096+8*4,0x40803800,4); // MTC0 SP semaphore
        m->sp.writeMem(4096+9*4,13,4);
        m->sp.writeReg(4,1);
    }
    unsigned ran=0;for(unsigned i=0;i<33&&!ran;++i)ran=fast.runArmBlock(24);
    for(unsigned i=0;i<ran;++i)ref.step();
    demand(ran==12&&ref.r==fast.r&&ref.pc==fast.pc&&ref.next==fast.next&&
        ref.guestSteps==fast.guestSteps&&ref.rspClockPhase==fast.rspClockPhase&&
        ref.rsp.instructions==fast.rsp.instructions&&ref.rsp.reg(1)==fast.rsp.reg(1)&&
        ref.sp.readPc()==fast.sp.readPc(),"Native concurrent CPU/RSP boot block differed");
    demand(!fast.runArmBlock(24),"Native CPU block crossed RSP control write");
    std::cout<<"PASS: ARM64 CPU loops execute alongside private RSP work and stop before control writes\n";
}
static void testDdForwardExitLoop(){
    Machine fast,ref;
    fast.setArmBlocks(true);
    if(!fast.armBlocksEnabled())return;
    constexpr u32 pc=0x80005000,at=0x5000;
    std::array<u32,30> ops{};
    ops[0]=0x24210001; // increment
    ops[1]=0x10220020; // BEQ r1,r2, PC+136
    ops[2]=0x24a50001; // exit delay slot always executes
    ops[3]=0xacc10000; // SW r1,0(r6), different code page
    for(unsigned i=4;i<28;++i)ops[i]=0x24630002;
    ops[28]=0x1424ffe3; // BNE r1,r4, loop start
    ops[29]=0x24e70001;
    const auto reset=[&](Machine& m,unsigned exit){
        m.bootStage=fresh64::dd::Stage::DiskIplApplication;m.nativeDiskBoot=true;
        m.ddDrive.attached=true;m.pc=pc;m.next=pc+4;m.delaySlot=false;
        m.r={};m.r[2]=exit;m.r[4]=100;m.r[6]=0x80006000;
        m.guestSteps=128;m.quietThrough=300;m.rspClockPhase=0;
        put(m.ram,0x6000,0,4);
        for(unsigned i=0;i<ops.size();++i)put(m.ram,at+4*i,ops[i],4);
    };
    const auto compare=[&](unsigned expected,unsigned cycles){
        unsigned ran=0;for(unsigned i=0;i<33&&!ran;++i)ran=fast.runArmBlock(cycles);
        for(unsigned i=0;i<ran;++i)ref.step();
        demand(ran==expected&&ref.r==fast.r&&ref.pc==fast.pc&&ref.next==fast.next&&
            !fast.delaySlot&&ref.guestSteps==fast.guestSteps&&ref.rspClockPhase==fast.rspClockPhase&&
            word(ref.ram,0x6000)==word(fast.ram,0x6000),"64DD guarded forward exit or long linked loop diverged");
    };
    reset(fast,3);reset(ref,3);compare(63,90);
    demand(fast.pc==pc+136&&fast.r[5]==3&&fast.r[7]==2,"Early exit missed its guest delay slot");
    reset(fast,1);reset(ref,1);compare(3,90);
    reset(fast,99);reset(ref,99);compare(60,74);
    demand(fast.pc==pc,"Long loop crossed the bounded native budget");
    std::cout<<"PASS: 64DD ARM64 long loops keep forward exit guards and exact delay slots\n";
}
int main(int argc,char** argv){
    using namespace fresh64::arm64;
    constexpr u32 at=0x3000, start=0x80003000;
    const bool vectors=argc==2&&std::strcmp(argv[1],"--vectors")==0;
    Machine m;
    std::vector<W> code;
    u64 seed=0xb90287a342fb3191ull;
    constexpr unsigned immOp[]={0x09,0x19,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f};
    constexpr unsigned regOp[]={0,2,3,4,6,7,0x2a,0x2b,0x21,0x23,0x24,0x25,0x26,0x27,0x2d,0x2f,0x14,0x16,0x17,0x38,0x3a,0x3b,0x3c,0x3e,0x3f};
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
    if(!vectors){testCacheConflicts();test64DdIntro();testNativeMemoryAndBranch();testNativeLoop();testLiveRdpGuard();testWideMemory();testLinkedLoadGuard();testDdStoreLoop();testConcurrentNativeDd();testDdForwardExitLoop();}
    if(!vectors)std::cout<<"PASS: 2048 block boundaries, "<<nativeRuns<<" native blocks compared\n";
}
